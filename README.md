# GD ShadowRec (v1.2.0)

GD ShadowRec is a native hardware-accelerated screen recorder and contiguous-RAM Replay Buffer for Geometry Dash (Windows / Geode SDK v6.1.0 / GD 2.2091). Engineered for minimal FPS, CPU, and RAM impact with zero gameplay interference and smart automation tailored for Geometry Dash runs.

## FFmpeg Setup (1-Click Automatic or Manual)
When opening ShadowRec Studio for the first time, if `ffmpeg.exe` is not detected, the mod can download and extract it automatically in 1 click without leaving Geometry Dash (or you can install it via `winget install Gyan.FFmpeg`).

### Manual Setup (Optional)
1. Download FFmpeg (Windows 64-bit - gyan.dev Essentials): `https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip`
2. Extract `bin/ffmpeg.exe` to a permanent folder (e.g. `C:\ffmpeg\ffmpeg.exe`).
3. In Geometry Dash, open **ShadowRec Studio -> Settings -> 4. Advanced & Paths -> Path to ffmpeg.exe** and select `ffmpeg.exe` (or leave as `ffmpeg.exe` if in Windows `PATH`).

## Key Features

### Performance & Low-RAM Architecture
- **Persistent-Mapped BGRA PBOs + Non-Blocking GPU Fences:** Automatically enables `GL_ARB_buffer_storage` persistent coherent PBOs on OpenGL 4.4+ GPUs (zero `memcpy` on GD's render thread) with safe fallback to 0-ns fence-polled PBOs.
- **Keyframe-Aligned Contiguous Ring Buffer + Emergency Recovery:** Stores compressed MPEG-TS replay data in a single flat ring buffer with zero heap fragmentation, aligns saved clips to clean keyframes (no frozen first second), and includes an automatic `.ts` fallback so clips are never lost.
- **Automatic Hardware Encoding (`Auto (GPU)`):** Detects and probes NVENC (NVIDIA), AMF (AMD), and QSV (Intel) at runtime, with HEVC/H.265 support for ~38% smaller RAM buffers and automatic `libx264` fallback.
- **Anti-Desync A/V Synchronization:** Synchronizes game audio (FMOD) and 10 ms microphone capture (`miniaudio`) to the first video frame, with a background-thread frame duplicator that keeps audio and video locked even if GD drops FPS.
- **Process Priority & Minimize Pause:** Runs FFmpeg at `BELOW_NORMAL` priority so Geometry Dash always keeps CPU priority, and pauses capture cleanly when minimized.

### Built for Geometry Dash
- **Smart Auto-Tagging:** Automatically names clips with StartPos ranges, New Bests, and attempt counts (e.g., `Bloodbath_PB_42-88%_Att142_2026-12-11_16-30-00.mp4`).
- **Automatic Session Chapters:** Embeds native MP4/MKV chapter markers on New Bests, significant deaths, and 100% completions during long direct recordings (zero re-encoding).
- **Live RAM Estimator:** Displays estimated RAM usage directly on the Replay Buffer duration control based on your bitrate, codec, rate control, and audio tracks.
- **Per-Level Whitelist:** Toggle `REC: ON` / `REC: OFF` directly from any level's info page.
- **Live 2-Track Audio Mixer:** Separate Game + Microphone tracks (or 1 mixed track), up to 500% gain, smooth noise gate with soft-limiter, quick mute toggles, and live mic switching.
- **1-Click Raw / Demonlist Mode (`RAW LIST`):** Instantly switches to Direct Recording + crash-safe `.mkv` + `1 Track (Mixed)` (so clicks are always audible on YouTube/Drive) + Save on Exit.
- **Live Frame Integrity Monitor:** Tracks dropped/padded frames in real time (`0 DROPS`) and reports exact integrity when your recording finishes saving.
- **Clean Screen:** no on-screen overlay, nothing distracts you during attempts.

## Requirements
- Geometry Dash 2.2091 (Windows) with Geode v6.1.0 and `geode.node-ids` (`>=v1.13.0`).
- FFmpeg (`ffmpeg.exe`): Installed via 1-click download, `winget install Gyan.FFmpeg`, or manually.

- **Session Report:** every saved recording gets a `.report.txt` (encoder, fps, video drops/pads, audio drops, clean-exit flag).

## Known limitations
- Resizing the GD window mid-recording splits the file into "Part" files (~0.5 s gap).
- If GD crashes, FFmpeg is killed with it (Job Object); MKV/fragmented MP4 stay playable and are recovered as `Recovered_*` on next launch.
- Audio/video sync is sample-count based; very long sessions on USB mics may drift (use Mic Sync Offset).
- Level names with non-ASCII characters are saved with `_` in the file name.
- Always validate a new setup with a test run (and keep OBS as backup) before an official record.

## Extra audio tracks (per application)
In the ShadowRec menu press `+ TRACKS`: pick each app with `APP` (cycles through open windows), switch the track on/off and set its volume (live). Apps hidden in the tray are not listed: type the `.exe` in Settings > Extra Track 1/2/3, where you can also set the track name. Each app is recorded as its own track. Requires Windows 10 version 2004 or newer. App and on/off changes take effect when a new recording starts. If the app is closed the track stays silent.
