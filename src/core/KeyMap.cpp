// SPDX-License-Identifier: MIT
#include "KeyMap.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

#include "Text.h"

namespace bc {

namespace {

// Upper bound on keymap file size (512 KB) to prevent malformed files from
// consuming excessive memory.
constexpr std::streamsize kMaxKeyMapBytes = 512 * 1024;

// Built-in default table for all four shortcut layers and their triggers.
// Uses StarCraft: Brood War's classic English command-card hotkeys, adjusted
// only where BlindCraft adds extra orders (such as load_here, unload_there,
// get_in, cancel) so no two orders available on the same unit collide.
// Reference: StarCraft: Brood War 1.16.1 command card hotkeys
// (https://liquipedia.net/starcraft/Hotkeys).
constexpr const char* kDefaultKeyMapText = R"(# Built-in defaults for BlindCraft quick-command layers.
[quick.triggers]
layer.actions = Alt+A
layer.produce = Alt+N
layer.build = Alt+B
layer.build_advanced = Alt+V

[quick.actions]
act.move = M
act.attack = A
act.patrol = P
act.hold = H
act.stop = S
act.smart = G
act.return_cargo = C
act.repair = R
act.siege = O
act.unsiege = O
act.burrow = U
act.unburrow = U
act.cloak = C
act.decloak = C
act.lift = L
act.land = L
act.rally = R
act.load_target = L
act.load_here = K
act.unload_all = U
act.unload_from = U
act.unload_there = D
act.get_in = B
act.cancel = X
tech.Stim_Packs = T
tech.Lockdown = L
tech.Nuclear_Strike = N
tech.Spider_Mines = I
tech.Scanner_Sweep = W
tech.Defensive_Matrix = D
tech.EMP_Shockwave = E
tech.Irradiate = I
tech.Yamato_Gun = Y
tech.Restoration = R
tech.Optical_Flare = F
tech.Healing = E
tech.Infestation = I
tech.Spawn_Broodlings = B
tech.Dark_Swarm = W
tech.Plague = L
tech.Consume = C
tech.Ensnare = E
tech.Parasite = R
tech.Psionic_Storm = T
tech.Hallucination = L
tech.Archon_Warp = R
tech.Dark_Archon_Meld = R
tech.Feedback = F
tech.Mind_Control = C
tech.Maelstrom = E
tech.Recall = R
tech.Stasis_Field = T
tech.Disruption_Web = D

[quick.produce]
# Terran
train.Terran_SCV = S
addon.Terran_Comsat_Station = C
addon.Terran_Nuclear_Silo = N
train.Terran_Nuclear_Missile = N
train.Terran_Marine = M
train.Terran_Firebat = F
train.Terran_Medic = C
train.Terran_Ghost = G
train.Terran_Vulture = V
train.Terran_Siege_Tank_Tank_Mode = T
train.Terran_Goliath = G
addon.Terran_Machine_Shop = C
train.Terran_Wraith = W
train.Terran_Dropship = D
train.Terran_Science_Vessel = V
train.Terran_Battlecruiser = B
train.Terran_Valkyrie = Y
addon.Terran_Control_Tower = C
addon.Terran_Covert_Ops = C
addon.Terran_Physics_Lab = P
research.EMP_Shockwave = E
research.Irradiate = I
upgrade.Titan_Reactor = T
upgrade.U_238_Shells = U
research.Stim_Packs = T
research.Restoration = R
research.Optical_Flare = F
upgrade.Caduceus_Reactor = D
upgrade.Terran_Infantry_Weapons = W
upgrade.Terran_Infantry_Armor = A
upgrade.Terran_Vehicle_Weapons = W
upgrade.Terran_Vehicle_Plating = P
upgrade.Terran_Ship_Weapons = S
upgrade.Terran_Ship_Plating = H
upgrade.Ion_Thrusters = I
research.Spider_Mines = M
research.Tank_Siege_Mode = S
upgrade.Charon_Boosters = C
research.Cloaking_Field = C
upgrade.Apollo_Reactor = A
research.Lockdown = L
research.Personnel_Cloaking = C
upgrade.Ocular_Implants = O
upgrade.Moebius_Reactor = M
research.Yamato_Gun = Y
upgrade.Colossus_Reactor = C

# Zerg
train.Zerg_Drone = D
train.Zerg_Zergling = Z
train.Zerg_Overlord = O
train.Zerg_Hydralisk = H
train.Zerg_Mutalisk = M
train.Zerg_Scourge = S
train.Zerg_Queen = Q
train.Zerg_Ultralisk = U
train.Zerg_Defiler = F
morph.Zerg_Lair = L
morph.Zerg_Hive = V
research.Burrowing = B
upgrade.Ventral_Sacs = T
upgrade.Antennae = A
upgrade.Pneumatized_Carapace = P
morph.Zerg_Sunken_Colony = U
morph.Zerg_Spore_Colony = S
upgrade.Metabolic_Boost = M
upgrade.Adrenal_Glands = A
upgrade.Zerg_Melee_Attacks = M
upgrade.Zerg_Missile_Attacks = A
upgrade.Zerg_Carapace = C
upgrade.Muscular_Augments = M
upgrade.Grooved_Spines = G
research.Lurker_Aspect = L
upgrade.Zerg_Flyer_Attacks = A
upgrade.Zerg_Flyer_Carapace = C
morph.Zerg_Greater_Spire = G
research.Spawn_Broodlings = B
research.Ensnare = E
upgrade.Gamete_Meiosis = G
upgrade.Anabolic_Synthesis = A
upgrade.Chitinous_Plating = C
research.Plague = G
research.Consume = C
upgrade.Metasynaptic_Node = M
morph.Zerg_Lurker = L
morph.Zerg_Guardian = G
morph.Zerg_Devourer = D
train.Zerg_Infested_Terran = I

# Protoss
train.Protoss_Probe = P
train.Protoss_Zealot = Z
train.Protoss_Dragoon = D
train.Protoss_High_Templar = T
train.Protoss_Dark_Templar = K
train.Protoss_Shuttle = S
train.Protoss_Reaver = V
train.Protoss_Observer = O
train.Protoss_Scout = S
train.Protoss_Carrier = C
train.Protoss_Arbiter = A
train.Protoss_Corsair = O
train.Protoss_Interceptor = I
train.Protoss_Scarab = R
upgrade.Protoss_Ground_Weapons = W
upgrade.Protoss_Ground_Armor = A
upgrade.Protoss_Plasma_Shields = S
upgrade.Protoss_Air_Weapons = W
upgrade.Protoss_Air_Armor = P
upgrade.Singularity_Charge = S
upgrade.Leg_Enhancements = L
upgrade.Scarab_Damage = S
upgrade.Reaver_Capacity = C
upgrade.Gravitic_Drive = G
upgrade.Gravitic_Boosters = G
upgrade.Sensor_Array = S
upgrade.Apial_Sensors = A
upgrade.Gravitic_Thrusters = G
upgrade.Carrier_Capacity = C
research.Disruption_Web = D
upgrade.Argus_Jewel = J
research.Psionic_Storm = P
research.Hallucination = H
upgrade.Khaydarin_Amulet = K
research.Mind_Control = M
research.Maelstrom = E
upgrade.Argus_Talisman = T
research.Recall = R
research.Stasis_Field = S
upgrade.Khaydarin_Core = K

[quick.build]
# Terran basic
build.Terran_Command_Center = C
build.Terran_Supply_Depot = S
build.Terran_Refinery = R
build.Terran_Barracks = B
build.Terran_Engineering_Bay = E
build.Terran_Missile_Turret = T
build.Terran_Academy = A
build.Terran_Bunker = U
# Zerg basic
build.Zerg_Hatchery = H
build.Zerg_Creep_Colony = C
build.Zerg_Extractor = E
build.Zerg_Spawning_Pool = S
build.Zerg_Evolution_Chamber = V
build.Zerg_Hydralisk_Den = D
# Protoss basic
build.Protoss_Nexus = N
build.Protoss_Pylon = P
build.Protoss_Assimilator = A
build.Protoss_Gateway = G
build.Protoss_Forge = F
build.Protoss_Photon_Cannon = C
build.Protoss_Cybernetics_Core = Y
build.Protoss_Shield_Battery = B

[quick.build_advanced]
# Terran advanced
build.Terran_Factory = F
build.Terran_Starport = S
build.Terran_Science_Facility = I
build.Terran_Armory = A
# Zerg advanced
build.Zerg_Spire = S
build.Zerg_Queens_Nest = Q
build.Zerg_Nydus_Canal = N
build.Zerg_Ultralisk_Cavern = U
build.Zerg_Defiler_Mound = D
# Protoss advanced
build.Protoss_Robotics_Facility = R
build.Protoss_Stargate = S
build.Protoss_Citadel_of_Adun = C
build.Protoss_Robotics_Support_Bay = B
build.Protoss_Fleet_Beacon = F
build.Protoss_Templar_Archives = T
build.Protoss_Observatory = O
build.Protoss_Arbiter_Tribunal = A
)";

constexpr const char* kUserKeysTemplate = R"(# BlindCraft - personal key overrides (keys.ini)
#
# Use this file to customize quick-command layer triggers and shortcuts.
# See keymaps/en.keys (or your language file in keymaps/) for the full list
# of sections and action names.
#
# WARNING: Any binding placed in this file overrides the active language
# keymap. BlindCraft does not yet check for collisions inside this file; if
# you assign two buildings or units from the same race/producer to the same
# key, one of them may become unreachable until you resolve the conflict here.
#
# To disable a shortcut, set its value to "none".
#
# Example (remove the leading '#' to activate):
#
# [quick.triggers]
# layer.actions = Alt+A
# layer.produce = Alt+N
# layer.build = Alt+B
# layer.build_advanced = Alt+V
#
# [quick.build]
# build.Terran_Barracks = B
#
# [quick.produce]
# train.Terran_Marine = M
)";

}  // namespace

