#pragma once

#include "TestSupport.h"
#include "engine/graphics/SceneRenderer.h"
#include <algorithm>
#include <array>
#include <glad/glad.h>
#include <vector>

namespace graphics_test {
using engine::graphics::Scene;
using engine::graphics::SceneRenderer;
using engine::graphics::Size;

inline void checkState() {
    GLint value = -1;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &value);
    CHECK(value == 0);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &value);
    CHECK(value == GL_TEXTURE0);
    for (int unit = 0; unit <= 14; ++unit) {
        glGetIntegeri_v(GL_SAMPLER_BINDING, unit, &value);
        CHECK(value == 0);
    }
    glActiveTexture(GL_TEXTURE6);
    glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &value);
    CHECK(value == 0);
    glActiveTexture(GL_TEXTURE0);
    GLboolean writes = GL_FALSE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &writes);
    CHECK(writes && glIsEnabled(GL_DEPTH_TEST) && glIsEnabled(GL_BLEND));
    CHECK(!glIsEnabled(GL_POLYGON_OFFSET_FILL) && !glIsEnabled(GL_CLIP_DISTANCE0));
    CHECK(!glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE) && !glIsEnabled(GL_SAMPLE_COVERAGE));
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &value);
    CHECK(value == 0);
    glGetIntegerv(GL_DEPTH_FUNC, &value);
    CHECK(value == GL_LESS);
    std::array<float, 2> depthRange{};
    glGetFloatv(GL_DEPTH_RANGE, depthRange.data());
    CHECK(depthRange[0] == 0 && depthRange[1] == 1);
    std::array<GLboolean, 4> colorWrites{};
    glGetBooleanv(GL_COLOR_WRITEMASK, colorWrites.data());
    CHECK(std::all_of(colorWrites.begin(), colorWrites.end(), [](auto enabled) { return enabled == GL_TRUE; }));
    CHECK(glGetError() == GL_NO_ERROR);
}

inline std::vector<unsigned char> capture(Size size) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(size.width) * size.height * 3);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, size.width, size.height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    CHECK(glGetError() == GL_NO_ERROR);
    return pixels;
}

inline std::vector<unsigned char> renderFrame(SceneRenderer& renderer, const Scene& scene, Size size) {
    renderer.render(scene, size);
    checkState();
    return capture(size);
}

inline double difference(const auto& a, const auto& b) {
    CHECK(a.size() == b.size() && !a.empty());
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        sum += std::abs(int(a[i]) - int(b[i]));
    return sum / a.size();
}
} // namespace graphics_test
