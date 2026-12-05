//! La coloration des blocs de code et des bouts de code (docs/DESIGN-CORTEX.md §7 : mots-clés, chaînes,
//! commentaires, nombres, registres), ligne par ligne, sans grammaire : ce qu'il faut pour lire un bout de code.

use std::ops::Range;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Plain,
    Keyword,
    String,
    Comment,
    Number,
    Register,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Family {
    /// l'assembleur (FASMARM, nasm, ARM) : `;` commente, le premier mot est l'instruction, x0 w0 r0 sp… sont des registres
    Asm,
    /// les langages à accolades : `//` et `/* */`
    Braces,
    /// les scripts : `#` commente
    Hash,
    /// rien de connu : chaînes et nombres seulement
    Other,
}

fn family(lang: &str) -> Family {
    match lang.trim().to_ascii_lowercase().as_str() {
        "asm" | "fasm" | "fasmarm" | "arm" | "nasm" | "s" | "armasm" | "x86asm" => Family::Asm,
        "rust" | "rs" | "c" | "h" | "cpp" | "c++" | "cc" | "cs" | "csharp" | "java" | "js" | "javascript" | "ts" | "typescript" | "go"
        | "swift" | "kotlin" | "json" | "jsonc" => Family::Braces,
        "bash" | "sh" | "shell" | "zsh" | "python" | "py" | "toml" | "yaml" | "yml" | "ini" | "powershell" | "ps1" | "make"
        | "makefile" | "cmake" | "ruby" | "rb" | "perl" | "basic" | "freebasic" | "qbasic" => Family::Hash,
        _ => Family::Other,
    }
}

const KEYWORDS: &[&str] = &[
    // Rust, C, C++, C#, Java, JS, Go
    "as", "async", "await", "break", "case", "catch", "char", "class", "const", "continue", "default", "do", "double", "else",
    "enum", "extern", "false", "float", "fn", "for", "func", "function", "if", "impl", "import", "in", "int", "let", "long",
    "loop", "match", "mod", "mut", "namespace", "new", "null", "nullptr", "package", "private", "pub", "public", "return",
    "self", "Self", "short", "signed", "sizeof", "static", "struct", "super", "switch", "this", "throw", "trait", "true",
    "try", "type", "typedef", "union", "unsafe", "unsigned", "use", "using", "var", "void", "where", "while", "include",
    "define", "u8", "u16", "u32", "u64", "usize", "i32", "i64", "f32", "f64", "bool", "str", "String", "Vec", "Option",
    "Some", "None", "Ok", "Err", "interface", "export", "from", "yield", "goto", "volatile", "inline",
    // bash, python, toml
    "then", "fi", "esac", "done", "elif", "def", "lambda", "pass", "raise", "with", "not", "and", "or", "is", "None",
    "True", "False", "echo", "local", "function", "export", "set", "unset", "source", "exit", "print", "global", "del",
    "except", "finally", "assert", "Dim", "Sub", "End", "Print", "Then", "Next",
];

fn is_word(c: char) -> bool {
    c.is_alphanumeric() || c == '_' || c == '.'
}

fn register(w: &str) -> bool {
    let w = w.to_ascii_lowercase();
    let num = |s: &str, max: u32| s.parse::<u32>().is_ok_and(|n| n <= max);
    matches!(w.as_str(), "sp" | "lr" | "pc" | "xzr" | "wzr" | "fp" | "eax" | "ebx" | "ecx" | "edx" | "esi" | "edi" | "esp" | "ebp"
        | "rax" | "rbx" | "rcx" | "rdx" | "rsi" | "rdi" | "rsp" | "rbp" | "al" | "ah" | "ax" | "bx" | "cx" | "dx")
        || w.strip_prefix('x').is_some_and(|n| num(n, 30))
        || w.strip_prefix('w').is_some_and(|n| num(n, 30))
        || (w.starts_with('r') && w.len() <= 3 && w[1..].parse::<u32>().is_ok_and(|n| n <= 15))
        || w.strip_prefix('v').is_some_and(|n| num(n, 31))
        || w.strip_prefix('q').is_some_and(|n| num(n, 31))
        || w.strip_prefix('d').is_some_and(|n| num(n, 31))
}

