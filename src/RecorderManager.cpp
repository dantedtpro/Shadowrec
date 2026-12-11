#include "RecorderManager.hpp"
#include "AudioCapture.hpp"
#include "Localization.hpp"
#include <format>
#include <algorithm>

using namespace geode::prelude;

RecorderManager& RecorderManager::get() {
    static RecorderManager instance;
    return instance;
}

RecorderManager::~RecorderManager() { stopSession(false); }

static std::string sanitizeFilename(std::string name) {
    for (char& c : name) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    }
    return name.empty() ? "GD_Clip" : name;
}

static std::filesystem::path getSettingAsStdPath(std::string const& key) {
    auto p = Mod::get()->getSettingValue<asp::fs::Path>(key);
    return std::filesystem::path(p.string());
}

static std::filesystem::path getResolvedOutputDir() {
    auto outDir = getSettingAsStdPath("output-dir");
    if (outDir.empty()) {
        outDir = std::filesystem::path(Mod::get()->getSaveDir().string()) / "clips";
    }
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    return outDir;
}

std::string RecorderManager::buildFFmpegCommand(
    std::filesystem::path const& outFile, const char* pipeVid, const char* pipeGame, const char* pipeMic
) {
    auto mod = Mod::get();
    auto ffmpegPath = getSettingAsStdPath("ffmpeg-path");
    int videoBitrate = static_cast<int>(mod->getSettingValue<int64_t>("video-bitrate-mbps"));
    int audioBitrate = static_cast<int>(mod->getSettingValue<int64_t>("audio-bitrate-kbps"));
    std::string vEncoder = mod->getSettingValue<std::string>("video-encoder");
    std::string aEncoder = mod->getSettingValue<std::string>("audio-encoder");
    std::string quality = mod->getSettingValue<std::string>("quality-preset");
    std::string resolution = mod->getSettingValue<std::string>("resolution");
    std::string container = mod->getSettingValue<std::string>("container-format");
    std::string tracksMode = mod->getSettingValue<std::string>("audio-tracks");
    int gameSampleRate = AudioCapture::get().getGameSampleRate();

    std::string vfFilter = "vflip";
    if (resolution == "1920x1080") vfFilter += ",scale=1920:1080:flags=bilinear";
    else if (resolution == "1280x720") vfFilter += ",scale=1280:720:flags=bilinear";
    else if (resolution == "854x480") vfFilter += ",scale=854:480:flags=bilinear";

    std::string vArgs;
    if (vEncoder == "h264_amf" || vEncoder == "hevc_amf") {
        std::string amfQ = (quality == "Quality") ? "quality" : ((quality == "Balanced") ? "balanced" : "speed");
        vArgs = std::format("-c:v {} -quality {} -rc cbr -b:v {}M -pix_fmt yuv420p", vEncoder, amfQ, videoBitrate);
    } else if (vEncoder == "h264_nvenc") {
        std::string nvP = (quality == "Quality") ? "p6" : ((quality == "Balanced") ? "p4" : "p1");
        vArgs = std::format("-c:v h264_nvenc -preset {} -rc cbr -b:v {}M -pix_fmt yuv420p", nvP, videoBitrate);
    } else if (vEncoder == "h264_qsv") {
        std::string qsvP = (quality == "Quality") ? "veryslow" : ((quality == "Balanced") ? "medium" : "veryfast");
        vArgs = std::format("-c:v h264_qsv -preset {} -b:v {}M -pix_fmt yuv420p", qsvP, videoBitrate);
    } else {
        std::string x264P = (quality == "Quality") ? "medium" : ((quality == "Balanced") ? "veryfast" : "ultrafast");
        vArgs = std::format("-c:v libx264 -preset {} -b:v {}M -pix_fmt yuv420p", x264P, videoBitrate);
    }

    std::string audioMapArgs;
    if (tracksMode == "1 Track (Mixed)") {
        audioMapArgs = std::format(
            "-filter_complex \"[1:a][2:a]amix=inputs=2:duration=first:dropout_transition=0[aout]\" "
            "-map 0:v -map \"[aout]\" -c:a {} -b:a {}k ", aEncoder, audioBitrate
        );
    } else {
        audioMapArgs = std::format(
            "-map 0:v -map 1:a -map 2:a -c:a {} -b:a {}k "
            "-metadata:s:a:0 title=\"Game\" -metadata:s:a:1 title=\"Microphone\" ", aEncoder, audioBitrate
        );
    }

    std::string containerArgs = (container == "mp4") ? "-movflags +frag_keyframe+empty_moov+default_base_moof " : "";

    return std::format(
        "\"{}\" -y -loglevel error -f rawvideo -pix_fmt rgba -s {}x{} -r {} -i {} "
        "-f f32le -ar {} -ac 2 -i {} -f f32le -ar 48000 -ac 1 -i {} "
        "-vf \"{}\" {} {} {} \"{}\"",
        ffmpegPath.string(), m_srcWidth, m_srcHeight, m_fps, pipeVid,
        gameSampleRate, pipeGame, pipeMic, vfFilter, vArgs, audioMapArgs, containerArgs, outFile.string()
    );
}

