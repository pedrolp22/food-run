#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

struct TempDirectory {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("subway-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    TempDirectory() {
        if (!std::filesystem::create_directory(path))
            throw std::runtime_error("Temporary test directory already exists");
    }
    ~TempDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;
};

inline void writeText(const std::filesystem::path& path, const std::string& text) {
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output << text;
    output.close();
}
