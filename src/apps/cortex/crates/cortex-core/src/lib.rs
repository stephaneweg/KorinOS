//! cortex-core : le moteur de Cortex, la mémoire des agents (docs/etude/SECOND-CERVEAU.md §5.1). Sans rien de propre
//! à une plateforme : les emplacements passent par `config::Places`.

pub mod brief;
pub mod config;
pub mod date;
pub mod front;
pub mod fsutil;
pub mod git;
pub mod import;
pub mod index;
pub mod lock;
pub mod memory;
pub mod note;
pub mod secrets;
pub mod selftest;
pub mod tags;
pub mod team;
pub mod visibility;

pub use config::{Config, FolderConfig, Places};
pub use index::{Facets, Hit, Index, Meta, NoteRow, Query};
pub use brief::{Brief, BriefPart, BriefRequest};
pub use memory::{AiOrigin, Memory, Proposal, ReviewItem};
pub use note::Note;
pub use visibility::{Ai, Viewer};
