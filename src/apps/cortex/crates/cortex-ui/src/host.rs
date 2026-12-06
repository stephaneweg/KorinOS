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
    /// la boîte de choix d'un dossier du système (Windows, Linux : rfd ; Korin : celle d'Elegant), ouverte sur
    /// `start` ; le dossier choisi revient par [`picked`] sous le nom `tag` de celui qui l'a demandé
    PickFolder { tag: String, title: String, start: Option<String> },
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
/// le dossier choisi dans la boîte du système : (qui l'a demandé, le dossier)
static PICKED: Mutex<Option<(String, String)>> = Mutex::new(None);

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

/// Ouvre la boîte de choix d'un dossier du système ; le choix revient par [`picked`] (rien si elle est annulée).
pub fn pick_folder(tag: &str, title: &str, start: Option<&str>) {
    QUEUE.lock().unwrap().push(Req::PickFolder { tag: tag.to_string(), title: title.to_string(), start: start.filter(|s| !s.is_empty()).map(str::to_string) });
}

/// (l'hôte) le dossier choisi pour `tag`
pub fn deliver(tag: &str, dir: &str) {
    *PICKED.lock().unwrap() = Some((tag.to_string(), dir.to_string()));
}

/// Le dossier choisi pour `tag`, une fois.
pub fn picked(tag: &str) -> Option<String> {
    let mut p = PICKED.lock().unwrap();
    if p.as_ref().is_some_and(|(t, _)| t == tag) {
        return p.take().map(|(_, d)| d);
    }
    None
}
