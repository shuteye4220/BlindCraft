// SPDX-License-Identifier: MIT
#include "MapOverview.h"

#include <algorithm>
#include <map>
#include <climits>
#include <cstdlib>

namespace bc {

namespace {
int dist(GridPoint a, GridPoint b) { return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y)); }
}  // namespace

MapFacts analyseMap(const MapGrid& g) {
  MapFacts f;
  const int w = g.width, h = g.height;
  const size_t n = static_cast<size_t>(w > 0 && h > 0 ? w * h : 0);
  if (n == 0 || g.walkable.size() != n || g.level.size() != n) return f;
  auto idx = [w](int x, int y) { return static_cast<size_t>(y * w + x); };

  // Land areas: flood fill over walkable tiles, diagonals included so narrow
  // bridges and ramps don't split the ground.
  std::vector<int> label(n, -1);
  std::vector<int> sizes;
  std::vector<long> sumX, sumY;
  std::vector<size_t> stack;
  int walkableTiles = 0, levelCount[3] = {0, 0, 0};
  for (size_t i = 0; i < n; ++i) {
    if (!g.walkable[i]) continue;
    ++walkableTiles;
    ++levelCount[std::min<int>(g.level[i], 2)];
    if (label[i] >= 0) continue;
    const int id = static_cast<int>(sizes.size());
    sizes.push_back(0);
    sumX.push_back(0);
    sumY.push_back(0);
    label[i] = id;
    stack.push_back(i);
    while (!stack.empty()) {
      const size_t c = stack.back();
      stack.pop_back();
      const int cx = static_cast<int>(c % static_cast<size_t>(w)), cy = static_cast<int>(c / static_cast<size_t>(w));
      ++sizes[static_cast<size_t>(id)];
      sumX[static_cast<size_t>(id)] += cx;
      sumY[static_cast<size_t>(id)] += cy;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
          const int nx = cx + dx, ny = cy + dy;
          if ((dx || dy) && nx >= 0 && ny >= 0 && nx < w && ny < h) {
            const size_t j = idx(nx, ny);
            if (g.walkable[j] && label[j] < 0) {
              label[j] = id;
              stack.push_back(j);
            }
          }
        }
    }
  }
  if (walkableTiles == 0) return f;
  f.lowPct = levelCount[0] * 100 / walkableTiles;
  f.highPct = levelCount[1] * 100 / walkableTiles;
  f.veryHighPct = levelCount[2] * 100 / walkableTiles;

  // Keep areas of real size (1% of the ground, or holding a start location);
  // the rest are pockets and doodads.
  auto labelNear = [&](GridPoint p) {
    // The nearest walkable tile's area, within 6 tiles.
    int best = -1, bestD = INT_MAX;
    for (int dy = -6; dy <= 6; ++dy)
      for (int dx = -6; dx <= 6; ++dx) {
        const int x = p.x + dx, y = p.y + dy;
        if (x < 0 || y < 0 || x >= w || y >= h) continue;
        const size_t j = idx(x, y);
        if (label[j] >= 0 && std::max(std::abs(dx), std::abs(dy)) < bestD) {
          bestD = std::max(std::abs(dx), std::abs(dy));
          best = label[j];
        }
      }
    return best;
  };
  std::vector<int> startLand;
  for (const auto& s : g.starts) startLand.push_back(labelNear(s));
  std::vector<int> keep;
  for (size_t id = 0; id < sizes.size(); ++id) {
    const bool hasStart = std::find(startLand.begin(), startLand.end(), static_cast<int>(id)) != startLand.end();
    if (hasStart || sizes[id] * 100 >= walkableTiles) keep.push_back(static_cast<int>(id));
  }
  std::sort(keep.begin(), keep.end(), [&](int a, int b) { return sizes[static_cast<size_t>(a)] > sizes[static_cast<size_t>(b)]; });
  std::vector<int> landOf(sizes.size(), -1);
  for (size_t k = 0; k < keep.size(); ++k) {
    const size_t id = static_cast<size_t>(keep[k]);
    landOf[id] = static_cast<int>(k);
    MapFacts::Land l;
    l.tiles = sizes[id];
    l.middle = {static_cast<int>(sumX[id] / sizes[id]), static_cast<int>(sumY[id] / sizes[id])};
    f.lands.push_back(l);
  }
  for (size_t s = 0; s < g.starts.size(); ++s)
    if (startLand[s] >= 0 && landOf[static_cast<size_t>(startLand[s])] >= 0)
      ++f.lands[static_cast<size_t>(landOf[static_cast<size_t>(startLand[s])])].starts;
  if (g.you >= 0 && static_cast<size_t>(g.you) < g.starts.size() && startLand[static_cast<size_t>(g.you)] >= 0)
    f.yourLand = landOf[static_cast<size_t>(startLand[static_cast<size_t>(g.you)])];

  // Ground levels: your base, the centre, and how many starts sit above it.
  auto levelNear = [&](GridPoint p, bool* walk) {
    for (int r = 0; r <= 8; ++r)
      for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx) {
          if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
          const int x = p.x + dx, y = p.y + dy;
          if (x < 0 || y < 0 || x >= w || y >= h || !g.walkable[idx(x, y)]) continue;
          if (walk) *walk = r == 0;
          return static_cast<int>(std::min<uint8_t>(g.level[idx(x, y)], 2));
        }
    return -1;
  };
  if (g.you >= 0 && static_cast<size_t>(g.you) < g.starts.size())
    f.yourLevel = levelNear({g.starts[static_cast<size_t>(g.you)].x + 2, g.starts[static_cast<size_t>(g.you)].y + 1}, nullptr);
  f.centreLevel = levelNear({w / 2, h / 2}, &f.centreWalkable);
  for (const auto& s : g.starts)
    if (levelNear({s.x + 2, s.y + 1}, nullptr) > f.centreLevel) ++f.startsOnHigherGround;

  // Bases: resources within 8 tiles of each other form one group (single
  // link). Lone mineral fields (path blockers) don't count.
  struct Res {
    GridPoint p;
    bool gas;
  };
  std::vector<Res> res;
  for (const auto& m : g.minerals) res.push_back({m, false});
  for (const auto& q : g.geysers) res.push_back({q, true});
  if (res.size() > 2000) res.resize(2000);  // keeps the grouping cheap on odd maps
  std::vector<int> group(res.size(), -1);
  int groups = 0;
  for (size_t i = 0; i < res.size(); ++i) {
    if (group[i] >= 0) continue;
    group[i] = groups;
    std::vector<size_t> todo{i};
    while (!todo.empty()) {
      const size_t c = todo.back();
      todo.pop_back();
      for (size_t j = 0; j < res.size(); ++j)
        if (group[j] < 0 && dist(res[c].p, res[j].p) <= 8) {
          group[j] = groups;
          todo.push_back(j);
        }
    }
    ++groups;
  }
  for (int gid = 0; gid < groups; ++gid) {
    BaseSite b;
    long sx = 0, sy = 0;
    int count = 0;
    for (size_t i = 0; i < res.size(); ++i) {
      if (group[i] != gid) continue;
      (res[i].gas ? b.geysers : b.minerals)++;
      sx += res[i].p.x;
      sy += res[i].p.y;
      ++count;
    }
    if (b.minerals < 3 && b.geysers == 0) continue;
    b.at = {static_cast<int>(sx / count), static_cast<int>(sy / count)};
    int bestD = 10;  // a start base's resources sit within about 10 tiles of it
    for (size_t s = 0; s < g.starts.size(); ++s) {
      const int d = dist(b.at, g.starts[s]);
      if (d <= bestD) {
        bestD = d;
        b.start = static_cast<int>(s);
      }
    }
    const int l = labelNear(b.at);
    b.land = l >= 0 ? landOf[static_cast<size_t>(l)] : -1;
    f.bases.push_back(b);
  }
  return f;
}

