//! La barre de menus de Korin (docs/DESIGN-CORTEX.md §3 : Fichier, Édition, Affichage, Mémoire, Séance, Fenêtre,
//! Aide), au format d'egui-korin (docs/EGUI.md : `M<titre>`, `I<id>[d][c]<tab><libellé><tab><raccourci>`, `-`) :
//! le texte, l'état des entrées, et ce que fait chaque choix. L'hôte de Korin (`cortex-app`) publie le texte et les
//! états, et donne les choix à `App::menu_command` ; celles d'Édition reviennent à l'hôte (`Edit`), qui les rend à
//! egui comme leurs touches.

use crate::app::App;
use crate::host::{self, WindowCmd};
use crate::md::Mode;

/// Une commande standard d'Édition, que l'hôte rend à egui (egui_korin::menu::inject).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Edit {
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    SelectAll,
}

/// Les raccourcis que la barre reconnaît sont Ctrl, Maj, Alt avec une lettre, un chiffre ou F1..F12 (ui_menu_key) :
/// ceux des entrées sont pris par la barre avant la fenêtre ; les autres (Ctrl+\, Alt+←) ne sont qu'affichés, et
/// c'est l'app qui les voit.
pub fn text() -> String {
    "MFichier\n\
     I1\tNouvelle note\tCtrl+Alt+N\n\
     I2\tRechercher dans la mémoire…\tCtrl+O\n\
     -\n\
     I5\tImporter des compétences…\n\
     I6\tImporter les notes d'un dossier…\n\
     I7\tDossiers de mémoire…\n\
     -\n\
     I3\tSynchroniser les dépôts\tF5\n\
     I4\tRefaire l'index\n\
     -\n\
     I9\tQuitter\tCtrl+Q\n\
     MÉdition\n\
     I10\tAnnuler\tCtrl+Z\n\
     I11\tRétablir\tCtrl+Maj+Z\n\
     -\n\
     I12\tCouper\tCtrl+X\n\
     I13\tCopier\tCtrl+C\n\
     I14\tColler\tCtrl+V\n\
     -\n\
     I15\tTout sélectionner\tCtrl+A\n\
     -\n\
     I16\tCommandes…\tCtrl+P\n\
     MAffichage\n\
     I20\tRail\n\
     I21\tPanneau de contexte\tCtrl+\\\n\
     -\n\
     I22\tLecture\tCtrl+E\n\
     I23\tSource\tCtrl+Maj+E\n\
     -\n\
     I24\tThème du bureau\n\
     I25\tSombre\n\
     I26\tClair\n\
     MMémoire\n\
     I30\tAccueil de la mémoire\tCtrl+2\n\
     I31\tÀ relire\tCtrl+R\n\
     I32\tBouts de code\n\
     I33\tÉtiquettes\n\
     I36\tGraphe\n\
     -\n\
     I37\tCapture rapide\tCtrl+Maj+N\n\
     I38\tCe que l'agent saura\n\
     I39\tConsolider la mémoire du projet…\n\
     -\n\
     I34\tPrécédent\tAlt+←\n\
     I35\tSuivant\tAlt+→\n\
     MSéance\n\
     I44\tAccueil\tCtrl+1\n\
     I40\tNouvelle séance\tCtrl+N\n\
     I41\tDernière séance\n\
     -\n\
     I42\tClore la séance…\n\
     I43\tSupprimer la séance…\n\
     MFenêtre\n\
     I50\tRéduire\n\
     I51\tAgrandir ou rétablir\n\
     MAide\n\
     I60\tRaccourcis clavier\n\
     I61\tÀ propos de Cortex\n"
        .to_string()
}

const SHORTCUTS: &str = "Ctrl+O : rechercher dans la mémoire\n\
Ctrl+P : les commandes\n\
Ctrl+Alt+N : nouvelle note\n\
Ctrl+Maj+N : capture rapide\n\
Ctrl+R : À relire\n\
Ctrl+E : lecture ; Ctrl+Maj+E : source\n\
Ctrl+\\ : le panneau de contexte\n\
Ctrl+1 : l'Accueil (ce qui t'attend, ce qui tourne) ; Ctrl+2 : la mémoire\n\
Ctrl+N : nouvelle séance avec un agent\n\
Dans une séance : @ joint une note ; Entrée accorde, Maj+Entrée accorde sans plus demander, Échap refuse ou arrête\n\
Alt+← et Alt+→ : précédent, suivant\n\
F5 : synchroniser les dépôts\n\
[[ : un lien vers une note ; Ctrl+clic : le suivre";

