// SPDX-License-Identifier: MIT
#include "config.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>

namespace rr {

namespace {
constexpr int kConfigVersion = 3;
using Ini =std::map<std::string, std::map<std::string, std::string>>;

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

Ini parseIni(const std::filesystem::path& file) {
    Ini ini;
    std::ifstream f(file);
    std::string line, section;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') { section = line.substr(1, line.size() - 2); continue; }
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        ini[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return ini;
}

struct Reader {
    const Ini& ini;
    const std::string* sec;
    const std::string* get(const char* key) const {
        auto s = ini.find(*sec);
        if (s == ini.end()) return nullptr;
        auto k = s->second.find(key);
        return k == s->second.end() ? nullptr : &k->second;
    }
    void val(const char* k, int& v) const { if (auto s = get(k)) v = std::atoi(s->c_str()); }
    void val(const char* k, float& v) const { if (auto s = get(k)) v = float(std::atof(s->c_str())); }
    void val(const char* k, bool& v) const { if (auto s = get(k)) v = (*s == "1" || *s == "true"); }
    void val(const char* k, std::string& v) const { if (auto s = get(k)) v = *s; }
    template <class E> void en(const char* k, E& v) const { int i = int(v); val(k, i); v = E(i); }
};

struct Writer {
    std::ostringstream& o;
    void sec(const char* s) { o << "\n[" << s << "]\n"; }
    void val(const char* k, int v) { o << k << " = " << v << "\n"; }
    void val(const char* k, float v) { o << k << " = " << v << "\n"; }
    void val(const char* k, bool v) { o << k << " = " << (v ? 1 : 0) << "\n"; }
    void val(const char* k, const std::string& v) { o << k << " = " << v << "\n"; }
    template <class E> void en(const char* k, E v) { val(k, int(v)); }
};

// One table drives both load and save so they never drift apart.
template <class IO, class S> void videoFields(IO& io, S& v) {
    io.en("window_mode", v.windowMode); io.val("window_width", v.windowW); io.val("window_height", v.windowH);
    io.val("fullscreen_width", v.fullscreenW); io.val("fullscreen_height", v.fullscreenH);
    io.val("fullscreen_hz", v.fullscreenHz); io.en("vsync", v.vsync); io.val("fps_limit", v.fpsLimit);
    io.val("show_fps", v.showFps); io.en("render_mode", v.renderMode); io.en("filter", v.filter);
    io.val("integer_scale", v.integerScale); io.en("aspect", v.aspect); io.val("widescreen", v.widescreen);
    io.val("run_ahead", v.runAhead); io.val("low_latency", v.lowLatency);
    io.en("crt", v.crt); io.val("scanlines", v.scanlines); io.val("curvature", v.curvature);
    io.val("vignette", v.vignette); io.val("mask_strength", v.maskStrength); io.en("anti_alias", v.antiAlias);
    io.val("msaa", v.msaa); io.val("frame_interpolation", v.frameInterpolation);
    io.val("brightness", v.brightness); io.val("contrast", v.contrast); io.val("saturation", v.saturation);
    io.val("gamma", v.gamma); io.val("palette_hue", v.paletteHue); io.val("palette_saturation", v.paletteSaturation);
    io.val("palette_mode", v.paletteMode); io.val("vibrance", v.vibrance);
    io.val("hide_hmove_bars", v.hideHmoveBars); io.val("hd_textures", v.hdTextures);
    io.val("classic_status_bar", v.classicStatusBar);
}
template <class IO, class S> void audioFields(IO& io, S& a) {
    io.val("master", a.master); io.val("mute", a.mute); io.val("mute_unfocused", a.muteWhenUnfocused);
    io.val("low_pass", a.lowPass); io.val("buffer_ms", a.bufferMs);
}
template <class IO, class S> void gameFields(IO& io, S& g) {
    io.en("coop_mode", g.coop); io.val("players", g.players); io.val("start_bridge5", g.startAtBridge5);
    io.val("show_mode_select", g.showModeSelect);
    io.val("difficulty_p1_a", g.difficultyA[0]); io.val("difficulty_p2_a", g.difficultyA[1]);
    io.val("color_tv", g.colorTv); io.val("save_slot", g.saveSlot); io.val("pause_on_focus_loss", g.pauseOnFocusLoss);
}
template <class IO, class S> void uiFields(IO& io, S& u) {
    io.val("language", u.language); io.val("ui_scale", u.uiScale); io.val("skip_launcher", u.skipLauncher);
}
} // namespace

void Settings::load(const std::filesystem::path& file) {
    input.setDefaults();
    if (!std::filesystem::exists(file)) return;
    const Ini ini = parseIni(file);
    std::string s;
    Reader r{ini, &s};
    int version = 1;
    s = "meta"; r.val("version", version);
    s = "video"; videoFields(r, video);
    s = "audio"; audioFields(r, audio);
    s = "game"; gameFields(r, game);
    s = "ui"; uiFields(r, ui);
    s = "input"; r.val("mouse_sensitivity", input.mouseSensitivity); r.val("stick_deadzone", input.stickDeadzone);
    for (int p = 0; p < kMaxPlayers; ++p) {
        s = "input.p" + std::to_string(p + 1);
        r.val("gamepad", input.padForPlayer[p]);
        for (int a = 0; a < kNumActions; ++a)
            for (int slot = 0; slot < kBindSlots; ++slot) {
                const std::string key = std::string(actionId(Action(a))) + "." + std::to_string(slot);
                if (const std::string* v = r.get(key.c_str())) input.map[p][a][slot] = Binding::fromString(*v);
            }
    }
    // v1 -> v2: F1 became the menu key, F3/F4 select players, F10 toggles FPS,
    // and the default aspect is the new widescreen fill.
    if (version < 2) {
        InputBindings def;
        def.setDefaults();
        for (int a = kNumPlayerActions; a < kNumActions; ++a) input.map[0][a] = def.map[0][a];
        video.aspect = AspectMode::Widescreen;
    }
    // v2 -> v3: co-op keyboard layout (P1 = WASD + Space, P2 = arrows + Right Ctrl).
    if (version < 3) {
        InputBindings def;
        def.setDefaults();
        for (int p = 0; p < kMaxPlayers; ++p)
            for (int a = 0; a < kNumPlayerActions; ++a) input.map[p][a] = def.map[p][a];
    }
    video.msaa = std::clamp(video.msaa, 0, 8);
    video.runAhead = std::clamp(video.runAhead, 0, 2);
    game.saveSlot = std::clamp(game.saveSlot, 0, 9);
    game.players = std::clamp(game.players, 1, 2);
    if (ui.language != "pt") ui.language = "en";
}

bool Settings::save(const std::filesystem::path& file) const {
    std::ostringstream o;
    o << "; River Raid PC Launcher settings. Delete this file to restore defaults.\n";
    Writer w{o};
    auto& self = const_cast<Settings&>(*this);
    w.sec("meta"); w.val("version", kConfigVersion);
    w.sec("video"); videoFields(w, self.video);
    w.sec("audio"); audioFields(w, self.audio);
    w.sec("game"); gameFields(w, self.game);
    w.sec("ui"); uiFields(w, self.ui);
    w.sec("input"); w.val("mouse_sensitivity", input.mouseSensitivity); w.val("stick_deadzone", input.stickDeadzone);
    for (int p = 0; p < kMaxPlayers; ++p) {
        const std::string sec = "input.p" + std::to_string(p + 1);
        w.sec(sec.c_str());
        w.val("gamepad", input.padForPlayer[p]);
        const int actions = p == 0 ? kNumActions : kNumPlayerActions;
        for (int a = 0; a < actions; ++a)
            for (int slot = 0; slot < kBindSlots; ++slot) {
                const std::string key = std::string(actionId(Action(a))) + "." + std::to_string(slot);
                w.val(key.c_str(), input.map[p][a][slot].toString());
            }
    }
    std::ofstream f(file, std::ios::trunc);
    if (!f) return false;
    f << o.str();
    return bool(f);
}

} // namespace rr
