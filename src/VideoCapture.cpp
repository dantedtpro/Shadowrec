#include "VideoCapture.hpp"
#include "RecorderManager.hpp"
#include "SettingsCache.hpp"
#include <windows.h>
#include <GL/gl.h>
#include <cstring>
#include <cstdlib>
#include <cstdint>

using namespace geode::prelude;

#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif
#ifndef GL_PIXEL_PACK_BUFFER
#define GL_PIXEL_PACK_BUFFER 0x88EB
#endif
#ifndef GL_STREAM_READ
#define GL_STREAM_READ 0x88E1
#endif
#ifndef GL_READ_ONLY
#define GL_READ_ONLY 0x88B8
#endif
#ifndef GL_MAP_READ_BIT
#define GL_MAP_READ_BIT 0x0001
#endif
#ifndef GL_MAP_PERSISTENT_BIT
#define GL_MAP_PERSISTENT_BIT 0x0040
#endif
#ifndef GL_MAP_COHERENT_BIT
#define GL_MAP_COHERENT_BIT 0x0080
#endif
#ifndef GL_CLIENT_STORAGE_BIT
#define GL_CLIENT_STORAGE_BIT 0x0200
#endif
#ifndef GL_SYNC_GPU_COMMANDS_COMPLETE
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#endif
#ifndef GL_ALREADY_SIGNALED
#define GL_ALREADY_SIGNALED 0x911A
#endif
#ifndef GL_CONDITION_SATISFIED
#define GL_CONDITION_SATISFIED 0x911C
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif
#ifndef GL_ACTIVE_TEXTURE
#define GL_ACTIVE_TEXTURE 0x84E0
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

using GLsyncPtr = void*;
using SR_PFNGLGENBUFFERSPROC = void (APIENTRY*)(GLsizei, GLuint*);
using SR_PFNGLDELETEBUFFERSPROC = void (APIENTRY*)(GLsizei, const GLuint*);
using SR_PFNGLBINDBUFFERPROC = void (APIENTRY*)(GLenum, GLuint);
using SR_PFNGLBUFFERDATAPROC = void (APIENTRY*)(GLenum, ptrdiff_t, const void*, GLenum);
using SR_PFNGLBUFFERSTORAGEPROC = void (APIENTRY*)(GLenum, ptrdiff_t, const void*, GLbitfield);
using SR_PFNGLMAPBUFFERPROC = void* (APIENTRY*)(GLenum, GLenum);
using SR_PFNGLMAPBUFFERRANGEPROC = void* (APIENTRY*)(GLenum, ptrdiff_t, ptrdiff_t, GLbitfield);
using SR_PFNGLUNMAPBUFFERPROC = GLboolean (APIENTRY*)(GLenum);
using SR_PFNGLFENCESYNCPROC = GLsyncPtr (APIENTRY*)(GLenum, GLbitfield);
using SR_PFNGLCLIENTWAITSYNCPROC = GLenum (APIENTRY*)(GLsyncPtr, GLbitfield, uint64_t);
using SR_PFNGLDELETESYNCPROC = void (APIENTRY*)(GLsyncPtr);

using SR_PFNGLGENFRAMEBUFFERSPROC = void (APIENTRY*)(GLsizei, GLuint*);
using SR_PFNGLDELETEFRAMEBUFFERSPROC = void (APIENTRY*)(GLsizei, const GLuint*);
using SR_PFNGLBINDFRAMEBUFFERPROC = void (APIENTRY*)(GLenum, GLuint);
using SR_PFNGLFRAMEBUFFERTEXTURE2DPROC = void (APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint);
using SR_PFNGLCHECKFRAMEBUFFERSTATUSPROC = GLenum (APIENTRY*)(GLenum);

using SR_PFNGLCREATESHADERPROC = GLuint (APIENTRY*)(GLenum);
using SR_PFNGLSHADERSOURCEPROC = void (APIENTRY*)(GLuint, GLsizei, const char* const*, const GLint*);
using SR_PFNGLCOMPILESHADERPROC = void (APIENTRY*)(GLuint);
using SR_PFNGLGETSHADERIVPROC = void (APIENTRY*)(GLuint, GLenum, GLint*);
using SR_PFNGLDELETESHADERPROC = void (APIENTRY*)(GLuint);
using SR_PFNGLCREATEPROGRAMPROC = GLuint (APIENTRY*)();
using SR_PFNGLATTACHSHADERPROC = void (APIENTRY*)(GLuint, GLuint);
using SR_PFNGLLINKPROGRAMPROC = void (APIENTRY*)(GLuint);
using SR_PFNGLGETPROGRAMIVPROC = void (APIENTRY*)(GLuint, GLenum, GLint*);
using SR_PFNGLDELETEPROGRAMPROC = void (APIENTRY*)(GLuint);
using SR_PFNGLUSEPROGRAMPROC = void (APIENTRY*)(GLuint);
using SR_PFNGLGETUNIFORMLOCATIONPROC = GLint (APIENTRY*)(GLuint, const char*);
using SR_PFNGLUNIFORM1IPROC = void (APIENTRY*)(GLint, GLint);
using SR_PFNGLUNIFORM2FPROC = void (APIENTRY*)(GLint, GLfloat, GLfloat);
using SR_PFNGLACTIVETEXTUREPROC = void (APIENTRY*)(GLenum);

