//! Cortex, l'app (docs/DESIGN-CORTEX.md) : l'interface de `cortex-ui` dans une fenêtre.
//!
//! - sur le bureau (Linux, Windows ; fonction `desktop`) : une fenêtre eframe (glow), ou une image sans fenêtre :
//!   `cortex-app --shot FICHIER.png [options]`, l'interface dessinée par le rendu CPU de Korin
//!   (`hdrshot-egui-backend`, celui d'egui-korin), après des gestes scriptés :
//!   - `--size 1440x900` (défaut), `--theme dark|light`, `--desktop givre|onyx` (les jetons du bureau de Korin), `--frame app|system` (le cadre de Windows dessiné par l'app,
//!     cadre B de docs/DESIGN-CORTEX.md §4 : par défaut sous Windows ; aussi pour la fenêtre), `--route work|home|review|snippets|tags[:mot]|cat:CHEMIN|note:DOSSIER:CHEMIN|sessions|session:ID|session:last` ;
//!   - puis, dans l'ordre : `--click X,Y`, `--rclick X,Y`, `--type TEXTE`, `--key NOM` (Enter, Escape, ArrowDown,
//!     ctrl+o, ctrl+shift+e…), `--cmd COMMANDE` (celles de Ctrl+P : import, folders…), `--bench N` (N
//!     images : leur temps), `--pick TAG=DOSSIER` (ce que
//!     la boîte de choix d'un dossier rendrait), `--sleep S`, `--shot-also FICHIER.png` (une capture en route) ;
//! - sous Korin : l'hôte egui-korin, dans le cadre d'Elegant, avec la barre de menus de Korin et les couleurs des
//!   jetons du bureau (étape 6 de docs/etude/SECOND-CERVEAU.md §14).
//!
//! `cortex-app --drive AGENT DOSSIER [--close] [--deny] [--model M] [--consolidate] MESSAGE...` mène une séance sans
//! fenêtre (les essais : tools/cortex/sessiontest.py ; cortex_ui::session::drive_cli).
//!
//! La mémoire est celle des réglages (`CORTEX_HOME`, sinon les dossiers du système : `cortex folders`).

#![cfg_attr(all(windows, not(debug_assertions)), windows_subsystem = "windows")]

#[cfg(all(feature = "desktop", not(target_os = "korin")))]
mod desktop {
    use std::time::{Duration, Instant};

    use cortex_ui::host::{self, Req, WindowCmd};
    use cortex_ui::{App, Route};
    use egui::{Event, Key, Modifiers, PointerButton, Pos2, RawInput, Rect, Vec2};

    struct Win {
        app: App,
        /// Windows : Win+Alt+N a été pressé (la capture rapide)
        #[cfg(windows)]
        capture: Option<(global_hotkey::GlobalHotKeyManager, std::sync::Arc<std::sync::atomic::AtomicBool>)>,
    }

    /// Windows : le raccourci global Win+Alt+N, qui amène Cortex devant et ouvre la capture rapide. Le gestionnaire est
    /// créé sur le fil de la fenêtre (sa fenêtre cachée reçoit WM_HOTKEY par la boucle de winit).
    #[cfg(windows)]
    fn capture_hotkey(ctx: &egui::Context) -> Option<(global_hotkey::GlobalHotKeyManager, std::sync::Arc<std::sync::atomic::AtomicBool>)> {
        use global_hotkey::hotkey::{Code, HotKey, Modifiers};
        use global_hotkey::{GlobalHotKeyEvent, GlobalHotKeyManager, HotKeyState};
        let manager = GlobalHotKeyManager::new().map_err(|e| eprintln!("cortex : raccourci global : {e}")).ok()?;
        let key = HotKey::new(Some(Modifiers::SUPER | Modifiers::ALT), Code::KeyN);
        if let Err(e) = manager.register(key) {
            eprintln!("cortex : Win+Alt+N déjà pris ? {e}");
            return None;
        }
        let flag = std::sync::Arc::new(std::sync::atomic::AtomicBool::new(false));
        let (f, ctx) = (flag.clone(), ctx.clone());
        GlobalHotKeyEvent::set_event_handler(Some(move |e: GlobalHotKeyEvent| {
            if e.id == key.id() && e.state == HotKeyState::Pressed {
                f.store(true, std::sync::atomic::Ordering::SeqCst);
                ctx.request_repaint();
            }
        }));
        Some((manager, flag))
    }

