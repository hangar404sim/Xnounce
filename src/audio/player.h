/// @file
/// Plays announcements, boarding music, and cockpit call chimes through
/// `XPLMPlayPCMOnBus`. Main thread only (docs/ARCHITECTURE.md § 3, § 4 rule 6).
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>

#include "audio/decode_cache.h"
#include "audio/hearing.h"
#include "core/pack_library.h"
#include "core/purser/purser.h"
#include "core/selector.h"

namespace xn {

class Player : public PurserOutput {
 public:
  explicit Player(DecodeCache& cache);
  ~Player() override;
  Player(const Player&) = delete;
  Player& operator=(const Player&) = delete;

  /// Updates external state pointers and selection context; called every main
  /// tick. Pointers must remain valid until the next `setSource()` call.
  void setSource(const Pack* pack, const SelectContext& base,
                 const Settings* set, const SimState* sim, bool muted);
  /// Per-frame tick (`dt` in seconds): updates channel volumes, deferred
  /// fade-out stops, pause/resume, pending decodes, and the music playlist.
  void update(float dt);
  /// Stops every voice immediately and clears boarding music; `why` is logged.
  /// The purser re-requests music if still desired (docs/VP_SPEC.md § 4.1).
  void stopAll(const char* why);
  /// Plays an ~8 s preview through the full hearing model for Settings Test
  /// buttons (docs/ARCHITECTURE.md § 7): BoardingWelcome for PA, boarding
  /// music from 30 s in, CabinSecured for interphone, or the cockpit chime.
  /// Returns false (logging why) if muted, unpowered, that slot is busy, or
  /// the pack has no matching file.
  bool test(TestSound which);
  /// Pre-queues the likely next announcement in `cache_` without advancing RNG.
  void prefetch(AnnType type, CallContext ctx);
  /// Sets the cockpit call chime PCM; null restores the synthesized A320
  /// buzzer.
  void setChimeSound(std::shared_ptr<PcmBuffer> pcm);
  /// Sets the AC power cut-out multiplier (`PaPowerCut`, 0..1) for cabin PA
  /// and music. Interphone and cockpit chime ignore power cut-outs.
  void setPowerGain(float g) { powerGain_ = g; }
  /// When true, `chime()` raises a request for the aircraft module instead of
  /// playing PCM (docs/VP_SPEC.md § 4.7).
  void setOwnChime(bool own) { ownChime_ = own; }
  /// Consumes and returns a pending chime request raised while `ownChime` is
  /// on.
  bool takeChimeRequest() {
    const bool r = chimeRequested_;
    chimeRequested_ = false;
    return r;
  }

  /// Snapshot of the active announcement for the UI.
  struct NowPlaying {
    std::string label;  ///< Empty when idle.
    bool decoding = false, paused = false;
    bool interphone =
        false;  ///< True for cockpit interphone, false for cabin PA.
    double pos = 0,
           dur = 0;  ///< Playback position and total duration (seconds).
  };
  NowPlaying nowPlaying() const;
  float progress() const;
  std::string musicLabel() const;
  /// Last boarding music decode failure for the active pack
  /// ("Pack/File.ogg: reason"), or empty. Shown on the Packs tab.
  const std::string& musicProblem() const { return musicProblem_; }
  float lastGain() const { return lastPaGain_; }

  /// Handles X-Plane's PCM completion callback. `key` packs slot (bits 0..1),
  /// twin flag (bit 2), and generation (bits 3..), so stale callbacks are
  /// ignored.
  void onChannelDone(uint64_t key);

  std::optional<std::string> play(AnnType type, CallContext ctx,
                                  bool interphone) override;
  bool playing() const override;
  void stop() override;
  void chime() override;
  void setMusic(bool on) override;
  bool musicOn() const override { return musicWanted_; }
  std::optional<Mode> peek(AnnType type, CallContext ctx) const override;

 private:
  struct Voice {
    int slot = 0;
    SoundKind kind = SoundKind::Pa;
    std::shared_ptr<PcmBuffer> pcm;
    std::string path, label;
    void* channel = nullptr;  // Opaque FMOD_CHANNEL*, or null.
    unsigned gen = 0;  // Incremented per start/halt to filter stale callbacks.
    void* twin = nullptr;  // Closed-door muffled twin channel, or null
                           // (docs/VP_SPEC.md § 4.5).
    unsigned twinGen = 0;
    double pos = 0;       // Seconds played.
    bool active = false;  // Claimed: playing, waiting for decode, or paused.
    bool held =
        false;  // Intentionally halted for pause/ducking; resume at pos.
    bool done = false;  // Finished playback or failed.
    double endAt = -1;  // Auto-stop position (s) for Test previews, or -1.
  };
  enum Slot { kPa = 0, kMusic = 1, kChime = 2, kSlots = 3 };
  // Bit 2 of the callback key identifies the muffled twin channel.
  static constexpr int kTwinBit = 4;

  bool startVoice(Voice& v, double from);
  void haltVoice(Voice& v);  // Fades out and stops while keeping pos.
  void haltTwin(Voice& v);
  // Mutes a channel to 0 and defers XPLMStopAudio to prevent clicks
  // (docs/VP_SPEC.md § 4.6). `key` is its completion callback key.
  void fadeOut(void* channel, uint64_t key);
  // Stops faded channels whose countdown expired, or all immediately if `now`.
  void stopFaded(float dt, bool now);
  bool wantsTwin(const Voice& v) const;
  float twinGainFor(const Voice& v) const;
  void clearVoice(Voice& v);
  int busFor(const Voice& v) const;
  float gainFor(const Voice& v) const;
  void nextMusicTrack();
  // Advances to the next decoded track when a music track ends, or replays the
  // current held buffer while the next track decodes so music never goes silent
  // mid-boarding.
  void musicTrackEnded();
  SelectContext ctxFor(CallContext c) const;

  DecodeCache& cache_;
  Voice voices_[kSlots];
  const Pack* pack_ = nullptr;
  SelectContext base_;
  const Settings* set_ = nullptr;
  const SimState* sim_ = nullptr;
  bool muted_ = false;
  bool musicWanted_ = false;
  // True while the music slot plays an 8 s Settings Test preview.
  bool musicTest_ = false;
  std::string musicProblem_;
  std::string lastMusic_;
  std::map<int, std::string> lastByType_;
  mutable Rng rng_{12345};
  std::shared_ptr<PcmBuffer> chimePcm_;
  float lastPaGain_ = 0;
  float powerGain_ = 1;
  bool ownChime_ = false;
  bool chimeRequested_ = false;
  // Channels muted to 0 and awaiting deferred XPLMStopAudio.
  struct Fading {
    void* channel = nullptr;
    uint64_t key = 0;
    float left = 0;  // Seconds remaining before stop.
  };
  std::vector<Fading> fading_;
};

/// Releases any parked PCM buffers whose completion callback never fired.
/// Call from `XPluginStop` only.
void releaseParkedAudio();

}  // namespace xn
