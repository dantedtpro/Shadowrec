# GD ShadowRec (Beta v1)

GD ShadowRec is a native hardware-accelerated screen recorder and RAM Replay Buffer for Geometry Dash (Windows / Geode SDK v6.1.0 / GD 2.2091). Built for minimal RAM, CPU, and FPS overhead, without altering gameplay and with smart automation for your runs.

## FFmpeg Setup (1-Click Automatic or Manual)
When opening ShadowRec Studio for the first time, if `ffmpeg.exe` is not found, the mod can download and extract it automatically in 1 click inside its own folder without leaving Geometry Dash.

### Manual Setup (Optional)
GD ShadowRec uses `ffmpeg.exe` to encode videos using GPU hardware acceleration (NVIDIA, AMD, or Intel) or CPU.

1. Recommended direct download (Windows 64-bit - gyan.dev Essentials): `https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip`
2. Official download pages: `https://www.gyan.dev/ffmpeg/builds/` | `https://ffmpeg.org/download.html`

### 30-Second Manual Setup
1. Extract the downloaded `.zip` archive.
2. Open the `bin` folder and copy `ffmpeg.exe` to a permanent path (for example `C:\ffmpeg\ffmpeg.exe`).
3. Open Geometry Dash -> ShadowRec Studio -> Settings -> Hotkeys & Paths -> Path to ffmpeg.exe and select `ffmpeg.exe` (or leave it as `ffmpeg.exe` if already in your Windows `PATH`).

## Key Features

### High Performance
- **GPU NV12 Pipeline without swscale (BT.709):** Converts RGB to NV12, flips (`vflip`), and scales directly on the GPU, feeding native `nv12` frames straight to NVENC/AMF/QSV without CPU color conversion.
- **Persistent-Mapped PBOs + Non-Blocking Fences (`GL_ARB_buffer_storage`):** Asynchronous capture from 30 to 240 FPS with zero `memcpy` on GD's main thread and no FPS hit (with automatic fallback for older GPUs).
- **Automatic GPU Detection (`Auto (GPU)`):** Detects and probes your hardware at runtime for NVENC (NVIDIA), AMF (AMD), or QSV (Intel), with automatic CPU fallback (`libx264`) when drivers do not support hardware encoding.
- **Constant Quality (CQP / CRF) by Default:** Reduces video file sizes and Replay Buffer RAM usage by 40% to 65% (~35-55 MB for 45s at 1080p60).
- **Process Priority & Minimize Pause:** Runs FFmpeg at `BELOW_NORMAL` priority so GD keeps CPU priority, and pauses video + audio capture together when minimized.

### Built for Geometry Dash
- **Zero-Copy RAM Replay Buffer:** Uses a pool of reusable chunks (`shared_ptr`) to keep the last X seconds (10s to 300s) compressed in RAM with zero fragmentation, zero save spikes, and zero disk writes until you save a clip.
- **Smart Auto-Save:** Automatically saves 100% completions, New Best attempts, StartPos runs (tagged like `42-100%`), or level exits using readable timestamps (e.g., `Level_100%_2026-12-11_02-30-00.mp4`).
- **Per-Level Whitelist:** Toggle `REC: ON` / `REC: OFF` directly from each level's info screen.
- **Live Audio Mixer (2 Tracks or 1 Track):** Captures GD audio (FMOD) + Microphone (`miniaudio` 48 kHz) with up to 500% gain, smooth noise gate (250 ms hold + fade), no-mic safety fallback, quick mute toggle, and live device switching.
- **Bilingual Studio (English / Spanish) with In-Game Guide:** Scrollable in-game guide, quick controls for Resolution, FPS, buffer seconds, Encoder, Quality, 2/1 Tracks, Practice mode, REC badge, Open Clips button, custom hotkeys, and a Recommended preset button in 1 click.

## Requirements
- Geometry Dash 2.2091 (Windows) with Geode v6.1.0 and `geode.node-ids` (`>=v1.13.0`).
- FFmpeg (`ffmpeg.exe`): Installed automatically via 1-click download or manually from gyan.dev Essentials / ffmpeg.org.
