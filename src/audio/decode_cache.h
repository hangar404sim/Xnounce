/// @file
/// Asynchronous PCM decode cache with dedicated announcement and boarding-music
/// worker threads (docs/ARCHITECTURE.md § 3).

#pragma once

#include <condition_variable>
#include <deque>
#include <list>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#include "audio/decoder.h"
#include "audio/pa_effects.h"

namespace xn {

/// Thread-safe background decoder and in-memory PCM cache.
/// Public methods may be called concurrently while two worker threads decode.
class DecodeCache {
 public:
  explicit DecodeCache(size_t maxBytes = 192u << 20);
  ~DecodeCache();
  DecodeCache(const DecodeCache&) = delete;
  DecodeCache& operator=(const DecodeCache&) = delete;

  /// Maximum duration (seconds) accepted for a boarding music track;
  /// announcements use `DecodeLimits::maxSeconds`.
  static constexpr double kMusicMaxSeconds = 60 * 60;
  /// Maximum output sample rate (Hz) for decoded boarding music.
  static constexpr int kMusicMaxRate = 24000;
  /// Number of music tracks retained simultaneously (playing track + next).
  static constexpr size_t kMusicTracks = 2;

  /// Sets the LRU byte budget for announcements. Boarding music lives in its
  /// own slot (`kMusicTracks`) so a long track is never evicted while playing.
  void setMaxBytes(size_t b);
  /// Sets the low-pass cutoff (Hz) for closed-door muffled copies; values <= 0
  /// disable muffling. Empties the cache on change.
  void setMuffleCutoff(float hz);
  /// Configures cabin PA aging for the active airframe (`wear` clamped to
  /// 0..1). Applies to cabin PA and music (`pa == true`); interphone and buzzer
  /// stay clean. Empties the cache on change.
  void setPaAging(PaPreset preset, const std::string& tailNumber,
                  double wear = 1.0);
  /// Configures quiet-recording loudness boost and stereo cabin acoustics
  /// (docs/VP_SPEC.md § 4.6). Both default to off; changing either empties the
  /// cache.
  void setShaping(bool boostQuiet, bool cabinAcoustics);
  /// Returns the decoded buffer if cached, or null after queueing a decode.
  /// @param pa Request the aged/acoustic cabin PA copy instead of clean mono.
  /// @param urgent Prioritize at the front of the announcement decode queue.
  /// @param music Decode on the music worker, store in the music slot, and
  ///        normalize to the music loudness target.
  std::shared_ptr<PcmBuffer> get(const std::string& path, bool pa = false,
                                 bool urgent = false, bool music = false);
  /// Pre-queues a file for background decoding without returning a buffer.
  void request(const std::string& path, bool pa = false);
  /// Returns true if decoding `path` previously failed; fills `error` if given.
  bool failed(const std::string& path, std::string* error = nullptr) const;
  /// Cancels pending jobs and joins both worker threads. Safe to call twice.
  void shutdown();
  /// Total PCM bytes held across both the announcement LRU and music slots.
  size_t bytes() const;

 private:
  struct Job {
    std::string path, key;
    bool pa = false;
    bool music = false;
  };
  // When false, PA and clean requests share the same cache entry.
  bool paDiffers() const {
    return (preset_ != PaPreset::Modern && wear_ > 0.005) || acoustics_;
  }
  void worker(bool music);
  void evictLocked();
  void clearLocked();
  std::string keyFor(const std::string& path, bool pa, bool music) const;

  mutable std::mutex mu_;
  std::condition_variable cv_, musicCv_;
  std::deque<Job> jobs_, musicJobs_;
  std::set<std::string> pending_;
  std::map<std::string, std::shared_ptr<PcmBuffer>> ready_;
  std::list<std::string> lru_;  // Most recently used at the front.
  // Separate FIFO of up to kMusicTracks entries (newest last), outside the LRU.
  std::deque<std::pair<std::string, std::shared_ptr<PcmBuffer>>> music_;
  std::map<std::string, std::string> bad_;
  size_t bytes_ = 0, maxBytes_;
  float muffleHz_ = 0;
  PaPreset preset_ = PaPreset::Modern;
  std::string tail_;
  double wear_ = 1.0;
  bool boost_ = false, acoustics_ = false;
  // Incremented on every cache-invalidating setting change so decodes that
  // started before the change are discarded on completion.
  unsigned epoch_ = 0;
  bool stop_ = false;
  std::thread thread_, musicThread_;
};

}  // namespace xn
