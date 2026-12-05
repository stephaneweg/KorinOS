# egui sur Korin : l'hôte `egui-korin`

[egui](https://github.com/emilk/egui) est la bibliothèque d'interface en Rust des apps Craft ([CRAFT.md](CRAFT.md)) et
de beaucoup d'autres programmes Rust. Sur Linux, Windows et macOS, egui passe par `eframe` : une fenêtre `winit` et un
dessin par le GPU (`wgpu` ou OpenGL). Sur Korin, `egui-korin` (`src/lib/egui-korin`) remplace les deux :

| Couche | Ailleurs | Sur Korin |
|---|---|---|
| fenêtre, évènements | `winit` (X11, Wayland, Win32, Cocoa) | UIKit : `ui_window_ex` redimensionnable, `ui_event` |
| dessin | `wgpu` ou `glow` | le CPU, `hdrshot-egui-backend` (egui_software_backend 0.0.3 porté sur egui 0.37), **dans les pixels de la fenêtre** (`ui.surf`), sans copie |
| presse-papiers | `arboard` | `ui_clip_set`, `ui_clip_get` (le service `clipd`) |
| dialogues | `rfd` | `ui_file_open`, `ui_file_save`, `ui_message` |
| ouvrir une adresse | `webbrowser` | `ui_open_with` |

**État (20/11/2026)** : la démo d'egui (`egui_demo_lib`) **tourne sous QEMU PC** : le dessin, la souris (clic, survol),
le clavier (texte en AZERTY, majuscules), le presse-papiers dans les deux sens (Ctrl+C donne la notification de
Korin, Ctrl+V colle) et les émojis. Le PC seulement ([CRAFT.md](CRAFT.md)).

## Se servir de l'hôte

```rust
fn main() {
    egui_korin::run(egui_korin::Options::new("Bonjour").size(800, 600), |ui, host| {
        ui.label("Bonjour de Korin");
        if ui.button("Ouvrir…").clicked() {
            let _ = host.file_open("HOME:/", Some("*.txt;*.md"));
        }
    }).unwrap();
}
```

- `run(options, |ui, host| …)` : la passe d'egui à chaque image ; `host` ferme la fenêtre, change le titre, ouvre
  les dialogues, ouvre une adresse.
- `run_with(options, &ctx, |ctx, input, host| -> FullOutput)` : la passe faite par l'appelant (un contexte à lui,
  une passe à deux temps comme celle d'`eframe`).
- `clipboard_get`, `clipboard_set`, `system_theme` : à part de la boucle.

La démo, une app de Korin (`/apps/eguidemo.app`) :

```sh
bash tools/craft/egui.sh       # -> build/craft/x86_64/apps/eguidemo.app (main, app.txt)
```

Il faut la chaîne Rust du PC ([RUST.md](RUST.md), `ARCH=x86_64 bash tools/rust/build.sh`) et les interfaces C des kits
du PC (`wsl sh tools/pc/apps.sh` : `build/pc/gcc/include/kits/uikit_abi.h`, `build/pc/gcc/lib/libuikit.a`).

## Comment c'est fait

- **Le relais C** (`csrc/host.c`) : la fenêtre, ses pixels, ses évènements, le presse-papiers, les dialogues, avec
  `uikit.h`. `build.rs` le compile par le gcc de Korin (cc-rs le trouve par l'éditeur de liens de la cible) et lie
  `libuikit.a`. Rust n'appelle que ces quelques fonctions, avec des types C simples (`src/sys.rs`).
- **Les évènements** (`src/lib.rs`, `Window::event`) :
  - clavier : le code HID (`EV_CODE`) donne la touche physique ; la touche logique suit le caractère de la disposition
    (`EV_CHAR`), pour que Ctrl+Z soit la touche marquée Z en AZERTY (`src/keys.rs`). Le texte : un caractère
    imprimable sans Ctrl, ou avec Ctrl+Alt (AltGr). Ctrl+C, X, V donnent les évènements Copy, Cut, Paste d'egui ;
  - souris : déplacement, appui, relâché (les boutons qui ont changé, d'après `EV_CODE`), molette en lignes ;
  - `WEV_RESIZE` : `uikit_w_event` refait le tampon, l'hôte relit ses pixels ; `WEV_THEME` : le thème du système
    (`TJ_DARK`) devient celui d'egui ; `WEV_FOCUS`.
- **La boucle** : on attend un évènement jusqu'à la prochaine image demandée par egui (`repaint_delay` ; 15 ms au
  plus vite), on prend ceux qui suivent sans attendre, puis une passe. Sans animation ni évènement, rien ne tourne.
- **Le dessin** : dans un **tampon de derrière** (21/11/2026) : le fond aux couleurs du thème (`TJ_FACE`), puis la toile
  d'`hdrshot-egui-backend` (mise en cache par primitive) composée dessus ; puis seules les lignes qui ont changé vont
  dans les pixels de la fenêtre, et `ui_update` de leur bande. Avant, le dessin se faisait dans les pixels mêmes :
  Elegant, qui compose la fenêtre quand il veut (le curseur qui bouge), montrait parfois le fond seul (scintillement). Les pixels de Korin sont `0x00RRGGBB` en
  petit-boutiste, soit B, G, R, 0 en mémoire : l'ordre `Bgra` de la caisse.

## Essayer sous QEMU PC

`tools/craft/pctest.py` (dans WSL, `. ~/korin-cloud/env.sh` d'abord) : une copie de `build/pc/sysroot` avec les apps de
`build/craft/x86_64/apps`, un disque, puis les commandes de `tools/python/pctest.py` (captures, clics, touches) :

```sh
python3 -I tools/craft/pctest.py prep
python3 -I tools/craft/pctest.py run --qemu "-device usb-tablet,bus=xhci.0" \
    "/apps/eguidemo.app/main &" sleep:25 shot:demo click:340,281 "type:Korin OS" key:ctrl-c shot:demo2
```

`key:` (noms de `sendkey`) et `type:` (un texte, en AZERTY) ont été ajoutés à `tools/python/pctest.py` pour cela.
L'image fait près d'un Go : effacer `build/pc/crafttest` après l'essai.

## La barre de menus de Korin (`egui_korin::menu`)

- `menu::set(texte)` publie le texte des menus de la fenêtre (lignes `M<titre>`, `I<id>[d][c]<tab><libellé><tab>
  <raccourci>`, `-`, `S<titre>` … `E`, `M*`), dans deux tampons à adresse fixe en alternance (UIKit reconnaît un texte
  déjà traduit à son adresse) ; sans effet s'il n'a pas changé ;
- `menu::set_states(&[(id, état)])` : grisée (1), cochée (2), d'un coup (`ui_menu_states`, un seul envoi) ; rien n'est envoyé
  si les états n'ont pas changé (chaque envoi change le numéro de série des menus chez Elegant, et un choix fait
  dans la barre avec l'ancien est refusé : une app qui les donne à chaque passe perdait ses choix) ;
- `menu::take_chosen()` : les id choisis dans la barre (`WEV_MENU`) depuis le dernier appel ;
- pour une couche de menus : `menu::set_hooks(on_chosen, after_pass)` (un choix dès son arrivée, la fin de chaque passe)
  et `menu::inject(Standard)` (Annuler, Rétablir, Couper, Copier, Coller, Tout sélectionner, donnés à egui comme
  leurs touches) ; les mêmes par des symboles C, `egui_korin_menu_hooks` et `egui_korin_menu_inject`, pour le `muda`
  de Korin, qui ne dépend pas d'egui (docs/CRAFT.md).

La démo (`examples/demo.rs`) a un menu d'essai : un sous-menu, une entrée cochée, une grisée.

## L'eframe de Korin (`src/lib/eframe-korin`)

Les apps faites pour eframe (les apps Craft) le prennent par `[patch.crates-io] eframe = { path = … }`
(`tools/craft/korin_app.py`) : le paquet s'appelle `eframe`, version 0.37.99, avec les noms d'eframe 0.37 de la
fourche de storytold :

- `App` à deux temps (`raw_input_hook`, `logic`, `ui`, `on_exit`, `save`…), `Frame` (sans poignée native :
  `HasWindowHandle` rend `NotSupported`, et les dialogues n'ont pas de fenêtre parente), `CreationContext`,
  `NativeOptions` (comptent `viewport` : titre, taille, taille minimale ; et `window_builder`, appliqué au viewport ;
  `renderer`, `event_loop_builder` et le reste sont sans effet), `run_native`, `icon_data`, `storage_dir`, `Error`,
  `Renderer`, `get_value`/`set_value` (pas de stockage : rien n'est lu), `winit_window()` de `CreationContext` et de
  `Frame` (toujours None, du type de `src/lib/winit-korin`) ;
- sous la fonction `wgpu` : le **vrai** `egui-wgpu` (et `wgpu`, `WgpuConfiguration`, `SurfaceConfig`), pour les
  types que les apps règlent, mais aucun état de rendu GPU (`wgpu_render_state`, champ et méthode : None) ;
- sous la fonction `glow` : le type `glow::Context` (jamais créé) et `App::on_exit(Option<&glow::Context>)`, la
  signature d'eframe avec glow ;
- les autres fonctions d'eframe (`x11`, `wayland`, `accesskit`…) existent et ne font rien.

**winit de Korin** (`src/lib/winit-korin`, paquet `winit` 0.30.99) : pour les apps qui prennent winit directement
(VectorCraft, EffectCraft) : `dpi`, `raw_window_handle`, `window::Window` et `monitor::MonitorHandle` **sans valeur**
(un type vide : leur code compile et ne s'exécute jamais), `Icon`, `WindowId`, `event::MouseButton`…

**egui 0.36** (Craft Anything, AniCraft) : `tools/craft/egui036.py` copie egui-korin, eframe-korin, winit-korin et le
rendu CPU, versions réécrites (eframe à celle du `Cargo.lock` de l'app), à côté des dépôts des apps ; seuls
`MouseWheel::source` et la langue de la fenêtre (API de la fourche) diffèrent.

`run_native` crée l'app, puis tourne sur `egui_korin::run_with` ; la passe est celle d'eframe (`logic` puis `ui` dans
`run_ui`). La fermeture passe par egui : la case de fermeture devient `ViewportEvent::Close`, et une app qui répond
`CancelClose` (« Enregistrer les modifications ? ») garde la fenêtre.

L'hôte suit aussi les commandes de fenêtre d'egui (titre, réduire, agrandir, déplacer, taille, taille minimale) et
ramène la taille demandée à la place de l'écran (sans le dock ni la barre de menus).

## Limites et suite

- Toute l'image est redessinée à chaque passe (dans le tampon de derrière) ; seule la bande des lignes changées va à
  l'écran. La caisse sait quelles tuiles ont changé : ne redessiner qu'elles.
- Pas d'IME (saisie composée), pas de dépôt de fichiers (`WEV_DROP`), pas de textures d'images de l'app au-delà de
  celles d'egui (la caisse ne prend pas encore les textures « utilisateur »).
- Une seule fenêtre (pas de fenêtres secondaires d'egui, les « viewports »).
- Le redimensionnement passe par `uikit_w_event`, et la démo s'est redessinée après le bouton agrandir, mais la
  fenêtre était déjà presque à la taille de l'écran : pas vu à des tailles bien différentes.
- Le rendu par le CPU (`hdrshot-egui-backend` 0.2.0) garde un cache par primitive ; notre patch le vide quand une
  texture change (sinon les pages de WordCraft restaient figées). Il est épinglé à `=0.2.0` pour que le patch prenne.
- egui **0.37** seulement : Craft Anything et AniCraft, en 0.36, ne passent pas ([CRAFT.md](CRAFT.md)).
