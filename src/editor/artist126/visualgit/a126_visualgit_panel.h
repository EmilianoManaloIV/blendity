// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_visualgit_preview.h"

namespace bl::artist126::visualgit {

struct Panel {
  Preview left, right;
  std::string path;
};

}  // namespace bl::artist126::visualgit
