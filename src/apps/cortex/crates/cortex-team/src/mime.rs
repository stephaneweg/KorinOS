//! Le texte d'un courrier (.eml) : la partie en texte, sinon celle en HTML sans ses balises, et le nom des pièces jointes.
//! Rien n'est chargé ni ouvert.

/// (le texte, les pièces jointes)
pub fn text_of(raw: &[u8]) -> (String, Vec<String>) {
    let mut found = Found::default();
    walk(raw, 0, &mut found);
    let text = match (found.plain, found.html) {
        (Some(t), _) => t,
        (None, Some(h)) => strip_html(&h),
        _ => "(aucun texte)".into(),
    };
    (text, found.files)
}

#[derive(Default)]
struct Found {
    plain: Option<String>,
    html: Option<String>,
    files: Vec<String>,
}

/// Les en-têtes (dépliés) et le corps.
fn split(raw: &[u8]) -> (Vec<(String, String)>, &[u8]) {
    let (mut heads, mut i): (Vec<(String, String)>, usize) = (Vec::new(), 0);
    while i < raw.len() {
        let end = raw[i..].iter().position(|b| *b == b'\n').map_or(raw.len(), |n| i + n + 1);
        let l = String::from_utf8_lossy(&raw[i..end]);
        let l = l.trim_end_matches(['\r', '\n']);
        i = end;
        if l.is_empty() {
            break;
        }
        if l.starts_with([' ', '\t']) {
            if let Some(h) = heads.last_mut() {
                h.1.push(' ');
                h.1.push_str(l.trim());
            }
        } else if let Some((k, v)) = l.split_once(':') {
            heads.push((k.trim().to_lowercase(), v.trim().to_string()));
        }
    }
    (heads, &raw[i..])
}

fn param(v: &str, name: &str) -> Option<String> {
    v.split(';').skip(1).find_map(|p| {
        let (k, x) = p.split_once('=')?;
        k.trim().trim_end_matches('*').eq_ignore_ascii_case(name).then(|| x.trim().trim_matches('"').to_string())
    })
}

fn walk(raw: &[u8], depth: usize, out: &mut Found) {
    let (heads, body) = split(raw);
    let head = |k: &str| heads.iter().find(|(n, _)| n == k).map(|(_, v)| v.clone()).unwrap_or_default();
    let ct = head("content-type");
    let kind = ct.split(';').next().unwrap_or("").trim().to_lowercase();
    let disp = head("content-disposition");
    if let (true, Some(b), true) = (kind.starts_with("multipart/"), param(&ct, "boundary"), depth < 8) {
        for p in parts(body, &b) {
            walk(p, depth + 1, out);
        }
        return;
    }
    if let Some(n) = param(&disp, "filename").or_else(|| param(&ct, "name")) {
        out.files.push(words(&n));
        return;
    }
    if disp.to_lowercase().starts_with("attachment") || !(kind.is_empty() || kind == "text/plain" || kind == "text/html") {
        if !kind.starts_with("text/") {
            out.files.push(format!("({kind})"));
        }
        return;
    }
    let bytes = match head("content-transfer-encoding").to_lowercase().as_str() {
        "base64" => base64(body),
        "quoted-printable" => quoted(body, false),
        _ => body.to_vec(),
    };
    let text = decode(&bytes, &param(&ct, "charset").unwrap_or_default());
    let slot = if kind == "text/html" { &mut out.html } else { &mut out.plain };
    if slot.is_none() && !text.trim().is_empty() {
        *slot = Some(text.replace("\r\n", "\n"));
    }
}

fn parts<'a>(body: &'a [u8], boundary: &str) -> Vec<&'a [u8]> {
    let mark = format!("--{boundary}");
    let (mut out, mut start, mut i) = (Vec::new(), None, 0);
    while i < body.len() {
        let end = body[i..].iter().position(|b| *b == b'\n').map_or(body.len(), |n| i + n + 1);
        if body[i..end].starts_with(mark.as_bytes()) {
            if let Some(s) = start {
                out.push(&body[s..i]);
            }
            if body[i..end].starts_with(format!("{mark}--").as_bytes()) {
                return out;
            }
            start = Some(end);
        }
        i = end;
    }
    if let Some(s) = start {
        out.push(&body[s..]);
    }
    out
}

fn base64(s: &[u8]) -> Vec<u8> {
    let (mut out, mut acc, mut bits) = (Vec::new(), 0u32, 0);
    for c in s {
        let v = match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' | b'-' => 62,
            b'/' | b'_' => 63,
            _ => continue,
        };
        acc = acc << 6 | u32::from(v);
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push((acc >> bits) as u8);
        }
    }
    out
}

