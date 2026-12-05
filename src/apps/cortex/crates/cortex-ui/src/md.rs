//! Le Markdown d'une note mis en forme pour l'éditeur-lecteur (docs/DESIGN-CORTEX.md §8 bis) : un `LayoutJob` d'egui
//! sur le texte tel quel (le `TextEdit` garde le fichier octet pour octet), plus ce qu'il faut dessiner autour
//! (puces, fonds des blocs de code, barres des citations, cases, filets) et les liens cliquables.
//!
//! - **Aperçu en direct** : tout est mis en forme, sauf les lignes du curseur, qui montrent leurs marques ; ailleurs
//!   les marques (`**`, `#`, `[[`, `` ` ``…) sont réduites à rien et transparentes, celles d'une liste gardent leur
//!   place (la puce est dessinée dessus).
//! - **Lecture** : pareil, sans curseur.
//! - **Source** : le texte brut en chasse fixe, les marques en couleur.

use std::ops::Range;

use egui::text::{LayoutJob, TextFormat};
use egui::{Color32, FontId, Stroke};

use crate::code::{self, Kind};
use crate::theme::{self, Tokens};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Mode {
    Live,
    Reading,
    Source,
}

/// Ce qu'un lien vise.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Target {
    /// `[[note]]` (le texte avant `|` et `#`)
    Note(String),
    Url(String),
    Tag(String),
}

/// Ce qui est dessiné autour du texte ; les positions sont des indices de caractères du texte.
#[derive(Clone, Debug, PartialEq)]
pub enum Deco {
    /// la puce d'une ligne de liste, sur sa marque (`ordered` : la marque reste visible)
    Bullet { at: usize },
    /// une case à cocher, sur `[ ]`
    Task { at: usize, done: bool, byte: usize },
    /// le fond d'un bloc de code, de sa première à sa dernière ligne
    CodeBlock { first: usize, last: usize },
    /// la barre d'une citation ou d'un encadré
    Quote { first: usize, last: usize, callout: bool },
    /// un filet (`---`)
    Rule { at: usize },
}

#[derive(Clone, Debug, Default)]
pub struct Layout {
    pub decos: Vec<Deco>,
    /// les liens : leur étendue (indices de caractères) et leur cible
    pub links: Vec<(Range<usize>, Target)>,
}

/// Un style de texte d'une ligne de prose.
#[derive(Clone, Copy, Debug, PartialEq)]
enum Inline {
    Plain,
    Bold,
    Italic,
    Code,
    Strike,
    Link,
    Tag,
    /// une marque : cachée hors de la ligne du curseur
    Mark,
}

struct Builder<'a> {
    t: &'a Tokens,
    text: &'a str,
    job: LayoutJob,
    out: Layout,
    /// l'indice de caractère de chaque octet de début de ligne (les positions des décors)
    char_base: usize,
    byte_base: usize,
}

impl Builder<'_> {
    /// L'indice de caractère de l'octet `b` (b ≥ byte_base, dans la ligne en cours).
    fn ci(&self, b: usize) -> usize {
        self.char_base + self.text[self.byte_base..b].chars().count()
    }

    fn push(&mut self, r: Range<usize>, f: TextFormat) {
        if r.start < r.end {
            self.job.append(&self.text[r], 0.0, f);
        }
    }
}

fn fmt(font: FontId, color: Color32, line: f32) -> TextFormat {
    TextFormat { font_id: font, color, line_height: Some(line), ..Default::default() }
}

/// Une marque cachée : rien, sans couleur (le texte reste dans le fichier et sous le curseur).
fn hidden() -> TextFormat {
    TextFormat { font_id: FontId::proportional(0.5), color: Color32::TRANSPARENT, line_height: Some(0.5), ..Default::default() }
}

/// Le niveau d'un titre (`## Titre` : 2) et la longueur de sa marque.
fn heading(line: &str) -> Option<(usize, usize)> {
    let n = line.bytes().take_while(|&b| b == b'#').count();
    if (1..=6).contains(&n) && line[n..].starts_with(' ') {
        Some((n, n + 1))
    } else {
        None
    }
}

