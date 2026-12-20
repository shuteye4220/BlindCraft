// SPDX-License-Identifier: MIT
#include "UnitVoices.h"

#include <algorithm>

#include "../core/Wav.h"
#include "../platform/Win.h"

namespace bc {

namespace {
constexpr size_t kMaxWav = 2 * 1024 * 1024;
constexpr size_t kMaxCached = 400;  // StarCraft has about 1100 lines; a game hears far fewer
}  // namespace

bool UnitVoices::read(const std::string& name, size_t maxBytes, std::string& out) const {
  for (const auto& a : archives_)
    if (a->read(name, maxBytes, out)) return true;
  return false;
}

bool UnitVoices::ready() {
  if (!ctx_.config.getBool("unit_voices", true)) return false;
  return tablesReady();
}

std::vector<std::string> UnitVoices::soundPaths() {
  std::vector<std::string> out;
  if (!tablesReady()) return out;
  for (int id = 0; id < 1144; ++id) {
    const std::string p = sounds_.path(id);
    if (!p.empty() && std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
  }
  return out;
}

std::shared_ptr<const std::vector<float>> UnitVoices::loadPath(const std::string& path) {
  if (!tablesReady() || path.empty()) return nullptr;
  auto it = pathCache_.find(path);
  if (it != pathCache_.end()) return it->second;
  std::string bytes;
  std::shared_ptr<const std::vector<float>> result;
  auto samples = std::make_shared<std::vector<float>>();
  if (read(path, kMaxWav, bytes) && decodeWav(bytes, Audio::kSampleRate, *samples)) result = std::move(samples);
  if (pathCache_.size() > 100) pathCache_.clear();
  pathCache_[path] = result;
  return result;
}

bool UnitVoices::tablesReady() {
  if (tried_) return sounds_.loaded();
  tried_ = true;
  if (ctx_.scDir.empty()) return false;
  // StarCraft's own order: the patch, then Brood War, then the original.
  for (const char* file : {"patch_rt.mpq", "BrooDat.mpq", "StarDat.mpq"}) {
    auto a = std::make_unique<MpqArchive>();
    if (a->open(ctx_.scDir + "\\" + file)) archives_.push_back(std::move(a));
  }
  std::string units, sfx, tbl, error;
  if (!read("arr\\units.dat", 64 * 1024, units) || !read("arr\\sfxdata.dat", 64 * 1024, sfx) ||
      !read("arr\\sfxdata.tbl", 256 * 1024, tbl)) {
    error = "unit sound tables not found in StarCraft's archives";
  } else {
    sounds_.load(units, sfx, tbl, error);
  }
  if (ctx_.log)
    ctx_.log(sounds_.loaded() ? "Unit voices: ready" : "Unit voices: off (" + error + ")");
  if (!sounds_.loaded()) archives_.clear();
  return sounds_.loaded();
}

std::shared_ptr<const std::vector<float>> UnitVoices::load(int id) {
  auto it = cache_.find(id);
  if (it != cache_.end()) return it->second;
  std::shared_ptr<const std::vector<float>> result;
  const std::string path = sounds_.path(id);
  std::string bytes;
  auto samples = std::make_shared<std::vector<float>>();
  if (!path.empty() && read(path, kMaxWav, bytes) && decodeWav(bytes, Audio::kSampleRate, *samples))
    result = std::move(samples);
  if (cache_.size() >= kMaxCached) cache_.clear();
  cache_[id] = result;  // a miss is remembered too, so it isn't retried every order
  return result;
}

void UnitVoices::play(SoundRange r, float pan) {
  if (r.empty()) return;
  std::uniform_int_distribution<int> pick(r.first, r.last);
  ctx_.audio.playVoice(load(pick(rng_)), pan, 0.6f);
}

void UnitVoices::what(int t, float pan) {
  if (ready()) play(sounds_.what(t), pan);
}
void UnitVoices::yes(int t, float pan) {
  if (!ready()) return;
  // Buildings have no "yes" lines; StarCraft plays their "what" sound.
  SoundRange r = sounds_.yes(t);
  play(r.empty() ? sounds_.what(t) : r, pan);
}
void UnitVoices::pissed(int t, float pan) {
  if (!ready()) return;
  SoundRange r = sounds_.pissed(t);
  play(r.empty() ? sounds_.what(t) : r, pan);
}

} // namespace bc
