//! L'interface de Cortex (docs/DESIGN-CORTEX.md) : en egui pur, sans hôte. Le bureau (eframe) et Korin (egui-korin)
//! l'hébergent ; ce qu'elle demande à l'hôte passe par `host`.

pub mod app;
pub mod code;
pub mod host;
pub mod icons;
pub mod md;
pub mod menu;
pub mod model;
pub mod probe;
pub mod session;
pub mod theme;
pub mod views;
pub mod widgets;

pub use app::{App, Route};

/// (les essais sous Korin) `CORTEX_TRACE` : les étapes de l'app sur la sortie d'erreur, avec le temps écoulé
pub fn trace(what: impl FnOnce() -> String) {
    use std::sync::OnceLock;
    static ON: OnceLock<Option<std::time::Instant>> = OnceLock::new();
    if let Some(t0) =
        ON.get_or_init(|| std::env::var_os("CORTEX_TRACE").map(|_| std::time::Instant::now()))
    {
        eprintln!("cortex [{:.2}] {}", t0.elapsed().as_secs_f64(), what());
    }
}