static SR_PFNGLGENBUFFERSPROC pglGenBuffers = nullptr;
static SR_PFNGLDELETEBUFFERSPROC pglDeleteBuffers = nullptr;
static SR_PFNGLBINDBUFFERPROC pglBindBuffer = nullptr;
static SR_PFNGLBUFFERDATAPROC pglBufferData = nullptr;
static SR_PFNGLBUFFERSTORAGEPROC pglBufferStorage = nullptr;
static SR_PFNGLMAPBUFFERPROC pglMapBuffer = nullptr;
static SR_PFNGLMAPBUFFERRANGEPROC pglMapBufferRange = nullptr;
static SR_PFNGLUNMAPBUFFERPROC pglUnmapBuffer = nullptr;
static SR_PFNGLFENCESYNCPROC pglFenceSync = nullptr;
static SR_PFNGLCLIENTWAITSYNCPROC pglClientWaitSync = nullptr;
static SR_PFNGLDELETESYNCPROC pglDeleteSync = nullptr;

static SR_PFNGLGENFRAMEBUFFERSPROC pglGenFramebuffers = nullptr;
static SR_PFNGLDELETEFRAMEBUFFERSPROC pglDeleteFramebuffers = nullptr;
static SR_PFNGLBINDFRAMEBUFFERPROC pglBindFramebuffer = nullptr;
static SR_PFNGLFRAMEBUFFERTEXTURE2DPROC pglFramebufferTexture2D = nullptr;
static SR_PFNGLCHECKFRAMEBUFFERSTATUSPROC pglCheckFramebufferStatus = nullptr;

static SR_PFNGLCREATESHADERPROC pglCreateShader = nullptr;
static SR_PFNGLSHADERSOURCEPROC pglShaderSource = nullptr;
static SR_PFNGLCOMPILESHADERPROC pglCompileShader = nullptr;
static SR_PFNGLGETSHADERIVPROC pglGetShaderiv = nullptr;
static SR_PFNGLDELETESHADERPROC pglDeleteShader = nullptr;
static SR_PFNGLCREATEPROGRAMPROC pglCreateProgram = nullptr;
static SR_PFNGLATTACHSHADERPROC pglAttachShader = nullptr;
static SR_PFNGLLINKPROGRAMPROC pglLinkProgram = nullptr;
static SR_PFNGLGETPROGRAMIVPROC pglGetProgramiv = nullptr;
static SR_PFNGLDELETEPROGRAMPROC pglDeleteProgram = nullptr;
static SR_PFNGLUSEPROGRAMPROC pglUseProgram = nullptr;
static SR_PFNGLGETUNIFORMLOCATIONPROC pglGetUniformLocation = nullptr;
static SR_PFNGLUNIFORM1IPROC pglUniform1i = nullptr;
static SR_PFNGLUNIFORM2FPROC pglUniform2f = nullptr;
static SR_PFNGLACTIVETEXTUREPROC pglActiveTexture = nullptr;

using SR_PFNGLBLITFRAMEBUFFERPROC = void (APIENTRY*)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
static SR_PFNGLBLITFRAMEBUFFERPROC pglBlitFramebuffer = nullptr;
constexpr GLenum kSrReadFbo = 0x8CA8, kSrDrawFbo = 0x8CA9, kSrDrawBinding = 0x8CA6, kSrReadBinding = 0x8CAA;
constexpr GLenum kSrColor0 = 0x8CE0, kSrFboComplete = 0x8CD5, kSrSampleBuffers = 0x80A8;

static bool loadPBOFunctions() {
    if (pglGenBuffers) return true;
    pglGenBuffers = reinterpret_cast<SR_PFNGLGENBUFFERSPROC>(wglGetProcAddress("glGenBuffers"));
    pglDeleteBuffers = reinterpret_cast<SR_PFNGLDELETEBUFFERSPROC>(wglGetProcAddress("glDeleteBuffers"));
    pglBindBuffer = reinterpret_cast<SR_PFNGLBINDBUFFERPROC>(wglGetProcAddress("glBindBuffer"));
    pglBufferData = reinterpret_cast<SR_PFNGLBUFFERDATAPROC>(wglGetProcAddress("glBufferData"));
    pglBufferStorage = reinterpret_cast<SR_PFNGLBUFFERSTORAGEPROC>(wglGetProcAddress("glBufferStorage"));
    pglMapBuffer = reinterpret_cast<SR_PFNGLMAPBUFFERPROC>(wglGetProcAddress("glMapBuffer"));
    pglMapBufferRange = reinterpret_cast<SR_PFNGLMAPBUFFERRANGEPROC>(wglGetProcAddress("glMapBufferRange"));
    pglUnmapBuffer = reinterpret_cast<SR_PFNGLUNMAPBUFFERPROC>(wglGetProcAddress("glUnmapBuffer"));
    pglFenceSync = reinterpret_cast<SR_PFNGLFENCESYNCPROC>(wglGetProcAddress("glFenceSync"));
    pglClientWaitSync = reinterpret_cast<SR_PFNGLCLIENTWAITSYNCPROC>(wglGetProcAddress("glClientWaitSync"));
    pglDeleteSync = reinterpret_cast<SR_PFNGLDELETESYNCPROC>(wglGetProcAddress("glDeleteSync"));
    return pglGenBuffers && pglDeleteBuffers && pglBindBuffer && pglBufferData && pglMapBuffer && pglUnmapBuffer;
}

