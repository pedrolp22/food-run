#include "MenuModels.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace app {
using engine::assets::ModelData;
using engine::assets::PrimitiveData;
using engine::math::Vec3;

namespace {
// Five-by-seven pixel glyphs. Neighboring pixels meet to form a single, solid letter.
constexpr std::array<std::array<std::string_view, 7>, 26> kMenuGlyphs = {{
    {"01110", "10001", "10001", "11111", "10001", "10001", "10001"}, // A
    {"11110", "10001", "10001", "11110", "10001", "10001", "11110"}, // B
    {"01111", "10000", "10000", "10000", "10000", "10000", "01111"}, // C
    {"11110", "10001", "10001", "10001", "10001", "10001", "11110"}, // D
    {"11111", "10000", "10000", "11110", "10000", "10000", "11111"}, // E
    {"11111", "10000", "10000", "11110", "10000", "10000", "10000"}, // F
    {"01111", "10000", "10000", "10111", "10001", "10001", "01111"}, // G
    {"10001", "10001", "10001", "11111", "10001", "10001", "10001"}, // H
    {"11111", "00100", "00100", "00100", "00100", "00100", "11111"}, // I
    {"00111", "00010", "00010", "00010", "10010", "10010", "01100"}, // J
    {"10001", "10010", "10100", "11000", "10100", "10010", "10001"}, // K
    {"10000", "10000", "10000", "10000", "10000", "10000", "11111"}, // L
    {"10001", "11011", "10101", "10101", "10001", "10001", "10001"}, // M
    {"10001", "11001", "10101", "10011", "10001", "10001", "10001"}, // N
    {"01110", "10001", "10001", "10001", "10001", "10001", "01110"}, // O
    {"11110", "10001", "10001", "11110", "10000", "10000", "10000"}, // P
    {"01110", "10001", "10001", "10001", "10101", "10010", "01101"}, // Q
    {"11110", "10001", "10001", "11110", "10100", "10010", "10001"}, // R
    {"01111", "10000", "10000", "01110", "00001", "00001", "11110"}, // S
    {"11111", "00100", "00100", "00100", "00100", "00100", "00100"}, // T
    {"10001", "10001", "10001", "10001", "10001", "10001", "01110"}, // U
    {"10001", "10001", "10001", "10001", "10001", "01010", "00100"}, // V
    {"10001", "10001", "10001", "10101", "10101", "10101", "01010"}, // W
    {"10001", "10001", "01010", "00100", "01010", "10001", "10001"}, // X
    {"10001", "10001", "01010", "00100", "00100", "00100", "00100"}, // Y
    {"11111", "00001", "00010", "00100", "01000", "10000", "11111"}, // Z
}};
constexpr std::array<std::array<std::string_view, 7>, 26> kMenuLowercaseGlyphs = {{
    {"00000", "00000", "01110", "00001", "01111", "10001", "01111"}, // a
    {"10000", "10000", "10110", "11001", "10001", "10001", "11110"}, // b
    {"00000", "00000", "01111", "10000", "10000", "10000", "01111"}, // c
    {"00001", "00001", "01101", "10011", "10001", "10001", "01111"}, // d
    {"00000", "00000", "01110", "10001", "11111", "10000", "01111"}, // e
    {"00110", "01001", "01000", "11100", "01000", "01000", "01000"}, // f
    {"00000", "01111", "10001", "10001", "01111", "00001", "01110"}, // g
    {"10000", "10000", "10110", "11001", "10001", "10001", "10001"}, // h
    {"00100", "00000", "01100", "00100", "00100", "00100", "01110"}, // i
    {"00010", "00000", "00110", "00010", "00010", "10010", "01100"}, // j
    {"10000", "10000", "10010", "10100", "11000", "10100", "10010"}, // k
    {"01100", "00100", "00100", "00100", "00100", "00100", "01110"}, // l
    {"00000", "00000", "11010", "10101", "10101", "10101", "10101"}, // m
    {"00000", "00000", "10110", "11001", "10001", "10001", "10001"}, // n
    {"00000", "00000", "01110", "10001", "10001", "10001", "01110"}, // o
    {"00000", "11110", "10001", "10001", "11110", "10000", "10000"}, // p
    {"00000", "01111", "10001", "10001", "01111", "00001", "00001"}, // q
    {"00000", "00000", "10110", "11001", "10000", "10000", "10000"}, // r
    {"00000", "00000", "01111", "10000", "01110", "00001", "11110"}, // s
    {"00100", "00100", "11111", "00100", "00100", "00101", "00010"}, // t
    {"00000", "00000", "10001", "10001", "10001", "10011", "01101"}, // u
    {"00000", "00000", "10001", "10001", "10001", "01010", "00100"}, // v
    {"00000", "00000", "10001", "10001", "10101", "10101", "01010"}, // w
    {"00000", "00000", "10001", "01010", "00100", "01010", "10001"}, // x
    {"00000", "10001", "10001", "10001", "01111", "00001", "01110"}, // y
    {"00000", "00000", "11111", "00010", "00100", "01000", "11111"}, // z
}};
constexpr std::array<std::array<std::string_view, 7>, 10> kMenuDigits = {{
    {"01110", "10001", "10011", "10101", "11001", "10001", "01110"},
    {"00100", "01100", "00100", "00100", "00100", "00100", "01110"},
    {"01110", "10001", "00001", "00010", "00100", "01000", "11111"},
    {"11110", "00001", "00001", "01110", "00001", "00001", "11110"},
    {"00010", "00110", "01010", "10010", "11111", "00010", "00010"},
    {"11111", "10000", "10000", "11110", "00001", "00001", "11110"},
    {"01110", "10000", "10000", "11110", "10001", "10001", "01110"},
    {"11111", "00001", "00010", "00100", "01000", "01000", "01000"},
    {"01110", "10001", "10001", "01110", "10001", "10001", "01110"},
    {"01110", "10001", "10001", "01111", "00001", "00001", "01110"},
}};
constexpr std::array<std::string_view, 7> kMenuLess = {"00001", "00010", "00100", "01000", "00100", "00010", "00001"};
constexpr std::array<std::string_view, 7> kMenuGreater = {"10000", "01000", "00100", "00010",
                                                          "00100", "01000", "10000"};
constexpr std::array<std::string_view, 7> kMenuPercent = {"11001", "11010", "00010", "00100",
                                                          "01000", "01011", "10011"};
constexpr std::array<std::string_view, 7> kMenuColon = {"00000", "00100", "00100", "00000", "00100", "00100", "00000"};
constexpr std::array<std::string_view, 7> kMenuExclamation = {"00100", "00100", "00100", "00100",
                                                              "00100", "00000", "00100"};
constexpr std::array<std::string_view, 7> kMenuSlash = {"00001", "00010", "00010", "00100", "01000", "01000", "10000"};
constexpr std::array<std::string_view, 7> kMenuDash = {"00000", "00000", "00000", "01110", "00000", "00000", "00000"};

const std::array<std::string_view, 7>* menuGlyph(char character) {
    if (character >= 'A' && character <= 'Z')
        return &kMenuGlyphs[character - 'A'];
    if (character >= 'a' && character <= 'z')
        return &kMenuLowercaseGlyphs[character - 'a'];
    if (character >= '0' && character <= '9')
        return &kMenuDigits[character - '0'];
    switch (character) {
    case ':':
        return &kMenuColon;
    case '!':
        return &kMenuExclamation;
    case '/':
        return &kMenuSlash;
    case '-':
        return &kMenuDash;
    case '<':
        return &kMenuLess;
    case '>':
        return &kMenuGreater;
    case '%':
        return &kMenuPercent;
    default:
        return nullptr;
    }
}

constexpr std::array<std::array<int, 4>, 6> kCubeFaces = {
    std::array<int, 4>{4, 5, 6, 7}, {1, 0, 3, 2}, {5, 1, 2, 6}, {0, 4, 7, 3}, {7, 6, 2, 3}, {0, 1, 5, 4}};
constexpr std::array<Vec3, 6> kCubeNormals = {Vec3{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
constexpr std::array<Vec3, 4> kFaceUv = {Vec3{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};

void appendFace(PrimitiveData& primitive, const std::array<Vec3, 4>& corners, Vec3 normal) {
    const auto first = static_cast<unsigned int>(primitive.vertices.size() / engine::assets::kModelVertexStride);
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        const auto point = corners[corner], uv = kFaceUv[corner];
        primitive.vertices.insert(primitive.vertices.end(),
                                  {point.x, point.y, point.z, normal.x, normal.y, normal.z, uv.x, uv.y});
    }
    primitive.indices.insert(primitive.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
}

void appendBlock(PrimitiveData& primitive, Vec3 center, Vec3 size) {
    const Vec3 half{size.x * .5f, size.y * .5f, size.z * .5f};
    const std::array<Vec3, 8> corners = {{{center.x - half.x, center.y - half.y, center.z - half.z},
                                          {center.x + half.x, center.y - half.y, center.z - half.z},
                                          {center.x + half.x, center.y + half.y, center.z - half.z},
                                          {center.x - half.x, center.y + half.y, center.z - half.z},
                                          {center.x - half.x, center.y - half.y, center.z + half.z},
                                          {center.x + half.x, center.y - half.y, center.z + half.z},
                                          {center.x + half.x, center.y + half.y, center.z + half.z},
                                          {center.x - half.x, center.y + half.y, center.z + half.z}}};
    for (std::size_t face = 0; face < kCubeFaces.size(); ++face) {
        const auto& c = kCubeFaces[face];
        appendFace(primitive, {corners[c[0]], corners[c[1]], corners[c[2]], corners[c[3]]}, kCubeNormals[face]);
    }
}

template <class Emit> void forMenuPixels(const MenuTextLine& line, Emit emit) {
    const float left = line.centerX - textHalfWidth(line.text, line.pixelSize);
    const float top = line.centerY + line.pixelSize * 3.5f;
    for (std::size_t character = 0; character < line.text.size(); ++character) {
        const auto* glyph = menuGlyph(line.text[character]);
        if (!glyph)
            continue;
        for (int row = 0; row < 7; ++row) {
            for (int column = 0; column < 5; ++column) {
                if ((*glyph)[row][column] != '1')
                    continue;
                const float x = left + (static_cast<float>(character) * 6 + column + .5f) * line.pixelSize;
                emit(x, top - (row + .5f) * line.pixelSize, line.pixelSize);
            }
        }
    }
}

} // namespace

engine::math::Mat4 foregroundTransform(const engine::graphics::Camera& camera) {
    using namespace engine::math;
    constexpr float distance = 4;
    const float halfHeight = distance * std::tan(radians(camera.verticalFov) * .5f);
    const auto cameraToWorld = inverseAffine(lookAt(camera.position, camera.target, camera.up));
    return multiply(cameraToWorld,
                    multiply(translation({0, 0, -distance}), scale({halfHeight, halfHeight, halfHeight})));
}

ModelData makeMenuLettering(std::span<const MenuTextLine> lines) {
    ModelData data;
    PrimitiveData outline, face;
    outline.material.baseColor = {.075f, .035f, .018f, 1};
    outline.material.roughness = .72f;
    face.material.baseColor = {1.0f, .82f, .40f, 1};
    face.material.emissiveFactor = {.20f, .12f, .035f};
    face.material.roughness = .6f;
    for (const auto& line : lines) {
        forMenuPixels(line, [&](float x, float y, float pixel) {
            const float depth = std::min(.15f, pixel * 3.5f);
            const float faceDepth = std::min(.04f, pixel * .9f);
            appendBlock(outline, {x, y, 0}, {pixel * 1.2f, pixel * 1.2f, depth});
            appendBlock(face, {x, y, .5f * depth + .25f * faceDepth}, {pixel, pixel, faceDepth});
        });
    }
    data.primitives.push_back(std::move(outline));
    data.primitives.push_back(std::move(face));
    return data;
}

ModelData makeMenuLettering(std::string_view label, float pixelSize) {
    const MenuTextLine line{label, pixelSize, 0};
    return makeMenuLettering(std::span{&line, 1});
}

ModelData makeControlsHelpText() {
    constexpr std::string_view move = "A / D to move", pause = "Esc to pause";
    constexpr float pixel = .008f;
    constexpr std::array lines = {MenuTextLine{move, pixel, .045f, textHalfWidth(move, pixel)},
                                  MenuTextLine{pause, pixel, -.045f, textHalfWidth(pause, pixel)}};
    return makeMenuLettering(lines);
}

ModelData makeGameOverPanel() {
    ModelData data;
    PrimitiveData panel;
    panel.material.baseColor = {.004f, .008f, .018f, 1};
    panel.material.emissiveFactor = {.003f, .006f, .014f};
    panel.material.roughness = 1;
    appendFace(panel, {Vec3{-.5f, -.5f, 0}, {.5f, -.5f, 0}, {.5f, .5f, 0}, {-.5f, .5f, 0}}, {0, 0, 1});
    data.primitives.push_back(std::move(panel));
    return data;
}

ModelData makeDeveloperIcon(const engine::assets::SpriteGeometry& geometry, const std::filesystem::path& path) {
    ModelData data;
    PrimitiveData front, sides;
    for (auto* primitive : {&front, &sides}) {
        primitive->material.baseTexture = path;
        primitive->material.baseTextureNearest = true;
        primitive->material.baseTextureOpaqueBorderColor = kDeveloperMatte;
        primitive->material.alphaCutoff = .1f;
        primitive->material.metallic = 0;
    }
    front.material.roughness = .36f;
    sides.material.roughness = .78f;
    sides.material.baseColor = {.60f, .60f, .60f, 1};
    // SpriteGeometry uses separate quads for its front, back and each contour wall.
    for (std::size_t i = 0; i < geometry.vertices.size(); i += 4 * engine::assets::SpriteGeometry::stride) {
        const bool isFront = geometry.vertices[i + 7] > .5f;
        auto& primitive = isFront ? front : sides;
        const auto first = static_cast<unsigned int>(primitive.vertices.size() / engine::assets::kModelVertexStride);
        // Model textures use top-first image UVs; the extrusion's alpha mask is bottom-first.
        for (int corner = 0; corner < 4; ++corner) {
            const auto* vertex = geometry.vertices.data() + i + corner * engine::assets::SpriteGeometry::stride;
            // A slight dome in the front normals gives a broad, soft varnish highlight.
            const Vec3 normal = isFront ? engine::math::normalize({vertex[0] * .55f, vertex[1] * .55f, 1})
                                        : Vec3{vertex[5], vertex[6], vertex[7]};
            primitive.vertices.insert(primitive.vertices.end(), {vertex[0], vertex[1], vertex[2], normal.x, normal.y,
                                                                 normal.z, vertex[3], 1 - vertex[4]});
        }
        primitive.indices.insert(primitive.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    }
    data.primitives.push_back(std::move(front));
    data.primitives.push_back(std::move(sides));
    return data;
}

ModelData makeMenuCursor() {
    ModelData data;
    PrimitiveData cursor;
    cursor.material.baseColor = {1.0f, .74f, .30f, 1};
    cursor.material.emissiveFactor = {.14f, .065f, .012f};
    cursor.material.roughness = .38f;
    appendBlock(cursor, {-.035f, .075f, .12f}, {.07f, .07f, .09f});
    appendBlock(cursor, {.035f, 0, .12f}, {.07f, .07f, .09f});
    appendBlock(cursor, {-.035f, -.075f, .12f}, {.07f, .07f, .09f});
    data.primitives.push_back(std::move(cursor));
    return data;
}
} // namespace app