    /// Ce que l'interface demande au système.
    fn serve(ctx: &egui::Context) {
        for r in host::take() {
            match r {
                Req::Open(t) => open(&t),
                Req::Copy(t) => ctx.copy_text(t),
                Req::Title(t) => ctx.send_viewport_cmd(egui::ViewportCommand::Title(t)),
                Req::Window(w) => ctx.send_viewport_cmd(match w {
                    WindowCmd::Drag => egui::ViewportCommand::StartDrag,
                    WindowCmd::Minimize => egui::ViewportCommand::Minimized(true),
                    WindowCmd::ToggleMaximize => egui::ViewportCommand::Maximized(!ctx.input(|i| i.viewport().maximized.unwrap_or(false))),
                    WindowCmd::Close => egui::ViewportCommand::Close,
                    WindowCmd::Resize(d) => egui::ViewportCommand::BeginResize(d),
                }),
                // (la barre de menus de Korin seulement)
                Req::Message(..) => {}
                Req::Quit => ctx.send_viewport_cmd(egui::ViewportCommand::Close),
                Req::PickFolder { tag, title, start } => pick_folder(ctx, tag, title, start),
            }
        }
    }

    /// La boîte de choix d'un dossier du système (rfd : celle de Windows ; sous Linux celle du bureau, par le portail
    /// XDG), sur un fil à elle : la fenêtre continue de se dessiner pendant qu'elle est ouverte.
    fn pick_folder(ctx: &egui::Context, tag: String, title: String, start: Option<String>) {
        let ctx = ctx.clone();
        std::thread::spawn(move || {
            let mut d = rfd::FileDialog::new().set_title(&title);
            if let Some(s) = start.filter(|s| std::path::Path::new(s).is_dir()) {
                d = d.set_directory(s);
            }
            if let Some(dir) = d.pick_folder() {
                host::deliver(&tag, &dir.to_string_lossy());
                ctx.request_repaint();
            }
        });
    }

    /// Ouvrir une adresse ou un fichier avec l'app du système.
    fn open(target: &str) {
        #[cfg(windows)]
        let r = {
            let mut c = std::process::Command::new("cmd");
            cortex_core::git::no_window(&mut c);
            c.args(["/C", "start", ""]).arg(target).spawn()
        };
        #[cfg(target_os = "macos")]
        let r = std::process::Command::new("open").arg(target).spawn();
        #[cfg(not(any(windows, target_os = "macos")))]
        let r = std::process::Command::new("xdg-open").arg(target).spawn();
        if let Err(e) = r {
            eprintln!("cortex : ouvrir {target} : {e}");
        }
    }

    impl eframe::App for Win {
        fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
            #[cfg(windows)]
            if let Some((_, flag)) = &self.capture {
                if flag.swap(false, std::sync::atomic::Ordering::SeqCst) {
                    let ctx = ui.ctx();
                    ctx.send_viewport_cmd(egui::ViewportCommand::Minimized(false));
                    ctx.send_viewport_cmd(egui::ViewportCommand::Focus);
                    self.app.command("capture");
                }
            }
            self.app.ui(ui);
            serve(&ui.ctx().clone());
        }