bool RecorderManager::launchFFmpegAndPipes(std::filesystem::path const& outFile, bool asyncPipes) {
    const char* pipeVidName = R"(\\.\pipe\gd_shadowrec_video)";
    const char* pipeGameName = R"(\\.\pipe\gd_shadowrec_game)";
    const char* pipeMicName = R"(\\.\pipe\gd_shadowrec_mic)";
    DWORD frameBytes = static_cast<DWORD>(m_srcWidth * m_srcHeight * 4);

    m_hPipeVideo = CreateNamedPipeA(pipeVidName, PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1, frameBytes * 3, 0, 0, nullptr);
    m_hPipeGameAudio = CreateNamedPipeA(pipeGameName, PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 131072, 0, 0, nullptr);
    m_hPipeMicAudio = CreateNamedPipeA(pipeMicName, PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 131072, 0, 0, nullptr);

    if (m_hPipeVideo == INVALID_HANDLE_VALUE || m_hPipeGameAudio == INVALID_HANDLE_VALUE || m_hPipeMicAudio == INVALID_HANDLE_VALUE) {
        cleanupHandles();
        return false;
    }

    std::string cmd = buildFFmpegCommand(outFile, pipeVidName, pipeGameName, pipeMicName);
    STARTUPINFOA si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    ZeroMemory(&m_ffmpegProc, sizeof(m_ffmpegProc));

    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &m_ffmpegProc)) {
        cleanupHandles();
        return false;
    }

    if (asyncPipes) {
        m_stopThreads.store(false);
        m_videoThread = std::thread(&RecorderManager::videoWriterLoop, this);
        m_gameAudioThread = std::thread(&RecorderManager::gameAudioWriterLoop, this);
        m_micAudioThread = std::thread(&RecorderManager::micAudioWriterLoop, this);
    }
    return true;
}

bool RecorderManager::startSession(std::string const& sessionName, int srcWidth, int srcHeight) {
    if (m_active.load()) stopSession(false);
    auto mod = Mod::get();
    if (!mod->getSettingValue<bool>("enabled")) return false;

    m_srcWidth = srcWidth & ~1;
    m_srcHeight = srcHeight & ~1;
    if (m_srcWidth <= 0 || m_srcHeight <= 0) return false;

    m_currentSessionName = sessionName;
    m_fps = static_cast<int>(mod->getSettingValue<int64_t>("fps"));
    bool replayMode = mod->getSettingValue<bool>("replay-buffer-mode");
    m_isReplayBuffer.store(replayMode);

    if (replayMode) {
        std::lock_guard lock(m_replayMutex);
        m_replayVideo.clear(); m_replayGameAudio.clear(); m_replayMicAudio.clear();
        m_replayBytesUsed = 0;
        m_active.store(true);
        return true;
    }

    std::string ext = mod->getSettingValue<std::string>("container-format");
    m_tempFile = getResolvedOutputDir() / std::format(".temp_recording.{}", ext);
    if (!launchFFmpegAndPipes(m_tempFile, true)) return false;
    m_active.store(true);
    return true;
}