MainFacts analyseMain(const MapGrid& g, const std::vector<uint8_t>& walk, GridPoint start) {
  MainFacts f;
  const int tw = g.width, th = g.height, W = tw * 4, H = th * 4;
  if (tw <= 0 || th <= 0 || walk.size() != static_cast<size_t>(W) * static_cast<size_t>(H) ||
      g.level.size() != static_cast<size_t>(tw) * static_cast<size_t>(th))
    return f;
  auto cell = [W](int x, int y) { return static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x); };
  auto levelAt = [&](int cx, int cy) {
    return static_cast<int>(std::min<uint8_t>(g.level[static_cast<size_t>((cy / 4) * tw + cx / 4)], 2));
  };
  // A walkable cell near the middle of the start location's base.
  int sx = -1, sy = -1;
  const int ox = start.x * 4 + 8, oy = start.y * 4 + 6;
  for (int r = 0; r <= 24 && sx < 0; ++r)
    for (int dy = -r; dy <= r && sx < 0; ++dy)
      for (int dx = -r; dx <= r; ++dx) {
        if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
        const int x = ox + dx, y = oy + dy;
        if (x >= 0 && y >= 0 && x < W && y < H && walk[cell(x, y)]) {
          sx = x;
          sy = y;
          break;
        }
      }
  if (sx < 0) return f;
  f.level = levelAt(sx, sy);
  // The main: ground at the same height, reached without stepping diagonally
  // (diagonal steps would slip between cliff corners).
  std::vector<uint8_t> inMain(walk.size(), 0);
  std::vector<std::pair<int, int>> stack{{sx, sy}};
  inMain[cell(sx, sy)] = 1;
  long cells = 0, walkable = 0;
  for (uint8_t v : walk) walkable += v;
  std::vector<std::pair<int, int>> edge;  // walkable cells of another height touching the main
  std::vector<uint8_t> isEdge(walk.size(), 0);
  static const int dx4[] = {1, -1, 0, 0}, dy4[] = {0, 0, 1, -1};
  while (!stack.empty()) {
    const auto c = stack.back();
    stack.pop_back();
    ++cells;
    for (int k = 0; k < 4; ++k) {
      const int nx = c.first + dx4[k], ny = c.second + dy4[k];
      if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
      const size_t j = cell(nx, ny);
      if (!walk[j] || inMain[j]) continue;
      if (levelAt(nx, ny) == f.level) {
        inMain[j] = 1;
        stack.push_back({nx, ny});
      } else if (!isEdge[j]) {
        isEdge[j] = 1;
        edge.push_back({nx, ny});
      }
    }
  }
  f.valid = true;
  f.tiles = static_cast<int>(cells / 16);
  f.sharePct = walkable ? static_cast<int>(cells * 100 / walkable) : 0;
  if (edge.size() > 20000) {  // ground of many heights everywhere: no clear ways in
    f.open = true;
    return f;
  }
  // Group edge cells that lie within 2 cells of each other into one way in.
  std::vector<int> group(edge.size(), -1);
  std::vector<MainExit> exits;
  for (size_t i = 0; i < edge.size(); ++i) {
    if (group[i] >= 0) continue;
    const int id = static_cast<int>(exits.size());
    group[i] = id;
    std::vector<size_t> todo{i};
    int minX = edge[i].first, maxX = minX, minY = edge[i].second, maxY = minY, n = 0;
    long sumX = 0, sumY = 0;
    std::map<int, int> levels;
    while (!todo.empty()) {
      const size_t c = todo.back();
      todo.pop_back();
      ++n;
      sumX += edge[c].first;
      sumY += edge[c].second;
      ++levels[levelAt(edge[c].first, edge[c].second)];
      minX = std::min(minX, edge[c].first);
      maxX = std::max(maxX, edge[c].first);
      minY = std::min(minY, edge[c].second);
      maxY = std::max(maxY, edge[c].second);
      for (size_t j = 0; j < edge.size(); ++j)
        if (group[j] < 0 && std::abs(edge[j].first - edge[c].first) <= 2 &&
            std::abs(edge[j].second - edge[c].second) <= 2) {
          group[j] = id;
          todo.push_back(j);
        }
    }
    MainExit e;
    e.at = {static_cast<int>(sumX / n / 4), static_cast<int>(sumY / n / 4)};
    e.width = (std::max(maxX - minX, maxY - minY) + 1 + 3) / 4;
    int best = 0;
    for (const auto& l : levels)
      if (l.second > best) {
        best = l.second;
        e.toLevel = l.first;
      }
    // A few stray cells (a doodad's edge) are not a way in.
    if (n >= 3) exits.push_back(e);
  }
  std::sort(exits.begin(), exits.end(), [](const MainExit& a, const MainExit& b) { return a.width > b.width; });
  f.exits = std::move(exits);
  f.open = f.sharePct >= 35 || f.exits.size() > 4;
  return f;
}

} // namespace bc
