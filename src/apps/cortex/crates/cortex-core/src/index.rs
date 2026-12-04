//! L'index de la mémoire (docs/etude/SECOND-CERVEAU.md §3) : une base SQLite par compte et par machine, recalculée
//! depuis les fichiers Markdown, qui sont la vérité. La recherche plein texte passe par FTS5 : peu de résultats,
//! classés (BM25, le titre et les étiquettes pèsent plus que le texte), chacun avec un court extrait autour des mots
//! trouvés.
//!
//! Étape 0 : le schéma, l'ajout et le retrait d'une note, la recherche. La lecture des fichiers, la visibilité par
//! agent et les bonus de classement viennent à l'étape 1.

use std::path::Path;

use rusqlite::{params, Connection, OptionalExtension};

/// La version du schéma (`PRAGMA user_version`) ; une autre version : l'index est refait.
pub const SCHEMA_VERSION: i64 = 1;

/// Poids de BM25 par colonne de la table `fts` : titre, étiquettes, texte.
const WEIGHTS: (f64, f64, f64) = (10.0, 5.0, 1.0);

/// Marques de l'extrait autour des mots trouvés (Markdown : l'agent et l'app les lisent tels quels).
pub const MARK_OPEN: &str = "**";
pub const MARK_CLOSE: &str = "**";

/// Une note telle que l'index la garde.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct NoteRow {
    /// Le dossier de mémoire (`perso`, `equipe`…).
    pub folder: String,
    /// Le chemin dans le dossier, avec des `/` (`domains/dev/fasmarm/pieges.md`).
    pub path: String,
    pub title: String,
    /// `note`, `snippet`, `decision`, `procedure`, `summary`.
    pub kind: String,
    pub author: String,
    /// Date ISO (`2026-11-21`).
    pub updated: String,
    pub valid: bool,
    /// Le champ `ai:` résolu (`yes`, `no`, `local`, ou une liste d'agents séparés par des virgules).
    pub ai: String,
    /// Étiquettes sous leur forme rangée, sans `#`.
    pub tags: Vec<String>,
    /// Le texte, sans l'en-tête YAML.
    pub body: String,
    /// Date de modification du fichier (secondes) et taille : ce qui dit qu'il faut le relire.
    pub mtime: i64,
    pub size: i64,
}

/// Un résultat de recherche.
#[derive(Clone, Debug, PartialEq)]
pub struct Hit {
    pub folder: String,
    pub path: String,
    pub title: String,
    pub kind: String,
    pub updated: String,
    pub tags: Vec<String>,
    /// Quelques mots autour de ce qui a été trouvé, les mots marqués par `MARK_OPEN` et `MARK_CLOSE`.
    pub excerpt: String,
    /// Le score de BM25 (plus petit = meilleur ; FTS5 rend des valeurs négatives).
    pub score: f64,
}

/// Une erreur de l'index.
#[derive(Debug)]
pub enum Error {
    Sqlite(rusqlite::Error),
    /// La requête ne contient aucun mot cherchable.
    EmptyQuery,
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Error::Sqlite(e) => write!(f, "index : {e}"),
            Error::EmptyQuery => write!(f, "index : la recherche ne contient aucun mot"),
        }
    }
}

impl std::error::Error for Error {}

impl From<rusqlite::Error> for Error {
    fn from(e: rusqlite::Error) -> Self {
        Error::Sqlite(e)
    }
}

pub type Result<T> = std::result::Result<T, Error>;

/// L'index ouvert.
pub struct Index {
    conn: Connection,
}

impl Index {
    /// Ouvre (ou crée) l'index dans ce fichier.
    pub fn open(path: &Path) -> Result<Index> {
        let conn = Connection::open(path)?;
        Self::setup(conn)
    }

    /// Un index en mémoire (essais).
    pub fn open_in_memory() -> Result<Index> {
        Self::setup(Connection::open_in_memory()?)
    }

    fn setup(conn: Connection) -> Result<Index> {
        // Journal en fichier à côté (pas de WAL : Korin compile SQLite sans lui, docs/etude/BASE-DE-DONNEES.md §2.2).
        conn.pragma_update(None, "journal_mode", "DELETE")?;
        conn.pragma_update(None, "foreign_keys", true)?;
        conn.busy_timeout(std::time::Duration::from_secs(5))?;
        let v: i64 = conn.pragma_query_value(None, "user_version", |r| r.get(0))?;
        if v != SCHEMA_VERSION {
            Self::create(&conn)?;
        }
        Ok(Index { conn })
    }

