#include "audio/player.h"

#include <XPLMSound.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "audio/chime.h"
#include "core/guard.h"
#include "core/log.h"

namespace xn {

namespace {

// XPLMPlayPCMOnBus reads directly from the caller's PCM memory until its
// completion callback fires (which can occur synchronously inside XPLMStopAudio
// or on a failed start). Buffers stay parked here keyed by (slot, twin, gen)
// so they always outlive FMOD's reads (docs/ARCHITECTURE.md § 4, rule 6).
std::map<uint64_t, std::shared_ptr<PcmBuffer>>& parked() {
  static std::map<uint64_t, std::shared_ptr<PcmBuffer>> p;
  return p;
}

Player* gPlayer = nullptr;  // Active instance for X-Plane's C callback.

// Delay (s) between setting volume to 0 and calling XPLMStopAudio so FMOD
// ramps to silence over at least one mixer block without clicking.
constexpr float kFadeOutS = 0.03f;

uint64_t key(int slot, unsigned gen) {
  return (static_cast<uint64_t>(gen) << 3) | static_cast<uint64_t>(slot);
}

}  // namespace

void channelComplete(void* refcon, FMOD_RESULT status);

void releaseParkedAudio() { parked().clear(); }

Player::Player(DecodeCache& cache) : cache_(cache) {
  for (int k = 0; k < kSlots; ++k) voices_[k].slot = k;
  voices_[kMusic].kind = SoundKind::Music;
  voices_[kChime].kind = SoundKind::Chime;
  chimePcm_ = makeCockpitBuzzer();
  gPlayer = this;
}

Player::~Player() {
  stopAll("the player is closing");
  if (gPlayer == this) gPlayer = nullptr;
}

// Called by X-Plane on the main thread once per channel, including
// synchronously from inside XPLMStopAudio.
void channelComplete(void* refcon, FMOD_RESULT) {
  guarded("audio.complete", [&] {
    const uint64_t k = reinterpret_cast<uintptr_t>(refcon);
    parked().erase(k);
    if (gPlayer) gPlayer->onChannelDone(k);
  });
}

void Player::onChannelDone(uint64_t k) {
  static_assert(kSlots <= kTwinBit, "slot ids must fit below the twin bit");
  const int id = static_cast<int>(k & 7);
  const unsigned gen = static_cast<unsigned>(k >> 3);
  const int slot = id & (kTwinBit - 1);
  if (slot < 0 || slot >= kSlots) return;
  Voice& v = voices_[slot];
  // Channel ended naturally before fade-out expired; no deferred stop needed.
  fading_.erase(std::remove_if(fading_.begin(), fading_.end(),
                               [&](const Fading& f) { return f.key == k; }),
                fading_.end());
  if (id & kTwinBit) {
    // Only the clear channel ends the announcement; never the muffled twin.
    if (v.twinGen == gen) v.twin = nullptr;
    return;
  }
  if (v.gen != gen) return;  // Ignore callback from an earlier generation.
  v.channel = nullptr;
  if (!v.held) v.done = true;  // Finished naturally (or stopped by X-Plane).
}

void Player::setSource(const Pack* pack, const SelectContext& base,
                       const Settings* set, const SimState* sim, bool muted) {
  if (pack != pack_) {
    lastByType_.clear();
    lastMusic_.clear();
    musicProblem_.clear();
    if (voices_[kMusic].active)
      clearVoice(voices_[kMusic]);  // Drop previous pack's music immediately.
  }
  pack_ = pack;
  base_ = base;
  set_ = set;
  sim_ = sim;
  muted_ = muted;
}

SelectContext Player::ctxFor(CallContext c) const {
  SelectContext s = base_;
  s.context = c;
  return s;
}

int Player::busFor(const Voice& v) const {
  if (!set_) return xplm_AudioInterior;
  switch (v.kind) {
    case SoundKind::Pa:
    case SoundKind::Music:
      return std::clamp(set_->paBus, 0, 9);
    case SoundKind::Interphone:
    case SoundKind::Chime:
      return std::clamp(set_->interphoneBus, 0, 9);
  }
  return xplm_AudioInterior;
}

namespace {
bool cabinPa(SoundKind k) {
  return k == SoundKind::Pa || k == SoundKind::Music;
}
}  // namespace

float Player::gainFor(const Voice& v) const {
  if (!set_ || !sim_) return 0.0f;
  return soundGain(v.kind, *set_, *sim_, muted_) *
         (cabinPa(v.kind) ? powerGain_ : 1.0f);
}

float Player::twinGainFor(const Voice& v) const {
  if (!set_ || !sim_) return 0.0f;
  return muffledGain(v.kind, *set_, *sim_, muted_) *
         (cabinPa(v.kind) ? powerGain_ : 1.0f);
}

bool Player::wantsTwin(const Voice& v) const {
  // Only cabin PA/music get a muffled twin; interphone shares kPa but stays
  // dry.
  return set_ && set_->muffle && set_->realisticHearing &&
         (v.kind == SoundKind::Pa || v.kind == SoundKind::Music) && v.pcm &&
         v.pcm->muffled.size() == v.pcm->frames();
}

bool Player::startVoice(Voice& v, double from) {
  if (!v.pcm || v.pcm->samples.empty() || v.pcm->channels < 1) return false;
  const size_t total = v.pcm->frames();
  const size_t chans = static_cast<size_t>(v.pcm->channels);
  size_t first = static_cast<size_t>(std::max(0.0, from) * v.pcm->rate);
  if (first >= total) {
    v.done = true;
    return false;
  }
  ++v.gen;
  const uint64_t k = key(v.slot, v.gen);
  parked()[k] = v.pcm;
  void* data = v.pcm->samples.data() + first * chans;
  const uint32_t bytes =
      static_cast<uint32_t>((total - first) * chans * sizeof(int16_t));
  FMOD_CHANNEL* ch =
      XPLMPlayPCMOnBus(data, bytes, FMOD_SOUND_FORMAT_PCM16, v.pcm->rate,
                       v.pcm->channels, 0, busFor(v), channelComplete,
                       reinterpret_cast<void*>(static_cast<uintptr_t>(k)));
  if (!ch) {
    // XPLMPlayPCMOnBus still fires channelComplete on failure, which unparks
    // the buffer; do not erase parked()[k] here.
    logWarn("audio: X-Plane could not start %s", v.label.c_str());
    v.done = true;
    return false;
  }
  v.channel = ch;
  v.pos = static_cast<double>(first) / v.pcm->rate;
  v.held = false;
  // Start silent so FMOD ramps smoothly to the target gain on the next tick,
  // avoiding a click on start or mid-word resume.
  XPLMSetAudioVolume(ch, 0.0f);
  // Start the muffled twin in the same frame at the same sample offset so both
  // channels stay phase-aligned (docs/ARCHITECTURE.md § 2).
  haltTwin(v);
  if (wantsTwin(v)) {
    ++v.twinGen;
    const uint64_t tk = key(v.slot | kTwinBit, v.twinGen);
    parked()[tk] = v.pcm;
    const uint32_t twinBytes =
        static_cast<uint32_t>((total - first) * sizeof(int16_t));
    FMOD_CHANNEL* tw = XPLMPlayPCMOnBus(
        v.pcm->muffled.data() + first, twinBytes, FMOD_SOUND_FORMAT_PCM16,
        v.pcm->rate, 1, 0, busFor(v), channelComplete,
        reinterpret_cast<void*>(static_cast<uintptr_t>(tk)));
    if (tw) {
      v.twin = tw;
      XPLMSetAudioVolume(tw, 0.0f);
    }
    // If the twin fails to start, continue playing the clear channel alone.
  }
  return true;
}

void Player::fadeOut(void* channel, uint64_t k) {
  XPLMSetAudioVolume(static_cast<FMOD_CHANNEL*>(channel), 0.0f);
  fading_.push_back({channel, k, kFadeOutS});
}

void Player::stopFaded(float dt, bool now) {
  std::vector<void*> stop;
  for (auto it = fading_.begin(); it != fading_.end();) {
    it->left -= std::max(0.0f, dt);
    if (now || it->left <= 0) {
      stop.push_back(it->channel);
      it = fading_.erase(it);
    } else {
      ++it;
    }
  }
  // Collect channels before stopping: XPLMStopAudio can invoke channelComplete
  // synchronously, which mutates fading_.
  for (void* ch : stop) XPLMStopAudio(static_cast<FMOD_CHANNEL*>(ch));
}

void Player::haltTwin(Voice& v) {
  if (!v.twin) return;
  void* tw = v.twin;
  v.twin = nullptr;
  fadeOut(tw, key(v.slot | kTwinBit, v.twinGen));
  ++v.twinGen;  // Invalidate any late callback for the old twin.
}

void Player::haltVoice(Voice& v) {
  haltTwin(v);
  if (!v.channel) return;
  v.held = true;
  void* ch = v.channel;
  v.channel = nullptr;
  fadeOut(ch, key(v.slot, v.gen));
  ++v.gen;
}

void Player::clearVoice(Voice& v) {
  haltVoice(v);
  v.active = v.held = v.done = false;
  v.pcm.reset();
  v.path.clear();
  v.label.clear();
  v.pos = 0;
  v.endAt = -1;
}

void Player::stopAll(const char* why) {
  const bool music = musicWanted_ || voices_[kMusic].active;
  for (Voice& v : voices_) clearVoice(v);
  musicWanted_ = musicTest_ = false;
  stopFaded(0, true);
  logInfo("audio: every sound stopped (%s)%s", why,
          music ? ", the music with it" : "");
}

void Player::prefetch(AnnType type, CallContext ctx) {
  if (!pack_) return;
  Rng copy = rng_;
  const Selection s = selectSound(*pack_, type, ctxFor(ctx), copy,
                                  lastByType_[static_cast<int>(type)]);
  if (s.file) cache_.request(s.file->path, true);
}

std::optional<Mode> Player::peek(AnnType type, CallContext ctx) const {
  if (!pack_) return std::nullopt;
  Rng copy = rng_;
  const auto it = lastByType_.find(static_cast<int>(type));
  const Selection s =
      selectSound(*pack_, type, ctxFor(ctx), copy,
                  it == lastByType_.end() ? std::string() : it->second);
  if (!s.file || cache_.failed(s.file->path)) return std::nullopt;
  return s.file->effectiveMode();
}

std::optional<std::string> Player::play(AnnType type, CallContext ctx,
                                        bool interphone) {
  if (!pack_) return std::nullopt;
  const Selection s = selectSound(*pack_, type, ctxFor(ctx), rng_,
                                  lastByType_[static_cast<int>(type)]);
  if (!s.file) {
    for (const Candidate& c : s.candidates)
      logDebug("  %s: %s", c.file->relPath.c_str(), c.why.c_str());
    return std::nullopt;
  }
  std::string err;
  if (cache_.failed(s.file->path, &err)) {
    logWarn("audio: %s/%s cannot be decoded (%s): skipped", pack_->name.c_str(),
            s.file->relPath.c_str(), err.c_str());
    return std::nullopt;
  }
  if (s.timeFallback || (s.variantFallback && s.variant != 0)) {
    std::string note;
    if (s.timeFallback)
      note += std::string(" nearest time of day (no ") +
              timeOfDayName(base_.time) + " file)";
    if (s.variantFallback && s.variant != 0)
      note += " variant " + std::to_string(s.variant) + " (variant " +
              std::to_string(base_.variant) + " has none)";
    logInfo("%s/%s:%s", pack_->name.c_str(), s.file->relPath.c_str(),
            note.c_str());
  }
  Voice& v = voices_[kPa];
  clearVoice(v);
  v.kind = interphone ? SoundKind::Interphone : SoundKind::Pa;
  v.path = s.file->path;
  v.label = pack_->name + "/" + s.file->relPath;
  v.active = true;
  lastByType_[static_cast<int>(type)] = s.file->path;
  if ((v.pcm = cache_.get(v.path, cabinPa(v.kind), true)))
    startVoice(v, 0);  // Cache miss: update() starts playback once decoded.
  if (voices_[kMusic].channel)
    haltVoice(voices_[kMusic]);  // Pause music under announcements
                                 // (docs/VP_SPEC.md D-8).
  return v.label;
}

bool Player::playing() const {
  const Voice& v = voices_[kPa];
  return v.active && !v.done;
}

void Player::stop() { clearVoice(voices_[kPa]); }

void Player::chime() {
  // Aircraft plays its own chime; defer to cabin actions (docs/VP_SPEC.md
  // § 4.7).
  if (ownChime_) {
    chimeRequested_ = true;
    return;
  }
  Voice& v = voices_[kChime];
  clearVoice(v);
  v.pcm = chimePcm_;
  v.label = "cockpit call buzzer";
  v.active = true;
  startVoice(v, 0);
}

void Player::setChimeSound(std::shared_ptr<PcmBuffer> pcm) {
  clearVoice(voices_[kChime]);
  chimePcm_ = pcm ? std::move(pcm) : makeCockpitBuzzer();
}

void Player::setMusic(bool on) {
  if (on != musicWanted_) logInfo("audio: music %s", on ? "on" : "off");
  if (on && musicTest_) {
    musicTest_ = false;  // Real boarding music preempts an active test preview.
    clearVoice(voices_[kMusic]);
  }
  musicWanted_ = on;
  if (!on && !musicTest_) clearVoice(voices_[kMusic]);
}

void Player::nextMusicTrack() {
  Voice& v = voices_[kMusic];
  clearVoice(v);
  if (!pack_) return;
  Rng& r = rng_;
  const Selection s = selectSound(*pack_, AnnType::BoardingMusic,
                                  ctxFor(CallContext::Any), r, lastMusic_);
  if (!s.file) {
    logInfo("audio: music on, but %s has no boarding music",
            pack_->name.c_str());
    return;
  }
  if (cache_.failed(s.file->path)) return;
  v.path = s.file->path;
  v.label = pack_->name + "/" + s.file->relPath;
  v.active = true;
  lastMusic_ = s.file->path;
  logInfo("audio: music: %s", v.label.c_str());
}

void Player::musicTrackEnded() {
  Voice& m = voices_[kMusic];
  if (pack_) {
    const Selection s = selectSound(*pack_, AnnType::BoardingMusic,
                                    ctxFor(CallContext::Any), rng_, lastMusic_);
    if (s.file && s.file->path != m.path && !cache_.failed(s.file->path)) {
      if (auto next = cache_.get(s.file->path, true, false, true)) {
        clearVoice(m);
        m.path = s.file->path;
        m.label = pack_->name + "/" + s.file->relPath;
        m.pcm = std::move(next);
        m.active = true;
        lastMusic_ = s.file->path;
        logInfo("audio: music: next track %s", m.label.c_str());
        return;
      }
      // Next track is now queued; replay the current buffer while it decodes.
    }
  }
  haltTwin(m);
  m.done = m.held = false;
  m.pos = 0;
  logInfo("audio: music: %s again", m.label.c_str());
}

bool Player::test(TestSound which) {
  if (!set_ || !sim_) return false;
  const Voice& pa = voices_[kPa];
  const bool paBusy = pa.active && !pa.done;
  auto refuse = [](const char* why) {
    logInfo("audio: test sound refused: %s", why);
    return false;
  };
  constexpr double kTestS = 8;
  if (muted_) return refuse("Xnounce is muted");
  if ((which == TestSound::Pa || which == TestSound::Music) &&
      powerGain_ < 0.01f)
    return refuse("no AC power: the cabin PA is off");
  switch (which) {
    case TestSound::Pa:
    case TestSound::Interphone: {
      if (paBusy) return refuse("an announcement plays");
      if (!pack_) return refuse("no Airline Pack");
      const bool ip = which == TestSound::Interphone;
      const AnnType type =
          ip ? AnnType::CabinSecured : AnnType::BoardingWelcome;
      const CallContext ctx = ip ? CallContext::Takeoff : CallContext::Any;
      Rng copy = rng_;  // Keep the flight's selection RNG sequence untouched.
      const Selection s = selectSound(*pack_, type, ctxFor(ctx), copy, {});
      if (!s.file || cache_.failed(s.file->path))
        return refuse("the pack has no file for it");
      Voice& v = voices_[kPa];
      clearVoice(v);
      v.kind = ip ? SoundKind::Interphone : SoundKind::Pa;
      v.path = s.file->path;
      v.label = pack_->name + "/" + s.file->relPath + " (test)";
      v.active = true;
      v.endAt = kTestS;
      if ((v.pcm = cache_.get(v.path, !ip, true))) startVoice(v, 0);
      if (voices_[kMusic].channel) haltVoice(voices_[kMusic]);
      logInfo("audio: test sound: %s", v.label.c_str());
      return true;
    }
    case TestSound::Music: {
      if (musicWanted_) return refuse("the boarding music plays");
      if (!pack_) return refuse("no Airline Pack");
      Rng copy = rng_;
      const Selection s = selectSound(*pack_, AnnType::BoardingMusic,
                                      ctxFor(CallContext::Any), copy, {});
      if (!s.file || cache_.failed(s.file->path))
        return refuse("the pack has no boarding music");
      Voice& m = voices_[kMusic];
      clearVoice(m);
      m.path = s.file->path;
      m.label = pack_->name + "/" + s.file->relPath + " (test)";
      m.active = true;
      m.pos = 30;  // Skip quiet intros; update() wraps to 0 for shorter tracks.
      m.endAt = m.pos + kTestS;
      musicTest_ = true;
      logInfo("audio: test sound: %s", m.label.c_str());
      return true;
    }
    case TestSound::Chime: {
      Voice& v = voices_[kChime];
      if (v.active && !v.done) return refuse("the chime sounds");
      clearVoice(v);
      v.pcm = chimePcm_;
      v.label = "cockpit call chime (test)";
      v.active = true;
      startVoice(v, 0);
      logInfo("audio: test sound: %s", v.label.c_str());
      return true;
    }
  }
  return false;
}

void Player::update(float dt) {
  stopFaded(dt, false);
  if (!set_ || !sim_) return;
  const bool hold = sim_->paused || sim_->replay;
  Voice& pa = voices_[kPa];
  const bool paBusy = pa.active && !pa.done;

  for (Voice& v : voices_) {
    if (v.done && v.twin) haltTwin(v);  // Stop twin once its main voice ends.
    if (!v.active || v.done) continue;
    // Test preview reached its limit: fade out like a pause, then clear held
    // and mark done so it does not resume.
    if (v.endAt >= 0 && v.pos >= v.endAt) {
      haltVoice(v);
      v.held = false;
      v.done = true;
      continue;
    }
    if (v.channel) {
      if (!hold) v.pos += std::max(0.0f, dt);
      XPLMSetAudioVolume(static_cast<FMOD_CHANNEL*>(v.channel), gainFor(v));
      if (v.slot == kPa) lastPaGain_ = gainFor(v);
    }
    if (v.twin)
      XPLMSetAudioVolume(static_cast<FMOD_CHANNEL*>(v.twin), twinGainFor(v));
  }

  // Pause and replay halt active voices while preserving pos so they resume in
  // place once the sim runs again (docs/VP_SPEC.md § 4.4).
  for (Voice& v : voices_) {
    if (!v.active || v.done) continue;
    if (hold) {
      if (v.channel) haltVoice(v);
      continue;
    }
    if (v.slot == kMusic) continue;
    if (!v.channel) {
      if (!v.pcm) v.pcm = cache_.get(v.path, cabinPa(v.kind), true);
      std::string err;
      if (!v.pcm && !v.path.empty() && cache_.failed(v.path, &err)) {
        logWarn("audio: %s cannot be decoded (%s)", v.label.c_str(),
                err.c_str());
        v.done = true;
        continue;
      }
      if (v.pcm) startVoice(v, v.pos);
    }
  }

  // Boarding music playlist: paused under announcements and chimes; replays
  // the held buffer until the next track decodes (docs/VP_SPEC.md § 4.1).
  Voice& m = voices_[kMusic];
  if (musicTest_ && (!m.active || m.done)) {
    musicTest_ = false;
    clearVoice(m);
  }
  if (!musicWanted_ && !musicTest_) {
    if (m.active) clearVoice(m);
  } else if (!hold) {
    if (!m.active)
      nextMusicTrack();
    else if (m.done && !musicTest_)
      musicTrackEnded();
    if (m.active && !m.done) {
      const bool under =
          paBusy || (voices_[kChime].active && !voices_[kChime].done);
      if (under) {
        if (m.channel) haltVoice(m);
      } else if (!m.channel) {
        if (!m.pcm) m.pcm = cache_.get(m.path, true, false, true);
        std::string err;
        if (m.pcm) {
          // If a test preview's 30 s start offset exceeds track length, start
          // from 0 and shift endAt accordingly.
          if (m.pos >= m.pcm->seconds()) {
            if (m.endAt >= 0) m.endAt -= m.pos;
            m.pos = 0;
          }
          startVoice(m, m.pos);
        } else if (cache_.failed(m.path, &err)) {
          logWarn("audio: music %s cannot be decoded (%s)", m.label.c_str(),
                  err.c_str());
          musicProblem_ = m.label + ": " + err;
          m.done = true;
          if (!musicTest_) clearVoice(m);  // Clear so next tick tries another.
        }
      }
    }
  }

  // Release PCM buffers for completed one-shot slots (chime).
  for (Voice& v : voices_)
    if (v.active && v.done && v.slot != kPa && v.slot != kMusic) clearVoice(v);
}

Player::NowPlaying Player::nowPlaying() const {
  NowPlaying n;
  const Voice& v = voices_[kPa];
  if (!v.active || v.done) return n;
  n.label = v.label;
  n.decoding = !v.pcm;
  n.paused = v.held;
  n.interphone = v.kind == SoundKind::Interphone;
  n.pos = v.pos;
  n.dur = v.pcm ? v.pcm->seconds() : 0;
  return n;
}

float Player::progress() const {
  const Voice& v = voices_[kPa];
  if (!v.active || !v.pcm || v.pcm->seconds() <= 0) return 0;
  return static_cast<float>(std::clamp(v.pos / v.pcm->seconds(), 0.0, 1.0));
}

std::string Player::musicLabel() const {
  const Voice& v = voices_[kMusic];
  if (!v.active || v.done) return {};
  return v.label + (v.channel ? "" : " (paused)");
}

}  // namespace xn
