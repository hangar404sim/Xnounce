/// @file
/// Golden-story comparison for scripted and recorded purser flights
/// (docs/DEVELOPING.md § 3). A story (tools/replay/replay.h) records every
/// purser note, timeline change, player call, stage change, and log line so
/// behavioural changes show up as text diffs.
///
/// Set `XN_UPDATE_GOLDEN` in the environment to regenerate golden files after
/// an intentional behavioural change.
///
/// Purser timings come from `std::uniform_real_distribution`, whose output
/// differs across C++ standard libraries, so comparisons run only on libstdc++
/// (the Linux reference build).
#pragma once

#include <doctest/doctest.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace xn::testing {

/// True only on libstdc++, where `std::uniform_real_distribution` matches the
/// reference golden files.
inline bool goldenComparable() {
#if defined(__GLIBCXX__)
  return true;
#else
  return false;
#endif
}

/// Converts a doctest `TEST_CASE` name into a portable golden filename stem
/// (lowercase alphanumeric and dashes, at most 90 chars).
inline std::string goldenSlug(const std::string& name) {
  std::string out;
  for (const char c : name) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (std::isalnum(u)) {
      out += static_cast<char>(std::tolower(u));
    } else if (!out.empty() && out.back() != '-') {
      out += '-';
    }
  }
  while (!out.empty() && out.back() == '-') out.pop_back();
  if (out.size() > 90) out.resize(90);
  return out;
}

/// Returns the active doctest `TEST_CASE` name, or `"unnamed"` outside a test.
inline std::string currentTestName() {
  const doctest::ContextOptions* opts = doctest::getContextOptions();
  if (!opts || !opts->currentTest || !opts->currentTest->m_name)
    return "unnamed";
  return opts->currentTest->m_name;
}

/// Returns the next unique golden stem for the running test case (`slug`,
/// `slug-2`, ...). Tracks counts per slug across the process so a test case can
/// run multiple flights.
inline std::string nextGoldenName() {
  static std::map<std::string, int> seen;
  const std::string slug = goldenSlug(currentTestName());
  const int n = ++seen[slug];
  return n == 1 ? slug : slug + "-" + std::to_string(n);
}

/// Compares `text` against `<dir>/<name>.story.txt`, or writes it when
/// `XN_UPDATE_GOLDEN` is set. No-op when `!goldenComparable()`; a missing file
/// fails the test.
inline void checkGolden(const std::string& text,
                        const std::filesystem::path& dir,
                        const std::string& name) {
  if (!goldenComparable()) return;
  const std::filesystem::path file = dir / (name + ".story.txt");
  if (std::getenv("XN_UPDATE_GOLDEN")) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
    return;
  }
  std::ifstream in(file, std::ios::binary);
  if (!in) {
    FAIL_CHECK("no golden story " << file.string()
                                  << " (run with XN_UPDATE_GOLDEN=1)");
    return;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  const std::string want = ss.str();
  if (want == text) return;
  std::istringstream a(want), b(text);
  std::string la, lb;
  int n = 0;
  while (true) {
    const bool ga = static_cast<bool>(std::getline(a, la));
    const bool gb = static_cast<bool>(std::getline(b, lb));
    ++n;
    if (!ga && !gb) break;
    if (ga != gb || la != lb) {
      FAIL_CHECK("story " << name << " differs at line " << n
                          << "\n  golden: " << (ga ? la : "(end)")
                          << "\n  now:    " << (gb ? lb : "(end)"));
      return;
    }
  }
}

}  // namespace xn::testing
