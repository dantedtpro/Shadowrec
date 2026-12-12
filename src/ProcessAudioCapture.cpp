#include "ProcessAudioCapture.hpp"
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <tlhelp32.h>
#include <commdlg.h>
#include <propidl.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <map>

namespace {

// Own copies of the process-loopback activation structs (layout-identical to audioclientactivationparams.h),
// so the build doesn't depend on the Windows SDK version.
struct SrLoopbackParams { DWORD targetPid; int mode; };       // mode 0 = INCLUDE_TARGET_PROCESS_TREE
struct SrActivationParams { int type; SrLoopbackParams loopback; }; // type 1 = PROCESS_LOOPBACK

using PfnActivate = HRESULT (WINAPI*)(LPCWSTR, REFIID, PROPVARIANT*, IActivateAudioInterfaceCompletionHandler*, IActivateAudioInterfaceAsyncOperation**);

PfnActivate loadActivate() {
    static PfnActivate fn = []() -> PfnActivate {
        HMODULE h = LoadLibraryW(L"Mmdevapi.dll");
        return h ? reinterpret_cast<PfnActivate>(GetProcAddress(h, "ActivateAudioInterfaceAsync")) : nullptr;
    }();
    return fn;
}

std::wstring widen(std::string const& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string narrow(std::wstring const& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring normExe(std::string const& name) {
    std::wstring w = widen(name);
    std::transform(w.begin(), w.end(), w.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    if (w.size() < 4 || w.substr(w.size() - 4) != L".exe") w += L".exe";
    return w;
}

// Root of the process tree for an exe name (e.g. Chrome/Discord spawn many children): the match whose parent is not a match.
DWORD findRootPid(std::string const& exe) {
    if (exe.empty()) return 0;
    std::wstring target = normExe(exe);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    std::map<DWORD, DWORD> matches; // pid -> parent
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            std::wstring n = pe.szExeFile;
            std::transform(n.begin(), n.end(), n.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
            if (n == target) matches[pe.th32ProcessID] = pe.th32ParentProcessID;
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    std::map<DWORD, int> treeSize;
    for (auto const& [pid, parent] : matches) {
        DWORD top = pid;
        for (int depth = 0; depth < 32; ++depth) { // bounded: PIDs can be reused and form loops
            DWORD up = matches[top];
            if (up == top || !matches.count(up)) break;
            top = up;
        }
        ++treeSize[top];
    }
    DWORD root = 0;
    int best = 0;
    for (auto const& [pid, count] : treeSize) {
        if (count > best) { root = pid; best = count; }
    }
    return root;
}

class ActivateHandler final : public IActivateAudioInterfaceCompletionHandler, public IAgileObject {
public:
    explicit ActivateHandler(HANDLE ev) : m_ev(ev) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IActivateAudioInterfaceCompletionHandler)) {
            *ppv = static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
        } else if (riid == __uuidof(IAgileObject)) {
            *ppv = static_cast<IAgileObject*>(this);
        } else { *ppv = nullptr; return E_NOINTERFACE; }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(++m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        long r = --m_ref;
        if (r == 0) delete this;
        return static_cast<ULONG>(r);
    }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation*) override {
        SetEvent(m_ev);
        return S_OK;
    }
private:
    ~ActivateHandler() = default;
    std::atomic<long> m_ref{1};
    HANDLE m_ev;
};

template <class T> void safeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

} // namespace

bool ExtraAudioTrack::isSupported() {
    static const bool ok = []() {
        using RtlGetVersionFn = LONG (WINAPI*)(OSVERSIONINFOW*);
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        auto fn = nt ? reinterpret_cast<RtlGetVersionFn>(GetProcAddress(nt, "RtlGetVersion")) : nullptr;
        if (!fn) return false;
        OSVERSIONINFOW vi{};
        vi.dwOSVersionInfoSize = sizeof(vi);
        if (fn(&vi) != 0) return false;
        return vi.dwMajorVersion > 10 || (vi.dwMajorVersion == 10 && vi.dwBuildNumber >= 19041 && loadActivate() != nullptr);
    }();
    return ok;
}

std::vector<AudioProcessCandidate> ExtraAudioTrack::listCandidates() {
    struct Ctx { std::vector<AudioProcessCandidate>* out; std::set<std::wstring> seen; DWORD self; };
    std::vector<AudioProcessCandidate> out;
    Ctx ctx{&out, {}, GetCurrentProcessId()};
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER) != nullptr) return TRUE;
        wchar_t title[256]{};
        if (GetWindowTextW(h, title, 255) <= 0) return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (!pid || pid == c->self) return TRUE;
        HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!hp) return TRUE;
        wchar_t path[MAX_PATH]{};
        DWORD len = MAX_PATH;
        bool ok = QueryFullProcessImageNameW(hp, 0, path, &len) != 0;
        CloseHandle(hp);
        if (!ok) return TRUE;
        std::wstring full(path, len);
        size_t sl = full.find_last_of(L"\\/");
        std::wstring exe = (sl == std::wstring::npos) ? full : full.substr(sl + 1);
        std::wstring key = exe;
        std::transform(key.begin(), key.end(), key.begin(), [](wchar_t ch) { return static_cast<wchar_t>(towlower(ch)); });
        if (!c->seen.insert(key).second) return TRUE;
        c->out->push_back({narrow(exe), narrow(title)});
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return _stricmp(a.exe.c_str(), b.exe.c_str()) < 0; });
    return out;
}