/// Une ligne de liste : (longueur du retrait, de la marque avec son espace, de la case `[ ] ` ; ordonnée, cochée).
fn list_item(line: &str) -> Option<(usize, usize, usize, bool, bool)> {
    let indent = line.len() - line.trim_start_matches([' ', '\t']).len();
    let rest = &line[indent..];
    let (mark, ordered) = if rest.starts_with("- ") || rest.starts_with("* ") || rest.starts_with("+ ") {
        (2, false)
    } else {
        let d = rest.bytes().take_while(|b| b.is_ascii_digit()).count();
        if d > 0 && d < 10 && (rest[d..].starts_with(". ") || rest[d..].starts_with(") ")) {
            (d + 2, true)
        } else {
            return None;
        }
    };
    let after = &rest[mark..];
    let (task, done) = if after.starts_with("[ ] ") {
        (4, false)
    } else if after.starts_with("[x] ") || after.starts_with("[X] ") {
        (4, true)
    } else {
        (0, false)
    };
    Some((indent, mark, task, ordered, done))
}

fn rule(line: &str) -> bool {
    let s: String = line.chars().filter(|c| !c.is_whitespace()).collect();
    s.len() >= 3 && (s.chars().all(|c| c == '-') || s.chars().all(|c| c == '*') || s.chars().all(|c| c == '_'))
}

fn fence(line: &str) -> Option<&str> {
    let s = line.trim_start();
    if s.starts_with("```") || s.starts_with("~~~") {
        Some(s[3..].trim())
    } else {
        None
    }
}

