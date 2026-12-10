// Action-based input: every gameplay/system action can be bound to keyboard
// keys, mouse buttons/motion and gamepad buttons/axes, per player.
// SPDX-License-Identifier: MIT
#pragma once
#include <SDL3/SDL.h>

#include <array>
#include <string>
#include <vector>

namespace rr {

enum class Action : int {
    // per-player
    Up, Down, Left, Right, Fire,
    // system (player 1 slot only)
    Start, Select, Pause, Menu, SaveState, LoadState, NextSlot, PrevSlot,
    Fullscreen, ToggleFps, Screenshot, FastForward, OnePlayer, TwoPlayers,
    Count
};
constexpr int kNumActions = int(Action::Count);
constexpr int kNumPlayerActions = int(Action::Fire) + 1;
constexpr int kMaxPlayers = 2;
constexpr int kBindSlots = 3;  // [0] primary, [1] alternate, [2] gamepad

const char* actionId(Action a);  // stable config/i18n id, e.g. "up", "save_state"

struct Binding {
    enum class Type : uint8_t { None, Key, MouseButton, MouseAxis, PadButton, PadAxis };
    Type type = Type::None;
    int code = 0;  // scancode / mouse button / gamepad button / axis id
    int dir = 0;   // for axes: -1 or +1 (mouse axis: 0=x, 1=y in code)

    bool empty() const { return type == Type::None; }
    std::string toString() const;               // config form: "key:Space"
    static Binding fromString(const std::string& s);
    std::string displayName() const;            // UI form: "Space", "Pad A", "Mouse X-"
};

struct InputBindings {
    std::array<std::array<std::array<Binding, kBindSlots>, kNumActions>, kMaxPlayers> map{};
    int padForPlayer[kMaxPlayers] = {0, 1};  // gamepad index assigned to each player
    float mouseSensitivity = 1.0f;
    float stickDeadzone = 0.35f;
    void setDefaults();
};

class Input {
public:
    void init();
    void shutdown();
    void handleEvent(const SDL_Event& e);
    void beginFrame();  // call once per rendered frame before queries

    bool down(int player, Action a) const;
    bool pressed(int player, Action a) const;  // edge: went down this frame

    // Rebinding capture: returns true once a new binding was captured.
    void startCapture() { capturing_ = true; captured_ = {}; }
    void cancelCapture() { capturing_ = false; }
    bool capturing() const { return capturing_; }
    bool takeCaptured(Binding& out);

    void setMouseCaptured(SDL_Window* w, bool on);
    int gamepadCount() const { return int(pads_.size()); }
    std::string gamepadName(int idx) const;

    InputBindings bindings;

private:
    bool bindingActive(int player, const Binding& b) const;
    SDL_Gamepad* padFor(int player) const;

    std::vector<SDL_Gamepad*> pads_;
    std::array<std::array<bool, kNumActions>, kMaxPlayers> cur_{}, prev_{};
    float mouseDX_ = 0, mouseDY_ = 0, mouseAccX_ = 0, mouseAccY_ = 0;
    bool capturing_ = false;
    Binding captured_{};
    bool hasCaptured_ = false;
};

} // namespace rr
