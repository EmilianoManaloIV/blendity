// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone CPU benchmark. Build with the engine and scene/uv.cpp. See task 0838.
#include "uv.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace bl;

static void run(int count, int corners) {
  Mesh m;
  for (int i = 0; i < count; ++i) {
    for (int j = 0; j < corners; ++j) {
      const float a = (j + 0.5f) * 6.2831853f / corners + i % 11 * 0.13f;
      Vec2 p{std::cos(a) * (1 + i % 7), std::sin(a)};
      m.corner_verts.push_back((uint32_t)m.positions.size());
      m.uvs.push_back(p);
      m.positions.push_back({p.x, p.y, 0});
    }
    m.face_offsets.push_back((uint32_t)m.uvs.size());
  }
  const auto initial = m.uvs;
#ifdef UV_LEGACY
  constexpr int methods = 1;
#else
  constexpr int methods = 3;
#endif
  std::vector<double> times[methods];
  for (int trial = 0; trial < 12; trial++) {
    for (int k = 0; k < methods; ++k) {
      int method = (trial + k) % methods;
      m.uvs = initial;
      auto start = std::chrono::steady_clock::now();
#ifdef UV_LEGACY
      uvops::pack_islands(m, nullptr, 0.001f);
#else
      uvops::pack_islands(m, nullptr, 0.001f, true, static_cast<uvops::PackMethod>(method));
#endif
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
      if (trial) times[method].push_back(ms);
      if (trial != 11) continue;
      double area = 0;
      for (size_t i = 0; i < m.uvs.size(); ++i) {
        Vec2 p = m.uvs[i], q = m.uvs[(i + 1) % corners ? i + 1 : i + 1 - corners];
        if (!(p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1)) std::abort();
        area += double(p.x) * q.y - double(q.x) * p.y;
      }
      auto &t = times[method];
      std::sort(t.begin(), t.end());
      std::printf("%d x %d method %d median %.4f ms area %.6f\n", count, corners, method, t[5], area / 2);
    }
  }
}
int main() {
  run(10000, 4);
  run(8, 1024);
}