/// Les morceaux d'une ligne de prose : (étendue en octets de la ligne, style, cible d'un lien).
fn inline(line: &str) -> Vec<(Range<usize>, Inline, Option<Target>)> {
    let mut out: Vec<(Range<usize>, Inline, Option<Target>)> = Vec::new();
    let b = line.as_bytes();
    let n = b.len();
    let mut i = 0;
    let mut plain = 0;
    let flush = |out: &mut Vec<(Range<usize>, Inline, Option<Target>)>, from: usize, to: usize| {
        if from < to {
            out.push((from..to, Inline::Plain, None));
        }
    };
    let word_start = |i: usize| i == 0 || !(b[i - 1].is_ascii_alphanumeric() || b[i - 1] == b'_' || b[i - 1] >= 0x80);
    while i < n {
        let rest = &line[i..];
        // `code`
        if rest.starts_with('`') {
            let ticks = rest.bytes().take_while(|&c| c == b'`').count();
            let close = "`".repeat(ticks);
            if let Some(e) = rest[ticks..].find(&close) {
                flush(&mut out, plain, i);
                out.push((i..i + ticks, Inline::Mark, None));
                out.push((i + ticks..i + ticks + e, Inline::Code, None));
                out.push((i + ticks + e..i + 2 * ticks + e, Inline::Mark, None));
                i += 2 * ticks + e;
                plain = i;
                continue;
            }
        }
        // [[note|texte]] et ![[note]]
        let embed = rest.starts_with("![[");
        if rest.starts_with("[[") || embed {
            let open = if embed { 3 } else { 2 };
            if let Some(e) = rest[open..].find("]]") {
                let inner = &rest[open..open + e];
                if !inner.is_empty() && !inner.contains('[') {
                    flush(&mut out, plain, i);
                    let target = inner.split(['|', '#']).next().unwrap_or("").trim().to_string();
                    let start = i + open;
                    match inner.find('|') {
                        Some(p) => {
                            out.push((i..start + p + 1, Inline::Mark, None));
                            out.push((start + p + 1..start + e, Inline::Link, Some(Target::Note(target))));
                        }
                        None => {
                            out.push((i..start, Inline::Mark, None));
                            out.push((start..start + e, Inline::Link, Some(Target::Note(target))));
                        }
                    }
                    out.push((start + e..start + e + 2, Inline::Mark, None));
                    i = start + e + 2;
                    plain = i;
                    continue;
                }
            }
        }
        // [texte](adresse)
        if rest.starts_with('[') {
            if let Some(e) = rest.find("](") {
                if let Some(c) = rest[e + 2..].find(')') {
                    let label = &rest[1..e];
                    let url = &rest[e + 2..e + 2 + c];
                    if !label.is_empty() && !label.contains(']') && !url.contains(' ') {
                        flush(&mut out, plain, i);
                        out.push((i..i + 1, Inline::Mark, None));
                        out.push((i + 1..i + e, Inline::Link, Some(Target::Url(url.to_string()))));
                        out.push((i + e..i + e + 3 + c, Inline::Mark, None));
                        i += e + 3 + c;
                        plain = i;
                        continue;
                    }
                }
            }
        }
        // adresses nues
        if (rest.starts_with("https://") || rest.starts_with("http://")) && word_start(i) {
            let e = rest.find(|c: char| c.is_whitespace() || c == ')' || c == '>').unwrap_or(rest.len());
            let e = e - rest[..e].chars().rev().take_while(|c| matches!(c, '.' | ',' | ';' | ':')).count();
            flush(&mut out, plain, i);
            out.push((i..i + e, Inline::Link, Some(Target::Url(rest[..e].to_string()))));
            i += e;
            plain = i;
            continue;
        }
        // #étiquette
        if rest.starts_with('#') && word_start(i) {
            let tag: String = rest[1..].chars().take_while(|c| c.is_alphanumeric() || matches!(c, '-' | '_' | '/')).collect();
            if tag.chars().next().is_some_and(|c| c.is_alphabetic()) {
                flush(&mut out, plain, i);
                let e = 1 + tag.len();
                out.push((i..i + e, Inline::Tag, Some(Target::Tag(tag))));
                i += e;
                plain = i;
                continue;
            }
        }
        // **gras**, __gras__, ~~barré~~
        let mut matched = false;
        for (m, style) in [("**", Inline::Bold), ("__", Inline::Bold), ("~~", Inline::Strike)] {
            if rest.starts_with(m) && rest.len() > 4 && !rest[2..].starts_with(' ') && (m != "__" || word_start(i)) {
                if let Some(e) = rest[2..].find(m) {
                    if e > 0 && !rest[2..2 + e].ends_with(' ') {
                        flush(&mut out, plain, i);
                        out.push((i..i + 2, Inline::Mark, None));
                        out.push((i + 2..i + 2 + e, style, None));
                        out.push((i + 2 + e..i + 4 + e, Inline::Mark, None));
                        i += 4 + e;
                        plain = i;
                        matched = true;
                        break;
                    }
                }
            }
        }
        if matched {
            continue;
        }
        // *italique*, _italique_
        let rest = &line[i..];
        if (rest.starts_with('*') || (rest.starts_with('_') && word_start(i))) && rest.len() > 2 && !rest[1..].starts_with([' ', '*', '_']) {
            let m = &rest[..1];
            if let Some(e) = rest[1..].find(m) {
                let end_ok = m != "_" || !rest[1 + e + 1..].starts_with(|c: char| c.is_alphanumeric());
                if e > 0 && !rest[1..1 + e].ends_with(' ') && end_ok {
                    flush(&mut out, plain, i);
                    out.push((i..i + 1, Inline::Mark, None));
                    out.push((i + 1..i + 1 + e, Inline::Italic, None));
                    out.push((i + 1 + e..i + 2 + e, Inline::Mark, None));
                    i += 2 + e;
                    plain = i;
                    continue;
                }
            }
        }
        i += rest.chars().next().map_or(1, char::len_utf8);
    }
    flush(&mut out, plain, n);
    out
}

