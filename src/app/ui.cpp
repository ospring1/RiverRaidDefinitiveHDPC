// SPDX-License-Identifier: MIT
#include "ui.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "app.h"
#include "gl.h"
#include "i18n.h"
#include "icon_data.h"

namespace rr::ui {

namespace {

// Combo over an enum using translated labels.
template <class E>
bool enumCombo(const char* labelKey, E& value, std::initializer_list<const char*> itemKeys) {
    int cur = int(value);
    std::vector<const char*> items;
    for (const char* k : itemKeys) items.push_back(tr(k));
    const std::string id = std::string(tr(labelKey)) + "##" + labelKey;
    if (ImGui::Combo(id.c_str(), &cur, items.data(), int(items.size()))) {
        value = E(cur);
        return true;
    }
    return false;
}

bool check(const char* key, bool& v) { return ImGui::Checkbox((std::string(tr(key)) + "##" + key).c_str(), &v); }
bool sliderF(const char* key, float& v, float lo, float hi, const char* fmt = "%.2f") {
    return ImGui::SliderFloat((std::string(tr(key)) + "##" + key).c_str(), &v, lo, hi, fmt);
}
bool sliderI(const char* key, int& v, int lo, int hi) {
    return ImGui::SliderInt((std::string(tr(key)) + "##" + key).c_str(), &v, lo, hi);
}

void sectionTitle(const char* key) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.55f, 0.78f, 1.0f, 1.0f), "%s", tr(key));
    ImGui::Separator();
}

// --------------------------------------------------------------------------
void tabGame(App& app) {
    auto& g = app.settings.game;
    bool dirty = false;

    dirty |= check("game.start_directly", app.settings.ui.skipLauncher);
    dirty |= check("game.show_mode_select", g.showModeSelect);
    // The game mode itself is chosen in the in-game mode menu (or F3 / F4).
    ImGui::TextDisabled("%s", tr("game.mode_hint"));

    int d0 = g.difficultyA[0] ? 1 : 0, d1 = g.difficultyA[1] ? 1 : 0;
    const char* diffs[] = {tr("game.diff_b"), tr("game.diff_a")};
    if (ImGui::Combo((std::string(tr("game.difficulty_p1")) + "##d0").c_str(), &d0, diffs, 2)) { g.difficultyA[0] = d0; dirty = true; }
    if (ImGui::Combo((std::string(tr("game.difficulty_p2")) + "##d1").c_str(), &d1, diffs, 2)) { g.difficultyA[1] = d1; dirty = true; }
    dirty |= check("game.color_tv", g.colorTv);
    dirty |= check("game.pause_focus", g.pauseOnFocusLoss);
    dirty |= sliderI("game.save_slot", g.saveSlot, 0, 9);
    if (dirty) app.saveSettings();
}

