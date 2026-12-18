// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_keyboard_keys.h"

#include "core/os/keyboard.h"

namespace {

// The upstream table verbatim: every row is (keycode, text); text doubles as
// name and label. Alias-duplicate rows upstream carried (META thrice, ALT
// twice, CMD_OR_CTRL once) are deduplicated into alias fields - parse behavior
// is unchanged because find_keycode consults name first, then aliases in row
// order. CMD_OR_CTRL shares its code with CTRL (or META on macOS) and its text
// with that key's label, so it deduplicates to nothing.

#if defined(MACOS_ENABLED)
const char *const k_meta_aliases[] = { "Windows", "Meta", nullptr };
const char *const k_alt_aliases[] = { "Alt", nullptr };
#elif defined(WINDOWS_ENABLED)
const char *const k_meta_aliases[] = { "Command", "Meta", nullptr };
const char *const k_alt_aliases[] = { "Option", nullptr };
#else
const char *const k_meta_aliases[] = { "Windows", "Command", nullptr };
const char *const k_alt_aliases[] = { "Option", nullptr };
#endif

struct KeyboardRow
{
	Key code;
	const char *name; // doubles as the display label
	const char *const *aliases; // nullable
};

const KeyboardRow k_keyboard_rows[] = {
	{ Key::ESCAPE, "Escape", nullptr },
	{ Key::TAB, "Tab", nullptr },
	{ Key::BACKTAB, "Backtab", nullptr },
	{ Key::BACKSPACE, "Backspace", nullptr },
	{ Key::ENTER, "Enter", nullptr },
	{ Key::KP_ENTER, "Kp Enter", nullptr },
	{ Key::INSERT, "Insert", nullptr },
	{ Key::KEY_DELETE, "Delete", nullptr },
	{ Key::PAUSE, "Pause", nullptr },
	{ Key::PRINT, "Print", nullptr },
	{ Key::SYSREQ, "SysReq", nullptr },
	{ Key::CLEAR, "Clear", nullptr },
	{ Key::HOME, "Home", nullptr },
	{ Key::END, "End", nullptr },
	{ Key::LEFT, "Left", nullptr },
	{ Key::UP, "Up", nullptr },
	{ Key::RIGHT, "Right", nullptr },
	{ Key::DOWN, "Down", nullptr },
	{ Key::PAGEUP, "PageUp", nullptr },
	{ Key::PAGEDOWN, "PageDown", nullptr },
	{ Key::SHIFT, "Shift", nullptr },
	{ Key::CTRL, "Ctrl", nullptr },
#if defined(MACOS_ENABLED)
	{ Key::META, "Command", k_meta_aliases },
	{ Key::ALT, "Option", k_alt_aliases },
#elif defined(WINDOWS_ENABLED)
	{ Key::META, "Windows", k_meta_aliases },
	{ Key::ALT, "Alt", k_alt_aliases },
#else
	{ Key::META, "Meta", k_meta_aliases },
	{ Key::ALT, "Alt", k_alt_aliases },
#endif
	{ Key::CAPSLOCK, "CapsLock", nullptr },
	{ Key::NUMLOCK, "NumLock", nullptr },
	{ Key::SCROLLLOCK, "ScrollLock", nullptr },
	{ Key::F1, "F1", nullptr },
	{ Key::F2, "F2", nullptr },
	{ Key::F3, "F3", nullptr },
	{ Key::F4, "F4", nullptr },
	{ Key::F5, "F5", nullptr },
	{ Key::F6, "F6", nullptr },
	{ Key::F7, "F7", nullptr },
	{ Key::F8, "F8", nullptr },
	{ Key::F9, "F9", nullptr },
	{ Key::F10, "F10", nullptr },
	{ Key::F11, "F11", nullptr },
	{ Key::F12, "F12", nullptr },
	{ Key::F13, "F13", nullptr },
	{ Key::F14, "F14", nullptr },
	{ Key::F15, "F15", nullptr },
	{ Key::F16, "F16", nullptr },
	{ Key::F17, "F17", nullptr },
	{ Key::F18, "F18", nullptr },
	{ Key::F19, "F19", nullptr },
	{ Key::F20, "F20", nullptr },
	{ Key::F21, "F21", nullptr },
	{ Key::F22, "F22", nullptr },
	{ Key::F23, "F23", nullptr },
	{ Key::F24, "F24", nullptr },
	{ Key::F25, "F25", nullptr },
	{ Key::F26, "F26", nullptr },
	{ Key::F27, "F27", nullptr },
	{ Key::F28, "F28", nullptr },
	{ Key::F29, "F29", nullptr },
	{ Key::F30, "F30", nullptr },
	{ Key::F31, "F31", nullptr },
	{ Key::F32, "F32", nullptr },
	{ Key::F33, "F33", nullptr },
	{ Key::F34, "F34", nullptr },
	{ Key::F35, "F35", nullptr },
	{ Key::KP_MULTIPLY, "Kp Multiply", nullptr },
	{ Key::KP_DIVIDE, "Kp Divide", nullptr },
	{ Key::KP_SUBTRACT, "Kp Subtract", nullptr },
	{ Key::KP_PERIOD, "Kp Period", nullptr },
	{ Key::KP_ADD, "Kp Add", nullptr },
	{ Key::KP_0, "Kp 0", nullptr },
	{ Key::KP_1, "Kp 1", nullptr },
	{ Key::KP_2, "Kp 2", nullptr },
	{ Key::KP_3, "Kp 3", nullptr },
	{ Key::KP_4, "Kp 4", nullptr },
	{ Key::KP_5, "Kp 5", nullptr },
	{ Key::KP_6, "Kp 6", nullptr },
	{ Key::KP_7, "Kp 7", nullptr },
	{ Key::KP_8, "Kp 8", nullptr },
	{ Key::KP_9, "Kp 9", nullptr },
	{ Key::MENU, "Menu", nullptr },
	{ Key::HYPER, "Hyper", nullptr },
	{ Key::HELP, "Help", nullptr },
	{ Key::BACK, "Back", nullptr },
	{ Key::FORWARD, "Forward", nullptr },
	{ Key::STOP, "Stop", nullptr },
	{ Key::REFRESH, "Refresh", nullptr },
	{ Key::VOLUMEDOWN, "VolumeDown", nullptr },
	{ Key::VOLUMEMUTE, "VolumeMute", nullptr },
	{ Key::VOLUMEUP, "VolumeUp", nullptr },
	{ Key::MEDIAPLAY, "MediaPlay", nullptr },
	{ Key::MEDIASTOP, "MediaStop", nullptr },
	{ Key::MEDIAPREVIOUS, "MediaPrevious", nullptr },
	{ Key::MEDIANEXT, "MediaNext", nullptr },
	{ Key::MEDIARECORD, "MediaRecord", nullptr },
	{ Key::HOMEPAGE, "HomePage", nullptr },
	{ Key::FAVORITES, "Favorites", nullptr },
	{ Key::SEARCH, "Search", nullptr },
	{ Key::STANDBY, "StandBy", nullptr },
	{ Key::OPENURL, "OpenURL", nullptr },
	{ Key::LAUNCHMAIL, "LaunchMail", nullptr },
	{ Key::LAUNCHMEDIA, "LaunchMedia", nullptr },
	{ Key::LAUNCH0, "Launch0", nullptr },
	{ Key::LAUNCH1, "Launch1", nullptr },
	{ Key::LAUNCH2, "Launch2", nullptr },
	{ Key::LAUNCH3, "Launch3", nullptr },
	{ Key::LAUNCH4, "Launch4", nullptr },
	{ Key::LAUNCH5, "Launch5", nullptr },
	{ Key::LAUNCH6, "Launch6", nullptr },
	{ Key::LAUNCH7, "Launch7", nullptr },
	{ Key::LAUNCH8, "Launch8", nullptr },
	{ Key::LAUNCH9, "Launch9", nullptr },
	{ Key::LAUNCHA, "LaunchA", nullptr },
	{ Key::LAUNCHB, "LaunchB", nullptr },
	{ Key::LAUNCHC, "LaunchC", nullptr },
	{ Key::LAUNCHD, "LaunchD", nullptr },
	{ Key::LAUNCHE, "LaunchE", nullptr },
	{ Key::LAUNCHF, "LaunchF", nullptr },
	{ Key::GLOBE, "Globe", nullptr },
	{ Key::KEYBOARD, "On-screen keyboard", nullptr },
	{ Key::JIS_EISU, "JIS Eisu", nullptr },
	{ Key::JIS_KANA, "JIS Kana", nullptr },
	{ Key::UNKNOWN, "Unknown", nullptr },
	{ Key::SPACE, "Space", nullptr },
	{ Key::EXCLAM, "Exclam", nullptr },
	{ Key::QUOTEDBL, "QuoteDbl", nullptr },
	{ Key::NUMBERSIGN, "NumberSign", nullptr },
	{ Key::DOLLAR, "Dollar", nullptr },
	{ Key::PERCENT, "Percent", nullptr },
	{ Key::AMPERSAND, "Ampersand", nullptr },
	{ Key::APOSTROPHE, "Apostrophe", nullptr },
	{ Key::PARENLEFT, "ParenLeft", nullptr },
	{ Key::PARENRIGHT, "ParenRight", nullptr },
	{ Key::ASTERISK, "Asterisk", nullptr },
	{ Key::PLUS, "Plus", nullptr },
	{ Key::COMMA, "Comma", nullptr },
	{ Key::MINUS, "Minus", nullptr },
	{ Key::PERIOD, "Period", nullptr },
	{ Key::SLASH, "Slash", nullptr },
	{ Key::KEY_0, "0", nullptr },
	{ Key::KEY_1, "1", nullptr },
	{ Key::KEY_2, "2", nullptr },
	{ Key::KEY_3, "3", nullptr },
	{ Key::KEY_4, "4", nullptr },
	{ Key::KEY_5, "5", nullptr },
	{ Key::KEY_6, "6", nullptr },
	{ Key::KEY_7, "7", nullptr },
	{ Key::KEY_8, "8", nullptr },
	{ Key::KEY_9, "9", nullptr },
	{ Key::COLON, "Colon", nullptr },
	{ Key::SEMICOLON, "Semicolon", nullptr },
	{ Key::LESS, "Less", nullptr },
	{ Key::EQUAL, "Equal", nullptr },
	{ Key::GREATER, "Greater", nullptr },
	{ Key::QUESTION, "Question", nullptr },
	{ Key::AT, "At", nullptr },
	{ Key::A, "A", nullptr },
	{ Key::B, "B", nullptr },
	{ Key::C, "C", nullptr },
	{ Key::D, "D", nullptr },
	{ Key::E, "E", nullptr },
	{ Key::F, "F", nullptr },
	{ Key::G, "G", nullptr },
	{ Key::H, "H", nullptr },
	{ Key::I, "I", nullptr },
	{ Key::J, "J", nullptr },
	{ Key::K, "K", nullptr },
	{ Key::L, "L", nullptr },
	{ Key::M, "M", nullptr },
	{ Key::N, "N", nullptr },
	{ Key::O, "O", nullptr },
	{ Key::P, "P", nullptr },
	{ Key::Q, "Q", nullptr },
	{ Key::R, "R", nullptr },
	{ Key::S, "S", nullptr },
	{ Key::T, "T", nullptr },
	{ Key::U, "U", nullptr },
	{ Key::V, "V", nullptr },
	{ Key::W, "W", nullptr },
	{ Key::X, "X", nullptr },
	{ Key::Y, "Y", nullptr },
	{ Key::Z, "Z", nullptr },
	{ Key::BRACKETLEFT, "BracketLeft", nullptr },
	{ Key::BACKSLASH, "BackSlash", nullptr },
	{ Key::BRACKETRIGHT, "BracketRight", nullptr },
	{ Key::ASCIICIRCUM, "AsciiCircum", nullptr },
	{ Key::UNDERSCORE, "UnderScore", nullptr },
	{ Key::QUOTELEFT, "QuoteLeft", nullptr },
	{ Key::BRACELEFT, "BraceLeft", nullptr },
	{ Key::BAR, "Bar", nullptr },
	{ Key::BRACERIGHT, "BraceRight", nullptr },
	{ Key::ASCIITILDE, "AsciiTilde", nullptr },
	{ Key::YEN, "Yen", nullptr },
	{ Key::SECTION, "Section", nullptr },
};

} // namespace

void KeshKeyboardKeys::register_keys(KeshKeys &p_keys)
{
	for (const KeyboardRow &row : k_keyboard_rows) {
		KeshKeyData data;
		data.device = KeshKeyDevice::KEYBOARD;
		data.set = KeshInputDeviceSet::BUTTON;
		data.code = (int64_t)row.code;
		data.name = row.name;
		data.label = row.name;
		data.aliases = row.aliases;
		p_keys.register_key(data);
	}
}
