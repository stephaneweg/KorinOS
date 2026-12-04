//! L'en-tête YAML d'une note (SECOND-CERVEAU.md §2.2) : un lecteur limité à ce que l'en-tête emploie, des clés à un
//! niveau dont la valeur est un texte ou une liste de textes (`[a, b]` sur la ligne, ou des lignes `- a`). L'ordre
//! des clés et les clés inconnues sont gardés : réécrire une note ne change que ce qui a changé.

/// Une valeur de l'en-tête.
#[derive(Clone, Debug, PartialEq)]
pub enum Value {
    Text(String),
    List(Vec<String>),
}

impl Value {
    /// Le texte, ou les éléments séparés par des virgules.
    pub fn as_text(&self) -> String {
        match self {
            Value::Text(s) => s.clone(),
            Value::List(v) => v.join(", "),
        }
    }

    /// La liste, ou le texte seul (vide : aucun élément).
    pub fn as_list(&self) -> Vec<String> {
        match self {
            Value::Text(s) if s.is_empty() => Vec::new(),
            Value::Text(s) => vec![s.clone()],
            Value::List(v) => v.clone(),
        }
    }
}

/// L'en-tête : des paires clé, valeur dans l'ordre du fichier.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Front {
    pub fields: Vec<(String, Value)>,
}

impl Front {
    pub fn get(&self, key: &str) -> Option<&Value> {
        self.fields.iter().find(|(k, _)| k == key).map(|(_, v)| v)
    }

    /// Le texte d'une clé (`""` si absente).
    pub fn text(&self, key: &str) -> String {
        self.get(key).map(Value::as_text).unwrap_or_default()
    }

    /// La liste d'une clé (vide si absente).
    pub fn list(&self, key: &str) -> Vec<String> {
        self.get(key).map(Value::as_list).unwrap_or_default()
    }

    pub fn has(&self, key: &str) -> bool {
        self.get(key).is_some()
    }

    /// Pose une clé : remplacée à sa place, sinon ajoutée à la fin.
    pub fn set(&mut self, key: &str, value: Value) {
        if let Some(slot) = self.fields.iter_mut().find(|(k, _)| k == key) {
            slot.1 = value;
        } else {
            self.fields.push((key.to_string(), value));
        }
    }

    pub fn set_text(&mut self, key: &str, value: &str) {
        self.set(key, Value::Text(value.to_string()));
    }

    pub fn set_list(&mut self, key: &str, value: &[String]) {
        self.set(key, Value::List(value.to_vec()));
    }

    pub fn remove(&mut self, key: &str) {
        self.fields.retain(|(k, _)| k != key);
    }

    /// Lit les lignes entre les deux `---` (sans eux).
    pub fn parse(src: &str) -> Front {
        let mut fields: Vec<(String, Value)> = Vec::new();
        let mut open_list: Option<usize> = None; // la clé dont la valeur est faite de lignes `- a`
        for raw in src.lines() {
            let line = raw.trim_end();
            if line.trim().is_empty() || line.trim_start().starts_with('#') {
                continue;
            }
            let indented = line.starts_with(' ') || line.starts_with('\t');
            let t = line.trim_start();
            if let (Some(i), true) = (open_list, t.starts_with("- ") || t == "-") {
                let item = unquote(strip_comment(t[1..].trim()));
                // la première ligne `- a` fait d'une clé sans valeur une liste
                if let Value::Text(_) = fields[i].1 {
                    fields[i].1 = Value::List(Vec::new());
                }
                if let Value::List(v) = &mut fields[i].1 {
                    if !item.is_empty() {
                        v.push(item);
                    }
                }
                continue;
            }
            if indented {
                continue; // une structure plus profonde : hors de ce que l'en-tête emploie
            }
            open_list = None;
            let Some(colon) = key_colon(t) else { continue };
            let key = t[..colon].trim().to_string();
            let rest = strip_comment(t[colon + 1..].trim());
            let value = if rest.is_empty() {
                open_list = Some(fields.len());
                Value::Text(String::new())
            } else if rest.starts_with('[') && rest.ends_with(']') {
                Value::List(split_inline(&rest[1..rest.len() - 1]))
            } else {
                Value::Text(unquote(rest))
            };
            fields.push((key, value));
        }
        Front { fields }
    }

    /// Les lignes de l'en-tête, sans les `---`.
    pub fn render(&self) -> String {
        let mut out = String::new();
        for (k, v) in &self.fields {
            out.push_str(k);
            out.push(':');
            match v {
                Value::Text(s) if s.is_empty() => {}
                Value::Text(s) => {
                    out.push(' ');
                    out.push_str(&quote(s, false));
                }
                Value::List(items) => {
                    out.push_str(" [");
                    for (i, s) in items.iter().enumerate() {
                        if i > 0 {
                            out.push_str(", ");
                        }
                        out.push_str(&quote(s, true));
                    }
                    out.push(']');
                }
            }
            out.push('\n');
        }
        out
    }
}