void tabVideo(App& app) {
    auto& v = app.settings.video;
    bool dirty = false, window = false;

    sectionTitle("video.section_display");
    window |= enumCombo("video.window_mode", v.windowMode, {"video.windowed", "video.borderless", "video.exclusive"});

    if (v.windowMode == WindowMode::Exclusive) {
        const SDL_DisplayID d = SDL_GetDisplayForWindow(app.window);
        int count = 0;
        SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(d, &count);
        char cur[64];
        if (v.fullscreenW > 0) std::snprintf(cur, sizeof(cur), "%dx%d @ %.0f Hz", v.fullscreenW, v.fullscreenH, v.fullscreenHz);
        else std::snprintf(cur, sizeof(cur), "%s", tr("video.desktop"));
        if (ImGui::BeginCombo((std::string(tr("video.resolution")) + "##res").c_str(), cur)) {
            if (ImGui::Selectable(tr("video.desktop"), v.fullscreenW == 0)) {
                v.fullscreenW = v.fullscreenH = 0; v.fullscreenHz = 0; window = true;
            }
            for (int i = 0; i < count; ++i) {
                char label[64];
                std::snprintf(label, sizeof(label), "%dx%d @ %.0f Hz", modes[i]->w, modes[i]->h, modes[i]->refresh_rate);
                const bool sel = modes[i]->w == v.fullscreenW && modes[i]->h == v.fullscreenH &&
                                 int(modes[i]->refresh_rate + 0.5f) == int(v.fullscreenHz + 0.5f);
                if (ImGui::Selectable(label, sel)) {
                    v.fullscreenW = modes[i]->w; v.fullscreenH = modes[i]->h; v.fullscreenHz = modes[i]->refresh_rate;
                    window = true;
                }
            }
            ImGui::EndCombo();
        }
        SDL_free(modes);
    } else if (v.windowMode == WindowMode::Windowed) {
        static const int sizes[][2] = {{640, 480}, {960, 720}, {1280, 960}, {1600, 1200}, {1920, 1080}, {2560, 1440}};
        char cur[32];
        std::snprintf(cur, sizeof(cur), "%dx%d", v.windowW, v.windowH);
        if (ImGui::BeginCombo((std::string(tr("video.resolution")) + "##wres").c_str(), cur)) {
            for (const auto& s : sizes) {
                char label[32];
                std::snprintf(label, sizeof(label), "%dx%d", s[0], s[1]);
                if (ImGui::Selectable(label, s[0] == v.windowW && s[1] == v.windowH)) {
                    v.windowW = s[0]; v.windowH = s[1]; window = true;
                }
            }
            ImGui::EndCombo();
        }
    }

    if (enumCombo("video.vsync", v.vsync, {"common.off", "common.on", "video.vsync_adaptive"})) {
        app.applyVSync();
        dirty = true;
    }
    ImGui::BeginDisabled(v.vsync != VSyncMode::Off);
    {
        static const int limits[] = {0, 30, 60, 75, 120, 144, 165, 240, 360};
        char cur[32];
        if (v.fpsLimit == 0) std::snprintf(cur, sizeof(cur), "%s", tr("video.unlimited"));
        else std::snprintf(cur, sizeof(cur), "%d", v.fpsLimit);
        if (ImGui::BeginCombo((std::string(tr("video.fps_limit")) + "##fps").c_str(), cur)) {
            for (int l : limits) {
                char label[32];
                if (l == 0) std::snprintf(label, sizeof(label), "%s", tr("video.unlimited"));
                else std::snprintf(label, sizeof(label), "%d", l);
                if (ImGui::Selectable(label, v.fpsLimit == l)) { v.fpsLimit = l; dirty = true; }
            }
            ImGui::EndCombo();
        }
        // Any specific value (0 = unlimited).
        int custom = v.fpsLimit;
        if (ImGui::InputInt((std::string(tr("video.fps_custom")) + "##fpscustom").c_str(), &custom, 1, 10)) {
            custom = custom < 0 ? 0 : (custom > 1000 ? 1000 : custom);
            if (custom != v.fpsLimit) { v.fpsLimit = custom; dirty = true; }
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("video.fps_custom_hint"));
    }
    ImGui::EndDisabled();
    if (v.vsync != VSyncMode::Off) ImGui::TextDisabled("%s", tr("video.fps_limit_vsync"));
    dirty |= check("video.show_fps", v.showFps);

    sectionTitle("video.section_latency");
    dirty |= sliderI("video.run_ahead", v.runAhead, 0, 2);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("video.run_ahead_tip"));
    dirty |= check("video.low_latency", v.lowLatency);

    if (window) {
        app.applyWindowMode();
        dirty = true;
    }
    if (dirty) app.saveSettings();
}

