#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include <driver/keyboard.h>
#include <utils.h>
#include <interrupts.h>

//! a ring buffer to store input characters 
#define KBD_RING_BUF_SIZE 32

//! private data

static KBD_ENTRY _kbd_ring_buffer[KBD_RING_BUF_SIZE];	// this buffer only stores the valid keycodes
static uint32_t  _kbd_ring_buffer_head = 0; // head of the ring buffer
static uint32_t  _kbd_ring_buffer_tail = 0; // tail of the ring buffer

//! private functions for ring buffer management
static bool 	 _kbd_ring_buffer_full(void);
static bool 	 _kbd_ring_buffer_empty(void);
static void 	 _kbd_ring_buffer_push(KBD_KEYCODE key);
static KBD_ENTRY _kbd_ring_buffer_pop(void);

//! private function prototypes


//! standard keyboard scancode set. array index represents the make code
static const KBD_KEYCODE _kbd_scancode_set[] = {
	KEY_UNKNOWN, KEY_ESCAPE,									// 0x00 - 0x01
	KEY_1, KEY_2, KEY_3, KEY_4, KEY_5,							// 0x02 - 0x06
	KEY_6, KEY_7, KEY_8, KEY_9, KEY_0,							// 0x07 - 0x0b
	KEY_MINUS, KEY_EQUAL, KEY_BACKSPACE, KEY_TAB,				// 0x0c - 0x0f
	KEY_Q, KEY_W, KEY_E, KEY_R, KEY_T,							// 0x10 - 0x14
	KEY_Y, KEY_U, KEY_I, KEY_O, KEY_P,							// 0x15 - 0x19
	KEY_LEFTBRACKET, KEY_RIGHTBRACKET, KEY_RETURN, KEY_LCTRL,   // 0x1a - 0x1d
	KEY_A, KEY_S, KEY_D, KEY_F, KEY_G,							// 0x1e - 0x22
	KEY_H, KEY_J, KEY_K, KEY_L, KEY_SEMICOLON,					// 0x23 - 0x27
	KEY_QUOTE, KEY_GRAVE, KEY_LSHIFT, KEY_BACKSLASH, 			// 0x28 - 0x2b
	KEY_Z, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M,			// 0x2c - 0x32
	KEY_COMMA, KEY_DOT, KEY_SLASH, KEY_RSHIFT,					// 0x33 - 0x36
	KEY_KP_ASTERISK, KEY_RALT, KEY_SPACE, KEY_CAPSLOCK,			// 0x37 - 0x3a
	KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, 					// 0x3b - 0x3f
	KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10,					// 0x40 - 0x44
	KEY_KP_NUMLOCK, KEY_SCROLLLOCK, KEY_HOME,					// 0x45 - 0x47
	KEY_KP_8, KEY_PAGEUP,										// 0x48 - 0x49
	KEY_KP_2, KEY_KP_3, KEY_KP_0, KEY_KP_DECIMAL,				// 0x50 - 0x53
	KEY_UNKNOWN, KEY_UNKNOWN, KEY_UNKNOWN, 						// 0x54 - 0x56
	KEY_F11, KEY_F12											// 0x57 - 0x58
};

#define KBD_SCANCODE_BREAK 0x80 // break code offset

//! check if the keyboard ring buffer is full
bool _kbd_ring_buffer_full (void) {
	return ((_kbd_ring_buffer_head + 1) % KBD_RING_BUF_SIZE) == _kbd_ring_buffer_tail;
}
//! check if the keyboard ring buffer is empty
bool _kbd_ring_buffer_empty (void) {
	return _kbd_ring_buffer_head == _kbd_ring_buffer_tail;
}

//! push a key to the keyboard ring buffer, to be retrieved by higher level functions
void _kbd_ring_buffer_push(KBD_KEYCODE key) {
	if (_kbd_ring_buffer_full()) {
		return; // buffer is full, drop the key
	}
	_kbd_ring_buffer[_kbd_ring_buffer_head].keycode = key; // push the key to the buffer
	_kbd_ring_buffer[_kbd_ring_buffer_head].ascii   = kbd_keycode_to_ascii(key); // store ascii translation
	_kbd_ring_buffer_head = (_kbd_ring_buffer_head + 1) % KBD_RING_BUF_SIZE; // update head
}

