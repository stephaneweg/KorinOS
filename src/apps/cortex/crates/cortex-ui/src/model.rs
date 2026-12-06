//! Ce que l'app tire de l'index pour se dessiner : l'arbre des catégories (les dossiers de mémoire vus comme un
//! seul, §2.1), les comptes du rail, les bouts de code, et les dates en clair.

use std::collections::BTreeMap;

use cortex_core::date;
use cortex_core::Meta;

/// Les racines de l'arbre, dans l'ordre du rail.
pub const ROOTS: &[(&str, &str)] = &[("me", "Moi"), ("domains", "Domaines"), ("projects", "Projets"), ("personal", "Personnel"), ("skills", "Compétences")];

/// Une catégorie (un sous-dossier, tous dossiers de mémoire réunis).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Cat {
    /// le chemin relatif (`domains/dev/fasmarm`)
    pub path: String,
    /// ce qu'on en montre (le dossier, ou le titre du résumé d'un projet)
    pub label: String,
    /// les notes dessous, sous-catégories comprises
    pub count: usize,
    pub children: Vec<Cat>,
    /// les notes de la catégorie elle-même (sans `_summary.md` ni `_category.md`)
    pub notes: Vec<Meta>,
    /// son résumé (`_summary.md`), dans le premier dossier qui en a un
    pub summary: Option<Meta>,
}

impl Cat {
    pub fn find(&self, path: &str) -> Option<&Cat> {
        if self.path == path {
            return Some(self);
        }
        self.children.iter().find_map(|c| if path == c.path || path.starts_with(&format!("{}/", c.path)) { c.find(path) } else { None })
    }

    /// Le nom de la catégorie (le dernier morceau du chemin).
    pub fn name(&self) -> &str {
        self.path.rsplit('/').next().unwrap_or(&self.path)
    }
}

/// Ce qui n'est pas une note qu'on range : la boîte des propositions, les fichiers joints.
pub fn hidden(path: &str) -> bool {
    path.starts_with("inbox/") || path.starts_with("attachments/")
}

pub fn is_summary(path: &str) -> bool {
    path == "_summary.md" || path.ends_with("/_summary.md") || path == "_category.md" || path.ends_with("/_category.md")
}

/// L'arbre de toutes les notes : une racine par entrée de `ROOTS` (même vide), puis « Autres » pour le reste.
pub fn tree(notes: &[Meta]) -> Vec<Cat> {
    #[derive(Default)]
    struct Node {
        children: BTreeMap<String, Node>,
        notes: Vec<Meta>,
        summary: Option<Meta>,
    }
    let mut root = Node::default();
    for m in notes {
        if hidden(&m.path) || !m.path.contains('/') {
            continue;
        }
        let (dir, _file) = m.path.rsplit_once('/').unwrap();
        let mut node = &mut root;
        for part in dir.split('/') {
            node = node.children.entry(part.to_string()).or_default();
        }
        if is_summary(&m.path) {
            if node.summary.is_none() || m.path.ends_with("_summary.md") {
                node.summary = Some(m.clone());
            }
        } else {
            node.notes.push(m.clone());
        }
    }
    fn build(path: String, n: Node, top: &str) -> Cat {
        let mut children: Vec<Cat> = n.children.into_iter().map(|(k, v)| build(format!("{path}/{k}"), v, top)).collect();
        let mut notes = n.notes;
        notes.sort_by_key(|a| a.title.to_lowercase());
        let count = notes.len() + children.iter().map(|c| c.count).sum::<usize>() + usize::from(n.summary.is_some() && top == "projects" && path.matches('/').count() == 1);
        // un projet se montre par le titre de son résumé ; une catégorie par son dossier
        let name = path.rsplit('/').next().unwrap_or(&path).to_string();
        let label = match (&n.summary, top) {
            (Some(s), "projects") if path.matches('/').count() == 1 && !s.title.is_empty() => s.title.clone(),
            _ => name,
        };
        children.sort_by_key(|a| a.label.to_lowercase());
        Cat { path, label, count, children, notes, summary: n.summary }
    }
    let mut out = Vec::new();
    for (key, label) in ROOTS {
        let n = root.children.remove(*key).unwrap_or_default();
        let mut c = build((*key).to_string(), n, key);
        c.label = (*label).to_string();
        out.push(c);
    }
    if !root.children.is_empty() {
        let mut others = Cat { path: String::new(), label: "Autres".into(), ..Default::default() };
        for (k, v) in std::mem::take(&mut root.children) {
            let c = build(k.clone(), v, &k);
            others.count += c.count;
            others.children.push(c);
        }
        out.push(others);
    }
    out
}

/// Les bouts de code, rangés par langage (les langages dans l'ordre de leur nombre de bouts).
pub fn snippets(notes: &[Meta]) -> Vec<(String, Vec<Meta>)> {
    let mut by: BTreeMap<String, Vec<Meta>> = BTreeMap::new();
    for m in notes.iter().filter(|m| m.kind == "snippet" && !hidden(&m.path)) {
        let lang = if m.lang.is_empty() { "texte".to_string() } else { m.lang.to_lowercase() };
        by.entry(lang).or_default().push(m.clone());
    }
    let mut v: Vec<(String, Vec<Meta>)> = by.into_iter().collect();
    for (_, l) in &mut v {
        l.sort_by_key(|a| a.title.to_lowercase());
    }
    v.sort_by(|a, b| b.1.len().cmp(&a.1.len()).then(a.0.cmp(&b.0)));
    v
}

