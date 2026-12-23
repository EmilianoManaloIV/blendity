// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"

int ac123_group_count(const char *name);

void run_vg124_1013_tests() {
  test("Volume Groups: each numbered test has exactly one selectable group", [] {
#define VG124_TEST(id) CHECK(ac123_group_count("vg124_" #id) == 1);
#include "vg124_groups.inc"
#undef VG124_TEST
    CHECK(ac123_group_count("vg124_1013") == 1);
    CHECK(ac123_group_count("vg124_journeys") == 0);
    CHECK(ac123_group_count("vg124_invalid") == 0);
    CHECK(ac123_group_count("editor") == 1);
  });
}
