# GD ShadowRec

**GD ShadowRec** is an OBS-style screen recorder and ShadowPlay-inspired Replay Buffer built natively into Geometry Dash for Windows (Geode SDK v6.1.0 / GD 2.2091). Designed for zero-overhead gameplay capture, it captures OpenGL frames asynchronously and feeds raw video and multi-track audio directly into FFmpeg via Windows Named Pipes without creating intermediate temporary video files on disk during Replay Buffer mode.

## Key Features

### Dual Capture Modes
* **Direct Recording Mode:** Automatically records attempts or full level sessions in real time and decides whether to keep or discard the recording based on your configured rules (`100% Only`, `100% or New Best`, `All Attempts`, `Manual / Replay Buffer Only`, or **Save on Level Exit**).
* **RAM Replay Buffer Mode:** Continuously buffers the last *X* seconds (10s to 600s) of uncompressed video and synchronized audio in system memory, governed by a configurable RAM cap (256 MB to 8192 MB). Pressing your custom hotkey combination or beating a level instantly flushes the buffer to an encoded video file without impacting gameplay frame pacing.

### Zero-Stutter OpenGL PBO Pipeline (Up to 240 FPS)
* Uses double-buffered OpenGL **Pixel Buffer Objects (`GL_PIXEL_PACK_BUFFER`)** hooked directly into `CCEGLView::swapBuffers` to read back the framebuffer asynchronously via DMA, avoiding synchronous `glReadPixels` stalls at frame rates from **30 FPS up to 240 FPS**.

### Multi-Track Audio Engine & Live Mixer
* **Isolated Game Audio Tap:** Hooks an FMOD DSP directly into Geometry Dash's master channel group (`FMOD_CHANNELCONTROL_DSP_TAIL`) to capture clean, lossless stereo game audio independent of Windows desktop sounds.
* **Dedicated Microphone Capture:** Uses `miniaudio` at 48 kHz with real-time peak metering, synchronized `0%–200%` gain sliders + direct numeric percentage input for both tracks, hot-swappable device selection, and a built-in **Noise Gate** with threshold preview.
* **2-Track Export:** Writes Game Audio (`Track 1: Game`) and Microphone Audio (`Track 2: Microphone`) as separate, labeled streams inside `.mp4` or `.mkv` containers, or mixes them into a single track on the fly.

### In-Game Studio UI, Custom Keybind Recorder & Contextual Help
* **Bilingual Interface (English / Español):** Switch between English and Spanish instantly from the OBS Studio panel or Geode mod settings.
* **Interactive Keybind Recorder:** Record custom key combinations (e.g., `Ctrl+Shift+R`, `Alt+F9`, `F9`) directly inside the mod UI for both **Save Clip / Replay** and **Start / Stop Recording**.
* **Contextual `?` Help Popups:** Built-in `?` info buttons next to advanced options explain what each feature does and provide recommended/standard values.
* **Smart Level Lifecycle & Whitelist Controls:** Configure auto-start on level entry, save-on-level-exit, and per-level whitelist toggles (`REC: ON/OFF`) directly from any level's info page.

## Requirements
* **Geometry Dash** `2.2091` (Windows) with **Geode** `v6.1.0` and `geode.node-ids` (`>=v1.13.0`).
* **FFmpeg (`ffmpeg.exe`)** with hardware encoder support (e.g., standard Windows builds from gyan.dev or BtbN), configured in the mod's settings.
