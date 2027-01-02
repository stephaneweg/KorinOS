//! L'index de la mémoire (docs/etude/SECOND-CERVEAU.md §3) : une base SQLite par compte et par machine, recalculée
//! depuis les fichiers Markdown, qui sont la vérité. La recherche plein texte passe par FTS5 : peu de résultats,
//! classés (BM25, le titre et les étiquettes pèsent plus que le texte ; bonus : note d'une personne, note récente,
//! note du projet ou des domaines de la séance ; `valid: false` en bas), chacun avec un court extrait autour des mots
//! trouvés. Ce qu'un agent ne doit pas voir (`ai:`, §2.3) est filtré ici, dans la requête.

use std::collections::HashMap;
use std::path::Path;

use rusqlite::{params, params_from_iter, Connection, OptionalExtension};

use crate::visibility::{sql_filter, Viewer};

/// La version du schéma (`PRAGMA user_version`) ; une autre version : l'index est refait.
pub const SCHEMA_VERSION: i64 = 2;

/// Poids de BM25 par colonne de la table `fts` : titre, étiquettes, texte.
const WEIGHTS: (f64, f64, f64) = (10.0, 5.0, 1.0);

/// Bonus de classement (le score de BM25 est négatif : multiplier par plus que 1 fait monter la note).
const BONUS_HUMAN: f64 = 0.2;
const BONUS_RECENT: f64 = 0.2;
const BONUS_CONTEXT: f64 = 0.5;
/// « Récente » : changée depuis moins de jours que ça.
pub const RECENT_DAYS: i64 = 90;

/// Ce qui n'est pas une connaissance (les tâches, les rôles, les déroulements, les livrables : team.rs) sort des recherches, du
/// briefing, des listes, du graphe et des étiquettes. Un type et un dossier : une note à soi qui dit `type: task`
/// ailleurs reste une note.
pub const NOT_WORK: &str = "NOT (n.kind IN ('task', 'role', 'space', 'workflow', 'deliverable') AND (n.path LIKE 'tasks/%' OR n.path LIKE 'work/%' OR n.path LIKE 'team/%' \
OR n.path LIKE 'spaces/%' OR n.path LIKE 'workflows/%'))";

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
    /// Dates ISO (`2026-11-21`).
    pub created: String,
    pub updated: String,
    pub valid: bool,
    /// Le `ai:` de la note elle-même (vide : elle hérite).
    pub ai_own: String,
    /// Le `ai:` résolu, codé par `Ai::encode` (`yes`, `no`, `local`, `,a,b,`).
    pub ai: String,
    /// La langue d'un bout de code (`type: snippet`).
    pub lang: String,
    /// Étiquettes sous leur forme rangée, sans `#`.
    pub tags: Vec<String>,
    pub domains: Vec<String>,
    pub projects: Vec<String>,
    /// Les cibles des liens `[[…]]`, telles qu'écrites (sans section).
    pub links: Vec<String>,
    /// Les sections : titre, début, longueur (octets dans `body`).
    pub sections: Vec<(String, usize, usize)>,
    /// Une copie en conflit d'un service de synchronisation (« note (1).md ») : le chemin de l'original.
    pub conflict_of: String,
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
    /// Le score (plus petit = meilleur ; 0 sans texte cherché).
    pub score: f64,
}

/// Ce que l'index sait d'une note, sans son texte.
#[derive(Clone, Debug, PartialEq)]
pub struct Meta {
    pub folder: String,
    pub path: String,
    pub title: String,
    pub kind: String,
    pub author: String,
    pub updated: String,
    pub valid: bool,
    pub ai: String,
    pub lang: String,
    pub conflict_of: String,
}

/// Les domaines, projets et étiquettes d'une note.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Facets {
    pub domains: Vec<String>,
    pub projects: Vec<String>,
    pub tags: Vec<String>,
}

