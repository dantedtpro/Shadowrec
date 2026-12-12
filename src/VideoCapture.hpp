#pragma once
#include <Geode/Geode.hpp>
#include <chrono>
#include <atomic>

class VideoCapture {
public:
    static VideoCapture& get();
    void onSwapBuffers();
    void reset();
    bool ensureGpuNv12Ready();
    bool isUsingGpuNv12() const { return m_useGpuNv12; }
    bool isUsingPersistentPBO() const { return m_usePersistent; }
    void releasePersistentPbo(int index);

private:
    VideoCapture() = default;
    bool initShaderProgram();
    void initGpuResources(int srcW, int srcH, int outW, int outH, bool useNv12);
    void destroyGpuResources();

    static constexpr int kNumPBOs = 4;
    unsigned int m_pbos[kNumPBOs]{0, 0, 0, 0};
    void* m_pboMappedPtr[kNumPBOs]{nullptr, nullptr, nullptr, nullptr};
    void* m_pboFences[kNumPBOs]{nullptr, nullptr, nullptr, nullptr};
    std::atomic<bool> m_pboInUseByWriter[kNumPBOs]{false, false, false, false};

    unsigned int m_srcTex = 0;
    unsigned int m_nv12Fbo = 0;
    unsigned int m_nv12Tex = 0;
    unsigned int m_nv12Program = 0;
    int m_uTexLoc = -1;
    int m_uOutSizeLoc = -1;

    int m_pboWriteIndex = 0;
    int m_pboPrimedCount = 0;
    int m_cachedSrcW = 0;
    int m_cachedSrcH = 0;
    int m_cachedOutW = 0;
    int m_cachedOutH = 0;
    size_t m_pboByteSize = 0;
    bool m_useGpuNv12 = false;
    bool m_usePersistent = false;
    bool m_shaderChecked = false;
    bool m_shaderAvailable = false;
    bool m_nv12ProbeDone = false;
    bool m_nv12ProbeOk = false;

    std::chrono::steady_clock::time_point m_lastFrameTime{};
    double m_accumulator = 0.0;
    void* m_cachedHwnd = nullptr;
};
