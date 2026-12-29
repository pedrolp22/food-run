#include "Hud.h"
#include "Menu.h"
#include "MenuModels.h"
#include "app/Renderer.h"
#include "game/GameAssets.h"
#include "game/GameState.h"
#include <algorithm>
#include <charconv>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace app {
using namespace engine::graphics;
using namespace engine::math;
using namespace GameConfig;
using game::TextureId;

namespace {
constexpr float noEffect = std::numeric_limits<float>::infinity();
constexpr float kMilestoneRippleSeconds = .54f;
constexpr float kScoreStarIridescence = .59f;
constexpr float kCounterMeshPixel = .01f;
constexpr std::string_view kScoreLabel = "Score: ", kFoodLabel = "Healthy Food: ";
constexpr std::string_view kCounterGlyphs = "0123456789-";
constexpr Color kGold{1, .74f, .18f};
constexpr Color kGreen{.20f, .96f, .38f};
constexpr Color kRed{1, .10f, .16f};
constexpr Color kIconEdge{.85f, .56f, .22f};
constexpr float kHudYaw = 12;

std::array<Mesh, 2> makeHeartFragments(const Texture& texture) {
    const auto [width, height] = texture.size();
    std::vector<std::uint8_t> mask(texture.alphaMask().size());
    constexpr std::array seam = {0, -1, 1, -1, 0};
    for (int y = 0; y < height; ++y) {
        // A stepped crack runs from the notch between the lobes to the tip.
        const int split = width / 2 + seam[y * seam.size() / height] * std::max(1, width / 16);
        for (int x = 0; x < width; ++x)
            mask[static_cast<std::size_t>(y) * width + x] = x < split;
    }
    auto left = makeSpriteMesh(texture, mask);
    for (auto& pixel : mask)
        pixel = !pixel;
    return {std::move(left), makeSpriteMesh(texture, mask)};
}

Sprite icon(const game::GameAssets& assets, TextureId id, const Mat4& anchor, float size, float opacity) {
    const auto& texture = assets.texture(id);
    const float aspect = texture.aspect();
    const Vec3 dimensions{size * std::min(aspect, 1.f), size / std::max(aspect, 1.f), size * .24f};
    return {.model = multiply(anchor, multiply(rotateX(radians(-12)), scale(dimensions))),
            .texture = &texture,
            .rippleColor = kIconEdge,
            .aspect = aspect,
            .profile = &assets.spriteMesh(id),
            .outlinePixels = 1,
            .opacity = opacity};
}

void addBurst(Scene& scene, const Sprite& sprite, const SpriteOutline& outline, Color color, float age, float duration,
              float width, float opacity) {
    if (age >= 0 && age < duration) {
        scene.foregroundBursts.push_back({.model = sprite.model,
                                          .shape = &outline,
                                          .color = color,
                                          .progress = age / duration,
                                          .widthPixels = width,
                                          .opacity = opacity});
    }
}
} // namespace

Hud::Hud(const game::GameAssets& assets)
    : assets_(assets), brokenHeart_(makeHeartFragments(assets.texture(TextureId::HeartRed))),
      controlsHelp_(makeControlsHelpText()), gameOverPanel_(makeGameOverPanel()),
      scoreLabel_(makeMenuLettering(kScoreLabel, kCounterMeshPixel)),
      foodLabel_(makeMenuLettering(kFoodLabel, kCounterMeshPixel)) {
    for (std::size_t index = 0; index < counterGlyphs_.size(); ++index)
        counterGlyphs_[index] = Model(makeMenuLettering(kCounterGlyphs.substr(index, 1), kCounterMeshPixel));
}

