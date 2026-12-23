// SPDX-License-Identifier: GPL-2.0-or-later
#include "inference.h"
#include "../mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>

namespace bl::vg124 {
namespace {

constexpr std::size_t kMaxCorners = 250000;
constexpr std::size_t kMaxCuts = 4096;
constexpr std::size_t kMaxCells = 1000000;
constexpr std::size_t kMaxSurfaceCells = 4000000;
constexpr std::size_t kMaxBoxes = 250000;

using Cell = std::array<std::size_t, 3>;
using PointKey = std::array<float, 3>;
using Edge = std::pair<uint32_t, uint32_t>;
using EdgeCounts = std::map<Edge, unsigned>;

struct Patch {
  InferenceBox box;
  int axis = 0;
  int winding = 0;
  bool indexed_closed = false;
};

struct Face {
  Patch patch;
  std::array<uint32_t, 4> indices{};
  unsigned mask = 0;
  unsigned count = 0;
};

bool finite(Vec3 point) {
  return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

int plane_axis(const InferenceBox &box) {
  int axis = -1;
  for (int i = 0; i < 3; ++i) {
    if (box.lo[i] > box.hi[i]) return -1;
    if (box.lo[i] < box.hi[i]) continue;
    if (axis >= 0) return -1;
    axis = i;
  }
  return axis;
}

Edge edge(const Face &face, unsigned i) {
  auto a = face.indices[i], b = face.indices[(i + 1) % face.count];
  return {std::min(a, b), std::max(a, b)};
}

bool read_face(const Mesh &mesh, std::size_t face_index, Face &face) {
  auto start = mesh.face_offsets[face_index], end = mesh.face_offsets[face_index + 1];
  if (end > mesh.corner_verts.size() || end < start || end - start < 3 || end - start > 4) return false;
  face.count = end - start;
  for (unsigned i = 0; i < face.count; ++i) {
    auto vi = mesh.corner_verts[start + i];
    if (vi >= mesh.positions.size() || !finite(mesh.positions[vi])) return false;
    face.indices[i] = vi;
    if (!i) face.patch.box = {mesh.positions[vi], mesh.positions[vi]};
    for (int j = 0; j < 3; ++j) {
      face.patch.box.lo[j] = std::min(face.patch.box.lo[j], mesh.positions[vi][j]);
      face.patch.box.hi[j] = std::max(face.patch.box.hi[j], mesh.positions[vi][j]);
    }
  }
  const auto &box = face.patch.box;
  face.patch.axis = plane_axis(box);
  if (face.patch.axis < 0) return false;
  const int u = (face.patch.axis + 1) % 3, v = (face.patch.axis + 2) % 3;
  std::array<int, 4> corners{};
  for (unsigned i = 0; i < face.count; ++i) {
    Vec3 point = mesh.positions[face.indices[i]];
    if ((point[u] != box.lo[u] && point[u] != box.hi[u]) ||
        (point[v] != box.lo[v] && point[v] != box.hi[v])) return false;
    corners[i] = (point[u] == box.hi[u]) + 2 * (point[v] == box.hi[v]);
    if (face.mask & (1u << corners[i])) return false;
    face.mask |= 1u << corners[i];
  }
  int area = 0;
  for (unsigned i = 0; i < face.count; ++i) {
    int a = corners[i], b = corners[(i + 1) % face.count];
    if (face.count == 4 && (a ^ b) == 3) return false;
    area += (a & 1) * (b >> 1) - (b & 1) * (a >> 1);
  }
  face.patch.winding = area > 0 ? 1 : -1;
  return area != 0;
}

bool contains(const Patch &patch, Vec3 point) {
  for (int i = 0; i < 3; ++i)
    if (point[i] < patch.box.lo[i] || point[i] > patch.box.hi[i]) return false;
  return true;
}

bool contains(const Face &face, Vec3 point) {
  if (!contains(face.patch, point)) return false;
  if (face.count == 4) return true;
  const int u = (face.patch.axis + 1) % 3, v = (face.patch.axis + 2) % 3;
  const auto &box = face.patch.box;
  // Measure from the corner the triangle omits. Its opposite diagonal is at unit sum.
  for (int i = 0; i < 4; ++i) {
    if (face.mask & (1u << i)) continue;
    double du = i & 1 ? double(box.hi[u]) - point[u] : double(point[u]) - box.lo[u];
    double dv = i & 2 ? double(box.hi[v]) - point[v] : double(point[v]) - box.lo[v];
    return du / (double(box.hi[u]) - box.lo[u]) + dv / (double(box.hi[v]) - box.lo[v]) >= 1;
  }
  return false;
}

PointKey key(Vec3 p) { return {p.x, p.y, p.z}; }

struct LineEvent {
  int all = 0;
  int open = 0;
};

// Compare collinear intervals, including a long edge meeting several shorter edges.
using Lines = std::array<std::map<std::pair<float, float>, std::map<float, LineEvent>>, 3>;

void add_edges(Lines &lines, const Patch &patch) {
  for (int i = 1; i <= 2; ++i) {
    int along = (patch.axis + i) % 3, across = (patch.axis + 3 - i) % 3;
    for (float side : {patch.box.lo[across], patch.box.hi[across]}) {
      float first = patch.box.lo[patch.axis], second = side;
      if ((along + 1) % 3 != patch.axis) std::swap(first, second);
      auto &line = lines[along][{first, second}];
      for (auto endpoint : {std::pair<float, int>{patch.box.lo[along], 1}, {patch.box.hi[along], -1}}) {
        auto &event = line[endpoint.first];
        event.all += endpoint.second;
        if (!patch.indexed_closed) event.open += endpoint.second;
      }
    }
  }
}

struct Grid {
  std::array<std::vector<float>, 3> planes;
  Cell size{}, stride{};
  std::vector<unsigned> walls;

  std::size_t index(const Cell &cell) const {
    return cell[0] + cell[1] * stride[1] + cell[2] * stride[2];
  }
};

constexpr unsigned kMeshWallShift = 24;

bool mark_wall(Grid &grid, Cell cell, int axis, const Patch &patch) {
  const auto plane = cell[axis];
  if (plane > 0) --cell[axis];
  const unsigned bit = 1u << (2 * axis + (plane > 0));
  auto &wall = grid.walls[grid.index(cell)];
  if (patch.winding) {
    unsigned same_side = bit << (patch.winding > 0 ? 6 : 12);
    // Opposite faces of separately closed solids may touch without an opening.
    if ((wall & bit) && (!patch.indexed_closed || (wall & (same_side | (bit << 18))))) return false;
    wall |= same_side;
    if (!patch.indexed_closed) wall |= bit << 18;
    wall |= bit << kMeshWallShift;
  }
  wall |= bit;
  if (plane > 0 && plane < grid.size[axis]) {
    auto &opposite = grid.walls[grid.index(cell) + grid.stride[axis]];
    opposite |= bit >> 1;
    if (patch.winding) opposite |= (bit >> 1) << kMeshWallShift;
  }
  return true;
}

struct SurfaceWork {
  const std::function<bool()> &cancelled;
  std::size_t count = 0;
  InferenceState state = InferenceState::Inferred;

  bool advance() {
    if (++count > kMaxSurfaceCells) state = InferenceState::Unresolved;
    else if (count % 256 == 0 && cancelled && cancelled()) state = InferenceState::Cancelled;
    return state == InferenceState::Inferred;
  }
};

bool edge_segment_supported(const Grid &grid, Cell edge, int normal, int across) {
  // Each incident cell can have a real wall reaching the edge in either plane.
  for (unsigned normal_side = 0; normal_side < 2; ++normal_side) {
    for (unsigned across_side = 0; across_side < 2; ++across_side) {
      if (edge[normal] < normal_side || edge[across] < across_side) continue;
      Cell cell = edge;
      cell[normal] -= normal_side;
      cell[across] -= across_side;
      if (cell[normal] >= grid.size[normal] || cell[across] >= grid.size[across]) continue;
      unsigned mask = (1u << (2 * normal + normal_side)) | (1u << (2 * across + across_side));
      if (grid.walls[grid.index(cell)] & (mask << kMeshWallShift)) return true;
    }
  }
  return false;
}

bool cut_edge_supported(const Grid &grid, Cell edge, int normal, int along, std::size_t end, SurfaceWork &work) {
  int across = 3 - normal - along;
  for (; edge[along] < end; ++edge[along]) {
    if (!work.advance() || !edge_segment_supported(grid, edge, normal, across)) return false;
  }
  return true;
}

bool cut_supported(const Grid &grid, const Cell &lo, const Cell &hi, int normal, SurfaceWork &work) {
  for (int across : {(normal + 1) % 3, (normal + 2) % 3}) {
    int along = 3 - normal - across;
    Cell opposite = lo;
    opposite[across] = hi[across];
    if (cut_edge_supported(grid, lo, normal, along, hi[along], work) &&
        cut_edge_supported(grid, opposite, normal, along, hi[along], work)) return true;
    if (work.state != InferenceState::Inferred) return false;
  }
  return false;
}

} // namespace

InferenceResult infer_region(const Mesh &mesh, const InferenceRequest &request) {
  const auto fail = [&](InferenceState state, const char *reason) {
    return InferenceResult{request.owner, request.revision, state, {},
                           std::string(reason) + " Draw or fit a region manually."};
  };
  const auto stopped = [&] { return request.cancelled && request.cancelled(); };
  const auto cancelled = [&] { return fail(InferenceState::Cancelled, "Region inference cancelled."); };
  if (stopped()) return cancelled();
  if (!request.owner || !finite(request.seed) || request.face < -1 ||
      mesh.face_offsets.size() < 2 || mesh.face_offsets.front() ||
      mesh.face_offsets.back() != mesh.corner_verts.size() ||
      (request.face >= 0 && std::size_t(request.face) >= mesh.face_offsets.size() - 1))
    return fail(InferenceState::Unresolved, "Missing or invalid mesh or seed.");
  if (!request.max_cells || mesh.corner_verts.size() > kMaxCorners ||
      mesh.face_offsets.size() > mesh.corner_verts.size() / 3 + 1 || request.cuts.size() > kMaxCuts)
    return fail(InferenceState::Unresolved, "Region input exceeds the search budget.");

  std::vector<Face> faces(mesh.face_offsets.size() - 1);
  EdgeCounts indexed_edges;
  for (std::size_t i = 0; i < faces.size(); ++i) {
    if (stopped()) return cancelled();
    auto &face = faces[i];
    if (!read_face(mesh, i, face))
      return fail(InferenceState::Unresolved, "A face is malformed or is outside the supported rectangular geometry.");
    for (unsigned j = 0; j < face.count; ++j) {
      if (++indexed_edges[edge(face, j)] > 2)
        return fail(InferenceState::Uncertain, "The mesh has a nonmanifold seam.");
    }
  }

  std::vector<Patch> patches;
  std::map<std::tuple<PointKey, PointKey, int>, Face> triangles;
  std::size_t unpaired = 0;
  for (auto &face : faces) {
    if (stopped()) return cancelled();
    auto &patch = face.patch;
    patch.indexed_closed = true;
    for (unsigned j = 0; j < face.count; ++j)
      patch.indexed_closed &= indexed_edges.at(edge(face, j)) == 2;
    if (face.count == 4) {
      patches.push_back(patch);
      continue;
    }
    auto rectangle = std::make_tuple(key(patch.box.lo), key(patch.box.hi), patch.winding);
    auto found = triangles.find(rectangle);
    if (found == triangles.end()) {
      triangles.emplace(rectangle, face);
      ++unpaired;
      continue;
    }
    unsigned omitted = (~(face.mask & found->second.mask)) & 15u;
    if (!found->second.mask || face.mask == found->second.mask)
      return fail(InferenceState::Uncertain, "The mesh has duplicate triangles.");
    if (omitted != 6 && omitted != 9)
      return fail(InferenceState::Unresolved, "Triangles do not cover an axis-aligned rectangle.");
    Patch paired = patch;
    paired.indexed_closed &= found->second.patch.indexed_closed;
    patches.push_back(paired);
    found->second.mask = 0;
    --unpaired;
  }
  if (unpaired)
    return fail(InferenceState::Unresolved, "Triangles do not cover an axis-aligned rectangle.");

  Lines lines;
  for (const auto &patch : patches) {
    if (stopped()) return cancelled();
    add_edges(lines, patch);
  }
  for (const auto &axis : lines) {
    for (const auto &line : axis) {
      int all = 0, open = 0;
      for (const auto &entry : line.second) {
        if (stopped()) return cancelled();
        all += entry.second.all;
        open += entry.second.open;
        if (all > 2 && open > 0) return fail(InferenceState::Uncertain, "The mesh has an ambiguous geometric seam.");
      }
    }
  }

  for (const auto &cut : request.cuts) {
    if (stopped()) return cancelled();
    int axis = plane_axis(cut);
    if (!finite(cut.lo) || !finite(cut.hi) || axis < 0)
      return fail(InferenceState::Unresolved, "A temporary cut is invalid.");
    patches.push_back({cut, axis});
  }
  const Face *seed_face = request.face < 0 ? nullptr : &faces[request.face];
  if (seed_face && !contains(*seed_face, request.seed))
    return fail(InferenceState::Unresolved, "The seed is outside the selected face.");

  Grid grid;
  for (const auto &patch : patches) {
    if (stopped()) return cancelled();
    if (contains(patch, request.seed) && (!seed_face || patch.axis != seed_face->patch.axis))
      return fail(InferenceState::Uncertain, "The seed lies on an ambiguous surface.");
    for (int i = 0; i < 3; ++i) {
      grid.planes[i].push_back(patch.box.lo[i]);
      grid.planes[i].push_back(patch.box.hi[i]);
    }
  }
  Cell seed{};
  std::size_t count = 1;
  const std::size_t limit = std::min(request.max_cells, kMaxCells);
  for (int i = 0; i < 3; ++i) {
    if (stopped()) return cancelled();
    auto &axis = grid.planes[i];
    std::sort(axis.begin(), axis.end());
    axis.erase(std::unique(axis.begin(), axis.end()), axis.end());
    grid.size[i] = axis.size() - 1;
    grid.stride[i] = count;
    if (!grid.size[i] || count > limit / grid.size[i])
      return fail(InferenceState::Unresolved, "The region grid exceeds the cell budget.");
    count *= grid.size[i];
    const bool negative = seed_face && seed_face->patch.axis == i && seed_face->patch.winding < 0;
    auto next = negative ? std::lower_bound(axis.begin(), axis.end(), request.seed[i])
                         : std::upper_bound(axis.begin(), axis.end(), request.seed[i]);
    if (next == axis.begin() || next == axis.end())
      return fail(InferenceState::Uncertain, "The seed or its face normal points outside the enclosure.");
    seed[i] = std::size_t(next - axis.begin() - 1);
  }
  grid.walls.resize(count);

  SurfaceWork surface_work{request.cancelled};
  const auto surface_failure = [&] {
    if (surface_work.state == InferenceState::Cancelled) return cancelled();
    return fail(InferenceState::Unresolved, "The region surfaces exceed the search budget.");
  };
  // Mesh patches precede cuts. Mesh-wall bits exclude every temporary cut.
  for (const auto &patch : patches) {
    if (stopped()) return cancelled();
    Cell lo{}, hi{};
    for (int i = 0; i < 3; ++i) {
      const auto &axis = grid.planes[i];
      lo[i] = std::size_t(std::lower_bound(axis.begin(), axis.end(), patch.box.lo[i]) - axis.begin());
      hi[i] = std::size_t(std::lower_bound(axis.begin(), axis.end(), patch.box.hi[i]) - axis.begin());
    }
    if (!patch.winding && !cut_supported(grid, lo, hi, patch.axis, surface_work)) {
      if (surface_work.state != InferenceState::Inferred) return surface_failure();
      return fail(InferenceState::Uncertain, "A temporary cut has no opposing edges supported by the mesh.");
    }
    const int u = (patch.axis + 1) % 3, v = (patch.axis + 2) % 3;
    Cell cell = lo;
    for (; cell[u] < hi[u]; ++cell[u]) {
      for (cell[v] = lo[v]; cell[v] < hi[v]; ++cell[v]) {
        if (!surface_work.advance()) return surface_failure();
        if (!mark_wall(grid, cell, patch.axis, patch))
          return fail(InferenceState::Uncertain, "The mesh has overlapping wall surfaces.");
      }
    }
  }

  std::vector<uint8_t> visited(count);
  std::vector<Cell> queue{seed};
  visited[grid.index(seed)] = 1;
  for (std::size_t head = 0; head < queue.size(); ++head) {
    if (head % 256 == 0 && stopped()) return cancelled();
    const Cell cell = queue[head];
    auto index = grid.index(cell);
    for (int side = 0; side < 6; ++side) {
      if (grid.walls[index] & (1u << side)) continue;
      int axis = side / 2;
      bool positive = (side & 1) != 0;
      if ((positive && cell[axis] + 1 == grid.size[axis]) || (!positive && !cell[axis]))
        return fail(InferenceState::Uncertain, "The seeded region leaks to the exterior.");
      std::size_t adjacent = positive ? index + grid.stride[axis] : index - grid.stride[axis];
      if (visited[adjacent]) continue;
      Cell next = cell;
      next[axis] = positive ? cell[axis] + 1 : cell[axis] - 1;
      visited[adjacent] = 1;
      queue.push_back(next);
    }
  }

  InferenceResult result{request.owner, request.revision, InferenceState::Inferred, {}, {}};
  for (std::size_t head = 0; head < queue.size(); ++head) {
    if (head % 256 == 0 && stopped()) return cancelled();
    Cell cell = queue[head];
    if (result.boxes.size() == kMaxBoxes)
      return fail(InferenceState::Unresolved, "The inferred region exceeds the box budget.");
    InferenceBox box;
    for (int i = 0; i < 3; ++i) {
      box.lo[i] = grid.planes[i][cell[i]];
      box.hi[i] = grid.planes[i][cell[i] + 1];
    }
    result.boxes.push_back(box);
  }
  if (stopped()) return cancelled();
  return result;
}

} // namespace bl::vg124