static bool loadShaderAndFBOFunctions() {
    if (pglGenFramebuffers) return true;
    pglGenFramebuffers = reinterpret_cast<SR_PFNGLGENFRAMEBUFFERSPROC>(wglGetProcAddress("glGenFramebuffers"));
    pglDeleteFramebuffers = reinterpret_cast<SR_PFNGLDELETEFRAMEBUFFERSPROC>(wglGetProcAddress("glDeleteFramebuffers"));
    pglBindFramebuffer = reinterpret_cast<SR_PFNGLBINDFRAMEBUFFERPROC>(wglGetProcAddress("glBindFramebuffer"));
    pglFramebufferTexture2D = reinterpret_cast<SR_PFNGLFRAMEBUFFERTEXTURE2DPROC>(wglGetProcAddress("glFramebufferTexture2D"));
    pglCheckFramebufferStatus = reinterpret_cast<SR_PFNGLCHECKFRAMEBUFFERSTATUSPROC>(wglGetProcAddress("glCheckFramebufferStatus"));

    pglCreateShader = reinterpret_cast<SR_PFNGLCREATESHADERPROC>(wglGetProcAddress("glCreateShader"));
    pglShaderSource = reinterpret_cast<SR_PFNGLSHADERSOURCEPROC>(wglGetProcAddress("glShaderSource"));
    pglCompileShader = reinterpret_cast<SR_PFNGLCOMPILESHADERPROC>(wglGetProcAddress("glCompileShader"));
    pglGetShaderiv = reinterpret_cast<SR_PFNGLGETSHADERIVPROC>(wglGetProcAddress("glGetShaderiv"));
    pglDeleteShader = reinterpret_cast<SR_PFNGLDELETESHADERPROC>(wglGetProcAddress("glDeleteShader"));
    pglCreateProgram = reinterpret_cast<SR_PFNGLCREATEPROGRAMPROC>(wglGetProcAddress("glCreateProgram"));
    pglAttachShader = reinterpret_cast<SR_PFNGLATTACHSHADERPROC>(wglGetProcAddress("glAttachShader"));
    pglLinkProgram = reinterpret_cast<SR_PFNGLLINKPROGRAMPROC>(wglGetProcAddress("glLinkProgram"));
    pglGetProgramiv = reinterpret_cast<SR_PFNGLGETPROGRAMIVPROC>(wglGetProcAddress("glGetProgramiv"));
    pglDeleteProgram = reinterpret_cast<SR_PFNGLDELETEPROGRAMPROC>(wglGetProcAddress("glDeleteProgram"));
    pglUseProgram = reinterpret_cast<SR_PFNGLUSEPROGRAMPROC>(wglGetProcAddress("glUseProgram"));
    pglGetUniformLocation = reinterpret_cast<SR_PFNGLGETUNIFORMLOCATIONPROC>(wglGetProcAddress("glGetUniformLocation"));
    pglUniform1i = reinterpret_cast<SR_PFNGLUNIFORM1IPROC>(wglGetProcAddress("glUniform1i"));
    pglUniform2f = reinterpret_cast<SR_PFNGLUNIFORM2FPROC>(wglGetProcAddress("glUniform2f"));
    pglActiveTexture = reinterpret_cast<SR_PFNGLACTIVETEXTUREPROC>(wglGetProcAddress("glActiveTexture"));

    return pglGenFramebuffers && pglDeleteFramebuffers && pglBindFramebuffer &&
           pglFramebufferTexture2D && pglCheckFramebufferStatus &&
           pglCreateShader && pglShaderSource && pglCompileShader && pglGetShaderiv && pglDeleteShader &&
           pglCreateProgram && pglAttachShader && pglLinkProgram && pglGetProgramiv && pglDeleteProgram &&
           pglUseProgram && pglGetUniformLocation && pglUniform1i && pglUniform2f && pglActiveTexture;
}

static const char* kNv12VertSrc = R"(
#version 120
void main() {
    gl_Position = gl_Vertex;
}
)";

static const char* kNv12FragSrc = R"(
#version 120
uniform sampler2D uTex;
uniform vec2 uOutSize;

float rgbToY(vec3 c) {
    return (0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b) * (219.0 / 255.0) + (16.0 / 255.0);
}

vec2 rgbToUV(vec3 c) {
    float u = (-0.114572 * c.r - 0.385428 * c.g + 0.500000 * c.b) * (224.0 / 255.0) + (128.0 / 255.0);
    float v = ( 0.500000 * c.r - 0.454153 * c.g - 0.045847 * c.b) * (224.0 / 255.0) + (128.0 / 255.0);
    return vec2(u, v);
}

void main() {
    float ox = floor(gl_FragCoord.x);
    float oy = floor(gl_FragCoord.y);
    float W = uOutSize.x;
    float H = uOutSize.y;

    if (oy < H) {
        float v = 1.0 - (oy + 0.5) / H;
        float x0 = (ox * 4.0 + 0.5) / W;
        float x1 = (ox * 4.0 + 1.5) / W;
        float x2 = (ox * 4.0 + 2.5) / W;
        float x3 = (ox * 4.0 + 3.5) / W;
        float y0 = rgbToY(texture2D(uTex, vec2(x0, v)).rgb);
        float y1 = rgbToY(texture2D(uTex, vec2(x1, v)).rgb);
        float y2 = rgbToY(texture2D(uTex, vec2(x2, v)).rgb);
        float y3 = rgbToY(texture2D(uTex, vec2(x3, v)).rgb);
        gl_FragColor = vec4(y0, y1, y2, y3);
    } else {
        float uvRow = oy - H;
        float v = 1.0 - (uvRow * 2.0 + 1.0) / H;
        float u0 = (ox * 4.0 + 1.0) / W;
        float u1 = (ox * 4.0 + 3.0) / W;
        vec2 uv0 = rgbToUV(texture2D(uTex, vec2(u0, v)).rgb);
        vec2 uv1 = rgbToUV(texture2D(uTex, vec2(u1, v)).rgb);
        gl_FragColor = vec4(uv0.x, uv0.y, uv1.x, uv1.y);
    }
}
)";

