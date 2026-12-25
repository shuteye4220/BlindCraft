// SPDX-License-Identifier: MIT
#include "Audio.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"

namespace bc {

namespace {
constexpr uint32_t kRate = 44100;
constexpr size_t kMaxVoices = 32;
constexpr double kTwoPi = 6.283185307179586;

enum class Wave : uint8_t { Sine, Triangle, Square, Noise, NoiseLow, Sample, SampleFx };

struct Voice {
  Wave wave = Wave::Sine;
  double phase = 0, freq = 440, freqEnd = 440;
  uint32_t delay = 0, length = 0, pos = 0;
  float gain = 0.3f, left = 0.7f, right = 0.7f;
  bool active = false;
  float lp = 0, lpA = -1, lpGain = 1;  // Wave::NoiseLow: low-pass state; `freq` is the cut-off
  std::shared_ptr<const std::vector<float>> sample;  // Wave::Sample only
};

// A continuous sound the game thread steers; the audio thread glides to
// the targets so changes never click.
struct Hum {
  std::atomic<float> targetGain{0}, targetPan{0}, targetHz{120};
  std::atomic<int> kind{static_cast<int>(Gait::Hover)};
  float gain = 0, pan = 0, hz = 120;
  double phase = 0, wobble = 0;
  float lp1 = 0, lp2 = 0;
  float a = 0.1f, aGain = 1, aHz = -1;  // air's low-pass, recomputed as the pitch glides
};

double hzOf(double midi) { return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0); }
}  // namespace

struct Audio::Impl {
  ma_device device{};
  bool running = false;
  std::atomic<float> volume{0.6f};
  std::mutex pendingMutex;
  std::vector<Voice> pending;  // filled by the game thread
  Voice voices[kMaxVoices];    // owned by the audio thread
  Hum hums[Audio::kHumSlots];
  uint32_t noise = 0x12345678u;

  float noiseSample() {
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    return static_cast<float>(noise & 0xFFFF) / 32768.0f - 1.0f;
  }

