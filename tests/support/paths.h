/// @file
/// Resolves repository and optional local test-data directories.
///
/// Repository-tracked fixtures live under `tests/`. Airline Packs and recorded
/// flights are third-party or personal, so they stay outside the repository in
/// a directory named by the CMake variable `XN_LOCAL_DATA`
/// (docs/DEVELOPING.md § 2). Tests that require them skip when unset.
#pragma once

#include <filesystem>
#include <string>

#include "paths_config.h"

namespace xn::testing {

/// Directory for scripted-flight golden stories (`tests/golden`).
inline std::filesystem::path goldenDir() {
  return std::filesystem::path(XN_TEST_DATA_DIR) / "golden";
}

/// A scratch folder in the build tree, created on first use.
inline std::filesystem::path tmpDir() {
  const std::filesystem::path dir(XN_TEST_TMP_DIR);
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  return dir;
}

/// Returns `<XN_LOCAL_DATA>/<sub>`, or an empty path when local data is
/// unconfigured or the subdirectory does not exist (callers skip the test).
inline std::filesystem::path localDir(const char* sub) {
  const std::string root = XN_LOCAL_DATA_DIR;
  if (root.empty()) return {};
  const std::filesystem::path dir = std::filesystem::path(root) / sub;
  std::error_code ec;
  return std::filesystem::is_directory(dir, ec) ? dir : std::filesystem::path();
}

}  // namespace xn::testing
