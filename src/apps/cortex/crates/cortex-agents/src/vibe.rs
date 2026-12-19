//! Les modèles de Vibe et ses points d'accès compatibles OpenAI : les mêmes fichiers que `vibe-account`
//! (tools/vibe/vibe_account.py) et que lit vibe-acp, dans `$VIBE_HOME` :
//!   - `config.toml` : un point d'accès est un `[[providers]]` (`api_style = "openai"`, `backend = "generic"`), ses
//!     modèles des `[[models]]` (nom, fournisseur, alias), le modèle des séances `active_model` ;
//!   - `.env` (mode 600) : la clé, `NOM_API_KEY='...'`, jamais montrée.
//!
//! `config.toml` est relu et récrit en entier, comme le font Vibe et vibe-account : les autres réglages sont gardés,
//! pas les commentaires. Pour une séance, le modèle choisi passe par `VIBE_ACTIVE_MODEL` (config.toml n'est pas touché).

use std::path::{Path, PathBuf};

use crate::prep::System;

/// Mistral, que Vibe connaît sans `[[providers]]`.
const MISTRAL: &str = "https://api.mistral.ai/v1";

/// Un modèle déclaré.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Model {
    /// ce qu'on donne à `active_model` / `VIBE_ACTIVE_MODEL`
    pub alias: String,
    /// le nom chez le fournisseur
    pub name: String,
    pub provider: String,
    /// l'adresse du fournisseur (`…/v1`)
    pub api_base: String,
}

/// Un fournisseur déclaré.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Provider {
    pub name: String,
    pub api_base: String,
    pub key_env: String,
    /// sa clé est posée (`.env` ou l'environnement)
    pub has_key: bool,
}

/// Ce que dit `config.toml`.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Config {
    pub providers: Vec<Provider>,
    pub models: Vec<Model>,
    pub active: Option<String>,
}

impl Config {
    /// Le modèle d'un alias (ou celui des séances).
    pub fn model(&self, alias: Option<&str>) -> Option<&Model> {
        let a = alias.or(self.active.as_deref())?;
        self.models.iter().find(|m| m.alias == a)
    }

    /// Le fournisseur d'un modèle (son alias ; `None` : celui des séances, Mistral s'il n'y en a pas).
    pub fn provider(&self, alias: Option<&str>) -> Option<&Provider> {
        let name = match self.model(alias) {
            Some(m) => m.provider.as_str(),
            None if alias.is_none() => "mistral",
            None => return None,
        };
        self.providers.iter().find(|p| p.name == name)
    }

    /// Le fournisseur d'un modèle quand sa clé manque (pas pour un serveur de cette machine, qui n'en demande pas).
    pub fn missing_key(&self, alias: Option<&str>) -> Option<&Provider> {
        self.provider(alias).filter(|p| !p.has_key && !p.key_env.is_empty() && recipient(&p.api_base) != "cette machine")
    }

    /// Ces clés sont posées ailleurs (le coffre à secrets de Cortex).
    pub fn have_keys(&mut self, vars: &[String]) {
        for p in &mut self.providers {
            p.has_key |= vars.contains(&p.key_env);
        }
    }

    /// À qui part ce qu'on envoie avec ce modèle : l'hôte du point d'accès (Mistral AI par défaut).
    pub fn recipient(&self, alias: Option<&str>) -> String {
        match self.model(alias) {
            Some(m) => recipient(&m.api_base),
            None => "Mistral AI".into(),
        }
    }
}

/// Le dossier du compte : `VIBE_HOME`, sinon ~/.local/vibe sous Korin (acp_home de libacp), ~/.vibe ailleurs (Vibe).
pub fn home(sys: &System) -> PathBuf {
    if let Some(v) = sys.vars.get("VIBE_HOME").filter(|v| !v.is_empty()) {
        return PathBuf::from(v);
    }
    if sys.korin {
        let base = if sys.home.as_os_str().len() > 1 { sys.home.clone() } else { PathBuf::new() };
        return sys.root.join(base.strip_prefix("/").unwrap_or(&base)).join(".local").join("vibe");
    }
    sys.home.join(".vibe")
}

