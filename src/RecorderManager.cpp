#include "RecorderManager.hpp"
#include "AudioPacer.hpp"
#include "AudioCapture.hpp"
#include "VideoCapture.hpp"
#include "ReplayEstimator.hpp"
#include "WinPathUtils.hpp"
#include <ctime>
#include "Localization.hpp"
#include "SettingsCache.hpp"
#include <GL/gl.h>
#include <format>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <condition_variable>
#include <new>

using namespace geode::prelude;

RecorderManager& RecorderManager::get() {
    // Intentionally never destroyed: detached helpers may still reference it during shutdown.
    static RecorderManager* instance = new RecorderManager();
    return *instance;
}

RecorderManager::~RecorderManager() {
    m_active.store(false);
    m_stopThreads.store(true);
    m_videoCv.notify_all();
    if (m_hGameAudioEvent) SetEvent(m_hGameAudioEvent);
    if (m_hMicAudioEvent) SetEvent(m_hMicAudioEvent);
    cleanupHandles();
    AudioCapture::get().stopMicrophone();
    if (m_ffmpegProc.hProcess) {
        WaitForSingleObject(m_ffmpegProc.hProcess, 3000);
        CloseHandle(m_ffmpegProc.hProcess);
        CloseHandle(m_ffmpegProc.hThread);
        ZeroMemory(&m_ffmpegProc, sizeof(m_ffmpegProc));
    }
    if (m_watchdogThread.joinable()) m_watchdogThread.detach();
    if (m_videoThread.joinable()) m_videoThread.detach();
    if (m_gameAudioThread.joinable()) m_gameAudioThread.detach();
    if (m_micAudioThread.joinable()) m_micAudioThread.detach();
    if (m_replayReaderThread.joinable()) m_replayReaderThread.detach();
    if (m_hGameAudioEvent) { CloseHandle(m_hGameAudioEvent); m_hGameAudioEvent = nullptr; }
    if (m_hMicAudioEvent) { CloseHandle(m_hMicAudioEvent); m_hMicAudioEvent = nullptr; }
    if (m_hJobObject) { CloseHandle(m_hJobObject); m_hJobObject = nullptr; }
}

static std::string sanitizeFilename(std::string const& name) {
    // ASCII-only safe names: non-ASCII UTF-8 sequences become a single '_' (avoids ANSI/UTF-8 mojibake in paths & ffmpeg args)
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (c >= 0x80) { if ((c & 0xC0) != 0x80) out.push_back('_'); continue; }
        if (c < 32 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') out.push_back('_');
        else out.push_back(static_cast<char>(c));
    }
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    if (out.size() > 80) out.resize(80);
    std::string up = out;
    std::transform(up.begin(), up.end(), up.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    static const char* kReserved[] = { "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "LPT1", "LPT2", "LPT3" };
    for (auto r : kReserved) if (up == r) { out = "_" + out; break; }
    return out.empty() ? "GD_Clip" : out;
}

static std::string formatLocalTimestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
    localtime_s(&tmBuf, &tt);
    char buf[32]{};
    std::strftime(buf, sizeof(buf), "%Y-%m-%d_%H-%M-%S", &tmBuf);
    return std::string(buf);
}

static std::filesystem::path getSettingAsStdPath(std::string const& key) {
    auto p = Mod::get()->getSettingValue<asp::fs::Path>(key);
    return srFsPathFromUtf8(p.string());
}

static std::filesystem::path getSaveDir() {
    return srFsPathFromUtf8(Mod::get()->getSaveDir().string());
}

// Removes orphaned chapter-metadata files (.temp_rec_*.ffmeta) left behind by a crash mid-remux.
// Only files untouched for >10 min are deleted so a remux still running from a previous session is never affected.
static void cleanupOrphanFfmeta(std::filesystem::path dir) {
    std::error_code ec;
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return;
    auto now = std::filesystem::file_time_type::clock::now();
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        auto const& e = *it;
        auto name = srPathUtf8(e.path().filename());
        if (name.rfind(".temp_rec_", 0) != 0 || e.path().extension() != ".ffmeta") continue;
        std::error_code ec2;
        auto lw = std::filesystem::last_write_time(e.path(), ec2);
        if (ec2 || now - lw < std::chrono::minutes(10)) continue;
        std::filesystem::remove(e.path(), ec2);
    }
}

static std::filesystem::path resolveFFmpegPathUncached() {
    std::error_code ec;
    auto configured = getSettingAsStdPath("ffmpeg-path");
    if (!configured.empty() && configured != "ffmpeg.exe" && std::filesystem::exists(configured, ec)) {
        return configured;
    }

    // 1. Check Windows PATH via SearchPathW (wide: works with any ANSI code page)
    wchar_t foundBuf[MAX_PATH]{};
    if (SearchPathW(nullptr, L"ffmpeg.exe", nullptr, MAX_PATH, foundBuf, nullptr) > 0) {
        return std::filesystem::path(foundBuf);
    }

    // 2. Check common install & portable locations automatically
    std::vector<std::filesystem::path> candidates = {
        getSaveDir() / "ffmpeg.exe",
        srFsPathFromUtf8(Mod::get()->getConfigDir().string()) / "ffmpeg.exe",
        std::filesystem::current_path(ec) / "ffmpeg.exe",
        std::filesystem::path(L"C:/ffmpeg/bin/ffmpeg.exe"),
        std::filesystem::path(L"C:/Program Files/ffmpeg/bin/ffmpeg.exe"),
        std::filesystem::path(L"C:/Program Files (x86)/ffmpeg/bin/ffmpeg.exe"),
    };
    wchar_t envBuf[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", envBuf, MAX_PATH) > 0) {
        candidates.push_back(std::filesystem::path(envBuf) / L"Microsoft/WinGet/Links/ffmpeg.exe");
    }
    if (GetEnvironmentVariableW(L"USERPROFILE", envBuf, MAX_PATH) > 0) {
        candidates.push_back(std::filesystem::path(envBuf) / L"scoop/shims/ffmpeg.exe");
        candidates.push_back(std::filesystem::path(envBuf) / L"Downloads/ffmpeg.exe");
    }

    for (auto const& c : candidates) {
        if (!c.empty() && std::filesystem::exists(c, ec)) {
            return c;
        }
    }
    return configured.empty() ? std::filesystem::path("ffmpeg.exe") : configured;
}

// Cached lookup: the uncached version scans PATH + ~10 locations; it used to run several times per session start
// (every death in Direct mode) and every second while the popup is open, all on the main thread.
static std::filesystem::path resolveFFmpegPath() {
    static std::mutex s_mtx;
    static std::filesystem::path s_cached;
    static std::string s_cachedCfg;
    static ULONGLONG s_cachedAt = 0;
    std::string cfg = Mod::get()->getSettingValue<std::string>("ffmpeg-path");
    ULONGLONG now = GetTickCount64();
    std::error_code ec;
    {
        std::lock_guard lk(s_mtx);
        if (!s_cached.empty() && cfg == s_cachedCfg && now - s_cachedAt < 30000 && std::filesystem::exists(s_cached, ec)) {
            return s_cached;
        }
    }
    auto p = resolveFFmpegPathUncached();
    if (std::filesystem::exists(p, ec)) {
        std::lock_guard lk(s_mtx);
        s_cached = p; s_cachedCfg = cfg; s_cachedAt = now;
    }
    return p;
}