const MONTHS: [&str; 12] = ["janv.", "févr.", "mars", "avr.", "mai", "juin", "juil.", "août", "sept.", "oct.", "nov.", "déc."];

/// Une date ISO en clair : « 21 nov. 2026 » (`year`), ou « aujourd'hui », « hier », « 21 nov. ».
pub fn day(iso: &str, year: bool) -> String {
    let Some(d) = date::parse(iso.get(..10).unwrap_or(iso)) else { return iso.to_string() };
    let today = date::today();
    let (y, m, dd) = date::civil_from_days(d);
    if !year {
        if d == today {
            return "aujourd'hui".into();
        }
        if d == today - 1 {
            return "hier".into();
        }
        let (ty, _, _) = date::civil_from_days(today);
        if ty == y {
            return format!("{dd} {}", MONTHS[(m - 1) as usize]);
        }
    }
    format!("{dd} {} {y}", MONTHS[(m - 1) as usize])
}

/// L'auteur en clair (`@user` : moi).
pub fn author(a: &str) -> String {
    match a {
        "" | "@user" => "moi".into(),
        "claude-code" => "Claude Code".into(),
        "vibe" => "Vibe".into(),
        "claude-acp" => "claude-acp".into(),
        "openai" => "Compatible OpenAI".into(),
        "mai" => "MAI".into(),
        a => a.trim_start_matches('@').to_string(),
    }
}

/// Le genre en clair.
pub fn kind(k: &str) -> String {
    match k {
        "" | "note" => "Note".into(),
        "summary" => "Résumé".into(),
        "decision" => "Décision".into(),
        "procedure" => "Procédure".into(),
        "snippet" => "Bout de code".into(),
        "pitfall" => "Piège".into(),
        "skill" => "Compétence".into(),
        "journal" => "Journal".into(),
        "profile" => "Profil".into(),
        k => {
            let mut c = k.chars();
            c.next().map(|f| f.to_uppercase().collect::<String>() + c.as_str()).unwrap_or_default()
        }
    }
}

/// Les genres proposés dans les propriétés.
pub const KINDS: &[&str] = &["note", "summary", "decision", "procedure", "pitfall", "snippet", "journal", "profile", "skill"];

/// Le dossier d'une note (`domains/dev/fasmarm/pieges.md` : `domains/dev/fasmarm`).
pub fn dir_of(path: &str) -> &str {
    path.rsplit_once('/').map(|(d, _)| d).unwrap_or("")
}

/// Le chemin d'une catégorie en clair (« Domaines › dev › fasmarm »).
pub fn crumbs(dir: &str) -> Vec<(String, String)> {
    let mut out = Vec::new();
    let mut acc = String::new();
    for (i, part) in dir.split('/').filter(|p| !p.is_empty()).enumerate() {
        if !acc.is_empty() {
            acc.push('/');
        }
        acc.push_str(part);
        let label = if i == 0 { ROOTS.iter().find(|(k, _)| *k == part).map_or(part.to_string(), |(_, l)| l.to_string()) } else { part.to_string() };
        out.push((acc.clone(), label));
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn meta(folder: &str, path: &str, title: &str, kind: &str) -> Meta {
        Meta {
            folder: folder.into(),
            path: path.into(),
            title: title.into(),
            kind: kind.into(),
            author: String::new(),
            updated: "2026-11-21".into(),
            valid: true,
            ai: "yes".into(),
            lang: if kind == "snippet" { "fasmarm".into() } else { String::new() },
            conflict_of: String::new(),
        }
    }

    #[test]
    fn the_tree() {
        let notes = vec![
            meta("perso", "domains/dev/fasmarm/pieges.md", "Pièges FASMARM", "pitfall"),
            meta("perso", "domains/dev/fasmarm/_summary.md", "fasmarm", "summary"),
            meta("equipe", "domains/dev/rust/egui.md", "egui", "note"),
            meta("perso", "projects/korin/_summary.md", "Korin OS", "summary"),
            meta("perso", "projects/korin/wifi.md", "Wi-Fi", "note"),
            meta("perso", "inbox/2026-12-05-x.md", "x", "note"),
            meta("perso", "me/profile.md", "Profil", "profile"),
            meta("perso", "divers/a.md", "A", "note"),
            meta("perso", "domains/dev/fasmarm/sys.md", "Appel système", "snippet"),
        ];
        let t = tree(&notes);
        assert_eq!(t.iter().map(|c| c.label.as_str()).collect::<Vec<_>>(), ["Moi", "Domaines", "Projets", "Personnel", "Compétences", "Autres"]);
        let dom = &t[1];
        assert_eq!(dom.count, 3);
        let fas = dom.find("domains/dev/fasmarm").unwrap();
        assert_eq!(fas.notes.len(), 2);
        assert!(fas.summary.is_some());
        assert_eq!(dom.find("domains/dev/rust").unwrap().notes[0].folder, "equipe");
        // un projet : le titre de son résumé, qui compte comme une de ses notes
        assert_eq!(t[2].children[0].label, "Korin OS");
        assert_eq!(t[2].children[0].count, 2);
        assert_eq!(snippets(&notes)[0].0, "fasmarm");
        assert_eq!(crumbs("domains/dev")[0].1, "Domaines");
    }

    #[test]
    fn dates() {
        assert_eq!(day("2026-11-21", true), "21 nov. 2026");
        assert_eq!(day(&date::iso(date::today()), false), "aujourd'hui");
        assert_eq!(author("@user"), "moi");
        assert_eq!(kind("decision"), "Décision");
    }
}
