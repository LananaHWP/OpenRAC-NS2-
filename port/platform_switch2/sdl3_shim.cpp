// SPDX-License-Identifier: GPL-3.0-or-later
// OpenRAC on the Nintendo Switch 2 (OunceDevKit, libounce): the part of SDL3's API the port uses, on Horizon.
//
// SDL3 has no Horizon backend. The port's platform layer (platform/*.cpp) and its window code (game/common/frontend/*) call about a
// hundred SDL3 functions; this file provides them, with SDL3's own headers for every type (so a struct or enum cannot drift):
//   window + OpenGL     one fullscreen window on the console's NWindow; the GL context is EGL's (OunceVK + Zink: OpenGL 4.x on Vulkan)
//   events              a queue; the pad (libnx HID) and the applet (home button, dock changes) feed it from SDL_PumpEvents
//   gamepad             player 1 (any controller or handheld) as one SDL gamepad
//   audio streams       libnx audout, 48 kHz stereo 16-bit, pulled from the stream's callback or filled by SDL_PutAudioStreamData
//   keyboard, mouse     a USB keyboard (libnx HID); the Joy-Con 2 as a mouse (only while on a surface) and a USB mouse (Nmouse)
//   gyro                the player's controller's six-axis sensor, as the gamepad's gyro and accelerometer
//   everything else     touch, haptics, Vulkan, clipboard, dynamic loading: present and inert
// Nothing here reads or writes any storage.
#include <SDL3/SDL.h>
#include <cstdint>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <switch.h>
#include <switch2/services/nmouse.h>

#include "trace.h"

namespace {

// ---- state ----------------------------------------------------------------------------------------------------------------------
std::mutex g_mutex;
char g_error[256] = "";
std::chrono::steady_clock::time_point g_start = std::chrono::steady_clock::now();
SDL_InitFlags g_init = 0;

struct EventWatch {
    SDL_EventFilter filter;
    void* user;
};
std::deque<SDL_Event> g_events;
std::vector<EventWatch> g_watches;

}  // namespace

struct SDL_Window {
    SDL_WindowID id = 1;
    int w = 1280, h = 720;
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_INPUT_FOCUS;
    EGLSurface surface = EGL_NO_SURFACE;
    bool relative_mouse = false;
};

struct SDL_GLContextState {
    EGLContext context = EGL_NO_CONTEXT;
    EGLConfig config = nullptr;
};

struct SDL_Gamepad {
    SDL_JoystickID id = 1;
};

struct SDL_AudioStream {
    SDL_AudioSpec spec{};
    SDL_AudioStreamCallback callback = nullptr;
    void* user = nullptr;
    std::mutex lock;
    std::deque<std::uint8_t> bytes;
    std::atomic<bool> paused{true};
    std::atomic<float> gain{1.0f};
};

namespace {

SDL_Window* g_window = nullptr;
SDL_Gamepad g_gamepad;
bool g_gamepad_open = false;

EGLDisplay g_display = EGL_NO_DISPLAY;
int g_gl_attr[SDL_GL_EGL_PLATFORM + 1] = {};

PadState g_pad;
bool g_pad_ready = false;
// The pad's side of a Joy-Con that is a mouse: its buttons that are mouse buttons, and its stick (the wheel).
bool g_joy_mouse[2] = {};  // left, right Joy-Con is a mouse
constexpr u64 kJoyMouseButtons[2] = {
    HidNpadButton_L | HidNpadButton_ZL | HidNpadButton_StickL | HidNpadButton_StickLLeft
        | HidNpadButton_StickLUp | HidNpadButton_StickLRight | HidNpadButton_StickLDown,
    HidNpadButton_R | HidNpadButton_ZR | HidNpadButton_StickR | HidNpadButton_StickRLeft
        | HidNpadButton_StickRUp | HidNpadButton_StickRRight | HidNpadButton_StickRDown,
};
// The menu cursor (openrac_switch2_mouse_now) goes at any controller input and comes back once the mouse moves kCursorBackMoved
// pixels, clicks or scrolls: a mouse Joy-Con left on the table does not bring it back by itself.
bool g_cursor_pad_hidden = false;
float g_cursor_back_moved = 0.0f;
constexpr float kCursorBackMoved = 12.0f;
// A stick of a pad (not a mouse Joy-Con's wheel) past this counts as controller input.
constexpr int kCursorStickDead = 8000;

u64 pad_muted() {
    return (g_joy_mouse[0] ? kJoyMouseButtons[0] : 0) | (g_joy_mouse[1] ? kJoyMouseButtons[1] : 0);
}
u64 g_buttons_prev = 0;
HidAnalogStickState g_stick_prev[2] = {};
bool g_quit_sent = false;
AppletOperationMode g_mode_prev = AppletOperationMode_Handheld;

// Every open stream is mixed into the one audout device: the game's sound engine keeps its stream open while a movie opens its own.
std::mutex g_audio_lock;
std::vector<SDL_AudioStream*> g_audio_streams;
std::thread g_audio_thread;
std::atomic<bool> g_audio_run{false};

int set_error(const char* what) {
    std::snprintf(g_error, sizeof(g_error), "%s", what);
    return 0;
}

// The window's size: 1920x1080 docked, 1280x720 in hand. The EGL surface follows nwindow.
void window_size_for_mode(int* w, int* h) {
    const bool docked = appletGetOperationMode() == AppletOperationMode_Console;
    *w = docked ? 1920 : 1280;
    *h = docked ? 1080 : 720;
}

void queue_event(const SDL_Event& e) {
    std::vector<EventWatch> watches;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_events.push_back(e);
        watches = g_watches;
    }
    for (const EventWatch& w : watches) {
        SDL_Event copy = e;
        w.filter(w.user, &copy);
    }
}

void ensure_pad() {
    if (g_pad_ready) {
        return;
    }
    // Every controller the system gives a player number (and the handheld Joy-Con), read as one:
    // with one player and player 1 only, a Pro Controller the system put on another number, or
    // one connected while detached Joy-Con held player 1, gave no input.
    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    padInitializeAny(&g_pad);
    g_pad_ready = true;
}

// The gamepad's buttons as SDL names them (position-based: the bottom face button is SOUTH, which is Nintendo's B).
struct ButtonMap {
    SDL_GamepadButton sdl;
    u64 hid;
};
constexpr ButtonMap kButtons[] = {
    {SDL_GAMEPAD_BUTTON_SOUTH, HidNpadButton_B},
    {SDL_GAMEPAD_BUTTON_EAST, HidNpadButton_A},
    {SDL_GAMEPAD_BUTTON_WEST, HidNpadButton_Y},
    {SDL_GAMEPAD_BUTTON_NORTH, HidNpadButton_X},
    {SDL_GAMEPAD_BUTTON_BACK, HidNpadButton_Minus},
    {SDL_GAMEPAD_BUTTON_START, HidNpadButton_Plus},
    {SDL_GAMEPAD_BUTTON_LEFT_STICK, HidNpadButton_StickL},
    {SDL_GAMEPAD_BUTTON_RIGHT_STICK, HidNpadButton_StickR},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, HidNpadButton_L},
    {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, HidNpadButton_R},
    {SDL_GAMEPAD_BUTTON_DPAD_UP, HidNpadButton_Up},
    {SDL_GAMEPAD_BUTTON_DPAD_DOWN, HidNpadButton_Down},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, HidNpadButton_Left},
    {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, HidNpadButton_Right},
};