static void enforceClipsFolderLimitAsync(std::filesystem::path outDir) {
    int maxGB = static_cast<int>(Mod::get()->getSettingValue<int64_t>("max-clips-folder-gb"));
    if (maxGB <= 0) return;
    uint64_t maxBytes = static_cast<uint64_t>(maxGB) * 1024ULL * 1024ULL * 1024ULL;

    std::thread([outDir = std::move(outDir), maxBytes]() {
        std::error_code ec;
        struct ClipEntry {
            std::filesystem::path path;
            uint64_t size;
            std::filesystem::file_time_type mtime;
        };
        std::vector<ClipEntry> clips;
        uint64_t totalBytes = 0;

        for (auto const& entry : std::filesystem::directory_iterator(outDir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            auto fname = srPathUtf8(entry.path().filename());
            if (fname.rfind(".temp_rec_", 0) == 0 || fname.rfind("Recovered_", 0) == 0) continue;
            auto ext = srPathUtf8(entry.path().extension());
            if (ext != ".mp4" && ext != ".mkv") continue;
            // Never auto-delete 100% completions or Personal Best clips!
            if (fname.find("100%") != std::string::npos || fname.find("_PB_") != std::string::npos) continue;
            // Only manage files matching GD ShadowRec's _YYYY-MM-DD_HH-MM-SS naming convention
            auto stem = srPathUtf8(entry.path().stem());
            if (stem.size() < 20) continue;
            auto tail = stem.substr(stem.size() - 20);
            if (tail[0] != '_' || tail[5] != '-' || tail[8] != '-' || tail[11] != '_' || tail[14] != '-' || tail[17] != '-') continue;
            uint64_t sz = entry.file_size(ec);
            auto mt = entry.last_write_time(ec);
            totalBytes += sz;
            clips.push_back({ entry.path(), sz, mt });
        }

        if (totalBytes <= maxBytes || clips.size() <= 1) return;

        // Sort oldest first so newest clips are always preserved
        std::sort(clips.begin(), clips.end(), [](ClipEntry const& a, ClipEntry const& b) {
            return a.mtime < b.mtime;
        });

        for (size_t i = 0; i + 1 < clips.size() && totalBytes > maxBytes; ++i) {
            if (std::filesystem::remove(clips[i].path, ec)) {
                totalBytes -= clips[i].size;
            }
        }
    }).detach();
}

static std::filesystem::path getResolvedOutputDir() {
    auto outDir = getSettingAsStdPath("output-dir");
    if (outDir.empty()) {
        outDir = getSaveDir() / "clips";
    }
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    return outDir;
}

static std::string detectGpuCandidateFromGL() {
    const char* vendorRaw = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* rendererRaw = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    std::string gpuInfo = (vendorRaw ? std::string(vendorRaw) : "") + " " + (rendererRaw ? std::string(rendererRaw) : "");
    std::transform(gpuInfo.begin(), gpuInfo.end(), gpuInfo.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

    if (gpuInfo.find("NVIDIA") != std::string::npos) return "h264_nvenc";
    if (gpuInfo.find("AMD") != std::string::npos || gpuInfo.find("ATI") != std::string::npos || gpuInfo.find("RADEON") != std::string::npos) return "h264_amf";
    if (gpuInfo.find("INTEL") != std::string::npos) return "h264_qsv";
    return "libx264";
}


bool RecorderManager::isFFmpegAvailable() const {
    std::error_code ec;
    auto p = resolveFFmpegPath();
    if (std::filesystem::exists(p, ec)) return true;
    wchar_t foundBuf[MAX_PATH]{};
    return SearchPathW(nullptr, p.c_str(), nullptr, MAX_PATH, foundBuf, nullptr) > 0;
}

void RecorderManager::promptDownloadFFmpegIfMissing() {
    if (isFFmpegAvailable() || isDownloadingFFmpeg()) return;
    Loader::get()->queueInMainThread([this]() {
        if (isFFmpegAvailable() || isDownloadingFFmpeg()) return;
        geode::createQuickPopup(
            Localization::tr("dl_ffmpeg_title"),
            Localization::tr("dl_ffmpeg_body"),
            Localization::tr("cancel"),
            Localization::tr("dl_ffmpeg_btn"),
            [this](auto, bool btn2) {
                if (btn2) {
                    this->downloadFFmpegAsync();
                }
            }
        );
    });
}

void RecorderManager::downloadFFmpegAsync() {
    if (m_downloadingFFmpeg.exchange(true)) return;

    Loader::get()->queueInMainThread([]() {
        Notification::create(Localization::tr("dl_ffmpeg_started"), NotificationIcon::Info)->show();
    });

    std::filesystem::path saveDir = getSaveDir();
    std::error_code ec;
    std::filesystem::create_directories(saveDir, ec);
    std::filesystem::path zipPath = saveDir / "ffmpeg_dl.zip";
    std::filesystem::path destExe = saveDir / "ffmpeg.exe";

    std::thread([this, zipPath, destExe]() {
        // Escape single quotes for PowerShell (wide strings keep Unicode paths intact)
        auto psEscape = [](std::wstring s) {
            std::wstring out;
            out.reserve(s.size() + 8);
            for (wchar_t c : s) {
                if (c == L'\'') out += L"''";
                else out += c;
            }
            return out;
        };

        std::wstring zEsc = psEscape(zipPath.wstring());
        std::wstring dEsc = psEscape(destExe.wstring());

        // Download with curl.exe (built into Win10/11, fast) or fallback to Invoke-WebRequest,
        // then extract ONLY ffmpeg.exe using .NET ZipFile (no wasted disk space).
        // -EncodedCommand (UTF-16LE) avoids ANSI code page/quoting issues with Unicode save folders.
        std::wstring psScript =
            L"$ProgressPreference='SilentlyContinue';"
            L"[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12;"
            L"$u='https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip';"
            L"$z='" + zEsc + L"';$d='" + dEsc + L"';"
            L"if(Get-Command curl.exe -ErrorAction SilentlyContinue){ & curl.exe -fL -o $z $u }"
            L"else{ Invoke-WebRequest -Uri $u -OutFile $z -UseBasicParsing };"
            L"if(-not (Test-Path $z)){ exit 1 };"
            L"$c=(Invoke-WebRequest -Uri 'https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip.sha256' -UseBasicParsing).Content;"
            L"if($c -is [byte[]]){ $c=[Text.Encoding]::ASCII.GetString($c) };"
            L"$hx=($c.ToString().Trim() -split '\\s+')[0].ToLower();"
            L"if((Get-FileHash $z -Algorithm SHA256).Hash.ToLower() -ne $hx){ Remove-Item $z -Force; exit 3 };"
            L"Add-Type -AssemblyName System.IO.Compression.FileSystem;"
            L"$arc=[System.IO.Compression.ZipFile]::OpenRead($z);"
            L"$entry=$arc.Entries | Where-Object { $_.Name -eq 'ffmpeg.exe' } | Select-Object -First 1;"
            L"if($entry){ [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry,$d,$true) };"
            L"$arc.Dispose();"
            L"Remove-Item $z -Force -ErrorAction SilentlyContinue;"
            L"if(-not (Test-Path $d)){ exit 2 }";

        std::wstring wcmd = srPowerShellEncodedCommand(psScript);

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};

        bool success = false;
        if (CreateProcessW(nullptr, wcmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) {
            if (WaitForSingleObject(pi.hProcess, 300000) == WAIT_OBJECT_0) {
                DWORD exitCode = 1;
                std::error_code fEc;
                if (GetExitCodeProcess(pi.hProcess, &exitCode) && exitCode == 0 && std::filesystem::exists(destExe, fEc) && std::filesystem::file_size(destExe, fEc) > 1000000) {
                    success = true;
                }
            } else {
                TerminateProcess(pi.hProcess, 1);
            }
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }

        m_downloadingFFmpeg.store(false, std::memory_order_relaxed);

        if (success) {
            m_gpuProbeDone.store(false);
            probeHardwareEncoderAsync();
            Loader::get()->queueInMainThread([]() {
                Notification::create(Localization::tr("dl_ffmpeg_done"), NotificationIcon::Success)->show();
            });
        } else {
            Loader::get()->queueInMainThread([]() {
                Notification::create(Localization::tr("dl_ffmpeg_fail"), NotificationIcon::Error)->show();
            });
        }
    }).detach();
}

void RecorderManager::probeHardwareEncoderAsync() {
    if (m_gpuProbeDone.exchange(true)) return;
    auto ffmpegPath = resolveFFmpegPath();
    std::error_code ec;
    if (!std::filesystem::exists(ffmpegPath, ec)) {
        std::lock_guard lock(m_probeMutex);
        m_probedAutoEncoder = "libx264";
        return;
    }

    // Try the GPU vendor's encoder first, then the other hardware encoders, and only keep one that
    // actually encoded a test frame. Auto never selects an unverified hardware encoder.
    std::vector<std::string> candidates;
    std::string preferred = detectGpuCandidateFromGL();
    if (preferred != "libx264") candidates.push_back(preferred);
    for (char const* c : { "h264_nvenc", "h264_amf", "h264_qsv" }) {
        if (preferred != c) candidates.emplace_back(c);
    }

    std::thread([this, candidates, ffmpegPath]() {
        std::string chosen = "libx264";
        for (auto const& candidate : candidates) {
            // Quick 1-frame null test (~150ms) to verify GPU hardware encoder works on this PC's drivers
            std::string extraProbe;
            if (candidate == "h264_nvenc") extraProbe = "-preset p1 -rc vbr -cq 24 -b:v 0";
            else if (candidate == "h264_amf") extraProbe = "-quality speed -rc cqp -qp_i 24 -qp_p 24";
            else if (candidate == "h264_qsv") extraProbe = "-preset veryfast -global_quality 24";

            std::string cmd = std::format(
                "\"{}\" -y -loglevel quiet -f lavfi -i color=c=black:s=128x128:d=0.05 -c:v {} {} -pix_fmt yuv420p -f null -",
                srPathUtf8(ffmpegPath), candidate, extraProbe
            );
            std::wstring wcmd = srUtf8ToWide(cmd);

            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION pi{};

            bool works = false;
            if (CreateProcessW(nullptr, wcmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) {
                if (WaitForSingleObject(pi.hProcess, 3500) == WAIT_OBJECT_0) {
                    DWORD exitCode = 1;
                    if (GetExitCodeProcess(pi.hProcess, &exitCode) && exitCode == 0) {
                        works = true;
                    }
                } else {
                    TerminateProcess(pi.hProcess, 1);
                }
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
            }
            if (works) { chosen = candidate; break; }
        }

        std::lock_guard lock(m_probeMutex);
        m_probedAutoEncoder = chosen;
    }).detach();
}

std::string RecorderManager::resolveVideoEncoder() {
    std::string setting = Mod::get()->getSettingValue<std::string>("video-encoder");
    if (setting != "Auto (GPU)") {
        // A manual GPU encoder that already failed this run falls back to CPU until GD restarts
        // or another encoder is selected.
        std::lock_guard lock(m_probeMutex);
        if (m_encoderFallback.load(std::memory_order_relaxed) && m_fallbackSetting == setting) return "libx264";
        return setting;
    }

    {
        std::lock_guard lock(m_probeMutex);
        if (!m_probedAutoEncoder.empty()) return m_probedAutoEncoder;
    }
    // Hardware probe still running (or not started): use the always-safe CPU encoder instead of
    // guessing a GPU encoder that might not work on this driver.
    return "libx264";
}

void RecorderManager::markCpuEncoderFallback() {
    std::string setting = Mod::get()->getSettingValue<std::string>("video-encoder");
    std::lock_guard lock(m_probeMutex);
    if (setting == "Auto (GPU)") {
        m_probedAutoEncoder = "libx264";
    } else if (setting != "libx264") {
        m_fallbackSetting = setting;
        m_encoderFallback.store(true, std::memory_order_relaxed);
    }
}

std::string RecorderManager::getActiveEncoderTag() const {
    std::string enc = "CPU:x264";
    if (m_resolvedEncoder == "h264_nvenc") enc = "NVENC";
    else if (m_resolvedEncoder == "hevc_nvenc") enc = "NVENC-HEVC";
    else if (m_resolvedEncoder == "h264_amf") enc = "AMF";
    else if (m_resolvedEncoder == "hevc_amf") enc = "AMF-HEVC";
    else if (m_resolvedEncoder == "h264_qsv") enc = "QSV";
    return m_nv12Pipeline.load() ? (enc + " NV12") : enc;
}

std::vector<uint8_t> RecorderManager::acquireFrameBuffer(size_t byteSize) {
    std::lock_guard lock(m_poolMutex);
    while (!m_framePool.empty()) {
        auto buf = std::move(m_framePool.back());
        m_framePool.pop_back();
        if (buf.size() == byteSize) return buf;
        // Size changed (resolution/FPS pipeline switch): drop stale buffers so old-sized frames don't stay resident.
        std::vector<std::vector<uint8_t>>().swap(m_framePool);
        break;
    }
    return std::vector<uint8_t>(byteSize);
}

void RecorderManager::releaseFrameBuffer(std::vector<uint8_t>&& buf) {
    if (buf.empty()) return;
    std::lock_guard lock(m_poolMutex);
    // Keep pool ultra-lean (max 2 raw frames of the current size) to minimize working-set RAM.
    if (!m_framePool.empty() && m_framePool.front().size() != buf.size()) {
        std::vector<std::vector<uint8_t>>().swap(m_framePool);
    }
    if (m_framePool.size() < 2) {
        m_framePool.push_back(std::move(buf));
    }
}

std::string RecorderManager::buildFFmpegCommand(
    std::filesystem::path const& outFile, const char* pipeVid, const char* pipeGame, const char* pipeMic, bool replayToStdout, std::string const& vEncoder,
    std::vector<std::pair<std::string, std::string>> const& extras
) {
    auto mod = Mod::get();
    auto ffmpegPath = resolveFFmpegPath();
    int videoBitrate = std::clamp(static_cast<int>(mod->getSettingValue<int64_t>("video-bitrate-mbps")), 2, 80);
    int audioBitrate = std::clamp(static_cast<int>(mod->getSettingValue<int64_t>("audio-bitrate-kbps")), 96, 320);
    std::string rateControl = mod->getSettingValue<std::string>("rate-control");
    bool useCQP = (rateControl != "Constant Bitrate (CBR)");
    std::string aEncoder = mod->getSettingValue<std::string>("audio-encoder");
    std::string quality = mod->getSettingValue<std::string>("quality-preset");
    std::string resolution = mod->getSettingValue<std::string>("resolution");
    std::string container = mod->getSettingValue<std::string>("container-format");
    std::string tracksMode = mod->getSettingValue<std::string>("audio-tracks");
    int gameSampleRate = AudioCapture::get().getGameSampleRate();

    // Size of the frames sent to FFmpeg (already shrunk when the video card does the downscale)
    int capW = m_gpuScale ? m_outWidth : m_srcWidth;
    int capH = m_gpuScale ? m_outHeight : m_srcHeight;

    std::string vfFilter = "vflip";
    if (resolution == "1920x1080") vfFilter += ",scale=1920:1080:flags=bilinear:out_color_matrix=bt709:out_range=tv";
    else if (resolution == "1280x720") vfFilter += ",scale=1280:720:flags=bilinear:out_color_matrix=bt709:out_range=tv";
    else if (resolution == "852x480" || resolution == "854x480") vfFilter += ",scale=852:480:flags=bilinear:out_color_matrix=bt709:out_range=tv";
    else vfFilter += ",scale=in_w:in_h:flags=bilinear:out_color_matrix=bt709:out_range=tv";

    // Keyframe every 1 second so Replay Buffer cuts cleanly at 1s boundaries
    std::string gopArg = std::format("-g {}", m_fps);
    int cqVal = (quality == "Quality") ? 20 : ((quality == "Balanced") ? 22 : 24);

    const char* gpuPixFmt = m_nv12Pipeline.load() ? "nv12" : "yuv420p";
    std::string vArgs;
    if (vEncoder == "h264_amf" || vEncoder == "hevc_amf") {
        std::string amfQ = (quality == "Quality") ? "quality" : ((quality == "Balanced") ? "balanced" : "speed");
        if (useCQP) {
            vArgs = std::format("-c:v {} -quality {} -rc cqp -qp_i {} -qp_p {} {} -pix_fmt {}", vEncoder, amfQ, cqVal, cqVal, gopArg, gpuPixFmt);
        } else {
            vArgs = std::format("-c:v {} -quality {} -rc cbr -b:v {}M {} -pix_fmt {}", vEncoder, amfQ, videoBitrate, gopArg, gpuPixFmt);
        }
    } else if (vEncoder == "h264_nvenc" || vEncoder == "hevc_nvenc") {
        std::string nvP = (quality == "Quality") ? "p5" : ((quality == "Balanced") ? "p3" : "p1");
        if (useCQP) {
            vArgs = std::format("-c:v {} -preset {} -rc vbr -cq {} -b:v 0 -maxrate {}M -bufsize {}M {} -pix_fmt {}", vEncoder, nvP, cqVal, videoBitrate, videoBitrate * 2, gopArg, gpuPixFmt);
        } else {
            vArgs = std::format("-c:v {} -preset {} -rc cbr -b:v {}M {} -pix_fmt {}", vEncoder, nvP, videoBitrate, gopArg, gpuPixFmt);
        }
    } else if (vEncoder == "h264_qsv") {
        std::string qsvP = (quality == "Quality") ? "medium" : ((quality == "Balanced") ? "faster" : "veryfast");
        if (useCQP) {
            vArgs = std::format("-c:v h264_qsv -preset {} -global_quality {} -maxrate {}M -bufsize {}M {} -pix_fmt {}", qsvP, cqVal, videoBitrate, videoBitrate * 2, gopArg, gpuPixFmt);
        } else {
            vArgs = std::format("-c:v h264_qsv -preset {} -b:v {}M {} -pix_fmt {}", qsvP, videoBitrate, gopArg, gpuPixFmt);
        }
    } else {
        std::string x264P = (quality == "Quality") ? "veryfast" : ((quality == "Balanced") ? "superfast" : "ultrafast");
        // Cap CPU threads to 2 so Geometry Dash always keeps full CPU headroom
        if (useCQP) {
            vArgs = std::format("-c:v libx264 -preset {} -tune zerolatency -threads 2 -crf {} -maxrate {}M -bufsize {}M {} -pix_fmt yuv420p", x264P, cqVal, videoBitrate, videoBitrate * 2, gopArg);
        } else {
            vArgs = std::format("-c:v libx264 -preset {} -tune zerolatency -threads 2 -b:v {}M {} -pix_fmt yuv420p", x264P, videoBitrate, gopArg);
        }
    }

    int micOffsetMs = SettingsCache::get().micSyncOffsetMs.load(std::memory_order_relaxed);
    std::string micFilter = "aresample=48000:async=1:first_pts=0";
    if (micOffsetMs < 0) {
        // Negative offset: trim initial mic lag so clicks shift earlier to match gameplay
        double trimSec = static_cast<double>(-micOffsetMs) / 1000.0;
        micFilter = std::format("atrim=start={:.3f},asetpts=PTS-STARTPTS,aresample=48000:async=1:first_pts=0", trimSec);
    } else if (micOffsetMs > 0) {
        // Positive offset: delay mic slightly if clicks arrive early
        micFilter = std::format("adelay={}|{},aresample=48000:async=1:first_pts=0", micOffsetMs, micOffsetMs);
    }

    // Skip the CPU BGRA->YUV conversion: only the (free) vflip stays and the video card converts the color.
    bool nvenc = vEncoder == "h264_nvenc" || vEncoder == "hevc_nvenc";
    bool amf = vEncoder == "h264_amf" || vEncoder == "hevc_amf";
    bool nativeSize = resolution != "1920x1080" && resolution != "1280x720" && resolution != "852x480" && resolution != "854x480";
    m_usedFastColor = (nvenc || amf) && (nativeSize || m_gpuScale) && !m_nv12Pipeline.load() && !m_fastColorFailed.load() &&
                      mod->getSettingValue<bool>("fast-color-path");
    char const* colorSpace = "bt709";
    if (m_usedFastColor) {
        vfFilter = "vflip";
        size_t at = vArgs.rfind("-pix_fmt ");
        if (at != std::string::npos) vArgs = vArgs.substr(0, at) + "-pix_fmt bgra";
        colorSpace = "smpte170m"; // the encoder converts RGB with the BT.601 matrix
    }

    // Optional per-application tracks: inputs 3.. (each has its own pipe). With none, the command is identical to before.
    std::string extraInputArgs;
    std::string extraFilters, extraMixLabels, extraMaps, extraMeta;
    const std::string aresample = "aresample=48000:async=1:first_pts=0";
    for (size_t k = 0; k < extras.size(); ++k) {
        extraInputArgs += std::format("-f f32le -ar 48000 -ac 2 -i \"{}\" ", extras[k].first);
        extraFilters += std::format(";[{}:a]{}[e{}]", 3 + k, aresample, k);
        extraMixLabels += std::format("[e{}]", k);
        extraMaps += std::format(" -map \"[e{}]\"", k);
        extraMeta += std::format(" -metadata:s:a:{} title=\"{}\"", 2 + k, extras[k].second);
    }

    std::string audioMapArgs;
    if (tracksMode == "1 Track (Mixed)") {
        audioMapArgs = std::format(
            "-filter_complex \"[1:a]{}[g];[2:a]{}[m]{};[g][m]{}amix=inputs={}:duration={}:normalize=0[aout]\" -map 0:v -map \"[aout]\" -c:a {} -b:a {}k",
            aresample, micFilter, extraFilters, extraMixLabels, 2 + extras.size(), extras.empty() ? "shortest" : "longest", aEncoder, audioBitrate
        );
    } else {
        audioMapArgs = std::format(
            "-filter_complex \"[1:a]{}[a1];[2:a]{}[a2]{}\" -map 0:v -map \"[a1]\" -map \"[a2]\"{} -c:a {} -b:a {}k -metadata:s:a:0 title=\"Game Audio\" -metadata:s:a:1 title=\"Microphone\"{}",
            aresample, micFilter, extraFilters, extraMaps, aEncoder, audioBitrate, extraMeta
        );
    }

    std::string hevcTag = ((vEncoder == "hevc_nvenc" || vEncoder == "hevc_amf") && container == "mp4") ? "-tag:v hvc1 " : "";
    std::string outputTarget;
    if (replayToStdout) {
        outputTarget = "-f mpegts -muxdelay 0 -muxpreload 0 -flush_packets 1 -mpegts_flags +resend_headers pipe:1";
    } else {
        // Fragmented MP4 is crash-safe AND avoids multi-minute +faststart rewrites at session end
        std::string extraOut = (container == "mp4") ? (hevcTag + "-movflags +frag_keyframe+empty_moov+default_base_moof") : "";
        outputTarget = std::format("{} \"{}\"", extraOut, srPathUtf8(outFile));
    }

    if (m_nv12Pipeline.load()) {
        // Direct GPU-converted NV12 stream: 62.5% less RAM/PCIe + zero CPU vflip, scaling, or swscale!
        return std::format(
            "\"{}\" -y -loglevel error -fflags nobuffer -flags low_delay -probesize 32 -analyzeduration 0 "
            "-f rawvideo -pix_fmt nv12 -s {}x{} -r {} -i \"{}\" "
            "-f f32le -ar {} -ac 2 -i \"{}\" "
            "-f f32le -ar 48000 -ac 2 -i \"{}\" "
            "{}"
            "-color_primaries bt709 -color_trc bt709 -colorspace bt709 -color_range tv {} {} {}",
            srPathUtf8(ffmpegPath), m_outWidth, m_outHeight, m_fps, pipeVid,
            gameSampleRate, pipeGame, pipeMic, extraInputArgs, vArgs, audioMapArgs, outputTarget
        );
    }

    return std::format(
        "\"{}\" -y -loglevel error -fflags nobuffer -flags low_delay -probesize 32 -analyzeduration 0 "
        "-f rawvideo -pix_fmt bgra -s {}x{} -r {} -i \"{}\" "
        "-f f32le -ar {} -ac 2 -i \"{}\" "
        "-f f32le -ar 48000 -ac 2 -i \"{}\" "
            "{}"
        "-vf \"{}\" -color_primaries bt709 -color_trc bt709 -colorspace {} -color_range tv {} {} {}",
        srPathUtf8(ffmpegPath), capW, capH, m_fps, pipeVid,
        gameSampleRate, pipeGame, pipeMic, extraInputArgs, vfFilter, colorSpace, vArgs, audioMapArgs, outputTarget
    );
}

bool RecorderManager::launchFFmpegAndPipes(std::filesystem::path const& outFile, bool replayToStdout, std::string const& encoderOverride) {
    // New session id: stale main-thread callbacks from a previous session compare against it and bail out.
    const uint64_t tok = m_sessionToken.fetch_add(1, std::memory_order_acq_rel) + 1;
    DWORD frameBytes = m_nv12Pipeline.load() ? static_cast<DWORD>(m_outWidth * m_outHeight * 3 / 2)
        : static_cast<DWORD>((m_gpuScale ? m_outWidth * m_outHeight : m_srcWidth * m_srcHeight) * 4);
    static std::atomic<uint64_t> s_pipeSessionId{0};
    uint64_t sid = ++s_pipeSessionId;
    DWORD pid = GetCurrentProcessId();
    std::string pipeVidStr = std::format(R"(\\.\pipe\gd_shadowrec_vid_{}_{})", pid, sid);
    std::string pipeGameStr = std::format(R"(\\.\pipe\gd_shadowrec_game_{}_{})", pid, sid);
    std::string pipeMicStr = std::format(R"(\\.\pipe\gd_shadowrec_mic_{}_{})", pid, sid);
    std::wstring pipeVidName = srUtf8ToWide(pipeVidStr);
    std::wstring pipeGameName = srUtf8ToWide(pipeGameStr);
    std::wstring pipeMicName = srUtf8ToWide(pipeMicStr);

    // Lean pipe buffers + reject remote clients for local-only security
    DWORD pipeMode = PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS;
    m_hPipeVideo = CreateNamedPipeW(pipeVidName.c_str(), PIPE_ACCESS_OUTBOUND, pipeMode, 1, frameBytes, 0, 0, nullptr);
    m_hPipeGameAudio = CreateNamedPipeW(pipeGameName.c_str(), PIPE_ACCESS_OUTBOUND, pipeMode, 1, 65536, 0, 0, nullptr);
    m_hPipeMicAudio = CreateNamedPipeW(pipeMicName.c_str(), PIPE_ACCESS_OUTBOUND, pipeMode, 1, 65536, 0, 0, nullptr);

    if (m_hPipeVideo == INVALID_HANDLE_VALUE || m_hPipeGameAudio == INVALID_HANDLE_VALUE || m_hPipeMicAudio == INVALID_HANDLE_VALUE) {
        cleanupHandles();
        return false;
    }

    // Optional per-application audio tracks. Disabled tracks cost nothing: no pipe, no ring, no threads, no FFmpeg input.
    std::vector<std::pair<std::string, std::string>> extraDefs; // (pipe name, track title)
    for (int i = 0; i < kMaxExtraTracks; ++i) m_extraActive[i] = false;
    {
        auto mod = Mod::get();
        bool wantedButUnsupported = false;
        bool enabledWithoutApp = false;
        for (int i = 0; i < kMaxExtraTracks; ++i) {
            std::string key = std::format("extra{}-", i + 1);
            if (m_skipExtras.load() || !mod->getSettingValue<bool>(key + "enabled")) continue;
            std::string exe = mod->getSettingValue<std::string>(key + "process");
            while (!exe.empty() && (exe.back() == ' ' || exe.back() == '\t')) exe.pop_back();
            while (!exe.empty() && (exe.front() == ' ' || exe.front() == '\t')) exe.erase(exe.begin());
            exe = ExtraAudioTrack::exeFileName(exe);
            if (exe.empty()) { enabledWithoutApp = true; log::warn("Extra Track {} is enabled but has no application set", i + 1); continue; }
            if (!ExtraAudioTrack::isSupported()) { wantedButUnsupported = true; continue; }
            std::string pipeName = std::format(R"(\\.\pipe\gd_shadowrec_x{}_{}_{})", i, pid, sid);
            HANDLE h = CreateNamedPipeW(srUtf8ToWide(pipeName).c_str(), PIPE_ACCESS_OUTBOUND, pipeMode, 1, 65536, 0, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) continue;
            std::string title = mod->getSettingValue<std::string>(key + "name");
            if (title.empty()) {
                title = exe;
                if (title.size() > 4 && _stricmp(title.c_str() + title.size() - 4, ".exe") == 0) title.resize(title.size() - 4);
            }
            // Keep the metadata title safe inside the FFmpeg command line
            title.erase(std::remove_if(title.begin(), title.end(), [](char c) { return c == '"' || c == '\\' || c == '%' || static_cast<unsigned char>(c) < 32; }), title.end());
            if (title.size() > 48) title.resize(48);
            if (title.empty()) title = std::format("Track {}", i + 3);
            m_hPipeExtra[i] = h;
            m_extraTracks[i].configure(exe, title);
            m_extraActive[i] = true;
            extraDefs.emplace_back(pipeName, title);
        }
        if (enabledWithoutApp) {
            Loader::get()->queueInMainThread([]() {
                Notification::create(
                    Localization::isSpanish()
                        ? "Pista extra activada pero sin aplicacion: escribi el .exe (ej. Discord.exe) en los ajustes"
                        : "Extra track enabled but no application set: type the .exe (e.g. Discord.exe) in the settings",
                    NotificationIcon::Warning
                )->show();
            });
        }
        log::info("ShadowRec extra tracks: {} active, per-app capture supported: {}", extraDefs.size(), ExtraAudioTrack::isSupported());
        for (auto const& d : extraDefs) log::info("ShadowRec extra track pipe={} title={}", d.first, d.second);
        if (wantedButUnsupported) {
            static std::atomic<bool> s_warned{false};
            if (!s_warned.exchange(true)) {
                Loader::get()->queueInMainThread([]() {
                    Notification::create(
                        Localization::isSpanish()
                            ? "Las pistas por aplicacion requieren Windows 10 2004 o superior. Se grabara sin ellas."
                            : "Per-application tracks need Windows 10 2004 or newer. Recording without them.",
                        NotificationIcon::Warning
                    )->show();
                });
            }
        }
    }
    // Remember that this session's FFmpeg command included extra inputs even if one failed to start,
    // so a later FFmpeg failure can retry without extras instead of giving up.
    m_sessionHadExtras = !extraDefs.empty();

    HANDLE hStdoutWrite = INVALID_HANDLE_VALUE;
    HANDLE hNul = INVALID_HANDLE_VALUE;
    HANDLE hErrLog = INVALID_HANDLE_VALUE;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

    hNul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    auto saveDir = getSaveDir();
    auto errLogPath = saveDir / "ffmpeg_last.log";
    auto prevLogPath = saveDir / "ffmpeg_prev.log";
    {
        std::error_code logEc;
        if (std::filesystem::exists(errLogPath, logEc)) {
            std::filesystem::rename(errLogPath, prevLogPath, logEc);
        }
    }
    hErrLog = CreateFileW(errLogPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (replayToStdout) {
        if (!CreatePipe(&m_hStdoutRead, &hStdoutWrite, &sa, 512 * 1024)) {
            if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
            if (hErrLog != INVALID_HANDLE_VALUE) CloseHandle(hErrLog);
            cleanupHandles();
            return false;
        }
        SetHandleInformation(m_hStdoutRead, HANDLE_FLAG_INHERIT, 0);
        si.hStdOutput = hStdoutWrite;
    } else {
        si.hStdOutput = (hNul != INVALID_HANDLE_VALUE) ? hNul : GetStdHandle(STD_OUTPUT_HANDLE);
    }
    si.hStdError = (hErrLog != INVALID_HANDLE_VALUE) ? hErrLog : ((hNul != INVALID_HANDLE_VALUE) ? hNul : GetStdHandle(STD_ERROR_HANDLE));
    si.hStdInput = (hNul != INVALID_HANDLE_VALUE) ? hNul : GetStdHandle(STD_INPUT_HANDLE);
    BOOL inheritHandles = TRUE;

    m_resolvedEncoder = encoderOverride.empty() ? resolveVideoEncoder() : encoderOverride;
    std::string cmd = buildFFmpegCommand(outFile, pipeVidStr.c_str(), pipeGameStr.c_str(), pipeMicStr.c_str(), replayToStdout, m_resolvedEncoder, extraDefs);
    std::wstring wcmd = srUtf8ToWide(cmd);
    ZeroMemory(&m_ffmpegProc, sizeof(m_ffmpegProc));
    m_ffmpegFailed.store(false, std::memory_order_relaxed);

    std::string prioSetting = Mod::get()->getSettingValue<std::string>("ffmpeg-priority");
    DWORD prioFlags = (prioSetting == "Normal") ? NORMAL_PRIORITY_CLASS : BELOW_NORMAL_PRIORITY_CLASS;
    BOOL ok = CreateProcessW(
        nullptr, wcmd.data(), nullptr, nullptr, inheritHandles,
        CREATE_NO_WINDOW | prioFlags,
        nullptr, nullptr, &si, &m_ffmpegProc
    );
    if (hStdoutWrite != INVALID_HANDLE_VALUE) CloseHandle(hStdoutWrite);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
    if (hErrLog != INVALID_HANDLE_VALUE) CloseHandle(hErrLog);

    if (!ok) {
        cleanupHandles();
        promptDownloadFFmpegIfMissing();
        return false;
    }

    // Attach FFmpeg to a Win32 Job Object so if GD crashes hard, FFmpeg never becomes a zombie process
    if (!m_hJobObject) {
        m_hJobObject = CreateJobObjectW(nullptr, nullptr);
        if (m_hJobObject) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
            jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(m_hJobObject, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
        }
    }
    if (m_hJobObject && m_ffmpegProc.hProcess) {
        AssignProcessToJobObject(m_hJobObject, m_ffmpegProc.hProcess);
    }

    // (GPU->CPU encoder fallback is handled asynchronously by the writer/watchdog threads: no blocking wait on the render thread)
    m_stopThreads.store(false);
    m_writerRunning.store(true, std::memory_order_release);
    m_videoThread = std::thread(&RecorderManager::videoWriterLoop, this, tok);
    m_gameAudioThread = std::thread(&RecorderManager::gameAudioWriterLoop, this);
    m_micAudioThread = std::thread(&RecorderManager::micAudioWriterLoop, this);
    for (int i = 0; i < kMaxExtraTracks; ++i) {
        if (!m_extraActive[i]) continue;
        m_extraTracks[i].setVolumeSource(&SettingsCache::get().extraVolume[i]);
        if (!m_extraTracks[i].start(m_hPipeExtra[i], &m_firstVideoFrameSent, &m_minimizedPaused)) {
            // Close the pipe so FFmpeg sees EOF on this input instead of waiting for data forever
            CloseHandle(m_hPipeExtra[i]);
            m_hPipeExtra[i] = INVALID_HANDLE_VALUE;
            m_extraActive[i] = false;
        }
    }
    if (replayToStdout) {
        m_replayReaderThread = std::thread(&RecorderManager::replayStdoutReaderLoop, this);
    }
    if (m_watchdogThread.joinable()) m_watchdogThread.join();
    m_watchdogThread = std::thread(&RecorderManager::ffmpegWatchdogLoop, this, tok);
    return true;
}

bool RecorderManager::startSession(std::string const& sessionName, int srcWidth, int srcHeight) {
    if (m_active.load()) stopSession(false);
    auto mod = Mod::get();
    if (!mod->getSettingValue<bool>("enabled")) return false;

    if (!isFFmpegAvailable()) {
        promptDownloadFFmpegIfMissing();
        return false;
    }

    SettingsCache::get().initListeners();
    AudioCapture::get().init();
    if (mod->getSettingValue<bool>("record-mic")) {
        AudioCapture::get().ensureMicrophoneReady();
    }

    int srcW = srcWidth & ~3;
    int srcH = srcHeight & ~1;
    if (srcW <= 0 || srcH <= 0) { AudioCapture::get().clearMicWanted(); return false; }
    m_srcWidth = srcW;
    m_srcHeight = srcH;

    std::string res = mod->getSettingValue<std::string>("resolution");
    if (res == "1920x1080") { m_outWidth = 1920; m_outHeight = 1080; }
    else if (res == "1280x720") { m_outWidth = 1280; m_outHeight = 720; }
    else if (res == "852x480" || res == "854x480") { m_outWidth = 852; m_outHeight = 480; }
    else { m_outWidth = m_srcWidth; m_outHeight = m_srcHeight; }

    // Ensure output dimensions are valid for NV12 (width multiple of 4, height even)
    m_outWidth &= ~3;
    m_outHeight &= ~1;
    if (m_outWidth <= 0 || m_outHeight <= 0) { AudioCapture::get().clearMicWanted(); return false; }

    // Auto-enable GPU NV12 pipeline if GL >= 3.0 + shader + FBO probe passes; safe BGRA fallback otherwise.
    // If an actual-size NV12 FBO failed earlier this run, stay on the safe BGRA path until GD restarts.
    bool useNv12 = !m_nv12RuntimeFailed.load(std::memory_order_relaxed) && VideoCapture::get().ensureGpuNv12Ready();
    m_nv12Pipeline.store(useNv12);
    m_gpuScale = !useNv12 && !m_gpuScaleRuntimeFailed.load(std::memory_order_relaxed) &&
                 mod->getSettingValue<bool>("gpu-downscale") &&
                 VideoCapture::get().canGpuScale(m_srcWidth, m_srcHeight, m_outWidth, m_outHeight);

    // Allocate fixed lock-free SPSC audio ring buffers (zero mutexes & zero mallocs during gameplay)
    m_gameAudioRing.allocate();
    m_micAudioRing.allocate();
    if (!m_hGameAudioEvent) m_hGameAudioEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_hMicAudioEvent) m_hMicAudioEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (m_hGameAudioEvent) ResetEvent(m_hGameAudioEvent);
    if (m_hMicAudioEvent) ResetEvent(m_hMicAudioEvent);

    m_firstVideoFrameSent.store(false, std::memory_order_release);
    m_droppedFrames.store(0, std::memory_order_relaxed);
    m_paddedFrames.store(0, std::memory_order_relaxed);
    m_audioDrops.store(0, std::memory_order_relaxed);
    m_capturedFrames.store(0, std::memory_order_relaxed);
    m_sessionStartTime = std::chrono::steady_clock::now();
    {
        std::lock_guard lock(m_chaptersMutex);
        m_chapters.clear();
    }
    m_currentSessionName = sessionName;
    m_fps = static_cast<int>(mod->getSettingValue<int64_t>("fps"));
    bool replayMode = mod->getSettingValue<bool>("replay-buffer-mode");
    m_isReplayBuffer.store(replayMode);

    if (replayMode) {
        {
            std::lock_guard lock(m_replayMutex);
            m_ringMeta.clear();
            m_ringReadPos = 0;
            m_ringWritePos = 0;
            ++m_ringGen;
            if (m_ringBuf.empty()) {
                // Pre-size the ring buffer once with the same estimate shown in the popup and docs.
                int secs = std::clamp(static_cast<int>(mod->getSettingValue<int64_t>("replay-seconds")), 10, 300);
                double effectiveMbps = shadowrec::currentReplayEffectiveMbps();
                MEMORYSTATUSEX ms{};
                ms.dwLength = sizeof(ms);
                uint64_t availPhys = GlobalMemoryStatusEx(&ms) ? ms.ullAvailPhys : 0;
                size_t estBytes = shadowrec::replayPreallocBytes(effectiveMbps, secs, availPhys);
                try {
                    m_ringBuf.resize(estBytes);
                } catch (std::bad_alloc const&) {
                    try {
                        m_ringBuf.resize(shadowrec::kMinReplayRingBytes);
                    } catch (std::bad_alloc const&) {
                        m_ringBuf.clear();
                    }
                }
            }
        }
        // Active BEFORE launch: if FFmpeg dies instantly the watchdog/writer still see an active session and clean up.
        m_active.store(true);
        if (!launchFFmpegAndPipes({}, true)) { m_active.store(false); AudioCapture::get().clearMicWanted(); return false; }
        return true;
    }

    {
        std::error_code spEc;
        auto outDirCheck = getResolvedOutputDir();
        auto spInfo = std::filesystem::space(outDirCheck, spEc);
        if (!spEc && spInfo.available < 500ULL * 1024ULL * 1024ULL) {
            AudioCapture::get().stopMicrophone();
            Loader::get()->queueInMainThread([]() {
                Notification::create(
                    Localization::isSpanish()
                        ? "Poco espacio en disco (<500 MB)! Libera espacio para grabar."
                        : "Low disk space (<500 MB)! Free up space before recording.",
                    NotificationIcon::Error
                )->show();
            });
            AudioCapture::get().clearMicWanted();
            return false;
        }
    }
    std::string ext = mod->getSettingValue<std::string>("container-format");
    auto startTs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    m_tempFile = getResolvedOutputDir() / std::format(".temp_rec_{}.{}", startTs, ext);
    { static std::atomic<bool> s_ffmetaCleaned{false}; if (!s_ffmetaCleaned.exchange(true)) std::thread([d = getResolvedOutputDir()]() { cleanupOrphanFfmeta(d); }).detach(); }
    m_active.store(true);
    if (!launchFFmpegAndPipes(m_tempFile, false)) { m_active.store(false); AudioCapture::get().clearMicWanted(); return false; }
    return true;
}

void RecorderManager::schedulePipelineRestart(std::string const& warnEs, std::string const& warnEn) {
    if (!m_active.load(std::memory_order_acquire)) return;
    if (m_ffmpegFailed.exchange(true)) return; // one restart per failure
    Loader::get()->queueInMainThread([this, warnEs, warnEn]() {
        if (!m_active.load(std::memory_order_acquire)) return;
        bool wasRep = m_isReplayBuffer.load();
        std::string sessName = m_currentSessionName;
        int w = m_srcWidth, h = m_srcHeight;
        stopSession(!wasRep, "Interrupted");
        VideoCapture::get().reset();
        startSession(sessName, w, h);
        Notification::create(Localization::isSpanish() ? warnEs : warnEn, NotificationIcon::Warning)->show();
    });
}

void RecorderManager::reportGpuNv12RuntimeFailure() {
    if (m_nv12RuntimeFailed.exchange(true)) return;
    schedulePipelineRestart(
        "GPU NV12 fallo en tamano real: reiniciando con el metodo seguro BGRA",
        "GPU NV12 failed at real size: restarting with safe BGRA"
    );
}

void RecorderManager::reportGpuScaleRuntimeFailure() {
    if (m_gpuScaleRuntimeFailed.exchange(true)) return;
    schedulePipelineRestart(
        "Escalado en GPU fallo: reiniciando sin el (CPU/FFmpeg escala)",
        "GPU downscale failed: restarting without it (CPU/FFmpeg scales)"
    );
}

void RecorderManager::handleWindowResize(int newW, int newH) {
    if (newW < 64 || newH < 64 || (newW == m_srcWidth && newH == m_srcHeight)) return;
    m_pendingResizeW.store(newW, std::memory_order_relaxed);
    m_pendingResizeH.store(newH, std::memory_order_relaxed);
    m_lastResizeReqMs.store(GetTickCount64(), std::memory_order_relaxed);

    if (m_resizePending.exchange(true)) return;
    if (m_resizeThread.joinable()) m_resizeThread.join(); // previous debounce already ended (resizePending was cleared after it)
    std::string sessionCopy = m_currentSessionName;
    // Debounce 400ms so dragging window border doesn't spam FFmpeg restarts, and ALWAYS preserve footage!
    m_resizeThread = std::thread([this, sessionCopy]() {
        while (true) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            uint64_t elapsed = GetTickCount64() - m_lastResizeReqMs.load(std::memory_order_relaxed);
            if (elapsed >= 400) break;
        }
        int finalW = m_pendingResizeW.load(std::memory_order_relaxed);
        int finalH = m_pendingResizeH.load(std::memory_order_relaxed);
        Loader::get()->queueInMainThread([this, sessionCopy, finalW, finalH]() {
            if (m_active.load() && (finalW != m_srcWidth || finalH != m_srcHeight)) {
                stopSession(!m_isReplayBuffer.load(), "Part");
                VideoCapture::get().reset();
                startSession(sessionCopy, finalW, finalH);
            }
            m_resizePending.store(false);
        });
    });
}

void RecorderManager::stopSession(bool keepRecording, std::string const& suffixTag) {
    if (!m_active.exchange(false)) return;
    // The session is over: let the 30 s idle timer release the microphone unless a new
    // session requests it first (the idle stop re-checks this flag under the mic lock).
    AudioCapture::get().clearMicWanted();

    bool wasReplay = m_isReplayBuffer.load();
    if (wasReplay && keepRecording) {
        // Snapshot in the worker even when stopping: the copy overlaps with the writer joins below
        // instead of pausing the main thread for the whole ring size, and we wait for the in-flight
        // copy before the ring buffer is released.
        saveReplayBuffer(suffixTag.empty() ? "Replay" : suffixTag, true);
    }

    m_stopThreads.store(true);
    m_videoCv.notify_all(); if (m_hGameAudioEvent) SetEvent(m_hGameAudioEvent); if (m_hMicAudioEvent) SetEvent(m_hMicAudioEvent);

    auto joinThreadSafely = [&](std::thread& th, HANDLE pipeHandle, DWORD graceMs = 0) {
        if (!th.joinable()) return;
        HANDLE hTh = reinterpret_cast<HANDLE>(th.native_handle());
        // Grace period: let the writer drain its queue (last frames / end screen) before cancelling any I/O.
        if (graceMs > 0 && WaitForSingleObject(hTh, graceMs) == WAIT_OBJECT_0) { th.join(); return; }
        for (int attempt = 0; attempt < 40; ++attempt) {
            if (pipeHandle != INVALID_HANDLE_VALUE) CancelIoEx(pipeHandle, nullptr);
            CancelSynchronousIo(hTh);
            if (WaitForSingleObject(hTh, 50) == WAIT_OBJECT_0) break;
        }
        if (WaitForSingleObject(hTh, 0) != WAIT_OBJECT_0 && m_ffmpegProc.hProcess) {
            TerminateProcess(m_ffmpegProc.hProcess, 1);
            for (int attempt = 0; attempt < 20; ++attempt) {
                if (pipeHandle != INVALID_HANDLE_VALUE) CancelIoEx(pipeHandle, nullptr);
                CancelSynchronousIo(hTh);
                if (WaitForSingleObject(hTh, 50) == WAIT_OBJECT_0) break;
            }
        }
        th.join();
    };

    joinThreadSafely(m_videoThread, m_hPipeVideo, 800);
    m_writerRunning.store(false, std::memory_order_release);
    joinThreadSafely(m_gameAudioThread, m_hPipeGameAudio, 300);
    joinThreadSafely(m_micAudioThread, m_hPipeMicAudio, 300);
    for (int i = 0; i < kMaxExtraTracks; ++i) {
        if (!m_extraActive[i]) continue;
        auto const& t = m_extraTracks[i];
        geode::log::info("ShadowRec extra track {}: peak {:.4f}, error stage {}, code {:08X}",
                         i + 1, t.sessionPeak(), t.errorStage(), t.errorCode());
        if (t.sessionPeak() <= 0.0001f) {
            Notification::create(
                Localization::isSpanish()
                    ? std::format("Pista extra {}: no se capturo sonido (etapa {}, {:08X})", i + 1, t.errorStage(), t.errorCode())
                    : std::format("Extra track {}: no sound captured (stage {}, {:08X})", i + 1, t.errorStage(), t.errorCode()),
                NotificationIcon::Warning
            )->show();
        }
        m_extraTracks[i].stop();
    }

    // Close input pipes first so FFmpeg receives EOF and closes stdout cleanly
    if (m_hPipeVideo != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeVideo); m_hPipeVideo = INVALID_HANDLE_VALUE; }
    if (m_hPipeGameAudio != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeGameAudio); m_hPipeGameAudio = INVALID_HANDLE_VALUE; }
    if (m_hPipeMicAudio != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeMicAudio); m_hPipeMicAudio = INVALID_HANDLE_VALUE; }

    for (int i = 0; i < kMaxExtraTracks; ++i) { if (m_hPipeExtra[i] != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeExtra[i]); m_hPipeExtra[i] = INVALID_HANDLE_VALUE; } m_extraActive[i] = false; }
    {
        std::lock_guard lock(m_videoMutex);
        for (auto& j : m_videoQueue) {
            if (j.pboIndex >= 0) VideoCapture::get().releasePersistentPbo(j.pboIndex);
        }
        m_videoQueue.clear();
    }

    joinThreadSafely(m_replayReaderThread, m_hStdoutRead);
    if (m_watchdogThread.joinable()) m_watchdogThread.join();
    cleanupHandles();

    // Let any in-flight async replay snapshot finish copying before the ring is released
    for (int i = 0; i < 1000 && m_snapshotsInFlight.load(std::memory_order_acquire) > 0; ++i) Sleep(1);
    m_gameAudioRing.release();
    m_micAudioRing.release();
    { std::lock_guard lock(m_poolMutex); m_framePool.clear(); m_framePool.shrink_to_fit(); }
    if (wasReplay) {
        std::lock_guard lock(m_replayMutex);
        m_ringMeta.clear();
        m_ringReadPos = 0;
        m_ringWritePos = 0;
        ++m_ringGen;
        m_ringBuf.clear();
        m_ringBuf.shrink_to_fit();
    }

    PROCESS_INFORMATION procCopy = m_ffmpegProc;
    ZeroMemory(&m_ffmpegProc, sizeof(m_ffmpegProc));

    auto tempFileCopy = m_tempFile;
    std::string ext = Mod::get()->getSettingValue<std::string>("container-format");
    std::string safeName = sanitizeFilename(m_currentSessionName);
    std::string tagPart = suffixTag.empty() ? "" : ("_" + sanitizeFilename(suffixTag));
    std::vector<SessionChapter> chaptersCopy;
    {
        std::lock_guard lock(m_chaptersMutex);
        chaptersCopy = std::move(m_chapters);
        m_chapters.clear();
    }
    auto ffmpegPath = resolveFFmpegPath();
    uint64_t totalDrops = getDroppedOrPaddedFrames();
    uint64_t aDrops = m_audioDrops.load(std::memory_order_relaxed);
    bool wantReport = Mod::get()->getSettingValue<bool>("session-report");
    std::string reportHead;
    if (wantReport) {
        double durS = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_sessionStartTime).count();
        reportHead = std::format(
            "GD ShadowRec session report\nmod_version: {}\nencoder: {}\ngpu_nv12: {}\nsource: {}x{}\noutput: {}x{}\nfps: {}\nframes_sent: {}\nvideo_dropped_or_padded_frames: {}\naudio_drops: {}\nduration_seconds: {:.1f}\n",
            Mod::get()->getVersion().toVString(), m_resolvedEncoder, m_nv12Pipeline.load() ? "yes" : "no",
            m_srcWidth, m_srcHeight, m_outWidth, m_outHeight, m_fps, m_capturedFrames.load(std::memory_order_relaxed),
            totalDrops - aDrops, aDrops, durS);
    }

    std::thread([procCopy, tempFileCopy, keepRecording, wasReplay, ext, safeName, tagPart, chaptersCopy = std::move(chaptersCopy), ffmpegPath, totalDrops, aDrops, wantReport, reportHead]() {
        bool ffmpegExitedCleanly = true;
        if (procCopy.hProcess) {
            // Wait up to 2 minutes for huge multi-GB RAW sessions to flush & finalize cleanly
            DWORD waitRes = WaitForSingleObject(procCopy.hProcess, 120000);
            if (waitRes != WAIT_OBJECT_0) {
                ffmpegExitedCleanly = false;
                TerminateProcess(procCopy.hProcess, 1);
                WaitForSingleObject(procCopy.hProcess, 3000);
            }
            CloseHandle(procCopy.hProcess);
            CloseHandle(procCopy.hThread);
        }

        if (wasReplay) return;
        std::error_code ec;
        if (!std::filesystem::exists(tempFileCopy, ec)) return;
        if (!keepRecording) {
            std::filesystem::remove(tempFileCopy, ec);
            return;
        }

        auto ts = formatLocalTimestamp();
        std::string incompleteTag = ffmpegExitedCleanly ? "" : "_Incomplete";
        auto finalPath = tempFileCopy.parent_path() / std::format("{}{}{}_{}.{}", safeName, tagPart, incompleteTag, ts, ext);
        bool savedOk = false;

        // Automatically embed chapter markers for long sessions with >= 1 highlight/death marker
        if (!chaptersCopy.empty() && ffmpegExitedCleanly) {
            auto metaPath = tempFileCopy;
            metaPath += ".ffmeta";
            {
                std::ofstream mf(metaPath, std::ios::binary | std::ios::trunc);
                if (mf.is_open()) {
                    mf << ";FFMETADATA1\n";
                    for (size_t i = 0; i < chaptersCopy.size(); ++i) {
                        int64_t startMs = std::max<int64_t>(0, chaptersCopy[i].timeMs);
                        int64_t endMs = (i + 1 < chaptersCopy.size())
                            ? std::max(startMs + 1000, chaptersCopy[i + 1].timeMs)
                            : (startMs + 1000);
                        std::string cleanTitle = chaptersCopy[i].title;
                        for (char& ch : cleanTitle) {
                            if (ch == '\n' || ch == '\r' || ch == '=' || ch == ';') ch = ' ';
                        }
                        mf << "[CHAPTER]\nTIMEBASE=1/1000\nSTART=" << startMs << "\nEND=" << endMs << "\ntitle=" << cleanTitle << "\n";
                    }
                }
            }

            std::string extraOut = (ext == "mp4") ? "-movflags +faststart" : "";
            std::string cmd = std::format(
                "\"{}\" -y -loglevel error -i \"{}\" -i \"{}\" -map_metadata 1 -map 0 -c copy {} \"{}\"",
                srPathUtf8(ffmpegPath), srPathUtf8(tempFileCopy), srPathUtf8(metaPath), extraOut, srPathUtf8(finalPath)
            );
            std::wstring wcmd = srUtf8ToWide(cmd);
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION pi{};
            if (CreateProcessW(nullptr, wcmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) {
                DWORD remuxWait = WaitForSingleObject(pi.hProcess, 120000);
                if (remuxWait != WAIT_OBJECT_0) {
                    TerminateProcess(pi.hProcess, 1);
                    WaitForSingleObject(pi.hProcess, 3000);
                    std::filesystem::remove(finalPath, ec);
                } else {
                    DWORD exitCode = 1;
                    if (GetExitCodeProcess(pi.hProcess, &exitCode) && exitCode == 0 && std::filesystem::exists(finalPath, ec) && std::filesystem::file_size(finalPath, ec) > 0) {
                        savedOk = true;
                        std::filesystem::remove(tempFileCopy, ec);
                    }
                }
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
            }
            std::filesystem::remove(metaPath, ec);
        }

        if (!savedOk) {
            std::filesystem::rename(tempFileCopy, finalPath, ec);
            savedOk = !ec;
        }

        if (savedOk && wantReport) {
            auto rp = finalPath;
            rp.replace_extension(".report.txt");
            std::ofstream rf(rp, std::ios::binary | std::ios::trunc);
            if (rf.is_open()) rf << reportHead << "ffmpeg_clean_exit: " << (ffmpegExitedCleanly ? "yes" : "no") << "\n";
        }

        if (savedOk) {
            Loader::get()->queueInMainThread([finalPath, totalDrops, aDrops, ffmpegExitedCleanly]() {
                std::string suffix = !ffmpegExitedCleanly
                    ? " [TIMEOUT - INCOMPLETE]"
                    : ((totalDrops == 0) ? " [0 drops - OK]" : std::format(" [{} video drop/pad + {} audio]", totalDrops - aDrops, aDrops));
                Notification::create(
                    Localization::tr("clip_saved") + srPathUtf8(finalPath.filename()) + suffix,
                    (ffmpegExitedCleanly && totalDrops == 0) ? NotificationIcon::Success : NotificationIcon::Warning
                )->show();
                enforceClipsFolderLimitAsync(finalPath.parent_path());
            });
        } else {
            Loader::get()->queueInMainThread([tempFileCopy]() {
                Notification::create(
                    "Save rename failed! Raw file kept at: " + srPathUtf8(tempFileCopy.filename()),
                    NotificationIcon::Error
                )->show();
            });
        }
    }).detach();
}