void RecorderManager::stopSession(bool keepRecording, std::string const& suffixTag) {
    if (!m_active.exchange(false)) return;

    if (m_isReplayBuffer.load()) {
        if (keepRecording) saveReplayBuffer(suffixTag.empty() ? "Replay" : suffixTag);
        std::lock_guard lock(m_replayMutex);
        m_replayVideo.clear(); m_replayGameAudio.clear(); m_replayMicAudio.clear();
        m_replayBytesUsed = 0;
        return;
    }

    m_stopThreads.store(true);
    m_videoCv.notify_all(); m_gameAudioCv.notify_all(); m_micAudioCv.notify_all();
    if (m_videoThread.joinable()) m_videoThread.join();
    if (m_gameAudioThread.joinable()) m_gameAudioThread.join();
    if (m_micAudioThread.joinable()) m_micAudioThread.join();

    { std::lock_guard lock(m_videoMutex); m_videoQueue.clear(); }
    { std::lock_guard lock(m_gameAudioMutex); m_gameAudioQueue.clear(); }
    { std::lock_guard lock(m_micAudioMutex); m_micAudioQueue.clear(); }

    cleanupHandles();

    if (m_ffmpegProc.hProcess) {
        WaitForSingleObject(m_ffmpegProc.hProcess, 5000);
        CloseHandle(m_ffmpegProc.hProcess); CloseHandle(m_ffmpegProc.hThread);
        ZeroMemory(&m_ffmpegProc, sizeof(m_ffmpegProc));
    }

    std::error_code ec;
    if (!std::filesystem::exists(m_tempFile, ec)) return;
    if (!keepRecording) { std::filesystem::remove(m_tempFile, ec); return; }

    auto ts = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::string ext = Mod::get()->getSettingValue<std::string>("container-format");
    std::string safeName = sanitizeFilename(m_currentSessionName);
    std::string tagPart = suffixTag.empty() ? "" : ("_" + sanitizeFilename(suffixTag));

    auto finalPath = m_tempFile.parent_path() / std::format("{}{}_{}.{}", safeName, tagPart, ts, ext);
    std::filesystem::rename(m_tempFile, finalPath, ec);
    if (!ec) Notification::create(Localization::tr("video_saved") + finalPath.filename().string(), NotificationIcon::Success)->show();
}

bool RecorderManager::saveReplayBuffer(std::string const& customTag) {
    if (!m_isReplayBuffer.load()) return false;
    std::deque<TimedVideoFrame> vidSnap; std::deque<TimedAudioChunk> gameSnap; std::deque<TimedAudioChunk> micSnap;
    {
        std::lock_guard lock(m_replayMutex);
        if (m_replayVideo.empty()) return false;
        vidSnap = m_replayVideo; gameSnap = m_replayGameAudio; micSnap = m_replayMicAudio;
    }

    auto ts = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::string ext = Mod::get()->getSettingValue<std::string>("container-format");
    auto finalPath = getResolvedOutputDir() / std::format("{}_{}_{}.{}", sanitizeFilename(m_currentSessionName), sanitizeFilename(customTag), ts, ext);
    std::string cmd = buildFFmpegCommand(finalPath, R"(\\.\pipe\gd_shadowrec_video)", R"(\\.\pipe\gd_shadowrec_game)", R"(\\.\pipe\gd_shadowrec_mic)");

    std::thread([w = m_srcWidth, h = m_srcHeight, cmd = std::move(cmd), finalPath, vidSnap = std::move(vidSnap), gameSnap = std::move(gameSnap), micSnap = std::move(micSnap)]() mutable {
        DWORD frameBytes = static_cast<DWORD>(w * h * 4);
        HANDLE pVid = CreateNamedPipeA(R"(\\.\pipe\gd_shadowrec_video)", PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1, frameBytes * 2, 0, 0, nullptr);
        HANDLE pGame = CreateNamedPipeA(R"(\\.\pipe\gd_shadowrec_game)", PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 131072, 0, 0, nullptr);
        HANDLE pMic = CreateNamedPipeA(R"(\\.\pipe\gd_shadowrec_mic)", PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 131072, 0, 0, nullptr);
        if (pVid == INVALID_HANDLE_VALUE || pGame == INVALID_HANDLE_VALUE || pMic == INVALID_HANDLE_VALUE) {
            if (pVid != INVALID_HANDLE_VALUE) CloseHandle(pVid);
            if (pGame != INVALID_HANDLE_VALUE) CloseHandle(pGame);
            if (pMic != INVALID_HANDLE_VALUE) CloseHandle(pMic);
            return;
        }
        STARTUPINFOA si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pVid); CloseHandle(pGame); CloseHandle(pMic); return;
        }
        std::thread tV([&]() { ConnectNamedPipe(pVid, nullptr); for (auto& f : vidSnap) { DWORD wr = 0; WriteFile(pVid, f.data.data(), static_cast<DWORD>(f.data.size()), &wr, nullptr); } CloseHandle(pVid); });
        std::thread tG([&]() { ConnectNamedPipe(pGame, nullptr); for (auto& c : gameSnap) { DWORD wr = 0; WriteFile(pGame, c.samples.data(), static_cast<DWORD>(c.samples.size() * sizeof(float)), &wr, nullptr); } CloseHandle(pGame); });
        std::thread tM([&]() { ConnectNamedPipe(pMic, nullptr); for (auto& c : micSnap) { DWORD wr = 0; WriteFile(pMic, c.samples.data(), static_cast<DWORD>(c.samples.size() * sizeof(float)), &wr, nullptr); } CloseHandle(pMic); });
        tV.join(); tG.join(); tM.join();
        WaitForSingleObject(pi.hProcess, 10000); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        Loader::get()->queueInMainThread([finalPath]() {
            Notification::create(Localization::tr("replay_saved") + finalPath.filename().string(), NotificationIcon::Success)->show();
        });
    }).detach();
    return true;
}

