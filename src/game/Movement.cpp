// SPDX-License-Identifier: MIT
//
// Footsteps and engine sounds, so you hear your units going (and stopping)
// and enemies moving near where you're looking. Each group is one sound,
// not one per unit: a squad's steps, a Vulture's hover, air rushing past a
// Wraith. Walkers step in time with their speed; hovering and flying units
// hum, the pitch rising as they speed up. Everything is panned and quieter
// with distance from your view. Settings: F10, Settings, Sounds.
#include <algorithm>
#include <cmath>

#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

constexpr int kHumOwnAir = 0, kHumOwnHover = 1, kHumEnemyAir = 2, kHumEnemyHover = 3;

Gait gaitOf(Unit u) {
  const UnitType t = u->getType();
  if (t == UnitTypes::Protoss_Interceptor || t == UnitTypes::Protoss_Scarab ||
      t == UnitTypes::Terran_Vulture_Spider_Mine || t == UnitTypes::Terran_Nuclear_Missile || (t.isBuilding() && !u->isLifted()))
    return Gait::None;
  if (u->isFlying()) return Gait::Air;
  if (t == UnitTypes::Terran_Vulture || t == UnitTypes::Hero_Jim_Raynor_Vulture || t.isWorker() ||
      t == UnitTypes::Protoss_Archon || t == UnitTypes::Protoss_Dark_Archon ||
      t == UnitTypes::Hero_Tassadar_Zeratul_Archon)
    return Gait::Hover;
  if (t.getRace() == Races::Zerg && t.size() != UnitSizeTypes::Large) return Gait::Skitter;
  if (t.size() == UnitSizeTypes::Large) return Gait::Heavy;
  return Gait::Light;
}

double speedOf(Unit u) { return std::hypot(u->getVelocityX(), u->getVelocityY()); }

}  // namespace

void Session::movementSounds() {
  const bool own = ctx_.config.getBool("move_sounds_own", true);
  const bool enemy = ctx_.config.getBool("move_sounds_enemy", true);
  const float volume = ctx_.config.getInt("move_sounds_volume", 60, 0, 100) / 100.0f;
  const int frame = Broodwar->getFrameCount();
  const bool quiet = !ctx_.audio.enabled() || volume <= 0 || Broodwar->isPaused() || !Broodwar->self();

  struct Group {
    int count = 0;
    double speed = 0, pan = 0, nearest = 1e9;
  };
  // [source][gait]: source 0 = who you command, 1 = enemies near your view.
  Group groups[2][static_cast<int>(Gait::None)];
  auto add = [&](int source, Unit u) {
    if (!u->exists() || u->isLoaded() || u->isBurrowed()) return;
    const Gait g = gaitOf(u);
    if (g == Gait::None) return;
    const double v = speedOf(u);
    if (v < 0.3) return;  // standing (or pushed a pixel)
    const TilePosition at = u->getTilePosition();
    Group& gr = groups[source][static_cast<int>(g)];
    ++gr.count;
    gr.speed += v;
    gr.pan += panRelative(at);
    gr.nearest = std::min(gr.nearest, std::hypot(double(at.x - cursor_.x), double(at.y - cursor_.y)));
  };
  if (!quiet && own) {
    // Workers going to and from minerals or gas are working, not travelling.
    int n = 0;
    for (Unit u : commandUnits()) {
      if (++n > 60) break;
      if (u->getType().isWorker() && (u->isGatheringMinerals() || u->isGatheringGas())) continue;
      add(0, u);
    }
  }
  if (!quiet && enemy) {
    // Your square and the eight around it (zoomed in or classic controls:
    // within 12 tiles of the cursor). Only enemies you can see.
    for (Player p : Broodwar->enemies())
      for (Unit u : p->getUnits()) {
        if (!u->isVisible() || !u->isDetected()) continue;
        const TilePosition at = u->getTilePosition();
        bool close = false;
        if (rts_ && !zoom_) {
          const int sx = at.x / squareSize(), sy = at.y / squareSize();
          close = std::abs(sx - squareX_) <= 1 && std::abs(sy - squareY_) <= 1;
        } else {
          close = std::max(std::abs(at.x - cursor_.x), std::abs(at.y - cursor_.y)) <= 12;
        }
        if (close) add(1, u);
      }
  }

  for (int source = 0; source < 2; ++source) {
    const bool isEnemy = source == 1;
    for (int gi = 0; gi < static_cast<int>(Gait::None); ++gi) {
      const Gait g = static_cast<Gait>(gi);
      const Group& gr = groups[source][gi];
      const double speed = gr.count ? gr.speed / gr.count : 0;
      const float pan = gr.count ? static_cast<float>(gr.pan / gr.count) : 0.0f;
      const float gain = volume * groupGain(gr.count, gr.nearest);
      if (g == Gait::Air || g == Gait::Hover) {
        const int slot = g == Gait::Air ? (isEnemy ? kHumEnemyAir : kHumOwnAir)
                                        : (isEnemy ? kHumEnemyHover : kHumOwnHover);
        ctx_.audio.setHum(slot, g, humHz(g, isEnemy, speed), pan, gr.count ? gain * (g == Gait::Air ? 0.30f : 0.14f) : 0.0f);
        continue;
      }
      int& next = nextStepFrame_[source][gi];
      if (gr.count == 0) {
        next = 0;  // the first step comes as soon as they move again
        continue;
      }
      if (frame < next) continue;
      next = frame + stepIntervalFrames(g, speed);
      // A squad: up to three overlapping steps a few milliseconds apart.
      const int feet = std::min(gr.count, 3);
      for (int i = 0; i < feet; ++i)
        ctx_.audio.footstep(g, pan + (i == 1 ? 0.08f : i == 2 ? -0.08f : 0.0f), gain * (i == 0 ? 1.0f : 0.6f),
                            isEnemy, i * 45 + static_cast<int>((frame * 7 + i * 13) % 20));
    }
  }
}