void RecorderManager::appendToRingBuffer(const uint8_t* data, size_t len) {
    if (!data || len == 0) return;
    size_t used = static_cast<size_t>(m_ringWritePos - m_ringReadPos);
    size_t cap = m_ringBuf.size();
    constexpr size_t kHardMaxRingBytes = shadowrec::kMaxReplayRingBytes; // Never exceed 512 MB for Replay RAM

    if (used + len > cap) {
        // Check system RAM pressure before growing so GD NEVER swaps or OOM-crashes
        bool ramTight = false;
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof(ms);
        if (GlobalMemoryStatusEx(&ms)) {
            if (ms.dwMemoryLoad >= 90 || ms.ullAvailPhys < (512ULL * 1024 * 1024)) {
                ramTight = true;
            }
        }

        size_t minNeeded = used + len;
        size_t newCap = std::max<size_t>(cap == 0 ? (12 * 1024 * 1024) : (cap + cap / 2), minNeeded);
        newCap = ((newCap + (4 * 1024 * 1024 - 1)) / (4 * 1024 * 1024)) * (4 * 1024 * 1024);
        newCap = std::min(newCap, kHardMaxRingBytes);

        bool grew = false;
        if (!ramTight && newCap > cap && newCap <= kHardMaxRingBytes) {
            try {
                RawBuf grown;
                grown.resize(newCap);
                if (used > 0 && cap > 0) {
                    size_t rOff = static_cast<size_t>(m_ringReadPos % cap);
                    size_t firstPart = std::min(used, cap - rOff);
                    std::memcpy(grown.data(), m_ringBuf.data() + rOff, firstPart);
                    if (used > firstPart) {
                        std::memcpy(grown.data() + firstPart, m_ringBuf.data(), used - firstPart);
                    }
                }
                m_ringBuf.swap(grown);
                m_ringReadPos = 0;
                m_ringWritePos = used;
                ++m_ringGen;
                cap = newCap;
                grew = true;
            } catch (std::bad_alloc const&) {
                grew = false;
            }
        }

        // If RAM is tight or at safety cap, evict oldest chunks cleanly to make room instead of crashing
        if (!grew) {
            if (cap == 0 || len > cap) return;
            while (!m_ringMeta.empty() && (static_cast<size_t>(m_ringWritePos - m_ringReadPos) + len > cap)) {
                m_ringReadPos += m_ringMeta.front().length;
                m_ringMeta.pop_front();
            }
            if (static_cast<size_t>(m_ringWritePos - m_ringReadPos) + len > cap) {
                m_ringReadPos = m_ringWritePos;
                m_ringMeta.clear();
            }
        }
    }

    size_t wOff = static_cast<size_t>(m_ringWritePos % cap);
    size_t firstPart = std::min(len, cap - wOff);
    std::memcpy(m_ringBuf.data() + wOff, data, firstPart);
    if (len > firstPart) {
        std::memcpy(m_ringBuf.data(), data + firstPart, len - firstPart);
    }
    m_ringWritePos += len;
}

