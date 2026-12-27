// input.h -- les entrées à la façon de Godot (InputEvent, Input.is_physical_key_pressed), remplies par la boucle
// d'événements d'UIKit. Les touches sont des codes HID (physiques : ZQSD en AZERTY = WASD).
#pragma once
#include <string>
#include "gfx/math3d.h"

namespace Key {
enum : int {
	A = 0x04, B = 0x05, C = 0x06, D = 0x07, E = 0x08, F = 0x09, G = 0x0A, H = 0x0B, I = 0x0C, J = 0x0D, K = 0x0E, L = 0x0F,
	M = 0x10, N = 0x11, O = 0x12, P = 0x13, Q = 0x14, R = 0x15, S = 0x16, T = 0x17, U = 0x18, V = 0x19, W = 0x1A, X = 0x1B,
	Y = 0x1C, Z = 0x1D, N1 = 0x1E, N6 = 0x23, ENTER = 0x28, ESC = 0x29, BACKSPACE = 0x2A, TAB = 0x2B, SPACE = 0x2C,
	MINUS = 0x2D, EQUAL = 0x2E, F1 = 0x3A, F11 = 0x44, F12 = 0x45, HOME = 0x4A, PGUP = 0x4B, DEL = 0x4C, END = 0x4D, PGDN = 0x4E,
	RIGHT = 0x4F, LEFT = 0x50, DOWN = 0x51, UP = 0x52, KP_MINUS = 0x56, KP_PLUS = 0x57, KP_ENTER = 0x58,
	LCTRL = 0xE0, LSHIFT = 0xE1, LALT = 0xE2, RCTRL = 0xE4, RSHIFT = 0xE5, RALT = 0xE6,
};
}

enum MouseButton { MB_NONE = 0, MB_LEFT = 1, MB_RIGHT = 2, MB_MIDDLE = 3, MB_WHEEL_UP = 4, MB_WHEEL_DOWN = 5 };

struct InputEvent
{
	enum Type { NONE, MOUSE_BUTTON, MOUSE_MOTION, KEY, TEXT } type = NONE;
	int button = 0;		// MouseButton
	bool pressed = false;
	bool double_click = false;
	bool echo = false;
	Vec2 pos, relative;
	int key = 0;		// code HID
	unsigned ch = 0;	// caractère (TEXT et KEY)
	bool shift = false, ctrl = false, alt = false;
	int buttons = 0;	// boutons tenus (bits 1 gauche, 2 droit, 4 milieu)
};

namespace Input {
bool key (int hid);			// is_physical_key_pressed
void set_key (int hid, bool down);
void release_all ();
Vec2 mouse ();
void set_mouse (Vec2 p);
int buttons ();
void set_buttons (int b);
bool shift ();
}