Sint16 stick_axis(int stick, bool y) {
    if (g_joy_mouse[stick]) {
        return 0;  // the stick of a Joy-Con that is a mouse is its wheel
    }
    const HidAnalogStickState s = padGetStickPos(&g_pad, stick);
    const int v = y ? -s.y : s.x;  // SDL: +y is down
    return static_cast<Sint16>(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

Sint16 trigger_axis(u64 hid) {
    return (padGetButtons(&g_pad) & ~pad_muted() & hid) ? 32767 : 0;
}

std::atomic<unsigned long> g_pad_updates{0};
std::atomic<unsigned long long> g_pad_raw{0};
std::atomic<int> g_pad_lx{0}, g_pad_ly{0};

void pump_pad() {
    ensure_pad();
    padUpdate(&g_pad);
    const u64 now = padGetButtons(&g_pad) & ~pad_muted();
    g_pad_updates++;
    g_pad_raw = now;
    g_pad_lx = padGetStickPos(&g_pad, 0).x;
    g_pad_ly = padGetStickPos(&g_pad, 0).y;
    const u64 changed = now ^ g_buttons_prev;
    // A press of any button, or a stick pushed, hides the menu cursor.
    bool pad_used = (changed & now) != 0;
    for (int stick = 0; stick < 2 && !pad_used; stick++) {
        const int x = stick_axis(stick, false);
        const int y = stick_axis(stick, true);
        pad_used = x > kCursorStickDead || x < -kCursorStickDead || y > kCursorStickDead
                   || y < -kCursorStickDead;
    }
    if (pad_used) {
        g_cursor_pad_hidden = true;
        g_cursor_back_moved = 0.0f;
    }
    if (g_gamepad_open && changed) {
        for (const ButtonMap& b : kButtons) {
            if (changed & b.hid) {
                SDL_Event e{};
                e.type = (now & b.hid) ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
                e.gbutton.which = g_gamepad.id;
                e.gbutton.button = static_cast<Uint8>(b.sdl);
                e.gbutton.down = (now & b.hid) != 0;
                queue_event(e);
            }
        }
    }
    g_buttons_prev = now;
}

void pump_applet() {
    if (!appletMainLoop() && !g_quit_sent) {
        g_quit_sent = true;
        SDL_Event e{};
        e.type = SDL_EVENT_QUIT;
        queue_event(e);
    }
    const AppletOperationMode mode = appletGetOperationMode();
    if (g_window != nullptr && mode != g_mode_prev) {
        g_mode_prev = mode;
        int w, h;
        window_size_for_mode(&w, &h);
        nwindowSetDimensions(nwindowGetDefault(), w, h);
        g_window->w = w;
        g_window->h = h;
        SDL_Event e{};
        e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
        e.window.windowID = g_window->id;
        e.window.data1 = w;
        e.window.data2 = h;
        queue_event(e);
        e.type = SDL_EVENT_WINDOW_RESIZED;
        queue_event(e);
    }
}

// ---- keyboard, mouse and motion (libnx HID, the Switch 2's Nmouse) ---------------------------------------------------------------
// A USB keyboard; a Joy-Con 2 on a surface or a USB mouse (Nmouse); the player's controller's gyro: as SDL reports
// them. SDL's scancodes are the keyboard's HID usages, so a key's usage is its scancode.
bool g_keys[SDL_SCANCODE_COUNT] = {};
SDL_Keymod g_keymod = SDL_KMOD_NONE;
bool g_keyboard_ready = false;
bool g_text_input = false;

bool g_nmouse_ready = false;      // hidInitializeNmouse succeeded
bool g_nmouse_failed = false;     // and gave up after a failure
int g_nmouse_w = 0, g_nmouse_h = 0;
unsigned g_nmouse_scan = 0;       // pumps until the devices are looked for again

// One Nmouse device. A Joy-Con reports a pointer, its R/ZR (L/ZL) as buttons and its stick as a wheel even in the hand, so it
// is a mouse only while its sensor tracks a surface; the USB mouse always is.
struct MouseDevice {
    HidNmouseHandle handle{};
    u32 types = 0;            // HidNmouseType bits
    u64 sample = 0;           // the newest sample read
    bool synced = false;      // the first read only syncs (the samples before it are old)
    bool mouse = false;       // its samples reach the game
    unsigned run = 0;         // tracked samples in a row
    s32 run_moved = 0;        // and how far they moved
    Uint64 tracked_ns = 0;    // the newest tracked sample
    u32 buttons = 0;          // its HidMouseButton bits held, while it is a mouse
    u32 flags = 0xFFFFFFFFu;  // its last flag word, for the log
};

constexpr int kMaxMice = 20;
MouseDevice g_mice[kMaxMice];
int g_mice_count = 0;
int g_mouse_flag_logs = 0;
// A Joy-Con on a surface: three tracked samples that moved make it a mouse; three seconds without one (no button held) a pad again.
constexpr unsigned kMouseEnterRun = 3;
constexpr s32 kMouseEnterMoved = 4;
constexpr Uint64 kMouseLeaveNs = 3000000000ull;
u32 g_mouse_buttons = 0;          // HidMouseButton bits held
float g_mouse_x = 0.0f, g_mouse_y = 0.0f;
bool g_mouse_seen = false;        // the mouse has moved, clicked or scrolled since the start
bool g_wheel_logged = false;
bool g_cursor_shown = true;

bool g_gyro_on = false;           // the gamepad's gyro is enabled (SDL_SetGamepadSensorEnabled)
HidSixAxisSensorHandle g_six{};
bool g_six_have = false;
HidNpadIdType g_six_id = HidNpadIdType_No1;
u32 g_six_style = 0;
u64 g_six_sample = 0;
u64 g_six_ns = 0;                 // the newest sample's time
unsigned g_six_scan = 0;
int g_six_logged = 0;

Uint64 now_ns() {
    return static_cast<Uint64>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - g_start).count()
    );
}

// The key a usage types on a US layout without shift, as SDL names keys (a printable key is its character).
SDL_Keycode keycode_of(int usage) {
    if (usage >= SDL_SCANCODE_A && usage <= SDL_SCANCODE_Z) {
        return static_cast<SDL_Keycode>('a' + (usage - SDL_SCANCODE_A));
    }
    if (usage >= SDL_SCANCODE_1 && usage <= SDL_SCANCODE_9) {
        return static_cast<SDL_Keycode>('1' + (usage - SDL_SCANCODE_1));
    }
    switch (usage) {
        case SDL_SCANCODE_0: return '0';
        case SDL_SCANCODE_RETURN: return SDLK_RETURN;
        case SDL_SCANCODE_ESCAPE: return SDLK_ESCAPE;
        case SDL_SCANCODE_BACKSPACE: return SDLK_BACKSPACE;
        case SDL_SCANCODE_TAB: return SDLK_TAB;
        case SDL_SCANCODE_SPACE: return SDLK_SPACE;
        case SDL_SCANCODE_MINUS: return '-';
        case SDL_SCANCODE_EQUALS: return '=';
        case SDL_SCANCODE_LEFTBRACKET: return '[';
        case SDL_SCANCODE_RIGHTBRACKET: return ']';
        case SDL_SCANCODE_BACKSLASH: return '\\';
        case SDL_SCANCODE_NONUSHASH: return '#';
        case SDL_SCANCODE_SEMICOLON: return ';';
        case SDL_SCANCODE_APOSTROPHE: return '\'';
        case SDL_SCANCODE_GRAVE: return '`';
        case SDL_SCANCODE_COMMA: return ',';
        case SDL_SCANCODE_PERIOD: return '.';
        case SDL_SCANCODE_SLASH: return '/';
        case SDL_SCANCODE_DELETE: return SDLK_DELETE;
        default: return SDL_SCANCODE_TO_KEYCODE(usage);
    }
}

// The character a printable key types, with shift (letters: shift or caps lock), 0 for none.
char typed_char(int usage, bool shift, bool caps) {
    const SDL_Keycode k = keycode_of(usage);
    if (k >= 'a' && k <= 'z') {
        return static_cast<char>((shift != caps) ? k - 'a' + 'A' : k);
    }
    if (k < 32 || k > 126) {
        return 0;
    }
    if (!shift) {
        return static_cast<char>(k);
    }
    static const char kFrom[] = "1234567890-=[]\\#;'`,./";
    static const char kTo[] = "!@#$%^&*()_+{}|~:\"~<>?";
    for (int i = 0; kFrom[i] != '\0'; i++) {
        if (kFrom[i] == k) {
            return kTo[i];
        }
    }
    return static_cast<char>(k);
}

// A key's name as SDL's English names go: a printable key's upper-case character, else its name ("" for one without).
const char* usage_name(int usage) {
    static char one[2] = {};
    const SDL_Keycode k = keycode_of(usage);
    if (k > 32 && k <= 126) {
        one[0] = static_cast<char>(k >= 'a' && k <= 'z' ? k - 'a' + 'A' : k);
        return one;
    }
    if (usage >= SDL_SCANCODE_F1 && usage <= SDL_SCANCODE_F12) {
        static char f[4];
        std::snprintf(f, sizeof f, "F%d", usage - SDL_SCANCODE_F1 + 1);
        return f;
    }
    switch (usage) {
        case SDL_SCANCODE_RETURN: return "Return";
        case SDL_SCANCODE_ESCAPE: return "Escape";
        case SDL_SCANCODE_BACKSPACE: return "Backspace";
        case SDL_SCANCODE_TAB: return "Tab";
        case SDL_SCANCODE_SPACE: return "Space";
        case SDL_SCANCODE_CAPSLOCK: return "CapsLock";
        case SDL_SCANCODE_INSERT: return "Insert";
        case SDL_SCANCODE_HOME: return "Home";
        case SDL_SCANCODE_PAGEUP: return "PageUp";
        case SDL_SCANCODE_DELETE: return "Delete";
        case SDL_SCANCODE_END: return "End";
        case SDL_SCANCODE_PAGEDOWN: return "PageDown";
        case SDL_SCANCODE_RIGHT: return "Right";
        case SDL_SCANCODE_LEFT: return "Left";
        case SDL_SCANCODE_DOWN: return "Down";
        case SDL_SCANCODE_UP: return "Up";
        case SDL_SCANCODE_LCTRL: return "Left Ctrl";
        case SDL_SCANCODE_LSHIFT: return "Left Shift";
        case SDL_SCANCODE_LALT: return "Left Alt";
        case SDL_SCANCODE_LGUI: return "Left GUI";
        case SDL_SCANCODE_RCTRL: return "Right Ctrl";
        case SDL_SCANCODE_RSHIFT: return "Right Shift";
        case SDL_SCANCODE_RALT: return "Right Alt";
        case SDL_SCANCODE_RGUI: return "Right GUI";
        default: return "";
    }
}

