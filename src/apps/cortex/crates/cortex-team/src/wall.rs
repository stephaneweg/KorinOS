//! La barrière du système autour d'un agent (docs/etude/CORTEX-EQUIPE.md §4.1, §9 étape 5).

use cortex_agents::prep::System;
use cortex_agents::Spec;

use crate::store::Store;

/// Pourquoi un projet ne part pas.
pub const WHY: &str = "cette machine n'a pas de barrière du système pour les agents : une commande permise pourrait écrire \
hors du dossier du projet. Pour continuer quand même, acceptez-le (« sans barrière », --unconfined).";

pub fn ready(_sys: &System) -> bool {
    false
}

pub fn confine(_s: &mut Spec, _sys: &System, _cortex: &str, _store: &Store) -> Result<(), String> {
    Err(WHY.into())
}