void tabGraphics(App& app) {
    auto& v = app.settings.video;
    bool dirty = false, palette = false;

    // Presets: one click to the original look or a modern one; every option
    // below stays individually adjustable afterwards.
    sectionTitle("video.section_presets");
    auto resetPicture = [&] {
        v.brightness = v.contrast = v.saturation = v.gamma = 1.0f;
        const VideoSettings def;
        v.paletteHue = def.paletteHue;
        v.paletteSaturation = def.paletteSaturation;
        v.integerScale = false;
    };
    if (ImGui::Button(tr("video.preset_original"))) {
        resetPicture();
        v.aspect = AspectMode::Tv4x3; v.filter = ScaleFilter::Nearest; v.crt = CrtMode::Off;
        v.antiAlias = AntiAlias::Off; v.hideHmoveBars = false; v.classicStatusBar = true;
        v.paletteMode = 0; v.vibrance = 0.0f;
        palette = dirty = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("video.preset_original_tip"));
    ImGui::SameLine();
    if (ImGui::Button(tr("video.preset_modern"))) {
        resetPicture();
        v.aspect = AspectMode::Widescreen; v.filter = ScaleFilter::SharpBilinear; v.crt = CrtMode::Off;
        v.antiAlias = AntiAlias::Fxaa; v.hideHmoveBars = true; v.classicStatusBar = false;
        v.paletteMode = 1; v.vibrance = 0.35f;
        palette = dirty = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("video.preset_modern_tip"));
    ImGui::SameLine();
    if (ImGui::Button(tr("video.preset_crt"))) {
        resetPicture();
        v.aspect = AspectMode::Tv4x3; v.filter = ScaleFilter::SharpBilinear; v.crt = CrtMode::Crt;
        v.scanlines = 0.35f; v.curvature = 0.08f; v.vignette = 0.25f; v.maskStrength = 0.15f;
        v.antiAlias = AntiAlias::Off; v.hideHmoveBars = true;
        v.paletteMode = 0; v.vibrance = 0.15f;
        palette = dirty = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("video.preset_crt_tip"));

    sectionTitle("video.section_image");
    // Enhanced HD renderer is on the roadmap; Original is the accurate TIA output.
    {
        int cur = int(v.renderMode);
        const char* items[] = {tr("video.render_original"), tr("video.render_enhanced")};
        const std::string id = std::string(tr("video.render_mode")) + "##rm";
        if (ImGui::BeginCombo(id.c_str(), items[cur])) {
            if (ImGui::Selectable(items[0], cur == 0)) { v.renderMode = RenderMode::Original; dirty = true; }
            ImGui::BeginDisabled(true);
            ImGui::Selectable((std::string(items[1]) + " " + tr("common.coming_soon")).c_str(), cur == 1);
            ImGui::EndDisabled();
            ImGui::EndCombo();
        }
    }
    dirty |= enumCombo("video.filter", v.filter, {"video.filter_nearest", "video.filter_sharp", "video.filter_bilinear"});
    dirty |= enumCombo("video.aspect", v.aspect,
                       {"video.aspect_43", "video.aspect_pixel", "video.aspect_stretch", "video.aspect_wide"});
    ImGui::BeginDisabled(v.aspect == AspectMode::Widescreen || v.aspect == AspectMode::Stretch);
    dirty |= check("video.integer_scale", v.integerScale);
    ImGui::EndDisabled();
    if (check("video.hide_hmove", v.hideHmoveBars)) { palette = true; dirty = true; }
    if (check("video.classic_bar", v.classicStatusBar)) { palette = true; dirty = true; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("video.classic_bar_tip"));

    dirty |= enumCombo("video.crt", v.crt, {"common.off", "video.crt_scanlines", "video.crt_full"});
    if (v.crt != CrtMode::Off) dirty |= sliderF("video.scanline_strength", v.scanlines, 0.0f, 1.0f);
    if (v.crt == CrtMode::Crt) {
        dirty |= sliderF("video.curvature", v.curvature, 0.0f, 0.3f);
        dirty |= sliderF("video.vignette", v.vignette, 0.0f, 1.0f);
        dirty |= sliderF("video.mask", v.maskStrength, 0.0f, 0.5f);
    }

    dirty |= enumCombo("video.anti_alias", v.antiAlias, {"common.off", "FXAA"});

    ImGui::BeginDisabled(v.renderMode != RenderMode::Enhanced);
    {
        const int opts[] = {0, 2, 4, 8};
        int idx = int(std::find(std::begin(opts), std::end(opts), v.msaa) - std::begin(opts));
        if (idx > 3) idx = 2;
        const char* items[] = {tr("common.off"), "2x", "4x", "8x"};
        if (ImGui::Combo((std::string(tr("video.msaa")) + "##msaa").c_str(), &idx, items, 4)) { v.msaa = opts[idx]; dirty = true; }
    }
    dirty |= check("video.interpolation", v.frameInterpolation);
    dirty |= check("video.widescreen", v.widescreen);
    dirty |= check("video.hd_textures", v.hdTextures);
    ImGui::EndDisabled();

    sectionTitle("video.section_color");
    {
        const char* modes[] = {tr("video.palette_composite"), tr("video.palette_rgb")};
        if (ImGui::Combo((std::string(tr("video.palette_mode")) + "##pm").c_str(), &v.paletteMode, modes, 2)) {
            palette = dirty = true;
        }
    }
    dirty |= sliderF("video.vibrance", v.vibrance, 0.0f, 1.0f);
    dirty |= sliderF("video.brightness", v.brightness, 0.5f, 1.5f);
    dirty |= sliderF("video.contrast", v.contrast, 0.5f, 1.5f);
    dirty |= sliderF("video.saturation", v.saturation, 0.0f, 2.0f);
    dirty |= sliderF("video.gamma", v.gamma, 0.5f, 2.0f);
    if (sliderF("video.palette_hue", v.paletteHue, -30.0f, 30.0f, "%.1f")) { palette = true; dirty = true; }
    if (sliderF("video.palette_sat", v.paletteSaturation, 0.0f, 0.6f)) { palette = true; dirty = true; }
    if (ImGui::Button(tr("common.defaults"))) {
        const VideoSettings def;
        const VideoSettings keep = v;
        v = def;
        // keep display configuration, reset only picture settings
        v.windowMode = keep.windowMode; v.windowW = keep.windowW; v.windowH = keep.windowH;
        v.fullscreenW = keep.fullscreenW; v.fullscreenH = keep.fullscreenH; v.fullscreenHz = keep.fullscreenHz;
        v.vsync = keep.vsync; v.fpsLimit = keep.fpsLimit; v.showFps = keep.showFps;
        palette = true;
        dirty = true;
    }
    if (palette) app.applyPalette();
    if (dirty) app.saveSettings();
}

