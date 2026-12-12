#pragma once

#include <filesystem>
#include <fstream>
#include <random>

#include "Utf8.h"

namespace ProjectKey {

// Stage on the destination filesystem. Never change an existing parent's permissions
// (it may be shared), and never expose learned text before restricting access.
template <class Write>
bool SavePrivateFile(const std::string& path, Write write) {
  namespace fs = std::filesystem;
  if (path.empty()) return false;
  const auto target = Path(path);
  const auto parent = target.parent_path();
  std::error_code error;
  if (!parent.empty() && fs::create_directories(parent, error)) {
#ifndef _WIN32
    fs::permissions(parent, fs::perms::owner_all, error);
#endif
  }
  if (error) return false;
  auto stage = target;
  stage += ".tmp-" + std::to_string(std::random_device{}());
  if (!fs::create_directory(stage, error)) return false;
#ifndef _WIN32
  fs::permissions(stage, fs::perms::owner_all, error);
#endif
  const auto file = stage / "data";
  if (!error) {
    std::ofstream out(file, std::ios::binary);
#ifndef _WIN32
    fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write, error);
#endif
    if (!error && out) write(out);
    out.close();  // disk full may only surface when the final buffer is flushed
    if (!out) error = std::make_error_code(std::errc::io_error);
  }
  if (!error) fs::rename(file, target, error);
  std::error_code ignored;
  fs::remove(file, ignored);
  fs::remove(stage, ignored);
  return !error;
}

}  // namespace ProjectKey
