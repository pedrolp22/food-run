#include "app/Game.h"
#include <iostream>
#include <string_view>

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "Food Run " << FOODRUN_VERSION << '\n';
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--smoke-test") {
        app::Renderer renderer({}, {}, false);
        for (int frame = 0; frame < 3; ++frame)
            renderer.renderMenu(frame / 60.0f, 0);
        return 0;
    }
    if (argc != 1) {
        std::cerr << "Usage: foodrun [--version | --smoke-test]\n";
        return 1;
    }
    return app::Game{}.run();
} catch (const std::exception& error) {
    std::cerr << "Food Run: " << error.what() << '\n';
    return 1;
}