        fn on_exit(&mut self, _gl: Option<&eframe::glow::Context>) {
            self.app.shutdown();
        }
    }

    fn arg(args: &[String], name: &str) -> Option<String> {
        args.iter().position(|a| a == name).and_then(|i| args.get(i + 1)).cloned()
    }

    fn parse_route(r: &str) -> Route {
        match r {
            "work" => Route::Work,
            "review" => Route::Review,
            "snippets" => Route::Snippets,
            "tags" => Route::Tags(None),
            s => {
                if let Some(t) = s.strip_prefix("tags:") {
                    Route::Tags(Some(t.to_string()))
                } else if let Some(c) = s.strip_prefix("cat:") {
                    Route::Cat(c.to_string())
                } else if s == "sessions" {
                    Route::Session(None)
                } else if let Some(p) = s.strip_prefix("brief:") {
                    Route::Brief(p.to_string())
                } else if s == "graph" {
                    Route::Graph(None)
                } else if let Some((f, p)) = s.strip_prefix("graph:").and_then(|n| n.split_once(':')) {
                    Route::Graph(Some((f.to_string(), p.to_string())))
                } else if let Some(id) = s.strip_prefix("session:") {
                    Route::Session(Some(id.to_string()))
                } else if let Some((f, p)) = s.strip_prefix("note:").and_then(|n| n.split_once(':')) {
                    Route::Note { folder: f.to_string(), path: p.to_string() }
                } else {
                    Route::Home
                }
            }
        }
    }

    /// L'icône de la fenêtre (build.rs : celle de tools/cortex/icon.py quand tools/cortex/build.sh la donne).
    fn icon() -> Option<egui::IconData> {
        const PNG: &[u8] = include_bytes!(concat!(env!("OUT_DIR"), "/icon.png"));
        if PNG.is_empty() {
            return None;
        }
        let mut d = png::Decoder::new(std::io::Cursor::new(PNG));
        d.set_transformations(png::Transformations::EXPAND | png::Transformations::STRIP_16);
        let mut r = d.read_info().ok()?;
        let mut buf = vec![0; r.output_buffer_size()?];
        let info = r.next_frame(&mut buf).ok()?;
        buf.truncate(info.buffer_size());
        let rgba = match info.color_type {
            png::ColorType::Rgba => buf,
            png::ColorType::Rgb => buf.chunks(3).flat_map(|p| [p[0], p[1], p[2], 255]).collect(),
            _ => return None,
        };
        Some(egui::IconData { rgba, width: info.width, height: info.height })
    }

    pub fn main() {
        let args: Vec<String> = std::env::args().skip(1).collect();
        if args.first().map(String::as_str) == Some("--drive") {
            std::process::exit(cortex_ui::session::drive_cli(&args[1..]));
        }
        if let Some(i) = args.iter().position(|a| a == "--shot") {
            let out = args.get(i + 1).cloned().unwrap_or_else(|| "shot.png".into());
            if let Err(e) = shot(&out, &args) {
                eprintln!("cortex --shot : {e}");
                std::process::exit(1);
            }
            return;
        }
        let theme = arg(&args, "--theme");
        let custom = frame_choice(&args);
        let route = arg(&args, "--route").map(|r| parse_route(&r));
        let desktop = desktop_of(&args);
        let options = eframe::NativeOptions {
            viewport: {
                let v = egui::ViewportBuilder::default().with_title("Cortex").with_app_id("cortex").with_inner_size([1360.0, 860.0]).with_min_inner_size([900.0, 560.0]).with_decorations(!custom);
                match icon() {
                    Some(i) => v.with_icon(i),
                    None => v,
                }
            },
            ..Default::default()
        };
        let r = eframe::run_native(
            "Cortex",
            options,
            Box::new(move |cc| {
                let ctx = cc.egui_ctx.clone();
                let dark: Box<dyn Fn() -> bool> = match theme.as_deref() {
                    Some("dark") => Box::new(|| true),
                    Some("light") => Box::new(|| false),
                    _ => Box::new(move || ctx.system_theme() == Some(egui::Theme::Dark)),
                };
                let mut app = App::new(&cc.egui_ctx, dark);
                app.custom_frame = custom;
                if let Some(d) = desktop {
                    app.set_desktop(Box::new(move || d));
                }
                if let Some(r) = route {
                    app.navigate(r);
                }
                Ok(Box::new(Win {
                    app,
                    #[cfg(windows)]
                    capture: capture_hotkey(&cc.egui_ctx),
                }))
            }),
        );
        if let Err(e) = r {
            eprintln!("cortex : {e}");
            std::process::exit(1);
        }
    }

    /// `--desktop givre|onyx` : les jetons du bureau de Korin, comme sous Korin (l'hôte egui-korin les lit dans UIKit),
    /// pour comparer les captures de l'hôte et celles de QEMU. Les tables sont celles de src/kits/uikit/uk_theme.c
    /// (uk_jet_givre, uk_jet_noir, uk_jet_more ; l'accent bleu, son encre blanche).
    fn desktop_of(args: &[String]) -> Option<cortex_ui::theme::Desktop> {
        let (dark, j, hover): (bool, [u32; 24], u32) = match arg(args, "--desktop")?.as_str() {
            "givre" => (false, [
                0xF5F6F8, 0xFFFFFF, 0xECEEF2, 0xFFFFFF, 0xFFFFFF, 0xE2E5EA, 0xB8BFC9, 0x14171C, 0x4C5563, 0x5F6877,
                0x2563D8, 0xE4ECFB, 0x1D4FB3, 0x2563D8, 0xD93A3F, 0x1E8A5A, 0xC4861C, 0xF7F8FA, 0xF5F6F8, 0xE9EDF2,
                0xF5F6F8, 0xC4000000, 0, 0xFFFFFF,
            ], 0xE9ECF1),
            "onyx" => (true, [
                0x15171B, 0x1B1E23, 0x101216, 0x262A31, 0x262A31, 0x2A2E36, 0x525966, 0xECEEF2, 0xB0B6C0, 0x8B929D,
                0x2F72DC, 0x1C2F4D, 0x2560C0, 0x7DB4F2, 0xD93A3F, 0x46A758, 0xF1B33B, 0x15171B, 0x1B1E23, 0x1F2228,
                0x15171B, 0x40000000, 1, 0x262A31,
            ], 0x23272E),
            _ => return None,
        };
        let c = |v: u32| egui::Color32::from_rgb((v >> 16) as u8, (v >> 8) as u8, v as u8);
        Some(cortex_ui::theme::Desktop {
            dark,
            face: c(j[0]),
            surface: c(j[1]),
            sunken: c(j[2]),
            raised: c(j[3]),
            line: c(j[5]),
            line_strong: c(j[6]),
            text1: c(j[7]),
            text2: c(j[8]),
            text3: c(j[9]),
            accent: c(j[10]),
            accent_light: c(j[11]),
            accent_dark: c(j[12]),
            on_accent: c(0xFFFFFF),
            danger: c(j[14]),
            success: c(j[15]),
            warning: c(j[16]),
            menu: c(j[23]),
            hover: c(hover),
        })
    }

    /// Le cadre : celui de l'app sous Windows (cadre B), celui du système ailleurs ; `--frame app|system` force.
    fn frame_choice(args: &[String]) -> bool {
        match arg(args, "--frame").as_deref() {
            Some("app") => true,
            Some("system") => false,
            _ => cfg!(windows),
        }
    }

    fn key_of(name: &str) -> Option<Key> {
        Key::from_name(name).or_else(|| Key::from_name(&name.to_uppercase()))
    }

    /// Une capture sans fenêtre : des images de l'app, les gestes, puis le rendu CPU dans un PNG.
    fn shot(out: &str, args: &[String]) -> Result<(), String> {
        let (w, h) = arg(args, "--size")
            .and_then(|s| {
                let (a, b) = s.split_once('x')?;
                Some((a.parse::<u32>().ok()?, b.parse::<u32>().ok()?))
            })
            .unwrap_or((1440, 900));
        let dark = arg(args, "--theme").as_deref() == Some("dark");
        let ctx = egui::Context::default();
        let mut app = App::new(&ctx, Box::new(move || dark));
        app.custom_frame = frame_choice(args);
        if let Some(d) = desktop_of(args) {
            app.set_desktop(Box::new(move || d));
        }
        if let Some(r) = arg(args, "--route") {
            let r = if r == "session:last" { Route::Session(app.sessions.last()) } else { parse_route(&r) };
            app.navigate(r);
        }
        let screen = Rect::from_min_size(Pos2::ZERO, Vec2::new(w as f32, h as f32));
        let start = Instant::now();
        let mut pointer = Pos2::new(-10.0, -10.0);
        let textures = std::cell::RefCell::new(egui::TexturesDelta::default());
        let mut frame = |app: &mut App, events: Vec<Event>, _mods: Modifiers| -> egui::FullOutput {
            let input = RawInput { screen_rect: Some(screen), time: Some(start.elapsed().as_secs_f64()), events, focused: true, ..Default::default() };
            let mut out = ctx.run_ui(input, |ui| app.ui(ui));
            let _ = host::take();
            textures.borrow_mut().append(std::mem::take(&mut out.textures_delta));
            out
        };
        let settle = |app: &mut App, frame: &mut dyn FnMut(&mut App, Vec<Event>, Modifiers) -> egui::FullOutput, secs: f64| {
            let until = Instant::now() + Duration::from_secs_f64(secs);
            frame(app, vec![], Modifiers::NONE);
            while Instant::now() < until {
                std::thread::sleep(Duration::from_millis(40));
                frame(app, vec![], Modifiers::NONE);
            }
        };
        settle(&mut app, &mut frame, 0.4);
        let mut i = 0;
        while i < args.len() {
            let a = args[i].as_str();
            let v = args.get(i + 1).cloned().unwrap_or_default();
            match a {
                "--click" | "--rclick" => {
                    let (x, y) = v.split_once(',').ok_or("--click X,Y")?;
                    pointer = Pos2::new(x.trim().parse().map_err(|_| "x")?, y.trim().parse().map_err(|_| "y")?);
                    let button = if a == "--click" { PointerButton::Primary } else { PointerButton::Secondary };
                    frame(&mut app, vec![Event::PointerMoved(pointer)], Modifiers::NONE);
                    frame(&mut app, vec![Event::PointerButton { pos: pointer, button, pressed: true, modifiers: Modifiers::NONE }], Modifiers::NONE);
                    frame(&mut app, vec![Event::PointerButton { pos: pointer, button, pressed: false, modifiers: Modifiers::NONE }], Modifiers::NONE);
                    settle(&mut app, &mut frame, 0.3);
                    i += 2;
                }
                "--type" => {
                    frame(&mut app, vec![Event::Text(v.clone())], Modifiers::NONE);
                    settle(&mut app, &mut frame, 0.2);
                    i += 2;
                }
                "--key" => {
                    let mut mods = Modifiers::NONE;
                    let mut name = v.as_str();
                    for part in v.split('+') {
                        match part.to_ascii_lowercase().as_str() {
                            "ctrl" => mods |= Modifiers::COMMAND,
                            "shift" => mods |= Modifiers::SHIFT,
                            "alt" => mods |= Modifiers::ALT,
                            _ => name = part,
                        }
                    }
                    let key = key_of(name).ok_or_else(|| format!("touche inconnue : {name}"))?;
                    frame(&mut app, vec![Event::Key { key, physical_key: None, pressed: true, repeat: false, modifiers: mods }], mods);
                    frame(&mut app, vec![Event::Key { key, physical_key: None, pressed: false, repeat: false, modifiers: mods }], mods);
                    settle(&mut app, &mut frame, 0.3);
                    i += 2;
                }
                "--move" => {
                    let (x, y) = v.split_once(',').ok_or("--move X,Y")?;
                    pointer = Pos2::new(x.trim().parse().map_err(|_| "x")?, y.trim().parse().map_err(|_| "y")?);
                    frame(&mut app, vec![Event::PointerMoved(pointer)], Modifiers::NONE);
                    settle(&mut app, &mut frame, 0.2);
                    i += 2;
                }
                "--cmd" => {
                    app.command(&v);
                    settle(&mut app, &mut frame, 0.3);
                    i += 2;
                }
                "--pick" => {
                    // ce que la boîte de choix d'un dossier aurait rendu : TAG=DOSSIER
                    let (tag, dir) = v.split_once('=').ok_or("--pick TAG=DOSSIER")?;
                    host::deliver(tag, dir);
                    settle(&mut app, &mut frame, 0.3);
                    i += 2;
                }
                "--bench" => {
                    // N images de suite : le temps de chacune (ms), en moyenne et au pire, et celui de la relecture
                    let n: usize = v.parse().unwrap_or(30);
                    // des repères pour strace (ce que font les images, entre les deux)
                    let _ = std::fs::File::open("/cortex-bench-start");
                    let mut times = Vec::new();
                    for _ in 0..n {
                        let t0 = Instant::now();
                        frame(&mut app, vec![Event::PointerMoved(pointer)], Modifiers::NONE);
                        times.push(t0.elapsed().as_secs_f64() * 1000.0);
                    }
                    let _ = std::fs::File::open("/cortex-bench-end");
                    let avg = times.iter().sum::<f64>() / n.max(1) as f64;
                    let max = times.iter().cloned().fold(0.0, f64::max);
                    println!("bench : {n} images, {avg:.1} ms en moyenne, {max:.1} ms au pire");
                    i += 2;
                }
                "--sleep" => {
                    settle(&mut app, &mut frame, v.parse::<f64>().unwrap_or(1.0));
                    i += 2;
                }
                "--shot-also" => {
                    let last = frame(&mut app, vec![Event::PointerMoved(pointer)], Modifiers::NONE);
                    render(&ctx, last, std::mem::take(&mut *textures.borrow_mut()), w, h, &v)?;
                    i += 2;
                }
                _ => i += 1,
            }
        }
        let full = frame(&mut app, vec![Event::PointerMoved(pointer)], Modifiers::NONE);
        let tex = std::mem::take(&mut *textures.borrow_mut());
        render(&ctx, full, tex, w, h, out)?;
        app.shutdown();
        Ok(())
    }

    /// Le rendu CPU de Korin dans un PNG. Le rendu garde ses textures d'une capture à l'autre.
    fn render(ctx: &egui::Context, out: egui::FullOutput, mut textures: egui::TexturesDelta, w: u32, h: u32, path: &str) -> Result<(), String> {
        use egui_software_backend::{BufferMutRef, ColorFieldOrder, EguiSoftwareRender};
        use std::sync::Mutex;
        static RENDER: Mutex<Option<EguiSoftwareRender>> = Mutex::new(None);
        let mut guard = RENDER.lock().unwrap();
        let render = guard.get_or_insert_with(|| EguiSoftwareRender::new(ColorFieldOrder::Rgba));
        let prims = ctx.tessellate(out.shapes, out.pixels_per_point);
        let mut px = vec![[0u8, 0, 0, 255]; (w * h) as usize];
        let mut buf = BufferMutRef::new(&mut px, w as usize, h as usize);
        render.render(&mut buf, &prims, &textures, out.pixels_per_point);
        textures.clear();
        let file = std::fs::File::create(path).map_err(|e| format!("{path} : {e}"))?;
        let mut enc = png::Encoder::new(std::io::BufWriter::new(file), w, h);
        enc.set_color(png::ColorType::Rgba);
        enc.set_depth(png::BitDepth::Eight);
        let mut wr = enc.write_header().map_err(|e| e.to_string())?;
        let bytes: Vec<u8> = px.iter().flat_map(|p| [p[0], p[1], p[2], 255]).collect();
        wr.write_image_data(&bytes).map_err(|e| e.to_string())?;
        Ok(())
    }
}

