#include "engine/graphics/SceneRenderer.h"
#include "engine/platform/Window.h"
#include "engine/time/FixedStep.h"
#include "game/GraphicsSettings.h"
#include "game/Simulation.h"
#include "game/WorldScene.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <glad/glad.h>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace engine::graphics;
using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;

struct ProfileCase {
    const char* name;
    game::GraphicsQuality quality;
    bool skyOnly = false;
};

constexpr ProfileCase cases[] = {{"Off", game::GraphicsQuality::Off},
                                 {"Sky only", game::GraphicsQuality::Low, true},
                                 {"Low", game::GraphicsQuality::Low},
                                 {"Medium", game::GraphicsQuality::Medium},
                                 {"High", game::GraphicsQuality::High}};

class GameplayReplay {
  public:
    explicit GameplayReplay(bool fast = false) : fast_(fast) {
        if (!fast_)
            return;
        // Use the real pickups and day/night transition to reach a sustained fast night run.
        for (int tick = 0; tick < 120 * 60; ++tick) {
            const auto& state = advance();
            if (state.speed == GameConfig::kMaxSpeed && state.dayNight.nightBlend() >= .95f)
                return;
        }
        throw std::runtime_error("Gameplay replay did not reach the maximum speed at night");
    }

    const game::GameState& advance() {
        const auto& state = run_.state();
        if (state.gameOver()) {
            if (fast_)
                throw std::runtime_error("Fast gameplay replay ended during the run");
            run_.reset();
            clock_.reset();
            tick_ = 0;
        }
        if (fast_) {
            run_.moveLane(nextLane(state) - state.targetLane);
        } else {
            constexpr std::array moves{-1, 1, 1, -1};
            constexpr int laneChangeTicks = 90;
            if (tick_ % laneChangeTicks == 0)
                run_.moveLane(moves[tick_ / laneChangeTicks % moves.size()]);
        }
        ++tick_;
        clock_.advance(1.f / 60, [this](float step) { run_.update(step); });
        return run_.state();
    }

  private:
    static int nextLane(const game::GameState& state) {
        using namespace GameConfig;
        const auto next = std::ranges::find_if(state.entities, [&](const game::Entity& entity) {
            return entity.z <= kPlayerZ + kCollisionZRange && entity.z > kPlayerZ - state.speed * .65f;
        });
        if (next == state.entities.end())
            return state.targetLane;
        if (next->type == game::EntityType::ScoreCollectible)
            return next->lane;
        if (next->lane != state.targetLane)
            return state.targetLane;
        return next->lane == kCenterLane ? (state.playerX >= 0 ? kCenterLane + 1 : kCenterLane - 1) : kCenterLane;
    }

    game::Simulation run_{1729u};
    engine::time::FixedStep clock_;
    std::size_t tick_ = 0;
    bool fast_;
};

