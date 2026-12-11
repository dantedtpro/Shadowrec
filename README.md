# GD ShadowRec

**GD ShadowRec** is an OBS-style screen recorder and ShadowPlay-inspired Replay Buffer built natively into Geometry Dash for Windows (Geode SDK v6.1.0 / GD 2.2091). Designed for zero-overhead gameplay capture, it captures OpenGL frames asynchronously and feeds raw video and multi-track audio directly into FFmpeg via Windows Named Pipes without creating intermediate temporary video files on disk during Replay Buffer mode.

## Key Features

### Dual Capture Modes
* **Direct Recording Mode:** Automatically records attempts in real time and decides whether to keep or discard the recording based on your configured rules (`100% Only`, `100% or New Best`, `All Attempts`, or `Manual / Replay Buffer Only`).
* **RAM Replay Buffer Mode:** Continuously buffers the last *X* seconds (10s to 600s) of uncompressed video and synchronized audio in system memory, governed by a configurable RAM cap (256 MB to 8192 MB). Pressing your hotkey (`F6`–`F11`) or beating a level instantly flushes the buffer to an encoded video file without impacting gameplay frame pacing.

### Zero-Stutter OpenGL PBO Pipeline
* Uses double-buffered OpenGL **Pixel Buffer Objects (`GL_PIXEL_PACK_BUFFER`)** hooked directly into `CCEGLView::swapBuffers` to read back the framebuffer asynchronously via DMA, avoiding synchronous `glReadPixels` stalls even at high refresh rates (30 to 144 FPS).

### Multi-Track Audio Engine & Live Mixer
* **Isolated Game Audio Tap:** Hooks an FMOD DSP directly into Geometry Dash's master channel group (`FMOD_CHANNELCONTROL_DSP_TAIL`) to capture clean, lossless stereo game audio independent of Windows desktop sounds (Discord, browser, notifications).
* **Dedicated Microphone Capture:** Uses `miniaudio` at 48 kHz with real-time peak metering, adjustable gain (`0%` to `300%`), hot-swappable device selection, and a built-in **Noise Gate** to suppress background keyboard/mouse clicks.
* **2-Track Export:** Writes Game Audio (`Track 1: Game`) and Microphone Audio (`Track 2: Microphone`) as separate, labeled streams inside `.mp4` or `.mkv` containers for effortless post-production editing in Premiere Pro, DaVinci Resolve, or Vegas—or mixes them into a single track on the fly.

### Hardware-Accelerated Encoding (FFmpeg)
* Full support for GPU hardware encoders including **AMD AMF** (`h264_amf`, `hevc_amf`), **NVIDIA NVENC** (`h264_nvenc`), and **Intel QuickSync** (`h264_qsv`), alongside CPU `libx264` fallback.
* Configurable quality presets (`Speed`, `Balanced`, `Quality`), CBR video bitrates (`2` to `80 Mbps`), output scaling (`Native`, `1080p`, `720p`, `480p`), and `AAC` or `Opus` audio codecs.

### Smart Level Scoping & In-Game Studio UI
* **Recording Scopes:** Choose between recording `Always in GD` (full session), `Any Level`, or `Whitelist Only` (toggled directly from any level's info screen via the `REC: ON/OFF` button).
* **In-Game OBS Studio Popup:** Accessible from both the main menu and the pause menu (`OBS` button), providing a live microphone level meter, volume sliders, microphone selector, capture mode switches, whitelist management, and one-click manual clip saving.

## Requirements
* **Geometry Dash** `2.2091` (Windows) with **Geode** `v6.1.0` and `geode.node-ids` (`>=v1.13.0`).
* **FFmpeg (`ffmpeg.exe`)** with hardware encoder support (e.g., standard Windows builds from gyan.dev or BtbN), configured in the mod's settings.