VideoCapture& VideoCapture::get() { static VideoCapture instance; return instance; }

void VideoCapture::releasePersistentPbo(int index) {
    if (index >= 0 && index < kNumPBOs) {
        m_pboInUseByWriter[index].store(false, std::memory_order_release);
    }
}

bool VideoCapture::initShaderProgram() {
    if (m_shaderChecked) return m_shaderAvailable;
    m_shaderChecked = true;
    m_shaderAvailable = false;

    if (!loadPBOFunctions() || !loadShaderAndFBOFunctions()) return false;

    GLuint vs = pglCreateShader(GL_VERTEX_SHADER);
    pglShaderSource(vs, 1, &kNv12VertSrc, nullptr);
    pglCompileShader(vs);
    GLint ok = 0;
    pglGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    if (!ok) { pglDeleteShader(vs); return false; }

    GLuint fs = pglCreateShader(GL_FRAGMENT_SHADER);
    pglShaderSource(fs, 1, &kNv12FragSrc, nullptr);
    pglCompileShader(fs);
    pglGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    if (!ok) { pglDeleteShader(vs); pglDeleteShader(fs); return false; }

    GLuint prog = pglCreateProgram();
    pglAttachShader(prog, vs);
    pglAttachShader(prog, fs);
    pglLinkProgram(prog);
    pglDeleteShader(vs);
    pglDeleteShader(fs);

    pglGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { pglDeleteProgram(prog); return false; }

    m_nv12Program = prog;
    m_uTexLoc = pglGetUniformLocation(prog, "uTex");
    m_uOutSizeLoc = pglGetUniformLocation(prog, "uOutSize");
    m_shaderAvailable = (m_uTexLoc >= 0 && m_uOutSizeLoc >= 0);
    return m_shaderAvailable;
}

// Renders a solid red 16x16 frame through the NV12 shader and checks Y/U/V bytes (BT.709 limited range).
// Returns false on any GL error or wrong output so the mod falls back to the BGRA path instead of recording garbage.
static bool nv12SelfTest(GLuint prog, GLint uTex, GLint uOut) {
    constexpr int W = 16, H = 16, FW = W / 4, FH = H * 3 / 2;
    while (glGetError() != GL_NO_ERROR) {}
    GLint prevFbo = 0, prevProg = 0, prevActive = 0, prevPack = 4, vp[4]{0, 0, 0, 0};
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetIntegerv(GL_PACK_ALIGNMENT, &prevPack);
    pglActiveTexture(GL_TEXTURE0);
    GLint prevTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    GLboolean wBlend = glIsEnabled(GL_BLEND), wDepth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean wScis = glIsEnabled(GL_SCISSOR_TEST), wCull = glIsEnabled(GL_CULL_FACE);
    pglBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    unsigned char red[W * H * 3];
    for (int i = 0; i < W * H; ++i) { red[i * 3] = 255; red[i * 3 + 1] = 0; red[i * 3 + 2] = 0; }
    GLuint src = 0, dst = 0, fbo = 0;
    glGenTextures(1, &src);
    glBindTexture(GL_TEXTURE_2D, src);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, W, H, 0, GL_RGB, GL_UNSIGNED_BYTE, red);
    glGenTextures(1, &dst);
    glBindTexture(GL_TEXTURE_2D, dst);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, FW, FH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    pglGenFramebuffers(1, &fbo);
    pglBindFramebuffer(GL_FRAMEBUFFER, fbo);
    pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst, 0);

    bool ok = false;
    if (pglCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        glViewport(0, 0, FW, FH);
        glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE);
        pglUseProgram(prog);
        pglUniform1i(uTex, 0);
        pglUniform2f(uOut, static_cast<GLfloat>(W), static_cast<GLfloat>(H));
        glBindTexture(GL_TEXTURE_2D, src);
        glBegin(GL_QUADS);
        glVertex2f(-1.0f, -1.0f); glVertex2f(1.0f, -1.0f); glVertex2f(1.0f, 1.0f); glVertex2f(-1.0f, 1.0f);
        glEnd();
        unsigned char px[FW * FH * 4]{};
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, FW, FH, GL_RGBA, GL_UNSIGNED_BYTE, px);
        auto closeTo = [](int a, int b) { return std::abs(a - b) <= 6; };
        const int uvOff = H * FW * 4; // first chroma row
        ok = glGetError() == GL_NO_ERROR &&
             closeTo(px[0], 63) && closeTo(px[1], 63) && closeTo(px[2], 63) && closeTo(px[3], 63) &&
             closeTo(px[uvOff], 102) && closeTo(px[uvOff + 1], 240);
    }

    pglUseProgram(prevProg);
    pglBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    if (fbo) pglDeleteFramebuffers(1, &fbo);
    if (src) glDeleteTextures(1, &src);
    if (dst) glDeleteTextures(1, &dst);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    pglActiveTexture(prevActive);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glPixelStorei(GL_PACK_ALIGNMENT, prevPack);
    if (wBlend) glEnable(GL_BLEND);
    if (wDepth) glEnable(GL_DEPTH_TEST);
    if (wScis) glEnable(GL_SCISSOR_TEST);
    if (wCull) glEnable(GL_CULL_FACE);
    while (glGetError() != GL_NO_ERROR) {}
    return ok;
}