void tabAudio(App& app) {
    auto& a = app.settings.audio;
    bool dirty = false;
    dirty |= sliderF("audio.volume", a.master, 0.0f, 1.0f);
    dirty |= check("audio.mute", a.mute);
    dirty |= check("audio.mute_unfocused", a.muteWhenUnfocused);
    dirty |= check("audio.low_pass", a.lowPass);
    dirty |= sliderI("audio.buffer", a.bufferMs, 20, 200);
    if (dirty) app.saveSettings();
}

void bindingRow(App& app, int player, Action action) {
    const int a = int(action);
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::TextUnformatted(tr((std::string("action.") + actionId(action)).c_str()));
    for (int slot = 0; slot < kBindSlots; ++slot) {
        ImGui::TableSetColumnIndex(slot + 1);
        Binding& b = app.input.bindings.map[player][a][slot];
        const bool waiting = app.bindingPlayer == player && app.bindingAction == a && app.bindingSlot == slot;
        std::string label = waiting ? "..." : b.displayName();
        label += "##b" + std::to_string(player) + "_" + std::to_string(a) + "_" + std::to_string(slot);
        if (ImGui::Button(label.c_str(), ImVec2(-1, 0))) {
            app.bindingPlayer = player;
            app.bindingAction = a;
            app.bindingSlot = slot;
            app.input.startCapture();
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            b = {};
            app.saveSettings();
        }
    }
}

