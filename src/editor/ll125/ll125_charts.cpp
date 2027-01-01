// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_charts.h"
#include <utility>
#include <map>
#include <string_view>
#include <tuple>

namespace bl::ll125 {
namespace {
using Stream = std::vector<ChartCorner>;
struct Point {
  double x, y;
};
struct Triangle {
  Point p[3];
  double left, right, bottom, top;
};

ChartResult refuse(const char *reason) {
  ChartResult result;
  result.error = reason;
  return result;
}

bool valid(const ChartCorner &c) {
  return !c.owner.empty() && c.owner.size() <= 520 && c.vertex != UINT32_MAX &&
         finite_bits(c.position.x) && finite_bits(c.position.y) &&
         finite_bits(c.position.z) && finite_bits(c.uv0.x) &&
         finite_bits(c.uv0.y);
}

struct Delta {
  double x, y, z;
  Delta(Vec3 a, Vec3 b)
      : x(double(a.x) - b.x), y(double(a.y) - b.y), z(double(a.z) - b.z) {}
  double squared() const { return x * x + y * y + z * z; }
};

// Put the longest edge along the base. The third point then projects inside
// the base interval, so a single uniform scale fits the whole triangle.
struct Projection {
  int start;
  double along, altitude;
};

Projection project(const ChartCorner *c) {
  double longest = 0;
  int start = 0;
  for (int i = 0; i < 3; ++i) {
    double d = Delta(c[(i + 1) % 3].position, c[i].position).squared();
    if (d > longest) {
      longest = d;
      start = i;
    }
  }
  if (!longest)
    return {};
  Delta u(c[(start + 1) % 3].position, c[start].position);
  Delta v(c[(start + 2) % 3].position, c[start].position);
  double x = u.y * v.z - u.z * v.y, y = u.z * v.x - u.x * v.z,
         z = u.x * v.y - u.y * v.x;
  return {start, (u.x * v.x + u.y * v.y + u.z * v.z) / longest,
          std::sqrt(x * x + y * y + z * z) / longest};
}

bool generate(const std::vector<Projection> &shapes, uint32_t w, uint32_t h,
              uint32_t pad, std::vector<Vec2> &uv) {
  uint32_t count = uint32_t(shapes.size()), cols = 0, side = 0;
  for (uint32_t n = 1; n <= std::min(w, count); ++n) {
    uint32_t size = std::min(w / n, h / ((count + n - 1) / n));
    if (size > side) {
      side = size;
      cols = n;
    }
  }
  // Inset a half texel beyond padding so rounding cannot breach the border.
  if (side <= 2 * pad + 1)
    return false;
  double span = side - 2 * pad - 1;
  uv.resize(3 * count);
  for (uint32_t i = 0; i < count; ++i) {
    const auto &s = shapes[i];
    if (span * s.altitude < 1)
      return false;
    double x = (i % cols) * side + pad + 0.5, y = (i / cols) * side + pad + 0.5;
    uv[3 * i + s.start] = {float(x / w), float(y / h)};
    uv[3 * i + (s.start + 1) % 3] = {float((x + span) / w), float(y / h)};
    uv[3 * i + (s.start + 2) % 3] = {float((x + span * s.along) / w),
                                     float((y + span * s.altitude) / h)};
  }
  return true;
}

uint32_t root(std::vector<uint32_t> &parent, uint32_t i) {
  while (parent[i] != i) {
    parent[i] = parent[parent[i]];
    i = parent[i];
  }
  return i;
}

// Join only full evaluated edges with exact UV continuity on both ends.
void islands(ChartResult &result) {
  using End = std::tuple<uint32_t, float, float>;
  using Edge = std::tuple<std::string_view, End, End>;
  std::map<Edge, uint32_t> edges;
  auto &ids = result.charts;
  auto endpoint = [&](uint32_t i) {
    return End{result.corners[i].vertex, result.uv2[i].x, result.uv2[i].y};
  };
  for (uint32_t t = 0; t < ids.size(); ++t) {
    ids[t] = t;
    for (uint32_t j = 0; j < 3; ++j) {
      auto a = endpoint(3 * t + j), b = endpoint(3 * t + (j + 1) % 3);
      if (b < a)
        std::swap(a, b);
      auto entry = edges.emplace(Edge{result.corners[3 * t].owner, a, b}, t);
      if (entry.second)
        continue;
      auto x = root(ids, t), y = root(ids, entry.first->second);
      ids[std::max(x, y)] = std::min(x, y);
    }
  }
  uint32_t next = 0;
  for (uint32_t i = 0; i < ids.size(); ++i)
    ids[i] = ids[i] == i ? next++ : ids[ids[i]];
}

double orient(Point a, Point b, Point c) {
  // Contracted multiply-subtract can round a shared endpoint off its edge.
  if ((c.x == a.x && c.y == a.y) || (c.x == b.x && c.y == b.y))
    return 0;
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

// Separating axes of CCW triangles. Exact edge contact has no interior area.
bool separates(const Triangle &a, const Triangle &b) {
  for (int i = 0; i < 3; ++i) {
    Point p = a.p[i], q = a.p[(i + 1) % 3];
    if (orient(p, q, b.p[0]) <= 0 && orient(p, q, b.p[1]) <= 0 &&
        orient(p, q, b.p[2]) <= 0)
      return true;
  }
  return false;
}

bool close_to_edge(const Triangle &a, const Triangle &b, double gap) {
  for (Point p : a.p) {
    for (int i = 0; i < 3; ++i) {
      Point u = b.p[i], v = b.p[(i + 1) % 3];
      double x = p.x - u.x, y = p.y - u.y, dx = v.x - u.x, dy = v.y - u.y;
      double t = std::clamp((x * dx + y * dy) / (dx * dx + dy * dy), 0., 1.);
      x -= t * dx;
      y -= t * dy;
      if (x * x + y * y < gap * gap)
        return true;
    }
  }
  return false;
}

// Clip two CCW triangles in page pixels. Very thin folds in a generated dome
// can cross a UV edge without competing for a single baked sample.
bool unsampled_fold(const Triangle &a, const Triangle &b, double &remaining, unsigned &budget) {
  std::vector<Point> poly(a.p, a.p + 3), clipped;
  for (int i = 0; i < 3 && !poly.empty(); ++i) {
    const Point p = b.p[i], q = b.p[(i + 1) % 3];
    Point prev = poly.back();
    double d = orient(p, q, prev);
    clipped.clear();
    for (Point curr : poly) {
      const double e = orient(p, q, curr);
      if ((d < 0) != (e < 0)) {
        double t = d / (d - e);
        clipped.push_back({prev.x + t * (curr.x - prev.x), prev.y + t * (curr.y - prev.y)});
      }
      if (e >= 0) clipped.push_back(curr);
      prev = curr;
      d = e;
    }
    poly.swap(clipped);
  }
  if (poly.size() < 3) return false;
  for (size_t i = 2; i < poly.size(); ++i)
    remaining -= std::abs(orient(poly[0], poly[i - 1], poly[i])) * .5;
  if (!(remaining > 0)) return false;
  auto inside = [](const Triangle &t, Point p) {
    // Mirror lightmap_layout's barycentric edge tolerance.
    const double threshold = -1e-4 * orient(t.p[0], t.p[1], t.p[2]);
    for (int i = 0; i < 3; ++i)
      if (orient(t.p[i], t.p[(i + 1) % 3], p) < threshold) return false;
    return true;
  };
  for (double y = std::floor(std::max(a.bottom, b.bottom)) + .5; y <= std::ceil(std::min(a.top, b.top)) + .5; ++y)
    for (double x = std::floor(std::max(a.left, b.left)) + .5; x <= std::ceil(std::min(a.right, b.right)) + .5; ++x)
      if (!budget-- || (inside(a, {x,y}) && inside(b, {x,y}))) return false;
  return true;
}

const char *inspect(const ChartResult &result, uint32_t w, uint32_t h,
                    double pad, bool baked) {
  double remaining = .01;
  std::vector<Triangle> tris(result.charts.size());
  std::vector<uint32_t> order;
  bool short_gap = false;
  for (uint32_t i = 0; i < tris.size(); ++i) {
    Triangle &t = tris[i];
    order.push_back(i);
    t.left = w;
    t.bottom = h;
    for (int j = 0; j < 3; ++j) {
      Vec2 uv = result.uv2[3 * i + j];
      if (!finite_bits(uv.x) || !finite_bits(uv.y) || uv.x < 0 || uv.x > 1 ||
          uv.y < 0 || uv.y > 1)
        return "invalid UV2";
      Point p = {double(uv.x) * w, double(uv.y) * h};
      t.p[j] = p;
      t.left = std::min(t.left, p.x);
      t.right = std::max(t.right, p.x);
      t.bottom = std::min(t.bottom, p.y);
      t.top = std::max(t.top, p.y);
    }
    double area = orient(t.p[0], t.p[1], t.p[2]);
    if (std::abs(area) < 1e-12)
      return "degenerate UV2";
    if (area < 0)
      std::swap(t.p[1], t.p[2]);
    short_gap |=
        t.left < pad || t.bottom < pad || t.right > w - pad || t.top > h - pad;
  }
  // Generated cells are disjoint by construction. Bound the sweep for
  // pathological custom layouts where every box spans the page.
  if (!result.generated) {
    std::sort(order.begin(), order.end(),
              [&](auto a, auto b) { return tris[a].left < tris[b].left; });
    unsigned budget = 16000000;
    for (size_t i = 0; i < order.size(); ++i) {
      const auto &a = tris[order[i]];
      for (size_t j = i + 1; j < order.size(); ++j) {
        const auto &b = tris[order[j]];
        if (b.left > a.right + pad)
          break;
        if (!budget--)
          return "UV2 comparison limit";
        if (b.bottom > a.top + pad || a.bottom > b.top + pad)
          continue;
        const bool same = result.charts[order[i]] == result.charts[order[j]];
        if (!separates(a, b) && !separates(b, a) &&
            !(baked && same && unsampled_fold(a, b, remaining, budget)))
          return "overlap";
        if (pad && result.charts[order[i]] != result.charts[order[j]])
          short_gap |= close_to_edge(a, b, pad) || close_to_edge(b, a, pad);
      }
    }
  }
  return short_gap ? "insufficient padding" : nullptr;
}
} // namespace

static ChartResult validate_charts(const Stream &input, const std::vector<Vec2> &custom,
                                   uint32_t w, uint32_t h, uint32_t pad, bool baked) {
  if (!w || !h || w > 2048 || h > 2048 || pad > std::min(w, h) / 2)
    return refuse("invalid atlas dimensions or padding");
  if (input.empty() || input.size() % 3 || input.size() > 300000)
    return refuse("invalid or oversized triangle stream");
  if (!custom.empty() && custom.size() != input.size())
    return refuse("incomplete UV2");
  ChartResult result;
  result.generated = custom.empty();
  std::vector<Projection> shapes;
  std::map<std::pair<std::string_view, uint32_t>, Vec3> vertices;
  for (size_t i = 0; i < input.size(); ++i) {
    const auto &c = input[i];
    if (!valid(c) || c.owner != input[i - i % 3].owner)
      return refuse("invalid corner or owner");
    auto p = vertices
                 .emplace(std::make_pair(std::string_view(c.owner), c.vertex),
                          c.position)
                 .first->second;
    if (p.x != c.position.x || p.y != c.position.y || p.z != c.position.z)
      return refuse("inconsistent vertex");
    if (i % 3 != 2)
      continue;
    auto shape = project(&input[i - 2]);
    if (shape.altitude <= 1e-12)
      return refuse("degenerate geometry");
    shapes.push_back(shape);
    result.charts.push_back(uint32_t(result.charts.size()));
  }
  if (result.generated && !generate(shapes, w, h, pad, result.uv2))
    return refuse("insufficient chart resolution");
  result.corners = input;
  if (!result.generated) {
    result.uv2 = custom;
    for (auto uv : custom)
      if (!finite_bits(uv.x) || !finite_bits(uv.y))
        return refuse("invalid UV2");
    islands(result);
  }
  if (auto error = inspect(result, w, h, pad, baked))
    return refuse(error);
  return result;
}
ChartResult prepare_charts(const Stream &input, const std::vector<Vec2> &custom,
                           uint32_t w, uint32_t h, uint32_t pad) {
  return validate_charts(input, custom, w, h, pad, false);
}

ChartResult verify_baked_charts(const Stream &input, const std::vector<Vec2> &uv,
                               uint32_t w, uint32_t h, uint32_t pad) {
  if (uv.empty()) return refuse("incomplete UV2");
  return validate_charts(input, uv, w, h, pad, true);
}
} // namespace bl::ll125