void pump_keyboard() {
    if (!g_keyboard_ready) {
        hidInitializeKeyboard();
        g_keyboard_ready = true;
    }
    HidKeyboardState st{};
    if (hidGetKeyboardStates(&st, 1) == 0) {
        return;
    }
    // The modifiers, from the modifier keys (and the locks from the keyboard's own state).
    static constexpr struct {
        int usage;
        SDL_Keymod mod;
    } kMods[] = {
        {SDL_SCANCODE_LCTRL, SDL_KMOD_LCTRL}, {SDL_SCANCODE_LSHIFT, SDL_KMOD_LSHIFT}, {SDL_SCANCODE_LALT, SDL_KMOD_LALT},
        {SDL_SCANCODE_LGUI, SDL_KMOD_LGUI},   {SDL_SCANCODE_RCTRL, SDL_KMOD_RCTRL},   {SDL_SCANCODE_RSHIFT, SDL_KMOD_RSHIFT},
        {SDL_SCANCODE_RALT, SDL_KMOD_RALT},   {SDL_SCANCODE_RGUI, SDL_KMOD_RGUI},
    };
    SDL_Keymod mod = SDL_KMOD_NONE;
    for (const auto& m : kMods) {
        if (hidKeyboardStateGetKey(&st, static_cast<HidKeyboardKey>(m.usage))) {
            mod |= m.mod;
        }
    }
    if (st.modifiers & HidKeyboardModifier_Control) mod |= SDL_KMOD_LCTRL;
    if (st.modifiers & HidKeyboardModifier_Shift) mod |= SDL_KMOD_LSHIFT;
    if (st.modifiers & HidKeyboardModifier_LeftAlt) mod |= SDL_KMOD_LALT;
    if (st.modifiers & HidKeyboardModifier_RightAlt) mod |= SDL_KMOD_RALT;
    if (st.modifiers & HidKeyboardModifier_Gui) mod |= SDL_KMOD_LGUI;
    if (st.modifiers & HidKeyboardModifier_CapsLock) mod |= SDL_KMOD_CAPS;
    if (st.modifiers & HidKeyboardModifier_NumLock) mod |= SDL_KMOD_NUM;
    g_keymod = mod;

    static char texts[8][4];
    static int next_text = 0;
    const Uint64 t = now_ns();
    for (int u = 1; u < 256; u++) {
        const bool down = hidKeyboardStateGetKey(&st, static_cast<HidKeyboardKey>(u));
        if (down == g_keys[u]) {
            continue;
        }
        g_keys[u] = down;
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.timestamp = t;
        e.key.windowID = g_window != nullptr ? g_window->id : 0;
        e.key.which = 1;
        e.key.scancode = static_cast<SDL_Scancode>(u);
        e.key.key = keycode_of(u);
        e.key.mod = mod;
        e.key.raw = static_cast<Uint16>(u);
        e.key.down = down;
        e.key.repeat = false;
        queue_event(e);
        // Typed text, while text input is on and no shortcut modifier is held.
        if (down && g_text_input && (mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) == 0) {
            const char c = typed_char(u, (mod & SDL_KMOD_SHIFT) != 0, (mod & SDL_KMOD_CAPS) != 0);
            if (c != 0) {
                char* text = texts[next_text];
                next_text = (next_text + 1) % 8;
                text[0] = c;
                text[1] = '\0';
                SDL_Event te{};
                te.type = SDL_EVENT_TEXT_INPUT;
                te.text.timestamp = t;
                te.text.windowID = e.key.windowID;
                te.text.text = text;
                queue_event(te);
            }
        }
    }
}

// SDL's button for a HidMouseButton bit.
Uint8 sdl_mouse_button(int bit) {
    static constexpr Uint8 kButtons[] = {SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE, SDL_BUTTON_X2, SDL_BUTTON_X1};
    return kButtons[bit];
}

SDL_MouseButtonFlags sdl_mouse_buttons() {
    SDL_MouseButtonFlags f = 0;
    for (int b = 0; b < 5; b++) {
        if (g_mouse_buttons & (1u << b)) {
            f |= SDL_BUTTON_MASK(sdl_mouse_button(b));
        }
    }
    return f;
}

void mouse_motion_event(float dx, float dy, Uint64 t) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.timestamp = t;
    e.motion.windowID = g_window != nullptr ? g_window->id : 0;
    e.motion.which = 1;
    e.motion.state = sdl_mouse_buttons();
    e.motion.x = g_mouse_x;
    e.motion.y = g_mouse_y;
    e.motion.xrel = dx;
    e.motion.yrel = dy;
    queue_event(e);
}

void pump_mouse() {
    if (g_nmouse_failed) {
        return;
    }
    const int w = g_window != nullptr ? g_window->w : 1280;
    const int h = g_window != nullptr ? g_window->h : 720;
    if (!g_nmouse_ready) {
        const Result rc = hidInitializeNmouse(nullptr, 0, w, h, HidNmousePointerType_Default);
        if (R_FAILED(rc)) {
            g_nmouse_failed = true;
            openrac_switch2_trace("mouse: hidInitializeNmouse failed 0x%x: no Joy-Con or USB mouse", rc);
            return;
        }
        hidSetMergedNmouseSourceTypes(HidNmouseType_JoyLeft | HidNmouseType_JoyRight | HidNmouseType_StandardMouse);
        // A Joy-Con as a mouse: R (L) the left button, ZR (ZL) the right one, the stick's click the middle one; its other buttons
        // stay the pad's.
        const HidNmouseButtonConfigJoyRightJcms right = {{1, 2, 0, 0, 0, 0, 3, 0}};
        const HidNmouseButtonConfigJoyLeftJcms left = {{1, 2, 0, 0, 0, 0, 3, 0}};
        const Result rc_right = hidSetNmouseButtonConfigJoyRightJcms(&right);
        const Result rc_left = hidSetNmouseButtonConfigJoyLeftJcms(&left);
        if (R_FAILED(rc_right) || R_FAILED(rc_left)) {
            openrac_switch2_trace("mouse: Joy-Con button configs 0x%x 0x%x", rc_right, rc_left);
        }
        g_nmouse_ready = true;
        g_nmouse_w = w;
        g_nmouse_h = h;
        openrac_switch2_trace("mouse: Nmouse ready, %dx%d", w, h);
    }
    // The window changed size (docked, in hand): the pointer's area follows it.
    if (w != g_nmouse_w || h != g_nmouse_h) {
        hidSetNmousePointerRanges(w, h);
        g_mouse_x = g_mouse_x * static_cast<float>(w) / static_cast<float>(g_nmouse_w);
        g_mouse_y = g_mouse_y * static_cast<float>(h) / static_cast<float>(g_nmouse_h);
        g_nmouse_w = w;
        g_nmouse_h = h;
    }
    // About once a second: the devices (every Joy-Con, the USB mouse), each one's pointer turned on.
    if (g_nmouse_scan == 0) {
        g_nmouse_scan = 60;
        HidNmouseHandle found[kMaxMice];
        s32 count = 0;
        if (R_FAILED(hidGetAllNmouseHandles(found, kMaxMice - 1, &count))) {
            count = 0;
        }
        HidNmouseHandle usb{};
        if (R_SUCCEEDED(hidGetStandardMouseNmouseHandle(&usb))) {
            found[count++] = usb;
        }
        MouseDevice next[kMaxMice];
        int n = 0;
        for (s32 i = 0; i < count; i++) {
            MouseDevice d{};
            bool known = false;
            for (int j = 0; j < g_mice_count; j++) {
                if (g_mice[j].handle.handle == found[i].handle) {
                    d = g_mice[j];
                    known = true;
                    break;
                }
            }
            if (!known) {
                d.handle = found[i];
                if (R_FAILED(hidGetNmouseTypeSet(found[i], &d.types))) {
                    d.types = 0;
                }
                if (i == count - 1 && found[i].handle == usb.handle && usb.handle != 0) {
                    d.types |= HidNmouseType_StandardMouse;
                }
                d.mouse = (d.types & (HidNmouseType_JoyLeft | HidNmouseType_JoyRight)) == 0;
                openrac_switch2_trace(
                    "mouse: device %llx types 0x%x%s",
                    static_cast<unsigned long long>(found[i].handle),
                    static_cast<unsigned>(d.types),
                    d.mouse ? " (a mouse)" : " (a Joy-Con: a mouse while on a surface)"
                );
            }
            hidEnableNmousePointer(found[i], true);
            next[n++] = d;
        }
        // A device that went away lets go of its buttons.
        for (int j = 0; j < g_mice_count; j++) {
            bool kept = false;
            for (int i = 0; i < n; i++) {
                kept = kept || next[i].handle.handle == g_mice[j].handle.handle;
            }
            if (!kept && g_mice[j].mouse) {
                openrac_switch2_trace(
                    "mouse: device %llx gone",
                    static_cast<unsigned long long>(g_mice[j].handle.handle)
                );
            }
        }
        for (int i = 0; i < n; i++) {
            g_mice[i] = next[i];
        }
        g_mice_count = n;
    } else {
        g_nmouse_scan--;
    }

    const Uint64 t = now_ns();
    float dx = 0.0f, dy = 0.0f;
    bool joy_mouse[2] = {};
    u32 held = 0;
    for (int di = 0; di < g_mice_count; di++) {
        MouseDevice& d = g_mice[di];
        const bool joy = (d.types & (HidNmouseType_JoyLeft | HidNmouseType_JoyRight)) != 0;
        HidNmouseStateWithDelta s[16];
        size_t n = 0;
        const Result rc = hidGetNmouseStatesWithDelta(d.handle, s, 16, &n);
        if (R_FAILED(rc)) {
            if (g_mouse_flag_logs < 40) {
                g_mouse_flag_logs++;
                openrac_switch2_trace(
                    "mouse: device %llx read failed 0x%x",
                    static_cast<unsigned long long>(d.handle.handle),
                    rc
                );
            }
            n = 0;
            g_nmouse_scan = 0;
        }
        if (n > 0 && !d.synced) {
            // The first read takes the newest sample as where things stand.
            d.synced = true;
            for (size_t i = 0; i < n; i++) {
                if (s[i].sampling_number > d.sample) {
                    d.sample = s[i].sampling_number;
                }
            }
            n = 0;
        }
        // The new samples, oldest first (the service gives them newest first).
        for (size_t k = n; k-- > 0;) {
            const HidNmouseStateWithDelta& m = s[k];
            if (m.sampling_number <= d.sample) {
                continue;
            }
            d.sample = m.sampling_number;
            if (m.flags != d.flags && g_mouse_flag_logs < 40) {
                g_mouse_flag_logs++;
                openrac_switch2_trace(
                    "mouse: device %llx flags 0x%x unk 0x%x buttons 0x%x delta %d %d",
                    static_cast<unsigned long long>(d.handle.handle),
                    static_cast<unsigned>(m.flags),
                    static_cast<unsigned>(m.unk_x24),
                    static_cast<unsigned>(m.buttons),
                    static_cast<int>(m.delta_x),
                    static_cast<int>(m.delta_y)
                );
            }
            d.flags = m.flags;
            // A Joy-Con: a mouse after a few tracked samples that moved, a pad again after a while without one.
            if (joy) {
                if (m.flags & 2u) {
                    d.run++;
                    d.run_moved += (m.delta_x < 0 ? -m.delta_x : m.delta_x)
                                   + (m.delta_y < 0 ? -m.delta_y : m.delta_y);
                    d.tracked_ns = t;
                } else {
                    d.run = 0;
                    d.run_moved = 0;
                }
                if (!d.mouse && d.run >= kMouseEnterRun && d.run_moved >= kMouseEnterMoved) {
                    d.mouse = true;
                    openrac_switch2_trace(
                        "mouse: Joy-Con %llx on a surface: a mouse",
                        static_cast<unsigned long long>(d.handle.handle)
                    );
                }
            }
            if (!d.mouse) {
                continue;
            }
            dx += static_cast<float>(m.delta_x);
            dy += static_cast<float>(m.delta_y);
            g_mouse_x = static_cast<float>(m.x);
            g_mouse_y = static_cast<float>(m.y);
            d.buttons = m.buttons & 0x1Fu;
            // The wheel (a Joy-Con's stick): Nmouse's units are not established, so a large step counts as 120 to a notch.
            if (m.wheel_delta_y != 0) {
                if (!g_wheel_logged) {
                    g_wheel_logged = true;
                    openrac_switch2_trace(
                        "mouse: first wheel step %d", static_cast<int>(m.wheel_delta_y)
                    );
                }
                const float v = static_cast<float>(m.wheel_delta_y);
                SDL_Event e{};
                e.type = SDL_EVENT_MOUSE_WHEEL;
                e.wheel.timestamp = t;
                e.wheel.windowID = g_window != nullptr ? g_window->id : 0;
                e.wheel.which = 1;
                e.wheel.y = (v >= 60.0f || v <= -60.0f) ? v / 120.0f : v;
                e.wheel.integer_y = static_cast<Sint32>(e.wheel.y);
                e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
                e.wheel.mouse_x = g_mouse_x;
                e.wheel.mouse_y = g_mouse_y;
                queue_event(e);
                g_mouse_seen = true;
                g_cursor_pad_hidden = false;
            }
        }
        if (joy && d.mouse && d.buttons == 0 && t - d.tracked_ns > kMouseLeaveNs) {
            d.mouse = false;
            d.run = 0;
            d.run_moved = 0;
            openrac_switch2_trace(
                "mouse: Joy-Con %llx off the surface: a pad again",
                static_cast<unsigned long long>(d.handle.handle)
            );
        }
        if (!d.mouse) {
            d.buttons = 0;
            continue;
        }
        held |= d.buttons;
        if (d.types & HidNmouseType_JoyLeft) {
            joy_mouse[0] = true;
        }
        if (d.types & HidNmouseType_JoyRight) {
            joy_mouse[1] = true;
        }
    }
    g_joy_mouse[0] = joy_mouse[0];
    g_joy_mouse[1] = joy_mouse[1];

    if (dx != 0.0f || dy != 0.0f) {
        if (!g_mouse_seen) {
            openrac_switch2_trace("mouse: first motion %.0f %.0f at %.0f %.0f", dx, dy, g_mouse_x, g_mouse_y);
        }
        g_mouse_seen = true;
        mouse_motion_event(dx, dy, t);
        g_cursor_back_moved += (dx < 0.0f ? -dx : dx) + (dy < 0.0f ? -dy : dy);
        if (g_cursor_back_moved >= kCursorBackMoved) {
            g_cursor_pad_hidden = false;
        }
    }
    // The buttons of every device that is a mouse, after the motion.
    const u32 changed = (held ^ g_mouse_buttons) & 0x1Fu;
    for (int b = 0; b < 5; b++) {
        if (changed & (1u << b)) {
            const bool down = (held & (1u << b)) != 0;
            g_mouse_buttons = down ? g_mouse_buttons | (1u << b) : g_mouse_buttons & ~(1u << b);
            SDL_Event e{};
            e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            e.button.timestamp = t;
            e.button.windowID = g_window != nullptr ? g_window->id : 0;
            e.button.which = 1;
            e.button.button = sdl_mouse_button(b);
            e.button.down = down;
            e.button.clicks = 1;
            e.button.x = g_mouse_x;
            e.button.y = g_mouse_y;
            queue_event(e);
            g_mouse_seen = true;
            if (down) {
                g_cursor_pad_hidden = false;
            }
        }
    }
}