    /// Le schéma (docs/etude/SECOND-CERVEAU.md §3.2). Les tables d'une ancienne version sont effacées : l'index se
    /// refait depuis les fichiers.
    fn create(conn: &Connection) -> Result<()> {
        conn.execute_batch(
            "BEGIN;
            DROP TABLE IF EXISTS fts; DROP TABLE IF EXISTS note_tags; DROP TABLE IF EXISTS note_domains;
            DROP TABLE IF EXISTS note_projects; DROP TABLE IF EXISTS links; DROP TABLE IF EXISTS sections;
            DROP TABLE IF EXISTS usage; DROP TABLE IF EXISTS notes;
            CREATE TABLE notes (
                id INTEGER PRIMARY KEY, folder TEXT NOT NULL, path TEXT NOT NULL, title TEXT NOT NULL,
                kind TEXT NOT NULL DEFAULT 'note', author TEXT NOT NULL DEFAULT '', created TEXT NOT NULL DEFAULT '',
                updated TEXT NOT NULL DEFAULT '', valid INTEGER NOT NULL DEFAULT 1, ai TEXT NOT NULL DEFAULT 'no',
                mtime INTEGER NOT NULL DEFAULT 0, size INTEGER NOT NULL DEFAULT 0, UNIQUE (folder, path));
            CREATE TABLE note_tags (note INTEGER NOT NULL REFERENCES notes(id) ON DELETE CASCADE, tag TEXT NOT NULL);
            CREATE TABLE note_domains (note INTEGER NOT NULL REFERENCES notes(id) ON DELETE CASCADE, domain TEXT NOT NULL);
            CREATE TABLE note_projects (note INTEGER NOT NULL REFERENCES notes(id) ON DELETE CASCADE, project TEXT NOT NULL);
            CREATE TABLE links (src INTEGER NOT NULL REFERENCES notes(id) ON DELETE CASCADE, dst TEXT NOT NULL);
            CREATE TABLE sections (note INTEGER NOT NULL REFERENCES notes(id) ON DELETE CASCADE, n INTEGER NOT NULL,
                heading TEXT NOT NULL, start INTEGER NOT NULL, len INTEGER NOT NULL);
            CREATE TABLE usage (note INTEGER NOT NULL REFERENCES notes(id) ON DELETE CASCADE, session TEXT NOT NULL,
                agent TEXT NOT NULL, at TEXT NOT NULL);
            CREATE INDEX note_tags_tag ON note_tags (tag);
            CREATE INDEX note_tags_note ON note_tags (note);
            CREATE INDEX links_dst ON links (dst);
            -- Le texte est gardé dans la table FTS5 (pas « content='' ») : snippet() a besoin de lui.
            CREATE VIRTUAL TABLE fts USING fts5(title, tags, body, tokenize = 'unicode61 remove_diacritics 2');
            PRAGMA user_version = 1;
            COMMIT;",
        )?;
        Ok(())
    }

