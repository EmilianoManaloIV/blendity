// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/inference.h"
#include "../../scene/vg124/portals.h"
#include "../../scene/vg124/profiles.h"

#include <cstddef>
#include <memory>

namespace bl {
class Editor;
class Scene;
struct Recti;
namespace ui { class Context; }

namespace vg124 {
struct GenerateInput;
struct GenerateSession;
struct GenerateState {
  std::shared_ptr<GenerateSession> session;
};

enum class GenerateRowState { Ready, Locked, Failed, Stale, Applied };
struct GenerateRow {
  OwnerId owner = 0;
  Id source = 0, revision = 0;
  std::size_t batch = 0;
  std::size_t group = 0; // Local to this preview.
  std::string label, diagnostic;
  std::vector<Member> members;
  GenerateRowState state = GenerateRowState::Failed;
  bool checked = false, retire_deleted = false;
  bool conservative = false, inferred = false;
};
struct GeneratePreview {
  std::vector<GenerateRow> rows;
  bool cancelled = false;
  std::shared_ptr<const void> capture_token;
};
struct GenerateOptions {
  std::string purpose = "trigger";
  Id profile = 0; // Use the purpose defaults if no existing preset is selected.
};
struct GenerateResult {
  bool changed = false;
  std::size_t before = 0, after = 0, applied = 0;
  std::string diagnostic;
};

// Capture and apply on the scene thread. Planning reads captured data only.
std::shared_ptr<const GenerateInput> capture_generate(const Scene &, const std::vector<Id> &selection);
GeneratePreview plan_generate(const GenerateInput &, PortalMode mode = PortalMode::Room,
                              const std::vector<InferenceRequest> &seeds = {},
                              const std::atomic<bool> *cancel = nullptr,
                              bool combine_checked = false);
// Counts reflect staging with the same rules as Apply. The scene remains untouched.
GenerateResult summarize_generate(const Model &, const ProfileCatalog &, const GeneratePreview &,
                                  const GenerateOptions & = {});
GenerateResult apply_generate(Scene &, const GenerateInput &, GeneratePreview &,
                              const GenerateOptions & = {});
void draw_generate(Editor &, ui::Context &, Recti, GenerateState &);
void cancel_generate(GenerateState &);
} // namespace vg124
} // namespace bl