  void render(float* out, ma_uint32 frames) {
    {
      // Never block the audio thread: if the game thread holds the lock,
      // new sounds simply start on the next buffer (a few ms later).
      std::unique_lock<std::mutex> lock(pendingMutex, std::try_to_lock);
      if (lock.owns_lock() && !pending.empty()) {
        for (const Voice& v : pending) {
          if (v.wave == Wave::Sample)
            for (auto& slot : voices)
              if (slot.wave == Wave::Sample) slot.active = false;
          for (auto& slot : voices) {
            if (!slot.active) {
              slot = v;
              slot.active = true;
              break;
            }
          }
        }
        pending.clear();
      }
    }
    const float vol = volume.load();
    for (ma_uint32 i = 0; i < frames; ++i) {
      float l = 0, r = 0;
      for (auto& v : voices) {
        if (!v.active) continue;
        if (v.delay) {
          --v.delay;
          continue;
        }
        if (v.wave == Wave::Sample || v.wave == Wave::SampleFx) {
          const float s = (*v.sample)[v.pos] * v.gain;
          l += s * v.left;
          r += s * v.right;
          if (++v.pos >= v.length) v.active = false;
          continue;
        }
        const double t = static_cast<double>(v.pos) / v.length;
        const double f = v.freq + (v.freqEnd - v.freq) * t;
        float s;
        switch (v.wave) {
          case Wave::Sine: s = static_cast<float>(std::sin(v.phase)); break;
          case Wave::Triangle: {
            double p = v.phase / kTwoPi;
            s = static_cast<float>(4.0 * std::fabs(p - std::floor(p + 0.5)) - 1.0);
            break;
          }
          case Wave::Square: s = std::sin(v.phase) >= 0 ? 0.6f : -0.6f; break;
          case Wave::NoiseLow: {
            // One-pole low-pass: lower cut-off, duller step. Scaled back up
            // so a low cut-off isn't much quieter.
            if (v.lpA < 0) {  // worked out once: the cut-off doesn't glide
              v.lpA = static_cast<float>(1.0 - std::exp(-kTwoPi * std::max(20.0, v.freq) / kRate));
              v.lpGain = std::min(6.0f, std::sqrt((2.0f - v.lpA) / v.lpA) * 0.5f);
            }
            v.lp += v.lpA * (noiseSample() - v.lp);
            s = v.lp * v.lpGain;
            break;
          }
          default: s = noiseSample(); break;
        }
        v.phase += kTwoPi * f / kRate;
        if (v.phase > kTwoPi) v.phase -= kTwoPi;
        // 4 ms attack, release over the last 30% of the sound.
        const uint32_t attack = kRate / 250;
        float env = v.pos < attack ? static_cast<float>(v.pos) / attack : 1.0f;
        const double rel = 0.7;
        if (t > rel) env *= static_cast<float>((1.0 - t) / (1.0 - rel));
        s *= env * v.gain;
        l += s * v.left;
        r += s * v.right;
        if (++v.pos >= v.length) v.active = false;
      }
      for (auto& h : hums) {
        const float tg = h.targetGain.load(std::memory_order_relaxed);
        if (tg <= 0 && h.gain < 1e-4f) {
          h.gain = 0;
          continue;
        }
        h.gain += (tg - h.gain) * 0.0004f;  // ~60 ms glide
        h.pan += (h.targetPan.load(std::memory_order_relaxed) - h.pan) * 0.0004f;
        h.hz += (h.targetHz.load(std::memory_order_relaxed) - h.hz) * 0.0002f;
        float s;
        if (h.kind.load(std::memory_order_relaxed) == static_cast<int>(Gait::Air)) {
          // Air rushing past: two-pole low-passed noise, with a faint low engine tone.
          if (std::fabs(h.hz - h.aHz) > 2.0f) {
            h.aHz = h.hz;
            h.a = static_cast<float>(1.0 - std::exp(-kTwoPi * std::max(20.0f, h.hz) / kRate));
            h.aGain = std::min(8.0f, std::sqrt((2.0f - h.a) / h.a)) * 0.8f;
          }
          h.lp1 += h.a * (noiseSample() - h.lp1);
          h.lp2 += h.a * (h.lp1 - h.lp2);
          s = h.lp2 * h.aGain +
              0.15f * static_cast<float>(std::sin(h.phase));
          h.phase += kTwoPi * (h.hz * 0.2) / kRate;
        } else {
          // Hover: a soft hum and its octave, with a slow wobble.
          const double p = h.phase / kTwoPi;
          const float tri = static_cast<float>(4.0 * std::fabs(2 * p - std::floor(2 * p + 0.5)) - 1.0);
          s = (0.6f * static_cast<float>(std::sin(h.phase)) + 0.25f * tri) *
              (1.0f + 0.15f * static_cast<float>(std::sin(h.wobble)));
          h.phase += kTwoPi * h.hz / kRate;
          h.wobble += kTwoPi * 6.0 / kRate;
          if (h.wobble > kTwoPi) h.wobble -= kTwoPi;
        }
        if (h.phase > kTwoPi) h.phase -= kTwoPi;
        const double ang = (std::clamp(h.pan, -1.0f, 1.0f) + 1.0) * 0.25 * 3.14159265358979;
        s *= h.gain;
        l += s * static_cast<float>(std::cos(ang));
        r += s * static_cast<float>(std::sin(ang));
      }
      l *= vol;
      r *= vol;
      // Soft clip so stacked alerts never crack.
      out[2 * i] = l / (1.0f + std::fabs(l));
      out[2 * i + 1] = r / (1.0f + std::fabs(r));
    }
  }

  static void callback(ma_device* dev, void* out, const void*, ma_uint32 frames) {
    static_cast<Impl*>(dev->pUserData)->render(static_cast<float*>(out), frames);
  }

  void add(Wave w, double hz, double hzEnd, int ms, float pan, float gain, int delayMs) {
    Voice v;
    v.wave = w;
    v.freq = hz;
    v.freqEnd = hzEnd;
    v.length = static_cast<uint32_t>(kRate * ms / 1000);
    queue(std::move(v), pan, gain, delayMs);
  }

  void queue(Voice v, float pan, float gain, int delayMs) {
    if (!running) return;
    if (v.length == 0) v.length = 1;
    v.delay = static_cast<uint32_t>(kRate * (delayMs < 0 ? 0 : delayMs) / 1000);
    v.gain = gain;
    if (pan < -1) pan = -1;
    if (pan > 1) pan = 1;
    // Constant-power pan.
    const double a = (pan + 1.0) * 0.25 * 3.14159265358979;
    v.left = static_cast<float>(std::cos(a));
    v.right = static_cast<float>(std::sin(a));
    std::lock_guard<std::mutex> lock(pendingMutex);
    if (pending.size() < kMaxVoices) pending.push_back(std::move(v));
  }
};

Audio::Audio() : impl_(std::make_unique<Impl>()) {}
Audio::~Audio() { shutdown(); }