/// Une recherche.
#[derive(Clone, Debug)]
pub struct Query {
    /// les mots cherchés (vide : seulement les filtres, les plus récentes d'abord)
    pub text: String,
    /// toutes exigées (formes rangées)
    pub tags: Vec<String>,
    pub domain: Option<String>,
    pub project: Option<String>,
    pub kind: Option<String>,
    pub lang: Option<String>,
    pub limit: usize,
    pub viewer: Viewer,
    /// le projet et les domaines de la séance : leurs notes passent devant
    pub context_project: Option<String>,
    pub context_domains: Vec<String>,
    /// aujourd'hui (jours depuis 1970) : « récente »
    pub today: i64,
}

impl Query {
    pub fn new(text: &str, viewer: Viewer) -> Query {
        Query {
            text: text.to_string(),
            tags: Vec::new(),
            domain: None,
            project: None,
            kind: None,
            lang: None,
            limit: 8,
            viewer,
            context_project: None,
            context_domains: Vec::new(),
            today: crate::date::today(),
        }
    }
}

/// Une erreur de l'index.
#[derive(Debug)]
pub enum Error {
    Sqlite(rusqlite::Error),
    /// La requête ne contient aucun mot cherchable ni aucun filtre.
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
    /// les `begin` en cours : vrai pour celui qui a ouvert la transaction (BEGIN IMMEDIATE), faux pour un point de
    /// sauvegarde dedans
    bulk: Vec<bool>,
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
        // Plusieurs process ouvrent l'index ensemble (le serveur MCP et le crochet du briefing, lancés en même temps
        // par Claude Code) : attendre le verrou plutôt qu'échouer, et avant toute autre requête.
        conn.busy_timeout(std::time::Duration::from_secs(15))?;
        // Journal en fichier à côté (pas de WAL : Korin compile SQLite sans lui, docs/etude/BASE-DE-DONNEES.md §2.2).
        conn.pragma_update(None, "journal_mode", "DELETE")?;
        conn.pragma_update(None, "foreign_keys", true)?;
        let v: i64 = conn.pragma_query_value(None, "user_version", |r| r.get(0))?;
        if v != SCHEMA_VERSION {
            Self::create(&conn)?;
        }
        Ok(Index { conn, bulk: Vec::new() })
    }

    /// Le schéma (docs/etude/SECOND-CERVEAU.md §3.2). Les tables d'une ancienne version sont effacées : l'index se
    /// refait depuis les fichiers.
    fn create(conn: &Connection) -> Result<()> {
        conn.execute_batch(
            "BEGIN;
            DROP TABLE IF EXISTS fts; DROP TABLE IF EXISTS note_tags; DROP TABLE IF EXISTS note_domains;
            DROP TABLE IF EXISTS note_projects; DROP TABLE IF EXISTS links; DROP TABLE IF EXISTS sections;
            DROP TABLE IF EXISTS usage; DROP TABLE IF EXISTS notes; DROP TABLE IF EXISTS kv;
            CREATE TABLE kv (k TEXT PRIMARY KEY, v TEXT NOT NULL);
            CREATE TABLE notes (
                id INTEGER PRIMARY KEY, folder TEXT NOT NULL, path TEXT NOT NULL, title TEXT NOT NULL,
                kind TEXT NOT NULL DEFAULT 'note', author TEXT NOT NULL DEFAULT '', created TEXT NOT NULL DEFAULT '',
                updated TEXT NOT NULL DEFAULT '', valid INTEGER NOT NULL DEFAULT 1, ai_own TEXT NOT NULL DEFAULT '',
                ai TEXT NOT NULL DEFAULT 'no', lang TEXT NOT NULL DEFAULT '', conflict_of TEXT NOT NULL DEFAULT '',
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
            CREATE INDEX note_domains_note ON note_domains (note);
            CREATE INDEX note_projects_note ON note_projects (note);
            CREATE INDEX links_src ON links (src);
            CREATE INDEX links_dst ON links (dst);
            CREATE INDEX sections_note ON sections (note);
            CREATE INDEX usage_note ON usage (note);
            -- Le texte est gardé dans la table FTS5 (pas « content='' ») : snippet() a besoin de lui.
            CREATE VIRTUAL TABLE fts USING fts5(title, tags, body, tokenize = 'unicode61 remove_diacritics 2');
            PRAGMA user_version = 2;
            COMMIT;",
        )?;
        Ok(())
    }

    /// Ajoute ou remplace une note (par dossier et chemin).
    pub fn upsert(&mut self, n: &NoteRow) -> Result<()> {
        let tx = self.conn.savepoint()?;
        let old: Option<i64> = tx
            .query_row("SELECT id FROM notes WHERE folder = ?1 AND path = ?2", params![n.folder, n.path], |r| r.get(0))
            .optional()?;
        let id = match old {
            Some(id) => {
                tx.execute(
                    "UPDATE notes SET title = ?2, kind = ?3, author = ?4, created = ?5, updated = ?6, valid = ?7,
                     ai_own = ?8, ai = ?9, lang = ?10, conflict_of = ?11, mtime = ?12, size = ?13 WHERE id = ?1",
                    params![id, n.title, n.kind, n.author, n.created, n.updated, n.valid, n.ai_own, n.ai, n.lang,
                            n.conflict_of, n.mtime, n.size],
                )?;
                for t in ["note_tags", "note_domains", "note_projects", "links", "sections"] {
                    tx.execute(&format!("DELETE FROM {t} WHERE {} = ?1", if t == "links" { "src" } else { "note" }), [id])?;
                }
                tx.execute("DELETE FROM fts WHERE rowid = ?1", [id])?;
                id
            }
            None => {
                tx.execute(
                    "INSERT INTO notes (folder, path, title, kind, author, created, updated, valid, ai_own, ai, lang,
                     conflict_of, mtime, size) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14)",
                    params![n.folder, n.path, n.title, n.kind, n.author, n.created, n.updated, n.valid, n.ai_own,
                            n.ai, n.lang, n.conflict_of, n.mtime, n.size],
                )?;
                tx.last_insert_rowid()
            }
        };
        for t in &n.tags {
            tx.execute("INSERT INTO note_tags (note, tag) VALUES (?1, ?2)", params![id, t])?;
        }
        for d in &n.domains {
            tx.execute("INSERT INTO note_domains (note, domain) VALUES (?1, ?2)", params![id, d])?;
        }
        for p in &n.projects {
            tx.execute("INSERT INTO note_projects (note, project) VALUES (?1, ?2)", params![id, p])?;
        }
        for l in &n.links {
            tx.execute("INSERT INTO links (src, dst) VALUES (?1, ?2)", params![id, l.to_lowercase()])?;
        }
        for (i, (h, start, len)) in n.sections.iter().enumerate() {
            tx.execute(
                "INSERT INTO sections (note, n, heading, start, len) VALUES (?1, ?2, ?3, ?4, ?5)",
                params![id, i as i64, h, *start as i64, *len as i64],
            )?;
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
        let tx = self.conn.savepoint()?;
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

    /// Retire toutes les notes d'un dossier (un dossier retiré des réglages).
    pub fn remove_folder(&mut self, folder: &str) -> Result<usize> {
        let tx = self.conn.savepoint()?;
        tx.execute("DELETE FROM fts WHERE rowid IN (SELECT id FROM notes WHERE folder = ?1)", [folder])?;
        let n = tx.execute("DELETE FROM notes WHERE folder = ?1", [folder])?;
        tx.commit()?;
        Ok(n)
    }

    /// Une valeur gardée par le moteur (la signature des synonymes…).
    pub fn get_kv(&self, k: &str) -> Result<Option<String>> {
        Ok(self.conn.query_row("SELECT v FROM kv WHERE k = ?1", [k], |r| r.get(0)).optional()?)
    }

    pub fn set_kv(&mut self, k: &str, v: &str) -> Result<()> {
        self.conn.execute("INSERT INTO kv (k, v) VALUES (?1, ?2) ON CONFLICT(k) DO UPDATE SET v = ?2", params![k, v])?;
        Ok(())
    }

    /// Une transaction autour de beaucoup d'écritures (un premier passage sur des milliers de notes).
    /// Ouvre un lot d'écritures. Le premier prend le verrou d'écriture tout de suite (BEGIN IMMEDIATE) : une
    /// transaction qui lit puis écrit pendant qu'un autre process écrit échouerait sans attendre (« database is
    /// locked », sans journal WAL) ; ainsi elle attend son tour (busy_timeout).
    pub fn begin(&mut self) -> Result<()> {
        let outer = self.conn.is_autocommit();
        self.conn.execute_batch(if outer { "BEGIN IMMEDIATE" } else { "SAVEPOINT bulk" })?;
        self.bulk.push(outer);
        Ok(())
    }

    pub fn end(&mut self) -> Result<()> {
        let outer = self.bulk.pop().unwrap_or(false);
        self.conn.execute_batch(if outer { "COMMIT" } else { "RELEASE bulk" })?;
        Ok(())
    }

    /// Les dossiers présents dans l'index.
    pub fn folders(&self) -> Result<Vec<String>> {
        let mut st = self.conn.prepare("SELECT DISTINCT folder FROM notes")?;
        let v = st.query_map([], |r| r.get(0))?.collect::<rusqlite::Result<Vec<String>>>()?;
        Ok(v)
    }

    /// Le nombre de notes de l'index.
    pub fn count(&self) -> Result<i64> {
        Ok(self.conn.query_row("SELECT count(*) FROM notes", [], |r| r.get(0))?)
    }

    /// Date et taille de chaque fichier d'un dossier, telles que l'index les a vues.
    pub fn stats(&self, folder: &str) -> Result<HashMap<String, (i64, i64)>> {
        let mut st = self.conn.prepare("SELECT path, mtime, size FROM notes WHERE folder = ?1")?;
        let rows = st.query_map([folder], |r| Ok((r.get::<_, String>(0)?, (r.get(1)?, r.get(2)?))))?;
        Ok(rows.collect::<rusqlite::Result<HashMap<_, _>>>()?)
    }

    /// Le `ai:` propre des résumés et fiches de catégorie d'un dossier : chemin du dossier de la catégorie -> valeur.
    pub fn category_ai(&self, folder: &str) -> Result<HashMap<String, String>> {
        let mut st = self.conn.prepare(
            "SELECT path, ai_own FROM notes WHERE folder = ?1 AND ai_own != ''
             AND (path LIKE '%_summary.md' OR path LIKE '%_category.md')",
        )?;
        let rows = st.query_map([folder], |r| Ok((r.get::<_, String>(0)?, r.get::<_, String>(1)?)))?;
        let mut out = HashMap::new();
        for row in rows {
            let (path, ai) = row?;
            let dir = path.rsplit_once('/').map(|(d, _)| d.to_string()).unwrap_or_default();
            let summary = path.ends_with("_summary.md");
            // un _summary.md l'emporte sur un _category.md du même dossier
            if summary || !out.contains_key(&dir) {
                out.insert(dir, ai);
            }
        }
        Ok(out)
    }

    /// Le `ai:` propre de chaque note d'un dossier.
    pub fn own_ai(&self, folder: &str) -> Result<Vec<(String, String, String)>> {
        let mut st = self.conn.prepare("SELECT path, ai_own, ai FROM notes WHERE folder = ?1")?;
        let rows = st.query_map([folder], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))?;
        Ok(rows.collect::<rusqlite::Result<Vec<_>>>()?)
    }

    /// Change le `ai:` résolu d'une note (la catégorie a changé).
    pub fn set_ai(&mut self, folder: &str, path: &str, ai: &str) -> Result<()> {
        self.conn.execute("UPDATE notes SET ai = ?3 WHERE folder = ?1 AND path = ?2", params![folder, path, ai])?;
        Ok(())
    }

    fn meta_row(r: &rusqlite::Row<'_>) -> rusqlite::Result<Meta> {
        Ok(Meta {
            folder: r.get(0)?,
            path: r.get(1)?,
            title: r.get(2)?,
            kind: r.get(3)?,
            author: r.get(4)?,
            updated: r.get(5)?,
            valid: r.get(6)?,
            ai: r.get(7)?,
            lang: r.get(8)?,
            conflict_of: r.get(9)?,
        })
    }

    const META: &'static str = "n.folder, n.path, n.title, n.kind, n.author, n.updated, n.valid, n.ai, n.lang, n.conflict_of";

    /// Une note par dossier et chemin.
    pub fn meta(&self, folder: &str, path: &str) -> Result<Option<Meta>> {
        Ok(self
            .conn
            .query_row(
                &format!("SELECT {} FROM notes n WHERE n.folder = ?1 AND n.path = ?2", Self::META),
                params![folder, path],
                Self::meta_row,
            )
            .optional()?)
    }

    /// Les notes dont le chemin, sans `.md`, est `target` ou finit par `/target` (casse ignorée), dans l'ordre des
    /// dossiers donné puis du chemin le plus court : la résolution d'un lien `[[target]]` à la façon d'Obsidian. Un lien
    /// sans `/` qui ne nomme aucun fichier est cherché par le nom tiré d'un titre (`slug`), puis par le titre.
    pub fn find_by_name(&self, target: &str, folders: &[String]) -> Result<Vec<Meta>> {
        let t = target.trim().trim_end_matches(".md").to_lowercase();
        // une compétence se nomme par son dossier : `korin-lang-c` est `skills/…/korin-lang-c/SKILL.md`
        let mut st = self.conn.prepare(&format!(
            "SELECT {} FROM notes n WHERE lower(n.path) = ?1 OR lower(n.path) LIKE ?2 ESCAPE '\\'
             OR lower(n.path) = ?3 OR lower(n.path) LIKE ?4 ESCAPE '\\' ORDER BY length(n.path)",
            Self::META
        ))?;
        let like = format!("%/{}", like_escape(&format!("{t}.md")));
        let skill = format!("{t}/skill.md");
        let skill_like = format!("%/{}", like_escape(&skill));
        let mut v = st
            .query_map(params![format!("{t}.md"), like, skill, skill_like], Self::meta_row)?
            .collect::<rusqlite::Result<Vec<_>>>()?;
        if v.is_empty() && !t.contains('/') {
            // un lien par le titre, à la Obsidian (`[[Pièges FASMARM]]`) : le nom de fichier qu'on en tire
            // (`pieges-fasmarm.md`), sinon le titre lui-même (replié : sans accents ni casse)
            let s = crate::note::slug(&t);
            if !s.is_empty() && s != t {
                v = self.find_by_name(&s, folders)?;
            }
            if v.is_empty() {
                v = self.find_by_title(&t)?;
            }
        }
        sort_found(&mut v, &t, folders);
        Ok(v)
    }

    /// Les notes d'un titre (replié : sans accents ni casse).
    fn find_by_title(&self, title: &str) -> Result<Vec<Meta>> {
        let want = crate::note::fold(title);
        let mut st = self.conn.prepare(&format!("SELECT {} FROM notes n", Self::META))?;
        let v = st.query_map([], Self::meta_row)?.collect::<rusqlite::Result<Vec<_>>>()?;
        Ok(v.into_iter().filter(|m| crate::note::fold(&m.title) == want).collect())
    }

    /// Les cibles des liens d'une note, telles qu'écrites (en minuscules).
    pub fn links_of(&self, folder: &str, path: &str) -> Result<Vec<String>> {
        let mut st = self.conn.prepare(
            "SELECT l.dst FROM links l JOIN notes n ON n.id = l.src WHERE n.folder = ?1 AND n.path = ?2 ORDER BY l.rowid",
        )?;
        let v = st.query_map(params![folder, path], |r| r.get(0))?.collect::<rusqlite::Result<Vec<String>>>()?;
        Ok(v)
    }

    /// Les notes qui ont un lien dont la cible est l'un de ces noms (en minuscules).
    pub fn linking_to(&self, names: &[String]) -> Result<Vec<Meta>> {
        if names.is_empty() {
            return Ok(Vec::new());
        }
        let marks = vec!["?"; names.len()].join(", ");
        let mut st = self.conn.prepare(&format!(
            "SELECT DISTINCT {} FROM links l JOIN notes n ON n.id = l.src WHERE l.dst IN ({marks}) ORDER BY n.title",
            Self::META
        ))?;
        let v = st.query_map(params_from_iter(names.iter()), Self::meta_row)?.collect::<rusqlite::Result<Vec<_>>>()?;
        Ok(v)
    }

    /// Toutes les notes (sans texte), filtrées pour un lecteur, triées par dossier et chemin.
    pub fn list(&self, viewer: &Viewer, prefix: &str) -> Result<Vec<Meta>> {
        let (mut cond, args) = sql_filter(viewer);
        if prefix.is_empty() {
            cond = format!("{cond} AND {NOT_WORK}");
        }
        let mut st = self.conn.prepare(&format!(
            "SELECT {} FROM notes n WHERE {cond} AND n.path LIKE ? ESCAPE '\\' ORDER BY n.folder, n.path",
            Self::META
        ))?;
        let mut all: Vec<String> = args;
        all.push(format!("{}%", like_escape(prefix)));
        let v = st.query_map(params_from_iter(all.iter()), Self::meta_row)?.collect::<rusqlite::Result<Vec<_>>>()?;
        Ok(v)
    }

    /// Les domaines, projets et étiquettes de chaque note (les colonnes des vues, les filtres du graphe).
    pub fn facets(&self, viewer: &Viewer) -> Result<HashMap<(String, String), Facets>> {
        let (cond, args) = sql_filter(viewer);
        let mut out: HashMap<(String, String), Facets> = HashMap::new();
        for (table, col) in [("note_domains", "domain"), ("note_projects", "project"), ("note_tags", "tag")] {
            let mut st = self.conn.prepare(&format!(
                "SELECT n.folder, n.path, t.{col} FROM {table} t JOIN notes n ON n.id = t.note WHERE {cond} AND {NOT_WORK} ORDER BY t.rowid"
            ))?;
            let rows = st.query_map(params_from_iter(args.iter()), |r| Ok((r.get::<_, String>(0)?, r.get::<_, String>(1)?, r.get::<_, String>(2)?)))?;
            for row in rows {
                let (f, p, v) = row?;
                let e = out.entry((f, p)).or_default();
                match col {
                    "domain" => e.domains.push(v),
                    "project" => e.projects.push(v),
                    _ => e.tags.push(v),
                }
            }
        }
        Ok(out)
    }

    /// Tous les liens `[[…]]` (dossier et chemin de la note, cible telle qu'écrite, en minuscules) : le graphe.
    pub fn all_links(&self, viewer: &Viewer) -> Result<Vec<(String, String, String)>> {
        let (cond, args) = sql_filter(viewer);
        let mut st = self.conn.prepare(&format!(
            "SELECT n.folder, n.path, l.dst FROM links l JOIN notes n ON n.id = l.src WHERE {cond} AND {NOT_WORK} ORDER BY l.rowid"
        ))?;
        let v = st.query_map(params_from_iter(args.iter()), |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))?.collect::<rusqlite::Result<Vec<_>>>()?;
        Ok(v)
    }

    /// Le nombre de séances qui se sont servies de chaque note.
    pub fn usage_counts(&self) -> Result<HashMap<(String, String), i64>> {
        let mut st = self.conn.prepare(
            "SELECT n.folder, n.path, count(DISTINCT u.session) FROM usage u JOIN notes n ON n.id = u.note GROUP BY u.note",
        )?;
        let rows = st.query_map([], |r| Ok(((r.get(0)?, r.get(1)?), r.get(2)?)))?;
        let mut out = HashMap::new();
        for r in rows {
            let (k, v) = r?;
            out.insert(k, v);
        }
        Ok(out)
    }

    /// Le vocabulaire : chaque étiquette et son nombre de notes, parmi ce que le lecteur voit, les plus employées
    /// d'abord.
    pub fn tag_counts(&self, viewer: &Viewer) -> Result<Vec<(String, i64)>> {
        let (cond, args) = sql_filter(viewer);
        let mut st = self.conn.prepare(&format!(
            "SELECT t.tag, count(*) AS c FROM note_tags t JOIN notes n ON n.id = t.note
             WHERE {cond} AND n.conflict_of = '' AND {NOT_WORK} GROUP BY t.tag ORDER BY c DESC, t.tag"
        ))?;
        let v = st.query_map(params_from_iter(args.iter()), |r| Ok((r.get(0)?, r.get(1)?)))?.collect::<rusqlite::Result<Vec<_>>>()?;
        Ok(v)
    }

    /// Note qu'une séance s'est servie de cette note.
    pub fn record_usage(&mut self, folder: &str, path: &str, session: &str, agent: &str, at: &str) -> Result<()> {
        self.conn.execute(
            "INSERT INTO usage (note, session, agent, at) SELECT id, ?3, ?4, ?5 FROM notes WHERE folder = ?1 AND path = ?2",
            params![folder, path, session, agent, at],
        )?;
        Ok(())
    }

    /// Dans combien de séances une note a servi.
    pub fn usage_count(&self, folder: &str, path: &str) -> Result<i64> {
        Ok(self.conn.query_row(
            "SELECT count(DISTINCT u.session) FROM usage u JOIN notes n ON n.id = u.note WHERE n.folder = ?1 AND n.path = ?2",
            params![folder, path],
            |r| r.get(0),
        )?)
    }

    /// Cherche des notes : les mots du texte (tous présents, le dernier comme début de mot) et les filtres, au plus
    /// `limit` résultats, les meilleurs d'abord. Un agent ne voit ni ce que `ai:` lui cache, ni les propositions pas
    /// encore relues (`inbox/`), ni les copies en conflit.
    pub fn search(&self, q: &Query) -> Result<Vec<Hit>> {
        let fts = fts_query(&q.text);
        let filtered = !q.tags.is_empty() || q.domain.is_some() || q.project.is_some() || q.kind.is_some() || q.lang.is_some();
        if fts.is_none() && !filtered {
            return Err(Error::EmptyQuery);
        }
        let mut args: Vec<rusqlite::types::Value> = Vec::new();
        let arg = |v: rusqlite::types::Value, args: &mut Vec<rusqlite::types::Value>| {
            args.push(v);
            format!("?{}", args.len())
        };
        use rusqlite::types::Value as V;
        let (vis, vis_args) = sql_filter(&q.viewer);
        let mut vis = vis;
        for a in vis_args {
            let m = arg(V::Text(a), &mut args);
            vis = vis.replacen('?', &m, 1);
        }
        let mut wh = vec![vis];
        if q.viewer != Viewer::User {
            wh.push("n.path NOT LIKE 'inbox/%' AND n.conflict_of = ''".into());
        }
        for t in &q.tags {
            let m = arg(V::Text(t.clone()), &mut args);
            wh.push(format!("EXISTS (SELECT 1 FROM note_tags WHERE note = n.id AND tag = {m})"));
        }
        if let Some(d) = &q.domain {
            let m = arg(V::Text(d.clone()), &mut args);
            wh.push(format!("EXISTS (SELECT 1 FROM note_domains WHERE note = n.id AND domain = {m})"));
        }
        if let Some(p) = &q.project {
            let m = arg(V::Text(p.clone()), &mut args);
            wh.push(format!("EXISTS (SELECT 1 FROM note_projects WHERE note = n.id AND project = {m})"));
        }
        if let Some(k) = &q.kind {
            let m = arg(V::Text(k.clone()), &mut args);
            wh.push(format!("n.kind = {m}"));
        } else {
            wh.push(NOT_WORK.into());
        }
        if let Some(l) = &q.lang {
            let m = arg(V::Text(l.to_lowercase()), &mut args);
            wh.push(format!("lower(n.lang) = {m}"));
        }
        // le bonus de contexte : le projet de la séance, ses domaines
        let mut ctx = Vec::new();
        if let Some(p) = &q.context_project {
            let m = arg(V::Text(p.clone()), &mut args);
            ctx.push(format!("EXISTS (SELECT 1 FROM note_projects WHERE note = n.id AND project = {m})"));
        }
        if !q.context_domains.is_empty() {
            let ms: Vec<String> = q.context_domains.iter().map(|d| arg(V::Text(d.clone()), &mut args)).collect();
            ctx.push(format!("EXISTS (SELECT 1 FROM note_domains WHERE note = n.id AND domain IN ({}))", ms.join(", ")));
        }
        let ctx = if ctx.is_empty() { "0".to_string() } else { format!("({})", ctx.join(" OR ")) };
        let recent = arg(V::Text(crate::date::iso(q.today - RECENT_DAYS)), &mut args);
        let bonus = format!(
            "(1.0 + {BONUS_HUMAN} * (n.author LIKE '@%') + {BONUS_RECENT} * (n.updated >= {recent}) + {BONUS_CONTEXT} * {ctx})"
        );
        let limit = arg(V::Integer(q.limit.max(1) as i64), &mut args);
        let tags = "(SELECT group_concat(tag, ' ') FROM note_tags WHERE note = n.id)";
        let sql = match fts {
            Some(f) => {
                let m = arg(V::Text(f), &mut args);
                let (o, c) = (arg(V::Text(MARK_OPEN.into()), &mut args), arg(V::Text(MARK_CLOSE.into()), &mut args));
                let (w0, w1, w2) = (
                    arg(V::Real(WEIGHTS.0), &mut args),
                    arg(V::Real(WEIGHTS.1), &mut args),
                    arg(V::Real(WEIGHTS.2), &mut args),
                );
                format!(
                    "SELECT n.folder, n.path, n.title, n.kind, n.updated, {tags},
                            snippet(fts, 2, {o}, {c}, '…', 16), bm25(fts, {w0}, {w1}, {w2}) * {bonus} AS score
                     FROM fts JOIN notes n ON n.id = fts.rowid
                     WHERE fts MATCH {m} AND {}
                     ORDER BY n.valid DESC, score LIMIT {limit}",
                    wh.join(" AND ")
                )
            }
            None => format!(
                "SELECT n.folder, n.path, n.title, n.kind, n.updated, {tags},
                        substr((SELECT body FROM fts WHERE rowid = n.id), 1, 160), -{bonus} AS score
                 FROM notes n WHERE {}
                 ORDER BY n.valid DESC, score, n.updated DESC LIMIT {limit}",
                wh.join(" AND ")
            ),
        };
        let mut st = self.conn.prepare(&sql)?;
        let rows = st.query_map(params_from_iter(args.iter()), |r| {
            let tags: Option<String> = r.get(5)?;
            let excerpt: Option<String> = r.get(6)?;
            Ok(Hit {
                folder: r.get(0)?,
                path: r.get(1)?,
                title: r.get(2)?,
                kind: r.get(3)?,
                updated: r.get(4)?,
                tags: tags.map(|t| t.split(' ').map(str::to_owned).collect()).unwrap_or_default(),
                excerpt: excerpt.unwrap_or_default().split_whitespace().collect::<Vec<_>>().join(" "),
                score: r.get(7)?,
            })
        })?;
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

/// Échappe `%`, `_` et `\` pour un `LIKE … ESCAPE '\'`.
/// L'ordre des notes trouvées pour un nom : le dossier de la note d'abord, le nom exact, le chemin court.
fn sort_found(v: &mut [Meta], t: &str, folders: &[String]) {
    v.sort_by_key(|m| {
        (
            folders.iter().position(|f| *f == m.folder).unwrap_or(usize::MAX),
            (m.path.to_lowercase() != format!("{t}.md")) as u8,
            m.path.len(),
        )
    });
}

fn like_escape(s: &str) -> String {
    let mut out = String::new();
    for c in s.chars() {
        if c == '%' || c == '_' || c == '\\' {
            out.push('\\');
        }
        out.push(c);
    }
    out
}
