#include "dmabuf_texture.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <QOpenGLContext>
#include <QOpenGLFunctions>

namespace ps2clock {

namespace {

constexpr EGLint kFourccXbgr8888 = 0x34324258;

struct Egl {
    PFNEGLCREATEIMAGEKHRPROC createImage = nullptr;
    PFNEGLDESTROYIMAGEKHRPROC destroyImage = nullptr;
    PFNEGLQUERYDMABUFMODIFIERSEXTPROC queryModifiers = nullptr;
    PFNGLEGLIMAGETARGETTEXTURE2DOESPROC targetTexture = nullptr;
};

const Egl& egl() {
    static const Egl functions{
        reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(eglGetProcAddress("eglCreateImageKHR")),
        reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(eglGetProcAddress("eglDestroyImageKHR")),
        reinterpret_cast<PFNEGLQUERYDMABUFMODIFIERSEXTPROC>(eglGetProcAddress("eglQueryDmaBufModifiersEXT")),
        reinterpret_cast<PFNGLEGLIMAGETARGETTEXTURE2DOESPROC>(eglGetProcAddress("glEGLImageTargetTexture2DOES")),
    };
    return functions;
}

}

std::vector<uint64_t> DmabufTexture::acceptedModifiers() {
    const EGLDisplay display = eglGetCurrentDisplay();
    if (display == EGL_NO_DISPLAY || !egl().queryModifiers) return {};
    EGLint count = 0;
    if (!egl().queryModifiers(display, kFourccXbgr8888, 0, nullptr, nullptr, &count) || count <= 0) return {};
    std::vector<EGLuint64KHR> modifiers(static_cast<size_t>(count));
    std::vector<EGLBoolean> externalOnly(static_cast<size_t>(count));
    egl().queryModifiers(display, kFourccXbgr8888, count, modifiers.data(), externalOnly.data(), &count);
    std::vector<uint64_t> out;
    for (EGLint i = 0; i < count; ++i)
        if (!externalOnly[static_cast<size_t>(i)]) out.push_back(modifiers[static_cast<size_t>(i)]);
    return out;
}

std::unique_ptr<DmabufTexture> DmabufTexture::import(QQuickWindow* window, const wallpaper::ExportedImage& image) {
    QOpenGLContext* context = QOpenGLContext::currentContext();
    const EGLDisplay display = eglGetCurrentDisplay();
    if (!context || display == EGL_NO_DISPLAY || !egl().createImage || !egl().targetTexture || image.fd < 0) return nullptr;
    const EGLint attributes[] = {
        EGL_WIDTH, static_cast<EGLint>(image.width),
        EGL_HEIGHT, static_cast<EGLint>(image.height),
        EGL_LINUX_DRM_FOURCC_EXT, static_cast<EGLint>(image.fourcc),
        EGL_DMA_BUF_PLANE0_FD_EXT, image.fd,
        EGL_DMA_BUF_PLANE0_OFFSET_EXT, static_cast<EGLint>(image.offset),
        EGL_DMA_BUF_PLANE0_PITCH_EXT, static_cast<EGLint>(image.stride),
        EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, static_cast<EGLint>(image.modifier & 0xFFFFFFFFu),
        EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, static_cast<EGLint>(image.modifier >> 32),
        EGL_NONE,
    };
    const EGLImageKHR eglImage = egl().createImage(display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attributes);
    if (eglImage == EGL_NO_IMAGE_KHR) return nullptr;

    std::unique_ptr<DmabufTexture> out(new DmabufTexture);
    out->m_display = display;
    out->m_image = eglImage;
    out->m_size = QSize(static_cast<int>(image.width), static_cast<int>(image.height));
    QOpenGLFunctions* gl = context->functions();
    gl->glGenTextures(1, &out->m_name);
    gl->glBindTexture(GL_TEXTURE_2D, out->m_name);
    egl().targetTexture(GL_TEXTURE_2D, eglImage);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->glBindTexture(GL_TEXTURE_2D, 0);
    out->m_texture.reset(QNativeInterface::QSGOpenGLTexture::fromNative(out->m_name, window, out->m_size));
    out->m_texture->setFiltering(QSGTexture::Linear);
    return out;
}

DmabufTexture::~DmabufTexture() {
    m_texture.reset();
    if (QOpenGLContext* context = QOpenGLContext::currentContext(); context && m_name) context->functions()->glDeleteTextures(1, &m_name);
    if (m_image && egl().destroyImage) egl().destroyImage(static_cast<EGLDisplay>(m_display), static_cast<EGLImageKHR>(m_image));
}

}