// Copies the replay ring in 4 MB slices, releasing the mutex between them so FFmpeg's reader never waits
// for the whole buffer. Data appended after the start is not included.
std::chrono::steady_clock::time_point RecorderManager::attemptStart() const {
    // Empty = whole buffer (option off)
    return Mod::get()->getSettingValue<bool>("replay-attempt-only") ? m_attemptStart : std::chrono::steady_clock::time_point{};
}

bool RecorderManager::copyRingSnapshot(std::unique_ptr<uint8_t[]>& out, size_t& outSize, std::chrono::steady_clock::time_point since) {
    constexpr size_t kSlice = 4 * 1024 * 1024;
    for (int attempt = 0; attempt < 3; ++attempt) {
        uint64_t first = 0, end = 0, gen = 0;
        {
            std::lock_guard lock(m_replayMutex);
            first = m_ringReadPos;
            end = m_ringWritePos;
            gen = m_ringGen;
            if (since != std::chrono::steady_clock::time_point{}) {
                // Skip chunks older than the attempt, keeping 2 s of margin so a keyframe precedes its start
                auto const cut = since - std::chrono::seconds(2);
                for (auto const& chunk : m_ringMeta) {
                    if (chunk.timestamp >= cut || first + chunk.length >= end) break;
                    first += chunk.length;
                }
            }
        }
        if (end <= first) return false;
        // Allocate outside the lock so a page-fault storm never stalls the reader
        try {
            out = std::make_unique_for_overwrite<uint8_t[]>(static_cast<size_t>(end - first));
        } catch (std::bad_alloc const&) {
            return false;
        }

        uint64_t const base = first; // out[0] corresponds to this position
        uint64_t pos = first;
        bool rebased = false;
        while (pos < end) {
            std::lock_guard lock(m_replayMutex);
            size_t cap = m_ringBuf.size();
            if (gen != m_ringGen || cap == 0) { rebased = true; break; }
            if (m_ringReadPos > pos) { // evicted before we got there: drop everything older (packet aligned)
                first = pos = m_ringReadPos;
                if (pos >= end) return false;
            }
            size_t n = static_cast<size_t>(std::min<uint64_t>(kSlice, end - pos));
            size_t rOff = static_cast<size_t>(pos % cap);
            size_t part = std::min(n, cap - rOff);
            uint8_t* dst = out.get() + static_cast<size_t>(pos - base);
            std::memcpy(dst, m_ringBuf.data() + rOff, part);
            if (n > part) std::memcpy(dst + part, m_ringBuf.data(), n - part);
            pos += n;
        }
        if (rebased) continue;
        outSize = static_cast<size_t>(end - first);
        if (first != base) std::memmove(out.get(), out.get() + static_cast<size_t>(first - base), outSize);
        return true;
    }
    return false;
}