// The controller whose gyro is read: the first one with a player number, else the handheld Joy-Con; its style for the sensor.
bool gyro_target(HidNpadIdType* id, HidNpadStyleTag* style) {
    for (int i = 0; i < 8; i++) {
        if (g_pad.active_id_mask & BIT(i)) {
            const u32 set = hidGetNpadStyleSet(static_cast<HidNpadIdType>(i));
            *id = static_cast<HidNpadIdType>(i);
            if (set & HidNpadStyleTag_NpadFullKey) *style = HidNpadStyleTag_NpadFullKey;
            else if (set & HidNpadStyleTag_NpadJoyDual) *style = HidNpadStyleTag_NpadJoyDual;
            else if (set & HidNpadStyleTag_NpadJoyRight) *style = HidNpadStyleTag_NpadJoyRight;
            else if (set & HidNpadStyleTag_NpadJoyLeft) *style = HidNpadStyleTag_NpadJoyLeft;
            else continue;
            return true;
        }
    }
    if (g_pad.active_handheld) {
        *id = HidNpadIdType_Handheld;
        *style = HidNpadStyleTag_NpadHandheld;
        return true;
    }
    return false;
}

void gyro_stop() {
    if (g_six_have) {
        hidStopSixAxisSensor(g_six);
        g_six_have = false;
    }
}

void sensor_event(SDL_SensorType type, const float d[3], Uint64 ts) {
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_SENSOR_UPDATE;
    e.gsensor.timestamp = ts;
    e.gsensor.which = g_gamepad.id;
    e.gsensor.sensor = type;
    e.gsensor.data[0] = d[0];
    e.gsensor.data[1] = d[1];
    e.gsensor.data[2] = d[2];
    e.gsensor.sensor_timestamp = ts;
    queue_event(e);
}

void pump_gyro() {
    if (!g_gyro_on || !g_gamepad_open || !g_pad_ready) {
        gyro_stop();
        return;
    }
    // About twice a second: the controller in use, its sensor started when it changes.
    if (g_six_scan == 0) {
        g_six_scan = 30;
        HidNpadIdType id{};
        HidNpadStyleTag style{};
        if (!gyro_target(&id, &style)) {
            gyro_stop();
            return;
        }
        if (!g_six_have || id != g_six_id || style != g_six_style) {
            gyro_stop();
            HidSixAxisSensorHandle handles[2] = {};
            const s32 count = style == HidNpadStyleTag_NpadJoyDual ? 2 : 1;
            if (R_SUCCEEDED(hidGetSixAxisSensorHandles(handles, count, id, style))
                && R_SUCCEEDED(hidStartSixAxisSensor(handles[count - 1]))) {
                g_six = handles[count - 1];  // a pair of Joy-Con: the right one's
                g_six_have = true;
                g_six_id = id;
                g_six_style = style;
                g_six_sample = 0;
                g_six_ns = now_ns();
                openrac_switch2_trace("gyro: controller %d style 0x%x", static_cast<int>(id), static_cast<unsigned>(style));
            }
        }
    } else {
        g_six_scan--;
    }
    if (!g_six_have) {
        return;
    }
    HidSixAxisSensorState s[16];
    const size_t n = hidGetSixAxisSensorStates(g_six, s, 16);
    // The new samples, by their numbers (the service gives them newest first), spread evenly up to now.
    size_t fresh[16];
    size_t count = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i].sampling_number > g_six_sample) {
            fresh[count++] = i;
        }
    }
    if (count == 0) {
        return;
    }
    std::sort(fresh, fresh + count, [&](size_t a, size_t b) { return s[a].sampling_number < s[b].sampling_number; });
    const bool first = g_six_sample == 0;
    g_six_sample = s[fresh[count - 1]].sampling_number;
    const Uint64 now = now_ns();
    // The first read after a start: only the newest sample.
    const size_t from = first ? count - 1 : 0;
    const Uint64 span = now > g_six_ns ? now - g_six_ns : 0;
    const size_t taken = count - from;
    // nn::hid: turns a second and G, its axes x, y, z to SDL's (right, up, toward the player; radians a second and m/s^2).
    constexpr float kTau = 6.28318530718f;
    // The Joy-Con read is a mouse (moved on a surface): its turns do not aim.
    const bool still = g_six_style == HidNpadStyleTag_NpadJoyLeft
                           ? g_joy_mouse[0]
                           : (g_six_style == HidNpadStyleTag_NpadJoyDual
                              || g_six_style == HidNpadStyleTag_NpadJoyRight)
                                 && g_joy_mouse[1];
    for (size_t k = from; k < count; k++) {
        const HidSixAxisSensorState& m = s[fresh[k]];
        const Uint64 ts = g_six_ns + span * (k - from + 1) / taken;
        const float gyro[3] =
            {still ? 0.0f : m.angular_velocity.x * kTau,
             still ? 0.0f : m.angular_velocity.z * kTau,
             still ? 0.0f : -m.angular_velocity.y * kTau};
        const float accel[3] = {
            -m.acceleration.x * SDL_STANDARD_GRAVITY, -m.acceleration.z * SDL_STANDARD_GRAVITY,
            m.acceleration.y * SDL_STANDARD_GRAVITY
        };
        if (g_six_logged < 3) {
            g_six_logged++;
            openrac_switch2_trace(
                "gyro: sample rate %.3f %.3f %.3f accel %.3f %.3f %.3f dt %llu", m.angular_velocity.x, m.angular_velocity.y,
                m.angular_velocity.z, m.acceleration.x, m.acceleration.y, m.acceleration.z, static_cast<unsigned long long>(m.delta_time)
            );
        }
        sensor_event(SDL_SENSOR_ACCEL, accel, ts);
        sensor_event(SDL_SENSOR_GYRO, gyro, ts);
    }
    g_six_ns = now;
}

