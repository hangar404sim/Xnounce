// Unit tests for PA audio processing (pa_effects: aging, loudness, soft
// limiting, cabin acoustics), PA power-transfer cut-outs (pa_power), and
// DecodeCache PA/music worker behavior (docs/VP_SPEC.md § 4.6).
#include <doctest/doctest.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "audio/decode_cache.h"
#include "audio/decoder.h"
#include "audio/pa_effects.h"
#include "audio/pa_power.h"
#include "support/paths.h"

using namespace xn;

namespace {

constexpr int kRate = 44100;

// Returns the developer's local airline packs directory, or empty when absent.
std::string packsDir() { return xn::testing::localDir("packs").string(); }
constexpr double kPi = 3.14159265358979323846;

std::vector<int16_t> tone(double hz, double seconds, double amp = 0.3) {
  std::vector<int16_t> v(static_cast<size_t>(seconds * kRate));
  for (size_t k = 0; k < v.size(); ++k)
    v[k] = static_cast<int16_t>(
        amp * 32767 * std::sin(2 * kPi * hz * static_cast<double>(k) / kRate));
  return v;
}

/// The level of `hz` in `v` (a single-bin DFT), skipping the first `skip`
/// seconds, where the feedback burst is.
double levelAt(const std::vector<int16_t>& v, double hz, double skip = 0.5) {
  double re = 0, im = 0;
  const size_t from = static_cast<size_t>(skip * kRate);
  for (size_t k = from; k < v.size(); ++k) {
    const double ph = 2 * kPi * hz * static_cast<double>(k) / kRate;
    re += v[k] * std::cos(ph);
    im += v[k] * std::sin(ph);
  }
  return std::sqrt(re * re + im * im) / static_cast<double>(v.size() - from);
}

double rmsOf(const std::vector<int16_t>& v, size_t from = 0) {
  double s = 0;
  for (size_t k = from; k < v.size(); ++k) s += double(v[k]) * v[k];
  return std::sqrt(s / static_cast<double>(v.size() - from));
}

}  // namespace

TEST_CASE("PA presets: Modern is untouched, Random follows the tail number") {
  const std::vector<int16_t> in = tone(1000, 0.2);
  CHECK(agePa(in, kRate, PaPreset::Modern, 7) == in);
  CHECK(resolvePaPreset(0, "D-AIZA") == PaPreset::Modern);
  CHECK(resolvePaPreset(1, "D-AIZA") == PaPreset::Worn);
  CHECK(resolvePaPreset(2, "D-AIZA") == PaPreset::Old);
  // Random is fixed per tail number, and the tails of a fleet spread over
  // all three presets.
  CHECK(resolvePaPreset(3, "D-AIZA") == resolvePaPreset(3, "D-AIZA"));
  int seen[3] = {};
  for (int k = 0; k < 60; ++k)
    ++seen[static_cast<int>(resolvePaPreset(3, "G-EU" + std::to_string(k)))];
  CHECK(seen[0] > 0);
  CHECK(seen[1] > 0);
  CHECK(seen[2] > 0);
  CHECK(paSeed("D-AIZA", "a.ogg") != paSeed("D-AIZA", "b.ogg"));
  CHECK(paSeed("D-AIZA", "a.ogg") != paSeed("D-AIZB", "a.ogg"));
}

TEST_CASE("PA sound: a small speaker's band, the same level, repeatable") {
  for (PaPreset p : {PaPreset::Worn, PaPreset::Old}) {
    CAPTURE(static_cast<int>(p));
    // Equal-amplitude 80 Hz / 1500 Hz / 9000 Hz mix: bandpass cuts bass and
    // treble while passing the voice band.
    const auto bass = tone(80, 1.0, 0.1), voice = tone(1500, 1.0, 0.1),
               treble = tone(9000, 1.0, 0.1);
    std::vector<int16_t> mix(bass.size());
    for (size_t k = 0; k < mix.size(); ++k)
      mix[k] = static_cast<int16_t>(bass[k] + voice[k] + treble[k]);
    const auto out = agePa(mix, kRate, p, 1);
    CHECK(levelAt(out, 80) < 0.2 * levelAt(out, 1500));
    CHECK(levelAt(out, 9000) < 0.2 * levelAt(out, 1500));
    const auto mid = agePa(tone(1500, 1.0), kRate, p, 1);
    // Mid-band gain stays roughly unity after aging.
    const auto in = tone(1500, 1.0);
    const double ratio = rmsOf(mid, kRate / 2) / rmsOf(in, kRate / 2);
    CHECK(ratio > 0.6);
    CHECK(ratio < 1.6);
    CHECK(agePa(in, kRate, p, 1) == mid);
    CHECK(agePa(in, kRate, p, 2) != mid);
  }
}

