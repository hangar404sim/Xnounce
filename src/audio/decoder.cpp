#include "audio/decoder.h"

// Suppress unused static callback warnings from vorbisfile.h; we supply custom
// FILE* callbacks so UTF-8 paths work consistently on Windows.
#define OV_EXCLUDE_STATIC_CALLBACKS
#include <vorbis/vorbisfile.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace xn {

namespace {

size_t readCb(void* ptr, size_t size, size_t n, void* src) {
  return std::fread(ptr, size, n, static_cast<FILE*>(src));
}

int seekCb(void* src, ogg_int64_t off, int whence) {
#if defined(_WIN32)
  return _fseeki64(static_cast<FILE*>(src), off, whence);
#else
  return fseeko(static_cast<FILE*>(src), static_cast<off_t>(off), whence);
#endif
}

long tellCb(void* src) {
#if defined(_WIN32)
  return static_cast<long>(_ftelli64(static_cast<FILE*>(src)));
#else
  return static_cast<long>(ftello(static_cast<FILE*>(src)));
#endif
}

struct FileCloser {
  void operator()(FILE* f) const {
    if (f) std::fclose(f);
  }
};

// Second-order low-pass biquad (Direct Form I) for decimation anti-aliasing,
// using the RBJ Audio EQ Cookbook formulas
// (https://www.w3.org/TR/audio-eq-cookbook/).
struct LowPass2 {
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
  double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  LowPass2(double fc, double rate, double q) {
    const double w0 = 2 * 3.14159265358979323846 * fc / rate;
    const double cw = std::cos(w0), al = std::sin(w0) / (2 * q);
    const double a0 = 1 + al;
    b0 = (1 - cw) / 2 / a0;
    b1 = (1 - cw) / a0;
    b2 = b0;
    a1 = -2 * cw / a0;
    a2 = (1 - al) / a0;
  }
  double run(double x) {
    double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    if (std::fabs(y) < 1e-12) y = 0;  // Flush subnormals during silence.
    x2 = x1;
    x1 = x;
    y2 = y1;
    y1 = y;
    return y;
  }
};

}  // namespace

DecodeResult decodeOgg(const std::string& utf8Path, const DecodeLimits& lim) {
  DecodeResult r;
  std::error_code ec;
  const auto path = std::filesystem::u8path(utf8Path);
  const uint64_t size = std::filesystem::file_size(path, ec);
  if (ec) {
    r.error = "cannot read file";
    return r;
  }
  if (size > lim.maxFileBytes) {
    r.error = "file too large";
    return r;
  }
#if defined(_WIN32)
  std::unique_ptr<FILE, FileCloser> file(
      _wfopen(path.wstring().c_str(), L"rb"));
#else
  std::unique_ptr<FILE, FileCloser> file(
      std::fopen(path.string().c_str(), "rb"));
#endif
  if (!file) {
    r.error = "cannot open file";
    return r;
  }
  OggVorbis_File vf;
  // close_func is null because unique_ptr<FILE> owns closing the stream.
  ov_callbacks cb{readCb, seekCb, nullptr, tellCb};
  if (ov_open_callbacks(file.get(), &vf, nullptr, 0, cb) != 0) {
    r.error = "not an Ogg Vorbis file";
    return r;
  }
  struct VfGuard {
    OggVorbis_File* v;
    ~VfGuard() { ov_clear(v); }
  } guard{&vf};

  const vorbis_info* info = ov_info(&vf, -1);
  if (!info || info->channels < 1 || info->channels > lim.maxChannels ||
      info->rate < lim.minRate || info->rate > lim.maxRate) {
    r.error = "unsupported channels or sample rate";
    return r;
  }
  const int channels = info->channels;
  const int rate = static_cast<int>(info->rate);
  const ogg_int64_t total = ov_pcm_total(&vf, -1);
  const double maxSamples = lim.maxSeconds * rate;
  if (total > 0 && static_cast<double>(total) > maxSamples) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "longer than the limit of %.0f min",
                  lim.maxSeconds / 60);
    r.error = buf;
    return r;
  }

  // Integer decimation by `step` behind a 4th-order Butterworth low-pass at
  // 45% of the new sample rate (90% of the new Nyquist). Cascaded biquad Q
  // factors are 1/(2 cos(pi/8)) ≈ 0.5412 and 1/(2 cos(3*pi/8)) ≈ 1.3066.
  const int step = lim.maxOutRate > 0 && rate > lim.maxOutRate
                       ? (rate + lim.maxOutRate - 1) / lim.maxOutRate
                       : 1;
  const double outRate = static_cast<double>(rate) / step;
  LowPass2 lp1(0.45 * outRate, rate, 0.5412), lp2(0.45 * outRate, rate, 1.3066);
  int phase = 0;

  auto pcm = std::make_shared<PcmBuffer>();
  pcm->rate = rate / step;
  if (total > 0) pcm->samples.reserve(static_cast<size_t>(total / step + 1));
  int section = 0;
  int holes = 0;
  while (true) {
    float** data = nullptr;
    const long n = ov_read_float(&vf, &data, 4096, &section);
    if (n == 0) break;
    if (n ==
        OV_HOLE) {  // Recoverable bitstream gap; cap retries on corrupt files.
      if (++holes > 100) {
        r.error = "stream too damaged";
        return r;
      }
      continue;
    }
    if (n < 0) {
      r.error = "decode error";
      return r;
    }
    const vorbis_info* cur = ov_info(&vf, section);
    const int ch = cur ? std::min(cur->channels, channels) : channels;
    for (long k = 0; k < n; ++k) {
      float mix = 0;
      for (int c = 0; c < ch; ++c) mix += data[c][k];
      mix /= static_cast<float>(ch);
      if (!std::isfinite(mix)) mix = 0;
      if (step > 1) {
        mix = static_cast<float>(lp2.run(lp1.run(mix)));
        if (++phase < step) continue;
        phase = 0;
      }
      mix = std::clamp(mix, -1.0f, 1.0f);
      pcm->samples.push_back(static_cast<int16_t>(std::lrint(mix * 32767.0f)));
    }
    if (static_cast<double>(pcm->samples.size()) * step > maxSamples) {
      r.error = "longer than the limit";
      return r;
    }
  }
  if (pcm->samples.empty()) {
    r.error = "no audio";
    return r;
  }
  r.pcm = std::move(pcm);
  return r;
}

