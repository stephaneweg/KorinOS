//! Ce qui ressemble à un secret (SECOND-CERVEAU.md §11) : le moteur refuse une proposition d'agent qui en contient,
//! et dit pourquoi. Des motifs simples, sans expressions rationnelles : clés d'API connues, clés privées, jetons,
//! mots de passe écrits en clair.

/// La raison du refus, ou `None` si rien ne ressemble à un secret.
pub fn find(text: &str) -> Option<&'static str> {
    const PREFIXES: &[(&str, usize, &str)] = &[
        ("sk-ant-", 20, "clé d'API Anthropic"),
        ("sk-proj-", 20, "clé d'API OpenAI"),
        ("sk-", 32, "clé d'API"),
        ("ghp_", 30, "jeton GitHub"),
        ("gho_", 30, "jeton GitHub"),
        ("github_pat_", 30, "jeton GitHub"),
        ("glpat-", 20, "jeton GitLab"),
        ("xoxb-", 20, "jeton Slack"),
        ("xoxp-", 20, "jeton Slack"),
        ("AKIA", 16, "clé d'accès AWS"),
        ("AIza", 35, "clé d'API Google"),
        ("hf_", 30, "jeton Hugging Face"),
    ];
    if text.contains("-----BEGIN") && text.contains("PRIVATE KEY") {
        return Some("clé privée");
    }
    for word in text.split(|c: char| c.is_whitespace() || "\"'`,;()<>[]{}=".contains(c)) {
        for (p, min, why) in PREFIXES {
            if let Some(rest) = word.strip_prefix(p) {
                let n = rest.chars().take_while(|c| c.is_ascii_alphanumeric() || *c == '-' || *c == '_').count();
                if n >= *min {
                    return Some(why);
                }
            }
        }
        if word.len() > 20 && word.starts_with("eyJ") && word.matches('.').count() == 2 {
            return Some("jeton JWT");
        }
    }
    for line in text.lines() {
        let l = line.to_lowercase();
        for key in ["password", "passwd", "mot de passe", "mot_de_passe", "api_key", "apikey", "secret", "token"] {
            let Some(i) = l.find(key) else { continue };
            let after = l[i + key.len()..].trim_start();
            let Some(value) = after.strip_prefix([':', '=']) else { continue };
            let value = value.trim().trim_matches(['"', '\'', '`']);
            // une valeur d'un seul mot, assez longue, avec des chiffres ou des signes : pas une phrase ni un exemple
            if value.len() >= 8
                && !value.contains(' ')
                && !value.starts_with('<')
                && !value.starts_with('$')
                && !value.contains("...")
                && !value.contains('…')
                && value.chars().any(|c| c.is_ascii_digit() || "!@#%^&*+/_-".contains(c))
            {
                return Some("mot de passe ou secret en clair");
            }
        }
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn spots_secrets() {
        assert_eq!(find("export ANTHROPIC_API_KEY=sk-ant-api03-abcdefghijklmnopqrstuvwxyz0123"), Some("clé d'API Anthropic"));
        assert_eq!(find("-----BEGIN OPENSSH PRIVATE KEY-----\nabc"), Some("clé privée"));
        assert_eq!(find("token: ghp_abcdefghijklmnopqrstuvwxyz0123456789"), Some("jeton GitHub"));
        assert_eq!(find("password = Hunter2!secret"), Some("mot de passe ou secret en clair"));
        assert_eq!(find("AKIAIOSFODNN7EXAMPLE"), Some("clé d'accès AWS"));
    }

    #[test]
    fn leaves_prose_alone() {
        assert_eq!(find("Le mot de passe est dans le coffre (keyvault)."), None);
        assert_eq!(find("password: <votre mot de passe>"), None);
        assert_eq!(find("api_key = $ANTHROPIC_API_KEY"), None);
        assert_eq!(find("Le risque : une tâche sk-ancienne. Les tokens coûtent."), None);
        assert_eq!(find("secret: voir la note du coffre"), None);
    }
}