void tabControls(App& app) {
    auto& ib = app.input.bindings;
    if (app.input.capturing()) ImGui::TextColored(ImVec4(1, 0.85f, 0.3f, 1), "%s", tr("controls.press"));
    else ImGui::TextDisabled("%s", tr("controls.clear_hint"));

    bool dirty = false;
    dirty |= sliderF("controls.mouse_sens", ib.mouseSensitivity, 0.1f, 4.0f);
    dirty |= sliderF("controls.deadzone", ib.stickDeadzone, 0.1f, 0.9f);

    if (ImGui::BeginTabBar("players")) {
        for (int p = 0; p < kMaxPlayers + 1; ++p) {
            const bool system = (p == kMaxPlayers);
            char title[64];
            if (system) std::snprintf(title, sizeof(title), "%s", tr("controls.system"));
            else std::snprintf(title, sizeof(title), tr("controls.player"), p + 1);
            if (!ImGui::BeginTabItem(title)) continue;
            const int player = system ? 0 : p;

            if (!system) {
                // gamepad assignment
                std::vector<std::string> names = {tr("controls.none")};
                for (int i = 0; i < app.input.gamepadCount(); ++i)
                    names.push_back(std::to_string(i + 1) + ": " + app.input.gamepadName(i));
                int sel = ib.padForPlayer[p] + 1;
                if (sel >= int(names.size())) sel = 0;
                const std::string id = std::string(tr("controls.assigned_pad")) + "##pad" + std::to_string(p);
                if (ImGui::BeginCombo(id.c_str(), names[sel].c_str())) {
                    for (int i = 0; i < int(names.size()); ++i)
                        if (ImGui::Selectable(names[i].c_str(), sel == i)) { ib.padForPlayer[p] = i - 1; dirty = true; }
                    ImGui::EndCombo();
                }
                if (ib.padForPlayer[0] >= 0 && ib.padForPlayer[0] == ib.padForPlayer[1])
                    ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "%s", tr("controls.same_pad"));
                ImGui::TextDisabled("%s", tr("controls.layout_hint"));
            }

            if (ImGui::BeginTable("binds", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch, 1.3f);
                ImGui::TableSetupColumn(tr("controls.primary"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn(tr("controls.alternate"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn(tr("controls.gamepad"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableHeadersRow();
                if (system)
                    for (int a = kNumPlayerActions; a < kNumActions; ++a) bindingRow(app, player, Action(a));
                else
                    for (int a = 0; a < kNumPlayerActions; ++a) bindingRow(app, player, Action(a));
                ImGui::EndTable();
            }
            if (!system && ImGui::Button(tr("common.defaults"))) {
                InputBindings def;
                def.setDefaults();
                for (int a = 0; a < kNumPlayerActions; ++a) ib.map[p][a] = def.map[p][a];
                ib.padForPlayer[p] = def.padForPlayer[p];
                dirty = true;
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (dirty) app.saveSettings();
}

void tabLanguage(App& app) {
    auto& u = app.settings.ui;
    int cur = (u.language == "pt") ? 1 : 0;
    const char* langs[] = {"English", "Português (Brasil)"};
    if (ImGui::Combo((std::string(tr("lang.label")) + "##lang").c_str(), &cur, langs, 2)) {
        u.language = cur == 1 ? "pt" : "en";
        setLanguage(u.language);
        SDL_SetWindowTitle(app.window, tr("app.title"));
        app.saveSettings();
    }
    if (sliderF("lang.ui_scale", u.uiScale, 0.75f, 2.0f)) {
        applyStyle(u.uiScale);
        app.saveSettings();
    }
}

void tabAbout(App& app) {
    ImGui::TextWrapped("%s", tr("about.text"));
    ImGui::Spacing();
    ImGui::TextUnformatted(tr("about.folders"));
    ImGui::Spacing();
    if (ImGui::Button("game/")) app.openFolder(app.paths.game);
    ImGui::SameLine();
    if (ImGui::Button("mods/")) app.openFolder(app.paths.mods);
    ImGui::SameLine();
    if (ImGui::Button("texture/")) app.openFolder(app.paths.texture);
    ImGui::SameLine();
    if (ImGui::Button("save/")) app.openFolder(app.paths.save);
    ImGui::SameLine();
    if (ImGui::Button("logs/")) app.openFolder(app.paths.log);
    ImGui::Spacing();
    ImGui::TextWrapped("%s", tr("about.logs"));
    ImGui::Spacing();
    ImGui::TextDisabled("RiverRaidDefinitiveHDPC v%s  |  Gustavo \"Spring\" Melo (Spring Code)  |  MIT License", RR_VERSION);
}

void settingsTabs(App& app) {
    if (!ImGui::BeginTabBar("settings")) return;
    struct Tab { const char* key; void (*fn)(App&); };
    const Tab tabs[] = {{"tab.game", tabGame}, {"tab.video", tabVideo}, {"tab.graphics", tabGraphics},
                        {"tab.audio", tabAudio}, {"tab.controls", tabControls}, {"tab.language", tabLanguage},
                        {"tab.about", tabAbout}};
    for (const auto& t : tabs) {
        const std::string label = std::string(tr(t.key)) + "###" + t.key;  // stable id across languages
        if (ImGui::BeginTabItem(label.c_str())) {
            ImGui::BeginChild("tabcontent", ImVec2(0, 0), ImGuiChildFlags_None);
            t.fn(app);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
    }
    ImGui::EndTabBar();
}

void romPanel(App& app) {
    const RomInfo& r = app.rom;
    ImGui::TextColored(ImVec4(0.55f, 0.78f, 1.0f, 1.0f), "%s", tr("rom.status"));
    switch (r.status) {
    case RomStatus::Ok: {
        const std::string name = pathToUtf8(r.path.filename()) + "  [" + r.variant + "]";
        ImGui::TextColored(ImVec4(0.45f, 0.9f, 0.45f, 1.0f), tr("rom.ok"), name.c_str());
        break;
    }
    case RomStatus::UnknownDump:
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), tr("rom.unknown"), r.md5.c_str());
        ImGui::PopTextWrapPos();
        break;
    case RomStatus::BadSize:
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", tr("rom.bad_size"));
        break;
    default:
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", tr("rom.missing"));
        ImGui::PopTextWrapPos();
        break;
    }
    if (ImGui::Button(tr("rom.browse"))) app.browseRom();
    ImGui::SameLine();
    if (ImGui::Button(tr("rom.open_folder"))) app.openFolder(app.paths.game);
    ImGui::SameLine();
    if (ImGui::Button(tr("rom.rescan"))) app.rescanRom();
}

} // namespace

void applyStyle(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    ImGui::StyleColorsDark(&s);
    s.WindowRounding = 8;
    s.FrameRounding = 5;
    s.GrabRounding = 5;
    s.TabRounding = 5;
    s.FramePadding = ImVec2(10, 6);
    s.ItemSpacing = ImVec2(10, 8);
    s.WindowPadding = ImVec2(16, 14);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.07f, 0.09f, 0.14f, 0.97f);
    c[ImGuiCol_FrameBg] = ImVec4(0.14f, 0.18f, 0.27f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.27f, 0.40f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.16f, 0.30f, 0.52f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.40f, 0.68f, 1.0f);
    c[ImGuiCol_Tab] = ImVec4(0.12f, 0.17f, 0.27f, 1.0f);
    c[ImGuiCol_TabHovered] = ImVec4(0.22f, 0.40f, 0.68f, 1.0f);
    c[ImGuiCol_TabSelected] = ImVec4(0.18f, 0.34f, 0.58f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.16f, 0.30f, 0.52f, 0.8f);
    c[ImGuiCol_CheckMark] = ImVec4(0.95f, 0.80f, 0.25f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.95f, 0.80f, 0.25f, 1.0f);
    s.ScaleAllSizes(scale);
    s.FontScaleMain = scale;
}

void drawLauncher(App& app) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 size(std::min(vp->WorkSize.x - 40.0f, 900.0f), std::min(vp->WorkSize.y - 40.0f, 760.0f));
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + (vp->WorkSize.x - size.x) / 2, vp->WorkPos.y + (vp->WorkSize.y - size.y) / 2));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

    // Header: the project badge next to the title.
    static GLuint iconTex = 0;
    if (!iconTex) {
        gl::GenTextures(1, &iconTex);
        gl::BindTexture(GL_TEXTURE_2D, iconTex);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl::PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kIconSize, kIconSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, kIconRgba);
    }
    const float iconPx = 96.0f * app.settings.ui.uiScale;
    ImGui::Image(ImTextureRef(ImTextureID(iconTex)), ImVec2(iconPx, iconPx));
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + iconPx * 0.5f - ImGui::GetFontSize());
    ImGui::SetWindowFontScale(1.8f);
    ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.25f, 1.0f), "%s", tr("app.title"));
    ImGui::SetWindowFontScale(1.0f);
    ImGui::Separator();
    romPanel(app);
    ImGui::Spacing();

    ImGui::BeginDisabled(app.rom.data4k.empty());
    if (ImGui::Button(tr("menu.play"), ImVec2(200, 48))) app.startGame();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(tr("menu.exit"), ImVec2(120, 48))) app.quit = true;

    ImGui::Spacing();
    settingsTabs(app);
    ImGui::End();
}