fn quoted(s: &[u8], word: bool) -> Vec<u8> {
    let hex = |b: Option<&u8>| b.and_then(|b| (*b as char).to_digit(16));
    let (mut out, mut i) = (Vec::new(), 0);
    while i < s.len() {
        match s[i] {
            b'=' => match (hex(s.get(i + 1)), hex(s.get(i + 2))) {
                (Some(a), Some(b)) => {
                    out.push((a * 16 + b) as u8);
                    i += 2;
                }
                // (une fin de ligne douce)
                _ if s.get(i + 1) == Some(&b'\n') => i += 1,
                _ if s.get(i + 1) == Some(&b'\r') => i += 2,
                _ => out.push(b'='),
            },
            b'_' if word => out.push(b' '),
            c => out.push(c),
        }
        i += 1;
    }
    out
}

fn decode(b: &[u8], charset: &str) -> String {
    if let Ok(t) = std::str::from_utf8(b) {
        return t.to_string();
    }
    if charset.to_lowercase().starts_with("utf-8") {
        return String::from_utf8_lossy(b).into_owned();
    }
    // windows-1252 (et latin-1, latin-9 : presque les mêmes)
    const HIGH: [char; 32] = [
        '€', ' ', '‚', 'ƒ', '„', '…', '†', '‡', 'ˆ', '‰', 'Š', '‹', 'Œ', ' ', 'Ž', ' ', ' ', '‘', '’', '“', '”', '•', '–', '—', '˜', '™', 'š', '›', 'œ', ' ', 'ž', 'Ÿ',
    ];
    b.iter().map(|c| if (0x80..0xa0).contains(c) { HIGH[usize::from(c - 0x80)] } else { *c as char }).collect()
}

/// Les mots codés d'un en-tête (`=?utf-8?B?…?=`).
pub fn words(s: &str) -> String {
    let (mut out, mut rest, mut coded) = (String::new(), s, false);
    while let Some(i) = rest.find("=?") {
        let mut p = rest[i + 2..].splitn(4, '?');
        let (Some(cs), Some(enc), Some(data), Some(tail)) = (p.next(), p.next(), p.next(), p.next()) else { break };
        let Some(tail) = tail.strip_prefix('=') else { break };
        // (l'espace entre deux mots codés ne compte pas)
        if !(coded && rest[..i].trim().is_empty()) {
            out.push_str(&rest[..i]);
        }
        let b = if enc.eq_ignore_ascii_case("b") { base64(data.as_bytes()) } else { quoted(data.as_bytes(), true) };
        out.push_str(&decode(&b, cs));
        rest = tail;
        coded = true;
    }
    out.push_str(rest);
    out
}

fn strip_html(h: &str) -> String {
    let mut out = String::new();
    let mut rest = h;
    while let Some(i) = rest.find('<') {
        out.push_str(&rest[..i]);
        rest = &rest[i..];
        let low = rest.get(..12.min(rest.len())).unwrap_or("").to_lowercase();
        let skip = ["script", "style", "head", "title"].iter().find(|t| low.starts_with(&format!("<{t}")) && !low.starts_with("<header"));
        let end = match skip {
            Some(t) => {
                let close = format!("</{t}");
                rest.to_ascii_lowercase().find(&close).and_then(|j| rest[j..].find('>').map(|k| j + k + 1))
            }
            None if low.starts_with("<!--") => rest.find("-->").map(|j| j + 3),
            None => rest.find('>').map(|j| j + 1),
        };
        if ["<br", "<p", "</p", "<div", "</div", "<tr", "<li", "<h"].iter().any(|t| low.starts_with(t)) {
            out.push('\n');
        }
        rest = end.map_or("", |e| &rest[e..]);
    }
    out.push_str(rest);
    let named = [("&nbsp;", " "), ("&lt;", "<"), ("&gt;", ">"), ("&quot;", "\""), ("&#39;", "'"), ("&apos;", "'"), ("&euro;", "€"), ("&eacute;", "é"), ("&egrave;", "è"), ("&agrave;", "à"), ("&amp;", "&")];
    let text = named.iter().fold(out, |t, (a, b)| t.replace(a, b));
    let mut lines: Vec<String> = text.lines().map(|l| l.split_whitespace().collect::<Vec<_>>().join(" ")).collect();
    lines.dedup_by(|a, b| a.is_empty() && b.is_empty());
    lines.join("\n")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mails() {
        assert_eq!(words("=?iso-8859-1?Q?Caf=E9_cr=E8me?= =?utf-8?B?IOKCrA==?= fin"), "Café crème € fin");
        assert_eq!(words("=?cassé"), "=?cassé");
        let (t, f) = text_of(b"Content-Type: text/html; charset=windows-1252\r\n\r\n<head><title>x</title></head><style>a{}</style><p>Prix&nbsp;: 5 \x80</p><div>Fin &amp; suite</div>");
        assert_eq!(t.trim(), "Prix : 5 €\n\nFin & suite");
        assert!(f.is_empty());
        let (t, _) = text_of(b"Subject: x\n\nsimple");
        assert_eq!(t, "simple");
        text_of(b"");
        text_of(b"Content-Type: multipart/mixed; boundary=a\n\n--a\n--a\n<");
    }
}
