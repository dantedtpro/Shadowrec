#pragma once
#include <Geode/Geode.hpp>
#include <string>

enum class Lang {
    English,
    Spanish
};

class Localization {
public:
    static Lang current() {
        auto val = geode::Mod::get()->getSettingValue<std::string>("language");
        return (val == "Español") ? Lang::Spanish : Lang::English;
    }

    static bool isSpanish() {
        return current() == Lang::Spanish;
    }

    static std::string tr(std::string const& key) {
        bool es = isSpanish();

        // General / Status
        if (key == "title") return es ? "GD ShadowRec - Estudio OBS" : "GD ShadowRec - OBS Studio";
        if (key == "status_idle") return es ? "ESTADO: INACTIVO  •  LISTO PARA GRABAR" : "STATUS: IDLE  •  READY TO RECORD";
        if (key == "status_rec") return es ? "● EN VIVO: GRABANDO VIDEO Y 2 PISTAS" : "● LIVE: RECORDING VIDEO & 2 TRACKS";
        if (key == "lang_btn") return es ? "ESPAÑOL" : "ENGLISH";

        // Audio Mixer
        if (key == "audio_mixer") return es ? "MEZCLADOR DE AUDIO" : "AUDIO MIXER";
        if (key == "win_default") return es ? "Predeterminado Windows" : "Windows Default";
        if (key == "track1_lbl") return es ? "Pista 1 • Juego" : "Track 1 • Game";
        if (key == "track2_lbl") return es ? "Pista 2 • Mic" : "Track 2 • Mic";
        if (key == "mic_toggle_on") return es ? "MIC: ACTIVO" : "MIC: ACTIVE";
        if (key == "mic_toggle_off") return es ? "MIC: MUDO" : "MIC: MUTED";
        if (key == "gate_lbl") return es ? "Puerta:" : "Gate:";

        // Capture Profile & Level Rules
        if (key == "capture_profile") return es ? "PERFIL DE CAPTURA" : "CAPTURE PROFILE";
        if (key == "scope_lbl") return es ? "Alcance:" : "Scope:";
        if (key == "mode_lbl") return es ? "Modo:" : "Mode:";
        if (key == "mode_replay") return es ? "Replay (RAM)" : "Replay (RAM)";
        if (key == "mode_direct") return es ? "Directo" : "Direct";
        if (key == "auto_enter_on") return es ? "Auto-Grabar al Entrar: SI" : "Auto-Rec on Enter: ON";
        if (key == "auto_enter_off") return es ? "Auto-Grabar al Entrar: NO" : "Auto-Rec on Enter: OFF";
        if (key == "save_exit_on") return es ? "Guardar al Salir Nivel: SI" : "Save on Level Exit: ON";
        if (key == "save_exit_off") return es ? "Guardar al Salir Nivel: NO" : "Save on Level Exit: OFF";
        if (key == "wl_count") return es ? "Whitelist:" : "Whitelist:";
        if (key == "wl_levels_unit") return es ? "niveles" : "levels";
        if (key == "clear_wl") return es ? "Limpiar" : "Clear";

        // Hotkeys & Video Quick Bar
        if (key == "hotkeys_title") return es ? "ATAJOS Y RENDIMIENTO" : "HOTKEYS & PERFORMANCE";
        if (key == "hk_save_lbl") return es ? "Guardar Clip:" : "Save Clip:";
        if (key == "hk_rec_lbl") return es ? "Grabar/Parar:" : "Start/Stop:";
        if (key == "press_combo") return es ? "[ Presiona teclas ]" : "[ Press keys ]";
        if (key == "combo_saved") return es ? "Combinación guardada: " : "Keybind saved: ";

        // Bottom Actions
        if (key == "start_rec") return es ? "Grabar" : "Start REC";
        if (key == "stop_rec") return es ? "Detener" : "Stop REC";
        if (key == "save_clip") return es ? "Guardar Clip" : "Save Clip";
        if (key == "folder") return es ? "Carpeta" : "Folder";
        if (key == "settings") return es ? "Ajustes" : "Settings";

        // Notifications & Popups
        if (key == "mode_next_session") return es ? "El cambio aplicará en la próxima sesión" : "Change will apply on next session";
        if (key == "no_active_rec") return es ? "No hay ninguna grabación activa" : "No active recording";
        if (key == "wl_clear_title") return es ? "Limpiar Whitelist" : "Clear Whitelist";
        if (key == "wl_clear_body") return es ? "¿Seguro que querés quitar todos los niveles de la Whitelist?" : "Are you sure you want to remove all levels from the Whitelist?";
        if (key == "cancel") return es ? "Cancelar" : "Cancel";
        if (key == "clear_all") return es ? "Limpiar Todo" : "Clear All";
        if (key == "wl_cleared") return es ? "Whitelist limpiada" : "Whitelist cleared";
        if (key == "wl_added") return es ? "Agregado a la Whitelist" : "Added to Whitelist";
        if (key == "wl_removed") return es ? "Quitado de la Whitelist" : "Removed from Whitelist";
        if (key == "video_saved") return es ? "Video guardado: " : "Video saved: ";
        if (key == "replay_saved") return es ? "Replay guardado: " : "Replay saved: ";
        if (key == "rec_started") return es ? "Grabación iniciada" : "Recording started";
        if (key == "rec_stopped") return es ? "Grabación detenida" : "Recording stopped";

        // Help Popups
        if (key == "help_mixer_title") return es ? "Ayuda: Mezclador de Audio" : "Help: Audio Mixer";
        if (key == "help_mixer_body") return es
            ? "Controla la ganancia independiente de la Pista 1 (Juego) y la Pista 2 (Micrófono), de 0% a 200%.

"
              "• Arrastrá el slider o tocá el cuadro numérico para escribir un porcentaje exacto.
"
              "• Puerta de Ruido (Noise Gate): Silencia el micrófono cuando el audio está debajo del umbral.

"
              "Valores recomendados:
"
              "• Juego: 85% - 100%  |  Micrófono: 100% - 130%
"
              "• Puerta de Ruido: 0.01 - 0.03 (filtra clicks suaves)"
            : "Controls independent gain for Track 1 (Game) and Track 2 (Microphone) from 0% to 200%.

"
              "• Drag the slider or click the numeric box to type an exact percentage.
"
              "• Noise Gate: Mutes the mic automatically when input volume is below the threshold.

"
              "Recommended values:
"
              "• Game: 85% - 100%  |  Microphone: 100% - 130%
"
              "• Noise Gate: 0.01 - 0.03 (filters light clicks)";

        if (key == "help_scope_title") return es ? "Ayuda: Alcance de Grabación" : "Help: Recording Scope";
        if (key == "help_scope_body") return es
            ? "Define en qué momentos el mod captura video:

"
              "• Cualquier Nivel (Any Level): Graba al entrar a cualquier nivel.
"
              "• Solo Whitelist: Solo graba en niveles marcados con 'REC: ON' en su pantalla de info.
"
              "• Siempre en GD: Graba toda la sesión desde que abrís Geometry Dash.

"
              "Recomendado: 'Cualquier Nivel' o 'Solo Whitelist' para ahorrar disco y RAM."
            : "Defines when the mod captures video:

"
              "• Any Level: Records whenever you enter any level.
"
              "• Whitelist Only: Only records levels toggled to 'REC: ON' on their level info page.
"
              "• Always in GD: Records your entire Geometry Dash session continuously.

"
              "Recommended: 'Any Level' or 'Whitelist Only' to save disk space and RAM.";

        if (key == "help_mode_title") return es ? "Ayuda: Modo de Captura" : "Help: Capture Mode";
        if (key == "help_mode_body") return es
            ? "• Grabación Directa: Codifica a disco en tiempo real y guarda según tus reglas (100%, New Best, al salir o manual).
"
              "• Replay Buffer (RAM): Mantiene los últimos X segundos en RAM sin escribir en disco hasta que tocás Guardar Clip o completás el nivel.

"
              "Valores estándar / recomendados:
"
              "• Duración Replay: 45s - 90s
"
              "• Límite RAM: 1024 MB - 2048 MB (a 1080p 60fps)"
            : "• Direct Recording: Encodes directly to disk in real time and keeps clips based on your rules (100%, New Best, on exit, or manual).
"
              "• Replay Buffer (RAM): Keeps the last X seconds in RAM with zero disk writes until you hit Save Clip or beat the level.

"
              "Standard / recommended values:
"
              "• Replay Duration: 45s - 90s
"
              "• RAM Limit: 1024 MB - 2048 MB (at 1080p 60fps)";

        if (key == "help_lifecycle_title") return es ? "Ayuda: Inicio y Salida de Nivel" : "Help: Level Entry & Exit";
        if (key == "help_lifecycle_body") return es
            ? "• Auto-Grabar al Entrar: Inicia automáticamente la grabación al entrar a un nivel permitido (si no había una grabación activa).
"
              "• Guardar al Salir Nivel: Si salís del nivel manualmente (pausa -> salir), guarda el video grabado hasta ese momento en vez de descartarlo.

"
              "Recomendado: Activar 'Auto-Grabar al Entrar'; usar 'Guardar al Salir' para sesiones largas o showcases."
            : "• Auto-Rec on Enter: Automatically starts recording when entering an eligible level (if no recording is already active).
"
              "• Save on Level Exit: When exiting a level manually, saves the recorded footage up to that point instead of discarding it.

"
              "Recommended: Enable 'Auto-Rec on Enter'; enable 'Save on Level Exit' when recording full sessions or showcases.";

        if (key == "help_hotkeys_title") return es ? "Ayuda: Atajos y FPS" : "Help: Keybinds & FPS";
        if (key == "help_hotkeys_body") return es
            ? "• Combinación de Teclas: Tocá el botón de atajo y presioná una tecla o combinación (ej: Ctrl+Shift+R, Alt+F9, F9).
"
              "• FPS de Grabación: Fotogramas por segundo del video final (30 a 240 FPS).

"
              "Valores estándar / recomendados:
"
              "• 60 FPS: Estándar para YouTube, fluido y liviano.
"
              "• 120 / 240 FPS: Ideal para montajes, cámara lenta o Extreme Demons (requiere más bitrate y RAM)."
            : "• Key Combination: Click the keybind button and press any key or combo (e.g., Ctrl+Shift+R, Alt+F9, F9).
"
              "• Recording FPS: Output video frame rate (30 to 240 FPS).

"
              "Standard / recommended values:
"
              "• 60 FPS: Standard for YouTube, smooth and lightweight.
"
              "• 120 / 240 FPS: Best for edits, slow-motion, or Extreme Demons (requires higher bitrate and RAM).";

        return key;
    }

    static std::string translateScopeValue(std::string const& scope) {
        if (!isSpanish()) return scope;
        if (scope == "Any Level") return "Cualquier Nivel";
        if (scope == "Whitelist Only") return "Solo Whitelist";
        if (scope == "Always in GD") return "Siempre en GD";
        return scope;
    }
};