void drawPauseMenu(App& app) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                                                  IM_COL32(0, 0, 0, 140));
    const ImVec2 size(std::min(vp->WorkSize.x - 40.0f, 860.0f), std::min(vp->WorkSize.y - 40.0f, 720.0f));
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + (vp->WorkSize.x - size.x) / 2, vp->WorkPos.y + (vp->WorkSize.y - size.y) / 2));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##pause", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.25f, 1.0f), "%s", tr("menu.paused"));
    ImGui::Separator();
    if (ImGui::Button(tr("menu.resume"), ImVec2(170, 40))) app.menuOpen = false;
    ImGui::SameLine();
    if (ImGui::Button(tr("menu.reset"), ImVec2(170, 40))) app.chooseMode(App::modeIndex(app.settings.game));
    ImGui::SameLine();
    if (ImGui::Button(tr("menu.change_mode"), ImVec2(170, 40))) app.openModeSelect();
    ImGui::SameLine();
    if (ImGui::Button(tr("menu.quit_launcher"), ImVec2(200, 40))) app.backToLauncher();
    ImGui::SameLine();
    if (ImGui::Button(tr("menu.exit"), ImVec2(110, 40))) app.quit = true;
    ImGui::Spacing();
    settingsTabs(app);
    ImGui::End();
}