// ---- audio ------------------------------------------------------------------------------------------------------------------------
constexpr std::size_t kFrames = 1024;  // one page of 16-bit stereo: audout rejects other sizes
constexpr std::size_t kBytes = kFrames * 4;
constexpr int kBuffers = 4;

void audio_main() {
    AudioOutBuffer descriptors[kBuffers];
    std::vector<std::uint8_t> store(kBytes * kBuffers + 0x1000);
    std::uint8_t* base = reinterpret_cast<std::uint8_t*>((reinterpret_cast<std::uintptr_t>(store.data()) + 0xfff) & ~std::uintptr_t(0xfff));
    for (int i = 0; i < kBuffers; i++) {
        std::memset(&descriptors[i], 0, sizeof(descriptors[i]));
        descriptors[i].buffer = base + i * kBytes;
        descriptors[i].buffer_size = kBytes;
        descriptors[i].data_size = kBytes;
        std::memset(descriptors[i].buffer, 0, kBytes);
        audoutAppendAudioOutBuffer(&descriptors[i]);
    }
    while (g_audio_run.load()) {
        AudioOutBuffer* released = nullptr;
        u32 count = 0;
        if (R_FAILED(audoutWaitPlayFinish(&released, &count, 1000000000ull)) || count == 0 || released == nullptr) {
            continue;
        }
        auto* out = static_cast<std::uint8_t*>(released->buffer);
        static std::int32_t mix[kBytes / 2];  // the one audio thread: off its stack
        static std::uint8_t chunk[kBytes];
        std::memset(mix, 0, sizeof mix);
        {
            std::lock_guard<std::mutex> streams(g_audio_lock);  // also keeps a stream alive while it is read
            for (SDL_AudioStream* s : g_audio_streams) {
                if (s->paused.load()) {
                    continue;
                }
                std::size_t queued;
                {
                    std::lock_guard<std::mutex> lock(s->lock);
                    queued = s->bytes.size();
                }
                if (queued < kBytes && s->callback != nullptr) {
                    s->callback(s->user, s, static_cast<int>(kBytes - queued), static_cast<int>(kBytes));
                }
                const float gain = s->gain.load();
                std::memset(chunk, 0, sizeof chunk);
                std::size_t n;
                {
                    std::lock_guard<std::mutex> lock(s->lock);
                    n = s->bytes.size() < kBytes ? s->bytes.size() : kBytes;
                    for (std::size_t i = 0; i < n; i++) {
                        chunk[i] = s->bytes[i];
                    }
                    s->bytes.erase(s->bytes.begin(), s->bytes.begin() + static_cast<std::ptrdiff_t>(n));
                }
                const auto* samples = reinterpret_cast<const std::int16_t*>(chunk);
                for (std::size_t i = 0; i < n / 2; i++) {
                    mix[i] += static_cast<std::int32_t>(samples[i] * gain);
                }
            }
        }
        auto* samples_out = reinterpret_cast<std::int16_t*>(out);
        for (std::size_t i = 0; i < kBytes / 2; i++) {
            samples_out[i] = static_cast<std::int16_t>(mix[i] > 32767 ? 32767 : (mix[i] < -32768 ? -32768 : mix[i]));
        }
        released->data_size = kBytes;
        audoutAppendAudioOutBuffer(released);
    }
}

void audio_start() {
    if (g_audio_run.exchange(true)) {
        return;
    }
    if (R_FAILED(audoutInitialize()) || R_FAILED(audoutStartAudioOut())) {
        g_audio_run = false;
        return;
    }
    g_audio_thread = std::thread(audio_main);
}

}  // namespace

// ---- SDL3 API ---------------------------------------------------------------------------------------------------------------------
extern "C" {

// -- init, errors, hints, time ----------------------------------------------------------------------------------------------------
bool SDL_Init(SDL_InitFlags flags) {
    return SDL_InitSubSystem(flags);
}
bool SDL_InitSubSystem(SDL_InitFlags flags) {
    openrac_switch2_perf_start();
    g_init |= flags;
    if (flags & (SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS | SDL_INIT_VIDEO)) {
        ensure_pad();
    }
    if ((flags & SDL_INIT_GAMEPAD) && !g_gamepad_open) {
        SDL_Event e{};
        e.type = SDL_EVENT_GAMEPAD_ADDED;
        e.gdevice.which = g_gamepad.id;
        queue_event(e);
    }
    return true;
}
void SDL_QuitSubSystem(SDL_InitFlags flags) {
    g_init &= ~flags;
}
SDL_InitFlags SDL_WasInit(SDL_InitFlags flags) {
    return flags ? (g_init & flags) : g_init;
}
void SDL_Quit(void) {
    g_audio_run = false;
    if (g_audio_thread.joinable()) {
        g_audio_thread.join();
        audoutStopAudioOut();
        audoutExit();
    }
    g_init = 0;
}
const char* SDL_GetError(void) {
    return g_error;
}
bool SDL_SetError(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(g_error, sizeof(g_error), fmt, ap);
    va_end(ap);
    return false;
}
bool SDL_ClearError(void) {
    g_error[0] = '\0';
    return true;
}
bool SDL_SetHint(const char*, const char*) {
    return true;
}
bool SDL_SetAppMetadata(const char*, const char*, const char*) {
    return true;
}
const char* SDL_GetBasePath(void) {
    return OPENRAC_S2_HOME "/";
}
void SDL_free(void* p) {
    std::free(p);
}
Uint64 SDL_GetTicks(void) {
    return static_cast<Uint64>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_start).count());
}
Uint64 SDL_GetTicksNS(void) {
    return static_cast<Uint64>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - g_start).count());
}
void SDL_Delay(Uint32 ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}
void SDL_DelayPrecise(Uint64 ns) {
    std::this_thread::sleep_for(std::chrono::nanoseconds(ns));
}
bool SDL_SetCurrentThreadPriority(SDL_ThreadPriority) {
    return true;
}
bool SDL_ShowSimpleMessageBox(SDL_MessageBoxFlags, const char* title, const char* message, SDL_Window*) {
    std::fprintf(stderr, "%s: %s\n", title ? title : "", message ? message : "");
    return true;
}
bool SDL_OpenURL(const char*) {
    return false;
}
bool SDL_SetClipboardText(const char*) {
    return true;
}
SDL_SharedObject* SDL_LoadObject(const char*) {
    set_error("dynamic loading is not available on this platform");
    return nullptr;
}
SDL_FunctionPointer SDL_LoadFunction(SDL_SharedObject*, const char*) {
    return nullptr;
}
void SDL_UnloadObject(SDL_SharedObject*) {}

// -- properties -------------------------------------------------------------------------------------------------------------------
SDL_PropertiesID SDL_GetWindowProperties(SDL_Window*) {
    return 0;
}
void* SDL_GetPointerProperty(SDL_PropertiesID, const char*, void* def) {
    return def;
}
float SDL_GetFloatProperty(SDL_PropertiesID, const char*, float def) {
    return def;
}
bool SDL_GetBooleanProperty(SDL_PropertiesID, const char*, bool def) {
    return def;
}

// -- events -----------------------------------------------------------------------------------------------------------------------
void SDL_PumpEvents(void) {
    pump_applet();
    pump_pad();
    pump_keyboard();
    pump_mouse();
    pump_gyro();
}
bool SDL_PollEvent(SDL_Event* event) {
    SDL_PumpEvents();
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_events.empty()) {
        return false;
    }
    if (event != nullptr) {
        *event = g_events.front();
    }
    g_events.pop_front();
    return true;
}
bool SDL_WaitEventTimeout(SDL_Event* event, Sint32 timeoutMS) {
    const Uint64 end = SDL_GetTicks() + (timeoutMS < 0 ? 0 : static_cast<Uint64>(timeoutMS));
    for (;;) {
        if (SDL_PollEvent(event)) {
            return true;
        }
        if (timeoutMS >= 0 && SDL_GetTicks() >= end) {
            return false;
        }
        SDL_Delay(1);
    }
}
bool SDL_PushEvent(SDL_Event* event) {
    queue_event(*event);
    return true;
}
int SDL_PeepEvents(SDL_Event* events, int numevents, SDL_EventAction action, Uint32 minType, Uint32 maxType) {
    SDL_PumpEvents();
    std::lock_guard<std::mutex> lock(g_mutex);
    int n = 0;
    for (auto it = g_events.begin(); it != g_events.end() && (action != SDL_GETEVENT || n < numevents);) {
        if (it->type >= minType && it->type <= maxType) {
            if (action == SDL_GETEVENT || action == SDL_PEEKEVENT) {
                if (events != nullptr && n < numevents) {
                    events[n] = *it;
                }
            }
            n++;
            if (action == SDL_GETEVENT) {
                it = g_events.erase(it);
                continue;
            }
        }
        ++it;
    }
    return n;
}
bool SDL_AddEventWatch(SDL_EventFilter filter, void* userdata) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_watches.push_back({filter, userdata});
    return true;
}
void SDL_RemoveEventWatch(SDL_EventFilter filter, void* userdata) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto it = g_watches.begin(); it != g_watches.end(); ++it) {
        if (it->filter == filter && it->user == userdata) {
            g_watches.erase(it);
            return;
        }
    }
}