/// Les morceaux colorés d'une ligne de code (octets de la ligne). `in_comment` : un `/* */` ouvert par les lignes
/// d'avant ; rendu : s'il reste ouvert après cette ligne.
pub fn highlight(lang: &str, line: &str, in_comment: &mut bool) -> Vec<(Range<usize>, Kind)> {
    let fam = family(lang);
    let mut out: Vec<(Range<usize>, Kind)> = Vec::new();
    let push = |out: &mut Vec<(Range<usize>, Kind)>, r: Range<usize>, k: Kind| {
        if r.start < r.end {
            match out.last_mut() {
                Some((last, lk)) if *lk == k && last.end == r.start => last.end = r.end,
                _ => out.push((r, k)),
            }
        }
    };
    let b = line.as_bytes();
    let n = b.len();
    let mut i = 0;
    let mut first_word = true;
    if *in_comment {
        match line.find("*/") {
            Some(e) => {
                push(&mut out, 0..e + 2, Kind::Comment);
                i = e + 2;
                *in_comment = false;
            }
            None => {
                push(&mut out, 0..n, Kind::Comment);
                return out;
            }
        }
    }
    while i < n {
        let c = line[i..].chars().next().unwrap();
        let rest = &line[i..];
        // commentaires
        let comment = match fam {
            Family::Asm => c == ';' || rest.starts_with("//"),
            Family::Braces => rest.starts_with("//"),
            Family::Hash => c == '#' && (i == 0 || b[i - 1].is_ascii_whitespace()),
            Family::Other => false,
        };
        if comment {
            push(&mut out, i..n, Kind::Comment);
            break;
        }
        if fam == Family::Braces && rest.starts_with("/*") {
            match rest[2..].find("*/") {
                Some(e) => {
                    push(&mut out, i..i + e + 4, Kind::Comment);
                    i += e + 4;
                }
                None => {
                    push(&mut out, i..n, Kind::Comment);
                    *in_comment = true;
                    break;
                }
            }
            continue;
        }
        // chaînes
        if c == '"' || c == '\'' || c == '`' {
            let mut j = i + 1;
            while j < n {
                if b[j] == b'\\' {
                    j += 2;
                    continue;
                }
                if b[j] == c as u8 {
                    j += 1;
                    break;
                }
                j += 1;
            }
            let j = j.min(n);
            push(&mut out, i..j, Kind::String);
            i = j;
            continue;
        }
        // nombres (#0 en assembleur ARM)
        if c.is_ascii_digit() || (fam == Family::Asm && c == '#' && b.get(i + 1).is_some_and(|d| d.is_ascii_digit() || *d == b'-')) {
            let prev_word = i > 0 && is_word(line[..i].chars().last().unwrap());
            if !prev_word {
                let mut j = i + 1;
                while j < n && (b[j].is_ascii_alphanumeric() || b[j] == b'_' || b[j] == b'.') {
                    j += 1;
                }
                push(&mut out, i..j, Kind::Number);
                i = j;
                first_word = false;
                continue;
            }
        }
        if is_word(c) && !c.is_ascii_digit() {
            let mut j = i;
            for (k, ch) in line[i..].char_indices() {
                if !is_word(ch) {
                    break;
                }
                j = i + k + ch.len_utf8();
            }
            let w = &line[i..j];
            let kind = match fam {
                Family::Asm if first_word && !line[j..].starts_with(':') => Kind::Keyword,
                Family::Asm if register(w) => Kind::Register,
                Family::Braces | Family::Hash if KEYWORDS.contains(&w) => Kind::Keyword,
                _ => Kind::Plain,
            };
            push(&mut out, i..j, kind);
            first_word = false;
            i = j;
            continue;
        }
        push(&mut out, i..i + c.len_utf8(), Kind::Plain);
        i += c.len_utf8();
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn kinds(lang: &str, line: &str) -> Vec<(&'static str, Kind)> {
        let mut c = false;
        highlight(lang, line, &mut c)
            .into_iter()
            .filter(|(_, k)| *k != Kind::Plain)
            .map(|(r, k)| (Box::leak(line[r].to_string().into_boxed_str()) as &str, k))
            .collect()
    }

    #[test]
    fn assembler() {
        let k = kinds("fasmarm", "        cmp     x0, #0        ; le code d'erreur");
        assert_eq!(k, vec![("cmp", Kind::Keyword), ("x0", Kind::Register), ("#0", Kind::Number), ("; le code d'erreur", Kind::Comment)]);
        assert_eq!(kinds("asm", "b.lt .err")[0], ("b.lt", Kind::Keyword));
        assert!(kinds("asm", ".err:").is_empty());
    }

    #[test]
    fn braces_and_scripts() {
        let k = kinds("rust", "let s = \"x // y\"; // fin");
        assert_eq!(k, vec![("let", Kind::Keyword), ("\"x // y\"", Kind::String), ("// fin", Kind::Comment)]);
        let k = kinds("bash", "echo \"#pas un commentaire\" # oui");
        assert_eq!(k, vec![("echo", Kind::Keyword), ("\"#pas un commentaire\"", Kind::String), ("# oui", Kind::Comment)]);
        let mut open = false;
        highlight("c", "int a; /* début", &mut open);
        assert!(open);
        let r = highlight("c", "fin */ return 0;", &mut open);
        assert!(!open && r[0].1 == Kind::Comment);
    }
}