// Mode menu shown over the running game: a 50% black panel, no artwork needed.
void drawModeSelect(App& app) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float scale = app.settings.ui.uiScale;
    const ImVec2 size(std::min(vp->WorkSize.x - 40.0f, 520.0f * scale), std::min(vp->WorkSize.y - 40.0f, 430.0f * scale));
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + (vp->WorkSize.x - size.x) / 2, vp->WorkPos.y + (vp->WorkSize.y - size.y) / 2));
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowBgAlpha(0.5f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 255));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 255, 255, 60));
    ImGui::Begin("##modeselect", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

    auto centered = [&](const char* text, ImU32 color) {
        const float w = ImGui::CalcTextSize(text).x;
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - w) / 2);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
    };
    ImGui::Dummy(ImVec2(0, 8 * scale));
    ImGui::SetWindowFontScale(1.6f);
    centered("RIVER RAID", IM_COL32(255, 214, 70, 255));
    ImGui::SetWindowFontScale(1.0f);
    centered(tr("mode.title"), IM_COL32(200, 200, 200, 255));
    ImGui::Dummy(ImVec2(0, 10 * scale));

    const float itemW = size.x - 80 * scale;
    for (int i = 0; i < App::kNumModes + 2; ++i) {
        const char* label = i < App::kNumModes ? tr(App::kModeKeys[i])
                          : (i == App::kNumModes ? tr("mode.settings") : tr("menu.quit_launcher"));
        if (i == App::kNumModes) ImGui::Dummy(ImVec2(0, 6 * scale));
        const bool sel = app.modeCursor == i;
        ImGui::SetCursorPosX((size.x - itemW) / 2);
        ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(255, 214, 70, 70));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(255, 214, 70, 50));
        ImGui::PushStyleColor(ImGuiCol_Text, sel ? IM_COL32(255, 230, 120, 255) : IM_COL32(235, 235, 235, 255));
        const std::string text = std::string(sel ? "> " : "   ") + label;
        if (ImGui::Selectable(text.c_str(), sel, 0, ImVec2(itemW, 30 * scale))) {
            app.modeCursor = i;
            app.confirmModeSelect();
        }
        if (ImGui::IsItemHovered() && ImGui::GetIO().MouseDelta.x * ImGui::GetIO().MouseDelta.x +
                                              ImGui::GetIO().MouseDelta.y * ImGui::GetIO().MouseDelta.y > 0)
            app.modeCursor = i;
        ImGui::PopStyleColor(3);
    }
    ImGui::Dummy(ImVec2(0, 8 * scale));
    // Short description of the highlighted mode and the controls.
    if (app.modeCursor < App::kNumModes) {
        ImGui::PushTextWrapPos(size.x - 20 * scale);
        ImGui::SetCursorPosX(20 * scale);
        ImGui::TextDisabled("%s", tr(App::kModeHintKeys[app.modeCursor]));
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
}

