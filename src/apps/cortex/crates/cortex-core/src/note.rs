//! Une note (SECOND-CERVEAU.md §2.2) : un fichier Markdown avec un en-tête YAML facultatif. Ce module la lit et
//! l'écrit, et en tire ce que l'index garde : le titre, les sections, les liens `[[…]]`, les étiquettes `#…` du texte,
//! les blocs de code (le code d'un `type: snippet`).

use crate::front::Front;

/// Une note lue : l'en-tête et le texte qui le suit.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Note {
    pub front: Front,
    pub body: String,
}

/// Une section : un titre Markdown et l'étendue de son texte dans `body` (octets), titre compris, jusqu'au titre
/// suivant de même niveau ou plus haut.
#[derive(Clone, Debug, PartialEq)]
pub struct Section {
    pub level: u8,
    pub heading: String,
    pub start: usize,
    pub len: usize,
}

/// Un lien vers une autre note : `[[cible]]`, `[[cible|texte]]`, `[[cible#section]]`, `![[cible]]`.
#[derive(Clone, Debug, PartialEq)]
pub struct Link {
    /// La cible telle qu'écrite, sans `#section` ni `|texte` (`domains/wifi/broadcom`, `broadcom`, `perso:me/profile`).
    pub target: String,
    pub section: Option<String>,
}

/// Un bloc de code entouré de ``` ou de ~~~.
#[derive(Clone, Debug, PartialEq)]
pub struct CodeBlock {
    pub lang: String,
    pub code: String,
}

impl Note {
    /// Lit le texte d'un fichier : l'en-tête est entre une première ligne `---` et la ligne `---` suivante.
    pub fn parse(text: &str) -> Note {
        let text = text.strip_prefix('\u{feff}').unwrap_or(text);
        let mut lines = text.split_inclusive('\n');
        if let Some(first) = lines.next() {
            if first.trim_end() == "---" {
                let mut pos = first.len();
                for line in lines {
                    if line.trim_end() == "---" || line.trim_end() == "..." {
                        let front = Front::parse(&text[first.len()..pos]);
                        let body = &text[pos + line.len()..];
                        return Note { front, body: body.to_string() };
                    }
                    pos += line.len();
                }
            }
        }
        Note { front: Front::default(), body: text.to_string() }
    }

    /// Le texte du fichier.
    pub fn render(&self) -> String {
        if self.front.fields.is_empty() {
            return self.body.clone();
        }
        let mut out = String::from("---\n");
        out.push_str(&self.front.render());
        out.push_str("---\n");
        out.push_str(&self.body);
        out
    }

    /// Le titre : celui de l'en-tête, sinon le premier titre `# …`, sinon le nom du fichier sans `.md`.
    pub fn title(&self, file_stem: &str) -> String {
        let t = self.front.text("title");
        if !t.trim().is_empty() {
            return t.trim().to_string();
        }
        for s in sections(&self.body) {
            if s.level == 1 {
                return s.heading;
            }
        }
        file_stem.to_string()
    }

    pub fn sections(&self) -> Vec<Section> {
        sections(&self.body)
    }

    pub fn links(&self) -> Vec<Link> {
        links(&self.body)
    }

    /// Les étiquettes : celles de l'en-tête puis les `#mot` du texte, sans `#`, en minuscules, sans doublon.
    pub fn tags(&self) -> Vec<String> {
        let mut out: Vec<String> = Vec::new();
        for t in self.front.list("tags").into_iter().chain(inline_tags(&self.body)) {
            let t = t.trim().trim_start_matches('#').to_lowercase();
            if !t.is_empty() && !out.contains(&t) {
                out.push(t);
            }
        }
        out
    }

    /// Le texte d'une section dont le titre ressemble à `wanted` (casse et accents ignorés).
    pub fn section_text(&self, wanted: &str) -> Option<&str> {
        let w = fold(wanted);
        let all = self.sections();
        let s = all.iter().find(|s| fold(&s.heading) == w).or_else(|| all.iter().find(|s| fold(&s.heading).contains(&w)))?;
        Some(&self.body[s.start..s.start + s.len])
    }
}

/// Minuscules sans accents, pour comparer des titres.
pub fn fold(s: &str) -> String {
    s.trim()
        .chars()
        .flat_map(char::to_lowercase)
        .map(|c| match c {
            'à' | 'â' | 'ä' | 'á' | 'ã' | 'å' => 'a',
            'é' | 'è' | 'ê' | 'ë' => 'e',
            'î' | 'ï' | 'í' | 'ì' => 'i',
            'ô' | 'ö' | 'ó' | 'ò' | 'õ' => 'o',
            'û' | 'ü' | 'ù' | 'ú' => 'u',
            'ç' => 'c',
            'ÿ' => 'y',
            'ñ' => 'n',
            'œ' => 'o',
            'æ' => 'a',
            c => c,
        })
        .collect()
}