/// La mise en forme de `text`. `active` : les octets des lignes du curseur (aperçu en direct), où les marques se
/// montrent.
pub fn layout(text: &str, active: Option<Range<usize>>, mode: Mode, t: &Tokens, wrap: f32) -> (LayoutJob, Layout) {
    let mut bld = Builder { t, text, job: LayoutJob::default(), out: Layout::default(), char_base: 0, byte_base: 0 };
    bld.job.wrap.max_width = wrap;
    if mode == Mode::Source {
        source(&mut bld);
        return (bld.job, bld.out);
    }
    let shows = |r: &Range<usize>| active.as_ref().is_some_and(|a| r.start <= a.end && a.start <= r.end);
    let prose = theme::PROSE_LINE;
    let mut code: Option<(String, usize, usize, bool)> = None; // (langue, premier caractère, ligne de début (octet), commentaire ouvert)
    let mut quote: Option<(usize, usize, bool)> = None;
    let mut pos = 0;
    let lines: Vec<&str> = text.split_inclusive('\n').collect();
    for (li, raw) in lines.iter().enumerate() {
        let line = raw.strip_suffix('\n').unwrap_or(raw);
        let lr = pos..pos + line.len();
        bld.byte_base = pos;
        let nl = pos + line.len()..pos + raw.len();
        let on = shows(&lr);
        let first_char = bld.char_base;
        // les citations finissent à la première ligne qui n'en est pas une
        if quote.is_some() && !line.trim_start().starts_with('>') {
            let (f, l, c) = quote.take().unwrap();
            bld.out.decos.push(Deco::Quote { first: f, last: l, callout: c });
        }
        if let Some((lang, start_char, start_byte, mut open)) = code.take() {
            if fence(line).is_some() {
                // la fin du bloc : les marques se montrent si le curseur est dans le bloc
                let block_on = shows(&(start_byte..lr.end));
                let f = if block_on { fmt(theme::mono(theme::CODE), t.text3, 20.0) } else { hidden() };
                bld.push(lr.clone(), f.clone());
                bld.push(nl.clone(), if block_on { fmt(theme::mono(theme::CODE), t.text3, 20.0) } else { hidden() });
                bld.out.decos.push(Deco::CodeBlock { first: start_char, last: first_char });
            } else {
                for (r, k) in code::highlight(&lang, line, &mut open) {
                    let color = match k {
                        Kind::Plain => t.text1,
                        Kind::Keyword => t.code.keyword,
                        Kind::String => t.code.string,
                        Kind::Comment => t.code.comment,
                        Kind::Number => t.code.number,
                        Kind::Register => t.code.register,
                    };
                    bld.push(pos + r.start..pos + r.end, fmt(theme::mono(theme::CODE), color, 20.0));
                }
                bld.push(nl.clone(), fmt(theme::mono(theme::CODE), t.text1, 20.0));
                code = Some((lang, start_char, start_byte, open));
                if li + 1 == lines.len() {
                    bld.out.decos.push(Deco::CodeBlock { first: start_char, last: first_char });
                }
            }
            bld.char_base += raw.chars().count();
            pos += raw.len();
            continue;
        }
        if let Some(lang) = fence(line) {
            // le début d'un bloc : sa ligne se montre si le curseur est dans le bloc (on ne le sait qu'à la fin :
            // les lignes du curseur suffisent ici)
            let end = text[pos..].find("\n```").or_else(|| text[pos..].find("\n~~~")).map_or(text.len(), |e| pos + e + 4);
            let block_on = shows(&(pos..end));
            let f = if block_on { fmt(theme::mono(theme::CODE), t.text3, 20.0) } else { hidden() };
            bld.push(lr.clone(), f.clone());
            bld.push(nl.clone(), f);
            code = Some((lang.to_string(), first_char, pos, false));
            if li + 1 == lines.len() {
                bld.out.decos.push(Deco::CodeBlock { first: first_char, last: first_char });
            }
            bld.char_base += raw.chars().count();
            pos += raw.len();
            continue;
        }
        // un titre
        if let Some((level, mark)) = heading(line) {
            let (size, lh) = match level {
                1 => (theme::H1, 38.0),
                2 => (theme::H2, 32.0),
                _ => (theme::H3, 28.0),
            };
            bld.push(pos..pos + mark, if on { fmt(theme::bold(size), t.text3, lh) } else { hidden() });
            prose_line(&mut bld, line, pos + mark, on, theme::bold(size), t.text1, lh);
            bld.push(nl.clone(), fmt(theme::bold(size), t.text1, lh));
        } else if rule(line) && !line.trim().is_empty() {
            bld.push(lr.clone(), if on { fmt(theme::body(theme::PROSE), t.text3, prose) } else { fmt(theme::body(theme::PROSE), Color32::TRANSPARENT, prose) });
            bld.push(nl.clone(), fmt(theme::body(theme::PROSE), t.text1, prose));
            if !on {
                bld.out.decos.push(Deco::Rule { at: first_char });
            }
        } else if line.trim_start().starts_with('>') {
            let indent = line.len() - line.trim_start().len();
            let mut m = indent + 1;
            if line[m..].starts_with(' ') {
                m += 1;
            }
            let body = &line[m..];
            let callout = body.starts_with("[!") && body.contains(']');
            bld.push(pos..pos + m, if on { fmt(theme::body(theme::PROSE), t.text3, prose) } else { hidden() });
            if callout {
                let e = body.find(']').unwrap() + 1;
                // le titre de l'encadré : sans titre écrit, son type (`NOTE`) se montre, sans `[!` ni `]` (le texte de
                // la galerie doit rester celui du fichier : on ne peut rien y ajouter)
                let rest = &body[e..];
                if rest.trim().is_empty() && !on {
                    let k = pos + m..pos + m + e;
                    bld.push(k.start..k.start + 2, hidden());
                    bld.push(k.start + 2..k.end - 1, fmt(theme::bold(theme::SMALL), t.accent_text, prose));
                    bld.push(k.end - 1..k.end, hidden());
                } else {
                    bld.push(pos + m..pos + m + e, if on { fmt(theme::body(theme::PROSE), t.text3, prose) } else { hidden() });
                }
                prose_line(&mut bld, line, pos + m + e, on, theme::bold(theme::PROSE), t.accent_text, prose);
            } else {
                prose_line(&mut bld, line, pos + m, on, theme::body(theme::PROSE), t.text2, prose);
            }
            bld.push(nl.clone(), fmt(theme::body(theme::PROSE), t.text1, prose));
            match &mut quote {
                Some((_, l, _)) => *l = first_char,
                None => quote = Some((first_char, first_char, callout)),
            }
        } else if let Some((indent, mark, task, ordered, done)) = list_item(line) {
            bld.push(pos..pos + indent, fmt(theme::body(theme::PROSE), t.text1, prose));
            let mr = pos + indent..pos + indent + mark;
            if ordered || on {
                bld.push(mr.clone(), fmt(theme::body(theme::PROSE), if on { t.text3 } else { t.text2 }, prose));
            } else {
                // la marque garde sa place, la puce est dessinée dessus
                bld.push(mr.clone(), fmt(theme::body(theme::PROSE), Color32::TRANSPARENT, prose));
                let at = bld.ci(mr.start);
                bld.out.decos.push(Deco::Bullet { at });
            }
            let text_start = mr.end + task;
            if task > 0 {
                let tr = mr.end..text_start;
                if on {
                    bld.push(tr, fmt(theme::body(theme::PROSE), t.text3, prose));
                } else {
                    bld.push(tr.clone(), fmt(theme::body(theme::PROSE), Color32::TRANSPARENT, prose));
                    let at = bld.ci(tr.start);
                    bld.out.decos.push(Deco::Task { at, done, byte: tr.start });
                }
            }
            let color = if done { t.text3 } else { t.text1 };
            prose_line(&mut bld, line, text_start, on, theme::body(theme::PROSE), color, prose);
            bld.push(nl.clone(), fmt(theme::body(theme::PROSE), t.text1, prose));
        } else if line.trim_start().starts_with('|') {
            // un tableau : en chasse fixe, les colonnes restent alignées
            bld.push(lr.clone(), fmt(theme::mono(theme::CODE), t.text1, 22.0));
            bld.push(nl.clone(), fmt(theme::mono(theme::CODE), t.text1, 22.0));
        } else {
            prose_line(&mut bld, line, pos, on, theme::body(theme::PROSE), t.text1, prose);
            bld.push(nl.clone(), fmt(theme::body(theme::PROSE), t.text1, prose));
        }
        bld.char_base += raw.chars().count();
        pos += raw.len();
    }
    if let Some((f, l, c)) = quote {
        bld.out.decos.push(Deco::Quote { first: f, last: l, callout: c });
    }
    if text.is_empty() {
        bld.job.append("", 0.0, fmt(theme::body(theme::PROSE), t.text1, prose));
    }
    (bld.job, bld.out)
}