bool RecorderManager::saveReplayBuffer(std::string const& customTag, bool snapshotInWorker, std::chrono::steady_clock::time_point since) {
    if (!m_isReplayBuffer.load()) return false;
    {
        std::lock_guard lock(m_replayMutex);
        if (m_ringWritePos == m_ringReadPos) return false;
    }

    // Manual saves (F9 mid-run) take the snapshot in the worker thread: zero memcpy/page-fault hitch on the render thread.
    // stopSession needs it synchronously because it clears the ring right after.
    std::unique_ptr<uint8_t[]> snapBuf;
    size_t snapSize = 0;
    if (!snapshotInWorker) {
        if (!copyRingSnapshot(snapBuf, snapSize, since) || !snapBuf || snapSize == 0) return false;
    } else {
        m_snapshotsInFlight.fetch_add(1, std::memory_order_acq_rel);
    }

    auto ts = formatLocalTimestamp();
    std::string ext = Mod::get()->getSettingValue<std::string>("container-format");
    auto finalPath = getResolvedOutputDir() / std::format("{}_{}_{}.{}", sanitizeFilename(m_currentSessionName), sanitizeFilename(customTag), ts, ext);
    auto ffmpegPath = resolveFFmpegPath();
    std::string extraOut = (ext == "mp4") ? (std::string(m_resolvedEncoder.find("hevc") != std::string::npos ? "-tag:v hvc1 " : "") + "-movflags +faststart") : "";

    std::string cmd = std::format(
        "\"{}\" -y -loglevel error -fflags +discardcorrupt -f mpegts -i pipe:0 -map 0 -c copy -avoid_negative_ts make_zero {} \"{}\"",
        srPathUtf8(ffmpegPath), extraOut, srPathUtf8(finalPath)
    );
    bool wantReport = Mod::get()->getSettingValue<bool>("session-report");
    std::string reportHead;
    if (wantReport) {
        reportHead = std::format(
            "GD ShadowRec replay report\nmod_version: {}\nencoder: {}\ngpu_nv12: {}\nmode: replay\nsource: {}x{}\noutput: {}x{}\nfps: {}\n",
            Mod::get()->getVersion().toVString(), m_resolvedEncoder, m_nv12Pipeline.load() ? "yes" : "no",
            m_srcWidth, m_srcHeight, m_outWidth, m_outHeight, m_fps
        );
    }

    // Step 3: Run PAT/PMT + video IDR keyframe scan AND FFmpeg remux completely off the main thread (0 gameplay hitch!)
    std::thread([this, snapshotInWorker, since, cmd = std::move(cmd), finalPath, data = std::move(snapBuf), dataSize = snapSize, wantReport, reportHead]() mutable {
        if (snapshotInWorker) {
            size_t sz = 0;
            bool got = copyRingSnapshot(data, sz, since);
            m_snapshotsInFlight.fetch_sub(1, std::memory_order_acq_rel);
            if (!got || !data || sz == 0) return;
            dataSize = sz;
        }
        uint8_t* snapshot = data.get();
        size_t startOffset = 0;
        std::vector<uint8_t> patPmt;
        {
            constexpr size_t kTsPkt = 188;
            uint16_t pmtPid = 0xFFFF;
            uint16_t videoPid = 0xFFFF;
            size_t patPos = std::string::npos;
            size_t pmtPos = std::string::npos;

            size_t headerScan = std::min<size_t>(dataSize, 1024 * 1024);
            for (size_t i = 0; i + kTsPkt <= headerScan; ) {
                if (snapshot[i] != 0x47) { ++i; continue; }
                bool pusi = (snapshot[i + 1] & 0x40) != 0;
                uint16_t pid = ((static_cast<uint16_t>(snapshot[i + 1] & 0x1F)) << 8) | snapshot[i + 2];
                uint8_t afc = (snapshot[i + 3] >> 4) & 0x03;
                size_t payloadOff = 4;
                if (afc == 3) payloadOff += 1 + snapshot[i + 4];
                if ((afc == 1 || afc == 3) && pusi && payloadOff < kTsPkt) {
                    size_t secStart = payloadOff + 1 + snapshot[i + payloadOff];
                    if (pid == 0x0000 && pmtPid == 0xFFFF && secStart + 12 < kTsPkt) {
                        patPos = i;
                        uint16_t secLen = ((static_cast<uint16_t>(snapshot[i + secStart + 1] & 0x0F)) << 8) | snapshot[i + secStart + 2];
                        size_t progEnd = std::min<size_t>(kTsPkt, secStart + 3 + secLen - 4);
                        for (size_t p = secStart + 8; p + 4 <= progEnd; p += 4) {
                            uint16_t progNum = (static_cast<uint16_t>(snapshot[i + p]) << 8) | snapshot[i + p + 1];
                            if (progNum != 0) {
                                pmtPid = ((static_cast<uint16_t>(snapshot[i + p + 2] & 0x1F)) << 8) | snapshot[i + p + 3];
                                break;
                            }
                        }
                    } else if (pmtPid != 0xFFFF && pid == pmtPid && videoPid == 0xFFFF && secStart + 12 < kTsPkt) {
                        pmtPos = i;
                        uint16_t secLen = ((static_cast<uint16_t>(snapshot[i + secStart + 1] & 0x0F)) << 8) | snapshot[i + secStart + 2];
                        uint16_t progInfoLen = ((static_cast<uint16_t>(snapshot[i + secStart + 10] & 0x0F)) << 8) | snapshot[i + secStart + 11];
                        size_t esStart = secStart + 12 + progInfoLen;
                        size_t esEnd = std::min<size_t>(kTsPkt, secStart + 3 + secLen - 4);
                        for (size_t p = esStart; p + 5 <= esEnd; ) {
                            uint8_t sType = snapshot[i + p];
                            uint16_t esPid = ((static_cast<uint16_t>(snapshot[i + p + 1] & 0x1F)) << 8) | snapshot[i + p + 2];
                            uint16_t esInfoLen = ((static_cast<uint16_t>(snapshot[i + p + 3] & 0x0F)) << 8) | snapshot[i + p + 4];
                            if (sType == 0x1B || sType == 0x24) {
                                videoPid = esPid;
                                break;
                            }
                            p += 5 + esInfoLen;
                        }
                    }
                }
                if (videoPid != 0xFFFF) break;
                i += kTsPkt;
            }

            if (videoPid != 0xFFFF) {
                size_t maxScan = std::min(dataSize, dataSize * 45 / 100);
                for (size_t i = 0; i + kTsPkt <= maxScan; ) {
                    if (snapshot[i] != 0x47) { ++i; continue; }
                    bool pusi = (snapshot[i + 1] & 0x40) != 0;
                    uint16_t pid = ((static_cast<uint16_t>(snapshot[i + 1] & 0x1F)) << 8) | snapshot[i + 2];
                    bool hasAdapt = (snapshot[i + 3] & 0x20) != 0;
                    bool isRai = hasAdapt && (snapshot[i + 4] > 0) && ((snapshot[i + 5] & 0x40) != 0);
                    if (pid == videoPid && pusi && isRai) {
                        startOffset = i;
                        if (patPos != std::string::npos && pmtPos != std::string::npos) {
                            patPmt.reserve(kTsPkt * 2);
                            patPmt.insert(patPmt.end(), snapshot + patPos, snapshot + patPos + kTsPkt);
                            patPmt.insert(patPmt.end(), snapshot + pmtPos, snapshot + pmtPos + kTsPkt);
                        }
                        break;
                    }
                    i += kTsPkt;
                }
            }
        }
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(SECURITY_ATTRIBUTES);
        sa.bInheritHandle = TRUE;

        HANDLE hStdinRead = INVALID_HANDLE_VALUE;
        HANDLE hStdinWrite = INVALID_HANDLE_VALUE;
        auto writeReport = [&](std::filesystem::path const& clipPath, char const* method) {
            if (!wantReport) return;
            auto rp = clipPath;
            rp.replace_extension(".report.txt");
            std::ofstream rf(rp, std::ios::binary | std::ios::trunc);
            if (rf.is_open()) {
                rf << reportHead << "snapshot_bytes: " << dataSize << "\nmethod: " << method << "\n";
            }
        };
        auto writeFallbackTs = [&]() {
            auto fallbackPath = finalPath;
            fallbackPath.replace_extension(".ts");
            std::ofstream outTs(fallbackPath, std::ios::binary | std::ios::trunc);
            if (outTs.is_open()) {
                if (!patPmt.empty()) outTs.write(reinterpret_cast<const char*>(patPmt.data()), static_cast<std::streamsize>(patPmt.size()));
                size_t off = (startOffset < dataSize) ? startOffset : 0;
                outTs.write(reinterpret_cast<const char*>(data.get() + off), static_cast<std::streamsize>(dataSize - off));
                outTs.close();
                writeReport(fallbackPath, "raw_ts_fallback");
                Loader::get()->queueInMainThread([fallbackPath]() {
                    Notification::create(Localization::tr("replay_saved") + srPathUtf8(fallbackPath.filename()), NotificationIcon::Success)->show();
                    enforceClipsFolderLimitAsync(fallbackPath.parent_path());
                });
            }
        };
        if (!CreatePipe(&hStdinRead, &hStdinWrite, &sa, 512 * 1024)) {
            writeFallbackTs();
            return;
        }
        SetHandleInformation(hStdinWrite, HANDLE_FLAG_INHERIT, 0);

        HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
        si.wShowWindow = SW_HIDE;
        si.hStdInput = hStdinRead;
        si.hStdOutput = (hNul != INVALID_HANDLE_VALUE) ? hNul : GetStdHandle(STD_OUTPUT_HANDLE);
        si.hStdError = (hNul != INVALID_HANDLE_VALUE) ? hNul : GetStdHandle(STD_ERROR_HANDLE);

        PROCESS_INFORMATION pi{};
        std::wstring wcmd = srUtf8ToWide(cmd);
        BOOL ok = CreateProcessW(nullptr, wcmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi);
        CloseHandle(hStdinRead);
        if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);

        if (!ok) {
            CloseHandle(hStdinWrite);
            Loader::get()->queueInMainThread([]() {
                Notification::create(Localization::tr("ffmpeg_missing"), NotificationIcon::Error)->show();
            });
            return;
        }

        if (!patPmt.empty()) {
            DWORD written = 0;
            WriteFile(hStdinWrite, patPmt.data(), static_cast<DWORD>(patPmt.size()), &written, nullptr);
        }
        size_t offset = (startOffset < dataSize) ? startOffset : 0;
        while (offset < dataSize) {
            DWORD toWrite = static_cast<DWORD>(std::min<size_t>(65536, dataSize - offset));
            DWORD written = 0;
            if (!WriteFile(hStdinWrite, data.get() + offset, toWrite, &written, nullptr) || written == 0) {
                break;
            }
            offset += written;
        }
        CloseHandle(hStdinWrite);

        bool remuxOk = false;
        DWORD waitRes = WaitForSingleObject(pi.hProcess, 60000);
        if (waitRes == WAIT_OBJECT_0) {
            DWORD exitCode = 1;
            remuxOk = GetExitCodeProcess(pi.hProcess, &exitCode) && exitCode == 0;
        } else {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 3000);
        }
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);

        std::error_code ec;
        if (remuxOk && std::filesystem::exists(finalPath, ec) && std::filesystem::file_size(finalPath, ec) > 0) {
            writeReport(finalPath, "remux");
            Loader::get()->queueInMainThread([finalPath]() {
                Notification::create(Localization::tr("replay_saved") + srPathUtf8(finalPath.filename()), NotificationIcon::Success)->show();
                enforceClipsFolderLimitAsync(finalPath.parent_path());
            });
        } else if (data && dataSize > 0) {
            // Remux failed or timed out: drop the partial file and keep a keyframe-aligned raw MPEG-TS so no clip is ever lost
            std::filesystem::remove(finalPath, ec);
            writeFallbackTs();
        }
    }).detach();
    return true;
}

