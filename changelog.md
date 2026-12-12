# Changelog
## v1.4.12
- Attempt Clips (on by default): replays saved on death or level completion start at the attempt, without restarting FFmpeg.
## v1.4.11
- Saving a replay copies the buffer in small slices, so it no longer blocks the video for the whole copy.
- New experimental option "Downscale on GPU".
## v1.4.10
- New experimental option "Direct GPU Color (NVIDIA/AMD)": removes the CPU color conversion. Falls back automatically if FFmpeg fails.
## v1.4.9
- Mic and extra tracks are locked to the video clock: delay can no longer accumulate, gaps become silence.
- Minimizing the game no longer shifts extra tracks.
- A warning is shown when an extra track captured no sound.
## v1.4.8
- Extra tracks: EXE button opens a file dialog; full paths are accepted.
- Loopback: stream flags changed to match Microsoft's sample, better process-root selection, error code shown in the mixer.
## v1.4.7
- In-game help and guide now explain the extra tracks.
## v1.4.6
- Extra tracks can be set up from the menu: "+ TRACKS" lists all 3 with an APP picker (cycles open apps), on/off, volume and meter.
## v1.4.5
- Fixed: recording failed on recent FFmpeg builds ("thread_queue_size cannot be applied to input url").
- Mixer: a "+N TRACKS" button appears when extra tracks are enabled (volume, meter, status, on/off).
- Fixed: extra track volume now really applies while recording.
## v1.4.4
- If FFmpeg fails while extra tracks are active, recording restarts without them (until GD restarts) and the log is kept as ffmpeg_extras_error.log.
## v1.4.3
- Popup: the tracks pill and the replay RAM estimate now count the enabled per-application tracks (e.g. "4 Tracks").
## v1.4.2
- Extra tracks: warning notification when a track is enabled without an application, and log lines (Geode log) showing how many extra tracks were started.
## v1.4.1
- Build fix: VersionInfo::toString() -> toVString() (Geode 6.1.0 API); this was the only compile error in the first CI run.
## v1.4.0
- NEW: up to 3 extra audio tracks, one per application (Discord, browser, music...). Settings "Extra Track N": Enable / Application (.exe) / Track Name / Volume (live). Each track = its own pipe + ring + threads + FFmpeg input (-map + track title metadata). Requires Windows 10 2004+; otherwise recording continues without them.
- Disabled tracks cost nothing (no threads, no RAM, no FFmpeg input). Enabled tracks keep sync with wall-clock; if the app closes the track continues as silence.
- "1 Track (Mixed)" mode also mixes the extra tracks.
## v1.3.1
- Internal: new ExtraAudioTrack (per-application audio capture via WASAPI Application Loopback, Windows 10 2004+) with its own ring + pipe writer and silence fill. Not wired to the UI/FFmpeg yet.
## v1.3.0
- Orphaned .temp_rec_*.ffmeta files left by a crash are cleaned up once per game launch (only if older than 10 min).
## v1.2.9
- Hotkeys no longer fire while a Geometry Dash text field has keyboard focus (search box, comments, etc.).
## v1.2.8
- Video writer: if the pipe breaks while padding duplicate frames (FFmpeg died while GD was idle/low FPS), the session now goes through the same failure path (CPU-encoder fallback or clean stop + notification) instead of the writer thread exiting silently.
## v1.2.7
- New "Recording Health Alerts" (default ON): a background monitor warns only when the output file stops growing for 15 s (Direct mode) or >10% of frames are dropped/padded over 5 s. Nothing is drawn on screen, so it never ends up in the recording.
## v1.2.6
- Replay save: the RAM snapshot is now copied in the worker thread (no memcpy/page-fault hitch when pressing F9 mid-run); stopSession waits for in-flight snapshots before freeing the ring.
- Replay save: remux now checks FFmpeg's exit code (60 s limit). A failed/timed-out remux deletes the partial file and falls back to a keyframe-aligned .ts instead of reporting a corrupt clip as saved.
- FFmpeg path lookup is cached (30 s): no more PATH/disk scans on the main thread at every session start and every popup tick.
## v1.2.5
- FIX build: `tok` was undeclared in launchFFmpegAndPipes (compile error). Session token is now incremented per session so stale callbacks are ignored.
- FIX: a session is marked active before FFmpeg launches, so an instant FFmpeg failure is cleaned up instead of leaving a dead "recording".
- New setting "End Screen Recording Time (s)" (default 8, 3-30) replaces the fixed 5 s delay after beating a level.
- Native-resolution color conversion uses bilinear swscale (less CPU than the default bicubic).
## v1.2.4
- Idle microphone release now runs on a background thread (no render-thread hitch when the 30 s idle timer fires mid-level).
- CI: the artifact upload fails loudly if no .geode is produced; CMake project version synced.
## v1.2.3
- GPU NV12 conversion is now OFF by default and labelled experimental (BGRA is the safest path for official records); setting text and guide no longer oversell it.
- Status bar splits video and audio drops (`N VIDEO / M AUDIO DROPS`).
## v1.2.2
- Stop/save: the writers get a grace period to drain their queues before any I/O is cancelled, so the last frames (end screen) and last audio are no longer discarded.
- Game audio is now captured on mono output devices too (was silent when FMOD delivered 1 channel).
- Microphone list is cached for 5 s: opening the popup no longer builds a miniaudio context on the render thread each time.
## v1.2.1
- Fix A/V desync: the video timeline now catches up with duplicated frames even when GD runs below the target FPS (padding used to run only when the queue was empty).
- Removed the per-frame full-frame memcpy in the video writer (last frame is held by reference): less CPU, memory bandwidth and ~8 MB less RAM at 1080p.
- Readback uses an in-order fence queue (6 PBOs): lower capture latency, no frames lost to polling a single slot.
- Capture pacing tolerance: 1:1 capture when GD FPS equals the target (no alternating skips).
## v1.2.0
- Replay ring buffer no longer zero-fills (RAM is committed as it fills). Microphone opens in the background (no render-thread hitch). Removed the 120 ms blocking encoder check at session start.
- Hotkey polling does a cheap key-down check before foreground-window syscalls.
- Saved notification now separates video drop/pad from audio drops. New `.report.txt` session report. HEVC replay clips tagged hvc1.
## v1.1.0
- NV12 GPU conversion now has a setting (gpu-nv12-shader, default ON) to disable it if a driver misbehaves.
- FFmpeg 1-click install verifies SHA-256 (gyan.dev .sha256); removed ExecutionPolicy Bypass and --ssl-no-revoke.
- Microphone is released after 30s idle (privacy); RAW mode disables auto-replay-on-launch.
- Audio outage counted once per outage (not per block). thread_queue_size 512 on audio inputs.
- GPU NV12 self-test: renders a red test frame and verifies Y/U/V output; falls back to BGRA if wrong.
- Safer ASCII file names (reserved names, trailing dots, length). RAW button lights up when RAW config is active.
- miniaudio.h vendored (no network needed at build). Version bumped above 1.0.4.
