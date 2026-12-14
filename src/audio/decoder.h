/// @file
/// Ogg Vorbis and PCM WAV decoding into 16-bit PCM, with validation limits for
/// untrusted pack files (docs/ARCHITECTURE.md § 4, rule 5).

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace xn {

struct PcmBuffer {
  /// Mono, or interleaved stereo (L, R) when `channels == 2` (cabin acoustics,
  /// docs/VP_SPEC.md § 4.6).
  std::vector<int16_t> samples;
  /// Closed-door low-passed copy: always mono, one sample per frame of
  /// `samples` (empty when muffling is disabled).
  std::vector<int16_t> muffled;
  int rate = 44100;  ///< Sample rate in Hz.
  int channels = 1;
  /// Number of sample frames (one frame spans all channels).
  size_t frames() const {
    return channels > 0 ? samples.size() / static_cast<size_t>(channels) : 0;
  }
  double seconds() const {
    return rate > 0 ? static_cast<double>(frames()) / rate : 0.0;
  }
  size_t bytes() const {
    return (samples.size() + muffled.size()) * sizeof(int16_t);
  }
};

struct DecodeLimits {
  uint64_t maxFileBytes = 256ull << 20;
  double maxSeconds = 30 * 60;
  int minRate = 8000, maxRate = 192000;  ///< Accepted sample rates in Hz.
  int maxChannels = 8;
  /// Output sample rate cap in Hz for `decodeOgg` (0 keeps the native rate).
  /// Files above this rate are low-passed and integer-decimated while decoding
  /// so the full-rate buffer is never allocated (docs/ARCHITECTURE.md § 3).
  int maxOutRate = 0;
};

struct DecodeResult {
  std::shared_ptr<PcmBuffer> pcm;  ///< Null on failure (see `error`).
  std::string error;
};

/// Decodes an Ogg Vorbis file into mono 16-bit PCM, downmixing multi-channel
/// streams and applying `limits`.
DecodeResult decodeOgg(const std::string& utf8Path,
                       const DecodeLimits& limits = {});

/// Decodes an uncompressed 8- or 16-bit PCM WAV file into mono 16-bit PCM.
/// Used for X-Plane's own sounds, such as the 737 cabin chime.
DecodeResult decodeWav(const std::string& utf8Path,
                       const DecodeLimits& limits = {});
/// Same as `decodeWav()`, operating on an in-memory buffer with bounds checks
/// on every RIFF chunk so damaged input returns an error instead of crashing.
DecodeResult decodeWavBytes(const std::vector<uint8_t>& bytes,
                            const DecodeLimits& limits = {});

}  // namespace xn