/// Le texte d'une ligne de prose à partir de `from` (octet du texte) : les styles et les marques.
fn prose_line(b: &mut Builder, line: &str, from: usize, on: bool, base: FontId, color: Color32, lh: f32) {
    let start = b.byte_base;
    let t = *b.t;
    let local = &line[from - start..];
    for (r, style, target) in inline(local) {
        let abs = from + r.start..from + r.end;
        let mut f = fmt(base.clone(), color, lh);
        match style {
            Inline::Plain => {}
            Inline::Bold => f.font_id = theme::bold(base.size),
            Inline::Italic => f.italics = true,
            Inline::Strike => {
                f.strikethrough = Stroke::new(1.0, t.text2);
                f.color = t.text2;
            }
            Inline::Code => {
                f.font_id = theme::mono(base.size - 2.0);
                f.background = t.sunken;
                f.color = t.text1;
            }
            Inline::Link => {
                f.color = t.accent_text;
                f.underline = Stroke::new(1.0, t.accent_text.gamma_multiply(0.5));
            }
            Inline::Tag => {
                f.color = t.accent_text;
                f.background = t.accent_light;
            }
            Inline::Mark => {
                if on {
                    f.color = t.text3;
                } else {
                    f = hidden();
                }
            }
        }
        if let Some(tg) = target {
            let a = b.ci(abs.start);
            let z = b.ci(abs.end);
            b.out.links.push((a..z, tg));
        }
        b.push(abs, f);
    }
}

