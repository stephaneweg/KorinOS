//! Cortex, l'app (docs/DESIGN-CORTEX.md) : l'interface de `cortex-ui` dans une fenêtre.
//!
//! - sur le bureau (Linux, Windows ; fonction `desktop`) : une fenêtre eframe (glow), ou une image sans fenêtre :
//!   `cortex-app --shot FICHIER.png [options]`, l'interface dessinée par le rendu CPU de Korin
//!   (`hdrshot-egui-backend`, celui d'egui-korin), après des gestes scriptés :
//!   - `--size 1440x900` (défaut), `--theme dark|light`, `--frame app|system` (le cadre de Windows dessiné par l'app,
//!     cadre B de docs/DESIGN-CORTEX.md §4 : par défaut sous Windows ; aussi pour la fenêtre), `--route home|review|snippets|tags[:mot]|cat:CHEMIN|note:DOSSIER:CHEMIN` ;
//!   - puis, dans l'ordre : `--click X,Y`, `--rclick X,Y`, `--type TEXTE`, `--key NOM` (Enter, Escape, ArrowDown,
//!     ctrl+o, ctrl+shift+e…), `--sleep S`, `--shot-also FICHIER.png` (une capture en route) ;
//! - sous Korin : l'hôte egui-korin (étape 6 de docs/etude/SECOND-CERVEAU.md §14).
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
            }
        }
    }

    /// Ouvrir une adresse ou un fichier avec l'app du système.
    fn open(target: &str) {
        #[cfg(windows)]
        let r = std::process::Command::new("cmd").args(["/C", "start", ""]).arg(target).spawn();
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
            "review" => Route::Review,
            "snippets" => Route::Snippets,
            "tags" => Route::Tags(None),
            s => {
                if let Some(t) = s.strip_prefix("tags:") {
                    Route::Tags(Some(t.to_string()))
                } else if let Some(c) = s.strip_prefix("cat:") {
                    Route::Cat(c.to_string())
                } else if let Some((f, p)) = s.strip_prefix("note:").and_then(|n| n.split_once(':')) {
                    Route::Note { folder: f.to_string(), path: p.to_string() }
                } else {
                    Route::Home
                }
            }
        }
    }

    pub fn main() {
        let args: Vec<String> = std::env::args().skip(1).collect();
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
        let options = eframe::NativeOptions {
            viewport: egui::ViewportBuilder::default().with_title("Cortex").with_inner_size([1360.0, 860.0]).with_min_inner_size([900.0, 560.0]).with_decorations(!custom),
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
                if let Some(r) = route {
                    app.navigate(r);
                }
                Ok(Box::new(Win { app }))
            }),
        );
        if let Err(e) = r {
            eprintln!("cortex : {e}");
            std::process::exit(1);
        }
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
        if let Some(r) = arg(args, "--route") {
            app.navigate(parse_route(&r));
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

/// Sans hôte (ni `desktop`, ni Korin avant l'étape 6) : l'interface s'essaie par `cargo test -p cortex-ui`.
#[cfg(not(all(feature = "desktop", not(target_os = "korin"))))]
fn main() {
    eprintln!("cortex-app : construire avec --features desktop (Linux, Windows) ; sous Korin, l'hôte egui-korin vient à l'étape 6");
}
