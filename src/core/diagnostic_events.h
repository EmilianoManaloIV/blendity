// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <memory>
#include <string>

namespace bl::diagnostics {

struct Limits {
  int minutes = 30, count = 100, kib = 64, detail = 1;
};

std::string directory();
Limits limits();
void configure(int minutes, int count, int kib, int detail);
// Only fixed operation labels are accepted. Never forward raw log text.
void event(const std::string &safe_operation);
std::string recent();

// The monitor is routed before edition selection. Only a final interactive
// editor starts a session, and its clean exit retires the pending record.
bool monitor(int argc, char **argv, void (*save_probe)());
void before_save_write();
void after_save_write(bool saved);
// The OS releases the claim even on a crash. Keep it through the mutation.
std::shared_ptr<void> claim_history();
void recover();
void begin();
void finish();

}  // namespace bl::diagnostics