/// Le mode Source : chasse fixe, les marques en couleur.
fn source(b: &mut Builder) {
    let t = *b.t;
    let text = b.text;
    let mut pos = 0;
    let mut in_front = text.starts_with("---\n");
    for (n, raw) in text.split_inclusive('\n').enumerate() {
        let line = raw.trim_end_matches('\n');
        let color = if in_front {
            if n > 0 && line == "---" {
                in_front = false;
            }
            t.text2
        } else if heading(line).is_some() {
            t.accent_text
        } else if fence(line).is_some() {
            t.text3
        } else {
            t.text1
        };
        b.push(pos..pos + raw.len(), fmt(theme::mono(theme::CODE + 1.0), color, 22.0));
        pos += raw.len();
    }
    if text.is_empty() {
        b.job.append("", 0.0, fmt(theme::mono(theme::CODE + 1.0), t.text1, 22.0));
    }
}

/// Les octets des lignes qui touchent `[a, b]` (les lignes du curseur ou de la sélection).
pub fn lines_of(text: &str, a: usize, b: usize) -> Range<usize> {
    let (a, b) = (a.min(b).min(text.len()), a.max(b).min(text.len()));
    let start = text[..a].rfind('\n').map_or(0, |i| i + 1);
    let end = text[b..].find('\n').map_or(text.len(), |i| b + i);
    start..end
}

/// L'octet du caractère d'indice `ci`.
pub fn byte_of(text: &str, ci: usize) -> usize {
    text.char_indices().nth(ci).map_or(text.len(), |(b, _)| b)
}