/// L'hôte d'une adresse (`https://api.example.com:8443/v1` : `api.example.com`) ; Mistral AI pour celle de Mistral ;
/// « cette machine » pour localhost.
pub fn recipient(api_base: &str) -> String {
    if api_base.trim_end_matches('/') == MISTRAL {
        return "Mistral AI".into();
    }
    let name = host(api_base);
    if matches!(name.as_str(), "localhost" | "127.0.0.1" | "::1") {
        return "cette machine".into();
    }
    name
}

/// L'hôte d'une adresse, sans port ni utilisateur.
fn host(api_base: &str) -> String {
    let rest = api_base.split_once("://").map(|(_, r)| r).unwrap_or(api_base);
    let host = rest.split(['/', '?']).next().unwrap_or("");
    let host = host.rsplit_once('@').map(|(_, h)| h).unwrap_or(host);
    let name = if host.starts_with('[') { host.split(']').next().unwrap_or(host).trim_start_matches('[') } else { host.split(':').next().unwrap_or(host) };
    name.to_string()
}

/// Les clés posées dans `.env` (leurs noms seulement servent ici).
fn env_keys(home: &Path) -> Vec<(String, String)> {
    let Ok(text) = std::fs::read_to_string(home.join(".env")) else { return Vec::new() };
    text.lines()
        .filter_map(|l| {
            let l = l.trim();
            if l.starts_with('#') {
                return None;
            }
            let (k, v) = l.split_once('=')?;
            let k = k.trim().trim_start_matches("export ").trim();
            let v = v.trim().trim_matches(['\'', '"']);
            Some((k.to_string(), v.to_string()))
        })
        .collect()
}

/// La clé d'une variable dans `.env` seulement.
pub fn env_key(home: &Path, var: &str) -> Option<String> {
    env_keys(home).into_iter().find(|(k, v)| k == var && !v.is_empty()).map(|(_, v)| v)
}

/// La clé d'une variable (`MISTRAL_API_KEY`...) : celle de `.env`, sinon celle de l'environnement.
pub fn key(home: &Path, var: &str) -> Option<String> {
    if var.is_empty() {
        return None;
    }
    env_keys(home).into_iter().find(|(k, v)| k == var && !v.is_empty()).map(|(_, v)| v).or_else(|| std::env::var(var).ok().filter(|v| !v.is_empty()))
}

fn load(home: &Path) -> Result<toml::Table, String> {
    match std::fs::read_to_string(home.join("config.toml")) {
        Ok(t) => t.parse::<toml::Table>().map_err(|e| format!("config.toml de Vibe illisible : {e}")),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(toml::Table::new()),
        Err(e) => Err(format!("{} : {e}", home.join("config.toml").display())),
    }
}

/// Les modèles en liste (Vibe accepte une liste de `[[models]]` ou une table par alias).
fn models_of(d: &toml::Table) -> Vec<toml::Table> {
    match d.get("models") {
        Some(toml::Value::Array(a)) => a.iter().filter_map(|v| v.as_table().cloned()).collect(),
        Some(toml::Value::Table(t)) => t
            .iter()
            .filter_map(|(k, v)| {
                let mut m = v.as_table()?.clone();
                m.entry("alias").or_insert_with(|| toml::Value::String(k.clone()));
                Some(m)
            })
            .collect(),
        _ => Vec::new(),
    }
}

fn s(t: &toml::Table, k: &str) -> String {
    t.get(k).and_then(|v| v.as_str()).unwrap_or("").to_string()
}