impl App {
    /// Les états des entrées : (id, 0 normale | 1 grisée | 2 cochée).
    pub fn menu_states(&self) -> Vec<(i64, i64)> {
        let check = |b: bool| if b { 2 } else { 0 };
        let mode = self.editor.as_ref().map(|e| e.mode());
        let in_mode = |m: Mode| match mode {
            None => 1,
            Some(x) => check(x == m),
        };
        let has_mem = self.has_memory();
        let off = |b: bool| if b { 0 } else { 1 };
        vec![
            (1, off(has_mem)),
            (2, off(has_mem)),
            (3, off(has_mem)),
            (4, off(has_mem)),
            (5, off(has_mem)),
            (6, off(has_mem)),
            (7, off(has_mem)),
            (20, check(self.rail)),
            (21, check(self.panel)),
            (22, in_mode(Mode::Reading)),
            (23, in_mode(Mode::Source)),
            (24, check(self.theme_choice.is_none())),
            (25, check(self.theme_choice == Some(true))),
            (26, check(self.theme_choice == Some(false))),
            (30, off(has_mem)),
            (31, off(has_mem)),
            (32, off(has_mem)),
            (33, off(has_mem)),
            (36, off(has_mem)),
            (37, off(has_mem)),
            (38, off(has_mem)),
            (39, off(has_mem)),
            (34, off(self.can_go_back())),
            (35, off(self.can_go_forward())),
            (40, off(has_mem)),
            (41, off(has_mem)),
            (44, off(has_mem)),
            (42, off(self.sessions.can_close(self.current_session()))),
            (43, off(self.sessions.can_delete(self.current_session()))),
        ]
    }

    /// Un choix dans la barre de menus ; les commandes d'Édition reviennent à l'hôte.
    pub fn menu_command(&mut self, id: i64) -> Option<Edit> {
        crate::trace(|| format!("menu : {id}"));
        let cmd = match id {
            1 => "new",
            2 => "open",
            3 => "sync",
            4 => "reindex",
            5 => "import",
            6 => "import-notes",
            7 => "folders",
            9 => {
                host::quit();
                return None;
            }
            10 => return Some(Edit::Undo),
            11 => return Some(Edit::Redo),
            12 => return Some(Edit::Cut),
            13 => return Some(Edit::Copy),
            14 => return Some(Edit::Paste),
            15 => return Some(Edit::SelectAll),
            16 => "commands",
            20 => "rail",
            21 => "panel",
            22 => "reading",
            23 => "source",
            24..=26 => {
                self.theme_choice = match id {
                    25 => Some(true),
                    26 => Some(false),
                    _ => None,
                };
                return None;
            }
            30 => "memory",
            31 => "review",
            32 => "snippets",
            33 => "tags",
            36 => "graph",
            37 => "capture",
            38 => "brief",
            39 => "consolidate",
            34 => "back",
            35 => "forward",
            40 => "new-session",
            41 => "sessions",
            44 => "work",
            42 => "close-session",
            43 => "delete-session",
            50 => {
                host::window(WindowCmd::Minimize);
                return None;
            }
            51 => {
                host::window(WindowCmd::ToggleMaximize);
                return None;
            }
            60 => {
                host::message("Raccourcis clavier", SHORTCUTS);
                return None;
            }
            61 => {
                host::message(
                    "À propos de Cortex",
                    &format!("Cortex {}\nLe second cerveau des agents : la mémoire partagée des humains et des agents.", env!("CARGO_PKG_VERSION")),
                );
                return None;
            }
            _ => return None,
        };
        self.command(cmd);
        None
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn menu_text_is_well_formed() {
        let t = text();
        assert!(t.len() < 16384);
        let titles: Vec<&str> = t.lines().filter_map(|l| l.strip_prefix('M')).collect();
        assert_eq!(titles, ["Fichier", "Édition", "Affichage", "Mémoire", "Séance", "Fenêtre", "Aide"]);
        let mut ids = Vec::new();
        for l in t.lines().filter(|l| l.starts_with('I')) {
            let head = l.split('\t').next().unwrap();
            let id: i64 = head[1..].trim_end_matches(['d', 'c']).parse().unwrap();
            assert!(!ids.contains(&id), "id {id} en double");
            ids.push(id);
            assert!(l.split('\t').count() >= 2, "{l}");
        }
    }

    #[test]
    fn menu_commands() {
        let ctx = egui::Context::default();
        let mut app = App::with(&ctx, None, None, Box::new(|| false));
        let panel = app.panel;
        assert_eq!(app.menu_command(21), None);
        assert_eq!(app.panel, !panel);
        assert_eq!(app.menu_command(13), Some(Edit::Copy));
        app.menu_command(25);
        assert_eq!(app.theme_choice, Some(true));
        assert!(app.menu_states().contains(&(25, 2)));
        assert!(app.menu_states().contains(&(1, 1)), "sans mémoire, pas de note neuve");
        assert!(app.menu_states().contains(&(22, 1)), "sans note, ni lecture ni source");
        app.menu_command(24);
        assert_eq!(app.theme_choice, None);
        app.menu_command(9);
        assert!(crate::host::take().contains(&crate::host::Req::Quit));
    }
}
