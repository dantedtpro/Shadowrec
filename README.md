# GD ShadowRec (v1.4.14)

GD ShadowRec is a screen recorder and replay buffer for Geometry Dash on Windows (GD 2.2091, Geode 6.1.0). It records the game directly from its OpenGL back buffer, encodes with the GPU when one is available, and keeps a rolling replay in RAM when you want to save something that already happened.

It can record the game, your microphone, and up to three other apps on separate audio tracks. Up to five tracks in total (Game, Mic, Extra 1-3) show up in the audio mixer.

## Setup

FFmpeg is required. If `ffmpeg.exe` is not found when you start recording, the mod offers a 1-click download that puts it in the mod folder.

If you prefer to install it yourself:

1. Download a Windows build from gyan.dev (the Essentials build is enough).
2. Extract `ffmpeg.exe` to a folder you keep, for example `C:\ffmpeg\ffmpeg.exe`.
3. In Geometry Dash, open **ShadowRec > Settings > Advanced & Paths > Path to ffmpeg.exe** and pick the file. If `ffmpeg.exe` is in your Windows `PATH`, you can leave the default.

## Recording modes

- **Replay Buffer (default):** Keeps the last few seconds of gameplay in RAM and writes nothing to disk until you save. Press the save hotkey (F9 by default) or let the mod save attempt clips automatically. You can change the buffer length with the seconds button in the main panel; the RAM estimate updates with it.
- **Direct recording:** Records one continuous file per level entry. Dying does not stop or restart FFmpeg; it only adds a chapter marker. When you complete the level, recording continues for the end-screen time (8 seconds by default) and then stops and saves.
- **Practice Mode:** Not recorded automatically unless **Record in Practice Mode** is on. If a session was started automatically and you switch to Practice while that option is off, the session is stopped and discarded when you die, finish, or leave.
- **RAW LIST:** A one-click preset for raw footage. It turns on Direct recording, MKV, one mixed audio track, microphone, and save on exit.

## Audio

Open the mod panel and look at the **AUDIO MIXER** card. Game audio and microphone have their own volume, meter, and mute controls there. The **TRACKS** button next to the title shows how many audio tracks are active and opens the **Extra tracks** window.

- Each extra track is for one application (Discord, a browser, music, and so on). Turn it on with its `I/O` button, then pick its `.exe` with `EXE` (or type the process name in the settings).
- Enabled tracks with an app set are counted in the mixer and in the RAM estimate. With all three extras on, the mixer shows Game + Mic + 3 extra tracks (5 tracks).
- You can set the track name and volume in the extra mixer or in Settings. Volume changes apply live. App selection and on/off changes apply when the next recording starts.
- If the selected app is closed, its track stays silent and in sync. The extra mixer shows whether the app is running, being captured, or why it could not start.
- **1 Track (Mixed)** mixes Game, Mic, and any extras into a single track. **2 Tracks** keeps Game and Mic separate and adds one track per extra app.
- Extra tracks need Windows 10 version 2004 (build 19041) or newer. On older Windows versions recording still works without them.

The microphone is opened only when needed, and it is released after 30 seconds with no active recording. Microphone setup and device changes run in the background so they do not freeze the game.

## Resolution and encoder

- **Native:** No scaling. This is the fastest path.
- **1920x1080 / 1280x720:** Scaled by FFmpeg, or on the GPU if Downscale on GPU is on.
- **854x480:** Encoded as **852x480**, because NV12 hardware encoders need a width divisible by 4. The setting keeps showing 480p.

The encoder defaults to **Auto (GPU)**, which tests the available hardware encoder on a background thread. If a GPU encoder fails during recording, the mod switches to CPU `libx264` instead of stopping. GPU NV12 conversion, Direct GPU Color, and Downscale on GPU are experimental and off by default; if one of them fails at runtime, recording restarts without that feature.

## Tips for smooth recordings

- In Replay Buffer mode, the buffer is pre-allocated from the selected length, bitrate, quality mode, and number of audio tracks. With the default settings (16 Mbps, CQP, AAC 192 kbps, 2 tracks), 30 seconds takes about 37 MB, 45 seconds about 55 MB, and 60 seconds about 73 MB. It is capped at 512 MB and at 1/8 of currently free physical RAM.
- FFmpeg runs at Below Normal priority by default so Geometry Dash keeps CPU priority. You can change this in Settings.
- Try to keep your monitor's refresh rate and the recording FPS compatible. Recording at 120 or 240 FPS costs more CPU/GPU than 60 FPS.
- If you minimize Geometry Dash while recording, capture pauses and resumes when you come back.

## Output files

Clips are saved to the output folder shown in Settings (the mod's `clips` folder by default). The **Folder** button opens it.

- File names include the level name, tag, and timestamp. Special characters in level names are replaced with `_`.
- Direct recordings can get automatic chapter markers for new bests, deaths, highlights, and completions.
- Each recording also gets a `.report.txt` next to it with the encoder, resolution, FPS, frame counts, audio drops, and GPU fallback info. You can turn this off in Settings.
- If the game crashes, the temporary file is recovered on the next launch as `Recovered_*` when the container supports it (MKV, or fragmented MP4).

## Known limits

- Resizing the game window while recording splits the file into "Part" files, with a short gap while FFmpeg restarts.
- Audio and video are synced by sample count. Very long sessions on some USB microphones can drift slightly; use Mic Sync Offset in Settings if needed.
- Never unplug or switch audio devices in the middle of an important recording.
- Test a short clip after changing encoder, resolution, or experimental GPU options, and before recording something important.

## Requirements

- Geometry Dash 2.2091 for Windows.
- Geode 6.1.0 and `geode.node-ids` v1.13.0 or newer.
- `ffmpeg.exe` (1-click download, `winget install Gyan.FFmpeg`, or manual setup).
- Windows 10 2004 or newer for extra per-app audio tracks.
