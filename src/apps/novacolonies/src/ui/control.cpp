// control.cpp -- voir control.h.
#include "ui/control.h"
#include <algorithm>
#include <cmath>
#include "audio/sfx.h"
#include "core/var.h"

Theme g_theme;

StyleRef Theme::style (const std::string &cls, const std::string &name) const
{
	auto it = styles.find (cls + "/" + name);
	return it == styles.end () ? nullptr : it->second;
}

Color Theme::color (const std::string &cls, const std::string &name, Color def) const
{
	auto it = colors.find (cls + "/" + name);
	return it == colors.end () ? def : it->second;
}

int Theme::constant (const std::string &cls, const std::string &name, int def) const
{
	auto it = consts.find (cls + "/" + name);
	return it == consts.end () ? def : it->second;
}

// ---------------------------------------------------------------- Control

StyleRef Control::style (const std::string &n) const
{
	auto it = style_over.find (n);
	if (it != style_over.end ()) return it->second;
	return g_theme.style (cls, n);
}

Color Control::color (const std::string &n, Color def) const
{
	auto it = color_over.find (n);
	if (it != color_over.end ()) return it->second;
	return g_theme.color (cls, n, def);
}

int Control::constant (const std::string &n, int def) const
{
	auto it = const_over.find (n);
	if (it != const_over.end ()) return it->second;
	return g_theme.constant (cls, n, def);
}

int Control::font_size (const std::string &n) const
{
	auto it = font_size_over.find (n);
	if (it != font_size_over.end ()) return it->second;
	return g_theme.font_size;
}

FontRef Control::font (const std::string &n) const
{
	auto it = font_over.find (n);
	if (it != font_over.end ()) return it->second;
	return g_theme.font;
}

Vec2 Control::get_combined_minimum_size ()
{
	Vec2 c = content_min ();
	return Vec2 (std::max (c.x, custom_min.x), std::max (c.y, custom_min.y));
}

void Control::add_child (const CtrlRef &c)
{
	if (c->parent) c->parent->remove_child (c.get ());
	c->parent = this;
	children.push_back (c);
}

void Control::move_child (const CtrlRef &c, int index)
{
	auto it = std::find (children.begin (), children.end (), c);
	if (it == children.end ()) return;
	children.erase (it);
	if (index < 0) index += (int) children.size () + 1;
	index = std::clamp (index, 0, (int) children.size ());
	children.insert (children.begin () + index, c);
}

void Control::remove_child (Control *c)
{
	for (size_t i = 0; i < children.size (); i++)
		if (children[i].get () == c)
		{
			c->parent = nullptr;
			children.erase (children.begin () + i);
			return;
		}
}

void Control::clear_children ()
{
	for (auto &c : children)
	{
		c->parent = nullptr;
		c->freed = true;
	}
	children.clear ();
}

bool Control::is_visible_in_tree () const
{
	for (const Control *c = this; c; c = c->parent)
		if (!c->visible || c->freed) return false;
	return true;
}

void Control::set_visible (bool v)
{
	if (visible == v) return;
	visible = v;
	if (on_visibility_changed) on_visibility_changed ();
}

Vec2 Control::global_position () const
{
	Vec2 p = pos;
	for (const Control *c = parent; c; c = c->parent) p += c->pos;
	return p;
}

static Vec2 parent_size (const Control &c) { return c.parent ? c.parent->size : Vec2 (); }

void Control::set_position (Vec2 p)
{
	Vec2 ps = parent_size (*this);
	float w = size.x, h = size.y;
	offset[0] = p.x - anchor[0] * ps.x;
	offset[1] = p.y - anchor[1] * ps.y;
	offset[2] = p.x + w - anchor[2] * ps.x;
	offset[3] = p.y + h - anchor[3] * ps.y;
	pos = p;
}

void Control::set_size (Vec2 s)
{
	Vec2 ps = parent_size (*this);
	offset[2] = pos.x + s.x - anchor[2] * ps.x;
	offset[3] = pos.y + s.y - anchor[3] * ps.y;
	if (anchor[0] == 0 && anchor[2] == 0) offset[2] = offset[0] + s.x;
	if (anchor[1] == 0 && anchor[3] == 0) offset[3] = offset[1] + s.y;
	size = s;
}

void Control::set_global_position (Vec2 p)
{
	set_position (parent ? p - parent->global_position () : p);
}

static void preset_anchors (Preset p, float a[4], int &gh, int &gv)
{
	float l = 0, t = 0, r = 0, b = 0;
	switch (p)
	{
	case PRESET_TOP_LEFT: break;
	case PRESET_TOP_RIGHT: l = r = 1; break;
	case PRESET_BOTTOM_LEFT: t = b = 1; break;
	case PRESET_BOTTOM_RIGHT: l = r = t = b = 1; break;
	case PRESET_CENTER_LEFT: t = b = 0.5f; break;
	case PRESET_CENTER_TOP: l = r = 0.5f; break;
	case PRESET_CENTER_RIGHT: l = r = 1; t = b = 0.5f; break;
	case PRESET_CENTER_BOTTOM: l = r = 0.5f; t = b = 1; break;
	case PRESET_CENTER: l = r = t = b = 0.5f; break;
	case PRESET_LEFT_WIDE: b = 1; break;
	case PRESET_TOP_WIDE: r = 1; break;
	case PRESET_RIGHT_WIDE: l = r = 1; b = 1; break;
	case PRESET_BOTTOM_WIDE: t = b = 1; r = 1; break;
	case PRESET_VCENTER_WIDE: t = b = 0.5f; r = 1; break;
	case PRESET_HCENTER_WIDE: l = r = 0.5f; b = 1; break;
	case PRESET_FULL_RECT: r = b = 1; break;
	}
	a[0] = l;
	a[1] = t;
	a[2] = r;
	a[3] = b;
	gh = (l == 1 && r == 1) ? GROW_BEGIN : (l == 0.5f && r == 0.5f) ? GROW_BOTH : GROW_END;
	gv = (t == 1 && b == 1) ? GROW_BEGIN : (t == 0.5f && b == 0.5f) ? GROW_BOTH : GROW_END;
}

void Control::set_anchors_preset (Preset p, bool)
{
	preset_anchors (p, anchor, grow_h, grow_v);
}

void Control::set_offsets_preset (Preset p, float m)
{
	float a[4];
	int gh, gv;
	preset_anchors (p, a, gh, gv);
	Vec2 ms = get_combined_minimum_size ();
	// horizontal
	if (a[0] == 0 && a[2] == 0) { offset[0] = m; offset[2] = m + ms.x; }
	else if (a[0] == 1 && a[2] == 1) { offset[0] = -m - ms.x; offset[2] = -m; }
	else if (a[0] == 0.5f && a[2] == 0.5f) { offset[0] = -ms.x / 2; offset[2] = ms.x / 2; }
	else { offset[0] = m; offset[2] = -m; }
	if (a[1] == 0 && a[3] == 0) { offset[1] = m; offset[3] = m + ms.y; }
	else if (a[1] == 1 && a[3] == 1) { offset[1] = -m - ms.y; offset[3] = -m; }
	else if (a[1] == 0.5f && a[3] == 0.5f) { offset[1] = -ms.y / 2; offset[3] = ms.y / 2; }
	else { offset[1] = m; offset[3] = -m; }
}

