/// @file
/// Silences and monitors an aircraft's own FMOD Studio sound events
/// (docs/VP_SPEC.md § 4.7, D-32; docs/ARCHITECTURE.md § 4 rule 9).
///
/// The LevelUp 737 plays cabin crew announcements as FMOD Studio events that
/// no dataref can switch off. X-Plane shares its FMOD Studio system with
/// plugins (`XPLMGetFMODStudio`); this class mutes matching event instances
/// through a runtime-loaded C function table (`FmodApi`, populated by
/// `src/sim/fmod_studio.cpp`), keeping FMOD headers and libraries out of the
/// build and allowing unit tests to inject fakes.
#pragma once

#include <string>
#include <vector>

namespace xn {

/// Minimal FMOD Studio C function table using opaque handles.
/// Each function returns an `FMOD_RESULT` code (`0 == FMOD_OK`).
struct FmodApi {
  void* system = nullptr;
  int (*getEvent)(void* system, const char* path, void** description) = nullptr;
  int (*getInstanceList)(void* description, void** instances, int capacity,
                         int* count) = nullptr;
  int (*setVolume)(void* instance, float volume) = nullptr;
  int (*getPlaybackState)(void* instance, int* state) = nullptr;

  bool complete() const {
    return system && getEvent && getInstanceList && setVolume &&
           getPlaybackState;
  }
};

class FmodEvents {
 public:
  /// Subset of `FMOD_RESULT` codes handled explicitly.
  static constexpr int kOk = 0;              ///< FMOD_OK
  static constexpr int kInvalidHandle = 30;  ///< FMOD_ERR_INVALID_HANDLE
  static constexpr int kEventNotFound = 74;  ///< FMOD_ERR_EVENT_NOTFOUND

  /// @param muted Event paths silenced whenever `tick()` is called with `mute
  /// == true`.
  /// @param watched Event paths observed only to detect aircraft speech.
  FmodEvents(FmodApi api, std::vector<std::string> muted,
             std::vector<std::string> watched);

  /// Updates event lookups, muting, and playback state. Main thread only, once
  /// per frame. Unresolved events are retried periodically; turning `mute` off
  /// restores volume on previously silenced instances.
  /// @param t Monotonic time in seconds.
  void tick(double t, bool mute);
  /// True when any watched event, or any unmuted listed event, is sounding.
  bool aircraftSpeaking() const { return speaking_; }
  /// Restores volume to 1.0 on every instance this object muted.
  void restore();
  /// Drops all cached handles without calling FMOD (used when sound banks
  /// unload).
  void forget();

  /// True when the API table is complete and FMOD has not hit the error limit.
  bool ready() const { return api_.complete() && !failed_; }
  /// Number of configured muted events resolved in the currently loaded banks.
  int mutedFound() const;
  /// Failure reason after `ready()` turns false, or empty.
  const std::string& why() const { return why_; }
  /// Consumes and returns a one-shot log message when status changes, or empty.
  std::string takeNote();

 private:
  struct Event {
    std::string path;
    bool mute = false;
    void* description = nullptr;
    std::vector<void*> silenced;  // Instances whose volume we forced to 0.
  };
  void lookUp(double t);
  bool check(int result, Event& e, const char* what);
  void unmute(Event& e);

  FmodApi api_;
  std::vector<Event> events_;
  double nextLookup_ = -1;  // Seconds; -1 triggers lookup on the next tick.
  bool speaking_ = false;
  bool failed_ = false;
  int errors_ = 0;
  std::string why_, note_;
};

}  // namespace xn