void drawCoopHud(App& app) {
    const Coop& c = app.game.coop();
    if (!c.active()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    // The port's status bar (coop.cpp) shows score, fuel and lives. With the
    // classic bar, each player's info goes in boxes in the bottom corners.
    const bool rivals = c.rules() == CoopRules::OwnIt;
    const ImU32 colP1 = IM_COL32(247, 230, 66, 255), colP2 = IM_COL32(57, 255, 20, 255);
    if (c.classicBar()) {
        char p1[96], p2[96];
        char* out[2] = {p1, p2};
        for (int p = 0; p < 2; ++p) {
            char lives[32];
            if (c.state.out[p]) std::snprintf(lives, sizeof(lives), "%s", tr("coop.out"));
            else std::snprintf(lives, sizeof(lives), "x%d", c.state.lives[p]);
            if (rivals)
                std::snprintf(out[p], 96, "P%d  %06u   %s   %s %u", p + 1, c.state.score[p], lives,
                              tr("coop.dist"), c.state.dist[p] / 16);
            else
                std::snprintf(out[p], 96, "P%d   %s", p + 1, lives);
        }
        const float y = vp->Pos.y + vp->Size.y - ImGui::GetFontSize() - 14;
        auto box = [&](const char* s, float x, ImU32 col) {
            const ImVec2 ts = ImGui::CalcTextSize(s);
            dl->AddRectFilled(ImVec2(x - 8, y - 5), ImVec2(x + ts.x + 8, y + ts.y + 5), IM_COL32(0, 0, 0, 150), 5);
            dl->AddText(ImVec2(x, y), col, s);
        };
        box(p1, vp->Pos.x + 16, colP1);
        box(p2, vp->Pos.x + vp->Size.x - ImGui::CalcTextSize(p2).x - 16, colP2);
    }

    // Rivals result at game over: who flew further.
    if (rivals && c.state.gameOver && c.state.winner >= 0) {
        char msg[128];
        if (c.state.winner == 2) std::snprintf(msg, sizeof(msg), "%s", tr("coop.draw"));
        else std::snprintf(msg, sizeof(msg), tr("coop.winner"), c.state.winner + 1);
        const float big = ImGui::GetFontSize() * 1.6f;
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        const ImVec2 sz(ts.x * 1.6f, ts.y * 1.6f);
        const ImVec2 p(vp->Pos.x + (vp->Size.x - sz.x) / 2, vp->Pos.y + vp->Size.y * 0.42f);
        dl->AddRectFilled(ImVec2(p.x - 16, p.y - 10), ImVec2(p.x + sz.x + 16, p.y + sz.y + 10), IM_COL32(0, 0, 0, 190), 8);
        const ImU32 col = c.state.winner == 0 ? colP1 : c.state.winner == 1 ? colP2 : IM_COL32(255, 255, 255, 255);
        dl->AddText(ImGui::GetFont(), big, p, col, msg);
    }
}

void drawOverlay(App& app) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (app.screen == App::Screen::Playing && app.game.active() && !app.modeSelectOpen) drawCoopHud(app);
    if (app.settings.video.showFps) {
        char buf[96];
        if (app.screen == App::Screen::Playing && app.game.active())
            std::snprintf(buf, sizeof(buf), "%.0f FPS  %.2f ms  |  game %.2f Hz", app.fps, app.frameMs, app.game.frameRate());
        else
            std::snprintf(buf, sizeof(buf), "%.0f FPS  %.2f ms", app.fps, app.frameMs);
        const ImVec2 p(vp->Pos.x + 10, vp->Pos.y + 8);
        const ImVec2 ts = ImGui::CalcTextSize(buf);
        dl->AddRectFilled(ImVec2(p.x - 6, p.y - 3), ImVec2(p.x + ts.x + 6, p.y + ts.y + 3), IM_COL32(0, 0, 0, 160), 4);
        dl->AddText(p, IM_COL32(120, 255, 120, 255), buf);
    }
    const double now = double(SDL_GetTicksNS()) / 1e9;
    const char* banner = nullptr;
    if (app.screen == App::Screen::Playing && !app.menuOpen) {
        if (app.paused) banner = tr("osd.paused");
        else if (app.input.down(0, Action::FastForward)) banner = tr("osd.fast_forward");
    }
    if (banner) {
        const ImVec2 ts = ImGui::CalcTextSize(banner);
        const ImVec2 p(vp->Pos.x + (vp->Size.x - ts.x) / 2, vp->Pos.y + 20);
        dl->AddRectFilled(ImVec2(p.x - 12, p.y - 6), ImVec2(p.x + ts.x + 12, p.y + ts.y + 6), IM_COL32(0, 0, 0, 170), 6);
        dl->AddText(p, IM_COL32(255, 220, 90, 255), banner);
    }
    if (!app.osdText.empty() && now < app.osdUntil) {
        const ImVec2 ts = ImGui::CalcTextSize(app.osdText.c_str());
        const ImVec2 p(vp->Pos.x + vp->Size.x - ts.x - 18, vp->Pos.y + vp->Size.y - ts.y - 16);
        dl->AddRectFilled(ImVec2(p.x - 10, p.y - 6), ImVec2(p.x + ts.x + 10, p.y + ts.y + 6), IM_COL32(0, 0, 0, 180), 6);
        dl->AddText(p, IM_COL32(255, 255, 255, 255), app.osdText.c_str());
    }
}

} // namespace rr::ui
