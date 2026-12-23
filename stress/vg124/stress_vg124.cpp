// SPDX-License-Identifier: GPL-2.0-or-later
#include "overlap.h"

int run_vg124_stress() {
  const int problems = bl::vg124::stress::overlap(10000);
  std::printf("VG124 regions=10000 problems=%d\n", problems);
  return problems;
}
