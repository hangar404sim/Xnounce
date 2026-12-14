/// @file
/// Replaying the purser without X-Plane.
///
/// Used by `xn_replay`, which prints what the purser decides for a recorded
/// flight, and by the tests, which compare those decisions with saved
/// "golden stories" (tests/support/golden.h). A story has one line for every
/// purser note, every change on its timeline, every call into the audio
/// player and every change of the stage and the "coming up" list, each
/// stamped with the purser clock, followed by the log lines of the run.
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/log.h"
#include "core/purser/purser.h"
#include "core/recorder.h"

namespace xn::replay {

class Story {
 public:
  /// Appends a line stamped with purser clock `t` and a tag (`"note"`,
  /// `"event"`, `"out"`, `"state"`, `"next"`, or `"call"`).
  void line(double t, const char* kind, const std::string& text);
  void raw(const std::string& text) { text_ += text + "\n"; }
  const std::string& text() const { return text_; }

 private:
  std::string text_;
};

/// Redirects the global `Log` singleton to a temporary file at `Debug` level
/// for its lifetime and restores the prior level on `finish()` or destruction.
/// Not re-entrant.
class LogCapture {
 public:
  LogCapture();
  LogCapture(const LogCapture&) = delete;
  LogCapture& operator=(const LogCapture&) = delete;
  ~LogCapture() { finish(); }

  /// Restores the global log and returns captured lines without their
  /// wall-clock timestamps (idempotent).
  std::vector<std::string> finish();

 private:
  std::filesystem::path path_;
  LogLevel level_ = LogLevel::Info;
  bool done_ = false;
};

/// Fake audio player for headless purser runs: `CabinSecured` uses
/// `Mode::Interphone`, all other types use `Mode::Manual`, playback lasts a
/// fixed duration, and every call is recorded to `story`.
struct StoryPlayer : PurserOutput {
  /// Non-owning pointer to the purser clock; must be non-null and outlive the
  /// run.
  const double* clock = nullptr;
  /// Announcement types treated as absent from the simulated pack.
  std::set<AnnType> missing;
  /// Per-type playback durations in seconds (defaults to 8 s when absent).
  std::map<AnnType, double> durations;
  /// Played call labels, e.g. `"CabinSecured(takeoff)#ip"`.
  std::vector<std::string> played;
  /// `(clockSec, on)` transitions recorded by `setMusic()`.
  std::vector<std::pair<double, bool>> music;
  int chimes = 0;
  int stops = 0;
  double endsAt = -1;  ///< Clock time playback ends, or -1 when idle.
  /// Optional sink for call records; null to disable.
  Story* story = nullptr;

  std::optional<std::string> play(AnnType t, CallContext c,
                                  bool interphone) override;
  bool playing() const override { return *clock < endsAt; }
  void stop() override;
  void chime() override;
  void setMusic(bool on) override;
  bool musicOn() const override { return musicOn_; }
  std::optional<Mode> peek(AnnType t, CallContext) const override;
  /// Loses the music as the real player does on a sound-bank reload or a
  /// pack rescan, without telling the purser.
  void dropMusic();

 private:
  bool musicOn_ = false;
  void tell(const std::string& what);
};

std::string eventLine(const TimelineRow& r);
/// Formats all observable purser getters read by the UI and plugin between
/// ticks.
std::string statusLine(const Purser& p);
/// Formats pending announcements on one line, or `"-"` when empty.
std::string nextLine(const Purser& p);

struct Result {
  /// Full replay story, including the trailing captured log section.
  std::string story;
  std::vector<std::string> played;
  /// Announcement types recorded as playing in the trace, deduplicating
  /// consecutive identical types.
  std::vector<std::string> recorded;
  /// Compact `"<second>  <what>"` lines for each purser note and each
  /// announcement that played, expired, went unanswered, had no sound, or lost
  /// power.
  std::vector<std::string> summary;
};

/// Replays a trace through a fresh `Purser` using default `Settings` and a
/// fixed PRNG seed so results are deterministic. Expects `rows` from
/// `readTraceCompat`. Steps at 4 Hz between recorded 1 Hz rows so purser
/// timers advance as they did in X-Plane. `title` becomes the story header.
Result replayTrace(const std::vector<TraceRow>& rows, const std::string& title);

}  // namespace xn::replay
