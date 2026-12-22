// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "BlendityLinkProtocol.h"
#include <cmath>
#include <set>

namespace blendity_link::ac2 {

inline bool decimal(const Json &j) {
  const auto &s = j.str;
  return j.type == Json::Str && !s.empty() && s.size() <= 20 &&
         s.front() != '0' &&
         s.find_first_not_of("0123456789") == std::string::npos &&
         (s.size() < 20 || s <= "18446744073709551615");
}

inline bool before(const std::string &a, const std::string &b) {
  return a.size() == b.size() ? a < b : a.size() < b.size();
}

inline bool unique(const Json &j) {
  std::set<std::string> keys;
  for (const auto &field : j.obj)
    if (!keys.insert(field.first).second) return false;
  return true;
}

inline bool integer(const Json &j, double limit) {
  return j.type == Json::Num && j.integer_token && j.num >= 0 && j.num <= limit && std::floor(j.num) == j.num;
}

inline bool scalar(const Json &j) {
  return j.type == Json::Num && std::abs(j.num) <= 1e6;
}

inline bool vector_ok(const Json &j, size_t n) {
  if (j.size() != n) return false;
  for (const auto &x : j.arr)
    if (!scalar(x)) return false;
  return true;
}

// Check winding in wire space. Chaos cooks the transformed point cloud, not the triangle list.
inline bool hull(const Json &points, const Json &faces) {
  const size_t n = points.size();
  if (n < 4 || n > 64 || faces.size() != 2*n - 4) return false;
  std::vector<Vec3> vertices;
  for (const auto &p : points.arr) {
    if (!vector_ok(p, 3)) return false;
    for (auto v : vertices)
      if (v.x == p[0].num && v.y == p[1].num && v.z == p[2].num) return false;
    vertices.push_back({p[0].num, p[1].num, p[2].num});
  }
  auto sub = [](Vec3 a, Vec3 b) { return Vec3{a.x-b.x, a.y-b.y, a.z-b.z}; };
  std::set<std::pair<int,int>> edges;
  std::set<int> used;
  for (const auto &face : faces.arr) {
    if (face.size() != 3) return false;
    for (const auto &index : face.arr)
      if (!integer(index, double(n-1))) return false;
    for (int i = 0; i < 3; ++i) {
      used.insert(int(face[i].num));
      if (!edges.emplace(int(face[i].num), int(face[(i+1)%3].num)).second) return false;
    }
    const auto a = vertices[size_t(face[0].num)];
    const auto b = sub(vertices[size_t(face[1].num)], a);
    const auto c = sub(vertices[size_t(face[2].num)], a);
    const Vec3 normal{b.y*c.z-b.z*c.y, b.z*c.x-b.x*c.z, b.x*c.y-b.y*c.x};
    const double length = std::sqrt(normal.x*normal.x + normal.y*normal.y + normal.z*normal.z);
    if (length <= 1e-12) return false;
    bool depth = false;
    for (auto v : vertices) {
      const auto d = sub(v, a);
      const double distance = (normal.x*d.x + normal.y*d.y + normal.z*d.z) / length;
      if (distance > 1e-6) return false;
      if (distance < -1e-6) depth = true;
    }
    if (!depth) return false;
  }
  for (const auto &edge : edges)
    if (!edges.count({edge.second, edge.first})) return false;
  return used.size() == n;
}

inline bool geometry(const Json &p) {
  if (!vector_ok(p["center"], 3) || !vector_ok(p["rotation"], 4)) return false;
  double norm = 0;
  for (const auto &x : p["rotation"].arr) norm += x.num*x.num;
  if (std::abs(norm-1) > 0.000002) return false;
  const auto &q = p["rotation"];
  for (int axis : {3, 0, 1, 2}) {
    if (q[axis].num < 0) return false;
    if (q[axis].num > 0) break;
  }
  const auto &shape = p["shape"].str;
  if (shape == "box") {
    if (p.obj.size() != 9 || !vector_ok(p["size"], 3)) return false;
    for (const auto &v : p["size"].arr)
      if (v.num < 0.002) return false;
    return true;
  }
  if (shape == "hull") return p.obj.size() == 10 && hull(p["vertices"], p["triangles"]);
  if (!scalar(p["radius"]) || p["radius"].num < 0.001) return false;
  if (shape == "sphere") return p.obj.size() == 9;
  return shape == "capsule" && p.obj.size() == 10 && scalar(p["height"]) &&
         p["height"].num > 2*p["radius"].num;
}

inline bool supported(const Json &j) {
  const auto &parts = j["parts"];
  if (j.obj.size() != 8 || j["op"].str != "set" || j["motion"].str != "static" ||
      !decimal(j["source"]) || !parts.size() || parts.size() > 64) return false;
  std::string last;
  for (const auto &p : parts.arr) {
    if (p.obj.size() > 10 || !unique(p) || !decimal(p["part"]) || !before(last, p["part"].str) ||
        p["material"].type != Json::Str || !p["material"].str.empty() ||
        p["trigger"].type != Json::Bool || !integer(p["layer"], 2) || !integer(p["mask"], 4294967295.) ||
        (p["mask"].num > 7 && p["mask"].num != 4294967295.) ||
        p["trigger"].b != parts[0]["trigger"].b || p["layer"].num != parts[0]["layer"].num ||
        p["mask"].num != parts[0]["mask"].num || !geometry(p)) return false;
    last = p["part"].str;
  }
  return true;
}

inline bool same(const Json &a, const Json &b) {
  if (a.type != b.type || a.integer_token != b.integer_token || a.num != b.num || a.str != b.str || a.b != b.b ||
      a.arr.size() != b.arr.size() || a.obj.size() != b.obj.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (!same(a[i], b[i])) return false;
  for (size_t i = 0; i < a.obj.size(); ++i)
    if (a.obj[i].first != b.obj[i].first || !same(a.obj[i].second, b.obj[i].second)) return false;
  return true;
}
}  // namespace blendity_link::ac2
