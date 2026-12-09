// Headless OpenGL for TOfflineGL: an EGL (Mesa surfaceless platform) context
// rendering into a framebuffer object. Used by toonzscript when no windowing
// system is available (QT_QPA_PLATFORM=offscreen), where Qt cannot create GL
// contexts and OpenToonz's QtOfflineGL would crash.

#include "eglofflinegl.h"

#include "tofflinegl.h"
#include "traster.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>

#include <QMutex>
#include <cstdio>
#include <cstring>

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_DEPTH24_STENCIL8 0x88F0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif

namespace {

typedef void (*PFNGENFB)(GLsizei, GLuint *);
typedef void (*PFNBINDFB)(GLenum, GLuint);
typedef void (*PFNRBSTORAGE)(GLenum, GLenum, GLsizei, GLsizei);
typedef void (*PFNFBRB)(GLenum, GLenum, GLenum, GLuint);
typedef GLenum (*PFNCHECKFB)(GLenum);
typedef void (*PFNDELFB)(GLsizei, const GLuint *);

struct GLFuncs {
  PFNGENFB genFramebuffers, genRenderbuffers;
  PFNBINDFB bindFramebuffer, bindRenderbuffer;
  PFNRBSTORAGE renderbufferStorage;
  PFNFBRB framebufferRenderbuffer;
  PFNCHECKFB checkFramebufferStatus;
  PFNDELFB deleteFramebuffers, deleteRenderbuffers;
  bool loaded = false;
  void load() {
    if (loaded) return;
    genFramebuffers  = (PFNGENFB)eglGetProcAddress("glGenFramebuffers");
    genRenderbuffers = (PFNGENFB)eglGetProcAddress("glGenRenderbuffers");
    bindFramebuffer  = (PFNBINDFB)eglGetProcAddress("glBindFramebuffer");
    bindRenderbuffer = (PFNBINDFB)eglGetProcAddress("glBindRenderbuffer");
    renderbufferStorage =
        (PFNRBSTORAGE)eglGetProcAddress("glRenderbufferStorage");
    framebufferRenderbuffer =
        (PFNFBRB)eglGetProcAddress("glFramebufferRenderbuffer");
    checkFramebufferStatus =
        (PFNCHECKFB)eglGetProcAddress("glCheckFramebufferStatus");
    deleteFramebuffers = (PFNDELFB)eglGetProcAddress("glDeleteFramebuffers");
    deleteRenderbuffers =
        (PFNDELFB)eglGetProcAddress("glDeleteRenderbuffers");
    loaded = true;
  }
} gl;

EGLDisplay g_display = EGL_NO_DISPLAY;
EGLConfig g_config   = 0;
QMutex g_mutex;

bool initDisplay() {
  if (g_display != EGL_NO_DISPLAY) return true;
  PFNEGLGETPLATFORMDISPLAYEXTPROC getPlatformDisplay =
      (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress(
          "eglGetPlatformDisplayEXT");
  EGLDisplay dpy = EGL_NO_DISPLAY;
  if (getPlatformDisplay)
    dpy = getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY,
                             nullptr);
  if (dpy == EGL_NO_DISPLAY) dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (dpy == EGL_NO_DISPLAY) return false;
  EGLint major, minor;
  if (!eglInitialize(dpy, &major, &minor)) return false;
  if (!eglBindAPI(EGL_OPENGL_API)) return false;
  // surfaceless rendering into FBOs: no EGLConfig needed
  // (EGL_KHR_no_config_context / EGL_MESA_configless_context)
  g_config = (EGLConfig)0;
  g_display = dpy;
  return true;
}

class EglOfflineGL final : public TOfflineGL::Imp {
public:
  EGLContext m_context = EGL_NO_CONTEXT;
  GLuint m_fbo = 0, m_color = 0, m_depth = 0;

  EglOfflineGL(const TDimension &size,
               std::shared_ptr<TOfflineGL::Imp> shared)
      : TOfflineGL::Imp(size.lx, size.ly) {
    createContext(size, shared);
    makeCurrent();
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  }

