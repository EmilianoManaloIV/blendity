// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ui.h"

namespace bl::ui::common {

// Scope each panel with push_id. F6 enters via Context::focus_first_in.
// Only interactive rows join the toolkit's Tab walk, in drawing order.
enum class Status { Info, Ready, Warning, Error };
void status(Context &u, Layout &lay, Status state, const std::string &message);
// The caller owns the filter. True on edits, including a change reverted by Escape.
bool search(Context &u, Layout &lay, Id field, std::string &query, const char *placeholder = "Search",
            bool *committed = nullptr);
// Negative or nonfinite fractions mean unknown progress.
void progress(Context &u, Layout &lay, const std::string &task, float fraction);
// True requests one undo from the host. No second history is kept here.
bool undo(Context &u, Layout &lay, bool available);
// Declare every frame with a unique ID per preview revision. The popup runs at
// end_frame. Capture durable data and revalidate the target before applying.
void conflict(Context &u, Layout &lay, Id preview, const std::string &details, std::function<void()> apply);

}  // namespace bl::ui::common
