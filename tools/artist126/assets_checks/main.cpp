// SPDX-License-Identifier: GPL-2.0-or-later
#include <cstdio>
int g_checks = 0, g_fail = 0;
void test_a126_assets();
int main() {
  test_a126_assets();
  std::printf("assets: %d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