void RecorderManager::trimReplayBuffers() {
    int maxSec = static_cast<int>(Mod::get()->getSettingValue<int64_t>("replay-seconds"));
    size_t maxBytes = static_cast<size_t>(Mod::get()->getSettingValue<int64_t>("max-ram-mb")) * 1024ULL * 1024ULL;
    auto cutoff = std::chrono::steady_clock::now() - std::chrono::seconds(maxSec);

    while (!m_replayVideo.empty() && (m_replayVideo.front().timestamp < cutoff || m_replayBytesUsed > maxBytes)) {
        m_replayBytesUsed -= m_replayVideo.front().data.size();
        m_replayVideo.pop_front();
    }
    auto effectiveStart = m_replayVideo.empty() ? cutoff : m_replayVideo.front().timestamp;
    while (!m_replayGameAudio.empty() && m_replayGameAudio.front().timestamp < effectiveStart) {
        m_replayBytesUsed -= m_replayGameAudio.front().samples.size() * sizeof(float);
        m_replayGameAudio.pop_front();
    }
    while (!m_replayMicAudio.empty() && m_replayMicAudio.front().timestamp < effectiveStart) {
        m_replayBytesUsed -= m_replayMicAudio.front().samples.size() * sizeof(float);
        m_replayMicAudio.pop_front();
    }
}

size_t RecorderManager::getCurrentRamUsageMB() const { std::lock_guard lock(m_replayMutex); return m_replayBytesUsed / (1024 * 1024); }
double RecorderManager::getBufferedSeconds() const {
    std::lock_guard lock(m_replayMutex);
    if (m_replayVideo.size() < 2) return 0.0;
    return std::chrono::duration<double>(m_replayVideo.back().timestamp - m_replayVideo.front().timestamp).count();
}

void RecorderManager::pushVideoFrame(std::vector<uint8_t>&& rgbaData) {
    if (!m_active.load()) return;
    if (m_isReplayBuffer.load()) {
        std::lock_guard lock(m_replayMutex);
        size_t sz = rgbaData.size();
        m_replayVideo.push_back({ std::chrono::steady_clock::now(), std::move(rgbaData) });
        m_replayBytesUsed += sz;
        trimReplayBuffers();
        return;
    }
    std::lock_guard lock(m_videoMutex);
    if (m_videoQueue.size() >= 8) m_videoQueue.pop_front();
    m_videoQueue.push_back(std::move(rgbaData));
    m_videoCv.notify_one();
}