std::string ExtraAudioTrack::exeFileName(std::string value) {
    value.erase(std::remove(value.begin(), value.end(), '"'), value.end());
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.pop_back();
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.erase(value.begin());
    if (value.empty()) return value;
    size_t slash = value.find_last_of("\\/");
    std::string name = slash == std::string::npos ? value : value.substr(slash + 1);
    // Discord-style shortcuts point to Update.exe: the real process is named after its folder
    if (slash != std::string::npos && slash > 0 && _stricmp(name.c_str(), "Update.exe") == 0) {
        size_t prev = value.find_last_of("\\/", slash - 1);
        if (prev != std::string::npos) name = value.substr(prev + 1, slash - prev - 1) + ".exe";
    }
    if (name.size() < 4 || _stricmp(name.c_str() + name.size() - 4, ".exe") != 0) name += ".exe";
    return name;
}

void ExtraAudioTrack::pickExe(HWND owner, std::function<void(std::string)> done) {
    static std::atomic<bool> open{false};
    if (open.exchange(true)) return;
    std::thread([owner, done = std::move(done)]() {
        bool comOk = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        HMODULE lib = LoadLibraryW(L"comdlg32.dll");
        auto fn = lib ? reinterpret_cast<decltype(&::GetOpenFileNameW)>(GetProcAddress(lib, "GetOpenFileNameW")) : nullptr;
        wchar_t path[1024]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter = L"Programs (*.exe)\0*.exe\0";
        ofn.lpstrFile = path;
        ofn.nMaxFile = 1024;
        // NOCHANGEDIR: the dialog must not move the game's working directory
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
        if (fn && fn(&ofn)) done(narrow(path));
        if (comOk) CoUninitialize();
        open.store(false);
    }).detach();
}

void ExtraAudioTrack::configure(std::string exeName, std::string title) {
    m_exe = exeFileName(std::move(exeName));
    m_title = std::move(title);
}

bool ExtraAudioTrack::start(HANDLE pipe, std::atomic<bool> const* gate) {
    stop();
    if (m_exe.empty() || pipe == INVALID_HANDLE_VALUE || !gate || !isSupported()) return false;
    m_pipe = pipe;
    m_gate = gate;
    m_ring.allocate();
    m_peak.store(0.0f);
    m_drops.store(0);
    m_silence.store(0);
    m_attached.store(false);
    m_stage.store(0);
    m_hr.store(0);
    m_stop.store(false);
    m_stopEvt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    m_dataEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_stopEvt || !m_dataEvt) { stop(); return false; }
    m_wrThread = std::thread(&ExtraAudioTrack::writerLoop, this);
    m_capThread = std::thread(&ExtraAudioTrack::captureLoop, this);
    return true;
}

void ExtraAudioTrack::stop() {
    m_stop.store(true);
    if (m_stopEvt) SetEvent(m_stopEvt);
    if (m_capThread.joinable()) m_capThread.join();
    if (m_wrThread.joinable()) {
        HANDLE hTh = reinterpret_cast<HANDLE>(m_wrThread.native_handle());
        // Grace period so the writer can flush, then cancel any blocked pipe I/O (ConnectNamedPipe / WriteFile)
        if (WaitForSingleObject(hTh, 300) != WAIT_OBJECT_0) {
            for (int i = 0; i < 40; ++i) {
                if (m_pipe != INVALID_HANDLE_VALUE) CancelIoEx(m_pipe, nullptr);
                CancelSynchronousIo(hTh);
                if (WaitForSingleObject(hTh, 50) == WAIT_OBJECT_0) break;
            }
        }
        m_wrThread.join();
    }
    if (m_stopEvt) { CloseHandle(m_stopEvt); m_stopEvt = nullptr; }
    if (m_dataEvt) { CloseHandle(m_dataEvt); m_dataEvt = nullptr; }
    m_ring.release();
    m_attached.store(false);
    m_pipe = INVALID_HANDLE_VALUE;
}

