// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"

int ac123_group_count(const char *name);

void run_ac123_build_tests() {
  test("Auto Collider build tests register exactly one selectable group", [] {
    CHECK(ac123_group_count("ac123_build") == 1);
  });
  test("Auto Collider registration preserves existing editor and modeling groups", [] {
    CHECK(ac123_group_count("editor") == 1);
    CHECK(ac123_group_count("modeling") == 1);
  });
  test("Auto Collider registration tracks the optional model test provider", [] {
#if __has_include("test_model.cpp")
    CHECK(ac123_group_count("ac123_model") == 1);
#else
    CHECK(ac123_group_count("ac123_model") == 0);
#endif
  });
}
