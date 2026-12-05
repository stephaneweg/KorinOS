//! L'interface de Cortex (docs/DESIGN-CORTEX.md) : en egui pur, sans hôte. Le bureau (eframe) et Korin (egui-korin)
//! l'hébergent ; ce qu'elle demande à l'hôte passe par `host`.

pub mod app;
pub mod code;
pub mod host;
pub mod icons;
pub mod md;
pub mod model;
pub mod theme;
pub mod views;
pub mod widgets;

pub use app::{App, Route};