// F10, Settings, Sounds, Footsteps and engines.
void Session::openMovementSounds(size_t at, bool reopen) {
  Menu m;
  m.title = ctx_.t("MOVE_SOUNDS");
  MenuPage page{ctx_.t("MOVE_SOUNDS"), {}};
  auto toggle = [this](const char* key, const char* label, size_t index) {
    const bool on = ctx_.config.getBool(key, true);
    return MenuItem{ctx_.t(label, {ctx_.t(on ? "ON" : "OFF")}), [this, key, label, on, index] {
                      ctx_.config.setBool(key, !on);
                      ctx_.saveConfig();
                      if (on) silenceMovement();
                      openMovementSounds(index, true);
                      ctx_.say(label, {ctx_.t(!on ? "ON" : "OFF")});
                    }};
  };
  page.items.push_back(toggle("move_sounds_own", "MOVE_SOUNDS_OWN", 0));
  page.items.push_back(toggle("move_sounds_enemy", "MOVE_SOUNDS_ENEMY", 1));
  const int vol = ctx_.config.getInt("move_sounds_volume", 60, 0, 100);
  page.items.push_back({ctx_.t("MOVE_SOUNDS_VOLUME", {std::to_string(vol)}), [this, vol] {
    const int next = vol >= 100 ? 20 : (vol / 20 + 1) * 20;  // 20, 40 ... 100, then round again
    ctx_.config.set("move_sounds_volume", std::to_string(next));
    ctx_.saveConfig();
    openMovementSounds(2, true);
    ctx_.say("MOVE_SOUNDS_VOLUME", {std::to_string(next)});
  }});
  m.item = std::min(at, page.items.size() - 1);
  m.pages.push_back(std::move(page));
  // Choosing an item closed this menu; it comes back with the new value.
  if (reopen) menus_.pushQuiet(std::move(m));
  else openMenu(std::move(m));
}

void Session::silenceMovement() {
  for (int slot = 0; slot < Audio::kHumSlots; ++slot) ctx_.audio.setHum(slot, Gait::Hover, 120, 0, 0);
}

} // namespace bc