bool Audio::start(float volume) {
  if (impl_->running) return true;
  impl_->volume.store(volume);
  ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
  cfg.playback.format = ma_format_f32;
  cfg.playback.channels = 2;
  cfg.sampleRate = kRate;
  cfg.periodSizeInMilliseconds = 10;  // low latency for cursor feedback
  cfg.dataCallback = &Impl::callback;
  cfg.pUserData = impl_.get();
  if (ma_device_init(nullptr, &cfg, &impl_->device) != MA_SUCCESS) return false;
  if (ma_device_start(&impl_->device) != MA_SUCCESS) {
    ma_device_uninit(&impl_->device);
    return false;
  }
  impl_->running = true;
  return true;
}

void Audio::shutdown() {
  if (!impl_ || !impl_->running) return;
  ma_device_uninit(&impl_->device);
  impl_->running = false;
}

void Audio::setVolume(float v) {
  if (v < 0) v = 0;
  if (v > 1) v = 1;
  impl_->volume.store(v);
}
float Audio::volume() const { return impl_->volume.load(); }

void Audio::cursorStep(Terrain t, double hz, float pan) {
  if (!enabled_) return;
  switch (t) {
    case Terrain::Low: impl_->add(Wave::Sine, hz, hz, 70, pan, 0.35f, 0); break;
    case Terrain::High: impl_->add(Wave::Triangle, hz, hz, 70, pan, 0.40f, 0); break;
    case Terrain::Unwalkable: impl_->add(Wave::Noise, 0, 0, 45, pan, 0.18f, 0); break;
    case Terrain::Unexplored: impl_->add(Wave::Sine, hz, hz, 50, pan, 0.10f, 0); break;
  }
}

void Audio::objectHere(ObjectKind k, float pan) {
  if (!enabled_) return;
  switch (k) {
    case ObjectKind::Own:
      impl_->add(Wave::Sine, hzOf(76), hzOf(76), 60, pan, 0.30f, 75);
      impl_->add(Wave::Sine, hzOf(81), hzOf(81), 80, pan, 0.30f, 135);
      break;
    case ObjectKind::Ally:
      impl_->add(Wave::Sine, hzOf(79), hzOf(79), 90, pan, 0.30f, 75);
      break;
    case ObjectKind::Enemy:
      impl_->add(Wave::Square, hzOf(69), hzOf(69), 60, pan, 0.22f, 75);
      impl_->add(Wave::Square, hzOf(64), hzOf(64), 90, pan, 0.22f, 135);
      break;
    case ObjectKind::Resource:
      impl_->add(Wave::Triangle, hzOf(84), hzOf(84), 120, pan, 0.25f, 75);
      break;
    case ObjectKind::Neutral:
      impl_->add(Wave::Triangle, hzOf(60), hzOf(60), 80, pan, 0.2f, 75);
      break;
  }
}

void Audio::edge(float pan) {
  if (cue(Cue::Edge, pan, 0.5f)) return;
  if (enabled_) impl_->add(Wave::Noise, 0, 0, 90, pan, 0.35f, 0);
}

void Audio::alert(float pan) {
  if (cue(Cue::Alert, pan, 0.6f)) return;
  if (!enabled_) return;
  for (int i = 0; i < 3; ++i) {
    impl_->add(Wave::Square, 880, 880, 90, pan, 0.25f, i * 200);
    impl_->add(Wave::Square, 660, 660, 90, pan, 0.25f, i * 200 + 100);
  }
}

void Audio::complete() {
  if (cue(Cue::Complete, 0, 0.5f)) return;
  if (!enabled_) return;
  impl_->add(Wave::Sine, hzOf(72), hzOf(72), 90, 0, 0.25f, 0);
  impl_->add(Wave::Sine, hzOf(76), hzOf(76), 90, 0, 0.25f, 90);
  impl_->add(Wave::Sine, hzOf(79), hzOf(79), 140, 0, 0.25f, 180);
}

