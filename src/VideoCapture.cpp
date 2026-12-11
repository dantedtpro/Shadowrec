#include "VideoCapture.hpp"
#include "RecorderManager.hpp"
#include <GL/gl.h>
#include <cstring>

using namespace geode::prelude;

#ifndef GL_PIXEL_PACK_BUFFER
#define GL_PIXEL_PACK_BUFFER 0x88EB
#endif
#ifndef GL_STREAM_READ
#define GL_STREAM_READ 0x88E1
#endif
#ifndef GL_READ_ONLY
#define GL_READ_ONLY 0x88B8
#endif

using PFNGLGENBUFFERSPROC = void (APIENTRY*)(GLsizei, GLuint*);
using PFNGLDELETEBUFFERSPROC = void (APIENTRY*)(GLsizei, const GLuint*);
using PFNGLBINDBUFFERPROC = void (APIENTRY*)(GLenum, GLuint);
using PFNGLBUFFERDATAPROC = void (APIENTRY*)(GLenum, ptrdiff_t, const void*, GLenum);
using PFNGLMAPBUFFERPROC = void* (APIENTRY*)(GLenum, GLenum);
using PFNGLUNMAPBUFFERPROC = GLboolean (APIENTRY*)(GLenum);

static PFNGLGENBUFFERSPROC pglGenBuffers = nullptr;
static PFNGLDELETEBUFFERSPROC pglDeleteBuffers = nullptr;
static PFNGLBINDBUFFERPROC pglBindBuffer = nullptr;
static PFNGLBUFFERDATAPROC pglBufferData = nullptr;
static PFNGLMAPBUFFERPROC pglMapBuffer = nullptr;
static PFNGLUNMAPBUFFERPROC pglUnmapBuffer = nullptr;

static bool loadGLFunctions() {
    if (pglGenBuffers) return true;
    pglGenBuffers = reinterpret_cast<PFNGLGENBUFFERSPROC>(wglGetProcAddress("glGenBuffers"));
    pglDeleteBuffers = reinterpret_cast<PFNGLDELETEBUFFERSPROC>(wglGetProcAddress("glDeleteBuffers"));
    pglBindBuffer = reinterpret_cast<PFNGLBINDBUFFERPROC>(wglGetProcAddress("glBindBuffer"));
    pglBufferData = reinterpret_cast<PFNGLBUFFERDATAPROC>(wglGetProcAddress("glBufferData"));
    pglMapBuffer = reinterpret_cast<PFNGLMAPBUFFERPROC>(wglGetProcAddress("glMapBuffer"));
    pglUnmapBuffer = reinterpret_cast<PFNGLUNMAPBUFFERPROC>(wglGetProcAddress("glUnmapBuffer"));
    return pglGenBuffers && pglDeleteBuffers && pglBindBuffer && pglBufferData && pglMapBuffer && pglUnmapBuffer;
}

VideoCapture& VideoCapture::get() { static VideoCapture instance; return instance; }

void VideoCapture::initPBOs(int width, int height) {
    if (!loadGLFunctions()) return;
    destroyPBOs();
    size_t byteSize = static_cast<size_t>(width) * height * 4;
    pglGenBuffers(2, m_pbos);
    for (int i = 0; i < 2; ++i) {
        pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[i]);
        pglBufferData(GL_PIXEL_PACK_BUFFER, byteSize, nullptr, GL_STREAM_READ);
    }
    pglBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    m_pboWidth = width; m_pboHeight = height; m_pboIndex = 0; m_pboPrimed = false;
}

void VideoCapture::destroyPBOs() {
    if (m_pbos[0] != 0 && pglDeleteBuffers) { pglDeleteBuffers(2, m_pbos); m_pbos[0] = m_pbos[1] = 0; }
    m_pboWidth = 0; m_pboHeight = 0; m_pboPrimed = false;
}

void VideoCapture::reset() {
    m_accumulator = 0.0;
    m_lastFrameTime = std::chrono::steady_clock::now();
    m_pboPrimed = false;
}

void VideoCapture::onSwapBuffers() {
    auto& rec = RecorderManager::get();
    if (!rec.isActive()) { if (m_pbos[0] != 0) destroyPBOs(); return; }

    int w = rec.getSrcWidth(); int h = rec.getSrcHeight();
    if (w != m_pboWidth || h != m_pboHeight || m_pbos[0] == 0) { initPBOs(w, h); reset(); }
    if (!pglBindBuffer) return;

    auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - m_lastFrameTime).count();
    m_lastFrameTime = now;
    if (dt > 0.25) dt = 0.25;
    m_accumulator += dt;

    double targetInterval = 1.0 / static_cast<double>(rec.getTargetFPS());
    if (m_accumulator < targetInterval) return;
    while (m_accumulator >= targetInterval) m_accumulator -= targetInterval;

    int nextIndex = (m_pboIndex + 1) % 2;
    size_t byteSize = static_cast<size_t>(w) * h * 4;

    glReadBuffer(GL_BACK);
    pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[m_pboIndex]);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    if (m_pboPrimed) {
        pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[nextIndex]);
        void* ptr = pglMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY);
        if (ptr) {
            std::vector<uint8_t> frameCopy(byteSize);
            std::memcpy(frameCopy.data(), ptr, byteSize);
            pglUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            rec.pushVideoFrame(std::move(frameCopy));
        }
    }
    pglBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    m_pboIndex = nextIndex; m_pboPrimed = true;
}