/// Le nombre de mots d'un texte (la barre d'état).
pub fn words(text: &str) -> usize {
    text.split(|c: char| c.is_whitespace() || matches!(c, '#' | '*' | '`' | '[' | ']' | '|' | '>'))
        .filter(|w| w.chars().any(char::is_alphanumeric))
        .count()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn styles(line: &str) -> Vec<(String, Inline)> {
        inline(line).into_iter().map(|(r, s, _)| (line[r].to_string(), s)).collect()
    }

    #[test]
    fn inline_marks() {
        let s = styles("**dw** = 32 bits, `dd` et [[Tables des kits]] #asm");
        assert_eq!(s[0], ("**".into(), Inline::Mark));
        assert_eq!(s[1], ("dw".into(), Inline::Bold));
        assert!(s.contains(&("dd".into(), Inline::Code)));
        assert!(s.contains(&("Tables des kits".into(), Inline::Link)));
        assert!(s.contains(&("#asm".into(), Inline::Tag)));
        let s = styles("voir [[Note|le texte]] et [Korin](https://x.org/a) ou https://y.org.");
        assert!(s.contains(&("le texte".into(), Inline::Link)));
        assert!(s.contains(&("[[Note|".into(), Inline::Mark)));
        assert!(s.contains(&("Korin".into(), Inline::Link)));
        assert!(s.contains(&("https://y.org".into(), Inline::Link)));
        // pas d'italique dans un mot ni d'étiquette au milieu d'un mot
        assert!(styles("snake_case_name et C#").iter().all(|(_, s)| *s == Inline::Plain));
        assert_eq!(styles("*un* mot")[1], ("un".into(), Inline::Italic));
        assert_eq!(styles("~~non~~")[1], ("non".into(), Inline::Strike));
    }

    #[test]
    fn link_targets() {
        let l = inline("[[Pièges FASMARM#Tailles|tailles]]");
        let targets: Vec<Target> = l.into_iter().filter_map(|(_, _, t)| t).collect();
        assert_eq!(targets, vec![Target::Note("Pièges FASMARM".into())]);
    }

    #[test]
    fn blocks_and_decos() {
        let t = Tokens::givre();
        let text = "# Titre\n\n- un\n- [x] fait\n\n```asm\nmov x0, #1\n```\n> [!NOTE]\n> dedans\n\n---\n";
        let (job, lay) = layout(text, None, Mode::Live, &t, 600.0);
        assert_eq!(job.text, text, "le texte reste tel quel");
        assert!(lay.decos.iter().any(|d| matches!(d, Deco::Bullet { .. })));
        assert!(lay.decos.iter().any(|d| matches!(d, Deco::Task { done: true, .. })));
        assert!(lay.decos.iter().any(|d| matches!(d, Deco::CodeBlock { .. })));
        assert!(lay.decos.iter().any(|d| matches!(d, Deco::Quote { callout: true, .. })));
        assert!(lay.decos.iter().any(|d| matches!(d, Deco::Rule { .. })));
        // hors du curseur, la marque du titre est cachée ; sur sa ligne, elle se montre
        let first = &job.sections[0];
        assert_eq!(first.format.color, Color32::TRANSPARENT);
        let (job, _) = layout(text, Some(0..7), Mode::Live, &t, 600.0);
        assert_ne!(job.sections[0].format.color, Color32::TRANSPARENT);
    }

    #[test]
    fn source_and_lines() {
        let t = Tokens::onyx_noir();
        let (job, lay) = layout("---\ntitle: x\n---\n# a\n", None, Mode::Source, &t, 500.0);
        assert_eq!(job.text, "---\ntitle: x\n---\n# a\n");
        assert!(lay.decos.is_empty());
        assert_eq!(lines_of("ab\ncd\nef", 4, 4), 3..5);
        assert_eq!(byte_of("éa", 1), 2);
        assert_eq!(words("# Titre\n\nUn **mot** et `deux`"), 5);
    }
}
