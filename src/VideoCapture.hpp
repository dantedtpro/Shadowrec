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
    // True if the back buffer can be shrunk to outW x outH on the video card before reading it back.
    bool canGpuScale(int srcW, int srcH, int outW, int outH);
    bool isUsingGpuNv12() const { return m_useGpuNv12; }
    bool isUsingPersistentPBO() const { return m_usePersistent; }
    void releasePersistentPbo(int index);

private:
    VideoCapture() = default;
    bool initShaderProgram();
    void initGpuResources(int srcW, int srcH, int outW, int outH, bool useNv12);
    void destroyGpuResources();

    static constexpr int kNumPBOs = 6;
    unsigned int m_pbos[kNumPBOs]{};
    void* m_pboMappedPtr[kNumPBOs]{};
    void* m_pboFences[kNumPBOs]{};
    std::atomic<bool> m_pboInUseByWriter[kNumPBOs]{};

    unsigned int m_srcTex = 0;
    unsigned int m_scaleFbo = 0;
    unsigned int m_scaleTex = 0;
    unsigned int m_nv12Fbo = 0;
    unsigned int m_nv12Tex = 0;
    unsigned int m_nv12Program = 0;
    int m_uTexLoc = -1;
    int m_uOutSizeLoc = -1;

    int m_pendIdx[kNumPBOs]{};
    int m_pendHead = 0;
    int m_pendCount = 0;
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