void RecorderManager::replayStdoutReaderLoop() {
    // 188-byte MPEG-TS aligned chunks (~24 KB) written directly into the contiguous ring buffer
    constexpr size_t kTsPacket = 188;
    constexpr size_t kChunkTarget = kTsPacket * 128;
    std::vector<uint8_t> readBuf(32768);
    std::vector<uint8_t> pending;
    pending.reserve(kChunkTarget * 4);
    size_t pendingOffset = 0;

    while (m_hStdoutRead != INVALID_HANDLE_VALUE && !m_stopThreads.load(std::memory_order_relaxed)) {
        DWORD bytesRead = 0;
        BOOL ok = ReadFile(m_hStdoutRead, readBuf.data(), static_cast<DWORD>(readBuf.size()), &bytesRead, nullptr);
        if (!ok || bytesRead == 0) break;

        pending.insert(pending.end(), readBuf.begin(), readBuf.begin() + bytesRead);

        while (pending.size() - pendingOffset >= kChunkTarget) {
            auto now = std::chrono::steady_clock::now();
            {
                std::lock_guard lock(m_replayMutex);
                appendToRingBuffer(pending.data() + pendingOffset, kChunkTarget);
                m_ringMeta.push_back({ now, static_cast<uint32_t>(kChunkTarget) });
                trimReplayBuffer();
            }
            pendingOffset += kChunkTarget;
        }

        if (pendingOffset >= kChunkTarget * 2) {
            pending.erase(pending.begin(), pending.begin() + pendingOffset);
            pendingOffset = 0;
        }
    }
}

