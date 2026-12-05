//! Ce que l'IA voit (SECOND-CERVEAU.md §2.3) : le champ `ai:` d'une note, sinon celui de sa catégorie (l'en-tête de
//! son `_summary.md` ou de son `_category.md`, en remontant les dossiers), sinon celui du dossier de mémoire, sinon la
//! règle par défaut : `me/`, `domains/`, `projects/`, `skills/` sont pour l'IA, le reste (`personal/`, une catégorie nouvelle)
//! ne l'est pas. Le filtre est dans le moteur : une note que l'agent ne voit pas n'est jamais dans ce qu'on lui rend.

use crate::front::Value;

/// Qui voit une note.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Ai {
    /// tous les agents
    Yes,
    /// aucun agent
    No,
    /// seulement un modèle qui tourne sur la machine
    Local,
    /// ces agents (`claude-code`, `vibe`, `claude-acp`…)
    Agents(Vec<String>),
}

/// Qui demande.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Viewer {
    /// la personne, dans l'app ou la commande : elle voit tout
    User,
    /// un agent ; `local` : son modèle tourne sur la machine (rien ne sort)
    Agent { name: String, local: bool },
}

impl Viewer {
    pub fn agent(name: &str) -> Viewer {
        Viewer::Agent { name: name.to_string(), local: false }
    }
}

impl Ai {
    /// Le champ `ai:` d'un en-tête (`None` : absent ou vide, la note hérite).
    pub fn from_value(v: Option<&Value>) -> Option<Ai> {
        match v? {
            Value::Text(s) => Ai::from_text(s),
            Value::List(items) => {
                let items: Vec<String> = items.iter().map(|s| s.trim().to_lowercase()).filter(|s| !s.is_empty()).collect();
                if items.is_empty() {
                    None
                } else {
                    Some(Ai::Agents(items))
                }
            }
        }
    }

    pub fn from_text(s: &str) -> Option<Ai> {
        match s.trim().to_lowercase().as_str() {
            "" => None,
            "yes" | "true" | "oui" => Some(Ai::Yes),
            "no" | "false" | "non" => Some(Ai::No),
            "local" => Some(Ai::Local),
            other => Some(Ai::Agents(other.split(',').map(|s| s.trim().to_string()).filter(|s| !s.is_empty()).collect())),
        }
    }

    /// La forme gardée dans l'index : `yes`, `no`, `local`, ou `,a,b,` (cherchable par `instr`).
    pub fn encode(&self) -> String {
        match self {
            Ai::Yes => "yes".into(),
            Ai::No => "no".into(),
            Ai::Local => "local".into(),
            Ai::Agents(v) => format!(",{},", v.join(",")),
        }
    }

    pub fn decode(s: &str) -> Ai {
        match s {
            "yes" => Ai::Yes,
            "local" => Ai::Local,
            s if s.starts_with(',') => Ai::Agents(s.split(',').filter(|x| !x.is_empty()).map(String::from).collect()),
            _ => Ai::No,
        }
    }

    /// La valeur à écrire dans un en-tête.
    pub fn to_value(&self) -> Value {
        match self {
            Ai::Agents(v) => Value::List(v.clone()),
            other => Value::Text(other.encode()),
        }
    }

    pub fn allows(&self, viewer: &Viewer) -> bool {
        match (self, viewer) {
            (_, Viewer::User) => true,
            (Ai::Yes, _) => true,
            (Ai::No, _) => false,
            (Ai::Local, Viewer::Agent { local, .. }) => *local,
            (Ai::Agents(v), Viewer::Agent { name, .. }) => v.iter().any(|a| a == name),
        }
    }
}

/// La règle par défaut d'un chemin de note : `me/`, `domains/`, `projects/`, `skills/` pour l'IA ; le reste non.
pub fn default_for(path: &str) -> Ai {
    match path.split('/').next().unwrap_or("") {
        "me" | "domains" | "projects" | "skills" => Ai::Yes,
        _ => Ai::No,
    }
}

/// La condition SQL (sur la colonne `ai` de `notes`) de ce qu'un lecteur voit, et ses paramètres.
pub fn sql_filter(viewer: &Viewer) -> (String, Vec<String>) {
    match viewer {
        Viewer::User => ("1".into(), vec![]),
        Viewer::Agent { name, local } => {
            let mut cond = String::from("(n.ai = 'yes' OR instr(n.ai, ?) > 0");
            if *local {
                cond.push_str(" OR n.ai = 'local'");
            }
            cond.push(')');
            (cond, vec![format!(",{name},")])
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn who_sees_what() {
        let claude = Viewer::agent("claude-code");
        let local = Viewer::Agent { name: "llama".into(), local: true };
        assert!(Ai::Yes.allows(&claude));
        assert!(!Ai::No.allows(&claude));
        assert!(Ai::No.allows(&Viewer::User));
        assert!(!Ai::Local.allows(&claude));
        assert!(Ai::Local.allows(&local));
        let some = Ai::from_value(Some(&Value::List(vec!["Claude-Code".into(), "vibe".into()]))).unwrap();
        assert!(some.allows(&claude));
        assert!(!some.allows(&local));
        assert_eq!(Ai::decode(&some.encode()), some);
        assert_eq!(Ai::from_text("oui"), Some(Ai::Yes));
        assert_eq!(Ai::from_text(""), None);
        assert_eq!(default_for("personal/sante.md"), Ai::No);
        assert_eq!(default_for("domains/dev/x.md"), Ai::Yes);
    }
}
