//! Les petits morceaux de l'interface, aux mesures des maquettes : lignes du rail, boutons, pastilles, étiquettes,
//! badges « Vu par l'IA » et « Privé », touches.

use egui::{pos2, vec2, Align2, Color32, CornerRadius, Rect, Response, Sense, Stroke, StrokeKind, Ui, Vec2};

use crate::icons::{self, Icon};
use crate::theme::{self, Tokens};
use cortex_core::Ai;

/// La largeur d'un texte dans une police.
pub fn text_width(ui: &Ui, text: &str, font: egui::FontId) -> f32 {
    ui.fonts_mut(|f| f.layout_no_wrap(text.to_string(), font, Color32::WHITE).size().x)
}

/// Un texte coupé par une ellipse à `max` de large.
pub fn ellipsis(ui: &Ui, text: &str, font: &egui::FontId, max: f32) -> String {
    if text_width(ui, text, font.clone()) <= max {
        return text.to_string();
    }
    let chars: Vec<char> = text.chars().collect();
    let (mut lo, mut hi) = (0, chars.len());
    while lo < hi {
        let mid = (lo + hi).div_ceil(2);
        let s: String = chars[..mid].iter().collect::<String>() + "…";
        if text_width(ui, &s, font.clone()) <= max {
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    chars[..lo].iter().collect::<String>().trim_end().to_string() + "…"
}

/// Une ligne du rail ou d'une liste : 30 px, une icône ou une pastille, un texte, un compte à droite.
pub struct Row<'a> {
    pub icon: Option<Icon>,
    pub dot: Option<Color32>,
    pub text: &'a str,
    pub sub: Option<&'a str>,
    pub count: Option<String>,
    pub indent: f32,
    pub selected: bool,
    /// une flèche pour déplier (Some(ouvert))
    pub chevron: Option<bool>,
    pub strong: bool,
}

impl<'a> Row<'a> {
    pub fn new(text: &'a str) -> Row<'a> {
        Row { icon: None, dot: None, text, sub: None, count: None, indent: 0.0, selected: false, chevron: None, strong: false }
    }

    /// Rend (la ligne, la flèche si elle a été cliquée).
    pub fn show(self, ui: &mut Ui, t: &Tokens) -> (Response, bool) {
        let h = if self.sub.is_some() { 44.0 } else { theme::ROW };
        let w = ui.available_width();
        let (rect, resp) = ui.allocate_exact_size(vec2(w, h), Sense::click());
        let p = ui.painter_at(rect);
        if self.selected {
            p.rect_filled(rect, 0.0, t.accent_light);
        } else if resp.hovered() {
            p.rect_filled(rect, 0.0, t.hover);
        }
        let mut x = rect.min.x + 14.0 + self.indent;
        let cy = if self.sub.is_some() { rect.min.y + 15.0 } else { rect.center().y };
        let mut chev_hit = false;
        if let Some(open) = self.chevron {
            let r = Rect::from_center_size(pos2(x + 6.0, cy), vec2(12.0, 12.0));
            icons::paint(&p, r, if open { Icon::ChevronDown } else { Icon::ChevronRight }, t.text2);
            let hit = Rect::from_center_size(r.center(), vec2(22.0, h));
            chev_hit = resp.clicked() && ui.input(|i| i.pointer.interact_pos()).is_some_and(|pos| hit.contains(pos));
            x += 18.0;
        }
        if let Some(icon) = self.icon {
            icons::paint(&p, Rect::from_center_size(pos2(x + 8.0, cy), vec2(16.0, 16.0)), icon, if self.selected { t.accent_text } else { t.text1 });
            x += 26.0;
        }
        if let Some(c) = self.dot {
            p.circle_filled(pos2(x + 4.0, cy), 4.0, c);
            x += 16.0;
        }
        let right = if let Some(n) = &self.count {
            let g = p.layout_no_wrap(n.clone(), theme::body(theme::CAPTION), if self.selected { t.accent_text } else { t.text2 });
            let at = pos2(rect.max.x - 12.0 - g.size().x, cy - g.size().y / 2.0);
            let w = g.size().x;
            p.galley(at, g, t.text2);
            w + 20.0
        } else {
            12.0
        };
        let font = if self.strong { theme::bold(theme::TEXT) } else { theme::body(theme::TEXT) };
        let max = rect.max.x - right - x;
        let label = ellipsis(ui, self.text, &font, max);
        p.text(pos2(x, cy), Align2::LEFT_CENTER, label, font, if self.selected { t.accent_text } else { t.text1 });
        if let Some(sub) = self.sub {
            let f = theme::body(theme::CAPTION);
            let s = ellipsis(ui, sub, &f, max);
            p.text(pos2(x, rect.min.y + 32.0), Align2::LEFT_CENTER, s, f, t.text2);
        }
        (resp.on_hover_cursor(egui::CursorIcon::PointingHand), chev_hit)
    }
}

/// Le titre d'une section (« Mémoire », « Rétroliens »…), 12 px TEXT3, et un compte à droite.
pub fn section(ui: &mut Ui, t: &Tokens, text: &str, count: Option<usize>) {
    let w = ui.available_width();
    let (rect, _) = ui.allocate_exact_size(vec2(w, 30.0), Sense::hover());
    let p = ui.painter();
    p.text(pos2(rect.min.x + 14.0, rect.max.y - 9.0), Align2::LEFT_BOTTOM, text, theme::body(theme::CAPTION), t.text3);
    if let Some(n) = count {
        p.text(pos2(rect.max.x - 12.0, rect.max.y - 9.0), Align2::RIGHT_BOTTOM, n.to_string(), theme::body(theme::CAPTION), t.text3);
    }
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Primary,
    Secondary,
    Quiet,
    Danger,
}

/// Un bouton de 32 px (30 en petit) : une icône, un texte, une touche ; `kind` : principal (accent), ordinaire,
/// discret (sans bord), danger (texte rouge).
pub fn button(ui: &mut Ui, t: &Tokens, icon: Option<Icon>, text: &str, kind: Kind, enabled: bool) -> Response {
    let font = theme::body(theme::SMALL);
    let tw = if text.is_empty() { 0.0 } else { text_width(ui, text, font.clone()) };
    let pad = if text.is_empty() { 8.0 } else { 14.0 };
    let w = pad * 2.0 + tw + if icon.is_some() { if text.is_empty() { 16.0 } else { 24.0 } } else { 0.0 };
    let (rect, resp) = ui.allocate_exact_size(vec2(w, theme::CONTROL), if enabled { Sense::click() } else { Sense::hover() });
    let p = ui.painter();
    let hov = enabled && resp.hovered();
    let (fill, stroke, ink) = match kind {
        Kind::Primary => (if hov { t.accent_dark } else { t.accent }, Stroke::NONE, t.on_accent),
        Kind::Secondary => (if hov { t.hover } else { t.raised }, Stroke::new(1.0, t.line_strong), t.text1),
        Kind::Quiet => (if hov { t.hover } else { Color32::TRANSPARENT }, Stroke::NONE, t.text1),
        Kind::Danger => (if hov { t.hover } else { t.raised }, Stroke::new(1.0, t.line_strong), t.danger_text),
    };
    let fill = if enabled { fill } else { fill.gamma_multiply(0.6) };
    let ink = if enabled { ink } else { t.text3 };
    p.rect(rect, CornerRadius::same(theme::RADIUS), fill, stroke, StrokeKind::Inside);
    let mut x = rect.min.x + pad;
    if let Some(i) = icon {
        icons::paint(p, Rect::from_min_size(pos2(x, rect.center().y - 7.0), vec2(14.0, 14.0)), i, ink);
        x += if text.is_empty() { 16.0 } else { 24.0 };
    }
    if !text.is_empty() {
        p.text(pos2(x, rect.center().y), Align2::LEFT_CENTER, text, font, ink);
    }
    if enabled {
        resp.on_hover_cursor(egui::CursorIcon::PointingHand)
    } else {
        resp
    }
}

/// Un bouton d'icône seule (28 × 28), avec une bulle d'aide.
pub fn icon_button(ui: &mut Ui, t: &Tokens, icon: Icon, tip: &str, on: bool) -> Response {
    let (rect, resp) = ui.allocate_exact_size(vec2(28.0, 28.0), Sense::click());
    let p = ui.painter();
    if on {
        p.rect_filled(rect, 6.0, t.accent_light);
    } else if resp.hovered() {
        p.rect_filled(rect, 6.0, t.hover);
    }
    icons::paint(p, Rect::from_center_size(rect.center(), vec2(16.0, 16.0)), icon, if on { t.accent_text } else { t.text1 });
    resp.on_hover_text(tip).on_hover_cursor(egui::CursorIcon::PointingHand)
}

/// Une pastille arrondie (22 px) : un fond, une encre, une icône facultative.
pub fn pill(ui: &mut Ui, text: &str, icon: Option<Icon>, fill: Color32, ink: Color32, stroke: Option<Color32>) -> Response {
    let font = theme::body(theme::CAPTION);
    let tw = text_width(ui, text, font.clone());
    let w = tw + 16.0 + if icon.is_some() { 17.0 } else { 0.0 };
    let (rect, resp) = ui.allocate_exact_size(vec2(w, 22.0), Sense::click());
    let p = ui.painter();
    p.rect(rect, CornerRadius::same(11), fill, stroke.map_or(Stroke::NONE, |c| Stroke::new(1.0, c)), StrokeKind::Inside);
    let mut x = rect.min.x + 8.0;
    if let Some(i) = icon {
        icons::paint(p, Rect::from_min_size(pos2(x, rect.center().y - 6.0), vec2(12.0, 12.0)), i, ink);
        x += 17.0;
    }
    p.text(pos2(x, rect.center().y), Align2::LEFT_CENTER, text, font, ink);
    resp
}

/// Une étiquette `#mot` (contour).
pub fn tag(ui: &mut Ui, t: &Tokens, name: &str) -> Response {
    pill(ui, &format!("#{name}"), None, t.surface, t.text2, Some(t.line_strong)).on_hover_cursor(egui::CursorIcon::PointingHand)
}

/// Le badge de visibilité d'une note ou d'une catégorie (« Vu par l'IA », « Privé », « Modèle local »…).
pub fn ai_badge(ui: &mut Ui, t: &Tokens, ai: &Ai, long: bool) -> Response {
    let (text, on) = ai_text(ai, long);
    if on {
        pill(ui, &text, Some(Icon::Sparkle), t.ai_bg, t.ai_ink, None)
    } else {
        pill(ui, &text, Some(Icon::Lock), t.priv_bg, t.priv_ink, None)
    }
}

/// Le texte d'un `ai:` et s'il est vu par un agent.
pub fn ai_text(ai: &Ai, long: bool) -> (String, bool) {
    match ai {
        Ai::Yes => (if long { "Oui, tous les agents".into() } else { "Vu par l'IA".into() }, true),
        Ai::No => (if long { "Non, privé".into() } else { "Privé".into() }, false),
        Ai::Local => (if long { "Seulement un modèle local".into() } else { "Modèle local".into() }, true),
        Ai::Agents(a) => (format!("{}{}", if long { "Seulement " } else { "" }, a.join(", ")), true),
    }
}

/// Une pastille ronde de couleur (agent, domaine), alignée sur le texte.
pub fn dot(ui: &mut Ui, color: Color32) {
    let (rect, _) = ui.allocate_exact_size(vec2(10.0, 16.0), Sense::hover());
    ui.painter().circle_filled(rect.center(), 4.0, color);
}

/// Une touche (`Ctrl+O`).
pub fn kbd(ui: &mut Ui, t: &Tokens, text: &str) {
    let font = theme::body(theme::CAPTION);
    let w = text_width(ui, text, font.clone()) + 10.0;
    let (rect, _) = ui.allocate_exact_size(vec2(w, 18.0), Sense::hover());
    let p = ui.painter();
    p.rect(rect, CornerRadius::same(4), t.face, Stroke::new(1.0, t.line_strong), StrokeKind::Inside);
    p.text(rect.center(), Align2::CENTER_CENTER, text, font, t.text2);
}

/// Un filet horizontal.
pub fn hline(ui: &mut Ui, t: &Tokens) {
    let w = ui.available_width();
    let (rect, _) = ui.allocate_exact_size(vec2(w, 1.0), Sense::hover());
    ui.painter().rect_filled(rect, 0.0, t.line);
}

/// Un texte simple d'une police et d'une couleur, sans retour à la ligne si `max` est donné (ellipse).
pub fn text(ui: &mut Ui, s: &str, font: egui::FontId, color: Color32) -> Response {
    ui.add(egui::Label::new(egui::RichText::new(s).font(font).color(color)).selectable(false))
}

/// Un texte qui se coupe à la largeur.
pub fn wrapped(ui: &mut Ui, s: &str, font: egui::FontId, color: Color32) -> Response {
    ui.add(egui::Label::new(egui::RichText::new(s).font(font).color(color)).wrap().selectable(false))
}

/// Un lien (texte d'accent souligné au survol).
pub fn link(ui: &mut Ui, t: &Tokens, s: &str, font: egui::FontId) -> Response {
    let r = ui.add(egui::Label::new(egui::RichText::new(s).font(font).color(t.accent_text)).sense(Sense::click()).selectable(false));
    if r.hovered() {
        let y = r.rect.max.y - 1.0;
        ui.painter().line_segment([pos2(r.rect.min.x, y), pos2(r.rect.max.x, y)], Stroke::new(1.0, t.accent_text));
    }
    r.on_hover_cursor(egui::CursorIcon::PointingHand)
}

/// Un espace vertical.
pub fn gap(ui: &mut Ui, h: f32) {
    ui.add_space(h);
}

/// Un carré d'icône aligné sur une ligne de texte.
pub fn icon(ui: &mut Ui, icon: Icon, color: Color32, size: f32) {
    let (rect, _) = ui.allocate_exact_size(Vec2::splat(size + 2.0), Sense::hover());
    icons::paint(ui.painter(), Rect::from_center_size(rect.center(), Vec2::splat(size)), icon, color);
}