void Control::set_anchors_and_offsets_preset (Preset p, float margin)
{
	set_anchors_preset (p);
	set_offsets_preset (p, margin);
}

static Control *s_focus;
static bool s_accepted;
void Control::accept_event () { s_accepted = true; }
void Control::grab_focus () { s_focus = this; }
bool Control::has_focus () const { return s_focus == this; }

Control *Control::find_by_name (const std::string &n)
{
	if (name == n) return this;
	for (auto &c : children)
		if (auto r = c->find_by_name (n)) return r;
	return nullptr;
}

void Control::fit_children ()
{
	for (auto &cp : children)
	{
		Control &c = *cp;
		if (!c.visible) continue;
		Vec2 ps = c.top_level ? UIRoot::root ().size : size;
		float l = c.anchor[0] * ps.x + c.offset[0], t = c.anchor[1] * ps.y + c.offset[1];
		float r = c.anchor[2] * ps.x + c.offset[2], b = c.anchor[3] * ps.y + c.offset[3];
		Vec2 ms = c.get_combined_minimum_size ();
		if (r - l < ms.x)
		{
			if (c.grow_h == GROW_BEGIN) l = r - ms.x;
			else if (c.grow_h == GROW_BOTH)
			{
				float cx = (l + r) / 2;
				l = cx - ms.x / 2;
				r = cx + ms.x / 2;
			}
			else r = l + ms.x;
		}
		if (b - t < ms.y)
		{
			if (c.grow_v == GROW_BEGIN) t = b - ms.y;
			else if (c.grow_v == GROW_BOTH)
			{
				float cy = (t + b) / 2;
				t = cy - ms.y / 2;
				b = cy + ms.y / 2;
			}
			else b = t + ms.y;
		}
		if (c.top_level)
		{
			Vec2 g = global_position ();
			l -= g.x;
			r -= g.x;
			t -= g.y;
			b -= g.y;
		}
		Vec2 old = c.size;
		c.pos = Vec2 (l, t);
		c.size = Vec2 (r - l, b - t);
		if ((old.x != c.size.x || old.y != c.size.y) && c.on_resized) c.on_resized ();
	}
}

bool Control::gui_input (const InputEvent &e)
{
	if (on_gui_input)
	{
		bool was = s_accepted;
		s_accepted = false;
		on_gui_input (e);
		bool acc = s_accepted;
		s_accepted = was || acc;
		return acc;
	}
	return false;
}

// ---------------------------------------------------------------- conteneurs

void Container::fit_child (Control &c, const Rect2 &r)
{
	Vec2 ms = c.get_combined_minimum_size ();
	Rect2 out = r;
	if (!(c.size_h & SIZE_FILL))
	{
		out.size.x = std::min (ms.x, r.size.x);
		if (c.size_h & SIZE_SHRINK_CENTER) out.pos.x += (r.size.x - out.size.x) / 2;
		else if (c.size_h & SIZE_SHRINK_END) out.pos.x += r.size.x - out.size.x;
	}
	if (!(c.size_v & SIZE_FILL))
	{
		out.size.y = std::min (ms.y, r.size.y);
		if (c.size_v & SIZE_SHRINK_CENTER) out.pos.y += (r.size.y - out.size.y) / 2;
		else if (c.size_v & SIZE_SHRINK_END) out.pos.y += r.size.y - out.size.y;
	}
	Vec2 old = c.size;
	c.pos = out.pos;
	c.size = out.size;
	if ((old.x != c.size.x || old.y != c.size.y) && c.on_resized) c.on_resized ();
}

static bool laid_out (const Control &c) { return c.visible && !c.top_level && !c.freed; }

Vec2 BoxContainer::content_min ()
{
	int sep = constant ("separation", 4);
	Vec2 m;
	int n = 0;
	for (auto &c : children)
	{
		if (!laid_out (*c)) continue;
		Vec2 cm = c->get_combined_minimum_size ();
		if (vertical)
		{
			m.y += cm.y;
			m.x = std::max (m.x, cm.x);
		}
		else
		{
			m.x += cm.x;
			m.y = std::max (m.y, cm.y);
		}
		n++;
	}
	if (n > 1) (vertical ? m.y : m.x) += sep * (n - 1);
	return m;
}

void BoxContainer::fit_children ()
{
	int sep = constant ("separation", 4);
	std::vector<Control *> kids;
	for (auto &c : children)
		if (laid_out (*c)) kids.push_back (c.get ());
	if (kids.empty ()) return;
	float avail = (vertical ? size.y : size.x) - sep * (float) (kids.size () - 1);
	std::vector<float> mins (kids.size ());
	float total_min = 0, total_ratio = 0;
	for (size_t i = 0; i < kids.size (); i++)
	{
		Vec2 cm = kids[i]->get_combined_minimum_size ();
		mins[i] = vertical ? cm.y : cm.x;
		total_min += mins[i];
		int flags = vertical ? kids[i]->size_v : kids[i]->size_h;
		if (flags & SIZE_EXPAND) total_ratio += kids[i]->stretch_ratio;
	}
	float extra = std::max (0.f, avail - total_min);
	std::vector<float> sizes = mins;
	if (total_ratio > 0)
	{
		// comme Godot : les extensibles se partagent la place, sans descendre sous leur minimum
		std::vector<bool> fixed (kids.size (), false);
		float space = avail;
		for (size_t i = 0; i < kids.size (); i++)
		{
			int flags = vertical ? kids[i]->size_v : kids[i]->size_h;
			if (!(flags & SIZE_EXPAND))
			{
				fixed[i] = true;
				space -= mins[i];
			}
		}
		for (int iter = 0; iter < 8; iter++)
		{
			float ratio = 0;
			for (size_t i = 0; i < kids.size (); i++)
				if (!fixed[i]) ratio += kids[i]->stretch_ratio;
			bool again = false;
			for (size_t i = 0; i < kids.size (); i++)
			{
				if (fixed[i]) continue;
				float s = ratio > 0 ? space * kids[i]->stretch_ratio / ratio : 0;
				if (s < mins[i])
				{
					fixed[i] = true;
					space -= mins[i];
					again = true;
				}
				else sizes[i] = s;
			}
			if (!again) break;
		}
		extra = 0;
	}
	float cur = 0;
	if (total_ratio <= 0)
	{
		if (alignment == ALIGN_CENTER) cur = extra / 2;
		else if (alignment == ALIGN_END) cur = extra;
	}
	for (size_t i = 0; i < kids.size (); i++)
	{
		Rect2 r = vertical ? Rect2 (0, cur, size.x, sizes[i]) : Rect2 (cur, 0, sizes[i], size.y);
		fit_child (*kids[i], r);
		cur += sizes[i] + sep;
	}
}

static float mc (const Control &c, const char *n) { return (float) c.constant (n, 0); }

Vec2 MarginContainer::content_min ()
{
	Vec2 m;
	for (auto &c : children)
		if (laid_out (*c))
		{
			Vec2 cm = c->get_combined_minimum_size ();
			m = Vec2 (std::max (m.x, cm.x), std::max (m.y, cm.y));
		}
	return m + Vec2 (mc (*this, "margin_left") + mc (*this, "margin_right"), mc (*this, "margin_top") + mc (*this, "margin_bottom"));
}

