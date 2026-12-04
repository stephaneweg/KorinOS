//! Les étiquettes et leurs synonymes (SECOND-CERVEAU.md §2.4) : `tags.md` à la racine d'un dossier de mémoire, une
//! ligne par groupe (`raspberry-pi: pi, rpi`) ; le premier mot est la forme rangée, celle que l'index garde.

use std::collections::HashMap;

/// Les groupes de synonymes de tous les dossiers.
#[derive(Clone, Debug, Default)]
pub struct Synonyms {
    /// forme rangée -> ses synonymes
    pub groups: Vec<(String, Vec<String>)>,
    canon: HashMap<String, String>,
}

impl Synonyms {
    /// Ajoute les groupes d'un `tags.md` (lignes `forme: a, b` ou `- forme: a, b` ; le reste est ignoré).
    pub fn add_file(&mut self, text: &str) {
        let mut in_code = false;
        for line in text.lines() {
            let t = line.trim();
            if t.starts_with("```") || t.starts_with("~~~") {
                in_code = !in_code;
                continue;
            }
            if in_code || t.starts_with('#') {
                continue;
            }
            let t = t.trim_start_matches(['-', '*', ' ']);
            let Some((head, rest)) = t.split_once(':') else { continue };
            let head = norm(head);
            if head.is_empty() || head.contains(' ') {
                continue;
            }
            let others: Vec<String> = rest.split(',').map(norm).filter(|s| !s.is_empty() && *s != head).collect();
            self.add(&head, &others);
        }
    }

    fn add(&mut self, head: &str, others: &[String]) {
        // un mot déjà rangé ailleurs garde sa forme : le premier fichier l'emporte
        let head = self.canon.get(head).cloned().unwrap_or_else(|| head.to_string());
        self.canon.entry(head.clone()).or_insert_with(|| head.clone());
        let idx = match self.groups.iter().position(|(h, _)| *h == head) {
            Some(i) => i,
            None => {
                self.groups.push((head.clone(), Vec::new()));
                self.groups.len() - 1
            }
        };
        for o in others {
            if self.canon.contains_key(o) {
                continue;
            }
            self.canon.insert(o.clone(), head.clone());
            self.groups[idx].1.push(o.clone());
        }
    }

    /// La forme rangée d'une étiquette (sans `#`, en minuscules).
    pub fn canonical(&self, tag: &str) -> String {
        let t = norm(tag);
        self.canon.get(&t).cloned().unwrap_or(t)
    }

    /// Les formes rangées, sans doublon, dans l'ordre.
    pub fn canonical_all(&self, tags: &[String]) -> Vec<String> {
        let mut out: Vec<String> = Vec::new();
        for t in tags {
            let c = self.canonical(t);
            if !c.is_empty() && !out.contains(&c) {
                out.push(c);
            }
        }
        out
    }

    /// Les synonymes d'une forme rangée.
    pub fn synonyms_of(&self, canonical: &str) -> &[String] {
        self.groups.iter().find(|(h, _)| h == canonical).map(|(_, v)| v.as_slice()).unwrap_or(&[])
    }
}

/// Une étiquette sous sa forme d'écriture : sans `#`, sans espaces autour, en minuscules.
pub fn norm(s: &str) -> String {
    s.trim().trim_start_matches('#').trim().to_lowercase()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn groups() {
        let mut s = Synonyms::default();
        s.add_file("# Étiquettes\n\nraspberry-pi: pi, RPi\n- wifi: wlan, wi-fi\nnot a group\n```\nx: y\n```\n");
        s.add_file("pi: raspberry\n");
        assert_eq!(s.canonical("#RPI"), "raspberry-pi");
        assert_eq!(s.canonical("raspberry"), "raspberry-pi");
        assert_eq!(s.canonical("wlan"), "wifi");
        assert_eq!(s.canonical("x"), "x");
        assert_eq!(s.canonical_all(&["pi".into(), "rpi".into(), "abi".into()]), vec!["raspberry-pi", "abi"]);
        assert_eq!(s.synonyms_of("raspberry-pi"), &["pi".to_string(), "rpi".into(), "raspberry".into()]);
    }
}
