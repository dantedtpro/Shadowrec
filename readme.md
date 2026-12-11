# GD ShadowRec (`v1.0.0-beta.1`)

A lightweight, high-performance **Replay Buffer & Gameplay Recorder** built specifically for **Geometry Dash (Geode v2.2091)**.

Designed to outperform general-purpose screen recorders like OBS for everyday Geometry Dash gameplay by capturing directly from OpenGL with minimal RAM/CPU overhead, zero desktop clutter, and native GD-aware auto-saving.

---

## Key Features

### Performance & Low-Level Pipeline
* **GPU NV12 Shader Conversion (BT.709):** Converts and scales frames directly on the GPU before transferring to RAM, cutting memory bandwidth by 50% compared to RGB24 and eliminating CPU `swscale` overhead on hardware encoders.
* **Persistent Mapped PBOs & Non-Blocking Fences:** Uses OpenGL persistent buffer storage (`glBufferStorage`) and `0 ns` non-blocking sync fences so frame capture never stalls the main Geometry Dash render loop or adds input delay.
* **Zero-Copy Replay Buffer:** Stores compressed MPEG-TS video in a recyclable 24 KB block pool (`std::shared_ptr`). Saving a replay (`F9`) creates **0 MB of RAM spikes** and locks the buffer for less than 20 microseconds.
* **Hardware Encoding & Auto-Fallback:** Automatically detects and tests **NVIDIA NVENC**, **AMD AMF**, and **Intel QSV** using Constant Quality (`CQP`/`CRF`), with instant fallback to **x264 (CPU)** if no hardware encoder is available.
* **Background Priority:** Runs FFmpeg at `BELOW_NORMAL` process priority so Windows always prioritizes Geometry Dash FPS and inputs.

### Geometry Dash Automation
* **Smart Auto-Save:** Automatically saves your Replay Buffer or recording on **100% completions**, **New Best** runs, and **StartPos runs** (e.g., `LevelName_42-100%_2026-12-11_03-15-00.mp4`).
* **Level Whitelist & Practice Mode Control:** Choose whether to record all levels or only whitelisted ones, and toggle recording in Practice Mode on or off.
* **Auto-Pause on Minimize & Resize Recovery:** Automatically pauses both video and audio when GD is minimized to keep A/V synced, and seamlessly restarts capture if you switch between windowed and fullscreen modes.
* **Disk Usage Limit:** Optional `Max Clips Folder Size (GB)` setting that automatically cleans up older clips in the background while always protecting your newest recording.

### Studio Audio Mixer
* **2-Track or 1-Track Recording:** Record Geometry Dash audio (Track 1) and Microphone (Track 2) separately for editing, or mix them into 1 track for instant Discord uploads—without capturing Discord calls or browser audio.
* **Up to 500% Gain + Soft Limiter:** Boost quiet microphones or game audio up to 500% with a built-in `tanh` soft-limiter to prevent clipping during loud reactions.
* **Smooth Noise Gate:** Uses a 250 ms hold with smooth attack/release envelopes to eliminate background noise without cutting off words.

### Studio UI & Built-In Guide
* **Bilingual Studio Panel (EN / ES):** Quick-access controls for Resolution, FPS, Encoder, Quality, Audio Tracks, Mute toggles, Hotkeys, and an **Open Clips** button.
* **Interactive In-Game Guide:** Click the green **Guide** button inside the Studio for a built-in tutorial covering setup, hotkeys, and best practices.

---

## Installation & FFmpeg Setup

1. Download the `.geode` file from the **Releases** page (or build it via GitHub Actions).
2. Install it using the **Geode** mod loader.
3. **FFmpeg (1-Click Auto-Install):**
   * GD ShadowRec automatically searches your PC (`PATH`, WinGet, Scoop, `C:\ffmpeg\bin`, etc.) for `ffmpeg.exe`.
   * If FFmpeg is not found, opening the ShadowRec Studio or starting a recording will show a **1-Click Install** prompt. Click **Download** and the mod will automatically download and extract `ffmpeg.exe` into its internal save folder in the background (~15–30 seconds).
   * *(Optional)* If you prefer manual installation, you can download [FFmpeg Release Essentials (gyan.dev)](https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip) and select `ffmpeg.exe` in the mod settings (`5. Hotkeys & Paths`).

---

## Default Hotkeys

* **`F9`** — Save Replay Buffer
* **`F10`** — Start / Stop Recording

*(All hotkeys can be rebound directly inside the ShadowRec Studio.)*

---

## Building from Source

This project uses the standard **Geode SDK** CMake setup and includes a GitHub Actions workflow (`.github/workflows/build.yml`) for automated Windows builds.

```bash
cmake -B build -G Ninja
cmake --build build --config Release
```