/// Lit `config.toml` (vide s'il manque ou s'il est illisible).
pub fn read(home: &Path) -> Config {
    let d = load(home).unwrap_or_default();
    let keys = env_keys(home);
    let has = |var: &str| !var.is_empty() && (keys.iter().any(|(k, v)| k == var && !v.is_empty()) || std::env::var(var).map(|v| !v.is_empty()).unwrap_or(false));
    let mut providers: Vec<Provider> = d
        .get("providers")
        .and_then(|v| v.as_array())
        .map(|a| a.iter().filter_map(|v| v.as_table()).map(|p| Provider { name: s(p, "name"), api_base: s(p, "api_base"), key_env: s(p, "api_key_env_var"), has_key: has(&s(p, "api_key_env_var")) }).collect())
        .unwrap_or_default();
    if !providers.iter().any(|p| p.name == "mistral") {
        providers.insert(0, Provider { name: "mistral".into(), api_base: MISTRAL.into(), key_env: "MISTRAL_API_KEY".into(), has_key: has("MISTRAL_API_KEY") });
    }
    let models = models_of(&d)
        .iter()
        .map(|m| {
            let provider = s(m, "provider");
            let api_base = providers.iter().find(|p| p.name == provider).map(|p| p.api_base.clone()).unwrap_or_default();
            let name = s(m, "name");
            let alias = Some(s(m, "alias")).filter(|a| !a.is_empty()).unwrap_or_else(|| name.clone());
            Model { alias, name, provider, api_base }
        })
        .collect();
    let active = Some(s(&d, "active_model")).filter(|a| !a.is_empty());
    Config { providers, models, active }
}

/// Un nom de fournisseur tiré d'une adresse (`https://api.example.com/v1` : `example`).
pub fn name_from(api_base: &str) -> String {
    let host = host(api_base);
    if host == "localhost" || host.contains(':') || host.chars().all(|c| c.is_ascii_digit() || c == '.') {
        return "local".into();
    }
    let parts: Vec<&str> = host.split('.').filter(|p| !p.is_empty() && !matches!(*p, "api" | "www" | "com" | "ai" | "io" | "net" | "org" | "fr" | "dev")).collect();
    let raw = parts.first().copied().unwrap_or("local");
    let mut n: String = raw.chars().map(|c| if c.is_ascii_alphanumeric() { c.to_ascii_lowercase() } else { '-' }).collect();
    if !n.starts_with(|c: char| c.is_ascii_lowercase()) {
        n = format!("p{n}");
    }
    n.chars().take(32).collect()
}

fn valid_name(n: &str) -> bool {
    let mut c = n.chars();
    matches!(c.next(), Some(x) if x.is_ascii_lowercase()) && n.len() <= 32 && c.all(|x| x.is_ascii_lowercase() || x.is_ascii_digit() || x == '-' || x == '_')
}

fn valid_model(m: &str) -> bool {
    !m.is_empty() && m.len() <= 128 && m.chars().all(|c| c.is_ascii_alphanumeric() || "._:/@+-".contains(c))
}