namespace {

uint32_t le32(const std::vector<uint8_t>& b, size_t at) {
  return static_cast<uint32_t>(b[at]) | static_cast<uint32_t>(b[at + 1]) << 8 |
         static_cast<uint32_t>(b[at + 2]) << 16 |
         static_cast<uint32_t>(b[at + 3]) << 24;
}

uint16_t le16(const std::vector<uint8_t>& b, size_t at) {
  return static_cast<uint16_t>(b[at] | b[at + 1] << 8);
}

}  // namespace

DecodeResult decodeWavBytes(const std::vector<uint8_t>& b,
                            const DecodeLimits& lim) {
  DecodeResult r;
  if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) != 0 ||
      std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
    r.error = "not a WAV file";
    return r;
  }
  // Scan RIFF chunks for "fmt " and "data"; RIFF pads odd-sized chunks by 1
  // byte.
  int format = 0, channels = 0, bits = 0;
  uint32_t rate = 0;
  size_t dataAt = 0, dataBytes = 0;
  bool haveFmt = false, haveData = false;
  for (size_t at = 12; at + 8 <= b.size();) {
    const uint32_t size = le32(b, at + 4);
    const size_t body = at + 8;
    if (size > b.size() - body) {
      // Accept a truncated trailing "data" chunk rather than rejecting the
      // file.
      if (std::memcmp(b.data() + at, "data", 4) == 0) {
        dataAt = body;
        dataBytes = b.size() - body;
        haveData = true;
      }
      break;
    }
    if (std::memcmp(b.data() + at, "fmt ", 4) == 0 && size >= 16) {
      format = le16(b, body);
      channels = le16(b, body + 2);
      rate = le32(b, body + 4);
      bits = le16(b, body + 14);
      haveFmt = true;
    } else if (std::memcmp(b.data() + at, "data", 4) == 0) {
      dataAt = body;
      dataBytes = size;
      haveData = true;
    }
    at = body + size + (size & 1);
  }
  if (!haveFmt || !haveData) {
    r.error = "WAV file without format or data";
    return r;
  }
  if (format != 1 || (bits != 8 && bits != 16)) {
    r.error = "WAV file is not 8- or 16-bit PCM";
    return r;
  }
  if (channels < 1 || channels > lim.maxChannels) {
    r.error = "unsupported channel count";
    return r;
  }
  if (rate < static_cast<uint32_t>(lim.minRate) ||
      rate > static_cast<uint32_t>(lim.maxRate)) {
    r.error = "unsupported sample rate";
    return r;
  }
  const size_t frameBytes = static_cast<size_t>(channels) * (bits / 8);
  const size_t frames = dataBytes / frameBytes;
  if (frames == 0) {
    r.error = "WAV file has no samples";
    return r;
  }
  if (static_cast<double>(frames) / rate > lim.maxSeconds) {
    r.error = "sound too long";
    return r;
  }
  auto pcm = std::make_shared<PcmBuffer>();
  pcm->rate = static_cast<int>(rate);
  pcm->samples.resize(frames);
  for (size_t f = 0; f < frames; ++f) {
    long sum = 0;
    for (int c = 0; c < channels; ++c) {
      const size_t at =
          dataAt + f * frameBytes + static_cast<size_t>(c) * (bits / 8);
      // 8-bit WAV PCM is unsigned [0, 255] centered at 128.
      sum += bits == 16 ? static_cast<int16_t>(le16(b, at))
                        : (static_cast<long>(b[at]) - 128) * 256;
    }
    pcm->samples[f] = static_cast<int16_t>(sum / channels);
  }
  r.pcm = std::move(pcm);
  return r;
}

DecodeResult decodeWav(const std::string& utf8Path, const DecodeLimits& lim) {
  DecodeResult r;
  std::error_code ec;
  const auto path = std::filesystem::u8path(utf8Path);
  const uint64_t size = std::filesystem::file_size(path, ec);
  if (ec) {
    r.error = "cannot read file";
    return r;
  }
  if (size > lim.maxFileBytes) {
    r.error = "file too large";
    return r;
  }
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> bytes(static_cast<size_t>(size));
  if (!in.read(reinterpret_cast<char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()))) {
    r.error = "cannot read file";
    return r;
  }
  return decodeWavBytes(bytes, lim);
}

}  // namespace xn