void Audio::error() {
  if (cue(Cue::Error, 0, 0.5f)) return;
  if (enabled_) impl_->add(Wave::Square, 150, 120, 160, 0, 0.3f, 0);
}
void Audio::menuMove() {
  if (cue(Cue::MenuMove, 0, 0.35f)) return;
  if (enabled_) impl_->add(Wave::Sine, 1400, 1400, 18, 0, 0.12f, 0);
}
void Audio::menuWrap() {
  if (cue(Cue::MenuWrap, 0, 0.5f)) return;
  if (enabled_) impl_->add(Wave::Triangle, 700, 500, 70, 0, 0.25f, 0);
}
void Audio::modeChange() {
  if (cue(Cue::ModeChange, 0, 0.5f)) return;
  if (enabled_) impl_->add(Wave::Sine, 600, 900, 90, 0, 0.22f, 0);
}
void Audio::select() {
  if (cue(Cue::Select, 0, 0.5f)) return;
  if (enabled_) impl_->add(Wave::Sine, 1000, 1300, 40, 0, 0.22f, 0);
}
void Audio::deselect() {
  if (cue(Cue::Deselect, 0, 0.5f)) return;
  if (enabled_) impl_->add(Wave::Sine, 1300, 1000, 40, 0, 0.22f, 0);
}
void Audio::commandOk() {
  if (cue(Cue::CommandOk, 0, 0.5f)) return;
  if (enabled_) impl_->add(Wave::Triangle, hzOf(79), hzOf(84), 60, 0, 0.2f, 0);
}

void Audio::buildable(float pan) {
  if (cue(Cue::Buildable, pan, 0.35f)) return;
  // Two quiet high notes a fifth apart, after the step sound so both are heard.
  if (!enabled_) return;
  impl_->add(Wave::Sine, hzOf(91), hzOf(91), 45, pan, 0.07f, 35);
  impl_->add(Wave::Sine, hzOf(98), hzOf(98), 60, pan, 0.06f, 75);
}

void Audio::playVoice(std::shared_ptr<const std::vector<float>> samples, float pan, float gain) {
  if (!enabled_ || !samples || samples->empty()) return;
  Voice v;
  v.wave = Wave::Sample;
  v.length = static_cast<uint32_t>(samples->size());
  v.sample = std::move(samples);
  impl_->queue(std::move(v), pan, gain, 0);
}

void Audio::footstep(Gait g, float pan, float gain, bool enemy, int delayMs) {
  if (!enabled_ || gain <= 0) return;
  switch (g) {
    case Gait::Light:  // a soft tap
      impl_->add(Wave::NoiseLow, 1800, 1800, 35, pan, 0.22f * gain, delayMs);
      impl_->add(Wave::Sine, 180, 120, 30, pan, 0.12f * gain, delayMs);
      break;
    case Gait::Skitter:  // claws: two quick light ticks
      impl_->add(Wave::NoiseLow, 3500, 3500, 16, pan, 0.16f * gain, delayMs);
      impl_->add(Wave::NoiseLow, 3000, 3000, 14, pan, 0.12f * gain, delayMs + 40);
      break;
    case Gait::Heavy:  // a deep thud
      impl_->add(Wave::Sine, 70, 45, 140, pan, 0.40f * gain, delayMs);
      impl_->add(Wave::NoiseLow, 400, 400, 90, pan, 0.22f * gain, delayMs);
      break;
    default: return;
  }
  if (enemy) impl_->add(Wave::Triangle, 98, 92, 60, pan, 0.10f * gain, delayMs);
}

void Audio::setHum(int slot, Gait g, double hz, float pan, float gain) {
  if (slot < 0 || slot >= kHumSlots) return;
  Hum& h = impl_->hums[slot];
  if (!enabled_ || !impl_->running) gain = 0;
  h.kind.store(static_cast<int>(g == Gait::Air ? Gait::Air : Gait::Hover), std::memory_order_relaxed);
  h.targetHz.store(static_cast<float>(hz), std::memory_order_relaxed);
  h.targetPan.store(pan, std::memory_order_relaxed);
  h.targetGain.store(gain, std::memory_order_relaxed);
}

void Audio::setCue(Cue c, std::shared_ptr<const std::vector<float>> samples) {
  if (c < Cue::Count) cues_[static_cast<size_t>(c)] = std::move(samples);
}

bool Audio::cue(Cue c, float pan, float gain) {
  if (!enabled_ || c >= Cue::Count) return false;
  const auto& s = cues_[static_cast<size_t>(c)];
  if (!s || s->empty()) return false;
  playSound(s, pan, gain);
  return true;
}

void Audio::playSound(std::shared_ptr<const std::vector<float>> samples, float pan, float gain) {
  if (!enabled_ || !samples || samples->empty()) return;
  Voice v;
  v.wave = Wave::SampleFx;
  v.length = static_cast<uint32_t>(samples->size());
  v.sample = std::move(samples);
  impl_->queue(std::move(v), pan, gain, 0);
}

} // namespace bc