const char* quickLayerContext(QuickLayer layer) {
  switch (layer) {
    case QuickLayer::Actions: return "quick.actions";
    case QuickLayer::Produce: return "quick.produce";
    case QuickLayer::Build: return "quick.build";
    case QuickLayer::BuildAdvanced: return "quick.build_advanced";
    case QuickLayer::None: break;
  }
  return "";
}

QuickLayer quickLayerFromTriggerId(const std::string& actionId) {
  const std::string id = toLower(trim(actionId));
  if (id == "layer.actions") return QuickLayer::Actions;
  if (id == "layer.produce") return QuickLayer::Produce;
  if (id == "layer.build") return QuickLayer::Build;
  if (id == "layer.build_advanced") return QuickLayer::BuildAdvanced;
  return QuickLayer::None;
}

bool KeyMap::isValidLangCode(const std::string& code) {
  if (code.empty() || code.size() > 16) return false;
  for (char ch : code) {
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                    (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
    if (!ok) return false;
  }
  return true;
}

void KeyMap::clear() { contexts_.clear(); }

void KeyMap::loadDefaults() {
  clear();
  parse(kDefaultKeyMapText);
}

void KeyMap::bind(const std::string& context, const std::string& actionId, const KeyCombo& combo) {
  const std::string ctx = toLower(trim(context));
  const std::string id = toLower(trim(actionId));
  const uint32_t code = combo.code();
  if (ctx.empty() || id.empty() || code == 0) return;

  // Remove any previous key assigned to this action in the same context so
  // higher-priority cascade layers cleanly replace lower-priority defaults.
  unbind(ctx, id);

  ContextBindings& cb = contexts_[ctx];
  cb.actionToCode[id] = code;
  auto& list = cb.codeToActions[code];
  if (std::find(list.begin(), list.end(), id) == list.end()) list.push_back(id);
}

void KeyMap::unbind(const std::string& context, const std::string& actionId) {
  const std::string ctx = toLower(trim(context));
  const std::string id = toLower(trim(actionId));
  auto ctxIt = contexts_.find(ctx);
  if (ctxIt == contexts_.end()) return;

  ContextBindings& cb = ctxIt->second;
  auto actIt = cb.actionToCode.find(id);
  if (actIt == cb.actionToCode.end()) return;

  const uint32_t oldCode = actIt->second;
  cb.actionToCode.erase(actIt);

  auto codeIt = cb.codeToActions.find(oldCode);
  if (codeIt != cb.codeToActions.end()) {
    auto& list = codeIt->second;
    list.erase(std::remove(list.begin(), list.end(), id), list.end());
    if (list.empty()) cb.codeToActions.erase(codeIt);
  }
}

size_t KeyMap::parse(const std::string& textIn) {
  std::string text = textIn;
  if (startsWith(text, "\xEF\xBB\xBF")) text.erase(0, 3);  // strip UTF-8 BOM

  std::istringstream in(text);
  std::string line;
  std::string currentContext;
  size_t applied = 0;

  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::string t = trim(line);
    if (t.empty() || t[0] == '#' || t[0] == ';') continue;

    if (t.front() == '[') {
      const size_t close = t.find(']');
      if (close != std::string::npos) currentContext = toLower(trim(t.substr(1, close - 1)));
      continue;
    }

    if (currentContext.empty()) continue;
    const size_t eq = t.find('=');
    if (eq == std::string::npos || eq == 0) continue;

    const std::string actionId = toLower(trim(t.substr(0, eq)));
    const std::string value = trim(t.substr(eq + 1));
    if (actionId.empty()) continue;

    if (value.empty() || toLower(value) == "none") {
      unbind(currentContext, actionId);
      ++applied;
      continue;
    }

    KeyCombo combo;
    if (KeyCombo::parse(value, combo)) {
      bind(currentContext, actionId, combo);
      ++applied;
    }
  }
  return applied;
}