bool VideoCapture::ensureGpuNv12Ready() {
    if (!Mod::get()->getSettingValue<bool>("gpu-nv12-shader")) return false;
    if (m_nv12ProbeDone) return m_nv12ProbeOk;
    m_nv12ProbeDone = true;
    m_nv12ProbeOk = false;

    // Require OpenGL >= 3.0 for reliable FBO + NPOT textures + GLSL 1.20
    const char* verStr = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if (!verStr || verStr[0] < '3' || verStr[0] > '9') return false;

    if (!initShaderProgram()) return false;

    // Drain any pre-existing GL errors before probing FBO support
    while (glGetError() != GL_NO_ERROR) {}

    GLint prevTex = 0, prevFbo = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);

    GLuint testTex = 0, testFbo = 0;
    glGenTextures(1, &testTex);
    glBindTexture(GL_TEXTURE_2D, testTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 24, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    pglGenFramebuffers(1, &testFbo);
    pglBindFramebuffer(GL_FRAMEBUFFER, testFbo);
    pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, testTex, 0);

    GLenum fboStatus = pglCheckFramebufferStatus(GL_FRAMEBUFFER);
    GLenum glErr = glGetError();

    pglBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    if (testFbo) pglDeleteFramebuffers(1, &testFbo);
    if (testTex) glDeleteTextures(1, &testTex);

    m_nv12ProbeOk = (fboStatus == GL_FRAMEBUFFER_COMPLETE && glErr == GL_NO_ERROR);
    if (m_nv12ProbeOk) m_nv12ProbeOk = nv12SelfTest(m_nv12Program, m_uTexLoc, m_uOutSizeLoc);
    log::info("ShadowRec: GPU NV12 self-test {}", m_nv12ProbeOk ? "passed" : "FAILED (using BGRA fallback)");
    return m_nv12ProbeOk;
}

static bool createScaleTarget(int w, int h, GLuint& fbo, GLuint& tex) {
    GLint prevTex = 0, prevDraw = 0, prevRead = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glGetIntegerv(kSrDrawBinding, &prevDraw);
    glGetIntegerv(kSrReadBinding, &prevRead);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    pglGenFramebuffers(1, &fbo);
    pglBindFramebuffer(kSrDrawFbo, fbo);
    pglFramebufferTexture2D(kSrDrawFbo, kSrColor0, GL_TEXTURE_2D, tex, 0);
    bool ok = pglCheckFramebufferStatus(kSrDrawFbo) == kSrFboComplete;
    pglBindFramebuffer(kSrDrawFbo, prevDraw);
    pglBindFramebuffer(kSrReadFbo, prevRead);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    return ok;
}

bool VideoCapture::canGpuScale(int srcW, int srcH, int outW, int outH) {
    // Only shrinking, at most 2x per axis (linear filtering aliases beyond that)
    if (outW > srcW || outH > srcH || (outW == srcW && outH == srcH) || outW * 2 < srcW || outH * 2 < srcH) return false;
    if (!loadPBOFunctions() || !loadShaderAndFBOFunctions()) return false;
    if (!pglBlitFramebuffer) pglBlitFramebuffer = reinterpret_cast<SR_PFNGLBLITFRAMEBUFFERPROC>(wglGetProcAddress("glBlitFramebuffer"));
    if (!pglBlitFramebuffer) return false;
    GLint samples = 0;
    glGetIntegerv(kSrSampleBuffers, &samples);
    if (samples != 0) return false; // a multisampled back buffer cannot be blitted with scaling
    while (glGetError() != GL_NO_ERROR) {}
    GLuint fbo = 0, tex = 0;
    bool ok = createScaleTarget(outW, outH, fbo, tex);
    pglDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &tex);
    return ok && glGetError() == GL_NO_ERROR;
}

