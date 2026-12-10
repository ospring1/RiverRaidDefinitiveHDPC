// SPDX-License-Identifier: MIT
#include "input.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "log.h"

namespace rr {

namespace {
const char* kActionIds[kNumActions] = {
    "up", "down", "left", "right", "fire",
    "start", "select", "pause", "menu", "save_state", "load_state", "next_slot", "prev_slot",
    "fullscreen", "toggle_fps", "screenshot", "fast_forward", "one_player", "two_players",
};

const char* mouseButtonName(int b) {
    switch (b) {
    case SDL_BUTTON_LEFT: return "left";
    case SDL_BUTTON_RIGHT: return "right";
    case SDL_BUTTON_MIDDLE: return "middle";
    case SDL_BUTTON_X1: return "x1";
    case SDL_BUTTON_X2: return "x2";
    default: return "?";
    }
}
int mouseButtonFromName(const std::string& s) {
    if (s == "left") return SDL_BUTTON_LEFT;
    if (s == "right") return SDL_BUTTON_RIGHT;
    if (s == "middle") return SDL_BUTTON_MIDDLE;
    if (s == "x1") return SDL_BUTTON_X1;
    if (s == "x2") return SDL_BUTTON_X2;
    return 0;
}
} // namespace

const char* actionId(Action a) { return kActionIds[int(a)]; }

// ---------------------------------------------------------------------------
// Binding <-> string
// ---------------------------------------------------------------------------
std::string Binding::toString() const {
    switch (type) {
    case Type::Key: return std::string("key:") + SDL_GetScancodeName(SDL_Scancode(code));
    case Type::MouseButton: return std::string("mouse:") + mouseButtonName(code);
    case Type::MouseAxis: return std::string("mouseaxis:") + (code == 0 ? "x" : "y") + (dir < 0 ? "-" : "+");
    case Type::PadButton: return std::string("pad:") + SDL_GetGamepadStringForButton(SDL_GamepadButton(code));
    case Type::PadAxis: return std::string("padaxis:") + SDL_GetGamepadStringForAxis(SDL_GamepadAxis(code)) + (dir < 0 ? "-" : "+");
    default: return "none";
    }
}

Binding Binding::fromString(const std::string& s) {
    Binding b;
    const auto colon = s.find(':');
    if (colon == std::string::npos) return b;
    const std::string kind = s.substr(0, colon);
    std::string val = s.substr(colon + 1);
    auto takeDir = [&] {
        if (!val.empty() && (val.back() == '-' || val.back() == '+')) {
            b.dir = val.back() == '-' ? -1 : 1;
            val.pop_back();
        }
    };
    if (kind == "key") {
        const SDL_Scancode sc = SDL_GetScancodeFromName(val.c_str());
        if (sc != SDL_SCANCODE_UNKNOWN) { b.type = Type::Key; b.code = sc; }
    } else if (kind == "mouse") {
        if (int mb = mouseButtonFromName(val)) { b.type = Type::MouseButton; b.code = mb; }
    } else if (kind == "mouseaxis") {
        takeDir();
        b.type = Type::MouseAxis;
        b.code = (val == "y") ? 1 : 0;
    } else if (kind == "pad") {
        const SDL_GamepadButton gb = SDL_GetGamepadButtonFromString(val.c_str());
        if (gb != SDL_GAMEPAD_BUTTON_INVALID) { b.type = Type::PadButton; b.code = gb; }
    } else if (kind == "padaxis") {
        takeDir();
        const SDL_GamepadAxis ax = SDL_GetGamepadAxisFromString(val.c_str());
        if (ax != SDL_GAMEPAD_AXIS_INVALID) { b.type = Type::PadAxis; b.code = ax; }
    }
    return b;
}

std::string Binding::displayName() const {
    switch (type) {
    case Type::Key: return SDL_GetScancodeName(SDL_Scancode(code));
    case Type::MouseButton: return std::string("Mouse ") + mouseButtonName(code);
    case Type::MouseAxis: return std::string("Mouse ") + (code == 0 ? "X" : "Y") + (dir < 0 ? "-" : "+");
    case Type::PadButton: return std::string("Pad ") + SDL_GetGamepadStringForButton(SDL_GamepadButton(code));
    case Type::PadAxis: return std::string("Pad ") + SDL_GetGamepadStringForAxis(SDL_GamepadAxis(code)) + (dir < 0 ? "-" : "+");
    default: return "-";
    }
}

// ---------------------------------------------------------------------------
// Defaults
// ---------------------------------------------------------------------------
void InputBindings::setDefaults() {
    for (auto& pl : map)
        for (auto& act : pl) act = {};
    auto key = [](SDL_Scancode s) { Binding b; b.type = Binding::Type::Key; b.code = s; return b; };
    auto padB = [](SDL_GamepadButton g) { Binding b; b.type = Binding::Type::PadButton; b.code = g; return b; };
    auto mouseB = [](int m) { Binding b; b.type = Binding::Type::MouseButton; b.code = m; return b; };
    auto mouseA = [](int axis, int dir) { Binding b; b.type = Binding::Type::MouseAxis; b.code = axis; b.dir = dir; return b; };
    auto set = [&](int p, Action a, Binding b0, Binding b1, Binding b2) { map[p][int(a)] = {b0, b1, b2}; };

    // Player 1: WASD, Space (or mouse) to fire, gamepad #1
    set(0, Action::Up, key(SDL_SCANCODE_W), {}, padB(SDL_GAMEPAD_BUTTON_DPAD_UP));
    set(0, Action::Down, key(SDL_SCANCODE_S), {}, padB(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    set(0, Action::Left, key(SDL_SCANCODE_A), {}, padB(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
    set(0, Action::Right, key(SDL_SCANCODE_D), {}, padB(SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
    set(0, Action::Fire, key(SDL_SCANCODE_SPACE), mouseB(SDL_BUTTON_LEFT), padB(SDL_GAMEPAD_BUTTON_SOUTH));
    // Player 2: arrows (or numpad), Right Ctrl, gamepad #2.
    // In one-player games both sets steer player 1 (see App::buildConsoleInput).
    set(1, Action::Up, key(SDL_SCANCODE_UP), key(SDL_SCANCODE_KP_8), padB(SDL_GAMEPAD_BUTTON_DPAD_UP));
    set(1, Action::Down, key(SDL_SCANCODE_DOWN), key(SDL_SCANCODE_KP_5), padB(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    set(1, Action::Left, key(SDL_SCANCODE_LEFT), key(SDL_SCANCODE_KP_4), padB(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
    set(1, Action::Right, key(SDL_SCANCODE_RIGHT), key(SDL_SCANCODE_KP_6), padB(SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
    set(1, Action::Fire, key(SDL_SCANCODE_RCTRL), key(SDL_SCANCODE_KP_0), padB(SDL_GAMEPAD_BUTTON_SOUTH));

    // System actions (player 1 slot)
    set(0, Action::Start, key(SDL_SCANCODE_RETURN), key(SDL_SCANCODE_F2), padB(SDL_GAMEPAD_BUTTON_START));
    set(0, Action::Select, key(SDL_SCANCODE_BACKSPACE), {}, padB(SDL_GAMEPAD_BUTTON_BACK));
    set(0, Action::Pause, key(SDL_SCANCODE_P), key(SDL_SCANCODE_PAUSE), {});
    set(0, Action::Menu, key(SDL_SCANCODE_F1), key(SDL_SCANCODE_ESCAPE), padB(SDL_GAMEPAD_BUTTON_GUIDE));
    set(0, Action::SaveState, key(SDL_SCANCODE_F5), {}, {});
    set(0, Action::LoadState, key(SDL_SCANCODE_F8), {}, {});
    set(0, Action::NextSlot, key(SDL_SCANCODE_F7), {}, {});
    set(0, Action::PrevSlot, key(SDL_SCANCODE_F6), {}, {});
    set(0, Action::Fullscreen, key(SDL_SCANCODE_F11), {}, {});
    set(0, Action::ToggleFps, key(SDL_SCANCODE_F10), {}, {});
    set(0, Action::Screenshot, key(SDL_SCANCODE_F12), {}, {});
    set(0, Action::FastForward, key(SDL_SCANCODE_TAB), {}, {});
    set(0, Action::OnePlayer, key(SDL_SCANCODE_F3), {}, {});
    set(0, Action::TwoPlayers, key(SDL_SCANCODE_F4), {}, {});
    (void)mouseA;  // mouse steering is opt-in from the Controls tab

    padForPlayer[0] = 0;
    padForPlayer[1] = 1;
    mouseSensitivity = 1.0f;
    stickDeadzone = 0.35f;
}

// ---------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------
void Input::init() {
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count; ++i)
            if (SDL_Gamepad* g = SDL_OpenGamepad(ids[i])) pads_.push_back(g);
        SDL_free(ids);
    }
}

void Input::shutdown() {
    for (auto* p : pads_) SDL_CloseGamepad(p);
    pads_.clear();
}

std::string Input::gamepadName(int idx) const {
    if (idx < 0 || idx >= int(pads_.size())) return "";
    const char* n = SDL_GetGamepadName(pads_[idx]);
    return n ? n : "Gamepad";
}

SDL_Gamepad* Input::padFor(int player) const {
    const int idx = bindings.padForPlayer[player];
    return (idx >= 0 && idx < int(pads_.size())) ? pads_[idx] : nullptr;
}

void Input::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        if (SDL_Gamepad* g = SDL_OpenGamepad(e.gdevice.which)) {
            pads_.push_back(g);
            RR_LOG("Controller connected: #%d %s", int(pads_.size()), SDL_GetGamepadName(g) ? SDL_GetGamepadName(g) : "?");
        }
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        for (size_t i = 0; i < pads_.size(); ++i)
            if (SDL_GetGamepadID(pads_[i]) == e.gdevice.which) {
                RR_LOG("Controller disconnected: #%d", int(i + 1));
                SDL_CloseGamepad(pads_[i]);
                pads_.erase(pads_.begin() + long(i));
                break;
            }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        mouseDX_ += e.motion.xrel;
        mouseDY_ += e.motion.yrel;
        break;
    default: break;
    }

    if (!capturing_) return;
    Binding b;
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        b.type = Binding::Type::Key; b.code = e.key.scancode;
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        b.type = Binding::Type::MouseButton; b.code = e.button.button;
    } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        b.type = Binding::Type::PadButton; b.code = e.gbutton.button;
    } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && std::abs(e.gaxis.value) > 24000) {
        b.type = Binding::Type::PadAxis; b.code = e.gaxis.axis; b.dir = e.gaxis.value < 0 ? -1 : 1;
    } else if (e.type == SDL_EVENT_MOUSE_MOTION && (std::abs(e.motion.xrel) > 25 || std::abs(e.motion.yrel) > 25)) {
        b.type = Binding::Type::MouseAxis;
        const bool horiz = std::abs(e.motion.xrel) >= std::abs(e.motion.yrel);
        b.code = horiz ? 0 : 1;
        b.dir = (horiz ? e.motion.xrel : e.motion.yrel) < 0 ? -1 : 1;
    }
    if (!b.empty()) {
        captured_ = b;
        hasCaptured_ = true;
        capturing_ = false;
    }
}

bool Input::takeCaptured(Binding& out) {
    if (!hasCaptured_) return false;
    out = captured_;
    hasCaptured_ = false;
    return true;
}

bool Input::bindingActive(int player, const Binding& b) const {
    switch (b.type) {
    case Binding::Type::Key: {
        int n = 0;
        const bool* ks = SDL_GetKeyboardState(&n);
        return b.code < n && ks[b.code];
    }
    case Binding::Type::MouseButton:
        return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MASK(b.code)) != 0;
    case Binding::Type::MouseAxis: {
        const float acc = b.code == 0 ? mouseAccX_ : mouseAccY_;
        return acc * float(b.dir) > 1.5f;
    }
    case Binding::Type::PadButton:
        if (SDL_Gamepad* g = padFor(player)) return SDL_GetGamepadButton(g, SDL_GamepadButton(b.code));
        return false;
    case Binding::Type::PadAxis:
        if (SDL_Gamepad* g = padFor(player)) {
            const float v = SDL_GetGamepadAxis(g, SDL_GamepadAxis(b.code)) / 32767.0f;
            return v * float(b.dir) > bindings.stickDeadzone;
        }
        return false;
    default: return false;
    }
}

void Input::beginFrame() {
    // Mouse motion is smoothed so short flicks keep the direction held briefly.
    mouseAccX_ = mouseAccX_ * 0.55f + mouseDX_ * bindings.mouseSensitivity * 0.25f;
    mouseAccY_ = mouseAccY_ * 0.55f + mouseDY_ * bindings.mouseSensitivity * 0.25f;
    mouseDX_ = mouseDY_ = 0;

    prev_ = cur_;
    for (int p = 0; p < kMaxPlayers; ++p)
        for (int a = 0; a < kNumActions; ++a) {
            bool on = false;
            for (const auto& b : bindings.map[p][a]) on = on || bindingActive(p, b);
            cur_[p][a] = on;
        }

    // Analog sticks always steer in addition to explicit bindings.
    for (int p = 0; p < kMaxPlayers; ++p)
        if (SDL_Gamepad* g = padFor(p)) {
            const float x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
            const float y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
            const float dz = bindings.stickDeadzone;
            if (x < -dz) cur_[p][int(Action::Left)] = true;
            if (x > dz) cur_[p][int(Action::Right)] = true;
            if (y < -dz) cur_[p][int(Action::Up)] = true;
            if (y > dz) cur_[p][int(Action::Down)] = true;
            if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000) cur_[p][int(Action::Fire)] = true;
        }
}

bool Input::down(int player, Action a) const { return cur_[player][int(a)]; }
bool Input::pressed(int player, Action a) const { return cur_[player][int(a)] && !prev_[player][int(a)]; }

void Input::setMouseCaptured(SDL_Window* w, bool on) { SDL_SetWindowRelativeMouseMode(w, on); }

} // namespace rr