bool KeyMap::loadFile(const std::string& path) {
  std::ifstream f(pathFromUtf8(path), std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  const std::streamsize size = f.tellg();
  if (size < 0 || size > kMaxKeyMapBytes) return false;
  f.seekg(0, std::ios::beg);
  std::string data(static_cast<size_t>(size), '\0');
  if (size > 0 && !f.read(&data[0], size)) return false;
  parse(data);
  return true;
}

void KeyMap::loadCascade(const std::string& keymapsDir, const std::string& langCode,
                         const std::string& userKeysPath) {
  // 1. Built-in code defaults.
  loadDefaults();
  // 2. English preset file.
  if (!keymapsDir.empty()) {
    loadFile(keymapsDir + "/en.keys");
    // 3. Active language preset file (overrides English only where specified).
    if (isValidLangCode(langCode) && toLower(langCode) != "en")
      loadFile(keymapsDir + "/" + langCode + ".keys");
  }
  // 4. User personal overrides (highest priority).
  if (!userKeysPath.empty()) loadFile(userKeysPath);
}

std::vector<std::string> KeyMap::actionsFor(const std::string& context, const KeyCombo& combo) const {
  auto ctxIt = contexts_.find(toLower(trim(context)));
  if (ctxIt == contexts_.end()) return {};
  auto codeIt = ctxIt->second.codeToActions.find(combo.code());
  if (codeIt == ctxIt->second.codeToActions.end()) return {};
  return codeIt->second;
}

std::optional<KeyCombo> KeyMap::keyFor(const std::string& context, const std::string& actionId) const {
  auto ctxIt = contexts_.find(toLower(trim(context)));
  if (ctxIt == contexts_.end()) return std::nullopt;
  auto actIt = ctxIt->second.actionToCode.find(toLower(trim(actionId)));
  if (actIt == ctxIt->second.actionToCode.end()) return std::nullopt;
  return KeyCombo::fromCode(actIt->second);
}

std::set<std::pair<std::string, std::string>> KeyMap::allActionKeys() const {
  std::set<std::pair<std::string, std::string>> out;
  for (const auto& ctxKv : contexts_)
    for (const auto& actKv : ctxKv.second.actionToCode) out.emplace(ctxKv.first, actKv.first);
  return out;
}

std::array<bool, 256> KeyMap::altVksInContext(const std::string& context) const {
  std::array<bool, 256> out{};
  auto ctxIt = contexts_.find(toLower(trim(context)));
  if (ctxIt == contexts_.end()) return out;
  for (const auto& kv : ctxIt->second.actionToCode) {
    const KeyCombo k = KeyCombo::fromCode(kv.second);
    if (k.alt && k.vk < 256) out[k.vk] = true;
  }
  return out;
}

bool KeyMap::ensureUserKeysFile(const std::string& path) {
  if (path.empty()) return false;
  const auto target = pathFromUtf8(path);
  std::error_code ec;
  if (std::filesystem::exists(target, ec)) return true;

  auto tmp = target;
  tmp += ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const std::string text(kUserKeysTemplate);
    f.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!f) {
      f.close();
      std::filesystem::remove(tmp, ec);
      return false;
    }
  }
  std::filesystem::rename(tmp, target, ec);
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
  return true;
}

}  // namespace bc
