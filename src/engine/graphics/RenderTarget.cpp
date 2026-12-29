#include "engine/graphics/RenderTarget.h"
#include <algorithm>
#include <bit>
#include <glad/glad.h>
#include <stdexcept>
#include <utility>

namespace engine::graphics {
RenderTarget::RenderTarget(Size size, Kind kind, int samples) : size_(size) {
    if (size.width <= 0 || size.height <= 0 || samples < 1 ||
        (kind != Kind::ColorDepth && kind != Kind::ColorDepthAlpha && samples != 1)) {
        throw std::invalid_argument(
            "Render target requires positive dimensions and samples; only regular color targets support MSAA");
    }
    if (samples > 1) {
        int maxSamples = 1;
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        samples_ = std::min(samples, maxSamples);
    }
    glGenFramebuffers(1, &fbo_);
    glGenTextures(1, &texture_);
    const bool effects = kind == Kind::ScreenEffects;
    const bool surfaces = kind == Kind::SceneSurfaces;
    if (kind != Kind::Shadow && !effects) {
        if (samples_ == 1 && kind != Kind::Reflection) {
            glGenTextures(1, &depthTexture_);
        } else {
            glGenRenderbuffers(1, &depth_);
        }
    }
    if (surfaces)
        glGenTextures(1, &surfaceTexture_);
    if (samples_ > 1) {
        glGenFramebuffers(1, &resolveFbo_);
        glGenRenderbuffers(1, &colorBuffer_);
    }
    if (!fbo_ || !texture_ || (kind != Kind::Shadow && !effects && !depth_ && !depthTexture_) ||
        (surfaces && !surfaceTexture_) || (samples_ > 1 && (!resolveFbo_ || !colorBuffer_))) {
        release();
        throw std::runtime_error("Could not allocate render target");
    }
    const bool shadow = kind == Kind::Shadow;
    const bool reflection = kind == Kind::Reflection;
    const bool alpha = kind == Kind::ColorDepthAlpha || surfaces || reflection;
    const GLenum colorFormat = effects ? GL_R8 : reflection ? GL_SRGB8_ALPHA8 : alpha ? GL_RGBA8 : GL_RGB8;
    const GLint colorFilter = reflection || effects ? GL_LINEAR : GL_NEAREST;
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexImage2D(GL_TEXTURE_2D, 0, shadow ? GL_DEPTH_COMPONENT24 : colorFormat, size.width, size.height, 0,
                 shadow    ? GL_DEPTH_COMPONENT
                 : effects ? GL_RED
                 : alpha   ? GL_RGBA
                           : GL_RGB,
                 shadow ? GL_FLOAT : GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    reflection ? GL_LINEAR_MIPMAP_LINEAR
                    : shadow   ? GL_LINEAR
                               : colorFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, shadow ? GL_LINEAR : colorFilter);
    if (reflection) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, maxMipLevel());
        // Allocate the chain without filtering an empty image. The first capture
        // fills level zero before generating its actual reflection mipmaps.
        for (int level = 1; level <= maxMipLevel(); ++level) {
            glTexImage2D(GL_TEXTURE_2D, level, colorFormat, std::max(1, size.width >> level),
                         std::max(1, size.height >> level), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        }
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, shadow ? GL_CLAMP_TO_BORDER : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, shadow ? GL_CLAMP_TO_BORDER : GL_CLAMP_TO_EDGE);
    if (shadow) {
        constexpr float border[] = {1, 1, 1, 1};
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, samples_ > 1 ? resolveFbo_ : fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, shadow ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_,
                           0);
    if (samples_ > 1) {
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            release();
            throw std::runtime_error("Incomplete resolve target");
        }
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glBindRenderbuffer(GL_RENDERBUFFER, colorBuffer_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, colorFormat, size.width, size.height);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &samples_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colorBuffer_);
    }
    if (shadow) {
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
    } else if (depthTexture_) {
        glBindTexture(GL_TEXTURE_2D, depthTexture_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size.width, size.height, 0, GL_DEPTH_COMPONENT,
                     GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTexture_, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
    } else if (depth_) {
        glBindRenderbuffer(GL_RENDERBUFFER, depth_);
        if (samples_ > 1) {
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, GL_DEPTH_COMPONENT24, size.width, size.height);
        } else {
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size.width, size.height);
        }
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
    }
    if (surfaces) {
        glBindTexture(GL_TEXTURE_2D, surfaceTexture_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width, size.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, surfaceTexture_, 0);
        constexpr GLenum buffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, buffers);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete) {
        release();
        throw std::runtime_error("Incomplete render target");
    }
}
RenderTarget::~RenderTarget() {
    release();
}
RenderTarget::RenderTarget(RenderTarget&& other) noexcept {
    *this = std::move(other);
}
RenderTarget& RenderTarget::operator=(RenderTarget&& other) noexcept {
    if (this != &other) {
        release();
        fbo_ = std::exchange(other.fbo_, 0);
        texture_ = std::exchange(other.texture_, 0);
        depth_ = std::exchange(other.depth_, 0);
        depthTexture_ = std::exchange(other.depthTexture_, 0);
        surfaceTexture_ = std::exchange(other.surfaceTexture_, 0);
        resolveFbo_ = std::exchange(other.resolveFbo_, 0);
        colorBuffer_ = std::exchange(other.colorBuffer_, 0);
        samples_ = std::exchange(other.samples_, 1);
        size_ = std::exchange(other.size_, {});
    }
    return *this;
}
void RenderTarget::release() {
    if (fbo_) {
        glDeleteFramebuffers(1, &fbo_);
    }
    if (texture_) {
        glDeleteTextures(1, &texture_);
    }
    if (depth_) {
        glDeleteRenderbuffers(1, &depth_);
    }
    if (depthTexture_) {
        glDeleteTextures(1, &depthTexture_);
    }
    if (surfaceTexture_)
        glDeleteTextures(1, &surfaceTexture_);
    if (resolveFbo_) {
        glDeleteFramebuffers(1, &resolveFbo_);
    }
    if (colorBuffer_) {
        glDeleteRenderbuffers(1, &colorBuffer_);
    }
    fbo_ = texture_ = depth_ = depthTexture_ = surfaceTexture_ = resolveFbo_ = colorBuffer_ = 0;
}
void RenderTarget::bind() const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, size_.width, size_.height);
}
void RenderTarget::resolve() const {
    if (samples_ > 1) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo_);
        glBlitFramebuffer(0, 0, size_.width, size_.height, 0, 0, size_.width, size_.height, GL_COLOR_BUFFER_BIT,
                          GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, samples_ > 1 ? resolveFbo_ : fbo_);
}
void RenderTarget::bindDefault(Size size) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, size.width, size.height);
}
void RenderTarget::generateMipmaps() const {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
}
int RenderTarget::maxMipLevel() const {
    return std::bit_width(static_cast<unsigned int>(std::max(size_.width, size_.height))) - 1;
}
} // namespace engine::graphics