void RecorderManager::trimReplayBuffer() {
    int maxSec = SettingsCache::get().replaySeconds.load(std::memory_order_relaxed);
    auto cutoff = std::chrono::steady_clock::now() - std::chrono::seconds(maxSec);

    while (!m_ringMeta.empty() && m_ringMeta.front().timestamp < cutoff) {
        m_ringReadPos += m_ringMeta.front().length;
        m_ringMeta.pop_front();
    }
    if (m_ringMeta.empty()) {
        m_ringReadPos = 0;
        m_ringWritePos = 0;
        ++m_ringGen;
    }
}

size_t RecorderManager::getCurrentRamUsageMB() const {
    std::lock_guard lock(m_replayMutex);
    return static_cast<size_t>(m_ringWritePos - m_ringReadPos) / (1024 * 1024);
}

double RecorderManager::getBufferedSeconds() const {
    std::lock_guard lock(m_replayMutex);
    if (m_ringMeta.size() < 2) return 0.0;
    return std::chrono::duration<double>(m_ringMeta.back().timestamp - m_ringMeta.front().timestamp).count();
}

void RecorderManager::pushVideoFrame(std::vector<uint8_t>&& rgbData) {
    if (!m_active.load()) {
        releaseFrameBuffer(std::move(rgbData));
        return;
    }
    std::lock_guard lock(m_videoMutex);
    if (m_videoQueue.size() >= 2) {
        auto& old = m_videoQueue.front();
        if (old.pboIndex >= 0) VideoCapture::get().releasePersistentPbo(old.pboIndex);
        else releaseFrameBuffer(std::move(old.ownedData));
        m_videoQueue.pop_front();
        m_droppedFrames.fetch_add(1, std::memory_order_relaxed);
    }
    VideoFrameJob job;
    job.ownedData = std::move(rgbData);
    m_videoQueue.push_back(std::move(job));
    m_videoCv.notify_one();
}

void RecorderManager::pushDirectPboFrame(int pboIndex, const void* mappedPtr, size_t byteSize) {
    if (!m_active.load() || !mappedPtr || byteSize == 0) {
        VideoCapture::get().releasePersistentPbo(pboIndex);
        return;
    }
    std::lock_guard lock(m_videoMutex);
    if (m_videoQueue.size() >= 2) {
        auto& old = m_videoQueue.front();
        if (old.pboIndex >= 0) VideoCapture::get().releasePersistentPbo(old.pboIndex);
        else releaseFrameBuffer(std::move(old.ownedData));
        m_videoQueue.pop_front();
        m_droppedFrames.fetch_add(1, std::memory_order_relaxed);
    }
    VideoFrameJob job;
    job.pboIndex = pboIndex;
    job.directPtr = mappedPtr;
    job.directSize = byteSize;
    m_videoQueue.push_back(std::move(job));
    m_videoCv.notify_one();
}

void RecorderManager::pushGameAudio(const float* pcmData, size_t sampleCount) {
    if (!m_active.load(std::memory_order_relaxed) || m_minimizedPaused.load(std::memory_order_relaxed) || sampleCount == 0) return;
    // Start Gate: drop audio until the very first video frame enters FFmpeg so audio/mic never get a head-start delay
    if (!m_firstVideoFrameSent.load(std::memory_order_acquire)) return;
    if (!m_gameAudioRing.push(pcmData, sampleCount)) {
        m_audioDrops.fetch_add(1, std::memory_order_relaxed);
    } else if (m_hGameAudioEvent) {
        SetEvent(m_hGameAudioEvent);
    }
}

void RecorderManager::pushMicAudio(const float* pcmData, size_t sampleCount) {
    if (!m_active.load(std::memory_order_relaxed) || m_minimizedPaused.load(std::memory_order_relaxed) || sampleCount == 0) return;
    // Start Gate: drop mic audio until the very first video frame enters FFmpeg so clicks stay synced in DaVinci Resolve
    if (!m_firstVideoFrameSent.load(std::memory_order_acquire)) return;
    while (m_micPushSpin.test_and_set(std::memory_order_acquire)) {}
    bool ok = m_micAudioRing.push(pcmData, sampleCount);
    m_micPushSpin.clear(std::memory_order_release);
    if (!ok) {
        m_audioDrops.fetch_add(1, std::memory_order_relaxed);
    } else if (m_hMicAudioEvent) {
        SetEvent(m_hMicAudioEvent);
    }
}

// Main thread only. If FFmpeg died while extra tracks were active, keep the log and restart without them.
bool RecorderManager::retryWithoutExtras() {
    bool hadExtras = m_sessionHadExtras;
    for (int i = 0; i < kMaxExtraTracks; ++i) hadExtras = hadExtras || m_extraActive[i];
    bool dropFastColor = m_usedFastColor; // try this first: it only changes speed, not what gets recorded
    if (!hadExtras && !dropFastColor) return false;

    bool wasRep = m_isReplayBuffer.load();
    std::string sessName = m_currentSessionName;
    int w = m_srcWidth, h = m_srcHeight;
    auto saveDir = getSaveDir();

    if (dropFastColor) m_fastColorFailed.store(true);
    else m_skipExtras.store(true);
    stopSession(!wasRep, "Interrupted");
    std::error_code ec;
    std::filesystem::copy_file(saveDir / "ffmpeg_last.log", saveDir / "ffmpeg_extras_error.log",
                               std::filesystem::copy_options::overwrite_existing, ec);
    VideoCapture::get().reset();
    startSession(sessName, w, h);
    if (dropFastColor) {
        Notification::create(
            Localization::isSpanish() ? "Color directo en GPU fallo: grabando con el metodo normal"
                                      : "Direct GPU color failed: recording with the normal method",
            NotificationIcon::Warning)->show();
        return true;
    }
    Notification::create(
        Localization::isSpanish()
            ? "FFmpeg fallo con las pistas extra: grabando SIN ellas. Ver ffmpeg_extras_error.log"
            : "FFmpeg failed with extra tracks: recording WITHOUT them. See ffmpeg_extras_error.log",
        NotificationIcon::Warning
    )->show();
    return true;
}

void RecorderManager::videoWriterLoop(uint64_t sessionToken) {
    if (m_hPipeVideo == INVALID_HANDLE_VALUE) return;
    ConnectNamedPipe(m_hPipeVideo, nullptr);

    const double frameIntervalSec = 1.0 / static_cast<double>(std::max(1, m_fps));
    const auto waitTimeout = std::chrono::milliseconds(std::max(4, static_cast<int>(frameIntervalSec * 1000.0)));
    // Last frame is kept by reference (held PBO slot or swapped buffer): no per-frame memcpy of ~8MB+ frames.
    std::vector<uint8_t> lastOwned;
    const void* lastPtr = nullptr;
    size_t lastSize = 0;
    int heldPbo = -1;
    bool hasFirstFrame = false;
    std::chrono::steady_clock::time_point timelineOrigin{};
    uint64_t framesWritten = 0;
    bool wasPaused = false;
    std::chrono::steady_clock::time_point pauseStart{};

    // Duplicates the last frame so the video timeline always matches wall-clock (A/V sync). slack=0 before a real frame.
    auto padFrames = [&](uint64_t slack, uint64_t maxPad) -> bool {
        if (!lastPtr || lastSize == 0) return true;
        double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - timelineOrigin).count();
        uint64_t expected = static_cast<uint64_t>(el / frameIntervalSec);
        if (expected <= framesWritten + slack) return true;
        uint64_t n = std::min<uint64_t>(expected - framesWritten - slack, maxPad);
        for (uint64_t p = 0; p < n && !m_stopThreads.load(); ++p) {
            DWORD w = 0;
            if (!WriteFile(m_hPipeVideo, lastPtr, static_cast<DWORD>(lastSize), &w, nullptr)) return false;
            ++framesWritten;
            m_paddedFrames.fetch_add(1, std::memory_order_relaxed);
        }
        return true;
    };

    // Single failure path (pipe write failed in real-frame OR padding write): fallback to CPU encoder or stop cleanly.
    auto handleWriteFailure = [&]() {
            if (!m_stopThreads.load() && m_active.load() && !m_ffmpegFailed.exchange(true)) {
                bool tryCpuFallback = (m_resolvedEncoder != "libx264") && (framesWritten < 30);
                Loader::get()->queueInMainThread([this, sessionToken, tryCpuFallback]() {
                    if (m_sessionToken.load(std::memory_order_acquire) != sessionToken) return;
                    if (retryWithoutExtras()) return;
                    bool wasRep = m_isReplayBuffer.load();
                    std::string sessName = m_currentSessionName;
                    int w = m_srcWidth, h = m_srcHeight;
                    if (tryCpuFallback) {
                        markCpuEncoderFallback();
                        stopSession(!wasRep, "Interrupted");
                        VideoCapture::get().reset();
                        startSession(sessName, w, h);
                        Notification::create(
                            Localization::isSpanish()
                                ? "Encoder GPU fallo: cambiando automaticamente a CPU (libx264)"
                                : "GPU encoder failed: automatically switched to CPU (libx264)",
                            NotificationIcon::Warning
                        )->show();
                    } else {
                        stopSession(!wasRep, "Interrupted");
                        Notification::create(
                            Localization::isSpanish()
                                ? "FFmpeg se detuvo inesperadamente! Revisar ffmpeg_last.log"
                                : "FFmpeg stopped unexpectedly! Check ffmpeg_last.log",
                            NotificationIcon::Error
                        )->show();
                    }
                });
            }
    };

    while (true) {
        VideoFrameJob job;
        bool hasJob = false;
        {
            std::unique_lock lock(m_videoMutex);
            m_videoCv.wait_for(lock, waitTimeout, [&]() { return m_stopThreads.load() || !m_videoQueue.empty(); });
            if (m_stopThreads.load() && m_videoQueue.empty()) break;
            if (!m_videoQueue.empty()) {
                job = std::move(m_videoQueue.front());
                m_videoQueue.pop_front();
                hasJob = true;
            }
        }

        bool isPaused = m_minimizedPaused.load(std::memory_order_relaxed);
        if (isPaused && !wasPaused) {
            pauseStart = std::chrono::steady_clock::now();
            wasPaused = true;
        } else if (!isPaused && wasPaused) {
            if (hasFirstFrame) {
                timelineOrigin += (std::chrono::steady_clock::now() - pauseStart);
            }
            wasPaused = false;
        }

        if (hasJob) {
            DWORD written = 0;
            bool ok = true;
            // Catch up first if capture fell behind (GD at 45fps with 60fps target, hitches, fence skips)
            if (hasFirstFrame && !isPaused && !m_stopThreads.load()) ok = padFrames(0, 30);
            if (ok) {
                if (job.pboIndex >= 0 && job.directPtr) {
                    ok = WriteFile(m_hPipeVideo, job.directPtr, static_cast<DWORD>(job.directSize), &written, nullptr) != 0;
                    if (ok) {
                        if (heldPbo >= 0) VideoCapture::get().releasePersistentPbo(heldPbo);
                        heldPbo = job.pboIndex;
                        lastPtr = job.directPtr;
                        lastSize = job.directSize;
                    } else {
                        VideoCapture::get().releasePersistentPbo(job.pboIndex);
                    }
                } else {
                    ok = WriteFile(m_hPipeVideo, job.ownedData.data(), static_cast<DWORD>(job.ownedData.size()), &written, nullptr) != 0;
                    if (ok) {
                        if (heldPbo >= 0) { VideoCapture::get().releasePersistentPbo(heldPbo); heldPbo = -1; }
                        std::swap(lastOwned, job.ownedData);
                        lastPtr = lastOwned.data();
                        lastSize = lastOwned.size();
                    }
                    if (!job.ownedData.empty()) releaseFrameBuffer(std::move(job.ownedData));
                }
            } else if (job.pboIndex >= 0) {
                VideoCapture::get().releasePersistentPbo(job.pboIndex);
            } else if (!job.ownedData.empty()) {
                releaseFrameBuffer(std::move(job.ownedData));
            }
            if (!ok) {
                handleWriteFailure();
                break;
            }
            ++framesWritten;
            if (!hasFirstFrame) {
                hasFirstFrame = true;
                timelineOrigin = std::chrono::steady_clock::now();
                m_firstVideoFrameSent.store(true, std::memory_order_release);
            }
        } else if (hasFirstFrame && !isPaused && lastPtr && !m_stopThreads.load()) {
            if (!padFrames(1, 4)) { handleWriteFailure(); break; }
        }
    }
    if (heldPbo >= 0) VideoCapture::get().releasePersistentPbo(heldPbo);
}

