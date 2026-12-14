#include "audio/decode_cache.h"

#include <algorithm>
#include <cmath>

#include "audio/muffle.h"

namespace xn {

namespace {

// Target loudness (dBFS) when boosting quiet recordings (docs/VP_SPEC.md
// § 4.6).
constexpr double kAnnouncementDbfs = -18;
constexpr double kMusicDbfs = -20;

}  // namespace

DecodeCache::DecodeCache(size_t maxBytes) : maxBytes_(maxBytes) {
  thread_ = std::thread([this] { worker(false); });
  musicThread_ = std::thread([this] { worker(true); });
}

DecodeCache::~DecodeCache() { shutdown(); }

void DecodeCache::shutdown() {
  {
    std::lock_guard<std::mutex> lock(mu_);
    stop_ = true;
    jobs_.clear();
    musicJobs_.clear();
  }
  cv_.notify_all();
  musicCv_.notify_all();
  if (thread_.joinable()) thread_.join();
  if (musicThread_.joinable()) musicThread_.join();
}

void DecodeCache::setMaxBytes(size_t b) {
  std::lock_guard<std::mutex> lock(mu_);
  maxBytes_ = b;
  evictLocked();
}

void DecodeCache::clearLocked() {
  ready_.clear();
  lru_.clear();
  music_.clear();  // Active voices hold shared_ptrs, so playback continues.
  bytes_ = 0;
  ++epoch_;
}

void DecodeCache::setMuffleCutoff(float hz) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!(hz > 0)) hz = 0;  // Treat <= 0 and NaN identically as disabled.
  if (hz == muffleHz_) return;
  muffleHz_ = hz;
  clearLocked();
}

void DecodeCache::setPaAging(PaPreset preset, const std::string& tailNumber,
                             double wear) {
  std::lock_guard<std::mutex> lock(mu_);
  wear = std::clamp(wear, 0.0, 1.0);
  if (preset == preset_ && tailNumber == tail_ &&
      std::fabs(wear - wear_) < 0.005)
    return;
  preset_ = preset;
  tail_ = tailNumber;
  wear_ = wear;
  clearLocked();
}

void DecodeCache::setShaping(bool boostQuiet, bool cabinAcoustics) {
  std::lock_guard<std::mutex> lock(mu_);
  if (boostQuiet == boost_ && cabinAcoustics == acoustics_) return;
  boost_ = boostQuiet;
  acoustics_ = cabinAcoustics;
  clearLocked();
}

std::string DecodeCache::keyFor(const std::string& path, bool pa,
                                bool music) const {
  // Share one entry when PA processing is a no-op; use ASCII Unit Separator
  // (0x1F) so variant suffixes cannot collide with filesystem paths.
  return (pa && paDiffers() ? path + "\x1F" + "pa" : path) + (music ? "\x1F"
                                                                      "music"
                                                                    : "");
}

size_t DecodeCache::bytes() const {
  std::lock_guard<std::mutex> lock(mu_);
  size_t music = 0;
  for (const auto& m : music_) music += m.second->bytes();
  return bytes_ + music;
}

std::shared_ptr<PcmBuffer> DecodeCache::get(const std::string& path, bool pa,
                                            bool urgent, bool music) {
  std::unique_lock<std::mutex> lock(mu_);
  const std::string key = keyFor(path, pa, music);
  if (music) {
    for (const auto& m : music_)
      if (m.first == key) return m.second;
  } else {
    auto it = ready_.find(key);
    if (it != ready_.end()) {
      lru_.remove(key);
      lru_.push_front(key);
      return it->second;
    }
  }
  if (stop_ || bad_.count(path)) return nullptr;
  if (pending_.count(key)) {
    // Promote urgent announcements if still queued (not already popped by the
    // worker thread).
    if (urgent && !music) {
      auto j = std::find_if(jobs_.begin(), jobs_.end(),
                            [&](const Job& q) { return q.key == key; });
      if (j != jobs_.end() && j != jobs_.begin()) {
        Job moved = *j;
        jobs_.erase(j);
        jobs_.push_front(std::move(moved));
      }
    }
    return nullptr;
  }
  pending_.insert(key);
  Job job{path, key, pa && paDiffers(), music};
  if (music) {
    musicJobs_.push_back(std::move(job));
    lock.unlock();
    musicCv_.notify_one();
    return nullptr;
  }
  if (urgent)
    jobs_.push_front(std::move(job));
  else
    jobs_.push_back(std::move(job));
  lock.unlock();
  cv_.notify_one();
  return nullptr;
}

