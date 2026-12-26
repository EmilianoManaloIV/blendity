// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace bl::artist126::image {

enum class Preset { Original, P256, P512, P1024, P2048, P4096, P8192, Custom, Auto };

struct Size {
  int width = 0;
  int height = 0;
};

/* A preset limits the long edge. An unsupported request returns an empty size. */
Size resolve(int width, int height, Preset preset, int custom_edge = 0, int max_edge = 8192);

}  // namespace bl::artist126::image
