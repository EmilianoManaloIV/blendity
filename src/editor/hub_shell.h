// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../app/startup_route.h"
#include "ui.h"

#include <array>
#include <future>
#include <memory>
#include <optional>
#include <utility>

namespace bl::startup { struct Dispatch; }

namespace bl::hub {

enum class Section { Projects, NewProject, GitHub, LiveLink, Recovery, Installations, Settings, Learn, Reports };

struct Shell;
struct Page {
  ui::Context &ui;
  ui::Layout &layout;
  Section section;
  bool &advanced;
  const startup::Request &request;
  platform::Window *window;
  Shell &shell;

  // Page and layout are valid only during the call to DrawPage.
  void navigate(Section destination);
  void open(const startup::Request &target);
  void finish(const startup::Result &validated);
  bool advanced_toggle();
};

using DrawPage = std::function<void(Page &)>;
DrawPage projects_page();
DrawPage creation_page();
DrawPage github_page();
DrawPage live_link_page();
DrawPage recovery_page();
DrawPage preferences_page();

struct Shell {
  startup::Request request;
  Section section = Section::Projects;
  std::array<bool, 9> expanded{};
  std::array<int, 9> heights{};
  std::optional<startup::Request> target;
  std::optional<startup::Result> result;
  std::string error;
  bool reveal_message = false;

  // A worker may finish while its page is hidden. Its future can outlive the write.
  std::weak_ptr<const std::string> writing;
  template<class Work> auto write_project(const std::string &root, Work work) {
    auto lease = std::make_shared<const std::string>(root);
    writing = lease;
    return std::async(std::launch::async, [lease, work = std::move(work)]() mutable {
      auto active = std::move(lease);
      return work();
    });
  }
  bool can_open(const std::string &project, const std::string &scene);
  void navigate(Section destination);
  void resolve(const startup::Dispatch &dispatch);
  bool frame(ui::Context &ui, Image &image, const std::vector<platform::Event> &events,
             const DrawPage &draw, platform::Window *window = nullptr);
};

}  // namespace bl::hub