void DecodeCache::request(const std::string& path, bool pa) {
  (void)get(path, pa);
}

bool DecodeCache::failed(const std::string& path, std::string* error) const {
  std::lock_guard<std::mutex> lock(mu_);
  auto it = bad_.find(path);
  if (it == bad_.end()) return false;
  if (error) *error = it->second;
  return true;
}

void DecodeCache::evictLocked() {
  // Always retain the most-recently-used entry (lru_.begin()) even if it alone
  // exceeds maxBytes_, and skip entries currently held by a playing voice.
  // Checking use_count() == 1 under mu_ is safe because new references are only
  // handed out inside get() under mu_.
  for (auto it = lru_.end(); bytes_ > maxBytes_ && it != lru_.begin();) {
    --it;
    if (it == lru_.begin()) break;
    auto r = ready_.find(*it);
    if (r != ready_.end() && r->second.use_count() == 1) {
      bytes_ -= r->second->bytes();
      ready_.erase(r);
      it = lru_.erase(it);
    }
  }
}

void DecodeCache::worker(bool music) {
  std::deque<Job>& jobs = music ? musicJobs_ : jobs_;
  std::condition_variable& cv = music ? musicCv_ : cv_;
  while (true) {
    Job job;
    float muffleHz = 0;
    PaPreset preset = PaPreset::Modern;
    std::string tail;
    double wear = 1.0;
    bool boost = false, acoustics = false;
    unsigned epoch = 0;
    {
      std::unique_lock<std::mutex> lock(mu_);
      cv.wait(lock, [&] { return stop_ || !jobs.empty(); });
      if (stop_) return;
      job = jobs.front();
      jobs.pop_front();
      muffleHz = muffleHz_;
      preset = preset_;
      tail = tail_;
      wear = wear_;
      boost = boost_;
      acoustics = acoustics_;
      epoch = epoch_;
    }
    const std::string& path = job.path;
    DecodeResult r;
    try {
      // Boarding music can run up to an hour; decimate on the fly because the
      // cabin PA bandwidth does not need full sample rate (docs/ARCHITECTURE.md
      // § 3).
      DecodeLimits limits;
      if (music) {
        limits.maxSeconds = kMusicMaxSeconds;
        limits.maxOutRate = kMusicMaxRate;
      }
      r = decodeOgg(path, limits);
      // Processing order (docs/VP_SPEC.md § 4.6): boost quiet input first,
      // apply PA aging, derive the closed-door muffled copy from the aged mono
      // signal, then apply stereo cabin acoustics last so the muffled twin
      // stays dry and mono.
      if (r.pcm && boost)
        normalizeLoudness(r.pcm->samples, r.pcm->rate,
                          music ? kMusicDbfs : kAnnouncementDbfs, true);
      if (r.pcm && job.pa)
        r.pcm->samples = agePa(r.pcm->samples, r.pcm->rate, preset,
                               paSeed(tail, path), acoustics, wear);
      if (r.pcm && muffleHz > 0)
        r.pcm->muffled = lowPass(r.pcm->samples, r.pcm->rate, muffleHz);
      if (r.pcm && job.pa && acoustics) {
        r.pcm->samples = cabinAcoustics(r.pcm->samples, r.pcm->rate);
        r.pcm->channels = 2;
      }
    } catch (const std::exception& e) {
      r.error = std::string("decoder exception: ") + e.what();
    } catch (...) {
      r.error = "decoder exception";
    }
    std::lock_guard<std::mutex> lock(mu_);
    pending_.erase(job.key);
    if (stop_) return;
    if (!r.pcm) {
      bad_[path] = r.error;
      continue;
    }
    if (epoch != epoch_) continue;  // Settings changed while decoding; discard.
    if (music) {
      // Active voices hold their own shared_ptr, so dropping older entries here
      // never interrupts playback.
      music_.emplace_back(job.key, r.pcm);
      while (music_.size() > kMusicTracks) music_.pop_front();
      continue;
    }
    bytes_ += r.pcm->bytes();
    ready_[job.key] = r.pcm;
    lru_.push_front(job.key);
    evictLocked();
  }
}

}  // namespace xn