void MarginContainer::fit_children ()
{
	Rect2 r (mc (*this, "margin_left"), mc (*this, "margin_top"), size.x - mc (*this, "margin_left") - mc (*this, "margin_right"),
		size.y - mc (*this, "margin_top") - mc (*this, "margin_bottom"));
	for (auto &c : children)
		if (laid_out (*c)) fit_child (*c, r);
}

Vec2 CenterContainer::content_min ()
{
	Vec2 m;
	for (auto &c : children)
		if (laid_out (*c))
		{
			Vec2 cm = c->get_combined_minimum_size ();
			m = Vec2 (std::max (m.x, cm.x), std::max (m.y, cm.y));
		}
	return m;
}

void CenterContainer::fit_children ()
{
	for (auto &c : children)
		if (laid_out (*c))
		{
			Vec2 cm = c->get_combined_minimum_size ();
			c->pos = Vec2 (std::floor ((size.x - cm.x) / 2), std::floor ((size.y - cm.y) / 2));
			c->size = cm;
		}
}

Vec2 PanelContainer::content_min ()
{
	StyleRef sb = style ("panel");
	Vec2 m;
	for (auto &c : children)
		if (laid_out (*c))
		{
			Vec2 cm = c->get_combined_minimum_size ();
			m = Vec2 (std::max (m.x, cm.x), std::max (m.y, cm.y));
		}
	return sb ? m + sb->minimum_size () : m;
}

void PanelContainer::fit_children ()
{
	StyleRef sb = style ("panel");
	Rect2 r (Vec2 (), size);
	if (sb) r = Rect2 (sb->content_margin (0), sb->content_margin (1), size.x - sb->content_margin (0) - sb->content_margin (2), size.y - sb->content_margin (1) - sb->content_margin (3));
	for (auto &c : children)
		if (laid_out (*c)) fit_child (*c, r);
}

void PanelContainer::draw ()
{
	if (StyleRef sb = style ("panel")) Canvas::style_box (*sb, Rect2 (Vec2 (), size));
}

Vec2 GridContainer::content_min ()
{
	int hs = constant ("h_separation", 4), vs = constant ("v_separation", 4);
	std::vector<float> cw (columns, 0);
	std::vector<float> rh;
	int i = 0;
	for (auto &c : children)
	{
		if (!laid_out (*c)) continue;
		Vec2 cm = c->get_combined_minimum_size ();
		int col = i % columns, row = i / columns;
		if ((int) rh.size () <= row) rh.push_back (0);
		cw[col] = std::max (cw[col], cm.x);
		rh[row] = std::max (rh[row], cm.y);
		i++;
	}
	float w = 0, h = 0;
	int used_cols = std::min (columns, i);
	for (int k = 0; k < used_cols; k++) w += cw[k];
	for (float r : rh) h += r;
	if (used_cols > 1) w += hs * (used_cols - 1);
	if (rh.size () > 1) h += vs * (rh.size () - 1);
	return Vec2 (w, h);
}

void GridContainer::fit_children ()
{
	int hs = constant ("h_separation", 4), vs = constant ("v_separation", 4);
	std::vector<Control *> kids;
	for (auto &c : children)
		if (laid_out (*c)) kids.push_back (c.get ());
	if (kids.empty ()) return;
	int cols = std::max (1, columns);
	int rows = ((int) kids.size () + cols - 1) / cols;
	std::vector<float> cw (cols, 0), rh (rows, 0);
	std::vector<bool> cexp (cols, false), rexp (rows, false);
	for (size_t i = 0; i < kids.size (); i++)
	{
		Vec2 cm = kids[i]->get_combined_minimum_size ();
		int col = (int) i % cols, row = (int) i / cols;
		cw[col] = std::max (cw[col], cm.x);
		rh[row] = std::max (rh[row], cm.y);
		if (kids[i]->size_h & SIZE_EXPAND) cexp[col] = true;
		if (kids[i]->size_v & SIZE_EXPAND) rexp[row] = true;
	}
	int ucols = std::min (cols, (int) kids.size ());
	float tw = 0, th = 0;
	int nce = 0, nre = 0;
	for (int k = 0; k < ucols; k++) { tw += cw[k]; nce += cexp[k]; }
	for (int k = 0; k < rows; k++) { th += rh[k]; nre += rexp[k]; }
	float exw = std::max (0.f, size.x - tw - hs * (ucols - 1)), exh = std::max (0.f, size.y - th - vs * (rows - 1));
	if (nce)
		for (int k = 0; k < ucols; k++)
			if (cexp[k]) cw[k] += exw / nce;
	if (nre)
		for (int k = 0; k < rows; k++)
			if (rexp[k]) rh[k] += exh / nre;
	float y = 0;
	for (int row = 0; row < rows; row++)
	{
		float x = 0;
		for (int col = 0; col < ucols; col++)
		{
			size_t i = (size_t) row * cols + col;
			if (i >= kids.size ()) break;
			fit_child (*kids[i], Rect2 (x, y, cw[col], rh[row]));
			x += cw[col] + hs;
		}
		y += rh[row] + vs;
	}
}

static const float BAR_W = 10;

Vec2 ScrollContainer::content_min ()
{
	Vec2 m;
	for (auto &c : children)
		if (laid_out (*c))
		{
			Vec2 cm = c->get_combined_minimum_size ();
			if (!horizontal_enabled) m.x = std::max (m.x, cm.x + (vscroll_visible ? BAR_W : 0));
		}
	return m;
}

float ScrollContainer::max_scroll () const
{
	for (auto &c : children)
		if (laid_out (*c)) return std::max (0.f, c->size.y - size.y);
	return 0;
}

void ScrollContainer::fit_children ()
{
	for (auto &c : children)
	{
		if (!laid_out (*c)) continue;
		Vec2 cm = c->get_combined_minimum_size ();
		vscroll_visible = cm.y > size.y + 0.5f;
		float w = size.x - (vscroll_visible ? BAR_W : 0);
		if (horizontal_enabled) w = std::max (w, cm.x);
		float h = std::max (cm.y, size.y);
		scroll_v = std::clamp (scroll_v, 0.f, std::max (0.f, h - size.y));
		Vec2 old = c->size;
		c->pos = Vec2 (-scroll_h, -std::round (scroll_v));
		c->size = Vec2 (w, h);
		if ((old.x != c->size.x || old.y != c->size.y) && c->on_resized) c->on_resized ();
		break;
	}
}

void ScrollContainer::draw_after ()
{
	if (!vscroll_visible) return;
	float ms = max_scroll ();
	Rect2 track (size.x - BAR_W + 2, 2, BAR_W - 4, size.y - 4);
	if (StyleRef s = g_theme.style ("VScrollBar", "scroll")) Canvas::style_box (*s, track);
	float content = size.y + ms;
	float gh = std::max (24.f, track.size.y * size.y / std::max (1.f, content));
	float gy = track.pos.y + (track.size.y - gh) * (ms > 0 ? scroll_v / ms : 0);
	StyleRef g = g_theme.style ("VScrollBar", dragging_bar ? "grabber_pressed" : hovered ? "grabber_hover" : "grabber");
	if (g) Canvas::style_box (*g, Rect2 (track.pos.x, gy, track.size.x, gh));
}