void RecorderManager::pushGameAudio(const float* pcmData, size_t sampleCount) {
    if (!m_active.load() || sampleCount == 0) return;
    std::vector<float> buf(pcmData, pcmData + sampleCount);
    if (m_isReplayBuffer.load()) {
        std::lock_guard lock(m_replayMutex);
        size_t sz = buf.size() * sizeof(float);
        m_replayGameAudio.push_back({ std::chrono::steady_clock::now(), std::move(buf) });
        m_replayBytesUsed += sz;
        return;
    }
    std::lock_guard lock(m_gameAudioMutex);
    m_gameAudioQueue.push_back(std::move(buf));
    m_gameAudioCv.notify_one();
}

void RecorderManager::pushMicAudio(const float* pcmData, size_t sampleCount) {
    if (!m_active.load() || sampleCount == 0) return;
    std::vector<float> buf(pcmData, pcmData + sampleCount);
    if (m_isReplayBuffer.load()) {
        std::lock_guard lock(m_replayMutex);
        size_t sz = buf.size() * sizeof(float);
        m_replayMicAudio.push_back({ std::chrono::steady_clock::now(), std::move(buf) });
        m_replayBytesUsed += sz;
        return;
    }
    std::lock_guard lock(m_micAudioMutex);
    m_micAudioQueue.push_back(std::move(buf));
    m_micAudioCv.notify_one();
}

void RecorderManager::videoWriterLoop() {
    ConnectNamedPipe(m_hPipeVideo, nullptr);
    while (true) {
        std::vector<uint8_t> frame;
        {
            std::unique_lock lock(m_videoMutex);
            m_videoCv.wait(lock, [this] { return !m_videoQueue.empty() || m_stopThreads.load(); });
            if (m_videoQueue.empty() && m_stopThreads.load()) break;
            frame = std::move(m_videoQueue.front()); m_videoQueue.pop_front();
        }
        DWORD written = 0; WriteFile(m_hPipeVideo, frame.data(), static_cast<DWORD>(frame.size()), &written, nullptr);
    }
}

void RecorderManager::gameAudioWriterLoop() {
    ConnectNamedPipe(m_hPipeGameAudio, nullptr);
    while (true) {
        std::vector<float> chunk;
        {
            std::unique_lock lock(m_gameAudioMutex);
            m_gameAudioCv.wait(lock, [this] { return !m_gameAudioQueue.empty() || m_stopThreads.load(); });
            if (m_gameAudioQueue.empty() && m_stopThreads.load()) break;
            chunk = std::move(m_gameAudioQueue.front()); m_gameAudioQueue.pop_front();
        }
        DWORD written = 0; WriteFile(m_hPipeGameAudio, chunk.data(), static_cast<DWORD>(chunk.size() * sizeof(float)), &written, nullptr);
    }
}

void RecorderManager::micAudioWriterLoop() {
    ConnectNamedPipe(m_hPipeMicAudio, nullptr);
    while (true) {
        std::vector<float> chunk;
        {
            std::unique_lock lock(m_micAudioMutex);
            m_micAudioCv.wait(lock, [this] { return !m_micAudioQueue.empty() || m_stopThreads.load(); });
            if (m_micAudioQueue.empty() && m_stopThreads.load()) break;
            chunk = std::move(m_micAudioQueue.front()); m_micAudioQueue.pop_front();
        }
        DWORD written = 0; WriteFile(m_hPipeMicAudio, chunk.data(), static_cast<DWORD>(chunk.size() * sizeof(float)), &written, nullptr);
    }
}

void RecorderManager::cleanupHandles() {
    if (m_hPipeVideo != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeVideo); m_hPipeVideo = INVALID_HANDLE_VALUE; }
    if (m_hPipeGameAudio != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeGameAudio); m_hPipeGameAudio = INVALID_HANDLE_VALUE; }
    if (m_hPipeMicAudio != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeMicAudio); m_hPipeMicAudio = INVALID_HANDLE_VALUE; }
}
