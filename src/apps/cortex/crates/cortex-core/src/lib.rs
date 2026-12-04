//! cortex-core : le moteur de Cortex, le second cerveau des agents (docs/etude/SECOND-CERVEAU.md). Il ne contient
//! rien de propre à une plateforme : il sert à l'app, à la commande `cortex` et au serveur MCP, sous Korin comme sous
//! Windows.

pub mod index;
pub mod selftest;

pub use index::{Hit, Index, NoteRow};