bool ScrollContainer::gui_input (const InputEvent &e)
{
	if (Control::gui_input (e)) return true;
	if (e.type == InputEvent::MOUSE_BUTTON && e.pressed && (e.button == MB_WHEEL_UP || e.button == MB_WHEEL_DOWN))
	{
		if (!vscroll_visible) return false;
		scroll_v = std::clamp (scroll_v + (e.button == MB_WHEEL_UP ? -60.f : 60.f), 0.f, max_scroll ());
		return true;
	}
	Vec2 lp = to_local (e.pos);
	if (e.type == InputEvent::MOUSE_BUTTON && e.button == MB_LEFT)
	{
		if (e.pressed && vscroll_visible && lp.x >= size.x - BAR_W)
		{
			dragging_bar = true;
			drag_start = lp.y;
			drag_scroll = scroll_v;
			return true;
		}
		if (!e.pressed && dragging_bar)
		{
			dragging_bar = false;
			return true;
		}
	}
	if (e.type == InputEvent::MOUSE_MOTION && dragging_bar)
	{
		float ms = max_scroll ();
		float content = size.y + ms;
		scroll_v = std::clamp (drag_scroll + (lp.y - drag_start) * content / std::max (1.f, size.y), 0.f, ms);
		return true;
	}
	return false;
}

void ScrollContainer::ensure_visible (Control *c)
{
	if (children.empty ()) return;
	float top = c->global_position ().y - children[0]->global_position ().y;
	if (top < scroll_v) scroll_v = top;
	else if (top + c->size.y > scroll_v + size.y) scroll_v = top + c->size.y - size.y;
}

// ---------------------------------------------------------------- widgets simples

void Panel::draw ()
{
	if (StyleRef sb = style ("panel")) Canvas::style_box (*sb, Rect2 (Vec2 (), size));
}

void ColorRect::draw () { Canvas::rect (Rect2 (Vec2 (), size), color * self_modulate); }

// Label : lignes (retour automatique aux mots)
std::vector<std::string> Label::lines (float width)
{
	std::vector<std::string> out;
	FontRef f = font ();
	int fs = font_size ();
	for (auto &para : split (text, "\n"))
	{
		if (!autowrap || width <= 0)
		{
			out.push_back (para);
			continue;
		}
		std::string line;
		for (auto &word : split (para, " "))
		{
			std::string cand = line.empty () ? word : line + " " + word;
			if (!line.empty () && Fonts::text_width (f, fs, cand) > width + 0.01f)
			{
				out.push_back (line);
				line = word;
			}
			else line = cand;
		}
		out.push_back (line);
	}
	return out;
}

Vec2 Label::content_min ()
{
	FontRef f = font ();
	int fs = font_size ();
	float lh = Fonts::line_height (f, fs);
	int spacing = constant ("line_spacing", 3);
	if (autowrap)
	{
		float w = size.x > 0 ? size.x : custom_min.x;
		auto ls = lines (w);
		int n = (int) ls.size ();
		if (max_lines > 0) n = std::min (n, max_lines);
		return Vec2 (0, n * lh + std::max (0, n - 1) * spacing);
	}
	float w = 0;
	auto ls = lines (0);
	for (auto &l : ls) w = std::max (w, Fonts::text_width (f, fs, l));
	int n = (int) ls.size ();
	Vec2 m (clip_text ? 0 : std::ceil (w), n * lh + std::max (0, n - 1) * spacing);
	if (StyleRef sb = style ("normal"))
		if (!sb->empty) m += sb->minimum_size ();
	return m;
}

void Label::draw ()
{
	StyleRef nsb = style ("normal");
	if (nsb && nsb->empty) nsb = nullptr;
	if (nsb) Canvas::style_box (*nsb, Rect2 (Vec2 (), size));
	if (text.empty ()) return;
	if (nsb)
	{
		// (le texte dans les marges de la boîte)
		Canvas::push_transform (Vec2 (nsb->content_margin (0), nsb->content_margin (1)));
		Vec2 keep = size;
		size = size - nsb->minimum_size ();
		StyleRef none;
		style_over["normal"] = std::make_shared<StyleBox> ();
		style_over["normal"]->empty = true;
		draw ();
		style_over["normal"] = nsb;
		size = keep;
		Canvas::pop_transform ();
		return;
	}
	FontRef f = font ();
	int fs = font_size ();
	float lh = Fonts::line_height (f, fs);
	int spacing = constant ("line_spacing", 3);
	auto ls = lines (autowrap ? size.x : 0);
	if (max_lines > 0 && (int) ls.size () > max_lines) ls.resize (max_lines);
	float total = ls.size () * lh + std::max (0, (int) ls.size () - 1) * spacing;
	float y = 0;
	if (v_align == ALIGN_CENTER) y = std::floor ((size.y - total) / 2);
	else if (v_align == ALIGN_END) y = size.y - total;
	Color col = color ("font_color", Color (1, 1, 1, 1)) * self_modulate;
	int outline = constant ("outline_size", 0);
	Color oc = color ("font_outline_color", Color (0, 0, 0, 1));
	float asc = Fonts::ascent (f, fs);
	if (clip_text) Canvas::push_clip (Rect2 (Vec2 (), size));
	size_t shown = 0, total_chars = 0;
	for (auto &l : ls) total_chars += utf8_len (l);
	size_t limit = visible_ratio >= 1 ? total_chars : (size_t) (total_chars * visible_ratio);
	for (auto &l : ls)
	{
		std::string t = l;
		size_t n = utf8_len (t);
		if (shown + n > limit) t = utf8_substr (t, 0, (int) (limit > shown ? limit - shown : 0));
		shown += n;
		float w = Fonts::text_width (f, fs, l);
		float x = 0;
		if (h_align == ALIGN_CENTER) x = std::floor ((size.x - w) / 2);
		else if (h_align == ALIGN_END) x = size.x - w;
		Canvas::text (f, fs, Vec2 (x, y + asc), t, col, outline, oc);
		y += lh + spacing;
	}
	if (clip_text) Canvas::pop_clip ();
}

Vec2 TextureRect::content_min ()
{
	if (expand || !texture) return Vec2 ();
	return Vec2 ((float) texture->w, (float) texture->h);
}

void TextureRect::draw ()
{
	unsigned id = texture ? texture->id : gl_tex;
	if (!id) return;
	Rect2 r (Vec2 (), size);
	if (texture && stretch != 0)
	{
		float ta = (float) texture->w / std::max (1, texture->h), ra = size.x / std::max (1.f, size.y);
		bool cover = stretch == 2;
		if ((ta > ra) != cover) r.size = Vec2 (size.x, size.x / ta);
		else r.size = Vec2 (size.y * ta, size.y);
		r.pos = (size - r.size) * 0.5f;
	}
	if (stretch == 2) Canvas::push_clip (Rect2 (Vec2 (), size));
	Canvas::texture_id (id, r, self_modulate, !texture);	// (gl_tex : un rendu OpenGL, sa première ligne est en bas)
	if (stretch == 2) Canvas::pop_clip ();
}

// ---------------------------------------------------------------- Button

