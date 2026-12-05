//! Les jetons d'UIKit (Givre, Onyx Noir) et les couleurs que Cortex en calcule (docs/DESIGN-CORTEX.md §7), les
//! polices embarquées (Inter, JetBrains Mono : OFL, assets/fonts) et le style d'egui qui en découle.
//!
//! Sous Windows et sur le bureau Linux, la palette est celle-ci, embarquée ; sous Korin (étape 6), l'hôte la remplace
//! par les jetons du bureau (`kh_token`), et les couleurs calculées suivent.

use std::sync::Arc;

use egui::{Color32, CornerRadius, FontData, FontDefinitions, FontFamily, FontId, Margin, Stroke, TextStyle, Visuals};

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Tokens {
    pub dark: bool,
    // les jetons d'UIKit
    pub face: Color32,
    pub surface: Color32,
    pub sunken: Color32,
    pub raised: Color32,
    pub line: Color32,
    pub line_strong: Color32,
    pub text1: Color32,
    pub text2: Color32,
    pub text3: Color32,
    pub accent: Color32,
    pub accent_light: Color32,
    pub accent_dark: Color32,
    pub on_accent: Color32,
    pub danger: Color32,
    pub success: Color32,
    pub warning: Color32,
    pub menu: Color32,
    pub hover: Color32,
    // calculées (§7)
    /// le texte d'accent sur une surface (liens, choix)
    pub accent_text: Color32,
    pub danger_text: Color32,
    pub success_text: Color32,
    pub warning_text: Color32,
    pub ai_bg: Color32,
    pub ai_ink: Color32,
    pub priv_bg: Color32,
    pub priv_ink: Color32,
    pub add_bg: Color32,
    pub del_bg: Color32,
    pub add_mark: Color32,
    pub del_mark: Color32,
    /// le fond des mots trouvés
    pub found: Color32,
    pub scrim: Color32,
    pub agents: Agents,
    pub domains: [Color32; 8],
    pub code: Code,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Agents {
    pub claude: Color32,
    pub vibe: Color32,
    pub acp: Color32,
    pub local: Color32,
    pub me: Color32,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Code {
    pub keyword: Color32,
    pub string: Color32,
    pub comment: Color32,
    pub number: Color32,
    pub register: Color32,
}

const fn hex(v: u32) -> Color32 {
    Color32::from_rgb((v >> 16) as u8, (v >> 8) as u8, v as u8)
}

impl Tokens {
    /// Givre (clair).
    pub fn givre() -> Tokens {
        Tokens {
            dark: false,
            face: hex(0xF5F6F8),
            surface: hex(0xFFFFFF),
            sunken: hex(0xECEEF2),
            raised: hex(0xFFFFFF),
            line: hex(0xE2E5EA),
            line_strong: hex(0xB8BFC9),
            text1: hex(0x14171C),
            text2: hex(0x4C5563),
            text3: hex(0x5F6877),
            accent: hex(0x2563D8),
            accent_light: hex(0xE4ECFB),
            accent_dark: hex(0x1D4FB3),
            on_accent: hex(0xFFFFFF),
            danger: hex(0xD93A3F),
            success: hex(0x1E8A5A),
            warning: hex(0xC4861C),
            menu: hex(0xFFFFFF),
            hover: hex(0xE9ECF1),
            accent_text: hex(0x1D4FB3),
            danger_text: hex(0xC0262D),
            success_text: hex(0x1E7B34),
            warning_text: hex(0x8A5A00),
            ai_bg: hex(0xE4ECFB),
            ai_ink: hex(0x1D4FB3),
            priv_bg: hex(0xECEEF2),
            priv_ink: hex(0x4C5563),
            add_bg: hex(0xE3F3E7),
            del_bg: hex(0xFBE7E7),
            add_mark: hex(0x1E7B34),
            del_mark: hex(0xC0262D),
            found: hex(0xFFE58A),
            scrim: Color32::from_rgba_unmultiplied(20, 23, 28, 82),
            agents: Agents { claude: hex(0xC85A12), vibe: hex(0xA87A00), acp: hex(0x7448D0), local: hex(0x0B7F7A), me: hex(0x4C5563) },
            domains: [
                hex(0x2F6FD0),
                hex(0x0B7F7A),
                hex(0x2E8B3E),
                hex(0xBF3A86),
                hex(0x8B5E3C),
                hex(0x7448D0),
                hex(0xC85A12),
                hex(0x6B7480),
            ],
            code: Code { keyword: hex(0x6B3FC4), string: hex(0x1E7B34), comment: hex(0x5F6877), number: hex(0xB04E0A), register: hex(0x1F5FC8) },
        }
    }

    /// Onyx Noir (sombre).
    pub fn onyx_noir() -> Tokens {
        Tokens {
            dark: true,
            face: hex(0x15171B),
            surface: hex(0x1B1E23),
            sunken: hex(0x101216),
            raised: hex(0x262A31),
            line: hex(0x2A2E36),
            line_strong: hex(0x525966),
            text1: hex(0xECEEF2),
            text2: hex(0xB0B6C0),
            text3: hex(0x8B929D),
            accent: hex(0x2F72DC),
            accent_light: hex(0x1C2F4D),
            accent_dark: hex(0x2560C0),
            on_accent: hex(0xFFFFFF),
            danger: hex(0xD93A3F),
            success: hex(0x46A758),
            warning: hex(0xF1B33B),
            menu: hex(0x262A31),
            hover: hex(0x23272E),
            accent_text: hex(0x7DB4F2),
            danger_text: hex(0xF07174),
            success_text: hex(0x6CCB7A),
            warning_text: hex(0xF1B33B),
            ai_bg: hex(0x1C2F4D),
            ai_ink: hex(0x7DB4F2),
            priv_bg: hex(0x262A31),
            priv_ink: hex(0xB0B6C0),
            add_bg: hex(0x173021),
            del_bg: hex(0x3A1D20),
            add_mark: hex(0x6CCB7A),
            del_mark: hex(0xF27A7A),
            found: hex(0x6B5408),
            scrim: Color32::from_rgba_unmultiplied(0, 0, 0, 128),
            agents: Agents { claude: hex(0xF2964F), vibe: hex(0xEBC04A), acp: hex(0xA88BF5), local: hex(0x2FB5AC), me: hex(0xB0B6C0) },
            domains: [
                hex(0x5E9BEF),
                hex(0x2FB5AC),
                hex(0x5BBE69),
                hex(0xEE7DBF),
                hex(0xC9966E),
                hex(0xA88BF5),
                hex(0xF2964F),
                hex(0xA2AAB6),
            ],
            code: Code { keyword: hex(0xB39AF7), string: hex(0x6CCB7A), comment: hex(0xA6ADB8), number: hex(0xF2A05C), register: hex(0x7DB4F2) },
        }
    }

    pub fn for_dark(dark: bool) -> Tokens {
        if dark {
            Tokens::onyx_noir()
        } else {
            Tokens::givre()
        }
    }

    /// La pastille d'un agent (ou d'une personne) d'après le nom de l'auteur d'une note.
    pub fn agent_color(&self, author: &str) -> Color32 {
        let a = author.to_ascii_lowercase();
        if a.starts_with("claude-code") || a == "claude" {
            self.agents.claude
        } else if a.starts_with("vibe") || a.starts_with("mistral") {
            self.agents.vibe
        } else if a.starts_with("claude-acp") || a == "mai" {
            self.agents.acp
        } else if a.starts_with("local") {
            self.agents.local
        } else {
            self.agents.me
        }
    }

    /// La couleur d'un domaine ou d'un projet : choisie par son nom (la même d'une ouverture à l'autre).
    pub fn domain_color(&self, name: &str) -> Color32 {
        let mut h: u32 = 2166136261;
        for b in name.bytes() {
            h = (h ^ b as u32).wrapping_mul(16777619);
        }
        self.domains[(h % 7) as usize]
    }
}

// ---- la géométrie (Givre calme) --------------------------------------------------------------------------------

/// Le texte des listes et des contrôles, le petit texte, les légendes.
pub const TEXT: f32 = 14.0;
pub const SMALL: f32 = 13.0;
pub const CAPTION: f32 = 12.0;
/// Le texte d'une note, sa ligne.
pub const PROSE: f32 = 15.0;
pub const PROSE_LINE: f32 = 24.0;
pub const H1: f32 = 26.0;
pub const H2: f32 = 18.0;
pub const H3: f32 = 15.0;
pub const CODE: f32 = 13.0;
/// Une ligne de liste, un contrôle.
pub const ROW: f32 = 30.0;
pub const CONTROL: f32 = 32.0;
/// Les bandes et les panneaux.
pub const BAND: f32 = 40.0;
pub const BAR: f32 = 44.0;
pub const STATUS: f32 = 24.0;
pub const RAIL: f32 = 264.0;
pub const PANEL: f32 = 340.0;
pub const RADIUS: u8 = 8;

pub fn body(size: f32) -> FontId {
    FontId::proportional(size)
}

pub fn bold(size: f32) -> FontId {
    FontId::new(size, FontFamily::Name("bold".into()))
}

pub fn mono(size: f32) -> FontId {
    FontId::monospace(size)
}

static INTER: &[u8] = include_bytes!("../../../assets/fonts/Inter-Regular.ttf");
static INTER_SEMIBOLD: &[u8] = include_bytes!("../../../assets/fonts/Inter-SemiBold.ttf");
static JETBRAINS_MONO: &[u8] = include_bytes!("../../../assets/fonts/JetBrainsMono-Regular.ttf");

/// Inter (texte), Inter demi-gras (« bold »), JetBrains Mono (code), puis les polices d'egui (symboles, émojis).
pub fn install_fonts(ctx: &egui::Context) {
    let mut fonts = FontDefinitions::default();
    fonts.font_data.insert("Inter".into(), Arc::new(FontData::from_static(INTER)));
    fonts.font_data.insert("Inter-SemiBold".into(), Arc::new(FontData::from_static(INTER_SEMIBOLD)));
    fonts.font_data.insert("JetBrainsMono".into(), Arc::new(FontData::from_static(JETBRAINS_MONO)));
    let prop = fonts.families.entry(FontFamily::Proportional).or_default();
    prop.insert(0, "Inter".into());
    prop.push("JetBrainsMono".into());
    let base = prop.clone();
    fonts.families.entry(FontFamily::Monospace).or_default().insert(0, "JetBrainsMono".into());
    let mut b = vec!["Inter-SemiBold".to_string()];
    b.extend(base.into_iter().filter(|f| f != "Inter"));
    fonts.families.insert(FontFamily::Name("bold".into()), b);
    ctx.set_fonts(fonts);
}

/// Le style d'egui aux couleurs des jetons.
pub fn apply(ctx: &egui::Context, t: &Tokens) {
    let mut v = if t.dark { Visuals::dark() } else { Visuals::light() };
    v.panel_fill = t.surface;
    v.window_fill = t.menu;
    v.window_stroke = Stroke::new(1.0, t.line);
    v.window_corner_radius = CornerRadius::same(RADIUS);
    v.menu_corner_radius = CornerRadius::same(6);
    v.extreme_bg_color = t.surface;
    v.faint_bg_color = t.face;
    v.code_bg_color = t.sunken;
    v.hyperlink_color = t.accent_text;
    v.selection.bg_fill = if t.dark { t.accent_light.gamma_multiply(1.6) } else { t.accent_light.gamma_multiply(0.9) };
    v.selection.stroke = Stroke::new(1.0, t.accent_text);
    v.text_cursor.stroke = Stroke::new(1.5, t.accent);
    v.override_text_color = Some(t.text1);
    v.error_fg_color = t.danger_text;
    v.warn_fg_color = t.warning_text;
    for (w, fill, stroke) in [
        (&mut v.widgets.noninteractive, t.surface, t.line),
        (&mut v.widgets.inactive, t.raised, t.line_strong),
        (&mut v.widgets.hovered, t.hover, t.line_strong),
        (&mut v.widgets.active, t.sunken, t.accent),
        (&mut v.widgets.open, t.hover, t.line_strong),
    ] {
        w.bg_fill = fill;
        w.weak_bg_fill = fill;
        w.bg_stroke = Stroke::new(1.0, stroke);
        w.corner_radius = CornerRadius::same(RADIUS);
        w.fg_stroke.color = t.text1;
        w.expansion = 0.0;
    }
    v.widgets.noninteractive.bg_stroke = Stroke::new(1.0, t.line);
    let theme = if t.dark { egui::Theme::Dark } else { egui::Theme::Light };
    ctx.set_theme(theme);
    ctx.set_visuals_of(theme, v);
    ctx.all_styles_mut(|s| {
        s.text_styles = [
            (TextStyle::Heading, bold(H1)),
            (TextStyle::Body, body(TEXT)),
            (TextStyle::Button, body(SMALL)),
            (TextStyle::Small, body(CAPTION)),
            (TextStyle::Monospace, mono(CODE)),
        ]
        .into();
        s.spacing.item_spacing = egui::vec2(8.0, 6.0);
        s.spacing.button_padding = egui::vec2(12.0, 7.0);
        s.spacing.interact_size.y = CONTROL;
        s.spacing.menu_margin = Margin::same(4);
        s.spacing.scroll.bar_width = 8.0;
        s.interaction.selectable_labels = false;
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Le rapport de contraste WCAG de deux couleurs.
    fn contrast(a: Color32, b: Color32) -> f32 {
        let l = |c: Color32| {
            let f = |v: u8| {
                let v = v as f32 / 255.0;
                if v <= 0.03928 {
                    v / 12.92
                } else {
                    ((v + 0.055) / 1.055).powf(2.4)
                }
            };
            0.2126 * f(c.r()) + 0.7152 * f(c.g()) + 0.0722 * f(c.b())
        };
        let (x, y) = (l(a), l(b));
        (x.max(y) + 0.05) / (x.min(y) + 0.05)
    }

    #[test]
    fn text_contrast() {
        for t in [Tokens::givre(), Tokens::onyx_noir()] {
            for bg in [t.surface, t.face, t.sunken] {
                for fg in [t.text1, t.text2, t.text3, t.accent_text] {
                    assert!(contrast(fg, bg) >= 4.5, "{fg:?} sur {bg:?} : {}", contrast(fg, bg));
                }
            }
            assert!(contrast(t.ai_ink, t.ai_bg) >= 4.5);
            assert!(contrast(t.priv_ink, t.priv_bg) >= 4.5);
            assert!(contrast(t.text1, t.add_bg) >= 4.5 && contrast(t.text1, t.del_bg) >= 4.5);
            for c in [t.code.keyword, t.code.string, t.code.comment, t.code.number, t.code.register] {
                assert!(contrast(c, t.sunken) >= 4.5, "code {c:?}");
            }
        }
    }
}
