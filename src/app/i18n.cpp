// SPDX-License-Identifier: MIT
#include "i18n.h"

#include <string_view>
#include <unordered_map>

namespace rr {

namespace {
struct Entry { const char* key; const char* en; const char* pt; };

// Keep keys grouped by screen. ImGui "##id" suffixes are added at call sites.
constexpr Entry kStrings[] = {
    // --- launcher / menus ---
    {"app.title", "River Raid PC Launcher", "River Raid PC Launcher"},
    {"menu.play", "Play", "Jogar"},
    {"menu.resume", "Resume", "Continuar"},
    {"menu.reset", "Reset Game", "Reiniciar Jogo"},
    {"menu.quit_launcher", "Back to Launcher", "Voltar ao Launcher"},
    {"menu.exit", "Exit", "Sair"},
    {"menu.settings", "Settings", "Configurações"},
    {"menu.paused", "Paused", "Pausado"},
    {"tab.game", "Game", "Jogo"},
    {"tab.video", "Video", "Vídeo"},
    {"tab.graphics", "Graphics", "Gráficos"},
    {"tab.audio", "Audio", "Áudio"},
    {"tab.controls", "Controls", "Controles"},
    {"tab.language", "Language", "Idioma"},
    {"tab.about", "About", "Sobre"},
    {"common.on", "On", "Ligado"},
    {"common.off", "Off", "Desligado"},
    {"common.apply", "Apply", "Aplicar"},
    {"common.defaults", "Restore Defaults", "Restaurar Padrões"},
    {"common.coming_soon", "(coming soon)", "(em breve)"},
    // --- ROM ---
    {"rom.status", "Game ROM", "ROM do Jogo"},
    {"rom.ok", "Found: %s", "Encontrada: %s"},
    {"rom.missing", "No ROM found. Copy your own River Raid (Atari 2600) dump into the game/ folder.",
     "Nenhuma ROM encontrada. Copie seu próprio dump do River Raid (Atari 2600) para a pasta game/."},
    {"rom.unknown", "The ROM in game/ is not a recognized River Raid dump (MD5 %s). Enhancements and co-op are disabled.",
     "A ROM em game/ não é um dump reconhecido do River Raid (MD5 %s). Melhorias e co-op ficam desativados."},
    {"rom.bad_size", "The file in game/ is not a valid 4K Atari 2600 ROM.", "O arquivo em game/ não é uma ROM 4K válida de Atari 2600."},
    {"rom.browse", "Select ROM...", "Selecionar ROM..."},
    {"rom.open_folder", "Open game/ folder", "Abrir pasta game/"},
    {"rom.rescan", "Rescan", "Procurar novamente"},
    // --- game tab ---
    {"game.mode", "Game Mode", "Modo de Jogo"},
    {"game.mode.original", "Original (1-2 players, alternating)", "Original (1-2 jogadores, alternado)"},
    {"game.mode.joint", "2 Player Joint (shared lives)", "2 Jogadores Juntos (vidas compartilhadas)"},
    {"game.mode.ownit", "2 Player Own It (separate fuel and lives)", "2 Jogadores Cada Um (combustível e vidas separados)"},
    {"game.mode.escort", "1 Player Escort", "1 Jogador Escolta"},
    {"game.show_mode_select", "Show the mode menu when the game starts",
     "Mostrar o menu de modos ao iniciar o jogo"},
    {"game.mode_hint",
     "The game mode is chosen in the in-game menu (F1 > Change Mode). F3 = 1 player, F4 = 2 players (alternating).",
     "O modo de jogo é escolhido no menu dentro do jogo (F1 > Trocar Modo). F3 = 1 jogador, F4 = 2 jogadores (alternado)."},
    {"menu.change_mode", "Change Mode", "Trocar Modo"},
    {"mode.title", "Choose a game mode", "Escolha o modo de jogo"},
    {"mode.settings", "Settings", "Configurações"},
    {"mode.one_player", "1 Player", "1 Jogador"},
    {"mode.two_alternating", "2 Players (alternating, original)", "2 Jogadores (alternado, original)"},
    {"mode.coop_team", "2 Players Co-op: Team", "2 Jogadores Co-op: Equipe"},
    {"mode.coop_rivals", "2 Players Co-op: Rivals", "2 Jogadores Co-op: Rivais"},
    {"mode.hint.one_player", "The original game. WASD or arrows, Space / mouse to fire.",
     "O jogo original. WASD ou setas, Espaço / mouse para atirar."},
    {"mode.hint.two_alternating", "The original 2-player game: players take turns.",
     "O modo de 2 jogadores original: os jogadores se revezam."},
    {"mode.hint.coop_team",
     "Both jets fly together as one team: score, fuel and speed are shared, only lives are separate. "
     "Every 10,000 points gives both players an extra life. P1: WASD + Space, P2: arrows + Right Ctrl.",
     "Os dois jatos voam juntos como uma equipe: pontos, combustível e velocidade são compartilhados, só as "
     "vidas são separadas. A cada 10.000 pontos os dois ganham uma vida. P1: WASD + Espaço, P2: setas + Ctrl direito."},
    {"mode.hint.coop_rivals",
     "One against the other: separate scores, and whoever gets further while staying alive wins. Each player "
     "earns an extra life every 10,000 of their own points.",
     "Um contra o outro: pontos separados, e vence quem chegar mais longe com vida. Cada jogador ganha uma "
     "vida a cada 10.000 dos seus próprios pontos."},
    {"coop.out", "OUT", "FORA"},
    {"coop.dist", "DIST", "DIST"},
    {"coop.winner", "Player %d wins: went further!", "Jogador %d venceu: chegou mais longe!"},
    {"coop.draw", "Draw!", "Empate!"},
    {"controls.same_pad", "Both players use the same gamepad.", "Os dois jogadores estão usando o mesmo controle."},
    {"controls.layout_hint", "Defaults: P1 = WASD + Space (or mouse), P2 = arrows + Right Ctrl.",
     "Padrão: P1 = WASD + Espaço (ou mouse), P2 = setas + Ctrl direito."},
    {"game.start_bridge5", "Start at bridge 5", "Começar na ponte 5"},
    {"game.difficulty_p1", "Player 1 difficulty", "Dificuldade Jogador 1"},
    {"game.difficulty_p2", "Player 2 difficulty", "Dificuldade Jogador 2"},
    {"game.diff_b", "B (Novice)", "B (Iniciante)"},
    {"game.diff_a", "A (Expert)", "A (Experiente)"},
    {"game.color_tv", "Color TV", "TV Colorida"},
    {"game.pause_focus", "Pause when window loses focus", "Pausar quando a janela perder o foco"},
    {"game.save_slot", "Save state slot", "Slot de save state"},
    {"game.players", "Players", "Jogadores"},
    {"game.start_directly", "Start the game directly when opening the program (skip launcher)",
     "Iniciar o jogo direto ao abrir o programa (pular o launcher)"},
    {"game.one_player", "1 Player", "1 Jogador"},
    {"game.two_players", "2 Players", "2 Jogadores"},
    // --- video ---
    {"video.window_mode", "Display Mode", "Modo de Exibição"},
    {"video.windowed", "Windowed", "Janela"},
    {"video.borderless", "Borderless Fullscreen", "Tela Cheia sem Bordas"},
    {"video.exclusive", "Exclusive Fullscreen", "Tela Cheia Exclusiva"},
    {"video.resolution", "Resolution", "Resolução"},
    {"video.desktop", "Desktop", "Área de trabalho"},
    {"video.refresh", "Refresh Rate", "Taxa de Atualização"},
    {"video.vsync", "VSync", "VSync"},
    {"video.vsync_adaptive", "Adaptive", "Adaptativo"},
    {"video.fps_limit", "FPS Limit", "Limite de FPS"},
    {"video.fps_custom", "Custom FPS", "FPS personalizado"},
    {"video.fps_custom_hint", "Type any value from 1 to 1000. 0 = unlimited.",
     "Digite qualquer valor de 1 a 1000. 0 = sem limite."},
    {"video.show_fps", "Show FPS", "Mostrar FPS"},
    {"video.render_mode", "Renderer", "Renderizador"},
    {"video.render_original", "Original (accurate TIA)", "Original (TIA fiel)"},
    {"video.render_enhanced", "Enhanced HD", "HD Aprimorado"},
    {"video.filter", "Scaling Filter", "Filtro de Escala"},
    {"video.filter_nearest", "Nearest (sharp pixels)", "Vizinho mais próximo (pixels nítidos)"},
    {"video.filter_sharp", "Sharp Bilinear", "Bilinear Nítido"},
    {"video.filter_bilinear", "Bilinear (smooth)", "Bilinear (suave)"},
    {"video.integer_scale", "Integer Scaling", "Escala Inteira"},
    {"video.aspect", "Aspect Ratio", "Proporção"},
    {"video.aspect_43", "4:3 (TV)", "4:3 (TV)"},
    {"video.aspect_pixel", "Pixel Perfect", "Pixel Perfeito"},
    {"video.aspect_stretch", "Stretch", "Esticar"},
    {"video.aspect_wide", "Widescreen (fill screen)", "Widescreen (preencher a tela)"},
    {"video.section_latency", "Latency", "Latência"},
    {"video.section_presets", "Presets", "Predefinições"},
    {"video.preset_original", "Original (4:3)", "Original (4:3)"},
    {"video.preset_original_tip", "Like the real console: 4:3, sharp pixels, HMOVE bars, no effects.",
     "Como no console real: 4:3, pixels nítidos, barras HMOVE, sem efeitos."},
    {"video.preset_modern", "Modern (Widescreen)", "Moderno (Widescreen)"},
    {"video.preset_modern_tip", "Fills any screen, sharp-bilinear scaling and FXAA.",
     "Preenche qualquer tela, escala bilinear nítida e FXAA."},
    {"video.preset_crt", "Retro CRT", "CRT Retrô"},
    {"video.preset_crt_tip", "4:3 with scanlines, curvature and shadow mask.",
     "4:3 com scanlines, curvatura e máscara de sombra."},
    {"video.unlimited", "Unlimited", "Ilimitado"},
    {"video.palette_mode", "Palette", "Paleta"},
    {"video.palette_composite", "NTSC Composite (soft, TV)", "NTSC Composto (suave, TV)"},
    {"video.palette_rgb", "RGB Vivid (RGB-modded console)", "RGB Vivo (console com mod RGB)"},
    {"video.vibrance", "Vibrance", "Vibrance"},
    {"video.fps_limit_vsync", "With VSync on, the FPS follows the monitor's refresh rate.",
     "Com VSync ligado, o FPS acompanha a taxa de atualização do monitor."},
    {"video.run_ahead", "Run-ahead frames", "Frames de run-ahead"},
    {"video.run_ahead_tip", "Removes the game's built-in input delay. 1 is recommended.",
     "Remove o atraso de entrada embutido no jogo. 1 é o recomendado."},
    {"video.low_latency", "Low latency mode (no GPU frame queue)", "Modo de baixa latência (sem fila de quadros na GPU)"},
    {"video.widescreen", "Widescreen (extend river banks)", "Widescreen (estender margens)"},
    {"video.crt", "CRT Effect", "Efeito CRT"},
    {"video.crt_scanlines", "Scanlines", "Scanlines"},
    {"video.crt_full", "CRT (curvature + mask)", "CRT (curvatura + máscara)"},
    {"video.scanline_strength", "Scanline Strength", "Intensidade das Scanlines"},
    {"video.curvature", "Curvature", "Curvatura"},
    {"video.vignette", "Vignette", "Vinheta"},
    {"video.mask", "Shadow Mask", "Máscara de Sombra"},
    {"video.anti_alias", "Anti-Aliasing", "Anti-Aliasing"},
    {"video.msaa", "MSAA (Enhanced renderer)", "MSAA (renderizador HD)"},
    {"video.interpolation", "Frame Interpolation (smooth high refresh)", "Interpolação de Quadros (suave em alta taxa)"},
    {"video.brightness", "Brightness", "Brilho"},
    {"video.contrast", "Contrast", "Contraste"},
    {"video.saturation", "Saturation", "Saturação"},
    {"video.gamma", "Gamma", "Gama"},
    {"video.palette_hue", "Palette Hue", "Matiz da Paleta"},
    {"video.palette_sat", "Palette Saturation", "Saturação da Paleta"},
    {"video.hide_hmove", "Hide HMOVE bars", "Esconder barras HMOVE"},
    {"video.classic_bar", "Classic status bar", "Barra de status clássica"},
    {"video.classic_bar_tip",
     "Shows the original game's status bar instead of the new one (score, fuel, distance and each player's lives).",
     "Mostra a barra de status do jogo original no lugar da nova (placar, combustível, distância e vidas de cada jogador)."},
    {"video.hd_textures", "HD texture packs (texture/)", "Pacotes de textura HD (texture/)"},
    {"video.section_display", "Display", "Tela"},
    {"video.section_image", "Image", "Imagem"},
    {"video.section_color", "Color", "Cor"},
    // --- audio ---
    {"audio.volume", "Master Volume", "Volume Geral"},
    {"audio.mute", "Mute", "Mudo"},
    {"audio.mute_unfocused", "Mute when window loses focus", "Silenciar quando a janela perder o foco"},
    {"audio.low_pass", "Soften sound (low-pass filter)", "Suavizar som (filtro passa-baixa)"},
    {"audio.buffer", "Audio buffer (ms)", "Buffer de áudio (ms)"},
    // --- controls ---
    {"controls.player", "Player %d", "Jogador %d"},
    {"controls.system", "System", "Sistema"},
    {"controls.primary", "Primary", "Principal"},
    {"controls.alternate", "Alternate", "Alternativo"},
    {"controls.gamepad", "Gamepad", "Controle"},
    {"controls.press", "Press a key, mouse button or gamepad button... (Esc cancels)",
     "Pressione uma tecla, botão do mouse ou do controle... (Esc cancela)"},
    {"controls.clear_hint", "Right-click a binding to clear it.", "Clique com o botão direito para limpar um atalho."},
    {"controls.assigned_pad", "Assigned gamepad", "Controle atribuído"},
    {"controls.none", "None", "Nenhum"},
    {"controls.mouse_sens", "Mouse steering sensitivity", "Sensibilidade do mouse"},
    {"controls.deadzone", "Stick deadzone", "Zona morta do analógico"},
    {"action.up", "Accelerate (Up)", "Acelerar (Cima)"},
    {"action.down", "Slow Down (Down)", "Desacelerar (Baixo)"},
    {"action.left", "Left", "Esquerda"},
    {"action.right", "Right", "Direita"},
    {"action.fire", "Fire", "Atirar"},
    {"action.start", "Start / Game Reset", "Iniciar / Game Reset"},
    {"action.select", "Game Select", "Game Select"},
    {"action.pause", "Pause", "Pausar"},
    {"action.menu", "Menu", "Menu"},
    {"action.save_state", "Save State", "Salvar Estado"},
    {"action.load_state", "Load State", "Carregar Estado"},
    {"action.next_slot", "Next Slot", "Próximo Slot"},
    {"action.prev_slot", "Previous Slot", "Slot Anterior"},
    {"action.fullscreen", "Toggle Fullscreen", "Alternar Tela Cheia"},
    {"action.toggle_fps", "Toggle FPS Counter", "Alternar Contador de FPS"},
    {"action.screenshot", "Screenshot", "Captura de Tela"},
    {"action.fast_forward", "Fast Forward (hold)", "Avançar Rápido (segurar)"},
    {"action.one_player", "1 Player Game", "Jogo de 1 Jogador"},
    {"action.two_players", "2 Player Game", "Jogo de 2 Jogadores"},
    {"osd.one_player", "1 Player", "1 Jogador"},
    {"osd.two_players", "2 Players", "2 Jogadores"},
    // --- language ---
    {"lang.label", "Language", "Idioma"},
    {"lang.ui_scale", "Interface Scale", "Escala da Interface"},
    // --- OSD ---
    {"osd.saved", "State saved to slot %d", "Estado salvo no slot %d"},
    {"osd.loaded", "State loaded from slot %d", "Estado carregado do slot %d"},
    {"osd.no_state", "Slot %d is empty", "Slot %d está vazio"},
    {"osd.bad_state", "Save state in slot %d is incompatible", "Save state do slot %d é incompatível"},
    {"osd.slot", "Save slot %d", "Slot de save %d"},
    {"osd.screenshot", "Screenshot saved", "Captura de tela salva"},
    {"osd.paused", "PAUSED", "PAUSADO"},
    {"osd.fast_forward", "FAST FORWARD", "AVANÇO RÁPIDO"},
    // --- about ---
    {"about.text",
     "This launcher contains no game data. It runs your own River Raid cartridge dump on an accurate "
     "Atari 2600 core, adding modern display options, remappable controls, save states and co-op.",
     "Este launcher não contém dados do jogo. Ele roda o seu próprio dump do cartucho River Raid em um núcleo "
     "fiel de Atari 2600, adicionando opções modernas de vídeo, controles remapeáveis, save states e co-op."},
    {"about.folders", "Folders: game/ (ROM), mods/, texture/, save/, logs/", "Pastas: game/ (ROM), mods/, texture/, save/, logs/"},
    {"about.logs",
     "Reporting a bug? Attach the newest file from the logs/ folder (and the .dmp file if the game closed with an "
     "error). The last 10 sessions are kept.",
     "Vai reportar um bug? Anexe o arquivo mais recente da pasta logs/ (e o arquivo .dmp, se o jogo fechou com "
     "erro). As últimas 10 sessões ficam guardadas."},
};

std::string g_lang = "en";
const std::unordered_map<std::string_view, const Entry*>& table() {
    static const auto t = [] {
        std::unordered_map<std::string_view, const Entry*> m;
        for (const auto& e : kStrings) m.emplace(e.key, &e);
        return m;
    }();
    return t;
}
} // namespace

void setLanguage(const std::string& code) { g_lang = (code == "pt") ? "pt" : "en"; }
const std::string& language() { return g_lang; }

const char* tr(const char* key) {
    const auto& t = table();
    auto it = t.find(key);
    if (it == t.end()) return key;
    return (g_lang == "pt" && it->second->pt) ? it->second->pt : it->second->en;
}

} // namespace rr