TEST_CASE("PA sound: a noise floor with the hum, and no wrap-around") {
  const std::vector<int16_t> silence(kRate, 0);
  const auto worn = agePa(silence, kRate, PaPreset::Worn, 3);
  const auto old = agePa(silence, kRate, PaPreset::Old, 3);
  // Silence picks up hiss and hum; Old is noisier than Worn.
  CHECK(rmsOf(worn, kRate / 2) > 20);
  CHECK(rmsOf(old, kRate / 2) > rmsOf(worn, kRate / 2));
  CHECK(levelAt(old, 400) > 3 * levelAt(old, 600));  // Aircraft 400 Hz AC hum.
  // Full-scale input is soft-clipped into range, never wrapped.
  std::vector<int16_t> loud(kRate);
  for (size_t k = 0; k < loud.size(); ++k)
    loud[k] = (k / 50) % 2 ? 32767 : -32768;
  const auto out = agePa(loud, kRate, PaPreset::Old, 4);
  int flips = 0;
  for (size_t k = 1; k < out.size(); ++k)
    if ((out[k - 1] > 30000 && out[k] < -30000) ||
        (out[k - 1] < -30000 && out[k] > 30000))
      ++flips;
  CHECK(flips == 0);
}

TEST_CASE("PA sound: Old keys with a burst of feedback") {
  const std::vector<int16_t> silence(kRate, 0);
  const auto old = agePa(silence, kRate, PaPreset::Old, 5);
  const auto worn = agePa(silence, kRate, PaPreset::Worn, 5);
  const size_t burst = kRate / 5;
  CHECK(rmsOf(std::vector<int16_t>(old.begin(), old.begin() + burst)) >
        4 * rmsOf(std::vector<int16_t>(worn.begin(), worn.begin() + burst)));
}

TEST_CASE("power cut-out: a transfer silences the PA for one to two seconds") {
  PaPowerCut cut(9);
  double t = 0;
  auto run = [&](double until, bool powered, int source) {
    float g = 1;
    for (; t < until; t += 0.02) g = cut.update(t, powered, source, true);
    return g;
  };
  CHECK(run(5, true, 1) == 1.0f);  // Source 1: GPU.
  run(5.2, true, 2);               // Transfer to source 2: APU.
  CHECK(cut.gain() == 0.0f);
  CHECK(cut.cutting());
  CHECK(run(6.0, true, 2) == 0.0f);  // Still silent 0.8 s into cut-out.
  CHECK(run(7.2, true, 2) == 1.0f);  // Restored after 1-2 s cut-out and ramp.
  // Transitions to/from unknown source (-1) never trigger a cut-out.
  CHECK(run(9, true, -1) == 1.0f);
  CHECK(run(10, true, 3) == 1.0f);
}

TEST_CASE("power cut-out: a short loss, a long loss, and the switch") {
  PaPowerCut cut(11);
  double t = 0;
  auto run = [&](double until, bool powered, bool on = true) {
    float g = 1;
    for (; t < until; t += 0.02) g = cut.update(t, powered, -1, on);
    return g;
  };
  run(2, true);
  CHECK(run(2.3, false) == 0.0f);  // 0.3 s power loss.
  CHECK(run(2.6, true) == 0.0f);   // Brief loss holds silence >= 1 s.
  CHECK(run(4.4, true) == 1.0f);
  CHECK(run(10, false) == 0.0f);  // Sustained outage keeps PA silent.
  CHECK(run(10.5, true) > 0.9f);  // Long outage ramps right back with power.
  // With cut-out simulation disabled (on = false), power loss still silences
  // PA, but recovery is immediate.
  CHECK(run(11, false, false) == 0.0f);
  CHECK(run(11.3, true, false) > 0.9f);
  CHECK(run(12, true, false) == 1.0f);
}

