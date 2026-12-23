// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ll125_compare.h"
#include "ll125_diagnostics.h"

namespace bl::ui {
class Context;
struct Layout;
} // namespace bl::ui
namespace bl::ll125 {

struct ObjectDifference {
  DiagnosticRow source;
  std::string receiver;
};

struct CompareInput {
  CameraFrame frame;
  bool stale = false;
  std::vector<ObjectDifference> objects;
  std::vector<unsigned char> mask;
};

// Import one locked 1132 display pair. Verify both digests and a common
// reference before modifying inputs. No depth or live-scene claims.
bool load_capture_pair(const std::string &dir, std::array<CompareInput, 5> &inputs);

class CompareWorkspace {
public:
  // Build a replacement off the UI thread from one current capture generation.
  // Order: Blendity, Unity, Unreal, Godot, Blender. Discard on scene change.
  void prepare(std::array<CompareInput, 5> inputs, const std::atomic_bool *cancel = nullptr);
  bool command(const std::string &action);
  std::string report() const;
  std::string status(size_t slot) const;
  uint32_t pixel(size_t slot, double x, double y) const; // Unit viewport, top left.
  const ObjectDifference *selected() const;

private:
  friend void draw_compare_ui(ui::Context &, ui::Layout &, CompareWorkspace &);
  struct View {
    CameraFrame frame;
    CameraDifference difference;
    std::string label = "Missing";
    std::vector<ObjectDifference> objects;
    bool visible = false;
  };
  std::array<View, 5> views_;
  enum class Mode { Normal, Wipe, Heat } mode_ = Mode::Normal;
  bool open_ = false, copy_ = false;
  int zoom_ = 1, wipe_ = 5;
  double x_ = .5, y_ = .5;
  size_t peer_ = 1, object_ = 0;
};

void draw_compare_ui(ui::Context &, ui::Layout &, CompareWorkspace &);
struct CaptureLoad {
  std::atomic_bool done{false}, cancel{false};
  CompareWorkspace prepared;
  bool valid = false;
};
} // namespace bl::ll125
