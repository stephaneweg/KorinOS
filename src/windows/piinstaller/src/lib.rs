//! L'installateur de la carte du Raspberry Pi pour Korin OS (docs/etude/INSTALLATEUR-PI.md) : le moteur, commun à
//! l'app de Windows (main.rs) et à la commande korin-pi-card (essais : une image disque sous Linux, puis QEMU).

pub mod card;
pub mod dev;
#[cfg(windows)]
pub mod disk;
pub mod ext4;
pub mod fat32;
pub mod pkg;
pub mod settings;