void ExtraAudioTrack::captureLoop() {
    bool comOk = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    while (!m_stop.load()) {
        DWORD pid = findRootPid(m_exe);
        if (pid == 0) m_stage.store(1);
        if (pid == 0 || !captureSession(pid)) {
            m_attached.store(false);
            // App not running / activation failed: keep retrying; the writer emits silence meanwhile (no desync)
            if (WaitForSingleObject(m_stopEvt, 1500) == WAIT_OBJECT_0) break;
        }
    }
    m_attached.store(false);
    if (comOk) CoUninitialize();
}

// Returns false if it could not attach at all; returns true when an attached session ended (process gone / device lost / stop).
bool ExtraAudioTrack::captureSession(DWORD pid) {
    auto activate = loadActivate();
    if (!activate) return false;

    HANDLE hActEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!hActEvt) return false;
    auto* handler = new ActivateHandler(hActEvt);

    SrActivationParams ap{};
    ap.type = 1;
    ap.loopback.targetPid = pid;
    ap.loopback.mode = 0;
    PROPVARIANT pv{};
    pv.vt = VT_BLOB;
    pv.blob.cbSize = sizeof(ap);
    pv.blob.pBlobData = reinterpret_cast<BYTE*>(&ap);

    IActivateAudioInterfaceAsyncOperation* op = nullptr;
    HRESULT hr = activate(L"VAD\\Process_Loopback", __uuidof(IAudioClient), &pv, handler, &op);
    IAudioClient* client = nullptr;
    HRESULT actResult = hr;
    if (SUCCEEDED(hr) && op) {
        if (WaitForSingleObject(hActEvt, 5000) == WAIT_OBJECT_0) {
            HRESULT actHr = E_FAIL;
            IUnknown* unk = nullptr;
            if (SUCCEEDED(op->GetActivateResult(&actHr, &unk)) && SUCCEEDED(actHr) && unk) {
                unk->QueryInterface(__uuidof(IAudioClient), reinterpret_cast<void**>(&client));
            }
            safeRelease(unk);
            actResult = actHr;
        } else {
            actResult = HRESULT_FROM_WIN32(WAIT_TIMEOUT);
        }
    }
    safeRelease(op);
    handler->Release();
    CloseHandle(hActEvt);
    if (!client) { m_stage.store(2); m_hr.store(static_cast<unsigned long>(actResult)); return false; }

    // float32 48k stereo = exactly what the f32le FFmpeg pipe expects. [I] needs real-hardware validation.
    WAVEFORMATEX wf{};
    wf.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    wf.nChannels = 2;
    wf.nSamplesPerSec = 48000;
    wf.wBitsPerSample = 32;
    wf.nBlockAlign = 8;
    wf.nAvgBytesPerSec = 48000 * 8;
    const DWORD flags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM;
    hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 2000000 /*200 ms*/, 0, &wf, nullptr);
    if (FAILED(hr)) {
        // Format rejected: give up this attempt (captureLoop retries every 1.5 s and the track stays silent meanwhile).
        m_stage.store(3);
        m_hr.store(static_cast<unsigned long>(hr));
        safeRelease(client);
        return false;
    }

    HANDLE hCapEvt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    IAudioCaptureClient* cap = nullptr;
    if (!hCapEvt || FAILED(client->SetEventHandle(hCapEvt)) ||
        FAILED(client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&cap))) || !cap ||
        FAILED(client->Start())) {
        m_stage.store(4);
        safeRelease(cap);
        safeRelease(client);
        if (hCapEvt) CloseHandle(hCapEvt);
        return false;
    }

    HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
    m_attached.store(true);
    m_stage.store(0);
    std::vector<float> conv;
    float runPeak = 0.0f;
    bool lost = false;

    while (!m_stop.load() && !lost) {
        HANDLE waits[3] = {hCapEvt, m_stopEvt, hProc};
        DWORD n = hProc ? 3 : 2;
        DWORD w = WaitForMultipleObjects(n, waits, FALSE, 200);
        if (w == WAIT_OBJECT_0 + 1 || w == WAIT_OBJECT_0 + 2) break; // stop requested / target process exited
        UINT32 pkt = 0;
        while (!m_stop.load()) {
            if (FAILED(cap->GetNextPacketSize(&pkt))) { lost = true; break; }
            if (pkt == 0) break;
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD fl = 0;
            if (FAILED(cap->GetBuffer(&data, &frames, &fl, nullptr, nullptr))) { lost = true; break; }
            size_t floats = static_cast<size_t>(frames) * 2;
            if (floats > 0) {
                if (conv.size() < floats) conv.resize(floats);
                if ((fl & AUDCLNT_BUFFERFLAGS_SILENT) || !data) {
                    std::fill_n(conv.begin(), floats, 0.0f);
                } else {
                    std::memcpy(conv.data(), data, floats * sizeof(float));
                }
                float pk = 0.0f;
                for (size_t i = 0; i < floats; ++i) pk = std::max(pk, std::fabs(conv[i]));
                runPeak = std::max(pk, runPeak * 0.92f);
                m_peak.store(std::min(runPeak, 1.0f), std::memory_order_relaxed);
                // Chunked push (ring rejects count >= capacity); never blocks, drops are counted
                size_t off = 0;
                while (off < floats) {
                    size_t c = std::min<size_t>(floats - off, 16384);
                    if (!m_ring.push(conv.data() + off, c)) m_drops.fetch_add(1, std::memory_order_relaxed);
                    off += c;
                }
                SetEvent(m_dataEvt);
            }
            cap->ReleaseBuffer(frames);
        }
    }

    client->Stop();
    safeRelease(cap);
    safeRelease(client);
    if (hProc) CloseHandle(hProc);
    CloseHandle(hCapEvt);
    m_peak.store(0.0f);
    m_attached.store(false);
    return true;
}