/// Déclare un point d'accès compatible OpenAI et un de ses modèles (comme `vibe-account add`, `set-key` et
/// `add-model`) ; rend l'alias du modèle. Une clé vide n'est pas écrite (un serveur local n'en demande pas).
pub fn add_endpoint(home: &Path, name: &str, api_base: &str, key: &str, model: &str) -> Result<String, String> {
    let name = name.trim();
    let api_base = api_base.trim().trim_end_matches('/');
    let model = model.trim();
    let key = key.trim();
    if !valid_name(name) {
        return Err(format!("nom invalide : « {name} » (minuscules, chiffres, - et _, 32 au plus)"));
    }
    // (mistral est connu sans [[providers]] : on n'y pose que sa clé et le modèle)
    let known = name == "mistral" && api_base == MISTRAL;
    if name == "mistral" && !known {
        return Err("« mistral » est déjà connu de Vibe : choisissez un autre nom".into());
    }
    let ok_url = (api_base.starts_with("https://") || api_base.starts_with("http://")) && api_base.len() > 10 && !api_base.chars().any(char::is_whitespace);
    if !ok_url {
        return Err(format!("adresse invalide : « {api_base} » (http(s)://…/v1)"));
    }
    if !valid_model(model) {
        return Err(format!("nom de modèle invalide : « {model} »"));
    }
    if key.chars().any(char::is_whitespace) || key.len() > 400 {
        return Err("clé invalide (sans espace, 400 caractères au plus)".into());
    }
    std::fs::create_dir_all(home).map_err(|e| format!("{} : {e}", home.display()))?;
    let var: String = name.to_uppercase().chars().map(|c| if c.is_ascii_alphanumeric() { c } else { '_' }).collect::<String>() + "_API_KEY";
    let mut d = load(home)?;
    // le fournisseur (remplacé s'il existait)
    if !known {
        let mut provs: Vec<toml::Value> = d.get("providers").and_then(|v| v.as_array()).cloned().unwrap_or_default();
        provs.retain(|p| p.get("name").and_then(|n| n.as_str()) != Some(name));
        let mut p = toml::Table::new();
        p.insert("name".into(), name.into());
        p.insert("api_base".into(), api_base.into());
        p.insert("api_key_env_var".into(), var.clone().into());
        p.insert("api_style".into(), "openai".into());
        p.insert("backend".into(), "generic".into());
        provs.push(toml::Value::Table(p));
        d.insert("providers".into(), toml::Value::Array(provs));
    }
    // le modèle : son alias est son nom, sauf s'il est déjà pris par un autre fournisseur
    let mut models = models_of(&d);
    let taken = models.iter().any(|m| s(m, "provider") != name && (s(m, "alias") == model || (s(m, "alias").is_empty() && s(m, "name") == model)));
    let alias = if taken { format!("{name}/{model}") } else { model.to_string() };
    models.retain(|m| s(m, "alias") != alias && !(s(m, "alias").is_empty() && s(m, "name") == alias));
    let mut m = toml::Table::new();
    m.insert("name".into(), model.into());
    m.insert("provider".into(), name.into());
    m.insert("alias".into(), alias.clone().into());
    models.push(m);
    let as_table = matches!(d.get("models"), Some(toml::Value::Table(_)));
    if as_table {
        let mut t = toml::Table::new();
        for m in models {
            let a = Some(s(&m, "alias")).filter(|a| !a.is_empty()).unwrap_or_else(|| s(&m, "name"));
            t.insert(a, toml::Value::Table(m));
        }
        d.insert("models".into(), toml::Value::Table(t));
    } else {
        d.insert("models".into(), toml::Value::Array(models.into_iter().map(toml::Value::Table).collect()));
    }
    let text = toml::to_string(&d).map_err(|e| e.to_string())?;
    write_atomic(&home.join("config.toml"), text.as_bytes(), false)?;
    if !key.is_empty() {
        set_key(home, &var, key)?;
    }
    Ok(alias)
}

/// Range une clé dans `.env` (mode 600), les autres lignes gardées.
pub fn set_key(home: &Path, var: &str, key: &str) -> Result<(), String> {
    let path = home.join(".env");
    let old = std::fs::read_to_string(&path).unwrap_or_default();
    let mut lines: Vec<String> = old
        .lines()
        .filter(|l| {
            let t = l.trim().trim_start_matches("export ").trim_start();
            !(t.starts_with(var) && t[var.len()..].trim_start().starts_with('='))
        })
        .map(str::to_string)
        .collect();
    lines.push(format!("{var}='{}'", key.replace('\'', "")));
    write_atomic(&path, (lines.join("\n") + "\n").as_bytes(), true)
}