void RecorderManager::gameAudioWriterLoop() {
    if (m_hPipeGameAudio == INVALID_HANDLE_VALUE) return;
    ConnectNamedPipe(m_hPipeGameAudio, nullptr);
    float ioBuf[4096];
    while (true) {
        size_t n = m_gameAudioRing.pop(ioBuf, 4096);
        if (n == 0) {
            if (m_stopThreads.load(std::memory_order_acquire)) break;
            if (m_hGameAudioEvent) WaitForSingleObject(m_hGameAudioEvent, 10);
            else std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        DWORD written = 0;
        if (!WriteFile(m_hPipeGameAudio, ioBuf, static_cast<DWORD>(n * sizeof(float)), &written, nullptr)) break;
    }
}

void RecorderManager::micAudioWriterLoop() {
    if (m_hPipeMicAudio == INVALID_HANDLE_VALUE) return;
    ConnectNamedPipe(m_hPipeMicAudio, nullptr);
    runPacedAudioWriter(m_micAudioRing, m_firstVideoFrameSent, m_minimizedPaused, m_stopThreads, m_hMicAudioEvent,
        []() { return 1.0f; }, // volume and gate are applied in the capture callback
        [this](const float* p, size_t count) {
            DWORD written = 0;
            return WriteFile(m_hPipeMicAudio, p, static_cast<DWORD>(count * sizeof(float)), &written, nullptr) != 0;
        });
}

void RecorderManager::cleanupHandles() {
    if (m_hPipeVideo != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeVideo); m_hPipeVideo = INVALID_HANDLE_VALUE; }
    if (m_hPipeGameAudio != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeGameAudio); m_hPipeGameAudio = INVALID_HANDLE_VALUE; }
    if (m_hPipeMicAudio != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeMicAudio); m_hPipeMicAudio = INVALID_HANDLE_VALUE; }
    for (int i = 0; i < kMaxExtraTracks; ++i) {
        if (m_extraActive[i]) m_extraTracks[i].stop();
        if (m_hPipeExtra[i] != INVALID_HANDLE_VALUE) { CloseHandle(m_hPipeExtra[i]); m_hPipeExtra[i] = INVALID_HANDLE_VALUE; }
        m_extraActive[i] = false;
    }
    if (m_hStdoutRead != INVALID_HANDLE_VALUE) { CloseHandle(m_hStdoutRead); m_hStdoutRead = INVALID_HANDLE_VALUE; }
}

void RecorderManager::addChapterMarker(std::string const& title) {
    if (!m_active.load() || m_isReplayBuffer.load() || title.empty()) return;
    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - m_sessionStartTime
    ).count();
    std::lock_guard lock(m_chaptersMutex);
    if (m_chapters.size() >= 200) return;
    m_chapters.push_back({ std::max<int64_t>(0, elapsedMs), title });
}

void RecorderManager::recoverOrphanedRecordings() {
    std::error_code ec;
    auto outDir = getResolvedOutputDir();
    int recoveredCount = 0;
    std::string lastRecovered;
    for (auto const& entry : std::filesystem::directory_iterator(outDir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        auto fname = srPathUtf8(entry.path().filename());
        if (fname.rfind(".temp_rec_", 0) != 0) continue;
        auto ext = srPathUtf8(entry.path().extension());
        if (ext != ".mkv" && ext != ".mp4") continue;
        uint64_t sz = entry.file_size(ec);
        if (sz == 0) {
            std::filesystem::remove(entry.path(), ec);
            continue;
        }
        auto ts = formatLocalTimestamp();
        auto dest = outDir / std::format("Recovered_{}_{}{}", ts, recoveredCount + 1, ext);
        std::filesystem::rename(entry.path(), dest, ec);
        if (!ec) {
            ++recoveredCount;
            lastRecovered = srPathUtf8(dest.filename());
        }
    }
    if (recoveredCount > 0) {
        Notification::create(
            Localization::isSpanish()
                ? std::format("Recuperadas {} grabaciones tras cierre previo ({})", recoveredCount, lastRecovered)
                : std::format("Recovered {} recording(s) from previous crash ({})", recoveredCount, lastRecovered),
            NotificationIcon::Warning
        )->show();
    }
}

void RecorderManager::ffmpegWatchdogLoop(uint64_t sessionToken) {
    int diskCheckTicks = 0;
    // Health monitor state (alerts only when something is really wrong; nothing is drawn into the recording)
    int healthTicks = 0;
    uintmax_t lastFileSize = 0;
    int stallChecks = 0;
    uint64_t lastDropTotal = 0;
    bool stallAlerted = false, dropAlerted = false;
    while (!m_stopThreads.load(std::memory_order_relaxed)) {
        HANDLE hProc = m_ffmpegProc.hProcess;
        if (!hProc) break;
        DWORD res = WaitForSingleObject(hProc, 100);
        if (res == WAIT_TIMEOUT && !m_isReplayBuffer.load(std::memory_order_relaxed)) {
            if (++diskCheckTicks >= 100) { // Every ~10 seconds
                diskCheckTicks = 0;
                std::error_code spEc;
                auto dir = m_tempFile.parent_path();
                if (!dir.empty()) {
                    auto sp = std::filesystem::space(dir, spEc);
                    if (!spEc && sp.available < (300ULL * 1024 * 1024)) {
                        if (!m_ffmpegFailed.exchange(true)) {
                            Loader::get()->queueInMainThread([this, sessionToken]() {
                                if (m_sessionToken.load(std::memory_order_acquire) != sessionToken) return;
                                stopSession(true, "DiskFull");
                                Notification::create(
                                    Localization::isSpanish()
                                        ? "Disco casi lleno (<300 MB)! Grabacion guardada intacta para evitar perdida."
                                        : "Disk almost full (<300 MB)! Recording saved safely to prevent data loss.",
                                    NotificationIcon::Warning
                                )->show();
                            });
                        }
                        break;
                    }
                }
            }
        }
        if (res == WAIT_TIMEOUT && ++healthTicks >= 50) { // every ~5 s
            healthTicks = 0;
            bool alerts = Mod::get()->getSettingValue<bool>("health-alerts");
            bool running = m_firstVideoFrameSent.load(std::memory_order_acquire) && !m_minimizedPaused.load(std::memory_order_relaxed);
            if (alerts && running) {
                // 1) Output file stopped growing while frames are being sent => encoder/disk stalled (Direct mode only)
                if (!m_isReplayBuffer.load(std::memory_order_relaxed)) {
                    std::error_code fe;
                    auto sz = std::filesystem::file_size(m_tempFile, fe);
                    if (!fe) {
                        if (sz == lastFileSize) ++stallChecks; else { stallChecks = 0; stallAlerted = false; }
                        lastFileSize = sz;
                        if (stallChecks >= 3 && !stallAlerted) {
                            stallAlerted = true;
                            Loader::get()->queueInMainThread([this, sessionToken]() {
                                if (m_sessionToken.load(std::memory_order_acquire) != sessionToken || !m_active.load()) return;
                                Notification::create(
                                    Localization::isSpanish()
                                        ? "ALERTA: la grabacion no esta creciendo en disco (15s). Revisa el disco y ffmpeg_last.log"
                                        : "WARNING: the recording file has not grown for 15s. Check your disk and ffmpeg_last.log",
                                    NotificationIcon::Error)->show();
                            });
                        }
                    }
                }
                // 2) Too many video drops/pads in the last 5 s (>10% of expected frames)
                uint64_t total = getDroppedOrPaddedFrames() - m_audioDrops.load(std::memory_order_relaxed);
                uint64_t delta = total >= lastDropTotal ? total - lastDropTotal : 0;
                lastDropTotal = total;
                uint64_t expected = static_cast<uint64_t>(std::max(1, m_fps)) * 5;
                if (delta * 10 > expected) {
                    if (!dropAlerted) {
                        dropAlerted = true;
                        Loader::get()->queueInMainThread([this, sessionToken]() {
                            if (m_sessionToken.load(std::memory_order_acquire) != sessionToken || !m_active.load()) return;
                            Notification::create(
                                Localization::isSpanish()
                                    ? "ALERTA: muchos frames perdidos. Baja FPS/calidad, usa encoder GPU o cierra apps pesadas"
                                    : "WARNING: many dropped frames. Lower FPS/quality, use a GPU encoder or close heavy apps",
                                NotificationIcon::Warning)->show();
                        });
                    }
                } else if (delta * 50 < expected) {
                    dropAlerted = false;
                }
            }
        }
        if (res == WAIT_OBJECT_0) {
            if (!m_stopThreads.load(std::memory_order_relaxed) && m_active.load(std::memory_order_relaxed) && !m_ffmpegFailed.exchange(true)) {
                if (m_hPipeVideo != INVALID_HANDLE_VALUE) CancelIoEx(m_hPipeVideo, nullptr);
                if (m_hPipeGameAudio != INVALID_HANDLE_VALUE) CancelIoEx(m_hPipeGameAudio, nullptr);
                if (m_hPipeMicAudio != INVALID_HANDLE_VALUE) CancelIoEx(m_hPipeMicAudio, nullptr);
                bool tryCpuFallback = (m_resolvedEncoder != "libx264") && !m_firstVideoFrameSent.load(std::memory_order_acquire);
                Loader::get()->queueInMainThread([this, sessionToken, tryCpuFallback]() {
                    if (m_sessionToken.load(std::memory_order_acquire) != sessionToken) return;
                    if (retryWithoutExtras()) return;
                    bool wasRep = m_isReplayBuffer.load();
                    std::string sessName = m_currentSessionName;
                    int w = m_srcWidth, h = m_srcHeight;
                    if (tryCpuFallback) {
                        markCpuEncoderFallback();
                        stopSession(!wasRep, "Interrupted");
                        VideoCapture::get().reset();
                        startSession(sessName, w, h);
                        Notification::create(
                            Localization::isSpanish()
                                ? "Encoder GPU fallo al iniciar: usando CPU (libx264)"
                                : "GPU encoder failed at startup: switched to CPU (libx264)",
                            NotificationIcon::Warning
                        )->show();
                    } else {
                        stopSession(!wasRep, "Interrupted");
                        Notification::create(
                            Localization::isSpanish()
                                ? "FFmpeg se cerro inesperadamente! Revisar ffmpeg_last.log"
                                : "FFmpeg exited unexpectedly! Check ffmpeg_last.log",
                            NotificationIcon::Error
                        )->show();
                    }
                });
            }
            break;
        }
    }
}
