// ui.h -- thème et fabriques de widgets (porté de scripts/ui/ui.gd : panneaux bleu nuit, boutons arrondis), icônes
// vectorielles (res_icon.gd), et le cadre de l'interface dans l'image (échelle, Label3D projetés).
#pragma once
#include "core/common.h"
#include "gfx/renderer.h"
#include "ui/control.h"

namespace UI {
extern const Color BG, BG2, BG_BTN, BORDER, BORDER_LIGHT, TEXT, DIM, ACCENT, GREEN, RED, GOLD, CYAN, PURPLE;
extern FontRef font, font_bold, font_title;

void init ();				// polices, thème
void begin_frame (int fb_w, int fb_h);	// échelle de l'interface (base 1600 × 900, comme stretch canvas_items)
void end_frame ();
void draw_labels (const std::vector<ProjectedLabel> &labels);
float ui_scale ();
Vec2 ui_size ();			// taille logique de l'écran
Vec2 to_ui (Vec2 px);			// pixels de la fenêtre -> unités logiques
Vec2 to_px (Vec2 ui);

StyleRef sb (Color bg, Color border = BORDER, float radius = 10, float bw = 2, float margin = 10);
std::shared_ptr<Label> label (const std::string &text, int size = 16, Color color = TEXT, bool bold = false);
std::shared_ptr<Label> title (const std::string &text, int size = 22, Color color = TEXT);
std::shared_ptr<Label> wrap (const std::string &text, int size = 14, Color color = DIM, float width = 260);
void style_button (Button &b, const std::string &kind = "normal", float margin_left = 10);
std::shared_ptr<Button> button (const std::string &text, const std::string &kind = "normal", int size = 16);
std::shared_ptr<Button> icon_button (const std::string &text, const std::string &icon_kind, const std::string &kind = "normal", int size = 16, float height = 42);
CtrlRef icon (const std::string &kind, float size = 20);
std::shared_ptr<HBoxContainer> hbox (int sep = 8);
std::shared_ptr<VBoxContainer> vbox (int sep = 6);
std::shared_ptr<PanelContainer> panel (Color bg = BG, Color border = BORDER, float margin = 12, float radius = 12);
std::shared_ptr<ProgressBar> progress (float height = 12, Color color = CYAN);
std::shared_ptr<HBoxContainer> cost_row (const Var &cost, const Var &colony = Var (), int size = 15);
std::shared_ptr<HBoxContainer> info_row (const std::string &icon_kind, const std::string &text, int size = 14, Color color = DIM);
std::shared_ptr<VBoxContainer> req_lines (const Var &reqs, bool only_missing = false);
std::shared_ptr<HBoxContainer> section (const std::string &text, const std::string &icon_kind, int size = 17);
std::shared_ptr<SpinBox> spin (float max_value, float value = 0, float width = 100);
void clear (Control &node);
CtrlRef spacer (float w = 0, float h = 0);
Color kind_color (const std::string &kind);
std::string kind_icon (const std::string &kind);
Color var_color (const Var &v);		// [r, g, b, a] -> Color
}

// l'icône vectorielle (ResIcon)
struct ResIcon : Control
{
	std::string kind;
	ResIcon (const std::string &k = "metal", float s = 20);
	void set_kind (const std::string &k) { kind = k; }
	void draw () override;
};
