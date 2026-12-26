// SPDX-License-Identifier: GPL-2.0-or-later
#include <cstdio>

int g_checks = 0, g_fail = 0;
void test_a126_accounts();
void run_project_github_tests();

int main() {
  run_project_github_tests();
  test_a126_accounts();
  std::printf("%d checks, %d failures\n", g_checks, g_fail);
  return g_fail != 0;
}