TEST_CASE("decode cache: aged PA copies and announcements first") {
  if (packsDir().empty()) return;
  DecodeCache cache(64u << 20);
  const std::string a = packsDir() + "/EJU/CallCabinSecureTakeoff.ogg";
  auto wait = [&](bool pa) {
    std::shared_ptr<PcmBuffer> p;
    for (int k = 0; k < 300 && !p; ++k) {
      p = cache.get(a, pa);
      if (!p) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return p;
  };
  // Modern: the PA and the interphone share the clean copy.
  auto clean = wait(false);
  REQUIRE(clean);
  CHECK(wait(true) == clean);
  // Old: the PA gets its own aged copy, the interphone keeps the clean one.
  cache.setPaAging(PaPreset::Old, "D-AIZA");
  auto aged = wait(true);
  REQUIRE(aged);
  CHECK(aged->samples.size() == clean->samples.size());
  CHECK(aged->samples != clean->samples);
  auto again = wait(false);
  REQUIRE(again);
  CHECK(again->samples == clean->samples);
  // The muffled twin is made from the aged copy.
  cache.setMuffleCutoff(800);
  auto both = wait(true);
  REQUIRE(both);
  CHECK(both->muffled.size() == both->samples.size());
  CHECK(both->samples == aged->samples);
  cache.shutdown();
}

namespace {

/// A speech-like test signal: a 180 Hz buzz with harmonics, in syllables of
/// 0.25 s with short gaps, at `amp` of full scale.
std::vector<int16_t> speech(double seconds, double amp) {
  std::vector<int16_t> v(static_cast<size_t>(seconds * kRate));
  for (size_t k = 0; k < v.size(); ++k) {
    const double t = static_cast<double>(k) / kRate;
    const double syl = std::fmod(t, 0.33) < 0.25 ? 1.0 : 0.0;
    double x = 0;
    for (int h = 1; h <= 8; ++h) x += std::sin(2 * kPi * 180 * h * t) / h;
    v[k] = static_cast<int16_t>(amp * 32767 * 0.5 * x * syl);
  }
  return v;
}

std::vector<int16_t> channel(const std::vector<int16_t>& stereo, int c) {
  std::vector<int16_t> out(stereo.size() / 2);
  for (size_t k = 0; k < out.size(); ++k) out[k] = stereo[2 * k + c];
  return out;
}

}  // namespace

TEST_CASE(
    "loudness: quiet and loud recordings end at the same level (Run1(XN))") {
  // Models real pack spread (e.g., -26 dBFS vs -17 dBFS recordings).
  std::vector<int16_t> quiet = speech(4, 0.08), loud = speech(4, 0.45);
  CHECK(loudnessDbfs(loud, kRate) - loudnessDbfs(quiet, kRate) > 8);
  normalizeLoudness(quiet, kRate, -18);
  normalizeLoudness(loud, kRate, -18);
  CHECK(loudnessDbfs(quiet, kRate) == doctest::Approx(-18).epsilon(0.06));
  CHECK(loudnessDbfs(loud, kRate) == doctest::Approx(-18).epsilon(0.06));
  // Silence stays silent, and nothing is pushed into hard clipping.
  std::vector<int16_t> silence(kRate, 0);
  normalizeLoudness(silence, kRate, -18);
  CHECK(rmsOf(silence) == 0);
  std::vector<int16_t> hot = speech(2, 0.9);
  normalizeLoudness(hot, kRate, -6);
  for (int16_t v : hot) CHECK_FALSE(std::abs(v) >= 32767);
}

TEST_CASE("soft limiter: unchanged below the knee, never reaches full scale") {
  CHECK(softLimit(0.5) == 0.5);
  CHECK(softLimit(-0.69) == -0.69);
  CHECK(softLimit(0.9) < 0.9);
  CHECK(softLimit(0.9) > softLimit(0.8));
  CHECK(softLimit(5.0) < 1.0);
  CHECK(softLimit(-5.0) > -1.0);
  CHECK(softLimit(std::nan("")) == 0.0);
}

TEST_CASE("old PA: no clicks, no hard clipping (Run1(XN))") {
  for (PaPreset p : {PaPreset::Worn, PaPreset::Old}) {
    std::vector<int16_t> in = speech(6, 0.7);
    in.resize(in.size() + kRate / 10, 0);  // Append 100 ms trailing silence.
    const std::vector<int16_t> out = agePa(in, kRate, p, 99);
    int atLimit = 0;
    for (int16_t v : out) atLimit += std::abs(v) >= 32767;
    CHECK(atLimit == 0);
    // The noise floor fades in and out: the first and last samples are
    // quiet, not a step of hum and hiss.
    CHECK(std::abs(out.front()) < 50);
    CHECK(std::abs(out.back()) < 50);
    // The biggest sample-to-sample step during a gap between syllables (where
    // only the noise floor plays) is small: soft ticks, not clicks.
    int maxStep = 0;
    for (size_t k = kRate; k + 1 < out.size(); ++k) {
      const double t = static_cast<double>(k) / kRate;
      if (std::fmod(t, 0.33) > 0.27 && std::fmod(t, 0.33) < 0.32)
        maxStep = std::max(maxStep, std::abs(out[k + 1] - out[k]));
    }
    CHECK(maxStep < 1600);  // Under 5% of int16 full scale.
  }
  // With cabin acoustics enabled (full = true), agePa preserves more low end
  // (200 Hz vs 2 kHz) for the downstream room filter.
  std::vector<int16_t> mix = tone(200, 2, 0.15);
  const std::vector<int16_t> hi = tone(2000, 2, 0.15);
  for (size_t k = 0; k < mix.size(); ++k)
    mix[k] = static_cast<int16_t>(mix[k] + hi[k]);
  auto ratio = [&](bool full) {
    const std::vector<int16_t> o = agePa(mix, kRate, PaPreset::Worn, 3, full);
    return levelAt(o, 200) / levelAt(o, 2000);
  };
  CHECK(ratio(true) > 1.3 * ratio(false));
}

TEST_CASE("cabin acoustics: stereo, the same loudness, some body") {
  const std::vector<int16_t> in = speech(4, 0.3);
  const std::vector<int16_t> out = cabinAcoustics(in, kRate);
  REQUIRE(out.size() == 2 * in.size());
  const std::vector<int16_t> l = channel(out, 0), r = channel(out, 1);
  CHECK(l != r);  // Asymmetric early reflections differ between L and R.
  const double inDb = 20 * std::log10(rmsOf(in));
  CHECK(20 * std::log10(0.5 * (rmsOf(l) + rmsOf(r))) ==
        doctest::Approx(inDb).epsilon(0.03));
  CHECK(cabinAcoustics(in, kRate) == out);
  // Both low (150 Hz) and high (2000 Hz) tones pass and keep their input level.
  const std::vector<int16_t> t = tone(150, 2, 0.1);
  const std::vector<int16_t> hi = tone(2000, 2, 0.1);
  const double lowGain =
      levelAt(channel(cabinAcoustics(t, kRate), 0), 150) / levelAt(t, 150);
  const double highGain =
      levelAt(channel(cabinAcoustics(hi, kRate), 0), 2000) / levelAt(hi, 2000);
  CHECK(lowGain > 0.5);
  CHECK(highGain > 0.5);
  // Reverb tail persists past the 0.3 s burst and decays before 0.6 s.
  std::vector<int16_t> burst = tone(500, 0.3, 0.3);
  burst.resize(static_cast<size_t>(kRate * 0.6), 0);
  const std::vector<int16_t> tail = channel(cabinAcoustics(burst, kRate), 0);
  CHECK(rmsOf(tail, static_cast<size_t>(kRate * 0.35)) > 10);
  CHECK(std::abs(tail.back()) < 300);
}

TEST_CASE("decode cache: loudness and stereo cabin acoustics for the PA") {
  if (packsDir().empty()) return;
  DecodeCache cache(64u << 20);
  cache.setMuffleCutoff(800);
  cache.setShaping(true, true);
  // A file with sound (some test files are silent placeholders).
  const std::string a = packsDir() + "/EJU/BoardingComplete.ogg";
  auto wait = [&](bool pa) {
    std::shared_ptr<PcmBuffer> p;
    for (int k = 0; k < 300 && !p; ++k) {
      p = cache.get(a, pa);
      if (!p) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return p;
  };
  auto pa = wait(true);
  REQUIRE(pa);
  CHECK(pa->channels == 2);
  CHECK(pa->muffled.size() == pa->frames());  // Muffled twin stays mono.
  auto interphone = wait(false);
  REQUIRE(interphone);
  CHECK(interphone->channels == 1);
  CHECK(interphone->frames() == pa->frames());
  // Boost quiet audio: this recording is louder than -18 dBFS and stays so.
  CHECK(loudnessDbfs(interphone->samples, interphone->rate) > -18.5);
  cache.shutdown();
}

TEST_CASE(
    "boost quiet audio: a quiet recording is raised, a loud one never lowered "
    "(Run3(XN))") {
  std::vector<int16_t> quiet = speech(4, 0.08), loud = speech(4, 0.45);
  const std::vector<int16_t> loudBefore = loud;
  normalizeLoudness(quiet, kRate, -18, true);
  normalizeLoudness(loud, kRate, -18, true);
  CHECK(loudnessDbfs(quiet, kRate) == doctest::Approx(-18).epsilon(0.06));
  CHECK(loud == loudBefore);
  // Boost-only loudness caps gain at +15 dB for very faint clips.
  std::vector<int16_t> faint = speech(4, 0.005);
  const double faintDb = loudnessDbfs(faint, kRate);
  normalizeLoudness(faint, kRate, -18, true);
  CHECK(loudnessDbfs(faint, kRate) ==
        doctest::Approx(faintDb + 15).epsilon(0.03));
}

TEST_CASE(
    "PA wear: 0 is a clean PA; the default 70 % is stronger than rc.3's "
    "presets at full strength (Run3(XN))") {
  const auto bass = tone(80, 1.0, 0.1), voice = tone(1500, 1.0, 0.1),
             treble = tone(7000, 1.0, 0.1);
  std::vector<int16_t> mix(bass.size());
  for (size_t k = 0; k < mix.size(); ++k)
    mix[k] = static_cast<int16_t>(bass[k] + voice[k] + treble[k]);
  for (PaPreset p : {PaPreset::Worn, PaPreset::Old}) {
    CAPTURE(static_cast<int>(p));
    CHECK(agePa(mix, kRate, p, 1, false, 0.0) == mix);
    // High-frequency roll-off steepens monotonically as wear increases.
    double last = 1e9;
    for (double wear : {0.2, 0.5, 0.7, 1.0}) {
      CAPTURE(wear);
      const auto out = agePa(mix, kRate, p, 1, false, wear);
      const double ratio = levelAt(out, 7000) / levelAt(out, 1500);
      CHECK(ratio < last);
      last = ratio;
    }
    // At the default 0.7 wear, the passband rolls off below 4.2 kHz, leaving
    // both 80 Hz bass and 7 kHz treble more than 20 dB below 1.5 kHz voice.
    const auto def = agePa(mix, kRate, p, 1, false, 0.7);
    CHECK(levelAt(def, 7000) < 0.1 * levelAt(def, 1500));
    CHECK(levelAt(def, 80) < 0.1 * levelAt(def, 1500));
  }
}

TEST_CASE("decoder: a rate limit decodes a 44.1 kHz file at half the rate") {
  if (packsDir().empty()) return;
  const std::string a = packsDir() + "/EJU/BoardingComplete.ogg";
  const DecodeResult full = decodeOgg(a);
  REQUIRE(full.pcm);
  REQUIRE(full.pcm->rate == 44100);
  DecodeLimits lim;
  lim.maxOutRate = 24000;
  const DecodeResult half = decodeOgg(a, lim);
  REQUIRE(half.pcm);
  CHECK(half.pcm->rate == 22050);
  CHECK(static_cast<double>(half.pcm->frames()) ==
        doctest::Approx(full.pcm->frames() / 2.0).epsilon(0.001));
  // Downsampling anti-alias low-pass preserves voice-band loudness.
  CHECK(loudnessDbfs(half.pcm->samples, half.pcm->rate) ==
        doctest::Approx(loudnessDbfs(full.pcm->samples, full.pcm->rate))
            .epsilon(0.05));
}

TEST_CASE(
    "decode cache: the music has its own worker and slot; a 30 min track "
    "decodes (Run3(XN))") {
  if (packsDir().empty()) return;
  // Regression guard: this boarding music track is 30:03.7, exceeding the
  // 30-minute announcement decode limit; music uses its own duration limit and
  // dedicated worker slot so long tracks decode and cannot be evicted.
  const std::string music =
      packsDir() + "/AAL/BoardingMusic~AA0825 Boarding.ogg";
  const std::string ann = packsDir() + "/EJU/BoardingComplete.ogg";
  DecodeCache cache(
      1u << 20);  // 1 MiB budget: deliberately too small for music.
  CHECK(!cache.get(music, true, false, true));
  // Announcements decode on their own worker without waiting behind music.
  std::shared_ptr<PcmBuffer> a;
  for (int k = 0; k < 300 && !a; ++k) {
    a = cache.get(ann, true, true);
    if (!a) std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  REQUIRE(a);
  CHECK(!cache.get(music, true, false, true));  // Music worker still decoding.
  std::shared_ptr<PcmBuffer> m;
  for (int k = 0; k < 6000 && !m; ++k) {
    m = cache.get(music, true, false, true);
    if (!m) std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  std::string err;
  CHECK_MESSAGE(!cache.failed(music, &err), err);
  REQUIRE(m);
  CHECK(m->rate <= DecodeCache::kMusicMaxRate);
  CHECK(m->seconds() > 30 * 60);
  // Overflowing the 1 MiB announcement LRU must never evict the music slot.
  for (const char* f :
       {"/EJU/CallCabinSecureTakeoff.ogg", "/EJU/BoardingComplete.ogg",
        "/UAL/BoardingMusic.ogg"}) {
    std::shared_ptr<PcmBuffer> p;
    for (int k = 0; k < 600 && !p; ++k) {
      p = cache.get(packsDir() + f, false, true);
      if (!p) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  }
  CHECK(cache.get(music, true, false, true) == m);
  cache.shutdown();
}