//! pop a key from the keyboard ring buffer, to be retrieved by higher level functions
KBD_ENTRY _kbd_ring_buffer_pop (void) {
	if (_kbd_ring_buffer_empty()) {
		return (KBD_ENTRY) {.keycode=KEY_UNKNOWN, .ascii='\0'}; // buffer is empty, return invalid key
	}
	KBD_ENTRY key = _kbd_ring_buffer[_kbd_ring_buffer_tail]; // pop the key from the buffer
	_kbd_ring_buffer_tail = (_kbd_ring_buffer_tail + 1) % KBD_RING_BUF_SIZE; // update tail
	return key;
}

// Additional state variables for keyboard driver
static struct {
	bool shift_active;
	bool ctrl_active;
	bool alt_active;
	bool caps_toggle;
	bool num_toggle;
	bool scroll_toggle;
} _kbd_modifiers = {false, false, false, false, false, false};

// Helper function to apply shift transformations
static char _kbd_apply_shift(char base_char) {
	switch (base_char) {
		case '1': return '!';
		case '2': return '@';
		case '3': return '#';
		case '4': return '$';
		case '5': return '%';
		case '6': return '^';
		case '7': return '&';
		case '8': return '*';
		case '9': return '(';
		case '0': return ')';
		case '-': return '_';
		case '=': return '+';
		case '[': return '{';
		case ']': return '}';
		case '\\': return '|';
		case ';': return ':';
		case '\'': return '"';
		case ',': return '<';
		case '.': return '>';
		case '/': return '?';
		case '`': return '~';
		default: return base_char;
	}
}