/// La position du `:` qui sépare la clé (une clé : lettres, chiffres, `_`, `-`).
fn key_colon(t: &str) -> Option<usize> {
    let c = t.find(':')?;
    let key = &t[..c];
    if key.is_empty() || !key.chars().all(|ch| ch.is_alphanumeric() || ch == '_' || ch == '-') {
        return None;
    }
    let after = &t[c + 1..];
    if !after.is_empty() && !after.starts_with(' ') && !after.starts_with('\t') {
        return None;
    }
    Some(c)
}

/// Retire un commentaire ` # …` hors des guillemets.
fn strip_comment(s: &str) -> &str {
    let mut quote: Option<char> = None;
    let mut prev = ' ';
    for (i, ch) in s.char_indices() {
        match quote {
            Some(q) if ch == q => quote = None,
            Some(_) => {}
            None if ch == '"' || ch == '\'' => quote = Some(ch),
            None if ch == '#' && (prev == ' ' || prev == '\t') => return s[..i].trim_end(),
            None => {}
        }
        prev = ch;
    }
    s
}

/// Les éléments d'une liste `a, "b, c", d`.
fn split_inline(s: &str) -> Vec<String> {
    let mut out = Vec::new();
    let mut cur = String::new();
    let mut quote: Option<char> = None;
    for ch in s.chars() {
        match quote {
            Some(q) if ch == q => {
                quote = None;
                cur.push(ch);
            }
            Some(_) => cur.push(ch),
            None if ch == '"' || ch == '\'' => {
                quote = Some(ch);
                cur.push(ch);
            }
            None if ch == ',' => {
                let item = unquote(cur.trim());
                if !item.is_empty() {
                    out.push(item);
                }
                cur.clear();
            }
            None => cur.push(ch),
        }
    }
    let item = unquote(cur.trim());
    if !item.is_empty() {
        out.push(item);
    }
    out
}

/// Retire les guillemets d'un texte (`"…"` : avec les échappements `\"`, `\\`, `\n` ; `'…'` : `''` pour `'`).
fn unquote(s: &str) -> String {
    let b = s.as_bytes();
    if b.len() >= 2 && b[0] == b'"' && b[b.len() - 1] == b'"' {
        let inner = &s[1..s.len() - 1];
        let mut out = String::new();
        let mut it = inner.chars();
        while let Some(c) = it.next() {
            if c == '\\' {
                match it.next() {
                    Some('n') => out.push('\n'),
                    Some('t') => out.push('\t'),
                    Some(o) => out.push(o),
                    None => out.push('\\'),
                }
            } else {
                out.push(c);
            }
        }
        out
    } else if b.len() >= 2 && b[0] == b'\'' && b[b.len() - 1] == b'\'' {
        s[1..s.len() - 1].replace("''", "'")
    } else {
        s.to_string()
    }
}

/// Met un texte entre guillemets quand YAML le lirait autrement.
fn quote(s: &str, in_list: bool) -> String {
    let first = s.chars().next().unwrap_or(' ');
    let needs = s.is_empty()
        || s != s.trim()
        || "@`!&*|>%{}[]\"',?-#".contains(first) && !(first == '-' && s.len() > 1 && !s[1..].starts_with(' '))
        || s.contains(": ")
        || s.contains(" #")
        || s.ends_with(':')
        || s.contains('\n')
        || (in_list && (s.contains(',') || s.contains(']')));
    if !needs {
        return s.to_string();
    }
    let mut out = String::from("\"");
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\t' => out.push_str("\\t"),
            _ => out.push(c),
        }
    }
    out.push('"');
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    const SAMPLE: &str = "title: Coupures Wi-Fi du Pi\ntype: note   # le genre\ndomains: [wifi, raspberry-pi]\ntags:\n  - wifi\n  - \"pi\"\nauthor: \"@user\"\nvalid: true\npaths: [HOME:/src/korin, \"C:\\\\src\\\\KorinOS\"]\nempty:\nnested:\n  deep: 1\n";

    #[test]
    fn reads_the_header() {
        let f = Front::parse(SAMPLE);
        assert_eq!(f.text("title"), "Coupures Wi-Fi du Pi");
        assert_eq!(f.text("type"), "note");
        assert_eq!(f.list("domains"), vec!["wifi", "raspberry-pi"]);
        assert_eq!(f.list("tags"), vec!["wifi", "pi"]);
        assert_eq!(f.text("author"), "@user");
        assert_eq!(f.list("paths"), vec!["HOME:/src/korin", "C:\\src\\KorinOS"]);
        assert_eq!(f.text("empty"), "");
        assert!(f.list("absent").is_empty());
    }

    #[test]
    fn writes_what_it_reads() {
        let mut f = Front::parse(SAMPLE);
        f.set_text("valid", "false");
        f.set_list("tags", &["wifi".into(), "a, b".into()]);
        let again = Front::parse(&f.render());
        assert_eq!(again.text("valid"), "false");
        assert_eq!(again.list("tags"), vec!["wifi", "a, b"]);
        assert_eq!(again.text("author"), "@user");
        assert_eq!(again.list("paths"), f.list("paths"));
        assert_eq!(again.fields[0].0, "title");
    }
}
