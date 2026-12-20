// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string_view>

namespace bl {

struct Lesson {
  const char *title;
  const char *subtitle;
  const char *body;  // lightweight markup, see lessons.cpp
  const char *id = "";  // stable topic key, independent of title and saved position
};

int lesson_count();
int lesson_index(std::string_view id);  // -1 for an unknown key
const Lesson &lesson(int i);

}  // namespace bl
