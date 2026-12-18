// SPDX-License-Identifier: MIT
//
// "About this map": the map author's description from the map file, and an
// overview BlindCraft works out from the terrain (land areas, high ground,
// bases to expand to). Shown as a menu, one sentence per line, so it can be
// read at the player's own pace.
#include <algorithm>

#include "../core/ChkInfo.h"
#include "../core/Direction.h"
#include "../core/MapOverview.h"
#include "../platform/Mpq.h"
#include "Session.h"

using namespace BWAPI;

namespace bc {

namespace {

const char* levelKey(int level) {
  return level <= 0 ? "LEVEL_LOW" : level == 1 ? "LEVEL_HIGH" : "LEVEL_VERY_HIGH";
}

// The map's own description, from staredit\scenario.chk inside the map file.
std::string authorDescription(const std::string& scDir) {
  std::string path = Broodwar->mapPathName();
  if (path.empty()) return {};
  const bool absolute = path.size() > 2 && (path[1] == ':' || (path[0] == '\\' && path[1] == '\\'));
  if (!absolute && !scDir.empty()) path = scDir + "\\" + path;
  MpqArchive map;
  if (!map.open(path)) return {};
  std::string chk;
  if (!map.read("staredit\\scenario.chk", 8 * 1024 * 1024, chk)) return {};
  return parseChk(chk).description;
}

}  // namespace

std::vector<std::string> Session::mapInfoLines() {
  std::vector<std::string> lines;
  MapGrid g;
  g.width = mapW_;
  g.height = mapH_;
  g.walkable.assign(static_cast<size_t>(mapW_ * mapH_), 0);
  g.level.assign(static_cast<size_t>(mapW_ * mapH_), 0);
  for (int y = 0; y < mapH_; ++y)
    for (int x = 0; x < mapW_; ++x) {
      // A tile is ground when most of its 16 walk cells are walkable.
      int walk = 0;
      for (int wy = 0; wy < 4; ++wy)
        for (int wx = 0; wx < 4; ++wx) walk += Broodwar->isWalkable(x * 4 + wx, y * 4 + wy) ? 1 : 0;
      const size_t i = static_cast<size_t>(y * mapW_ + x);
      g.walkable[i] = walk >= 8;
      g.level[i] = static_cast<uint8_t>(std::min(2, Broodwar->getGroundHeight(x, y) / 2));
    }
  const TilePosition mine = Broodwar->self() ? Broodwar->self()->getStartLocation() : TilePositions::Invalid;
  for (TilePosition s : Broodwar->getStartLocations()) {
    if (s == mine) g.you = static_cast<int>(g.starts.size());
    g.starts.push_back({s.x, s.y});
  }
  for (Unit m : Broodwar->getStaticMinerals()) g.minerals.push_back({m->getInitialTilePosition().x, m->getInitialTilePosition().y});
  for (Unit q : Broodwar->getStaticGeysers()) g.geysers.push_back({q->getInitialTilePosition().x, q->getInitialTilePosition().y});
  const MapFacts f = analyseMap(g);

  lines.push_back(ctx_.t("MAP_HEAD", {Broodwar->mapName(), arg(mapW_), arg(mapH_), arg(static_cast<int>(g.starts.size()))}));
  if (g.you >= 0) {
    const GridPoint s = g.starts[static_cast<size_t>(g.you)];
    const Compass area = mapArea(s.x, s.y, mapW_, mapH_);
    const std::string where = area == Compass::Here ? ctx_.t("MAP_IN_CENTRE") : ctx_.t("MAP_IN_AREA", {ctx_.t(compassKey(area))});
    lines.push_back(f.yourLevel >= 0 ? ctx_.t("MAP_YOUR_BASE", {where, ctx_.t(levelKey(f.yourLevel))})
                                     : ctx_.t("MAP_YOUR_BASE_NO_LEVEL", {where}));
  }
  // Land: one piece, or islands.
  if (f.lands.size() <= 1) {
    lines.push_back(ctx_.t("MAP_ONE_LAND"));
  } else {
    lines.push_back(ctx_.t("MAP_LANDS", {arg(static_cast<int>(f.lands.size()))}));
    int empty = 0;
    for (const auto& l : f.lands)
      if (l.starts == 0) ++empty;
    if (f.yourLand >= 0) {
      const int others = f.lands[static_cast<size_t>(f.yourLand)].starts - 1;
      lines.push_back(others <= 0 ? ctx_.t("MAP_YOUR_ISLAND") : ctx_.t("MAP_YOUR_LAND_SHARED", {arg(others)}));
    }
    if (empty > 0) lines.push_back(ctx_.t("MAP_EMPTY_ISLANDS", {arg(empty)}));
  }
  // Height.
  lines.push_back(f.centreWalkable ? ctx_.t("MAP_CENTRE", {ctx_.t(levelKey(f.centreLevel))})
                                   : ctx_.t("MAP_CENTRE_NOT_GROUND"));
  if (!g.starts.empty() && f.centreLevel >= 0 && f.startsOnHigherGround > 0)
    lines.push_back(ctx_.t("MAP_STARTS_HIGHER", {arg(f.startsOnHigherGround), arg(static_cast<int>(g.starts.size()))}));
  lines.push_back(ctx_.t("MAP_GROUND_MIX", {arg(f.lowPct), arg(f.highPct), arg(f.veryHighPct)}));
  // Bases to expand to, nearest to you first.
  std::vector<BaseSite> expansions;
  for (const auto& b : f.bases)
    if (b.start < 0) expansions.push_back(b);
  lines.push_back(ctx_.t("MAP_EXPANSIONS", {arg(static_cast<int>(expansions.size()))}));
  if (g.you >= 0 && !expansions.empty()) {
    const GridPoint s = g.starts[static_cast<size_t>(g.you)];
    std::sort(expansions.begin(), expansions.end(), [&](const BaseSite& a, const BaseSite& b) {
      return std::max(std::abs(a.at.x - s.x), std::abs(a.at.y - s.y)) <
             std::max(std::abs(b.at.x - s.x), std::abs(b.at.y - s.y));
    });
    for (size_t i = 0; i < expansions.size() && i < 4; ++i) {
      const BaseSite& b = expansions[i];
      const Bearing br = bearing(s.x, s.y, b.at.x, b.at.y, 1);
      std::string line = ctx_.t("MAP_EXPANSION", {arg(br.distance), ctx_.t(compassKey(br.dir)), arg(b.minerals),
                                                   b.geysers ? ctx_.t("MAP_WITH_GAS") : ctx_.t("MAP_NO_GAS")});
      if (f.lands.size() > 1 && b.land != f.yourLand) line += ", " + ctx_.t("MAP_OTHER_LAND");
      line += ", " + ctx_.t("MAP_SQUARE", {squareName(b.at.x / squareSize(), b.at.y / squareSize())});
      lines.push_back(line);
    }
  }
  const std::string author = authorDescription(ctx_.scDir);
  if (!author.empty()) lines.push_back(ctx_.t("MAP_AUTHOR", {author}));
  return lines;
}

void Session::openMapInfo() {
  if (mapInfo_.empty()) mapInfo_ = mapInfoLines();
  Menu m;
  m.title = ctx_.t("MAP_ABOUT");
  MenuPage page{ctx_.t("MAP_ABOUT"), {}};
  for (const auto& l : mapInfo_) page.items.push_back({l, nullptr});
  m.pages.push_back(std::move(page));
  openMenu(std::move(m));
}

} // namespace bc
