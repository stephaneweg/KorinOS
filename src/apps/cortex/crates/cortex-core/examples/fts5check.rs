//! fts5check : l'essai de l'index de Cortex (étape 0), sous Korin et sous Windows. Le dossier de la base est le
//! premier argument, sinon le dossier temporaire. Sort avec 1 si un contrôle échoue.

fn main() {
    let dir = std::env::args().nth(1).map(std::path::PathBuf::from).unwrap_or_else(std::env::temp_dir);
    let checks = cortex_core::selftest::run(&dir.join("cortex-fts5check"));
    let mut bad = 0;
    for c in &checks {
        if c.ok {
            println!("ok     {}{}", c.name, if c.detail.is_empty() { String::new() } else { format!(" ({})", c.detail) });
        } else {
            bad += 1;
            println!("ÉCHEC  {} : {}", c.name, c.detail);
        }
    }
    println!("fts5check : {} contrôles, {} échec(s), {} {}", checks.len(), bad, std::env::consts::OS, std::env::consts::ARCH);
    std::process::exit(if bad == 0 { 0 } else { 1 });
}