/// Parcourt les lignes du texte avec leur position et si elles sont dans un bloc de code.
fn lines_outside_code(body: &str) -> Vec<(usize, &str, bool)> {
    let mut out = Vec::new();
    let mut pos = 0;
    let mut fence: Option<(char, usize)> = None;
    for line in body.split_inclusive('\n') {
        let t = line.trim_start();
        let marker = t.chars().next().filter(|c| *c == '`' || *c == '~');
        let run = marker.map(|m| t.chars().take_while(|c| *c == m).count()).unwrap_or(0);
        let in_code;
        match fence {
            Some((m, n)) => {
                in_code = true;
                if marker == Some(m) && run >= n && t.trim_end().chars().all(|c| c == m) {
                    fence = None;
                }
            }
            None if run >= 3 => {
                fence = Some((marker.unwrap(), run));
                in_code = true;
            }
            None => in_code = false,
        }
        out.push((pos, line, in_code));
        pos += line.len();
    }
    out
}

/// Les sections du texte.
pub fn sections(body: &str) -> Vec<Section> {
    let mut heads: Vec<(u8, String, usize)> = Vec::new();
    for (pos, line, in_code) in lines_outside_code(body) {
        if in_code {
            continue;
        }
        let t = line.trim_end();
        let level = t.chars().take_while(|c| *c == '#').count();
        if (1..=6).contains(&level) && t[level..].starts_with(' ') {
            let heading = t[level..].trim().trim_end_matches('#').trim().to_string();
            heads.push((level as u8, heading, pos));
        }
    }
    let mut out = Vec::new();
    for (i, (level, heading, start)) in heads.iter().enumerate() {
        let end = heads[i + 1..].iter().find(|(l, _, _)| l <= level).map(|(_, _, p)| *p).unwrap_or(body.len());
        out.push(Section { level: *level, heading: heading.clone(), start: *start, len: end - start });
    }
    out
}

/// Une ligne sans son code en ligne (`…` remplacé par des espaces).
fn without_inline_code(line: &str) -> String {
    let mut out = String::with_capacity(line.len());
    let mut in_tick = false;
    for c in line.chars() {
        if c == '`' {
            in_tick = !in_tick;
            out.push(' ');
        } else if in_tick {
            out.push(' ');
        } else {
            out.push(c);
        }
    }
    out
}

/// Les liens `[[…]]` du texte, hors des blocs de code et du code en ligne.
pub fn links(body: &str) -> Vec<Link> {
    let mut out: Vec<Link> = Vec::new();
    for (_, line, in_code) in lines_outside_code(body) {
        if in_code {
            continue;
        }
        let plain = without_inline_code(line);
        let mut rest = plain.as_str();
        while let Some(i) = rest.find("[[") {
            let after = &rest[i + 2..];
            let Some(j) = after.find("]]") else { break };
            let inner = &after[..j];
            let inner = inner.split('|').next().unwrap_or("");
            let (target, section) = match inner.split_once('#') {
                Some((t, s)) => (t.trim(), Some(s.trim().to_string())),
                None => (inner.trim(), None),
            };
            let target = target.trim_end_matches(".md").to_string();
            if !target.is_empty() && !out.iter().any(|l| l.target == target && l.section == section) {
                out.push(Link { target, section });
            }
            rest = &after[j + 2..];
        }
    }
    out
}

/// Les `#étiquette` du texte : hors des blocs de code et du code en ligne, pas un titre, pas une couleur ou un numéro.
pub fn inline_tags(body: &str) -> Vec<String> {
    let mut out: Vec<String> = Vec::new();
    for (_, line, in_code) in lines_outside_code(body) {
        if in_code {
            continue;
        }
        let mut in_tick = false;
        let chars: Vec<(usize, char)> = line.char_indices().collect();
        for (k, &(i, c)) in chars.iter().enumerate() {
            if c == '`' {
                in_tick = !in_tick;
                continue;
            }
            if c != '#' || in_tick {
                continue;
            }
            let prev = if k == 0 { ' ' } else { chars[k - 1].1 };
            if !(prev.is_whitespace() || prev == '(' || prev == ',') {
                continue;
            }
            let tag: String = line[i + 1..]
                .chars()
                .take_while(|c| c.is_alphanumeric() || *c == '-' || *c == '_' || *c == '/')
                .collect();
            let tag = tag.trim_end_matches('/').to_string();
            // un titre (« # Titre ») n'a pas de mot collé ; une étiquette n'est pas faite que de chiffres ; ni une
            // couleur (#6a56e8, #fff) ni une directive du C (#if, #define)
            let hex = matches!(tag.len(), 3 | 4 | 6 | 8) && tag.chars().all(|c| c.is_ascii_hexdigit());
            const CPP: &[&str] = &["if", "ifdef", "ifndef", "elif", "else", "endif", "define", "undef", "include", "pragma", "error", "line"];
            if tag.is_empty() || tag.chars().all(|c| c.is_ascii_digit()) || hex || CPP.contains(&tag.as_str()) {
                continue;
            }
            let tag = tag.to_lowercase();
            if !out.contains(&tag) {
                out.push(tag);
            }
        }
    }
    out
}

