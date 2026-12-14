/// @file
/// Cabin PA signal processing on 16-bit PCM (docs/VP_SPEC.md § 4.6): loudness
/// boost for quiet recordings, aged PA speaker/amplifier simulation (band
/// limiting, resonance, soft clipping, hiss, 400 Hz aircraft AC hum, crackle,
/// dropouts, handset feedback), and stereo cabin acoustics. Runs on the decode
/// worker thread.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace xn {

/// Cabin PA aging preset. `Modern` leaves audio unprocessed.
enum class PaPreset { Modern = 0, Worn = 1, Old = 2 };

/// Maps the "PA system" setting: 0 Modern, 1 Worn, 2 Old, 3 Random per
/// airframe. Random hashes `tailNumber` deterministically so an airframe keeps
/// its preset from flight to flight.
PaPreset resolvePaPreset(int setting, const std::string& tailNumber);

/// Deterministic PRNG seed for one airframe and audio file, so repeated plays
/// of the same file on the same airframe have identical artifacts.
uint64_t paSeed(const std::string& tailNumber, const std::string& path);

/// Returns an aged copy of mono `in` (`Modern` or `wear <= 0.005` returns `in`
/// unchanged). RMS level is matched to the input through `softLimit()`.
/// @param fullBody Lowers the speaker high-pass cutoff when stereo cabin
///        acoustics are active (at 70% default wear: Worn ~180 Hz, Old ~275 Hz
///        instead of ~320 Hz and ~450 Hz).
/// @param wear Aging intensity in [0, 1] (0 = clean PA, 1 = full preset).
std::vector<int16_t> agePa(const std::vector<int16_t>& in, int rate,
                           PaPreset preset, uint64_t seed,
                           bool fullBody = false, double wear = 1.0);

/// Gated, K-weighting-inspired loudness of mono `pcm` in dBFS over 400 ms
/// blocks. Returns -100 for silence or invalid input.
double loudnessDbfs(const std::vector<int16_t>& pcm, int rate);
/// Scales mono `pcm` toward `targetDbfs` (docs/VP_SPEC.md § 4.6: -18 dBFS for
/// announcements, -20 dBFS for music). Gain is clamped to [-20, +15] dB and
/// peaks are rounded through `softLimit()`.
/// @param boostOnly Only amplify quieter recordings; never attenuate louder
/// ones.
void normalizeLoudness(std::vector<int16_t>& pcm, int rate, double targetDbfs,
                       bool boostOnly = false);

/// Applies stereo cabin acoustics to mono `in` (docs/VP_SPEC.md § 4.6):
/// low-shelf body below ~220 Hz, early ceiling-speaker reflections, and a
/// ~0.5 s room tail. Returns interleaved stereo (L, R) matched to input RMS
/// through `softLimit()`.
std::vector<int16_t> cabinAcoustics(const std::vector<int16_t>& in, int rate);

/// Smooth peak limiter: linear for |x| <= 0.7, tanh-compressed toward +/-1
/// above (non-finite inputs return 0).
double softLimit(double x);

}  // namespace xn
