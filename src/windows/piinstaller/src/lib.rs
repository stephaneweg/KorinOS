//! L'installateur de Korin OS pour Windows (docs/etude/INSTALLATEUR-PI.md) : la carte du Raspberry Pi, ou la clé USB
//! d'installation du PC (pckey.rs) ; le moteur, commun à l'app de Windows (main.rs, KorinInstaller) et à la commande
//! korin-pi-card (essais : une image disque sous Linux, puis QEMU).

pub mod card;
pub mod dev;
#[cfg(windows)]
pub mod disk;
pub mod ext4;
pub mod fat32;
pub mod pckey;
pub mod pkg;
pub mod settings;
pub mod wlan;
