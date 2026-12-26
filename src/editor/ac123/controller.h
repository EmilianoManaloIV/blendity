// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "batch.h"
#include "../artist126/physics/a126_physics_timing.h"
#include "../../scene/ac123/cache.h"
#include "inspector.h"
#include "jobs.h"
#include "overlay.h"
#include "parts.h"
#include "../../scene/ac123/refit.h"
#include "../../scene/ac123/save.h"
#include "../../scene/ac123/walk.h"

namespace bl::ac123 {
// Same eligibility check for the Inspector, batch rows and live Apply.
const char *body_problem(const GameObject &owner, int preset);

class Controller {
 public:
  Controller() { overlay.mode = OverlayMode::XRay; }
  InspectorOptions options;
  OverlayData overlay;
  BatchPreview batch;
  bool auto_refit = false;
  uint64_t scene_limit = UINT64_MAX, simulation_limit = 65536;
  std::string status;

  bool preview(Editor &, uint64_t owner);
  bool preview_batch(Editor &, const std::vector<uint64_t> &owners);
  bool busy() const { return next_ < owners_.size(); }
  int progress() const { return jobs_.progress(); }
  void tick(Editor &);
  bool set_timing(Editor &, uint64_t owner, int timing);
  bool collision_stale(uint64_t owner) const;
  void cancel();
  const Compound *pending(uint64_t owner) const;
  bool edit(const Part &);
  void draw_constraints(Editor &) const;
  bool require_segment(Editor &, Vec3 start, Vec3 end);
  bool toggle_shell(size_t face);
  bool gesture(uint64_t part, const PartEdit &);
  WalkResult route(Editor &, const WalkGraph &, uint32_t start, uint32_t goal);
  bool apply(Editor &);
  bool apply_batch(Editor &);

 private:
  friend class bl::Editor;
  // History restores exact bytes. Only closing the document retires this
  // separate record of IDs already published on any branch.
  std::map<uint64_t, uint64_t> committed_floors_;
  void reset_document();
  void remember_replaced(const GameObject &old_owner, const GameObject *replacement);
  struct BodyState {
    bool present = false, enabled = false, kinematic = false, gravity = false;
    float mass = 0, bounce = 0, drag = 0;
    Vec3 velocity;
    explicit BodyState(const GameObject &);
    BodyState() = default;
    bool matches(const GameObject &) const;
  };
  struct Source {
    BodyState body;
    Mat4 body_frame;
    Snapshot input;
    std::string saved;
    bool had_component = false;
    uint64_t deform = 0;
    int saved_choice = 0, stair_choice = 0, timing = 0;
    Exclusions exclusions;
    std::shared_ptr<PartFaces> faces;
  };
  std::map<uint64_t, Source> sources_;
  std::vector<uint64_t> owners_;
  size_t next_ = 0;
  bool multiple_ = false, redraw_ = false;
  uint64_t generation_ = 0, revision_ = 0, scene_ = 0, watch_ = 0;
  uint64_t watched_uid_ = 0, watched_version_ = 0, watched_deform_ = 0, retained_ = 0;
  std::string project_;
  std::shared_ptr<FitCache> cache_;
  InspectorOptions requested_;
  FitResult result_;
  EditorJobs jobs_;
  std::optional<Source> before_exclusion_;
  struct Edge { Vec3 a, b; ConstraintKind kind; };
  std::vector<Edge> edges_;
  std::vector<Vec3> required_;

  bool begin(Editor &, std::vector<uint64_t>, bool multiple);
  bool snapshot(Editor &, uint64_t);
  struct Tracked {
    artist126::physics::CollisionTimingState schedule;
    uint64_t uid = 0, version = 0, deform = 0, revision = 0;
    const void *component = nullptr;
    int shape = -1, mode = -1;
    bool editing = false;
    Vec3 center, size;
    float radius = 0, height = 0;
    bool fitted = false, queued = false;
  };
  std::map<uint64_t, Tracked> tracked_;
  uint64_t tracked_scene_ = 0, tracked_epoch_ = 0;
  bool was_editing_ = false, watch_saved_ = false;
  uint64_t active_owner_ = 0;
  void observe(Editor &);
  void primitive_fitted(GameObject &owner);
  void submit_next(Editor &);
  void submit(const Source &);
  bool current(Editor &, const Source &, bool deep) const;
  bool install(Editor &, const BatchPreview::Rows &);
  bool replace(FitResult);
  void refresh();
  bool refuse(const std::string &);
};
}  // namespace bl::ac123