//! translates a keycode to its ascii representation, taking into account the
//! state of the modifier keys (shift, capslock)
//! translates a keycode to its ascii representation, taking into account the
//! state of the modifier keys (shift, capslock)
char kbd_keycode_to_ascii (KBD_KEYCODE key) {
	// Handle alphabetic characters
	if (key >= KEY_A && key <= KEY_Z) {
		char base_char = (char)key;
		// Apply uppercase when either Shift or CapsLock is active (but not both)
		if (_kbd_modifiers.caps_toggle ^ _kbd_modifiers.shift_active) {
			return (char)(base_char - ('a' - 'A'));
		}
		return base_char;
	}
	
	// Handle numeric row
	if (key >= KEY_0 && key <= KEY_9) {
		char base_char = (char)key;
		if (_kbd_modifiers.shift_active) {
			return _kbd_apply_shift(base_char);
		}
		return base_char;
	}
	
	// Handle all keys with explicit cases
	switch (key) {
		// Basic printable characters
		case KEY_SPACE:     return ' ';
		case KEY_RETURN:    return '\r';
		case KEY_TAB:       return '\t';
		case KEY_BACKSPACE: return '\b';
		
		// Punctuation with shift handling
		case KEY_MINUS:       return _kbd_modifiers.shift_active ? '_' : '-';
		case KEY_EQUAL:       return _kbd_modifiers.shift_active ? '+' : '=';
		case KEY_LEFTBRACKET: return _kbd_modifiers.shift_active ? '{' : '[';
		case KEY_RIGHTBRACKET:return _kbd_modifiers.shift_active ? '}' : ']';
		case KEY_BACKSLASH:   return _kbd_modifiers.shift_active ? '|' : '\\';
		case KEY_SEMICOLON:   return _kbd_modifiers.shift_active ? ':' : ';';
		case KEY_QUOTE:       return _kbd_modifiers.shift_active ? '"' : '\'';
		case KEY_GRAVE:       return _kbd_modifiers.shift_active ? '~' : '`';
		case KEY_COMMA:       return _kbd_modifiers.shift_active ? '<' : ',';
		case KEY_DOT:         return _kbd_modifiers.shift_active ? '>' : '.';
		case KEY_SLASH:       return _kbd_modifiers.shift_active ? '?' : '/';
		
		// Direct character mappings (these are already ASCII values in the enum)
		case KEY_COLON:         return ':';
		case KEY_PLUS:          return '+';
		case KEY_ASTERISK:      return '*';
		case KEY_EXCLAMATION:   return '!';
		case KEY_QUESTION:      return '?';
		case KEY_QUOTEDOUBLE:   return '"';
		case KEY_HASH:          return '#';
		case KEY_PERCENT:       return '%';
		case KEY_AMPERSAND:     return '&';
		case KEY_UNDERSCORE:    return '_';
		case KEY_LEFTPAREN:     return '(';
		case KEY_RIGHTPAREN:    return ')';
		case KEY_LEFTCURL:      return '{';
		case KEY_RIGHTCURL:     return '}';
		case KEY_DOLLAR:        return '$';
		// case KEY_POUND:         return '$';  // Maps to dollar as defined in enum
		// case KEY_EURO:          return '$';  // Maps to dollar as defined in enum
		case KEY_LESS:          return '<';
		case KEY_GREATER:       return '>';
		case KEY_BAR:           return '|';
		case KEY_TILDE:         return '~';
		case KEY_AT:            return '@';
		case KEY_CARRET:        return '^';
		
		// Numeric keypad - only when NumLock is active
		case KEY_KP_0:
		case KEY_KP_1:
		case KEY_KP_2:
		case KEY_KP_3:
		case KEY_KP_4:
		case KEY_KP_5:
		case KEY_KP_6:
		case KEY_KP_7:
		case KEY_KP_8:
		case KEY_KP_9:
			if (_kbd_modifiers.num_toggle) {
				return (char)key; // These are already ASCII values in the enum
			}
			return '\0';
			
		// case KEY_KP_PLUS:       return _kbd_modifiers.num_toggle ? '+' : '\0';
		// case KEY_KP_MINUS:      return _kbd_modifiers.num_toggle ? '-' : '\0';
		// case KEY_KP_DECIMAL:    return _kbd_modifiers.num_toggle ? '.' : '\0';
		// case KEY_KP_DIVIDE:     return _kbd_modifiers.num_toggle ? '/' : '\0';
		// case KEY_KP_ASTERISK:   return _kbd_modifiers.num_toggle ? '*' : '\0';
		case KEY_KP_ENTER:      return _kbd_modifiers.num_toggle ? '\r' : '\0';
		
		// Non-printable keys - explicitly handle to avoid warnings
		case KEY_ESCAPE:
		case KEY_UP:
		case KEY_DOWN:
		case KEY_LEFT:
		case KEY_RIGHT:
		case KEY_F1:
		case KEY_F2:
		case KEY_F3:
		case KEY_F4:
		case KEY_F5:
		case KEY_F6:
		case KEY_F7:
		case KEY_F8:
		case KEY_F9:
		case KEY_F10:
		case KEY_F11:
		// case KEY_F12:
		case KEY_F13:
		case KEY_F14:
		case KEY_F15:
		case KEY_KP_NUMLOCK:
		case KEY_CAPSLOCK:
		case KEY_LSHIFT:
		case KEY_LCTRL:
		case KEY_LALT:
		case KEY_LWIN:
		case KEY_RSHIFT:
		case KEY_RCTRL:
		case KEY_RALT:
		case KEY_RWIN:
		case KEY_INSERT:
		case KEY_DELETE:
		case KEY_HOME:
		case KEY_END:
		case KEY_PAGEUP:
		case KEY_PAGEDOWN:
		case KEY_SCROLLLOCK:
		case KEY_PAUSE:
		case KEY_UNKNOWN:
		case KEY_NUMKEYCODES:
		default:
			return '\0'; // Non-printable key
	}
}

// Public API Implementation