std::string Button::state () const
{
	if (disabled) return "disabled";
	if ((held && hovered) || (toggle_mode && button_pressed)) return "pressed";
	if (hovered) return "hover";
	return "normal";
}

Vec2 Button::content_min ()
{
	StyleRef sb = style ("normal");
	FontRef f = font ();
	int fs = font_size ();
	float tw = text.empty () ? 0 : Fonts::text_width (f, fs, text);
	float th = Fonts::line_height (f, fs);
	if (icon)
	{
		tw += icon->w + (text.empty () ? 0 : constant ("h_separation", 4));
		th = std::max (th, (float) icon->h);
	}
	Vec2 m (clip_text ? 0 : std::ceil (tw), std::ceil (th));
	if (sb) m += sb->minimum_size ();
	return m;
}

void Button::draw ()
{
	std::string st = state ();
	if (!flat)
		if (StyleRef sb = style (st)) Canvas::style_box (*sb, Rect2 (Vec2 (), size));
	StyleRef sb = style ("normal");
	float ml = sb ? sb->content_margin (0) : 0, mr = sb ? sb->content_margin (2) : 0;
	FontRef f = font ();
	int fs = font_size ();
	Color col = color (st == "disabled" ? "font_disabled_color" : st == "hover" ? "font_hover_color" : st == "pressed" ? "font_pressed_color" : "font_color", Color (0.875f, 0.875f, 0.875f, 1));
	float tw = text.empty () ? 0 : Fonts::text_width (f, fs, text);
	float iw = icon ? (float) icon->w : 0, gap = icon && !text.empty () ? (float) constant ("h_separation", 4) : 0;
	float total = tw + iw + gap;
	float x = ml;
	if (alignment == ALIGN_CENTER) x = ml + std::floor ((size.x - ml - mr - total) / 2);
	else if (alignment == ALIGN_END) x = size.x - mr - total;
	if (icon)
	{
		Canvas::texture (icon, Rect2 (x, std::floor ((size.y - icon->h) / 2), (float) icon->w, (float) icon->h), Color (1, 1, 1, disabled ? 0.5f : 1));
		x += iw + gap;
	}
	if (!text.empty ())
	{
		float asc = Fonts::ascent (f, fs), lh = Fonts::line_height (f, fs);
		float mt = sb ? sb->content_margin (1) : 0, mb = sb ? sb->content_margin (3) : 0;
		float y = mt + std::floor ((size.y - mt - mb - lh) / 2) + asc;
		if (clip_text) Canvas::push_clip (Rect2 (Vec2 (ml, 0), Vec2 (size.x - ml - mr, size.y)));
		Canvas::text (f, fs, Vec2 (x, y), text, col * self_modulate, constant ("outline_size", 0), color ("font_outline_color", Color (0, 0, 0, 1)));
		if (clip_text) Canvas::pop_clip ();
	}
}

bool Button::gui_input (const InputEvent &e)
{
	if (Control::gui_input (e)) return true;
	if (e.type != InputEvent::MOUSE_BUTTON || e.button != MB_LEFT) return false;
	if (disabled) return true;
	if (e.pressed)
	{
		held = true;
		if (on_button_down) on_button_down ();
		return true;
	}
	bool was = held;
	held = false;
	if (on_button_up) on_button_up ();
	if (was && hovered)
	{
		Sfx::ui ("click");
		if (toggle_mode)
		{
			button_pressed = !button_pressed;
			if (on_toggled) on_toggled (button_pressed);
		}
		if (on_pressed) on_pressed ();
	}
	return true;
}

// ---------------------------------------------------------------- ProgressBar, HSlider

Vec2 ProgressBar::content_min ()
{
	StyleRef bg = style ("background");
	return bg ? bg->minimum_size () + Vec2 (0, 1) : Vec2 (1, 1);
}

void ProgressBar::draw ()
{
	if (StyleRef bg = style ("background")) Canvas::style_box (*bg, Rect2 (Vec2 (), size));
	float ratio = max_value > min_value ? (value - min_value) / (max_value - min_value) : 0;
	ratio = std::clamp (ratio, 0.f, 1.f);
	if (ratio > 0)
		if (StyleRef fill = style ("fill"))
		{
			float w = std::max (size.x * ratio, fill->minimum_size ().x);
			Canvas::style_box (*fill, Rect2 (0, 0, std::round (w), size.y));
		}
	if (show_percentage)
	{
		FontRef f = font ();
		int fs = font_size ();
		std::string t = std::to_string ((int) std::round (ratio * 100)) + " %";
		float w = Fonts::text_width (f, fs, t);
		Canvas::text (f, fs, Vec2 ((size.x - w) / 2, (size.y - Fonts::line_height (f, fs)) / 2 + Fonts::ascent (f, fs)), t, color ("font_color", Color (1, 1, 1, 1)));
	}
}

void HSlider::set_value (float v, bool emit)
{
	if (step > 0) v = std::round ((v - min_value) / step) * step + min_value;
	v = std::clamp (v, min_value, max_value);
	if (v == value) return;
	value = v;
	if (emit && on_value_changed) on_value_changed (v);
}

void HSlider::draw ()
{
	float cy = size.y / 2;
	float ratio = max_value > min_value ? (value - min_value) / (max_value - min_value) : 0;
	StyleRef track = g_theme.style ("HSlider", "slider");
	if (track) Canvas::style_box (*track, Rect2 (0, cy - 3, size.x, 6));
	else Canvas::style_box (*make_sb (Color (0.03f, 0.04f, 0.08f), Color (0.2f, 0.25f, 0.4f), 3, 1, 0), Rect2 (0, cy - 3, size.x, 6));
	StyleRef area = g_theme.style ("HSlider", "grabber_area");
	if (area) Canvas::style_box (*area, Rect2 (0, cy - 3, size.x * ratio, 6));
	Color gcol = hovered || dragging ? Color (1, 1, 1, 1) : Color (0.85f, 0.9f, 1, 1);
	Canvas::circle (Vec2 (size.x * ratio, cy), 8, Color (0.15f, 0.2f, 0.34f));
	Canvas::circle (Vec2 (size.x * ratio, cy), 6, gcol);
}