void ExtraAudioTrack::writerLoop() {
    if (m_pipe == INVALID_HANDLE_VALUE) return;
    ConnectNamedPipe(m_pipe, nullptr);

    constexpr size_t kRate = 48000;
    constexpr size_t kAheadFloats = kRate * 2 / 10;   // never run more than 100 ms ahead of wall-clock
    constexpr size_t kBehindFloats = kRate * 2 / 10;  // fill silence once 100 ms behind wall-clock
    constexpr size_t kChunk = 4096;                   // even number: keeps L/R aligned
    float buf[kChunk];

    // Start gate: drop audio until the first video frame entered FFmpeg (same rule as game/mic tracks)
    while (!m_stop.load() && !m_gate->load(std::memory_order_acquire)) {
        m_ring.pop(buf, kChunk);
        WaitForSingleObject(m_dataEvt, 5);
    }
    if (m_stop.load()) return;

    const auto origin = std::chrono::steady_clock::now();
    size_t written = 0; // floats written to the pipe
    auto writeAll = [&](const float* p, size_t count) -> bool {
        DWORD w = 0;
        return WriteFile(m_pipe, p, static_cast<DWORD>(count * sizeof(float)), &w, nullptr) != 0;
    };

    while (true) {
        bool stopping = m_stop.load();
        double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - origin).count();
        size_t expected = (static_cast<size_t>(el * kRate)) * 2;

        size_t popped = 0;
        if (written < expected + kAheadFloats) {
            size_t lim = std::min(kChunk, expected + kAheadFloats - written) & ~size_t(1);
            if (lim) popped = m_ring.pop(buf, lim);
            if (popped) {
                const float vol = m_volume ? std::clamp(m_volume->load(std::memory_order_relaxed), 0.0f, 5.0f) : 1.0f;
                if (vol != 1.0f) for (size_t i = 0; i < popped; ++i) buf[i] *= vol;
                if (!writeAll(buf, popped)) return;
                written += popped;
            }
        }
        if (stopping) {
            if (popped == 0) return; // drained
            continue;
        }
        // App closed / silent source / late data: keep the timeline continuous with zeros
        if (popped == 0 && written + kBehindFloats < expected) {
            size_t z = std::min(kChunk, expected - written) & ~size_t(1);
            std::fill_n(buf, z, 0.0f);
            if (!writeAll(buf, z)) return;
            written += z;
            m_silence.fetch_add(z, std::memory_order_relaxed);
            continue;
        }
        if (popped == 0) WaitForSingleObject(m_dataEvt, 8);
    }
}