void measure(const game::GameAssets& assets, Size drawable, RenderMode mode, ProfileCase profile, int frames,
             bool effects, bool gameplay, bool fast) {
    game::GraphicsSettings preferences;
    preferences.reflections = profile.quality;
    auto settings = preferences.renderSettings();
    settings.retroSize = game::retroRasterFor(drawable);
    if (profile.skyOnly)
        settings.planarReflectionSize = 0;
    settings.screenSpaceAmbientOcclusion = effects;
    if (!effects) {
        settings.outlineStrength = 0;
        settings.celShadingStrength = 0;
    }
    SceneRenderer renderer(settings);
    renderer.setMode(mode);
    game::WorldScene world(assets);
    GameplayReplay replay(fast);
    if (gameplay && !fast) {
        // Start with populated lanes and several blocks of the street behind the player.
        for (int tick = 0; tick < 360; ++tick)
            replay.advance();
    }
    const std::array entities{game::Entity{game::EntityType::Obstacle, 0, -12, 0, 1},
                              game::Entity{game::EntityType::ScoreCollectible, 1, -15, 0, 0}};
    const float aspect = static_cast<float>(drawable.width) / drawable.height;
    const auto frameScene = [&](int frame) -> const Scene& {
        if (gameplay) {
            const auto& state = replay.advance();
            return world.build({.playerX = state.playerX,
                                .roadScroll = state.roadScroll,
                                .time = state.time,
                                .entities = state.entities,
                                .effects = state.collectEffects,
                                .nightBlend = state.dayNight.nightBlend(),
                                .playerSpeed = state.speed,
                                .aspect = aspect});
        }
        const float time = static_cast<float>(frame) / 60.f;
        return world.build({.playerX = std::sin(time * 1.4f) * 1.9f,
                            .roadScroll = 37 + 16 * time,
                            .time = 1 + time,
                            .entities = entities,
                            .nightBlend = .85f,
                            .playerSpeed = 16,
                            .aspect = aspect});
    };
    constexpr int warmup = 45;
    for (int frame = 0; frame < warmup; ++frame)
        renderer.render(frameScene(frame), drawable);
    glFinish();

    std::vector<GLuint> queries(2 * frames);
    glGenQueries(static_cast<GLsizei>(queries.size()), queries.data());
    const auto start = Clock::now();
    for (int frame = 0; frame < frames; ++frame) {
        const auto& scene = frameScene(warmup + frame);
        glQueryCounter(queries[2 * frame], GL_TIMESTAMP);
        renderer.render(scene, drawable);
        glQueryCounter(queries[2 * frame + 1], GL_TIMESTAMP);
    }
    glFinish();
    const double wall = Milliseconds(Clock::now() - start).count() / frames;
    std::vector<double> gpuTimes;
    gpuTimes.reserve(frames);
    for (int frame = 0; frame < frames; ++frame) {
        GLuint64 begin = 0, end = 0;
        glGetQueryObjectui64v(queries[2 * frame], GL_QUERY_RESULT, &begin);
        glGetQueryObjectui64v(queries[2 * frame + 1], GL_QUERY_RESULT, &end);
        gpuTimes.push_back(static_cast<double>(end - begin) * 1e-6);
    }
    glDeleteQueries(static_cast<GLsizei>(queries.size()), queries.data());
    if (glGetError() != GL_NO_ERROR)
        throw std::runtime_error("OpenGL error while profiling");
    std::sort(gpuTimes.begin(), gpuTimes.end());
    const double average = std::accumulate(gpuTimes.begin(), gpuTimes.end(), 0.0) / frames;
    const auto percentile = [&](int p) { return gpuTimes[(p * frames - 1) / 100]; };
    const auto missedBudget = std::ranges::count_if(gpuTimes, [](double ms) { return ms > 1000.0 / 60; });
    std::cout << (mode == RenderMode::Normal ? "Normal" : "PSX") << ',' << profile.name << ',' << std::fixed
              << std::setprecision(3) << average << ',' << percentile(90) << ',' << percentile(99) << ','
              << gpuTimes.back() << ',' << missedBudget << ',' << wall << '\n';
}
} // namespace

int main(int argc, char** argv) try {
    int frames = 160;
    bool effects = false;
    bool gameplay = false;
    bool fast = false;
    bool highOnly = false;
    std::optional<RenderMode> selectedMode;
    Size windowSize{720, 1280};
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--effects") {
            effects = true;
            continue;
        }
        if (argument == "--landscape") {
            windowSize = {1280, 720};
            continue;
        }
        if (argument == "--1080p") {
            windowSize = {1920, 1080};
            continue;
        }
        if (argument == "--normal" || argument == "--psx") {
            selectedMode = argument == "--normal" ? RenderMode::Normal : RenderMode::Psx;
            continue;
        }
        if (argument == "--gameplay") {
            gameplay = true;
            continue;
        }
        if (argument == "--fast") {
            gameplay = fast = true;
            continue;
        }
        if (argument == "--high") {
            highOnly = true;
            continue;
        }
        const auto parsed = std::from_chars(argument.data(), argument.data() + argument.size(), frames);
        if (parsed.ec != std::errc{} || parsed.ptr != argument.end() || frames < 1 || frames > 10000)
            throw std::invalid_argument("Usage: reflection_profile [frames from 1 to 10000] [--effects] "
                                        "[--landscape | --1080p] [--normal | --psx] [--gameplay | --fast] [--high]");
    }

    engine::platform::Window window({"Reflection profile", windowSize, false, false});
    game::GameAssets assets(SUBWAY_ASSET_DIR, GameConfig::kMipmappedTextures);
    const auto size = window.drawableSize();
    std::cerr << glGetString(GL_RENDERER) << ", " << size.width << 'x' << size.height << ", " << frames
              << (effects ? " frames, AO and cel shading enabled" : " frames, AO and cel shading disabled")
              << (fast       ? ", fast nighttime gameplay replay"
                  : gameplay ? ", gameplay replay"
                             : "")
              << '\n';
    std::cout << "mode,reflection,mean_gpu_ms,p90_gpu_ms,p99_gpu_ms,max_gpu_ms,gpu_frames_over_budget,mean_wall_ms\n";
    for (const auto mode : {RenderMode::Normal, RenderMode::Psx}) {
        if (selectedMode && *selectedMode != mode)
            continue;
        for (const auto profile : cases) {
            if (!highOnly || profile.quality == game::GraphicsQuality::High)
                measure(assets, size, mode, profile, frames, effects, gameplay, fast);
        }
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