void VideoCapture::initGpuResources(int srcW, int srcH, int outW, int outH, bool useNv12) {
    if (!loadPBOFunctions()) return;
    destroyGpuResources();
    auto& rec = RecorderManager::get();

    // Build the NV12 target and GPU scale target BEFORE sizing the PBOs: if either fails at the
    // real window size we fall back cleanly to BGRA / FFmpeg scaling instead of mismatching FFmpeg.
    bool wantNv12 = useNv12 && initShaderProgram();
    m_useGpuNv12 = wantNv12;
    if (m_useGpuNv12) {
        GLint prevTex = 0, prevFbo = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
        while (glGetError() != GL_NO_ERROR) {}

        glGenTextures(1, &m_srcTex);
        glBindTexture(GL_TEXTURE_2D, m_srcTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, srcW, srcH, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);

        int fboW = outW / 4;
        int fboH = outH * 3 / 2;
        glGenTextures(1, &m_nv12Tex);
        glBindTexture(GL_TEXTURE_2D, m_nv12Tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, fboW, fboH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

        pglGenFramebuffers(1, &m_nv12Fbo);
        pglBindFramebuffer(GL_FRAMEBUFFER, m_nv12Fbo);
        pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_nv12Tex, 0);

        if (pglCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
            pglBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
            if (m_nv12Fbo) { pglDeleteFramebuffers(1, &m_nv12Fbo); m_nv12Fbo = 0; }
            if (m_nv12Tex) { glDeleteTextures(1, &m_nv12Tex); m_nv12Tex = 0; }
            if (m_srcTex) { glDeleteTextures(1, &m_srcTex); m_srcTex = 0; }
            glBindTexture(GL_TEXTURE_2D, prevTex);
            m_useGpuNv12 = false;
        } else {
            pglBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
            glBindTexture(GL_TEXTURE_2D, prevTex);
        }
    }
    if (wantNv12 && !m_useGpuNv12 && rec.isActive()) {
        // FFmpeg was launched expecting NV12: request a BGRA restart; onSwapBuffers skips frames until then.
        rec.reportGpuNv12RuntimeFailure();
    }

    bool wantScale = !m_useGpuNv12 && rec.isGpuScale();
    if (wantScale) {
        if (!createScaleTarget(outW, outH, m_scaleFbo, m_scaleTex)) {
            if (m_scaleFbo) { pglDeleteFramebuffers(1, &m_scaleFbo); m_scaleFbo = 0; }
            if (m_scaleTex) { glDeleteTextures(1, &m_scaleTex); m_scaleTex = 0; }
            if (rec.isActive()) rec.reportGpuScaleRuntimeFailure();
        }
    }

    m_pboByteSize = m_useGpuNv12
        ? (static_cast<size_t>(outW) * outH * 3 / 2)
        : (m_scaleFbo != 0 ? static_cast<size_t>(outW) * outH * 4 : static_cast<size_t>(srcW) * srcH * 4);

    pglGenBuffers(kNumPBOs, m_pbos);

    // Safely enable Persistent Coherent Mapped PBOs (ZERO glMapBuffer/glUnmapBuffer & ZERO render-thread memcpy!)
    bool persistentSupported = false;
    if (pglBufferStorage && pglMapBufferRange && pglFenceSync && pglClientWaitSync && pglDeleteSync) {
        const char* verStr = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const char* extStr = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        bool gl44Plus = false;
        if (verStr && verStr[0] >= '0' && verStr[0] <= '9') {
            int major = verStr[0] - '0';
            int minor = (verStr[1] == '.' && verStr[2] >= '0' && verStr[2] <= '9') ? (verStr[2] - '0') : 0;
            gl44Plus = (major > 4) || (major == 4 && minor >= 4);
        }
        bool hasExt = (extStr && std::strstr(extStr, "GL_ARB_buffer_storage") != nullptr);
        persistentSupported = (gl44Plus || hasExt);
    }
    m_usePersistent = persistentSupported;

    if (m_usePersistent) {
        while (glGetError() != GL_NO_ERROR) {}
        GLbitfield storageFlags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT | GL_CLIENT_STORAGE_BIT;
        GLbitfield mapFlags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
        for (int i = 0; i < kNumPBOs; ++i) {
            m_pboInUseByWriter[i].store(false, std::memory_order_relaxed);
            m_pboFences[i] = nullptr;
            pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[i]);
            pglBufferStorage(GL_PIXEL_PACK_BUFFER, m_pboByteSize, nullptr, storageFlags);
            if (glGetError() != GL_NO_ERROR) {
                m_usePersistent = false;
                break;
            }
            m_pboMappedPtr[i] = pglMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, m_pboByteSize, mapFlags);
            if (!m_pboMappedPtr[i] || glGetError() != GL_NO_ERROR) {
                m_usePersistent = false;
                break;
            }
        }
        if (!m_usePersistent) {
            // Fallback cleanly to standard PBOs
            for (int i = 0; i < kNumPBOs; ++i) {
                if (m_pboMappedPtr[i]) {
                    pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[i]);
                    pglUnmapBuffer(GL_PIXEL_PACK_BUFFER);
                    m_pboMappedPtr[i] = nullptr;
                }
            }
            pglDeleteBuffers(kNumPBOs, m_pbos);
            pglGenBuffers(kNumPBOs, m_pbos);
        }
    }

    if (!m_usePersistent) {
        for (int i = 0; i < kNumPBOs; ++i) {
            m_pboInUseByWriter[i].store(false, std::memory_order_relaxed);
            m_pboMappedPtr[i] = nullptr;
            m_pboFences[i] = nullptr;
            pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[i]);
            pglBufferData(GL_PIXEL_PACK_BUFFER, m_pboByteSize, nullptr, GL_STREAM_READ);
        }
    }
    while (glGetError() != GL_NO_ERROR) {}
    pglBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    m_cachedSrcW = srcW;
    m_cachedSrcH = srcH;
    m_cachedOutW = outW;
    m_cachedOutH = outH;
    m_pboWriteIndex = 0;
    m_pendHead = m_pendCount = 0;
}

void VideoCapture::destroyGpuResources() {
    if (pglDeleteSync) {
        for (int i = 0; i < kNumPBOs; ++i) {
            if (m_pboFences[i]) { pglDeleteSync(m_pboFences[i]); m_pboFences[i] = nullptr; }
        }
    }
    // Always unmap and clear writer flags (even if a previous persistent setup had partially failed),
    // otherwise a stale mapped pointer or "in use" flag would leak into the next pipeline.
    if (pglUnmapBuffer) {
        bool bound = false;
        for (int i = 0; i < kNumPBOs; ++i) {
            if (m_pboMappedPtr[i] && m_pbos[i] != 0) {
                if (pglBindBuffer) { pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[i]); bound = true; }
                pglUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            }
            m_pboMappedPtr[i] = nullptr;
        }
        if (bound && pglBindBuffer) pglBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    for (int i = 0; i < kNumPBOs; ++i) {
        m_pboInUseByWriter[i].store(false, std::memory_order_relaxed);
        m_pboMappedPtr[i] = nullptr;
        m_pboFences[i] = nullptr;
    }
    if (m_pbos[0] != 0 && pglDeleteBuffers) {
        pglDeleteBuffers(kNumPBOs, m_pbos);
        for (int i = 0; i < kNumPBOs; ++i) m_pbos[i] = 0;
    }
    if (m_nv12Fbo != 0 && pglDeleteFramebuffers) {
        pglDeleteFramebuffers(1, &m_nv12Fbo);
        m_nv12Fbo = 0;
    }
    if (m_nv12Tex != 0) { glDeleteTextures(1, &m_nv12Tex); m_nv12Tex = 0; }
    if (m_srcTex != 0) { glDeleteTextures(1, &m_srcTex); m_srcTex = 0; }
    if (m_scaleFbo != 0 && pglDeleteFramebuffers) { pglDeleteFramebuffers(1, &m_scaleFbo); m_scaleFbo = 0; }
    if (m_scaleTex != 0) { glDeleteTextures(1, &m_scaleTex); m_scaleTex = 0; }
    m_cachedSrcW = m_cachedSrcH = m_cachedOutW = m_cachedOutH = 0;
    m_pendHead = m_pendCount = 0;
    m_pboByteSize = 0;
    m_usePersistent = false;
    m_useGpuNv12 = false;
}