bool HSlider::gui_input (const InputEvent &e)
{
	if (Control::gui_input (e)) return true;
	Vec2 lp = to_local (e.pos);
	auto at = [&] () { set_value (min_value + (max_value - min_value) * std::clamp (lp.x / std::max (1.f, size.x), 0.f, 1.f)); };
	if (e.type == InputEvent::MOUSE_BUTTON && e.button == MB_LEFT)
	{
		dragging = e.pressed;
		if (e.pressed) at ();
		else if (on_drag_ended) on_drag_ended (true);
		return true;
	}
	if (e.type == InputEvent::MOUSE_MOTION && dragging)
	{
		at ();
		return true;
	}
	if (e.type == InputEvent::MOUSE_BUTTON && e.pressed && (e.button == MB_WHEEL_UP || e.button == MB_WHEEL_DOWN))
	{
		set_value (value + (e.button == MB_WHEEL_UP ? step : -step));
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- LineEdit, SpinBox

Vec2 LineEdit::content_min ()
{
	StyleRef sb = style ("normal");
	Vec2 m (40, Fonts::line_height (font (), font_size ()));
	return sb ? m + sb->minimum_size () : m;
}

void LineEdit::draw ()
{
	StyleRef sb = style (has_focus () ? "focus" : "normal");
	if (sb) Canvas::style_box (*sb, Rect2 (Vec2 (), size));
	StyleRef nb = style ("normal");
	float ml = nb ? nb->content_margin (0) : 4;
	FontRef f = font ();
	int fs = font_size ();
	float asc = Fonts::ascent (f, fs), lh = Fonts::line_height (f, fs);
	float y = std::floor ((size.y - lh) / 2) + asc;
	bool empty = text.empty ();
	std::string t = empty ? placeholder : text;
	Color col = empty ? color ("font_placeholder_color", Color (0.6f, 0.6f, 0.65f, 0.6f)) : color ("font_color", Color (1, 1, 1, 1));
	float tw = Fonts::text_width (f, fs, t);
	float x = ml;
	if (h_align == ALIGN_CENTER) x = std::floor ((size.x - tw) / 2);
	else if (h_align == ALIGN_END) x = size.x - ml - tw;
	Canvas::push_clip (Rect2 (Vec2 (2, 0), Vec2 (size.x - 4, size.y)));
	if (all_selected && !empty && has_focus ()) Canvas::rect (Rect2 (x, y - asc, tw, lh), Color (0.3f, 0.5f, 0.9f, 0.6f));
	Canvas::text (f, fs, Vec2 (x, y), t, col);
	if (has_focus ())
	{
		float cx = x + Fonts::text_width (f, fs, utf8_substr (text, 0, (int) caret));
		static double blink;
		blink += 0.016;
		if (std::fmod (blink, 1.0) < 0.6) Canvas::rect (Rect2 (cx, y - asc, 1.5f, lh), color ("caret_color", Color (1, 1, 1, 1)));
	}
	Canvas::pop_clip ();
}

bool LineEdit::gui_input (const InputEvent &e)
{
	if (Control::gui_input (e)) return true;
	if (e.type == InputEvent::MOUSE_BUTTON && e.button == MB_LEFT && e.pressed)
	{
		if (!editable) return true;
		bool first = !has_focus ();
		grab_focus ();
		caret = utf8_len (text);
		all_selected = first && select_all_on_focus;
		return true;
	}
	if (e.type == InputEvent::KEY && e.pressed && has_focus ())
	{
		if (!editable) return false;
		auto changed = [&] () { if (on_text_changed) on_text_changed (text); };
		if (e.key == Key::ENTER || e.key == Key::KP_ENTER)
		{
			if (on_text_submitted) on_text_submitted (text);
			return true;
		}
		if (e.key == Key::ESC)
		{
			UIRoot::set_focus (nullptr);
			return true;
		}
		if (e.key == Key::BACKSPACE)
		{
			if (all_selected) { text.clear (); caret = 0; all_selected = false; changed (); return true; }
			if (caret > 0)
			{
				text = utf8_substr (text, 0, (int) caret - 1) + utf8_substr (text, (int) caret);
				caret--;
				changed ();
			}
			return true;
		}
		if (e.key == Key::DEL)
		{
			if ((int) caret < utf8_len (text))
			{
				text = utf8_substr (text, 0, (int) caret) + utf8_substr (text, (int) caret + 1);
				changed ();
			}
			return true;
		}
		if (e.key == Key::LEFT) { if (caret > 0) caret--; all_selected = false; return true; }
		if (e.key == Key::RIGHT) { if ((int) caret < utf8_len (text)) caret++; all_selected = false; return true; }
		if (e.key == Key::HOME) { caret = 0; all_selected = false; return true; }
		if (e.key == Key::END) { caret = utf8_len (text); all_selected = false; return true; }
		if (e.ch >= 32 && e.ch != 127)
		{
			if (all_selected) { text.clear (); caret = 0; all_selected = false; }
			if (max_length > 0 && utf8_len (text) >= max_length) return true;
			std::string c;
			unsigned cp = e.ch;
			if (cp < 0x80) c += (char) cp;
			else if (cp < 0x800) { c += (char) (0xC0 | (cp >> 6)); c += (char) (0x80 | (cp & 63)); }
			else { c += (char) (0xE0 | (cp >> 12)); c += (char) (0x80 | ((cp >> 6) & 63)); c += (char) (0x80 | (cp & 63)); }
			text = utf8_substr (text, 0, (int) caret) + c + utf8_substr (text, (int) caret);
			caret++;
			changed ();
			return true;
		}
		return true;	// (le champ garde les touches tant qu'il a le focus)
	}
	return false;
}

SpinBox::SpinBox ()
{
	cls = "SpinBox";
	edit = mk<LineEdit> ();
	edit->h_align = ALIGN_BEGIN;
	edit->on_text_changed = [this] (const std::string &t) {
		std::string digits;
		for (char c : t)
			if ((c >= '0' && c <= '9') || c == '-' || c == '.') digits += c;
		if (digits.empty ()) return;
		set_value ((float) atof (digits.c_str ()), true);
	};
	edit->on_focus_exited = [this] () { sync_text (); };
	add_child (edit);
	sync_text ();
}

void SpinBox::sync_text ()
{
	char b[64];
	snprintf (b, sizeof b, rounded || step >= 1 ? "%.0f" : "%.2f", value);
	edit->text = prefix + b + suffix;
	edit->caret = utf8_len (edit->text);
}

void SpinBox::set_value (float v, bool emit)
{
	if (rounded) v = std::round (v);
	v = std::clamp (v, min_value, max_value);
	bool ch = v != value;
	value = v;
	if (!edit->has_focus ()) sync_text ();
	if (ch && emit && on_value_changed) on_value_changed (v);
}

Vec2 SpinBox::content_min ()
{
	Vec2 m = edit->get_combined_minimum_size ();
	return Vec2 (m.x + 18, m.y);
}

void SpinBox::fit_children ()
{
	edit->pos = Vec2 ();
	edit->size = Vec2 (size.x - 18, size.y);
}

void SpinBox::draw_after ()
{
	float x = size.x - 16;
	Color c (0.8f, 0.85f, 1, 1);
	Canvas::polygon ({ Vec2 (x + 2, size.y / 2 - 3), Vec2 (x + 14, size.y / 2 - 3), Vec2 (x + 8, size.y / 2 - 10) }, c);
	Canvas::polygon ({ Vec2 (x + 2, size.y / 2 + 3), Vec2 (x + 8, size.y / 2 + 10), Vec2 (x + 14, size.y / 2 + 3) }, c);
}

bool SpinBox::gui_input (const InputEvent &e)
{
	if (Control::gui_input (e)) return true;
	Vec2 lp = to_local (e.pos);
	if (e.type == InputEvent::MOUSE_BUTTON && e.pressed && e.button == MB_LEFT && lp.x >= size.x - 18)
	{
		float as = arrow_step > 0 ? arrow_step : step;
		set_value (value + (lp.y < size.y / 2 ? as : -as));
		Sfx::ui ("tick");
		return true;
	}
	if (e.type == InputEvent::MOUSE_BUTTON && e.pressed && (e.button == MB_WHEEL_UP || e.button == MB_WHEEL_DOWN))
	{
		set_value (value + (e.button == MB_WHEEL_UP ? step : -step));
		return true;
	}
	return false;
}

OptionButton::OptionButton ()
{
	cls = "OptionButton";
	alignment = ALIGN_BEGIN;
	on_pressed = [this] () {
		Rect2 r = global_rect ();
		UIRoot::popup_menu (this, Rect2 (r.pos.x, r.end ().y + 2, r.size.x, 0), items, [this] (int i) {
			select (i);
			if (on_item_selected) on_item_selected (i);
		});
	};
}

Vec2 OptionButton::content_min ()
{
	FontRef f = font ();
	int fs = font_size ();
	float w = 0;
	for (auto &it : items) w = std::max (w, Fonts::text_width (f, fs, it));
	StyleRef sb = g_theme.style ("Button", "normal");
	Vec2 m (std::ceil (w) + 24, Fonts::line_height (f, fs));
	return sb ? m + sb->minimum_size () : m;
}

void OptionButton::draw ()
{
	std::string st = state ();
	StyleRef sb = style (st);
	if (!sb) sb = g_theme.style ("Button", st);
	if (sb) Canvas::style_box (*sb, Rect2 (Vec2 (), size));
	StyleRef nb = g_theme.style ("Button", "normal");
	float ml = nb ? nb->content_margin (0) : 6;
	FontRef f = font ();
	int fs = font_size ();
	float y = std::floor ((size.y - Fonts::line_height (f, fs)) / 2) + Fonts::ascent (f, fs);
	Canvas::text (f, fs, Vec2 (ml, y), text, color ("font_color", g_theme.color ("Button", "font_color", Color (1, 1, 1, 1))));
	float ax = size.x - 16, ay = size.y / 2;
	Canvas::polygon ({ Vec2 (ax - 5, ay - 3), Vec2 (ax + 5, ay - 3), Vec2 (ax, ay + 3) }, Color (0.8f, 0.85f, 1, 1));
}

Vec2 Separator::content_min ()
{
	int sep = constant ("separation", 4);
	return vertical ? Vec2 ((float) sep, 0) : Vec2 (0, (float) sep);
}

void Separator::draw ()
{
	StyleRef sb = style ("separator");
	if (!sb) return;
	if (vertical) Canvas::rect (Rect2 (std::floor (size.x / 2), 0, sb->thickness, size.y), sb->border);
	else Canvas::rect (Rect2 (0, std::floor (size.y / 2), size.x, sb->thickness), sb->border);
}

// ---------------------------------------------------------------- racine

namespace UIRoot {
static std::shared_ptr<Control> s_root;
static Control *s_hover, *s_capture;
static float s_hover_time;
static std::string s_tip;
static Vec2 s_tip_pos, s_mouse;
struct Popup
{
	bool open = false;
	Control *owner = nullptr;
	Rect2 rect;
	std::vector<std::string> items;
	std::function<void (int)> chosen;
	int hover = -1;
} s_popup;

Control &root ()
{
	if (!s_root)
	{
		s_root = mk<Control> ();
		s_root->name = "root";
		s_root->mouse_filter = MOUSE_FILTER_IGNORE;
	}
	return *s_root;
}

float scale () { return Canvas::scale (); }

void set_size (Vec2 logical)
{
	root ().size = logical;
	root ().pos = Vec2 ();
}

Control *focus () { return s_focus; }
void set_focus (Control *c)
{
	if (s_focus == c) return;
	Control *old = s_focus;
	s_focus = c;
	if (old)
		if (auto le = dynamic_cast<LineEdit *> (old))
			if (le->on_focus_exited) le->on_focus_exited ();
}

static void prune (Control &c)
{
	for (size_t i = 0; i < c.children.size ();)
	{
		if (c.children[i]->freed)
		{
			Control *dead = c.children[i].get ();
			if (s_hover == dead) s_hover = nullptr;
			if (s_capture == dead) s_capture = nullptr;
			if (s_focus == dead) s_focus = nullptr;
			c.children[i]->parent = nullptr;
			c.children.erase (c.children.begin () + i);
			continue;
		}
		prune (*c.children[i]);
		i++;
	}
}

static void layout_rec (Control &c)
{
	if (!c.visible) return;
	c.fit_children ();
	for (auto &ch : c.children) layout_rec (*ch);
}

void layout ()
{
	prune (root ());
	// deux passes : les textes à retour automatique connaissent alors leur largeur
	layout_rec (root ());
	layout_rec (root ());
}

static void draw_rec (Control &c)
{
	if (!c.visible || c.freed) return;
	Canvas::push_transform (c.pos, c.scale.x, c.scale.y, c.rotation, c.pivot);
	Canvas::push_modulate (c.modulate);
	if (c.self_modulate.a > 0 || c.self_modulate.r != 1)
	{
		c.draw ();
		if (c.custom_draw) c.custom_draw (c);
	}
	if (c.clip_contents) Canvas::push_clip (Rect2 (Vec2 (), c.size));
	for (auto &ch : std::vector<CtrlRef> (c.children)) draw_rec (*ch);
	if (c.clip_contents) Canvas::pop_clip ();
	c.draw_after ();
	Canvas::pop_modulate ();
	Canvas::pop_transform ();
}

static void prerender_rec (Control &c)
{
	if (!c.visible || c.freed) return;
	c.prerender ();
	for (auto &ch : c.children) prerender_rec (*ch);
}

void prerender () { prerender_rec (root ()); }

void draw ()
{
	draw_rec (root ());
	// menu déroulant
	if (s_popup.open)
	{
		StyleRef p = g_theme.style ("PopupMenu", "panel");
		FontRef f = g_theme.font;
		int fs = g_theme.font_size;
		float lh = Fonts::line_height (f, fs) + 8;
		Rect2 r = s_popup.rect;
		r.size.y = lh * s_popup.items.size () + 12;
		if (r.end ().y > root ().size.y) r.pos.y = std::max (0.f, root ().size.y - r.size.y);
		s_popup.rect = r;
		if (p) Canvas::style_box (*p, r);
		for (size_t i = 0; i < s_popup.items.size (); i++)
		{
			Rect2 row (r.pos.x + 4, r.pos.y + 6 + lh * i, r.size.x - 8, lh);
			bool hov = (int) i == s_popup.hover;
			if (hov)
				if (StyleRef h = g_theme.style ("PopupMenu", "hover")) Canvas::style_box (*h, row);
			Color c = hov ? g_theme.color ("PopupMenu", "font_hover_color", Color (1, 1, 1, 1)) : g_theme.color ("PopupMenu", "font_color", Color (1, 1, 1, 1));
			Canvas::text (f, fs, Vec2 (row.pos.x + 8, row.pos.y + 4 + Fonts::ascent (f, fs)), s_popup.items[i], c);
		}
	}
	// infobulle
	if (!s_tip.empty () && s_hover_time > 0.6f && !s_popup.open)
	{
		FontRef f = g_theme.font;
		int fs = 14;
		Label probe;
		probe.text = s_tip;
		float w = 0;
		auto lines = split (s_tip, "\n");
		for (auto &l : lines) w = std::max (w, Fonts::text_width (f, fs, l));
		float lh = Fonts::line_height (f, fs) + 2;
		StyleRef p = g_theme.style ("TooltipPanel", "panel");
		float m = p ? p->content_margin (0) : 6;
		Rect2 r (s_tip_pos + Vec2 (16, 16), Vec2 (w + 2 * m, lh * lines.size () + 2 * m));
		if (r.end ().x > root ().size.x) r.pos.x = root ().size.x - r.size.x - 4;
		if (r.end ().y > root ().size.y) r.pos.y = s_tip_pos.y - r.size.y - 8;
		if (p) Canvas::style_box (*p, r);
		Color tc = g_theme.color ("TooltipLabel", "font_color", Color (1, 1, 1, 1));
		for (size_t i = 0; i < lines.size (); i++) Canvas::text (f, fs, Vec2 (r.pos.x + m, r.pos.y + m + lh * i + Fonts::ascent (f, fs)), lines[i], tc);
	}
}

// le contrôle sous le point (le plus en avant), avec son filtre ; nul : rien
static Control *hit (Control &c, Vec2 global, Vec2 origin)
{
	if (!c.visible || c.freed) return nullptr;
	Vec2 p = origin + c.pos;
	// (échelle des contrôles ignorée pour le test, sauf pour la zone du contrôle lui-même)
	Vec2 local = Vec2 ((global.x - p.x) / std::max (0.001f, c.scale.x), (global.y - p.y) / std::max (0.001f, c.scale.y));
	bool inside = c.has_point (local);
	if (c.clip_contents && !inside) return nullptr;
	for (int i = (int) c.children.size () - 1; i >= 0; i--)
		if (Control *h = hit (*c.children[i], global, p)) return h;
	if (inside && c.mouse_filter != MOUSE_FILTER_IGNORE) return &c;
	return nullptr;
}

static bool deliver (Control *c, const InputEvent &e, bool &stopped)
{
	stopped = false;
	for (Control *t = c; t; t = t->parent)
	{
		if (t->mouse_filter == MOUSE_FILTER_IGNORE) continue;
		if (t->gui_input (e)) return true;
		if (t->mouse_filter == MOUSE_FILTER_STOP)
		{
			stopped = true;
			// les molettes remontent jusqu'à un défilement (comme Godot)
			if (!(e.type == InputEvent::MOUSE_BUTTON && (e.button == MB_WHEEL_UP || e.button == MB_WHEEL_DOWN))) return false;
		}
	}
	return false;
}

void popup_menu (Control *owner, Rect2 at, const std::vector<std::string> &items, std::function<void (int)> chosen)
{
	s_popup.open = true;
	s_popup.owner = owner;
	s_popup.rect = at;
	s_popup.items = items;
	s_popup.chosen = std::move (chosen);
	s_popup.hover = -1;
}

static void set_hover (Control *h)
{
	if (h == s_hover) return;
	for (Control *c = s_hover; c; c = c->parent)
	{
		// (les parents qui ne contiennent plus le pointeur perdent aussi le survol)
		bool still = false;
		for (Control *n = h; n; n = n->parent)
			if (n == c) still = true;
		if (still) break;
		c->hovered = false;
		if (c->on_mouse_exited) c->on_mouse_exited ();
	}
	for (Control *c = h; c; c = c->parent)
		if (!c->hovered)
		{
			c->hovered = true;
			if (c->on_mouse_entered) c->on_mouse_entered ();
		}
	s_hover = h;
	s_hover_time = 0;
	s_tip.clear ();
	for (Control *c = h; c; c = c->parent)
		if (!c->tooltip.empty ())
		{
			s_tip = c->tooltip;
			break;
		}
}

bool hovered (Vec2 p)
{
	if (s_popup.open) return true;
	return hit (root (), p, Vec2 ()) != nullptr;
}

bool input (const InputEvent &e0)
{
	InputEvent e = e0;
	s_mouse = e.pos;
	if (e.type == InputEvent::KEY || e.type == InputEvent::TEXT)
	{
		if (s_focus && s_focus->is_visible_in_tree ()) return s_focus->gui_input (e);
		return false;
	}
	if (s_popup.open)
	{
		FontRef f = g_theme.font;
		float lh = Fonts::line_height (f, g_theme.font_size) + 8;
		int idx = s_popup.rect.has_point (e.pos) ? (int) ((e.pos.y - s_popup.rect.pos.y - 6) / lh) : -1;
		if (idx >= (int) s_popup.items.size ()) idx = -1;
		s_popup.hover = idx;
		if (e.type == InputEvent::MOUSE_BUTTON && !e.pressed && e.button == MB_LEFT)
		{
			if (idx >= 0)
			{
				s_popup.open = false;
				Sfx::ui ("click");
				if (s_popup.chosen) s_popup.chosen (idx);
			}
			else if (!s_popup.rect.has_point (e.pos))
				s_popup.open = false;
			return true;
		}
		if (e.type == InputEvent::MOUSE_BUTTON && e.pressed && !s_popup.rect.has_point (e.pos) && e.button <= MB_MIDDLE)
		{
			s_popup.open = false;
			return true;
		}
		return true;
	}
	Control *h = hit (root (), e.pos, Vec2 ());
	if (e.type == InputEvent::MOUSE_MOTION)
	{
		s_tip_pos = e.pos;
		if (s_capture)
		{
			bool st;
			if (!s_capture->freed) deliver (s_capture, e, st);
			set_hover (h == s_capture ? h : (h && h->parent ? h : h));
			return true;
		}
		set_hover (h);
		if (h)
		{
			bool st;
			deliver (h, e, st);
			return true;
		}
		return false;
	}
	if (e.type == InputEvent::MOUSE_BUTTON)
	{
		bool wheel = e.button == MB_WHEEL_UP || e.button == MB_WHEEL_DOWN;
		if (!e.pressed && !wheel && s_capture)
		{
			Control *c = s_capture;
			s_capture = nullptr;
			bool st;
			if (!c->freed) deliver (c, e, st);
			set_hover (h);
			return true;
		}
		if (e.pressed && !wheel)
		{
			s_tip.clear ();
			// un clic ailleurs retire le focus d'un champ
			if (s_focus && h != s_focus) set_focus (nullptr);
		}
		if (!h) return false;
		bool st;
		// la cible de l'appui garde la souris jusqu'au relâché
		if (e.pressed && !wheel)
			for (Control *t = h; t; t = t->parent)
				if (t->mouse_filter != MOUSE_FILTER_IGNORE)
				{
					s_capture = t;
					break;
				}
		bool took = deliver (h, e, st);
		if (e.pressed && !wheel && took)
		{
			// la capture va à celui qui a pris l'événement
			for (Control *t = h; t; t = t->parent)
			{
				if (t->mouse_filter == MOUSE_FILTER_IGNORE) continue;
				s_capture = t;
				InputEvent probe = e;
				(void) probe;
				break;
			}
		}
		(void) took;
		return true;
	}
	return false;
}

static void process_rec (Control &c, float dt)
{
	if (c.freed) return;
	if (c.process) c.process (c, dt);
	for (auto &ch : std::vector<CtrlRef> (c.children)) process_rec (*ch, dt);
}

void process (float dt)
{
	s_hover_time += dt;
	process_rec (root (), dt);
	if (s_hover && !s_hover->is_visible_in_tree ()) set_hover (nullptr);
}
}
