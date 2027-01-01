// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../platform/platform.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace bl::platform {
bool hub_maximized(Window *w);
void hub_maximize(Window *w, bool maximize);
}

namespace bl::hub {
struct Appearance {
  int x = 0, y = 0, width = 1024, height = 720, percent = 0;
  bool maximized = false, placed = false;

  std::string encode() const {
    std::ostringstream out;
    out << "hub1 " << x << ' ' << y << ' ' << width << ' ' << height << ' ' << percent << ' ' << maximized;
    return out.str();
  }
  static Appearance decode(const std::string &line) {
    Appearance a;
    std::istringstream in(line);
    std::string version, extra;
    if (!(in >> version >> a.x >> a.y >> a.width >> a.height >> a.percent >> a.maximized) ||
        version != "hub1" || in >> extra || a.width < 240 || a.height < 160 ||
        a.width > 32768 || a.height > 32768 || a.x < -100000 || a.x > 100000 ||
        a.y < -100000 || a.y > 100000 || (a.percent && (a.percent < 75 || a.percent > 400))) return {};
    a.placed = true;
    return a;
  }

  void fit(const std::vector<platform::Monitor> &screens) {
    if (screens.empty()) return;
    auto best = &screens.front();
    int64_t covered = 0;
    if (placed) for (const auto &m : screens) {
      const int w = std::max(0, std::min(x+width, m.x+m.width) - std::max(x,m.x));
      const int h = std::max(0, std::min(y+height, m.y+m.height) - std::max(y,m.y));
      if (int64_t(w)*h > covered) best = &m, covered = int64_t(w)*h;
    }
    const auto &m = *best;
    // Leave space for the window frame, title bar and desktop controls.
    const int edge = std::min(16, m.width/10), top = std::min(64, m.height/8);
    width = std::min(std::max(width, 480), std::max(1,m.width-2*edge));
    height = std::min(std::max(height, 310), std::max(1,m.height-2*top));
    if (!covered) x = m.x + (m.width-width)/2, y = m.y + (m.height-height)/2;
    x = std::clamp(x, m.x+edge, m.x+m.width-width-edge);
    y = std::clamp(y, m.y+top, m.y+m.height-height-top);
    placed = true;
  }

  float scale(float automatic, int w, int h) const {
    // Compact navigation still needs one readable row and room for its popup.
    float preferred = percent ? percent/100.f : automatic;
    float fits = std::min(w/380.f, h/310.f);
    return std::clamp(std::min(preferred, fits), .75f, 4.f);
  }
};
}