fn write_atomic(path: &Path, bytes: &[u8], secret: bool) -> Result<(), String> {
    let tmp = path.with_extension("tmp");
    let err = |e: std::io::Error| format!("{} : {e}", path.display());
    {
        use std::io::Write;
        let mut o = std::fs::OpenOptions::new();
        o.write(true).create(true).truncate(true);
        #[cfg(unix)]
        if secret {
            use std::os::unix::fs::OpenOptionsExt;
            o.mode(0o600);
        }
        let _ = secret;
        let mut f = o.open(&tmp).map_err(err)?;
        f.write_all(bytes).map_err(err)?;
    }
    std::fs::rename(&tmp, path).map_err(err)?;
    #[cfg(unix)]
    if secret {
        use std::os::unix::fs::PermissionsExt;
        let _ = std::fs::set_permissions(path, std::fs::Permissions::from_mode(0o600));
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn endpoints() {
        let dir = std::env::temp_dir().join(format!("cortex-vibe-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("config.toml"), "active_model = \"devstral\"\n[tools.bash]\npermission = \"ask\"\n").unwrap();
        std::fs::write(dir.join(".env"), "MISTRAL_API_KEY='x'\n").unwrap();
        assert_eq!(name_from("https://api.example.com/v1"), "example");
        assert_eq!(name_from("http://127.0.0.1:8099/v1"), "local");
        assert_eq!(name_from("https://openrouter.ai/api/v1"), "openrouter");
        let alias = add_endpoint(&dir, "example", "https://api.example.com/v1/", "cle-d-essai", "qwen3-coder").unwrap();
        assert_eq!(alias, "qwen3-coder");
        // le même modèle chez un autre : un alias préfixé
        assert_eq!(add_endpoint(&dir, "local", "http://localhost:8080/v1", "", "qwen3-coder").unwrap(), "local/qwen3-coder");
        assert!(add_endpoint(&dir, "Bad Name", "https://x.y/v1", "", "m").is_err());
        assert!(add_endpoint(&dir, "ok", "ftp://x.y/v1", "", "m").is_err());
        let c = read(&dir);
        assert_eq!(c.active.as_deref(), Some("devstral"));
        assert_eq!(c.providers.iter().map(|p| p.name.as_str()).collect::<Vec<_>>(), ["mistral", "example", "local"]);
        assert!(c.providers[0].has_key && c.providers[1].has_key && !c.providers[2].has_key);
        assert_eq!(c.recipient(Some("qwen3-coder")), "api.example.com");
        assert_eq!(c.recipient(Some("local/qwen3-coder")), "cette machine");
        assert_eq!(c.recipient(None), "Mistral AI");
        // les autres réglages gardés, la clé dans .env et pas dans config.toml
        let cfg = std::fs::read_to_string(dir.join("config.toml")).unwrap();
        assert!(cfg.contains("permission = \"ask\"") && cfg.contains("EXAMPLE_API_KEY") && !cfg.contains("cle-d-essai"));
        let env = std::fs::read_to_string(dir.join(".env")).unwrap();
        assert!(env.contains("MISTRAL_API_KEY='x'") && env.contains("EXAMPLE_API_KEY='cle-d-essai'"));
        #[cfg(unix)]
        {
            use std::os::unix::fs::PermissionsExt;
            assert_eq!(std::fs::metadata(dir.join(".env")).unwrap().permissions().mode() & 0o777, 0o600);
        }
        // remplacer la clé
        add_endpoint(&dir, "example", "https://api.example.com/v1", "autre", "qwen3-coder").unwrap();
        let env = std::fs::read_to_string(dir.join(".env")).unwrap();
        assert_eq!(env.matches("EXAMPLE_API_KEY").count(), 1);
        assert_eq!(read(&dir).models.len(), 2);
        assert_eq!(key(&dir, "EXAMPLE_API_KEY").as_deref(), Some("autre"));
        assert_eq!(key(&dir, "LOCAL_API_KEY"), None);
        // Mistral : sa clé et un modèle, sans [[providers]]
        assert_eq!(add_endpoint(&dir, "mistral", "https://api.mistral.ai/v1", "m-cle", "devstral-small-latest").unwrap(), "devstral-small-latest");
        assert!(add_endpoint(&dir, "mistral", "https://ailleurs.example/v1", "", "m").is_err());
        let c = read(&dir);
        assert_eq!(c.providers.iter().filter(|p| p.name == "mistral").count(), 1);
        assert_eq!(c.recipient(Some("devstral-small-latest")), "Mistral AI");
        assert_eq!(key(&dir, "MISTRAL_API_KEY").as_deref(), Some("m-cle"));
        let _ = std::fs::remove_dir_all(&dir);
    }
}