void VideoCapture::reset() {
    m_accumulator = 0.0;
    m_lastFrameTime = std::chrono::steady_clock::now();
    // Callers only reset after the previous session's writer thread was joined/stopped.
    if (pglDeleteSync) {
        for (int i = 0; i < kNumPBOs; ++i) {
            if (m_pboFences[i]) { pglDeleteSync(m_pboFences[i]); m_pboFences[i] = nullptr; }
        }
    }
    for (int i = 0; i < kNumPBOs; ++i) {
        m_pboInUseByWriter[i].store(false, std::memory_order_relaxed);
    }
    m_pendHead = m_pendCount = 0;
}

void VideoCapture::onSwapBuffers() {
    auto& rec = RecorderManager::get();
    if (!rec.isActive()) {
        if (m_pbos[0] != 0 && rec.isWriterIdle()) destroyGpuResources();
        return;
    }

    auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - m_lastFrameTime).count();
    m_lastFrameTime = now;
    if (dt > 0.25) dt = 0.25;
    m_accumulator += dt;

    double targetInterval = 1.0 / static_cast<double>(std::max(1, rec.getTargetFPS()));
    if (m_accumulator + targetInterval * 0.12 < targetInterval) return;
    m_accumulator -= targetInterval;
    if (m_accumulator > targetInterval) m_accumulator = 0.0;
    if (m_accumulator < -targetInterval * 0.5) m_accumulator = -targetInterval * 0.5;

    // Check minimized & window resize ONLY at target capture rate (not 360x/sec!)
    if (SettingsCache::get().pauseWhenMinimized.load(std::memory_order_relaxed)) {
        HWND hwnd = static_cast<HWND>(m_cachedHwnd);
        if (!hwnd || !IsWindow(hwnd)) {
            HDC curDc = wglGetCurrentDC();
            hwnd = curDc ? WindowFromDC(curDc) : nullptr;
            m_cachedHwnd = hwnd;
        }
        bool minimized = (hwnd && IsIconic(hwnd));
        rec.setMinimizedPaused(minimized);
        if (minimized) return;
    } else {
        rec.setMinimizedPaused(false);
    }

    auto* eglView = CCEGLView::sharedOpenGLView();
    if (!eglView) return;
    auto liveSz = eglView->getFrameSize();
    int liveW = static_cast<int>(liveSz.width) & ~3;
    int liveH = static_cast<int>(liveSz.height) & ~1;
    if (liveW > 0 && liveH > 0 && (liveW != rec.getSrcWidth() || liveH != rec.getSrcHeight())) {
        rec.handleWindowResize(liveW, liveH);
        return;
    }

    int srcW = rec.getSrcWidth();
    int srcH = rec.getSrcHeight();
    int outW = rec.getOutWidth();
    int outH = rec.getOutHeight();
    bool wantNv12 = rec.isNv12Pipeline();

    if (srcW != m_cachedSrcW || srcH != m_cachedSrcH || outW != m_cachedOutW || outH != m_cachedOutH || m_pbos[0] == 0 ||
        (m_scaleFbo != 0) != rec.isGpuScale()) {
        initGpuResources(srcW, srcH, outW, outH, wantNv12);
        reset();
    }
    // A runtime pipeline failure was just reported: skip frames until the main thread restarts
    // the session with the safe format, so we never feed mismatched frame sizes to FFmpeg.
    if ((wantNv12 && !m_useGpuNv12) || (rec.isGpuScale() && m_scaleFbo == 0)) return;
    if (!pglBindBuffer || m_pbos[0] == 0) return;

    int writeIdx = m_pboWriteIndex;
    int readIdx = (m_pboWriteIndex + 1) % kNumPBOs;

    // In persistent mode, skip write if writer thread is still streaming this PBO slot (never stall GD!)
    if (m_usePersistent && m_pboInUseByWriter[writeIdx].load(std::memory_order_acquire)) {
        return;
    }

    if (m_pendCount >= kNumPBOs) {
        int o = m_pendIdx[m_pendHead];
        if (m_pboFences[o] && pglDeleteSync) { pglDeleteSync(m_pboFences[o]); m_pboFences[o] = nullptr; }
        m_pendHead = (m_pendHead + 1) % kNumPBOs;
        --m_pendCount;
    }

    GLint prevPackAlign = 4;
    glGetIntegerv(GL_PACK_ALIGNMENT, &prevPackAlign);
    glPixelStorei(GL_PACK_ALIGNMENT, m_useGpuNv12 ? 1 : 4);

    if (m_useGpuNv12 && m_nv12Fbo != 0) {
        int fboW = outW / 4;
        int fboH = outH * 3 / 2;

        GLint prevProgram = 0, prevFbo = 0, prevActiveTex = 0, prevTex2D = 0;
        GLint prevViewport[4]{0, 0, 0, 0};
        glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
        glGetIntegerv(GL_VIEWPORT, prevViewport);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTex);
        pglActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex2D);

        GLboolean wasBlend = glIsEnabled(GL_BLEND);
        GLboolean wasDepth = glIsEnabled(GL_DEPTH_TEST);
        GLboolean wasScissor = glIsEnabled(GL_SCISSOR_TEST);
        GLboolean wasCull = glIsEnabled(GL_CULL_FACE);

        glReadBuffer(GL_BACK);
        glBindTexture(GL_TEXTURE_2D, m_srcTex);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, srcW, srcH);

        pglBindFramebuffer(GL_FRAMEBUFFER, m_nv12Fbo);
        glViewport(0, 0, fboW, fboH);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_CULL_FACE);

        pglUseProgram(m_nv12Program);
        pglUniform1i(m_uTexLoc, 0);
        pglUniform2f(m_uOutSizeLoc, static_cast<GLfloat>(outW), static_cast<GLfloat>(outH));

        glBegin(GL_QUADS);
        glVertex2f(-1.0f, -1.0f);
        glVertex2f( 1.0f, -1.0f);
        glVertex2f( 1.0f,  1.0f);
        glVertex2f(-1.0f,  1.0f);
        glEnd();

        pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[writeIdx]);
        glReadPixels(0, 0, fboW, fboH, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

        pglUseProgram(prevProgram);
        pglBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
        glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
        if (wasBlend) glEnable(GL_BLEND);
        if (wasDepth) glEnable(GL_DEPTH_TEST);
        if (wasScissor) glEnable(GL_SCISSOR_TEST);
        if (wasCull) glEnable(GL_CULL_FACE);
        glBindTexture(GL_TEXTURE_2D, prevTex2D);
        pglActiveTexture(prevActiveTex);
    } else {
        // GL_BGRA is native 32-bit aligned GPU DMA on Windows (avoids slow driver RGB24 swizzle)
        glReadBuffer(GL_BACK);
        pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[writeIdx]);
        if (m_scaleFbo != 0) {
            // Shrink on the video card, then read back the small image only
            GLint prevDraw = 0, prevRead = 0;
            glGetIntegerv(kSrDrawBinding, &prevDraw);
            glGetIntegerv(kSrReadBinding, &prevRead);
            GLboolean wasScissor = glIsEnabled(GL_SCISSOR_TEST);
            if (wasScissor) glDisable(GL_SCISSOR_TEST);
            pglBindFramebuffer(kSrDrawFbo, m_scaleFbo);
            pglBlitFramebuffer(0, 0, srcW, srcH, 0, 0, outW, outH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            pglBindFramebuffer(kSrReadFbo, m_scaleFbo);
            glReadBuffer(kSrColor0);
            glReadPixels(0, 0, outW, outH, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
            pglBindFramebuffer(kSrReadFbo, prevRead);
            pglBindFramebuffer(kSrDrawFbo, prevDraw);
            if (wasScissor) glEnable(GL_SCISSOR_TEST);
        } else {
            glReadPixels(0, 0, srcW, srcH, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
        }
    }

    const bool hasFence = (pglFenceSync && pglClientWaitSync && pglDeleteSync);
    if (m_pboFences[writeIdx] && pglDeleteSync) pglDeleteSync(m_pboFences[writeIdx]);
    m_pboFences[writeIdx] = hasFence ? pglFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0) : nullptr;
    m_pendIdx[(m_pendHead + m_pendCount) % kNumPBOs] = writeIdx;
    ++m_pendCount;

    // Deliver readbacks strictly in order, as soon as the GPU finished them (min latency, never blocks).
    for (int delivered = 0; delivered < 2 && m_pendCount > 0; ++delivered) {
        int ri = m_pendIdx[m_pendHead];
        bool ready = true;
        if (hasFence && m_pboFences[ri]) {
            GLenum st = pglClientWaitSync(m_pboFences[ri], 0, 0);
            ready = (st == GL_ALREADY_SIGNALED || st == GL_CONDITION_SATISFIED);
        } else if (!hasFence) {
            ready = (m_pendCount >= 3);
        }
        if (!ready) break;
        if (m_pboFences[ri]) { pglDeleteSync(m_pboFences[ri]); m_pboFences[ri] = nullptr; }
        m_pendHead = (m_pendHead + 1) % kNumPBOs;
        --m_pendCount;
        if (m_usePersistent) {
            m_pboInUseByWriter[ri].store(true, std::memory_order_release);
            rec.pushDirectPboFrame(ri, m_pboMappedPtr[ri], m_pboByteSize);
        } else {
            pglBindBuffer(GL_PIXEL_PACK_BUFFER, m_pbos[ri]);
            if (void* ptr = pglMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY)) {
                auto frameCopy = rec.acquireFrameBuffer(m_pboByteSize);
                std::memcpy(frameCopy.data(), ptr, m_pboByteSize);
                pglUnmapBuffer(GL_PIXEL_PACK_BUFFER);
                rec.pushVideoFrame(std::move(frameCopy));
            }
        }
    }

    pglBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, prevPackAlign);
    m_pboWriteIndex = (m_pboWriteIndex + 1) % kNumPBOs;
}