void kbd_init(void) {
	// Initialize ring buffer
	_kbd_ring_buffer_head = 0;
	_kbd_ring_buffer_tail = 0;
	
	// Clear buffer contents
	for (int i = 0; i < KBD_RING_BUF_SIZE; i++) {
		_kbd_ring_buffer[i].keycode = KEY_UNKNOWN;
		_kbd_ring_buffer[i].ascii = '\0';
	}
	
	// Initialize modifier states
	_kbd_modifiers.shift_active = false;
	_kbd_modifiers.ctrl_active = false;
	_kbd_modifiers.alt_active = false;
	_kbd_modifiers.caps_toggle = false;
	_kbd_modifiers.num_toggle = false;
	_kbd_modifiers.scroll_toggle = false;
	
	// Register interrupt handler for keyboard IRQ
	register_interrupt_handler(IRQ1_KEYBOARD, kbd_interrupt_handler);
}

void kbd_interrupt_handler(interrupt_context_t* context) {
	(void)context; // Unused parameter
	
	// Check if data is available
	uint8_t status = inb(KBD_CTRL_STATUS_REG);
	if (!(status & KBD_CTRL_OUTBUF)) {
		return;
	}
	
	// Read scancode
	uint8_t scancode = inb(KBD_ENC_INPUT_BUF);
	
	// Filter out protocol bytes
	if (scancode == 0x00 || scancode == 0xFA || scancode == 0xFE) {
		return;
	}
	
	// Check if it's a break code (key release)
	bool key_released = (scancode & KBD_SCANCODE_BREAK) != 0;
	uint8_t clean_scancode = scancode & 0x7F;
	
	// Validate scancode
	if (clean_scancode >= sizeof(_kbd_scancode_set) / sizeof(_kbd_scancode_set[0])) {
		return;
	}
	
	KBD_KEYCODE keycode = _kbd_scancode_set[clean_scancode];
	if (keycode == KEY_UNKNOWN) {
		return;
	}
	
	// Handle modifier and toggle keys
	switch (keycode) {
		case KEY_LSHIFT:
		case KEY_RSHIFT:
			_kbd_modifiers.shift_active = !key_released;
			return;
			
		case KEY_LCTRL:
		case KEY_RCTRL:
			_kbd_modifiers.ctrl_active = !key_released;
			return;
			
		case KEY_LALT:
		case KEY_RALT:
			_kbd_modifiers.alt_active = !key_released;
			return;
			
		case KEY_CAPSLOCK:
			if (!key_released) {
				_kbd_modifiers.caps_toggle = !_kbd_modifiers.caps_toggle;
				_kbd_ring_buffer_push(keycode);
			}
			return;
			
		case KEY_KP_NUMLOCK:
			if (!key_released) {
				_kbd_modifiers.num_toggle = !_kbd_modifiers.num_toggle;
			}
			return;
			
		case KEY_SCROLLLOCK:
			if (!key_released) {
				_kbd_modifiers.scroll_toggle = !_kbd_modifiers.scroll_toggle;
			}
			return;
			
		default:
			// Store regular key presses only
			if (!key_released) {
				_kbd_ring_buffer_push(keycode);
			}
			return;
	}
}

KBD_ENTRY kbd_getlastkey_buf(void) {
	return _kbd_ring_buffer_pop();
}

void kbd_reset_buffer(void) {
	_kbd_ring_buffer_head = 0;
	_kbd_ring_buffer_tail = 0;
	for (int i = 0; i < KBD_RING_BUF_SIZE; i++) {
		_kbd_ring_buffer[i].keycode = KEY_UNKNOWN;
		_kbd_ring_buffer[i].ascii = '\0';
	}
}

// Modifier state query functions
bool kbd_get_numlock(void)   { return _kbd_modifiers.num_toggle; }
bool kbd_get_capslock(void)  { return _kbd_modifiers.caps_toggle; }
bool kbd_get_scrolllock(void){ return _kbd_modifiers.scroll_toggle; }
bool kbd_get_shift(void)     { return _kbd_modifiers.shift_active; }
bool kbd_get_ctrl(void)      { return _kbd_modifiers.ctrl_active; }
bool kbd_get_alt(void)       { return _kbd_modifiers.alt_active; }