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

        // General / Status (ASCII-safe for bigFont.fnt)
        if (key == "title") return es ? "GD ShadowRec - Estudio" : "GD ShadowRec - Studio";
        if (key == "status_idle") return es ? "ESTADO: LISTO PARA GRABAR" : "STATUS: READY TO RECORD";
        if (key == "status_rec") return es ? "GRABANDO VIDEO Y AUDIO..." : "RECORDING VIDEO & AUDIO...";
        if (key == "lang_btn") return es ? "ESP" : "ENG";

        // Audio Mixer
        if (key == "audio_mixer") return es ? "MEZCLADOR DE AUDIO" : "AUDIO MIXER";
        if (key == "win_default") return es ? "Predeterminado Windows" : "Windows Default";
        if (key == "track1_lbl") return es ? "Pista 1: Juego" : "Track 1: Game";
        if (key == "track2_lbl") return es ? "Pista 2: Mic" : "Track 2: Mic";
        if (key == "mic_toggle_on") return es ? "MIC: ON" : "MIC: ON";
        if (key == "mic_toggle_off") return es ? "MIC: MUDO" : "MIC: MUTED";
        if (key == "gate_lbl") return es ? "Filtro:" : "Gate:";

        // Capture Profile & Level Rules
        if (key == "capture_profile") return es ? "PERFIL DE CAPTURA" : "CAPTURE PROFILE";
        if (key == "scope_lbl") return es ? "Alcance:" : "Scope:";
        if (key == "mode_lbl") return es ? "Modo:" : "Mode:";
        if (key == "mode_replay") return es ? "Replay (RAM)" : "Replay (RAM)";
        if (key == "mode_direct") return es ? "Directo" : "Direct";
        if (key == "auto_enter_on") return es ? "Auto-Grabar al Entrar: SI" : "Auto-Rec on Enter: ON";
        if (key == "auto_enter_off") return es ? "Auto-Grabar al Entrar: NO" : "Auto-Rec on Enter: OFF";
        if (key == "save_exit_on") return es ? "Guardar al Salir: SI" : "Save on Exit: ON";
        if (key == "save_exit_off") return es ? "Guardar al Salir: NO" : "Save on Exit: OFF";
        if (key == "auto_launch_on") return es ? "Replay al Abrir GD: SI" : "Replay on GD Launch: ON";
        if (key == "auto_launch_off") return es ? "Replay al Abrir GD: NO" : "Replay on GD Launch: OFF";
        if (key == "warn_launch_title") return es ? "Advertencia: Auto-Replay" : "Warning: Auto-Replay";
        if (key == "warn_launch_body") return es
            ? "Al activar esto, el Replay Buffer empezara a grabar en segundo plano apenas abras Geometry Dash.\n\nConsumira un poco de CPU/GPU y ~55-60 MB de RAM (a 45s / 16 Mbps CQP) de forma constante mientras juegas. Quieres activarlo?"
            : "Enabling this starts the Replay Buffer in the background as soon as Geometry Dash opens.\n\nIt will continuously use a small amount of CPU/GPU and ~55-60 MB of RAM (at 45s / 16 Mbps CQP) while playing. Enable it?";
        if (key == "activate") return es ? "Activar" : "Enable";
        if (key == "wl_count") return es ? "Whitelist:" : "Whitelist:";
        if (key == "wl_levels_unit") return es ? "niveles" : "levels";
        if (key == "clear_wl") return es ? "Limpiar" : "Clear";

        // Hotkeys & Video Quick Bar
        if (key == "hotkeys_title") return es ? "ATAJOS Y FPS" : "HOTKEYS & FPS";
        if (key == "hk_save_lbl") return es ? "Guardar Clip:" : "Save Clip:";
        if (key == "hk_rec_lbl") return es ? "Grabar/Parar:" : "Start/Stop:";
        if (key == "press_combo") return es ? "[ Toca tecla ]" : "[ Press key ]";
        if (key == "combo_saved") return es ? "Atajo guardado: " : "Keybind saved: ";

        // Bottom Actions
        if (key == "start_rec") return es ? "Grabar" : "Start REC";
        if (key == "stop_rec") return es ? "Detener" : "Stop REC";
        if (key == "save_clip") return es ? "Guardar Clip" : "Save Clip";
        if (key == "folder") return es ? "Abrir Clips" : "Open Clips";
        if (key == "settings") return es ? "Ajustes" : "Settings";

        // Notifications & Popups
        if (key == "mode_next_session") return es ? "Se aplicara en la proxima grabacion" : "Applies on the next recording";
        if (key == "no_active_rec") return es ? "No hay ninguna grabacion activa" : "No active recording to save";
        if (key == "clip_saved") return es ? "Clip guardado: " : "Clip saved: ";
        if (key == "rec_started") return es ? "Grabacion iniciada" : "Recording started";
        if (key == "rec_stopped") return es ? "Grabacion detenida" : "Recording stopped";
        if (key == "reset_btn") return es ? "Recom." : "Reset";
        if (key == "reset_title") return es ? "Valores Recomendados" : "Recommended Defaults";
        if (key == "reset_body") return es
            ? "Restaurar todas las opciones de ShadowRec a sus valores recomendados?"
            : "Restore all ShadowRec settings to their recommended values?";
        if (key == "reset_done") return es ? "Opciones restauradas a lo recomendado" : "Restored to recommended defaults";
        if (key == "confirm") return es ? "Restaurar" : "Restore";
        if (key == "tracks_2") return es ? "2 Pistas" : "2 Tracks";
        if (key == "tracks_1") return es ? "1 Pista" : "1 Track";
        if (key == "prac_on") return es ? "Pract: ON" : "Prac: ON";
        if (key == "prac_off") return es ? "Pract: OFF" : "Prac: OFF";
        if (key == "badge_on") return es ? "Icono: ON" : "Badge: ON";
        if (key == "badge_off") return es ? "Icono: OFF" : "Badge: OFF";
        if (key == "mute_on") return "ON";
        if (key == "mute_off") return "MUTE";
        if (key == "replay_saved") return es ? "Replay guardado: " : "Replay saved: ";
        if (key == "ffmpeg_missing") return es
            ? "Error: No se encontro ffmpeg.exe. Configuralo en Ajustes."
            : "Error: ffmpeg.exe not found. Set its path in Settings.";
        if (key == "wl_added") return es ? "Nivel agregado a Whitelist" : "Level added to Whitelist";
        if (key == "wl_removed") return es ? "Nivel quitado de Whitelist" : "Level removed from Whitelist";
        if (key == "wl_cleared") return es ? "Whitelist vaciada" : "Whitelist cleared";
        if (key == "wl_clear_title") return es ? "Vaciar Whitelist" : "Clear Whitelist";
        if (key == "wl_clear_body") return es
            ? "Quitar todos los niveles de la Whitelist?"
            : "Remove all levels from the Whitelist?";
        if (key == "cancel") return es ? "Cancelar" : "Cancel";
        if (key == "clear_all") return es ? "Vaciar" : "Clear All";

        // Simple, clear Help Popups with Recommended values
        if (key == "help_mixer_title") return es ? "Mezclador de Audio" : "Audio Mixer";
        if (key == "help_mixer_body") return es
            ? "Controla el volumen del Juego (Pista 1) y de tu Microfono (Pista 2) hasta 500%.\n\n"
              "- Flechas (< >): Cambia de microfono.\n"
              "- Filtro (Gate): Silencia ruidos de fondo cuando no hablas.\n"
              "- + PISTAS: graba otras apps (EXE elige el programa, I/O activa). Aplica en la proxima grabacion.\n\n"
              "Recomendado: Juego 85-100%, Mic 100-150%, Filtro 0.01 o 0.02."
            : "Controls Game (Track 1) and Microphone (Track 2) volume up to 500%.\n\n"
              "- Arrows (< >): Switch microphone.\n"
              "- Gate: Mutes quiet background noise when you aren't speaking.\n"
              "- + TRACKS: record other apps (EXE picks the program, I/O toggles). Applies to the next recording.\n\n"
              "Recommended: Game 85-100%, Mic 100-150%, Gate 0.01 or 0.02.";

        if (key == "help_scope_title") return es ? "Alcance de Grabacion" : "Recording Scope";
        if (key == "help_scope_body") return es
            ? "Elige cuando graba el mod automaticamente:\n\n"
              "- Cualquier Nivel: Graba en todos los niveles.\n"
              "- Solo Whitelist: Solo graba en niveles donde activaste 'REC: ON'.\n"
              "- Siempre en GD: Graba desde que abres el juego.\n\n"
              "Recomendado: Cualquier Nivel."
            : "Choose when the mod records automatically:\n\n"
              "- Any Level: Records in every level you play.\n"
              "- Whitelist Only: Only records levels marked 'REC: ON'.\n"
              "- Always in GD: Records as soon as GD opens.\n\n"
              "Recommended: Any Level.";

        if (key == "help_mode_title") return es ? "Modo de Captura" : "Capture Mode";
        if (key == "help_mode_body") return es
            ? "- Directo: Graba un video normal desde que empiezas hasta que paras.\n"
              "- Replay (RAM): Guarda solo los ultimos segundos en memoria y crea el video cuando tocas 'Guardar Clip'.\n\n"
              "Recomendado: Replay (RAM) para clips cortos, Directo para grabar niveles completos."
            : "- Direct: Records a normal video from start to stop.\n"
              "- Replay (RAM): Keeps only the last few seconds in memory and saves when you press 'Save Clip'.\n\n"
              "Recommended: Replay (RAM) for quick clips, Direct for full runs.";

        if (key == "help_lifecycle_title") return es ? "Reglas de Nivel" : "Level Rules";
        if (key == "help_lifecycle_body") return es
            ? "- Auto-Grabar al Entrar: Empieza a grabar solo apenas entras a un nivel.\n"
              "- Guardar al Salir: Si sales del nivel sin pasarlo, guarda el video igual en vez de borrarlo.\n\n"
              "Recomendado: Auto-Grabar SI, Guardar al Salir NO."
            : "- Auto-Rec on Enter: Starts recording automatically when you enter a level.\n"
              "- Save on Exit: Keeps the video when you leave a level instead of discarding it.\n\n"
              "Recommended: Auto-Rec ON, Save on Exit OFF.";

        if (key == "help_hotkeys_title") return es ? "Atajos y FPS" : "Hotkeys & FPS";
        if (key == "help_hotkeys_body") return es
            ? "Toca un boton amarillo y presiona cualquier tecla (incluso Ctrl, Shift, Alt o combos como Ctrl+F9). Usa ESC para cancelar.\n\n"
              "- FPS: Cuadros por segundo del video.\n\n"
              "Recomendado: F9 para Guardar Clip, F10 para Grabar/Parar, y 60 FPS."
            : "Click a yellow button and press any key (including Ctrl, Shift, Alt, or combos like Ctrl+F9). Press ESC to cancel.\n\n"
              "- FPS: Frames per second of the output video.\n\n"
              "Recommended: F9 for Save Clip, F10 for Start/Stop, and 60 FPS.";

        if (key == "dl_ffmpeg_title") return es ? "Instalar FFmpeg (1 Clic)" : "Install FFmpeg (1-Click)";
        if (key == "dl_ffmpeg_body") return es
            ? "GD ShadowRec necesita <cy>ffmpeg.exe</c> para grabar con tu GPU.\n\n"
              "Queres que el mod lo descargue e instale automaticamente en segundo plano? (~90 MB, tarda 15-30s y solo se hace una vez)."
            : "GD ShadowRec needs <cy>ffmpeg.exe</c> to record with your GPU.\n\n"
              "Do you want the mod to download and install it automatically in the background? (~90 MB, takes 15-30s, one-time setup).";
        if (key == "dl_ffmpeg_btn") return es ? "Descargar" : "Download";
        if (key == "dl_ffmpeg_started") return es ? "Descargando FFmpeg en segundo plano..." : "Downloading FFmpeg in background...";
        if (key == "dl_ffmpeg_done") return es ? "FFmpeg instalado! Ya podes grabar." : "FFmpeg installed! Ready to record.";
        if (key == "dl_ffmpeg_fail") return es ? "Error al descargar FFmpeg. Verifica tu internet." : "FFmpeg download failed. Check your internet.";
        if (key == "status_dl_ffmpeg") return es ? "DESCARGANDO FFMPEG... (15-30s)" : "DOWNLOADING FFMPEG... (15-30s)";
        if (key == "ffmpeg_status_lbl") return es ? "Estado de FFmpeg:" : "FFmpeg Status:";
        if (key == "ffmpeg_installed") return es ? "Instalado" : "Installed";
        if (key == "ffmpeg_not_installed") return es ? "No instalado" : "Not installed";

        if (key == "guide_btn") return es ? "Guia" : "Guide";
        if (key == "guide_title") return es ? "Guia Rapida - GD ShadowRec" : "Quick Guide - GD ShadowRec";
        if (key == "guide_body") return es
            ? "## 1. Instalacion de FFmpeg (Unica vez)\n"
              "El mod busca <cy>ffmpeg.exe</c> automaticamente en Windows, WinGet y C:/ffmpeg/bin. Si lo tenes en otra carpeta, seleccionalo en <cg>Ajustes -> 4. Advanced & Paths -> Path to ffmpeg.exe</c>.\n\n"
              "## 2. Por que conviene GD ShadowRec?\n"
              "- <cg>0% captura de escritorio:</c> captura directo desde OpenGL usando PBOs persistentes y lecturas asincronas con fences, sin captura de escritorio (conversion NV12 en GPU opcional y experimental).\n"
              "- <cg>RAM controlada (~55 MB a 45s):</c> el Replay Buffer guarda el video comprimido en un anillo contiguo en RAM con 0 desgaste de disco hasta guardar.\n"
              "- <cg>Automatizado para GD:</c> guarda solo tus <cy>100%</c>, <cy>New Best</c> y runs desde <cy>StartPos (ej. 42-100%)</c>.\n\n"
              "## 3. Como usarlo cada dia\n"
              "- <cy>Replay (RAM):</c> deja grabando en memoria y toca <cg>F9</c> (o pasa / hace PB en el nivel) para guardar los ultimos segundos al instante.\n"
              "- <cy>Directo:</c> graba un video continuo desde que entras al nivel hasta que terminas (<cg>F10</c> inicia/para manualmente).\n"
              "- <cy>Whitelist:</c> en la pantalla de cualquier nivel veras el boton <cg>REC: ON/OFF</c>.\n\n"
              "## 4. Audio de 2 Pistas y Atajos\n"
              "- Pista 1 graba <cb>solo Geometry Dash</c> (sin Discord ni musica de fondo) y Pista 2 tu <cg>Microfono</c> hasta 500% con Noise Gate suave.\n"
              "- Con <cy>+ PISTAS</c> podes sumar hasta 3 apps (Discord, navegador...), cada una en su pista.\n"
              "- Toca cualquier boton amarillo de atajo y presiona la tecla o combinacion que quieras (<cy>ESC</c> cancela).\n"
              "- Si alguna vez queres volver a la configuracion optima, usa el boton <cy>Recom.</c> arriba a la izquierda."
            : "## 1. One-Time FFmpeg Setup\n"
              "The mod auto-detects <cy>ffmpeg.exe</c> in Windows PATH, WinGet, and C:/ffmpeg/bin. If stored elsewhere, select it in <cg>Settings -> 4. Advanced & Paths -> Path to ffmpeg.exe</c>.\n\n"
              "## 2. Why Use GD ShadowRec?\n"
              "- <cg>Zero desktop capture overhead:</c> grabs frames directly from OpenGL via persistent PBOs and non-blocking fence readback, with no desktop capture (optional experimental GPU NV12 conversion).\n"
              "- <cg>Lean RAM footprint (~55 MB at 45s):</c> the Replay Buffer stores compressed video in a contiguous RAM ring with zero disk wear until you save.\n"
              "- <cg>Built for GD:</c> auto-saves <cy>100%</c>, <cy>New Best</c>, and <cy>StartPos runs (e.g. 42-100%)</c>.\n\n"
              "## 3. Everyday Usage\n"
              "- <cy>Replay (RAM):</c> buffers the last X seconds in memory; press <cg>F9</c> (or beat/PB a level) to save instantly.\n"
              "- <cy>Direct Mode:</c> records continuously until stopped (<cg>F10</c> starts/stops manually).\n"
              "- <cy>Whitelist:</c> use the <cg>REC: ON/OFF</c> button on any level page.\n\n"
              "## 4. 2-Track Audio & Custom Hotkeys\n"
              "- Track 1 isolates <cb>Geometry Dash audio</c> and Track 2 records your <cg>Microphone</c> up to 500% with a smooth Noise Gate.\n"
              "- Use <cy>+ TRACKS</c> to add up to 3 apps (Discord, browser...), each on its own track.\n"
              "- Click any gold hotkey pill and press any key or combo (<cy>ESC</c> cancels).\n"
              "- Click <cy>Defaults</c> (top-left) anytime to restore the optimal settings.";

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