void Hud::append(Scene& scene, const game::GameState& state, const PlayFrame& frame, Size drawable, Menu& menu) {
    const float elapsed = frame.gameOverElapsed;
    const bool panel = state.gameOver() && elapsed >= kGameOverHudFadeSeconds;
    const float opacity = panel ? smoothstep(0, kGameOverPanelDropSeconds, elapsed - kGameOverHudFadeSeconds)
                                : 1 - elapsed / kGameOverHudFadeSeconds;
    if (opacity <= 0)
        return;

    const float ahead = state.gameOver() ? elapsed : frame.remainder;
    float foodAge = noEffect;
    std::array<float, kMaxHealth> heartAge;
    heartAge.fill(noEffect);
    for (const auto& effect : state.collectEffects) {
        const float age = effect.age + ahead;
        if (effect.item.type == game::EntityType::ScoreCollectible)
            foodAge = std::min(foodAge, age);
        if (effect.lostHeart >= 0 && effect.lostHeart < kMaxHealth)
            heartAge[effect.lostHeart] = std::min(heartAge[effect.lostHeart], age);
    }
    const float milestoneAge = state.scoreMilestoneTime >= 0 ? state.time - state.scoreMilestoneTime + ahead : noEffect;
    const float aspect = float(drawable.width) / drawable.height;
    const float offset = panel ? (1 - opacity) * 2.15f : 0;
    const float margin = std::min(.06f, aspect * .15f);
    const float fit = std::min(1.f, aspect / (panel ? 1.1f : .64f));
    const float heartSize = .136f * fit;
    const float heartY = -1 + margin + .5f * heartSize;
    const Mat4 foreground = foregroundTransform(scene.camera);
    const Mat4 yaw = rotateY(radians(panel ? -6 : kHudYaw));
    const auto anchor = [&](float x, float y, float zoom = 1.f) {
        return multiply(foreground, multiply(translation({x, y, 0}), multiply(yaw, scale({zoom, zoom, zoom}))));
    };
    const auto lettering = [&](const Model& model, const Mat4& transform, float alpha) {
        scene.foregroundObjects.emplace_back(ModelInstance{.transform = multiply(transform, scale({1, 1, .48f})),
                                                           .model = &model,
                                                           .pbrSurface = true,
                                                           .emissiveScale = 1.25f,
                                                           .opacity = alpha});
    };
    if (panel) {
        scene.overlaySpace = OverlaySpace::Window;
        scene.overlayObjects.emplace_back(
            ModelInstance{.transform = multiply(translation({0, offset, 0}), scale({2 * aspect, 2, 1})),
                          .model = &gameOverPanel_,
                          .pbrSurface = true,
                          .opacity = .57f * opacity});
    } else {
        for (int i = 0; i < kMaxHealth; ++i) {
            const bool full = i < state.health;
            const float x = -aspect + margin + heartSize * .5f + i * (heartSize + .027f * fit);
            const Mat4 slot = anchor(x, heartY);
            const auto heart =
                icon(assets_, full ? TextureId::HeartRed : TextureId::HeartLost, slot, heartSize, opacity);
            scene.foregroundObjects.emplace_back(heart);
            const float progress = heartAge[i] / kCollectBurstDuration;
            if (full || progress < 0 || progress >= 1)
                continue;

            addBurst(scene, heart, assets_.spriteOutline(TextureId::HeartRed), kRed, heartAge[i], kCollectBurstDuration,
                     .85f, .75f * opacity);
            const float crack = smoothstep(0, .35f, progress);
            const float fall = progress * progress;
            const float fragmentOpacity = opacity * (1 - smoothstep(.52f, 1, progress));
            for (std::size_t half = 0; half < brokenHeart_.size(); ++half) {
                const float side = half == 0 ? -1.f : 1.f;
                const Vec3 shift{side * heartSize * (.03f + .20f * crack + .13f * fall),
                                 -heartSize * (1.20f + .25f * half) * fall, heartSize * (.18f + .12f * progress)};
                const auto fragmentAnchor = multiply(
                    slot, multiply(translation(shift), rotation({0, 0, 1}, radians(-side * (10 * crack + 23 * fall)))));
                auto fragment = icon(assets_, TextureId::HeartRed, fragmentAnchor, heartSize, fragmentOpacity);
                fragment.profile = &brokenHeart_[half];
                scene.foregroundObjects.emplace_back(fragment);
            }
        }
    }

    const float pixel = (panel ? .019f : .011f) * fit;
    const float iconSize = (panel ? .13f : .084f) * fit;
    const float gap = .026f * fit;
    const float glyphHalfWidth = textHalfWidth("0", pixel);
    const float advance = 2 * glyphHalfWidth + pixel;
    const float meshScale = pixel / kCounterMeshPixel;
    const auto metric = [&](const Model& label, std::string_view prefix, int count, TextureId id, float y) {
        std::array<char, std::numeric_limits<int>::digits10 + 3> buffer;
        const auto* end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), count).ptr;
        const std::string_view number(buffer.data(), end - buffer.data());
        const float textWidth = advance * (prefix.size() + number.size()) - pixel;
        const float width = iconSize + gap + textWidth;
        const float available = (panel ? 2.f : 1.f) * (aspect - margin);
        const float zoom = std::min(1.f, available / width);
        const float left = panel ? -.5f * width * zoom : -aspect + margin;
        const Mat4 row = anchor(left, y, zoom);
        auto symbol = icon(assets_, id, multiply(row, translation({iconSize * .5f, 0, 0})), iconSize, opacity);
        if (!panel) {
            const auto& outline = assets_.spriteOutline(id);
            if (id == TextureId::PointsStar) {
                symbol.iridescence = kScoreStarIridescence;
                addBurst(scene, symbol, outline, kGold, milestoneAge, kMilestoneRippleSeconds, 1.15f, .8f * opacity);
            } else {
                addBurst(scene, symbol, outline, kGreen, foodAge, kCollectBurstDuration, 3, .6f * opacity);
            }
        }
        scene.foregroundObjects.emplace_back(symbol);
        const auto letter = [&](const Model& model, float x) {
            const auto transform =
                multiply(translation({iconSize + gap + x, 0, 0}), scale({meshScale, meshScale, meshScale}));
            lettering(model, multiply(row, transform), opacity);
        };
        letter(label, textHalfWidth(prefix, pixel));
        float x = advance * prefix.size() + glyphHalfWidth;
        for (char glyph : number) {
            letter(counterGlyphs_[kCounterGlyphs.find(glyph)], x);
            x += advance;
        }
    };
    const float foodY = panel ? -.04f + offset : heartY + .5f * heartSize + .078f * fit;
    const float scoreY = panel ? .16f + offset : foodY + .117f * fit;
    metric(scoreLabel_, kScoreLabel, state.score, TextureId::PointsStar, scoreY);
    metric(foodLabel_, kFoodLabel, state.healthyFoods, TextureId::Salad, foodY);
    if (panel)
        menu.appendSign(scene, drawable, elapsed, frame.selection, frame.pressed, opacity, offset);
    else if (frame.controlsHelpAlpha > 0)
        lettering(controlsHelp_, anchor(-aspect + margin, scoreY + .135f * fit, fit),
                  frame.controlsHelpAlpha * opacity);
}
} // namespace app
