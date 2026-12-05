//! Ce que l'interface demande à l'hôte (docs/etude/SECOND-CERVEAU.md §10.2) : ouvrir une adresse ou un fichier,
//! copier, changer le titre de la fenêtre. Une file que l'hôte relève après chaque passe : sur le bureau eframe
//! (et `xdg-open`, `open`, `start`), sous Korin `egui_korin::Host` (étape 6).

use std::sync::Mutex;

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Req {
    /// une adresse web ou un fichier à ouvrir par le système
    Open(String),
    /// un texte au presse-papiers
    Copy(String),
    Title(String),
    /// le cadre dessiné par l'app (Windows, cadre B de docs/DESIGN-CORTEX.md §4)
    Window(WindowCmd),
    /// une boîte de message de l'hôte (Aide de la barre de menus de Korin)
    Message(String, String),
    /// fermer l'app (Fichier › Quitter)
    Quit,
}

/// Ce que le cadre dessiné par l'app demande à la fenêtre.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum WindowCmd {
    /// glisser la fenêtre (la bande prise à la souris)
    Drag,
    Minimize,
    /// agrandir, ou rétablir si elle l'est
    ToggleMaximize,
    Close,
    /// tirer un bord ou un coin
    Resize(egui::viewport::ResizeDirection),
}

static QUEUE: Mutex<Vec<Req>> = Mutex::new(Vec::new());

pub fn open(target: &str) {
    QUEUE.lock().unwrap().push(Req::Open(target.to_string()));
}

pub fn copy(text: &str) {
    QUEUE.lock().unwrap().push(Req::Copy(text.to_string()));
}

pub fn set_title(t: &str) {
    QUEUE.lock().unwrap().push(Req::Title(t.to_string()));
}

pub fn window(c: WindowCmd) {
    QUEUE.lock().unwrap().push(Req::Window(c));
}

/// Les demandes depuis la dernière passe.
pub fn take() -> Vec<Req> {
    std::mem::take(&mut *QUEUE.lock().unwrap())
}

pub fn message(title: &str, text: &str) {
    QUEUE.lock().unwrap().push(Req::Message(title.to_string(), text.to_string()));
}

pub fn quit() {
    QUEUE.lock().unwrap().push(Req::Quit);
}
