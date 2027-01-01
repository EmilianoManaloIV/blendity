// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_projects.h"
#include "hub_migration.h"
#include "common_controls.h"

#include "../core/hub_projects.h"
#include "artist126/visualgit/a126_visualgit_preview.h"

#include <algorithm>
#include <chrono>
#include <future>
#include <memory>

namespace bl::hub {
namespace {

namespace visual = artist126::visualgit;
using hub_projects::Project;

struct Card {
  Project project;
  std::string search;
  std::vector<uint32_t> pixels;
  bool attempted = false;
};

struct Listing {
  std::vector<Card> cards;
  bool saved = true;
  std::string open_after_save;
};

std::vector<uint32_t> thumbnail(const std::string &root) try {
  const auto dir = fs::join(root, "Assets/Scenes");
  DirEntry latest;
  for (const auto &file : fs::list(dir)) {
    if (file.is_dir || to_lower(fs::extension(file.name)) != ".scene") continue;
    if (latest.name.empty() || file.mtime > latest.mtime ||
        (file.mtime == latest.mtime && file.name < latest.name)) latest = file;
  }
  if (!latest.size || latest.size > visual::preview_max_bytes) return {};
  std::string bytes;
  if (!fs::read_prefix(fs::join(dir, latest.name), size_t(latest.size), bytes) ||
      bytes.size() != latest.size) return {};
  return visual::preview(latest.name, bytes).pixels;
} catch (const std::exception &) {
  // A malformed or disappearing scene must not prevent opening the project.
  return {};
}

void draw_thumbnail(ui::Context &u, Recti box, const Card &card) {
  constexpr int n = visual::preview_edge;
  if (card.pixels.size() != n * n) {
    u.canvas.fill_rect(box, u.theme.strip);
    u.draw_icon(ui::Icon::Folder, box.shrink(box.w / 4), u.theme.text_dim);
    return;
  }
  for (int y = 0; y < n; ++y) {
    for (int x = 0; x < n; ++x) {
      const int dx = x * box.w / n, dy = y * box.h / n;
      u.canvas.fill_rect({box.x + dx, box.y + dy, (x + 1) * box.w / n - dx,
                          (y + 1) * box.h / n - dy}, card.pixels[y * n + x]);
    }
  }
}

template<class T> bool ready(std::future<T> &work) {
  return work.valid() && work.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

struct Projects {
  std::string prefs, query, error;
  ProjectPicker pick;
  std::future<MigrationResult> migration;
  MigrationResult converted;
  bool show_result = false;
  std::vector<Card> cards;
  std::future<Listing> listing;
  std::future<std::vector<uint32_t>> preview;
  std::string preview_path, destination, source;
  bool started = false, favorites = false;

  void refresh(std::function<bool()> change = {}, std::string open = {}) {
    started = true;
    error.clear();
    listing = std::async(std::launch::async, [dir = prefs, change, open] {
      Listing result;
      if (change) result.saved = change();
      if (result.saved) result.open_after_save = open;
      for (const auto &p : hub_projects::list(dir))
        result.cards.push_back({p, to_lower(p.path + "\n" + p.identity), {}, false});
      return result;
    });
  }

  void collect(Page &page) {
    if (ready(listing)) {
      auto result = listing.get();
      if (!result.saved) {
        error = "Bookmark update failed. Check the folder, duplicate identities and preferences permissions.";
        page.shell.reveal_message = true;
      }
      if (!result.open_after_save.empty()) page.open({result.open_after_save, "", page.request.scale});
      cards = std::move(result.cards);
      preview_path.clear();  // Discard a preview from the previous listing.
    }
    if (!ready(preview)) return;
    auto pixels = preview.get();
    for (auto &card : cards)
      if (card.project.path == preview_path) card.pixels = std::move(pixels);
  }

  void browse(Page &page, const std::string &old = {}) {
    std::string path;
    if (!pick(page.window, path) || path.empty()) return;
    const bool missing = std::any_of(cards.begin(), cards.end(), [](const Card &c) { return !c.project.available; });
    const bool known = std::any_of(cards.begin(), cards.end(), [&](const Card &c) { return c.project.path == path; });
    if (old.empty() && (!missing || known)) return page.open({path, "", page.request.scale});
    destination = path;
    source = old;
    page.shell.reveal_message = true;
  }

  void location_label(Page &page, const std::string &path) {
    const auto r = page.layout.row();
    page.ui.label(r, path, page.ui.theme.text);
    page.ui.mark_widget(r);
    page.ui.tooltip(path);
  }

  void confirm_location(Page &page) {
    auto &u = page.ui;
    auto &lay = page.layout;
    u.label(lay.row(), "Selected folder", u.theme.text_bright);
    location_label(page, destination);
    if (u.button(lay.row(), "Cancel")) {
      destination.clear();
      return;
    }
    if (source.empty() && u.button(lay.row(), "Open as Separate Project")) {
      page.open({destination, "", page.request.scale});
      destination.clear();
      return;
    }
    u.label(lay.row(), "Update a missing bookmark and keep its favorite status?", u.theme.text_bright);
    for (const auto &card : cards) {
      const auto &p = card.project;
      if (p.available || (!source.empty() && source != p.path)) continue;
      location_label(page, p.path);
      u.push_id(p.path.c_str());
      const bool confirm = u.button(lay.row(), "Confirm Location");
      u.pop_id();
      if (!confirm) continue;
      refresh([dir = prefs, old = p.path, path = destination] {
        return hub_projects::relocate(dir, old, path);
      }, source.empty() ? destination : std::string{});
      destination.clear();
      return;
    }
  }

  void row(Page &page, Card &card) {
    auto &u = page.ui;
    auto &lay = page.layout;
    const auto &p = card.project;
    const int gap = lay.spacing, h = lay.row_h;
    const bool narrow = lay.area.w < u.px(310);
    Recti r = lay.row(narrow ? 3 * h + 2 * gap : 2 * h + gap);
    const int side = narrow ? 0 : r.h;
    if (side && r.bottom() > u.canvas.clip().y && r.y < u.canvas.clip().bottom()) {
      if (p.available && !card.attempted && !preview.valid() && !listing.valid()) {
        preview_path = p.path;
        preview = std::async(std::launch::async, thumbnail, p.path);
        card.attempted = true;
      }
      draw_thumbnail(u, {r.x, r.y, side, side}, card);
    }
    const int left = r.x + (side ? side + gap : 0);
    const int width = std::max(1, r.right() - left);
    const int fav = narrow ? width : std::min(width / 2, u.font.text_width("Unfavorite") + h);
    const Recti title{left, r.y, narrow ? width : width - fav - gap, h};
    const Recti toggle{r.right() - fav, narrow ? r.bottom() - h : r.y, fav, h};
    const auto name = fs::filename(p.path);
    u.push_id(p.path.c_str());
    if (u.button_enabled(title, name.empty() ? p.path : name, p.available && !listing.valid(),
                         "Wait for refresh or use Locate for a missing folder."))
      page.open({p.path, "", page.request.scale});
    if (u.button_enabled(toggle, p.pinned ? "Unfavorite" : "Favorite", !listing.valid(),
                         "Updating projects", p.pinned))
      refresh([dir = prefs, path = p.path, pin = !p.pinned] { return hub_projects::pin(dir, path, pin); });
    u.label({left, r.y + h + gap, width, h}, p.available ? p.path : "Unavailable - " + p.path,
            p.available ? u.theme.text_dim : u.theme.text_bright);
    const auto actions = u.button_cells(lay, p.available ? std::vector<std::string>{"Forget"}
                                                        : std::vector<std::string>{"Forget", "Locate"});
    if (u.button_enabled(actions[0], "Forget", !listing.valid(), "Updating projects"))
      refresh([dir = prefs, path = p.path] { return hub_projects::forget(dir, path); });
    u.tooltip("Remove only this bookmark. Project files stay in place.");
    if (!p.available && u.button_enabled(actions[1], "Locate", !listing.valid(), "Updating projects"))
      browse(page, p.path);
    u.pop_id();
  }

  void migration_page(Page &page) {
    auto &u = page.ui;
    auto &lay = page.layout;
    if (ready(migration)) {
      converted = migration.get();
      show_result = true;
      page.shell.reveal_message = true;
    }
    if (migration.valid()) {
      ui::common::progress(u, lay, "Backing up, verifying and migrating the project...", -1);
      if (!u.next_wakeup || u.next_wakeup > u.time + 0.1) u.next_wakeup = u.time + 0.1;
      return;
    }
    u.label(lay.row(), converted.error.empty() ? "Your 1.2.7 copy is ready" : "Migration stopped", u.theme.text_bright);
    if (!converted.error.empty()) location_label(page, converted.error);
    u.label(lay.row(), "The original project is unchanged.");
    if (!converted.backup.empty()) {
      u.label(lay.row(), "Verified backup");
      location_label(page, converted.backup);
    }
    if (!converted.project.empty()) {
      location_label(page, converted.project);
      if (u.button(lay.row(), "Open Migrated Project"))
        page.open({converted.project, "", page.request.scale});
    }
    if (u.button(lay.row(), "Back to Projects")) show_result = false;
  }

  void draw(Page &page) {
    auto &u = page.ui;
    auto &lay = page.layout;
    if (!started) refresh();
    collect(page);
    if (migration.valid() || show_result) return migration_page(page);
    if (!destination.empty()) return confirm_location(page);
    const bool enter = u.editing(u.id("Search projects")) && u.in.chord(platform::KEY_ENTER, 0);
    bool committed = false;
    ui::common::search(u, lay, u.id("Search projects"), query, "Search projects by name or path", &committed);
    const auto cells = u.button_cells(lay, {"Open Folder", "Create Project", "Favorites Only", "Refresh"});
    if (u.button_enabled(cells[0], "Open Folder", !listing.valid(), "Updating projects")) browse(page);
    if (u.button(cells[1], "Create Project")) page.navigate(Section::NewProject);
    if (u.button(cells[2], "Favorites Only", favorites)) favorites = !favorites;
    if (u.button_enabled(cells[3], "Refresh", !listing.valid(), "Updating projects")) refresh();
    if (u.button_enabled(lay.row(), "Migrate to 1.2.7", !listing.valid(), "Updating projects")) {
      std::string path;
      if (pick(page.window, path) && !path.empty()) {
        migration = std::async(std::launch::async, migrate_project, path);
        page.shell.reveal_message = true;
        u.redraw = true;
        return;
      }
    }
    u.tooltip("Choose a closed project. Save a verified backup and a converted copy beside the original.");
    if (!error.empty()) u.label(lay.row(), error, u.theme.text_bright);
    if (listing.valid()) ui::common::progress(u, lay, "Updating projects", -1);
    const auto needle = to_lower(query);
    bool any = false, recent = false;
    for (auto &card : cards) {
      if ((favorites && !card.project.pinned) || card.search.find(needle) == std::string::npos) continue;
      if (!any || (!recent && !card.project.pinned)) {
        recent = !card.project.pinned;
        u.label(lay.row(), recent ? "Recent projects" : "Favorites", u.theme.text_bright);
      }
      if (!any && enter && committed && !listing.valid() && card.project.available)
        page.open({card.project.path, "", page.request.scale});
      row(page, card);
      any = true;
    }
    if (!any && !listing.valid()) {
      const char *message = cards.empty() ? "No recent projects. Open a folder or create a project."
                            : favorites && query.empty() ? "No favorites yet. Choose Favorite on a project."
                            : "No matching projects. Try another name or path.";
      u.label(lay.row(), message, u.theme.text_dim);
    }
    if ((listing.valid() || preview.valid()) && (!u.next_wakeup || u.next_wakeup > u.time + 0.05))
      u.next_wakeup = u.time + 0.05;
  }
};

}  // namespace

DrawPage projects_in(std::string preferences, ProjectPicker pick) {
  auto state = std::make_shared<Projects>();
  state->prefs = std::move(preferences);
  state->pick = std::move(pick);
  return [state](Page &page) { state->draw(page); };
}

DrawPage projects_page() {
  return projects_in(hub_projects::preferences(), [](platform::Window *window, std::string &path) {
    return window && platform::folder_dialog(window, "Open project folder", "", path);
  });
}

}  // namespace bl::hub
