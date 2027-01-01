// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ui.h"

namespace bl::reports {
void open();
void close();
bool pending();
bool visible();
void draw(ui::Context &u, Recti area);
}  // namespace bl::reports