/// Les blocs de code du texte.
pub fn code_blocks(body: &str) -> Vec<CodeBlock> {
    let mut out = Vec::new();
    let mut cur: Option<(char, usize, String, String)> = None;
    for line in body.split_inclusive('\n') {
        let t = line.trim_start();
        let marker = t.chars().next().filter(|c| *c == '`' || *c == '~');
        let run = marker.map(|m| t.chars().take_while(|c| *c == m).count()).unwrap_or(0);
        match &mut cur {
            Some((m, n, lang, code)) => {
                if marker == Some(*m) && run >= *n && t.trim_end().chars().all(|c| c == *m) {
                    out.push(CodeBlock { lang: std::mem::take(lang), code: std::mem::take(code) });
                    cur = None;
                } else {
                    code.push_str(line);
                }
            }
            None if run >= 3 => {
                let m = marker.unwrap();
                let lang = t[run * m.len_utf8()..].split_whitespace().next().unwrap_or("").to_string();
                cur = Some((m, run, lang, String::new()));
            }
            None => {}
        }
    }
    out
}

/// Un nom de fichier tiré d'un titre : minuscules sans accents, des `-` entre les mots, 60 caractères au plus.
pub fn slug(title: &str) -> String {
    let mut out = String::new();
    for c in fold(title).chars() {
        if c.is_alphanumeric() {
            out.push(c);
        } else if !out.ends_with('-') && !out.is_empty() {
            out.push('-');
        }
        if out.len() >= 60 {
            break;
        }
    }
    let out = out.trim_end_matches('-').to_string();
    if out.is_empty() {
        "note".to_string()
    } else {
        out
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const NOTE: &str = "---\ntitle: Pièges FASMARM\ntags: [fasmarm, abi]\n---\n# Pièges\n\nIntro #asm et #ABI, pas # titre ni #123, #fff, #define, `[[x]]`.\n\n## Tailles\n\n`dw` = 32 bits, `#pas-une-etiquette`.\n\n```asm\n; # pas un titre\nmov x0, #1\n```\n\n### Détail\n\nVoir [[domains/dev/fasmarm/abi|l'ABI]] et [[broadcom#Sondes]], ![[schema.md]].\n\n## Appels\n\nPar `sys SYS_xxx`.\n";

    #[test]
    fn header_and_body() {
        let n = Note::parse(NOTE);
        assert_eq!(n.title("x"), "Pièges FASMARM");
        assert!(n.body.starts_with("# Pièges"));
        assert_eq!(Note::parse(&n.render()), n);
        let plain = Note::parse("# Juste un titre\ntexte\n");
        assert_eq!(plain.title("fichier"), "Juste un titre");
        assert_eq!(Note::parse("rien").title("fichier"), "fichier");
        assert_eq!(Note::parse("---\npas fermé\n").body, "---\npas fermé\n");
    }

    #[test]
    fn sections_links_tags_code() {
        let n = Note::parse(NOTE);
        let s = n.sections();
        let names: Vec<&str> = s.iter().map(|s| s.heading.as_str()).collect();
        assert_eq!(names, vec!["Pièges", "Tailles", "Détail", "Appels"]);
        let tailles = n.section_text("tailles").unwrap();
        assert!(tailles.contains("Détail") && !tailles.contains("Appels"));
        assert!(n.section_text("DETAIL").unwrap().starts_with("### Détail"));
        let l = n.links();
        assert_eq!(l.len(), 3);
        assert_eq!(l[0].target, "domains/dev/fasmarm/abi");
        assert_eq!(l[1], Link { target: "broadcom".into(), section: Some("Sondes".into()) });
        assert_eq!(l[2].target, "schema");
        assert_eq!(n.tags(), vec!["fasmarm", "abi", "asm"]);
        let c = code_blocks(&n.body);
        assert_eq!(c.len(), 1);
        assert_eq!(c[0].lang, "asm");
        assert!(c[0].code.starts_with("; # pas un titre"));
        assert_eq!(slug("Coupures Wi-Fi du Pi !"), "coupures-wi-fi-du-pi");
        assert_eq!(slug("???"), "note");
    }
}