    /// Ajoute ou remplace une note (par dossier et chemin).
    pub fn upsert(&mut self, n: &NoteRow) -> Result<()> {
        let tx = self.conn.transaction()?;
        let old: Option<i64> = tx
            .query_row("SELECT id FROM notes WHERE folder = ?1 AND path = ?2", params![n.folder, n.path], |r| r.get(0))
            .optional()?;
        let id = match old {
            Some(id) => {
                tx.execute(
                    "UPDATE notes SET title = ?2, kind = ?3, author = ?4, updated = ?5, valid = ?6, ai = ?7, mtime = ?8,
                     size = ?9 WHERE id = ?1",
                    params![id, n.title, n.kind, n.author, n.updated, n.valid, n.ai, n.mtime, n.size],
                )?;
                tx.execute("DELETE FROM note_tags WHERE note = ?1", [id])?;
                tx.execute("DELETE FROM fts WHERE rowid = ?1", [id])?;
                id
            }
            None => {
                tx.execute(
                    "INSERT INTO notes (folder, path, title, kind, author, updated, valid, ai, mtime, size)
                     VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10)",
                    params![n.folder, n.path, n.title, n.kind, n.author, n.updated, n.valid, n.ai, n.mtime, n.size],
                )?;
                tx.last_insert_rowid()
            }
        };
        for t in &n.tags {
            tx.execute("INSERT INTO note_tags (note, tag) VALUES (?1, ?2)", params![id, t])?;
        }
        tx.execute(
            "INSERT INTO fts (rowid, title, tags, body) VALUES (?1, ?2, ?3, ?4)",
            params![id, n.title, n.tags.join(" "), n.body],
        )?;
        tx.commit()?;
        Ok(())
    }

    /// Retire une note de l'index ; rend vrai si elle y était.
    pub fn remove(&mut self, folder: &str, path: &str) -> Result<bool> {
        let tx = self.conn.transaction()?;
        let id: Option<i64> = tx
            .query_row("SELECT id FROM notes WHERE folder = ?1 AND path = ?2", params![folder, path], |r| r.get(0))
            .optional()?;
        if let Some(id) = id {
            tx.execute("DELETE FROM fts WHERE rowid = ?1", [id])?;
            tx.execute("DELETE FROM notes WHERE id = ?1", [id])?;
        }
        tx.commit()?;
        Ok(id.is_some())
    }

    /// Le nombre de notes de l'index.
    pub fn count(&self) -> Result<i64> {
        Ok(self.conn.query_row("SELECT count(*) FROM notes", [], |r| r.get(0))?)
    }

    /// Cherche des notes : les mots de `text` (tous présents, le dernier comme début de mot), au plus `limit`
    /// résultats, les meilleurs d'abord.
    pub fn search(&self, text: &str, limit: usize) -> Result<Vec<Hit>> {
        let q = fts_query(text).ok_or(Error::EmptyQuery)?;
        let mut st = self.conn.prepare_cached(
            "SELECT n.folder, n.path, n.title, n.kind, n.updated,
                    (SELECT group_concat(tag, ' ') FROM note_tags WHERE note = n.id),
                    snippet(fts, 2, ?3, ?4, '…', 16),
                    bm25(fts, ?5, ?6, ?7) AS score
             FROM fts JOIN notes n ON n.id = fts.rowid
             WHERE fts MATCH ?1
             ORDER BY n.valid DESC, score
             LIMIT ?2",
        )?;
        let rows = st.query_map(
            params![q, limit as i64, MARK_OPEN, MARK_CLOSE, WEIGHTS.0, WEIGHTS.1, WEIGHTS.2],
            |r| {
                let tags: Option<String> = r.get(5)?;
                Ok(Hit {
                    folder: r.get(0)?,
                    path: r.get(1)?,
                    title: r.get(2)?,
                    kind: r.get(3)?,
                    updated: r.get(4)?,
                    tags: tags.map(|t| t.split(' ').map(str::to_owned).collect()).unwrap_or_default(),
                    excerpt: r.get(6)?,
                    score: r.get(7)?,
                })
            },
        )?;
        Ok(rows.collect::<rusqlite::Result<Vec<_>>>()?)
    }

    /// La version de SQLite et ses options de compilation (`PRAGMA compile_options`) : de quoi vérifier qu'une
    /// construction a FTS5 et n'a pas WAL sous Korin.
    pub fn build_info(&self) -> Result<(String, Vec<String>)> {
        let v: String = self.conn.query_row("SELECT sqlite_version()", [], |r| r.get(0))?;
        let mut st = self.conn.prepare("PRAGMA compile_options")?;
        let opts = st.query_map([], |r| r.get::<_, String>(0))?.collect::<rusqlite::Result<Vec<_>>>()?;
        Ok((v, opts))
    }
}

/// La requête FTS5 d'un texte tapé par une personne ou un agent : ses mots (lettres et chiffres), chacun entre
/// guillemets pour que rien ne soit lu comme un opérateur de FTS5, tous exigés ; le dernier est aussi un début de
/// mot (`coup` trouve `coupures`). `None` sans aucun mot.
pub fn fts_query(text: &str) -> Option<String> {
    let words: Vec<&str> = text.split(|c: char| !c.is_alphanumeric()).filter(|w| !w.is_empty()).collect();
    let (last, rest) = words.split_last()?;
    let mut q = String::new();
    for w in rest {
        q.push('"');
        q.push_str(w);
        q.push_str("\" ");
    }
    q.push('"');
    q.push_str(last);
    q.push_str("\"*");
    Some(q)
}
