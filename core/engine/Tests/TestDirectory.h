#pragma once

#include <filesystem>
#include <random>
#include <stdexcept>

// Atomic creation also isolates simultaneous copies of the same test executable.
inline const std::filesystem::path& TestRoot() {
  struct Directory {
    std::filesystem::path path;
    Directory() {
      std::random_device random;
      for (int attempt = 0; attempt < 64; ++attempt) {
        path = std::filesystem::temp_directory_path() / ("projectkey-test-" + std::to_string(random()));
        if (std::filesystem::create_directory(path)) return;
      }
      throw std::runtime_error("Cannot create a private test directory");
    }
    ~Directory() {
      std::error_code ignored;
      std::filesystem::remove_all(path, ignored);
    }
  };
  static Directory directory;
  return directory.path;
}