  ~EglOfflineGL() override {
    if (m_context == EGL_NO_CONTEXT) return;
    QMutexLocker lock(&g_mutex);
    if (eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, m_context)) {
      if (m_fbo) gl.deleteFramebuffers(1, &m_fbo);
      if (m_color) gl.deleteRenderbuffers(1, &m_color);
      if (m_depth) gl.deleteRenderbuffers(1, &m_depth);
      eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                     EGL_NO_CONTEXT);
    }
    eglDestroyContext(g_display, m_context);
  }

  void createContext(TDimension size,
                     std::shared_ptr<TOfflineGL::Imp> shared) override {
    QMutexLocker lock(&g_mutex);
    if (!initDisplay()) {
      fprintf(stderr, "toonzscript: cannot initialize EGL\n");
      return;
    }
    // the bound API is per-thread state (contexts are created on render
    // worker threads too)
    eglBindAPI(EGL_OPENGL_API);
    EGLContext share = EGL_NO_CONTEXT;
    if (EglOfflineGL *s = dynamic_cast<EglOfflineGL *>(shared.get()))
      share = s->m_context;
    const EGLint ctxAttribs[] = {
        EGL_CONTEXT_OPENGL_PROFILE_MASK,
        EGL_CONTEXT_OPENGL_COMPATIBILITY_PROFILE_BIT, EGL_NONE};
    m_context = eglCreateContext(g_display, g_config, share, ctxAttribs);
    if (m_context == EGL_NO_CONTEXT)
      m_context = eglCreateContext(g_display, g_config, share, nullptr);
    if (m_context == EGL_NO_CONTEXT) {
      fprintf(stderr, "toonzscript: eglCreateContext failed (0x%x)\n",
              eglGetError());
      return;
    }
    if (!eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                        m_context)) {
      fprintf(stderr, "toonzscript: eglMakeCurrent failed (0x%x)\n",
              eglGetError());
      return;
    }
    gl.load();
    gl.genFramebuffers(1, &m_fbo);
    gl.bindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    gl.genRenderbuffers(1, &m_color);
    gl.bindRenderbuffer(GL_RENDERBUFFER, m_color);
    gl.renderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size.lx, size.ly);
    gl.framebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_RENDERBUFFER, m_color);
    gl.genRenderbuffers(1, &m_depth);
    gl.bindRenderbuffer(GL_RENDERBUFFER, m_depth);
    gl.renderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, size.lx,
                           size.ly);
    gl.framebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                               GL_RENDERBUFFER, m_depth);
    if (gl.checkFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
      fprintf(stderr, "toonzscript: incomplete framebuffer\n");
    glViewport(0, 0, size.lx, size.ly);
  }

  void makeCurrent() override {
    if (m_context == EGL_NO_CONTEXT) return;
    if (eglGetCurrentContext() == m_context) return;
    eglBindAPI(EGL_OPENGL_API);
    if (!eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, m_context))
      fprintf(stderr, "toonzscript: eglMakeCurrent failed (0x%x)\n",
              eglGetError());
    gl.bindFramebuffer(GL_FRAMEBUFFER, m_fbo);
  }

  void doneCurrent() override {
    if (eglGetCurrentContext() == m_context)
      eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                     EGL_NO_CONTEXT);
  }

  void getRaster(TRaster32P raster) override {
    makeCurrent();
    glFinish();
    int lx = std::min(raster->getLx(), m_lx);
    int ly = std::min(raster->getLy(), m_ly);
    raster->lock();
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, raster->getWrap());
    glReadPixels(0, 0, lx, ly, GL_BGRA, GL_UNSIGNED_BYTE,
                 raster->getRawData());
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    raster->unlock();
  }
};

std::shared_ptr<TOfflineGL::Imp> eglGenerator(
    const TDimension &dim, std::shared_ptr<TOfflineGL::Imp> shared) {
  return std::make_shared<EglOfflineGL>(dim, shared);
}

}  // namespace

bool installEglOfflineGL() {
  {
    QMutexLocker lock(&g_mutex);
    if (!initDisplay()) return false;
  }
  TOfflineGL::defineImpGenerator(eglGenerator);
  return true;
}