#[cfg(all(feature = "desktop", not(target_os = "korin")))]
fn main() {
    desktop::main();
}

/// Sous Korin : la fenêtre d'egui-korin dans le cadre d'Elegant, la barre de menus de Korin (crates/cortex-ui/src/
/// menu.rs), les couleurs tirées des jetons du thème du bureau (docs/DESIGN-CORTEX.md §3, étape 6 de
/// docs/etude/SECOND-CERVEAU.md §14).
#[cfg(target_os = "korin")]
fn main() {
    use cortex_ui::host::{self, Req, WindowCmd};
    use cortex_ui::menu::Edit;
    use cortex_ui::theme::Desktop;
    use egui_korin::menu::{self, Standard};
    use egui_korin::{token, tokens as tj};

    let args: Vec<String> = std::env::args().skip(1).collect();
    if args.first().map(String::as_str) == Some("--drive") {
        std::process::exit(cortex_ui::session::drive_cli(&args[1..]));
    }

    // (l'app est faite à la première passe : aucun appel à UIKit avant la fenêtre, le thème du système compris)
    fn make(ctx: &egui::Context) -> cortex_ui::App {
        let mut app = cortex_ui::App::new(ctx, Box::new(|| egui_korin::system_theme() == egui::Theme::Dark));
        // (relus à chaque passe, comme le thème : un changement de thème du bureau suit sans relancer l'app)
        app.set_desktop(Box::new(|| Desktop {
            dark: egui_korin::system_theme() == egui::Theme::Dark,
            face: token(tj::FACE),
            surface: token(tj::SURFACE),
            sunken: token(tj::SUNKEN),
            raised: token(tj::RAISED),
            line: token(tj::LINE),
            line_strong: token(tj::LINE_STRONG),
            text1: token(tj::TEXT1),
            text2: token(tj::TEXT2),
            text3: token(tj::TEXT3),
            accent: token(tj::ACCENT),
            accent_light: token(tj::ACCENT_LIGHT),
            accent_dark: token(tj::ACCENT_DARK),
            on_accent: token(tj::ACCENT_INK),
            danger: token(tj::DANGER),
            success: token(tj::SUCCESS),
            warning: token(tj::WARNING),
            menu: token(tj::MENU),
            hover: token(tj::HOVER),
        }));
        app
    }
    let ctx = egui::Context::default();
    let mut app: Option<cortex_ui::App> = None;
    let mut options = egui_korin::Options::new("Cortex").size(1360, 860);
    options.min_size = Some([900, 560]);
    let r = egui_korin::run_with(options, &ctx, move |ctx, input, host| {
        let app = app.get_or_insert_with(|| make(ctx));
        menu::set(&cortex_ui::menu::text());
        for id in menu::take_chosen() {
            if let Some(e) = app.menu_command(id) {
                menu::inject(match e {
                    Edit::Undo => Standard::Undo,
                    Edit::Redo => Standard::Redo,
                    Edit::Cut => Standard::Cut,
                    Edit::Copy => Standard::Copy,
                    Edit::Paste => Standard::Paste,
                    Edit::SelectAll => Standard::SelectAll,
                });
                ctx.request_repaint();
            }
        }
        let out = ctx.run_ui(input, |ui| app.ui(ui));
        // (la case de fermeture du cadre d'Elegant : la fenêtre se ferme après cette passe ; ce qui reste à écrire
        // l'est avant)
        if ctx.input(|i| i.viewport().close_requested()) {
            app.shutdown();
        }
        for r in host::take() {
            match r {
                Req::Open(t) => host.open(&t),
                Req::Copy(t) => egui_korin::clipboard_set(&t),
                // (le titre de la fenêtre est le nom de l'app dans la barre de menus : « Cortex » reste, comme dans
                // docs/DESIGN-CORTEX.md §3, et la note en cours est dans la bande)
                Req::Title(_) => {}
                Req::Message(title, text) => {
                    cortex_ui::trace(|| format!("message : {title}"));
                    host.message(&title, &text);
                    cortex_ui::trace(|| "message fermé".into());
                }
                // (le cadre est celui d'Elegant : seulement Réduire et Agrandir, du menu Fenêtre)
                Req::Window(WindowCmd::Minimize) => ctx.send_viewport_cmd(egui::ViewportCommand::Minimized(true)),
                Req::Window(WindowCmd::ToggleMaximize) => {
                    let m = ctx.input(|i| i.viewport().maximized.unwrap_or(false));
                    ctx.send_viewport_cmd(egui::ViewportCommand::Maximized(!m));
                    ctx.request_repaint();
                }
                Req::Window(_) => {}
                Req::Quit => {
                    app.shutdown();
                    host.close();
                }
                // le sélecteur de dossier d'Elegant (modal : il rend la main une fois fermé)
                Req::PickFolder { tag, start, .. } => {
                    let start = start.filter(|s| std::path::Path::new(s).is_dir()).or_else(|| std::env::var("HOME").ok()).unwrap_or_else(|| "/home".into());
                    if let Some(dir) = host.folder_choose(&start) {
                        host::deliver(&tag, &dir);
                    }
                    ctx.request_repaint();
                }
            }
        }
        menu::set_states(&app.menu_states());
        out
    });
    if let Err(e) = r {
        eprintln!("cortex-app : {e}");
        std::process::exit(1);
    }
}

/// Ni `desktop` ni Korin : l'interface s'essaie par `cargo test -p cortex-ui`.
#[cfg(not(any(target_os = "korin", feature = "desktop")))]
fn main() {
    eprintln!("cortex-app : construire avec --features desktop (Linux, Windows), ou pour Korin (tools/cortex/build.sh)");
}