// -- keyboard, mouse (pump_keyboard, pump_mouse) --------------------------------------------------------------------------------------------------------
SDL_Window* SDL_GetKeyboardFocus(void) {
    return g_window;
}
SDL_Window* SDL_GetMouseFocus(void) {
    return g_mouse_seen ? g_window : nullptr;
}
const bool* SDL_GetKeyboardState(int* numkeys) {
    if (numkeys != nullptr) {
        *numkeys = SDL_SCANCODE_COUNT;
    }
    return g_keys;
}
SDL_Keymod SDL_GetModState(void) {
    return g_keymod;
}
SDL_MouseButtonFlags SDL_GetMouseState(float* x, float* y) {
    if (x) *x = g_mouse_x;
    if (y) *y = g_mouse_y;
    return sdl_mouse_buttons();
}
const char* SDL_GetScancodeName(SDL_Scancode sc) {
    return usage_name(static_cast<int>(sc));
}
SDL_Scancode SDL_GetScancodeFromName(const char* name) {
    if (name == nullptr || *name == '\0') {
        return SDL_SCANCODE_UNKNOWN;
    }
    for (int u = 1; u < 256; u++) {
        const char* n = usage_name(u);
        if (*n != '\0' && strcasecmp(n, name) == 0) {
            return static_cast<SDL_Scancode>(u);
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}
const char* SDL_GetKeyName(SDL_Keycode key) {
    const SDL_Scancode sc = SDL_GetScancodeFromKey(key, nullptr);
    return sc != SDL_SCANCODE_UNKNOWN ? usage_name(static_cast<int>(sc)) : "";
}
SDL_Keycode SDL_GetKeyFromName(const char* name) {
    const SDL_Scancode sc = SDL_GetScancodeFromName(name);
    return sc != SDL_SCANCODE_UNKNOWN ? keycode_of(static_cast<int>(sc)) : SDLK_UNKNOWN;
}
SDL_Keycode SDL_GetKeyFromScancode(SDL_Scancode sc, SDL_Keymod, bool) {
    return sc > SDL_SCANCODE_UNKNOWN && sc < 256 ? keycode_of(static_cast<int>(sc)) : SDLK_UNKNOWN;
}
SDL_Scancode SDL_GetScancodeFromKey(SDL_Keycode key, SDL_Keymod* mod) {
    if (mod != nullptr) {
        *mod = SDL_KMOD_NONE;
    }
    for (int u = 1; u < 256; u++) {
        if (keycode_of(u) == key) {
            return static_cast<SDL_Scancode>(u);
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}
bool SDL_ShowCursor(void) {
    g_cursor_shown = true;
    return true;
}
bool SDL_HideCursor(void) {
    g_cursor_shown = false;
    return true;
}
bool SDL_CursorVisible(void) {
    return g_cursor_shown;
}
bool SDL_SetWindowRelativeMouseMode(SDL_Window* w, bool enabled) {
    if (w) w->relative_mouse = enabled;
    return true;
}
bool SDL_GetWindowRelativeMouseMode(SDL_Window* w) {
    return w != nullptr && w->relative_mouse;
}

// -- display and window -----------------------------------------------------------------------------------------------------------
SDL_DisplayID* SDL_GetDisplays(int* count) {
    auto* ids = static_cast<SDL_DisplayID*>(std::malloc(2 * sizeof(SDL_DisplayID)));
    ids[0] = 1;
    ids[1] = 0;
    if (count) *count = 1;
    return ids;
}
const char* SDL_GetDisplayName(SDL_DisplayID) {
    return "Nintendo Switch 2";
}
static SDL_DisplayMode g_mode_cache;
const SDL_DisplayMode* SDL_GetCurrentDisplayMode(SDL_DisplayID) {
    int w, h;
    window_size_for_mode(&w, &h);
    std::memset(&g_mode_cache, 0, sizeof(g_mode_cache));
    g_mode_cache.displayID = 1;
    g_mode_cache.format = SDL_PIXELFORMAT_RGBA32;
    g_mode_cache.w = w;
    g_mode_cache.h = h;
    g_mode_cache.pixel_density = 1.0f;
    g_mode_cache.refresh_rate = 60.0f;
    g_mode_cache.refresh_rate_numerator = 60;
    g_mode_cache.refresh_rate_denominator = 1;
    return &g_mode_cache;
}
const SDL_DisplayMode* SDL_GetDesktopDisplayMode(SDL_DisplayID id) {
    return SDL_GetCurrentDisplayMode(id);
}
// The one display is the window's whole picture.
bool SDL_GetDisplayBounds(SDL_DisplayID, SDL_Rect* rect) {
    if (rect == nullptr) {
        return SDL_SetError("no rect");
    }
    int w, h;
    window_size_for_mode(&w, &h);
    *rect = SDL_Rect{0, 0, w, h};
    return true;
}
// The window always fills the screen, with no border to take away or give back.
bool SDL_SetWindowBordered(SDL_Window*, bool) {
    return true;
}
SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window*) {
    return 1;
}
const char* SDL_GetCurrentVideoDriver(void) {
    return "switch2";
}

SDL_Window* SDL_CreateWindow(const char*, int, int, SDL_WindowFlags) {
    if (g_window != nullptr) {
        set_error("the Switch 2 has one window");
        return nullptr;
    }
    openrac_switch2_trace("sdl: window created");
    g_window = new SDL_Window();
    window_size_for_mode(&g_window->w, &g_window->h);
    g_mode_prev = appletGetOperationMode();
    nwindowSetDimensions(nwindowGetDefault(), g_window->w, g_window->h);
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    e.window.windowID = g_window->id;
    queue_event(e);
    return g_window;
}
void SDL_DestroyWindow(SDL_Window* w) {
    if (w == nullptr) {
        return;
    }
    if (w->surface != EGL_NO_SURFACE && g_display != EGL_NO_DISPLAY) {
        eglDestroySurface(g_display, w->surface);
    }
    if (g_window == w) {
        g_window = nullptr;
    }
    delete w;
}
bool SDL_GetWindowSize(SDL_Window* w, int* pw, int* ph) {
    if (pw) *pw = w ? w->w : 0;
    if (ph) *ph = w ? w->h : 0;
    return true;
}
bool SDL_GetWindowSizeInPixels(SDL_Window* w, int* pw, int* ph) {
    return SDL_GetWindowSize(w, pw, ph);
}
bool SDL_SetWindowSize(SDL_Window*, int, int) {
    return true;
}
bool SDL_SetWindowPosition(SDL_Window*, int, int) {
    return true;
}
bool SDL_SetWindowFullscreen(SDL_Window*, bool) {
    return true;
}
bool SDL_SetWindowFullscreenMode(SDL_Window*, const SDL_DisplayMode*) {
    return true;
}
bool SDL_SyncWindow(SDL_Window*) {
    return true;
}
bool SDL_SetWindowIcon(SDL_Window*, SDL_Surface*) {
    return true;
}
SDL_WindowFlags SDL_GetWindowFlags(SDL_Window* w) {
    return w ? w->flags : 0;
}
SDL_WindowID SDL_GetWindowID(SDL_Window* w) {
    return w ? w->id : 0;
}
SDL_Window* SDL_GetWindowFromID(SDL_WindowID id) {
    return (g_window && g_window->id == id) ? g_window : nullptr;
}
float SDL_GetWindowPixelDensity(SDL_Window*) {
    return 1.0f;
}
float SDL_GetWindowDisplayScale(SDL_Window*) {
    return 1.0f;
}
bool SDL_GetWindowSafeArea(SDL_Window* w, SDL_Rect* rect) {
    if (rect != nullptr) {
        rect->x = 0;
        rect->y = 0;
        rect->w = w ? w->w : 0;
        rect->h = w ? w->h : 0;
    }
    return true;
}
SDL_Surface* SDL_CreateSurface(int, int, SDL_PixelFormat) {
    return nullptr;
}
SDL_Surface* SDL_CreateSurfaceFrom(int, int, SDL_PixelFormat, void*, int) {
    return nullptr;
}
void SDL_DestroySurface(SDL_Surface*) {}

// -- OpenGL through EGL -----------------------------------------------------------------------------------------------------------
void SDL_GL_ResetAttributes(void) {
    std::memset(g_gl_attr, 0, sizeof(g_gl_attr));
}
bool SDL_GL_SetAttribute(SDL_GLAttr attr, int value) {
    if (attr >= 0 && attr <= SDL_GL_EGL_PLATFORM) {
        g_gl_attr[attr] = value;
    }
    return true;
}
bool SDL_GL_GetAttribute(SDL_GLAttr attr, int* value) {
    if (value) *value = (attr >= 0 && attr <= SDL_GL_EGL_PLATFORM) ? g_gl_attr[attr] : 0;
    return true;
}
SDL_GLContext SDL_GL_CreateContext(SDL_Window* window) {
    if (window == nullptr) {
        set_error("no window");
        return nullptr;
    }
    if (g_display == EGL_NO_DISPLAY) {
        g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        EGLint maj, min;
        if (g_display == EGL_NO_DISPLAY || !eglInitialize(g_display, &maj, &min)) {
            set_error("eglInitialize failed");
            return nullptr;
        }
    }
    const bool es = g_gl_attr[SDL_GL_CONTEXT_PROFILE_MASK] == SDL_GL_CONTEXT_PROFILE_ES;
    eglBindAPI(es ? EGL_OPENGL_ES_API : EGL_OPENGL_API);
    const int depth = g_gl_attr[SDL_GL_DEPTH_SIZE] > 0 ? g_gl_attr[SDL_GL_DEPTH_SIZE] : 24;
    const int stencil = g_gl_attr[SDL_GL_STENCIL_SIZE];
    EGLint cfg_attr[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, es ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_BIT, EGL_RED_SIZE, 8,
                         EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, depth, EGL_STENCIL_SIZE, stencil, EGL_NONE};
    EGLConfig config = nullptr;
    EGLint n = 0;
    if (!eglChooseConfig(g_display, cfg_attr, &config, 1, &n) || n < 1) {
        set_error("eglChooseConfig found no configuration");
        return nullptr;
    }
    if (window->surface == EGL_NO_SURFACE) {
        window->surface = eglCreateWindowSurface(g_display, config, nwindowGetDefault(), nullptr);
        if (window->surface == EGL_NO_SURFACE) {
            set_error("eglCreateWindowSurface failed");
            return nullptr;
        }
    }
    const int major = g_gl_attr[SDL_GL_CONTEXT_MAJOR_VERSION] ? g_gl_attr[SDL_GL_CONTEXT_MAJOR_VERSION] : 4;
    const int minor = g_gl_attr[SDL_GL_CONTEXT_MINOR_VERSION];
    EGLint ctx_attr[] = {EGL_CONTEXT_MAJOR_VERSION, major, EGL_CONTEXT_MINOR_VERSION, minor, EGL_CONTEXT_OPENGL_PROFILE_MASK,
                         EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    EGLint es_attr[] = {EGL_CONTEXT_MAJOR_VERSION, major, EGL_CONTEXT_MINOR_VERSION, minor, EGL_NONE};
    EGLContext ctx = eglCreateContext(g_display, config, EGL_NO_CONTEXT, es ? es_attr : ctx_attr);
    if (ctx == EGL_NO_CONTEXT) {
        set_error("eglCreateContext failed");
        return nullptr;
    }
    openrac_switch2_trace("sdl: GL context created (EGL %p)", static_cast<void*>(ctx));
    auto* state = new SDL_GLContextState();
    state->context = ctx;
    state->config = config;
    eglMakeCurrent(g_display, window->surface, window->surface, ctx);
    return state;
}
bool SDL_GL_MakeCurrent(SDL_Window* window, SDL_GLContext context) {
    if (context == nullptr || window == nullptr) {
        return eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    return eglMakeCurrent(g_display, window->surface, window->surface, context->context);
}
SDL_GLContext SDL_GL_GetCurrentContext(void) {
    return nullptr;
}
bool SDL_GL_DestroyContext(SDL_GLContext context) {
    if (context != nullptr) {
        eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(g_display, context->context);
        delete context;
    }
    return true;
}
bool SDL_GL_SwapWindow(SDL_Window* window) {
    static int swaps;
    if (swaps < 3 || swaps == 60 || swaps == 600) {
        openrac_switch2_trace("sdl: swap %d", swaps);
    }
    swaps++;
    return window != nullptr && eglSwapBuffers(g_display, window->surface);
}
// EGL cannot be asked for the interval: the one last set is kept.
static int g_swap_interval = 1;
bool SDL_GL_SetSwapInterval(int interval) {
    const bool set = g_display == EGL_NO_DISPLAY || eglSwapInterval(g_display, interval);
    g_swap_interval = set ? interval : g_swap_interval;
    return set;
}
bool SDL_GL_GetSwapInterval(int* interval) {
    if (interval == nullptr) {
        return SDL_SetError("no interval");
    }
    *interval = g_swap_interval;
    return true;
}
SDL_FunctionPointer SDL_GL_GetProcAddress(const char* proc) {
    return reinterpret_cast<SDL_FunctionPointer>(eglGetProcAddress(proc));
}

// -- Vulkan (the renderer's other API; OPENRAC_GL_API=vulkan) -----------------------------------------------------------------------
// The console's Vulkan (OunceVK) is linked in (-lvulkan): the loader is the program's own, and a window's surface is made on the NWindow
// with VK_NN_vi_surface. The few declarations needed are local, so that no Vulkan header has to meet SDL's own forward declarations.
extern "C" SDL_FunctionPointer vkGetInstanceProcAddr(VkInstance instance, const char* name);

namespace {
struct ViSurfaceCreateInfo {
    std::uint32_t sType;  // VK_STRUCTURE_TYPE_VI_SURFACE_CREATE_INFO_NN
    const void* pNext;
    std::uint32_t flags;
    void* window;  // the NWindow
};
constexpr std::uint32_t kViSurfaceCreateInfoType = 1000062000u;
using CreateViSurface = int (*)(VkInstance, const ViSurfaceCreateInfo*, const VkAllocationCallbacks*, VkSurfaceKHR*);
}  // namespace

namespace {
const std::thread::id g_main_thread = std::this_thread::get_id();  // the program's first thread (static initialisation runs there)
}
bool SDL_IsMainThread(void) {
    return std::this_thread::get_id() == g_main_thread;
}
// The console has no event loop that could take a callback from another thread: it runs where it is called (a surface is made with a call
// that does not mind its thread).
bool SDL_RunOnMainThread(SDL_MainThreadCallback callback, void* userdata, bool) {
    callback(userdata);
    return true;
}
bool SDL_Vulkan_LoadLibrary(const char*) {
    return true;
}
void SDL_Vulkan_UnloadLibrary(void) {}
SDL_FunctionPointer SDL_Vulkan_GetVkGetInstanceProcAddr(void) {
    return reinterpret_cast<SDL_FunctionPointer>(&vkGetInstanceProcAddr);
}
char const* const* SDL_Vulkan_GetInstanceExtensions(Uint32* count) {
    static const char* const names[] = {"VK_KHR_surface", "VK_NN_vi_surface"};
    if (count) *count = 2;
    return names;
}

// -- gamepad ----------------------------------------------------------------------------------------------------------------------
SDL_JoystickID* SDL_GetGamepads(int* count) {
    auto* ids = static_cast<SDL_JoystickID*>(std::malloc(2 * sizeof(SDL_JoystickID)));
    ids[0] = g_gamepad.id;
    ids[1] = 0;
    if (count) *count = 1;
    return ids;
}
SDL_Gamepad* SDL_OpenGamepad(SDL_JoystickID id) {
    if (id != g_gamepad.id) {
        return nullptr;
    }
    g_gamepad_open = true;
    return &g_gamepad;
}
void SDL_CloseGamepad(SDL_Gamepad*) {
    g_gamepad_open = false;
}
SDL_Gamepad* SDL_GetGamepadFromID(SDL_JoystickID id) {
    return (g_gamepad_open && id == g_gamepad.id) ? &g_gamepad : nullptr;
}
SDL_JoystickID SDL_GetGamepadID(SDL_Gamepad*) {
    return g_gamepad.id;
}
const char* SDL_GetGamepadName(SDL_Gamepad*) {
    return "Nintendo Switch 2 Controller";
}
const char* SDL_GetGamepadSerial(SDL_Gamepad*) {
    return "switch2-pad-1";
}
// No device path on Horizon: the serial tells the pad apart.
const char* SDL_GetGamepadPath(SDL_Gamepad*) {
    return nullptr;
}
SDL_GamepadType SDL_GetGamepadType(SDL_Gamepad*) {
    return SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO;
}
SDL_GamepadType SDL_GetGamepadTypeForID(SDL_JoystickID) {
    return SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO;
}
SDL_GUID SDL_GetGamepadGUIDForID(SDL_JoystickID) {
    SDL_GUID g{};
    std::memcpy(g.data, "switch2-pad-0001", 16);
    return g;
}
void SDL_GUIDToString(SDL_GUID guid, char* out, int size) {
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 16 && 2 * i + 2 < size; i++) {
        out[2 * i] = hex[guid.data[i] >> 4];
        out[2 * i + 1] = hex[guid.data[i] & 15];
        out[2 * i + 2] = '\0';
    }
}
void SDL_UpdateGamepads(void) {
    pump_pad();
}
bool SDL_GetGamepadButton(SDL_Gamepad*, SDL_GamepadButton button) {
    const u64 now = g_buttons_prev;
    for (const ButtonMap& b : kButtons) {
        if (b.sdl == button) {
            return (now & b.hid) != 0;
        }
    }
    return false;
}
Sint16 SDL_GetGamepadAxis(SDL_Gamepad*, SDL_GamepadAxis axis) {
    if (!g_pad_ready) {
        return 0;
    }
    switch (axis) {
    case SDL_GAMEPAD_AXIS_LEFTX: return stick_axis(0, false);
    case SDL_GAMEPAD_AXIS_LEFTY: return stick_axis(0, true);
    case SDL_GAMEPAD_AXIS_RIGHTX: return stick_axis(1, false);
    case SDL_GAMEPAD_AXIS_RIGHTY: return stick_axis(1, true);
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return trigger_axis(HidNpadButton_ZL);
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return trigger_axis(HidNpadButton_ZR);
    default: return 0;
    }
}
bool SDL_RumbleGamepad(SDL_Gamepad*, Uint16, Uint16, Uint32) {
    return true;
}
bool SDL_RumbleGamepadTriggers(SDL_Gamepad*, Uint16, Uint16, Uint32) {
    return true;
}
SDL_GamepadButtonLabel SDL_GetGamepadButtonLabelForType(SDL_GamepadType, SDL_GamepadButton button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return SDL_GAMEPAD_BUTTON_LABEL_B;
    case SDL_GAMEPAD_BUTTON_EAST: return SDL_GAMEPAD_BUTTON_LABEL_A;
    case SDL_GAMEPAD_BUTTON_WEST: return SDL_GAMEPAD_BUTTON_LABEL_Y;
    case SDL_GAMEPAD_BUTTON_NORTH: return SDL_GAMEPAD_BUTTON_LABEL_X;
    default: return SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN;
    }
}
SDL_GamepadButtonLabel SDL_GetGamepadButtonLabel(SDL_Gamepad*, SDL_GamepadButton button) {
    return SDL_GetGamepadButtonLabelForType(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO, button);
}
static const char* const kButtonNames[SDL_GAMEPAD_BUTTON_COUNT] = {
    "a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick", "leftshoulder", "rightshoulder",
    "dpup", "dpdown", "dpleft", "dpright", "misc1", "paddle1", "paddle2", "paddle3", "paddle4", "touchpad",
    "misc2", "misc3", "misc4", "misc5", "misc6"};
const char* SDL_GetGamepadStringForButton(SDL_GamepadButton button) {
    return (button >= 0 && button < SDL_GAMEPAD_BUTTON_COUNT) ? kButtonNames[button] : nullptr;
}
SDL_GamepadButton SDL_GetGamepadButtonFromString(const char* s) {
    for (int i = 0; s != nullptr && i < SDL_GAMEPAD_BUTTON_COUNT; i++) {
        if (std::strcmp(s, kButtonNames[i]) == 0) {
            return static_cast<SDL_GamepadButton>(i);
        }
    }
    return SDL_GAMEPAD_BUTTON_INVALID;
}
int SDL_AddGamepadMappingsFromFile(const char*) {
    return 0;
}

// -- haptics, touch (none) --------------------------------------------------------------------------------------------------------
SDL_HapticID* SDL_GetHaptics(int* count) {
    if (count) *count = 0;
    return nullptr;
}
SDL_Haptic* SDL_OpenHaptic(SDL_HapticID) {
    return nullptr;
}
void SDL_CloseHaptic(SDL_Haptic*) {}
const char* SDL_GetHapticName(SDL_Haptic*) {
    return "";
}
bool SDL_InitHapticRumble(SDL_Haptic*) {
    return false;
}
bool SDL_PlayHapticRumble(SDL_Haptic*, float, Uint32) {
    return false;
}
bool SDL_StopHapticRumble(SDL_Haptic*) {
    return false;
}

// -- audio ------------------------------------------------------------------------------------------------------------------------
SDL_AudioStream* SDL_OpenAudioDeviceStream(SDL_AudioDeviceID, const SDL_AudioSpec* spec, SDL_AudioStreamCallback callback, void* userdata) {
    auto* s = new SDL_AudioStream();
    if (spec != nullptr) {
        s->spec = *spec;
    }
    s->callback = callback;
    s->user = userdata;
    {
        std::lock_guard<std::mutex> streams(g_audio_lock);
        g_audio_streams.push_back(s);
    }
    audio_start();
    return s;
}
void SDL_DestroyAudioStream(SDL_AudioStream* s) {
    if (s == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> streams(g_audio_lock);  // waits for the buffer being mixed, which may be reading this stream
        for (auto it = g_audio_streams.begin(); it != g_audio_streams.end(); ++it) {
            if (*it == s) {
                g_audio_streams.erase(it);
                break;
            }
        }
    }
    delete s;
}
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream* s) {
    if (s) s->paused = false;
    return true;
}
bool SDL_PauseAudioStreamDevice(SDL_AudioStream* s) {
    if (s) s->paused = true;
    return true;
}
bool SDL_SetAudioStreamGain(SDL_AudioStream* s, float gain) {
    if (s) s->gain = gain;
    return true;
}
bool SDL_PutAudioStreamData(SDL_AudioStream* s, const void* buf, int len) {
    if (s == nullptr || buf == nullptr || len <= 0) {
        return false;
    }
    std::lock_guard<std::mutex> lock(s->lock);
    const auto* p = static_cast<const std::uint8_t*>(buf);
    s->bytes.insert(s->bytes.end(), p, p + len);
    return true;
}
int SDL_GetAudioStreamQueued(SDL_AudioStream* s) {
    if (s == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(s->lock);
    return static_cast<int>(s->bytes.size());
}
SDL_AudioDeviceID SDL_GetAudioStreamDevice(SDL_AudioStream*) {
    return 1;
}
bool SDL_GetAudioDeviceFormat(SDL_AudioDeviceID, SDL_AudioSpec* spec, int* sample_frames) {
    if (spec != nullptr) {
        spec->format = SDL_AUDIO_S16;
        spec->channels = 2;
        spec->freq = 48000;
    }
    if (sample_frames != nullptr) {
        *sample_frames = static_cast<int>(kFrames);
    }
    return true;
}

// -- cursor, text input, clipboard, timers (inert or trivial) ---------------------------------------------------------------------
struct SDL_Cursor {
    int unused = 0;
};
SDL_Cursor* SDL_CreateSystemCursor(SDL_SystemCursor) {
    return new SDL_Cursor();
}
void SDL_DestroyCursor(SDL_Cursor* c) {
    delete c;
}
bool SDL_SetCursor(SDL_Cursor*) {
    return true;
}
bool SDL_StartTextInput(SDL_Window*) {
    g_text_input = true;
    return true;
}
bool SDL_StopTextInput(SDL_Window*) {
    g_text_input = false;
    return true;
}
bool SDL_SetTextInputArea(SDL_Window*, const SDL_Rect*, int) {
    return true;
}
void SDL_WarpMouseInWindow(SDL_Window*, float, float) {}
SDL_MouseButtonFlags SDL_GetGlobalMouseState(float* x, float* y) {
    return SDL_GetMouseState(x, y);
}
bool SDL_CaptureMouse(bool) {
    return true;
}
bool SDL_GetWindowPosition(SDL_Window*, int* x, int* y) {
    if (x) *x = 0;
    if (y) *y = 0;
    return true;
}
char* SDL_strdup(const char* s) {
    return s != nullptr ? strdup(s) : nullptr;
}
char* SDL_GetClipboardText(void) {
    return strdup("");
}
Uint64 SDL_GetPerformanceCounter(void) {
    return SDL_GetTicksNS();
}
Uint64 SDL_GetPerformanceFrequency(void) {
    return 1000000000ull;
}
bool SDL_Vulkan_CreateSurface(SDL_Window*, VkInstance instance, const struct VkAllocationCallbacks* allocator, VkSurfaceKHR* surface) {
    const auto create = reinterpret_cast<CreateViSurface>(vkGetInstanceProcAddr(instance, "vkCreateViSurfaceNN"));
    if (create == nullptr) {
        set_error("vkCreateViSurfaceNN is not there");
        return false;
    }
    const ViSurfaceCreateInfo info{kViSurfaceCreateInfoType, nullptr, 0, nwindowGetDefault()};
    const int result = create(instance, &info, allocator, surface);
    if (result != 0) {
        set_error("vkCreateViSurfaceNN failed");
        return false;
    }
    return true;
}

// -- sensors, virtual and extra joysticks, mouse, display orientation (the newer platform layer asks; the console has none of them
//    through SDL: the pad's motion and the touch screen come through the port's own paths) --------------------------------------------
bool SDL_GamepadHasSensor(SDL_Gamepad*, SDL_SensorType type) {
    return type == SDL_SENSOR_GYRO || type == SDL_SENSOR_ACCEL;
}
bool SDL_SetGamepadSensorEnabled(SDL_Gamepad*, SDL_SensorType type, bool enabled) {
    // The gyro and the accelerometer are one sensor: the gyro's switch starts and stops it (pump_gyro).
    if (type == SDL_SENSOR_GYRO) {
        g_gyro_on = enabled;
        g_six_scan = 0;
    }
    return type == SDL_SENSOR_GYRO || type == SDL_SENSOR_ACCEL;
}
SDL_SensorID SDL_GetSensorID(SDL_Sensor*) {
    return 0;
}
void SDL_CloseSensor(SDL_Sensor*) {}
SDL_Joystick* SDL_OpenJoystick(SDL_JoystickID) {
    return nullptr;
}
SDL_JoystickID SDL_AttachVirtualJoystick(const SDL_VirtualJoystickDesc*) {
    return 0;
}
bool SDL_SetJoystickVirtualButton(SDL_Joystick*, int, bool) {
    return false;
}
bool SDL_HasMouse(void) {
    return g_mouse_seen;
}
// A USB keyboard counts once a key of it was seen (the caller keeps that itself).
bool SDL_HasKeyboard(void) {
    return false;
}
// Touch is inert here: no touch device to list.
SDL_TouchID* SDL_GetTouchDevices(int* count) {
    if (count != nullptr) {
        *count = 0;
    }
    return nullptr;
}
SDL_TouchDeviceType SDL_GetTouchDeviceType(SDL_TouchID) {
    return SDL_TOUCH_DEVICE_INVALID;
}
bool SDL_SetWindowMouseGrab(SDL_Window*, bool) {
    return true;
}
bool SDL_TextInputActive(SDL_Window*) {
    return g_text_input;
}
// No system keyboard on screen: typed text comes from a USB keyboard.
bool SDL_HasScreenKeyboardSupport(void) {
    return false;
}
bool SDL_ScreenKeyboardShown(SDL_Window*) {
    return false;
}
SDL_DisplayID SDL_GetPrimaryDisplay(void) {
    return 1;
}
SDL_DisplayOrientation SDL_GetCurrentDisplayOrientation(SDL_DisplayID) {
    return SDL_ORIENTATION_LANDSCAPE;
}
SDL_DisplayOrientation SDL_GetNaturalDisplayOrientation(SDL_DisplayID) {
    return SDL_ORIENTATION_LANDSCAPE;
}

}  // extern "C"

// Whether a mouse points now (trace.h): a USB mouse, or a Joy-Con on a surface, used since any controller was.
extern "C" int openrac_switch2_mouse_now(void) {
    // A controller was used since the mouse last was.
    if (g_cursor_pad_hidden) {
        return 0;
    }
    for (int i = 0; i < g_mice_count; i++) {
        if (g_mice[i].mouse) {
            return 1;
        }
    }
    return 0;
}

// The pad as the console reports it, for the freeze finder's dump (platform_switch2/compat.c): how often it was read, and what it said last.
extern "C" void openrac_switch2_pad_state(unsigned long* updates, unsigned long long* buttons, int* lx, int* ly) {
    *updates = g_pad_updates.load();
    *buttons = g_pad_raw.load();
    *lx = g_pad_lx.load();
    *ly = g_pad_ly.load();
}
