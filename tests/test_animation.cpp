// SPDX-License-Identifier: GPL-2.0-or-later
// blendity_tests: the animation tests (task 0177: one file a subsystem; the groups keep their rounds' order).
#include "test_common.h"
#include "../src/scene/puppet.h"
#include "../src/scene/humanoid.h"
#include "../src/scene/motion_check.h"
#include "../src/scene/motion_library.h"
#include "../src/scene/ragdoll.h"
#include "../src/scene/skin_render.h"  // (round 518: Mesh::skin_pose)
#include "../src/scene/unity_anim.h"


/* ===================================================================== */
/* Round 64 (task 0042): curve objects, the Curve modifier, Array along a curve */
/* ===================================================================== */

/* A beam along +X from 0 to `len`, `w` thick, cut into `segs` along its length. */
static MeshPtr r64_beam(float len, float w, int segs) {
  MeshPtr m = std::make_shared<Mesh>();
  for (int i = 0; i <= segs; i++)
    for (int k = 0; k < 4; k++) {
      const float y = (k == 1 || k == 2) ? w : -w, z = (k >= 2) ? w : -w;
      m->add_vert({len * i / segs, y, z});
    }
  for (int i = 0; i < segs; i++)
    for (int k = 0; k < 4; k++) {
      const uint32_t a = (uint32_t)(i * 4 + k), b = (uint32_t)(i * 4 + (k + 1) % 4);
      m->add_face({a, b, b + 4, a + 4});
    }
  m->touch();
  return m;
}

/* An object with the beam and a Curve modifier, and a Curve object at the origin. */
struct R64Scene {
  Scene s;
  GameObject *beam = nullptr, *curve_obj = nullptr;
  Curve *curve = nullptr;
  CurveModifier *mod = nullptr;
  MeshPtr base;
  R64Scene(MeshPtr m) {
    base = m;
    beam = s.create("Beam");
    beam->add<MeshFilter>()->mesh = m;
    mod = beam->add<CurveModifier>();
    mod->object = "Path";
    curve_obj = s.create("Path");
    curve = curve_obj->add<Curve>();
  }
};

static void round64_tests() {
  test("curves: a straight curve along X leaves the mesh as it is (Bezier, Catmull-Rom and Poly)", [] {
    for (int type = 0; type < 3; type++) {
      R64Scene t(r64_beam(3.0f, 0.2f, 12));
      t.curve->type = type;
      for (int i = 0; i < 4; i++) t.curve->points.push_back({Vec3(i * 2.0f, 0, 0), 0.0f, 1.0f});
      const Mesh *m = t.beam->evaluated_mesh();
      float worst = 0.0f;
      for (size_t i = 0; i < m->positions.size(); i++) worst = std::max(worst, length(m->positions[i] - t.base->positions[i]));
      std::printf("    type %d: largest move %g\n", type, worst);
      CHECK(worst < 1e-4f);
    }
  });

  test("curves: a straight curve along each of the six deform axes leaves a mesh as it is; Tilt turns it, Radius scales it", [] {
    const Vec3 dirs[6] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {-1, 0, 0}, {0, -1, 0}, {0, 0, -1}};
    for (int axis = 0; axis < 6; axis++) {
      R64Scene t(primitives::uv_sphere(0.5f, 12, 8));
      t.mod->deform_axis = axis;
      t.curve->type = 2;
      t.curve->points = {{Vec3(0.0f), 0, 1}, {dirs[axis] * 4.0f, 0, 1}};
      const Mesh *m = t.beam->evaluated_mesh();
      float worst = 0.0f;
      for (size_t i = 0; i < m->positions.size(); i++) worst = std::max(worst, length(m->positions[i] - t.base->positions[i]));
      if (worst >= 1e-4f) std::printf("    axis %d: largest move %g\n", axis, worst);
      CHECK(worst < 1e-4f);
    }
    /* Tilt 90 degrees all along X turns the cross-section a quarter turn round X; Radius 2 doubles it. */
    R64Scene t(r64_beam(2.0f, 0.1f, 4));
    t.curve->type = 2;
    t.curve->points = {{Vec3(0, 0, 0), 90.0f, 2.0f}, {Vec3(5, 0, 0), 90.0f, 2.0f}};
    const Mesh *m = t.beam->evaluated_mesh();
    float worst = 0.0f;
    for (size_t i = 0; i < m->positions.size(); i++) {
      const Vec3 v = t.base->positions[i];
      const Vec3 turned = Quat::axis_angle({1, 0, 0}, kPi * 0.5f).rotate(Vec3(0, v.y, v.z)) * 2.0f + Vec3(v.x, 0, 0);
      worst = std::max(worst, length(m->positions[i] - turned));
    }
    std::printf("    tilt 90 and radius 2: off by %g\n", worst);
    CHECK(worst < 1e-4f);
  });

  test("curves: the Circle preset is round, and a closed curve that isn't flat meets itself without a twist", [] {
    Editor ed;
    ed.init_headless(400, 300);
    ed.command("create Curve: Circle");
    GameObject *g = ed.scene().find_by_name("BezierCircle");
    CHECK(g && g->curve());
    if (!g || !g->curve()) return;
    const CurvePath &path = g->curve()->local_path();
    float lo = 1e9f, hi = 0.0f;
    for (const Vec3 &p : path.pos) lo = std::min(lo, length(p)), hi = std::max(hi, length(p));
    std::printf("    circle radius from %.4f to %.4f\n", lo, hi);
    CHECK(lo > 0.99f && hi < 1.01f);
    /* A trefoil knot: the frame carried round comes back turned; the correction spreads that turn so the normal
     * at the end (just before the start) is the start's, turned only by the last short step. */
    Curve knot;
    knot.type = 2;
    knot.closed = true;
    for (int i = 0; i < 300; i++) {
      const float a = i / 300.0f * 2.0f * kPi;
      knot.points.push_back({Vec3(std::sin(a) + 2 * std::sin(2 * a), std::cos(a) - 2 * std::cos(2 * a), -std::sin(3 * a)), 0, 1});
    }
    const CurvePath kp = sample_curve(knot, Mat4::identity());
    Vec3 p0, t0, n0, pe, te, ne;
    float r;
    kp.at(0.0f, p0, t0, n0, r);
    kp.at(kp.total() - 1e-3f, pe, te, ne, r);
    std::printf("    trefoil: the normal meets itself within %.2f degrees\n", std::acos(std::min(1.0f, dot(n0, ne))) * kRad2Deg);
    CHECK(dot(n0, ne) > std::cos(3.0f * kDeg2Rad));
  });

  test("curves: with a curve's points selected, Delete removes the points, not the curve; selecting another object lets go of them", [] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("create Curve: Path");
    ed.command("curve select Path 1 3");
    ed.command("delete");
    GameObject *g = ed.scene().find_by_name("Path");
    CHECK(g && g->curve() && g->curve()->points.size() == 3);
    if (g && g->curve() && g->curve()->points.size() == 3) CHECK(g->curve()->points[1].position.x == 0.0f);  // -2, 0, 2 left
    CHECK(ed.points_selected_for_test().empty());
    ed.command("curve select Path 0");
    ed.command("select Cube");
    CHECK(ed.points_selected_for_test().empty());
    ed.command("delete");
    CHECK(ed.scene().find_by_name("Path") != nullptr);  // the Cube went, the curve stayed
  });

  test("curves: a quarter circle bends a beam onto the arc, keeping each offset and the length along it", [] {
    const float R = 2.0f;
    R64Scene t(r64_beam(R * kPi * 0.5f * 0.9f, 0.1f, 40));
    t.curve->type = 2;
    for (int i = 0; i <= 512; i++) {
      const float a = i / 512.0f * kPi * 0.5f;
      t.curve->points.push_back({Vec3(R * std::sin(a), 0.0f, R * (1.0f - std::cos(a))), 0.0f, 1.0f});
    }
    const Mesh *m = t.beam->evaluated_mesh();
    const Vec3 c(0, 0, R);  // the arc's centre: the beam's +Z side faces it
    float worst_r = 0.0f, worst_a = 0.0f, worst_y = 0.0f;
    for (size_t i = 0; i < m->positions.size(); i++) {
      const Vec3 v = t.base->positions[i], p = m->positions[i];
      const Vec3 d = Vec3(p.x - c.x, 0.0f, p.z - c.z);
      worst_r = std::max(worst_r, std::fabs(length(d) - (R - v.z)));
      const float ang = std::atan2(p.x, c.z - p.z);  // turned from the start, round the centre
      if (v.x > 0.05f) worst_a = std::max(worst_a, std::fabs(ang * R - v.x) / v.x);
      worst_y = std::max(worst_y, std::fabs(p.y - v.y));
    }
    std::printf("    radius off by %g, length along the arc off by %.3f %%, height off by %g\n", worst_r, worst_a * 100.0f, worst_y);
    CHECK(worst_r < 1e-3f);
    CHECK(worst_a < 0.01f);
    CHECK(worst_y < 1e-4f);
  });

  test("curves: a closed curve wraps a long beam round; an open one goes on straight past its end", [] {
    const float r = 1.0f, L = 2.0f * kPi * r;
    R64Scene t(r64_beam(L * 1.5f, 0.05f, 60));
    t.curve->type = 2;
    t.curve->closed = true;
    for (int i = 0; i < 360; i++) {
      const float a = i / 360.0f * 2.0f * kPi;
      t.curve->points.push_back({Vec3(r * std::sin(a), 0.0f, r * (1.0f - std::cos(a))), 0.0f, 1.0f});
    }
    const CurvePath path = sample_curve(*t.curve, Mat4::identity());
    CHECK(path.closed && std::fabs(path.total() - L) < 1e-3f);
    Vec3 p0, p1, tg, n;
    float rad;
    path.at(0.3f, p0, tg, n, rad);
    path.at(0.3f + path.total(), p1, tg, n, rad);
    CHECK(length(p0 - p1) < 1e-4f);  // once round, the same place
    const Mesh *m = t.beam->evaluated_mesh();
    float off = 0.0f;
    for (const Vec3 &p : m->positions) off = std::max(off, std::fabs(length(Vec3(p.x, 0, p.z - r)) - r));
    CHECK(off < 0.06f);  // every vertex stays on the ring (within the beam's half width)
    /* Open, straight: a beam three times longer than the curve continues along its end's direction. */
    R64Scene o(r64_beam(9.0f, 0.1f, 9));
    o.curve->type = 2;
    o.curve->points = {{Vec3(0, 0, 0), 0, 1}, {Vec3(0, 0, -3), 0, 1}};  // along -Z
    const Mesh *om = o.beam->evaluated_mesh();
    const Vec3 end = om->positions[9 * 4];  // the far end's first corner, 6 past the curve's end
    CHECK(std::fabs(end.z - (-9.0f)) < 1e-3f && std::fabs(end.x - (-0.1f)) < 1e-3f);
  });

  test("curves: Array's Fit Curve fills the curve's length, Fit Length a length; changing the curve changes the count", [] {
    Scene s;
    GameObject *g = s.create("Posts");
    g->add<MeshFilter>()->mesh = primitives::cube(1.0f);
    auto *arr = g->add<ArrayModifier>();
    arr->fit_type = 2;
    arr->curve = "Fence";
    GameObject *fence = s.create("Fence");
    Curve *cv = fence->add<Curve>();
    cv->type = 2;
    cv->points = {{Vec3(0, 0, 0), 0, 1}, {Vec3(5.5f, 0, 0), 0, 1}};
    CHECK(g->evaluated_mesh()->vert_count() == 8 * 5);
    cv->points[1].position = Vec3(7.2f, 0, 0);
    CHECK(g->evaluated_mesh()->vert_count() == 8 * 7);
    fence->set_local_scale({2, 2, 2});  // the curve is measured in the array's space
    CHECK(g->evaluated_mesh()->vert_count() == 8 * 14);
    arr->fit_type = 1;
    arr->fit_length = 3.4f;
    CHECK(g->evaluated_mesh()->vert_count() == 8 * 3);
    arr->fit_length = std::numeric_limits<float>::quiet_NaN();
    CHECK(g->evaluated_mesh()->vert_count() == 8);
    arr->fit_type = 2;
    arr->curve = "Nothing";
    CHECK(g->evaluated_mesh()->vert_count() == 8);  // no curve: one copy
  });

  test("curves: moving the curve object or a point re-bends the mesh; a curve can't bend itself", [] {
    R64Scene t(r64_beam(2.0f, 0.1f, 8));
    t.curve->type = 1;
    t.curve->points = {{Vec3(0, 0, 0), 0, 1}, {Vec3(1, 0, 0.5f), 0, 1}, {Vec3(2, 0, 0), 0, 1}};
    const std::vector<Vec3> a = t.beam->evaluated_mesh()->positions;
    t.curve->points[1].position = Vec3(1, 0, -0.5f);
    const std::vector<Vec3> b = t.beam->evaluated_mesh()->positions;
    CHECK(a != b);
    t.curve_obj->set_world_position({0, 3, 0});
    const std::vector<Vec3> c = t.beam->evaluated_mesh()->positions;
    CHECK(b != c && std::fabs(c[0].y - (b[0].y + 3.0f)) < 1e-4f);
    /* A modifier naming its own object, a missing one, or a curve with one point: the mesh as it is. */
    for (const char *name : {"Beam", "Missing"}) {
      t.mod->object = name;
      CHECK(t.beam->evaluated_mesh()->positions == t.base->positions);
    }
    t.mod->object = "Path";
    t.curve->points.resize(1);
    CHECK(t.beam->evaluated_mesh()->positions == t.base->positions);
  });

  test("curves: odd points (NaN, huge, all in one place) and odd settings give a valid mesh", [] {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    R64Scene t(r64_beam(2.0f, 0.1f, 6));
    std::vector<std::vector<CurvePoint>> sets = {
        {{Vec3(0, 0, 0), 0, 1}, {Vec3(nan, 0, 0), 0, 1}, {Vec3(2, 0, 0), nan, nan}},
        {{Vec3(1, 1, 1), 0, 1}, {Vec3(1, 1, 1), 0, 1}, {Vec3(1, 1, 1), 0, 1}},
        {{Vec3(0, 0, 0), 1e9f, 1e9f}, {Vec3(1e30f, 0, 0), 0, 1}, {Vec3(inf, 0, 0), 0, 1}},
        {{Vec3(0, 0, 0), 0, 0}, {Vec3(0, 1, 0), 0, 0}, {Vec3(0, 2, 0), 0, -5}}};
    int bad = 0;
    for (int type = 0; type < 3; type++)
      for (int closed = 0; closed < 2; closed++)
        for (int axis = 0; axis < 6; axis++)
          for (auto &pts : sets) {
            t.curve->type = type;
            t.curve->closed = closed != 0;
            t.curve->resolution = type == 0 ? 0 : 100000;
            t.curve->points = pts;
            t.mod->deform_axis = axis;
            const Mesh *m = t.beam->evaluated_mesh();
            for (const Vec3 &p : m->positions) bad += !(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
            bad += m->positions.size() != t.base->positions.size();
          }
    CHECK(bad == 0);
  });

  test("curves: points, type, closed, resolution and the modifiers round-trip through a scene file", [] {
    Scene s;
    GameObject *c = s.create("Rail");
    Curve *cv = c->add<Curve>();
    cv->type = 1;
    cv->closed = true;
    cv->resolution = 20;
    cv->points = {{Vec3(1, 2, 3), 15.0f, 0.5f}, {Vec3(-1, 0, 4), 0.0f, 2.0f}, {Vec3(0, 5, -2), -30.0f, 1.0f}};
    GameObject *g = s.create("Train");
    g->add<MeshFilter>()->mesh = primitives::cube(1.0f);
    auto *a = g->add<ArrayModifier>();
    a->fit_type = 2;
    a->curve = "Rail";
    auto *m = g->add<CurveModifier>();
    m->object = "Rail";
    m->deform_axis = 4;
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(s), back, err));
    const Curve *bc = back.find_by_name("Rail") ? back.find_by_name("Rail")->curve() : nullptr;
    CHECK(bc && bc->type == 1 && bc->closed && bc->resolution == 20 && bc->points.size() == 3);
    if (bc && bc->points.size() == 3)
      CHECK(bc->points[2].position.y == 5.0f && bc->points[2].tilt == -30.0f && bc->points[0].radius == 0.5f);
    GameObject *bg = back.find_by_name("Train");
    CHECK(bg && bg->get<ArrayModifier>() && bg->get<ArrayModifier>()->fit_type == 2 && bg->get<ArrayModifier>()->curve == "Rail");
    CHECK(bg && bg->get<CurveModifier>() && bg->get<CurveModifier>()->deform_axis == 4 && bg->get<CurveModifier>()->object == "Rail");
    if (bg) CHECK(bg->evaluated_mesh()->positions == g->evaluated_mesh()->positions);
    /* `set` reaches a point by its prefix, as filters' fields do. */
    Editor ed;
    ed.init_headless(400, 300);
    ed.command("create Curve: Path");
    ed.command("set Curve.P2Position 0 3 0");
    GameObject *p = ed.scene().find_by_name("Path");
    CHECK(p && p->curve() && p->curve()->points.size() == 5 && p->curve()->points[2].position.y == 3.0f);
  });

  test("curves: in the editor, moving a point or the curve re-bends the mesh with no stale picture", [] {
    Editor ed;
    r34_open(ed);
    ed.command("create Curve: Bezier");
    GameObject *beam = ed.scene().create("Beam");
    beam->add<MeshFilter>()->mesh = r64_beam(3.0f, 0.1f, 30);
    beam->add<MeshRenderer>();
    beam->add<CurveModifier>()->object = "BezierCurve";
    beam->set_world_position({-1.5f, 0.3f, 0});
    ed.mark_changed_for_test("R64 beam");
    r34_steps(ed, 3);
    ed.set_render_cache_verify(true);
    const uint64_t bad0 = Editor::render_cache_mismatches_all();
    const std::vector<Vec3> a = beam->evaluated_mesh()->positions;
    const R34Change c = r34_change(ed, [&] { ed.command("curve move BezierCurve 1 -0.5 0.8 -0.6"); }, 2);
    CHECK(c.d.renders > 0 && c.before != c.after);
    const std::vector<Vec3> b = beam->evaluated_mesh()->positions;
    CHECK(a != b);
    GameObject *cv = ed.scene().find_by_name("BezierCurve");
    for (float z : {0.2f, 0.4f, 0.6f}) {
      cv->set_world_position({0, 0, z});
      ed.mark_changed_for_test("R64 move curve");
      r34_steps(ed, 1);
    }
    r34_steps(ed, 2);
    CHECK(beam->evaluated_mesh()->positions != b);
    CHECK(Editor::render_cache_mismatches_all() == bad0);
    ed.set_render_cache_verify(false);
  });

  test("curves: clicking a curve selects it, clicking its point selects the point, the Move gizmo moves only that point, undo puts it back", [] {
    Editor ed;
    r34_open(ed);
    ed.command("create Curve: Path");
    GameObject *g = ed.scene().find_by_name("Path");
    CHECK(g && g->curve());
    if (!g || !g->curve()) return;
    g->set_world_position({0, 0.5f, 3.0f});
    ed.command("select Main Camera");  // something else selected, its gizmo far from the curve
    ed.mark_changed_for_test("R64 setup");
    r34_steps(ed, 3);
    /* The line between two points: the object is selected. */
    int x = 0, y = 0;
    CHECK(ed.project_to_window(g->world_matrix().point({0.5f, 0, 0}), x, y));
    r34_click(ed, x, y);
    r34_steps(ed, 1);
    CHECK(ed.active_object_for_test() == g);
    /* Its second point (the third sits on the origin, under the gizmo). */
    const Vec3 before[2] = {g->curve()->points[1].position, g->curve()->points[0].position};
    const Vec3 w = g->world_matrix().point(before[0]);
    CHECK(ed.project_to_window(w, x, y));
    r34_click(ed, x, y);
    r34_steps(ed, 1);
    CHECK(ed.points_selected_for_test() == std::vector<int>{1});
    CHECK(ed.active_object_for_test() == g);
    ed.command("tool move");
    r34_steps(ed, 2);
    r34_gizmo_drag_x(ed, w, 60);
    r34_steps(ed, 2);
    const Vec3 after[2] = {g->curve()->points[1].position, g->curve()->points[0].position};
    std::printf("    point 1 moved by %.3f along X\n", after[0].x - before[0].x);
    CHECK(after[0].x > before[0].x + 0.05f && std::fabs(after[0].y - before[0].y) < 1e-4f && std::fabs(after[0].z - before[0].z) < 1e-4f);
    CHECK(after[1].x == before[1].x && after[1].y == before[1].y && after[1].z == before[1].z);
    ed.command("undo");
    r34_steps(ed, 2);
    GameObject *u = ed.scene().find_by_name("Path");
    CHECK(u && u->curve() && u->curve()->points[1].position.x == before[0].x);
    /* The console selects points too. */
    ed.command("curve select Path 3 0");
    CHECK(ed.points_selected_for_test() == (std::vector<int>{3, 0}));
  });
}

static void round69_tests() {
  test("skins: at rest the mesh is unchanged; turning a bone 90 degrees turns the vertices it owns about its joint exactly", [] {
    R69Rig t;
    float rest = 0.0f;
    const Mesh *m = t.tube->evaluated_mesh();
    for (size_t i = 0; i < m->vert_count(); i++) rest = std::max(rest, length(m->positions[i] - t.base->positions[i]));
    CHECK(rest < 1e-5f);
    const Quat q = Quat::axis_angle({0, 0, 1}, kPi * 0.5f);
    t.upper->set_local_rotation(q);
    m = t.tube->evaluated_mesh();
    float off = 0.0f, still = 0.0f;
    for (size_t i = 0; i < m->vert_count(); i++) {
      const Vec3 p = t.base->positions[i];
      if (p.y >= 1.1f - 1e-4f) off = std::max(off, length(m->positions[i] - (q.rotate(p - Vec3(0, 1, 0)) + Vec3(0, 1, 0))));
      if (p.y <= 0.9f + 1e-4f) still = std::max(still, length(m->positions[i] - p));
    }
    std::printf("    upper part off by %g, lower part moved by %g\n", off, still);
    CHECK(off < 1e-4f && still < 1e-5f);
    /* Rest Position shows it unposed; moving the whole rig moves nothing relative to it (the tube isn't its child). */
    t.rig->get<Armature>()->rest_position = true;
    CHECK(t.tube->evaluated_mesh()->positions == t.base->positions);
  });

  test("skins: Dual Quaternion keeps a twisted joint's girth where Linear collapses it; both agree at rest", [] {
    R69Rig t;
    t.upper->set_local_rotation(Quat::axis_angle({0, 1, 0}, kPi * 150.0f / 180.0f));  // a twist along the bone
    const float linear = t.ring_radius(1.0f);
    t.rig->get<Armature>()->deform = 1;
    const float dq = t.ring_radius(1.0f);
    std::printf("    the joint's radius after a 150 degree twist: linear %.3f, dual quaternion %.3f (rest 0.2)\n", linear, dq);
    CHECK(linear < 0.1f && dq > 0.18f);
    t.upper->set_local_rotation(Quat());
    CHECK(std::fabs(t.ring_radius(1.0f) - 0.2f) < 1e-4f);
    /* A single bone's vertices: both methods the same. */
    t.upper->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.7f));
    const std::vector<Vec3> d = t.tube->evaluated_mesh()->positions;
    t.rig->get<Armature>()->deform = 0;
    const std::vector<Vec3> l = t.tube->evaluated_mesh()->positions;
    float off = 0.0f;
    for (size_t i = 0; i < d.size(); i++)
      if (t.base->positions[i].y > 1.15f) off = std::max(off, length(d[i] - l[i]));
    CHECK(off < 1e-4f);
  });

  test("skins: the glTF and FBX two-bone tubes import with bones, an armature, weights summing to 1, and pose like the original", [] {
    for (const char *file : {"tests/fixtures/rig_tube.glb", "tests/fixtures/rig_tube.fbx"}) {
      ImportResult r;
      CHECK(import_model(file, r));
      Scene s;
      instantiate_import(s, r, "Rig Import", nullptr);
      GameObject *lower = s.find_by_name("Lower"), *upper = s.find_by_name("Upper"), *tube = s.find_by_name("Tube");
      const bool shape = lower && upper && tube && lower->get<Bone>() && upper->get<Bone>() && upper->parent == lower && tube->get<SkinModifier>();
      std::printf("    %s: %s, %zu skins\n", file, shape ? "bones, armature and skin" : "MISSING PARTS", r.skins.size());
      CHECK(shape);
      if (!shape) continue;
      const GameObject *arm = s.find_by_name(tube->get<SkinModifier>()->object);
      CHECK(arm && arm->get<Armature>());
      const Mesh &m = *tube->mesh_filter()->mesh;
      CHECK(m.find_group("Lower") >= 0 && m.find_group("Upper") >= 0 && m.groups_fit());
      float worst = 0.0f;
      for (size_t i = 0; i < m.vert_count(); i++) {
        float sum = 0.0f;
        for (const VertexGroup &g : m.vertex_groups) sum += g.weights[i];
        worst = std::max(worst, std::fabs(sum - 1.0f));
      }
      if (!(worst < 1e-3f)) {
        std::printf("    weights off by %g; groups:", worst);
        for (const VertexGroup &g : m.vertex_groups) {
          float mx = 0.0f;
          for (float w : g.weights) mx = std::max(mx, w);
          std::printf(" %s (max %.2f)", g.name.c_str(), mx);
        }
        std::printf("; %zu vertices\n", m.vert_count());
      }
      CHECK(worst < 1e-3f);
      float rest = 0.0f;
      const Mesh *e = tube->evaluated_mesh();
      for (size_t i = 0; i < m.vert_count(); i++) rest = std::max(rest, length(e->positions[i] - m.positions[i]));
      std::printf("    at rest, moved by %g\n", rest);
      CHECK(rest < 1e-3f);
      /* Turning Upper moves its vertices; Lower's own stay. */
      upper->set_local_rotation(upper->local().rotation * Quat::axis_angle({1, 0, 0}, 1.0f));
      e = tube->evaluated_mesh();
      const std::vector<float> &uw = m.vertex_groups[(size_t)m.find_group("Upper")].weights;
      float moved_up = 0.0f, moved_low = 0.0f;
      const Mat4 &tw = tube->world_matrix();  // in metres: the FBX keeps centimetres inside a x100 scale
      for (size_t i = 0; i < m.vert_count(); i++) {
        const float d = length(tw.point(e->positions[i]) - tw.point(m.positions[i]));
        if (uw[i] > 0.99f) moved_up = std::max(moved_up, d);
        if (uw[i] == 0.0f) moved_low = std::max(moved_low, d);  // (auto weights reach a little way down)
      }
      CHECK(moved_up > 0.1f && moved_low < 1e-3f);
    }
  });

  test("skins: GameObject > Armature binds a selected mesh with automatic weights; posing is undoable and saved; Reset Pose and Apply as Rest", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *col = ed.scene().create("Column");
    col->add<MeshFilter>()->mesh = primitives::cylinder(0.3f, 2.0f, 16);
    col->add<MeshRenderer>();
    ed.command("select Column");
    ed.mark_changed_for_test("R69 column");
    ed.step_frame_headless();
    ed.command("create Armature");
    GameObject *arm = ed.scene().find_by_name("Armature");
    GameObject *bone = ed.scene().find_by_name("Bone");
    CHECK(arm && arm->get<Armature>() && bone && bone->get<Bone>() && col->get<SkinModifier>());
    if (!arm || !bone || !col->get<SkinModifier>()) return;
    ed.command("bone add Bone 0.5");
    GameObject *tip = ed.scene().find_by_name("Bone.001");
    CHECK(tip && tip->parent == bone && tip->local().position.y == bone->get<Bone>()->length);
    ed.command("skin bind Column");
    const Mesh &m = *ed.scene().find_by_name("Column")->mesh_filter()->mesh;
    CHECK(m.find_group("Bone") >= 0 && m.find_group("Bone.001") >= 0);
    float worst = 0.0f;
    for (size_t i = 0; i < m.vert_count(); i++) {
      float sum = 0.0f;
      for (const VertexGroup &g : m.vertex_groups) sum += g.weights[i];
      worst = std::max(worst, std::fabs(sum - 1.0f));
    }
    CHECK(worst < 1e-4f);
    ed.step_frame_headless();
    /* Pose: one undo step; Reset Pose brings the rest back; a file keeps the pose and the rest. */
    const std::vector<Vec3> rest = ed.scene().find_by_name("Column")->evaluated_mesh()->positions;
    tip->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.8f));
    ed.mark_changed_for_test("R69 pose");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Column")->evaluated_mesh()->positions != rest);
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, err));
    CHECK(back.find_by_name("Column")->evaluated_mesh()->positions == ed.scene().find_by_name("Column")->evaluated_mesh()->positions);
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Column")->evaluated_mesh()->positions == rest);
    tip = ed.scene().find_by_name("Bone.001");
    tip->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.5f));
    ed.command("armature reset Armature");
    CHECK(ed.scene().find_by_name("Column")->evaluated_mesh()->positions == rest);
    tip->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.5f));
    ed.command("armature apply Armature");  // this pose is the rest now: the mesh shows unposed in it
    {
      /* Within rounding, not bit for bit: the bone's world matrix times its rest's inverse is the identity only up to
       * the last bit (macOS's clang fuses the multiply-adds differently and was 1 ulp off here). */
      const std::vector<Vec3> &now = ed.scene().find_by_name("Column")->evaluated_mesh()->positions;
      const std::vector<Vec3> &base = ed.scene().find_by_name("Column")->mesh_filter()->mesh->positions;
      float off = now.size() == base.size() ? 0.0f : 1e9f;
      for (size_t i = 0; i < now.size() && i < base.size(); i++) off = std::max(off, length(now[i] - base[i]));
      CHECK(off < 1e-5f);
    }
  });

  test("skins: a root bone resets, rests near 90 degrees stay exact, an unevenly scaled mesh keeps Dual Quaternion, a mesh under the armature follows it", [] {
    /* The root itself a bone (as imports often make it): Reset Pose puts it back too. */
    {
      Editor ed;
      ed.init_headless(400, 300);
      GameObject *hips = ed.scene().create("Hips");
      hips->add<Armature>();
      hips->add<Bone>();
      hips->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.7f));
      ed.command("armature reset Hips");
      const Quat q = ed.scene().find_by_name("Hips")->local().rotation;
      CHECK(std::fabs(q.w - 1.0f) < 1e-6f);
    }
    /* A rest rotation near 90 degrees about X (where Euler angles lose up to a degree): unchanged at rest. */
    {
      R69Rig t;
      const Quat near90 = Quat::euler({89.6f, 20.0f, 35.0f});
      t.upper->set_local_rotation(near90);
      t.upper->get<Bone>()->set_rest(t.upper->local());
      Scene back;
      std::string err;
      CHECK(load_scene_text(save_scene_text(t.s), back, err));  // through a file too
      const Mesh *m = back.find_by_name("Tube")->evaluated_mesh();
      float off = 0.0f;
      for (size_t i = 0; i < m->vert_count(); i++) off = std::max(off, length(m->positions[i] - t.base->positions[i]));
      std::printf("    a rest at (89.6, 20, 35) degrees, saved and loaded: moved by %g at rest\n", off);
      CHECK(off < 1e-4f);
    }
    /* An unevenly scaled mesh: Dual Quaternion still keeps the twisted joint's girth (blended in world space). */
    {
      R69Rig t;
      t.tube->set_local_scale({2.0f, 1.0f, 2.0f});
      t.rig->get<Armature>()->deform = 1;
      t.upper->set_local_rotation(Quat::axis_angle({0, 1, 0}, kPi * 150.0f / 180.0f));
      const Mesh *m = t.tube->evaluated_mesh();
      float sum = 0.0f;
      int n = 0;
      for (size_t i = 0; i < t.base->vert_count(); i++)
        if (std::fabs(t.base->positions[i].y - 1.0f) < 1e-4f) sum += length(Vec3(m->positions[i].x, 0, m->positions[i].z)), n++;
      std::printf("    scaled (2, 1, 2): the joint's local radius %.3f (rest 0.2)\n", sum / n);
      CHECK(n > 0 && sum / n > 0.18f);
    }
    /* A mesh parented under the armature follows it when the armature moves; the Skin's own vertex group limits it. */
    {
      R69Rig t;
      t.s.set_parent(t.tube, t.rig, -1, false);
      t.rig->set_world_position({3, 0, 0});
      {
        const Mesh *e = t.tube->evaluated_mesh();
        float off = 0.0f;
        for (size_t i = 0; i < e->vert_count(); i++) off = std::max(off, length(e->positions[i] - t.base->positions[i]));
        CHECK(off < 1e-4f);  // in its own space: unchanged (up to rounding through world space)
      }
      Mesh &bm = *mesh_make_mutable(t.tube->mesh_filter()->mesh);
      VertexGroup half{"Half", {}};
      for (const Vec3 &q : bm.positions) half.weights.push_back(q.x > 0.0f ? 1.0f : 0.0f);
      bm.vertex_groups.push_back(half);
      bm.touch();
      t.tube->get<SkinModifier>()->vertex_group = "Half";
      t.upper->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
      const Mesh *m = t.tube->evaluated_mesh();
      float moved_neg = 0.0f;
      for (size_t i = 0; i < bm.vert_count(); i++)
        if (bm.positions[i].x < 0.0f) moved_neg = std::max(moved_neg, length(m->positions[i] - bm.positions[i]));
      CHECK(moved_neg == 0.0f);
    }
  });

  test("skins: automatic weights give each vertex mostly to its nearest bone", [] {
    R69Rig t;
    Mesh m = *t.base;
    m.vertex_groups.clear();
    CHECK(skin_bind_automatic(*t.tube->get<SkinModifier>(), m));
    const std::vector<float> &lo = m.vertex_groups[(size_t)m.find_group("Lower")].weights;
    int right = 0, total = 0;
    for (size_t i = 0; i < m.vert_count(); i++) {
      const float y = m.positions[i].y;
      if (std::fabs(y - 1.0f) < 0.15f) continue;  // near the joint either may lead
      total++;
      right += (y < 1.0f) == (lo[i] > 0.5f);
    }
    std::printf("    %d of %d vertices mostly on their nearest bone\n", right, total);
    CHECK(total > 0 && right == total);
  });

  /* ------------------------------------------------------------------ round 70: IK and rig presets (task 0048) */
  test("IK: two bones reach a target exactly, point at one out of reach, and bend towards the pole", [] {
    R69Rig t;
    GameObject *target = t.s.create("Target");
    target->set_world_position({0.8f, 1.2f, 0.3f});
    IKConstraint *ik = t.upper->add<IKConstraint>();
    ik->target = "Target";
    CHECK(solve_constraints(t.s));
    auto tip = [&] { return t.upper->world_matrix().point({0, 1, 0}); };
    std::printf("    reachable: tip off the target by %g\n", length(tip() - target->world_position()));
    CHECK(length(tip() - target->world_position()) < 1e-4f);
    CHECK(length(t.lower->world_position()) < 1e-6f);  // the chain's root stays where it hangs
    /* Out of reach: the chain straightens towards it. */
    target->set_world_position({0.0f, 5.0f, 3.0f});
    CHECK(solve_constraints(t.s));
    const Vec3 dir = normalize(target->world_position());
    CHECK(dot(normalize(tip()), dir) > 0.9999f && std::fabs(length(tip()) - 2.0f) < 1e-3f);
    /* A pole: the knee lies in the plane of root, target and pole, on the pole's side. */
    GameObject *pole = t.s.create("Pole");
    pole->set_world_position({0.0f, 1.0f, 2.0f});
    ik->pole = "Pole";
    target->set_world_position({0.0f, 1.2f, 0.0f});
    CHECK(solve_constraints(t.s));
    const Vec3 knee = t.upper->world_position(), T = target->world_position(), P = pole->world_position();
    const Vec3 n = normalize(cross(T, P));
    std::printf("    knee off the pole plane by %g; tip off the target by %g\n", std::fabs(dot(knee, n)), length(tip() - T));
    CHECK(std::fabs(dot(knee, n)) < 1e-4f && knee.z > 0.5f && length(tip() - T) < 1e-4f);
    /* Nothing moved: nothing to solve. */
    CHECK(!solve_constraints(t.s));
    /* The skin follows the solved bones. */
    const Mesh *m = t.tube->evaluated_mesh();
    CHECK(length(m->positions.back() - t.base->positions.back()) > 0.5f);
  });

  test("IK: five bones converge on a target by CCD; weight blends with the pose; Reset Pose solves again", [] {
    Scene s;
    GameObject *root = s.create("Rig");
    root->add<Armature>();
    GameObject *parent = root, *end = nullptr;
    for (int k = 0; k < 5; k++) {
      GameObject *b = s.create(strprintf("B%d", k), parent);
      if (k) b->set_local_position({0, 0.5f, 0});
      b->add<Bone>()->length = 0.5f;
      b->get<Bone>()->set_rest(b->local());
      parent = end = b;
    }
    GameObject *target = s.create("Target");
    target->set_world_position({1.0f, 1.2f, 0.5f});
    IKConstraint *ik = end->add<IKConstraint>();
    ik->target = "Target";
    ik->chain_length = 5;
    ik->iterations = 100;
    CHECK(solve_constraints(s));
    const float err = length(end->world_matrix().point({0, 0.5f, 0}) - target->world_position());
    std::printf("    5 bones: tip off the target by %g\n", err);
    CHECK(err < 1e-3f);
    CHECK(length(s.find_by_name("B0")->world_position()) < 1e-6f);
    /* Reset Pose turns the bones back; the next solve puts them on the target again. */
    for (int k = 0; k < 5; k++) s.find_by_name(strprintf("B%d", k))->set_local_rotation(Quat());
    CHECK(solve_constraints(s));
    CHECK(length(end->world_matrix().point({0, 0.5f, 0}) - target->world_position()) < 1e-3f);
    /* Weight 0: the pose as it was. */
    for (int k = 0; k < 5; k++) s.find_by_name(strprintf("B%d", k))->set_local_rotation(Quat());
    ik->weight = 0.0f;
    solve_constraints(s);
    for (int k = 0; k < 5; k++) CHECK(std::fabs(s.find_by_name(strprintf("B%d", k))->local().rotation.w - 1.0f) < 1e-6f);
    /* A target the chain carries (a child of its bone) is refused rather than chased. */
    s.set_parent(target, s.find_by_name("B2"), -1, true);
    ik->weight = 1.0f;
    CHECK(!solve_constraints(s));
    /* Driven bones: the chain only. */
    CHECK(ik_drives(s, *s.find_by_name("B0")) && ik_drives(s, *end) && !ik_drives(s, *root));
  });

  test("IK: rig presets make the named bones with IK on the limbs; auto IK finds Mixamo, Unity and Rigify limbs", [] {
    Scene s;
    GameObject *h = create_rig(s, false, {});
    int iks = 0;
    s.for_each([&](GameObject &g) { iks += g.get<IKConstraint>() != nullptr; });
    CHECK(h && h->get<Armature>() && iks == 4);
    for (const char *n : {"Hips", "Spine", "Chest", "Neck", "Head", "LeftUpperLeg", "RightLowerLeg", "LeftHand", "RightFoot", "LeftFootIK", "RightElbowPole"})
      CHECK(s.find_by_name(n) && (std::strstr(n, "IK") || std::strstr(n, "Pole") || s.find_by_name(n)->get<Bone>()));
    /* Lifting a foot target bends the knee forward (the pole's side) and the foot stays on it. */
    GameObject *ft = s.find_by_name("LeftFootIK");
    ft->set_world_position(ft->world_position() + Vec3(0, 0.3f, 0.1f));
    CHECK(solve_constraints(s));
    GameObject *shin = s.find_by_name("LeftLowerLeg");
    const float err = length(shin->world_matrix().point({0, shin->get<Bone>()->length, 0}) - ft->world_position());
    std::printf("    humanoid: foot off its lifted target by %g, knee forward by %.3f\n", err, shin->world_position().z);
    CHECK(err < 1e-4f && shin->world_position().z > 0.05f);
    Scene q;
    create_rig(q, true, {});
    iks = 0;
    q.for_each([&](GameObject &g) { iks += g.get<IKConstraint>() != nullptr; });
    CHECK(iks == 4 && q.find_by_name("Tail") && q.find_by_name("HindLeftFootIK"));
    CHECK(create_rig(q, true, {})->name == "Quadruped.001");
    /* Auto IK by names: Mixamo, Unity and Rigify skeletons get four limbs each; a spine or a hand matches nothing. */
    const char *sets[3][8] = {
        {"mixamorig:LeftUpLeg", "mixamorig:LeftLeg", "mixamorig:RightUpLeg", "mixamorig:RightLeg", "mixamorig:LeftArm", "mixamorig:LeftForeArm",
         "mixamorig:RightArm", "mixamorig:RightForeArm"},
        {"LeftUpperLeg", "LeftLowerLeg", "RightUpperLeg", "RightLowerLeg", "LeftUpperArm", "LeftLowerArm", "RightUpperArm", "RightLowerArm"},
        {"thigh.L", "shin.L", "thigh.R", "shin.R", "upper_arm.L", "forearm.L", "upper_arm.R", "forearm.R"}};
    for (auto &names : sets) {
      Scene k;
      GameObject *root = k.create("Armature");
      root->add<Armature>();
      GameObject *hips = k.create("mixamorig:Hips", root);
      hips->add<Bone>();
      GameObject *spine = k.create("Spine", hips);
      spine->add<Bone>();
      for (int limb = 0; limb < 4; limb++) {
        GameObject *up = k.create(names[limb * 2], limb < 2 ? hips : spine);
        up->set_local_position({limb % 2 ? 0.2f : -0.2f, 0, 0});
        up->set_local_rotation(Quat::axis_angle({0, 0, 1}, kPi));
        up->add<Bone>()->length = 0.4f;
        GameObject *lo = k.create(names[limb * 2 + 1], up);
        lo->set_local_position({0, 0.4f, 0});
        lo->add<Bone>()->length = 0.4f;
        k.create(limb < 2 ? "LeftHand" : "LeftFoot", lo)->add<Bone>();
      }
      const int n = add_humanoid_ik(k, root);
      std::printf("    %s...: %d limbs\n", names[0], n);
      CHECK(n == 4);
      CHECK(k.find_by_name(names[1])->get<IKConstraint>() && !k.find_by_name(names[0])->get<IKConstraint>());
      CHECK(add_humanoid_ik(k, root) == 0);  // twice: nothing more
    }
  });

  test("IK: the console adds IK and presets; moving the target with the gizmo poses the leg, a driven bone refuses the gizmo, undo", [] {
    Editor ed;
    r34_open(ed);
    ed.command("rig humanoid");
    GameObject *rig = ed.scene().find_by_name("Humanoid");
    CHECK(rig && ed.active_object_for_test() == rig);
    rig->set_world_position({0, 0, 3.0f});
    ed.command("camera 0 1.2 9 0 0.8 3");  // facing the rig: the Move gizmo's X arrow points right on screen
    ed.mark_changed_for_test("R70 setup");
    r34_steps(ed, 2);
    GameObject *ft = ed.scene().find_by_name("RightFootIK");
    GameObject *shin = ed.scene().find_by_name("RightLowerLeg");
    auto foot_err = [&] { return length(shin->world_matrix().point({0, shin->get<Bone>()->length, 0}) - ft->world_position()); };
    CHECK(foot_err() < 1e-4f);  // the frame solved after the rig moved
    ft->set_world_position(ft->world_position() + Vec3(0, 0.25f, 0));  // a straight leg at rest: lift the foot so a sideways move stays in reach
    ed.mark_changed_for_test("R70 lift");
    r34_steps(ed, 1);
    CHECK(foot_err() < 1e-4f);
    ed.command("select RightFootIK");
    ed.command("tool move");
    r34_steps(ed, 2);
    const Vec3 before = ft->world_position();
    r34_gizmo_drag_x(ed, before, 8);  // about 0.2 m: still in the leg's reach
    r34_steps(ed, 2);
    std::printf("    target moved by %.3f; foot off it by %g\n", ft->world_position().x - before.x, foot_err());
    CHECK(ft->world_position().x > before.x + 0.02f && foot_err() < 1e-4f);
    /* The shin is turned by IK: the gizmo refuses it. */
    ed.command("select RightLowerLeg");
    r34_steps(ed, 2);
    const Vec3 shin_at = shin->world_position();
    const Quat q0 = shin->local().rotation;
    r34_gizmo_drag_x(ed, shin_at, 40);
    r34_steps(ed, 2);
    CHECK(length(shin->world_position() - shin_at) < 1e-5f && std::fabs(shin->local().rotation.x * q0.x + shin->local().rotation.y * q0.y + shin->local().rotation.z * q0.z + shin->local().rotation.w * q0.w) > 0.99999f);
    /* Undo the target's move: the leg follows it back. */
    ed.command("undo");
    r34_steps(ed, 2);
    ft = ed.scene().find_by_name("RightFootIK");
    shin = ed.scene().find_by_name("RightLowerLeg");
    CHECK(ft && shin && std::fabs(ft->world_position().x - before.x) < 1e-5f && foot_err() < 1e-4f);
    /* ik add on a plain skeleton, through a scene file. */
    ed.command("create Armature");
    ed.command("bone add Bone 1");
    ed.command("create Empty");
    GameObject *e = ed.scene().find_by_name("GameObject");
    CHECK(e != nullptr);
    if (!e) return;
    e->set_world_position({1.0f, 1.0f, 0.0f});
    ed.command("ik add Bone.001 GameObject - 2");
    GameObject *b1 = ed.scene().find_by_name("Bone.001");
    CHECK(b1 && b1->get<IKConstraint>() && b1->get<IKConstraint>()->target == "GameObject");
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, err));
    const IKConstraint *ik = back.find_by_name("Bone.001") ? back.find_by_name("Bone.001")->get<IKConstraint>() : nullptr;
    CHECK(ik && ik->target == "GameObject" && ik->chain_length == 2 && ik->pole.empty());
  });

  test("IK: in Play a Rotator swinging a foot target animates the leg; Stop puts the pose back", [] {
    Editor ed;
    r34_open(ed);
    ed.command("rig humanoid");
    Scene &s0 = ed.scene();
    GameObject *ft = s0.find_by_name("RightFootIK");
    const Vec3 foot = ft->world_position();
    GameObject *spin = s0.create("Spin");
    spin->set_world_position(foot + Vec3(0, 0.25f, 0));
    spin->add<Rotator>()->degrees_per_second = {0, 3000, 0};
    s0.set_parent(ft, spin, -1, true);
    ft->set_world_position(foot + Vec3(0.15f, 0.25f, 0));  // a circle the leg reaches all the way round
    ed.mark_changed_for_test("R70 play setup");
    r34_steps(ed, 2);
    const Quat rest = s0.find_by_name("RightLowerLeg")->local().rotation;
    ed.command("play");
    /* Play runs on the clock: a fast machine's frames swing the target less each, so step until it has moved (CI's
     * runner once swung it 0.009 in 6 frames). */
    GameObject *pft = nullptr;
    Vec3 off;
    for (int i = 0; i < 200 && length(off) <= 0.01f; i++) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));  // (some real time each frame, however fast the machine)
      r34_steps(ed, 1);
      pft = ed.scene().find_by_name("RightFootIK");
      off = pft->world_position() - (foot + Vec3(0.15f, 0.25f, 0));
    }
    GameObject *shin = ed.scene().find_by_name("RightLowerLeg");
    const float err = length(shin->world_matrix().point({0, shin->get<Bone>()->length, 0}) - pft->world_position());
    std::printf("    in Play: the target swung by %.3f, the foot off it by %g\n", length(off), err);
    CHECK(length(off) > 0.01f && err < 1e-4f);
    ed.command("stop");
    r34_steps(ed, 2);
    const Quat q = ed.scene().find_by_name("RightLowerLeg")->local().rotation;
    CHECK(std::fabs(q.x * rest.x + q.y * rest.y + q.z * rest.z + q.w * rest.w) > 0.99999f);
  });

  test("IK: a second rig has its own targets; a target that circles back leaves no twist; Weight 0.5 doesn't add up; a pole the chain carries is refused", [] {
    /* Two humanoids: moving the second's foot target poses the second's leg, not the first's. */
    {
      Scene s;
      create_rig(s, false, {});
      GameObject *r2 = create_rig(s, false, {2.0f, 0, 0});
      CHECK(r2->name == "Humanoid.001" && s.find_by_name("LeftFootIK.001"));
      GameObject *shin2 = nullptr;
      s.for_each([&](GameObject &g) {  // the bones keep their names: the second rig's shin is the one under it
        if (!shin2 && g.name == "LeftLowerLeg" && s.is_ancestor(r2, &g)) shin2 = &g;
      });
      GameObject *t2 = s.find_by_name("LeftFootIK.001");
      CHECK(shin2 && t2 && shin2->get<IKConstraint>()->target == "LeftFootIK.001");
      t2->set_world_position(t2->world_position() + Vec3(0, 0.3f, 0));
      solve_constraints(s);
      CHECK(length(shin2->world_matrix().point({0, shin2->get<Bone>()->length, 0}) - t2->world_position()) < 1e-4f);
    }
    /* A target that goes round a circle and back: the same rotations as before the circle (no wound-up twist). */
    {
      R69Rig t;
      GameObject *target = t.s.create("Target");
      target->set_world_position({0.6f, 1.4f, 0.0f});
      t.upper->add<IKConstraint>()->target = "Target";
      solve_constraints(t.s);
      const Quat a0 = t.lower->local().rotation, b0 = t.upper->local().rotation;
      for (int k = 1; k <= 24; k++) {
        const float ang = k * 2.0f * kPi / 24.0f;
        target->set_world_position({0.6f * std::cos(ang), 1.4f, 0.6f * std::sin(ang)});
        solve_constraints(t.s);
      }
      const Quat a1 = t.lower->local().rotation, b1 = t.upper->local().rotation;
      auto same = [](Quat p, Quat q) { return std::fabs(p.x * q.x + p.y * q.y + p.z * q.z + p.w * q.w) > 0.99999f; };
      CHECK(same(a0, a1) && same(b0, b1));
      /* Weight 0.5: the same pose however many times the target moved on the way. */
      IKConstraint *ik = t.upper->get<IKConstraint>();
      ik->weight = 0.5f;
      target->set_world_position({0.5f, 1.0f, 0.2f});
      solve_constraints(t.s);
      const Quat once = t.lower->local().rotation;
      for (int k = 0; k < 10; k++) {
        target->set_world_position({0.5f + 0.01f * k, 1.0f, 0.2f});
        solve_constraints(t.s);
      }
      target->set_world_position({0.5f, 1.0f, 0.2f});
      solve_constraints(t.s);
      CHECK(same(once, t.lower->local().rotation));
      /* A pole carried by the chain would move with every solve: refused, so the editor goes idle. */
      ik->weight = 1.0f;
      GameObject *pole = t.s.create("Pole", t.lower);
      pole->set_local_position({0, 0.5f, 1.0f});
      ik->pole = "Pole";
      CHECK(!solve_constraints(t.s) && !solve_constraints(t.s));
    }
    /* A constraint whose target is gone doesn't hold the bone (the gizmo can turn it again). */
    {
      R69Rig t;
      t.upper->add<IKConstraint>()->target = "Nowhere";
      CHECK(!ik_drives(t.s, *t.upper));
    }
  });

  test("IK: G / R on a bone turned by IK is refused, on a free bone it turns it", [] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.command("rig humanoid");
    ed.step_frame_headless();
    Recti r = ed.scene_view_rect();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    auto key = [&](int k) {
      platform::Event m, d, u;
      m.type = platform::EventType::MouseMove;
      m.x = d.x = u.x = cx + 40;
      m.y = d.y = u.y = cy;
      d.type = platform::EventType::KeyDown;
      d.key = u.key = k;
      u.type = platform::EventType::KeyUp;
      ed.step_frame_headless({m, d, u});
    };
    auto type = [&](const char *s) {
      for (const char *c = s; *c; c++) {
        platform::Event t;
        t.type = platform::EventType::Text;
        t.codepoint = (uint32_t)*c;
        t.x = cx + 40;
        t.y = cy;
        ed.step_frame_headless({t});
      }
    };
    /* The head has no IK: G, R (rotate), X, 30, Enter turns it, FK as before. */
    ed.command("select Head");
    ed.step_frame_headless();
    const Quat q0 = ed.scene().find_by_name("Head")->local().rotation;
    key(platform::KEY_G);
    CHECK(ed.transform_active_for_test());
    key(platform::KEY_R);
    key(platform::KEY_X);
    type("30");
    key(platform::KEY_ENTER);
    ed.step_frame_headless();
    const Quat q = ed.scene().find_by_name("Head")->local().rotation;
    CHECK(std::fabs(q.x * q0.x + q.y * q0.y + q.z * q0.z + q.w * q0.w) < 0.999f);
    /* IK drives the shin: G starts nothing (IK would only turn it back, after an undo step that changes nothing). */
    ed.command("select LeftLowerLeg");
    ed.step_frame_headless();
    key(platform::KEY_G);
    CHECK(!ed.transform_active_for_test());
    key(platform::KEY_ESCAPE);
    CHECK(ed.scene().find_by_name("LeftLowerLeg") != nullptr);
  });
  /* ------------------------------------------------------------------ round 72: the minimum machine (task 0050) */
  test("min spec: a thread ceiling holds every parallel loop to that many threads, and lifts again", [] {
    JobSystem &js = JobSystem::global();
    const int all = js.thread_count();
    auto distinct = [&] {
      std::mutex m;
      std::set<std::thread::id> ids;
      js.parallel_for(4096, 1, [&](int64_t a, int64_t b) {
        volatile double x = 0;
        for (int64_t i = a; i < b; i++)
          for (int k = 0; k < 2000; k++) x = x + std::sqrt((double)(i + k));
        std::lock_guard<std::mutex> lock(m);
        ids.insert(std::this_thread::get_id());
      });
      return (int)ids.size();
    };
    const int start_limit = js.thread_limit();  // (review 394: the ceiling the run started with - tools/run_suites.py sets one)
    (void)distinct();  // (the built-in pool's workers start before any ceiling: alone, the test had started them under 3)
    js.set_thread_limit(3);
    const int capped = distinct();
    std::printf("    ceiling 3: %d threads ran the loop (the machine has %d), thread_count() says %d\n", capped, all, js.thread_count());
    CHECK(capped <= 3 && js.thread_count() <= 3);
    js.set_thread_limit(start_limit);  // (lifted to the ceiling the run started with)
    CHECK(js.thread_count() == all);
    js.set_thread_limit(0);  // (the whole machine for the lift's own check below)
    /* Lifted: more than the old ceiling again. How many threads join one short loop is up to the scheduler (on a
     * 4-core CI runner all four must), so take the best of a few tries rather than one (it failed CI on PRs #49, #50). */
    int lifted = 0;
    for (int tries = 0; tries < 8 && lifted <= 3; tries++) lifted = std::max(lifted, distinct());
    if (all >= 4) CHECK(lifted > 3);
    /* The dependency-free build's own pool (CI's): its workers already started, the ceiling still holds. */
    const JobSystem::Backend was = js.backend();
    js.set_backend(JobSystem::Backend::Builtin);
    (void)distinct();  // the workers start
    js.set_thread_limit(3);
    const int pool = distinct();
    js.set_thread_limit(start_limit);  // (review 394: the rest of the group under the run's ceiling again)
    js.set_backend(was);
    std::printf("    the built-in pool under a ceiling of 3: %d threads\n", pool);
    CHECK(pool <= 3);
  });

  test("CPU affinity: explicit worker counts and serial and parallel output", [] {
    JobSystem pool(2);
    pool.set_backend(JobSystem::Backend::Builtin);
    CHECK(pool.thread_count() == 3);  // Two explicitly requested workers plus the caller.
    for (int limit : {3, 1}) {
      pool.set_thread_limit(limit);
      CHECK(pool.thread_count() == limit);
      std::vector<int> values(4096, -1);
      pool.parallel_for((int64_t)values.size(), 7, [&](int64_t a, int64_t b) {
        for (auto i = a; i < b; ++i) values[(size_t)i] = (int)(i * i);
      });
      bool exact = true;
      for (int i = 0; i < (int)values.size(); ++i) exact &= values[(size_t)i] == i * i;
      CHECK(exact);
    }
  });

  test("min spec: Viewport Resolution at 50 % draws a quarter of the pixels, keeps clicks exact, and is part of the views' picture keys", [] {
    Editor ed;
    r34_open(ed);
    GameObject *cube = ed.scene().find_by_name("Cube");  // the scene's own cube
    CHECK(cube != nullptr);
    if (!cube) return;
    ed.command("select Main Camera");
    ed.mark_changed_for_test("R72 setup");
    r34_steps(ed, 3);
    const Recti view = ed.scene_view_rect();
    const R34Count before = r34_totals(ed);
    ed.command("viewscale 50");
    CHECK(ed.quality_tier() == Editor::TierCustom && std::fabs(ed.view_scale() - 0.5f) < 1e-6f);
    r34_steps(ed, 2);
    CHECK(r34_totals(ed).renders > before.renders);  // a new picture: the scale is in the key, the old one isn't reused
    const int sw = ed.scaled_scene_width_for_test(), sh = ed.scaled_scene_height_for_test();
    std::printf("    Scene view %d x %d drawn at %d x %d\n", view.w, view.h, sw, sh);
    CHECK(std::abs(sw - view.w / 2) <= 1 && std::abs(sh - view.h / 2) <= 1);
    /* Clicking the cube still selects it: the ids are scaled up to the full view. */
    int x = 0, y = 0;
    CHECK(ed.project_to_window(cube->world_position(), x, y));
    r34_click(ed, x, y);
    r34_steps(ed, 1);
    CHECK(ed.active_object_for_test() == cube);
    /* Back to 100 %: drawn at full size again. */
    ed.command("viewscale 100");
    const R34Count b2 = r34_totals(ed);
    r34_steps(ed, 2);
    CHECK(r34_totals(ed).renders > b2.renders);
  });

  test("min spec: the quality tiers set the views' scale, shadow map and frame rate; F12 keeps the scene's shadow map", [] {
    Editor ed;
    r34_open(ed);
    ed.command("set Render.ShadowResolution 2048");
    ed.command("quality low");
    CHECK(ed.quality_tier() == Editor::TierLow && std::fabs(ed.view_scale() - 0.67f) < 1e-6f && ed.max_fps() == 60);
    CHECK(ed.shadow_resolution_for_view() == 1024);
    r34_steps(ed, 2);
    CHECK(ed.shadow_map_size_for_test() == 1024);
    ed.command("render");
    r34_steps(ed, 2);
    std::printf("    Low: views at %.0f %%, their shadow map %d; F12's %d\n", ed.view_scale() * 100.0f, 1024, ed.render_shadow_size_for_test());
    CHECK(ed.render_shadow_size_for_test() == 2048);  // a render isn't a view: the scene's own setting (round 412: the render's map is its job's)
    ed.command("quality high");
    CHECK(ed.view_scale() == 1.0f && ed.shadow_resolution_for_view() == 2048);
    ed.command("quality medium");
    CHECK(std::fabs(ed.view_scale() - 0.85f) < 1e-6f);
    /* Two tiers at the same scale but different caps are different pictures: Custom at 85 % (no caps) -> Medium. */
    ed.command("set Render.ShadowResolution 4096");
    ed.command("quality high");
    ed.command("viewscale 85");
    r34_steps(ed, 2);
    CHECK(ed.shadow_map_size_for_test() == 4096);
    const R34Count t0 = r34_totals(ed);
    ed.command("quality medium");
    r34_steps(ed, 2);
    CHECK(r34_totals(ed).renders > t0.renders && ed.shadow_map_size_for_test() == 2048);
    const int rec = Editor::recommended_tier();
    CHECK(rec == Editor::TierLow || rec == Editor::TierHigh);
  });

  test("min spec: a moving caster is drawn over the still casters' cached shadow map, the same map bit for bit", [] {
    /* Raster level: still casters then the moving one over them == all at once. */
    std::vector<DrawItem> all;
    MeshPtr box = primitives::cube();
    for (int k = 0; k < 4; k++) {
      DrawItem it;
      it.mesh = &box->render_mesh();
      it.model = Mat4::trs({k * 1.5f - 2.0f, 0.5f + 0.3f * k, (k % 2) * 0.7f}, Quat::axis_angle({0, 1, 0}, 0.3f * k), {1, 1, 1});
      it.id = (uint32_t)(k + 1);
      all.push_back(it);
    }
    AABB b;
    for (const DrawItem &it : all) b.add(it.mesh->bounds.transformed(it.model));
    const Vec3 dir = normalize(Vec3(-0.4f, -1.0f, -0.3f));
    ShadowMap whole, still, composed;
    render_shadow_map(whole, all, dir, b, 512);
    render_shadow_map(still, std::vector<DrawItem>(all.begin(), all.begin() + 3), dir, b, 512);
    render_shadow_map(composed, std::vector<DrawItem>(all.begin() + 3, all.end()), dir, b, 512, &still);
    CHECK(whole.valid() && composed.valid() && whole.depth == composed.depth);
    /* Editor level: dragging one object draws the still layer once, then only the moving object. */
    Editor ed;
    r34_open(ed);
    ed.command("stress 20 Cube");
    r34_steps(ed, 3);
    GameObject *mover = ed.scene().find_by_name("Cube");
    CHECK(mover != nullptr);
    if (!mover) return;
    const uint64_t layer0 = ed.shadow_layer_renders_for_test();
    for (int k = 1; k <= 6; k++) {
      mover->set_local_position({0.05f * k, 0.5f, 0.0f});
      r34_steps(ed, 1);
    }
    const uint64_t layers = ed.shadow_layer_renders_for_test() - layer0;
    std::printf("    6 moved frames: the still layer drawn %llu time(s)\n", (unsigned long long)layers);
    CHECK(layers >= 1 && layers <= 2);
  });

  test("min spec: the sky is drawn only where nothing opaque is, matching a per-pixel evaluation within a display step", [] {
    Environment env;
    env.mode = Environment::Gradient;
    env.sky = {0.2f, 0.4f, 0.9f};
    env.equator = {0.8f, 0.8f, 0.85f};
    env.ground = {0.3f, 0.25f, 0.2f};
    env.strength = 1.0f;
    Image img;
    img.resize(160, 90);
    RenderTarget rt;
    rt.attach(img, {0, 0, 160, 90});
    Renderer3D r;
    const Mat4 v = Mat4::look_at({0, 1, 5}, {0, 1, 0}, {0, 1, 0}), p = Mat4::perspective(1.0f, 160.0f / 90.0f, 0.1f, 100.0f);
    LightingEnv le;
    RasterOptions opt;
    opt.shade = ShadeMode::Deferred;
    r.begin(&rt, v, p, le, opt);
    const Mat4 inv = (p * v).inverse();
    r.clear_environment(inv, env, ViewTransform::Standard, 0.0f);
    MeshPtr box = primitives::cube();
    DrawItem it;
    it.mesh = &box->render_mesh();
    it.model = Mat4::trs({0, 1, 0}, Quat(), {1, 1, 1});
    it.id = 7;
    r.add(it);
    r.flush();
    int worst = 0, sky = 0, covered = 0;
    for (int y = 0; y < 90; y++)
      for (int x = 0; x < 160; x++) {
        if (rt.depth[(size_t)y * 160 + x] < 1.0f) {
          covered++;
          continue;
        }
        sky++;
        const float nx = 2.0f * (x + 0.5f) / 160 - 1.0f, ny = 1.0f - 2.0f * (y + 0.5f) / 90;
        const Vec4 a = inv * Vec4(nx, ny, 0, 1), c = inv * Vec4(nx, ny, 1, 1);
        const Vec3 d = normalize(c.xyz() / c.w - a.xyz() / a.w);
        const uint32_t want = to_display_pixel(env.radiance(d), ViewTransform::Standard, 0.0f), got = img.pixels[(size_t)y * 160 + x];
        for (int s = 0; s < 24; s += 8) worst = std::max(worst, std::abs((int)(want >> s & 255) - (int)(got >> s & 255)));
      }
    std::printf("    %d sky pixels, %d covered; worst channel difference %d\n", sky, covered, worst);
    CHECK(sky > 1000 && covered > 300 && worst <= 1);
  });

  test("min spec: the sky's image is found by polynomial atan2 / asin within 1e-5 of the library's", [] {
    float worst = 0.0f;
    for (int i = 0; i < 20000; i++) {
      const float t = i * 0.000314159f * 2.0f, ph = std::sin(i * 0.37f) * 1.5f;
      const Vec3 d = normalize(Vec3(std::cos(t) * std::cos(ph), std::sin(ph), std::sin(t) * std::cos(ph)));
      const Vec2 uv = dir_to_equirect(d, 0.0f);
      float u = 0.5f + std::atan2(d.x, d.z) / (2.0f * kPi);
      u -= std::floor(u);
      const float v = 0.5f + std::asin(std::max(-1.0f, std::min(1.0f, d.y))) / kPi;
      float du = std::fabs(uv.x - u);
      du = std::min(du, 1.0f - du);  // the seam
      worst = std::max(worst, std::max(du, std::fabs(uv.y - v)));
    }
    std::printf("    worst difference %g of the image\n", worst);
    CHECK(worst < 1e-5f);
  });

  test("min spec: the texture cache lets go of the least recently used textures nothing holds once past its budget", [] {
    const std::string dir = fs::join(test_dir(), "r72_textures");
    fs::make_dirs(dir);
    std::vector<uint32_t> px(64 * 64, 0xFF336699u);
    const std::string a = fs::join(dir, "a.png"), b = fs::join(dir, "b.png"), c = fs::join(dir, "c.png");
    CHECK(write_png(a, px.data(), 64, 64, 64) && write_png(b, px.data(), 64, 64, 64) && write_png(c, px.data(), 64, 64, 64));
    texture_cache_clear();
    const size_t old_budget = texture_cache_budget();
    TexturePtr held = texture_load(a, true);
    CHECK(held != nullptr);
    if (!held) return;
    texture_cache_set_budget(held->memory_bytes() + 16);  // room for about one
    (void)texture_load(b, true);  // nothing holds b after this line
    (void)texture_load(c, true);
    std::printf("    budget %zu bytes: %zu cached, %zu bytes\n", texture_cache_budget(), texture_cache_size(), texture_cache_bytes());
    CHECK(texture_cache_size() <= 2);              // b went: the oldest that nothing held
    CHECK(texture_load(a, true) == held);          // the held one stayed (and is the same texture)
    CHECK(texture_load(b, true) != nullptr);       // an evicted one loads again
    texture_cache_set_budget(old_budget);
    texture_cache_clear();
  });

  test("min spec: undo keeps its newest steps within its memory budget and they still undo", [] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("stress 300 Cube");
    ed.step_frame_headless();
    ed.set_undo_budget_for_test(600 * 300 * 3);  // about three steps of a 300-object scene
    GameObject *g = ed.scene().find_by_name("Cube");
    CHECK(g != nullptr);
    if (!g) return;
    for (int k = 1; k <= 12; k++) {
      ed.scene().find_by_name("Cube")->set_local_position({0.1f * k, 0, 0});
      ed.mark_changed_for_test("R72 move");
      ed.step_frame_headless();
    }
    const size_t steps = ed.undo_steps_for_test();
    std::printf("    12 moves: %zu steps kept, %zu bytes of their own\n", steps, ed.undo_bytes());
    CHECK(steps >= 1 && steps <= 4);
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(std::fabs(ed.scene().find_by_name("Cube")->local().position.x - 1.1f) < 1e-5f);
  });
  /* ------------------------------------------------------------------ round 73: the minimum machine's GPU (task 0051) */
  test("min spec GPU: a scene too big for a card's memory goes with smaller textures, and to the CPU when even that won't fit", [] {
    const std::string png = fs::join(test_dir(), "r73_big.png");
    std::vector<uint32_t> px((size_t)2048 * 2048);
    for (size_t i = 0; i < px.size(); i++) px[i] = 0xFF000000u | (uint32_t)(i * 2654435761u >> 8);
    CHECK(write_png(png, px.data(), 2048, 2048, 2048));
    auto quad = primitives::quad(2.0f);
    std::vector<MaterialPtr> mats{make_material("Big", {1, 1, 1})};
    mats[0]->base_map.path = png;
    Environment env;
    env.mode = Environment::Color;
    PathTracer pt;
    pt.build({{&quad->render_mesh_tangents(), Mat4::identity(), &mats}}, {}, env);
    pt.set_camera(Mat4::look_at({0, 0, -2}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(40 * kDeg2Rad, 1, 0.1f, 10), 16, 16);
    gpu::Scene whole, fitted;
    int skipped = -1;
    CHECK(pt.build_gpu_scene_fit(whole, 0, &skipped) && skipped == 0);  // no limit known: whole
    CHECK(whole.textures.size() == 1 && whole.textures[0].w == 2048);
    CHECK(pt.build_gpu_scene_fit(fitted, 12, &skipped));  // 12 MB: a 2048 texture (16 MB) doesn't fit, 1024 (4 MB) does
    std::printf("    12 MB card: %d level(s) smaller, the texture %u x %u\n", skipped, fitted.textures.empty() ? 0u : fitted.textures[0].w,
                fitted.textures.empty() ? 0u : fitted.textures[0].h);
    CHECK(skipped == 1 && fitted.textures.size() == 1 && fitted.textures[0].w == 1024);
    /* A frame whose buffers alone pass the card's memory: no texture size helps, the CPU takes it. */
    pt.set_camera(Mat4::look_at({0, 0, -2}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(40 * kDeg2Rad, 1, 0.1f, 10), 1024, 1024);
    gpu::Scene none;
    CHECK(!pt.build_gpu_scene_fit(none, 16, &skipped));
  });

  test("min spec GPU: Render > Device offers GPU + CPU (Auto), which renders on both by speed", [] {
    Editor ed;
    ed.init_headless(400, 300);
    ed.command("set Render.Device 2");
    CHECK(ed.scene().render.device == 2);
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, err) && back.render.device == 2);
    const PTSettings s = ed.pt_settings_for_test();
    if (gpu::available()) CHECK(s.use_cpu && !s.gpus.empty());
    else CHECK(s.gpus.empty());  // no GPU: the CPU alone, quietly
  });
  test("min spec GPU: a frame too big for the card renders on the CPU with a message; the next scene that fits goes back to the GPU", [] {
    if (!gpu::available()) {
      std::printf("    (no GPU here: skipped)\n");
      return;
    }
    auto quad = primitives::quad(2.0f);
    std::vector<MaterialPtr> mats{make_material("M", {0.8f, 0.8f, 0.8f})};
    Environment env;
    env.mode = Environment::Color;
    PathTracer pt;
    PTSettings st;
    st.gpus = {0};
    st.use_cpu = false;
    st.denoise = false;
    pt.set_settings(st);
    set_env("BLENDITY_GPU_VRAM_MB", "16");  // a 16 MB card: a 1024 x 1024 frame's buffers alone take 64 MB
    pt.build({{&quad->render_mesh_tangents(), Mat4::identity(), &mats}}, {}, env);
    pt.set_camera(Mat4::look_at({0, 0, -2}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(40 * kDeg2Rad, 1, 0.1f, 10), 1024, 1024);
    pt.render(1e9, 1);
    std::printf("    16 MB card, 1024 x 1024: \"%s\", parked %d\n", pt.gpu_error().c_str(), (int)pt.gpu_parked());
    CHECK(pt.gpu_parked() && pt.gpu_error().find("16 MB") != std::string::npos && pt.stats().gpu_samples.empty());
    /* A small frame and the scene built again: the same devices, on the GPU. */
    pt.set_camera(Mat4::look_at({0, 0, -2}, {0, 0, 0}, {0, 1, 0}), Mat4::perspective(40 * kDeg2Rad, 1, 0.1f, 10), 32, 32);
    pt.build({{&quad->render_mesh_tangents(), Mat4::identity(), &mats}}, {}, env);
    pt.render(1e9, 4);
    set_env("BLENDITY_GPU_VRAM_MB", "0");
    CHECK(!pt.gpu_parked() && !pt.stats().gpu_samples.empty() && pt.stats().gpu_samples[0] > 0);
  });

  test("min spec GPU: the console sets Device Auto", [] {
    Editor ed;
    ed.init_headless(400, 300);
    ed.command("device auto");
    CHECK(ed.scene().render.device == 2);
    ed.command("device cpu");
    CHECK(ed.scene().render.device == 0);
  });
  /* ------------------------------------------------------------------ round 74: the Rigging window (task 0052) */
  test("rigging window: Window > Rigging opens beside the Inspector, its buttons add bones, reset and apply the pose, add IK", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    ed.command("window Rigging");
    ed.command("create Armature");
    ed.step_frame_headless();
    ed.step_frame_headless();
    CHECK(ed.window_rect_for_test(WindowKind::Rigging).w > 0);
    auto click = [&](const char *label) {
      ed.step_frame_headless();
      Recti b;
      if (!ed.button_rect_for_test(label, b)) {
        std::printf("    no button '%s'\n", label);
        return false;
      }
      r34_click(ed, b.x + b.w / 2, b.y + b.h / 2);
      ed.step_frame_headless();
      return true;
    };
    GameObject *bone = ed.scene().find_by_name("Bone");
    CHECK(bone && ed.active_object_for_test() == bone);
    /* Add Bone: a child at the tip of the selected one. */
    CHECK(click("Add Bone"));
    GameObject *child = ed.scene().find_by_name("Bone.001");
    CHECK(child && child->parent == ed.scene().find_by_name("Bone") && std::fabs(child->local().position.y - 1.0f) < 1e-5f);
    if (!child) return;
    /* Reset Pose and Apply as Rest, by clicks. */
    child->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.6f));
    ed.mark_changed_for_test("R74 pose");
    ed.step_frame_headless();
    CHECK(click("Reset Pose"));
    CHECK(std::fabs(ed.scene().find_by_name("Bone.001")->local().rotation.w - 1.0f) < 1e-6f);
    ed.scene().find_by_name("Bone.001")->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.4f));
    ed.mark_changed_for_test("R74 pose 2");
    ed.step_frame_headless();
    CHECK(click("Apply as Rest"));
    const Bone *rb = ed.scene().find_by_name("Bone.001")->get<Bone>();
    CHECK(rb && std::fabs(rb->rest_rotation.x - Quat::axis_angle({1, 0, 0}, 0.4f).x) < 1e-6f);
    /* Add IK to the child bone: a target and a pole; moving the target turns the bones. */
    ed.command("select Bone.001");
    CHECK(click("Add IK to Bone"));
    GameObject *b1 = ed.scene().find_by_name("Bone.001");
    GameObject *target = ed.scene().find_by_name("Bone.001IK");
    CHECK(b1 && b1->get<IKConstraint>() && target && ed.scene().find_by_name("Bone.001Pole"));
    if (!b1 || !target) return;
    target->set_world_position(target->world_position() + Vec3(0.5f, -0.5f, 0.0f));
    ed.mark_changed_for_test("R74 move target");
    ed.step_frame_headless();
    const float tip_err = length(b1->world_matrix().point({0, b1->get<Bone>()->length, 0}) - target->world_position());
    std::printf("    IK added by a click: the tip off its moved target by %g\n", tip_err);
    CHECK(tip_err < 1e-3f);
  });

  test("rigging window: the Inspector's MeshFilter keeps modeling only, and its Rigging row opens the window with the mesh's groups", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    ed.command("create Cube");
    ed.command("vgroup add Top");
    ed.step_frame_headless();
    ed.step_frame_headless();
    Recti b;
    CHECK(!ed.button_rect_for_test("Weight Paint", b));  // not in the Inspector any more
    CHECK(ed.button_rect_for_test("Vertex Groups (1), Weight Paint: Rigging...", b));
    r34_click(ed, b.x + b.w / 2, b.y + b.h / 2);
    ed.step_frame_headless();
    CHECK(ed.window_rect_for_test(WindowKind::Rigging).w > 0);
    ed.step_frame_headless();
    CHECK(ed.button_rect_for_test("Weight Paint", b) && ed.button_rect_for_test("Top", b));  // the window shows the groups and the toggle
  });

  test("rigging window: while painting, selecting a bone paints the group named after it", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("create Cylinder");
    GameObject *mesh = ed.selected_object();
    CHECK(mesh != nullptr);
    if (!mesh) return;
    mesh->name = "Body";  // (the default scene has a Cylinder of its own)
    ed.mark_changed_for_test("R74 name");
    ed.step_frame_headless();
    ed.command("create Armature");  // with the cylinder selected: bound, with a group for the bone
    ed.command("bone add Bone 1");
    ed.command("skin bind " + mesh->name);
    ed.command("select " + mesh->name);
    ed.command("weightpaint on");
    ed.step_frame_headless();
    const Mesh *m = mesh->mesh_filter()->mesh.get();
    CHECK(m->find_group("Bone") >= 0 && m->find_group("Bone.001") >= 0);
    ed.command("select Bone.001");
    ed.step_frame_headless();
    CHECK(ed.weight_paint_active_for_test() && ed.wp_group_name_for_test() == "Bone.001");
    ed.command("select Bone");
    ed.step_frame_headless();
    CHECK(ed.wp_group_name_for_test() == "Bone");
  });

  test("rigging window: a saved layout with the Rigging tab loads back", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("window Rigging");
    ed.step_frame_headless();
    const std::string saved = ed.dock_serialize_for_test();
    Editor ed2;
    ed2.init_headless(1200, 800);
    ed2.command("layout " + saved);
    ed2.step_frame_headless();
    CHECK(ed2.window_rect_for_test(WindowKind::Rigging).w > 0 || ed2.dock_serialize_for_test() == saved);
  });
  test("rigging window: with a mesh and a bone selected, Add Armature (Skin) binds the mesh; the window's Weight Paint paints by a drag", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    ed.command("create Armature");  // nothing else selected: an armature on its own
    ed.command("create Cylinder");
    GameObject *mesh = ed.selected_object();
    CHECK(mesh != nullptr);
    if (!mesh) return;
    mesh->name = "Body";
    mesh->set_world_position({0, 1.0f, 3.0f});
    ed.mark_changed_for_test("R74 body");
    ed.step_frame_headless();
    ed.select_for_test(mesh->id, false);
    ed.select_for_test(ed.scene().find_by_name("Bone")->id, true);  // Ctrl+click: the mesh and a bone of the skeleton
    ed.command("window Rigging");
    auto click = [&](const char *label) {
      ed.step_frame_headless();
      ed.step_frame_headless();
      Recti b;
      if (!ed.button_rect_for_test(label, b)) {
        std::printf("    no button '%s'\n", label);
        return false;
      }
      r34_click(ed, b.x + b.w / 2, b.y + b.h / 2);
      ed.step_frame_headless();
      return true;
    };
    CHECK(click("Add Armature (Skin)"));
    const SkinModifier *sk = ed.scene().find_by_name("Body")->get<SkinModifier>();
    CHECK(sk && sk->object == "Armature" && ed.scene().find_by_name("Body")->mesh_filter()->mesh->find_group("Bone") >= 0);
    /* Weight Paint by the window's toggle, then a drag over the mesh raises the group's weights. */
    ed.command("select Body");
    CHECK(click("Weight Paint"));
    CHECK(ed.weight_paint_active_for_test());
    ed.command("wpbrush draw 80 1 0");  // Draw towards weight 0, a wide brush
    const std::vector<float> before = ed.scene().find_by_name("Body")->mesh_filter()->mesh->vertex_groups[0].weights;
    int x = 0, y = 0;
    CHECK(ed.project_to_window(ed.scene().find_by_name("Body")->world_position(), x, y));
    ed.command(strprintf("wpstroke %d %d %d %d", x - 10, y, x + 10, y));
    ed.step_frame_headless();
    const std::vector<float> &after = ed.scene().find_by_name("Body")->mesh_filter()->mesh->vertex_groups[0].weights;
    size_t changed = 0;
    for (size_t i = 0; i < before.size() && i < after.size(); i++) changed += before[i] != after[i];
    std::printf("    a stroke from the window's Weight Paint changed %zu weights\n", changed);
    CHECK(changed > 0);
  });
  test("learn: the Rigging window, quality tier and small GPU lessons' Try it buttons do what they say", [] {
    /* Each new section's "! cmd:" actions, run as the Learn tab runs them (';'-separated console commands). */
    auto action = [](const std::string &label) {
      for (int i = 0; i < lesson_count(); i++) {
        const std::string body = lesson(i).body;
        const size_t at = body.find("| " + label);
        if (at == std::string::npos) continue;
        const size_t start = body.rfind("! cmd:", at);
        if (start == std::string::npos) continue;
        return body.substr(start + 6, at - start - 6);
      }
      return std::string();
    };
    auto run = [](Editor &ed, const std::string &cmds) {
      size_t s = 0;
      while (s <= cmds.size()) {
        const size_t e = cmds.find(';', s);
        std::string c = cmds.substr(s, e == std::string::npos ? std::string::npos : e - s);
        while (!c.empty() && c.front() == ' ') c.erase(c.begin());
        while (!c.empty() && c.back() == ' ') c.pop_back();
        if (!c.empty()) ed.command(c);
        if (e == std::string::npos) break;
        s = e + 1;
      }
    };
    Editor ed;
    ed.init_headless(1400, 900);
    const std::string rig = action("Make a humanoid rig and open the Rigging window");
    CHECK(!rig.empty());
    run(ed, rig);
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Humanoid") && ed.window_rect_for_test(WindowKind::Rigging).w > 0);
    const std::string low = action("Switch to the Low tier (watch the views soften slightly)");
    CHECK(!low.empty());
    run(ed, low);
    CHECK(ed.quality_tier() == Editor::TierLow);
    run(ed, action("Feel the minimum machine: 8 threads, Low"));
    CHECK(JobSystem::global().thread_count() <= 8);
    run(ed, action("Every thread again"));
    CHECK(JobSystem::global().thread_limit() == 0);
    const std::string gpu = action("Render on the GPU and the CPU together (Auto)");
    CHECK(gpu.find("device auto") != std::string::npos);
    run(ed, "engine path; device auto");
    CHECK(ed.scene().render.device == 2);
  });
  /* ------------------------------------------------------------------ round 75: many assets at once (task 0053) */
  test("assets: Ctrl and Shift click select several materials, Delete asks once and deletes them all as one undo step", [] {
    /* Earlier runs' MA..MD (and the "MA 1", "MB 2" ... that newmat makes beside them) out of the scratch project: they
     * pile up run after run and push MC and MD out of the window's view. */
    {
      const std::string dir = fs::join(scratch_project(), "Assets/Materials");
      for (const DirEntry &de : fs::list(dir))
        if (de.name.size() > 2 && de.name[0] == 'M' && de.name[1] >= 'A' && de.name[1] <= 'D' && (de.name[2] == '.' || de.name[2] == ' ') &&
            fs::extension(de.name) == ".mat")
          std::remove(fs::join(dir, de.name).c_str());
    }
    Editor ed;
    r50_open(ed);
    ed.record_buttons_for_test(true);
    for (const char *n : {"MA", "MB", "MC", "MD"}) ed.command(std::string("newmat ") + n);
    ed.command("select Cube");
    ed.command("assignmat Assets/Materials/MA.mat");  // a slot that uses one of them
    ed.command("window Materials");
    r34_steps(ed, 3);
    auto click = [&](const std::string &key, int mods) {
      Recti b;
      if (!ed.button_rect_for_test(key, b)) {
        std::printf("    no '%s'\n", key.c_str());
        return false;
      }
      const int x = b.x + b.w / 2, y = b.y + b.h / 2;
      platform::Event m, d, u;
      m.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, u.type = platform::EventType::MouseUp;
      m.x = d.x = u.x = x, m.y = d.y = u.y = y;
      m.mods = d.mods = u.mods = mods;
      ed.step_frame_headless({m});
      ed.step_frame_headless({d});
      ed.step_frame_headless({u});
      ed.step_frame_headless();
      return true;
    };
    CHECK(click("mat:MA", 0));
    CHECK(click("mat:MC", platform::MOD_CTRL));
    CHECK(ed.materials_selected_for_test() == 2);
    CHECK(click("mat:MD", platform::MOD_SHIFT));  // the range from the last click (MC) to MD
    CHECK(ed.materials_selected_for_test() == 2);
    CHECK(click("mat:MA", platform::MOD_CTRL));  // and MA again
    CHECK(ed.materials_selected_for_test() == 3);
    CHECK(click("mat:MB", platform::MOD_CTRL | platform::MOD_SHIFT));  // Ctrl+Shift adds the range from MA to MB
    for (const char *n : {"MA", "MB", "MC", "MD"}) CHECK(ed.material_is_selected_for_test(n));  // (other tests' materials may lie between)
    CHECK(click("mat:MB", platform::MOD_CTRL));  // MB out again; the range's others out by hand below
    CHECK(!ed.material_is_selected_for_test("MB"));
    CHECK(click("mat:MA", 0));  // back to exactly MA, MC, MD
    CHECK(click("mat:MC", platform::MOD_CTRL) && click("mat:MD", platform::MOD_CTRL));
    CHECK(ed.materials_selected_for_test() == 3);
    /* Delete over the window: one question for all three. */
    Recti wr = ed.window_rect_for_test(WindowKind::Materials);
    platform::Event mv, kd;
    mv.type = platform::EventType::MouseMove, mv.x = wr.x + wr.w / 2, mv.y = wr.y + wr.h / 3;
    kd.type = platform::EventType::KeyDown, kd.key = platform::KEY_DELETE, kd.x = mv.x, kd.y = mv.y;
    ed.step_frame_headless({mv});
    ed.step_frame_headless({kd});
    ed.step_frame_headless();
    CHECK(ed.material_delete_pending());
    for (const char *n : {"MA", "MC", "MD"}) CHECK(fs::exists(resolve_asset_path(std::string("Assets/Materials/") + n + ".mat")));  // only asked
    Recti b;
    CHECK(ed.button_rect_for_test("Delete All", b));
    r34_click(ed, b.x + b.w / 2, b.y + b.h / 2);
    r34_steps(ed, 3);
    int left = 0;
    for (const char *n : {"MA", "MB", "MC", "MD"}) left += fs::exists(resolve_asset_path(std::string("Assets/Materials/") + n + ".mat"));
    std::printf("    deleted three of four: %d material asset(s) left\n", left);
    CHECK(left == 1 && !ed.material_delete_pending());
    GameObject *cube = ed.scene().find_by_name("Cube");
    CHECK(cube && !cube->get<MeshRenderer>()->materials.empty() && cube->get<MeshRenderer>()->materials[0] == nullptr);  // its slot: the default material now
    ed.command("undo");  // one step for the slots of all three
    r34_steps(ed, 2);
    cube = ed.scene().find_by_name("Cube");
    CHECK(cube && !cube->get<MeshRenderer>()->materials.empty() && cube->get<MeshRenderer>()->materials[0] &&
          cube->get<MeshRenderer>()->materials[0]->name == "MA");
  });

  test("assets: the Textures window takes Ctrl+A over its thumbnails and deletes every texture shown after one question", [] {
    Editor ed;
    r50_open(ed);
    ed.record_buttons_for_test(true);
    std::vector<std::string> paths;
    for (const char *p : {"Bricks", "Noise", "Wood Floor"}) {
      ProceduralTexturePtr t = ed.new_texture_asset_for_test(p);
      CHECK(t != nullptr);
      if (t) paths.push_back(resolve_asset_path(t->asset_path));
    }
    ed.command("window Textures");
    r34_steps(ed, 3);
    Recti b;
    CHECK(ed.button_rect_for_test("tex:Bricks", b));
    r34_click(ed, b.x + b.w / 2, b.y + b.h / 2);
    platform::Event a;
    a.type = platform::EventType::KeyDown, a.key = platform::KEY_A, a.mods = platform::MOD_CTRL, a.x = b.x + b.w / 2, a.y = b.y + b.h / 2;
    ed.step_frame_headless({a});
    ed.step_frame_headless();
    const size_t n = ed.textures_selected_for_test();
    std::printf("    Ctrl+A: %zu textures selected\n", n);
    CHECK(n == ed.texture_count_shown_for_test());
    /* With a search, Ctrl+A takes only what shows. */
    ed.set_texture_search_for_test("brick");
    r34_steps(ed, 2);
    ed.step_frame_headless({a});
    ed.step_frame_headless();
    CHECK(ed.textures_selected_for_test() == ed.texture_count_shown_for_test() && ed.texture_count_shown_for_test() >= 1);
    ed.set_texture_search_for_test("");
    ed.command("texdelete Bricks, Noise");  // the console path: names separated by commas
    r34_steps(ed, 2);
    CHECK(paths.size() == 3 && !fs::exists(paths[0]) && !fs::exists(paths[1]) && fs::exists(paths[2]));
  });

  test("assets: the Project window's Ctrl+click selects several files and Delete asks once", [] {
    Editor ed;
    r50_open(ed);
    ed.record_buttons_for_test(true);
    for (const char *nm : {"PA", "PB"}) ed.command(std::string("newmat ") + nm);
    ed.command("window Project");
    r34_steps(ed, 3);
    ed.project_open_folder_for_test(fs::parent(resolve_asset_path("Assets/Materials/PA.mat")), "p");  // (the folder holds other tests' materials too)
    r34_steps(ed, 3);
    auto click = [&](const std::string &key, int mods) {
      Recti b;
      if (!ed.button_rect_for_test(key, b)) {
        std::printf("    no '%s'\n", key.c_str());
        return false;
      }
      platform::Event m, d, u;
      m.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, u.type = platform::EventType::MouseUp;
      m.x = d.x = u.x = b.x + b.w / 2, m.y = d.y = u.y = b.y + b.h / 2;
      m.mods = d.mods = u.mods = mods;
      ed.step_frame_headless({m});
      ed.step_frame_headless({d});
      ed.step_frame_headless({u});
      return true;
    };
    CHECK(click("file:PA.mat", 0));
    CHECK(click("file:PB.mat", platform::MOD_CTRL));
    CHECK(ed.project_selected_count_for_test() == 2);
    /* Delete with the mouse over the files: one question, then both go to the trash. */
    Recti pb;
    CHECK(ed.button_rect_for_test("file:PB.mat", pb));
    platform::Event kd;
    kd.type = platform::EventType::KeyDown, kd.key = platform::KEY_DELETE, kd.x = pb.x + pb.w / 2, kd.y = pb.y + pb.h / 2;
    ed.step_frame_headless({kd});
    ed.step_frame_headless();
    Recti all;
    CHECK(ed.button_rect_for_test("Delete All", all));
    r34_click(ed, all.x + all.w / 2, all.y + all.h / 2);
    r34_steps(ed, 2);
    CHECK(!fs::exists(resolve_asset_path("Assets/Materials/PA.mat")) && !fs::exists(resolve_asset_path("Assets/Materials/PB.mat")));
  });
  /* ------------------------------------------------------------------ round 76: curve and lattice points by keys (task 0054) */
  test("points: Extrude grows a curve from its end, Ctrl+R cuts a segment where the mouse is, Alt+M merges, Delete keeps two, Alt+C closes", [] {
    Editor ed;
    r34_open(ed);
    ed.command("create Curve: Path");
    GameObject *g = ed.scene().find_by_name("Path");
    CHECK(g && g->curve());
    if (!g || !g->curve()) return;
    g->set_world_position({0, 0.5f, 3.0f});
    ed.command("select Path");
    ed.mark_changed_for_test("R76 setup");
    r34_steps(ed, 3);
    const Recti view = ed.scene_view_rect();
    auto key = [&](int k, int mods, int mx = -1, int my = -1) {
      platform::Event m, d, u;
      m.type = platform::EventType::MouseMove, d.type = platform::EventType::KeyDown, u.type = platform::EventType::KeyUp;
      m.x = d.x = u.x = mx >= 0 ? mx : view.x + view.w / 2;
      m.y = d.y = u.y = my >= 0 ? my : view.y + view.h / 2;
      d.key = u.key = k;
      d.mods = u.mods = mods;
      ed.step_frame_headless({m});
      ed.step_frame_headless({d, u});
      ed.step_frame_headless();
    };
    Curve &c = *g->curve();
    const int n0 = (int)c.points.size();
    /* Extrude (Unity's Ctrl+E) on the last point: one beyond it, in the curve's direction, selected. */
    ed.command(strprintf("curve select Path %d", n0 - 1));
    const Vec3 last = c.points.back().position, prev = c.points[(size_t)n0 - 2].position;
    key(platform::KEY_E, platform::MOD_CTRL);
    CHECK((int)g->curve()->points.size() == n0 + 1);
    CHECK(length(g->curve()->points.back().position - (last + (last - prev))) < 1e-5f);
    CHECK(ed.points_selected_for_test() == std::vector<int>{n0});
    ed.command("undo");  // one step
    r34_steps(ed, 2);
    g = ed.scene().find_by_name("Path");
    CHECK(g && (int)g->curve()->points.size() == n0);
    /* Ctrl+R over the middle of the first segment: a point on the curve's own path there. */
    const CurvePath &path = g->curve()->local_path();
    const Vec3 mid_local = path.pos[path.pos.size() / (size_t)(2 * std::max(1, n0 - 1))];
    int x = 0, y = 0;
    CHECK(ed.project_to_window(g->world_matrix().point(mid_local), x, y));
    key(platform::KEY_R, platform::MOD_CTRL, x, y);
    CHECK((int)g->curve()->points.size() == n0 + 1);
    float off = 1e30f;
    for (const Vec3 &p : path.pos) off = std::min(off, length(g->curve()->points[1].position - p));
    std::printf("    Ctrl+R: the new point %.4f from the old path (length %.3f)\n", off, path.total());
    CHECK(off < 0.02f * path.total());
    /* Merge at Center (Unity's Alt+M) of points 0 and 1: one at their middle. */
    const Vec3 p0 = g->curve()->points[0].position, p1 = g->curve()->points[1].position;
    ed.command("curve select Path 0 1");
    key(platform::KEY_M, platform::MOD_ALT);
    CHECK((int)g->curve()->points.size() == n0 && length(g->curve()->points[0].position - (p0 + p1) * 0.5f) < 1e-5f);
    /* Delete keeps two points. */
    std::string all = "curve select Path";
    for (int i = 0; i < (int)g->curve()->points.size(); i++) all += strprintf(" %d", i);
    ed.command(all);
    key(platform::KEY_DELETE, 0);
    CHECK(g->curve()->points.size() == (size_t)n0 && ed.scene().find_by_name("Path"));  // refused: the curve and its points stay
    ed.command("curve select Path 0");
    key(platform::KEY_DELETE, 0);
    CHECK((int)g->curve()->points.size() == n0 - 1);
    /* Alt+C toggles Closed. */
    const bool closed = g->curve()->closed;
    key(platform::KEY_C, platform::MOD_ALT);
    CHECK(g->curve()->closed != closed);
  });

  test("points: in Blender's keymap E extrudes the curve's first point backwards", [] {
    Editor ed;
    r34_open(ed);
    ed.command("keymap Blender");
    ed.command("create Curve: Path");
    GameObject *g = ed.scene().find_by_name("Path");
    if (!g || !g->curve()) return;
    g->set_world_position({0, 0.5f, 3.0f});
    ed.command("select Path");
    ed.mark_changed_for_test("R76 setup");
    r34_steps(ed, 3);
    const Vec3 a = g->curve()->points[0].position, b = g->curve()->points[1].position;
    const size_t n0 = g->curve()->points.size();
    ed.command("curve select Path 0");
    const Recti view = ed.scene_view_rect();
    platform::Event m, d, u;
    m.type = platform::EventType::MouseMove, d.type = platform::EventType::KeyDown, u.type = platform::EventType::KeyUp;
    m.x = d.x = u.x = view.x + view.w / 2, m.y = d.y = u.y = view.y + view.h / 2;
    d.key = u.key = platform::KEY_E;
    ed.step_frame_headless({m});
    ed.step_frame_headless({d, u});
    ed.step_frame_headless();
    CHECK(g->curve()->points.size() == n0 + 1 && length(g->curve()->points[0].position - (a + (a - b))) < 1e-5f);
  });

  test("points: Ctrl+R over a lattice's edge adds a row keeping the shape; Delete with a whole row selected removes one", [] {
    Editor ed;
    r34_open(ed);
    ed.command("create Lattice");
    GameObject *g = ed.scene().find_by_name("Lattice");
    CHECK(g && g->get<Lattice>());
    if (!g || !g->get<Lattice>()) return;
    g->set_world_position({0, 0.5f, 3.0f});
    g->set_local_scale({2, 2, 2});
    Lattice &l = *g->get<Lattice>();
    l.interpolation = 0;  // Linear: the shape is kept exactly
    l.set_control_point(7, l.control_point(7) + Vec3(0.2f, 0.1f, 0.0f));
    ed.command("select Lattice");
    ed.mark_changed_for_test("R76 lattice");
    r34_steps(ed, 3);
    std::vector<Vec3> probes;
    for (int i = 0; i < 27; i++) probes.push_back(Vec3((i % 3) * 0.5f - 0.5f, ((i / 3) % 3) * 0.5f - 0.5f, (i / 9) * 0.5f - 0.5f));
    std::vector<Vec3> before;
    for (const Vec3 &q : probes) before.push_back(g->get<Lattice>()->displacement(q));
    /* The mouse on the U edge between points 0 and 1. */
    int x0, y0, x1, y1;
    CHECK(ed.project_to_window(g->world_matrix().point(l.control_point(0)), x0, y0) && ed.project_to_window(g->world_matrix().point(l.control_point(1)), x1, y1));
    const Recti view = ed.scene_view_rect();
    (void)view;
    platform::Event m, d, u;
    m.type = platform::EventType::MouseMove, d.type = platform::EventType::KeyDown, u.type = platform::EventType::KeyUp;
    m.x = d.x = u.x = (x0 + x1) / 2, m.y = d.y = u.y = (y0 + y1) / 2;
    d.key = u.key = platform::KEY_R;
    d.mods = u.mods = platform::MOD_CTRL;
    ed.step_frame_headless({m});
    ed.step_frame_headless({d, u});
    ed.step_frame_headless();
    const Lattice &l2 = *ed.scene().find_by_name("Lattice")->get<Lattice>();
    CHECK(l2.points_u == 3 && l2.points_v == 2 && l2.points_w == 2);
    float worst = 0.0f;
    for (size_t i = 0; i < probes.size(); i++) worst = std::max(worst, length(l2.displacement(probes[i]) - before[i]));
    std::printf("    a row added along U: the deformation moved by at most %g\n", worst);
    CHECK(worst < 1e-4f);
    /* Delete with the whole first U row selected (u index 0): back to two along U. */
    std::string sel = "points select Lattice";
    for (int i = 0; i < l2.size(); i++)
      if (i % l2.points_u == 0) sel += strprintf(" %d", i);
    ed.command(sel);
    d.key = u.key = platform::KEY_DELETE;
    d.mods = u.mods = 0;
    ed.step_frame_headless({m});
    ed.step_frame_headless({d, u});
    ed.step_frame_headless();
    GameObject *g3 = ed.scene().find_by_name("Lattice");
    CHECK(g3 && g3->get<Lattice>()->points_u == 2);
    ed.command("undo");
    r34_steps(ed, 2);
    CHECK(ed.scene().find_by_name("Lattice")->get<Lattice>()->points_u == 3);
  });
  test("points: Ctrl+R on a Poly curve's segment puts the point where the mouse is along it, never on a corner; a merge of bad indices is refused", [] {
    Editor ed;
    r34_open(ed);
    ed.command("create Curve: Path");
    GameObject *g = ed.scene().find_by_name("Path");
    if (!g || !g->curve()) return;
    g->curve()->type = 2;  // Poly: one sample per segment
    g->set_world_position({0, 0.5f, 3.0f});
    ed.command("select Path");
    ed.mark_changed_for_test("R76 poly");
    r34_steps(ed, 3);
    const Vec3 a = g->curve()->points[0].position, b = g->curve()->points[1].position;
    const Vec3 at = a + (b - a) * 0.3f;  // 30 % along the first segment
    int x = 0, y = 0;
    CHECK(ed.project_to_window(g->world_matrix().point(at), x, y));
    platform::Event m, d, u;
    m.type = platform::EventType::MouseMove, d.type = platform::EventType::KeyDown, u.type = platform::EventType::KeyUp;
    m.x = d.x = u.x = x, m.y = d.y = u.y = y;
    d.key = u.key = platform::KEY_R;
    d.mods = u.mods = platform::MOD_CTRL;
    ed.step_frame_headless({m});
    ed.step_frame_headless({d, u});
    ed.step_frame_headless();
    const Vec3 p = g->curve()->points[1].position;
    std::printf("    Poly Ctrl+R at 30 %%: the new point %.3f from where the mouse was, %.3f from the nearest corner\n", length(p - at),
                std::min(length(p - a), length(p - b)));
    CHECK(length(p - at) < 0.05f * length(b - a) && std::min(length(p - a), length(p - b)) > 0.1f * length(b - a));
    const size_t n = g->curve()->points.size();
    ed.command("points merge Path 0 99");  // one point really there: nothing to merge, no crash
    ed.command("points merge Path -1 0");
    CHECK(g->curve()->points.size() == n);
  });
  /* ------------------------------------------------------------------ round 77: layouts for each stage (task 0055) */
  test("layouts: each stage's layout opens its windows and shows its tools; Show All Tools brings back the rest", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    ed.command("layout UV Unwrapping");
    ed.step_frame_headless();
    CHECK(ed.workspace_name() == "UV Unwrapping" && ed.window_rect_for_test(WindowKind::UVEditor).w > 0 && ed.window_rect_for_test(WindowKind::Scene).w > 0);
    CHECK(ed.shows(Editor::FocusUV) && ed.shows(Editor::FocusEdit) && !ed.shows(Editor::FocusRig));
    ed.command("layout Texturing & Materials");
    ed.step_frame_headless();
    CHECK(ed.window_rect_for_test(WindowKind::Materials).w > 0 && ed.window_rect_for_test(WindowKind::Textures).w > 0);
    CHECK(ed.shows(Editor::FocusMaterial) && !ed.shows(Editor::FocusEdit));
    ed.command("layout Rigging");
    ed.step_frame_headless();
    CHECK(ed.window_rect_for_test(WindowKind::Rigging).w > 0 && ed.shows(Editor::FocusRig));
    ed.command("layout Modeling & Topology");
    ed.step_frame_headless();
    CHECK(ed.shows(Editor::FocusEdit) && ed.shows(Editor::FocusCheck) && !ed.shows(Editor::FocusMaterial));
    /* Blocking Out's Modeling Tools window hides the other stages' sections and says how to get them back. */
    ed.command("layout Blocking Out");
    ed.step_frame_headless();
    ed.step_frame_headless();
    Recti b;
    bool found = false;
    for (const std::string &l : ed.button_labels_for_test())
      if (l.find("more for other stages: Show All Tools") != std::string::npos && ed.button_rect_for_test(l, b)) found = true;
    CHECK(found && !ed.shows(Editor::FocusEdit));
    if (found) {
      r34_click(ed, b.x + b.w / 2, b.y + b.h / 2);
      ed.step_frame_headless();
      CHECK(ed.show_all_tools() && ed.shows(Editor::FocusEdit));
    }
    ed.command("alltools off");
    CHECK(!ed.shows(Editor::FocusEdit));
    /* The console reaches what a layout hides: a Light while texturing. */
    ed.command("layout Texturing & Materials");
    CHECK(!ed.shows(Editor::FocusLight));
    ed.command("create Point Light");
    CHECK(ed.scene().find_by_name("Point Light") != nullptr);
    /* Default shows everything, as before. */
    ed.command("layout Default");
    CHECK(ed.shows(Editor::FocusRig) && ed.shows(Editor::FocusEdit) && ed.shows(Editor::FocusMaterial));
  });

  test("layouts: Save Layout keeps the arrangement and the focus under a name; Delete Layout removes it; built-in names are refused", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("layout Rigging");
    ed.command("window Lighting");
    ed.step_frame_headless();
    ed.command("layout save My Rig Stage");
    const std::vector<std::string> names = ed.workspace_names();
    CHECK(std::find(names.begin(), names.end(), "My Rig Stage") != names.end());
    ed.command("layout Default");
    ed.step_frame_headless();
    ed.command("layout My Rig Stage");
    ed.step_frame_headless();
    CHECK(ed.workspace_name() == "My Rig Stage" && ed.window_rect_for_test(WindowKind::Lighting).w > 0 && ed.shows(Editor::FocusRig) &&
          !ed.shows(Editor::FocusEdit));
    ed.command("layout save Default");  // a built-in's name: refused
    int defaults = 0;
    for (const std::string &n : ed.workspace_names()) defaults += n == "Default";
    CHECK(defaults == 1);
    ed.command("layout delete My Rig Stage");
    const std::vector<std::string> after = ed.workspace_names();
    CHECK(std::find(after.begin(), after.end(), "My Rig Stage") == after.end());
  });

  test("layouts: a Reference Image is an unlit plane the image's shape, facing the view asked for, out of renders and shadows", [] {
    const std::string png = fs::join(test_dir(), "r77_ref.png");
    std::vector<uint32_t> px((size_t)200 * 100, 0xFF808080u);
    CHECK(write_png(png, px.data(), 200, 100, 200));
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("refimage " + png + " top");
    GameObject *g = ed.selected_object();
    CHECK(g && g->name.rfind("Reference r77_ref", 0) == 0);
    if (!g) return;
    const MeshRenderer *mr = g->get<MeshRenderer>();
    CHECK(mr && !mr->show_in_renders && !mr->cast_shadows && mr->materials.size() == 1 && mr->materials[0]->unlit);
    CHECK(std::fabs(g->local().scale.x - 2.0f) < 1e-5f && std::fabs(g->local().scale.y - 1.0f) < 1e-5f);  // 2:1
    const Vec3 facing = normalize(g->world_matrix().dir(Vec3(0, 0, -1)));  // the quad faces -Z before turning
    std::printf("    top view: the image faces (%.2f, %.2f, %.2f)\n", facing.x, facing.y, facing.z);
    CHECK(facing.y > 0.999f);
    ed.command("refimage " + png + " side");
    GameObject *s = ed.selected_object();
    CHECK(s && s != g && normalize(s->world_matrix().dir(Vec3(0, 0, -1))).x > 0.999f);
  });
  test("layouts: a lesson's layout button arranges the windows too, and your own layouts survive a restart (preferences)", [] {
    /* The lesson's "Use the UV Unwrapping layout" goes through dock_reset by name: the UV Editor opens beside the Scene. */
    {
      Editor ed;
      ed.init_headless(1400, 900);
      ed.command("lesson 1");
      ed.step_frame_headless();
      ed.dock_reset_for_test("UV Unwrapping");
      ed.step_frame_headless();
      CHECK(ed.workspace_name() == "UV Unwrapping" && ed.window_rect_for_test(WindowKind::UVEditor).w > 0 && ed.shows(Editor::FocusUV));
    }
    const std::string prefs = fs::join(test_dir(), "r77_prefs.txt");
    std::error_code ec;
    std::filesystem::remove(std::filesystem::u8path(prefs), ec);
    {
      Editor ed;
      ed.init_headless(1200, 800);
      ed.prefs_for_test(prefs);
      ed.command("layout Lighting & Rendering");
      ed.command("layout save Lights; and = Stuff");  // separators in a name are dropped, not saved broken
      ed.command("layout Rigging");
      ed.save_prefs_for_test();
    }
    {
      Editor ed;
      ed.init_headless(1200, 800);
      ed.prefs_for_test(prefs);
      ed.load_prefs_for_test();
      ed.step_frame_headless();
      CHECK(ed.workspace_name() == "Rigging" && ed.shows(Editor::FocusRig) && !ed.shows(Editor::FocusEdit));
      std::string mine;
      for (const std::string &n : ed.workspace_names())
        if (n.rfind("Lights", 0) == 0) mine = n;
      std::printf("    restored: layout '%s', and yours '%s'\n", ed.workspace_name().c_str(), mine.c_str());
      CHECK(!mine.empty() && mine.find(';') == std::string::npos && mine.find('=') == std::string::npos);
      ed.command("layout " + mine);
      ed.step_frame_headless();
      CHECK(ed.window_rect_for_test(WindowKind::Lighting).w > 0 && ed.shows(Editor::FocusLight));
    }
  });
  /* ---------------------------------------------------------------- round 78: bind poses (task 0056) */
  test("bind poses: a glTF and an FBX saved with the forearm bent import bent like Blender shows them, and Reset Pose gives the bound shape", [] {
    /* Blender's own posed tube (make_rig_posed.py), in glTF's axes: Blendity mirrors X. */
    std::vector<Vec3> blender;
    {
      std::ifstream f("tests/fixtures/rig_tube_posed_verts.txt");
      float x, y, z;
      while (f >> x >> y >> z) blender.push_back({-x, y, z});
    }
    CHECK(blender.size() == 132);
    /* The farthest any point of one set is from the other set (both ways). */
    auto apart = [](const std::vector<Vec3> &a, const std::vector<Vec3> &b) {
      float worst = 0.0f;
      for (int pass = 0; pass < 2; pass++) {
        const std::vector<Vec3> &p = pass ? b : a, &q = pass ? a : b;
        for (const Vec3 &v : p) {
          float best = 1e30f;
          for (const Vec3 &w : q) best = std::min(best, length(v - w));
          worst = std::max(worst, best);
        }
      }
      return worst;
    };
    for (const char *file : {"tests/fixtures/rig_tube_posed.glb", "tests/fixtures/rig_tube_posed.fbx"}) {
      ImportResult r;
      CHECK(import_model(file, r));
      Editor ed;
      ed.init_headless(800, 600);
      GameObject *root = instantiate_import(ed.scene(), r, "Posed Import", nullptr);
      GameObject *upper = ed.scene().find_by_name("Upper"), *tube = ed.scene().find_by_name("Tube");
      CHECK(root && upper && upper->get<Bone>() && tube && tube->get<SkinModifier>());
      if (!root || !upper || !upper->get<Bone>() || !tube || !tube->get<SkinModifier>()) continue;
      const Bone &ub = *upper->get<Bone>();
      /* The bones keep the file's pose; their rest is the bind pose: 60 degrees apart. */
      const Quat a = ub.rest_rotation, b = upper->local().rotation;
      const float bent = 2.0f * std::acos(std::min(1.0f, std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w)));
      const Mat4 &tw = tube->world_matrix();
      std::vector<Vec3> posed;
      for (const Vec3 &p : tube->evaluated_mesh()->positions) posed.push_back(tw.point(p));
      const float off = apart(posed, blender);
      std::printf("    %s: Upper posed %.2f degrees from its rest; %zu vertices, at most %.2g from Blender's posed mesh\n", file, bent * 57.29578f, posed.size(),
                  off);
      CHECK(std::fabs(bent * 57.29578f - 60.0f) < 0.1f);
      CHECK(off < 1e-3f * 2.0f);  // 1e-3 of the tube's size (2 m)
      /* Reset Pose: back to the file's vertices (the shape it was bound in), and Upper straight above Lower again. */
      ed.command("armature reset Upper");
      const Mesh &m = *tube->mesh_filter()->mesh;
      const Mesh *e = tube->evaluated_mesh();
      float rest = 0.0f;
      for (size_t i = 0; i < m.vert_count(); i++) rest = std::max(rest, length(tw.point(e->positions[i]) - tw.point(m.positions[i])));
      const Vec3 tip = upper->world_matrix().point(Vec3(0.0f));
      std::printf("    after Reset Pose: moved by %.2g from the file's mesh; Upper's head at (%.3f, %.3f, %.3f)\n", rest, tip.x, tip.y, tip.z);
      CHECK(rest < 1e-3f);
      CHECK(length(tip - Vec3(0.0f, 1.0f, 0.0f)) < 1e-3f);
    }
  });

  test("bind poses: a rig saved at rest imports as before (each bone's rest is where the file puts it)", [] {
    for (const char *file : {"tests/fixtures/rig_tube.glb", "tests/fixtures/rig_tube.fbx"}) {
      ImportResult r;
      CHECK(import_model(file, r));
      int binds = 0;
      for (const ImportedNode &n : r.nodes) binds += n.has_bind;
      Scene s;
      instantiate_import(s, r, "Rest Import", nullptr);
      float worst = 0.0f;
      int bones = 0;
      for (const char *name : {"Lower", "Upper"}) {
        const GameObject *g = s.find_by_name(name);
        const Bone *b = g ? g->get<Bone>() : nullptr;
        CHECK(b);
        if (!b) continue;
        bones++;
        worst = std::max(worst, length(b->rest_position - g->local().position) / std::max(1.0f, length(g->local().position)));
        const Quat q = b->rest_rotation, l = g->local().rotation;
        worst = std::max(worst, 1.0f - std::fabs(q.x * l.x + q.y * l.y + q.z * l.z + q.w * l.w));
      }
      std::printf("    %s: %d bones with a bind pose; rest differs from the saved transform by %.2g\n", file, binds, worst);
      CHECK(bones == 2 && binds >= 2 && worst == 0.0f);  // exactly: a bind equal to the saved transform keeps it bit for bit
    }
  });

  test("bind poses: a bind that can't be used (under a parent scaled to 0, or broken) leaves the bone resting where the file puts it", [] {
    ImportResult r;
    ImportedNode hidden, bone, mesh;
    hidden.name = "Hidden";
    hidden.scale = Vec3(0.0f);  // hide-by-scale: its place has no inverse
    bone.name = "Joint";
    bone.parent = 0;
    bone.position = {0.0f, 1.0f, 0.0f};
    bone.is_bone = true;
    bone.has_bind = true;
    bone.bind_world = Mat4::translate({3.0f, 4.0f, 5.0f});
    mesh.name = "Body";
    r.nodes = {hidden, bone, mesh};
    Scene s;
    instantiate_import(s, r, "Broken Bind", nullptr);
    const GameObject *g = s.find_by_name("Joint");
    const Bone *b = g ? g->get<Bone>() : nullptr;
    CHECK(b && length(b->rest_position - Vec3(0.0f, 1.0f, 0.0f)) < 1e-6f);
    /* A non-finite bind is the same. */
    r.nodes[0].scale = Vec3(1.0f);
    r.nodes[1].bind_world.m[12] = std::numeric_limits<float>::quiet_NaN();
    Scene s2;
    instantiate_import(s2, r, "Broken Bind", nullptr);
    g = s2.find_by_name("Joint");
    b = g ? g->get<Bone>() : nullptr;
    CHECK(b && length(b->rest_position - Vec3(0.0f, 1.0f, 0.0f)) < 1e-6f);
  });
  test("layouts: clicking the Layout dropdown opens its list (it crashed: the list outlived its names) and picking a row applies it", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    ed.step_frame_headless();
    const Recti r = ed.combo_rect_for_test("layout_combo");
    CHECK(r.w > 0 && r.h > 0);
    if (r.w <= 0) return;
    auto click = [&](int x, int y) {
      platform::Event m, d, u;
      m.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, u.type = platform::EventType::MouseUp;
      m.x = d.x = u.x = x, m.y = d.y = u.y = y;
      ed.step_frame_headless({m});
      ed.step_frame_headless({d});
      ed.step_frame_headless({u});
      ed.step_frame_headless();
    };
    /* Open it from a custom arrangement too (its names list then grows a "Custom" row each frame). */
    for (const char *start : {"Default", "custom"}) {
      if (std::string(start) == "custom") ed.command("layout 0,1,2|3,4");
      else ed.command("layout Default");
      ed.step_frame_headless();
      click(r.x + r.w / 2, r.y + r.h / 2);
      for (int i = 0; i < 3; i++) ed.step_frame_headless();  // the list draws, frame after frame
      Recti row;
      const bool listed = ed.button_rect_for_test("menu:UV Unwrapping", row);
      std::printf("    from %s: list open %d, popups %zu\n", start, (int)listed, ed.popup_count_for_test());
      CHECK(listed && ed.popup_count_for_test() == 1);
      if (!listed) continue;
      click(row.x + row.w / 2, row.y + row.h / 2);
      CHECK(ed.workspace_name() == "UV Unwrapping" && ed.popup_count_for_test() == 0);
    }
  });
  test("object fields: dragging an object from the Hierarchy onto an object field (a Boolean's Object) fills it in (Unity's object field) and keeps the Inspector where it was", [] {
    Editor ed;
    r34_open(ed);
    ed.record_buttons_for_test(true);
    ed.command("select Cube");
    ed.command("component BooleanModifier");
    r34_steps(ed, 3);
    auto at = [](platform::EventType t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    using ET = platform::EventType;
    /* Press on the Cylinder's row, drag sideways into the Inspector, let go over the field. */
    auto drag_onto = [&](const std::string &object, const std::string &field) {
      int hx = 0, hy = 0;
      Recti f;
      if (!ed.hierarchy_row_for_test(object, hx, hy) || !r509_scroll_to(ed, WindowKind::Inspector, "field:" + field, f)) {  // (scrolled to: round 509)
        std::printf("    no row '%s' or field '%s'\n", object.c_str(), field.c_str());
        return false;
      }
      const int fx = f.x + f.w / 2, fy = f.y + f.h / 2;
      ed.step_frame_headless({at(ET::MouseMove, hx, hy)});
      ed.step_frame_headless({at(ET::MouseDown, hx, hy)});
      for (int k = 1; k <= 4; k++) ed.step_frame_headless({at(ET::MouseMove, hx + (fx - hx) * k / 4, hy + (fy - hy) * k / 4)});
      ed.step_frame_headless({at(ET::MouseUp, fx, fy)});
      ed.step_frame_headless();
      return true;
    };
    GameObject *cube = ed.scene().find_by_name("Cube");
    CHECK(cube && cube->get<BooleanModifier>());
    if (!cube || !cube->get<BooleanModifier>()) return;
    CHECK(drag_onto("Cylinder", "Object"));
    std::printf("    Boolean's Object: '%s'; still showing Cube: %d\n", cube->get<BooleanModifier>()->object.c_str(),
                (int)(ed.active_object_for_test() == cube));
    CHECK(cube->get<BooleanModifier>()->object == "Cylinder");
    CHECK(ed.active_object_for_test() == cube);  // the drag didn't select the Cylinder (the Inspector stays on the Cube)
    ed.command("undo");
    r34_steps(ed, 2);
    cube = ed.scene().find_by_name("Cube");
    CHECK(cube && cube->get<BooleanModifier>() && cube->get<BooleanModifier>()->object.empty());  // one undo step
    /* A plain click on a row still selects it. */
    int hx = 0, hy = 0;
    CHECK(ed.hierarchy_row_for_test("Cylinder", hx, hy));
    ed.step_frame_headless({at(ET::MouseMove, hx, hy)});
    ed.step_frame_headless({at(ET::MouseDown, hx, hy)});
    ed.step_frame_headless({at(ET::MouseUp, hx, hy)});
    ed.step_frame_headless();
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "Cylinder");
  });
  test("object fields: a wobbly click still selects, a row dropped in the Scene view ends up selected, and a drag ends with the button", [] {
    Editor ed;
    r34_open(ed);
    ed.record_buttons_for_test(true);
    ed.command("select Cube");
    r34_steps(ed, 2);
    auto at = [](platform::EventType t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    using ET = platform::EventType;
    int hx = 0, hy = 0;
    CHECK(ed.hierarchy_row_for_test("Cylinder", hx, hy));
    /* A click that slides 8 pixels sideways on the same row: a drag that went nowhere, still a selection. */
    ed.step_frame_headless({at(ET::MouseMove, hx, hy)});
    ed.step_frame_headless({at(ET::MouseDown, hx, hy)});
    ed.step_frame_headless({at(ET::MouseMove, hx + 8, hy)});
    ed.step_frame_headless({at(ET::MouseUp, hx + 8, hy)});
    ed.step_frame_headless();
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "Cylinder");
    /* Back to the Cube; drag the (unselected) Cylinder into the Scene view: it lands there and is selected. */
    ed.command("select Cube");
    r34_steps(ed, 2);
    int sx = 0, sy = 0;
    CHECK(ed.project_to_window(Vec3(2.0f, 0.0f, 2.0f), sx, sy));
    CHECK(ed.hierarchy_row_for_test("Cylinder", hx, hy));
    ed.step_frame_headless({at(ET::MouseMove, hx, hy)});
    ed.step_frame_headless({at(ET::MouseDown, hx, hy)});
    for (int k = 1; k <= 4; k++) ed.step_frame_headless({at(ET::MouseMove, hx + (sx - hx) * k / 4, hy + (sy - hy) * k / 4)});
    ed.step_frame_headless({at(ET::MouseUp, sx, sy)});
    /* The very next frame presses again (no idle frame between): the old drag must not still be live. */
    ed.step_frame_headless({at(ET::MouseDown, sx, sy)});
    CHECK(ed.hierarchy_drag_object() == nullptr);
    ed.step_frame_headless({at(ET::MouseUp, sx, sy)});
    ed.step_frame_headless();
    std::printf("    after the Scene-view drop: active '%s'\n", ed.active_object_for_test() ? ed.active_object_for_test()->name.c_str() : "-");
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "Cylinder");
  });
  test("assets: `matdelete` takes comma-separated names with spaces, skips unknown ones, and split_list trims and drops empty parts", [] {
    const std::vector<std::string> parts = split_list("  Wood Floor , Bricks,, ,Tiles  ", ',');
    CHECK(parts.size() == 3 && parts[0] == "Wood Floor" && parts[1] == "Bricks" && parts[2] == "Tiles");
    CHECK(split_list("", ',').empty() && split_list(" , ", ',').empty());
    /* Earlier runs' copies out of the scratch project (newmat would name the new ones "R80 Oak 1"...). */
    for (const char *f : {"R80 Oak.mat", "R80Pine.mat"}) std::remove(resolve_asset_path(std::string("Assets/Materials/") + f).c_str());
    Editor ed;
    ed.init_headless(1000, 700);
    ed.command("newmat R80 Oak");
    ed.command("newmat R80Pine");
    CHECK(fs::exists(resolve_asset_path("Assets/Materials/R80 Oak.mat")) && fs::exists(resolve_asset_path("Assets/Materials/R80Pine.mat")));
    ed.command("matdelete R80 Oak, No Such Material, R80Pine");
    CHECK(!fs::exists(resolve_asset_path("Assets/Materials/R80 Oak.mat")) && !fs::exists(resolve_asset_path("Assets/Materials/R80Pine.mat")));
  });
  test("assets: a list's multi-selection - Ctrl+Shift with the last click gone starts a range, sync drops hidden ones, Ctrl+A returns the last", [] {
    const std::vector<std::string> shown{"A", "B", "C", "D"};
    MultiSelect<std::string> s;
    s.click(shown, 1, false, false);  // B
    s.click(shown, 3, false, true);   // Shift: B..D
    CHECK(s.items.size() == 3 && s.has("B") && s.has("C") && s.has("D") && s.anchor == "B");
    s.click(shown, 0, true, false);  // Ctrl: + A, the anchor moves to A
    CHECK(s.items.size() == 4 && s.anchor == "A");
    /* The anchor scrolled out of a narrower list: Ctrl+Shift starts the range at the click, keeping the rest. */
    const std::vector<std::string> narrow{"C", "D"};
    s.only("B");
    s.anchor = "Z";
    s.click(narrow, 1, true, true);
    CHECK(s.has("B") && s.has("D") && s.anchor == "D");
    /* sync: hidden ones drop; the edited one joins when shown; nothing edited, nothing selected. */
    s.items = {"A", "C"};
    s.sync(narrow, "D");
    CHECK(s.items.size() == 1 && s.items[0] == "D");
    s.items = {"C"};
    s.sync(narrow, "C");
    CHECK(s.items.size() == 1 && s.items[0] == "C");
    s.sync(narrow, "");
    CHECK(s.items.empty());
    const std::string *last = s.select_all(shown);
    CHECK(last && *last == "D" && s.items.size() == 4);
    CHECK(s.select_all({}) == nullptr);
  });
  /* ---------------------------------------------------------------- round 81: inpainted skin weights (task 0057) */
}

static void tests_round81() {
  test("skin weights: the cotangent Laplacian is symmetric with rows summing to 0, and the Voronoi masses add up to the surface's area", [] {
    Mesh m;
    r81_tube(m, {0, 0, 0}, {0, 2, 0}, 0.5f, 8, 16);
    std::vector<std::vector<std::pair<uint32_t, double>>> K;
    std::vector<double> mass;
    skinweights::cotangent_laplacian(m, K, mass);
    double worst_sum = 0.0, worst_sym = 0.0, total = 0.0;
    for (size_t i = 0; i < K.size(); i++) {
      double s = 0.0;
      for (const auto &[j, w] : K[i]) {
        s += w;
        double back = 0.0;
        for (const auto &[k, w2] : K[j])
          if (k == i) back = w2;
        worst_sym = std::max(worst_sym, std::fabs(w - back));
      }
      worst_sum = std::max(worst_sum, std::fabs(s));
      total += mass[i];
    }
    double area = 0.0;  // the quads' area, as two triangles each
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t *q = m.face_verts(f);
      const Vec3 a = m.positions[q[0]], b = m.positions[q[1]], c = m.positions[q[2]], d = m.positions[q[3]];
      area += 0.5 * (length(cross(b - a, c - a)) + length(cross(c - a, d - a)));
    }
    std::printf("    rows sum to within %.2g, symmetric within %.2g; mass %.5f against area %.5f\n", worst_sum, worst_sym, total, area);
    CHECK(worst_sum < 1e-9 && worst_sym < 1e-9);
    CHECK(std::fabs(total - area) < 1e-4 * area);
  });

  test("skin weights: inpainting between two known ends of a tube gives weights in [0, 1] summing to 1, changing smoothly along it", [] {
    Mesh m;
    r81_tube(m, {0, 0, 0}, {0, 2, 0}, 0.2f, 20, 12);
    const size_t n = m.vert_count();
    std::vector<uint8_t> known(n, 0);
    std::vector<std::vector<float>> w(2, std::vector<float>(n, 0.0f));
    for (size_t v = 0; v < n; v++) {
      const float y = m.positions[v].y;
      if (y < 0.5f) known[v] = 1, w[0][v] = 1.0f;
      if (y > 1.5f) known[v] = 1, w[1][v] = 1.0f;
    }
    InpaintReport rep;
    std::string err;
    CHECK(skinweights::inpaint(m, known, w, true, InpaintOptions{}, &rep, &err));
    m.vertex_groups = {{"Low", w[0]}, {"High", w[1]}};
    float jump = 0.0f, prev = 1.0f;
    bool falling = true;
    for (int r = 0; r <= 20; r++) {  // one vertex per ring, bottom to top
      const float x = w[0][(size_t)r * 12];
      falling = falling && x <= prev + 1e-4f;
      if (r) jump = std::max(jump, std::fabs(x - prev));
      prev = x;
    }
    std::printf("    %zu inpainted by %s in %.1f ms; partition error %.2g, the largest step between rings %.3f\n", rep.inpainted, rep.solver, rep.ms,
                r81_partition_error(m), jump);
    CHECK(rep.inpainted > 0 && r81_partition_error(m) < 1e-4f);
    CHECK(falling && jump < 0.2f);
  });

  test("skin weights: transferring a body's weights onto a copy of itself gives back the same weights", [] {
    Mesh body;
    r81_tube(body, {0, 0, 0}, {0, 2, 0}, 0.3f, 16, 12);
    const size_t n = body.vert_count();
    std::vector<float> low(n), high(n);
    for (size_t v = 0; v < n; v++) high[v] = std::max(0.0f, std::min(1.0f, body.positions[v].y - 0.5f)), low[v] = 1.0f - high[v];
    body.vertex_groups = {{"Low", low}, {"High", high}};
    Mesh copy = body;
    copy.vertex_groups.clear();
    InpaintReport rep;
    std::string err;
    CHECK(transfer_skin_weights(body, copy, InpaintOptions{}, &rep, &err));
    float worst = 0.0f;
    for (size_t v = 0; v < n; v++) worst = std::max({worst, std::fabs(r81_weight(copy, "Low", v) - low[v]), std::fabs(r81_weight(copy, "High", v) - high[v])});
    std::printf("    %zu matched, %zu inpainted; worst difference %.2g\n", rep.known, rep.inpainted, worst);
    CHECK(rep.known == n && worst < 1e-4f);
  });

  test("skin weights: a loose sleeve takes the arm's weights, not the torso's it passes close to (the paper's figure 1)", [] {
    /* The body: a torso (Y up, radius 0.3) and an arm out along +X from it, each weighted wholly to its bone. */
    Mesh body;
    r81_tube(body, {0, -1, 0}, {0, 1, 0}, 0.3f, 20, 24);
    const size_t torso_n = body.vert_count();
    r81_tube(body, {0.3f, 0.5f, 0}, {1.2f, 0.5f, 0}, 0.1f, 18, 12);
    std::vector<float> torso(body.vert_count(), 0.0f), arm(body.vert_count(), 0.0f);
    for (size_t v = 0; v < body.vert_count(); v++) (v < torso_n ? torso : arm)[v] = 1.0f;
    body.vertex_groups = {{"Torso", torso}, {"Arm", arm}};
    /* The sleeve: 3 cm off the arm (within the paper's 5 % of its size), starting right at the torso's side. */
    Mesh sleeve;
    r81_tube(sleeve, {0.32f, 0.5f, 0}, {0.9f, 0.5f, 0}, 0.13f, 12, 16);
    auto worst_torso = [&](const InpaintOptions &o) {
      Mesh s = sleeve;
      std::string err;
      InpaintReport rep;
      CHECK(transfer_skin_weights(body, s, o, &rep, &err));
      float t = 0.0f;
      for (size_t v = 0; v < s.vert_count(); v++) t = std::max(t, r81_weight(s, "Torso", v));
      std::printf("    angle %.0f, distance %.2f: %zu matched, %zu inpainted, most torso weight on the sleeve %.3f, partition error %.2g\n", o.angle,
                  o.distance, rep.known, rep.inpainted, t, r81_partition_error(s));
      CHECK(r81_partition_error(s) < 1e-3f);
      return t;
    };
    InpaintOptions plain;  // plain closest point (Blender's Data Transfer): anything near, any normal
    plain.angle = 180.0f, plain.distance = 10.0f;
    const float naive = worst_torso(plain), robust = worst_torso(InpaintOptions{});
    CHECK(naive > 0.5f);   // the sleeve's end by the torso copies the torso
    CHECK(robust < 0.1f);  // matched by normals, its end is inpainted from the arm
  });

  test("skin weights: vertices in the InpaintMask group are inpainted, not copied", [] {
    Mesh body;
    r81_tube(body, {0, 0, 0}, {0, 2, 0}, 0.3f, 16, 12);
    const size_t n = body.vert_count();
    std::vector<float> one(n, 1.0f);
    body.vertex_groups = {{"Bone", one}};
    Mesh copy = body;
    copy.vertex_groups.clear();
    std::vector<float> mask(n, 0.0f);
    size_t masked = 0;
    for (size_t v = 0; v < n; v++)
      if (std::fabs(copy.positions[v].y - 1.0f) < 0.2f) mask[v] = 1.0f, masked++;
    copy.vertex_groups.push_back({kInpaintMask, mask});
    InpaintReport rep;
    std::string err;
    CHECK(transfer_skin_weights(body, copy, InpaintOptions{}, &rep, &err));
    std::printf("    %zu masked: %zu matched, %zu inpainted; the mask group kept: %d\n", masked, rep.known, rep.inpainted, copy.find_group(kInpaintMask) >= 0);
    CHECK(masked > 0 && rep.inpainted == masked && rep.known == n - masked);
    CHECK(copy.find_group(kInpaintMask) >= 0 && r81_weight(copy, "Bone", n / 2) > 0.999f);
  });

  test("skin weights: automatic weights by inpainting - a hand hanging beside the thigh takes none of the leg, and a bent tube splits at the joint", [] {
    /* A hip block's leg and an arm hanging beside it (a loose part of the same mesh), with a bone in each. */
    Mesh m;
    r81_tube(m, {0, 0, 0}, {0, 1, 0}, 0.12f, 12, 12);          // the leg
    const size_t leg_n = m.vert_count();
    r81_tube(m, {0.22f, 0.3f, 0}, {0.22f, 1.2f, 0}, 0.08f, 12, 12);  // the arm, 0.02 from the leg's surface
    const std::vector<BoneSegment> bones{{"Leg", {0, 0, 0}, {0, 1, 0}}, {"Arm", {0.22f, 1.2f, 0}, {0.22f, 0.3f, 0}}};
    Mesh env = m;
    std::vector<float> e;
    float env_leg_on_arm = 0.0f;
    for (size_t v = leg_n; v < env.vert_count(); v++) {
      skinweights::envelope_weights(env.positions[v], bones, e);
      env_leg_on_arm = std::max(env_leg_on_arm, e[0]);
    }
    InpaintReport rep;
    std::string err;
    CHECK(automatic_skin_weights(m, bones, InpaintOptions{}, &rep, &err));
    float leg_on_arm = 0.0f;
    for (size_t v = leg_n; v < m.vert_count(); v++) leg_on_arm = std::max(leg_on_arm, r81_weight(m, "Leg", v));
    std::printf("    leg weight on the arm: distance weights %.3f, inpainted %.4f (%zu known, %zu inpainted, %zu by distance)\n", env_leg_on_arm, leg_on_arm,
                rep.known, rep.inpainted, rep.fallback);
    CHECK(env_leg_on_arm > 0.05f && leg_on_arm < 0.01f);
    CHECK(r81_partition_error(m) < 1e-3f);
    /* A two-bone tube: whole at each end, shared around the joint, smooth along it. */
    Mesh tube;
    r81_tube(tube, {0, 0, 0}, {0, 2, 0}, 0.2f, 20, 12);
    const std::vector<BoneSegment> two{{"Lower", {0, 0, 0}, {0, 1, 0}}, {"Upper", {0, 1, 0}, {0, 2, 0}}};
    CHECK(automatic_skin_weights(tube, two, InpaintOptions{}, &rep, &err));
    const float bottom = r81_weight(tube, "Lower", 0), top = r81_weight(tube, "Upper", tube.vert_count() - 1), mid = r81_weight(tube, "Lower", 10 * 12);
    float jump = 0.0f;
    for (int r = 1; r <= 20; r++) jump = std::max(jump, std::fabs(r81_weight(tube, "Lower", (size_t)r * 12) - r81_weight(tube, "Lower", (size_t)(r - 1) * 12)));
    std::printf("    two-bone tube: Lower %.3f at the bottom, %.3f at the joint; Upper %.3f at the top; largest step %.3f\n", bottom, mid, top, jump);
    CHECK(bottom > 0.999f && top > 0.999f && mid > 0.2f && mid < 0.8f && jump < 0.35f);
    CHECK(r81_partition_error(tube) < 1e-3f);
  });
  test("skin weights: `skin bind` inpaints the Blender tube's weights at once, a large mesh's on a worker thread, each one undo step", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ImportResult r;
    CHECK(import_model("tests/fixtures/rig_tube.glb", r));
    instantiate_import(ed.scene(), r, "Rig Import", nullptr);
    ed.mark_changed_for_test("Import");
    ed.step_frame_headless();
    GameObject *tube = ed.scene().find_by_name("Tube");
    CHECK(tube && tube->get<SkinModifier>());
    if (!tube || !tube->get<SkinModifier>()) return;
    /* Spoil the weights (an undo step, so undo comes back here), then bind again (at once: the tube is small). */
    {
      Mesh &m = *mesh_make_mutable(tube->mesh_filter()->mesh);
      for (VertexGroup &g : m.vertex_groups) std::fill(g.weights.begin(), g.weights.end(), 0.5f);
      m.touch();
    }
    ed.mark_changed_for_test("Spoil the weights");
    ed.step_frame_headless();  // (one frame's changes are one undo step: the bind below gets its own)
    ed.command("skin bind Tube");
    const Mesh &m = *tube->mesh_filter()->mesh;
    const float now = r81_partition_error(m);
    std::printf("    bound at once: partition error %.2g, Lower at the bottom %.3f\n", now, r81_weight(m, "Lower", 0));
    CHECK(!ed.skin_job_running_for_test() && now < 1e-3f && r81_weight(m, "Lower", 0) > 0.99f);
    ed.command("undo");
    tube = ed.scene().find_by_name("Tube");
    CHECK(tube && std::fabs(r81_weight(*tube->mesh_filter()->mesh, "Lower", 0) - 0.5f) < 1e-6f);  // the spoiled ones back
    /* The same on a worker thread: frames go on while it solves; it lands as one undo step. */
    ed.set_skin_async_min_verts_for_test(0);
    ed.command("skin bind Tube");
    int frames = 0;
    while (ed.skin_job_running_for_test() && frames < 2000) ed.step_frame_headless(), frames++;
    tube = ed.scene().find_by_name("Tube");
    CHECK(tube != nullptr);
    if (!tube) return;
    const Mesh &m2 = *tube->mesh_filter()->mesh;
    std::printf("    on a worker thread: landed after %d frame(s); partition error %.2g\n", frames, r81_partition_error(m2));
    CHECK(!ed.skin_job_running_for_test() && r81_partition_error(m2) < 1e-3f && r81_weight(m2, "Lower", 0) > 0.99f);
    ed.command("undo");
    tube = ed.scene().find_by_name("Tube");
    CHECK(tube && std::fabs(r81_weight(*tube->mesh_filter()->mesh, "Lower", 0) - 0.5f) < 1e-6f);
    /* Envelope stays available. */
    ed.command("skin bind Tube envelope");
    CHECK(r81_partition_error(*ed.scene().find_by_name("Tube")->mesh_filter()->mesh) < 1e-3f);
  });

  test("skin weights: Transfer Weights puts the body's weights on a sleeve, gives it the body's skeleton, and the sleeve bends with the arm", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    ImportResult r;
    CHECK(import_model("tests/fixtures/rig_tube.glb", r));
    instantiate_import(ed.scene(), r, "Rig Import", nullptr);
    GameObject *tube = ed.scene().find_by_name("Tube");
    CHECK(tube != nullptr);
    if (!tube) return;
    /* Two sleeves round the tube, 5 % wider, where the tube is. */
    auto make_sleeve = [&](const char *name) {
      auto mesh = std::make_shared<Mesh>(*tube->mesh_filter()->mesh);
      mesh->vertex_groups.clear();
      for (Vec3 &p : mesh->positions) p = Vec3(p.x * 1.05f, p.y, p.z * 1.05f);  // (the tube runs along its Y)
      GameObject *s = ed.scene().create(name, nullptr);
      s->add<MeshFilter>()->mesh = mesh;
      s->add<MeshRenderer>();
      s->set_world_matrix(tube->world_matrix());
      return s;
    };
    make_sleeve("SleeveA");
    make_sleeve("SleeveB");
    ed.step_frame_headless();
    /* By console. */
    ed.command("skin transfer Tube SleeveA");
    GameObject *a = ed.scene().find_by_name("SleeveA");
    const SkinModifier *sk = a ? a->get<SkinModifier>() : nullptr;
    CHECK(sk && sk->object == tube->get<SkinModifier>()->object);
    CHECK(a && r81_partition_error(*a->mesh_filter()->mesh) < 1e-3f);
    /* By the Rigging window: drag the Tube from the Hierarchy onto From, then Transfer Weights. */
    ed.command("select Tube");  // (shows its row: its parents expand)
    ed.command("select SleeveB");
    ed.command("window Rigging");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    auto at = [](platform::EventType t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    using ET = platform::EventType;
    int hx = 0, hy = 0;
    Recti f;
    const bool row = ed.hierarchy_row_for_test("Tube", hx, hy), field = ed.button_rect_for_test("field:skin_transfer_from", f);
    std::printf("    the Tube's row shown: %d, the From field: %d\n", (int)row, (int)field);
    const bool ready = row && field;
    CHECK(ready);
    if (!ready) return;
    const int fx = f.x + f.w / 2, fy = f.y + f.h / 2;
    ed.step_frame_headless({at(ET::MouseMove, hx, hy)});
    ed.step_frame_headless({at(ET::MouseDown, hx, hy)});
    for (int k = 1; k <= 4; k++) ed.step_frame_headless({at(ET::MouseMove, hx + (fx - hx) * k / 4, hy + (fy - hy) * k / 4)});
    ed.step_frame_headless({at(ET::MouseUp, fx, fy)});
    ed.step_frame_headless();
    Recti b;
    CHECK(ed.button_rect_for_test("Transfer Weights", b));
    ed.step_frame_headless({at(ET::MouseMove, b.x + b.w / 2, b.y + b.h / 2)});
    ed.step_frame_headless({at(ET::MouseDown, b.x + b.w / 2, b.y + b.h / 2)});
    ed.step_frame_headless({at(ET::MouseUp, b.x + b.w / 2, b.y + b.h / 2)});
    ed.step_frame_headless();
    GameObject *sb = ed.scene().find_by_name("SleeveB");
    CHECK(sb && sb->get<SkinModifier>() && sb->mesh_filter()->mesh->find_group("Upper") >= 0);
    /* Bend the arm: the sleeve's top follows; its bottom stays. */
    GameObject *upper = ed.scene().find_by_name("Upper");
    CHECK(upper != nullptr);
    if (!upper || !sb) return;
    upper->set_local_rotation(upper->local().rotation * Quat::axis_angle({1, 0, 0}, 1.0f));
    const Mesh &base = *sb->mesh_filter()->mesh;
    const Mesh *e = sb->evaluated_mesh();
    float top = 0.0f, bottom = 0.0f;
    for (size_t v = 0; v < base.vert_count(); v++) {
      const float d = length(e->positions[v] - base.positions[v]);
      if (r81_weight(base, "Upper", v) > 0.99f) top = std::max(top, d);
      if (r81_weight(base, "Lower", v) > 0.99f) bottom = std::max(bottom, d);
    }
    std::printf("    posed: the sleeve's upper part moved %.3f, its lower part %.4f\n", top, bottom);
    CHECK(top > 0.1f && bottom < 1e-3f);
  });
  test("skin weights: a transfer onto a renumbered copy finds each vertex's closest point and gives back the same weights", [] {
    Mesh body;
    r81_tube(body, {0, 0, 0}, {0, 2, 0}, 0.3f, 16, 12);
    const size_t n = body.vert_count();
    std::vector<float> high(n);
    for (size_t v = 0; v < n; v++) high[v] = std::max(0.0f, std::min(1.0f, body.positions[v].y - 0.5f));
    std::vector<float> low(n);
    for (size_t v = 0; v < n; v++) low[v] = 1.0f - high[v];
    body.vertex_groups = {{"Low", low}, {"High", high}};
    /* The copy's vertices in reverse order (so not "the same mesh by index") and 2 mm out (so not "the same position"):
     * each one's weights come from the closest point of the body's surface. Its faces are renumbered to match. */
    Mesh copy;
    for (size_t v = 0; v < n; v++) {
      const Vec3 p = body.positions[n - 1 - v];
      copy.add_vert({p.x * 1.0067f, p.y, p.z * 1.0067f});
    }
    for (size_t f = 0; f < body.face_count(); f++) {
      const uint32_t *q = body.face_verts(f);
      copy.add_face({(uint32_t)(n - 1 - q[0]), (uint32_t)(n - 1 - q[1]), (uint32_t)(n - 1 - q[2]), (uint32_t)(n - 1 - q[3])});
    }
    InpaintReport rep;
    std::string err;
    CHECK(transfer_skin_weights(body, copy, InpaintOptions{}, &rep, &err));
    float worst = 0.0f;
    for (size_t v = 0; v < n; v++) worst = std::max(worst, std::fabs(r81_weight(copy, "High", n - 1 - v) - high[v]));
    std::printf("    %zu matched; worst difference %.2g\n", rep.known, worst);
    CHECK(rep.known == n && worst < 1e-4f);
  });

  test("skin weights: a hand below its arm bone's end, beside the thigh, takes no leg weight - the leg bone can't see it", [] {
    Mesh m;
    r81_tube(m, {0, 0, 0}, {0, 1, 0}, 0.12f, 12, 12);  // the leg
    const size_t leg_n = m.vert_count();
    r81_tube(m, {0.22f, 0.3f, 0}, {0.22f, 1.2f, 0}, 0.08f, 18, 12);  // the arm with its hand at the bottom
    /* The arm bone stops above the hand: the hand's vertices are nearer the leg bone, through the leg's surface. */
    const std::vector<BoneSegment> bones{{"Leg", {0, 0, 0}, {0, 1, 0}}, {"Arm", {0.22f, 1.2f, 0}, {0.22f, 0.7f, 0}}};
    std::vector<float> e;
    float env_hand = 0.0f;
    for (size_t v = leg_n; v < m.vert_count(); v++)
      if (m.positions[v].y < 0.6f) skinweights::envelope_weights(m.positions[v], bones, e), env_hand = std::max(env_hand, e[0]);
    InpaintReport rep;
    std::string err;
    CHECK(automatic_skin_weights(m, bones, InpaintOptions{}, &rep, &err));
    float hand = 0.0f;
    for (size_t v = leg_n; v < m.vert_count(); v++)
      if (m.positions[v].y < 0.6f) hand = std::max(hand, r81_weight(m, "Leg", v));
    std::printf("    the hand's leg weight: by distance %.3f, inpainted %.4f\n", env_hand, hand);
    CHECK(env_hand > 0.5f && hand < 0.01f);
  });

  test("skin weights: short spine bones in a wide torso each get their own band and blend into the next (no hard steps)", [] {
    Mesh m;
    r81_tube(m, {0, 0, 0}, {0, 1, 0}, 0.15f, 40, 16);
    std::vector<BoneSegment> bones;
    const char *names[] = {"Hips", "Spine", "Chest", "Neck", "Head"};
    for (int i = 0; i < 5; i++) bones.push_back({names[i], {0, 0.2f * (float)i, 0}, {0, 0.2f * (float)(i + 1), 0}});
    InpaintReport rep;
    std::string err;
    CHECK(automatic_skin_weights(m, bones, InpaintOptions{}, &rep, &err));
    float step = 0.0f, weakest = 1.0f;
    for (const char *nm : names) {
      float most = 0.0f;
      for (size_t v = 0; v < m.vert_count(); v++) most = std::max(most, r81_weight(m, nm, v));
      weakest = std::min(weakest, most);
      for (int r = 1; r <= 40; r++) step = std::max(step, std::fabs(r81_weight(m, nm, (size_t)r * 16) - r81_weight(m, nm, (size_t)(r - 1) * 16)));
    }
    std::printf("    %zu trusted, %zu inpainted; every bone's strongest weight at least %.2f; largest step between rings %.3f\n", rep.known, rep.inpainted,
                weakest, step);
    CHECK(weakest > 0.5f && step < 0.35f && r81_partition_error(m) < 1e-3f);
  });

  test("skin weights: a NaN vertex, a wire edge and a zero-area face leave every vertex weighted, summing to 1, still by the direct solver", [] {
    Mesh m;
    r81_tube(m, {0, 0, 0}, {0, 2, 0}, 0.2f, 20, 12);
    const uint32_t a = m.add_vert({0.5f, 1.0f, 0.0f}), b = m.add_vert({0.6f, 1.0f, 0.0f});
    m.add_loose_edge(a, b);  // a wire hanging off nothing
    const uint32_t z0 = m.add_vert({1, 1, 1}), z1 = m.add_vert({1, 1, 1}), z2 = m.add_vert({1, 1, 1});
    m.add_face({z0, z1, z2});  // no area
    m.positions[5] = Vec3(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f);
    m.sync_attributes();
    const std::vector<BoneSegment> two{{"Lower", {0, 0, 0}, {0, 1, 0}}, {"Upper", {0, 1, 0}, {0, 2, 0}}};
    InpaintReport rep;
    std::string err;
    CHECK(automatic_skin_weights(m, two, InpaintOptions{}, &rep, &err));
    bool finite = true;
    for (const VertexGroup &g : m.vertex_groups)
      for (float w : g.weights) finite = finite && finite_bits(w);
    std::printf("    %zu kept their first guess; solver: %s; partition error %.2g\n", rep.fallback, rep.solver, r81_partition_error(m));
    CHECK(finite && r81_partition_error(m) < 1e-3f && rep.fallback >= 5);
#ifdef BL_WITH_EIGEN
    CHECK(std::string(rep.solver) == "Eigen sparse Cholesky");  // (not thrown to conjugate gradients by a zero pivot)
#endif
  });

  test("skin weights: a source's InpaintMask isn't transferred or counted - the target's bone weights still sum to 1", [] {
    Mesh body;
    r81_tube(body, {0, 0, 0}, {0, 2, 0}, 0.3f, 16, 12);
    const size_t n = body.vert_count();
    std::vector<float> low(n), high(n), mask(n, 0.0f);
    for (size_t v = 0; v < n; v++) {
      high[v] = std::max(0.0f, std::min(1.0f, body.positions[v].y - 0.5f)), low[v] = 1.0f - high[v];
      if (body.positions[v].y > 1.8f) mask[v] = 1.0f;  // a collar painted on the body
    }
    body.vertex_groups = {{"Low", low}, {"High", high}, {kInpaintMask, mask}};
    Mesh cloth = body;
    cloth.vertex_groups.clear();
    for (Vec3 &p : cloth.positions) p = Vec3(p.x * 1.03f, p.y, p.z * 1.03f);
    InpaintReport rep;
    std::string err;
    CHECK(transfer_skin_weights(body, cloth, InpaintOptions{}, &rep, &err));
    CHECK(cloth.find_group(kInpaintMask) < 0 && cloth.vertex_groups.size() == 2 && r81_partition_error(cloth) < 1e-3f);
  });

  test("skin weights: a background bind can be cancelled, is dropped by an undo, and an editor closed mid-solve waits for it", [] {
    auto setup = [](Editor &ed, int rings) {
      ed.init_headless(1000, 700);
      ed.command("create Armature");
      GameObject *arm = ed.scene().find_by_name("Armature");
      GameObject *g = ed.scene().create("R81Body");
      auto mesh = std::make_shared<Mesh>();
      r81_tube(*mesh, {0, 0, 0}, {0, 2, 0}, 0.2f, rings, 64);
      std::vector<float> half(mesh->vert_count(), 0.5f);
      mesh->vertex_groups.push_back({arm && !arm->children.empty() ? arm->children[0]->name : "Bone", half});
      g->add<MeshFilter>()->mesh = mesh;
      g->add<MeshRenderer>();
      g->add<SkinModifier>()->object = arm ? arm->name : "Armature";
      ed.mark_changed_for_test("R81 body");
      ed.step_frame_headless();
      ed.set_skin_async_min_verts_for_test(0);
      return g;
    };
    auto first_weight = [](Editor &ed) {
      GameObject *g = ed.scene().find_by_name("R81Body");
      return g && !g->mesh_filter()->mesh->vertex_groups.empty() ? g->mesh_filter()->mesh->vertex_groups[0].weights[0] : -1.0f;
    };
    auto settle = [](Editor &ed) {
      for (int i = 0; i < 4000 && ed.skin_job_running_for_test(); i++) ed.step_frame_headless();
    };
    {
      Editor ed;
      setup(ed, 300);
      ed.command("skin bind R81Body");
      ed.command("skin cancel");
      settle(ed);
      std::printf("    cancelled: the first weight %.2f (0.50 before)\n", first_weight(ed));
      CHECK(!ed.skin_job_running_for_test() && std::fabs(first_weight(ed) - 0.5f) < 1e-6f);
    }
    {
      Editor ed;
      setup(ed, 300);
      ed.command("skin bind R81Body");
      ed.command("undo");  // (back past the body: the solve was for a scene that's gone)
      settle(ed);
      CHECK(!ed.skin_job_running_for_test() && ed.scene().find_by_name("R81Body") == nullptr);
    }
    {
      Editor ed;
      setup(ed, 300);
      ed.command("skin bind R81Body");
    }  // (its destructor cancels and joins the worker)
    CHECK(true);
  });
}

static void tests_round82() {
  /* ---------------------------------------------------------------- round 82: the marker auto-rig (task 0058) */
  /* A 1.7 m mannequin in a T-pose facing +Z (left on -X), as one mesh of tubes. */
  auto mannequin = [](Editor &ed) {
    auto m = std::make_shared<Mesh>();
    for (float sx : {-1.0f, 1.0f}) {
      r81_tube(*m, {0.1f * sx, 0.0f, 0}, {0.1f * sx, 0.92f, 0}, 0.07f, 18, 12);    // a leg
      r81_tube(*m, {0.15f * sx, 1.42f, 0}, {0.78f * sx, 1.42f, 0}, 0.05f, 24, 12);  // an arm
    }
    r81_tube(*m, {0, 0.85f, 0}, {0, 1.5f, 0}, 0.17f, 14, 16);   // the torso
    r81_tube(*m, {0, 1.5f, 0}, {0, 1.72f, 0}, 0.1f, 6, 12);     // the head
    GameObject *g = ed.scene().create("Mannequin");
    g->add<MeshFilter>()->mesh = m;
    g->add<MeshRenderer>();
    ed.command("select Mannequin");
    ed.mark_changed_for_test("R82 mannequin");
    ed.step_frame_headless();
    return g;
  };
  auto near_bone = [](Editor &ed, const char *bone, Vec3 at, float tolerance) {
    GameObject *b = ed.scene().find_by_name(bone);
    const float d = b ? length(b->world_position() - at) : 1e9f;
    if (!(d <= tolerance)) std::printf("    %s: %.3f from (%.2f, %.2f, %.2f)\n", bone, d, at.x, at.y, at.z);
    return d <= tolerance;
  };

  test("auto-rig: a humanoid's markers give a skeleton at its joints, weighted and posable, undone in one step (Mixamo's way)", [=] {
    Editor ed;
    ed.init_headless(1200, 800);
    GameObject *body = mannequin(ed);
    ed.command("autorig humanoid");
    CHECK(ed.autorig_for_test().active);
    /* One side placed by hand (the left, on -X); Symmetry places the right. */
    for (const char *line : {"autorig mark Chin 0 1.55 0", "autorig mark Groin 0 0.88 0", "autorig mark LeftWrist -0.7 1.42 0",
                             "autorig mark LeftElbow -0.45 1.42 0", "autorig mark LeftKnee -0.1 0.48 0"})
      ed.command(line);
    CHECK(ed.autorig_next_for_test().empty());
    ed.step_frame_headless();
    ed.command("autorig build");
    ed.step_frame_headless();
    const float tol = 0.02f * 1.72f;  // 2 % of the height
    CHECK(near_bone(ed, "LeftLowerArm", {-0.45f, 1.42f, 0}, tol) && near_bone(ed, "RightLowerArm", {0.45f, 1.42f, 0}, tol));
    CHECK(near_bone(ed, "LeftHand", {-0.7f, 1.42f, 0}, tol) && near_bone(ed, "RightHand", {0.7f, 1.42f, 0}, tol));
    CHECK(near_bone(ed, "LeftLowerLeg", {-0.1f, 0.48f, 0}, tol) && near_bone(ed, "RightLowerLeg", {0.1f, 0.48f, 0}, tol));
    CHECK(near_bone(ed, "Head", {0, 1.55f, 0}, tol) && near_bone(ed, "LeftUpperLeg", {-0.1f, 0.88f + 0.03f * 1.72f, 0}, tol));
    CHECK(ed.scene().find_by_name("LeftLowerArm") && ed.scene().find_by_name("LeftLowerArm")->get<IKConstraint>());
    body = ed.scene().find_by_name("Mannequin");
    const SkinModifier *sk = body ? body->get<SkinModifier>() : nullptr;
    CHECK(sk && ed.scene().find_by_name(sk->object) && body->mesh_filter()->mesh->find_group("LeftHand") >= 0);
    if (!sk) return;
    const Mesh &m = *body->mesh_filter()->mesh;
    std::printf("    %zu vertices, %zu groups; partition error %.2g\n", m.vert_count(), m.vertex_groups.size(), r81_partition_error(m));
    CHECK(r81_partition_error(m) < 1e-3f);
    /* Bend the left forearm: the hand moves, the hips don't. */
    GameObject *fore = ed.scene().find_by_name("LeftLowerArm");
    for (GameObject *ik_t : {ed.scene().find_by_name("LeftHandIK")})
      if (ik_t) ik_t->set_world_position(ik_t->world_position() + Vec3(0, 0.3f, 0));  // (IK drives the forearm: move its target)
    solve_constraints(ed.scene());
    const Mesh *e = body->evaluated_mesh();
    const Mat4 &w = body->world_matrix();
    float hand = 0.0f, hips = 0.0f;
    for (size_t v = 0; v < m.vert_count(); v++) {
      const Vec3 p = m.positions[v];
      const float d = length(w.point(e->positions[v]) - w.point(p));
      if (p.x < -0.68f) hand = std::max(hand, d);
      if (std::fabs(p.x) < 0.2f && p.y > 0.8f && p.y < 1.0f) hips = std::max(hips, d);
    }
    std::printf("    the left hand moved %.3f, the hips %.4f (forearm %s)\n", hand, hips, fore ? "found" : "missing");
    CHECK(hand > 0.05f && hips < 1e-3f);
    /* One undo: the rig and its bind went in together (a small mesh binds at once, in the same frame; a large one's
     * bind lands later as its own step). */
    ed.command("undo");
    body = ed.scene().find_by_name("Mannequin");
    CHECK(!ed.scene().find_by_name("LeftLowerArm") && body && !body->get<SkinModifier>() && body->mesh_filter()->mesh->find_group("LeftHand") < 0);
  });

  test("auto-rig: a quadruped's markers give a spine, neck, tail and four legs where they are; a front leg moves its paw, not the head", [=] {
    Editor ed;
    ed.init_headless(1200, 800);
    auto m = std::make_shared<Mesh>();
    r81_tube(*m, {0, 0.6f, -0.42f}, {0, 0.6f, 0.4f}, 0.15f, 16, 16);      // the body, nose towards +Z
    r81_tube(*m, {0, 0.65f, 0.38f}, {0, 0.82f, 0.68f}, 0.07f, 8, 12);     // neck and head
    r81_tube(*m, {0, 0.62f, -0.42f}, {0, 0.76f, -0.8f}, 0.025f, 8, 8);    // the tail
    for (float sx : {-1.0f, 1.0f})
      for (float z : {-0.3f, 0.3f}) r81_tube(*m, {0.1f * sx, 0.55f, z}, {0.1f * sx, 0.0f, z}, 0.04f, 14, 10);  // the legs
    GameObject *dog = ed.scene().create("Dog");
    dog->add<MeshFilter>()->mesh = m;
    dog->add<MeshRenderer>();
    ed.command("select Dog");
    ed.mark_changed_for_test("R82 dog");
    ed.step_frame_headless();
    ed.command("autorig quadruped");
    for (const char *line : {"autorig mark Nose 0 0.8 0.66", "autorig mark Skull 0 0.74 0.55", "autorig mark Withers 0 0.65 0.3",
                             "autorig mark Hips 0 0.6 -0.3", "autorig mark TailBase 0 0.62 -0.42", "autorig mark TailTip 0 0.75 -0.78",
                             "autorig mark FrontLeftKnee -0.1 0.3 0.3", "autorig mark FrontLeftPaw -0.1 0.03 0.3",
                             "autorig mark HindLeftHock -0.1 0.3 -0.3", "autorig mark HindLeftPaw -0.1 0.03 -0.3"})
      ed.command(line);
    CHECK(ed.autorig_next_for_test().empty());
    ed.command("autorig build");
    ed.step_frame_headless();
    const float tol = 0.02f * 0.82f;
    CHECK(near_bone(ed, "FrontLeftLowerLeg", {-0.1f, 0.3f, 0.3f}, tol) && near_bone(ed, "FrontRightLowerLeg", {0.1f, 0.3f, 0.3f}, tol));
    CHECK(near_bone(ed, "HindLeftLowerLeg", {-0.1f, 0.3f, -0.3f}, tol) && near_bone(ed, "HindRightLowerLeg", {0.1f, 0.3f, -0.3f}, tol));
    CHECK(near_bone(ed, "Head", {0, 0.74f, 0.55f}, tol) && near_bone(ed, "Neck", {0, 0.65f, 0.3f}, tol) && near_bone(ed, "Tail", {0, 0.62f, -0.42f}, tol));
    CHECK(ed.scene().find_by_name("Tail2") && ed.scene().find_by_name("FrontLeftLowerLeg")->get<IKConstraint>());
    dog = ed.scene().find_by_name("Dog");
    const Mesh &mesh = *dog->mesh_filter()->mesh;
    CHECK(r81_partition_error(mesh) < 1e-3f);
    /* Lift the front left foot: its paw follows; the head stays. */
    if (GameObject *t = ed.scene().find_by_name("FrontLeftFootIK")) t->set_world_position(t->world_position() + Vec3(0, 0.15f, 0.1f));
    solve_constraints(ed.scene());
    const Mesh *e = dog->evaluated_mesh();
    float paw = 0.0f, head = 0.0f;
    for (size_t v = 0; v < mesh.vert_count(); v++) {
      const Vec3 p = mesh.positions[v];
      const float d = length(e->positions[v] - p);
      if (p.x < -0.05f && p.z > 0.2f && p.y < 0.1f) paw = std::max(paw, d);
      if (p.z > 0.55f && p.y > 0.7f) head = std::max(head, d);
    }
    std::printf("    the front left paw moved %.3f, the head %.4f\n", paw, head);
    CHECK(paw > 0.05f && head < 1e-3f);
  });

  test("auto-rig: clicks in the front view put markers inside the body (mid-depth), Symmetry mirrors them, Remove Last takes one back", [=] {
    Editor ed;
    ed.init_headless(1200, 800);
    mannequin(ed);
    ed.command("autorig humanoid");
    for (int i = 0; i < 90; i++) ed.step_frame_headless();  // (the view turns to the front)
    auto click_at = [&](Vec3 world) {
      int x = 0, y = 0;
      if (!ed.project_to_window(world, x, y)) return false;
      platform::Event mv, d, u;
      mv.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, u.type = platform::EventType::MouseUp;
      mv.x = d.x = u.x = x, mv.y = d.y = u.y = y;
      ed.step_frame_headless({mv});
      ed.step_frame_headless({d});
      ed.step_frame_headless({u});
      return true;
    };
    CHECK(click_at({0, 1.6f, 0.1f}));  // the chin, on the head's front surface
    CHECK(click_at({-0.7f, 1.42f, 0.05f}));  // the left wrist
    const MarkerMap &mk = ed.autorig_for_test().markers;
    const bool have = mk.count("Chin") && mk.count("LeftWrist") && mk.count("RightWrist");
    CHECK(have);
    if (!have) return;
    const Vec3 c = mk.at("Chin"), lw = mk.at("LeftWrist"), rw = mk.at("RightWrist");
    std::printf("    chin (%.3f, %.3f, %.3f), left wrist (%.3f, %.3f, %.3f), right wrist (%.3f, %.3f, %.3f)\n", c.x, c.y, c.z, lw.x, lw.y, lw.z, rw.x, rw.y,
                rw.z);
    CHECK(std::fabs(c.z) < 0.02f && std::fabs(lw.z) < 0.01f);  // the middle of the head and of the arm, not their front
    CHECK(std::fabs(lw.x + 0.7f) < 0.02f && std::fabs(rw.x - 0.7f) < 0.02f && std::fabs(rw.y - lw.y) < 1e-4f);
    ed.autorig_remove_last_for_test();
    CHECK(!ed.autorig_for_test().markers.count("LeftWrist") && !ed.autorig_for_test().markers.count("RightWrist") &&
          ed.autorig_for_test().markers.count("Chin"));
    CHECK(ed.autorig_next_for_test() == "LeftWrist");
    ed.command("autorig cancel");
    CHECK(!ed.autorig_for_test().active);
  });
  /* A dog of tubes; legs bent at the hocks and elbows unless `straight`; nose towards +Z (or -Z, `backwards`). */
  auto dog_markers = [](bool straight, bool backwards) {
    const float s = backwards ? -1.0f : 1.0f, bend = straight ? 0.0f : 0.06f;
    std::vector<std::string> lines = {
        strprintf("autorig mark Nose 0 0.8 %g", 0.66f * s), strprintf("autorig mark Skull 0 0.74 %g", 0.55f * s),
        strprintf("autorig mark Withers 0 0.65 %g", 0.3f * s), strprintf("autorig mark Hips 0 0.6 %g", -0.3f * s),
        strprintf("autorig mark TailBase 0 0.62 %g", -0.42f * s), strprintf("autorig mark TailTip 0 0.75 %g", -0.78f * s),
        strprintf("autorig mark FrontLeftKnee %g 0.3 %g", -0.1f * s, (0.3f - bend) * s), strprintf("autorig mark FrontLeftPaw %g 0.03 %g", -0.1f * s, 0.3f * s),
        strprintf("autorig mark HindLeftHock %g 0.3 %g", -0.1f * s, (-0.3f - bend) * s),
        strprintf("autorig mark HindLeftPaw %g 0.03 %g", -0.1f * s, -0.3f * s)};
    return lines;
  };
  auto make_dog = [](Editor &ed, bool backwards) {
    const float s = backwards ? -1.0f : 1.0f;
    auto m = std::make_shared<Mesh>();
    r81_tube(*m, {0, 0.6f, -0.42f * s}, {0, 0.6f, 0.4f * s}, 0.15f, 16, 16);
    r81_tube(*m, {0, 0.65f, 0.38f * s}, {0, 0.82f, 0.68f * s}, 0.07f, 8, 12);
    r81_tube(*m, {0, 0.62f, -0.42f * s}, {0, 0.76f, -0.8f * s}, 0.025f, 8, 8);
    for (float sx : {-1.0f, 1.0f})
      for (float z : {-0.3f, 0.3f}) r81_tube(*m, {0.1f * sx, 0.55f, z}, {0.1f * sx, 0.0f, z}, 0.04f, 14, 10);
    GameObject *dog = ed.scene().create("Dog");
    dog->add<MeshFilter>()->mesh = m;
    dog->add<MeshRenderer>();
    ed.command("select Dog");
    ed.mark_changed_for_test("R82 dog");
    ed.step_frame_headless();
    return dog;
  };

  test("auto-rig: bent legs and elbows stay as placed - Build Rig leaves every bone at its rest and the mesh unmoved", [=] {
    Editor ed;
    ed.init_headless(1200, 800);
    make_dog(ed, false);
    ed.command("autorig quadruped");
    for (const std::string &l : dog_markers(false, false)) ed.command(l);
    ed.command("autorig build");
    ed.step_frame_headless();
    float worst_bone = 0.0f;
    ed.scene().for_each([&](GameObject &g) {
      const Bone *b = g.get<Bone>();
      if (!b) return;
      const Quat q = g.local().rotation, r = b->rest_rotation;
      worst_bone = std::max(worst_bone, 1.0f - std::fabs(q.x * r.x + q.y * r.y + q.z * r.z + q.w * r.w));
    });
    GameObject *dog = ed.scene().find_by_name("Dog");
    const Mesh &m = *dog->mesh_filter()->mesh;
    const Mesh *e = dog->evaluated_mesh();
    float moved = 0.0f;
    for (size_t v = 0; v < m.vert_count(); v++) moved = std::max(moved, length(e->positions[v] - m.positions[v]));
    std::printf("    after Build Rig: bones off their rest by %.2g (1 - |q.r|), the mesh moved %.2g\n", worst_bone, moved);
    CHECK(worst_bone < 1e-5f && moved < 1e-4f);
    /* A humanoid with the elbows a little in front of the shoulder-wrist line: the same. */
    Editor h;
    h.init_headless(1200, 800);
    mannequin(h);
    h.command("autorig humanoid");
    for (const char *line : {"autorig mark Chin 0 1.55 0", "autorig mark Groin 0 0.88 0", "autorig mark LeftWrist -0.7 1.42 0",
                             "autorig mark LeftElbow -0.45 1.40 0.04", "autorig mark LeftKnee -0.1 0.48 0.02"})
      h.command(line);
    h.command("autorig build");
    h.step_frame_headless();
    float worst = 0.0f;
    std::string which;
    h.scene().for_each([&](GameObject &g) {
      const Bone *b = g.get<Bone>();
      if (!b) return;
      const Quat q = g.local().rotation, r = b->rest_rotation;
      const float off = 1.0f - std::fabs(q.x * r.x + q.y * r.y + q.z * r.z + q.w * r.w);
      if (off > worst) worst = off, which = g.name;
    });
    std::printf("    humanoid with bent elbows: bones off their rest by %.2g (%s)\n", worst, which.c_str());
    CHECK(worst < 1e-5f);
  });

  test("auto-rig: left and right follow the body - markers placed on the wrong side swap, and a dog facing -Z has its left on +X", [=] {
    Editor ed;
    ed.init_headless(1200, 800);
    mannequin(ed);
    ed.command("autorig humanoid");
    for (const char *line : {"autorig mark Chin 0 1.55 0", "autorig mark Groin 0 0.88 0", "autorig mark LeftWrist 0.7 1.42 0",
                             "autorig mark LeftElbow 0.45 1.42 0", "autorig mark LeftKnee 0.1 0.48 0"})  // (the "left" ones on +X)
      ed.command(line);
    ed.command("autorig build");
    GameObject *la = ed.scene().find_by_name("LeftLowerArm");
    CHECK(la && la->world_position().x < 0.0f);
    Editor ed2;
    ed2.init_headless(1200, 800);
    make_dog(ed2, true);
    ed2.command("autorig quadruped");
    for (const std::string &l : dog_markers(true, true)) ed2.command(l);
    ed2.command("autorig build");
    GameObject *fl = ed2.scene().find_by_name("FrontLeftLowerLeg");
    std::printf("    the backwards dog's front left knee at x = %.2f\n", fl ? fl->world_position().x : 0.0f);
    CHECK(fl && fl->world_position().x > 0.0f && fl->world_position().z < 0.0f);
  });

  test("auto-rig: upside-down markers and unknown names are refused; New Scene ends a session; a large mesh binds in the background", [=] {
    Editor ed;
    ed.init_headless(1200, 800);
    mannequin(ed);
    ed.command("autorig humanoid");
    ed.command("autorig mark chin 0 1.55 0");  // (lower case: not a marker's name)
    CHECK(ed.autorig_for_test().markers.empty());
    for (const char *line : {"autorig mark Chin 0 0.5 0", "autorig mark Groin 0 1.5 0", "autorig mark LeftWrist -0.7 1.42 0",
                             "autorig mark LeftElbow -0.45 1.42 0", "autorig mark LeftKnee -0.1 0.48 0"})  // the groin above the chin
      ed.command(line);
    ed.command("autorig build");
    CHECK(!ed.scene().find_by_name("Hips") && ed.autorig_for_test().active);  // refused; the markers stay to fix
    ed.command("newscene");
    CHECK(!ed.autorig_for_test().active);
    /* Background: Build lands the rig at once, the bind later as its own step. */
    Editor big;
    big.init_headless(1200, 800);
    mannequin(big);
    big.set_skin_async_min_verts_for_test(0);
    big.command("autorig humanoid");
    for (const char *line : {"autorig mark Chin 0 1.55 0", "autorig mark Groin 0 0.88 0", "autorig mark LeftWrist -0.7 1.42 0",
                             "autorig mark LeftElbow -0.45 1.42 0", "autorig mark LeftKnee -0.1 0.48 0"})
      big.command(line);
    big.command("autorig build");
    CHECK(big.scene().find_by_name("LeftLowerArm") != nullptr);
    for (int i = 0; i < 4000 && big.skin_job_running_for_test(); i++) big.step_frame_headless();
    GameObject *body = big.scene().find_by_name("Mannequin");
    CHECK(body && r81_partition_error(*body->mesh_filter()->mesh) < 1e-3f && body->mesh_filter()->mesh->find_group("LeftHand") >= 0);
    big.command("undo");  // the bind (and the rig too, when the bind landed in the frame right after Build)
    body = big.scene().find_by_name("Mannequin");
    CHECK(body && body->mesh_filter()->mesh->find_group("LeftHand") < 0);
    /* Starting again on the same mesh brings the markers back. */
    big.command("select Mannequin");
    big.command("autorig humanoid");
    CHECK(big.autorig_for_test().markers.size() == 8);
  });
}

static void tests_round83_to_round85() {
  /* ---------------------------------------------------------------- round 83: keyframe animation (task 0059) */
  test("animation: Constant holds, Linear interpolates, Auto passes through every key without overshooting, and clips round-trip", [] {
    AnimTrack t;
    t.set_key(0, 0), t.set_key(10, 10), t.set_key(20, 0);
    float worst = 0.0f;
    for (float f = 0; f <= 20.0f; f += 0.25f) worst = std::max(worst, t.sample(f));
    CHECK(std::fabs(t.sample(10) - 10.0f) < 1e-6f && worst <= 10.0f + 1e-5f);  // through the peak, never above it
    /* Rising then rising more: the span between stays within its two keys. */
    AnimTrack m;
    m.set_key(0, 0), m.set_key(10, 1), m.set_key(20, 10);
    bool inside = true;
    for (float f = 10; f <= 20.0f; f += 0.25f) inside = inside && m.sample(f) >= 1.0f - 1e-5f && m.sample(f) <= 10.0f + 1e-5f;
    CHECK(inside);
    t.keys[0].interp = AnimLinear;
    CHECK(std::fabs(t.sample(5) - 5.0f) < 1e-5f);
    t.keys[0].interp = AnimConstant;
    CHECK(t.sample(9.9f) == 0.0f && t.sample(10.0f) == 10.0f);
    CHECK(t.sample(-5) == 0.0f && t.sample(50) == 0.0f);  // held outside the keys
    AnimationClip c;
    c.name = "Walk", c.frame_rate = 30, c.length = 48, c.loop = false;
    c.track("Hips/Left Leg", "Rotation", 2).set_key(12, 45.5f, AnimLinear);
    c.track("", "Light.Intensity", 0).set_key(3, 2.0f);
    AnimationClip back;
    CHECK(load_clip_text(save_clip_text(c), back));
    CHECK(back.frame_rate == 30 && back.length == 48 && !back.loop && back.tracks.size() == 2 && back.tracks[0].path == "Hips/Left Leg" &&
          back.tracks[0].keys[0].value == 45.5f && back.tracks[0].keys[0].interp == AnimLinear && back.tracks[1].path.empty());
    CHECK(wrap_frame(70, 60, 0) == 10.0f && wrap_frame(70, 60, 1) == 60.0f && wrap_frame(70, 60, 2) == 50.0f);
  });

  /* A box with a lid, for the editor tests. */
  auto box_with_lid = [](Editor &ed) {
    std::remove(resolve_asset_path("Assets/Animations/R83Box.anim").c_str());
    std::remove(resolve_asset_path("Assets/Animations/R83Spin.anim").c_str());
    GameObject *box = ed.scene().create("R83Box");
    GameObject *lid = ed.scene().create("Lid", box);
    lid->set_local_position({0, 2, 0});
    ed.command("select R83Box");
    ed.mark_changed_for_test("R83 box");
    ed.step_frame_headless();
    return box;
  };

  test("animation: the Animation window's clip on a box - keys on the lid, Preview scrubs without undo steps and puts the pose back", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    box_with_lid(ed);
    ed.command("anim new");
    CHECK(ed.scene().find_by_name("R83Box")->get<Animation>() && ed.anim_clip_for_test() &&
          fs::exists(resolve_asset_path("Assets/Animations/R83Box.anim")));
    ed.command("anim key Lid Position 1 0 0");
    ed.command("anim key Lid Position 1 30 1");
    ed.step_frame_headless();
    const size_t steps = ed.undo_steps_for_test();
    ed.command("anim preview on");
    for (int f : {0, 15, 30}) {
      ed.command("anim frame " + std::to_string(f));
      ed.step_frame_headless();
    }
    ed.command("anim frame 15");
    GameObject *lid = ed.scene().find_by_name("Lid");
    std::printf("    lid at frame 15: y = %.3f; undo steps %zu -> %zu\n", lid->local().position.y, steps, ed.undo_steps_for_test());
    CHECK(std::fabs(lid->local().position.y - 0.5f) < 1e-4f);
    CHECK(ed.undo_steps_for_test() == steps);  // scrubbing is no edit
    ed.command("anim preview off");
    CHECK(std::fabs(ed.scene().find_by_name("Lid")->local().position.y - 2.0f) < 1e-6f);  // back where it was
    /* The file has the keys. */
    AnimationClip back;
    std::string text;
    CHECK(fs::read_file(resolve_asset_path("Assets/Animations/R83Box.anim"), text) && load_clip_text(text, back));
    CHECK(back.find("Lid", "Position", 1) && back.find("Lid", "Position", 1)->keys.size() == 2);
  });

  test("animation: Record turns a move into keys at the playhead (one undo step takes them back); renaming the clip keeps it playing", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    box_with_lid(ed);
    ed.command("anim new");
    ed.command("anim record on");
    ed.command("anim frame 20");
    ed.step_frame_headless();
    GameObject *lid = ed.scene().find_by_name("Lid");
    lid->set_local_position({0.5f, 2.0f, 0});
    ed.mark_changed_for_test("Move Lid");
    ed.step_frame_headless();
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack *x = clip ? clip->find("Lid", "Position", 0) : nullptr;
    std::printf("    recorded: %s\n", x ? strprintf("Lid x key at %g = %g", x->keys[0].frame, x->keys[0].value).c_str() : "nothing");
    CHECK(x && x->keys.size() == 1 && x->keys[0].frame == 20.0f && x->keys[0].value == 0.5f);
    CHECK(clip && clip->find("Lid", "Position", 1) && !clip->find("", "Position", 0));  // the lid's three axes, the box untouched
    ed.command("undo");
    clip = ed.anim_clip_for_test();
    CHECK(clip && !clip->find("Lid", "Position", 0));
    /* Rename the clip in the Project window: the Animation component follows. */
    ed.command("redo");
    ed.command("renameasset Assets/Animations/R83Box.anim R83Spin");
    ed.step_frame_headless();
    const Animation *an = ed.scene().find_by_name("R83Box")->get<Animation>();
    std::printf("    after the rename: '%s'\n", an ? an->clip.c_str() : "-");
    CHECK(an && an->clip == "Assets/Animations/R83Spin.anim" && clip_asset(an->clip));
  });

  test("animation: in Play the Animation component turns a bone, and the skin follows", [] {
    /* The component on its own (a fixed step), then in the editor's Play. */
    Scene s;
    GameObject *root = s.create("R83Arm");
    GameObject *bone = s.create("Bone", root);
    std::remove(resolve_asset_path("Assets/Animations/R83Arm.anim").c_str());
    AnimationClipPtr c = create_clip_asset("Assets/Animations/R83Arm.anim", "R83Arm");
    CHECK(c != nullptr);
    if (!c) return;
    c->track("Bone", "Rotation", 0).set_key(0, 0, AnimLinear);
    c->track("Bone", "Rotation", 0).set_key(60, 90);
    Animation *an = root->add<Animation>();
    an->clip = c->asset_path;
    PlayContext ctx;
    ctx.scene = &s;
    an->start(ctx);
    ctx.dt = 0.5f;  // 30 frames at 60 per second
    an->update(ctx);
    std::printf("    after half a second: the bone at %.2f degrees\n", bone->local().euler_hint.x);
    CHECK(std::fabs(bone->local().euler_hint.x - 45.0f) < 1e-3f);
    /* The editor: the Blender tube's Upper bone, keyed, moves its half of the mesh in Play. */
    Editor ed;
    ed.init_headless(1000, 700);
    ImportResult r;
    CHECK(import_model("tests/fixtures/rig_tube.glb", r));
    instantiate_import(ed.scene(), r, "Rig Import", nullptr);
    GameObject *tube = ed.scene().find_by_name("Tube");
    GameObject *arm = tube ? ed.scene().find_by_name(tube->get<SkinModifier>()->object) : nullptr;
    CHECK(arm != nullptr);
    if (!arm) return;
    std::remove(resolve_asset_path("Assets/Animations/R83Tube.anim").c_str());
    AnimationClipPtr bend = create_clip_asset("Assets/Animations/R83Tube.anim", "R83Tube");
    const std::string path = anim_path(*arm, *ed.scene().find_by_name("Upper"));
    bend->track(path, "Rotation", 0).set_key(0, 0, AnimLinear);
    bend->track(path, "Rotation", 0).set_key(6, 60, AnimConstant);
    arm->add<Animation>()->clip = bend->asset_path;
    ed.mark_changed_for_test("R83 tube");
    ed.step_frame_headless();
    const std::vector<Vec3> rest = tube->evaluated_mesh()->positions;
    ed.command("play");
    const double t0 = now_seconds();
    while ((ed.scene_camera_for_test().animating || now_seconds() - t0 < 0.6) && now_seconds() - t0 < 20.0)
      ed.step_frame_headless();  // (until the camera's turn ends: a sanitizer build's frames are slow)
    tube = ed.scene().find_by_name("Tube");
    float moved = 0.0f;
    for (size_t v = 0; v < rest.size(); v++) moved = std::max(moved, length(tube->evaluated_mesh()->positions[v] - rest[v]));
    std::printf("    in Play the tube's vertices moved up to %.3f\n", moved);
    CHECK(moved > 0.1f);
    ed.command("stop");
  });

  test("animation: the dopesheet - clicking the ruler moves the playhead, dragging a key moves it in time, Delete removes it", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    box_with_lid(ed);
    ed.command("layout Animation");  // (a wide Animation window: its toolbar whole)
    ed.command("anim new");
    ed.command("anim key Lid Position 1 10 1");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    Recti sheet, ruler;
    CHECK(ed.button_rect_for_test("anim_sheet", sheet) && ed.button_rect_for_test("anim_ruler", ruler));
    if (sheet.w <= 0) return;
    const float end = std::max(30.0f, ed.anim_clip_for_test()->end_frame()) * 1.1f;  // (the sheet's span: the clip and a tenth more)
    auto x_of = [&](float f) { return sheet.x + (int)std::lround(f / end * (float)sheet.w); };
    auto click = [&](int x, int y, bool drag_to = false, int x2 = 0) {
      platform::Event m, d, mv, u;
      m.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, mv.type = platform::EventType::MouseMove, u.type = platform::EventType::MouseUp;
      m.x = d.x = x, m.y = d.y = mv.y = u.y = y;
      mv.x = u.x = drag_to ? x2 : x;
      ed.step_frame_headless({m});
      ed.step_frame_headless({d});
      if (drag_to) ed.step_frame_headless({mv});
      ed.step_frame_headless({u});
      ed.step_frame_headless();
    };
    click(x_of(20), ruler.y + ruler.h / 2);
    std::printf("    the playhead after clicking the ruler at 20: %g\n", ed.anim_for_test().frame);
    CHECK(std::fabs(ed.anim_for_test().frame - 20.0f) <= 1.0f);
    const int row = sheet.y + ed.ui_for_test().row_h() / 2;  // the first (only) track
    click(x_of(10), row, true, x_of(16));
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack *t = clip ? clip->find("Lid", "Position", 1) : nullptr;
    std::printf("    the key after dragging: frame %g\n", t && !t->keys.empty() ? t->keys[0].frame : -1.0f);
    CHECK(t && t->keys.size() == 1 && std::fabs(t->keys[0].frame - 16.0f) <= 1.0f);
    platform::Event del;
    del.type = platform::EventType::KeyDown, del.key = platform::KEY_DELETE, del.x = sheet.x + sheet.w / 2, del.y = row;
    ed.step_frame_headless({del});
    ed.step_frame_headless();
    clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Lid", "Position", 1) && clip->find("Lid", "Position", 1)->keys.empty());
  });
  test("animation: names with spaces survive the file; Ping Pong, Once, Clamp and a negative Speed wrap as they should", [] {
    AnimationClip c;
    c.track("Lamp Post/Bulb", "Light.Spot Angle", 0).set_key(5, 40.0f);
    c.track("Lamp Post/Bulb", "Light.Spot Angle", 0).set_key(10, 60.0f, AnimConstant);
    AnimationClip back;
    CHECK(load_clip_text(save_clip_text(c), back));
    const AnimTrack *t = back.find("Lamp Post/Bulb", "Light.Spot Angle", 0);
    CHECK(back.tracks.size() == 1 && t && t->keys.size() == 2 && t->keys[1].value == 60.0f && t->keys[0].interp == AnimAuto);
    AnimationClip bad;
    CHECK(load_clip_text("blendity_anim 1\ntrack\t0\tPosition\tA\nkey 12 nan 0\nkey 3 1.5 1\n", bad));
    CHECK(bad.tracks.size() == 1 && bad.tracks[0].keys.size() == 1 && bad.tracks[0].keys[0].frame == 3.0f);  // the bad line: no key
    CHECK(wrap_frame(90, 60, 2) == 30.0f && wrap_frame(130, 60, 2) == 10.0f);  // ping pong: back down, then up again
    CHECK(wrap_frame(-10, 60, 0) == 50.0f && wrap_frame(-10, 60, 2) == 10.0f);  // backwards
    CHECK(wrap_frame(75, 60, 1) == 60.0f && wrap_frame(75, 60, 3) == 60.0f && wrap_frame(-5, 60, 3) == 0.0f);
  });

  test("animation: Record keys only real changes - a rename or a new child keys nothing - and Preview puts back only what it moved", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    box_with_lid(ed);
    GameObject *cube = ed.scene().create("R83Other");
    cube->set_local_position({5, 0, 0});
    ed.command("select R83Box");
    ed.mark_changed_for_test("R83 other");
    ed.step_frame_headless();
    ed.command("anim new");
    ed.command("anim key Lid Position 1 0 0");
    ed.command("anim key Lid Position 1 30 1");
    ed.command("anim record on");
    ed.command("anim frame 15");
    ed.step_frame_headless();
    /* A rename and a new child: no keys. */
    ed.scene().find_by_name("Lid")->name = "Lid2";
    ed.mark_changed_for_test("Rename");
    ed.step_frame_headless();
    ed.scene().create("Handle", ed.scene().find_by_name("R83Box"))->set_local_position({0, 3, 0});
    ed.mark_changed_for_test("Add child");
    ed.step_frame_headless();
    AnimationClipPtr clip = ed.anim_clip_for_test();
    size_t keys = 0;
    for (const AnimTrack &t : clip->tracks) keys += t.keys.size();
    std::printf("    after a rename and a new child: %zu keys in %zu tracks\n", keys, clip->tracks.size());
    CHECK(keys == 2 && clip->tracks.size() == 1);
    ed.scene().find_by_name("Lid2")->name = "Lid";
    ed.mark_changed_for_test("Rename back");
    ed.step_frame_headless();
    /* The unrelated cube moved while previewing stays moved; the lid goes back; an undo after that doesn't bring the
     * previewed pose back. */
    ed.command("anim record off");
    ed.scene().find_by_name("R83Other")->set_local_position({7, 0, 0});
    ed.mark_changed_for_test("Move other");
    ed.step_frame_headless();
    ed.command("anim preview off");
    CHECK(ed.scene().find_by_name("R83Other")->local().position.x == 7.0f && std::fabs(ed.scene().find_by_name("Lid")->local().position.y - 2.0f) < 1e-6f);
    ed.scene().find_by_name("R83Other")->set_local_position({9, 0, 0});
    ed.mark_changed_for_test("Move other again");
    ed.step_frame_headless();
    ed.command("undo");
    std::printf("    after the undo: other x = %g, lid y = %g\n", ed.scene().find_by_name("R83Other")->local().position.x, ed.scene().find_by_name("Lid")->local().position.y);
    CHECK(ed.scene().find_by_name("R83Other")->local().position.x == 7.0f && std::fabs(ed.scene().find_by_name("Lid")->local().position.y - 2.0f) < 1e-6f);
  });

  test("animation: Preview is refused in Play, a new scene clears the window, and an undo after renaming the clip still finds it", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    box_with_lid(ed);
    ed.command("anim new");
    ed.command("anim key Lid Position 1 10 1");
    ed.step_frame_headless();
    ed.command("play");
    ed.command("anim preview on");
    CHECK(!ed.anim_for_test().preview);
    ed.command("stop");
    /* Rename, then undo a step made before it: the Animation component (restored from before) still finds the clip. */
    ed.command("anim key Lid Position 1 20 2");
    ed.step_frame_headless();
    ed.command("renameasset Assets/Animations/R83Box.anim R83Spin");
    ed.step_frame_headless();
    ed.command("undo");  // the second key
    ed.step_frame_headless();
    AnimationClipPtr clip = ed.anim_clip_for_test();
    std::printf("    after rename + undo: clip %s, %zu key(s)\n", clip ? clip->asset_path.c_str() : "-", clip && !clip->tracks.empty() ? clip->tracks[0].keys.size() : 0);
    CHECK(clip && clip->asset_path == "Assets/Animations/R83Spin.anim" && clip->tracks.size() == 1 && clip->tracks[0].keys.size() == 1);
    ed.command("newscene");
    CHECK(!ed.anim_for_test().preview && ed.anim_for_test().selected.empty());
  });
  /* ---------------------------------------------------------------- round 85: the curve editor (task 0061) */
  test("curves: Free Smooth leaves a key at its slope both sides, Broken at each side's own, Flat level; files keep them", [] {
    auto slope_after = [](const AnimTrack &t, float f) { return (t.sample(f + 0.001f) - t.sample(f)) / 0.001f; };
    auto slope_before = [](const AnimTrack &t, float f) { return (t.sample(f) - t.sample(f - 0.001f)) / 0.001f; };
    AnimTrack t;
    t.path = "Lid", t.property = "Position", t.axis = 1;
    t.set_key(0, 0), t.set_key(10, 5), t.set_key(20, 0);
    t.keys[1].tangent = TanFree, t.keys[1].in_slope = t.keys[1].out_slope = 2.0f;
    std::printf("    Free Smooth 2: slope %.3f before, %.3f after\n", slope_before(t, 10), slope_after(t, 10));
    CHECK(std::fabs(slope_before(t, 10) - 2.0f) < 0.02f && std::fabs(slope_after(t, 10) - 2.0f) < 0.02f);
    t.keys[1].tangent = TanBroken, t.keys[1].in_slope = 1.0f, t.keys[1].out_slope = -3.0f;
    CHECK(std::fabs(slope_before(t, 10) - 1.0f) < 0.02f && std::fabs(slope_after(t, 10) + 3.0f) < 0.02f);
    t.keys[1].tangent = TanFlat;
    CHECK(std::fabs(slope_before(t, 10)) < 0.02f && std::fabs(slope_after(t, 10)) < 0.02f);
    t.keys[1].tangent = TanBroken;
    AnimationClip c;
    c.tracks.push_back(t);
    AnimationClip back;
    CHECK(load_clip_text(save_clip_text(c), back) && back.tracks.size() == 1);
    const AnimKey &k = back.tracks[0].keys[1];
    CHECK(k.tangent == TanBroken && k.in_slope == 1.0f && k.out_slope == -3.0f && back.tracks[0].keys[0].tangent == TanAuto);
    /* A task-0059 file (no tangents) loads with Clamped Auto keys. */
    AnimationClip old;
    CHECK(load_clip_text("blendity_anim 1\ntrack\t1\tPosition\tLid\nkey 0 0 0\nkey 30 1 0\n", old));
    CHECK(old.tracks.size() == 1 && old.tracks[0].keys.size() == 2 && old.tracks[0].keys[1].tangent == TanAuto);
  });

  test("curves: in the Curves view dragging a key up raises its value, dragging its handle sets the slope (Free Smooth); each one undo step", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    box_with_lid(ed);
    ed.command("layout Animation");  // (a wide Animation window: its toolbar whole)
    ed.command("anim new");
    ed.command("anim key Lid Position 1 0 0");
    ed.command("anim key Lid Position 1 20 1");
    ed.command("anim key Lid Position 1 40 0");
    ed.step_frame_headless();
    /* Into the Curves view: the toolbar's Curves button. */
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    Recti cb;
    CHECK(ed.button_rect_for_test("Curves", cb));
    auto mouse = [&](int x, int y, int x2, int y2) {
      platform::Event m, d, mv, u;
      m.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, mv.type = platform::EventType::MouseMove, u.type = platform::EventType::MouseUp;
      m.x = d.x = x, m.y = d.y = y, mv.x = u.x = x2, mv.y = u.y = y2;
      ed.step_frame_headless({m});
      ed.step_frame_headless({d});
      ed.step_frame_headless({mv});
      ed.step_frame_headless({u});
      ed.step_frame_headless();
    };
    mouse(cb.x + cb.w / 2, cb.y + cb.h / 2, cb.x + cb.w / 2, cb.y + cb.h / 2);
    CHECK(ed.anim_for_test().curves);
    int kx = 0, ky = 0;
    CHECK(ed.anim_curve_point_for_test(0, 20, -1, kx, ky));
    const size_t steps = ed.undo_steps_for_test();
    mouse(kx, ky, kx, ky - 40);  // the middle key, 40 px up
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const float raised = clip->tracks[0].keys[1].value;
    std::printf("    the key after dragging it up: frame %g, value %.3f (was 1)\n", clip->tracks[0].keys[1].frame, raised);
    CHECK(raised > 1.05f && clip->tracks[0].keys[1].frame == 20.0f);
    /* Its out handle (the key is selected now): dragged down to the right, a falling slope. */
    int hx = 0, hy = 0;
    ed.step_frame_headless();
    CHECK(ed.anim_curve_point_for_test(0, 20, 1, hx, hy));
    mouse(hx, hy, hx, hy + 60);
    clip = ed.anim_clip_for_test();
    const AnimKey &k = clip->tracks[0].keys[1];
    std::printf("    after the handle: tangent mode %d, slope %.4f per frame\n", k.tangent, k.in_slope);
    CHECK(k.tangent == TanFree && k.in_slope < -0.001f && k.in_slope == k.out_slope);
    CHECK(ed.undo_steps_for_test() == steps + 2);
    ed.command("undo");  // the handle
    clip = ed.anim_clip_for_test();
    CHECK(clip->tracks[0].keys[1].tangent == TanAuto && std::fabs(clip->tracks[0].keys[1].value - raised) < 1e-5f);
    ed.command("undo");  // the move
    clip = ed.anim_clip_for_test();
    CHECK(std::fabs(clip->tracks[0].keys[1].value - 1.0f) < 1e-5f);
    /* The console's tangents. */
    ed.command("anim tangent Lid Position 1 20 broken 0.5 -0.25");
    clip = ed.anim_clip_for_test();
    CHECK(clip->tracks[0].keys[1].tangent == TanBroken && clip->tracks[0].keys[1].in_slope == 0.5f && clip->tracks[0].keys[1].out_slope == -0.25f);
  });
  test("curves: moving two keys of one track onto each other's frames keeps both; zooming far in on a value of 100 doesn't hang; a clip switched mid-drag gets no edit", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    box_with_lid(ed);
    ed.command("layout Animation");  // (a wide Animation window: its toolbar whole)
    ed.command("anim new");
    ed.command("anim key Lid Position 1 0 0");
    ed.command("anim key Lid Position 1 20 1");
    ed.command("anim key Lid Position 1 40 2");
    ed.step_frame_headless();
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    Recti cb;
    CHECK(ed.button_rect_for_test("Curves", cb));
    auto ev = [](platform::EventType type, int x, int y, int mods = 0) {
      platform::Event e;
      e.type = type, e.x = x, e.y = y, e.mods = mods;
      return e;
    };
    auto click = [&](int x, int y, int mods = 0) {
      ed.step_frame_headless({ev(platform::EventType::MouseMove, x, y, mods)});
      ed.step_frame_headless({ev(platform::EventType::MouseDown, x, y, mods)});
      ed.step_frame_headless({ev(platform::EventType::MouseUp, x, y, mods)});
      ed.step_frame_headless();
    };
    click(cb.x + cb.w / 2, cb.y + cb.h / 2);
    CHECK(ed.anim_for_test().curves);
    int x0 = 0, y0 = 0, x20 = 0, y20 = 0;
    CHECK(ed.anim_curve_point_for_test(0, 0, -1, x0, y0) && ed.anim_curve_point_for_test(0, 20, -1, x20, y20));
    click(x0, y0);
    click(x20, y20, platform::MOD_SHIFT);
    CHECK(ed.anim_for_test().selected.size() == 2);
    /* Both 20 frames later: the key from 0 lands where the one from 20 was, that one where 40 was. */
    ed.step_frame_headless({ev(platform::EventType::MouseMove, x0, y0)});
    ed.step_frame_headless({ev(platform::EventType::MouseDown, x0, y0)});
    ed.step_frame_headless({ev(platform::EventType::MouseMove, x20, y0)});
    ed.step_frame_headless({ev(platform::EventType::MouseUp, x20, y0)});
    ed.step_frame_headless();
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack &t = clip->tracks[0];
    std::printf("    after the move: %zu keys:", t.keys.size());
    for (const AnimKey &k : t.keys) std::printf(" (%g, %g)", k.frame, k.value);
    std::printf("\n");
    CHECK(t.keys.size() == 2 && t.key_at(20) >= 0 && t.key_at(40) >= 0);
    CHECK(t.key_at(20) >= 0 && t.keys[(size_t)t.key_at(20)].value == 0.0f && t.keys[(size_t)t.key_at(40)].value == 1.0f);
    CHECK(ed.anim_for_test().selected.size() == 2);
    ed.command("undo");
    CHECK(ed.anim_clip_for_test()->tracks[0].keys.size() == 3);

    /* Zooming far in round a value of 100: the axis stops at a hair, and every frame still draws. */
    ed.command("anim key Lid Position 1 20 100");
    ed.step_frame_headless();
    int kx = 0, ky = 0;
    CHECK(ed.anim_curve_point_for_test(0, 20, -1, kx, ky));
    for (int i = 0; i < 300; i++) {
      platform::Event w = ev(platform::EventType::Wheel, kx, ky);
      w.wheel_y = 3;
      ed.step_frame_headless({w});
    }
    const float span = ed.anim_for_test().v_max - ed.anim_for_test().v_min;
    std::printf("    the value axis after 300 wheel steps in: %g\n", span);
    CHECK(span >= 1e-4f && std::isfinite(span));

    /* A drag under way when another clip comes in: the new clip isn't edited, the old one isn't either. */
    AnimationClipPtr before = ed.anim_clip_for_test();
    const std::string before_text = save_clip_text(*before);
    ed.step_frame_headless({ev(platform::EventType::MouseMove, kx, ky)});
    ed.step_frame_headless({ev(platform::EventType::MouseDown, kx, ky)});
    ed.step_frame_headless({ev(platform::EventType::MouseMove, kx, ky - 50)});
    ed.command("anim new");
    AnimationClipPtr other = ed.anim_clip_for_test();
    CHECK(other && other != before);
    const std::string other_text = save_clip_text(*other);
    ed.step_frame_headless({ev(platform::EventType::MouseMove, kx, ky - 60)});
    ed.step_frame_headless({ev(platform::EventType::MouseUp, kx, ky - 60)});
    ed.step_frame_headless();
    CHECK(save_clip_text(*ed.anim_clip_for_test()) == other_text);
    CHECK(save_clip_text(*before) == before_text);
    CHECK(ed.anim_for_test().drag == 0);
  });

  test("curves: anim tangent with slopes is one undo step; an unknown mode changes nothing", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    box_with_lid(ed);
    ed.command("layout Animation");  // (a wide Animation window: its toolbar whole)
    ed.command("anim new");
    ed.command("anim key Lid Position 1 0 0");
    ed.command("anim key Lid Position 1 20 1");
    ed.command("anim key Lid Position 1 40 0");
    ed.step_frame_headless();
    const size_t steps = ed.undo_steps_for_test();
    ed.command("anim tangent Lid Position 1 20 free 0.75");
    ed.step_frame_headless();
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip->tracks[0].keys[1].tangent == TanFree && clip->tracks[0].keys[1].in_slope == 0.75f && clip->tracks[0].keys[1].out_slope == 0.75f);
    CHECK(ed.undo_steps_for_test() == steps + 1);
    ed.command("anim tangent Lid Position 1 20 wobbly");
    ed.step_frame_headless();
    CHECK(ed.undo_steps_for_test() == steps + 1 && ed.anim_clip_for_test()->tracks[0].keys[1].tangent == TanFree);
    ed.command("anim tangent Lid Position 1 20 broken 1e30 -1e30");
    ed.step_frame_headless();
    CHECK(ed.anim_clip_for_test()->tracks[0].keys[1].in_slope == 1e6f && ed.anim_clip_for_test()->tracks[0].keys[1].out_slope == -1e6f);
    ed.command("undo");
    ed.command("undo");
    CHECK(ed.anim_clip_for_test()->tracks[0].keys[1].tangent == TanAuto);
  });
}

static void tests_round86_to_round100() {
  /* ---------------------------------------------------------------- round 86: the clip sequencer (task 0062) */
  /* Two clips on a lid: Up raises it from 0 to 6 over 60 frames (linear), Spin turns it from 0 to 90 degrees. */
  auto seq_clips = [] {
    for (const char *f : {"Assets/Animations/R86Up.anim", "Assets/Animations/R86Spin.anim", "Assets/Animations/R86Hold.anim"})
      std::remove(resolve_asset_path(f).c_str());
    clear_clip_assets();
    AnimationClipPtr up = create_clip_asset("Assets/Animations/R86Up.anim", "R86Up");
    up->track("Lid", "Position", 1).set_key(0, 0, AnimLinear);
    up->track("Lid", "Position", 1).set_key(60, 6, AnimLinear);
    up->length = 60, up->touch();
    AnimationClipPtr spin = create_clip_asset("Assets/Animations/R86Spin.anim", "R86Spin");
    spin->track("Lid", "Rotation", 1).set_key(0, 0, AnimLinear);
    spin->track("Lid", "Rotation", 1).set_key(60, 90, AnimLinear);
    spin->track("Lid", "Position", 1).set_key(0, 10, AnimConstant);
    spin->length = 60, spin->touch();
    AnimationClipPtr hold = create_clip_asset("Assets/Animations/R86Hold.anim", "R86Hold");
    hold->track("Lid", "Position", 1).set_key(0, -1, AnimConstant);
    hold->length = 60, hold->touch();
    save_dirty_clip_assets();
  };

  test("sequencer: one clip gives its own values (trimmed, at its speed); an overlap crossfades; a higher track wins", [=] {
    seq_clips();
    Sequence s;
    s.tracks.resize(2);
    SeqInstance a;
    a.clip = "Assets/Animations/R86Up.anim", a.name = "Up", a.start = 0, a.trim_in = 30, a.speed = 2;  // frames 30-60 of Up in 15 frames
    s.tracks[0].items.push_back(a);
    AnimValues v;
    sample_sequence(s, 5, v);
    const float *y = v.get("Lid", "Position", 1);
    std::printf("    trimmed at 30, speed 2, sequence frame 5: %.3f (Up at frame 40 is 4)\n", y ? *y : -99.0f);
    CHECK(y && std::fabs(*y - 4.0f) < 1e-4f);
    CHECK(std::fabs(a.duration(clip_asset(a.clip).get()) - 15.0f) < 1e-4f);
    /* Up from 0 for 60 frames, Spin from 40: the overlap 40-60 crossfades from Up to Spin. */
    s.tracks[0].items[0] = a;
    s.tracks[0].items[0].trim_in = 0, s.tracks[0].items[0].speed = 1;
    SeqInstance b;
    b.clip = "Assets/Animations/R86Spin.anim", b.name = "Spin", b.start = 40;
    s.tracks[0].items.push_back(b);
    v.clear();
    sample_sequence(s, 50, v);
    y = v.get("Lid", "Position", 1);
    const float *ry = v.get("Lid", "Rotation", 1);
    /* Halfway through the overlap: Up's 5 and Spin's 10 half and half; the rotation only Spin has is Spin's 15. */
    std::printf("    at 50 (halfway through the overlap): y %.3f (7.5), rotation %.3f (15)\n", y ? *y : -99.0f, ry ? *ry : -99.0f);
    CHECK(y && std::fabs(*y - 7.5f) < 1e-3f && ry && std::fabs(*ry - 15.0f) < 1e-3f);
    v.clear();
    sample_sequence(s, 70, v);
    CHECK(v.get("Lid", "Position", 1) && *v.get("Lid", "Position", 1) == 10.0f);  // after the overlap: Spin alone
    /* Hold on the track above, at 45-105: its -1 wins over the crossfade. */
    SeqInstance h;
    h.clip = "Assets/Animations/R86Hold.anim", h.name = "Hold", h.start = 45;
    s.tracks[1].items.push_back(h);
    v.clear();
    sample_sequence(s, 50, v);
    CHECK(*v.get("Lid", "Position", 1) == -1.0f && std::fabs(*v.get("Lid", "Rotation", 1) - 15.0f) < 1e-3f);
    /* Rotations blend the short way round: 350 to 10 through 0, not 180. */
    CHECK(std::fabs(blend_anim_value("Rotation", 350.0f, 10.0f, 0.5f) - 360.0f) < 1e-3f && blend_anim_value("Position", 350.0f, 10.0f, 0.5f) == 180.0f);
  });

  test("sequencer: a .seq round-trips; moving a clip's file keeps the sequence on it; odd lines are refused", [=] {
    seq_clips();
    Sequence s;
    s.name = "R86";
    s.tracks.resize(1);
    s.tracks[0].name = "Body Moves";
    SeqInstance a;
    a.clip = "Assets/Animations/R86Up.anim", a.name = "Up and away", a.start = 12, a.trim_in = 3, a.trim_out = 50, a.speed = 1.5f;
    s.tracks[0].items.push_back(a);
    s.triggers.push_back({"J", "Up and away", 0.4f});
    Sequence back;
    CHECK(load_sequence_text(save_sequence_text(s), back));
    CHECK(back.tracks.size() == 1 && back.tracks[0].name == "Body Moves" && back.tracks[0].items.size() == 1);
    const SeqInstance &i = back.tracks[0].items[0];
    CHECK(i.clip == a.clip && i.name == a.name && i.start == 12 && i.trim_in == 3 && i.trim_out == 50 && i.speed == 1.5f);
    CHECK(back.triggers.size() == 1 && back.triggers[0].key == "J" && back.triggers[0].instance == "Up and away" && back.triggers[0].blend == 0.4f);
    Sequence odd;
    CHECK(load_sequence_text("blendity_seq 1\nrate -5\ntrack T\nclip nan 0 -1 1\tA\tx.anim\nclip 0 0 -1 0\tB\ty.anim\nclip 1 2\nclip 0 0 -1 1\tC\t\ntrigger inf\tJ\tB\n", odd));
    CHECK(odd.frame_rate == 60.0f && odd.tracks.size() == 1 && odd.tracks[0].items.size() == 1 && odd.tracks[0].items[0].speed == 1.0f && odd.triggers.empty());
    CHECK(!load_sequence_text("not a sequence", odd));
    CHECK(trigger_key_code("j") == 'J' && trigger_key_code("Space") == ' ' && trigger_key_code("F5") == platform::KEY_F5 && trigger_key_code("Enter!") == 0);
    /* In the editor: a sequence naming Up, then Up renamed in the Project window. */
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *box = ed.scene().create("R86Box");
    ed.scene().create("Lid", box);
    ed.command("select R86Box");
    ed.step_frame_headless();
    std::remove(resolve_asset_path("Assets/Animations/R86Box Sequence.seq").c_str());
    std::remove(resolve_asset_path("Assets/Animations/R86Rise.anim").c_str());
    ed.command("seq new");
    CHECK(!ed.scene().sequence.empty() && ed.seq_for_test_sequence());  // (the scene's sequence since task 0070)
    ed.command("seq add Assets/Animations/R86Up.anim 0 0");
    ed.step_frame_headless();
    ed.command("renameasset Assets/Animations/R86Up.anim R86Rise");
    ed.step_frame_headless();
    SequencePtr q = ed.seq_for_test_sequence();
    std::printf("    after renaming the clip: the sequence's instance names '%s'\n", q && !q->tracks[0].items.empty() ? q->tracks[0].items[0].clip.c_str() : "-");
    CHECK(q && q->tracks[0].items.size() == 1 && q->tracks[0].items[0].clip == "Assets/Animations/R86Rise.anim");
    std::string text;
    CHECK(fs::read_file(resolve_asset_path(q->asset_path), text) && text.find("R86Rise.anim") != std::string::npos);
    ed.command("renameasset Assets/Animations/R86Rise.anim R86Up");  // (the other tests' clip back)
    ed.step_frame_headless();
  });

  test("sequencer: in Play a trigger's key jumps to its clip, blending from the pose of the moment", [=] {
    seq_clips();
    Scene sc;
    GameObject *root = sc.create("R86Root");
    GameObject *lid = sc.create("Lid", root);
    std::remove(resolve_asset_path("Assets/Animations/R86Play.seq").c_str());
    clear_sequence_assets();
    SequencePtr s = create_sequence_asset("Assets/Animations/R86Play.seq", "R86Play");
    SeqInstance up, hold;
    up.clip = "Assets/Animations/R86Up.anim", up.name = "Up", up.start = 0;
    hold.clip = "Assets/Animations/R86Hold.anim", hold.name = "Hold", hold.start = 100;
    s->tracks[0].items = {up, hold};
    s->triggers.push_back({"J", "Hold", 0.5f});
    s->touch();
    Sequencer *q = root->add<Sequencer>();
    q->sequence = s->asset_path;
    bool j = false;
    PlayContext ctx;
    ctx.scene = &sc;
    ctx.dt = 1.0f / 60.0f;
    ctx.key_down = [&](int k) { return j && k == 'J'; };
    q->start(ctx);
    for (int i = 0; i < 30; i++) q->update(ctx);  // half a second of Up: y 3
    const float before = lid->local().position.y;
    std::printf("    after half a second: y %.3f (3)\n", before);
    CHECK(std::fabs(before - 3.0f) < 0.15f);
    j = true;
    q->update(ctx);  // J: to Hold (-1), over half a second
    const float first = lid->local().position.y;
    for (int i = 0; i < 14; i++) q->update(ctx);
    const float mid = lid->local().position.y;
    for (int i = 0; i < 30; i++) q->update(ctx);  // (J still held: no new jump)
    const float after = lid->local().position.y;
    std::printf("    J pressed: y %.3f, a quarter second on %.3f, after the blend %.3f (-1)\n", first, mid, after);
    CHECK(first < before && first > 2.0f);         // the blend starts from the pose of the moment
    CHECK(mid < first && mid > -1.0f && std::fabs(mid - 1.0f) < 0.2f);  // halfway: (3 + -1) / 2
    CHECK(after == -1.0f && q->frame() > 100.0f);  // Hold's own value, the timeline playing on from Hold
    /* The Animation component steps aside on an object with a Sequencer. */
    Animation *an = root->add<Animation>();
    an->clip = "Assets/Animations/R86Up.anim";
    an->start(ctx);
    an->update(ctx);
    CHECK(lid->local().position.y == -1.0f);
  });

  test("sequencer: in the window, dropping a clip on a track places it, dragging a bar moves it, its end trims it; each one undo step", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *box = ed.scene().create("R86Win");
    ed.scene().create("Lid", box);
    ed.command("select R86Win");
    ed.step_frame_headless();
    std::remove(resolve_asset_path("Assets/Animations/R86Win Sequence.seq").c_str());
    ed.command("window Sequencer");
    ed.command("seq new");
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    const SeqEditorState &st = ed.seq_for_test();
    CHECK(st.lanes.w > 0);
    /* Up dropped on track 2 at about frame 20 (as the Project window's drag would). */
    const int drop_x = ed.seq_for_test().lanes.x + (int)std::lround(20.0f / st.end * (float)st.lanes.w);
    CHECK(ed.seq_drop_clip_for_test(resolve_asset_path("Assets/Animations/R86Up.anim"), drop_x, st.lanes.y + st.lane_h + st.lane_h / 2));
    ed.step_frame_headless();
    SequencePtr q = ed.seq_for_test_sequence();
    CHECK(q && q->tracks.size() == 2 && q->tracks[1].items.size() == 1 && std::fabs(q->tracks[1].items[0].start - 20.0f) <= 1.0f);
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    Recti bar;
    CHECK(ed.button_rect_for_test("seq_bar:R86Up", bar));
    auto drag = [&](int x, int y, int x2, int y2) {
      platform::Event m, d, mv, u;
      m.type = mv.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, u.type = platform::EventType::MouseUp;
      m.x = d.x = x, m.y = d.y = y, mv.x = u.x = x2, mv.y = u.y = y2;
      ed.step_frame_headless({m});
      ed.step_frame_headless({d});
      ed.step_frame_headless({mv});
      ed.step_frame_headless({u});
      ed.step_frame_headless();
    };
    float per_frame = (float)st.lanes.w / st.end;  // (the ruler fits the sequence: measured again after it grows)
    const size_t steps = ed.undo_steps_for_test();
    /* The middle, 30 frames right and up onto track 1. */
    drag(bar.x + bar.w / 2, bar.y + bar.h / 2, bar.x + bar.w / 2 + (int)std::lround(30 * per_frame), bar.y + bar.h / 2 - st.lane_h);
    q = ed.seq_for_test_sequence();
    const float moved = q->tracks[0].items.empty() ? -1.0f : q->tracks[0].items[0].start;
    std::printf("    moved: track 0 starts at %g (about 50)\n", moved);
    CHECK(q->tracks[0].items.size() == 1 && q->tracks[1].items.empty() && std::fabs(moved - 50.0f) <= 1.0f);
    CHECK(ed.undo_steps_for_test() == steps + 1);
    /* The right end, 20 frames left: Up ends at its frame 40. */
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    CHECK(ed.button_rect_for_test("seq_bar:R86Up", bar));
    per_frame = (float)st.lanes.w / st.end;
    drag(bar.right() - 2, bar.y + bar.h / 2, bar.right() - 2 - (int)std::lround(20 * per_frame), bar.y + bar.h / 2);
    q = ed.seq_for_test_sequence();
    const SeqInstance &i = q->tracks[0].items[0];
    std::printf("    trimmed: out %g (about 40), %g frames long\n", i.trim_out, i.duration(clip_asset(i.clip).get()));
    CHECK(std::fabs(i.trim_out - 40.0f) <= 1.0f && std::fabs(i.start - moved) < 1e-4f);
    CHECK(ed.undo_steps_for_test() == steps + 2);
    ed.command("undo");
    q = ed.seq_for_test_sequence();
    CHECK(q->tracks[0].items[0].trim_out < 0.0f);
    ed.command("undo");
    q = ed.seq_for_test_sequence();
    CHECK(q->tracks[1].items.size() == 1 && q->tracks[0].items.empty());
    /* Preview: scrubbing poses the lid, turning it off puts it back, with no undo step. */
    const size_t before_preview = ed.undo_steps_for_test();
    ed.command("seq preview on");
    ed.command("seq frame 50");  // Up's frame 30: y 3
    ed.step_frame_headless();
    GameObject *lid = ed.scene().find_by_name("Lid");
    CHECK(std::fabs(lid->local().position.y - 3.0f) < 1e-3f);
    ed.command("seq preview off");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Lid")->local().position.y == 0.0f && ed.undo_steps_for_test() == before_preview);
    /* Triggers from the console; renaming the clip carries its trigger. */
    ed.command("seq trigger K R86Up 0.3");
    ed.command("seq trigger K Nope");
    ed.command("seq rename R86Up Rise");
    ed.step_frame_headless();
    q = ed.seq_for_test_sequence();
    CHECK(q->triggers.size() == 1 && q->triggers[0].instance == "Rise" && q->triggers[0].blend == 0.3f && q->find("Rise"));
  });
  test("sequencer: a trigger's key is captured by a press (task 0291) - its button waits, the key pressed is taken, one that isn't a trigger key is ignored, Esc keeps the old one", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *box = ed.scene().create("R311Key");
    ed.scene().create("Lid", box);
    ed.command("select R311Key");
    ed.step_frame_headless();
    std::remove(resolve_asset_path("Assets/Animations/R311Key Sequence.seq").c_str());
    ed.command("window Sequencer");
    ed.command("seq new");
    ed.command("seq add Assets/Animations/R86Up.anim 0 0");
    ed.command("seq trigger K R86Up 0.3");
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    using ET = platform::EventType;
    auto ev = [](ET t, int x, int y, int key = 0) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y, e.key = key;
      return e;
    };
    Recti kb;
    const bool drawn = ed.button_rect_for_test("seq:key 0", kb);
    auto press_button = [&] {
      ed.step_frame_headless({ev(ET::MouseMove, kb.x + kb.w / 2, kb.y + kb.h / 2)});
      ed.step_frame_headless({ev(ET::MouseDown, kb.x + kb.w / 2, kb.y + kb.h / 2)});
      ed.step_frame_headless({ev(ET::MouseUp, kb.x + kb.w / 2, kb.y + kb.h / 2)});
    };
    auto key = [&](int k) {
      ed.step_frame_headless({ev(ET::KeyDown, kb.x + kb.w / 2, kb.y + kb.h / 2, k)});
      ed.step_frame_headless({ev(ET::KeyUp, kb.x + kb.w / 2, kb.y + kb.h / 2, k)});
    };
    if (drawn) press_button();
    key(platform::KEY_TAB);  // (not a trigger key: still waiting)
    key(platform::KEY_J);
    SequencePtr q = ed.seq_for_test_sequence();
    const std::string got = q && !q->triggers.empty() ? q->triggers[0].key : "";
    if (drawn) press_button();
    key(platform::KEY_ESCAPE);
    q = ed.seq_for_test_sequence();
    const std::string kept = q && !q->triggers.empty() ? q->triggers[0].key : "";
    std::printf("    the key button drawn %d: Tab ignored, J pressed -> '%s'; again and Esc -> '%s'\n", (int)drawn, got.c_str(), kept.c_str());
    CHECK(drawn && got == "J" && kept == "J");
    /* The review's cases: Ctrl+S while waiting is a save, not the S key; a click elsewhere stops the waiting. */
    if (drawn) press_button();
    {
      platform::Event e = ev(ET::KeyDown, kb.x + kb.w / 2, kb.y + kb.h / 2, platform::KEY_S);
      e.mods = platform::MOD_CTRL;
      ed.step_frame_headless({e});
      ed.step_frame_headless();
    }
    q = ed.seq_for_test_sequence();
    const std::string after_ctrl = q && !q->triggers.empty() ? q->triggers[0].key : "";
    ed.close_dialog_for_test();  // (Ctrl+S saved: an untitled scene asks where; that dialog closed)
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.step_frame_headless({ev(ET::MouseMove, kb.x + kb.w / 2, kb.y + 200), ev(ET::MouseDown, kb.x + kb.w / 2, kb.y + 200)});
    ed.step_frame_headless({ev(ET::MouseUp, kb.x + kb.w / 2, kb.y + 200)});
    key(platform::KEY_K);
    q = ed.seq_for_test_sequence();
    const std::string after_click = q && !q->triggers.empty() ? q->triggers[0].key : "";
    std::printf("    waiting, Ctrl+S -> '%s' (still J); a click elsewhere, then K -> '%s' (still J: no longer waiting)\n", after_ctrl.c_str(), after_click.c_str());
    CHECK(after_ctrl == "J" && after_click == "J");
  });
  test("sequencer: a bar inside another fades in and out within itself; Once holds the last frame; an empty Sequencer leaves the Animation playing", [=] {
    seq_clips();
    Sequence s;
    s.tracks.resize(1);
    SeqInstance a, b;
    a.clip = "Assets/Animations/R86Up.anim", a.name = "Up", a.start = 0;
    b.clip = "Assets/Animations/R86Hold.anim", b.name = "Hold", b.start = 20, b.trim_out = 20;  // 20-40, inside Up's 0-60
    s.tracks[0].items = {a, b};
    AnimValues v;
    sample_sequence(s, 30, v);  // halfway through Hold: Up's 3 and Hold's -1 half and half
    std::printf("    a bar inside another, halfway through it: %.3f (1)\n", *v.get("Lid", "Position", 1));
    CHECK(std::fabs(*v.get("Lid", "Position", 1) - 1.0f) < 1e-3f);
    /* Once: two seconds of a one-second timeline end on Up's last value. */
    Scene sc;
    GameObject *root = sc.create("R86Once");
    GameObject *lid = sc.create("Lid", root);
    std::remove(resolve_asset_path("Assets/Animations/R86Once.seq").c_str());
    SequencePtr q = create_sequence_asset("Assets/Animations/R86Once.seq", "R86Once");
    q->tracks[0].items = {a};
    Sequencer *c = root->add<Sequencer>();
    c->sequence = q->asset_path, c->wrap = 1;
    PlayContext ctx;
    ctx.scene = &sc, ctx.dt = 1.0f / 60.0f;
    c->start(ctx);
    for (int i = 0; i < 120; i++) c->update(ctx);
    std::printf("    Once after two seconds: y %.4f (6)\n", lid->local().position.y);
    CHECK(std::fabs(lid->local().position.y - 6.0f) < 1e-2f);
    /* No sequence named: the Animation component on the same object plays. */
    c->sequence.clear();
    Animation *an = root->add<Animation>();
    an->clip = "Assets/Animations/R86Hold.anim";
    an->start(ctx);
    an->update(ctx);
    CHECK(lid->local().position.y == -1.0f);
  });

  test("sequencer: the two Previews take turns; a huge track number is refused; redo puts an edit back; a renamed folder carries sequences not loaded", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *box = ed.scene().create("R86Turns");
    GameObject *lid = ed.scene().create("Lid", box);
    ed.command("select R86Turns");
    ed.step_frame_headless();
    std::remove(resolve_asset_path("Assets/Animations/R86Turns Sequence.seq").c_str());
    ed.command("seq new");
    ed.command("seq add Assets/Animations/R86Up.anim 0 0");
    ed.step_frame_headless();
    /* Sequencer Preview, then the Animation window's: the first is put away (the scene back) before the second. */
    ed.command("seq preview on");
    ed.command("seq frame 30");
    CHECK(std::fabs(lid->local().position.y - 3.0f) < 1e-3f);
    ed.command("anim preview on");
    CHECK(!ed.seq_for_test().preview && lid->local().position.y == 0.0f);
    ed.command("anim preview off");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Lid")->local().position.y == 0.0f);
    /* Track numbers past the next one up, or not numbers, are refused. */
    const size_t tracks = ed.seq_for_test_sequence()->tracks.size();
    ed.command("seq add Assets/Animations/R86Up.anim 100000000 0");
    ed.command("seq add Assets/Animations/R86Up.anim 1e20 0");
    ed.command("seq add Assets/Animations/R86Up.anim nan 0");
    CHECK(ed.seq_for_test_sequence()->tracks.size() == tracks);
    /* Undo and redo of a sequence edit. */
    ed.command("seq speed R86Up 2");
    ed.step_frame_headless();
    ed.command("undo");
    CHECK(ed.seq_for_test_sequence()->find("R86Up")->speed == 1.0f);
    ed.command("redo");
    CHECK(ed.seq_for_test_sequence()->find("R86Up")->speed == 2.0f);
    /* A folder holding a clip and a sequence that isn't loaded, renamed: the sequence on disk follows the clip. */
    const std::string dir = "Assets/R86Dir", dir2 = "Assets/R86Dir2";
    std::error_code ec;  // (earlier runs' folders: renaming onto one that exists is refused, as Unity does)
    std::filesystem::remove_all(resolve_asset_path(dir), ec);
    std::filesystem::remove_all(resolve_asset_path(dir2), ec);
    fs::make_dirs(resolve_asset_path(dir));
    fs::write_file(resolve_asset_path(dir + "/C.anim"), "blendity_anim 1\ntrack\t1\tPosition\tLid\nkey 0 0 0\n");
    fs::write_file(resolve_asset_path(dir + "/S.seq"), "blendity_seq 1\ntrack T\nclip 0 0 -1 1\tC\t" + dir + "/C.anim\n");
    ed.command("renameasset " + dir + " R86Dir2");
    ed.step_frame_headless();
    std::string text;
    CHECK(fs::read_file(resolve_asset_path(dir2 + "/S.seq"), text));
    const size_t at = text.find("clip");
    std::printf("    the moved sequence names: %s", at == std::string::npos ? "-\n" : text.substr(at).c_str());
    CHECK(text.find(dir2 + "/C.anim") != std::string::npos);
  });
  /* ---------------------------------------------------------------- round 95: the scene's sequence (task 0070) */
  test("global sequencer: one scene sequence plays clips on two objects at once, each bar naming its object; it survives a save and plays in Play", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *a = ed.scene().create("R95A");
    GameObject *la = ed.scene().create("Lid", a);
    GameObject *b = ed.scene().create("R95B");
    GameObject *lb = ed.scene().create("Lid", b);
    ed.step_frame_headless();
    std::remove(resolve_asset_path("Assets/Animations/R95 Sequence.seq").c_str());
    ed.command("seq new R95 Sequence");
    CHECK(!ed.scene().sequence.empty() && ed.seq_for_test_sequence());
    /* Up on A and Hold on B, at the same time on two tracks: each moves its own lid. */
    ed.command("seq add Assets/Animations/R86Up.anim 0 0 R95A");
    ed.command("seq add Assets/Animations/R86Hold.anim 1 0 R95B");
    ed.step_frame_headless();
    SequencePtr q = ed.seq_for_test_sequence();
    CHECK(q && q->tracks[0].items.size() == 1 && q->tracks[0].items[0].target == "R95A" && q->tracks[1].items[0].target == "R95B");
    ed.command("seq preview on");
    ed.command("seq frame 30");
    ed.step_frame_headless();
    std::printf("    at 30: A's lid y %.3f (3), B's lid y %.3f (-1)\n", la->local().position.y, lb->local().position.y);
    CHECK(std::fabs(la->local().position.y - 3.0f) < 1e-3f && std::fabs(lb->local().position.y + 1.0f) < 1e-3f);
    ed.command("seq preview off");
    ed.step_frame_headless();
    CHECK(la->local().position.y == 0.0f && lb->local().position.y == 0.0f);
    /* Two overlapping bars on one track for different objects don't blend: each plays fully. */
    ed.command("seq add Assets/Animations/R86Hold.anim 0 20 R95B");
    ed.step_frame_headless();
    ed.command("seq preview on");
    ed.command("seq frame 30");
    ed.step_frame_headless();
    CHECK(std::fabs(la->local().position.y - 3.0f) < 1e-3f && std::fabs(lb->local().position.y + 1.0f) < 1e-3f);
    ed.command("seq preview off");
    ed.step_frame_headless();
    /* The file keeps the objects; the scene keeps its sequence. */
    std::string text;
    CHECK(fs::read_file(resolve_asset_path(q->asset_path), text) && text.find("\tR95A") != std::string::npos);
    const std::string scene_file = fs::join(test_dir(), "r95.scene");
    CHECK(save_scene(ed.scene(), scene_file));
    Scene back;
    std::string err;
    CHECK(load_scene(scene_file, back, err) && back.sequence == ed.scene().sequence);
    std::remove(scene_file.c_str());
    /* Play: the scene's director moves both lids. */
    /* Half a second of Play on the editor's clock (a 60th a frame): neither a fast build's frames nor a sanitizer's. */
    double play_clock = 5000.0;
    ed.set_clock_for_test(play_clock);
    ed.command("play");
    for (int i = 0; i < 33; i++) play_clock += 1.0 / 60.0, ed.set_clock_for_test(play_clock), ed.step_frame_headless();
    GameObject *pa = ed.scene().find_by_name("R95A");
    const float ya = pa && !pa->children.empty() ? pa->children[0]->local().position.y : -99.0f;
    std::printf("    in Play after half a second: A's lid y %.3f\n", ya);
    CHECK(ya > 0.5f);
    ed.command("stop");
  });
  test("global sequencer: three objects' bars overlapping on one track all play; an object given a bar during Preview is put back; renaming the .seq keeps the scene on it", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *objs[3];
    GameObject *lids[3];
    for (int k = 0; k < 3; k++) {
      objs[k] = ed.scene().create(strprintf("R96O%d", k));
      lids[k] = ed.scene().create("Lid", objs[k]);
    }
    ed.step_frame_headless();
    std::remove(resolve_asset_path("Assets/Animations/R96Seq.seq").c_str());
    std::remove(resolve_asset_path("Assets/Animations/R96Renamed.seq").c_str());
    ed.command("seq new R96Seq");
    ed.command("seq add Assets/Animations/R86Up.anim 0 0 R96O0");
    ed.command("seq add Assets/Animations/R86Hold.anim 0 10 R96O1");
    ed.step_frame_headless();
    ed.command("seq preview on");
    /* An object given a bar while previewing: its lid moves, and is put back with the others. */
    ed.command("seq add Assets/Animations/R86Hold.anim 0 20 R96O2");
    ed.command("seq frame 30");
    ed.step_frame_headless();
    std::printf("    at 30: lids %.2f %.2f %.2f (3, -1, -1)\n", lids[0]->local().position.y, lids[1]->local().position.y, lids[2]->local().position.y);
    CHECK(std::fabs(lids[0]->local().position.y - 3.0f) < 1e-3f && lids[1]->local().position.y == -1.0f && lids[2]->local().position.y == -1.0f);
    ed.command("seq preview off");
    ed.step_frame_headless();
    CHECK(lids[0]->local().position.y == 0.0f && lids[1]->local().position.y == 0.0f && lids[2]->local().position.y == 0.0f);
    /* The .seq renamed in the Project window: the scene follows it. */
    ed.command("renameasset Assets/Animations/R96Seq.seq R96Renamed");
    ed.step_frame_headless();
    std::printf("    the scene's sequence after the rename: '%s'\n", ed.scene().sequence.c_str());
    CHECK(ed.scene().sequence == "Assets/Animations/R96Renamed.seq" && ed.seq_for_test_sequence());
  });
  /* ---------------------------------------------------------------- round 97: dragging stacks into order (task 0071) */
  test("stacks: a modifier's or a filter's header dragged below another moves it there in one undo step; a click still folds it", [] {
    Editor ed;
    ed.init_headless(1400, 1200);  // (round 401: the camera gained rows - its filter list clear of the panel's bottom edge)
    ed.command("layout Default");
    ed.record_buttons_for_test(true);
    using ET = platform::EventType;
    auto at = [](ET t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    /* Drag the header `from` to just below the header `below`'s middle. */
    auto drag = [&](const std::string &from, const std::string &below) {
      Recti a, b;
      if (!ed.button_rect_for_test(from, a) || !ed.button_rect_for_test(below, b)) {
        std::printf("    no header '%s' or '%s'\n", from.c_str(), below.c_str());
        return false;
      }
      const int x = a.x + a.w / 2, y0 = a.y + a.h / 2, y1 = b.y + b.h - 2;
      ed.step_frame_headless({at(ET::MouseMove, x, y0)});
      ed.step_frame_headless({at(ET::MouseDown, x, y0)});
      for (int k = 1; k <= 4; k++) ed.step_frame_headless({at(ET::MouseMove, x, y0 + (y1 - y0) * k / 4)});
      ed.step_frame_headless({at(ET::MouseUp, x, y1)});
      ed.step_frame_headless();
      return true;
    };
    ed.command("select Cube");
    ed.command("component BevelModifier");
    ed.command("component ArrayModifier");
    ed.command("component SmoothModifier");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    auto order = [&] {
      std::string s;
      GameObject *g = ed.scene().find_by_name("Cube");
      for (const auto &c : g->components)
        if (c->is_modifier()) s += std::string(c->type_name()).substr(0, 3);
      return s;
    };
    std::printf("    modifiers: %s\n", order().c_str());
    CHECK(order() == "BevArrSmo");
    GameObject *cube = ed.scene().find_by_name("Cube");
    const bool folded0 = cube->get<BevelModifier>()->ui_expanded;
    CHECK(drag("mod_head0", "mod_head2"));  // Bevel to the bottom
    std::printf("    after the drag: %s\n", order().c_str());
    CHECK(order() == "ArrSmoBev");
    CHECK(cube->get<BevelModifier>()->ui_expanded == folded0);  // (the press on its name didn't fold it)
    ed.command("undo");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    CHECK(order() == "BevArrSmo");  // one undo step
    /* A click on a name still folds it. */
    Recti h;
    CHECK(ed.button_rect_for_test("mod_head0", h));
    cube = ed.scene().find_by_name("Cube");
    const bool was = cube->get<BevelModifier>()->ui_expanded;
    ed.step_frame_headless({at(ET::MouseMove, h.x + h.w / 2, h.y + h.h / 2)});
    ed.step_frame_headless({at(ET::MouseDown, h.x + h.w / 2, h.y + h.h / 2)});
    ed.step_frame_headless({at(ET::MouseUp, h.x + h.w / 2, h.y + h.h / 2)});
    std::printf("    click at %d,%d (%dx%d): folded %d -> %d, %s\n", h.x, h.y, h.w, h.h, (int)was, (int)cube->get<BevelModifier>()->ui_expanded, order().c_str());
    CHECK(cube->get<BevelModifier>()->ui_expanded != was && order() == "BevArrSmo");
    /* A camera's filters. */
    ed.command("select Main Camera");
    ed.command("filter add Film Grain");
    ed.command("filter add Retro Console");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    auto filters = [&] {
      std::string s;
      GameObject *cam = ed.scene().find_by_name("Main Camera");
      const auto *cf = cam ? cam->get<CameraFilters>() : nullptr;
      if (!cf) return std::string("none");
      for (const auto &e : cf->effects) s += std::string(e->type_name()).substr(0, 4) + " ";
      return s;
    };
    std::printf("    filters: %s\n", filters().c_str());
    const std::string before = filters();
    CHECK(drag("filter_head0", "filter_head1"));
    std::printf("    after the drag: %s\n", filters().c_str());
    CHECK(filters() != before && filters().substr(5) == before.substr(0, 5));  // the first is last
    /* Up: the second dragged above the first's middle puts them back. */
    Recti f0, f1;
    CHECK(ed.button_rect_for_test("filter_head0", f0) && ed.button_rect_for_test("filter_head1", f1));
    const int fx = f1.x + f1.w / 2, fy0 = f1.y + f1.h / 2, fy1 = f0.y + 2;
    ed.step_frame_headless({at(ET::MouseMove, fx, fy0)});
    ed.step_frame_headless({at(ET::MouseDown, fx, fy0)});
    for (int k = 1; k <= 4; k++) ed.step_frame_headless({at(ET::MouseMove, fx, fy0 + (fy1 - fy0) * k / 4)});
    ed.step_frame_headless({at(ET::MouseUp, fx, fy1)});
    ed.step_frame_headless();
    std::printf("    dragged up: %s\n", filters().c_str());
    CHECK(filters() == before);
    /* A drag whose list goes away (another object selected) is dropped: showing the list again doesn't move anything. */
    ed.step_frame_headless({at(ET::MouseMove, fx, fy0)});
    ed.step_frame_headless({at(ET::MouseDown, fx, fy0)});
    for (int k = 1; k <= 4; k++) ed.step_frame_headless({at(ET::MouseMove, fx, fy0 + (fy1 - fy0) * k / 4)});
    ed.command("select Cube");
    ed.step_frame_headless();
    ed.step_frame_headless({at(ET::MouseUp, fx, fy1)});
    ed.command("select Main Camera");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    CHECK(filters() == before);
    /* Esc drops a drag. */
    ed.step_frame_headless({at(ET::MouseMove, fx, fy0)});
    ed.step_frame_headless({at(ET::MouseDown, fx, fy0)});
    for (int k = 1; k <= 4; k++) ed.step_frame_headless({at(ET::MouseMove, fx, fy0 + (fy1 - fy0) * k / 4)});
    platform::Event esc;
    esc.type = ET::KeyDown, esc.key = platform::KEY_ESCAPE;
    ed.step_frame_headless({esc});
    ed.step_frame_headless({at(ET::MouseUp, fx, fy1)});
    ed.step_frame_headless();
    std::printf("    after Esc: %s\n", filters().c_str());
    CHECK(filters() == before);
  });

  test("stacks: a Sequencer track's name dragged below another moves the track with its clips; seq trackmove does too", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("window Sequencer");
    std::remove(resolve_asset_path("Assets/Animations/R97 Sequence.seq").c_str());
    ed.record_buttons_for_test(true);
    ed.scene().create("R97O");
    ed.command("seq new R97 Sequence");
    ed.command("seq add Assets/Animations/R86Up.anim 0 0 R97O");
    ed.command("seq track");
    ed.command("seq add Assets/Animations/R86Hold.anim 1 0 R97O");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    auto first_clip = [&](int t) {
      SequencePtr s = ed.seq_for_test_sequence();
      return s && (int)s->tracks.size() > t && !s->tracks[(size_t)t].items.empty() ? s->tracks[(size_t)t].items[0].clip : std::string("-");
    };
    CHECK(first_clip(0) == "Assets/Animations/R86Up.anim");
    using ET = platform::EventType;
    auto at = [](ET t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    Recti a, b;
    CHECK(ed.button_rect_for_test("seq_track0", a) && ed.button_rect_for_test("seq_track1", b));
    const int x = a.x + a.w / 2, y0 = a.y + a.h / 2, y1 = b.y + b.h - 2;
    ed.step_frame_headless({at(ET::MouseMove, x, y0)});
    ed.step_frame_headless({at(ET::MouseDown, x, y0)});
    for (int k = 1; k <= 4; k++) ed.step_frame_headless({at(ET::MouseMove, x, y0 + (y1 - y0) * k / 4)});
    ed.step_frame_headless({at(ET::MouseUp, x, y1)});
    ed.step_frame_headless();
    std::printf("    track 0 after the drag: %s\n", first_clip(0).c_str());
    CHECK(first_clip(0) == "Assets/Animations/R86Hold.anim" && first_clip(1) == "Assets/Animations/R86Up.anim");
    ed.command("seq trackmove 1 0");
    CHECK(first_clip(0) == "Assets/Animations/R86Up.anim");
    std::remove(resolve_asset_path("Assets/Animations/R97 Sequence.seq").c_str());
  });
  /* ---------------------------------------------------------------- round 100: render animation (task 0074) */
  test("render animation: the scene's sequence rendered frame by frame into numbered PNGs that differ, the pose put back; an MP4 when FFmpeg is there", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1200, 800);
    ed.command("engine raster");
    ed.scene().render.width = 320, ed.scene().render.height = 180;
    GameObject *root = ed.scene().create("R100Root");
    ed.command("create Cube");
    GameObject *lid = ed.active_object_for_test();
    CHECK(lid != nullptr);
    if (!lid) return;
    lid->name = "Lid";
    ed.scene().set_parent(lid, root);
    const float y0 = lid->local().position.y;
    ed.step_frame_headless();
    std::remove(resolve_asset_path("Assets/Animations/R100 Sequence.seq").c_str());
    ed.command("seq new R100 Sequence");
    ed.command("seq add Assets/Animations/R86Up.anim 0 0 R100Root");
    ed.step_frame_headless();
    ed.command("renderanim 0 20 24");
    for (int i = 0; i < 200 && ed.render_animation_for_test().active; i++) ed.step_frame_headless();
    const auto &ra = ed.render_animation_for_test();
    std::printf("    %zu frame(s) in %s at %g fps\n", ra.written.size(), ra.dir.c_str(), ra.fps);
    CHECK(!ra.active && ra.written.size() == 21 && ra.fps == 24.0f);
    CHECK(ra.written.size() == 21 && fs::filename(ra.written[0]) == "0001.png" && fs::filename(ra.written[20]) == "0021.png");
    if (ra.written.size() != 21) return;
    Bitmap a, b;
    std::string err;
    CHECK(load_image(ra.written[0], a, err) && load_image(ra.written[20], b, err));
    CHECK(a.width == 320 && a.height == 180 && b.width == 320);
    CHECK(a.rgba8 != b.rgba8);  // (the lid rose 2 m between them)
    CHECK(std::fabs(lid->local().position.y - y0) < 1e-4f);  // (the pose went back)
    const bool video = video::available() || !ed.ffmpeg_program().empty();  // (built with FFmpeg, or one on the PATH)
    if (!video)
      for (const std::string &f : ra.written) std::remove(f.c_str());  // (the test project's Renders/ stays small)
    /* FFmpeg: its arguments; with one on the PATH (CI's Linux has it), the MP4 is made in the background. */
    const std::vector<std::string> args = ffmpeg_png_to_mp4_args("ffmpeg", "R/a b", 24.0f, "R/a b.mp4");
    CHECK(args.size() == 18 && args[2] == "-nostdin" && args[6] == "24" && args[10] == fs::join("R/a b", "%04d.png") && args.back() == "R/a b.mp4");
    CHECK(sys::windows_command_line({"C:\\Program Files\\ffmpeg.exe", "a b", "x\"y", "e\\", "p\\ q\\"}) ==
          "\"C:\\Program Files\\ffmpeg.exe\" \"a b\" \"x\\\"y\" e\\ \"p\\ q\\\\\"");
    if (!video) {
      std::printf("    no FFmpeg here: frames only\n");
      return;
    }
    for (int i = 0; i < 400 && ed.render_animation_for_test().encode; i++) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      ed.step_frame_headless();
    }
    bool made = false;
    for (const DirEntry &de : fs::list(fs::parent(ra.video))) made = made || (de.name == fs::filename(ra.video) && de.size > 0);
    std::printf("    MP4 %s: %d\n", ra.video.c_str(), (int)made);
    CHECK(made);
  });

  test("Render Animation's First / Last / Frame Rate (task 0288): the Render window's button renders the range the fields say, the console's renderanim first last fps by a click", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("engine raster");
    ed.scene().render.width = 160, ed.scene().render.height = 90;
    GameObject *root = ed.scene().create("R308");
    ed.scene().create("Lid", root);
    ed.command("select R308");
    ed.command("component Animation");
    CHECK(root->get<Animation>() != nullptr);
    if (!root->get<Animation>()) return;
    root->get<Animation>()->clip = "Assets/Animations/R86Up.anim";
    ed.command("layout Lighting & Rendering");
    ed.command("window Render");
    ed.record_buttons_for_test(true);
    ed.set_render_range_for_test(30, 40, 12.0f);
    std::string key;
    for (int i = 0; i < 4 && key.empty(); i++) {
      ed.step_frame_headless();
      for (const auto &kv : ed.ui_for_test().button_rects)
        if (kv.first.rfind("Render Animation", 0) == 0) key = kv.first;
    }
    Recti r;
    const bool found = !key.empty() && ed.button_rect_for_test(key, r);
    for (platform::EventType t : {platform::EventType::MouseMove, platform::EventType::MouseDown, platform::EventType::MouseUp}) {
      if (!found) break;
      platform::Event e;
      e.type = t, e.x = r.x + r.w / 2, e.y = r.y + r.h / 2;
      ed.step_frame_headless({e});
    }
    const auto &ra = ed.render_animation_for_test();
    std::printf("    '%s' clicked %d: active %d, frames %d to %d at %g fps\n", key.c_str(), (int)found, (int)ra.active, ra.first, ra.last, ra.fps);
    CHECK(found && ra.active && ra.first == 30 && ra.last == 40 && std::fabs(ra.fps - 12.0f) < 1e-4f);
    const std::string dir = ra.dir;
    ed.command("renderanim stop");
    for (const std::string &f : ed.render_animation_for_test().written) fs::remove_file(f);  // (the test project's Renders/ stays small)
    fs::remove_file(dir);  // (empty now: removed too)
    ed.set_render_range_for_test(40, 30, 0.0f);  // (backwards: the button is off, Ctrl+F12's way refuses)
    const bool refused = !ed.start_render_animation_from_fields_for_test() && !ed.render_animation_for_test().active;
    std::printf("    First 40 after Last 30: refused %d\n", (int)refused);
    CHECK(refused);
  });

  test("render animation: without a sequence or a clip it refuses; Stop puts the pose back", [=] {
    seq_clips();
    Editor ed;
    ed.init_headless(1000, 700);
    ed.command("engine raster");
    ed.scene().render.width = 160, ed.scene().render.height = 90;
    ed.command("select Cube");
    ed.step_frame_headless();
    ed.command("renderanim");
    CHECK(!ed.render_animation_for_test().active);  // (nothing to render)
    GameObject *root = ed.scene().create("R100B");
    GameObject *lid = ed.scene().create("Lid", root);
    ed.command("select R100B");
    ed.command("component Animation");
    CHECK(root->get<Animation>() != nullptr);
    if (!root->get<Animation>()) return;
    root->get<Animation>()->clip = "Assets/Animations/R86Up.anim";
    ed.step_frame_headless();
    ed.command("renderanim 30 59");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    std::printf("    rendering the clip: active %d, lid at %.2f\n", (int)ed.render_animation_for_test().active, lid->local().position.y);
    CHECK(ed.render_animation_for_test().active && ed.render_animation_for_test().source == 2 && lid->local().position.y > 2.9f);
    ed.command("renderanim stop");
    CHECK(!ed.render_animation_for_test().active && lid->local().position.y == 0.0f);
    /* Another object selected mid-render, or a save (which ends the preview): it stops, the pose goes back. */
    ed.command("renderanim 30 59");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.command("select Cube");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    std::printf("    the Cube selected mid-render: active %d, lid at %.2f\n", (int)ed.render_animation_for_test().active, lid->local().position.y);
    CHECK(!ed.render_animation_for_test().active && lid->local().position.y == 0.0f);
    ed.command("select R100B");
    ed.command("renderanim 30 59");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.command("anim preview off");  // (what a save, an undo or another scene does)
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    CHECK(!ed.render_animation_for_test().active);
    ed.command("renderanim 24");  // (one number: refused, not a render)
    CHECK(!ed.render_animation_for_test().active);
  });
}

static void tests_round89() {
  /* ---------------------------------------------------------------- round 89: armatures nested as Unity's humanoids (task 0065) */
  test("rig nesting: GameObject > Armature on a selected mesh puts mesh and Armature in '<mesh> Rig'; moving the root moves both; undo puts the mesh back", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *group = ed.scene().create("R89Group");
    ed.scene().create("R89First", group);
    GameObject *body = ed.scene().create("R89Body", group);
    MeshFilter *mf = body->add<MeshFilter>();
    mf->mesh = primitives::cylinder(0.3f, 2.0f, 12);
    body->add<MeshRenderer>();
    body->set_world_position({2, 0, 1});
    ed.select_for_test(body->id, false);
    ed.mark_changed_for_test("body");
    ed.step_frame_headless();
    const size_t index_before = 1;
    ed.command("create Armature");
    ed.step_frame_headless();
    GameObject *rig = ed.scene().find_by_name("R89Body Rig");
    GameObject *arm = ed.scene().find_by_name("Armature");
    std::printf("    rig %d, its parent %s, children: %zu\n", (int)(rig != nullptr), rig && rig->parent ? rig->parent->name.c_str() : "-", rig ? rig->children.size() : 0);
    CHECK(rig && rig->parent == group && group->children.size() == 2 && group->children[index_before] == rig);
    CHECK(rig && body->parent == rig && arm && arm->parent == rig);
    CHECK(length(body->world_position() - Vec3(2, 0, 1)) < 1e-4f && length(rig->world_position() - Vec3(2, 0, 1)) < 1e-4f);
    CHECK(body->get<SkinModifier>() && body->get<SkinModifier>()->object == arm->name);
    /* Moving the root moves mesh and skeleton together: the skinned mesh is the rest shape, moved. */
    const Vec3 v0 = body->world_matrix().point(body->evaluated_mesh()->positions[0]);
    rig->set_world_position({5, 0, 1});
    ed.mark_changed_for_test("move rig");
    ed.step_frame_headless();
    const Vec3 v1 = body->world_matrix().point(body->evaluated_mesh()->positions[0]);
    std::printf("    a vertex moved by (%.4f, %.4f, %.4f) for the root's (3, 0, 0)\n", v1.x - v0.x, v1.y - v0.y, v1.z - v0.z);
    CHECK(length((v1 - v0) - Vec3(3, 0, 0)) < 1e-3f);
    /* A second armature on the same mesh goes into the same root. */
    ed.select_for_test(body->id, false);
    ed.step_frame_headless();
    ed.command("create Armature");
    ed.step_frame_headless();
    GameObject *arm2 = ed.scene().find_by_name("Armature.001");
    CHECK(arm2 && arm2->parent == rig && !ed.scene().find_by_name("R89Body Rig.001"));
    /* Undo both armatures: the mesh is back in the group at its place, no root. */
    ed.command("undo");
    ed.command("undo");
    ed.command("undo");
    ed.step_frame_headless();
    GameObject *b = ed.scene().find_by_name("R89Body");
    GameObject *g = ed.scene().find_by_name("R89Group");
    CHECK(b && g && b->parent == g && g->children.size() == 2 && g->children[index_before] == b && !ed.scene().find_by_name("R89Body Rig"));
  });

  test("rig nesting: Add Armature (Skin) moves an unused armature into the mesh's rig root, but leaves one another mesh uses", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    auto mesh = [&](const char *name) {
      GameObject *g = ed.scene().create(name);
      g->add<MeshFilter>()->mesh = primitives::cylinder(0.3f, 2.0f, 12);
      g->add<MeshRenderer>();
      return g;
    };
    GameObject *a = mesh("R89A"), *b = mesh("R89B");
    ed.command("create Armature");  // (nothing selected: at the scene root)
    GameObject *arm = ed.scene().find_by_name("Armature");
    CHECK(arm && !arm->parent);
    ed.step_frame_headless();
    /* The rigging window's button: through nest_armature, as the button does. */
    a->add<SkinModifier>()->object = arm->name;
    ed.nest_armature_for_test(arm, a);
    CHECK(arm->parent && arm->parent->name == "R89A Rig" && a->parent == arm->parent);
    /* B uses it too: a fresh unparented skeleton used by A stays put. */
    GameObject *arm2 = ed.scene().create("Skeleton2");
    arm2->add<Armature>();
    a->get<SkinModifier>()->object = "Skeleton2";
    b->add<SkinModifier>()->object = "Skeleton2";
    ed.nest_armature_for_test(arm2, b);
    CHECK(!arm2->parent && !b->parent);
  });
}

static void tests_round90() {
  /* ---------------------------------------------------------------- round 90: bone head/tail handles and extrude (task 0066) */
  test("bones: dragging a bone's tail handle re-aims and lengthens it, its child stays put and the result is the rest pose; the head handle keeps the tail", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("create Armature");
    GameObject *bone = ed.scene().find_by_name("Bone");
    CHECK(bone != nullptr);
    if (!bone) return;
    ed.command("bone add Bone 0.5");
    GameObject *child = ed.scene().find_by_name("Bone.001");
    CHECK(child != nullptr);
    if (!child) return;
    const Vec3 child_at = child->world_position();
    ed.select_for_test(bone->id, false);
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    Recti tail;
    CHECK(ed.button_rect_for_test("bone_tail", tail));
    const Vec3 head = bone->world_position(), tail0 = ed.bone_tail_for_test(*bone);
    const size_t steps = ed.undo_steps_for_test();
    platform::Event m, d, mv, u;
    m.type = mv.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, u.type = platform::EventType::MouseUp;
    const int tx = tail.x + 4, ty = tail.y + 4;
    m.x = d.x = tx, m.y = d.y = ty, mv.x = u.x = tx + 80, mv.y = u.y = ty + 10;
    ed.step_frame_headless({m});
    ed.step_frame_headless({d});
    ed.step_frame_headless({mv});
    ed.step_frame_headless({u});
    ed.step_frame_headless();
    const Vec3 tail1 = ed.bone_tail_for_test(*bone);
    std::printf("    tail (%.2f %.2f %.2f) -> (%.2f %.2f %.2f); head moved %.5f; child moved %.5f; length %.3f\n", tail0.x, tail0.y, tail0.z, tail1.x,
                tail1.y, tail1.z, length(bone->world_position() - head), length(child->world_position() - child_at), bone->get<Bone>()->length);
    CHECK(length(tail1 - tail0) > 0.1f && length(bone->world_position() - head) < 1e-4f);
    CHECK(length(child->world_position() - child_at) < 1e-4f);
    CHECK(std::fabs(bone->get<Bone>()->length - length(tail1 - head)) < 1e-4f);
    CHECK(length(bone->get<Bone>()->rest_position - bone->local().position) < 1e-5f);  // the edit is the rest
    CHECK(ed.undo_steps_for_test() == steps + 1);
    /* The head, by the console: the tail stays. */
    ed.command(strprintf("bone head Bone %g %g %g", head.x, head.y + 0.25f, head.z));
    CHECK(length(ed.bone_tail_for_test(*bone) - tail1) < 1e-4f && length(bone->world_position() - (head + Vec3(0, 0.25f, 0))) < 1e-4f);
    ed.command("undo");
    ed.command("undo");
    ed.step_frame_headless();
    bone = ed.scene().find_by_name("Bone");
    CHECK(bone && length(ed.bone_tail_for_test(*bone) - tail0) < 1e-4f);
  });

  test("bones: Extrude (Ctrl+E in Unity's keys, E in Blender's) grows a bone from the tip whose tail follows the mouse; a click keeps it, Esc takes it away", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("create Armature");
    GameObject *bone = ed.scene().find_by_name("Bone");
    CHECK(bone != nullptr);
    if (!bone) return;
    ed.select_for_test(bone->id, false);
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    auto ev = [](platform::EventType t, int x, int y, int key = 0, int mods = 0) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y, e.key = key, e.mods = mods;
      return e;
    };
    using ET = platform::EventType;
    const size_t before = ed.scene().object_count();
    ed.step_frame_headless({ev(ET::MouseMove, cx, cy)});
    ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_E, platform::MOD_CTRL)});
    CHECK(ed.scene().object_count() == before + 1 && ed.bone_drag_for_test().modal);
    GameObject *grown = ed.active_object_for_test();
    CHECK(grown && grown->parent == bone);
    if (!grown) return;
    const Vec3 tip = ed.bone_tail_for_test(*bone);
    CHECK(length(grown->world_position() - tip) < 1e-4f);
    ed.step_frame_headless({ev(ET::MouseMove, cx + 120, cy - 60)});
    const Vec3 t1 = ed.bone_tail_for_test(*grown);
    ed.step_frame_headless({ev(ET::MouseDown, cx + 120, cy - 60)});
    ed.step_frame_headless({ev(ET::MouseUp, cx + 120, cy - 60)});
    ed.step_frame_headless();
    std::printf("    the new bone's tail followed the mouse to (%.2f %.2f %.2f); kept: %d\n", t1.x, t1.y, t1.z, (int)!ed.bone_drag_for_test().modal);
    CHECK(!ed.bone_drag_for_test().modal && ed.scene().object_count() == before + 1 && length(ed.bone_tail_for_test(*grown) - t1) < 1e-4f);
    /* Again, then Esc: no new bone. */
    ed.select_for_test(grown->id, false);
    ed.step_frame_headless();
    ed.step_frame_headless({ev(ET::KeyDown, cx + 120, cy - 60, platform::KEY_E, platform::MOD_CTRL)});
    CHECK(ed.scene().object_count() == before + 2);
    ed.step_frame_headless({ev(ET::KeyDown, cx + 120, cy - 60, platform::KEY_ESCAPE)});
    ed.step_frame_headless();
    CHECK(ed.scene().object_count() == before + 1 && !ed.bone_drag_for_test().bone);
  });
}

static void tests_round91() {
  /* ---------------------------------------------------------------- round 91: rig controls, IK and FK (task 0067) */
  auto quat_dot = [](Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; };
  test("rig controls: Add IK gives a box target and a diamond pole coloured by side; Remove IK takes the constraint, target and pole in one step", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("create Armature");
    ed.command("bone add Bone 1");
    GameObject *shin = ed.scene().find_by_name("Bone.001");
    CHECK(shin != nullptr);
    if (!shin) return;
    ed.scene().find_by_name("Bone")->name = "LeftThigh";
    shin->name = "LeftShin";
    ed.command("ik add LeftShin");
    ed.step_frame_headless();
    const IKConstraint *ik = shin->get<IKConstraint>();
    CHECK(ik != nullptr);
    if (!ik) return;
    GameObject *target = ed.scene().find_by_name(ik->target), *pole = ed.scene().find_by_name(ik->pole);
    CHECK(target && pole && target->get<RigControl>() && pole->get<RigControl>());
    if (!target || !pole) return;
    CHECK(target->get<RigControl>()->shape == RigControl::Box && target->get<RigControl>()->role == RigControl::IKTarget);
    CHECK(pole->get<RigControl>()->shape == RigControl::Diamond && pole->get<RigControl>()->role == RigControl::IKPole);
    std::printf("    target '%s' side %d, pole '%s' side %d (2 = Left)\n", target->name.c_str(), rig_control_side(*target, *target->get<RigControl>()),
                pole->name.c_str(), rig_control_side(*pole, *pole->get<RigControl>()));
    CHECK(rig_control_side(*target, *target->get<RigControl>()) == RigControl::Left);
    const size_t steps = ed.undo_steps_for_test(), objects = ed.scene().object_count();
    ed.command("ik remove LeftShin");
    ed.step_frame_headless();
    CHECK(!shin->get<IKConstraint>() && ed.scene().object_count() == objects - 2 && ed.undo_steps_for_test() == steps + 1);
    ed.command("undo");
    ed.step_frame_headless();
    GameObject *s2 = ed.scene().find_by_name("LeftShin");
    CHECK(s2 && s2->get<IKConstraint>() && ed.scene().object_count() == objects);
  });

  test("rig controls: an FK circle turns its bone as it turns, a click on its wire selects it, and Remove FK Controls leaves the bone as posed", [=] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("create Armature");
    GameObject *bone = ed.scene().find_by_name("Bone");
    CHECK(bone != nullptr);
    if (!bone) return;
    ed.command("fk add Bone");
    ed.step_frame_headless();
    GameObject *ctl = ed.scene().find_by_name("BoneFK");
    CHECK(ctl && ctl->get<RigControl>() && ctl->get<RigControl>()->role == RigControl::FK && ctl->get<RigControl>()->drives == "Bone");
    if (!ctl) return;
    CHECK(length(ctl->world_position() - bone->world_position()) < 1e-4f);
    ctl->set_local_rotation(ctl->local().rotation * Quat::axis_angle(Vec3(0, 0, 1), 0.5f));
    ed.mark_changed_for_test("turn FK");
    ed.step_frame_headless();
    std::printf("    the control and the bone after turning the control: dot %.6f\n", std::fabs(quat_dot(ctl->world_rotation(), bone->world_rotation())));
    CHECK(std::fabs(quat_dot(ctl->world_rotation(), bone->world_rotation())) > 0.9999f);
    /* A click on the circle's wire selects the control. */
    std::vector<std::pair<Vec3, Vec3>> segs;
    ed.rig_control_segments_for_test(*ctl, segs);
    int x = 0, y = 0;
    CHECK(!segs.empty() && ed.screen_of_for_test(segs[3].first, x, y));
    ed.command("select Main Camera");  // (not the bone: its gizmo would sit on the circle and take the click)
    ed.step_frame_headless();
    platform::Event m, d, u;
    m.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, u.type = platform::EventType::MouseUp;
    m.x = d.x = u.x = x, m.y = d.y = u.y = y;
    ed.step_frame_headless({m});
    ed.step_frame_headless({d});
    ed.step_frame_headless({u});
    ed.step_frame_headless();
    std::printf("    clicked the circle: active '%s'\n", ed.active_object_for_test() ? ed.active_object_for_test()->name.c_str() : "-");
    CHECK(ed.active_object_for_test() == ctl);
    const Quat posed = bone->world_rotation();
    ed.command("fk remove Bone");
    ed.step_frame_headless();
    CHECK(!ed.scene().find_by_name("BoneFK") && std::fabs(quat_dot(bone->world_rotation(), posed)) > 0.9999f);
  });
}

static void tests_round92() {
  /* ---------------------------------------------------------------- round 92: the auto-rig's colours and views (task 0068) */
  test("auto-rig: markers are coloured by body part (left blue, right red, middle yellow, tail purple) and the placing view switches", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    auto rgb = [](uint32_t c) { return std::array<int, 3>{(int)((c >> 16) & 255), (int)((c >> 8) & 255), (int)(c & 255)}; };
    auto bluest = [&](uint32_t c) { auto v = rgb(c); return v[2] > v[0] && v[2] > v[1]; };
    auto reddest = [&](uint32_t c) { auto v = rgb(c); return v[0] > v[1] + 60 && v[0] > v[2] + 60; };
    auto yellow = [&](uint32_t c) { auto v = rgb(c); return v[0] > 200 && v[1] > 180 && v[2] < 120; };
    CHECK(bluest(ed.autorig_marker_color("LeftWrist", 1)) && bluest(ed.autorig_marker_color("FrontLeftPaw", 1)));
    CHECK(reddest(ed.autorig_marker_color("RightKnee", 1)) && reddest(ed.autorig_marker_color("HindRightHock", 1)));
    CHECK(yellow(ed.autorig_marker_color("Chin", 1)) && yellow(ed.autorig_marker_color("Withers", 1)));
    const auto tail = rgb(ed.autorig_marker_color("TailTip", 1));
    CHECK(tail[0] > tail[1] && tail[2] > tail[1]);  // purple
    /* A twin is lighter than the hand-placed marker, an unplaced one darker. */
    auto sum = [&](uint32_t c) { auto v = rgb(c); return v[0] + v[1] + v[2]; };
    CHECK(sum(ed.autorig_marker_color("LeftWrist", 2)) > sum(ed.autorig_marker_color("LeftWrist", 1)) &&
          sum(ed.autorig_marker_color("LeftWrist", 0)) < sum(ed.autorig_marker_color("LeftWrist", 1)));
    /* Views: start on a mesh, switch to the left side and the top. */
    ed.command("create Cylinder");
    ed.command("autorig humanoid");
    CHECK(ed.autorig_for_test().active && ed.autorig_for_test().view == "Front");
    ed.command("autorig view left");
    const double t0 = now_seconds();
    while ((ed.scene_camera_for_test().animating || now_seconds() - t0 < 0.5) && now_seconds() - t0 < 20.0)
      ed.step_frame_headless();  // (until the camera's turn ends: a sanitizer build's frames are slow)
    std::printf("    after 'autorig view left': view %s, yaw %.1f, ortho %d\n", ed.autorig_for_test().view.c_str(), ed.scene_camera_for_test().yaw,
                (int)ed.scene_camera_for_test().ortho);
    CHECK(ed.autorig_for_test().view == "Left" && std::fabs(std::remainder(ed.scene_camera_for_test().yaw - 90.0f, 360.0f)) < 1.0f && ed.scene_camera_for_test().ortho);
    ed.command("autorig view top");
    const double t1 = now_seconds();
    while ((ed.scene_camera_for_test().animating || now_seconds() - t1 < 0.5) && now_seconds() - t1 < 20.0)
      ed.step_frame_headless();  // (until the camera's turn ends: a sanitizer build's frames are slow)
    CHECK(ed.autorig_for_test().view == "Top" && ed.scene_camera_for_test().pitch > 80.0f);
    ed.command("autorig view sideways");  // (refused)
    CHECK(ed.autorig_for_test().view == "Top");
  });
  test("rigging: an extrude is one undo step on its click and none after Esc; a scaled armature's tail lands where it's put; a rig at the scene root keeps its place", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("create Armature");
    GameObject *bone = ed.scene().find_by_name("Bone");
    CHECK(bone != nullptr);
    if (!bone) return;
    ed.select_for_test(bone->id, false);
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    const Recti r = ed.scene_rect_for_test();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    auto ev = [](platform::EventType t, int x, int y, int key = 0, int mods = 0) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y, e.key = key, e.mods = mods;
      return e;
    };
    using ET = platform::EventType;
    const size_t steps = ed.undo_steps_for_test(), objects = ed.scene().object_count();
    ed.step_frame_headless({ev(ET::MouseMove, cx, cy)});
    ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_E, platform::MOD_CTRL)});
    for (int k = 1; k <= 10; k++) ed.step_frame_headless({ev(ET::MouseMove, cx + 8 * k, cy - 4 * k)});
    ed.step_frame_headless({ev(ET::KeyDown, cx + 80, cy - 40, platform::KEY_ESCAPE)});
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    std::printf("    after Esc: %zu undo steps more, %zu objects more\n", ed.undo_steps_for_test() - steps, ed.scene().object_count() - objects);
    CHECK(ed.undo_steps_for_test() == steps && ed.scene().object_count() == objects);
    ed.select_for_test(bone->id, false);
    ed.step_frame_headless();
    ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_E, platform::MOD_CTRL)});
    for (int k = 1; k <= 10; k++) ed.step_frame_headless({ev(ET::MouseMove, cx + 8 * k, cy - 4 * k)});
    ed.step_frame_headless({ev(ET::MouseDown, cx + 80, cy - 40)});
    ed.step_frame_headless({ev(ET::MouseUp, cx + 80, cy - 40)});
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    std::printf("    after a kept extrude: %zu undo steps more\n", ed.undo_steps_for_test() - steps);
    CHECK(ed.undo_steps_for_test() == steps + 1 && ed.scene().object_count() == objects + 1);
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.scene().object_count() == objects);
    /* A half-scale armature: the tail goes exactly where it's put. */
    GameObject *arm = ed.scene().find_by_name("Armature");
    CHECK(arm != nullptr);
    if (!arm) return;
    Transform t = arm->local();
    t.scale = Vec3(0.5f);
    arm->set_local(t);
    ed.mark_changed_for_test("scale");
    ed.step_frame_headless();
    bone = ed.scene().find_by_name("Bone");
    const Vec3 want = bone->world_position() + Vec3(0.3f, 0.6f, 0.0f);
    ed.command(strprintf("bone tail Bone %g %g %g", want.x, want.y, want.z));
    std::printf("    the tail on a half-scale armature is off by %.6f\n", length(ed.bone_tail_for_test(*bone) - want));
    CHECK(length(ed.bone_tail_for_test(*bone) - want) < 1e-4f);
    /* A mesh at the scene root, between two others: its rig takes its place there. */
    GameObject *a = ed.scene().create("R94A");
    GameObject *m = ed.scene().create("R94Mesh");
    m->add<MeshFilter>()->mesh = primitives::cylinder(0.3f, 2.0f, 12);
    m->add<MeshRenderer>();
    ed.scene().create("R94C");
    size_t at = 0;
    for (size_t i = 0; i < ed.scene().roots.size(); i++)
      if (ed.scene().roots[i] == m) at = i;
    ed.select_for_test(m->id, false);
    ed.step_frame_headless();
    ed.command("create Armature");
    ed.step_frame_headless();
    GameObject *rig = ed.scene().find_by_name("R94Mesh Rig");
    CHECK(rig && at < ed.scene().roots.size() && ed.scene().roots[at] == rig && ed.scene().roots[at - 1] == a);
  });

  test("rigging: Remove IK keeps a target of the user's own; FK isn't added to IK's bones; Reset Pose puts FK controls back; '.L' controls are blue", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("create Armature");
    ed.command("bone add Bone 1");
    GameObject *thigh = ed.scene().find_by_name("Bone"), *shin = ed.scene().find_by_name("Bone.001");
    CHECK(thigh && shin);
    if (!thigh || !shin) return;
    thigh->name = "Thigh.L", shin->name = "Shin.L";
    ed.command("ik add Shin.L");
    ed.step_frame_headless();
    GameObject *target = ed.scene().find_by_name("Shin.LIK");
    CHECK(target && target->get<RigControl>() && rig_control_side(*target, *target->get<RigControl>()) == RigControl::Left);
    /* A cup of the user's as the target instead: Remove IK leaves it. */
    GameObject *cup = ed.scene().create("Cup");
    shin->get<IKConstraint>()->target = "Cup";
    ed.mark_changed_for_test("aim at the cup");
    ed.step_frame_headless();
    ed.command("ik remove Shin.L");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Cup") == cup && !shin->get<IKConstraint>() && !ed.scene().find_by_name("Shin.LPole"));
    /* IK again: FK on its bones is refused. */
    ed.command("ik add Shin.L");
    ed.step_frame_headless();
    ed.command("fk add Shin.L Thigh.L");
    CHECK(!ed.scene().find_by_name("Shin.LFK") && !ed.scene().find_by_name("Thigh.LFK"));
    ed.command("ik remove Shin.L");
    ed.step_frame_headless();
    /* FK on both, a turn on the thigh's control, then Reset Pose: the thigh and its control are back at rest and stay. */
    ed.command("armature reset Armature");  // (the IK turned the thigh: back to its rest before the controls go on)
    ed.step_frame_headless();
    ed.command("fk add Shin.L Thigh.L");
    ed.step_frame_headless();
    GameObject *ctl = ed.scene().find_by_name("Thigh.LFK");
    CHECK(ctl != nullptr);
    if (!ctl) return;
    const Quat rest = thigh->world_rotation();
    ctl->set_local_rotation(ctl->local().rotation * Quat::axis_angle(Vec3(1, 0, 0), 0.6f));
    ed.mark_changed_for_test("turn");
    ed.step_frame_headless();
    auto qd = [](Quat a, Quat b) { return std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w); };
    CHECK(qd(thigh->world_rotation(), rest) < 0.999f);
    ed.command("armature reset Armature");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    std::printf("    after Reset Pose: the thigh is at rest %d, its control with it %d\n", (int)(qd(thigh->world_rotation(), rest) > 0.9999f),
                (int)(qd(ctl->world_rotation(), rest) > 0.9999f));
    CHECK(qd(thigh->world_rotation(), rest) > 0.9999f && qd(ctl->world_rotation(), rest) > 0.9999f);
    CHECK(!solve_constraints(ed.scene()));  // (nothing left to turn: the editor can go idle)
  });
}

static void tests_round93() {
  /* ---------------------------------------------------------------- round 93: the dopesheet's grouped rows and box select (task 0069) */
  test("keyframes: a Position's x/y/z are one dopesheet row that unfolds; its diamond selects and moves all three; a thin box selects every key it touches", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *box = ed.scene().create("R93Box");
    ed.scene().create("Lid", box);
    ed.command("select R93Box");
    ed.command("layout Animation");  // (the Animation window along the bottom: wide enough to tell frames apart)
    ed.command("anim new");
    ed.command("anim key Lid Position 0 10 0");
    ed.command("anim key Lid Position 1 10 1");
    ed.command("anim key Lid Position 2 10 2");
    ed.command("anim key Lid Position 1 30 3");
    ed.command("anim key Lid Scale 0 20 1");
    ed.record_buttons_for_test(true);
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    Recti grp;
    CHECK(ed.button_rect_for_test("anim_track:Lid : Position", grp));
    Recti x_row;
    CHECK(!ed.button_rect_for_test("anim_track:    .x", x_row));  // folded
    const AnimEditorState &st = ed.anim_for_test();
    auto key_x = [&](float f) { return st.sheet.x + (int)std::lround(f / st.sheet_end * (float)st.sheet.w); };
    auto ev = [](platform::EventType t, int x, int y, int mods = 0) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y, e.mods = mods;
      return e;
    };
    using ET = platform::EventType;
    auto click = [&](int x, int y, int mods = 0) {
      ed.step_frame_headless({ev(ET::MouseMove, x, y, mods)});
      ed.step_frame_headless({ev(ET::MouseDown, x, y, mods)});
      ed.step_frame_headless({ev(ET::MouseUp, x, y, mods)});
      ed.step_frame_headless();
    };
    /* The group's diamond at frame 10: all three axes' keys. */
    const int gy = grp.y + grp.h / 2;
    click(key_x(10), gy);
    std::printf("    clicking the group's diamond at 10: %zu keys selected\n", st.selected.size());
    CHECK(st.selected.size() == 3);
    /* Dragged 10 frames right: all three move to 20, the y key at 30 stays. */
    ed.step_frame_headless({ev(ET::MouseMove, key_x(10), gy)});
    ed.step_frame_headless({ev(ET::MouseDown, key_x(10), gy)});
    ed.step_frame_headless({ev(ET::MouseMove, key_x(20), gy)});
    ed.step_frame_headless({ev(ET::MouseUp, key_x(20), gy)});
    ed.step_frame_headless();
    AnimationClipPtr clip = ed.anim_clip_for_test();
    if (clip)
      for (const AnimTrack &tr : clip->tracks) {
        std::printf("    %s:", tr.label().c_str());
        for (const AnimKey &k : tr.keys) std::printf(" %g", k.frame);
        std::printf("\n");
      }
    /* Where they landed (10 frames on, give or take the pixel rounding of a frame): all three together. */
    const float moved = clip && !clip->find("Lid", "Position", 0)->keys.empty() ? clip->find("Lid", "Position", 0)->keys[0].frame : -1.0f;
    CHECK(clip && std::fabs(moved - 20.0f) <= 1.0f && clip->find("Lid", "Position", 2)->key_at(moved) >= 0 &&
          clip->find("Lid", "Position", 1)->key_at(moved) >= 0 && clip->find("Lid", "Position", 1)->key_at(30) >= 0 &&
          clip->find("Lid", "Position", 0)->key_at(10) < 0);
    /* Unfold: the axes get rows of their own. */
    click(grp.x + 8, gy);
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    CHECK(ed.button_rect_for_test("anim_track:    .x", x_row) && ed.button_rect_for_test("anim_track:    .z", x_row));
    /* A thin box over the diamonds at 20 and 30 (not crossing any row's middle line), from empty space: it takes the
     * keys it touches - the group's and the axes' rows below. */
    Recti sheet;
    CHECK(ed.button_rect_for_test("anim_sheet", sheet));
    Recti zrow;
    CHECK(ed.button_rect_for_test("anim_track:    .z", zrow));
    click(sheet.right() - 5, sheet.bottom() - 5);  // (empty: clears the selection)
    CHECK(st.selected.empty());
    const int y0 = grp.y + 2, y1 = zrow.y + 3;  // (within the first row's top and the z row's top: no middle line of z)
    ed.step_frame_headless({ev(ET::MouseMove, key_x(17), y0)});
    ed.step_frame_headless({ev(ET::MouseDown, key_x(17), y0)});
    ed.step_frame_headless({ev(ET::MouseMove, key_x(33), y1)});
    ed.step_frame_headless({ev(ET::MouseUp, key_x(33), y1)});
    ed.step_frame_headless();
    std::printf("    the thin box selected %zu keys (x, y, z at 20 and y at 30: 4):", st.selected.size());
    for (const auto &k : st.selected) std::printf(" (%d, %g)", k.first, k.second);
    std::printf("; rows at y %d (group), %d (z); box %d..%d\n", grp.y, zrow.y, y0, y1);
    CHECK(st.selected.size() == 4);
    /* Ctrl+box takes them off again. */
    ed.step_frame_headless({ev(ET::MouseMove, key_x(15), y0, platform::MOD_CTRL)});  // (not where the last box began: that would be a double-click)
    ed.step_frame_headless({ev(ET::MouseDown, key_x(15), y0, platform::MOD_CTRL)});
    ed.step_frame_headless({ev(ET::MouseMove, key_x(33), y1, platform::MOD_CTRL)});
    ed.step_frame_headless({ev(ET::MouseUp, key_x(33), y1, platform::MOD_CTRL)});
    ed.step_frame_headless();
    CHECK(st.selected.empty());
  });
  test("auto-rig: a marker dragged in the side view keeps its depth through the body (it doesn't jump to the nearer leg)", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("create Cylinder");
    ed.command("autorig humanoid");
    ed.command("autorig symmetry off");
    ed.command("autorig mark LeftKnee 0.15 0.4 0.1");
    ed.command("autorig view left");
    const double t0 = now_seconds();
    while ((ed.scene_camera_for_test().animating || now_seconds() - t0 < 0.5) && now_seconds() - t0 < 20.0)
      ed.step_frame_headless();  // (until the camera's turn ends: a sanitizer build's frames are slow)
    const Vec3 before = ed.autorig_for_test().markers.at("LeftKnee");
    int x = 0, y = 0;
    CHECK(ed.screen_of_for_test(before, x, y));
    platform::Event m, d, mv, u;
    m.type = mv.type = platform::EventType::MouseMove, d.type = platform::EventType::MouseDown, u.type = platform::EventType::MouseUp;
    m.x = d.x = x, m.y = d.y = y, mv.x = u.x = x + 15, mv.y = u.y = y - 25;
    ed.step_frame_headless({m});
    ed.step_frame_headless({d});
    ed.step_frame_headless({mv});
    ed.step_frame_headless({u});
    ed.step_frame_headless();
    const Vec3 after = ed.autorig_for_test().markers.at("LeftKnee");
    std::printf("    the knee (%.3f %.3f %.3f) -> (%.3f %.3f %.3f) in the left view\n", before.x, before.y, before.z, after.x, after.y, after.z);
    CHECK(std::fabs(after.x - before.x) < 1e-3f && length(after - before) > 0.02f);
  });
}

static void tests_round141() {
  /* ---------------------------------------------------------------- round 141: AutoPosing (task 0122) */
  /* GameObject > Rig > Humanoid's person (1.7 m, IK on the hands and feet), weighed with capsules. */
  auto r141_pose_of = [](GameObject &arm) {
    std::vector<std::pair<GameObject *, Quat>> out;
    std::vector<GameObject *> st{&arm};
    while (!st.empty()) {
      GameObject *g = st.back();
      st.pop_back();
      for (GameObject *c : g->children) st.push_back(c);
      if (g->get<Bone>()) out.push_back({g, g->local().rotation});
    }
    return out;
  };
  auto r141_angle = [](Quat a, Quat b) {
    const Quat d = normalize(a * b.conjugate());
    return 2.0f * std::acos(std::min(1.0f, std::fabs(d.w))) * 57.2957795f;
  };
  test("autopose: a dragged hand reaches a target in reach, the pinned feet stay, every joint within its limit, the rest of the body barely moved", [&] {
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    const body::Body b = body::build(s, *rig, 75.0f);
    GameObject *hand = s.find_by_name("LeftHand"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
    const auto before = r141_pose_of(*rig);
    const Vec3 lf0 = lf->world_position(), rf0 = rf->world_position(), to = hand->world_position() + Vec3(0.15f, 0.3f, 0.25f);
    const autopose::Result r = autopose::solve(*rig, {{hand, to, 1.0f}}, {lf, rf}, &b);
    float worst = 0, head = 0;
    for (const auto &p : before) {
      const float a = r141_angle(p.first->local().rotation, p.second);
      worst = std::max(worst, a);
      if (p.first->name == "Head") head = a;
    }
    std::printf("    %zu joints, %d iterations, %.2f ms: the hand %.2f mm off, the feet %.2f mm; the largest turn %.1f degrees, the head's %.1f; balance %.1f cm\n",
                r.bones, r.iterations, r.ms, r.error * 1000.0f, r.pin_error * 1000.0f, worst, head, r.balance * 100.0f);
    CHECK(r.error < 0.01f && length(lf->world_position() - lf0) < 0.005f && length(rf->world_position() - rf0) < 0.005f);
    CHECK(worst <= 75.0f + 0.5f && head < 10.0f);  // (the time is printed, not asserted: a sanitizer build failed it)
  });
  test("autopose: balance keeps the center of mass over the feet when the head is pushed forward; out of reach the arm points at the target, nothing breaks", [&] {
    float off[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
      Scene s;
      GameObject *rig = create_rig(s, false, Vec3(0.0f));
      const body::Body b = body::build(s, *rig, 75.0f);
      GameObject *head = s.find_by_name("Head"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
      autopose::Settings st;
      st.balance = k == 0;
      const autopose::Result r = autopose::solve(*rig, {{head, head->world_position() + Vec3(0, -0.1f, 0.35f), 1.0f}}, {lf, rf}, &b, st);
      std::vector<ArmatureBone> now;
      armature_bones(*rig, now);
      const Vec3 c = body::state(b, now).com, mid = (lf->world_position() + rf->world_position()) * 0.5f;
      off[k] = std::sqrt((c.x - mid.x) * (c.x - mid.x) + (c.z - mid.z) * (c.z - mid.z));
      (void)r;
    }
    std::printf("    head forward: the center of mass %.1f cm from over the feet with balance, %.1f cm without\n", off[0] * 100.0f, off[1] * 100.0f);
    CHECK(off[0] < 0.6f * off[1]);
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    const body::Body b = body::build(s, *rig, 75.0f);
    GameObject *hand = s.find_by_name("LeftHand"), *ua = s.find_by_name("LeftUpperArm"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
    const Vec3 lf0 = lf->world_position(), far = Vec3(-5.0f, 1.5f, 0.0f);
    const autopose::Result r = autopose::solve(*rig, {{hand, far, 1.0f}}, {lf, rf}, &b);
    const Vec3 arm = normalize(hand->world_position() - ua->world_position()), want = normalize(far - ua->world_position());
    bool finite = true;
    for (const auto &p : r141_pose_of(*rig)) finite = finite && std::isfinite(p.first->local().rotation.w);
    std::printf("    5 m away: %.2f m short (said), the arm %.1f degrees off the target's direction, the foot %.2f mm, all finite: %s\n", r.error,
                std::acos(std::min(1.0f, dot(arm, want))) * 57.2957795f, length(lf->world_position() - lf0) * 1000.0f, finite ? "yes" : "NO");
    /* (a 5 m pull leans the hips to their 30 cm limit and the legs to theirs: the feet within 2 cm then; a reach within
     * the body's holds them to a millimetre, above) */
    CHECK(finite && r.error > 3.0f && dot(arm, want) > 0.9f && length(lf->world_position() - lf0) < 0.02f);
  });
  test("autopose (review): the hips dragged down crouch the body - the feet stay down and flat, the knees bend forward, not sideways", [&] {
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    const body::Body b = body::build(s, *rig, 75.0f);
    GameObject *hips = s.find_by_name("Hips"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot"), *knee = s.find_by_name("LeftLowerLeg");
    const Vec3 lf0 = lf->world_position(), rf0 = rf->world_position(), knee0 = knee->world_position();
    const Quat lq0 = lf->world_rotation();
    const autopose::Result r = autopose::solve(*rig, {{hips, hips->world_position() + Vec3(0, -0.25f, 0), 1.0f}}, {lf, rf}, &b);
    const Vec3 dk = knee->world_position() - knee0;
    const Quat dq = normalize(lf->world_rotation() * lq0.conjugate());
    const float foot_turn = 2.0f * std::acos(std::min(1.0f, std::fabs(dq.w))) * 57.2957795f;
    std::printf("    hips 25 cm down: %.1f mm off; the feet %.2f mm and %.2f degrees; the knee moved (%.3f, %.3f, %.3f)\n", r.error * 1000.0f,
                std::max(length(lf->world_position() - lf0), length(rf->world_position() - rf0)) * 1000.0f, foot_turn, dk.x, dk.y, dk.z);
    CHECK(r.error < 0.01f && length(lf->world_position() - lf0) < 0.005f && length(rf->world_position() - rf0) < 0.005f && foot_turn < 1.0f);
    CHECK(dk.z > 0.03f && std::fabs(dk.x) < 0.5f * dk.z);  // (forward, the way the knee already bends - the rig faces +Z)
  });
  test("puppet handles set by hand (round 324): Animation > Puppet > Handle Bones > Left Hand > Use the Selected Bone puts the left-hand handle on the bone picked; kept with the armature; Found Automatically and `autopose handle lhand auto` put it back", [&] {
    Editor ed;
    r34_open(ed);
    ed.record_buttons_for_test(true);
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("window Animation");
    ed.command("select LeftLowerArm");
    ed.command("anim new Pose");
    ed.command("autopose on");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    auto click = [&](const std::string &key) {
      Recti b;
      if (!ed.button_rect_for_test(key, b)) return std::printf("    no '%s'\n", key.c_str()), false;
      r34_click(ed, b.x + b.w / 2, b.y + b.h / 2);
      ed.step_frame_headless();
      return true;
    };
    auto hover = [&](const std::string &key) {
      Recti b;
      if (!ed.button_rect_for_test(key, b)) return std::printf("    no '%s'\n", key.c_str()), false;
      for (int i = 0; i < 4; i++) ed.step_frame_headless({r34_mouse(R34ET::MouseMove, b.x + b.w / 2, b.y + b.h / 2)});
      return true;
    };
    Recti h;
    CHECK(ed.button_rect_for_test("puppet:LeftHand", h));  // (found: the hand)
    CHECK(click("Puppet") && hover("submenu:Handle Bones") && hover("submenu:Left Hand: LeftHand") && click("menu:Use the Selected Bone (LeftLowerArm)"));
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    const Armature *a = ed.scene().find_by_name(rig->name) ? ed.scene().find_by_name(rig->name)->get<Armature>() : nullptr;
    std::printf("    the armature's Puppet Handles: \"%s\"\n", a ? a->puppet_bones.c_str() : "(none)");
    CHECK(a && a->puppet_bones == "Left Hand=LeftLowerArm");
    CHECK(ed.button_rect_for_test("puppet:LeftLowerArm", h));
    ed.record_buttons_for_test(false), ed.record_buttons_for_test(true);
    ed.command("autopose handle lhand auto");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    CHECK(ed.button_rect_for_test("puppet:LeftHand", h) && !ed.button_rect_for_test("puppet:LeftLowerArm", h) && a && a->puppet_bones.empty());
    ed.command("autopose handle lhand NoSuchBone");
    CHECK(a && a->puppet_bones.empty());
    ed.command("autopose off");
  });
  test("autopose in the editor: a drag poses the body, keys it at the playhead (one undo step); IK targets follow; a locked hand stays", [&] {
    Editor ed;
    r34_open(ed);
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new Pose");
    ed.step_frame_headless();
    ed.command("autopose on");
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    /* (within the arm's reach: with the other hand locked the chest can't turn to help) */
    const Vec3 to = hand->world_position() + Vec3(0.15f, 0.2f, 0.1f), rh0 = ed.scene().find_by_name("RightHand")->world_position();
    ed.command("autopose lock RightHand");
    ed.command(strprintf("autopose drag LeftHand %f %f %f", to.x, to.y, to.z));
    const Vec3 elbow = ed.scene().find_by_name("LeftLowerArm")->world_position();
    auto dbg = [&](const char *when) {
      const Vec3 h = ed.scene().find_by_name("Hips")->world_position();
      std::printf("    DEBUG %s: hand %.3f off, hips (%.3f %.3f %.3f)\n", when, length(ed.scene().find_by_name("LeftHand")->world_position() - to), h.x, h.y, h.z);
    };
    dbg("after drag");
    ed.step_frame_headless();  // (IK solves on the pose: its target and pole moved with it, nothing pulls back)
    dbg("after IK");
    Scene &s = ed.scene();
    const float elbow_kept = length(s.find_by_name("LeftLowerArm")->world_position() - elbow);
    const float reached = length(s.find_by_name("LeftHand")->world_position() - to), kept = length(s.find_by_name("RightHand")->world_position() - rh0);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    /* (IK turns the arm: its target is what's keyed, and IK poses the arm from it) */
    const std::string arm_path = clip ? anim_path(*rig, *s.find_by_name("LeftHandIK")) : "";
    const bool keyed = clip && clip->find(arm_path, "Position", 0) != nullptr;
    ed.command("undo");
    ed.step_frame_headless();
    AnimationClipPtr c2 = ed.anim_clip_for_test();
    const bool undone = c2 && c2->find(arm_path, "Position", 0) == nullptr;
    std::printf("    the hand %.1f mm from the target after IK, the elbow %.1f mm from where AutoPose put it; the locked hand moved %.1f mm; keyed: %s; "
                "undone in one step: %s\n", reached * 1000.0f, elbow_kept * 1000.0f, kept * 1000.0f, keyed ? "yes" : "no", undone ? "yes" : "no");
    CHECK(reached < 0.02f && elbow_kept < 0.02f && kept < 0.01f && keyed && undone);
  });
}

static void tests_round149_to_round151() {
  /* ---------------------------------------------------------------- round 149: the AI download (task 0129) */
  /* The model's skeleton (tools/inbetween/cmu.py's, from the CMU data) and a stand-in for the network: the interpolation
   * it is given, the hips lifted by `bump` metres mid-span (so the tests see the span made), counted. */
  struct R149Fake : ai::Runtime {
    float bump = 0.0f;
    int calls = 0;
    R149Fake() {
      const float o[22][3] = {{0.000f, 0.000f, 0.000f}, {0.090f, -0.096f, 0.047f}, {0.135f, -0.371f, 0.000f}, {0.144f, -0.396f, 0.000f}, {0.010f, -0.026f, 0.110f},
                              {-0.088f, -0.096f, 0.047f}, {-0.136f, -0.375f, 0.000f}, {-0.144f, -0.395f, 0.000f}, {-0.012f, -0.032f, 0.112f}, {0.000f, 0.000f, 0.000f},
                              {0.000f, 0.114f, -0.008f}, {0.001f, 0.114f, 0.001f}, {0.001f, 0.115f, 0.005f}, {0.001f, 0.188f, -0.004f}, {0.001f, 0.115f, 0.005f},
                              {0.181f, 0.067f, -0.006f}, {0.283f, 0.000f, 0.000f}, {0.189f, 0.000f, 0.000f}, {0.001f, 0.115f, 0.005f}, {-0.178f, 0.068f, -0.009f},
                              {-0.287f, 0.000f, 0.000f}, {-0.189f, 0.000f, 0.000f}};
      for (const auto &v : o) info.offsets.push_back(Vec3(v[0], v[1], v[2]));
      info.parents = {-1, 0, 1, 2, 3, 0, 5, 6, 7, 0, 9, 10, 11, 12, 11, 14, 15, 16, 11, 18, 19, 20};
      info.styles = {"walk", "run", "jump", "fall", "crawl", "combat", "acrobatic", "other"};
      info.hidden = 4;
    }
    bool run(const std::vector<float> &frames, const std::vector<float> &known, int, int W, std::vector<float> &out, std::string &,
             std::vector<float> *hidden) override {
      calls++;
      out = frames;
      int first = -1, last = -1;
      for (int t = 0; t < W; t++)
        if (known[(size_t)t] == 0.0f) last = t, first = first < 0 ? t : first;
      for (int t = first; first >= 0 && t <= last; t++) out[(size_t)t * ai::kFeatures + 1] += bump * std::sin(3.14159265f * (float)(t - first + 1) / (float)(last - first + 2));
      if (!hidden) return true;
      /* Its "last features": where each frame is in the span (enough for a fit to learn the lift away). */
      hidden->assign((size_t)W * info.hidden, 0.0f);
      for (int t = first; first >= 0 && t <= last; t++) {
        const float u = (float)(t - first + 1) / (float)(last - first + 2);
        float *h = &(*hidden)[(size_t)t * info.hidden];
        h[0] = std::sin(3.14159265f * u), h[1] = u, h[2] = u * u, h[3] = 1.0f;
      }
      return true;
    }
  };
  /* An archive of `files` (name, text) in `dir`, the platform's kind (zip on Windows), and its path. */
  auto r149_archive = [](const std::string &dir, const std::vector<std::pair<std::string, std::string>> &files) {
    const std::string src = fs::join(dir, "src");
    fs::make_dirs(src);
    for (const auto &f : files) fs::write_file(fs::join(src, f.first), f.second);
    const std::string path = fs::join(dir, ai::archive_name());
    std::vector<std::string> argv;
#ifdef _WIN32
    const char *root = std::getenv("SystemRoot");
    argv = {fs::join(fs::join(root ? root : "C:\\Windows", "System32"), "tar.exe"), "-a", "-cf", path, "-C", src};
#else
    argv = {"tar", "-czf", path, "-C", src};
#endif
    for (const auto &f : files) argv.push_back(f.first);
    sys::run_program(argv);
    return path;
  };
  test("ai download: refused when it doesn't match its checksum; an install that can't run is removed again; without it, AI Inbetween says how to get it", [&] {
    const std::string dir = fs::join(test_dir(), "r149");
    const std::string install = fs::join(dir, "install");
    set_env("BLENDITY_AI_DIR", install);
    std::string e;
    ai::remove(e);
    const std::string archive = r149_archive(dir, {{"inbetween.json", "{\"offsets\": [], \"parents\": [], \"styles\": [\"walk\"], \"ctx\": 10}"},
                                                   {"inbetween.onnx", "not a model"}});
    fs::write_file(archive + ".sha256", std::string(64, '0') + "  " + ai::archive_name() + "\n");
    Editor ed;
    r34_open(ed);
    ed.command("ai install " + archive);  // (the checksum beside it doesn't match: refused, nothing unpacked)
    for (int i = 0; i < 2000 && ed.ai_chore_busy_for_test(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(2)), ed.step_frame_headless();
    const bool refused = !fs::exists(fs::join(install, "inbetween.onnx"));
    fs::remove_file(archive + ".sha256");
    ed.command("ai install " + archive);  // (no checksum: unpacked, but there is no ONNX Runtime in it - removed again)
    for (int i = 0; i < 2000 && ed.ai_chore_busy_for_test(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(2)), ed.step_frame_headless();
    const bool removed = !fs::exists(fs::join(install, "inbetween.onnx")) && !ai::install_problem().empty();
    ed.command("assist on ai");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(20.0f, 0.0f, 0.0f));
    ed.mark_changed_for_test("A rig");
    ed.command("select " + rig->name);
    ed.step_frame_headless();
    ed.command("ai span 0 10");
    const bool nothing = !ed.ai_busy_for_test() && !ed.ai_ghost_for_test();
    std::printf("    a wrong checksum refused: %s; an install that can't run removed: %s; without it nothing made: %s ('%s')\n", refused ? "yes" : "no",
                removed ? "yes" : "no", nothing ? "yes" : "no", ai::install_problem().c_str());
    CHECK(refused && removed && nothing);
    /* An archive holding anything but the download's own files: refused before anything is unpacked. */
    const std::string odd = r149_archive(fs::join(dir, "odd"), {{"inbetween.onnx", "x"}, {"evil.txt", "not ours"}});
    ed.command("ai install " + odd);
    for (int i = 0; i < 2000 && ed.ai_chore_busy_for_test(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(2)), ed.step_frame_headless();
    const bool foreign = !fs::exists(fs::join(install, "evil.txt")) && !fs::exists(fs::join(install + ".new", "evil.txt"));
    std::printf("    an archive with a file of another kind refused, nothing unpacked: %s\n", foreign ? "yes" : "no");
    CHECK(foreign);
    set_env("BLENDITY_AI_DIR", fs::join(test_dir(), "no_ai"));
  });
  /* With a real install (BLENDITY_AI_TEST_INSTALL: an archive tools/inbetween/package.py built, unpacked): the
   * network loaded through ONNX Runtime, 60 frames timed. Skipped where there is none (CI). */
  test("ai download: a real install loads ONNX Runtime and makes 60 frames in under 100 ms on the CPU (skipped without one)", [&] {
    const char *real = std::getenv("BLENDITY_AI_TEST_INSTALL");
    if (!real || !*real) return (void)std::printf("    (no BLENDITY_AI_TEST_INSTALL: skipped)\n");
    set_env("BLENDITY_AI_DIR", real);
    std::string e;
    double ms = 0, best = 1e9;
    bool ok = true;
    for (int i = 0; i < 4 && ok; i++) ok = ai::probe(e, &ms), best = std::min(best, ms);  // (the first run warms up)
    std::printf("    ONNX Runtime: %s, 60 frames in %.1f ms\n", ok ? "loaded" : e.c_str(), best);
    CHECK(ok && best < 100.0);
    set_env("BLENDITY_AI_DIR", fs::join(test_dir(), "no_ai"));
  });
  /* ---------------------------------------------------------------- round 150: AI inbetweening in the Animation window (task 0130) */
  /* A person with a clip: keys on the hips' height and a thigh's turn at frames 0, 10, 40 and 50. */
  auto r150_person = [](Editor &ed) {
    r34_open(ed);
    GameObject *rig = create_rig(ed.scene(), false, Vec3(20.0f, 0.0f, 0.0f));
    fs::remove_file(fs::join(fs::join(std::getenv("BLENDITY_PROJECT"), "Assets/AI"), rig->name + ".aihead"));  // (no fit from an earlier run)
    ed.mark_changed_for_test("A person");
    ed.command("select " + rig->name);
    ed.step_frame_headless();
    ed.command("anim new Span");
    for (int f : {0, 10, 40, 50}) {
      ed.command(strprintf("anim key Hips Position 1 %d %g", f, 0.95 + 0.02 * (f % 20 == 0)));
      ed.command(strprintf("anim key LeftUpperLeg Rotation 0 %d %g", f, f == 10 ? 30.0 : f == 40 ? -20.0 : 0.0));
    }
    ed.step_frame_headless();
    return rig;
  };
  auto r150_wait = [](Editor &ed) {
    for (int i = 0; i < 400 && ed.ai_busy_for_test(); i++) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      ed.step_frame_headless();
    }
    ed.step_frame_headless();
  };
  test("ai inbetween: only the span between the keys is made - its ends meet them, every other key untouched; the same seed the same keys; Apply undone whole", [&] {
    Editor ed;
    auto fake = std::make_shared<R149Fake>();
    fake->bump = 0.1f;
    ed.ai_set_runtime_for_test(fake);
    r150_person(ed);
    ed.command("ai span 10 40");  // (off: refused)
    const bool off = fake->calls == 0;
    ed.command("assist on ai");
    AnimationClipPtr clip = ed.anim_clip_for_test();
    AnimationClip before = *clip;
    ed.command("ai span 10 40");
    r150_wait(ed);
    AnimationClip made = ed.ai_result_for_test();
    const AnimTrack *hy = made.find("Hips", "Position", 1);
    const AnimTrack *hy0 = before.find("Hips", "Position", 1);
    /* Outside the span and its ends: the very same keys. */
    bool outside = hy && hy0;
    for (const AnimTrack &t0 : before.tracks) {
      const AnimTrack *t = const_cast<AnimationClip &>(made).find(t0.path, t0.property, t0.axis);
      for (const AnimKey &k : t0.keys)
        if (k.frame <= 10.01f || k.frame >= 39.99f) outside = outside && t && t->key_at(k.frame) >= 0 && std::fabs(t->keys[(size_t)t->key_at(k.frame)].value - k.value) < 1e-5f;
    }
    int inside = 0;
    for (int f = 11; hy && f < 40; f++) inside += hy->key_at((float)f) >= 0;
    const float lift = hy && hy0 ? hy->sample(25.0f) - hy0->sample(25.0f) : 0.0f;
    /* The same seed again: the same keys. */
    ed.command("ai span 10 40");
    r150_wait(ed);
    AnimationClip second = ed.ai_result_for_test();
    const AnimTrack *again = second.find("Hips", "Position", 1);
    bool same = again && hy && again->keys.size() == hy->keys.size();
    for (size_t i = 0; same && i < hy->keys.size(); i++) same = std::fabs(again->keys[i].value - hy->keys[i].value) < 1e-6f;
    /* Apply, then undo: the clip as it was. */
    ed.command("ai apply");
    ed.step_frame_headless();
    const bool applied = ed.anim_clip_for_test()->find("Hips", "Position", 1)->key_at(25.0f) >= 0;
    ed.command("undo");
    ed.step_frame_headless();
    const AnimTrack *u = ed.anim_clip_for_test()->find("Hips", "Position", 1);
    const bool undone = u && u->keys.size() == hy0->keys.size() && u->key_at(25.0f) < 0;
    /* (0.1 of the model's metres, scaled to this rig's legs: about 0.11 m) */
    std::printf("    off: refused %s; %d of 29 frames inside keyed, the hips %.3f m higher mid-span (the stand-in's lift); outside untouched: %s; "
                "same seed same keys: %s; applied %s, undone whole %s\n",
                off ? "yes" : "no", inside, lift, outside ? "yes" : "no", same ? "yes" : "no", applied ? "yes" : "no", undone ? "yes" : "no");
    CHECK(off && inside == 29 && lift > 0.07f && lift < 0.15f && outside && same && applied && undone);
  });
  /* With the real model (BLENDITY_AI_TEST_INSTALL): a walk's middle 29 frames taken out and made again come closer to
   * the walk than the keys' own interpolation does - the feet, hands and head. Skipped without one (CI). */
  test("ai inbetween with the real model: a walk's middle made again is closer to the walk than the keys' interpolation (skipped without one)", [&] {
    const char *real = std::getenv("BLENDITY_AI_TEST_INSTALL");
    if (!real || !*real) return (void)std::printf("    (no BLENDITY_AI_TEST_INSTALL: skipped)\n");
    set_env("BLENDITY_AI_DIR", real);
    Editor ed;
    r34_open(ed);
    GameObject *rig = create_rig(ed.scene(), false, Vec3(20.0f, 0.0f, 0.0f));
    ed.mark_changed_for_test("A person");
    ed.command("select " + rig->name);
    ed.step_frame_headless();
    ed.command("assist on walk");
    ed.command("assist on ai");
    ed.command("anim new Walk");
    ed.command("walk cycle walk 1.4 3 travel");
    ed.step_frame_headless();
    AnimationClip walk = *ed.anim_clip_for_test();
    const int from = 20, to = 50;
    /* The keys inside the span deleted: what the keys' interpolation gives there. */
    AnimationClip holed = walk;
    for (AnimTrack &t : holed.tracks)
      t.keys.erase(std::remove_if(t.keys.begin(), t.keys.end(), [&](const AnimKey &k) { return k.frame > from + 0.01f && k.frame < to - 0.01f; }), t.keys.end());
    *ed.anim_clip_for_test() = holed;
    ed.anim_clip_for_test()->touch();
    ed.command("ai style walk");
    ed.command(strprintf("ai span %d %d", from, to));
    r150_wait(ed);
    const gait::Rig g = gait::analyse(ed.scene(), *rig);
    std::vector<GameObject *> ends{g.legs[0].foot, g.legs[1].foot, g.arms[0].hand, g.arms[1].hand, g.head};
    auto places = [&](const AnimationClip &c) {
      std::vector<Vec3> p;
      body::for_each_frame(ed.scene(), *rig, c, from + 1, to - 1, [&](int) {
        for (GameObject *e : ends) p.push_back(e->world_position());
      });
      return p;
    };
    const std::vector<Vec3> truth = places(walk), lerp = places(holed), net = places(ed.ai_result_for_test());
    double el = 0, en = 0;
    for (size_t i = 0; i < truth.size() && i < net.size(); i++) el += length(lerp[i] - truth[i]), en += length(net[i] - truth[i]);
    el /= std::max<size_t>(1, truth.size()), en /= std::max<size_t>(1, truth.size());
    std::printf("    a walk's frames %d-%d made again: the feet, hands and head %.1f cm from the walk on average; the keys' interpolation %.1f cm\n",
                from + 1, to - 1, en * 100.0, el * 100.0);
    CHECK(ed.ai_ghost_for_test() && en < el);
    set_env("BLENDITY_AI_DIR", fs::join(test_dir(), "no_ai"));
  });
  test("ai inbetween: the curves outside the span keep their shape; a yaw keyed past 180 degrees is met without a spin; another character's clip never gets it", [&] {
    Editor ed;
    auto fake = std::make_shared<R149Fake>();
    ed.ai_set_runtime_for_test(fake);
    GameObject *rig = r150_person(ed);
    ed.command("assist on ai");
    /* Not a peak at the ends (an Auto slope there would follow the new keys inside), and the hips turning 200 degrees. */
    for (int f : {0, 10, 40, 50}) ed.command(strprintf("anim key Hips Position 1 %d %g", f, 0.90 + 0.05 * f / 10.0 * (f > 10 ? 0.5 : 1.0)));
    ed.command("anim key Hips Rotation 1 10 0");
    ed.command("anim key Hips Rotation 1 40 200");
    ed.step_frame_headless();
    AnimationClip before = *ed.anim_clip_for_test();
    ed.command("ai span 10 40");
    r150_wait(ed);
    AnimationClip made = ed.ai_result_for_test();
    const AnimTrack *b = before.find("Hips", "Position", 1), *a = made.find("Hips", "Position", 1);
    float outside = 0.0f;
    for (float f : {2.5f, 5.0f, 7.5f, 42.5f, 45.0f, 47.5f}) outside = std::max(outside, std::fabs(a->sample(f) - b->sample(f)));
    const AnimTrack *yaw = made.find("Hips", "Rotation", 1);
    float jump = 0.0f;
    for (float f = 10.0f; f < 40.0f; f += 1.0f) jump = std::max(jump, std::fabs(yaw->sample(f + 1.0f) - yaw->sample(f)));
    /* Another character selected: Apply refused, its clip untouched. */
    GameObject *other = create_rig(ed.scene(), false, Vec3(25.0f, 0.0f, 0.0f));
    ed.mark_changed_for_test("Another");
    ed.command("select " + other->name);
    ed.step_frame_headless();
    ed.command("anim new Other");
    ed.command("anim key Hips Position 1 0 0.9");
    ed.step_frame_headless();
    const size_t tracks = ed.anim_clip_for_test()->tracks.size();
    ed.command("ai apply");
    ed.step_frame_headless();
    const bool kept = ed.anim_clip_for_test()->tracks.size() == tracks && ed.anim_clip_for_test()->name != before.name;
    std::printf("    outside the span the hips' curve moved at most %.6f m; the yaw's largest step inside %.1f degrees (0 to 200 over 30 frames); "
                "another character's clip untouched by Apply: %s\n", outside, jump, kept ? "yes" : "no");
    CHECK(outside < 1e-4f && jump < 12.0f && kept);
    (void)rig;
  });
  test("ai inbetween: refused for four legs, a span past the clip's end, and an answer that isn't numbers", [&] {
    Editor ed;
    auto fake = std::make_shared<R149Fake>();
    ed.ai_set_runtime_for_test(fake);
    r150_person(ed);
    ed.command("assist on ai");
    ed.command("ai span 40 400");
    r150_wait(ed);
    const bool past = !ed.ai_ghost_for_test() && fake->calls == 0;
    fake->bump = std::numeric_limits<float>::quiet_NaN();
    ed.command("ai span 10 40");
    r150_wait(ed);
    const bool nan = !ed.ai_ghost_for_test() && fake->calls == 1;
    Editor dog_ed;
    dog_ed.ai_set_runtime_for_test(std::make_shared<R149Fake>());
    r34_open(dog_ed);
    GameObject *dog = create_rig(dog_ed.scene(), true, Vec3(20.0f, 0.0f, 0.0f));
    dog_ed.mark_changed_for_test("A dog");
    dog_ed.command("select " + dog->name);
    dog_ed.step_frame_headless();
    dog_ed.command("anim new Dog");
    dog_ed.command("anim key Hips Position 1 0 0.5");
    dog_ed.command("anim key Hips Position 1 20 0.5");
    dog_ed.command("assist on ai");
    dog_ed.command("ai span 0 20");
    r150_wait(dog_ed);
    const bool four = !dog_ed.ai_ghost_for_test() && !dog_ed.ai_busy_for_test();
    std::printf("    refused: a span past the end %s, a NaN answer %s, a four-legged rig %s\n", past ? "yes" : "no", nan ? "yes" : "no", four ? "yes" : "no");
    CHECK(past && nan && four);
  });
  test("ai inbetween: a person's pose goes to the model's skeleton and back unchanged (mirrored, faced, scaled, the rest poses aligned)", [&] {
    Editor ed;
    auto fake = std::make_shared<R149Fake>();
    ed.ai_set_runtime_for_test(fake);
    GameObject *rig = r150_person(ed);
    ed.command("assist on ai");
    /* Both ends one pose (frame 10's: the thigh turned 30 degrees): what the stand-in hands back (that pose
     * throughout) must come out as exactly that pose on every made frame. */
    ed.command("anim key LeftUpperLeg Rotation 0 40 30");
    ed.command("anim key Hips Position 1 40 0.95");
    ed.step_frame_headless();
    ed.command("ai span 10 40");
    r150_wait(ed);
    const gait::Rig g = gait::analyse(ed.scene(), *rig);
    std::vector<std::pair<GameObject *, Quat>> at10;
    AnimationClipPtr clip = ed.anim_clip_for_test();
    body::for_each_frame(ed.scene(), *rig, *clip, 10, 10, [&](int) {
      for (GameObject *b : {g.hips, g.legs[0].upper, g.legs[0].lower, g.legs[1].upper, g.spine.empty() ? g.hips : g.spine[0], g.arms[0].upper})
        at10.push_back({b, b->world_rotation()});
    });
    float worst = 0.0f;
    AnimationClip made = ed.ai_result_for_test();
    body::for_each_frame(ed.scene(), *rig, made, 25, 25, [&](int) {
      for (const auto &b : at10) {
        const Quat d = b.first->world_rotation() * b.second.conjugate();
        worst = std::max(worst, 2.0f * std::acos(std::min(1.0f, std::fabs(d.w))) * 57.29578f);
      }
    });
    std::printf("    the pose through the model's skeleton and back: at most %.3f degrees off\n", worst);
    CHECK(ed.ai_ghost_for_test() && worst < 0.5f);
  });
  /* ---------------------------------------------------------------- round 151: fine-tuning on your own clips (task 0131) */
  test("ai fine-tune: fitted to the character's clips it misses them less; saved beside the project; off, the shipped model again; Stop keeps the last fit", [&] {
    Editor ed;
    auto fake = std::make_shared<R149Fake>();
    fake->bump = 0.1f;  // (the stand-in's habit the clips don't have: a fit should learn it away)
    ed.ai_set_runtime_for_test(fake);
    GameObject *rig = r150_person(ed);
    ed.command("assist on ai");
    ed.command("assist on walk");
    ed.command("anim new Walk");
    ed.command("walk cycle walk 1.4 3 travel");  // (a second clip of this person: a walk)
    ed.step_frame_headless();
    auto four_keys = [&] {  // (r150_person's keys, in the current clip)
      for (int f : {0, 10, 40, 50}) {
        ed.command("anim key Hips Position 1 " + std::to_string(f) + (f % 20 == 0 ? " 0.97" : " 0.95"));
        ed.command("anim key LeftUpperLeg Rotation 0 " + std::to_string(f) + (f == 10 ? " 30" : f == 40 ? " -20" : " 0"));
      }
      ed.step_frame_headless();
    };
    auto wait_tune = [&] {
      for (int i = 0; i < 2000 && ed.ai_tuning_for_test(); i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        ed.step_frame_headless();
      }
    };
    /* A span made by the shipped model first (the stand-in's lift), then the fit, then the span again with it and
     * without: off, exactly the shipped model's answer. */
    auto lift = [&] {
      ed.command("ai span 10 40");
      r150_wait(ed);
      AnimationClip made = ed.ai_result_for_test();
      AnimationClipPtr clip = ed.anim_clip_for_test();
      const AnimTrack *a = made.find("Hips", "Position", 1), *b = clip ? clip->find("Hips", "Position", 1) : nullptr;
      return a && b ? a->sample(25.0f) - b->sample(25.0f) : 99.0f;
    };
    ed.command("anim new Check");
    four_keys();
    const float shipped = lift();
    ed.command("ai finetune");
    wait_tune();
    const ai::Head fitted = ed.ai_head_for_test();
    const std::string file = fs::join(fs::join(std::getenv("BLENDITY_PROJECT"), "Assets/AI"), rig->name + ".aihead");
    const bool saved = fs::exists(file);
    const float with = lift();
    ed.command("ai finetune off");
    const float without = lift();
    ed.command("ai finetune on");
    /* Stop at once: the fit already made stays. */
    std::string text0;
    fs::read_file(file, text0);
    ed.command("ai finetune");
    ed.command("ai finetune stop");
    wait_tune();
    std::string text1;
    fs::read_file(file, text1);
    std::printf("    fitted on %d windows: their RMS error %.5f before, %.5f after; saved: %s; a made span's lift %.4f m by the shipped model, %.4f m with "
                "the fit, %.4f m with it off; stopped at once, the last fit kept: %s\n",
                fitted.windows, fitted.before, fitted.after, saved ? "yes" : "no", shipped, with, without, text0 == text1 && ed.ai_head_for_test().valid() ? "yes" : "no");
    CHECK(fitted.valid() && fitted.windows > 20 && fitted.after < fitted.before && saved);
    CHECK(std::fabs(without - shipped) < 1e-6f && std::fabs(with - shipped) > 1e-4f && text0 == text1 && ed.ai_head_for_test().valid());
    fs::remove_file(file);  // (the next run starts without a fit)
  });
}

static void tests_round174() {
  /* ---------------------------------------------------------------- round 174: IK handles in metres, a size preference, rotatable targets (task 0156) */
  test("IK handles: a target's box is a fifth of the shin on a rig scaled 100 or 0.01 as on one at 1, Fit Control Sizes corrects a loaded rig, and the size preference scales the wire and the pick", [&] {
    /* The drawn box's edge against the shin's world length, for a rig at three scales. */
    auto box_edge = [&](Editor &ed, const char *target) {
      GameObject *t = ed.scene().find_by_name(target);
      std::vector<std::pair<Vec3, Vec3>> segs;
      ed.rig_control_segments(*t, *t->get<RigControl>(), segs);
      float edge = 0.0f;
      for (auto &sg : segs) edge = std::max(edge, length(sg.second - sg.first));
      return edge;
    };
    auto shin_len = [&](Editor &ed) {
      GameObject *s = ed.scene().find_by_name("RightLowerLeg");
      return length(s->world_matrix().point({0, s->get<Bone>()->length, 0}) - s->world_position());
    };
    float ratio[3] = {0, 0, 0};
    const float scales[3] = {1.0f, 100.0f, 0.01f};
    for (int k = 0; k < 3; k++) {
      Editor ed;
      ed.init_headless(800, 500);
      ed.command("create Armature");  // (a plain armature, scaled before the rig is built on it)
      ed.command("rig humanoid");
      GameObject *rig = ed.scene().find_by_name("Humanoid");
      rig->set_local_scale(Vec3(scales[k]));
      ed.step_frame_headless();
      ed.command("ik fitsizes Humanoid");  // (the rig's bones were made at scale 1: the handles are refitted to the scaled lengths)
      ed.step_frame_headless();
      ratio[k] = box_edge(ed, "RightFootIK") / shin_len(ed);
    }
    std::printf("    the target box's edge over the shin's world length: %.3f at scale 1, %.3f at 100, %.3f at 0.01 (0.4 = a fifth of the bone each side)\n", ratio[0], ratio[1],
                ratio[2]);
    for (int k = 0; k < 3; k++) CHECK(std::fabs(ratio[k] - 0.4f) < 0.004f);
    /* IK added to a rig already scaled by 100 (an FBX import's root): a fifth of the shin at once, no refit. */
    {
      Editor ed;
      ed.init_headless(800, 500);
      ed.command("rig humanoid");
      ed.command("ik remove RightLowerLeg");
      ed.scene().find_by_name("Humanoid")->set_local_scale(Vec3(100.0f));
      ed.step_frame_headless();
      ed.command("ik add RightLowerLeg");
      ed.step_frame_headless();
      const float at_creation = box_edge(ed, "RightLowerLegIK") / shin_len(ed);
      std::printf("    IK added on a rig already at scale 100: the box %.3f of the shin at once\n", at_creation);
      CHECK(std::fabs(at_creation - 0.4f) < 0.004f);
    }
    /* A loaded rig whose FK handles were sized the old way (the bone's own length, not metres) under a root scaled by
     * 100: a hundred times too small, until Fit Control Sizes. */
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("rig humanoid");
    GameObject *rig = ed.scene().find_by_name("Humanoid");
    ed.command("fk add Spine");
    ed.step_frame_headless();
    GameObject *fk = ed.scene().find_by_name("SpineFK"), *spine = ed.scene().find_by_name("Spine"), *t = ed.scene().find_by_name("RightFootIK");
    CHECK(fk && spine && t);
    if (!fk || !spine || !t) return;
    auto fk_ratio = [&] {
      std::vector<std::pair<Vec3, Vec3>> segs;
      ed.rig_control_segments(*fk, *fk->get<RigControl>(), segs);
      float r = 0.0f;
      for (auto &sg : segs) r = std::max(r, length(sg.first - fk->world_position()));
      return r / length(spine->world_matrix().point({0, spine->get<Bone>()->length, 0}) - spine->world_position());
    };
    const float fresh = fk_ratio();
    rig->set_local_scale(Vec3(100.0f));
    fk->get<RigControl>()->size = spine->get<Bone>()->length * 0.3f;  // (as a scene made before this round would hold it)
    ed.step_frame_headless();
    const float wrong = fk_ratio();
    ed.command("ik fitsizes");
    ed.step_frame_headless();
    const float fitted = fk_ratio();
    std::printf("    the FK circle's radius over the spine's length: %.3f fresh, %.4f on an old scaled rig, %.3f after Fit Control Sizes (0.3)\n", fresh, wrong, fitted);
    CHECK(std::fabs(fresh - 0.3f) < 0.003f && wrong < 0.01f && std::fabs(fitted - 0.3f) < 0.003f);
    /* The preference doubles the wire and the pick distance. */
    ed.command("overlay controls size 2");
    ed.step_frame_headless();
    CHECK(std::fabs(box_edge(ed, "RightFootIK") / shin_len(ed) - 0.8f) < 0.008f);
    ed.command("overlay controls size 1");
    /* The control's own scale no longer resizes the wire. */
    t->set_local_scale(Vec3(3.0f));
    ed.step_frame_headless();
    CHECK(std::fabs(box_edge(ed, "RightFootIK") / shin_len(ed) - 0.4f) < 0.004f);
  });

  test("IK handles: Rotate End ticked later keeps the foot as it is, Weight 0 leaves it at rest, a twist bone beside the hand isn't the hand, an FK control on the foot is refused, and a file without the field loads with it off", [&] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("rig humanoid");
    ed.step_frame_headless();
    GameObject *shin = ed.scene().find_by_name("RightLowerLeg"), *foot = ed.scene().find_by_name("RightFoot"), *t = ed.scene().find_by_name("RightFootIK");
    IKConstraint *ik = shin ? shin->get<IKConstraint>() : nullptr;
    CHECK(ik && foot && t);
    if (!ik || !foot || !t) return;
    auto fwd_of = [](GameObject *g) { return normalize(g->world_matrix().dir(Vec3(0, 1, 0))); };
    /* Rotate End off, the foot pitched 25 degrees and the handle turned: ticking Rotate End captures the offset on the
     * first solve, so the foot stays as it is instead of snapping to the handle. */
    ik->rotate_end = false, ik->end_set = false, ik->end_offset = Quat();
    foot->set_local_rotation(normalize(Quat::axis_angle(Vec3(1, 0, 0), 25.0f * kPi / 180.0f) * foot->get<Bone>()->rest_rotation));
    t->set_world_rotation(normalize(Quat::axis_angle(Vec3(0, 1, 0), 40.0f * kPi / 180.0f) * t->world_rotation()));
    ed.mark_changed_for_test("pitched, handle turned");
    ed.step_frame_headless();
    const Vec3 held = fwd_of(foot);
    ik->rotate_end = true;  // (the Inspector's tick)
    ed.mark_changed_for_test("tick");
    ed.step_frame_headless();
    std::printf("    Rotate End ticked with the foot pitched: the foot's direction moved by %.3f degrees\n", std::acos(std::max(-1.0f, std::min(1.0f, dot(held, fwd_of(foot))))) * 180.0f / kPi);
    CHECK(ik->end_set && dot(held, fwd_of(foot)) > 0.9999f);
    /* Weight 0: the leg and the foot at rest whatever the handle says. */
    ik->weight = 0.0f;
    t->set_world_rotation(normalize(Quat::axis_angle(Vec3(0, 1, 0), 60.0f * kPi / 180.0f) * t->world_rotation()));
    ed.mark_changed_for_test("weight 0");
    ed.step_frame_headless();
    const Quat fq = foot->local().rotation, pitched = normalize(Quat::axis_angle(Vec3(1, 0, 0), 25.0f * kPi / 180.0f) * foot->get<Bone>()->rest_rotation);
    CHECK(std::fabs(fq.x * pitched.x + fq.y * pitched.y + fq.z * pitched.z + fq.w * pitched.w) > 0.9999f);
    ik->weight = 1.0f;
    /* A twist bone beside the foot (its head up the shin, not at the tip): the foot is still the end bone. */
    GameObject *twist = ed.scene().create("RightShinTwist", shin);
    twist->set_local_position({0, shin->get<Bone>()->length * 0.5f, 0});
    twist->add<Bone>()->length = 0.1f;
    CHECK(ik_end_bone(*shin) == foot);
    /* An FK control on the foot is refused (IK turns it), and the solve settles (no re-solve every frame). */
    ed.command("fk add RightFoot");
    ed.step_frame_headless();
    CHECK(!ed.scene().find_by_name("RightFootFK"));
    ed.step_frame_headless();
    CHECK(!solve_constraints(ed.scene()));
    CHECK(ik_end_driven(ed.scene(), *foot) && !ik_end_driven(ed.scene(), *shin));
    /* A scene saved before Rotate End existed: the field missing, the IK loads with it off. */
    std::string text = save_scene_text(ed.scene()), stripped;
    std::istringstream is(text);
    for (std::string line; std::getline(is, line);)
      if (line.find("Rotate_End") == std::string::npos && line.find("End_Offset") == std::string::npos) stripped += line + "\n";
    Scene back;
    std::string err;
    CHECK(load_scene_text(stripped, back, err));
    const IKConstraint *bk = back.find_by_name("RightLowerLeg") ? back.find_by_name("RightLowerLeg")->get<IKConstraint>() : nullptr;
    CHECK(bk && !bk->rotate_end && !bk->end_set);
  });

}

/* ---------------------------------------------------------------- round 226: playback without the bookkeeping (task 0206) */
static void tests_round226() {
  test("animation: a clip of many tracks poses the objects it names - the first child of a name, as one track at a time found them - and Record turned on after playing still keys a move", [] {
    /* A root with 100 children, two of them named alike: the clip (300 tracks) moves the first of the name. */
    Scene s;
    GameObject *root = s.create("Root");
    std::vector<GameObject *> kids;
    for (int i = 0; i < 100; i++) {
      GameObject *c = s.create(i == 50 ? "Box 7" : strprintf("Box %d", i), root);
      kids.push_back(c);
    }
    AnimationClip clip;
    for (int i = 0; i < 100; i++)
      for (int axis = 0; axis < 3; axis++) {
        AnimTrack &t = clip.track(strprintf("Box %d", i), "Position", axis);
        t.set_key(1.0f, (float)i);
        t.set_key(10.0f, (float)i + 1.0f);
      }
    apply_clip(clip, *root, 10.0f);
    std::printf("    Box 7 (the first): x %.1f; the second of the name: x %.1f; Box 99: x %.1f\n", kids[7]->local().position.x,
                kids[50]->local().position.x, kids[99]->local().position.x);
    CHECK(kids[7]->local().position.x == 8.0f && kids[99]->local().position.x == 100.0f);
    CHECK(kids[50]->local().position.x == 0.0f);  // (the clip's "Box 7" is the first child of that name)
    CHECK(anim_target(*root, "Box 7") == kids[7]);
    /* Below the top level too, and the names a path can't spell: the same objects anim_target finds (or none). */
    GameObject *arm1 = s.create("Arm", root), *arm2 = s.create("Arm", root), *hand = s.create("Hand", arm2);
    GameObject *blank = s.create("", root), *under_blank = s.create("Box 1", blank);
    (void)arm1, (void)under_blank;
    AnimationClip deep = clip;
    deep.track("Arm/Hand", "Position", 0).set_key(1.0f, 5.0f);  // (the first Arm has no Hand: anim_target finds none)
    deep.track("", "Position", 0).set_key(1.0f, 9.0f);           // (the root itself)
    const float root_x = root->local().position.x;
    apply_clip(deep, *root, 1.0f);
    std::printf("    Arm/Hand x %.1f (the second Arm's Hand: not the track's); the root x %.1f; Box 1 x %.1f\n", hand->local().position.x,
                root->local().position.x, kids[1]->local().position.x);
    CHECK(anim_target(*root, "Arm/Hand") == nullptr && hand->local().position.x == 0.0f);
    CHECK(root->local().position.x == 9.0f && root_x != 9.0f);
    CHECK(kids[1]->local().position.x == 1.0f && under_blank->local().position.x == 0.0f);
    /* Played with Record off, stopped, Record on: a move still becomes a key. */
    Editor ed;
    ed.init_headless(1400, 900);
    ed.command("benchscene keyed1k");
    ed.command("anim play");
    for (int i = 0; i < 5; i++) ed.step_frame_headless();
    ed.command("anim stop");
    ed.command("anim frame 20");
    ed.command("anim record on");
    ed.step_frame_headless();
    GameObject *box = ed.scene().find_by_name("Box 3");
    CHECK(box != nullptr);
    if (!box) return;
    Transform t = box->local();
    t.position.z += 2.0f;
    box->set_local(t);
    ed.mark_changed_for_test("Move Box 3");
    ed.step_frame_headless();
    AnimationClipPtr c = ed.anim_clip_for_test();
    const AnimTrack *z = c ? c->find("Box 3", "Position", 2) : nullptr;
    std::printf("    recorded after playing: %s\n", z && z->key_at(20.0f) >= 0 ? strprintf("Box 3 z key at 20 = %g", z->keys[(size_t)z->key_at(20.0f)].value).c_str() : "nothing");
    CHECK(z && z->key_at(20.0f) >= 0 && std::fabs(z->keys[(size_t)z->key_at(20.0f)].value - t.position.z) < 1e-4f);
    ed.command("anim record off");
  });
}

/* ---------------------------------------------------------------- round 300: Puppet Posing's pose prior (task 0280) */

/* A person of 1.7 m standing in a T pose, facing +Z, named the Mixamo way: hips, spine, chest, neck, head, arms, legs. */
static GameObject *r300_person(Scene &s) {
  GameObject *rig = s.create("Rig");
  rig->add<Armature>();
  auto bone = [&](const std::string &name, GameObject *parent, Vec3 pos, Quat rot, float len) {
    GameObject *g = s.create(name, parent);
    g->set_local_position(pos);
    g->set_local_rotation(rot);
    Bone *b = g->add<Bone>();
    b->length = len, b->rest_position = pos, b->rest_rotation = rot;
    return g;
  };
  GameObject *hips = bone("mixamorig:Hips", rig, {0, 0.95f, 0}, Quat(), 0.1f);
  GameObject *spine = bone("mixamorig:Spine", hips, {0, 0.1f, 0}, Quat(), 0.15f);
  GameObject *chest = bone("mixamorig:Spine2", spine, {0, 0.15f, 0}, Quat(), 0.2f);
  GameObject *neck = bone("mixamorig:Neck", chest, {0, 0.2f, 0}, Quat(), 0.1f);
  bone("mixamorig:Head", neck, {0, 0.1f, 0}, Quat(), 0.2f);
  for (int side = 0; side < 2; side++) {
    const char *S = side ? "Right" : "Left";
    const float x = side ? 0.1f : -0.1f;
    GameObject *sh = bone(std::string("mixamorig:") + S + "Shoulder", chest, {x * 0.5f, 0.15f, 0}, Quat::euler({0, 0, side ? -90.0f : 90.0f}), 0.12f);
    GameObject *ua = bone(std::string("mixamorig:") + S + "Arm", sh, {0, 0.12f, 0}, Quat(), 0.28f);
    GameObject *la = bone(std::string("mixamorig:") + S + "ForeArm", ua, {0, 0.28f, 0}, Quat(), 0.25f);
    bone(std::string("mixamorig:") + S + "Hand", la, {0, 0.25f, 0}, Quat(), 0.08f);
    GameObject *up = bone(std::string("mixamorig:") + S + "UpLeg", hips, {x, 0, 0}, Quat::euler({180, 0, 0}), 0.45f);
    GameObject *lo = bone(std::string("mixamorig:") + S + "Leg", up, {0, 0.45f, 0}, Quat(), 0.43f);
    GameObject *ft = bone(std::string("mixamorig:") + S + "Foot", lo, {0, 0.43f, 0}, Quat::euler({-90, 0, 0}), 0.12f);
    bone(std::string("mixamorig:") + S + "ToeBase", ft, {0, 0.12f, 0}, Quat(), 0.05f);
  }
  return rig;
}

/* The canonical skeleton the prior was trained on, as posemodel.json gives it (the CMU subjects' mean): a stand-in's. */
static ai::ModelInfo r300_info() {
  ai::ModelInfo info;
  const std::string json =
      "{\"styles\":[\"pose\"],\"ctx\":1,\"parents\":[-1,0,1,2,3,0,5,6,7,0,9,10,11,12,11,14,15,16,11,18,19,20],"
      "\"offsets\":[[0,0,0],[0.09,-0.06,0],[0,-0.42,0],[0,-0.41,0],[0,-0.05,0.13],[-0.09,-0.06,0],[0,-0.42,0],[0,-0.41,0],[0,-0.05,0.13],"
      "[0,0.11,0],[0,0.12,0],[0,0.12,0],[0,0.1,0],[0,0.09,0],[0.04,0.08,0],[0.15,0,0],[0.28,0,0],[0.25,0,0],[-0.04,0.08,0],[-0.15,0,0],[-0.28,0,0],[-0.25,0,0]]}";
  ai::parse_model_info(json, info);
  return info;
}

/* A stand-in prior that answers the pose the rig had when it was made: a perfect oracle for the conversions. */
struct R300Oracle : ai::PriorModel {
  std::vector<float> pose;
  int calls = 0;
  bool run(const float *, float *out, std::string &) override {
    calls++;
    std::copy(pose.begin(), pose.end(), out);
    return true;
  }
};

static void tests_round300() {
  test("Puppet Posing's pose prior (task 0280): a stand-in prior answering the rig's own pose leaves it where it was (the canonical frame and back are exact); with the prior a dragged hand reaches its goal and the pinned feet stay within a millimetre; without one, AutoPose alone", [] {
    Scene s;
    GameObject *rig = r300_person(s);
    const gait::Rig g = gait::analyse(s, *rig);
    CHECK(g.valid());
    const ai::ModelInfo info = r300_info();
    CHECK(info.valid());
    const ai::PoseMapping m = ai::pose_mapping(g, info);
    /* The rig turned and bent a little: the oracle learns this pose in the canonical frame. */
    rig->set_local_rotation(Quat::euler({0, 35, 0}));
    GameObject *larm = s.find_by_name("mixamorig:LeftArm"), *lleg = s.find_by_name("mixamorig:LeftLeg");
    larm->set_local_rotation(Quat::euler({20, 0, -30}));
    lleg->set_local_rotation(Quat::euler({25, 0, 0}));
    std::vector<float> frame((size_t)ai::kFeatures);
    ai::rig_to_frame(ai::pose_mapping(g, info), info, frame.data());
    float in[ai::kPriorInputs];
    Quat turn;
    Vec3 hips;
    const ai::PoseMapping m2 = ai::pose_mapping(g, info);
    CHECK(puppet::prior_inputs(m2, info, {}, {}, in, turn, hips));
    R300Oracle oracle;
    oracle.info = info;
    oracle.pose.assign(frame.begin() + 3, frame.end());
    {  // (the oracle answers in the canonical frame: the hips' turn without the facing)
      const Quat h = [&] {
        Vec3 a(frame[3], frame[4], frame[5]), b(frame[6], frame[7], frame[8]);
        a = normalize(a), b = normalize(b - a * dot(a, b));
        return quat_from_axes(a, b, cross(a, b));
      }();
      const Quat c = normalize(turn * h);
      const Vec3 a = c.rotate(Vec3(1, 0, 0)), b = c.rotate(Vec3(0, 1, 0));
      oracle.pose[0] = a.x, oracle.pose[1] = a.y, oracle.pose[2] = a.z, oracle.pose[3] = b.x, oracle.pose[4] = b.y, oracle.pose[5] = b.z;
    }
    std::vector<std::pair<GameObject *, Vec3>> before;
    s.for_each([&](GameObject &o) {
      if (o.get<Bone>()) before.push_back({&o, o.world_position()});
    });
    autopose::Settings st;
    st.iterations = 0;  // (the prior's pose alone: no IK after it)
    GameObject *hips0 = s.find_by_name("mixamorig:Hips");  // (the hips where they are: one of the prior's ends, so the prior is asked)
    const puppet::Result r = puppet::pose(*rig, g, &oracle, {{hips0, hips0->world_position(), 1.0f}}, {}, nullptr, st);
    float worst = 0.0f;
    for (const auto &b : before) worst = std::max(worst, length(b.first->world_position() - b.second));
    std::printf("    the oracle's own pose put back: used %d, worst bone moved %.2f mm\n", (int)r.used_prior, worst * 1000.0f);
    CHECK(r.used_prior && oracle.calls == 1 && worst < 1e-3f);
    /* A hand dragged 25 cm down and forward with the feet pinned: reached, the feet held. */
    GameObject *hand = s.find_by_name("mixamorig:LeftHand");
    GameObject *lfoot = s.find_by_name("mixamorig:LeftFoot"), *rfoot = s.find_by_name("mixamorig:RightFoot");
    const Vec3 lf = lfoot->world_position(), rf = rfoot->world_position();
    const Vec3 target = hand->world_position() + Vec3(0, -0.25f, 0.15f);
    const puppet::Result r2 = puppet::pose(*rig, g, &oracle, {{hand, target, 1.0f}}, {lfoot, rfoot}, nullptr);
    const float reach = length(hand->world_position() - target) * 1000.0f;
    const float pins = std::max(length(lfoot->world_position() - lf), length(rfoot->world_position() - rf)) * 1000.0f;
    std::printf("    a hand dragged with the prior: used %d, the hand %.2f mm off its goal, the feet %.2f mm off, %d IK iterations\n", (int)r2.used_prior, reach,
                pins, r2.ik.iterations);
    CHECK(r2.used_prior && reach < 1.0f && pins < 1.0f);
    /* A goal a metre past reach with the prior: the pins stay pins (in place and turn), the hips within their shift. */
    const Quat lq = lfoot->world_rotation();
    const Vec3 lf2 = lfoot->world_position(), rf2 = rfoot->world_position();
    const puppet::Result far = puppet::pose(*rig, g, &oracle, {{hand, hand->world_position() + Vec3(1.2f, 0.0f, 0.0f), 1.0f}}, {lfoot, rfoot}, nullptr);
    const Quat dq = normalize(lfoot->world_rotation() * lq.conjugate());
    const float slid = std::max(length(lfoot->world_position() - lf2), length(rfoot->world_position() - rf2)) * 1000.0f;
    const float tilt = 2.0f * std::acos(std::min(1.0f, std::fabs(dq.w))) * 57.29578f;
    std::printf("    a goal 1.2 m past reach with the prior: the feet %.2f mm and %.2f degrees off\n", slid, tilt);
    CHECK(far.used_prior && slid < 1.0f && tilt < 1.0f);
    const puppet::Result r3 = puppet::pose(*rig, g, nullptr, {{hand, target + Vec3(0, 0.05f, 0), 1.0f}}, {lfoot, rfoot}, nullptr);
    std::printf("    without a prior: '%s', the goal %.2f mm off\n", r3.note.c_str(), length(hand->world_position() - target - Vec3(0, 0.05f, 0)) * 1000.0f);
    CHECK(!r3.used_prior && !r3.note.empty());
    (void)m;
  });
  test("Puppet Posing in the editor (task 0280): a spine with FK controls posed by dragging the head keeps the pose - the controls turned with their bones and keyed, the bones not (a control sets its bone's turn every frame)", [] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new Pose");
    ed.command("fk add Spine Chest");
    ed.step_frame_headless();
    ed.command("autopose on");
    Scene &sc = ed.scene();
    GameObject *head = sc.find_by_name("Head");
    const Vec3 to = head->world_position() + Vec3(0.0f, -0.12f, 0.2f);
    ed.command(strprintf("autopose drag Head %f %f %f", to.x, to.y, to.z));
    const Quat spine_posed = sc.find_by_name("Spine")->world_rotation();
    for (int i = 0; i < 2; i++) ed.step_frame_headless();  // (the FK controls set their bones: the pose must survive it)
    const Quat spine_after = sc.find_by_name("Spine")->world_rotation();
    const float drift = 2.0f * std::acos(std::min(1.0f, std::fabs(spine_posed.x * spine_after.x + spine_posed.y * spine_after.y + spine_posed.z * spine_after.z +
                                                                       spine_posed.w * spine_after.w))) * 57.29578f;
    const float bent = 2.0f * std::acos(std::min(1.0f, std::fabs(spine_after.w))) * 57.29578f;
    AnimationClipPtr clip = ed.anim_clip_for_test();
    GameObject *ctl = sc.find_by_name("SpineFK");
    const bool control_keyed = clip && ctl && clip->find(anim_path(*rig, *ctl), "Rotation", 0) != nullptr;
    const bool bone_keyed = clip && clip->find(anim_path(*rig, *sc.find_by_name("Spine")), "Rotation", 0) != nullptr;
    std::printf("    the head dragged: the spine bent %.1f degrees, %.3f degrees off after the FK solve; SpineFK keyed %d, the Spine bone keyed %d\n", bent, drift,
                (int)control_keyed, (int)bone_keyed);
    CHECK(bent > 1.0f && drift < 0.25f && control_keyed && !bone_keyed);  // (acos in float near 1: one ulp of the dot reads as ~0.04 degrees - Linux showed 0.040)
  });
  /* With the trained prior (BLENDITY_AI_TEST_INSTALL: a folder with posemodel.onnx, posemodel.json and ONNX Runtime). */
  test("Puppet Posing's pose prior (task 0280): the trained network loads, a pose takes milliseconds on the CPU, and a hand dragged toward the knee bends the body - the goal met, the feet held (skipped without an install)", [] {
    const char *real = std::getenv("BLENDITY_AI_TEST_INSTALL");
    if (!real || !*real) return (void)std::printf("    (no BLENDITY_AI_TEST_INSTALL: skipped)\n");
    std::string e;
    std::unique_ptr<ai::PriorModel> prior = ai::load_prior(real, e);
    std::printf("    the prior: %s\n", prior ? "loaded" : e.c_str());
    CHECK(prior != nullptr);
    if (!prior) return;
    Scene s;
    GameObject *rig = r300_person(s);
    const gait::Rig g = gait::analyse(s, *rig);
    GameObject *hand = s.find_by_name("mixamorig:LeftHand");
    GameObject *lfoot = s.find_by_name("mixamorig:LeftFoot"), *rfoot = s.find_by_name("mixamorig:RightFoot");
    GameObject *spine = s.find_by_name("mixamorig:Spine"), *knee = s.find_by_name("mixamorig:LeftLeg");
    const Vec3 lf = lfoot->world_position(), rf = rfoot->world_position();
    const Vec3 target = knee->world_position() + Vec3(-0.05f, 0.0f, 0.15f);
    double best = 1e9;
    puppet::Result r;
    for (int i = 0; i < 5; i++) {  // (the first answer warms the session up)
      r = puppet::pose(*rig, g, prior.get(), {{hand, target, 1.0f}}, {lfoot, rfoot}, nullptr);
      best = std::min(best, r.prior_ms);
    }
    const float reach = length(hand->world_position() - target) * 1000.0f;
    const float pins = std::max(length(lfoot->world_position() - lf), length(rfoot->world_position() - rf)) * 1000.0f;
    const Vec3 up = spine->world_rotation().rotate(Vec3(0, 1, 0));
    const float bend = std::acos(std::max(-1.0f, std::min(1.0f, up.y))) * 57.29578f;
    std::printf("    a hand to the knee: the prior %.2f ms a pose (the fastest of five), the hand %.2f mm off, the feet %.2f mm off, the spine bent %.1f degrees, %d IK iterations\n",
                best, reach, pins, bend, r.ik.iterations);
    CHECK(r.used_prior && reach < 1.0f && pins < 1.0f && bend > 5.0f);
  });
}

static void tests_round301() {
  test("Reach (task 0281): a pose edit at frame 10 with Reach 6 also changes the keys at 5 and 15 a little, those at 0 and 20 not at all, and makes no key between; Reach 0 changes frame 10's key only", [] {
    Editor ed;
    ed.init_headless(900, 700);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new Bow");
    for (int f : {0, 5, 10, 15, 20}) ed.command("anim key Spine Rotation 0 " + std::to_string(f) + " 0");
    ed.step_frame_headless();
    ed.command("anim frame 10");
    ed.command("autopose on");
    ed.command("autopose reach 6");
    GameObject *head = ed.scene().find_by_name("Head");
    const Vec3 to = head->world_position() + Vec3(0.0f, -0.1f, 0.2f);
    ed.command(strprintf("autopose drag Head %f %f %f", to.x, to.y, to.z));
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const std::string spine = anim_path(*rig, *ed.scene().find_by_name("Spine"));
    auto turn_at = [&](float f) {
      Vec3 e;
      for (int a = 0; a < 3; a++) e[a] = clip->find(spine, "Rotation", a) ? clip->find(spine, "Rotation", a)->sample(f) : 0.0f;
      const Quat q = Quat::euler(e);
      return 2.0f * std::acos(std::min(1.0f, std::fabs(q.w))) * 57.29578f;
    };
    const AnimTrack *tx = clip ? clip->find(spine, "Rotation", 0) : nullptr;
    const size_t keys = tx ? tx->keys.size() : 0;
    std::printf("    the spine's turn: frame 0 %.3f, 5 %.3f, 10 %.3f, 15 %.3f, 20 %.3f degrees; %zu keys on its X\n", turn_at(0), turn_at(5), turn_at(10), turn_at(15),
                turn_at(20), keys);
    CHECK(clip && turn_at(10) > 2.0f && turn_at(5) > 0.01f && turn_at(5) < turn_at(10) * 0.2f && turn_at(15) > 0.01f && turn_at(0) < 1e-4f && turn_at(20) < 1e-4f && keys == 5);
    /* Reach 0: only the playhead's key. */
    ed.command("undo");
    ed.step_frame_headless();
    ed.command("autopose reach 0");
    ed.command(strprintf("autopose drag Head %f %f %f", to.x, to.y, to.z));
    clip = ed.anim_clip_for_test();
    std::printf("    Reach 0: frame 5 %.4f, 10 %.3f degrees\n", turn_at(5), turn_at(10));
    CHECK(turn_at(10) > 2.0f && turn_at(5) < 1e-4f);
  });
  test("Puppet Posing's handles (task 0281; round 346: controls): with AutoPosing on the selected rig's hands, feet, head and hips are controls; a drag on the left hand's moves it and keys the pose; a click on the right hand's selects it, a double-click pins it, another frees it - all by real mouse events", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.record_buttons_for_test(true);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new Reach");
    ed.command("autopose on");
    ed.command("focus");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    using ET = platform::EventType;
    auto ev = [](ET t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    Recti lh, rh, hips;
    const bool drawn = ed.button_rect_for_test("puppet:LeftHand", lh) && ed.button_rect_for_test("puppet:RightHand", rh) &&
                       ed.button_rect_for_test("puppet:Hips", hips) && ed.button_rect_for_test("puppet:Head", hips);
    std::printf("    handles drawn %d\n", (int)drawn);
    CHECK(drawn);
    if (!drawn) return;
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    const Vec3 h0 = hand->world_position();
    const int x0 = lh.x + lh.w / 2, y0 = lh.y + lh.h / 2;
    ed.step_frame_headless({ev(ET::MouseMove, x0, y0)});
    ed.step_frame_headless({ev(ET::MouseDown, x0, y0)});
    for (int i = 1; i <= 6; i++) ed.step_frame_headless({ev(ET::MouseMove, x0 + i * 4, y0 + i * 6)});
    ed.step_frame_headless({ev(ET::MouseUp, x0 + 24, y0 + 36)});
    ed.step_frame_headless();
    const float moved = length(hand->world_position() - h0);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    std::printf("    the left hand's handle dragged 24 x 36 px: the hand moved %.1f cm; the clip has %zu tracks\n", moved * 100.0f, clip ? clip->tracks.size() : (size_t)0);
    CHECK(moved > 0.02f && clip && !clip->tracks.empty());
    auto click = [&](const Recti &r) {
      const int x = r.x + r.w / 2, y = r.y + r.h / 2;
      for (ET t : {ET::MouseMove, ET::MouseDown, ET::MouseUp}) ed.step_frame_headless({ev(t, x, y)});
      ed.step_frame_headless();
    };
    ed.set_clock_for_test(1000.0);  // (the editor's clock still: a second click at once is a double-click, whatever the build's speed)
    ed.button_rect_for_test("puppet:RightHand", rh);
    click(rh);  // (one click: selected, not pinned)
    GameObject *rhand = ed.scene().find_by_name("RightHand");
    const bool selected = rhand && ed.puppet_selected_for_test() == rhand->id && ed.autopose_locks_for_test().empty() &&
                          ed.active_object_for_test() == rhand && ed.puppet_control_selected_for_test();  // (its bone selected, no gizmo)
    const Vec3 pivot0 = ed.scene_camera_for_test().pivot;
    const float dist0 = ed.scene_camera_for_test().distance;
    ed.button_rect_for_test("puppet:RightHand", rh);
    click(rh);  // (a second at once: a double-click - pinned)
    const bool pinned = ed.autopose_locks_for_test().size() == 1;
    const bool still = length(ed.scene_camera_for_test().pivot - pivot0) < 1e-6f && ed.scene_camera_for_test().distance == dist0 && !ed.scene_camera_for_test().animating;  // (a framing would start a camera move)
    std::printf("    the double-click left the view where it was: %d\n", (int)still);
    CHECK(still);  // (review 346: the pin's double-click isn't Frame Selected too)
    for (int i = 0; i < 2; i++) {  // (a double-click again: freed)
      ed.button_rect_for_test("puppet:RightHand", rh);
      click(rh);
    }
    std::printf("    a click on the right hand's control: selected %d; a double-click: pinned %d; another: %zu pins\n", (int)selected, (int)pinned,
                ed.autopose_locks_for_test().size());
    CHECK(selected && pinned && ed.autopose_locks_for_test().empty());
  });
}

/* ---------------------------------------------------------------- round 346: Puppet Posing's controls, clickable */
static void tests_round346() {
  using ET = platform::EventType;
  auto ev = [](ET t, int x, int y) {
    platform::Event e;
    e.type = t, e.x = x, e.y = y;
    return e;
  };
  test("Puppet Posing's controls (round 346): with only the character's mesh selected (its Skin names the rig) the controls show; feet are boxes under the soles, the head's ring above it, each control apart from its joint; while AutoPosing a click on a bone keeps the mesh selected (no gizmo on the bone), Ctrl+click picks it; Control Size scales them", [&] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.record_buttons_for_test(true);
    ed.set_clock_for_test(1000.0);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    GameObject *body = ed.scene().create("R346Body");
    body->add<MeshFilter>()->mesh = primitives::cube(0.3f);
    body->add<MeshRenderer>();
    body->add<SkinModifier>()->object = rig->name;
    ed.mark_changed_for_test("R346");
    ed.command("select R346Body");
    ed.command("anim new R346");
    ed.command("autopose on");
    ed.command("select " + rig->name);
    ed.frame_selected_for_test();
    ed.command("select R346Body");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    Recti lf, head;
    const bool shown = ed.button_rect_for_test("puppet:LeftFoot", lf) && ed.button_rect_for_test("puppet:Head", head);
    std::printf("    the controls with the mesh selected: %s\n", shown ? "shown" : "NOT shown");
    CHECK(shown);
    if (!shown) return;
    /* The foot's box is below its joint on screen, the head's ring above (Control Size 3: a few pixels each at this zoom otherwise). */
    rig->get<Armature>()->control_size = 3.0f;
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.button_rect_for_test("puppet:LeftFoot", lf), ed.button_rect_for_test("puppet:Head", head);
    GameObject *foot = ed.scene().find_by_name("LeftFoot"), *hd = ed.scene().find_by_name("Head");
    int fx = 0, fy = 0, hx = 0, hy = 0;
    CHECK(foot && hd && ed.project_to_window(foot->world_position(), fx, fy) && ed.project_to_window(hd->world_position(), hx, hy));
    std::printf("    the foot's control %d px below its joint, the head's %d px above\n", lf.y + lf.h / 2 - fy, hy - (head.y + head.h / 2));
    CHECK(lf.y + lf.h / 2 > fy + 2 && head.y + head.h / 2 < hy - 2);
    /* A click on a bone that isn't a control (the left upper arm's middle, away from every control; Control Size back to
     * 1): the mesh stays selected. */
    rig->get<Armature>()->control_size = 1.0f;
    ed.command("select LeftUpperArm");  // (framed close: at the whole rig's framing the arm is a few pixels from the hand)
    ed.frame_selected_for_test();
    ed.command("select R346Body");
    for (int i = 0; i < 8; i++) ed.step_frame_headless();
    GameObject *upper = ed.scene().find_by_name("LeftUpperArm"), *fore = ed.scene().find_by_name("LeftLowerArm");
    int ax = 0, ay = 0, bx = 0, by = 0;
    CHECK(upper && fore && ed.project_to_window(upper->world_position(), ax, ay) && ed.project_to_window(fore->world_position(), bx, by));
    const int mx = (ax + bx) / 2, my = (ay + by) / 2;
    for (ET t : {ET::MouseMove, ET::MouseDown, ET::MouseUp}) ed.step_frame_headless({ev(t, mx, my)});
    ed.step_frame_headless();
    GameObject *after = ed.active_object_for_test();
    std::printf("    a click on the upper arm while AutoPosing: %s selected (a control: %s)\n", after ? after->name.c_str() : "nothing",
                ed.puppet_selected_for_test() ? "selected" : "none");
    CHECK(after && after->name == "R346Body" && ed.puppet_selected_for_test() == 0);
    /* Ctrl+click: the bone (apart in time from the last click, or the two are a double-click). */
    ed.set_clock_for_test(ed.clock_for_test() + 1.0);
    platform::Event down = ev(ET::MouseDown, mx, my), up = ev(ET::MouseUp, mx, my);
    down.mods = up.mods = platform::MOD_CTRL;
    ed.step_frame_headless({ev(ET::MouseMove, mx, my)});
    ed.step_frame_headless({down});
    ed.step_frame_headless({up});
    ed.step_frame_headless();
    GameObject *picked = ed.active_object_for_test();
    std::printf("    Ctrl+click there: %s selected\n", picked ? picked->name.c_str() : "nothing");
    CHECK(picked && picked->get<Bone>() && ed.selection_size_for_test() == 1);  // (it alone: a toggle had added it to the mesh)
    /* Control Size 6: the head's ring twice as far above as at 3 (the whole rig framed again, as it was measured). */
    ed.command("select " + rig->name);
    ed.frame_selected_for_test();
    ed.command("select R346Body");
    for (int i = 0; i < 8; i++) ed.step_frame_headless();
    CHECK(ed.project_to_window(hd->world_position(), hx, hy));
    rig->get<Armature>()->control_size = 3.0f;
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.button_rect_for_test("puppet:Head", head);
    rig->get<Armature>()->control_size = 6.0f;
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    Recti head2;
    CHECK(ed.button_rect_for_test("puppet:Head", head2));
    std::printf("    Control Size 6: the head's control %d px above (at 3: %d)\n", hy - (head2.y + head2.h / 2), hy - (head.y + head.h / 2));
    CHECK(hy - (head2.y + head2.h / 2) > (hy - (head.y + head.h / 2)) * 3 / 2);
  });
}

/* ---------------------------------------------------------------- round 347: control points you choose */
static bool scene_parent_is(const GameObject *child, const GameObject *parent) { return child && child->parent == parent; }

static void tests_round348() {
  /* A humanoid preset's left arm bent by its handle (the IK solved), the root selected. */
  struct BentArm {
    Editor ed;
    GameObject *ua = nullptr, *la = nullptr, *hand = nullptr, *target = nullptr, *pole = nullptr;
    IKConstraint *ik = nullptr;
    BentArm() {
      ed.init_headless(1200, 900);
      ed.command("rig humanoid");
      Scene &s = ed.scene();
      ua = s.find_by_name("LeftUpperArm"), la = s.find_by_name("LeftLowerArm"), hand = s.find_by_name("LeftHand");
      target = s.find_by_name("LeftHandIK"), pole = s.find_by_name("LeftElbowPole");
      ik = la ? la->get<IKConstraint>() : nullptr;
      if (!target) return;
      target->set_world_position(target->world_position() + Vec3(0.1f, -0.2f, 0.15f));  // (a bent arm)
      target->set_world_rotation(normalize(Quat::axis_angle(Vec3(0, 0, 1), 0.4f) * target->world_rotation()));
      ed.mark_changed_for_test("bend the arm");
      ed.step_frame_headless();
    }
    bool ok() const { return ua && la && hand && target && pole && ik; }
  };
  auto qdot = [](Quat a, Quat b) { return std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w); };
  test("FK / IK per limb (round 348): to FK the arm keeps its pose and its bones turn by hand; to IK the handles meet the FK pose", [&] {
    BentArm b;
    CHECK(b.ok());
    if (!b.ok()) return;
    Editor &ed = b.ed;
    const Vec3 h0 = b.hand->world_position(), e0 = b.la->world_position();
    const Quat r0 = b.hand->world_rotation();
    ed.command("autopose fk larm");
    ed.step_frame_headless();
    std::printf("    to FK: the hand moved %.6f, the elbow %.6f (Weight %g)\n", length(b.hand->world_position() - h0), length(b.la->world_position() - e0), b.ik->weight);
    CHECK(b.ik->weight == 0.0f && ik_off(*b.ik));
    CHECK(length(b.hand->world_position() - h0) < 1e-4f && length(b.la->world_position() - e0) < 1e-4f && qdot(b.hand->world_rotation(), r0) > 0.9999f);
    /* FK: the bones are the user's - the gizmo may turn them, a turn holds, the handle moves nothing. */
    CHECK(!ik_drives(ed.scene(), *b.ua) && !ik_drives(ed.scene(), *b.la) && !ik_end_driven(ed.scene(), *b.hand));
    b.ua->set_local_rotation(normalize(Quat::axis_angle(Vec3(0, 0, 1), 0.5f) * b.ua->local().rotation));
    b.target->set_world_position(b.target->world_position() + Vec3(0, 0.3f, 0));
    ed.mark_changed_for_test("turn the upper arm");
    ed.step_frame_headless();
    const Vec3 h1 = b.hand->world_position(), e1 = b.la->world_position();
    const Quat r1 = b.hand->world_rotation();
    const Quat ua1 = b.ua->local().rotation, la1 = b.la->local().rotation;
    std::printf("    FK: the upper arm's turn moved the hand %.3f\n", length(h1 - h0));
    CHECK(length(h1 - h0) > 0.05f);
    /* To IK: the handle and the pole go to the FK pose - nothing jumps. */
    ed.command("autopose ik larm");
    ed.step_frame_headless();
    std::printf("    to IK: the hand moved %.6f, the elbow %.6f, the handle is %.6f from the hand\n", length(b.hand->world_position() - h1), length(b.la->world_position() - e1),
                length(b.target->world_position() - h1));
    CHECK(b.ik->weight == 1.0f && !ik_off(*b.ik));
    CHECK(length(b.hand->world_position() - h1) < 1e-3f && length(b.la->world_position() - e1) < 1e-3f && qdot(b.hand->world_rotation(), r1) > 0.9999f);
    CHECK(length(b.target->world_position() - h1) < 1e-4f && ik_drives(ed.scene(), *b.ua));
    CHECK(qdot(b.ua->local().rotation, ua1) > 0.9999f && qdot(b.la->local().rotation, la1) > 0.9999f);  // (the bones' own turns kept, not only the joints)
    /* Undo goes back to FK. */
    ed.command("undo");
    ed.step_frame_headless();
    const GameObject *la2 = ed.scene().find_by_name("LeftLowerArm");  // (undo rebuilt the objects)
    CHECK(la2 && la2->get<IKConstraint>() && la2->get<IKConstraint>()->weight == 0.0f);
  });
  test("FK / IK (round 348): Match moves only the handles; the Inspector's FK / IK / Match buttons; a limb with no IK is said; the legs", [&] {
    BentArm b;
    CHECK(b.ok());
    if (!b.ok()) return;
    Editor &ed = b.ed;
    ed.command("autopose fk larm");
    b.ua->set_local_rotation(normalize(Quat::axis_angle(Vec3(1, 0, 0), 0.4f) * b.ua->local().rotation));
    ed.mark_changed_for_test("turn");
    ed.step_frame_headless();
    const Vec3 h = b.hand->world_position();
    ed.command("autopose match larm");
    ed.step_frame_headless();
    CHECK(b.ik->weight == 0.0f && length(b.target->world_position() - h) < 1e-4f && length(b.hand->world_position() - h) < 1e-4f);
    /* The Inspector on the forearm: Switch to IK, Switch to FK (clicked). */
    ed.record_buttons_for_test(true);
    ed.command("select LeftLowerArm");
    r34_steps(ed, 3);
    auto press = [&](const std::string &label) {
      Recti at{0, 0, 0, 0};
      for (int tries = 0; tries < 60; tries++) {  // (scrolled into the Inspector's view)
        const Recti w = ed.window_rect_for_test(WindowKind::Inspector);
        if (ed.button_rect_for_test(label, at) && at.y >= w.y + ed.ui_for_test().row_h() * 2 && at.bottom() <= w.bottom()) break;
        platform::Event wheel;
        wheel.type = platform::EventType::Wheel;
        wheel.x = w.x + w.w / 2, wheel.y = w.y + w.h / 2, wheel.wheel_y = at.w > 0 && at.y < w.y + ed.ui_for_test().row_h() * 2 ? 3.0f : -3.0f;
        ed.step_frame_headless({r34_mouse(R34ET::MouseMove, wheel.x, wheel.y)});
        ed.step_frame_headless({wheel});
      }
      if (at.w <= 0) return false;
      r34_click(ed, at.x + at.w / 2, at.y + at.h / 2);
      r34_steps(ed, 1);
      return true;
    };
    CHECK(press("Switch to IK"));
    std::printf("    Switch to IK clicked: Weight %g, the hand moved %.6f\n", b.ik->weight, length(b.hand->world_position() - h));
    CHECK(b.ik->weight == 1.0f && length(b.hand->world_position() - h) < 1e-3f);
    CHECK(press("Switch to FK"));
    CHECK(b.ik->weight == 0.0f);
    /* The legs by name; a word that isn't a limb, or a rig not selected, changes nothing. */
    ed.command("select LeftUpperArm");
    ed.command("autopose fk rleg");
    const IKConstraint *leg = ed.scene().find_by_name("RightLowerLeg") ? ed.scene().find_by_name("RightLowerLeg")->get<IKConstraint>() : nullptr;
    CHECK(leg && leg->weight == 0.0f);
    ed.command("autopose ik tail");
    CHECK(leg && leg->weight == 0.0f);  // (not a limb: nothing changed)
    ed.command("autopose ik lleg");
    const IKConstraint *lleg = ed.scene().find_by_name("LeftLowerLeg") ? ed.scene().find_by_name("LeftLowerLeg")->get<IKConstraint>() : nullptr;
    CHECK(lleg && lleg->weight == 1.0f);
    ed.command("create cube");  // (selected: no rig)
    ed.command("autopose fk lleg");
    CHECK(lleg && lleg->weight == 1.0f);
  });
  test("FK / IK (round 348): with Record on the switch is keyed - FK keys the Weight and the bones, IK the Weight and the handles", [&] {
    BentArm b;
    CHECK(b.ok());
    if (!b.ok()) return;
    Editor &ed = b.ed;
    ed.command("anim new");
    ed.command("anim frame 12");
    ed.command("anim record on");
    ed.step_frame_headless();
    ed.command("autopose fk larm");
    AnimationClipPtr c = ed.anim_clip_for_test();
    auto keyed = [&](const std::string &property, const std::string &name) {
      if (!c) return false;
      for (const AnimTrack &t : c->tracks)
        if (t.property == property && t.path.size() >= name.size() && t.path.compare(t.path.size() - name.size(), name.size(), name) == 0 && t.key_at(12.0f) >= 0) return true;
      return false;
    };
    std::printf("    FK keyed: the Weight %d, the upper arm %d, the hand %d\n", (int)keyed("IKConstraint.Weight", "LeftLowerArm"), (int)keyed("Rotation", "LeftUpperArm"), (int)keyed("Rotation", "LeftHand"));
    CHECK(keyed("IKConstraint.Weight", "LeftLowerArm") && keyed("Rotation", "LeftUpperArm") && keyed("Rotation", "LeftLowerArm") && keyed("Rotation", "LeftHand"));
    ed.command("anim frame 20");
    ed.step_frame_headless();
    ed.command("autopose ik larm");
    c = ed.anim_clip_for_test();
    auto keyed20 = [&](const std::string &property, const std::string &name) {
      if (!c) return false;
      for (const AnimTrack &t : c->tracks)
        if (t.property == property && t.path.size() >= name.size() && t.path.compare(t.path.size() - name.size(), name.size(), name) == 0 && t.key_at(20.0f) >= 0) return true;
      return false;
    };
    CHECK(keyed20("IKConstraint.Weight", "LeftLowerArm") && keyed20("Position", "LeftHandIK") && keyed20("Position", "LeftElbowPole") && keyed20("Rotation", "LeftHandIK"));
    ed.command("anim record off");
  });
  test("FK / IK (review 348): FK, IK, FK again on one clip doesn't jump; the Weight held between switches; the frames before the first switch kept", [&] {
    BentArm b;
    CHECK(b.ok());
    if (!b.ok()) return;
    Editor &ed = b.ed;
    ed.command("anim new");
    ed.command("anim record on");
    ed.command("anim frame 12");
    ed.step_frame_headless();
    ed.command("autopose fk larm");
    b.ua->set_local_rotation(normalize(Quat::axis_angle(Vec3(0, 0, 1), 0.4f) * b.ua->local().rotation));
    ed.mark_changed_for_test("an FK turn at 12");
    ed.step_frame_headless();
    const Vec3 fk12 = b.hand->world_position();
    ed.command("anim frame 20");
    ed.step_frame_headless();
    ed.command("autopose ik larm");
    ed.step_frame_headless();
    b.target->set_world_position(b.target->world_position() + Vec3(0, 0.2f, 0));
    ed.mark_changed_for_test("the handle up at 20");
    ed.step_frame_headless();
    ed.command("anim frame 30");
    ed.step_frame_headless();
    const Vec3 ik30 = b.hand->world_position();
    ed.command("autopose fk larm");
    ed.step_frame_headless();
    std::printf("    FK again at 30 on a clip that keys the arm at 12: the hand moved %.6f (frame 12's pose is %.3f away)\n", length(b.hand->world_position() - ik30),
                length(fk12 - ik30));
    CHECK(length(b.hand->world_position() - ik30) < 1e-3f);
    /* Between the switches the Weight is held (no blend through the rest pose): frame 16 is frame 12's FK pose. */
    ed.command("anim frame 16");
    ed.step_frame_headless();
    std::printf("    frame 16: Weight %g, the hand %.6f from frame 12's\n", b.ik->weight, length(b.hand->world_position() - fk12));
    CHECK(b.ik->weight == 0.0f && length(b.hand->world_position() - fk12) < 1e-2f);  // (the bones' curve eases between its keys at 12, 20 and 30: millimetres, not the rest pose's 20 cm)
    /* Before the first switch, IK as it was. */
    ed.command("anim frame 5");
    ed.step_frame_headless();
    CHECK(b.ik->weight == 1.0f);
    ed.command("anim record off");
  });
  test("FK / IK (review 348): a clip turning an IK off shows its unkeyed bones at rest whichever frame was shown before; the walk poses an FK leg's bones", [&] {
    BentArm b;
    CHECK(b.ok());
    if (!b.ok()) return;
    Editor &ed = b.ed;
    ed.command("anim new");
    ed.command("anim preview on");
    AnimationClipPtr c = ed.anim_clip_for_test();
    GameObject *root = ed.active_object_for_test();
    CHECK(c && root);
    if (!c || !root) return;
    AnimTrack &w = c->track(anim_path(*root, *b.la), "IKConstraint.Weight", 0);
    w.set_key(0.0f, 1.0f, AnimConstant);
    w.set_key(30.0f, 0.0f, AnimConstant);
    c->touch();
    auto at_rest = [&] { return qdot(b.ua->local().rotation, b.ua->get<Bone>()->rest_rotation) > 0.9999f && qdot(b.la->local().rotation, b.la->get<Bone>()->rest_rotation) > 0.9999f; };
    ed.command("anim frame 0");
    ed.step_frame_headless();
    CHECK(!at_rest());  // (frame 0: IK, the arm bent)
    ed.command("anim frame 30");
    ed.step_frame_headless();
    std::printf("    frame 30 straight after frame 0: Weight %g, the arm at rest %d\n", b.ik->weight, (int)at_rest());
    CHECK(b.ik->weight == 0.0f && at_rest());
    /* The walk's analysis: an FK leg has no handle (its bones are posed and keyed). */
    ed.command("autopose fk lleg");
    GameObject *rig = root;  // (the rig humanoid root, selected)
    const gait::Rig r = rig ? gait::analyse(ed.scene(), *rig) : gait::Rig();
    bool fk_leg_handle = false, ik_leg_handle = false;
    for (const gait::Leg &l : r.legs) (l.side == 0 ? fk_leg_handle : ik_leg_handle) = l.ik_target != nullptr;
    CHECK(rig && !fk_leg_handle && ik_leg_handle);
  });
  test("FK / IK (review 348): to IK with a forearm twisted in FK says the twist changed; a four-legged rig's limbs are said, not switched", [&] {
    BentArm b;
    CHECK(b.ok());
    if (!b.ok()) return;
    Editor &ed = b.ed;
    ed.command("autopose fk larm");
    const Vec3 axis = normalize(b.hand->world_position() - b.la->world_position());
    b.la->set_world_rotation(normalize(Quat::axis_angle(axis, 1.0f) * b.la->world_rotation()));
    ed.mark_changed_for_test("twist the forearm");
    ed.step_frame_headless();
    std::vector<LogEntry> log;
    const size_t since = Log::fetch(0, log);
    ed.command("autopose ik larm");
    log.clear();
    Log::fetch(since, log);
    bool said = false;
    for (const LogEntry &e : log) said = said || (e.level == LogLevel::Warning && e.text.find("twist") != std::string::npos);
    CHECK(said);
    Editor q;
    q.init_headless(1200, 900);
    q.command("rig quadruped");
    q.command("autopose fk lleg");
    bool any_off = false;
    q.scene().for_each([&](GameObject &g) { any_off = any_off || (g.get<IKConstraint>() && ik_off(*g.get<IKConstraint>())); });
    CHECK(!any_off);
  });
  test("the lesson's Try-it (round 348): rig humanoid, then autopose fk larm turns the left arm's IK off", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    for (const char *c : {"rig humanoid", "autopose fk larm"}) ed.command(c);
    const GameObject *la = ed.scene().find_by_name("LeftLowerArm");
    const IKConstraint *ik = la ? la->get<IKConstraint>() : nullptr;
    CHECK(ik && ik->weight == 0.0f);
  });
}

static void tests_round349() {
  test("Puppet Controls (round 349, found making the HCI productions): a left hand posed across the body isn't said to be on the right; a rig built mirrored still is", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.record_buttons_for_test(true);
    ed.command("rig humanoid");
    ed.command("autopose on");
    ed.command("autopose drag LeftHand 0.3 1.6 0.3");  // (across the chest, past the middle)
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    auto swapped = [&] {
      bool said = false;
      for (const std::string &l : ed.button_labels_for_test()) said = said || l.find("is on the right") != std::string::npos;
      return said;
    };
    const GameObject *lh = ed.scene().find_by_name("LeftHand");
    std::printf("    the left hand posed at x %.2f: said swapped %d\n", lh ? lh->world_position().x : 0.0f, (int)swapped());
    CHECK(lh && lh->world_position().x > 0.0f && !swapped());
    /* A rig whose "Left" bones really stand on its right: the shoulders swapped, said. */
    GameObject *l = ed.scene().find_by_name("LeftUpperArm"), *r = ed.scene().find_by_name("RightUpperArm");
    CHECK(l && r);
    if (!l || !r) return;
    l->name = "Tmp", r->name = "LeftUpperArm", l->name = "RightUpperArm";
    for (const char *side : {"LowerArm", "Hand"}) {
      GameObject *a = ed.scene().find_by_name(std::string("Left") + side), *b = ed.scene().find_by_name(std::string("Right") + side);
      if (a && b) a->name = "Tmp", b->name = std::string("Left") + side, a->name = std::string("Right") + side;
    }
    ed.mark_changed_for_test("mirror the arms' names");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    CHECK(swapped());
  });
}

static void tests_round347() {
  test("Puppet Controls (review 347): an imported rig named Bone.001... - no limbs found by name or shape - is read from the parts set by hand: both feet and both hands give two legs and two arms", [] {
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    CHECK(rig != nullptr);
    if (!rig) return;
    /* Every bone renamed Bone.NNN: the legs are still found by their shape, the arms (found by name only) not at all. */
    std::map<std::string, std::string> renamed;
    int n = 0;
    std::function<void(GameObject &)> walk = [&](GameObject &g) {
      if (g.get<Bone>()) renamed[g.name] = strprintf("Bone.%03d", n++), g.name = renamed[g.name];
      for (GameObject *c : g.children) walk(*c);
    };
    walk(*rig);
    const gait::Rig before = gait::analyse(s, *rig);
    Armature *a = rig->get<Armature>();
    for (const char *side : {"Left", "Right"}) {
      a->set_puppet_bone(std::string(side) + " Foot", renamed[std::string(side) + "Foot"]);
      a->set_puppet_bone(std::string(side) + " Hand", renamed[std::string(side) + "Hand"]);
    }
    const gait::Rig after = gait::analyse(s, *rig);
    std::printf("    named Bone.NNN: %zu legs, %zu arms (%s); with the feet and hands set: %zu legs, %zu arms (%s)\n", before.legs.size(), before.arms.size(),
                before.valid() ? "valid" : before.problem.c_str(), after.legs.size(), after.arms.size(), after.valid() ? "valid" : after.problem.c_str());
    CHECK(after.valid() && after.legs.size() == 2 && after.arms.size() == 2);
  });
  test("Puppet Controls (round 347): a part set on the Armature takes the analysis' place - the left hand on another bone, the left thigh on another - for every tool that reads the rig; set from the console's field names; other entries kept; round 324's text loads", [] {
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    Armature *a = rig ? rig->get<Armature>() : nullptr;
    CHECK(a != nullptr);
    if (!a) return;
    a->puppet_bones = "Head=Neck";  // (round 324's text)
    a->set_puppet_bone("Left Hand", "LeftLowerArm");
    a->set_puppet_bone("Left Thigh", "Hips");
    CHECK(a->puppet_bone("Head") == "Neck" && a->puppet_bone("Left Hand") == "LeftLowerArm" && a->puppet_bone("Left Thigh") == "Hips");
    a->set_puppet_bone("Left Thigh", "");
    CHECK(a->puppet_bone("Left Thigh").empty() && a->puppet_bone("Head") == "Neck");
    a->set_puppet_bone("Left Thigh", "LeftLowerLeg");  // (the shin as the thigh: not a chain - refused, said)
    a->set_puppet_bone("Right Foot", "LeftFoot");       // (the left foot on the right leg: not a chain either)
    const gait::Rig r = gait::analyse(s, *rig);
    const gait::Arm *left_arm = nullptr;
    const gait::Leg *left_leg = nullptr, *right_leg = nullptr;
    for (const gait::Arm &arm : r.arms) left_arm = arm.side == 0 ? &arm : left_arm;
    for (const gait::Leg &leg : r.legs) (leg.side == 0 ? left_leg : right_leg) = &leg;
    std::printf("    the analysis: the left hand %s (its forearm %s, upper arm %s), the left thigh %s, the right foot %s, the head %s; %zu problems\n",
                left_arm && left_arm->hand ? left_arm->hand->name.c_str() : "-", left_arm && left_arm->lower ? left_arm->lower->name.c_str() : "-",
                left_arm && left_arm->upper ? left_arm->upper->name.c_str() : "-", left_leg && left_leg->upper ? left_leg->upper->name.c_str() : "-",
                right_leg && right_leg->foot ? right_leg->foot->name.c_str() : "-", r.head ? r.head->name.c_str() : "-", r.part_problems.size());
    for (const std::string &p : r.part_problems) std::printf("      %s\n", p.c_str());
    /* A hand set pulls its chain: the forearm is the hand's parent, the upper arm its parent. */
    CHECK(left_arm && left_arm->hand && left_arm->hand->name == "LeftLowerArm" && left_arm->lower && left_arm->lower->name == "LeftUpperArm" &&
          left_arm->upper && scene_parent_is(left_arm->lower, left_arm->upper));
    CHECK(left_leg && left_leg->upper && left_leg->upper->name == "LeftUpperLeg");  // (the analysis' kept)
    CHECK(right_leg && right_leg->foot && right_leg->foot->name == "RightFoot");    // (likewise)
    CHECK(r.part_problems.size() == 2);
    CHECK(r.head && r.head->name == "Neck");
    /* Found Automatically is the analysis' own, whatever is set. */
    const humanoid::Map own = humanoid::map(s, *rig, false);
    CHECK(own.part[humanoid::LHand] && own.part[humanoid::LHand]->name == "LeftHand");
    /* A name with the list's own separators is cleaned. */
    a->set_puppet_bone("Extra Controls", "Chest;Tail=");
    CHECK(a->puppet_bone("Extra Controls") == "Chest,Tail" && a->puppet_bone("Head") == "Neck");
    /* The console's `set` reaches each part's field (the Inspector's Puppet Controls). */
    Editor ed;
    ed.init_headless(1200, 900);
    GameObject *rig2 = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("R347");
    ed.command("select " + rig2->name);
    ed.command("set Armature.RightFoot RightLowerLeg");
    CHECK(rig2->get<Armature>()->puppet_bone("Right Foot") == "RightLowerLeg");
    /* Saved and loaded: the one text. */
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, err));
    GameObject *rb = back.find_by_name(rig2->name);
    CHECK(rb && rb->get<Armature>() && rb->get<Armature>()->puppet_bone("Right Foot") == "RightLowerLeg");
  });
  test("Puppet Controls (round 347): Extra Controls give a tail or a sword a ring of its own (dragged, the bones above bend); the Inspector says when a part set by hand was refused (the right hand set as the left)", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.record_buttons_for_test(true);
    ed.set_clock_for_test(1000.0);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("R347b");
    ed.command("select " + rig->name);
    ed.command("anim new R347");
    ed.command("autopose on");
    ed.frame_selected_for_test();
    rig->get<Armature>()->set_puppet_bone("Extra Controls", "Chest, NoSuchBone");
    ed.mark_changed_for_test("R347 extra");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    Recti chest;
    const bool ring = ed.button_rect_for_test("puppet:Chest", chest);
    std::printf("    the Extra Control on the Chest: %s\n", ring ? "drawn" : "NOT drawn");
    CHECK(ring);
    /* Dragged: the chest moves (AutoPose bends the spine). */
    GameObject *c = ed.scene().find_by_name("Chest");
    const Vec3 c0 = c ? c->world_position() : Vec3(0.0f);
    using ET = platform::EventType;
    auto ev = [](ET t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    const int x0 = chest.x + chest.w / 2, y0 = chest.y + chest.h / 2;
    ed.step_frame_headless({ev(ET::MouseMove, x0, y0)});
    ed.step_frame_headless({ev(ET::MouseDown, x0, y0)});
    for (int i = 1; i <= 6; i++) ed.step_frame_headless({ev(ET::MouseMove, x0 + i * 6, y0)});
    ed.step_frame_headless({ev(ET::MouseUp, x0 + 36, y0)});
    ed.step_frame_headless();
    std::printf("    the chest dragged 36 px: it moved %.1f cm\n", c ? length(c->world_position() - c0) * 100.0f : -1.0f);
    CHECK(c && length(c->world_position() - c0) > 0.01f);
    /* The hands set the wrong way round: the Inspector says so. */
    ed.command("autopose off");
    Armature *a = rig->get<Armature>();
    a->set_puppet_bone("Left Hand", "RightHand"), a->set_puppet_bone("Right Hand", "LeftHand");
    ed.mark_changed_for_test("R347 swapped");
    ed.command("select " + rig->name);
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    bool warned = false;
    for (const std::string &l : ed.button_labels_for_test()) warned = warned || l.rfind("shown:? Left arm: ", 0) == 0 && l.find("another limb") != std::string::npos;  // (the right hand set as the left: refused, and said)
    std::printf("    the refused part said in the Inspector: %d\n", (int)warned);
    CHECK(warned);
  });
  test("the lesson's Try-it (round 347): rig humanoid, then set Armature.ExtraControls Chest gives the Chest a control", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    for (const char *c : {"rig humanoid", "set Armature.ExtraControls Chest"}) ed.command(c);  // (a part at a time, as Learn runs them)
    GameObject *root = ed.active_object_for_test();
    const Armature *a = root ? root->get<Armature>() : nullptr;
    CHECK(a && a->puppet_bone("Extra Controls") == "Chest");
  });
}

static void tests_round302() {
  test("motion trails and onion skin (task 0282): the frames around the playhead are sampled a few at a time and kept; the trail's point at frame 10 is where the hand is at frame 10; an Alt-drag of the hand's key dot at 10 moves its keys to 13 (not past their neighbours); onion skin draws, the scene put back as it was", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.record_buttons_for_test(true);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new Wave");
    for (int f : {0, 10, 20}) {
      ed.command("anim key Spine Rotation 2 " + std::to_string(f) + (f == 10 ? " 25" : " 0"));
      ed.command("anim key LeftHandIK Position 1 " + std::to_string(f) + (f == 10 ? " 1.6" : " 1.0"));
    }
    ed.command("focus");
    GameObject *lamp = ed.scene().create("Lamp", rig);  // (an animated value that isn't a transform: the sampling puts it back)
    lamp->add<Light>()->intensity = 1.0f;
    ed.mark_changed_for_test("Add the lamp");
    ed.command("anim key Lamp Light.Intensity 0 0 1");
    ed.command("anim key Lamp Light.Intensity 0 20 9");
    lamp->get<Light>()->intensity = 1.0f;
    ed.command("anim trails on");
    ed.command("anim onion 2");
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    const Vec3 before = hand->world_position();
    int frames = 0;
    for (; frames < 20 && ed.trail_frames_for_test() < 31; frames++) ed.step_frame_headless();
    const size_t cached = ed.trail_frames_for_test();
    const Vec3 after = hand->world_position();
    std::printf("    %zu frames sampled over %d editor frames; the scene put back: the hand moved %.4f mm, the lamp's intensity %.2f\n", cached, frames,
                length(after - before) * 1000.0f, lamp->get<Light>()->intensity);
    CHECK(cached == 31 && frames >= 5 && length(after - before) < 1e-5f && std::fabs(lamp->get<Light>()->intensity - 1.0f) < 1e-5f);
    Vec3 at10;
    CHECK(ed.trail_at_for_test(hand->id, 10, at10));
    ed.command("anim frame 10");
    ed.command("anim preview on");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    std::printf("    the trail at 10 (%.3f, %.3f, %.3f), the hand at frame 10 (%.3f, %.3f, %.3f)\n", at10.x, at10.y, at10.z, hand->world_position().x,
                hand->world_position().y, hand->world_position().z);
    CHECK(length(at10 - hand->world_position()) < 1e-3f);
    ed.command("anim preview off");
    ed.command("anim frame 0");
    ed.command("select LeftHandIK");  // (the trail follows the selected ends; the IK target's keys are the hand's)
    ed.command("select " + rig->name);
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    /* The hand's trail: its keys are on the IK target (the hand's own bone has none) - drag the target's dot. */
    Recti dot;
    bool found = false;
    for (int i = 0; i < 6 && !found; i++) {
      ed.step_frame_headless({[] {
        platform::Event e;
        e.type = platform::EventType::MouseMove, e.x = 2, e.y = 2;
        return e;
      }()});
      found = ed.button_rect_for_test("trail:LeftHand 10", dot);
    }
    std::printf("    the hand's key dot at 10 drawn %d\n", (int)found);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr && found);
    if (!found || !clip) return;
    using ET = platform::EventType;
    const int x = dot.x + dot.w / 2, y = dot.y + dot.h / 2;
    auto ev = [&](ET t, int ex, int ey) {
      platform::Event e;
      e.type = t, e.x = ex, e.y = ey, e.mods = platform::MOD_ALT;
      return e;
    };
    ed.step_frame_headless({ev(ET::MouseMove, x, y)});
    ed.step_frame_headless({ev(ET::MouseDown, x, y)});
    ed.step_frame_headless({ev(ET::MouseMove, x + 24, y)});
    ed.step_frame_headless({ev(ET::MouseUp, x + 24, y)});
    ed.step_frame_headless();
    clip = ed.anim_clip_for_test();
    const AnimTrack *t = clip->find(anim_path(*rig, *ed.scene().find_by_name("Spine")), "Rotation", 2);
    std::printf("    Alt-drag 24 px right: the spine's key at 10 %d, at 13 %d\n", t ? t->key_at(10.0f) : -9, t ? t->key_at(13.0f) : -9);
    CHECK(t && t->key_at(10.0f) < 0 && t->key_at(13.0f) >= 0);
  });
}

static void tests_round303() {
  test("the Zoetrope (task 0283): seven cells of the frames around the playhead, every 2; a drag on the left hand in the frame-plus-4 cell keys frame 14 with the playhead staying at 10 and the scene as it was; Ctrl+wheel makes the step 4", [] {
    Editor ed;
    ed.init_headless(1400, 1000);
    ed.record_buttons_for_test(true);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new Steps");
    for (int f : {0, 10, 20}) ed.command("anim key Spine Rotation 0 " + std::to_string(f) + " 0");
    ed.command("anim frame 10");
    ed.command("layout Animation");  // (a wide Animation window: its toolbar whole)
    ed.command("focus");
    ed.command("autopose on");
    ed.command("anim zoetrope on");
    for (int i = 0; i < 12; i++) ed.step_frame_headless();
    Recti cell;
    int cells = 0;
    for (int i = 0; i < 7; i++) cells += ed.button_rect_for_test("zoe:" + std::to_string(i), cell);
    Recti h;
    const bool handle = ed.button_rect_for_test("zoe:5 LeftHand", h);
    std::printf("    %d cells drawn; the left hand's handle in cell 5 %d\n", cells, (int)handle);
    CHECK(cells == 7 && handle);
    if (!handle) return;
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    const Vec3 before = hand->world_position();
    using ET = platform::EventType;
    auto ev = [](ET t, int x, int y) {
      platform::Event e;
      e.type = t, e.x = x, e.y = y;
      return e;
    };
    const int x = h.x + h.w / 2, y = h.y + h.h / 2;
    ed.step_frame_headless({ev(ET::MouseMove, x, y)});
    ed.step_frame_headless({ev(ET::MouseDown, x, y)});
    for (int i = 1; i <= 4; i++) ed.step_frame_headless({ev(ET::MouseMove, x + i * 2, y - i * 5)});
    ed.step_frame_headless({ev(ET::MouseUp, x + 8, y - 20)});
    ed.step_frame_headless();
    AnimationClipPtr clip = ed.anim_clip_for_test();
    bool keyed14 = false;
    for (const AnimTrack &t : clip->tracks) keyed14 = keyed14 || t.key_at(14.0f) >= 0;
    std::printf("    the drag in cell 5: a key at 14 %d; the playhead %.1f; the hand where it was %.4f mm away\n", (int)keyed14, ed.anim_frame_for_test(),
                length(hand->world_position() - before) * 1000.0f);
    CHECK(keyed14 && std::fabs(ed.anim_frame_for_test() - 10.0f) < 1e-4f && length(hand->world_position() - before) < 1e-4f);
    /* Ctrl+wheel over the strip: every 4 frames. */
    Recti c3;
    ed.button_rect_for_test("zoe:3", c3);
    platform::Event w;
    w.type = ET::Wheel, w.x = c3.x + 5, w.y = c3.y + 5, w.wheel_y = 1.0f, w.mods = platform::MOD_CTRL;
    ed.step_frame_headless({ev(ET::MouseMove, c3.x + 5, c3.y + 5)});
    ed.step_frame_headless({w});
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    std::printf("    Ctrl+wheel: every %d frames\n", ed.zoe_step_for_test());
    CHECK(ed.zoe_step_for_test() == 4);
  });
}

/* A clip with three faults on the person: the hips creeping 6 cm sideways over frames 0-20 (the planted feet slide),
 * the left arm turning 40 degrees for frame 10 alone (a pop), the right arm 4 degrees back and forth every frame of
 * 0-20 (a shake). */
static AnimationClipPtr r304_faulty(Scene &s, GameObject &rig) {
  auto clip = std::make_shared<AnimationClip>();
  clip->length = 20.0f;
  const std::string hips = anim_path(rig, *s.find_by_name("mixamorig:Hips")), larm = anim_path(rig, *s.find_by_name("mixamorig:LeftArm")),
                    rarm = anim_path(rig, *s.find_by_name("mixamorig:RightArm"));
  for (int f = 0; f <= 20; f++) {
    clip->track(hips, "Position", 0).set_key((float)f, 0.003f * f);
    clip->track(hips, "Position", 1).set_key((float)f, 0.95f);
    clip->track(hips, "Position", 2).set_key((float)f, 0.0f);
    clip->track(larm, "Rotation", 0).set_key((float)f, f == 10 ? 40.0f : 0.5f * f);
    clip->track(rarm, "Rotation", 0).set_key((float)f, f % 2 ? 4.0f : -4.0f);
  }
  return clip;
}

static void tests_round309() {
  test("animation, rigging and Inspector verbs without the console (task 0289): Puppet > Lock the Selected Bone, Contacts added, removed and cleared at the playhead (and Ragdoll Events where Jolt is built in); Walk's Save Style and Load Style; a modifier's Vertex Group picked from the mesh's groups; Shape Keys added and removed in the Inspector - all by real clicks", [] {
    Editor ed;
    ed.init_headless(1500, 1000);
    ed.record_buttons_for_test(true);
    Scene &s = ed.scene();
    GameObject *rig = r300_person(s);
    ed.mark_changed_for_test("Add the person");
    ed.command("select " + rig->name);
    ed.command("anim new Body309");
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    ed.command("assist on physics");
    ed.command("layout Animation");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    using ET = platform::EventType;
    auto rect = [&](const std::string &key, Recti &r) {
      for (int i = 0; i < 4 && !ed.button_rect_for_test(key, r); i++) ed.step_frame_headless();
      return ed.button_rect_for_test(key, r);
    };
    auto click = [&](const std::string &key) {
      Recti r;
      if (!rect(key, r)) return std::printf("    (no '%s')\n", key.c_str()), false;
      for (ET t : {ET::MouseMove, ET::MouseDown, ET::MouseUp}) {
        platform::Event e;
        e.type = t, e.x = r.x + r.w / 2, e.y = r.y + r.h / 2;
        ed.step_frame_headless({e});
      }
      for (int i = 0; i < 2; i++) ed.step_frame_headless();
      return true;
    };
    auto move = [](int x, int y) {
      platform::Event e;
      e.type = platform::EventType::MouseMove, e.x = x, e.y = y;
      return e;
    };
    auto hover = [&](const std::string &key) {
      Recti r;
      if (!rect(key, r)) return std::printf("    (no '%s')\n", key.c_str()), false;
      ed.step_frame_headless({move(r.x + r.w / 2, r.y + r.h / 2)});
      ed.step_frame_headless();
      return true;
    };
    auto reach = [&](const std::string &key, WindowKind kind) {  // (a row of a window, scrolled until it is inside)
      for (int attempt = 0; attempt < 60; attempt++) {
        ed.step_frame_headless();
        Recti r;
        if (!ed.button_rect_for_test(key, r)) continue;
        const Recti pane = ed.dock_leaf_rect_for_test(kind);
        const int top = pane.y + 28;
        if (pane.w <= 0 || (r.y >= top && r.bottom() <= pane.bottom())) return true;
        platform::Event w;
        w.type = ET::Wheel, w.x = pane.x + pane.w / 2, w.y = pane.y + pane.h / 2, w.wheel_y = r.y < top ? 1.0f : -1.0f;
        ed.step_frame_headless({move(w.x, w.y)});
        ed.step_frame_headless({w});
      }
      return std::printf("    (no '%s' in its window)\n", key.c_str()), false;
    };
    /* Puppet: lock the selected foot; a contact on it at the playhead, removed, then one more cleared. */
    GameObject *foot = s.find_by_name("mixamorig:LeftFoot");
    CHECK(foot != nullptr);
    if (!foot) return;
    ed.command("select mixamorig:LeftFoot");
    ed.command("anim frame 12");
    const bool locked = click("Puppet") && click("menu:Lock the Selected Bone");
    const bool lock_on = std::find(ed.autopose_locks_for_test().begin(), ed.autopose_locks_for_test().end(), foot->id) != ed.autopose_locks_for_test().end();
    const bool unlocked = click("Puppet") && click("menu:Lock the Selected Bone");
    const bool lock_off = std::find(ed.autopose_locks_for_test().begin(), ed.autopose_locks_for_test().end(), foot->id) == ed.autopose_locks_for_test().end();
    std::printf("    Lock the Selected Bone clicked %d: locked %d; again %d: unlocked %d\n", (int)locked, (int)lock_on, (int)unlocked, (int)lock_off);
    CHECK(locked && lock_on && unlocked && lock_off);
    {  /* A second character with the same bone names: its own foot is locked, not the first one's. */
      GameObject *rig2 = r300_person(s);
      GameObject *foot2 = nullptr;
      s.for_each([&](GameObject &c) {
        if (c.name == "mixamorig:LeftFoot" && &c != foot) foot2 = &c;
      });
      CHECK(foot2 && foot2 != foot);
      if (foot2) ed.select_for_test(foot2->id, false);
      const bool second = foot2 && click("Puppet") && click("menu:Lock the Selected Bone");
      const auto &locks = ed.autopose_locks_for_test();
      const bool its_own = foot2 && std::find(locks.begin(), locks.end(), foot2->id) != locks.end() && std::find(locks.begin(), locks.end(), foot->id) == locks.end();
      std::printf("    the second character's foot locked by the menu %d: its own %d\n", (int)second, (int)its_own);
      CHECK(second && its_own);
      ed.select_for_test(foot->id, false);
      s.destroy(rig2);
    }
    const bool added = click("Puppet") && hover("submenu:Contacts") && click("menu:Add One Here (the selected bone, 10 frames)");
    clip = ed.anim_clip_for_test();
    const bool one = clip && clip->contacts.size() == 1 && clip->contacts[0].bone == foot->name && clip->contacts[0].from == 12.0f && clip->contacts[0].to == 21.0f;
    std::printf("    Contacts > Add One Here clicked %d: %zu contact(s)%s\n", (int)added, clip ? clip->contacts.size() : 0, one ? " (the foot, 12 to 21)" : "");
    CHECK(added && one);
    const bool removed = click("Puppet") && hover("submenu:Contacts") && click("menu:Remove the One Here (the selected bone)");
    clip = ed.anim_clip_for_test();
    std::printf("    Remove the One Here clicked %d: %zu left\n", (int)removed, clip ? clip->contacts.size() : 0);
    CHECK(removed && clip && clip->contacts.empty());
    ed.command("body contacts add mixamorig:RightFoot 0 5");
    const bool cleared = click("Puppet") && hover("submenu:Contacts") && click("menu:Clear Contacts");
    clip = ed.anim_clip_for_test();
    CHECK(cleared && clip && clip->contacts.empty());
    if (ragdoll::available()) {
      const bool limp = click("Puppet") && hover("submenu:Ragdoll Events") && click("menu:Go Limp Here");
      clip = ed.anim_clip_for_test();
      std::printf("    Ragdoll Events > Go Limp Here clicked %d: %zu event(s)\n", (int)limp, clip ? clip->ragdoll.size() : 0);
      CHECK(limp && clip && clip->ragdoll.size() == 1);
    }
    else std::printf("    (no Jolt in this build: Ragdoll Events not drawn)\n");
    /* Walk: the style saved as a file, then loaded from the list. */
    ed.command("assist on walk");
    ed.command("layout Rigging");
    ed.command("select " + rig->name);
    const bool saved = reach("walk:Save Style", WindowKind::Rigging) && click("walk:Save Style");
    std::string gait;
    for (const auto &e : fs::list(fs::join(ed.assets_dir_for_test(), "Gaits")))
      if (fs::extension(e.name) == ".gait") gait = "Gaits/" + e.name;
    const bool loaded = !gait.empty() && reach("walk:Load Style", WindowKind::Rigging) && click("walk:Load Style") && click("menu:" + gait);
    std::printf("    Save Style clicked %d: '%s'; Load Style picked it %d\n", (int)saved, gait.c_str(), (int)loaded);
    CHECK(saved && !gait.empty() && loaded);
    if (!gait.empty()) std::remove(fs::join(ed.assets_dir_for_test(), gait).c_str());
    fs::remove_file(fs::join(ed.assets_dir_for_test(), "Gaits"));  // (the test project as it was)
    fs::remove_file(fs::join(ed.assets_dir_for_test(), "Animations/Body309.anim"));
    /* The Inspector: a Smooth modifier's Vertex Group from the cube's groups; a shape key added and removed. */
    ed.command("layout Default");
    GameObject *cube = s.find_by_name("Cube");
    CHECK(cube != nullptr);
    if (!cube) return;
    ed.select_for_test(cube->id, false);
    ed.command("vgroup add Top309");
    ed.command("component SmoothModifier");
    SmoothModifier *sm = cube->get<SmoothModifier>();
    CHECK(sm != nullptr);
    const bool picked = sm && reach("group:Vertex Group", WindowKind::Inspector) && click("group:Vertex Group") && click("menu:Top309");
    std::printf("    Vertex Group's dropdown: Top309 picked %d ('%s')\n", (int)picked, sm ? sm->vertex_group.c_str() : "");
    CHECK(picked && sm && sm->vertex_group == "Top309");
    const bool add = reach("shape:Add", WindowKind::Inspector) && click("shape:Add");
    const size_t keys = cube->mesh_filter() && cube->mesh_filter()->mesh ? cube->mesh_filter()->mesh->shape_keys.size() : 0;
    const bool rem = reach("shape:Remove", WindowKind::Inspector) && click("shape:Remove") && click("menu:Key 1");
    const size_t left = cube->mesh_filter() && cube->mesh_filter()->mesh ? cube->mesh_filter()->mesh->shape_keys.size() : 0;
    std::printf("    Add Shape Key clicked %d: %zu key(s); Remove... > Key 1 clicked %d: %zu left\n", (int)add, keys, (int)rem, left);
    CHECK(add && keys == 1 && rem && left == 0);
  });
}

static void tests_round304() {
  test("Motion Check in the editor (task 0284): the Animation window's Check opens a report of the faults with a Fix a row; a row's Fix by a click takes that fault out (the report again with one fewer); the smooth brush evens keys under a drag over the sheet", [] {
    Editor ed;
    ed.init_headless(1400, 1000);
    ed.record_buttons_for_test(true);
    Scene &s = ed.scene();
    GameObject *rig = r300_person(s);
    AnimationClipPtr faulty = r304_faulty(s, *rig);
    ed.mark_changed_for_test("Add the person");
    ed.command("select " + rig->name);
    ed.command("anim new Faulty");
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    clip->tracks = faulty->tracks, clip->length = faulty->length;
    ed.command("layout Animation");  // (a wide Animation window: its toolbar whole)
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    using ET = platform::EventType;
    auto click = [&](const std::string &key) {
      Recti r;
      for (int i = 0; i < 4 && !ed.button_rect_for_test(key, r); i++) ed.step_frame_headless();
      if (!ed.button_rect_for_test(key, r)) return false;
      for (ET t : {ET::MouseMove, ET::MouseDown, ET::MouseUp}) {
        platform::Event e;
        e.type = t, e.x = r.x + r.w / 2, e.y = r.y + r.h / 2;
        ed.step_frame_headless({e});
      }
      for (int i = 0; i < 2; i++) ed.step_frame_headless();
      return true;
    };
    const bool checked = click("Puppet") && click("menu:Motion Check");
    const size_t found = ed.motion_issues_for_test();
    std::printf("    Check clicked %d: %zu faults, the report open %d\n", (int)checked, found, (int)ed.report_open_for_test());
    CHECK(checked && found >= 4 && ed.report_open_for_test());
    ed.command("motioncheck");  // (the console's way: the same report)
    CHECK(ed.report_open_for_test() && ed.motion_issues_for_test() == found);
    const bool fixed = click("report:fix 0");
    std::printf("    a row's Fix clicked %d: %zu faults now\n", (int)fixed, ed.motion_issues_for_test());
    CHECK(fixed && ed.motion_issues_for_test() < found);
    ed.close_dialog_for_test();
    /* The smooth brush: a drag over the sheet's middle. */
    const std::string rarm = anim_path(*rig, *s.find_by_name("mixamorig:RightArm"));
    auto jerk = [&] {
      const AnimTrack *t = ed.anim_clip_for_test()->find(rarm, "Rotation", 0);
      float m = 0.0f;
      for (int f = 9; f <= 11; f++) m = std::max(m, std::fabs(t->sample((float)f) - 0.5f * (t->sample(f - 1.0f) + t->sample(f + 1.0f))));  // (under the brush: within its 3 frames)
      return m;
    };
    const float before = jerk();
    const bool brush = click("Puppet") && click("menu:Smooth Brush");
    Recti sheet;
    ed.button_rect_for_test("anim_sheet", sheet);
    const int y = sheet.y + sheet.h / 2;
    auto ev = [](ET t, int x, int yy) {
      platform::Event e;
      e.type = t, e.x = x, e.y = yy;
      return e;
    };
    const int x10 = sheet.x + (int)(sheet.w * 10.0f / (std::max(30.0f, 20.0f) * 1.1f));
    ed.step_frame_headless({ev(ET::MouseMove, x10, y)});
    ed.step_frame_headless({ev(ET::MouseDown, x10, y)});
    for (int i = 0; i < 4; i++) ed.step_frame_headless({ev(ET::MouseMove, x10 + (i % 2 ? 6 : -6), y)});
    ed.step_frame_headless({ev(ET::MouseUp, x10, y)});
    ed.step_frame_headless();
    const float after = jerk();
    std::printf("    Smooth clicked %d; the right arm's back-and-forth at frames 9-11: %.2f -> %.2f degrees\n", (int)brush, before, after);
    CHECK(brush && after < before * 0.7f);
  });
  test("Motion Check (task 0284): a sliding foot, a one-frame pop and a shake are each found with their frames; smoothing takes out the pop and the shake, Lock in Place holds the foot; the check then finds none of them", [] {
    Scene s;
    GameObject *rig = r300_person(s);
    AnimationClipPtr clip = r304_faulty(s, *rig);
    const std::vector<motion::Issue> found = motion::check(s, *rig, *clip);
    int slides = 0, pops = 0, shakes = 0;
    for (const motion::Issue &i : found) {
      std::printf("    found: %s\n", i.text().c_str());
      slides += i.kind == motion::Issue::Sliding, pops += i.kind == motion::Issue::Pop && i.bone == "mixamorig:LeftArm",
          shakes += i.kind == motion::Issue::Shaking && i.bone == "mixamorig:RightArm";
    }
    CHECK(slides >= 1 && pops >= 1 && shakes >= 1);
    /* The fixes. */
    const std::string larm = anim_path(*rig, *s.find_by_name("mixamorig:LeftArm")), rarm = anim_path(*rig, *s.find_by_name("mixamorig:RightArm"));
    const size_t a = motion::smooth(*clip, {larm}, 9.0f, 11.0f, 1.0f, 2.0f);
    const size_t b = motion::smooth(*clip, {rarm}, 0.0f, 20.0f, 1.0f, 3.0f);
    int locked = 0;
    for (const motion::Issue &i : found)
      if (i.kind == motion::Issue::Sliding) locked += motion::lock_in_place(s, *rig, *clip, *s.find_by_name(i.bone), i.from, i.to, 2);
    const std::vector<motion::Issue> after = motion::check(s, *rig, *clip);
    int left = 0;
    for (const motion::Issue &i : after) {
      std::printf("    after the fixes: %s\n", i.text().c_str());
      left += (i.kind == motion::Issue::Pop && i.bone == "mixamorig:LeftArm") || (i.kind == motion::Issue::Shaking && i.bone == "mixamorig:RightArm") ||
              i.kind == motion::Issue::Sliding;
    }
    std::printf("    smoothed %zu + %zu keys, %d frames locked; %zu issues left (%d of the three kinds fixed)\n", a, b, locked, after.size(), left);
    CHECK(a > 0 && b > 0 && locked > 0 && left == 0);
  });
}

/* ---------------------------------------------------------------- round 340: on 2s and 3s everywhere, the camera smooth */
static void tests_round340() {
  /* A root with a Lid and a camera both keyed along x from 0 at frame 0 to 10 at frame 10, its Animation on 2s. */
  auto rig = [](Editor &ed) -> GameObject * {
    ed.init_headless(1400, 900);
    std::remove(resolve_asset_path("Assets/Animations/R340Box.anim").c_str());
    GameObject *box = ed.scene().create("R340Box");
    ed.scene().create("Lid", box);
    GameObject *cam = ed.scene().create("Cam", box);
    cam->add<Camera>();
    ed.command("select R340Box");
    ed.mark_changed_for_test("R340 box");
    ed.step_frame_headless();
    ed.command("anim new");
    for (const char *k : {"anim key Lid Position 0 0 0", "anim key Lid Position 0 10 10", "anim key Cam Position 0 0 0", "anim key Cam Position 0 10 10"}) ed.command(k);
    Animation *a = box->get<Animation>();
    if (a) a->hold = 2;
    ed.step_frame_headless();
    return box;
  };
  test("on 2s (round 340): the Animation window's Preview holds as Play does - frame 5 shows frame 4's pose - while a camera the clip animates moves every frame; Hold the Camera holds it too", [&] {
    Editor ed;
    GameObject *box = rig(ed);
    CHECK(box && box->get<Animation>() && ed.anim_clip_for_test());
    if (!box || !box->get<Animation>()) return;
    ed.command("anim preview on");
    ed.command("anim frame 5");
    ed.step_frame_headless();
    /* (The keys ease - Auto: the clip's own values at frames 4 and 5, not 4 and 5.) */
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack *lt = clip ? clip->find("Lid", "Position", 0) : nullptr, *ct = clip ? clip->find("Cam", "Position", 0) : nullptr;
    CHECK(lt && ct);
    if (!lt || !ct) return;
    const float lid = ed.scene().find_by_name("Lid")->local().position.x, cam = ed.scene().find_by_name("Cam")->local().position.x;
    std::printf("    frame 5 on 2s: the Lid at %.2f (frame 4's %.2f, frame 5's %.2f), the camera at %.2f (frame 5's %.2f)\n", lid, lt->sample(4.0f),
                lt->sample(5.0f), cam, ct->sample(5.0f));
    CHECK(std::fabs(lid - lt->sample(4.0f)) < 1e-4f && std::fabs(cam - ct->sample(5.0f)) < 1e-4f && std::fabs(lid - lt->sample(5.0f)) > 0.1f);
    box->get<Animation>()->hold_camera = true;
    ed.command("anim frame 5");
    ed.step_frame_headless();
    CHECK(std::fabs(ed.scene().find_by_name("Cam")->local().position.x - ct->sample(4.0f)) < 1e-4f);
    ed.command("anim preview off");
  });
  test("on 2s (round 340): Play holds the Lid on even frames and moves the camera every frame; the ruler marks every second frame; Hold the Camera saves", [&] {
    Editor ed;
    GameObject *box = rig(ed);
    CHECK(box && box->get<Animation>());
    if (!box || !box->get<Animation>()) return;
    /* The component's own update, as Play runs it: 5 frames' time at the clip's rate. */
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    Animation &a = *box->get<Animation>();
    const AnimTrack *lt = clip->find("Lid", "Position", 0), *ct = clip->find("Cam", "Position", 0);
    CHECK(lt && ct);
    if (!lt || !ct) return;
    PlayContext ctx;
    ctx.scene = &ed.scene();
    a.start(ctx);
    ctx.dt = 1.0f / (clip->frame_rate > 0.0f ? clip->frame_rate : 30.0f);
    a.time = 0.0f;
    for (int k = 0; k < 5; k++) a.update(ctx);  // (Play's own step: 5 frames' time)
    const float lid5 = ed.scene().find_by_name("Lid")->local().position.x, cam5 = ed.scene().find_by_name("Cam")->local().position.x;
    a.update(ctx);
    const float lid6 = ed.scene().find_by_name("Lid")->local().position.x;
    std::printf("    Play at frames 5 and 6: the Lid %.2f then %.2f (frames 4 and 6: %.2f, %.2f), the camera %.2f (frame 5: %.2f)\n", lid5, lid6,
                lt->sample(4.0f), lt->sample(6.0f), cam5, ct->sample(5.0f));
    CHECK(std::fabs(lid5 - lt->sample(4.0f)) < 1e-3f && std::fabs(cam5 - ct->sample(5.0f)) < 1e-3f && std::fabs(lid6 - lt->sample(6.0f)) < 1e-3f);
    /* The ruler's marks: with the Animation window open, one at every second frame in view. */
    ed.record_buttons_for_test(true);
    ed.command("window Animation");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    std::string holds;
    for (const std::string &l : ed.button_labels_for_test())
      if (l.rfind("anim_holds:", 0) == 0) holds = l;
    std::printf("    the ruler: %s\n", holds.empty() ? "(no marks)" : holds.c_str());
    CHECK(holds.rfind("anim_holds:2:", 0) == 0 && std::atoi(holds.c_str() + 13) >= 5);
    a.hold_camera = true;
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, err));
    const GameObject *b2 = back.find_by_name("R340Box");
    CHECK(b2 && b2->get<Animation>() && b2->get<Animation>()->hold == 2 && b2->get<Animation>()->hold_camera);
  });
  test("on 2s (review 340): Render Animation of frames 3-6 poses 3, 3, 5, 5 (held from its first frame, once) while the camera moves every frame; Set Key at frame 5 keys the drawn frame 4, not 5, so the curve isn't bent; a camera on an animated rig's empty moves every frame too", [&] {
    Editor ed;
    GameObject *box = rig(ed);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(box && clip);
    if (!box || !clip) return;
    const AnimTrack *lt = clip->find("Lid", "Position", 0), *ct = clip->find("Cam", "Position", 0);
    CHECK(lt && ct);
    if (!lt || !ct) return;
    ed.command("anim preview on");
    std::vector<float> lids, cams;
    for (int f = 3; f <= 6; f++) {
      ed.render_animation_pose_for_test(3, f);
      lids.push_back(ed.scene().find_by_name("Lid")->local().position.x);
      cams.push_back(ed.scene().find_by_name("Cam")->local().position.x);
    }
    std::printf("    rendered 3-6: the Lid %.2f %.2f %.2f %.2f, the camera %.2f %.2f %.2f %.2f\n", lids[0], lids[1], lids[2], lids[3], cams[0], cams[1], cams[2], cams[3]);
    CHECK(std::fabs(lids[0] - lt->sample(3.0f)) < 1e-4f && lids[1] == lids[0] && std::fabs(lids[2] - lt->sample(5.0f)) < 1e-4f && lids[3] == lids[2]);
    CHECK(std::fabs(cams[1] - ct->sample(4.0f)) < 1e-4f && std::fabs(cams[3] - ct->sample(6.0f)) < 1e-4f);
    ed.render_animation_pose_for_test(0, 0);  // (the hold counted from 0 again, as after a render)
    /* Set Key at frame 5 on 2s: the key goes on frame 4 (what the playhead shows); the camera's at 5. */
    const size_t lid_keys = lt->keys.size();
    ed.command("anim frame 5");
    ed.step_frame_headless();
    ed.set_key_for_test();
    clip = ed.anim_clip_for_test();
    lt = clip->find("Lid", "Position", 0), ct = clip->find("Cam", "Position", 0);
    bool at4 = false, at5 = false, cam_at5 = false;
    for (const AnimKey &k : lt->keys) at4 = at4 || k.frame == 4.0f, at5 = at5 || k.frame == 5.0f;
    for (const AnimKey &k : ct->keys) cam_at5 = cam_at5 || k.frame == 5.0f;
    std::printf("    Set Key at frame 5 on 2s: the Lid's keys %zu -> %zu (at 4: %d, at 5: %d), the camera's at 5: %d\n", lid_keys, lt->keys.size(), (int)at4, (int)at5, (int)cam_at5);
    CHECK(at4 && !at5 && cam_at5);
    ed.command("anim preview off");
    /* A camera rig: the camera under an empty the clip pans - the empty moves every frame with it. */
    GameObject *rig_empty = ed.scene().create("CamRig", box);
    GameObject *cam = ed.scene().find_by_name("Cam");
    ed.scene().set_parent(cam, rig_empty);
    AnimationClip c2;
    c2.track("CamRig", "Position", 0).set_key(0.0f, 0.0f, AnimLinear);
    c2.track("CamRig", "Position", 0).set_key(10.0f, 10.0f, AnimLinear);
    apply_clip(c2, *box, 5.0f, 2, false);
    CHECK(std::fabs(rig_empty->local().position.x - 5.0f) < 1e-4f);
    apply_clip(c2, *box, 5.0f, 2, true);  // (Hold the Camera: the rig holds too)
    CHECK(std::fabs(rig_empty->local().position.x - 4.0f) < 1e-4f);
  });
}

/* Round 335 (task 0315): animate almost any property of an object. */
static void tests_round335() {
  test("round 335's tracks: a material slot's fields (Roughness, Base Color) and the object's Active are read, written and played by a clip; a slot that isn't there or a field that isn't refuses", [] {
    Scene s;
    build_default_scene(s);
    GameObject *sphere = s.find_by_name("Sphere");
    CHECK(sphere && sphere->get<MeshRenderer>() && !sphere->get<MeshRenderer>()->materials.empty());
    if (!sphere || !sphere->get<MeshRenderer>() || sphere->get<MeshRenderer>()->materials.empty()) return;
    const MaterialPtr m = sphere->get<MeshRenderer>()->materials[0];
    float v = -1.0f;
    CHECK(read_anim_value(*sphere, "Material 0.Roughness", 0, v) && v == m->roughness);
    const uint64_t version = m->version;
    CHECK(write_anim_value(*sphere, "Material 0.Roughness", 0, 0.9f) && m->roughness == 0.9f && m->version != version);
    CHECK(write_anim_value(*sphere, "Material 0.Base Color", 1, 0.25f) && m->base_color.y == 0.25f);
    CHECK(!write_anim_value(*sphere, "Material 3.Roughness", 0, 0.1f) && !write_anim_value(*sphere, "Material 0.No Such Field", 0, 0.1f));
    CHECK(read_anim_value(*sphere, "Active", 0, v) && v == 1.0f);
    AnimationClip clip;
    clip.track("Sphere", "Material 0.Roughness", 0).set_key(0, 0.1f, AnimLinear);
    clip.track("Sphere", "Material 0.Roughness", 0).set_key(10, 0.7f, AnimLinear);
    clip.track("Sphere", "Active", 0).set_key(0, 1.0f, AnimConstant);
    clip.track("Sphere", "Active", 0).set_key(10, 0.0f, AnimConstant);
    GameObject root;
    root.name = "Root";
    GameObject *parent = sphere->parent;
    sphere->parent = &root;
    root.children.push_back(sphere);
    apply_clip(clip, root, 5.0f);
    std::printf("    at frame 5: Roughness %.3f, Active %d\n", m->roughness, (int)sphere->active);
    CHECK(std::fabs(m->roughness - 0.4f) < 1e-4f && sphere->active);
    apply_clip(clip, root, 10.0f);
    CHECK(std::fabs(m->roughness - 0.7f) < 1e-4f && !sphere->active);
    root.children.clear();
    sphere->parent = parent;
    sphere->active = true;
  });
  test("keying from the Inspector by clicks (round 335): right-click Roughness in the Sphere's material > Insert Keyframe, I over Cast Shadows, a diamond on animated fields; with Record on, ticking a field keys it at the playhead; Add Property's search finds the material's fields", [] {
    Editor ed;
    r50_open(ed);
    ed.record_buttons_for_test(true);
    ed.command("select Sphere");
    ed.command("anim new R335Sphere");
    r34_steps(ed, 2);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    auto bring = [&](const std::string &key) {
      Recti lab{0, 0, 0, 0};
      for (int tries = 0; tries < 60; tries++) {
        const Recti w = ed.window_rect_for_test(WindowKind::Inspector);
        if (ed.button_rect_for_test(key, lab) && lab.y >= w.y + ed.ui_for_test().row_h() * 2 && lab.bottom() <= w.bottom()) return lab;
        platform::Event wheel;
        wheel.type = platform::EventType::Wheel;
        wheel.x = w.x + w.w / 2, wheel.y = w.y + w.h / 2, wheel.wheel_y = lab.w > 0 && lab.y < w.y + ed.ui_for_test().row_h() * 2 ? 3.0f : -3.0f;
        ed.step_frame_headless({r34_mouse(R34ET::MouseMove, wheel.x, wheel.y)});
        ed.step_frame_headless({wheel});
      }
      std::printf("    '%s' never came into view\n", key.c_str());
      return Recti{0, 0, 0, 0};
    };
    /* Right-click > Insert Keyframe. */
    const Recti rough = bring("label:Roughness");
    CHECK(rough.w > 0);
    if (rough.w <= 0) return;
    platform::Event down = r34_mouse(R34ET::MouseDown, rough.x + rough.w / 2, rough.y + rough.h / 2), up = down;
    up.type = R34ET::MouseUp;
    down.button = up.button = 1;
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, rough.x + rough.w / 2, rough.y + rough.h / 2)});
    ed.step_frame_headless({down});
    ed.step_frame_headless({up});
    Recti item;
    CHECK(ed.button_rect_for_test("menu:Insert Keyframe", item));
    r34_click(ed, item.x + item.w / 2, item.y + item.h / 2);
    r34_steps(ed, 2);
    const AnimTrack *tr = clip->find("", "Material 0.Roughness", 0);
    std::printf("    Material 0.Roughness: %s\n", tr ? strprintf("%zu key(s), the first at frame %.0f", tr->keys.size(), tr->keys.empty() ? -1.0f : tr->keys[0].frame).c_str() : "no track");
    CHECK(tr && tr->keys.size() == 1 && tr->keys[0].frame == 0.0f);
    /* I over a field's name. */
    const Recti cs = bring("label:Cast Shadows");
    CHECK(cs.w > 0);
    platform::Event kd, ku;
    kd.type = platform::EventType::KeyDown, ku.type = platform::EventType::KeyUp;
    kd.key = ku.key = platform::KEY_I;
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, cs.x + cs.w / 2, cs.y + cs.h / 2)});
    ed.step_frame_headless({kd});
    ed.step_frame_headless({ku});
    r34_steps(ed, 2);
    CHECK(clip->find("", "MeshRenderer.Cast Shadows", 0) != nullptr);
    /* Record: frame 12, Receive Shadows ticked - a key there. */
    ed.command("anim record on");
    ed.command("anim frame 12");
    r34_steps(ed, 2);
    const Recti rs = bring("field:Receive Shadows");
    CHECK(rs.w > 0);
    r34_click(ed, rs.x + rs.h / 2, rs.y + rs.h / 2);
    r34_steps(ed, 2);
    const AnimTrack *rec = clip->find("", "MeshRenderer.Receive Shadows", 0);
    std::printf("    Record: Receive Shadows %s\n", rec ? strprintf("keyed at %.0f", rec->keys.empty() ? -1.0f : rec->keys.back().frame).c_str() : "not keyed");
    CHECK(rec && !rec->keys.empty() && rec->keys.back().frame == 12.0f);
    ed.command("anim record off");
    /* Add Property's search: "rough" lists the material's Roughness, not Position. */
    ed.command("window Animation");
    r34_steps(ed, 3);
    Recti ap;
    CHECK(ed.button_rect_for_test("Add Property", ap));
    r34_click(ed, ap.x + ap.w / 2, ap.y + ap.h / 2);
    r34_steps(ed, 2);
    std::vector<platform::Event> typed;
    for (char ch : std::string("rough")) {
      platform::Event e;
      e.type = platform::EventType::Text, e.codepoint = (uint32_t)ch;
      typed.push_back(e);
    }
    ed.step_frame_headless(typed);
    r34_steps(ed, 2);
    Recti probe;
    const bool listed = ed.button_rect_for_test("menu:Sphere : Material 0.Roughness", probe), position = ed.button_rect_for_test("menu:Sphere : Position", probe);
    std::printf("    Add Property 'rough': Material 0.Roughness %s, Position %s\n", listed ? "listed" : "missing", position ? "listed" : "hidden");
    CHECK(listed && !position);
    std::remove(resolve_asset_path("Assets/Animations/R335Sphere.anim").c_str());
  });
  test("animating any property, review 335: a track made while previewing goes back when Preview is off (an edit not keyed stays); a held material key touches nothing; switches key Constant; Delete Keyframe takes an emptied track; a second component of a type offers no keys; Ctrl+I and an empty property key nothing; Esc closes Add Property; the diamond's state", [] {
    Editor ed;
    r50_open(ed);
    ed.record_buttons_for_test(true);
    ed.command("select Sphere");
    ed.command("anim new R335Review");
    r34_steps(ed, 2);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    GameObject *sphere = ed.scene().find_by_name("Sphere");
    CHECK(clip && sphere && sphere->get<MeshRenderer>());
    if (!clip || !sphere || !sphere->get<MeshRenderer>()) return;
    const MaterialPtr m = sphere->get<MeshRenderer>()->materials[0];
    const float rough0 = m->roughness;
    /* Preview on, then a new track: off puts the roughness back. An edit not keyed stays. */
    ed.command("anim preview on");
    ed.command("anim key . \"Material 0.Roughness\" 0 0 0.2");
    ed.command("anim key . \"Material 0.Roughness\" 0 30 0.6");
    ed.command("anim frame 15");
    r34_steps(ed, 2);
    std::printf("    previewing at 15: %.3f (was %.3f)\n", m->roughness, rough0);
    CHECK(std::fabs(m->roughness - 0.4f) < 0.02f && std::fabs(rough0 - 0.4f) > 0.05f);
    m->metallic = 0.75f;  // (not animated)
    ed.command("anim preview off");
    r34_steps(ed, 2);
    std::printf("    Preview off: %.3f; the unkeyed Metallic %.2f\n", m->roughness, m->metallic);
    CHECK(m->roughness == rough0 && m->metallic == 0.75f);
    /* A held value touches nothing. */
    const uint64_t v0 = m->version;
    CHECK(write_anim_value(*sphere, "Material 0.Roughness", 0, m->roughness) && m->version == v0);
    CHECK(write_anim_value(*sphere, "Material 0.Roughness", 0, 0.33f) && m->version != v0);
    CHECK(!write_anim_value(*sphere, "Material x.Roughness", 0, 0.5f) && !write_anim_value(*sphere, "Material .Roughness", 0, 0.5f));
    /* Switches key Constant; the diamond. */
    ed.command("anim frame 0");
    r34_steps(ed, 1);
    CHECK(ed.anim_property_state_for_test(sphere, "MeshRenderer.Cast Shadows") == 0);
    ed.anim_key_property_for_test(sphere, "MeshRenderer.Cast Shadows", 1);
    const AnimTrack *cs = clip->find("", "MeshRenderer.Cast Shadows", 0);
    CHECK(cs && cs->keys.size() == 1 && cs->keys[0].interp == AnimConstant);
    r34_steps(ed, 1);
    CHECK(ed.anim_property_state_for_test(sphere, "MeshRenderer.Cast Shadows") == 2);
    ed.command("anim frame 5");
    r34_steps(ed, 1);
    CHECK(ed.anim_property_state_for_test(sphere, "MeshRenderer.Cast Shadows") == 1);
    ed.command("anim frame 0");
    r34_steps(ed, 1);
    ed.anim_unkey_property_for_test(sphere, "MeshRenderer.Cast Shadows", 1);
    CHECK(!clip->find("", "MeshRenderer.Cast Shadows", 0));
    /* An empty property, quoted: nothing. */
    const size_t tracks = clip->tracks.size();
    ed.command("anim key . \"\" 0 0 1");
    CHECK(clip->tracks.size() == tracks);
    /* Ctrl+I over a name keys nothing. */
    auto bring = [&](const std::string &key) {
      Recti lab{0, 0, 0, 0};
      for (int tries = 0; tries < 60; tries++) {
        const Recti w = ed.window_rect_for_test(WindowKind::Inspector);
        if (ed.button_rect_for_test(key, lab) && lab.y >= w.y + ed.ui_for_test().row_h() * 2 && lab.bottom() <= w.bottom()) return lab;
        platform::Event wheel;
        wheel.type = platform::EventType::Wheel;
        wheel.x = w.x + w.w / 2, wheel.y = w.y + w.h / 2, wheel.wheel_y = lab.w > 0 && lab.y < w.y + ed.ui_for_test().row_h() * 2 ? 3.0f : -3.0f;
        ed.step_frame_headless({r34_mouse(R34ET::MouseMove, wheel.x, wheel.y)});
        ed.step_frame_headless({wheel});
      }
      return Recti{0, 0, 0, 0};
    };
    const Recti rs = bring("label:Receive Shadows");
    CHECK(rs.w > 0);
    platform::Event kd, ku;
    kd.type = platform::EventType::KeyDown, ku.type = platform::EventType::KeyUp;
    kd.key = ku.key = platform::KEY_I;
    kd.mods = ku.mods = platform::MOD_CTRL;
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, rs.x + rs.w / 2, rs.y + rs.h / 2)});
    ed.step_frame_headless({kd});
    ed.step_frame_headless({ku});
    r34_steps(ed, 2);
    CHECK(!clip->find("", "MeshRenderer.Receive Shadows", 0));
    /* A second Array: its Count offers no keys (a track names the first). */
    sphere->add<ArrayModifier>()->ui_expanded = false;  // (the first folded: the second's Count is the one drawn)
    sphere->add<ArrayModifier>()->ui_expanded = true;
    ed.mark_changed_for_test("Two Arrays");
    r34_steps(ed, 3);
    const Recti cf = bring("field:Count");  // (the second's field - its name has no menu, so no label is recorded: right-click just left of the field)
    CHECK(cf.w > 0);
    const Recti count{cf.x - ed.ui_for_test().px(40), cf.y, ed.ui_for_test().px(30), cf.h};
    platform::Event down = r34_mouse(R34ET::MouseDown, count.x + count.w / 2, count.y + count.h / 2), up = down;
    up.type = R34ET::MouseUp;
    down.button = up.button = 1;
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, count.x + count.w / 2, count.y + count.h / 2)});
    ed.step_frame_headless({down});
    ed.step_frame_headless({up});
    Recti probe;
    CHECK(!ed.button_rect_for_test("menu:Insert Keyframe", probe));
    ed.step_frame_headless({[] { platform::Event e; e.type = platform::EventType::KeyDown; e.key = platform::KEY_ESCAPE; return e; }()});
    r34_steps(ed, 2);
    /* Esc closes Add Property. */
    ed.command("window Animation");
    r34_steps(ed, 3);
    Recti ap;
    CHECK(ed.button_rect_for_test("Add Property", ap));
    r34_click(ed, ap.x + ap.w / 2, ap.y + ap.h / 2);
    r34_steps(ed, 2);
    CHECK(ed.ui_for_test().any_popup_open());
    platform::Event ed_ = kd, eu = ku;
    ed_.key = eu.key = platform::KEY_ESCAPE, ed_.mods = eu.mods = 0;
    ed.step_frame_headless({ed_});
    ed.step_frame_headless({eu});
    r34_steps(ed, 2);
    CHECK(!ed.ui_for_test().any_popup_open());
    std::remove(resolve_asset_path("Assets/Animations/R335Review.anim").c_str());
  });
  test("the lesson \"Animating Any Property\": its Try-its make a clip on the Sphere and key its material's Roughness at frames 0 and 30", [] {
    Editor ed;
    r50_open(ed);
    for (const char *c : {"select Sphere", "anim new R335Lesson", "anim key . \"Material 0.Roughness\" 0 0 0.2", "anim key . \"Material 0.Roughness\" 0 30 0.9"}) ed.command(c);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack *tr = clip ? clip->find("", "Material 0.Roughness", 0) : nullptr;
    std::printf("    %s\n", tr ? strprintf("%zu keys", tr->keys.size()).c_str() : "no track");
    CHECK(tr && tr->keys.size() == 2);
    std::remove(resolve_asset_path("Assets/Animations/R335Lesson.anim").c_str());
  });
}

/* ---------------------------------------------------------------- round 468 (task 0444): posing, measured */
/* The skinned tube of R69Rig, twice in one scene: bones, groups and the Skin's armature named by `tag`, the rig `x` along. */
struct R468Skinned {
  GameObject *rig = nullptr, *lower = nullptr, *upper = nullptr, *tube = nullptr;
};
static R468Skinned r468_skinned(Scene &s, const std::string &tag, float x) {
  R468Skinned r;
  r.rig = s.create("Rig" + tag);
  r.rig->add<Armature>();
  r.rig->set_local_position({x, 0, 0});
  r.lower = s.create("Lower" + tag, r.rig);
  r.lower->add<Bone>();
  r.upper = s.create("Upper" + tag, r.lower);
  r.upper->set_local_position({0, 1, 0});
  r.upper->add<Bone>()->rest_position = {0, 1, 0};
  auto base = std::make_shared<Mesh>();
  const int rings = 21, seg = 16;
  for (int ring = 0; ring < rings; ring++)
    for (int k = 0; k < seg; k++) {
      const float a = k * 2.0f * kPi / seg;
      base->add_vert({0.2f * std::cos(a), ring * 0.1f, 0.2f * std::sin(a)});
    }
  for (int ring = 0; ring + 1 < rings; ring++)
    for (int k = 0; k < seg; k++) {
      const uint32_t a = (uint32_t)(ring * seg + k), b = (uint32_t)(ring * seg + (k + 1) % seg);
      base->add_face({a, a + seg, b + seg, b});
    }
  VertexGroup lo{"Lower" + tag, {}}, up{"Upper" + tag, {}};
  for (const Vec3 &p : base->positions) {
    const float t = std::max(0.0f, std::min(1.0f, (p.y - 0.9f) / 0.2f));
    lo.weights.push_back(1.0f - t);
    up.weights.push_back(t);
  }
  base->vertex_groups = {lo, up};
  base->touch();
  r.tube = s.create("Tube" + tag);
  r.tube->add<MeshFilter>()->mesh = base;
  r.tube->add<SkinModifier>()->object = "Rig" + tag;
  return r;
}

static GameObject *r468a_rig(Editor &ed) {
  r34_open(ed);
  ed.command("rig humanoid");
  GameObject *rig = ed.scene().find_by_name("Humanoid");
  if (rig) rig->set_world_position({0, 0, 3.0f});
  ed.command("camera 0 1.2 9 0 0.8 3");
  ed.mark_changed_for_test("R468 setup");
  r34_steps(ed, 3);
  return rig;
}

static size_t r468a_log_mark() {
  std::vector<LogEntry> skipped;
  return Log::fetch(0, skipped);
}

static std::string r468a_log_since(size_t at) {
  std::vector<LogEntry> said;
  Log::fetch(at, said);
  std::string all;
  for (const LogEntry &e : said) all += e.text + "\n";
  return all;
}

// Round 660 starts each skin at a different verification phase. Observe a check before testing the ordinary fast path.
static bool r660_finish_skin_key_cycle(GameObject &g) {
  SkinModifier *skin = g.get<SkinModifier>();
  const uint64_t before = pose_counts_this_thread().skin_keys;
  for (int i = 0; i < 64; i++) {
    skin->modifier_dependency_hash();
    if (pose_counts_this_thread().skin_keys != before) return true;
  }
  return false;
}

static void tests_round468() {
  test("perf drag puppet lhand 24 36 (round 468): with AutoPosing on, the drag on the left hand's control - as the test of Puppet Posing's handles sends it by hand - moves the hand and keys the pose; the line says whether the pose prior ran", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new R468Puppet");
    ed.command("autopose on");
    ed.command("focus");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    CHECK(hand != nullptr);
    if (!hand) return;
    const Vec3 h0 = hand->world_position();
    std::vector<LogEntry> skipped;
    const size_t at = Log::fetch(0, skipped);
    ed.command("perf drag puppet lhand 24 36");
    ed.step_frame_headless();
    const PerfDragResult &r = ed.perf_drag_result_for_test();
    const std::string said = r468a_log_since(at);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    std::printf("    %s ok %d: the left hand moved %.1f cm; the clip has %zu tracks\n%s", r.what.c_str(), (int)r.ok, length(hand->world_position() - h0) * 100.0f, clip ? clip->tracks.size() : (size_t)0, said.c_str());
    CHECK(r.ok && r.what == "puppet lhand" && length(hand->world_position() - h0) > 0.02f && clip && !clip->tracks.empty());
    CHECK(said.find("perf drag puppet lhand: press ") != std::string::npos && (said.find("the pose prior ran ") != std::string::npos || said.find("the pose prior did not run") != std::string::npos));
    CHECK(!ed.perf_script_active_for_test() && ed.autopose_locks_for_test().empty());  // (a drag, not a click: nothing pinned)
    std::remove(resolve_asset_path("Assets/Animations/R468Puppet.anim").c_str());
  });

  test("perf clip, perf pick and perf drag ruler 0 20 (round 468): a clip on the active rig keys every bone and each IK target at three frames; a scrub on the Animation window's ruler leaves the playhead on frame 20 with Preview on and the bones posed", [] {
    Editor ed;
    r468a_rig(ed);
    ed.command("perf clip");
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    size_t bones = 0, targets = 0;
    ed.scene().for_each([&](GameObject &g) {
      if (g.get<Bone>()) bones++;
      const RigControl *rc = g.get<RigControl>();
      if (rc && rc->role == RigControl::IKTarget) targets++;
    });
    std::printf("    the clip: %zu tracks for %zu bones and %zu IK targets; the playhead on %g\n", clip->tracks.size(), bones, targets, ed.anim_frame_for_test());
    CHECK(clip->tracks.size() == (bones + targets) * 3 && targets == 4 && ed.anim_frame_for_test() == 0.0f);
    for (const AnimTrack &t : clip->tracks) CHECK(t.keys.size() == 3);
    ed.command("window Animation");
    r34_steps(ed, 4);
    GameObject *chest = ed.scene().find_by_name("Chest");
    const Quat q0 = chest ? chest->local().rotation : Quat();
    ed.command("perf drag ruler 0 20");
    r34_steps(ed, 2);
    const PerfDragResult &r = ed.perf_drag_result_for_test();
    const Quat q1 = chest ? chest->local().rotation : Quat();
    std::printf("    %s ok %d '%s': the playhead on %g, Preview %d; the chest turned %g\n", r.what.c_str(), (int)r.ok, r.error.c_str(), ed.anim_frame_for_test(), (int)ed.anim_preview_for_test(),
                std::fabs(q0.x * q1.x + q0.y * q1.y + q0.z * q1.z + q0.w * q1.w));
    CHECK(r.ok && ed.anim_frame_for_test() == 20.0f && ed.anim_preview_for_test() && !ed.perf_script_active_for_test());
    /* perf pick: a humanoid part by name or by the handles' short word; an unknown one, or no rig, warns and changes nothing. */
    ed.command("perf pick Left Hand");
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "LeftHand");
    ed.command("perf pick rfoot");
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "RightFoot");
    GameObject *keep = ed.active_object_for_test();
    const size_t at = r468a_log_mark();
    ed.command("perf pick wing");
    CHECK(ed.active_object_for_test() == keep && r468a_log_since(at).find("no humanoid part called") != std::string::npos);
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
    Editor bare;
    r34_open(bare);
    bare.clear_selection_for_test();
    const size_t at2 = r468a_log_mark();
    bare.command("perf pick chest");
    bare.command("perf clip");
    const std::string said = r468a_log_since(at2);
    /* (Both look for a rig above the active object, then below it, then anywhere in the scene: only a scene with none refuses.) */
    CHECK(said.find("perf pick: no rig") != std::string::npos && said.find("perf clip: no rig") != std::string::npos);
  });
  test("perf pick and perf clip find the rig below a character's root (round 468): with the root of an imported character active - its armature two levels down - a part is picked and the clip is made; with nothing active the scene's rig is used", [] {
    Editor ed;
    r34_open(ed);
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    GameObject *model = ed.scene().create("Model");
    GameObject *character = ed.scene().create("Character");
    ed.scene().set_parent(model, character);
    ed.scene().set_parent(rig, model);
    ed.mark_changed_for_test("A character above its rig");
    ed.command("select Character");
    r34_steps(ed, 2);
    ed.command("perf pick chest");
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "Chest");
    ed.command("select Character");
    const size_t at = r468a_log_mark();
    ed.command("perf clip frames 20");
    const std::string said = r468a_log_since(at);
    std::printf("    with the character's root active: %s\n", said.c_str());
    CHECK(said.find("perf clip: 17 bone(s) and 4 IK target(s) keyed at frames 0, 10 and 20") != std::string::npos && said.find("no rig") == std::string::npos);
    ed.command("perf pick chest");  // (a bone of the rig active: the Animation window's clip is the rig's)
    CHECK(ed.anim_clip_for_test() != nullptr && ed.anim_clip_for_test()->tracks.size() == 63);
    ed.clear_selection_for_test();
    ed.command("perf pick head");
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "Head");
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  /* (These two call the scene layer directly, so they read the calling thread's own tallies: a worker of an earlier test's editor
   * counting into the process-wide ones at the same moment made the exact counts flaky.) */
  test("the posing counters (round 468): turning one bone counts a skin key and a deform, with its time, for the mesh skinned to that armature and none for a mesh skinned to another", [] {
    Scene s;
    R468Skinned a = r468_skinned(s, "A", 0.0f), b = r468_skinned(s, "B", 5.0f);
    a.tube->evaluated_mesh();
    b.tube->evaluated_mesh();
    CHECK(r660_finish_skin_key_cycle(*a.tube) && r660_finish_skin_key_cycle(*b.tube));
    const PoseCounts p0 = pose_counts_this_thread();
    b.tube->evaluated_mesh();
    a.tube->evaluated_mesh();
    const PoseCounts idle = pose_counts_this_thread() - p0;
    std::printf("    nothing turned: %llu skin keys, %llu deforms, %llu evaluations\n", (unsigned long long)idle.skin_keys, (unsigned long long)idle.skin_deforms, (unsigned long long)idle.evaluations);
    /* A kept answer after the periodic check counts as skin_keys_kept without walking bones (ADR 0124). */
    CHECK(idle.skin_keys == 0 && idle.skin_keys_kept == 2 && idle.skin_deforms == 0 && idle.evaluations == 0);
    a.upper->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.6f));
    const PoseCounts p1 = pose_counts_this_thread();
    b.tube->evaluated_mesh();
    CHECK((pose_counts_this_thread() - p1).skin_deforms == 0 && (pose_counts_this_thread() - p1).evaluations == 0);  // (the other armature's mesh: untouched)
    a.tube->evaluated_mesh();
    const PoseCounts d = pose_counts_this_thread() - p1;
    std::printf("    one bone turned: %llu deform (%.3f ms, setup %.3f), %llu evaluation (%.3f ms)\n", (unsigned long long)d.skin_deforms, d.ms_skin_deforms, d.ms_skin_setup, (unsigned long long)d.evaluations, d.ms_evaluations);
    /* (What is nested in what, with half a microsecond's slack: a stat's time is kept in whole microseconds, and the
     *  difference of two such totals as doubles can be an ulp off - 5.012 - 5.000 is not 0.012 to the bit. No time is
     *  compared with a budget: ADR 0056.) */
    const double slack = 0.0005;
    CHECK(d.skin_deforms == 1 && d.evaluations == 1 && d.ms_skin_deforms > 0.0 && d.ms_evaluations + slack >= d.ms_skin_deforms && d.ms_skin_setup <= d.ms_skin_deforms + slack);
  });

  test("the posing counters (round 468): solve_constraints counts one solve a call - a move when it turned bones - and one name walk for each name it had to search", [] {
    R69Rig t;
    GameObject *target = t.s.create("Target"), *pole = t.s.create("Pole");
    target->set_world_position({0.8f, 1.2f, 0.3f});
    pole->set_world_position({0.0f, 1.0f, 2.0f});
    IKConstraint *ik = t.upper->add<IKConstraint>();
    ik->target = "Target";
    ik->pole = "Pole";
    const PoseCounts p0 = pose_counts_this_thread();
    CHECK(solve_constraints(t.s));
    const PoseCounts first = pose_counts_this_thread() - p0;
    const PoseCounts p1 = pose_counts_this_thread();
    CHECK(!solve_constraints(t.s));  // (unchanged: the inputs' key answers)
    const PoseCounts again = pose_counts_this_thread() - p1;
    std::printf("    first call: %llu solve, %llu move, %llu name walks, ik %.3f of %.3f ms; the same again: %llu solve, %llu moves, %llu walks\n", (unsigned long long)first.constraint_solves,
                (unsigned long long)first.constraint_moves, (unsigned long long)first.name_walks, first.ms_constraints_ik, first.ms_constraints, (unsigned long long)again.constraint_solves,
                (unsigned long long)again.constraint_moves, (unsigned long long)again.name_walks);
    /* (The IK part is inside the solve: half a microsecond's slack, as above - the check failed once in a hundred runs
     *  when both read the same whole microseconds and the two differences of doubles came out an ulp apart.) */
    CHECK(first.constraint_solves == 1 && first.constraint_moves == 1 && first.name_walks == 2 && first.ms_constraints + 0.0005 >= first.ms_constraints_ik);
    CHECK(again.constraint_solves == 1 && again.constraint_moves == 0 && again.name_walks == 0);  // (the ids are remembered now)
    GameObject *other = t.s.create("Other");  // another target: the remembered id's object has the wrong name - the search runs again
    other->set_world_position({0.5f, 1.0f, 0.2f});
    ik->target = "Other";
    const PoseCounts p2 = pose_counts_this_thread();
    solve_constraints(t.s);
    CHECK((pose_counts_this_thread() - p2).name_walks == 1 && (pose_counts_this_thread() - p2).constraint_solves == 1);
  });

  test("the posing counters (round 468): a Record drag counts the clip's serialisations and its time; a release counts one undo step", [] {
    Editor ed;
    r468a_rig(ed);
    ed.command("perf clip");
    ed.command("anim record on");
    ed.command("tool rotate");
    r34_steps(ed, 3);
    CHECK(ed.anim_record_for_test());
    const FrameProfile t0 = ed.frame_profile_totals();
    ed.command("perf drag gizmo rz 60 part chest frames 10");
    r34_steps(ed, 2);
    const PerfDragResult &r = ed.perf_drag_result_for_test();
    const FrameProfile t1 = ed.frame_profile_totals();
    std::printf("    ok %d '%s': %llu clip serialisations in the move frames, %llu in all; record %.3f ms; %llu undo step(s)\n", (int)r.ok, r.error.c_str(),
                (unsigned long long)(r.after.clip_serialisations - r.before.clip_serialisations), (unsigned long long)(t1.clip_serialisations - t0.clip_serialisations), t1.ms_record - t0.ms_record,
                (unsigned long long)(t1.undo_steps - t0.undo_steps));
    CHECK(r.ok && t1.clip_serialisations > t0.clip_serialisations && t1.ms_record > t0.ms_record);
    CHECK(t1.undo_steps - t0.undo_steps == 1);
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  test("benchscene avatarlikequick (round 468): builds the small stand-in - about 60 bones, 5 skinned meshes and 1 plain, about 20,000 triangles, 4 IK limbs, 9 spring chains with PhysBone settings, 4 constraints whose sources resolve, outlines, shape keys, a clip keying every bone", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarlikequick");
    Scene &s = ed.scene();
    size_t bones = 0, skinned = 0, plain = 0, tris = 0, springs = 0, physbones = 0, outlines = 0, constraints = 0, limbs = 0;
    bool sources = true, ik_ends = true;
    s.for_each([&](GameObject &g) {
      bones += g.get<Bone>() ? 1 : 0;
      springs += g.get<SpringBone>() ? 1 : 0;
      physbones += g.get<PhysBoneComponent>() ? 1 : 0;
      outlines += g.get<Outline>() ? 1 : 0;
      if (const IKConstraint *ik = g.get<IKConstraint>()) {
        limbs++;
        ik_ends = ik_ends && s.find_by_name(ik->target) && s.find_by_name(ik->pole);
      }
      if (const VRCConstraintComponent *c = g.get<VRCConstraintComponent>()) {
        constraints++;
        float w = 0.0f;
        for (const VRCConstraintComponent::Source &src : c->sources) sources = sources && s.find_by_name(src.transform) != nullptr, w += src.weight;
        sources = sources && std::fabs(w - 1.0f) < 1e-5f && c->kind == 2;
      }
      const MeshFilter *mf = g.get<MeshFilter>();
      if (!mf || !mf->mesh || !g.parent || g.parent->name != "AvatarLike") return;
      (g.get<SkinModifier>() ? skinned : plain)++;
      for (size_t f = 0; f < mf->mesh->face_count(); f++) tris += mf->mesh->face_size(f) - 2;
    });
    const GameObject *head = s.find_by_name("HeadMesh"), *torso = s.find_by_name("TorsoMesh");
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    std::printf("    %zu bones, %zu skinned + %zu plain meshes, %zu triangles, %zu IK limbs, %zu spring chains (%zu PhysBones), %zu constraints, %zu outlines; the clip has %zu tracks\n", bones, skinned, plain, tris, limbs,
                springs, physbones, constraints, outlines, clip ? clip->tracks.size() : (size_t)0);
    CHECK(bones >= 55 && bones <= 70 && skinned == 5 && plain == 1 && tris >= 18000 && tris <= 22000);
    CHECK(limbs == 4 && ik_ends && springs == 9 && physbones == 9 && constraints == 4 && sources && outlines >= 4);
    CHECK(head && torso && head->get<MeshFilter>()->mesh->shape_keys.size() == 8 && torso->get<MeshFilter>()->mesh->shape_keys.size() == 2);
    CHECK(clip && clip->tracks.size() == (bones + 4) * 3);
    CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "AvatarLike");
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  test("benchscene avatarlikequick (round 468): turning the chest moves vertices of the torso mesh and none of the plain prop; at rest the constraints move nothing; two builds give the same scene text", [] {
    std::string text[2];
    for (int round = 0; round < 2; round++) {
      Editor ed;
      ed.init_headless(1200, 900);
      ed.command("benchscene avatarlikequick");
      Scene &s = ed.scene();
      text[round] = save_scene_text(s);
      if (round == 0) {
        CHECK(!solve_constraints(s));  // (the twist bones already stand where their sources put them)
        GameObject *torso = s.find_by_name("TorsoMesh"), *prop = s.find_by_name("PropMesh"), *chest = s.find_by_name("Chest");
        CHECK(torso && prop && chest);
        if (!torso || !prop || !chest) return;
        const std::vector<Vec3> t0 = torso->evaluated_mesh()->positions, p0 = prop->evaluated_mesh()->positions;
        chest->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
        const std::vector<Vec3> t1 = torso->evaluated_mesh()->positions, p1 = prop->evaluated_mesh()->positions;
        size_t moved = 0, prop_moved = 0;
        for (size_t v = 0; v < t0.size() && v < t1.size(); v++) moved += length(t1[v] - t0[v]) > 1e-4f ? 1 : 0;
        for (size_t v = 0; v < p0.size() && v < p1.size(); v++) prop_moved += length(p1[v] - p0[v]) > 1e-6f ? 1 : 0;
        std::printf("    the chest turned: %zu of %zu torso vertices moved, %zu of %zu prop vertices\n", moved, t0.size(), prop_moved, p0.size());
        CHECK(moved > 100 && prop_moved == 0 && t0.size() == t1.size());
      }
      std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
    }
    CHECK(!text[0].empty() && text[0] == text[1]);
  });

  test("benchscene avatarlikequick (round 468): the humanoid parts are found by perf pick and Puppet Posing's handle drags, with AutoPosing on", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarlikequick");
    GameObject *rig = ed.scene().find_by_name("AvatarRig");
    CHECK(rig && humanoid::map(ed.scene(), *rig).valid() && humanoid::map(ed.scene(), *rig).part[humanoid::Chest]);
    const std::pair<const char *, const char *> picks[] = {{"lhand", "LeftHand"}, {"rhand", "RightHand"}, {"lfoot", "LeftFoot"}, {"rfoot", "RightFoot"}, {"head", "Head"}, {"hips", "Hips"}, {"chest", "Chest"}};
    for (const auto &p : picks) {
      ed.command(std::string("perf pick ") + p.first);
      CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == p.second);
    }
    /* Every part the rig analysis can name resolves (the real avatar's arms do not: the stand-in must pass what it fails). A shoulder and toes are
     * not in create_rig's preset (and the quick avatar has no toes). */
    const humanoid::Map hm = rig ? humanoid::map(ed.scene(), *rig) : humanoid::Map();
    int resolved = 0;
    for (int p = 0; p < humanoid::kParts; p++) {
      if (p == humanoid::LShoulder || p == humanoid::RShoulder || p == humanoid::LToes || p == humanoid::RToes) continue;
      ed.command(std::string("perf pick ") + humanoid::kPartNames[p]);
      resolved += hm.part[p] && ed.active_object_for_test() == hm.part[p] ? 1 : 0;
    }
    CHECK(resolved == humanoid::kParts - 4);
    ed.command("select AvatarLike");
    ed.command("assist on physics");
    ed.command("autopose on");
    for (int i = 0; i < 4; i++) ed.step_frame_headless();
    for (const char *handle : {"lhand", "rhand", "lfoot", "rfoot", "head", "hips"}) {
      ed.command(std::string("perf drag puppet ") + handle + " 6 8 frames 3");
      const PerfDragResult &r = ed.perf_drag_result_for_test();
      std::printf("    puppet %s: ok %d %s\n", handle, (int)r.ok, r.error.c_str());
      CHECK(r.ok);
    }
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  test("benchscene avatarworldquick (round 468): the world's 600 parts and the avatar standing in it", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarworldquick");
    size_t parts = 0;
    ed.scene().for_each([&](GameObject &g) { parts += g.name.rfind("Part ", 0) == 0 ? 1 : 0; });
    const GameObject *avatar = ed.scene().find_by_name("AvatarLike");
    CHECK(parts == 600 && ed.scene().find_by_name("WorldLike") && ed.scene().find_by_name("Light 69"));
    CHECK(avatar && avatar->world_position().z < -10.0f && ed.scene().find_by_name("AvatarRig") && ed.scene().find_by_name("TorsoMesh"));
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  test("perf frames (round 468): logs the posing parts and counts of the frames it stepped, on two lines after its own", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarlikequick");
    ed.command("anim play");
    std::vector<LogEntry> skipped;
    const size_t at = Log::fetch(0, skipped);
    ed.command("perf frames 6");
    ed.command("anim stop");
    const std::string said = r468a_log_since(at);
    std::printf("%s", said.c_str());
    CHECK(said.find("perf frames: 6 frame(s)") != std::string::npos && said.find("perf frames parts ms (a frame's mean; nested, not to add up): ") != std::string::npos);
    CHECK(said.find("perf frames counts (a frame's mean): ") != std::string::npos && said.find("clip applies") != std::string::npos);
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  /* ---- Round 468, the test engineer's additions (from the acceptance criteria, not from the code) ---- */
  /* Everything the avatar stand-in must hold, read off a built scene. */
  struct R468tAvatar {
    size_t bones = 0, skinned = 0, plain = 0, tris = 0, springs = 0, limbs = 0, constraints = 0, outlines = 0, shape_keys = 0;
    bool ik_ends = true, sources = true, skins_resolve = true;
  };
  auto r468t_read = [](Scene &s) {
    R468tAvatar a;
    s.for_each([&](GameObject &g) {
      a.bones += g.get<Bone>() ? 1 : 0;
      a.springs += g.get<SpringBone>() ? 1 : 0;
      a.outlines += g.get<Outline>() ? 1 : 0;
      if (const IKConstraint *ik = g.get<IKConstraint>()) {
        a.limbs++;
        a.ik_ends = a.ik_ends && s.find_by_name(ik->target) && s.find_by_name(ik->pole);
      }
      if (const VRCConstraintComponent *c = g.get<VRCConstraintComponent>()) {
        a.constraints++;
        a.sources = a.sources && !c->sources.empty();
        for (const VRCConstraintComponent::Source &src : c->sources) a.sources = a.sources && s.find_by_name(src.transform) != nullptr;
      }
      const MeshFilter *mf = g.get<MeshFilter>();
      if (!mf || !mf->mesh || !g.parent || g.parent->name != "AvatarLike") return;
      if (const SkinModifier *sk = g.get<SkinModifier>()) {
        a.skinned++;
        a.skins_resolve = a.skins_resolve && s.find_by_name(sk->object) != nullptr;
      }
      else a.plain++;
      a.shape_keys += mf->mesh->shape_keys.size();
      for (size_t f = 0; f < mf->mesh->face_count(); f++) a.tris += mf->mesh->face_size(f) - 2;
    });
    return a;
  };

  test("benchscene avatarlike (round 468): 270 to 300 bones, 15 skinned meshes and 1 plain, 133,000 to 147,000 triangles, 4 IK limbs whose targets and poles exist, 60 spring chains or more, 28 VRChat constraints whose sources all resolve, outlines, shape keys, a clip with a track for every bone", [r468t_read] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarlike");
    const R468tAvatar a = r468t_read(ed.scene());
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    std::printf("    %zu bones, %zu skinned + %zu plain, %zu triangles, %zu IK limbs, %zu spring chains, %zu constraints, %zu outlines, %zu shape keys; clip %zu tracks\n", a.bones, a.skinned, a.plain, a.tris, a.limbs,
                a.springs, a.constraints, a.outlines, a.shape_keys, clip ? clip->tracks.size() : (size_t)0);
    CHECK(a.bones >= 270 && a.bones <= 300 && a.skinned == 15 && a.plain == 1 && a.tris >= 133000 && a.tris <= 147000);
    CHECK(a.limbs == 4 && a.ik_ends && a.springs >= 60 && a.constraints == 28 && a.sources && a.skins_resolve && a.outlines > 0 && a.shape_keys >= 60);
    /* a track for every bone: each Bone has a Rotation track in the clip (a path ends in its name) */
    CHECK(clip != nullptr);
    if (clip) {
      size_t keyed = 0, bones = 0;
      ed.scene().for_each([&](GameObject &g) {
        if (!g.get<Bone>()) return;
        bones++;
        for (const AnimTrack &t : clip->tracks)
          if (t.property == "Rotation" && !t.keys.empty() && t.path.size() >= g.name.size() && t.path.compare(t.path.size() - g.name.size(), g.name.size(), g.name) == 0) {
            keyed++;
            break;
          }
      });
      CHECK(keyed == bones);
    }
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  test("benchscene avatarlikequick (round 468): turning an upper arm moves vertices of exactly the meshes skinned to it or to what it carries, and none of the plain prop", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarlikequick");
    Scene &s = ed.scene();
    GameObject *arm = s.find_by_name("LeftUpperArm");
    CHECK(arm != nullptr);
    if (!arm) return;
    std::set<std::string> carried;  // the bone and everything under it
    std::function<void(GameObject *)> walk = [&](GameObject *g) {
      carried.insert(g->name);
      for (GameObject *c : g->children) walk(c);
    };
    walk(arm);
    struct Row {
      GameObject *g;
      bool weighted;
      std::vector<Vec3> before;
    };
    std::vector<Row> rows;
    s.for_each([&](GameObject &g) {
      const MeshFilter *mf = g.get<MeshFilter>();
      if (!mf || !mf->mesh || !g.parent || g.parent->name != "AvatarLike") return;
      Row r{&g, false, g.evaluated_mesh()->positions};
      for (const VertexGroup &vg : mf->mesh->vertex_groups)
        if (carried.count(vg.name))
          for (float w : vg.weights) r.weighted = r.weighted || w > 0.0f;
      rows.push_back(std::move(r));
    });
    arm->set_local_rotation(arm->local().rotation * Quat::axis_angle({0, 0, 1}, 0.7f));
    int moved_meshes = 0, wrong = 0;
    for (Row &r : rows) {
      const std::vector<Vec3> after = r.g->evaluated_mesh()->positions;
      size_t moved = 0;
      for (size_t v = 0; v < after.size() && v < r.before.size(); v++) moved += length(after[v] - r.before[v]) > 1e-5f ? 1 : 0;
      std::printf("    %s: weighted %d, %zu of %zu vertices moved\n", r.g->name.c_str(), (int)r.weighted, moved, after.size());
      moved_meshes += moved > 0 ? 1 : 0;
      wrong += (moved > 0) != r.weighted ? 1 : 0;
    }
    CHECK(moved_meshes >= 1 && wrong == 0);
  });

  test("benchscene avatarworld (round 468): worldlike's 600 parts and its lights with the full avatar standing in it", [r468t_read] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarworld");
    size_t parts = 0;
    ed.scene().for_each([&](GameObject &g) { parts += g.name.rfind("Part ", 0) == 0 ? 1 : 0; });
    const R468tAvatar a = r468t_read(ed.scene());
    CHECK(parts == 600 && a.skinned == 15 && a.bones >= 270 && ed.scene().find_by_name("WorldLike") != nullptr);
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  test("benchscene avatarlikequick twice, over an object already called AvatarLike or Humanoid, and undone (round 468): one avatar each time, every name resolving; undo takes the avatar away and redo brings it back", [r468t_read] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("rig humanoid");  // a rig named Humanoid and (below) an object named AvatarLike are in the scene first
    ed.scene().create("AvatarLike");
    ed.mark_changed_for_test("R468t before");
    ed.command("benchscene avatarlikequick");
    auto roots = [&] {
      int n = 0;
      ed.scene().for_each([&](GameObject &g) { n += g.name == "AvatarLike" ? 1 : 0; });
      return n;
    };
    const R468tAvatar one = r468t_read(ed.scene());
    CHECK(roots() == 1 && one.skinned == 5 && one.skins_resolve && one.sources && one.ik_ends);
    ed.command("benchscene avatarlikequick");  // again, in the same editor: replaces, never doubles
    const R468tAvatar two = r468t_read(ed.scene());
    CHECK(roots() == 1 && two.bones == one.bones && two.skinned == 5 && two.skins_resolve && two.sources && two.ik_ends && two.constraints == one.constraints);
    /* A bench scene starts a new scene (as worldlike does): what stood there - the Humanoid and the first AvatarLike - is gone, and the
     * undo history begins at the build. Undo takes the avatar away (the starter scene), redo brings the same one back. */
    CHECK(ed.scene().find_by_name("Humanoid") == nullptr);
    ed.command("undo");
    ed.step_frame_headless();
    const R468tAvatar back = r468t_read(ed.scene());
    CHECK(roots() == 0 && back.bones == 0 && back.skinned == 0);
    ed.command("redo");
    ed.step_frame_headless();
    const R468tAvatar again = r468t_read(ed.scene());
    CHECK(roots() == 1 && again.skinned == 5 && again.bones == one.bones && again.skins_resolve && again.sources && again.ik_ends);
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  test("perf clip twice and perf pick spellings (round 468): a second perf clip leaves one clip with a track for every bone and target; part names are found in any case, with spaces, underscores or dashes", [] {
    Editor ed;
    r468a_rig(ed);
    ed.command("perf clip");
    const size_t tracks = ed.anim_clip_for_test() ? ed.anim_clip_for_test()->tracks.size() : 0;
    ed.command("perf clip");
    CHECK(ed.anim_clip_for_test() != nullptr && ed.anim_clip_for_test()->tracks.size() == tracks && tracks == 63);
    for (const char *spelling : {"LEFTHAND", "left hand", "Left_Hand", "left-hand", "  Left   Hand ", "lHand", "LHAND"}) {
      ed.command("select Chest");
      ed.command(std::string("perf pick ") + spelling);
      CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "LeftHand");
    }
    for (const char *unknown : {"", "lefthandd", "42", "left"}) {
      ed.command("select Chest");
      ed.command(std::string("perf pick ") + unknown);
      CHECK(ed.active_object_for_test() && ed.active_object_for_test()->name == "Chest");
    }
    std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
  });

  test("moves in place counted (round 468; round 470: split in place): a smooth-by-angle mesh whose bend crosses its angle is moved in place too - the corners that left their render vertex counted, no refusal, no whole build; a move that keeps the split counts an in-place move and no split", [] {
    auto make = [] {
      MeshPtr g = primitives::grid(4.0f, 12, 12);
      g->smooth = true;
      g->smooth_angle = 30.0f;
      return g;
    };
    {
      MeshPtr m = make();
      (void)m->render_mesh();
      m->positions[m->positions.size() / 2].y += 0.003f;  // (a hair: every corner of a vertex still shares a normal)
      m->touch();
      const MeshCounts c0 = mesh_counts();
      (void)m->render_mesh();
      const MeshCounts d = mesh_counts() - c0;
      std::printf("    a hair's move: %llu in place, %llu refused, %llu for a split, %llu built whole\n", (unsigned long long)d.in_place, (unsigned long long)d.in_place_refused,
                  (unsigned long long)d.in_place_split, (unsigned long long)d.full_builds);
      CHECK(d.in_place >= 1 && d.in_place_refused == 0 && d.in_place_split == 0 && d.full_builds == 0);
    }
    {
      MeshPtr m = make();
      (void)m->render_mesh();
      m->positions[m->positions.size() / 2].y += 1.5f;  // (a spike: the faces around it now meet at far more than 30 degrees)
      m->touch();
      const MeshCounts c0 = mesh_counts();
      const RenderMesh &rm = m->render_mesh();
      const MeshCounts d = mesh_counts() - c0;
      std::printf("    a spike: %llu in place, %llu refused, %llu corner(s) split in place, %llu built whole\n", (unsigned long long)d.in_place, (unsigned long long)d.in_place_refused,
                  (unsigned long long)d.in_place_split, (unsigned long long)d.full_builds);
      CHECK(d.in_place >= 1 && d.in_place_split >= 1 && d.in_place_refused == 0 && d.full_builds == 0);  // (round 470: until then a refusal and a whole build)
      CHECK(rm.positions.size() > m->positions.size());  // (the spike's vertex was split, in place)
    }
  });

  /* Found by the stress section `posing` (the libraries build, the card's rows): the body model AutoPosing keeps is keyed
   * by value, an undo swaps the scene for a copy with the same values, and the next Puppet drag's solver walked the kept
   * model's bones - objects of the swapped-out scene, freed by the edit in between. Access violation in body::hips_of. */
  test("a Puppet drag after an undo and another edit (round 468): the body model kept for AutoPosing points at the bones of the scene now open - not at the scene the undo swapped out - and the hand follows the handle again", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    const std::string name = create_rig(ed.scene(), false, Vec3(0.0f))->name;
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + name);
    ed.command("autopose on");
    ed.command("focus");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    ed.command("perf drag puppet lhand 24 36 frames 4");
    ed.step_frame_headless();
    CHECK(ed.perf_drag_result_for_test().ok && ed.autopose_body_for_test().valid() && ed.autopose_body_builds_for_test() == 1);
    const body::Body before = ed.autopose_body_for_test();
    ed.command("undo");  // (the scene is a copy now: the same bones, other objects)
    ed.step_frame_headless();
    ed.command("create Cube");  // (an edit: the redo stack lets the swapped-out scene go)
    ed.mark_changed_for_test("A cube");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.command("select " + name);
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    CHECK(hand != nullptr);
    if (!hand) return;
    const Vec3 h0 = hand->world_position();
    ed.command("perf drag puppet lhand 24 36 frames 4");
    ed.step_frame_headless();
    std::set<const GameObject *> here;  // (addresses only: a stale pointer is never read)
    ed.scene().for_each([&](GameObject &g) { here.insert(&g); });
    const body::Body &kept = ed.autopose_body_for_test();
    size_t elsewhere = 0;
    for (const body::BoneMass &bm : kept.bones) elsewhere += here.count(bm.object) ? 0 : 1;
    std::printf("    the kept body: %zu bones, %zu of them not in the open scene, its root %s; the hand moved %.1f cm; mass %.2f kg (before the undo %.2f)\n", kept.bones.size(), elsewhere,
                here.count(kept.root) ? "in it" : "NOT in it", length(hand->world_position() - h0) * 100.0f, kept.mass, before.mass);
    CHECK(kept.valid() && here.count(kept.root) == 1 && elsewhere == 0);
    CHECK(kept.bones.size() == before.bones.size() && kept.mass == before.mass && ed.autopose_body_builds_for_test() == 1);  // (the same body, pointed again: weighed once)
    CHECK(ed.perf_drag_result_for_test().ok && length(hand->world_position() - h0) > 0.02f);
  });

  test("the Centre of Mass after an undo and another edit (round 468): its body is read every frame - its armature and bones are the open scene's objects, not those of the scene the undo swapped out", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    const std::string name = create_rig(ed.scene(), false, Vec3(0.0f))->name;
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + name);
    ed.command("anim new R468Com");
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    clip->track("", "Position", 1).set_key(0.0f, 0.0f, AnimLinear);
    clip->track("", "Position", 1).set_key(10.0f, 0.2f, AnimLinear);
    clip->touch();
    ed.command("body show on");
    for (int i = 0; i < 4; i++) ed.step_frame_headless();
    CHECK(ed.body_view_body_for_test().valid() && ed.body_builds_for_test() == 1);
    /* Undo steps that change nothing the body is keyed on and leave the rig active (another object made active would
     * drop the body: the Animation window follows the selection). */
    ed.mark_changed_for_test("A step");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.command("undo");  // (the scene is a copy now: the same bones, other objects)
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.mark_changed_for_test("Another step");  // (an edit: the redo stack lets the swapped-out scene go)
    for (int i = 0; i < 4; i++) ed.step_frame_headless();
    std::set<const GameObject *> here;  // (addresses only: a stale pointer is never read)
    ed.scene().for_each([&](GameObject &g) { here.insert(&g); });
    const body::Body &kept = ed.body_view_body_for_test();
    size_t elsewhere = 0;
    for (const body::BoneMass &bm : kept.bones) elsewhere += here.count(bm.object) ? 0 : 1;
    std::printf("    the Centre of Mass's body: %zu bones, %zu of them not in the open scene, its root %s; built %zu time(s)\n", kept.bones.size(), elsewhere, here.count(kept.root) ? "in it" : "NOT in it",
                ed.body_builds_for_test());
    CHECK(kept.valid() && here.count(kept.root) == 1 && elsewhere == 0);
    CHECK(ed.body_builds_for_test() == 1);  // (the body kept through the undo and pointed again - a rebuild would pass the check above without the fix)
    std::remove(resolve_asset_path("Assets/Animations/R468Com.anim").c_str());
  });
}


/* ---------------------------------------------------------------- round 469 (task 0445): a skin deformed once, only when its own bones moved */
/* A character: Char > Rig (Armature) > Hip > Spine > Head, Spine > Arm, Hip > Tail; the meshes beside the rig under Char.
 * Body (Hip + Spine weights, y 0..2), Hair (Head only, y 2..3), Glove (Arm only, near the arm's end); Tail binds nothing.
 * `character` false: no Char - the rig and the meshes at the scene's root (the skin works in world space then). */
struct R469Char {
  GameObject *chr = nullptr, *rig = nullptr, *hip = nullptr, *spine = nullptr, *head = nullptr, *arm = nullptr, *tail = nullptr;
  GameObject *body = nullptr, *hair = nullptr, *glove = nullptr;
};
static MeshPtr r469_tube(float x, float y0, float y1, int rings, const std::vector<std::string> &names, const std::function<float(size_t, float)> &weight, bool normals) {
  auto m = std::make_shared<Mesh>();
  const int seg = 12;
  for (int r = 0; r < rings; r++)
    for (int k = 0; k < seg; k++) {
      const float a = k * 2.0f * kPi / seg, y = y0 + (y1 - y0) * (float)r / (float)(rings - 1);
      m->add_vert({x + 0.2f * std::cos(a), y, 0.2f * std::sin(a)});
    }
  for (int r = 0; r + 1 < rings; r++)
    for (int k = 0; k < seg; k++) {
      const uint32_t a = (uint32_t)(r * seg + k), b = (uint32_t)(r * seg + (k + 1) % seg);
      m->add_face({a, a + seg, b + seg, b});
    }
  for (size_t gi = 0; gi < names.size(); gi++) {
    VertexGroup g{names[gi], {}};
    for (const Vec3 &p : m->positions) g.weights.push_back(weight(gi, p.y));
    m->vertex_groups.push_back(g);
  }
  if (normals)
    for (const Vec3 &p : m->positions) m->custom_normals.push_back(normalize(Vec3(p.x - x, 0.3f, p.z)));
  m->touch();
  return m;
}
static GameObject *r469_bone(Scene &s, const std::string &name, GameObject *parent, Vec3 at) {
  GameObject *g = s.create(name, parent);
  g->set_local_position(at);
  g->add<Bone>()->rest_position = at;
  return g;
}
static GameObject *r469_skinned(Scene &s, const std::string &name, GameObject *parent, MeshPtr m, const std::string &rig) {
  GameObject *g = s.create(name, parent);
  g->add<MeshFilter>()->mesh = m;
  g->add<SkinModifier>()->object = rig;
  return g;
}
static R469Char r469_build(Scene &s, bool character, bool normals = false) {
  R469Char c;
  c.chr = character ? s.create("Char") : nullptr;
  c.rig = s.create("Rig", c.chr);
  c.rig->add<Armature>();
  c.hip = r469_bone(s, "Hip", c.rig, {0, 0, 0});
  c.spine = r469_bone(s, "Spine", c.hip, {0, 1, 0});
  c.head = r469_bone(s, "Head", c.spine, {0, 1, 0});
  c.arm = r469_bone(s, "Arm", c.spine, {0.5f, 0, 0});
  c.tail = r469_bone(s, "Tail", c.hip, {-0.5f, 0, 0});
  auto blend = [](size_t gi, float y) {
    const float t = std::max(0.0f, std::min(1.0f, (y - 0.9f) / 0.2f));
    return gi == 0 ? 1.0f - t : t;
  };
  c.body = r469_skinned(s, "Body", c.chr, r469_tube(0, 0, 2, 21, {"Hip", "Spine"}, blend, normals), "Rig");
  c.hair = r469_skinned(s, "Hair", c.chr, r469_tube(0, 2, 3, 11, {"Head"}, [](size_t, float) { return 1.0f; }, normals), "Rig");
  c.glove = r469_skinned(s, "Glove", c.chr, r469_tube(0.6f, 0.8f, 1.2f, 6, {"Arm"}, [](size_t, float) { return 1.0f; }, normals), "Rig");
  return c;
}

static bool r469_mesh_bits(const Mesh &a, const Mesh &b) {
  return a.positions.size() == b.positions.size() && a.custom_normals.size() == b.custom_normals.size() &&
         (a.positions.empty() || std::memcmp(a.positions.data(), b.positions.data(), a.positions.size() * sizeof(Vec3)) == 0) &&
         (a.custom_normals.empty() || std::memcmp(a.custom_normals.data(), b.custom_normals.data(), a.custom_normals.size() * sizeof(Vec3)) == 0);
}
static float r469_max_diff(const Mesh &a, const Mesh &b) {
  if (a.positions.size() != b.positions.size()) return 1e30f;
  float d = 0.0f;
  for (size_t i = 0; i < a.positions.size(); i++) d = std::max(d, length(a.positions[i] - b.positions[i]));
  return d;
}

/* The skin as it was before round 469 (git show HEAD:src/scene/skin.cpp, SkinModifier::modify): world matrices of every
 * bone, a scan of all vertex groups for each vertex. The second implementation the new deform is compared with. */
namespace {
struct R469Dual {
  Quat r{0, 0, 0, 0}, d{0, 0, 0, 0};
};
bool r469_finite3(Vec3 v) { return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z); }
R469Dual r469_to_dual(const Mat4 &m) {
  R469Dual q;
  const Vec3 x = normalize(m.column(0)), y = normalize(m.column(1)), z = normalize(m.column(2));
  q.r = normalize(quat_from_axes(x, y, z));
  const Vec3 t = m.translation();
  const Quat tq(t.x, t.y, t.z, 0.0f);
  const Quat d = tq * q.r;
  q.d = {d.x * 0.5f, d.y * 0.5f, d.z * 0.5f, d.w * 0.5f};
  return q;
}
bool r469_rigid(const Mat4 &m) {
  const Vec3 c[3] = {m.column(0), m.column(1), m.column(2)};
  for (int k = 0; k < 3; k++)
    if (std::fabs(length(c[k]) - 1.0f) > 1e-3f || std::fabs(dot(c[k], c[(k + 1) % 3])) > 1e-3f) return false;
  return dot(cross(c[0], c[1]), c[2]) > 0.0f;
}
}  // namespace

static void r469_reference_modify(Mesh &m, const GameObject &owner, const GameObject &root, int max_influences) {
  if (m.vertex_groups.empty() || !m.groups_fit()) return;
  const Armature &arm = *root.get<Armature>();
  if (arm.rest_position) return;
  std::vector<ArmatureBone> bones;
  armature_bones(root, bones);
  if (bones.empty()) return;
  const Mat4 ow = owner.world_matrix(), owner_inv = ow.inverse(), base = armature_base(root);
  std::unordered_map<std::string, int> by_name;
  std::vector<Mat4> rest_inv(bones.size());
  for (size_t i = 0; i < bones.size(); i++) {
    const Mat4 rw = base * bones[i].rest;
    const float det = dot(cross(rw.column(0), rw.column(1)), rw.column(2));
    rest_inv[i] = rw.inverse();
    if (bones[i].bone->deform && std::fabs(det) > 1e-12f && finite_bits(det)) by_name.emplace(bones[i].object->name, (int)i);
  }
  std::vector<int> group_bone(m.vertex_groups.size(), -1);
  bool any = false;
  for (size_t gi = 0; gi < m.vertex_groups.size(); gi++) {
    auto it = by_name.find(m.vertex_groups[gi].name);
    if (it != by_name.end()) group_bone[gi] = it->second, any = true;
  }
  if (!any) return;
  std::vector<Mat4> mats(bones.size());
  std::vector<R469Dual> duals(bones.size());
  std::vector<uint8_t> is_rigid(bones.size());
  for (size_t i = 0; i < bones.size(); i++) {
    mats[i] = bones[i].world * rest_inv[i];
    is_rigid[i] = r469_rigid(mats[i]);
    duals[i] = r469_to_dual(mats[i]);
  }
  const int kmax = std::max(1, std::min(max_influences, 8));
  const bool dq = arm.deform == 1;
  const bool has_cn = m.custom_normals_fit();
  for (size_t v = 0; v < m.vert_count(); v++) {
    int idx[8];
    float wt[8];
    int n = 0;
    for (size_t gi = 0; gi < group_bone.size(); gi++) {
      if (group_bone[gi] < 0) continue;
      const float w = m.vertex_groups[gi].weights[v];
      if (!(w > 0.0f) || !finite_bits(w)) continue;
      if (n < kmax) {
        idx[n] = group_bone[gi], wt[n] = w, n++;
        continue;
      }
      int low = 0;
      for (int k = 1; k < n; k++)
        if (wt[k] < wt[low]) low = k;
      if (w > wt[low]) idx[low] = group_bone[gi], wt[low] = w;
    }
    float sum = 0.0f;
    for (int k = 0; k < n; k++) sum += wt[k];
    if (!(sum > 0.0f)) continue;
    Vec3 &p = m.positions[v];
    const Vec3 rest = ow.point(p);
    bool all_rigid = dq;
    for (int k = 0; k < n && all_rigid; k++) all_rigid = is_rigid[(size_t)idx[k]] != 0;
    Vec3 out(0.0f);
    Quat turn(0, 0, 0, 1);
    if (all_rigid) {
      const R469Dual &q0 = duals[(size_t)idx[0]];
      Quat r(0, 0, 0, 0), d(0, 0, 0, 0);
      for (int k = 0; k < n; k++) {
        const R469Dual &q = duals[(size_t)idx[k]];
        float w = wt[k] / sum;
        if (q.r.x * q0.r.x + q.r.y * q0.r.y + q.r.z * q0.r.z + q.r.w * q0.r.w < 0.0f) w = -w;
        r = {r.x + q.r.x * w, r.y + q.r.y * w, r.z + q.r.z * w, r.w + q.r.w * w};
        d = {d.x + q.d.x * w, d.y + q.d.y * w, d.z + q.d.z * w, d.w + q.d.w * w};
      }
      const float len = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
      if (!(len > 1e-8f)) continue;
      r = {r.x / len, r.y / len, r.z / len, r.w / len};
      d = {d.x / len, d.y / len, d.z / len, d.w / len};
      const Quat t = d * r.conjugate();
      out = r.rotate(rest) + Vec3(t.x, t.y, t.z) * 2.0f;
      turn = r;
    }
    else
      for (int k = 0; k < n; k++) out += mats[(size_t)idx[k]].point(rest) * (wt[k] / sum);
    out = owner_inv.point(out);
    if (r469_finite3(out)) p = out;
    if (!has_cn) continue;
    const Vec3 nw = ow.dir(m.custom_normals[v]);
    Vec3 on(0.0f);
    if (all_rigid) on = turn.rotate(nw);
    else
      for (int k = 0; k < n; k++) on += mats[(size_t)idx[k]].dir(nw) * (wt[k] / sum);
    on = owner_inv.dir(on);
    const float nlen = length(on);
    if (finite_bits(nlen) && nlen > 1e-12f) m.custom_normals[v] = on / nlen;
  }
}

/* What the mesh object shows today for its first Skin: the reference deform of a copy of its base, limited by the Skin's
 * vertex group the way run_modifier limits a deform-only modifier. */
static Mesh r469_expected(const GameObject &g) {
  const MeshFilter *mf = g.mesh_filter();
  const SkinModifier *skin = g.get<SkinModifier>();
  Mesh m = *mf->mesh;
  const GameObject *root = skin_armature_of(g, skin->object);
  if (!root || !root->get<Armature>()) return m;
  const std::vector<Vec3> before = m.positions;
  r469_reference_modify(m, g, *root, skin->max_influences);
  const int gi = skin->vertex_group.empty() ? -1 : m.find_group(skin->vertex_group);
  if (gi >= 0 && m.vertex_groups[(size_t)gi].weights.size() == m.vert_count()) {
    const std::vector<float> &w = m.vertex_groups[(size_t)gi].weights;
    for (size_t i = 0; i < before.size(); i++) {
      float k = finite_bits(w[i]) ? std::max(0.0f, std::min(w[i], 1.0f)) : 0.0f;
      if (skin->invert_group) k = 1.0f - k;
      m.positions[i] = k == 0.0f ? before[i] : before[i] + (m.positions[i] - before[i]) * k;
    }
  }
  return m;
}
/* (Not to the bit: the release build is /fp:fast, which compiles this file's copy of the old loop and skin.cpp's with different
 * contraction and order - a few ulps (1e-6) of noise, measured. The bit-for-bit pins are between two uses of the new code: the
 * character at the origin and far away, a pose kept and recomputed. `tolerance` 0 means that noise floor.) */
static bool r469_agrees(const GameObject &g, const char *what, float tolerance = 0.0f) {
  const Mesh *got = g.evaluated_mesh();
  const Mesh want = r469_expected(g);
  if (tolerance == 0.0f) tolerance = 4e-6f;
  bool ok = got && r469_max_diff(*got, want) <= tolerance && got->custom_normals.size() == want.custom_normals.size();
  for (size_t i = 0; got && ok && i < want.custom_normals.size(); i++) ok = length(got->custom_normals[i] - want.custom_normals[i]) <= tolerance;
  if (!ok) std::printf("    %s: %s does not equal the reference (largest difference %g)\n", what, g.name.c_str(), got ? r469_max_diff(*got, want) : -1.0f);
  return ok;
}
static void r469_pose(const R469Char &c) {
  c.hip->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.15f));
  c.spine->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.4f));
  c.head->set_local_rotation(Quat::axis_angle({0, 1, 0}, 0.5f));
  c.arm->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.7f));
}
static uint64_t r469_stale_base = 0;  // (the stale count when the running test began: this thread's tally runs on across tests)
static PoseCounts r469_since(const PoseCounts &p) { return pose_counts_this_thread() - p; }
static void r469_all(const R469Char &c) {
  c.body->evaluated_mesh();
  c.hair->evaluated_mesh();
  c.glove->evaluated_mesh();
}

static void tests_round469() {
  test("an untouched skinned character costs nothing (round 469): after a settled frame, asking again - and again after a prop outside it moved, or another character was posed - walks no key and deforms nothing", [] {
    r469_stale_base = pose_counts_this_thread().skin_keys_stale;
    Scene s;
    const R469Char c = r469_build(s, true);
    R468Skinned other = r468_skinned(s, "B", 8.0f);
    GameObject *prop = s.create("Prop");
    r469_pose(c);
    r469_all(c);
    other.tube->evaluated_mesh();
    CHECK(r660_finish_skin_key_cycle(*c.body) && r660_finish_skin_key_cycle(*c.hair) && r660_finish_skin_key_cycle(*c.glove));
    PoseCounts p0 = pose_counts_this_thread();
    uint64_t keys[3];
    for (GameObject *g : {c.body, c.hair, c.glove}) g->evaluated_mesh(), g->evaluated_keys(keys);
    PoseCounts d = r469_since(p0);
    std::printf("    settled: %llu keys walked, %llu kept, %llu deforms, %llu evaluations\n", (unsigned long long)d.skin_keys, (unsigned long long)d.skin_keys_kept, (unsigned long long)d.skin_deforms, (unsigned long long)d.evaluations);
    CHECK(d.skin_keys == 0 && d.skin_deforms == 0 && d.evaluations == 0 && d.skin_keys_kept > 0 && d.skin_bindings == 0);
    prop->set_local_position({3, 4, 5});  // (outside the character)
    p0 = pose_counts_this_thread();
    r469_all(c);
    d = r469_since(p0);
    CHECK(d.skin_keys == 0 && d.skin_deforms == 0 && d.evaluations == 0);
    other.upper->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.9f));  // (another character posed)
    other.tube->evaluated_mesh();
    p0 = pose_counts_this_thread();
    r469_all(c);
    d = r469_since(p0);
    std::printf("    after another character was posed: %llu keys walked, %llu deforms\n", (unsigned long long)d.skin_keys, (unsigned long long)d.skin_deforms);
    CHECK(d.skin_keys == 0 && d.skin_deforms == 0 && d.evaluations == 0);
    CHECK(r469_agrees(*c.body, "untouched") && r469_agrees(*c.hair, "untouched") && r469_agrees(*c.glove, "untouched"));
    CHECK(pose_counts_this_thread().skin_keys_stale == r469_stale_base);
  });

  test("a bone moves only the meshes bound to it or to a bone below it (round 469): turning the head deforms the hair alone; the arm, the glove alone; the spine all three; the tail (bound to nothing) none", [] {
    r469_stale_base = pose_counts_this_thread().skin_keys_stale;
    Scene s;
    const R469Char c = r469_build(s, true);
    r469_pose(c);
    r469_all(c);
    const Mesh *m0[3] = {c.body->evaluated_mesh(), c.hair->evaluated_mesh(), c.glove->evaluated_mesh()};
    const uint64_t dv0[3] = {m0[0]->deform_version, m0[1]->deform_version, m0[2]->deform_version};
    const std::vector<Vec3> body0 = m0[0]->positions, hair0 = m0[1]->positions, glove0 = m0[2]->positions;
    auto turn = [&](GameObject *bone, float a) { bone->set_local_rotation(Quat::axis_angle({0, 0, 1}, a)); };
    auto same = [&](int i, const Mesh *m, uint64_t dv) { return m == (i == 0 ? c.body : i == 1 ? c.hair : c.glove)->evaluated_mesh() && m->deform_version == dv; };
    PoseCounts p0 = pose_counts_this_thread();
    turn(c.tail, 0.8f);
    r469_all(c);
    CHECK(r469_since(p0).skin_deforms == 0 && same(0, m0[0], dv0[0]) && same(1, m0[1], dv0[1]) && same(2, m0[2], dv0[2]));
    p0 = pose_counts_this_thread();
    turn(c.head, 0.9f);
    r469_all(c);
    PoseCounts d = r469_since(p0);
    std::printf("    the head turned: %llu deforms, %llu evaluations\n", (unsigned long long)d.skin_deforms, (unsigned long long)d.evaluations);
    CHECK(d.skin_deforms == 1 && d.evaluations == 1 && same(0, m0[0], dv0[0]) && same(2, m0[2], dv0[2]) && c.hair->evaluated_mesh()->deform_version != dv0[1]);
    CHECK(c.body->evaluated_mesh()->positions == body0 && c.glove->evaluated_mesh()->positions == glove0 && c.hair->evaluated_mesh()->positions != hair0);
    p0 = pose_counts_this_thread();
    turn(c.arm, 0.3f);
    r469_all(c);
    d = r469_since(p0);
    CHECK(d.skin_deforms == 1 && same(0, m0[0], dv0[0]) && c.glove->evaluated_mesh()->positions != glove0);
    p0 = pose_counts_this_thread();
    turn(c.spine, 0.35f);  // (a bone ABOVE the bound ones: the head and the arm go with it)
    r469_all(c);
    d = r469_since(p0);
    std::printf("    the spine turned: %llu deforms\n", (unsigned long long)d.skin_deforms);
    CHECK(d.skin_deforms == 3);
    p0 = pose_counts_this_thread();
    turn(c.hip, 0.2f);
    r469_all(c);
    CHECK(r469_since(p0).skin_deforms == 3);
    CHECK(r469_agrees(*c.body, "turned") && r469_agrees(*c.hair, "turned") && r469_agrees(*c.glove, "turned"));
    CHECK(pose_counts_this_thread().skin_keys_stale == r469_stale_base);
  });

  test("the Scene, Game and render views share one deform (round 469): after a pose change views 0, 1 and 3 get the same mesh from one deform; a modifier shown in the viewport only gives each kind its own, and asking one never changes the other's", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    r469_all(c);
    c.spine->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.6f));
    const PoseCounts p0 = pose_counts_this_thread();
    const Mesh *m0 = c.body->evaluated_mesh(0), *m1 = c.body->evaluated_mesh(1), *m3 = c.body->evaluated_mesh(3), *m4 = c.body->evaluated_mesh(4);
    const PoseCounts d = r469_since(p0);
    std::printf("    views 0, 1, 3, 4: %llu deform(s), pointers %s\n", (unsigned long long)d.skin_deforms, m0 == m1 && m1 == m3 && m3 == m4 ? "equal" : "differ");
    CHECK(d.skin_deforms == 1 && m0 && m0 == m1 && m1 == m3 && m3 == m4);
    CHECK(r469_agrees(*c.body, "shared"));
    /* The second pose change, asked in another order. */
    c.spine->set_local_rotation(Quat::axis_angle({1, 0, 0}, -0.3f));
    const PoseCounts p1 = pose_counts_this_thread();
    const Mesh *n3 = c.body->evaluated_mesh(3), *n0 = c.body->evaluated_mesh(0), *n1 = c.body->evaluated_mesh(1);
    CHECK(r469_since(p1).skin_deforms == 1 && n0 == n3 && n3 == n1);
    CHECK(r469_agrees(*c.body, "shared, the other order"));
    /* A difference between the kinds: a second Skin (one influence) that renders do not show. */
    SkinModifier *extra = c.body->add<SkinModifier>();
    extra->object = "Rig", extra->max_influences = 1, extra->show_in_render = false;
    c.spine->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.5f));
    const Mesh *v0 = c.body->evaluated_mesh(0);
    const std::vector<Vec3> viewport = v0->positions;
    const Mesh *r1 = c.body->evaluated_mesh(1);
    const std::vector<Vec3> render = r1->positions;
    CHECK(v0 != r1 && viewport != render);
    CHECK(c.body->evaluated_mesh(0)->positions == viewport && c.body->evaluated_mesh(1)->positions == render);  // (neither changed by the other's evaluation)
    CHECK(c.body->evaluated_mesh(3)->positions == viewport && c.body->evaluated_mesh(4)->positions == render);
    /* Each equals what a fresh evaluation in a clone of the scene gives. */
    std::unique_ptr<Scene> copy = s.clone();
    GameObject *fresh = copy->find_by_name("Body");
    CHECK(fresh != nullptr);
    if (!fresh) return;
    CHECK(fresh->evaluated_mesh(0)->positions == viewport && fresh->evaluated_mesh(1)->positions == render);
    /* ...and a pose change afterwards moves both. */
    c.spine->set_local_rotation(Quat::axis_angle({1, 0, 0}, -0.2f));
    c.body->evaluated_mesh(1), c.body->evaluated_mesh(0), c.body->evaluated_mesh(3), c.body->evaluated_mesh(4);
    const std::vector<Vec3> viewport2 = c.body->evaluated_mesh(0)->positions, render2 = c.body->evaluated_mesh(1)->positions;
    CHECK(viewport2 != viewport && render2 != render);
    std::unique_ptr<Scene> copy2 = s.clone();
    CHECK(copy2->find_by_name("Body")->evaluated_mesh(0)->positions == viewport2 && copy2->find_by_name("Body")->evaluated_mesh(1)->positions == render2);
  });

  test("moving, turning or evenly scaling the character re-skins nothing (round 469): the meshes keep their own-space positions to the bit and nothing deforms; an uneven scale skins in world space and equals the old result", [] {
    r469_stale_base = pose_counts_this_thread().skin_keys_stale;
    Scene s;
    GameObject *world = s.create("World");
    const R469Char c = r469_build(s, true);
    s.set_parent(c.chr, world, -1, false);
    r469_pose(c);
    r469_all(c);
    const Mesh *m0[3] = {c.body->evaluated_mesh(), c.hair->evaluated_mesh(), c.glove->evaluated_mesh()};
    const std::vector<Vec3> p[3] = {m0[0]->positions, m0[1]->positions, m0[2]->positions};
    const uint64_t dv[3] = {m0[0]->deform_version, m0[1]->deform_version, m0[2]->deform_version};
    auto still = [&](const char *what) {
      const PoseCounts p0 = pose_counts_this_thread();
      r469_all(c);
      const PoseCounts d = r469_since(p0);
      bool ok = d.skin_deforms == 0 && d.evaluations == 0;
      int i = 0;
      for (GameObject *g : {c.body, c.hair, c.glove}) {
        const Mesh *m = g->evaluated_mesh();
        ok = ok && m == m0[i] && m->deform_version == dv[i] && m->positions.size() == p[i].size() && std::memcmp(m->positions.data(), p[i].data(), p[i].size() * sizeof(Vec3)) == 0;
        i++;
      }
      std::printf("    %s: %llu deforms, %llu evaluations\n", what, (unsigned long long)d.skin_deforms, (unsigned long long)d.evaluations);
      return ok;
    };
    c.chr->set_local_position({5000, 20, -30});
    CHECK(still("moved"));
    c.chr->set_local_rotation(Quat::axis_angle(normalize(Vec3(1, 2, 3)), 0.9f));
    CHECK(still("turned"));
    c.chr->set_local_scale({1.5f, 1.5f, 1.5f});
    CHECK(still("scaled evenly"));
    world->set_local_position({-70, 0, 4});  // (above the character)
    world->set_local_rotation(Quat::axis_angle({0, 1, 0}, 2.0f));
    world->set_local_scale({0.5f, 0.5f, 0.5f});
    CHECK(still("the object above it moved, turned and scaled"));
    /* Uneven: the skin is measured in the world again, and equals the old code's result. */
    world->set_local_scale({1.0f, 2.0f, 1.0f});
    for (GameObject *g : {c.body, c.hair, c.glove}) CHECK(r469_agrees(*g, "uneven scale above the character", 5e-3f));
    c.chr->set_local_scale({1.0f, 1.0f, 1.0f});
    world->set_local_scale({1.0f, 1.0f, 1.0f});
    world->set_local_rotation(Quat());
    for (GameObject *g : {c.body, c.hair, c.glove}) CHECK(r469_agrees(*g, "even again", 5e-3f));  // (the old arithmetic at 5000 m, as above: 1.5e-3 measured)
    CHECK(pose_counts_this_thread().skin_keys_stale == r469_stale_base);
  });

  test("an uneven scale at the character's root skins in world space and equals the old skin (round 469, to 4e-6): Char scaled (1, 2, 1) with no other transform above it", [] {
    Scene s;
    const R469Char c = r469_build(s, true, true);
    c.chr->set_local_scale({1.0f, 2.0f, 1.0f});
    r469_pose(c);
    for (GameObject *g : {c.body, c.hair, c.glove}) CHECK(r469_agrees(*g, "uneven root"));
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.9f));
    for (GameObject *g : {c.body, c.hair, c.glove}) CHECK(r469_agrees(*g, "uneven root, posed again"));
    c.rig->get<Armature>()->deform = 1;
    for (GameObject *g : {c.body, c.hair, c.glove}) CHECK(r469_agrees(*g, "uneven root, dual quaternion"));
  });

  test("a skinned mesh equals the old skin to float noise (round 469, 4e-6; /fp:fast makes a copy of the loop differ by an ulp): Linear and Dual Quaternion, 1 to 8 influences, a vertex-group limit, custom normals, a NaN weight, a zero-scale bone, a non-deform bone - with and without a Char above", [] {
    for (int with_char = 0; with_char < 2; with_char++)
      for (int dq = 0; dq < 2; dq++)
        for (int influences = 1; influences <= 8; influences++) {
          Scene s;
          GameObject *chr = with_char ? s.create("Char") : nullptr;
          GameObject *rig = s.create("Rig", chr);
          rig->add<Armature>()->deform = dq;
          std::vector<std::string> names;
          GameObject *parent = rig;
          std::vector<GameObject *> bones;
          for (int i = 0; i < 8; i++) {
            names.push_back("B" + std::to_string(i));
            parent = r469_bone(s, names.back(), parent, {0, 1, 0});
            bones.push_back(parent);
          }
          GameObject *dead = r469_bone(s, "Dead", rig, {0.3f, 0, 0}), *passive = r469_bone(s, "Passive", rig, {-0.3f, 0, 0});
          dead->get<Bone>()->rest_scale = {0, 1, 1};
          passive->get<Bone>()->deform = false;
          names.push_back("Dead"), names.push_back("Passive");
          names.push_back("Limit");
          MeshPtr m = r469_tube(0, 0, 8, 33, names, [](size_t gi, float y) {
            if (gi == 10) return y < 4.0f ? 0.5f : 0.0f;                                // (the limit group: the lower half, halfway)
            const float x = std::sin((float)(gi + 1) * 1.7f + y * 2.3f) * 0.5f + 0.5f;  // (every group on every vertex, different weights)
            return gi >= 8 ? x * 0.3f : x;
          }, true);
          m->vertex_groups[3].weights[17] = kNaN;
          m->vertex_groups[5].weights[40] = -1.0f;
          m->touch();
          GameObject *tube = r469_skinned(s, "Tube", chr, m, "Rig");
          tube->get<SkinModifier>()->max_influences = influences;
          if (influences % 3 == 0) tube->get<SkinModifier>()->vertex_group = "Limit", tube->get<SkinModifier>()->invert_group = influences == 6;
          for (int i = 0; i < 8; i++) {
            bones[(size_t)i]->set_local_rotation(Quat::axis_angle(normalize(Vec3(1.0f, (float)i * 0.3f, 0.5f)), 0.15f + 0.05f * (float)i));
            if (i == 5) bones[5]->set_local_scale({1.2f, 1.0f, 1.0f});  // (not rigid: Dual Quaternion falls back to Linear there)
          }
          dead->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.8f)), passive->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.8f));
          char what[96];
          std::snprintf(what, sizeof(what), "char %d dq %d influences %d", with_char, dq, influences);
          CHECK(r469_agrees(*tube, what));
          bones[2]->set_local_rotation(Quat::axis_angle({1, 0, 0}, 1.1f));  // (a second pose, from the kept binding)
          CHECK(r469_agrees(*tube, what));
        }
  });

  test("a character moved to (5000, 0, 0), turned 37 degrees and scaled 1.5 deforms as at the origin (round 469): the same positions to the bit in the mesh's own space, and within 2e-3 m of the old world-space result (the spec says 1e-4: the old code is the noisy one at 5000 m)", [] {
    for (int dq = 0; dq < 2; dq++) {
      Scene a, b;
      const R469Char home = r469_build(a, true, true), away = r469_build(b, true, true);
      home.rig->get<Armature>()->deform = away.rig->get<Armature>()->deform = dq;
      away.chr->set_local_position({5000, 0, 0});
      away.chr->set_local_rotation(Quat::axis_angle({0, 1, 0}, 37.0f * kPi / 180.0f));
      away.chr->set_local_scale({1.5f, 1.5f, 1.5f});
      r469_pose(home);
      r469_pose(away);
      const GameObject *homes[3] = {home.body, home.hair, home.glove}, *aways[3] = {away.body, away.hair, away.glove};
      for (int i = 0; i < 3; i++) {
        const Mesh &h = *homes[i]->evaluated_mesh(), &w = *aways[i]->evaluated_mesh();
        const Mesh ref = r469_expected(*aways[i]);
        const float off = r469_max_diff(w, ref);
        std::printf("    dq %d %s: bit-equal to the origin's %d; the old world-space result differs by %g m\n", dq, aways[i]->name.c_str(), (int)r469_mesh_bits(h, w), off);
        CHECK(r469_mesh_bits(h, w));
        CHECK(off <= 2e-3f);  // (the spec says 1e-4 m, but the OLD code is the noisy one: float32 at 5000 m has a step of 4.9e-4 and it multiplies several such terms - 6e-4 to 8e-4 measured; the new result is bit-equal to the origin's)
      }
    }
  });

  test("a skin is rebuilt and right after every kind of change to the character (round 469): weights, Max Influences, a bone renamed, added, removed, reparented, Rest, Deform, another rig, Rest Position, a copy of the whole character", [] {
    Scene s;
    const R469Char c = r469_build(s, true, true);
    GameObject *rig2 = s.create("Rig2", c.chr);
    rig2->add<Armature>();
    GameObject *other = r469_bone(s, "Hip", rig2, {0, 0, 0});  // (a bone named like the first rig's: only the Skin's Armature field tells them apart)
    other->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.0f));
    r469_pose(c);
    const PoseCounts p0 = pose_counts_this_thread();
    CHECK(r469_agrees(*c.body, "start") && r469_agrees(*c.hair, "start") && r469_agrees(*c.glove, "start"));
    const uint64_t bindings0 = pose_counts_this_thread().skin_bindings;
    /* A weight changed (and the mesh touched). */
    MeshPtr bm = c.body->mesh_filter()->mesh;
    for (float &w : bm->vertex_groups[1].weights) w *= 0.5f;
    bm->touch();
    CHECK(r469_agrees(*c.body, "a weight painted"));
    CHECK(pose_counts_this_thread().skin_bindings > bindings0);
    /* Max Influences. */
    bm->vertex_groups[0].weights[3] = 0.4f;
    bm->touch();
    c.body->get<SkinModifier>()->max_influences = 1;
    CHECK(r469_agrees(*c.body, "Max Influences 1"));
    c.body->get<SkinModifier>()->max_influences = 4;
    CHECK(r469_agrees(*c.body, "Max Influences 4"));
    /* A bone renamed the way the Hierarchy does it (a name, then the change count). */
    const MeshPtr hm = c.hair->mesh_filter()->mesh;
    c.head->name = "Head2";
    edit_epoch::bump();
    CHECK(r469_agrees(*c.hair, "the head renamed (the group names a bone that is gone)"));
    CHECK(c.hair->evaluated_mesh()->positions == hm->positions);  // (it follows nothing now)
    c.head->name = "Head";
    edit_epoch::bump();
    CHECK(r469_agrees(*c.hair, "the head named back") && c.hair->evaluated_mesh()->positions != hm->positions);
    /* A bone added, under the head, with a group of its own. */
    GameObject *tip = r469_bone(s, "Tip", c.head, {0, 1, 0});
    tip->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.9f));
    VertexGroup g{"Tip", {}};
    for (const Vec3 &p : hm->positions) g.weights.push_back(p.y > 2.5f ? 1.0f : 0.0f);
    hm->vertex_groups.push_back(g);
    hm->touch();
    CHECK(r469_agrees(*c.hair, "a bone added"));
    /* ...reparented (a different place in the chain), then removed. */
    s.set_parent(tip, c.hip, -1, true);
    CHECK(r469_agrees(*c.hair, "the new bone under the hip"));
    s.destroy(tip);
    CHECK(r469_agrees(*c.hair, "the new bone removed"));
    /* A bone's Rest. */
    Transform rest = c.arm->local();
    rest.position = {0.7f, 0.2f, 0};
    c.arm->get<Bone>()->set_rest(rest);
    CHECK(r469_agrees(*c.glove, "Bone::set_rest"));
    /* Deform unticked (the field, then a transform written, as a tool does). */
    c.arm->get<Bone>()->deform = false;
    c.arm->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.2f));
    CHECK(r469_agrees(*c.glove, "Deform unticked"));
    c.arm->get<Bone>()->deform = true;
    edit_epoch::bump();
    CHECK(r469_agrees(*c.glove, "Deform ticked"));
    /* The Skin's Armature field pointed at another rig, and back. */
    c.glove->get<SkinModifier>()->object = "Rig2";
    CHECK(r469_agrees(*c.glove, "another rig"));
    c.glove->get<SkinModifier>()->object = "Rig";
    CHECK(r469_agrees(*c.glove, "back to the first rig"));
    /* Rest Position and Deform on the Armature, assigned directly (no Inspector): the next evaluation shows them. */
    Armature *arm = c.rig->get<Armature>();
    const std::vector<Vec3> posed = c.body->evaluated_mesh()->positions;
    arm->rest_position = true;
    CHECK(c.body->evaluated_mesh()->positions == c.body->mesh_filter()->mesh->positions);
    arm->rest_position = false;
    CHECK(c.body->evaluated_mesh()->positions == posed);
    arm->deform = 1;
    CHECK(r469_agrees(*c.body, "Dual Quaternion assigned directly") && c.body->evaluated_mesh()->positions != posed);
    arm->deform = 0;
    CHECK(c.body->evaluated_mesh()->positions == posed && r469_agrees(*c.body, "Linear again"));
    /* A duplicate of the whole character has its own binding: posing the copy leaves the original alone. */
    GameObject *copy = s.duplicate(c.chr);
    CHECK(copy != nullptr);
    if (!copy) return;
    GameObject *cbody = nullptr, *cspine = nullptr;
    for (GameObject *k : copy->children) {
      if (k->get<SkinModifier>() && k->name.rfind("Body", 0) == 0) cbody = k;
      if (k->get<Armature>())
        for (GameObject *h : k->children)
          for (GameObject *sp : h->children)
            if (sp->name.rfind("Spine", 0) == 0) cspine = sp;
    }
    CHECK(cbody && cspine && cspine->get<Bone>());
    if (!cbody || !cspine) return;
    const Mesh *orig = c.body->evaluated_mesh();
    const std::vector<Vec3> orig_pos = orig->positions;
    const uint64_t orig_dv = orig->deform_version;
    CHECK(r469_agrees(*cbody, "the copy as made"));
    cspine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.0f));
    CHECK(r469_agrees(*cbody, "the copy posed"));
    CHECK(c.body->evaluated_mesh() == orig && orig->deform_version == orig_dv && orig->positions == orig_pos && r469_agrees(*c.body, "the original beside a posed copy"));
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, -1.0f));
    CHECK(r469_agrees(*c.body, "the original posed beside the copy") && r469_agrees(*cbody, "the copy beside the posed original"));
    const PoseCounts d = r469_since(p0);
    std::printf("    through all of it: %llu stale keys, %llu bindings built\n", (unsigned long long)d.skin_keys_stale, (unsigned long long)d.skin_bindings);
    CHECK(d.skin_keys_stale == 0);
  });

  test("a bone's name written past every funnel is caught (round 469): the key is checked within 64 asks and counted stale, and a normal transform edit updates the mesh at once", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    r469_pose(c);
    CHECK(r469_agrees(*c.hair, "start"));
    const std::vector<Vec3> before = c.hair->evaluated_mesh()->positions;
    // Start after a verification to test the full interval, regardless of this skin's initial phase (round 660).
    CHECK(r660_finish_skin_key_cycle(*c.hair));
    const PoseCounts p0 = pose_counts_this_thread();
    c.head->name = "HeadX";  // (no bump, no transform: nothing tells the skin)
    CHECK(c.hair->evaluated_mesh()->positions == before);  // (the kept answer: what the 'stale' count exists to show)
    SkinModifier *skin = c.hair->get<SkinModifier>();
    int asks = 1;  // evaluated_mesh above asked for the key once
    while (asks < 64 && r469_since(p0).skin_keys_stale == 0) {
      skin->modifier_dependency_hash();
      asks++;
    }
    const PoseCounts d = r469_since(p0);
    std::printf("    a name assigned directly: %llu stale key(s) counted in %d asks\n", (unsigned long long)d.skin_keys_stale, asks);
    CHECK(d.skin_keys_stale == 1);
    CHECK(r469_agrees(*c.hair, "after the periodic check") && c.hair->evaluated_mesh()->positions != before);
    /* The same rename followed by a transform write is seen at once and counts nothing. */
    const PoseCounts p1 = pose_counts_this_thread();
    c.head->name = "Head";
    c.head->set_local_rotation(Quat::axis_angle({0, 1, 0}, 0.6f));
    CHECK(r469_agrees(*c.hair, "name then transform") && r469_since(p1).skin_keys_stale == 0);
  });

  test("a skin in unusual places is right and kept (round 469): the rig at the scene's root, a mesh under the rig's root, a mesh on a bone, a rig under the mesh, two rigs, a missing rig, a clone of a posed scene", [] {
    r469_stale_base = pose_counts_this_thread().skin_keys_stale;
    /* The rig and the meshes at the root: world space, kept while nothing moves anywhere. */
    {
      Scene s;
      const R469Char c = r469_build(s, false);
      r469_pose(c);
      r469_all(c);
      CHECK(r660_finish_skin_key_cycle(*c.body) && r660_finish_skin_key_cycle(*c.hair) && r660_finish_skin_key_cycle(*c.glove));
      const PoseCounts p0 = pose_counts_this_thread();
      r469_all(c);
      CHECK(r469_since(p0).skin_keys == 0 && r469_since(p0).skin_deforms == 0);
      CHECK(r469_agrees(*c.body, "scene root") && r469_agrees(*c.glove, "scene root"));
      c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.7f));
      CHECK(r469_agrees(*c.body, "scene root, spine turned") && r469_agrees(*c.hair, "scene root, spine turned"));
      GameObject *prop = s.create("Prop");  // (any transform in the scene counts in world space: still right)
      prop->set_local_position({1, 1, 1});
      CHECK(r469_agrees(*c.body, "scene root, a prop moved"));
      c.rig->set_local_position({4, 0, 0});  // (the rig moved in world space: the mesh stays, the skin follows the bones)
      CHECK(r469_agrees(*c.body, "scene root, the rig moved"));
    }
    /* A mesh under the rig's root, and one on a bone. */
    {
      Scene s;
      R469Char c = r469_build(s, true);
      s.set_parent(c.body, c.rig, -1, true);
      s.set_parent(c.hair, c.spine, -1, true);
      r469_pose(c);
      CHECK(r469_agrees(*c.body, "under the rig's root") && r469_agrees(*c.hair, "on a bone") && r469_agrees(*c.glove, "beside"));
      c.hip->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.4f));
      c.spine->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.2f));
      CHECK(r469_agrees(*c.body, "under the rig's root, posed") && r469_agrees(*c.hair, "on a bone, posed") && r469_agrees(*c.glove, "beside, posed"));
      c.chr->set_local_position({9, 1, 2});
      CHECK(r469_agrees(*c.body, "moved with the character", 1e-3f) && r469_agrees(*c.hair, "moved with the character", 1e-3f));
    }
    /* The rig under the mesh it skins. */
    {
      Scene s;
      R469Char c = r469_build(s, true);
      s.set_parent(c.rig, c.body, -1, true);
      r469_pose(c);
      CHECK(r469_agrees(*c.body, "rig under the mesh", 1e-5f));
      c.hip->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.6f));
      CHECK(r469_agrees(*c.body, "rig under the mesh, posed", 1e-5f) && r469_agrees(*c.glove, "beside it", 1e-5f));
    }
    /* Two rigs on one mesh (two Skins), and a Skin naming a missing rig. */
    {
      Scene s;
      const R469Char c = r469_build(s, true);
      GameObject *rig2 = s.create("Rig2", c.chr);
      rig2->add<Armature>();
      GameObject *h2 = r469_bone(s, "Hip", rig2, {0, 0, 0}), *s2 = r469_bone(s, "Spine", h2, {0, 1, 0});
      SkinModifier *second = c.body->add<SkinModifier>();
      second->object = "Rig2";
      r469_pose(c);
      s2->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
      const Mesh *got = c.body->evaluated_mesh();
      Mesh want = *c.body->mesh_filter()->mesh;
      r469_reference_modify(want, *c.body, *c.rig, 4);
      r469_reference_modify(want, *c.body, *rig2, 4);
      std::printf("    two rigs: largest difference from the old skins run in turn %g\n", r469_max_diff(*got, want));
      CHECK(got && r469_max_diff(*got, want) <= 4e-6f);
      s2->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.9f));
      Mesh want2 = *c.body->mesh_filter()->mesh;
      r469_reference_modify(want2, *c.body, *c.rig, 4);
      r469_reference_modify(want2, *c.body, *rig2, 4);
      CHECK(r469_max_diff(*c.body->evaluated_mesh(), want2) <= 4e-6f && r469_max_diff(*c.body->evaluated_mesh(), want) > 1e-3f);
      c.hair->get<SkinModifier>()->object = "Nowhere";
      SkinModifier *missing = c.hair->get<SkinModifier>();
      CHECK(missing->modifier_dependency_hash() == 0 && missing->modifier_dependency_hash() == 0);
      CHECK(c.hair->evaluated_mesh()->positions == c.hair->mesh_filter()->mesh->positions);
    }
    /* A clone evaluated while the original is posed: its result is its own. */
    {
      Scene s;
      const R469Char c = r469_build(s, true);
      r469_pose(c);
      r469_all(c);
      std::unique_ptr<Scene> copy = s.clone();
      GameObject *cb = copy->find_by_name("Body"), *cspine = copy->find_by_name("Spine");
      c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.2f));
      CHECK(r469_agrees(*c.body, "original posed after the clone"));
      CHECK(cb && cspine && r469_agrees(*cb, "the clone as it was cut"));
      if (!cb || !cspine) return;
      cspine->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.3f));
      CHECK(r469_agrees(*cb, "the clone posed") && r469_agrees(*c.body, "the original beside the posed clone"));
      CHECK(pose_counts_this_thread().skin_keys_stale == r469_stale_base);
    }
  });
}


static void tests_round469_editor() {
  test("undo, redo, Play, a rename and the Inspector's fields leave every skin right (round 469): the scene swapped under the kept keys never shows an old pose", [] {
    Editor ed;
    r34_open(ed, false);
    const R469Char c = r469_build(ed.scene(), true, true);
    GameObject *rig2 = ed.scene().create("Rig2", c.chr);
    rig2->add<Armature>();
    r469_bone(ed.scene(), "Hip", rig2, {0, 0, 0})->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.0f));
    ed.mark_changed_for_test("R469 setup");
    r34_steps(ed, 3);
    const uint64_t stale0 = pose_counts().skin_keys_stale;
    auto agree = [&](const char *what) {
      bool ok = true;
      for (const char *n : {"Body", "Hair", "Glove"}) {
        GameObject *g = ed.scene().find_by_name(n);
        ok = ok && g && r469_agrees(*g, what);
      }
      return ok;
    };
    auto bone = [&](const char *n) { return ed.scene().find_by_name(n); };
    CHECK(agree("as built"));
    bone("Spine")->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.5f));
    ed.mark_changed_for_test("Pose A");
    r34_steps(ed, 2);
    CHECK(agree("pose A"));
    bone("Spine")->set_local_rotation(Quat::axis_angle({1, 0, 0}, -0.5f));
    bone("Head")->set_local_rotation(Quat::axis_angle({0, 1, 0}, 0.9f));
    ed.mark_changed_for_test("Pose B");
    r34_steps(ed, 2);
    CHECK(agree("pose B"));
    const std::vector<Vec3> hair_b = ed.scene().find_by_name("Hair")->evaluated_mesh()->positions;
    ed.command("undo");
    r34_steps(ed, 2);
    CHECK(agree("after undo") && ed.scene().find_by_name("Hair")->evaluated_mesh()->positions != hair_b);
    ed.command("redo");
    r34_steps(ed, 2);
    CHECK(agree("after redo") && ed.scene().find_by_name("Hair")->evaluated_mesh()->positions == hair_b);
    /* Play entered and left (the scene is a copy while it runs). */
    ed.command("play");
    r34_steps(ed, 3);
    CHECK(agree("in Play"));
    bone("Spine")->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.8f));  // (posed while playing: the pose is thrown away on Stop)
    r34_steps(ed, 2);
    CHECK(agree("posed in Play"));
    ed.command("stop");
    r34_steps(ed, 3);
    CHECK(agree("after Stop") && ed.scene().find_by_name("Hair")->evaluated_mesh()->positions == hair_b);
    /* A bone renamed (the Hierarchy: the name, then the change). */
    bone("Head")->name = "Head2";
    ed.mark_changed_for_test("Rename");
    r34_steps(ed, 2);
    CHECK(agree("a bone renamed") && ed.scene().find_by_name("Hair")->evaluated_mesh()->positions != hair_b);
    bone("Head2")->name = "Head";
    ed.mark_changed_for_test("Rename back");
    r34_steps(ed, 2);
    CHECK(agree("renamed back") && ed.scene().find_by_name("Hair")->evaluated_mesh()->positions == hair_b);
    /* Deform unticked and the Armature field, through the console's `set` (the Inspector's route). */
    ed.command("select Arm");
    ed.command("set Bone.Deform off");
    r34_steps(ed, 2);
    CHECK(!bone("Arm")->get<Bone>()->deform && agree("Deform unticked through set"));
    ed.command("set Bone.Deform on");
    r34_steps(ed, 2);
    CHECK(bone("Arm")->get<Bone>()->deform && agree("Deform ticked through set"));
    ed.command("select Glove");
    ed.command("set SkinModifier.Armature Rig2");
    r34_steps(ed, 2);
    CHECK(ed.scene().find_by_name("Glove")->get<SkinModifier>()->object == "Rig2" && agree("the Skin's Armature pointed at Rig2"));
    ed.command("set SkinModifier.Armature Rig");
    r34_steps(ed, 2);
    CHECK(agree("the Skin's Armature pointed back"));
    ed.command("select Rig");
    ed.command("set Armature.Deform 1");
    r34_steps(ed, 2);
    CHECK(ed.scene().find_by_name("Rig")->get<Armature>()->deform == 1 && agree("Dual Quaternion through set"));
    ed.command("set Armature.RestPosition on");
    r34_steps(ed, 2);
    CHECK(ed.scene().find_by_name("Body")->evaluated_mesh()->positions == ed.scene().find_by_name("Body")->mesh_filter()->mesh->positions);
    const uint64_t stale = pose_counts().skin_keys_stale - stale0;
    std::printf("    through all of it: %llu stale keys\n", (unsigned long long)stale);
    CHECK(stale == 0);
  });
}


/* ===================================================================== */
/* Round 470 (task 0446, ADR 0124): posed meshes follow in place, bounded; settled at rest. The test engineer's tests,   */
/* written from the acceptance criteria.                                                                                  */
/* ===================================================================== */
/* The three tubes smooth by angle (so a bend splits fans) and with UVs (so tangents exist and follow quickly). */
static void r470_prepare(const R469Char &c) {
  for (GameObject *g : {c.body, c.hair, c.glove}) {
    Mesh &m = *g->mesh_filter()->mesh;
    m.smooth = true;
    m.smooth_angle = 40.0f;
    m.uvs.resize(m.corner_count());
    for (size_t k = 0; k < m.corner_count(); k++) {
      const Vec3 &p = m.positions[m.corner_verts[k]];
      m.uvs[k] = Vec2(p.x * 0.5f + 0.5f, p.y * 0.3f + p.z * 0.1f);
    }
    m.touch();
  }
}
/* Round 518 (ADR 0146): a skin's render mesh is now its rest one posed by the bones - it never moves in place, splits a
 * corner or gets quick tangents to settle. Every other deformer still takes that path, so the round 470 tests that pin it
 * keep it: a limit group weighting every vertex 1 deforms as before (to rounding) and keeps the skin on the in-place path. */
static void r518_keep_in_place(const R469Char &c) {
  for (GameObject *g : {c.body, c.hair, c.glove}) {
    Mesh &m = *g->mesh_filter()->mesh;
    m.vertex_groups.push_back(VertexGroup{"R518 All", std::vector<float>(m.vert_count(), 1.0f)});
    m.touch();
    g->get<SkinModifier>()->vertex_group = "R518 All";
  }
}
/* A bone swinging out and back every 20 steps. */
static void r470_swing(const R469Char &c, int k) {
  const int ph = k % 20;
  const float t = (float)(ph <= 10 ? ph : 20 - ph) / 10.0f;
  c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.1f * t));
  c.head->set_local_rotation(Quat::axis_angle({0, 1, 0}, 0.7f * t));
  c.arm->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.9f * t));
}
static bool r470_valid_mesh(const RenderMesh &rm) {
  const size_t nv = rm.positions.size();
  if (rm.normals.size() != nv || (!rm.uvs.empty() && rm.uvs.size() != nv) || (!rm.tangents.empty() && rm.tangents.size() != nv) || rm.indices.size() % 3 != 0 ||
      rm.tri_face.size() != rm.indices.size() / 3 || rm.tri_corner.size() != rm.indices.size())
    return false;
  for (uint32_t i : rm.indices)
    if (i >= nv) return false;
  return true;
}
/* What the mesh draws (every triangle corner's position, normal and UV) against a fresh build of a copy. */
static bool r470_draws_like_fresh(const Mesh &em, const char *what, bool check_tangents = false) {
  const RenderMesh &got = check_tangents ? em.render_mesh_tangents() : em.render_mesh();
  Mesh ref = em;
  ref.forget_caches();
  const RenderMesh &want = check_tangents ? ref.render_mesh_tangents() : ref.render_mesh();
  bool ok = r470_valid_mesh(got) && got.indices.size() == want.indices.size() && got.tri_corner == want.tri_corner && got.tri_face == want.tri_face && got.uvs.empty() == want.uvs.empty();
  for (size_t k = 0; ok && k < got.indices.size(); k++) {
    const uint32_t i = got.indices[k], j = want.indices[k];
    ok = std::memcmp(&got.positions[i], &want.positions[j], sizeof(Vec3)) == 0 && std::memcmp(&got.normals[i], &want.normals[j], sizeof(Vec3)) == 0 &&
         (got.uvs.empty() || std::memcmp(&got.uvs[i], &want.uvs[j], sizeof(Vec2)) == 0) && (!check_tangents || std::memcmp(&got.tangents[i], &want.tangents[j], sizeof(Vec4)) == 0);
    if (!ok) std::printf("    %s: triangle corner %zu differs from a fresh build\n", what, k);
  }
  if (!ok && got.indices.size() != want.indices.size()) std::printf("    %s: %zu vs %zu triangle corners\n", what, got.indices.size(), want.indices.size());
  return ok;
}

static void tests_round470() {
  test("round 470: a skinned character's bones swinging back and forth for 1,000 frames: no render mesh built whole, no refusal, never more render vertices than corners, none added after the first swing; settle() and a read give a fresh build's count", [] {
    for (int normals = 0; normals < 2; normals++) {
      Scene s;
      const R469Char c = r469_build(s, true, normals != 0);
      r470_prepare(c);
      r518_keep_in_place(c);  // (round 518: the in-place path this test pins)
      const GameObject *objs[3] = {c.body, c.hair, c.glove};
      for (int warm = 0; warm < 2; warm++) {  // (the first poses build; the thousand follow)
        r470_swing(c, warm);
        for (const GameObject *g : objs) g->evaluated_mesh()->render_mesh_tangents();
      }
      const MeshCounts c0 = mesh_counts();
      size_t worst[3] = {0, 0, 0}, at20[3] = {0, 0, 0}, late[3] = {0, 0, 0};
      size_t invalid = 0, unequal = 0;
      uint64_t fresh_builds = 0;
      for (int step = 2; step < 1002; step++) {
        r470_swing(c, step);
        for (int i = 0; i < 3; i++) {
          const Mesh *em = objs[i]->evaluated_mesh();
          const RenderMesh &rm = em->render_mesh_tangents();
          invalid += !r470_valid_mesh(rm);
          worst[i] = std::max(worst[i], rm.positions.size());
          if (step == 21) at20[i] = rm.positions.size();
          if (step > 21 && rm.positions.size() != at20[i]) late[i]++;
          if (step % 97 == 0) {  // (a fresh build of a copy is a whole build too: not counted against the frames)
            const MeshCounts b0 = mesh_counts();
            unequal += !r470_draws_like_fresh(*em, objs[i]->name.c_str());
            fresh_builds += (mesh_counts() - b0).full_builds;
          }
        }
      }
      const MeshCounts d = mesh_counts() - c0;
      std::printf("    custom normals %d: %llu in place, %llu corners split in place, %llu refused, %llu built whole, %llu tangent builds; vertices at most %zu / %zu / %zu (corners %zu / %zu / %zu); after the first swing %zu / %zu / %zu, changes later %zu / %zu / %zu\n",
                  normals, (unsigned long long)d.in_place, (unsigned long long)d.in_place_split, (unsigned long long)d.in_place_refused, (unsigned long long)d.full_builds,
                  (unsigned long long)d.tangent_builds, worst[0], worst[1], worst[2], objs[0]->evaluated_mesh()->corner_count(), objs[1]->evaluated_mesh()->corner_count(),
                  objs[2]->evaluated_mesh()->corner_count(), at20[0], at20[1], at20[2], late[0], late[1], late[2]);
      CHECK(invalid == 0 && unequal == 0);
      CHECK(d.in_place_refused == 0 && d.full_builds == fresh_builds);  // (the only whole builds are the comparisons' own)
      if (normals == 0) CHECK(d.in_place_split > 0);  // (custom normals do not depend on the faces: nothing to split)
      for (int i = 0; i < 3; i++) {
        CHECK(worst[i] <= objs[i]->evaluated_mesh()->corner_count());
        CHECK(late[i] == 0);
      }
      /* At rest, settled: the count is a fresh build's. */
      r470_swing(c, 0);
      for (int i = 0; i < 3; i++) {
        const Mesh *em = objs[i]->evaluated_mesh();
        (void)em->render_mesh_tangents();
        em->settle();
        const size_t settled = em->render_mesh_tangents().positions.size();
        Mesh ref = *em;
        ref.forget_caches();
        const size_t fresh = ref.render_mesh_tangents().positions.size();
        std::printf("    %s at rest: %zu render vertices after settle(), a fresh build %zu\n", objs[i]->name.c_str(), settled, fresh);
        CHECK(settled == fresh);
        CHECK(r470_draws_like_fresh(*em, objs[i]->name.c_str(), true));  // (tangents a fresh build's: MikkTSpace)
      }
    }
  });

  test("round 470: a stand-in avatar dragged by its chest builds no render mesh whole and no tangents with MikkTSpace after the first frame, and refuses nothing (a 2-frame drag against a 30- or 60-frame one, each started at rest)", [] {
    for (const char *scene : {"avatarlikequick", "avatarlike"}) {
      const bool full = std::strcmp(scene, "avatarlike") == 0;
      Editor ed;
      ed.init_headless(1200, 900);
      ed.command(std::string("benchscene ") + scene);
      ed.command("tool rotate");
      r34_steps(ed, 3);
      struct Run {
        bool ok = false;
        std::string error;
        MeshCounts mesh;
        PoseCounts pose;
      };
      auto drag = [&](int frames) {
        ed.command(strprintf("perf drag gizmo rz 60 part chest frames %d", frames));
        r34_steps(ed, 14);  // (the pose rests: the evaluated meshes are settled, and the next drag starts from there)
        const PerfDragResult &r = ed.perf_drag_result_for_test();
        Run out;
        out.ok = r.ok, out.error = r.error, out.mesh = r.mesh_after - r.mesh_before, out.pose = r.pose_after - r.pose_before;
        return out;
      };
      (void)drag(2);  // (cold: the first drag of a scene builds what the next ones keep)
      const Run a = drag(2), b = drag(full ? 60 : 30);
      std::printf("    %s: 2-frame drag ok %d '%s': %llu built whole (%llu of them outline shells), %llu in place, %llu refused, %llu tangent builds; long drag ok %d '%s': %llu built whole (%llu outline shells), %llu in place, %llu refused, %llu corners split, %llu tangent builds\n",
                  scene, (int)a.ok, a.error.c_str(), (unsigned long long)a.mesh.full_builds, (unsigned long long)a.pose.outline_shells, (unsigned long long)a.mesh.in_place,
                  (unsigned long long)a.mesh.in_place_refused, (unsigned long long)a.mesh.tangent_builds, (int)b.ok, b.error.c_str(), (unsigned long long)b.mesh.full_builds,
                  (unsigned long long)b.pose.outline_shells, (unsigned long long)b.mesh.in_place, (unsigned long long)b.mesh.in_place_refused, (unsigned long long)b.mesh.in_place_split,
                  (unsigned long long)b.mesh.tangent_builds);
      CHECK(a.ok && b.ok);
      CHECK(a.mesh.in_place_refused == 0 && b.mesh.in_place_refused == 0);
      /* Round 518 (ADR 0146): the skins are posed from their rest render meshes, no longer moved in place. */
      std::printf("    %s: long drag: %llu render meshes posed by the skin\n", scene, (unsigned long long)b.mesh.skinned);
      CHECK(b.mesh.skinned > 0 && b.mesh.in_place == 0);
      /* The long drag's extra frames build nothing: its whole builds are the short one's (the first frame's), plus the
       * outline shells (ADR 0124 leaves them out: a shell is a new mesh every frame), which are counted apart. */
      CHECK(b.mesh.full_builds <= a.mesh.full_builds + (b.pose.outline_shells > a.pose.outline_shells ? b.pose.outline_shells - a.pose.outline_shells : 0));
      CHECK(b.mesh.tangent_builds <= a.mesh.tangent_builds);
      std::remove(resolve_asset_path("Assets/Animations/Perf Clip.anim").c_str());
    }
  });
}

static void tests_round470_editor() {
  /* The frames' watch for rest: a pose changing every frame settles nothing; at rest the evaluated meshes with quick
   * tangents are settled, two a frame at most; a step still pending (the mouse held) waits. */
  auto setup = [](Editor &ed) {
    r34_open(ed, false);
    const R469Char c = r469_build(ed.scene(), true, false);
    r470_prepare(c);
    r518_keep_in_place(c);  // (round 518: the in-place path and its settling, which these tests pin)
    ed.mark_changed_for_test("R470 setup");
    r34_steps(ed, 4);
    return c;
  };
  auto tangents_of = [](const R469Char &c) {
    for (const GameObject *g : {c.body, c.hair, c.glove}) g->evaluated_mesh()->render_mesh_tangents();  // (a normal-mapped material's draw)
  };
  auto approximate = [](const R469Char &c) {
    int n = 0;
    for (const GameObject *g : {c.body, c.hair, c.glove}) n += g->evaluated_mesh()->tangents_approximate();
    return n;
  };
  auto exact = [](const R469Char &c, const char *what) {
    bool ok = true;
    for (GameObject *g : {c.body, c.hair, c.glove}) {
      const Mesh *em = g->evaluated_mesh();
      ok = ok && !em->tangents_approximate() && r470_draws_like_fresh(*em, (std::string(what) + " " + g->name).c_str(), true);
    }
    return ok;
  };

  test("round 470: while a pose changes every frame nothing is settled; once it rests the posed meshes are made exact - two a frame at most, tangents and vertex count a fresh build's", [=] {
    Editor ed;
    const R469Char c = setup(ed);
    for (int k = 0; k < 3; k++) {
      r470_swing(c, 3 + k * 5);
      r34_steps(ed, 1);
      tangents_of(c);
    }
    const uint64_t s0 = ed.settled_evaluated_for_test();
    for (int k = 0; k < 12; k++) {  // (a pose changed on every frame: the meshes follow in place, quick tangents)
      r470_swing(c, k + 1);
      r34_steps(ed, 1);
      tangents_of(c);
    }
    std::printf("    posed for 12 frames: %llu settled, %d of the 3 meshes have quick tangents\n", (unsigned long long)(ed.settled_evaluated_for_test() - s0), approximate(c));
    CHECK(ed.settled_evaluated_for_test() == s0);
    CHECK(approximate(c) == 3);
    uint64_t last = ed.settled_evaluated_for_test(), worst = 0;
    int first_settle = -1;
    for (int k = 0; k < 10; k++) {
      r34_steps(ed, 1);
      const uint64_t now = ed.settled_evaluated_for_test();
      worst = std::max(worst, now - last);
      if (first_settle < 0 && now > last) first_settle = k;
      last = now;
    }
    std::printf("    at rest: %llu meshes settled in all, the most in one frame %llu, the first on rest frame %d\n", (unsigned long long)(last - s0), (unsigned long long)worst, first_settle);
    CHECK(last - s0 == 3);
    CHECK(worst <= 2);
    CHECK(approximate(c) == 0);
    CHECK(exact(c, "settled"));
    /* Nothing left to do: a rested scene settles no more. */
    r34_steps(ed, 6);
    CHECK(ed.settled_evaluated_for_test() == last);
  });

  test("round 470: a step still pending (the mouse held) settles nothing until it is committed; then the meshes are settled", [=] {
    Editor ed;
    const R469Char c = setup(ed);
    for (int k = 0; k < 4; k++) {
      r470_swing(c, 2 + k * 3);
      r34_steps(ed, 1);
      tangents_of(c);
    }
    CHECK(approximate(c) == 3);
    const Recti h = ed.window_rect_for_test(WindowKind::Hierarchy);
    const int x = h.x + h.w / 2, y = h.y + h.h - 10;
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, x, y)});  // (the button is held from here on; whatever the click does lands now)
    r34_steps(ed, 1);
    for (int k = 0; k < 3; k++) {  // (poses made while the button is down: each leaves a step pending that cannot commit)
      r470_swing(c, 7 + k * 4);
      ed.mark_changed_for_test("R470 held pose");
      r34_steps(ed, 1);
      tangents_of(c);
    }
    CHECK(approximate(c) == 3);
    const uint64_t s0 = ed.settled_evaluated_for_test();  // (what the frames before the hold settled is not counted)
    for (int k = 0; k < 10; k++) r34_steps(ed, 1);
    std::printf("    mouse held 10 frames: %llu settled\n", (unsigned long long)(ed.settled_evaluated_for_test() - s0));
    CHECK(ed.settled_evaluated_for_test() == s0);
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, x, y)});
    r34_steps(ed, 10);
    std::printf("    released: %llu settled\n", (unsigned long long)(ed.settled_evaluated_for_test() - s0));
    CHECK(ed.settled_evaluated_for_test() > s0);
  });

  test("round 470: undo and redo after the meshes were settled draw correctly - the poses before and after, each a fresh build's, no crash", [=] {
    Editor ed;
    const R469Char c0 = setup(ed);
    (void)c0;
    auto bone = [&](const char *n) { return ed.scene().find_by_name(n); };
    auto body_draws = [&](const char *what, bool tangents = true) {
      bool ok = true;
      for (const char *n : {"Body", "Hair", "Glove"}) {
        GameObject *g = ed.scene().find_by_name(n);
        const Mesh *em = g ? g->evaluated_mesh() : nullptr;
        ok = ok && em && r470_draws_like_fresh(*em, (std::string(what) + " " + n).c_str(), tangents);
      }
      return ok;
    };
    for (int pose = 0; pose < 2; pose++) {
      bone("Spine")->set_local_rotation(Quat::axis_angle({0, 0, 1}, pose ? 0.9f : 0.5f));
      bone("Arm")->set_local_rotation(Quat::axis_angle({0, 0, 1}, pose ? -0.6f : -0.2f));
      ed.mark_changed_for_test(pose ? "R470 pose B" : "R470 pose A");
      r34_steps(ed, 2);
      for (const char *n : {"Body", "Hair", "Glove"}) ed.scene().find_by_name(n)->evaluated_mesh()->render_mesh_tangents();
      r34_steps(ed, 10);  // (rest: settled)
    }
    CHECK(ed.settled_evaluated_for_test() > 0);
    CHECK(body_draws("pose B settled"));
    ed.command("undo");
    r34_steps(ed, 3);
    CHECK(body_draws("after undo"));
    r34_steps(ed, 8);
    CHECK(body_draws("after undo, at rest"));
    ed.command("redo");
    r34_steps(ed, 3);
    CHECK(body_draws("after redo"));
    r34_steps(ed, 8);
    CHECK(body_draws("after redo, at rest"));
    /* Play and Stop over it. */
    ed.command("play");
    r34_steps(ed, 4);
    bone("Spine")->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.7f));
    r34_steps(ed, 3);
    CHECK(body_draws("posed in Play", false));  // (quick tangents while the pose moves: positions, normals and UVs are what must equal a rebuild's)
    ed.command("stop");
    r34_steps(ed, 12);
    CHECK(body_draws("after Stop"));
  });
}


/* ===================================================================== */
/* Round 472 (task 0448): Record keeps the keys it wrote, playback keeps its bindings (the test engineer's tests) */
/* ===================================================================== */

/* The clip's tracks as text, bit for bit (each float as its bits, so 0.1 and 0.10000001 differ): path, property, axis,
 * then each key. Not save_clip_text: that holds the clip's name, which differs between the clips two editors make. */
static std::string r472_tracks(const AnimationClip &c) {
  std::string out;
  for (const AnimTrack &t : c.tracks) {
    out += t.path + "|" + t.property + "|" + std::to_string(t.axis) + ":";
    for (const AnimKey &k : t.keys) {
      uint32_t f = 0, v = 0, a = 0, b = 0;
      std::memcpy(&f, &k.frame, 4), std::memcpy(&v, &k.value, 4), std::memcpy(&a, &k.in_slope, 4), std::memcpy(&b, &k.out_slope, 4);
      out += strprintf(" %08x/%08x/%d/%d/%08x/%08x", f, v, k.interp, k.tangent, a, b);
    }
    out += "\n";
  }
  return out;
}

static const AnimTrack *r472_ref_find(const AnimationClip &c, const std::string &path, const std::string &prop, int axis) {
  for (const AnimTrack &t : c.tracks)
    if (t.path == path && t.property == prop && t.axis == axis) return &t;
  return nullptr;
}

static void r472_remove_clip(const char *name) { std::remove(resolve_asset_path(std::string("Assets/Animations/") + name + ".anim").c_str()); }

/* A root `name` with `children` children B0.. (a hundredth apart), a clip made on it (Animation component, asset in the scratch project). */
static GameObject *r472_rig(Editor &ed, int children, const char *name) {
  ed.init_headless(1400, 900);
  r472_remove_clip(name);
  GameObject *root = ed.scene().create(name);
  for (int i = 0; i < children; i++) ed.scene().create("B" + std::to_string(i), root)->set_local_position({(float)i * 0.01f, 1.0f, 0.0f});
  ed.command(std::string("select ") + name);
  ed.mark_changed_for_test("R472 rig");
  ed.step_frame_headless();
  ed.command("anim new");
  ed.step_frame_headless();
  return root;
}

static GameObject *r472_child(Editor &ed, const char *name) { return ed.scene().find_by_name(name); }

static void r472_commit(Editor &ed) {
  ed.step_frame_headless();
  ed.step_frame_headless();
}

static void tests_round472_record() {
  test("round 472: Record: a 60-frame drag of an object serialises the clip once for the undo step, not once a frame", [] {
    Editor ed;
    r472_rig(ed, 40, "R472Ser");
    ed.command("anim record on");
    ed.command("anim frame 12");
    r472_commit(ed);
    const uint64_t s0 = ed.frame_profile_totals().clip_serialisations, in0 = ed.clip_serialisations_for_test();
    const size_t u0 = ed.undo_steps_for_test();
    GameObject *b = r472_child(ed, "B5");
    CHECK(b != nullptr);
    if (!b) return;
    for (int f = 0; f < 60; f++) {
      b->set_local_position({0.5f + 0.01f * (float)f, 1.0f, 0.0f});
      ed.mark_changed_for_test("R472 drag");
    }
    CHECK(ed.clip_serialisations_for_test() - in0 == 1);  // (the frame still open: before the totals take it in)
    r472_commit(ed);
    std::printf("    60 edits: %llu clip serialisation(s), %zu undo step(s)\n", (unsigned long long)(ed.frame_profile_totals().clip_serialisations - s0), ed.undo_steps_for_test() - u0);
    CHECK(ed.frame_profile_totals().clip_serialisations - s0 == 1 && ed.undo_steps_for_test() - u0 == 1);
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack *tx = clip ? clip->find("B5", "Position", 0) : nullptr;
    CHECK(tx && tx->keys.size() == 1 && tx->keys[0].frame == 12.0f && std::fabs(tx->keys[0].value - (0.5f + 0.59f)) < 1e-5f);  // (the last of the 60)
    r472_remove_clip("R472Ser");
  });

  test("round 472: Record: a real 60-frame gizmo drag of an object with Record on serialises the clip once", [] {
    Editor ed;
    r472_rig(ed, 6, "R472Gizmo");
    ed.command("camera 0 1.0 8 0 0.8 0");
    ed.command("select B2");
    ed.command("tool move");
    ed.command("anim record on");
    r34_steps(ed, 4);
    const uint64_t s0 = ed.frame_profile_totals().clip_serialisations;
    const size_t u0 = ed.undo_steps_for_test();
    const Vec3 p0 = r472_child(ed, "B2")->local().position;
    ed.command("perf drag gizmo x 80 frames 60");
    r34_steps(ed, 3);
    const PerfDragResult &r = ed.perf_drag_result_for_test();
    std::printf("    perf drag ok %d '%s': %llu serialisation(s), %zu undo step(s), moved %.3f\n", (int)r.ok, r.error.c_str(), (unsigned long long)(ed.frame_profile_totals().clip_serialisations - s0),
                ed.undo_steps_for_test() - u0, length(r472_child(ed, "B2")->local().position - p0));
    CHECK(r.ok);
    CHECK(length(r472_child(ed, "B2")->local().position - p0) > 0.05f);
    CHECK(ed.frame_profile_totals().clip_serialisations - s0 == 1 && ed.undo_steps_for_test() - u0 == 1);
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("B2", "Position", 0) && !clip->find("B2", "Position", 0)->keys.empty());
    r472_remove_clip("R472Gizmo");
  });

  test("round 472: Record: the keys written are the documented ones - the same tracks in the same order, a rotation takes the turn nearest the last (-170 after 170 keys 190)", [] {
    Editor ed;
    GameObject *root = r472_rig(ed, 3, "R472Keys");
    (void)root;
    ed.command("anim record on");
    GameObject *b0 = r472_child(ed, "B0");
    b0->set_local_position({1, 2, 3});
    ed.mark_changed_for_test("pos");
    ed.command("anim frame 10");
    b0->set_local_euler({0, 0, 170});
    ed.mark_changed_for_test("rot 170");
    ed.command("anim frame 20");
    b0->set_local_euler({0, 0, -170});
    ed.mark_changed_for_test("rot -170");
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    /* The reference, from the rules: Position keys all three axes at frame 0; Rotation all three at 10 (x, y, z = 0, 0, 170) and at 20
     * (z = 170 + remainder(-170 - 170, 360) = 190); Position and Rotation tracks in the order of the properties, axes x y z. */
    AnimationClip want;
    for (int a = 0; a < 3; a++) want.track("B0", "Position", a).set_key(0.0f, a == 0 ? 1.0f : a == 1 ? 2.0f : 3.0f);
    const float z10 = 170.0f, z20 = 170.0f + std::remainder(-170.0f - 170.0f, 360.0f);
    for (int a = 0; a < 3; a++) {
      want.track("B0", "Rotation", a).set_key(10.0f, a == 2 ? z10 : 0.0f);
      want.track("B0", "Rotation", a).set_key(20.0f, a == 2 ? z20 : 0.0f);
    }
    std::printf("    keys written:\n%s    reference:\n%s", r472_tracks(*clip).c_str(), r472_tracks(want).c_str());
    CHECK(z20 == 190.0f);
    CHECK(r472_tracks(*clip) == r472_tracks(want));
    r472_remove_clip("R472Keys");
  });

  test("round 472: Record on 2s and 3s: the keys land on the drawn frame (frame 5 on 2s is 4, 8 on 3s is 6), as before", [] {
    for (int hold = 2; hold <= 3; hold++) {
      const std::string name = "R472Hold" + std::to_string(hold);
      Editor ed;
      GameObject *root = r472_rig(ed, 3, name.c_str());
      root->get<Animation>()->hold = hold;
      ed.command("anim record on");
      const int frames[3] = {5, 8, 11};
      AnimationClip want;
      for (int i = 0; i < 3; i++) {
        ed.command("anim frame " + std::to_string(frames[i]));
        r472_child(ed, "B1")->set_local_position({0.1f * (float)(i + 1), 0.0f, 0.0f});
        ed.mark_changed_for_test("held pose");
        const float drawn = (float)((frames[i] / hold) * hold);
        want.track("B1", "Position", 0).set_key(drawn, 0.1f * (float)(i + 1));
        if (i == 0) {  // (the first edit moved y and z as well: 1 -> 0 and 0 -> 0)
          want.track("B1", "Position", 1).set_key(drawn, 0.0f);
          want.track("B1", "Position", 2).set_key(drawn, 0.0f);
        }
        else {
          want.track("B1", "Position", 1).set_key(drawn, 0.0f);
          want.track("B1", "Position", 2).set_key(drawn, 0.0f);
        }
      }
      const AnimationClipPtr clip = ed.anim_clip_for_test();
      CHECK(clip != nullptr);
      if (!clip) return;
      std::printf("    on %ds: %s", hold, r472_tracks(*clip).c_str());
      const AnimTrack *x = clip->find("B1", "Position", 0);
      CHECK(x && x->keys.size() >= 2 && x->keys[0].frame == (float)((5 / hold) * hold));
      for (const AnimKey &k : x ? x->keys : std::vector<AnimKey>{}) CHECK(std::fmod(k.frame, (float)hold) == 0.0f);
      r472_remove_clip(name.c_str());
    }
  });

  test("round 472: Record: a long run of edits (positions, turns across +-180, scales, two objects at once, many frames) keys the same as the same edits with Record toggled off and on before each - a full snapshot every time", [] {
    std::string text[2];
    for (int forced = 0; forced < 2; forced++) {
      const std::string name = forced ? "R472SeqB" : "R472SeqA";
      Editor ed;
      r472_rig(ed, 12, name.c_str());
      ed.command("anim record on");
      uint32_t seed = 90210;
      auto rnd = [&] {
        seed = seed * 1664525u + 1013904223u;
        return (float)(seed >> 8) / 16777216.0f;
      };
      for (int i = 0; i < 160; i++) {
        if (forced) ed.command("anim record off"), ed.command("anim record on");
        ed.command("anim frame " + std::to_string((i * 7) % 41));
        const int n = rnd() < 0.2f ? 2 : 1;
        for (int e = 0; e < n; e++) {
          GameObject *g = r472_child(ed, ("B" + std::to_string((int)(rnd() * 12.0f) % 12)).c_str());
          const int kind = (int)(rnd() * 3.0f) % 3;
          if (kind == 0) g->set_local_position({rnd() * 4 - 2, rnd() * 4 - 2, rnd() * 4 - 2});
          else if (kind == 1) g->set_local_euler({rnd() * 360 - 180, rnd() < 0.5f ? 170.0f + rnd() * 9 : -170.0f - rnd() * 9, rnd() * 80 - 40});
          else g->set_local_scale({0.5f + rnd(), 0.5f + rnd(), 0.5f + rnd()});
        }
        ed.mark_changed_for_test("R472 seq");
        if (i % 9 == 0) ed.step_frame_headless();
      }
      const AnimationClipPtr clip = ed.anim_clip_for_test();
      CHECK(clip != nullptr);
      if (clip) text[forced] = r472_tracks(*clip);
      r472_remove_clip(name.c_str());
    }
    std::printf("    %zu bytes of keys; the forced run's %zu\n", text[0].size(), text[1].size());
    CHECK(!text[0].empty() && text[0] == text[1]);
  });

  test("round 472: Record: moving one object in a rig of 300 reads about one object, not 300; nothing moved reads none", [] {
    Editor ed;
    r472_rig(ed, 300, "R472Many");
    ed.command("anim record on");
    r472_commit(ed);
    ed.mark_changed_for_test("nothing moved");
    CHECK(ed.record_objects_read_for_test() == 0);
    const uint64_t t0 = ed.record_reads_total_for_test();
    r472_child(ed, "B17")->set_local_position({3, 3, 3});
    ed.mark_changed_for_test("one moved");
    const uint64_t one = ed.record_objects_read_for_test();
    r472_child(ed, "B17")->set_local_position({3, 4, 3});
    r472_child(ed, "B200")->set_local_position({5, 5, 5});
    r472_child(ed, "B201")->set_local_euler({0, 20, 0});
    ed.mark_changed_for_test("three moved");
    const uint64_t three = ed.record_objects_read_for_test();
    std::printf("    one moved: %llu read; three moved: %llu read; %llu in all\n", (unsigned long long)one, (unsigned long long)three, (unsigned long long)(ed.record_reads_total_for_test() - t0));
    CHECK(one >= 1 && one <= 3);
    CHECK(three >= 3 && three <= 6);
    CHECK(ed.record_reads_total_for_test() - t0 <= 9);
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("B17", "Position", 1) && clip->find("B200", "Position", 0) && clip->find("B201", "Rotation", 1) && !clip->find("B18", "Position", 0));
    r472_remove_clip("R472Many");
  });

  test("round 472: Record: undo brings the clip's text back byte for byte, redo puts the keys back", [] {
    Editor ed;
    r472_rig(ed, 4, "R472Undo");
    ed.command("anim key B1 Position 0 0 0.25");
    r472_commit(ed);
    ed.command("anim record on");
    ed.command("anim frame 8");
    r472_commit(ed);
    const std::string t0 = save_clip_text(*ed.anim_clip_for_test());
    for (int k = 0; k < 20; k++) {
      r472_child(ed, "B1")->set_local_position({0.25f + 0.1f * (float)k, 1.0f, 0.0f});
      r472_child(ed, "B2")->set_local_euler({0, 0, 10.0f * (float)k});
      ed.mark_changed_for_test("R472 undo");
    }
    r472_commit(ed);
    const std::string t1 = save_clip_text(*ed.anim_clip_for_test());
    CHECK(t1 != t0);
    ed.command("undo");
    r472_commit(ed);
    const std::string back = save_clip_text(*ed.anim_clip_for_test());
    CHECK(back == t0);
    ed.command("redo");
    r472_commit(ed);
    const std::string again = save_clip_text(*ed.anim_clip_for_test());
    CHECK(again == t1);
    r472_remove_clip("R472Undo");
  });

  test("round 472: Record: an object added under the root while recording is not keyed when Record first sees it, but is keyed when it moves after that", [] {
    Editor ed;
    r472_rig(ed, 3, "R472New");
    ed.command("anim record on");
    r472_commit(ed);
    GameObject *root = ed.scene().find_by_name("R472New");
    GameObject *c = ed.scene().create("Late", root);
    c->set_local_position({7, 7, 7});
    ed.mark_changed_for_test("a new object");
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    CHECK(clip->tracks.empty());
    c->set_local_position({8, 7, 7});
    ed.mark_changed_for_test("it moves");
    const AnimTrack *t = clip->find("Late", "Position", 0);
    CHECK(t && t->keys.size() == 1 && t->keys[0].value == 8.0f);
    r472_remove_clip("R472New");
  });

  test("round 472: Record: IK-driven bones are not keyed, the handle that drives them is", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    r472_remove_clip("Humanoid");
    ed.command("rig humanoid");
    GameObject *root = ed.scene().find_by_name("Humanoid");
    GameObject *target = ed.scene().find_by_name("LeftHandIK");
    CHECK(root && target);
    if (!root || !target) return;
    ed.command("select Humanoid");
    ed.step_frame_headless();
    ed.command("anim new");
    ed.command("anim record on");
    r472_commit(ed);
    target->set_world_position(target->world_position() + Vec3(0.1f, -0.2f, 0.15f));
    ed.mark_changed_for_test("move the handle");
    r472_commit(ed);
    ed.mark_changed_for_test("a pass after the solve moved the arm");
    r472_commit(ed);
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    int driven = 0, bones = 0;
    for (const AnimTrack &t : clip->tracks) {
      GameObject *g = anim_target(*root, t.path);
      if (g && g->get<Bone>()) bones++;
      if (g && g->get<Bone>() && ik_drives(ed.scene(), *g)) driven++;
    }
    const AnimTrack *tp = clip->find(anim_path(*root, *target), "Position", 0);
    std::printf("    %zu tracks; %d on IK-driven bones; handle Position %s\n", clip->tracks.size(), driven, tp ? "keyed" : "not keyed");
    CHECK(driven == 0);
    CHECK(tp && !tp->keys.empty());
    r472_remove_clip("Humanoid");
  });

  test("round 472: Record, edge cases: an object deleted mid-record, one renamed, one moved in the Hierarchy: no crash, no stray keys, the rest keeps recording", [] {
    Editor ed;
    r472_rig(ed, 8, "R472Edge");
    ed.command("anim record on");
    r472_commit(ed);
    GameObject *root = ed.scene().find_by_name("R472Edge");
    r472_child(ed, "B1")->set_local_position({1, 1, 1});
    ed.mark_changed_for_test("B1");
    ed.scene().destroy(r472_child(ed, "B3"));  // (deleted mid-record)
    ed.mark_changed_for_test("B3 gone");
    r472_child(ed, "B4")->name = "Renamed";
    ed.mark_changed_for_test("B4 renamed");
    GameObject *b5 = r472_child(ed, "B5"), *b6 = r472_child(ed, "B6");
    ed.scene().set_parent(b5, b6, -1, false);  // (under a sibling, its numbers as they were)
    ed.mark_changed_for_test("B5 under B6");
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    std::printf("    after the deletion, rename and reparent: %zu track(s)\n%s", clip->tracks.size(), r472_tracks(*clip).c_str());
    for (const AnimTrack &t : clip->tracks) CHECK(t.path == "B1");  // (only the one that moved)
    r472_child(ed, "Renamed")->set_local_position({2, 2, 2});
    b5->set_local_position({3, 3, 3});
    ed.mark_changed_for_test("moves after");
    CHECK(clip->find("Renamed", "Position", 0) != nullptr && clip->find("B6/B5", "Position", 0) != nullptr);
    /* Out of the root: not recorded any more, nothing crashes. */
    GameObject *out = ed.scene().create("Outside");
    ed.scene().set_parent(b6, out, -1, false);
    ed.mark_changed_for_test("B6 out of the root");
    b6->set_local_position({9, 9, 9});
    ed.mark_changed_for_test("B6 moves outside");
    for (const AnimTrack &t : clip->tracks) CHECK(t.path.rfind("B6", 0) != 0 || t.path == "B6/B5");
    CHECK(clip->find("B6", "Position", 0) == nullptr);
    /* And back in: just looked at. */
    ed.scene().set_parent(b6, root, -1, false);
    ed.mark_changed_for_test("B6 back");
    CHECK(clip->find("B6", "Position", 0) == nullptr);
    r472_remove_clip("R472Edge");
  });

  test("round 472: Record, edge cases: undo and redo replacing the scene's objects with Record on, then the next edit is keyed exactly as typed", [] {
    Editor ed;
    r472_rig(ed, 5, "R472Rep");
    ed.command("anim record on");
    ed.command("anim frame 4");
    r472_commit(ed);
    r472_child(ed, "B2")->set_local_position({2, 2, 2});
    ed.mark_changed_for_test("first edit");
    r472_commit(ed);
    ed.command("undo");
    r472_commit(ed);
    ed.command("redo");
    r472_commit(ed);
    std::printf("    Record after undo and redo: %s, Preview %s\n", ed.anim_record_for_test() ? "on" : "off", ed.anim_preview_for_test() ? "on" : "off");
    ed.command("anim record on");  // (undo may have turned it off: either way it is on now, looking at the objects as they are)
    r472_commit(ed);
    const AnimationClipPtr before = ed.anim_clip_for_test();
    CHECK(before != nullptr);
    if (!before) return;
    const std::string t0 = r472_tracks(*before);
    ed.mark_changed_for_test("nothing moved");
    CHECK(r472_tracks(*ed.anim_clip_for_test()) == t0);  // (no key out of a stale remembered pose)
    r472_child(ed, "B4")->set_local_position({4, 4, 4});
    ed.mark_changed_for_test("after the redo");
    const AnimTrack *t = ed.anim_clip_for_test()->find("B4", "Position", 0);
    CHECK(t && t->keys.size() >= 1 && t->keys.back().value == 4.0f && t->keys.back().frame == 4.0f);
    r472_remove_clip("R472Rep");
  });

  test("round 472: Record, edge cases: a clip or a root changed: the edit goes to the clip it was made under, the other clip is untouched", [] {
    Editor ed;
    r472_rig(ed, 3, "R472X");
    GameObject *y = ed.scene().create("R472Y");
    r472_remove_clip("R472Y");
    ed.scene().create("B7", y);
    ed.command("select R472Y");
    ed.step_frame_headless();
    ed.command("anim new");
    r472_commit(ed);
    const AnimationClipPtr cy = ed.anim_clip_for_test();
    ed.command("select R472X");
    ed.step_frame_headless();
    const AnimationClipPtr cx = ed.anim_clip_for_test();
    CHECK(cx && cy && cx != cy);
    if (!cx || !cy) return;
    ed.command("anim record on");
    r472_commit(ed);
    r472_child(ed, "B1")->set_local_position({5, 5, 5});
    ed.mark_changed_for_test("X edit");
    const std::string x1 = r472_tracks(*cx), y0 = r472_tracks(*cy);
    CHECK(cx->find("B1", "Position", 0) && cy->tracks.empty());
    ed.command("select R472Y");
    r472_commit(ed);
    ed.command("anim record on");
    r472_commit(ed);
    r472_child(ed, "B7")->set_local_position({6, 6, 6});
    ed.mark_changed_for_test("Y edit");
    CHECK(r472_tracks(*cx) == x1);
    CHECK(cy->find("B7", "Position", 0) != nullptr && cy->find("B1", "Position", 0) == nullptr);
    ed.command("select R472X");
    r472_commit(ed);
    ed.command("anim record on");
    r472_commit(ed);
    ed.mark_changed_for_test("back on X, nothing moved");
    CHECK(r472_tracks(*cx) == x1);
    CHECK(cy->find("B7", "Position", 0) != nullptr && r472_tracks(*cy) != y0);
    r472_remove_clip("R472X");
    r472_remove_clip("R472Y");
  });

  test("round 472: Record: a shape weight that moved makes its BlendShape track (the one that did not move makes none); a light's intensity already animated is keyed", [] {
    Editor ed;
    GameObject *root = r472_rig(ed, 2, "R472Num");
    GameObject *mesh = ed.scene().create("Face", root);
    MeshPtr m = std::make_shared<Mesh>(*primitives::cube());
    m->shape_keys.push_back(ShapeKey{"Smile", std::vector<Vec3>(m->vert_count(), Vec3(0.0f, 0.1f, 0.0f))});
    m->shape_keys.push_back(ShapeKey{"Blink", std::vector<Vec3>(m->vert_count(), Vec3(0.1f, 0.0f, 0.0f))});
    m->touch();
    mesh->add<MeshFilter>()->mesh = m;
    MeshRenderer *mr = mesh->add<MeshRenderer>();
    GameObject *lamp = ed.scene().create("Lamp", root);
    Light *light = lamp->add<Light>();
    light->intensity = 1.0f;
    ed.mark_changed_for_test("R472 face and lamp");
    r472_commit(ed);
    ed.command("anim key Lamp Light.Intensity 0 0 1");
    ed.command("anim record on");
    ed.command("anim frame 10");
    r472_commit(ed);
    mr->set_shape_weight("Smile", 0.5f);
    light->intensity = 3.0f;
    ed.mark_changed_for_test("smile and brighten");
    const AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    const AnimTrack *smile = clip->find("Face", "MeshRenderer.BlendShape/Smile", 0), *blink = clip->find("Face", "MeshRenderer.BlendShape/Blink", 0), *lum = clip->find("Lamp", "Light.Intensity", 0);
    std::printf("    Smile %s, Blink %s, intensity keys %zu\n", smile ? "keyed" : "no track", blink ? "keyed" : "no track", lum ? lum->keys.size() : (size_t)0);
    CHECK(smile && smile->keys.size() == 1 && smile->keys[0].frame == 10.0f && smile->keys[0].value == 0.5f);
    CHECK(blink == nullptr);
    CHECK(lum && lum->keys.size() == 2 && lum->keys[1].frame == 10.0f && lum->keys[1].value == 3.0f);
    CHECK(clip->find("Lamp", "Light.Range", 0) == nullptr);  // (a number nobody animated: no track)
    r472_remove_clip("R472Num");
  });

  test("round 472: a clip with 23, 24 and 25 and more tracks finds the first track of a (path, property, axis), duplicates included, as a walk would - after tracks are added, removed, swapped, kept by touch_keys, or the clip loaded from text", [] {
    auto all_agree = [](AnimationClip &c, const char *what) {
      size_t bad = 0;
      for (int p = 0; p < 16; p++)
        for (const char *prop : {"Position", "Rotation", "Scale", "Light.Intensity"})
          for (int a = 0; a < 3; a++) {
            const std::string path = "P" + std::to_string(p);
            if (c.find(path, prop, a) != r472_ref_find(c, path, prop, a)) bad++;
          }
      if (c.find("", "Position", 0) != r472_ref_find(c, "", "Position", 0)) bad++;  // (a miss)
      if (bad) std::printf("    %s: %zu lookups differ from a walk\n", what, bad);
      return bad == 0;
    };
    for (size_t n : {23u, 24u, 25u, 40u, 120u}) {
      AnimationClip c;
      static const char *props[3] = {"Position", "Rotation", "Scale"};
      for (size_t i = 0; i < n; i++) c.tracks.push_back({"P" + std::to_string(i % 13), props[i % 3], (int)((i / 3) % 3), {}});
      c.touch();
      if (n > 24) {  // duplicates: the same name again further down, with other keys - the lowest index must win
        c.tracks.push_back({c.tracks[20].path, c.tracks[20].property, c.tracks[20].axis, {}});
        c.tracks.back().keys.push_back(AnimKey{});
        c.tracks.push_back({c.tracks[5].path, c.tracks[5].property, c.tracks[5].axis, {}});
        c.touch();
        CHECK(c.find(c.tracks[5].path, c.tracks[5].property, c.tracks[5].axis) == &c.tracks[5]);
      }
      CHECK(all_agree(c, "built"));
      CHECK(all_agree(c, "again"));
      /* A track made through track() is found at once and does not disturb the rest. */
      const size_t before = c.tracks.size();
      AnimTrack &made = c.track("P14", "Light.Intensity", 1);
      CHECK(c.tracks.size() == before + 1 && &made == &c.tracks.back() && c.find("P14", "Light.Intensity", 1) == &c.tracks.back());
      CHECK(&c.track("P14", "Light.Intensity", 1) == &c.tracks.back() && c.tracks.size() == before + 1);
      CHECK(all_agree(c, "after track()"));
      /* Keys only: touch_keys keeps the index, the answers hold. */
      c.tracks[2].set_key(1.0f, 2.0f);
      c.touch_keys();
      CHECK(all_agree(c, "after touch_keys"));
      /* Removed: the first of a duplicate pair goes, the second takes over. */
      c.tracks.erase(c.tracks.begin() + 5);
      c.touch();
      CHECK(all_agree(c, "after erase"));
      /* Swapped (a reorder): the lowest index wins again. */
      std::swap(c.tracks[3], c.tracks[c.tracks.size() - 2]);
      c.touch();
      CHECK(all_agree(c, "after swap"));
      /* Loaded from text, and looked up. */
      AnimationClip loaded;
      CHECK(load_clip_text(save_clip_text(c), loaded));
      CHECK(loaded.tracks.size() == c.tracks.size());
      CHECK(all_agree(loaded, "loaded"));
      CHECK(load_clip_text(save_clip_text(c), c));  // (into itself: the same clip object, new tracks)
      CHECK(all_agree(c, "reloaded in place"));
      AnimationClip copy = c;  // (a copy starts with no index of its own)
      CHECK(all_agree(copy, "copy"));
    }
  });
}

/* ---- Round 472: playback and scrubbing ---- */

static GameObject *r472_build_rig(Scene &s, const std::string &name) {
  GameObject *root = s.create(name);
  GameObject *hips = s.create("Hips", root);
  hips->add<Bone>();
  GameObject *spine = s.create("Spine", hips);
  spine->add<Bone>();
  spine->set_local_position({0, 0.5f, 0});
  GameObject *mesh = s.create("Mesh", root);
  MeshPtr m = std::make_shared<Mesh>(*primitives::cube());
  m->shape_keys.push_back(ShapeKey{"Smile", std::vector<Vec3>(m->vert_count(), Vec3(0.0f, 0.1f, 0.0f))});
  m->shape_keys.push_back(ShapeKey{"Blink", std::vector<Vec3>(m->vert_count(), Vec3(0.1f, 0.0f, 0.0f))});
  m->touch();
  mesh->add<MeshFilter>()->mesh = m;
  mesh->add<MeshRenderer>()->materials = {make_material("R472 mat", Vec3(0.5f))};
  s.create("Lamp", root)->add<Light>();
  s.create("Prop", root);
  return root;
}

static AnimationClip r472_build_clip() {
  AnimationClip c;
  c.name = "R472";
  for (int a = 0; a < 3; a++) {
    c.track("Hips", "Position", a).set_key(0.0f, 0.1f * (float)a);
    c.track("Hips", "Position", a).set_key(30.0f, 1.0f + 0.5f * (float)a);
  }
  c.track("Hips/Spine", "Rotation", 2).set_key(0.0f, 0.0f);
  c.track("Hips/Spine", "Rotation", 2).set_key(30.0f, 90.0f);
  c.track("Hips/Spine", "Rotation", 0).set_key(0.0f, 10.0f);
  c.track("Hips/Spine", "Rotation", 0).set_key(30.0f, -20.0f);
  c.track("Hips/Spine", "Scale", 1).set_key(0.0f, 1.0f);
  c.track("Hips/Spine", "Scale", 1).set_key(30.0f, 2.0f);
  c.track("Mesh", "MeshRenderer.BlendShape/Smile", 0).set_key(0.0f, 0.0f);
  c.track("Mesh", "MeshRenderer.BlendShape/Smile", 0).set_key(30.0f, 1.0f);
  c.track("Mesh", "MeshRenderer.BlendShape/Blink", 0).set_key(0.0f, 1.0f);
  c.track("Mesh", "MeshRenderer.BlendShape/Blink", 0).set_key(30.0f, 0.0f);
  c.track("Mesh", "Material 0.Roughness", 0).set_key(0.0f, 0.2f);
  c.track("Mesh", "Material 0.Roughness", 0).set_key(30.0f, 0.9f);
  c.track("Lamp", "Light.Intensity", 0).set_key(0.0f, 0.5f);
  c.track("Lamp", "Light.Intensity", 0).set_key(30.0f, 4.0f);
  AnimTrack &act = c.track("Prop", "Active", 0);
  act.set_key(0.0f, 1.0f, AnimConstant);
  act.set_key(15.0f, 0.0f, AnimConstant);
  act.set_key(30.0f, 1.0f, AnimConstant);
  c.touch();
  return c;
}

/* Every number the clip can write on every object, in scene order. */
static std::vector<float> r472_pose(Scene &s) {
  std::vector<float> v;
  s.for_each([&](GameObject &g) {
    const Transform &t = g.local();
    for (int a = 0; a < 3; a++) v.push_back(t.position[a]);
    for (int a = 0; a < 3; a++) v.push_back(t.euler_hint[a]);
    for (int a = 0; a < 3; a++) v.push_back(t.scale[a]);
    v.push_back(t.rotation.x), v.push_back(t.rotation.y), v.push_back(t.rotation.z), v.push_back(t.rotation.w);
    v.push_back(g.active ? 1.0f : 0.0f);
    if (const Light *l = g.get<Light>()) v.push_back(l->intensity);
    if (const MeshRenderer *mr = g.get<MeshRenderer>()) {
      if (!mr->materials.empty() && mr->materials[0]) v.push_back(mr->materials[0]->roughness);
      v.push_back((float)mr->shape_weights.size());
      for (const auto &kv : mr->shape_weights) v.push_back(kv.second);
    }
  });
  return v;
}

/* The scene posed by `clip` (with whatever it has kept) and by a fresh copy of it on a twin of the scene, from the same start:
 * every number equal to the bit. */
static bool r472_pose_matches(Scene &s, GameObject &root, const AnimationClip &clip, float frame, const char *what, int hold = 1) {
  std::unique_ptr<Scene> twin;
  {
    edit_epoch::Moved quiet;  // (a clone bumps the structure stamp: that would rebind the clip under test and hide a stale binding)
    twin = s.clone();
  }
  GameObject *r2 = twin->find(root.id);
  if (!r2) {
    std::printf("    %s: the twin has no root with id %llu\n", what, (unsigned long long)root.id);
    return false;
  }
  const AnimationClip fresh = clip;  // (a copy starts with no bindings and no index)
  {
    edit_epoch::Moved quiet;  // (the twin's writes are moves: they must not look like a structure change to the bindings under test)
    apply_clip(fresh, *r2, frame, hold);
  }
  apply_clip(clip, root, frame, hold);
  const std::vector<float> a = r472_pose(s), b = r472_pose(*twin);
  const bool same = a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
  if (!same) {
    size_t first = 0;
    while (first < a.size() && first < b.size() && std::memcmp(&a[first], &b[first], sizeof(float)) == 0) first++;
    std::printf("    %s at frame %g: posed differently from a fresh copy (%zu vs %zu numbers; first difference at %zu: %g vs %g)\n", what, frame, a.size(), b.size(), first,
                first < a.size() ? a[first] : 0.0f, first < b.size() ? b[first] : 0.0f);
  }
  {
    edit_epoch::Moved quiet;
    twin.reset();
  }
  return same;
}

static void tests_round472_playback() {
  test("round 472: scrubbing and playing 100 frames builds the clip's bindings once while the clip and the scene's structure hold; five roots on one clip build five", [] {
    Scene s;
    GameObject *root = r472_build_rig(s, "Rig");
    const AnimationClip clip = r472_build_clip();
    const uint64_t b0 = clip_binding_builds();
    for (int f = 0; f < 100; f++) apply_clip(clip, *root, (float)(f % 31));
    CHECK(clip_binding_builds() - b0 == 1);
    for (int f = 0; f < 100; f++) apply_clip(clip, *root, (float)f * 0.37f);  // (played: fractional frames, looping past the end)
    CHECK(clip_binding_builds() - b0 == 1);
    GameObject *roots[5];
    for (int i = 0; i < 5; i++) roots[i] = r472_build_rig(s, "Crowd" + std::to_string(i));
    const uint64_t c0 = clip_binding_builds();
    for (int round = 0; round < 3; round++)
      for (int i = 0; i < 5; i++) apply_clip(clip, *roots[i], (float)(round * 5 + i));
    std::printf("    100 + 100 frames: %llu build(s); five roots, three rounds: %llu\n", (unsigned long long)(clip_binding_builds() - b0), (unsigned long long)(clip_binding_builds() - c0));
    CHECK(clip_binding_builds() - c0 == 5);
  });

  test("round 472: playback poses every bone, blend shape, light intensity, material field and Active exactly as a fresh, unbound copy of the clip does, to the bit, over a scrub and a jump back", [] {
    Scene s;
    GameObject *root = r472_build_rig(s, "Rig");
    const AnimationClip clip = r472_build_clip();
    size_t bad = 0;
    for (int f = 0; f <= 60; f += 3) bad += !r472_pose_matches(s, *root, clip, (float)f * 0.5f, "scrub");
    for (float f : {29.5f, 3.0f, 0.0f, 31.0f, 15.0f, 14.99f, 7.25f}) bad += !r472_pose_matches(s, *root, clip, f, "jump");
    bad += !r472_pose_matches(s, *root, clip, 7.0f, "on 2s", 2);
    bad += !r472_pose_matches(s, *root, clip, 9.0f, "on 3s", 3);
    CHECK(bad == 0);
    /* And it did pose something: Active off at 20, the lamp bright at 30. */
    apply_clip(clip, *root, 20.0f);
    CHECK(!s.find_by_name("Prop")->active);
    apply_clip(clip, *root, 30.0f);
    CHECK(s.find_by_name("Prop")->active && std::fabs(s.find_by_name("Lamp")->get<Light>()->intensity - 4.0f) < 1e-5f);
  });

  test("round 472: a track naming a missing object, two siblings with one name, an object renamed, reparented, deleted or added between applies, all pose as a fresh copy does", [] {
    Scene s;
    GameObject *root = r472_build_rig(s, "Rig");
    AnimationClip clip = r472_build_clip();
    clip.track("Ghost", "Position", 0).set_key(0.0f, 1.0f);
    clip.track("Ghost", "Position", 0).set_key(30.0f, 5.0f);
    clip.track("Hips/Nobody", "Scale", 0).set_key(0.0f, 3.0f);
    clip.touch();
    size_t bad = 0;
    auto check = [&](float f, const char *what) { bad += !r472_pose_matches(s, *root, clip, f, what); };
    check(5.0f, "missing objects");
    check(10.0f, "missing objects again");
    GameObject *ghost = s.create("Ghost", root);  // (added: the track that named nothing has its object)
    check(12.0f, "Ghost added");
    CHECK(ghost->local().position.x > 1.0f);
    GameObject *twin_hips = s.create("Hips", root);  // (two siblings with one name: the first is driven)
    twin_hips->set_local_position({100, 100, 100});
    check(14.0f, "two Hips");
    CHECK(twin_hips->local().position.x == 100.0f);
    s.destroy(s.find_by_name("Spine"));  // (deleted: the track finds none under the first Hips)
    check(16.0f, "Spine deleted");
    GameObject *hips = root->children[0];
    CHECK(hips->name == "Hips");
    hips->name = "Hips2";  // (renamed by a plain write: the tracks that named it find nothing; the second Hips takes over)
    check(18.0f, "Hips renamed");
    check(19.0f, "Hips renamed again");
    hips->name = "Hips";
    check(20.0f, "Hips named back");
    s.set_parent(twin_hips, hips, -1, false);  // (reparented under the first one: Hips/Hips exists now, root's second Hips is gone)
    check(22.0f, "a Hips under Hips");
    s.set_parent(twin_hips, root, -1, false);
    check(24.0f, "put back");
    CHECK(bad == 0);
  });

  /* (This and the 'Hips named back' step above failed at first: the kept bindings checked only the objects they had
   * bound, so a name written with no stamp bump was missed. They now carry a signature of every object under the root.) */
  test("round 472: an object renamed into the name a track could not find (a plain write, no editor) is driven on the next apply, as a fresh copy does", [] {
    Scene s;
    GameObject *root = r472_build_rig(s, "Rig");
    AnimationClip clip = r472_build_clip();
    clip.track("Wanted", "Position", 0).set_key(0.0f, 1.0f);
    clip.track("Wanted", "Position", 0).set_key(30.0f, 5.0f);
    clip.touch();
    s.create("Spare", root);  // (an object no track names: it is not among the bound ones, so a rename of it is what the stamp alone must catch)
    apply_clip(clip, *root, 3.0f);  // (bound: "Wanted" names nothing)
    s.find_by_name("Spare")->name = "Wanted";  // (a plain write: nothing bumped the structure stamp)
    CHECK(r472_pose_matches(s, *root, clip, 6.0f, "Spare renamed Wanted"));
    CHECK(s.find_by_name("Wanted")->local().position.x > 1.0f);  // (a fresh copy poses it: so must the kept bindings)
  });

  test("round 472: the same rename followed by the structure bump the editor's rename makes (mark_changed) is driven on the next apply", [] {
    Scene s;
    GameObject *root = r472_build_rig(s, "Rig");
    AnimationClip clip = r472_build_clip();
    clip.track("Wanted", "Position", 0).set_key(0.0f, 1.0f);
    clip.track("Wanted", "Position", 0).set_key(30.0f, 5.0f);
    clip.touch();
    s.create("Spare", root);
    apply_clip(clip, *root, 3.0f);
    s.find_by_name("Spare")->name = "Wanted";
    edit_epoch::bump();
    CHECK(r472_pose_matches(s, *root, clip, 6.0f, "Spare renamed Wanted, bumped"));
    CHECK(s.find_by_name("Wanted")->local().position.x > 1.0f);
  });

  test("round 472: a mesh whose shape keys were reordered or removed between applies: the blend shape tracks follow the names, not the old indices", [] {
    Scene s;
    GameObject *root = r472_build_rig(s, "Rig");
    const AnimationClip clip = r472_build_clip();
    size_t bad = 0;
    bad += !r472_pose_matches(s, *root, clip, 10.0f, "bound");
    GameObject *mesh = s.find_by_name("Mesh");
    MeshFilter *mf = mesh->get<MeshFilter>();
    auto m = std::make_shared<Mesh>(*mf->mesh);
    std::swap(m->shape_keys[0], m->shape_keys[1]);  // (Blink, Smile)
    m->touch();
    mf->mesh = m;
    bad += !r472_pose_matches(s, *root, clip, 12.0f, "reordered");
    auto m2 = std::make_shared<Mesh>(*mf->mesh);
    m2->shape_keys.erase(m2->shape_keys.begin());  // (Blink gone: Smile moves to index 0, the track for Blink names nothing)
    m2->touch();
    mf->mesh = m2;
    bad += !r472_pose_matches(s, *root, clip, 14.0f, "one removed");
    auto m3 = std::make_shared<Mesh>(*mf->mesh);
    m3->shape_keys.clear();
    m3->touch();
    mf->mesh = m3;
    bad += !r472_pose_matches(s, *root, clip, 16.0f, "all removed");
    CHECK(bad == 0);
    const MeshRenderer *mr = mesh->get<MeshRenderer>();
    CHECK(mr->shape_weight("Smile") >= 0.0f);
  });

  test("round 472: the same clip on 40 roots (past the 32 a clip keeps bindings for) poses every one as a fresh copy does, round after round", [] {
    Scene s;
    const AnimationClip clip = r472_build_clip();
    std::vector<GameObject *> roots;
    for (int i = 0; i < 40; i++) roots.push_back(r472_build_rig(s, "Crowd" + std::to_string(i)));
    size_t bad = 0;
    const uint64_t b0 = clip_binding_builds();
    for (int round = 0; round < 3; round++)
      for (int i = 0; i < 40; i++) bad += !r472_pose_matches(s, *roots[(size_t)i], clip, (float)((i * 3 + round * 7) % 31), "crowd");
    std::printf("    40 roots, 3 rounds: %llu builds (evictions rebuild; the poses are what is pinned)\n", (unsigned long long)(clip_binding_builds() - b0));
    CHECK(bad == 0);
  });

  test("round 472: two roots, each with its own clip carrying blend-shape, Active and light tracks, applied alternately for 100 frames build the bindings twice in all; an object made or renamed between applies still rebinds", [] {
    Scene s;
    GameObject *ra = r472_build_rig(s, "RigA"), *rb = r472_build_rig(s, "RigB");
    const AnimationClip ca = r472_build_clip(), cb = r472_build_clip();
    const uint64_t b0 = clip_binding_builds();
    for (int f = 0; f < 100; f++) {
      apply_clip(ca, *ra, (float)(f % 31));
      apply_clip(cb, *rb, (float)((f * 3) % 31));
    }
    std::printf("    100 alternating frames: %llu build(s)\n", (unsigned long long)(clip_binding_builds() - b0));
    CHECK(clip_binding_builds() - b0 == 2);
    AnimationClip c2 = ca;
    c2.track("Late", "Position", 0).set_key(0.0f, 1.0f);
    c2.track("Late", "Position", 0).set_key(30.0f, 5.0f);
    c2.touch();
    apply_clip(c2, *ra, 5.0f);
    s.create("Late", ra);
    const uint64_t b1 = clip_binding_builds();
    apply_clip(c2, *ra, 10.0f);
    CHECK(clip_binding_builds() - b1 == 1 && s.find_by_name("Late")->local().position.x > 1.0f);
    CHECK(r472_pose_matches(s, *ra, c2, 10.0f, "object made"));
    s.find_by_name("Late")->name = "Later";
    CHECK(r472_pose_matches(s, *ra, c2, 12.0f, "object renamed"));
  });

  test("round 472: a clip edited between applies: a key's value changed through touch_keys keeps the bindings and shows the new value; a track added rebinds and poses it", [] {
    Scene s;
    GameObject *root = r472_build_rig(s, "Rig");
    AnimationClip clip = r472_build_clip();
    apply_clip(clip, *root, 10.0f);
    const uint64_t b0 = clip_binding_builds();
    const float before = s.find_by_name("Hips")->local().position.x;
    clip.tracks[0].keys[0].value = 7.0f;  // (Hips Position x, frame 0)
    clip.tracks[0].keys[1].value = 9.0f;
    clip.touch_keys();
    apply_clip(clip, *root, 10.0f);
    CHECK(clip_binding_builds() - b0 == 0);  // (nothing the bindings are made of changed)
    CHECK(r472_pose_matches(s, *root, clip, 10.0f, "key value changed"));
    const float after = s.find_by_name("Hips")->local().position.x;
    std::printf("    Hips x at 10: %g -> %g; builds %llu\n", before, after, (unsigned long long)(clip_binding_builds() - b0));
    CHECK(after > before + 1.0f);
    /* A key edited with no touch at all: the bindings read the track's keys live. */
    clip.tracks[0].keys[1].value = 11.0f;
    CHECK(r472_pose_matches(s, *root, clip, 10.0f, "key value changed, no touch"));
    /* A track added (touch_keys, as Record makes tracks through track()): rebound, and its object posed. */
    const uint64_t b1 = clip_binding_builds();
    AnimTrack &t = clip.track("Prop", "Position", 1);
    t.set_key(0.0f, 2.0f);
    t.set_key(30.0f, 6.0f);
    clip.touch_keys();
    apply_clip(clip, *root, 15.0f);
    CHECK(clip_binding_builds() - b1 == 1);
    CHECK(r472_pose_matches(s, *root, clip, 15.0f, "track added (touch_keys)"));
    CHECK(std::fabs(s.find_by_name("Prop")->local().position.y - 4.0f) < 1e-3f);
    /* Added with touch(), and one removed. */
    clip.track("Lamp", "Position", 0).set_key(0.0f, 8.0f);
    clip.touch();
    CHECK(r472_pose_matches(s, *root, clip, 20.0f, "track added (touch)"));
    clip.tracks.erase(clip.tracks.begin() + 2);  // (Hips Position z)
    clip.touch();
    CHECK(r472_pose_matches(s, *root, clip, 21.0f, "track removed"));
  });
}

/* ------------------------------------------------------------------------------------------------------------------
 * Round 473 (task 0449, ADR 0127): Puppet Posing's solver on a pose buffer. The goldens: the same drag solved by
 * autopose::solve_reference (the solver as it was, on the scene) and by the buffer solver, every bone compared. */
namespace {

struct R473Pose {
  std::vector<GameObject *> bones;
  std::vector<Transform> locals;
  std::vector<Vec3> heads;
  std::vector<Quat> turns;
};

R473Pose r473_pose(GameObject &arm) {
  R473Pose p;
  std::vector<GameObject *> st{&arm};
  while (!st.empty()) {
    GameObject *g = st.back();
    st.pop_back();
    for (GameObject *c : g->children) st.push_back(c);
    p.bones.push_back(g), p.locals.push_back(g->local()), p.heads.push_back(g->world_position()), p.turns.push_back(g->world_rotation());
  }
  return p;
}

void r473_restore(const R473Pose &p) {
  for (size_t i = 0; i < p.bones.size(); i++) p.bones[i]->set_local(p.locals[i]);
}

float r473_angle(Quat a, Quat b) {
  const Quat d = normalize(a * b.conjugate());
  return 2.0f * std::acos(std::min(1.0f, std::fabs(d.w))) * 57.2957795f;
}

struct R473Gap {
  float m = 0.0f, deg = 0.0f;
};

R473Gap r473_gap(const R473Pose &a, const R473Pose &b) {
  R473Gap g;
  for (size_t i = 0; i < a.bones.size() && i < b.bones.size(); i++)
    g.m = std::max(g.m, length(a.heads[i] - b.heads[i])), g.deg = std::max(g.deg, r473_angle(a.turns[i], b.turns[i]));
  return g;
}

struct R473Drag {
  const char *what, *bone;
  Vec3 by;
  bool pins;
};

/* One drag solved both ways from the same start: the reference's pose, the buffer's, and both results. */
struct R473Both {
  R473Pose ref, buf;
  autopose::Result rr, rb;
};

R473Both r473_both(Scene &s, GameObject &rig, const body::Body *body, const R473Drag &d, const autopose::Settings &st) {
  R473Both out;
  GameObject *bone = s.find_by_name(d.bone);
  std::vector<GameObject *> pins;
  if (d.pins) pins = {s.find_by_name("LeftFoot"), s.find_by_name("RightFoot")};
  const R473Pose start = r473_pose(rig);
  const Vec3 to = bone->world_position() + d.by;
  out.rr = autopose::solve_reference(rig, {{bone, to, 1.0f}}, pins, body, st);
  out.ref = r473_pose(rig);
  r473_restore(start);
  out.rb = autopose::solve(rig, {{bone, to, 1.0f}}, pins, body, st);
  out.buf = r473_pose(rig);
  r473_restore(start);
  return out;
}

const R473Drag kR473Drags[] = {
    {"the left hand, in reach", "LeftHand", Vec3(0.15f, 0.3f, 0.25f), true},
    {"the right hand, in reach", "RightHand", Vec3(-0.2f, 0.1f, 0.3f), true},
    {"the left hand, no pins", "LeftHand", Vec3(0.15f, 0.3f, 0.25f), false},
    {"the left hand, out of reach", "LeftHand", Vec3(1.2f, 0.4f, 0.0f), true},
    {"the head, forward and down", "Head", Vec3(0.0f, -0.1f, 0.35f), true},
    {"the head, no pins", "Head", Vec3(0.1f, -0.05f, 0.2f), false},
    {"the hips, a crouch with both feet pinned", "Hips", Vec3(0.0f, -0.25f, 0.0f), true},
    {"the hips, sideways past the lean's limit", "Hips", Vec3(0.6f, 0.0f, 0.0f), true},
    {"the left foot lifted (the right pinned by default)", "LeftFoot", Vec3(0.0f, 0.3f, 0.2f), false},
    {"the right foot, far forward", "RightFoot", Vec3(0.0f, 0.2f, 0.9f), false},
};

}  // namespace

static void tests_round473() {
  test("round 473: the buffer solver leaves every bone where the reference solver does (ten drags)", [&] {
    for (const R473Drag &d : kR473Drags) {
      Scene s;
      GameObject *rig = create_rig(s, false, Vec3(0.0f));
      const body::Body b = body::build(s, *rig, 75.0f);
      const R473Both r = r473_both(s, *rig, &b, d, autopose::Settings());
      const R473Gap g = r473_gap(r.ref, r.buf);
      std::printf("   %-52s %7.4f mm %7.4f deg, iterations %d / %d, %.2f -> %.2f ms, %zu writes\n", d.what, g.m * 1000.0f, g.deg, r.rr.iterations, r.rb.iterations, r.rr.ms, r.rb.ms, r.rb.writes);
      CHECK(g.m < 1e-4f);
      CHECK(g.deg < 0.01f);
      CHECK(r.rr.iterations == r.rb.iterations);
      CHECK(std::fabs(r.rr.error - r.rb.error) < 1e-4f);
      CHECK(std::fabs(r.rr.pin_error - r.rb.pin_error) < 1e-4f);
      CHECK(std::fabs(r.rr.balance - r.rb.balance) < 1e-3f);
    }
  });

  /* The editor's drag (spec scope 3 to 5): the same pose as the solver on the scene made, solved on the buffer. */
  test("round 473: an AutoPose drag of several frames ends with the bones where the reference solver puts them, writes at most a joint a frame and the hips, and builds the buffer once", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    const std::string name = create_rig(ed.scene(), false, Vec3(0.0f))->name;
    ed.mark_changed_for_test("Add the rig");
    ed.command("autopose on");
    GameObject *rig = ed.scene().find_by_name(name);
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    CHECK(rig && hand);
    if (!rig || !hand) return;
    Scene s2;  // (the same rig, solved by the reference from the same start)
    GameObject *rig2 = create_rig(s2, false, Vec3(0.0f));
    const body::Body body2 = body::build(s2, *rig2, rig2->get<Armature>()->body_mass);
    std::vector<GameObject *> pins2{s2.find_by_name("LeftFoot"), s2.find_by_name("RightFoot")};
    const Vec3 at = hand->world_position();
    const Vec3 steps[] = {Vec3(0.05f, 0.1f, 0.1f), Vec3(0.1f, 0.2f, 0.2f), Vec3(0.15f, 0.3f, 0.25f)};
    const size_t joints = autopose::build_rig(*rig).joints.size();
    for (const Vec3 &d : steps) {
      const uint64_t w0 = pose_counts().solver_writes;
      CHECK(ed.autopose_frame_for_test(hand->id, at + d));
      CHECK(pose_counts().solver_writes - w0 <= joints + 1);
    }
    CHECK(ed.autopose_buffer_builds_for_test() == 1);
    const R473Pose got = r473_pose(*rig);
    GameObject *hand2 = s2.find_by_name("LeftHand");
    autopose::solve_reference(*rig2, {{hand2, hand2->world_position() + steps[2], 1.0f}}, pins2, &body2, autopose::Settings());
    const R473Pose want = r473_pose(*rig2);
    R473Gap g;  // (the bones: the drag also moves the IK targets and poles, which the solver alone does not)
    for (size_t i = 0; i < want.bones.size() && i < got.bones.size(); i++)
      if (want.bones[i]->get<Bone>())
        g.m = std::max(g.m, length(want.heads[i] - got.heads[i])), g.deg = std::max(g.deg, r473_angle(want.turns[i], got.turns[i]));
    std::printf("    the editor's drag against the reference: %.4f mm, %.4f deg (hands %.3f %.3f %.3f / %.3f %.3f %.3f, want %.3f %.3f %.3f)\n", g.m * 1000.0f, g.deg,
                hand->world_position().x, hand->world_position().y, hand->world_position().z, hand2->world_position().x, hand2->world_position().y,
                hand2->world_position().z, at.x + steps[2].x, at.y + steps[2].y, at.z + steps[2].z);
    CHECK(g.m < 1e-4f && g.deg < 0.01f);
    CHECK(length(hand->world_position() - (at + steps[2])) < 0.02f);
    ed.autopose_release_for_test();
  });

  test("round 473: a drag frame after an undo, a bone made or destroyed or renamed mid-drag poses the body again from a buffer built for the scene now open", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    const std::string name = create_rig(ed.scene(), false, Vec3(0.0f))->name;
    ed.mark_changed_for_test("Add the rig");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    ed.command("autopose on");
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    CHECK(hand != nullptr);
    if (!hand) return;
    const uint64_t hand_id = hand->id;
    const Vec3 at = hand->world_position();
    CHECK(ed.autopose_frame_for_test(hand_id, at + Vec3(0.1f, 0.2f, 0.2f)));
    ed.autopose_release_for_test();  // (the first drag's undo step)
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    CHECK(ed.autopose_frame_for_test(hand_id, at + Vec3(0.1f, 0.2f, 0.2f)));  // (a second drag, under way)
    CHECK(ed.autopose_buffer_builds_for_test() == 2);
    ed.command("undo");  // (the scene is a copy now: the same bones, other objects)
    ed.step_frame_headless();
    ed.command("create Cube");  // (an edit: the swapped-out scene is freed)
    ed.mark_changed_for_test("A cube");
    CHECK(ed.autopose_frame_for_test(hand_id, at + Vec3(0.15f, 0.3f, 0.25f)));
    CHECK(ed.autopose_buffer_builds_for_test() == 3);
    hand = ed.scene().find_by_name("LeftHand");
    CHECK(hand && length(hand->world_position() - (at + Vec3(0.15f, 0.3f, 0.25f))) < 0.02f);
    if (!hand) return;
    /* A bone made under the hand, then destroyed, then one renamed: each a structure change the buffer is rebuilt for. */
    GameObject *extra = ed.scene().create("HandExtra", hand);
    extra->add<Bone>()->length = 0.05f;
    CHECK(ed.autopose_frame_for_test(hand_id, at + Vec3(0.1f, 0.25f, 0.2f)));
    CHECK(ed.autopose_buffer_builds_for_test() == 4);
    ed.scene().destroy(extra);
    CHECK(ed.autopose_frame_for_test(hand_id, at + Vec3(0.12f, 0.2f, 0.2f)));
    CHECK(ed.autopose_buffer_builds_for_test() == 5);
    GameObject *elbow = ed.scene().find_by_name("LeftLowerArm");
    CHECK(elbow != nullptr);
    if (elbow) elbow->name = "LeftForeArmRenamed", edit_epoch::bump();
    CHECK(ed.autopose_frame_for_test(hand_id, at + Vec3(0.1f, 0.2f, 0.25f)));
    CHECK(ed.autopose_buffer_builds_for_test() == 6);
    hand = ed.scene().find_by_name("LeftHand");
    CHECK(hand && length(hand->world_position() - (at + Vec3(0.1f, 0.2f, 0.25f))) < 0.02f);
    /* The frames that follow keep the buffer. */
    CHECK(ed.autopose_frame_for_test(hand_id, at + Vec3(0.1f, 0.2f, 0.2f)));
    CHECK(ed.autopose_buffer_builds_for_test() == 6);
    ed.autopose_release_for_test();
  });

  /* An arm whose upper and lower bones each carry a support bone, placed further out than the next limb bone. */
  test("round 473: a rig whose arm bones carry support (_sup) bones further out than the next limb bone still has its arms found, and the plain rig's map is as it was", [] {
    auto arm_names = [](const humanoid::Map &m) {
      std::vector<std::string> out;
      for (int p : {humanoid::LShoulder, humanoid::LUpperArm, humanoid::LLowerArm, humanoid::LHand, humanoid::RShoulder, humanoid::RUpperArm, humanoid::RLowerArm, humanoid::RHand})
        out.push_back(m.part[p] ? m.part[p]->name : "-");
      return out;
    };
    const std::vector<std::string> plain_expect = {"-", "LeftUpperArm", "LeftLowerArm", "LeftHand", "-", "RightUpperArm", "RightLowerArm", "RightHand"};
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    CHECK(arm_names(humanoid::map(s, *rig)) == plain_expect);
    for (const char *side : {"Left", "Right"}) {
      const float sx = side[0] == 'L' ? 1.0f : -1.0f;
      GameObject *ua = s.find_by_name(std::string(side) + "UpperArm"), *la = s.find_by_name(std::string(side) + "LowerArm");
      CHECK(ua && la);
      if (!ua || !la) return;
      GameObject *a = s.create(std::string(side) + "UpperArm_sup", ua), *b = s.create(std::string(side) + "LowerArm_sup", la);
      a->add<Bone>()->length = 0.1f, b->add<Bone>()->length = 0.1f;
      a->set_world_position(ua->world_position() + Vec3(0.9f * sx, 0.0f, 0.0f));  // (further from the upper arm's head than the lower arm is)
      b->set_world_position(la->world_position() + Vec3(0.9f * sx, 0.0f, 0.0f));
    }
    CHECK(arm_names(humanoid::map(s, *rig)) == plain_expect);
    const gait::Rig r = gait::analyse(s, *rig);
    CHECK(r.arms.size() == 2);
  });
}

/* ------------------------------------------------------------------------------------------------------------------
 * Round 473, the test engineer's own (independent of the implementer's): odd goldens, the solve's purity, scratch
 * reuse, robustness, the editor's drag, and support-bone rigs written from the task's acceptance criteria. */
namespace {

R473Both r473_run(GameObject &rig, const body::Body *body, const std::vector<autopose::Goal> &goals, const std::vector<GameObject *> &pins,
                  const autopose::Settings &st) {
  R473Both out;
  const R473Pose start = r473_pose(rig);
  out.rr = autopose::solve_reference(rig, goals, pins, body, st);
  out.ref = r473_pose(rig);
  r473_restore(start);
  out.rb = autopose::solve(rig, goals, pins, body, st);
  out.buf = r473_pose(rig);
  r473_restore(start);
  return out;
}

bool r473_finite(GameObject &root) {
  std::vector<GameObject *> st{&root};
  while (!st.empty()) {
    GameObject *g = st.back();
    st.pop_back();
    for (GameObject *c : g->children) st.push_back(c);
    const Transform &t = g->local();
    const float v[] = {t.position.x, t.position.y, t.position.z, t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w, t.scale.x, t.scale.y, t.scale.z};
    for (float f : v)
      if (!std::isfinite(f)) return false;
  }
  return true;
}

bool r473_same_transform(const Transform &x, const Transform &y) {
  return x.position.x == y.position.x && x.position.y == y.position.y && x.position.z == y.position.z && x.rotation.x == y.rotation.x &&
         x.rotation.y == y.rotation.y && x.rotation.z == y.rotation.z && x.rotation.w == y.rotation.w && x.scale.x == y.scale.x && x.scale.y == y.scale.y &&
         x.scale.z == y.scale.z;
}

/* Exactly the same bones with exactly the same local transforms. */
bool r473_same_locals(const R473Pose &a, const R473Pose &b) {
  if (a.bones != b.bones) return false;
  for (size_t i = 0; i < a.locals.size(); i++)
    if (!r473_same_transform(a.locals[i], b.locals[i])) return false;
  return true;
}

std::vector<Transform> r473_buffer_locals(const autopose::Rig &r) {
  std::vector<Transform> out;
  for (const autopose::Rig::Node &n : r.nodes) out.push_back(n.local);
  return out;
}

bool r473_same_vectors(const std::vector<Transform> &a, const std::vector<Transform> &b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (!r473_same_transform(a[i], b[i])) return false;
  return true;
}

GameObject *r473_bone(Scene &s, const std::string &name, GameObject *parent, Vec3 local, float len) {
  GameObject *g = s.create(name, parent);
  g->set_local_position(local);
  Bone *b = g->add<Bone>();
  b->length = len, b->rest_position = local;
  return g;
}

GameObject *r473_armature(Scene &s, const char *name) {
  GameObject *g = s.create(name);
  g->add<Armature>();
  return g;
}

/* A chain of `n` bones, each `len` above the one before (len 0: every bone at its parent's head), under a new armature. */
GameObject *r473_chain(Scene &s, int n, float len, GameObject **tip) {
  GameObject *arm = r473_armature(s, "Chain");
  GameObject *parent = arm;
  for (int i = 0; i < n; i++) parent = r473_bone(s, i == 0 ? std::string("Hips") : "Link" + std::to_string(i), parent, Vec3(0.0f, i == 0 ? 0.5f : len, 0.0f), len);
  if (tip) *tip = parent;
  return arm;
}

std::string r473_nm(const GameObject *g) { return g ? g->name : std::string("-"); }

/* The rig's limbs as the gait analysis reads them, and the humanoid map's parts, as text to compare bone for bone. */
std::string r473_limbs(Scene &s, GameObject &rig) {
  const gait::Rig r = gait::analyse(s, rig);
  std::vector<std::string> parts;
  for (const gait::Arm &a : r.arms) parts.push_back(strprintf("arm%d %s>%s>%s", a.side, r473_nm(a.upper).c_str(), r473_nm(a.lower).c_str(), r473_nm(a.hand).c_str()));
  for (const gait::Leg &l : r.legs) parts.push_back(strprintf("leg%d %s>%s>%s", l.side, r473_nm(l.upper).c_str(), r473_nm(l.lower).c_str(), r473_nm(l.foot).c_str()));
  std::sort(parts.begin(), parts.end());
  std::string out;
  for (const std::string &p : parts) out += p + "; ";
  return out;
}

std::string r473_map(Scene &s, GameObject &rig) {
  const humanoid::Map m = humanoid::map(s, rig);
  std::string out;
  for (int p = 0; p < humanoid::kParts; p++) out += r473_nm(m.part[p]) + ",";
  return out;
}

/* A support bone named `parent->name + suffix`, `away` metres from the parent's head. */
GameObject *r473_support(Scene &s, GameObject *parent, const std::string &suffix, Vec3 away) {
  GameObject *g = s.create(parent->name + suffix, parent);
  g->add<Bone>()->length = 0.1f;
  g->set_world_position(parent->world_position() + away);
  return g;
}

}  // namespace

static void tests_round473_more() {
  /* ---- criterion 1: the odd goldens */
  test("round 473: the buffer solver leaves every bone where the reference solver does in the odd cases (a hard joint limit, two goals, pins held elsewhere, no body, balance off, a locked hand, a moved or skewed parent, a posed start, one iteration, a finger, an outside object, null pins, a goal already met)", [] {
    struct Odd {
      const char *what;
      int kind;
    };
    const Odd odds[] = {{"a joint limit (10 degrees) hit hard", 0}, {"two goals at once", 1}, {"the feet held elsewhere (pin_poses)", 2}, {"no body (nullptr: no balance)", 3},
                        {"balance off", 4}, {"a locked hand as a third pin", 5}, {"a rig under a moved, turned, uniformly scaled parent", 6},
                        {"a rig under a turned, non-uniformly scaled parent", 7}, {"a rig posed away from rest", 8}, {"iterations = 1", 9},
                        {"a goal on a finger (a kept bone, not a joint)", 10}, {"a goal on an object outside the armature", 11}, {"null pins in the list", 12},
                        {"a goal already met", 13}};
    for (const Odd &o : odds) {
      Scene s;
      GameObject *rig = create_rig(s, false, Vec3(0.0f));
      if (o.kind == 6 || o.kind == 7) {
        GameObject *carrier = s.create("Carrier");
        carrier->set_local_position(Vec3(2.0f, 0.5f, -1.0f));
        carrier->set_local_rotation(Quat::euler({0, 40, 0}));
        carrier->set_local_scale(o.kind == 6 ? Vec3(1.5f) : Vec3(1.5f, 0.8f, 1.2f));
        s.set_parent(rig, carrier, -1, false);
      }
      GameObject *lh = s.find_by_name("LeftHand"), *rh = s.find_by_name("RightHand"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
      CHECK(lh && rh && lf && rf);
      if (!lh || !rh || !lf || !rf) return;
      if (o.kind == 8) {
        for (const char *n : {"Spine", "LeftUpperArm", "RightUpperArm", "LeftLowerArm"})
          if (GameObject *g = s.find_by_name(n)) g->set_local_rotation(normalize(g->local().rotation * Quat::euler({20, 10, 15})));
      }
      GameObject *finger = o.kind == 10 ? r473_bone(s, "LeftIndex1", lh, Vec3(0.0f, 0.08f, 0.0f), 0.04f) : nullptr;
      GameObject *marker = nullptr;
      if (o.kind == 11) {
        marker = s.create("Marker");
        marker->set_world_position(lh->world_position() + Vec3(0.1f, 0.3f, 0.2f));
      }
      const body::Body b = body::build(s, *rig, 75.0f);
      const body::Body *bp = &b;
      autopose::Settings st;
      std::vector<GameObject *> pins{lf, rf};
      std::vector<std::pair<Vec3, Quat>> held;
      std::vector<autopose::Goal> goals{{lh, lh->world_position() + Vec3(0.15f, 0.3f, 0.25f), 1.0f}};
      switch (o.kind) {
        case 0: st.limit_deg = 10.0f, goals[0].target = lh->world_position() + Vec3(0.3f, 0.4f, 0.3f); break;
        case 1: goals.push_back({rh, rh->world_position() + Vec3(-0.2f, 0.1f, 0.3f), 1.0f}); break;
        case 2:
          held = {{lf->world_position() + Vec3(0.05f, 0.0f, -0.08f), lf->world_rotation()}, {rf->world_position() + Vec3(-0.04f, 0.02f, 0.05f), rf->world_rotation()}};
          st.pin_poses = &held;
          break;
        case 3: bp = nullptr; break;
        case 4: st.balance = false; break;
        case 5: pins.push_back(rh); break;
        case 9: st.iterations = 1; break;
        case 10: goals = {{finger, finger->world_position() + Vec3(0.1f, 0.2f, 0.2f), 1.0f}}; break;
        case 11: goals = {{marker, marker->world_position() + Vec3(0.2f, 0.1f, 0.0f), 1.0f}}; break;
        case 12: pins = {nullptr, lf, nullptr, rf}; break;
        case 13: goals[0].target = lh->world_position(); break;
        default: break;
      }
      const Vec3 marker0 = marker ? marker->world_position() : Vec3(0.0f);
      const R473Both r = r473_run(*rig, bp, goals, pins, st);
      const R473Gap g = r473_gap(r.ref, r.buf);
      std::printf("   %-58s %8.4f mm %8.4f deg, iterations %d / %d, error %.4f / %.4f m\n", o.what, g.m * 1000.0f, g.deg, r.rr.iterations, r.rb.iterations, r.rr.error, r.rb.error);
      CHECK(g.m < 1e-4f && g.deg < 0.01f);
      CHECK(r.rr.iterations == r.rb.iterations);
      CHECK(std::fabs(r.rr.error - r.rb.error) < 1e-4f);
      CHECK(std::fabs(r.rr.pin_error - r.rb.pin_error) < 1e-4f);
      if (marker) CHECK(length(marker->world_position() - marker0) == 0.0f);  // (an object outside the armature is never moved by either solver)
    }
  });

  test("round 473: the buffer solver agrees with the reference on figures a hundredth and forty times the usual size, and leaves finite transforms", [] {
    for (float height : {0.02f, 40.0f}) {
      Scene s;
      GameObject *rig = create_rig(s, false, Vec3(0.0f), height);
      GameObject *lh = s.find_by_name("LeftHand"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
      CHECK(lh && lf && rf);
      if (!lh || !lf || !rf) return;
      const body::Body b = body::build(s, *rig, 75.0f);
      const float k = height / 1.78f;
      const R473Both r = r473_run(*rig, &b, {{lh, lh->world_position() + Vec3(0.15f, 0.3f, 0.25f) * k, 1.0f}}, {lf, rf}, autopose::Settings());
      const R473Gap g = r473_gap(r.ref, r.buf);
      std::printf("   height %g m: %.5f of the figure's height, %.4f deg, iterations %d / %d\n", height, g.m / height, g.deg, r.rr.iterations, r.rb.iterations);
      CHECK(g.m / height < 1e-4f);  // (relative: a float's own error grows with the numbers)
      CHECK(g.deg < 0.05f);
      CHECK(r473_finite(*rig));
      CHECK(r.rr.iterations == r.rb.iterations);
    }
  });

  /* ---- criterion 2: no scene write inside the solve */
  test("round 473: solving on the buffer alone moves no transform epoch and no below_version; writing then does, at most a joint and the hips, and a second write makes none; the same solve from the start twice is bit for bit the same", [] {
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    GameObject *lh = s.find_by_name("LeftHand"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
    CHECK(lh && lf && rf);
    if (!lh || !lf || !rf) return;
    const body::Body b = body::build(s, *rig, 75.0f);
    const R473Pose before = r473_pose(*rig);
    autopose::Rig buf = autopose::build_rig(*rig);
    const size_t joints = buf.joints.size();
    CHECK(joints > 5);
    const Vec3 to = lh->world_position() + Vec3(0.15f, 0.3f, 0.25f);
    const uint64_t t0 = edit_epoch::transforms(), st0 = edit_epoch::structure(), bv0 = rig->below_version, hv0 = lh->below_version, fv0 = lf->below_version;
    const autopose::Result r1 = autopose::solve(buf, {{lh, to, 1.0f}}, {lf, rf}, &b);
    CHECK(r1.iterations > 0);
    CHECK(edit_epoch::transforms() == t0);  // (not one set_local inside the solve)
    CHECK(edit_epoch::structure() == st0);
    CHECK(rig->below_version == bv0 && lh->below_version == hv0 && lf->below_version == fv0);
    CHECK(r473_same_locals(before, r473_pose(*rig)));  // (the scene is exactly as it was)
    const std::vector<Transform> solved = r473_buffer_locals(buf);
    const size_t n = autopose::write(buf);
    std::printf("    the solve %d iterations, write: %zu writes for %zu joints\n", r1.iterations, n, joints);
    CHECK(n > 0 && n <= joints + 1);
    CHECK(edit_epoch::transforms() > t0);
    CHECK(rig->below_version != bv0);
    CHECK(autopose::write(buf) == 0);  // (nothing differs now)
    CHECK(length(lh->world_position() - to) < 0.02f);
    autopose::to_start(buf);
    autopose::solve(buf, {{lh, to, 1.0f}}, {lf, rf}, &b);
    const std::vector<Transform> again = r473_buffer_locals(buf);
    autopose::to_start(buf);
    autopose::solve(buf, {{lh, to, 1.0f}}, {lf, rf}, &b);
    CHECK(r473_same_vectors(again, r473_buffer_locals(buf)));
    CHECK(r473_same_vectors(again, solved));
  });

  /* ---- criterion 3: no allocation after the first solve */
  test("round 473: after the first solve the buffer's scratch holds the same bytes and the same memory through more solves with other targets, and through a smaller one", [] {
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    GameObject *lh = s.find_by_name("LeftHand"), *rh = s.find_by_name("RightHand"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
    CHECK(lh && rh && lf && rf);
    if (!lh || !rh || !lf || !rf) return;
    const body::Body b = body::build(s, *rig, 75.0f);
    autopose::Rig buf = autopose::build_rig(*rig);
    CHECK(buf.scratch_bytes() == 0);
    auto ptrs = [](const autopose::Rig &r) {
      const autopose::Rig::Scratch &c = r.scratch;
      return std::vector<const void *>{c.pts.data(), c.above.data(), c.free_col.data(), c.held.data(), c.ground.data(), c.sub_c.data(), c.hinge.data(), c.axes.data(),
                                       c.sub_m.data(), c.masses.data(), c.start.data(), c.J.data(), c.e.data(), c.A.data(), c.A1.data(), c.y.data(), c.d.data()};
    };
    const Vec3 a = lh->world_position(), c = rh->world_position();
    autopose::solve(buf, {{lh, a + Vec3(0.1f, 0.2f, 0.2f), 1.0f}, {rh, c + Vec3(-0.1f, 0.1f, 0.2f), 1.0f}}, {lf, rf}, &b);
    const size_t bytes = buf.scratch_bytes();
    const std::vector<const void *> where = ptrs(buf);
    CHECK(bytes > 0);
    for (int i = 0; i < 2; i++) {
      autopose::to_start(buf);
      autopose::solve(buf, {{lh, a + Vec3(0.1f, 0.2f, 0.2f) * (float)(i + 1), 1.0f}, {rh, c + Vec3(-0.1f, 0.1f, 0.2f), 1.0f}}, {lf, rf}, &b);
      CHECK(buf.scratch_bytes() == bytes);
      CHECK(ptrs(buf) == where);
    }
    autopose::to_start(buf);  // (a smaller problem: one goal, no pins, no body)
    autopose::solve(buf, {{lh, a + Vec3(0.05f, 0.1f, 0.1f), 1.0f}}, {}, nullptr);
    CHECK(buf.scratch_bytes() == bytes);
    CHECK(ptrs(buf) == where);
  });

  /* ---- criterion 7: robust */
  test("round 473: a rig of one bone, of no bones, of no legs, with zero-length bones, and the solve on a default buffer leave finite transforms or refuse cleanly (iterations 0, nothing moved)", [] {
    {  // one bone
      Scene s;
      GameObject *arm = r473_armature(s, "Arm");
      GameObject *only = r473_bone(s, "Only", arm, Vec3(0.0f, 0.5f, 0.0f), 0.5f);
      const R473Pose before = r473_pose(*arm);
      const autopose::Result r = autopose::solve(*arm, {{only, Vec3(0.3f, 0.4f, 0.0f), 1.0f}}, {}, nullptr);
      std::printf("    one bone: %d iterations, %zu writes, error %.3f m\n", r.iterations, r.writes, r.error);
      CHECK(r473_finite(*arm));
      CHECK(r.bones == 1);
      (void)before;
    }
    {  // no bones at all: refused
      Scene s;
      GameObject *arm = r473_armature(s, "Empty");
      GameObject *marker = s.create("Marker");
      const R473Pose before = r473_pose(*arm);
      const autopose::Result r = autopose::solve(*arm, {{marker, Vec3(1.0f), 1.0f}}, {marker}, nullptr);
      CHECK(r.iterations == 0 && r.bones == 0 && r.writes == 0);
      CHECK(r473_same_locals(before, r473_pose(*arm)));
      const autopose::Result r2 = autopose::solve(*arm, {}, {}, nullptr);
      CHECK(r2.iterations == 0 && r2.writes == 0);
    }
    {  // no legs (a spine and one arm), with a body but no pins
      Scene s;
      GameObject *arm = r473_armature(s, "Torso");
      GameObject *hips = r473_bone(s, "Hips", arm, Vec3(0.0f, 1.0f, 0.0f), 0.1f);
      GameObject *spine = r473_bone(s, "Spine", hips, Vec3(0.0f, 0.1f, 0.0f), 0.2f);
      r473_bone(s, "Head", spine, Vec3(0.0f, 0.2f, 0.0f), 0.2f);
      GameObject *ua = r473_bone(s, "LeftUpperArm", spine, Vec3(0.1f, 0.2f, 0.0f), 0.3f);
      GameObject *la = r473_bone(s, "LeftLowerArm", ua, Vec3(0.0f, 0.3f, 0.0f), 0.25f);
      GameObject *hand = r473_bone(s, "LeftHand", la, Vec3(0.0f, 0.25f, 0.0f), 0.08f);
      const body::Body b = body::build(s, *arm, 60.0f);
      const Vec3 to = hand->world_position() + Vec3(0.1f, 0.1f, 0.2f);
      const R473Both r = r473_run(*arm, &b, {{hand, to, 1.0f}}, {}, autopose::Settings());
      const R473Gap g = r473_gap(r.ref, r.buf);
      std::printf("    no legs: reference and buffer %.4f mm / %.4f deg apart, %d iterations\n", g.m * 1000.0f, g.deg, r.rb.iterations);
      CHECK(g.m < 1e-4f && g.deg < 0.01f && r.rr.iterations == r.rb.iterations);
      const autopose::Result w = autopose::solve(*arm, {{hand, to, 1.0f}}, {}, &b);
      CHECK(r473_finite(*arm) && w.iterations > 0);
      CHECK(length(hand->world_position() - to) < 0.02f);
    }
    {  // zero-length bones: every child at its parent's head
      Scene s;
      GameObject *tip = nullptr;
      GameObject *arm = r473_chain(s, 6, 0.0f, &tip);
      autopose::Settings st;
      st.iterations = 8;
      const autopose::Result r = autopose::solve(*arm, {{tip, Vec3(0.3f, 0.7f, 0.0f), 1.0f}}, {}, nullptr, st);
      std::printf("    zero-length chain: %d iterations, error %.3f m\n", r.iterations, r.error);
      CHECK(r473_finite(*arm));
      const R473Both both = r473_run(*arm, nullptr, {{tip, Vec3(0.3f, 0.7f, 0.0f), 1.0f}}, {}, st);
      CHECK(r473_gap(both.ref, both.buf).m < 1e-4f);
    }
    {  // a default-constructed buffer
      autopose::Rig r;
      CHECK(!r.valid() && autopose::stale(r));
      Scene s;
      GameObject *marker = s.create("Marker");
      const autopose::Result res = autopose::solve(r, {{marker, Vec3(1.0f), 1.0f}}, {marker}, nullptr);
      CHECK(res.iterations == 0 && res.writes == 0);
      CHECK(autopose::write(r) == 0);
      autopose::read(r);
      autopose::read_pose(r);
      autopose::to_start(r);
      CHECK(r.scratch_bytes() == 0);
    }
  });

  test("round 473: a goal that is NaN or infinite is refused (iterations 0, nothing moved, nothing written), a huge one leaves finite transforms, and a null goal bone or null pins don't crash", [] {
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    GameObject *lh = s.find_by_name("LeftHand"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
    CHECK(lh && lf && rf);
    if (!lh || !lf || !rf) return;
    const body::Body b = body::build(s, *rig, 75.0f);
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    const Vec3 ok = lh->world_position() + Vec3(0.1f, 0.2f, 0.1f);
    const Vec3 bad[] = {Vec3(nan, ok.y, ok.z), Vec3(ok.x, nan, ok.z), Vec3(ok.x, ok.y, nan), Vec3(inf, ok.y, ok.z), Vec3(ok.x, -inf, ok.z), Vec3(ok.x, ok.y, inf), Vec3(nan, nan, nan)};
    const R473Pose before = r473_pose(*rig);
    autopose::Rig buf = autopose::build_rig(*rig);
    for (const Vec3 &t : bad) {
      const autopose::Result r = autopose::solve(*rig, {{lh, t, 1.0f}}, {lf, rf}, &b);
      CHECK(r.iterations == 0 && r.writes == 0);
      CHECK(r473_same_locals(before, r473_pose(*rig)));
      const autopose::Result rb = autopose::solve(buf, {{lh, t, 1.0f}}, {lf, rf}, &b);
      CHECK(rb.iterations == 0);
      CHECK(autopose::write(buf) == 0);
      CHECK(r473_same_locals(before, r473_pose(*rig)));
      const autopose::Result mixed = autopose::solve(*rig, {{lh, ok, 1.0f}, {lh, t, 1.0f}}, {lf, rf}, &b);  // (one bad goal refuses the whole solve)
      CHECK(mixed.iterations == 0 && r473_same_locals(before, r473_pose(*rig)));
    }
    /* A goal 1e20 m away: finite, so not refused; whatever the solver does, the transforms stay finite. */
    const autopose::Result huge = autopose::solve(*rig, {{lh, Vec3(1e20f, 1e20f, -1e20f), 1.0f}}, {lf, rf}, &b);
    std::printf("    a goal 1e20 m away: %d iterations, error %g\n", huge.iterations, huge.error);
    CHECK(r473_finite(*rig));
    r473_restore(before);
    /* No goal bone: the list's other entries still solve; a lone null goal does no harm. */
    const autopose::Result nul = autopose::solve(*rig, {{nullptr, ok, 1.0f}}, {lf, rf}, &b);
    std::printf("    a null goal bone with the feet pinned: %d iterations\n", nul.iterations);
    CHECK(r473_finite(*rig));
    r473_restore(before);
    const autopose::Result nul2 = autopose::solve(*rig, {{nullptr, ok, 1.0f}}, {}, &b);
    std::printf("    a lone null goal bone: %d iterations\n", nul2.iterations);
    CHECK(r473_finite(*rig));
    r473_restore(before);
    const R473Both holes = r473_run(*rig, &b, {{lh, ok, 1.0f}}, {nullptr, lf, nullptr, rf, nullptr}, autopose::Settings());
    CHECK(r473_finite(*rig) && r473_gap(holes.ref, holes.buf).m < 1e-4f && holes.rr.iterations == holes.rb.iterations);
    /* Nothing to do: no goals and no pins is refused, pins alone are held. */
    const autopose::Result none = autopose::solve(*rig, {}, {}, &b);
    CHECK(none.iterations == 0 && none.writes == 0 && r473_same_locals(before, r473_pose(*rig)));
    const autopose::Result held = autopose::solve(*rig, {}, {lf, rf}, &b);
    CHECK(r473_finite(*rig) && held.pin_error < 1e-3f);
  });

  test("round 473: 2,000 bones in a chain solve on the buffer and write once, leaving finite transforms", [] {
    Scene s;
    GameObject *tip = nullptr;
    GameObject *arm = r473_chain(s, 2000, 0.01f, &tip);
    autopose::Settings st;
    st.iterations = 2;
    const Vec3 to = tip->world_position() + Vec3(0.5f, 0.0f, 0.5f);
    autopose::Rig buf = autopose::build_rig(*arm);
    CHECK(buf.joints.size() == 2000);
    const uint64_t t0 = edit_epoch::transforms();
    const autopose::Result r = autopose::solve(buf, {{tip, to, 1.0f}}, {}, nullptr, st);
    CHECK(edit_epoch::transforms() == t0);
    const size_t n = autopose::write(buf);
    std::printf("    2,000 bones: %d iterations, %zu writes, error %.3f m\n", r.iterations, n, r.error);
    CHECK(r.iterations > 0 && n <= 2001);
    CHECK(r473_finite(*arm));
    const autopose::Result w = autopose::solve(*arm, {{tip, to, 1.0f}}, {}, nullptr, st);  // (the wrapper too)
    CHECK(w.bones == 2000 && r473_finite(*arm));
  });

  test("round 473: the buffer says it is stale after an object is made, destroyed or renamed under the armature, and not after a transform moves", [] {
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    autopose::Rig buf = autopose::build_rig(*rig);
    CHECK(!autopose::stale(buf));
    GameObject *hand = s.find_by_name("LeftHand");
    CHECK(hand != nullptr);
    if (!hand) return;
    hand->set_local_position(hand->local().position + Vec3(0.01f, 0.0f, 0.0f));  // (a move: the same objects)
    CHECK(!autopose::stale(buf));
    GameObject *extra = s.create("Extra", hand);
    CHECK(autopose::stale(buf));
    buf = autopose::build_rig(*rig);
    CHECK(!autopose::stale(buf) && buf.node_of.count(extra) == 1);
    s.destroy(extra);
    CHECK(autopose::stale(buf));
    buf = autopose::build_rig(*rig);
    CHECK(!autopose::stale(buf));
    edit_epoch::bump();  // (a rename goes through the same stamp: the editor's test does it by hand)
    CHECK(autopose::stale(buf));
  });

  /* ---- criterion 4 and 5, through the editor */
  test("round 473: a hand dragged for several frames with the other hand locked leaves the locked hand and both feet where they were, builds the buffer once a drag, and the hips pulled down with the feet pinned leave the feet down", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    ed.command("autopose on");
    auto at = [&](const char *n) {
      GameObject *g = ed.scene().find_by_name(n);
      return g ? g->world_position() : Vec3(1e9f);
    };
    GameObject *hand = ed.scene().find_by_name("LeftHand"), *hips = ed.scene().find_by_name("Hips");
    CHECK(hand && hips);
    if (!hand || !hips) return;
    const uint64_t hand_id = hand->id, hips_id = hips->id;
    const Vec3 h0 = at("LeftHand"), rh0 = at("RightHand"), lf0 = at("LeftFoot"), rf0 = at("RightFoot"), hp0 = at("Hips");
    ed.command("autopose lock RightHand");
    const size_t b0 = ed.autopose_buffer_builds_for_test();
    for (int k = 1; k <= 4; k++) CHECK(ed.autopose_frame_for_test(hand_id, h0 + Vec3(0.03f, 0.05f, 0.04f) * (float)k));
    CHECK(ed.autopose_buffer_builds_for_test() == b0 + 1);  // (one build for a drag of four frames)
    const float reached = length(at("LeftHand") - (h0 + Vec3(0.12f, 0.2f, 0.16f)));
    const float kept = std::max({length(at("RightHand") - rh0), length(at("LeftFoot") - lf0), length(at("RightFoot") - rf0)});
    std::printf("    the hand %.1f mm from its target, the locked hand and the feet moved %.2f mm\n", reached * 1000.0f, kept * 1000.0f);
    CHECK(reached < 0.02f && kept < 0.01f);
    ed.autopose_release_for_test();
    CHECK(ed.autopose_frame_for_test(hand_id, h0 + Vec3(0.05f, 0.05f, 0.05f)));  // (a second drag: one more build)
    CHECK(ed.autopose_buffer_builds_for_test() == b0 + 2);
    ed.autopose_release_for_test();
    ed.command("autopose unlock RightHand");
    for (int k = 1; k <= 4; k++) CHECK(ed.autopose_frame_for_test(hips_id, hp0 + Vec3(0.0f, -0.05f, 0.0f) * (float)k));
    const float lowered = hp0.y - at("Hips").y, feet = std::max(length(at("LeftFoot") - lf0), length(at("RightFoot") - rf0));
    std::printf("    the hips %.1f cm lower, the feet moved %.2f mm\n", lowered * 100.0f, feet * 1000.0f);
    CHECK(lowered > 0.08f && feet < 0.01f);
    ed.autopose_release_for_test();
  });

  test("round 473: a Puppet drag keys the pose and one undo takes it back, with Record off and on; a drag in Play poses the body but keys nothing", [] {
    Editor ed;
    r34_open(ed);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new R473Puppet");
    ed.step_frame_headless();
    ed.command("autopose on");
    auto hand = [&]() { return ed.scene().find_by_name("LeftHand"); };
    auto tracks = [&]() {
      AnimationClipPtr c = ed.anim_clip_for_test();
      return c ? c->tracks.size() : (size_t)0;
    };
    CHECK(hand() != nullptr);
    if (!hand()) return;
    const Vec3 h0 = hand()->world_position();
    const size_t t0 = tracks();
    for (int pass = 0; pass < 2; pass++) {
      if (pass == 1) ed.record_buttons_for_test(true);
      const Vec3 to = h0 + Vec3(0.15f, 0.2f, 0.1f);
      ed.command(strprintf("autopose drag LeftHand %f %f %f", to.x, to.y, to.z));
      ed.step_frame_headless();
      const float off = length(hand()->world_position() - to);
      std::printf("    Record %s: the hand %.1f mm off, %zu tracks\n", pass ? "on" : "off", off * 1000.0f, tracks());
      CHECK(off < 0.03f && tracks() > t0);
      ed.command("undo");
      ed.step_frame_headless();
      const float back = length(hand()->world_position() - h0);
      std::printf("    after one undo: the hand %.2f mm from where it began, %zu tracks\n", back * 1000.0f, tracks());
      CHECK(back < 1e-3f && tracks() == t0);
    }
    ed.record_buttons_for_test(false);
    /* Play: the body is posed, the clip is left alone. */
    ed.command("play");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    GameObject *ph = hand();
    CHECK(ph != nullptr);
    if (ph) {
      const Vec3 p0 = ph->world_position();
      const size_t pt = tracks();
      CHECK(ed.autopose_frame_for_test(ph->id, p0 + Vec3(0.1f, 0.2f, 0.1f)));
      CHECK(ed.autopose_frame_for_test(ph->id, p0 + Vec3(0.15f, 0.25f, 0.1f)));
      ed.autopose_release_for_test();
      const float moved = length(hand()->world_position() - p0);
      std::printf("    in Play: the hand moved %.1f cm, tracks %zu -> %zu\n", moved * 100.0f, pt, tracks());
      CHECK(moved > 0.05f && tracks() == pt);
    }
    ed.command("stop");
    ed.step_frame_headless();
    std::remove(resolve_asset_path("Assets/Animations/R473Puppet.anim").c_str());
  });

  test("round 473: with a pose prior (a stand-in) the Puppet pose is the same solved on a buffer as on the scene", [] {
    for (int variant = 0; variant < 2; variant++) {
      Scene s;
      GameObject *rig = r300_person(s);
      const gait::Rig g = gait::analyse(s, *rig);
      CHECK(g.valid());
      const ai::ModelInfo info = r300_info();
      float in[ai::kPriorInputs];
      Quat turn;
      Vec3 hips;
      std::vector<float> frame((size_t)ai::kFeatures);
      rig->set_local_rotation(Quat::euler({0, 35, 0}));
      s.find_by_name("mixamorig:LeftArm")->set_local_rotation(Quat::euler({20, 0, -30}));
      s.find_by_name("mixamorig:LeftLeg")->set_local_rotation(Quat::euler({25, 0, 0}));
      ai::rig_to_frame(ai::pose_mapping(g, info), info, frame.data());
      CHECK(puppet::prior_inputs(ai::pose_mapping(g, info), info, {}, {}, in, turn, hips));
      R300Oracle oracle;
      oracle.info = info;
      oracle.pose.assign(frame.begin() + 3, frame.end());
      const Vec3 a3(frame[3], frame[4], frame[5]), b3(frame[6], frame[7], frame[8]);
      const Vec3 a = normalize(a3), b = normalize(b3 - a * dot(a, b3));
      const Quat c = normalize(turn * quat_from_axes(a, b, cross(a, b)));
      const Vec3 ax = c.rotate(Vec3(1, 0, 0)), ay = c.rotate(Vec3(0, 1, 0));
      oracle.pose[0] = ax.x, oracle.pose[1] = ax.y, oracle.pose[2] = ax.z, oracle.pose[3] = ay.x, oracle.pose[4] = ay.y, oracle.pose[5] = ay.z;
      GameObject *hand = s.find_by_name("mixamorig:LeftHand"), *lf = s.find_by_name("mixamorig:LeftFoot"), *rf = s.find_by_name("mixamorig:RightFoot");
      CHECK(hand && lf && rf);
      if (!hand || !lf || !rf) return;
      const body::Body body = body::build(s, *rig, 70.0f);
      const body::Body *bp = variant ? &body : nullptr;  // (once without a body, once with the balance)
      const Vec3 target = hand->world_position() + Vec3(0.0f, -0.25f, 0.15f);
      const R473Pose start = r473_pose(*rig);
      const puppet::Result scene_run = puppet::pose(*rig, g, &oracle, {{hand, target, 1.0f}}, {lf, rf}, bp);
      const R473Pose by_scene = r473_pose(*rig);
      r473_restore(start);
      autopose::Rig buf = autopose::build_rig(*rig);
      const std::function<void()> to_start = [&] { r473_restore(start); };
      const puppet::Result buffer_run = puppet::pose(*rig, g, &oracle, {{hand, target, 1.0f}}, {lf, rf}, bp, autopose::Settings(), &buf, &to_start);
      const R473Pose by_buffer = r473_pose(*rig);
      const R473Gap gap = r473_gap(by_scene, by_buffer);
      std::printf("    prior, %s: used %d / %d, %.4f mm and %.4f deg apart, iterations %d / %d\n", variant ? "with a body" : "no body", (int)scene_run.used_prior,
                  (int)buffer_run.used_prior, gap.m * 1000.0f, gap.deg, scene_run.ik.iterations, buffer_run.ik.iterations);
      CHECK(scene_run.used_prior && buffer_run.used_prior && oracle.calls == 2);
      CHECK(gap.m < 1e-3f && gap.deg < 0.1f);
      CHECK(length(hand->world_position() - target) < 0.01f);
      CHECK(r473_finite(*rig));
    }
  });

  /* ---- criterion 8: support bones, spelled and placed in other ways */
  test("round 473: arms and legs with support bones (_sup, Support, .support, Sup) found first or last among the children, on one side or both, on arms and legs, are mapped as the plain rig is; twist and roll bones too", [] {
    Scene plain;
    GameObject *prig = create_rig(plain, false, Vec3(0.0f));
    const std::string limbs0 = r473_limbs(plain, *prig), map0 = r473_map(plain, *prig);
    std::printf("    plain: %s\n", limbs0.c_str());
    CHECK(limbs0.find("arm0") != std::string::npos && limbs0.find("arm1") != std::string::npos && limbs0.find("leg0") != std::string::npos &&
          limbs0.find("leg1") != std::string::npos);
    struct Variant {
      const char *what;
      std::function<void(Scene &)> make;
    };
    auto find = [](Scene &s, const char *n) { return s.find_by_name(n); };
    const Vec3 far_arm(0.9f, 0.0f, 0.0f), far_leg(0.0f, 0.0f, 1.2f);
    const std::vector<Variant> variants = {
        {"Support spelled out, both arms", [&](Scene &s) {
           for (const char *n : {"LeftUpperArm", "LeftLowerArm", "RightUpperArm", "RightLowerArm"}) r473_support(s, find(s, n), "Support", far_arm);
         }},
        {".support and _SUP", [&](Scene &s) {
           r473_support(s, find(s, "LeftUpperArm"), ".support", far_arm);
           r473_support(s, find(s, "LeftLowerArm"), "_SUP", far_arm);
           r473_support(s, find(s, "RightUpperArm"), "Sup", far_arm * -1.0f);
         }},
        {"the support bone first among the children", [&](Scene &s) {
           for (const char *n : {"LeftUpperArm", "LeftLowerArm"}) {
             GameObject *p = find(s, n), *sup = r473_support(s, p, "_sup", far_arm);
             s.set_parent(sup, p, 0, true);
             std::printf("    (%s's children start with %s)\n", n, p->children.empty() ? "-" : p->children[0]->name.c_str());
           }
         }},
        {"the support bone last among the children (and a second one)", [&](Scene &s) {
           for (const char *n : {"RightUpperArm", "RightLowerArm"}) {
             r473_support(s, find(s, n), "_sup", far_arm * -1.0f);
             r473_support(s, find(s, n), "_sup2", far_arm * -1.5f);
           }
         }},
        {"a support bone on the left arm only", [&](Scene &s) {
           r473_support(s, find(s, "LeftUpperArm"), "_sup", far_arm);
           r473_support(s, find(s, "LeftLowerArm"), "_sup", far_arm);
         }},
        {"support bones on the legs too (thigh, shin, foot)", [&](Scene &s) {
           for (const char *n : {"LeftUpperLeg", "LeftLowerLeg", "LeftFoot", "RightUpperLeg", "RightLowerLeg", "RightFoot"})
             if (GameObject *p = find(s, n)) r473_support(s, p, "_sup", far_leg);
         }},
        {"twist and roll bones further out than the next bone", [&](Scene &s) {
           r473_support(s, find(s, "LeftUpperArm"), "_twist", far_arm);
           r473_support(s, find(s, "LeftLowerArm"), "Twist", far_arm);
           r473_support(s, find(s, "RightUpperArm"), ".roll", far_arm * -1.0f);
           if (GameObject *p = find(s, "LeftUpperLeg")) r473_support(s, p, "_twist", far_leg);
         }},
        {"a bone with 'sup' only inside a word (Supinator) beside the hand", [&](Scene &s) {
           r473_support(s, find(s, "LeftLowerArm"), "Supinator", far_arm);
           r473_support(s, find(s, "RightLowerArm"), "_Supinator", far_arm * -1.0f);
         }},
    };
    for (const Variant &v : variants) {
      Scene s;
      GameObject *rig = create_rig(s, false, Vec3(0.0f));
      v.make(s);
      const std::string limbs = r473_limbs(s, *rig), map = r473_map(s, *rig);
      const bool same = limbs == limbs0 && map == map0;
      std::printf("    %-62s %s\n", v.what, same ? "as the plain rig" : "DIFFERENT");
      if (!same) std::printf("      limbs: %s\n      plain: %s\n", limbs.c_str(), limbs0.c_str());
      CHECK(limbs == limbs0);
      CHECK(map == map0);
    }
  });

  /* ---- review fixes: what the buffer holds across a drag */
  test("round 473: a weighed bone destroyed mid-drag leaves the next frame posing the body, finite, with no read through the freed bone", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    ed.command("autopose on");
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    CHECK(hand && ed.scene().find_by_name("RightHand"));
    if (!hand) return;
    const uint64_t id = hand->id;
    const Vec3 at = hand->world_position();
    CHECK(ed.autopose_frame_for_test(id, at + Vec3(0.1f, 0.2f, 0.2f)));
    CHECK(ed.autopose_body_for_test().valid());  // (RightHand is one of the bones it weighed)
    ed.scene().destroy(ed.scene().find_by_name("RightHand"));
    CHECK(ed.autopose_frame_for_test(id, at + Vec3(0.15f, 0.3f, 0.25f)));
    hand = ed.scene().find_by_name("LeftHand");
    CHECK(hand && length(hand->world_position() - (at + Vec3(0.15f, 0.3f, 0.25f))) < 0.02f);
    CHECK(r473_finite(*ed.scene().find_by_name("Humanoid")));
    const body::Body &kept = ed.autopose_body_for_test();  // (dropped, or pointed at bones that exist: never at the freed one)
    std::set<const GameObject *> here;
    ed.scene().for_each([&](GameObject &g) { here.insert(&g); });
    size_t elsewhere = 0;
    for (const body::BoneMass &bm : kept.bones) elsewhere += here.count(bm.object) ? 0 : 1;
    CHECK(elsewhere == 0);
    (void)rig;
    ed.autopose_release_for_test();
  });

  test("round 473: with a pose prior (a stand-in) an undo mid-drag and an edit after it leave the prior's rig in the scene now open, and the drag poses the body", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    GameObject *rig = r300_person(ed.scene());
    ed.mark_changed_for_test("Add the rig");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    const gait::Rig g = gait::analyse(ed.scene(), *rig);
    const ai::ModelInfo info = r300_info();
    std::vector<float> frame((size_t)ai::kFeatures);
    ai::rig_to_frame(ai::pose_mapping(g, info), info, frame.data());
    auto oracle = std::make_unique<R300Oracle>();
    oracle->info = info;
    oracle->pose.assign(frame.begin() + 3, frame.end());
    ed.autopose_set_prior_for_test(std::move(oracle));
    ed.command("autopose on");
    GameObject *hand = ed.scene().find_by_name("mixamorig:LeftHand");
    CHECK(g.valid() && hand);
    if (!hand) return;
    const uint64_t id = hand->id;
    const Vec3 at = hand->world_position();
    CHECK(ed.autopose_frame_for_test(id, at + Vec3(0.0f, -0.2f, 0.15f)));
    ed.autopose_release_for_test();
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    CHECK(ed.autopose_frame_for_test(id, at + Vec3(0.0f, -0.2f, 0.15f)));  // (a second drag, under way)
    CHECK(ed.autopose_rig_for_test().valid());
    ed.command("undo");
    ed.step_frame_headless();
    ed.command("create Cube");  // (an edit: the swapped-out scene is freed)
    ed.mark_changed_for_test("A cube");
    CHECK(ed.autopose_frame_for_test(id, at + Vec3(0.0f, -0.25f, 0.1f)));
    std::set<const GameObject *> here;  // (addresses only)
    ed.scene().for_each([&](GameObject &o) { here.insert(&o); });
    const gait::Rig &kept = ed.autopose_rig_for_test();
    CHECK(kept.valid() && here.count(kept.armature) == 1 && here.count(kept.hips) == 1);
    for (const gait::Arm &a : kept.arms) CHECK(here.count(a.upper) == 1 && here.count(a.hand) == 1);
    for (const gait::Leg &l : kept.legs) CHECK(here.count(l.upper) == 1 && here.count(l.foot) == 1);
    hand = ed.scene().find_by_name("mixamorig:LeftHand");
    CHECK(hand && r473_finite(*ed.scene().find_by_name("Rig")) && length(hand->world_position() - (at + Vec3(0.0f, -0.25f, 0.1f))) < 0.05f);
    ed.autopose_release_for_test();
  });

  test("round 473: the armature's parent moved between two drag frames: the hand still lands on its target, as the reference solver from the same state puts it", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    Scene s2;
    GameObject *rigs[2] = {create_rig(ed.scene(), false, Vec3(0.0f)), create_rig(s2, false, Vec3(0.0f))};
    GameObject *carriers[2] = {ed.scene().create("Carrier"), s2.create("Carrier")};
    ed.scene().set_parent(rigs[0], carriers[0], -1, false);
    s2.set_parent(rigs[1], carriers[1], -1, false);
    ed.mark_changed_for_test("Add the rig");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    ed.command("autopose on");
    GameObject *hand = ed.scene().find_by_name("LeftHand"), *hand2 = s2.find_by_name("LeftHand");
    CHECK(hand && hand2);
    if (!hand || !hand2) return;
    const body::Body body2 = body::build(s2, *rigs[1], rigs[1]->get<Armature>()->body_mass);  // (as the drag's start weighs it)
    const Vec3 at = hand->world_position();
    CHECK(ed.autopose_frame_for_test(hand->id, at + Vec3(0.05f, 0.1f, 0.1f)));
    const Vec3 move(0.6f, 0.0f, -0.4f);
    carriers[0]->set_local_position(move);  // (a transform: the buffer is kept; the root it read is out of date)
    carriers[1]->set_local_position(move);
    const Vec3 target = at + move + Vec3(0.08f, 0.1f, 0.1f);  // (within reach of the hand where the parent has taken it)
    CHECK(ed.autopose_frame_for_test(hand->id, target));
    autopose::solve_reference(*rigs[1], {{hand2, target, 1.0f}}, {s2.find_by_name("LeftFoot"), s2.find_by_name("RightFoot")}, &body2, autopose::Settings());
    const R473Pose want = r473_pose(*rigs[1]), got = r473_pose(*rigs[0]);
    R473Gap gap;
    for (size_t i = 0; i < want.bones.size() && i < got.bones.size(); i++)
      if (want.bones[i]->get<Bone>())
        gap.m = std::max(gap.m, length(want.heads[i] - got.heads[i])), gap.deg = std::max(gap.deg, r473_angle(want.turns[i], got.turns[i]));
    std::printf("    a moved parent: the hand %.2f mm off its target, %.4f mm and %.4f deg from the reference\n", length(hand->world_position() - target) * 1000.0f, gap.m * 1000.0f, gap.deg);
    CHECK(length(hand->world_position() - target) < 0.02f);
    CHECK(gap.m < 1e-3f && gap.deg < 0.05f);
    ed.autopose_release_for_test();
  });

  test("round 473: a drag over frames builds the pose buffer once, and a frame writes only what the solve and the frame's tail changed (not the whole start pose, nor the plain objects under the armature)", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    for (int i = 0; i < 40; i++) ed.scene().create("Plain" + std::to_string(i), rig);  // (objects the solve never moves: the old restore wrote each of them every frame)
    ed.mark_changed_for_test("Add the rig");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    ed.command("autopose on");
    GameObject *hand = ed.scene().find_by_name("LeftHand");
    CHECK(hand != nullptr);
    if (!hand) return;
    const Vec3 at = hand->world_position();
    const size_t joints = autopose::build_rig(*rig).joints.size();
    size_t iks = 0;
    ed.scene().for_each([&](GameObject &g) {
      const IKConstraint *ik = g.get<IKConstraint>();
      if (ik && ik->enabled && ed.scene().is_ancestor(rig, &g)) iks++;
    });
    /* The bound: the solve's writes (a joint's turn, the hips' place), and the IK targets and poles - put back at the
     * frame's start and moved again at its end - twice each. */
    const uint64_t bound = joints + 1 + 2 * 2 * iks;
    const uint64_t builds0 = ed.autopose_buffer_builds_for_test();
    CHECK(ed.autopose_frame_for_test(hand->id, at + Vec3(0.05f, 0.1f, 0.1f)));
    ed.step_frame_headless();
    uint64_t worst = 0;
    for (int i = 2; i < 8; i++) {
      const uint64_t t0 = edit_epoch::transforms();
      CHECK(ed.autopose_frame_for_test(hand->id, at + Vec3(0.02f * (float)i, 0.1f, 0.1f)));
      worst = std::max(worst, edit_epoch::transforms() - t0);
      ed.step_frame_headless();
    }
    std::printf("    a drag of 8 frames: %zu buffer builds, at most %llu transform writes a frame (bound %llu: %zu joints, %zu IK chains, 40 plain objects)\n",
                ed.autopose_buffer_builds_for_test() - builds0, (unsigned long long)worst, (unsigned long long)bound, joints, iks);
    CHECK(ed.autopose_buffer_builds_for_test() - builds0 == 1);
    CHECK(worst <= bound);
    ed.autopose_release_for_test();
  });

  test("round 473: a goal with no bone beside the pins is not a point: the pins are held and the pose is the reference's without that goal", [] {
    /* The old solver counted a null-bone goal as a point of its own: it cut the first pin's weight to 3 % in the settle
     * phase and left the pin out of the settle check and the pin error. The buffer solver passes over it. */
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    GameObject *lh = s.find_by_name("LeftHand"), *lf = s.find_by_name("LeftFoot"), *rf = s.find_by_name("RightFoot");
    CHECK(lh && lf && rf);
    if (!lh || !lf || !rf) return;
    const body::Body body = body::build(s, *rig, 75.0f);
    const Vec3 target = lh->world_position() + Vec3(0.15f, 0.3f, 0.25f);
    const R473Pose start = r473_pose(*rig);
    const Vec3 lf0 = lf->world_position(), rf0 = rf->world_position();
    const autopose::Result rr = autopose::solve_reference(*rig, {{lh, target, 1.0f}}, {lf, rf}, &body, autopose::Settings());
    const R473Pose ref = r473_pose(*rig);
    r473_restore(start);
    const autopose::Result rb = autopose::solve(*rig, {{nullptr, Vec3(0.0f, 1.0f, 0.0f), 1.0f}, {lh, target, 1.0f}}, {lf, rf}, &body, autopose::Settings());
    const R473Pose buf = r473_pose(*rig);
    const R473Gap gap = r473_gap(ref, buf);
    std::printf("    a null goal beside the pins: %.4f mm and %.4f deg from the reference without it; the feet %.3f / %.3f mm off\n", gap.m * 1000.0f, gap.deg,
                length(lf->world_position() - lf0) * 1000.0f, length(rf->world_position() - rf0) * 1000.0f);
    CHECK(gap.m < 1e-4f && gap.deg < 0.01f);
    CHECK(rr.iterations == rb.iterations);
    CHECK(length(lf->world_position() - lf0) < 1e-3f && length(rf->world_position() - rf0) < 1e-3f);
    CHECK(r473_finite(*rig));
  });

  test("round 473: the name rule is whole words: _sup / Support / Sup are support bones (never a limb's next part), Supinator is not; limb_of leaves support names out of the limb map", [] {
    int side = 0, limb = 0;
    for (const char *n : {"LeftUpperArm_sup", "LeftUpperArmSupport", "Left_UpperArm.support", "LeftLowerArm_SUP", "LeftThigh_sup", "RightShin.sup", "LeftArmSup"})
      CHECK(!limb_of(n, side, limb));
    CHECK(limb_of("LeftUpperArm", side, limb) && side == 0 && limb == 2);
    CHECK(limb_of("RightForeArm", side, limb) && side == 1 && limb == 3);
    /* "Supinator" holds the letters s-u-p but is one word: a forearm's Supinator is still the forearm. */
    CHECK(limb_of("LeftForearmSupinator", side, limb) && limb == 3);
    CHECK(!limb_of("LeftSupinator", side, limb));  // (no part named: not a limb bone at all)
    /* Which bone a far "Supinator" becomes is the analysis' business, not this rule's: only that the name is not a support
     * bone (the name rule leaves it a limb word, as a forearm's own name). */
    CHECK(limb_of("LeftLowerArmSupinator", side, limb) && limb == 3);
    CHECK(limb_of("RightLowerArm_Supinator", side, limb) && limb == 3 && side == 1);
    /* A far "_sup" child beside a hand named otherwise is passed over: the hand stays the Palm. */
    Scene s;
    GameObject *rig = create_rig(s, false, Vec3(0.0f));
    GameObject *la = s.find_by_name("LeftLowerArm"), *hand = s.find_by_name("LeftHand");
    CHECK(la && hand);
    if (!la || !hand) return;
    hand->name = "LeftPalm";
    r473_support(s, la, "_sup", Vec3(0.9f, 0.0f, 0.0f));
    const gait::Rig r = gait::analyse(s, *rig);
    const gait::Arm *left = nullptr;
    for (const gait::Arm &a : r.arms)
      if (a.side == 0) left = &a;
    CHECK(left && left->lower == la);
    if (!left) return;
    std::printf("    a far _sup beside the Palm: the left hand is %s\n", r473_nm(left->hand).c_str());
    CHECK(left->hand && left->hand->name == "LeftPalm");
  });
}

/* ===================================================================== */
/* Round 474 (task 0450): trails off the live scene, AutoPosing's pins once, Play with the springs                       */
/* ===================================================================== */
static void tests_round474() {
  test("round 474: Play with the springs on the stand-in builds no render mesh whole once it has run a few frames", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarlikequick");
    r34_steps(ed, 3);
    ed.command("play");
    r34_steps(ed, 8);
    const MeshCounts c0 = mesh_counts();
    const PoseCounts p0 = pose_counts();
    const int frames = 20;
    r34_steps(ed, frames);
    const MeshCounts d = mesh_counts() - c0;
    const PoseCounts pd = pose_counts() - p0;
    std::printf("    %d frames of Play: %llu built whole, %llu in place, %llu refused, %llu springs chains stepped, %llu outline shells\n", frames,
                (unsigned long long)d.full_builds, (unsigned long long)d.in_place, (unsigned long long)d.in_place_refused, (unsigned long long)pd.spring_chains,
                (unsigned long long)pd.outline_shells);
    CHECK(pd.spring_chains > 0);
    /* The only whole builds left are the outline shells' (a new mesh each frame, ADR 0124 leaves them out): before, the skins
     * were built whole as well - physics_step asked every mesh's bounds before the springs moved the pose, and the Game view's
     * mesh then no longer matched the Scene view's. */
    CHECK(d.full_builds <= pd.outline_shells);
    CHECK(d.in_place_refused == 0 && d.skinned > 0);  // (round 518, ADR 0146: the skins are posed from their rest render meshes, not moved in place)
    size_t skins = 0, unequal = 0;
    ed.scene().for_each([&](GameObject &g) {
      if (!g.get<SkinModifier>() || !g.mesh_filter() || !g.mesh_filter()->mesh) return;
      skins++;
      const Mesh *em = g.evaluated_mesh();
      unequal += !(em && r470_draws_like_fresh(*em, g.name.c_str()));
    });
    CHECK(skins > 0 && unequal == 0);  // (positions, normals and UVs a fresh build's, to the bit)
  });

  test("round 474: the scene's own physics step (no Jolt world) still stops a ball on a mesh (the meshes' bounds are asked for once there is a body)", [] {
    Scene s;
    GameObject *floor = s.create("Floor");
    floor->add<ColliderComponent>()->shape = 4;
    floor->add<MeshFilter>()->mesh = primitives::cube();
    floor->add<MeshRenderer>();
    floor->set_local_scale({10.0f, 1.0f, 10.0f});
    floor->set_local_position({0, -0.5f, 0});
    GameObject *ball = s.create("Ball");
    ball->add<MeshFilter>()->mesh = primitives::cube();
    ball->add<MeshRenderer>();
    ball->add<ColliderComponent>();
    ball->add<Rigidbody>()->bounciness = 0.0f;
    ball->set_local_position({0, 3, 0});
    PlayContext ctx;
    ctx.dt = 1.0f / 60.0f;
    float lowest = 3.0f;
    for (int i = 0; i < 240; i++) {
      s.update(ctx);
      lowest = std::min(lowest, ball->world_position().y);
    }
    std::printf("    the ball rests at y %.3f, lowest %.3f\n", ball->world_position().y, lowest);
    CHECK_NEAR(ball->world_position().y, 0.5f, 0.1f);
    CHECK(lowest > 0.3f);
  });

  test("round 474: AutoPosing's pins are worked out once and kept while the scene, the clip's contacts, the playhead and the locks hold: no scene walk over 60 frames with the handles drawn; a lock, a contact, a rename and an undo each give today's pins", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    GameObject *made = create_rig(ed.scene(), false, Vec3(0.0f));
    const uint64_t rig_id = made->id;
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + made->name);
    ed.command("anim new Pins474");
    ed.command("autopose on");
    r34_steps(ed, 6);
    auto bone_id = [&](const char *name) {
      const GameObject *g = ed.scene().find_by_name(name);
      return g ? g->id : (uint64_t)0;
    };
    auto sorted = [](std::vector<uint64_t> v) {
      std::sort(v.begin(), v.end());
      return v;
    };
    auto pins = [&] { return sorted(ed.autopose_pin_ids_for_test(rig_id, rig_id)); };
    auto feet = [&] {  // (today's rule, written out: the bones under the rig with "foot" in their names)
      std::vector<uint64_t> v;
      const GameObject *rig = ed.scene().find(rig_id);
      ed.scene().for_each([&](GameObject &g) {
        if (g.get<Bone>() && rig && ed.scene().is_ancestor(rig, &g) && to_lower(g.name).find("foot") != std::string::npos) v.push_back(g.id);
      });
      return sorted(v);
    };
    CHECK(feet().size() == 2 && pins() == feet());
    const size_t w0 = ed.autopose_pin_walks_for_test();
    CHECK(w0 >= 1);  // (the handles asked for them)
    r34_steps(ed, 60);
    std::printf("    60 unchanged frames: %zu scene walks for the pins\n", ed.autopose_pin_walks_for_test() - w0);
    CHECK(ed.autopose_pin_walks_for_test() == w0 && pins() == feet());
    /* A lock adds its bone; an unlock takes it away. */
    ed.command("autopose lock LeftHand");
    r34_steps(ed, 3);
    std::vector<uint64_t> want = feet();
    want.push_back(bone_id("LeftHand"));
    CHECK(pins() == sorted(want));
    const size_t w1 = ed.autopose_pin_walks_for_test();
    r34_steps(ed, 30);
    CHECK(ed.autopose_pin_walks_for_test() == w1);
    ed.command("autopose unlock LeftHand");
    r34_steps(ed, 3);
    CHECK(pins() == feet());
    /* A contact at the playhead replaces the feet; the playhead leaving it brings them back; the clip's contact removed too. */
    ed.command("anim frame 5");
    ed.command("body contacts add RightHand 0 10");
    r34_steps(ed, 3);
    CHECK(pins() == std::vector<uint64_t>{bone_id("RightHand")});
    ed.command("anim frame 20");
    r34_steps(ed, 3);
    CHECK(pins() == feet());
    ed.command("anim frame 5");
    r34_steps(ed, 3);
    CHECK(pins() == std::vector<uint64_t>{bone_id("RightHand")});
    ed.command("body contacts clear");
    r34_steps(ed, 3);
    CHECK(pins() == feet());
    /* A bone renamed out of the rule, then the undo that gives it back. */
    ed.scene().find_by_name("LeftFoot")->name = "Mover";
    ed.mark_changed_for_test("Rename a foot");
    r34_steps(ed, 3);
    CHECK(feet().size() == 1 && pins() == feet());
    ed.command("undo");
    r34_steps(ed, 3);
    CHECK(feet().size() == 2 && pins() == feet());
  });

  /* A rig with a clip keying the left hand's IK target and the spine every five frames, trails on, the playhead at 20. */
  auto trail_rig = [](Editor &ed, float key20) {
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + rig->name);
    ed.command("anim new Trail474");
    for (int f = 0; f <= 40; f += 5) {
      ed.command("anim key Spine Rotation 2 " + std::to_string(f) + " " + std::to_string(f % 10 ? 8 : 0));
      ed.command("anim key LeftHandIK Position 1 " + std::to_string(f) + " " + std::to_string(f == 20 ? key20 : 1.0f + 0.01f * (float)f));
    }
    ed.command("anim frame 20");
    ed.command("anim trails on");
    r34_steps(ed, 40);  // (the clip's length is what it is: 31 to 51 frames around the playhead, six a frame)
  };

  test("round 474: trails sample each frame once and pose the live scene for none while nothing they read changes; a key edited samples again the frames around it only, and the trail's points equal a full resample's", [=] {
    Editor ed;
    trail_rig(ed, 1.2f);
    const size_t sampled = ed.trail_frames_for_test();
    const size_t s0 = ed.trail_samples_for_test();
    CHECK(sampled >= 41 && s0 == sampled);
    r34_steps(ed, 60);
    std::printf("    60 unchanged frames: %zu live poses\n", ed.trail_samples_for_test() - s0);
    CHECK(ed.trail_samples_for_test() == s0);
    /* The key at frame 20 of the hand's target moved (Record's touch_keys): keys 10..30 are the frames it can move. */
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    AnimTrack *t = clip->find("LeftHandIK", "Position", 1);
    CHECK(t != nullptr);
    if (!t) return;
    t->set_key(20.0f, 1.5f);
    clip->touch_keys();
    for (int i = 0; i < 12; i++) ed.step_frame_headless();
    const size_t again = ed.trail_samples_for_test() - s0;
    std::printf("    a key edited: %zu frames sampled again of %zu\n", again, sampled);
    CHECK(again >= 1 && again <= 21 && ed.trail_frames_for_test() == sampled);
    /* The same clip sampled from the start, whole: the same points. */
    Editor fresh;
    trail_rig(fresh, 1.5f);
    float worst = 0.0f;
    size_t compared = 0;
    for (const char *bone : {"LeftHand", "Hips", "RightFoot", "Head"}) {
      const GameObject *a = ed.scene().find_by_name(bone), *b = fresh.scene().find_by_name(bone);
      CHECK(a && b);
      if (!a || !b) continue;
      for (int f = 0; f <= 40; f++) {
        Vec3 pa, pb;
        if (!ed.trail_at_for_test(a->id, f, pa) || !fresh.trail_at_for_test(b->id, f, pb)) continue;
        worst = std::max(worst, length(pa - pb));
        compared++;
      }
    }
    std::printf("    %zu points compared with a full sample: at most %g m apart\n", compared, (double)worst);
    CHECK(compared == 4 * 41 && worst < 1e-5f);
    /* Trails off: the copy of the clip's keys goes too. */
    CHECK(ed.trail_kept_tracks_for_test() > 0);
    ed.command("anim trails off");
    r34_steps(ed, 3);
    CHECK(ed.trail_kept_tracks_for_test() == 0 && ed.trail_frames_for_test() == 0);
  });

  test("round 474: the pins are kept while the playhead moves between frames that hold the same contacts: one walk on entering a contact's frames, none inside, one on leaving", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    GameObject *made = create_rig(ed.scene(), false, Vec3(0.0f));
    const uint64_t rig_id = made->id;
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + made->name);
    ed.command("anim new Scrub474");
    ed.command("autopose on");
    ed.command("anim frame 0");
    ed.command("body contacts add RightHand 10 20");
    r34_steps(ed, 4);
    const uint64_t hand = ed.scene().find_by_name("RightHand")->id;
    auto sorted = [](std::vector<uint64_t> v) {
      std::sort(v.begin(), v.end());
      return v;
    };
    std::vector<uint64_t> feet;
    ed.scene().for_each([&](GameObject &g) {
      if (g.get<Bone>() && to_lower(g.name).find("foot") != std::string::npos) feet.push_back(g.id);
    });
    feet = sorted(feet);
    ed.command("anim frame 1");  // (the first clip apply settles what it bumps)
    r34_steps(ed, 3);
    size_t walks = ed.autopose_pin_walks_for_test();
    auto at = [&](int frame, const std::vector<uint64_t> &want, size_t more, const char *what) {
      ed.command("anim frame " + std::to_string(frame));
      r34_steps(ed, 2);
      const bool ok = sorted(ed.autopose_pin_ids_for_test(rig_id, rig_id)) == want && ed.autopose_pin_walks_for_test() == walks + more;
      if (!ok) std::printf("    frame %d (%s): %zu walks since the last, wanted %zu\n", frame, what, ed.autopose_pin_walks_for_test() - walks, more);
      walks = ed.autopose_pin_walks_for_test();
      CHECK(ok);
    };
    for (int f = 0; f <= 9; f++) at(f, feet, 0, "before the contact");
    at(10, {hand}, 1, "enters it");
    for (int f = 11; f <= 20; f++) at(f, {hand}, 0, "inside it");
    at(21, feet, 1, "leaves it");
  });

  test("round 474: a Puppet drag on the skinned stand-in walks the scene for the pins at most once: skin evaluation moves no structure stamp", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    ed.command("benchscene avatarlikequick");
    r34_steps(ed, 3);
    GameObject *arm = nullptr, *hand = nullptr;
    ed.scene().for_each([&](GameObject &g) {
      if (!arm && g.get<Armature>()) arm = &g;
    });
    CHECK(arm != nullptr);
    if (!arm) return;
    ed.scene().for_each([&](GameObject &g) {
      if (!hand && g.get<Bone>() && ed.scene().is_ancestor(arm, &g) && to_lower(g.name).find("hand") != std::string::npos) hand = &g;
    });
    CHECK(hand != nullptr);
    if (!hand) return;
    const uint64_t hand_id = hand->id;
    ed.command("select " + arm->name);
    ed.command("autopose on");
    r34_steps(ed, 4);
    const Vec3 h0 = ed.scene().find(hand_id)->world_position();
    CHECK(ed.autopose_frame_for_test(hand_id, h0 + Vec3(0.01f, 0.02f, 0.0f)));
    ed.step_frame_headless();
    const size_t w0 = ed.autopose_pin_walks_for_test();
    for (int k = 2; k <= 7; k++) {
      CHECK(ed.autopose_frame_for_test(hand_id, h0 + Vec3(0.01f, 0.02f, 0.0f) * (float)k));
      ed.step_frame_headless();
    }
    std::printf("    six more drag frames with the handles drawn: %zu scene walks for the pins\n", ed.autopose_pin_walks_for_test() - w0);
    CHECK(ed.autopose_pin_walks_for_test() == w0);
    ed.autopose_release_for_test();
  });
}

/* ===================================================================== */
/* Round 474, the test engineer's pass: the scene's own physics with and without bodies, the pin cache's stale-hunting,  */
/* the trail cache's key-edit windows against a from-scratch sample                                                     */
/* ===================================================================== */
static GameObject *r474_cube(Scene &s, const char *name, Vec3 pos, Vec3 scale = Vec3(1.0f)) {
  GameObject *g = s.create(name);
  g->add<MeshFilter>()->mesh = primitives::cube();
  g->add<MeshRenderer>();
  g->set_local_scale(scale);
  g->add<ColliderComponent>()->shape = 4;
  g->set_local_position(pos);
  return g;
}

static GameObject *r474_ball(Scene &s, const char *name, Vec3 pos) {
  GameObject *g = r474_cube(s, name, pos);
  g->add<Rigidbody>()->bounciness = 0.0f;
  return g;
}

static void r474_run(Scene &s, int n) {
  PlayContext ctx;
  ctx.dt = 1.0f / 60.0f;
  for (int i = 0; i < n; i++) s.update(ctx);
}

static GameObject *r474_floor(Scene &s) { return r474_cube(s, "Floor", {0, -0.5f, 0}, {10.0f, 1.0f, 10.0f}); }  // (its top at y 0)

using R474Points = std::map<std::pair<uint64_t, int>, Vec3>;

/* Every bone's head at every frame the trail cache holds. */
static R474Points r474_points(Editor &ed) {
  R474Points out;
  std::vector<uint64_t> ids;
  ed.scene().for_each([&](GameObject &g) {
    if (g.get<Bone>()) ids.push_back(g.id);
  });
  for (uint64_t id : ids)
    for (int f = 0; f <= 70; f++) {
      Vec3 p;
      if (ed.trail_at_for_test(id, f, p)) out[{id, f}] = p;
    }
  return out;
}

struct R474Edit {
  size_t again = 0, whole = 0, kept_points = 0, fresh_points = 0, changed = 0;
  float worst = 0.0f;
  bool same_set = false;
};

/* After an edit made at `s0` samples: let the cache catch up, keep its points, drop it (trails off, on), sample from
 * nothing, and compare. `again` is how many frames the cache posed on the live scene for the edit. */
static R474Edit r474_after_edit(Editor &ed, size_t s0, const R474Points &before = {}) {
  r34_steps(ed, 16);
  R474Edit r;
  r.again = ed.trail_samples_for_test() - s0;
  r.whole = ed.trail_frames_for_test();
  const R474Points kept = r474_points(ed);
  for (const auto &[k, p] : kept) {
    auto it = before.find(k);
    if (it == before.end() || length(it->second - p) > 1e-6f) r.changed++;
  }
  ed.command("anim trails off");
  r34_steps(ed, 2);
  ed.command("anim trails on");
  r34_steps(ed, 16);
  const R474Points fresh = r474_points(ed);
  r.kept_points = kept.size(), r.fresh_points = fresh.size();
  /* Every point a fresh sample has, the kept cache has too and the same (it may hold more: frames an edit did not touch that
   * the playhead has since left behind). */
  r.same_set = true;
  for (const auto &[k, p] : fresh) {
    auto it = kept.find(k);
    if (it == kept.end()) {
      r.same_set = false;
      continue;
    }
    r.worst = std::max(r.worst, length(p - it->second));
  }
  return r;
}

static AnimTrack *r474_track(AnimationClip &clip, const char *bone, const char *prop, int axis) {
  for (AnimTrack &t : clip.tracks) {
    const size_t n = std::strlen(bone);
    const bool named = t.path.size() >= n && t.path.compare(t.path.size() - n, n, bone) == 0 && (t.path.size() == n || t.path[t.path.size() - n - 1] == '/');
    if (named && t.property == prop && t.axis == axis) return &t;
  }
  return nullptr;
}

/* The rig the trail tests share: Spine rotation and the left hand's IK target keyed every five frames, trails on, the playhead at 20. */
static void r474_trail_rig(Editor &ed) {
  ed.init_headless(1200, 900);
  ed.command("assist on physics");
  GameObject *rig = create_rig(ed.scene(), false, Vec3(0.0f));
  ed.mark_changed_for_test("Add the rig");
  ed.command("select " + rig->name);
  ed.command("anim new Trail474b");
  for (int f = 0; f <= 40; f += 5) {
    ed.command("anim key Spine Rotation 2 " + std::to_string(f) + " " + std::to_string(f % 10 ? 8 : 0));
    ed.command("anim key LeftHandIK Position 1 " + std::to_string(f) + " " + std::to_string(1.0f + 0.01f * (float)f));
  }
  ed.command("anim frame 20");
  ed.command("anim trails on");
  r34_steps(ed, 16);
}

static void tests_round474_more() {
  /* ---------------------------------------------------------------- A: the scene's own physics */
  test("round 474: with no body the scene's own physics asks no mesh for its bounds (nothing evaluated or built); once there is a body it does", [] {
    Scene s;
    r474_floor(s);
    GameObject *sub = r474_cube(s, "Sub", {3, 1, 0});
    sub->add<SubdivisionSurface>();
    r474_cube(s, "Other", {-3, 1, 0});
    const PoseCounts p0 = pose_counts();
    const MeshCounts m0 = mesh_counts();
    r474_run(s, 20);
    const PoseCounts pd = pose_counts() - p0;
    const MeshCounts md = mesh_counts() - m0;
    std::printf("    20 updates with no body: %llu evaluations, %llu built whole\n", (unsigned long long)pd.evaluations, (unsigned long long)md.full_builds);
    CHECK(pd.evaluations == 0 && md.full_builds == 0);
    r474_ball(s, "Ball", {0, 3, 0});
    const PoseCounts p1 = pose_counts();
    r474_run(s, 2);
    const uint64_t asked = (pose_counts() - p1).evaluations;
    std::printf("    two updates with a body: %llu evaluations\n", (unsigned long long)asked);
    CHECK(asked > 0);  // (the statics' bounds are still asked for: a ball must meet the subdivided cube's box)
  });

  test("round 474: a ball falls through nothing when there is no mesh under it, at the free-fall distance", [] {
    Scene s;
    GameObject *ball = r474_ball(s, "Ball", {0, 3, 0});
    r474_run(s, 60);
    const float y = ball->world_position().y;
    std::printf("    one second of free fall from y 3: y %.3f (no drag: %.3f)\n", y, 3.0f - 0.5f * 9.81f);
    CHECK(y < -1.6f && y > -2.2f);
    CHECK(std::fabs(ball->world_position().x) < 1e-5f && std::fabs(ball->world_position().z) < 1e-5f);
  });

  test("round 474: two balls dropped on a mesh floor stack on each other and stay put (bodies collide with bodies, both rest on the floor)", [] {
    Scene s;
    r474_floor(s);
    GameObject *low = r474_ball(s, "Low", {0, 1.0f, 0});
    GameObject *high = r474_ball(s, "High", {0, 3.0f, 0});
    r474_run(s, 360);
    const float yl = low->world_position().y, yh = high->world_position().y;
    std::printf("    stack at rest: low %.3f, high %.3f\n", yl, yh);
    CHECK_NEAR(yl, 0.5f, 0.15f);
    CHECK(yh > yl + 0.85f && yh < yl + 1.3f);
    r474_run(s, 60);
    CHECK_NEAR(low->world_position().y, yl, 0.02f);
    CHECK_NEAR(high->world_position().y, yh, 0.02f);
  });

  test("round 474: a kinematic body never moves and a ball lands on it; a disabled Rigidbody with a collider remains a floor; an inactive floor is none", [] {
    {
      Scene s;
      GameObject *plat = r474_cube(s, "Platform", {0, 0, 0});
      plat->add<Rigidbody>()->is_kinematic = true;
      GameObject *ball = r474_ball(s, "Ball", {0, 3, 0});
      r474_run(s, 240);
      std::printf("    on a kinematic platform: ball y %.3f, platform y %.4f\n", ball->world_position().y, plat->world_position().y);
      CHECK(plat->world_position().y == 0.0f);
      CHECK(ball->world_position().y > 0.85f && ball->world_position().y < 1.2f);
    }
    {
      Scene s;
      GameObject *slab = r474_cube(s, "Slab", {0, 0, 0});
      slab->add<Rigidbody>()->enabled = false;
      GameObject *ball = r474_ball(s, "Ball", {0, 3, 0});
      r474_run(s, 240);
      std::printf("    on a disabled-Rigidbody slab: ball y %.3f\n", ball->world_position().y);
      CHECK(slab->world_position().y == 0.0f);
      CHECK(ball->world_position().y > 0.85f && ball->world_position().y < 1.2f);
    }
    {
      Scene s;
      GameObject *fl = r474_floor(s);
      fl->active = false;
      GameObject *ball = r474_ball(s, "Ball", {0, 3, 0});
      r474_run(s, 120);
      CHECK(ball->world_position().y < -1.0f);
    }
  });

  test("round 474: a body added after quiet frames lands on the floor, a body destroyed leaves the others and the floor alone, and a scene left with none steps cleanly", [] {
    Scene s;
    GameObject *fl = r474_floor(s);
    r474_run(s, 30);
    CHECK(fl->world_position().y == -0.5f);
    GameObject *a = r474_ball(s, "A", {-2, 3, 0});
    GameObject *b = r474_ball(s, "B", {2, 3, 0});
    const uint64_t bid = b->id;
    r474_run(s, 240);
    CHECK_NEAR(a->world_position().y, 0.5f, 0.1f);
    CHECK_NEAR(b->world_position().y, 0.5f, 0.1f);
    s.destroy(b);
    CHECK(s.find(bid) == nullptr);
    r474_run(s, 60);
    CHECK_NEAR(a->world_position().y, 0.5f, 0.1f);
    s.destroy(a);
    const PoseCounts p0 = pose_counts();
    r474_run(s, 30);
    CHECK((pose_counts() - p0).evaluations == 0);
    CHECK(fl->world_position().y == -0.5f && fl->local().scale.x == 10.0f);
  });

  test("round 474: a ball on a mesh that is raised each frame rides it up (the statics are read at each step, not once)", [] {
    Scene s;
    GameObject *fl = r474_floor(s);
    GameObject *ball = r474_ball(s, "Ball", {0, 0.5f, 0});
    r474_run(s, 60);
    float worst_gap = 0.0f;
    for (int i = 1; i <= 120; i++) {
      fl->set_local_position({0, -0.5f + 0.5f * (float)i / 120.0f, 0});
      r474_run(s, 1);
      worst_gap = std::max(worst_gap, (fl->world_position().y + 0.5f + 0.5f) - ball->world_position().y);  // how far the ball is below where it should rest
    }
    std::printf("    floor up 0.5 m: ball y %.3f, worst sink %.3f\n", ball->world_position().y, worst_gap);
    CHECK(!s.physics);  // Standalone updates keep the live-bounds solver until Play starts.
    CHECK_NEAR(ball->world_position().y, 1.0f, 0.15f);
    CHECK(worst_gap < 0.2f);
  });

  test("round 474: Play with the springs, the Scene view and the Game view both open: no render mesh is built whole beyond the outline shells over 30 frames", [] {
    Editor ed;
    r34_open(ed);
    ed.command("benchscene avatarlikequick");
    r34_steps(ed, 3);
    ed.command("play");
    r34_steps(ed, 10);
    CHECK(ed.window_rect_for_test(WindowKind::Game).w > 0 && ed.window_rect_for_test(WindowKind::Scene).w > 0);
    const MeshCounts c0 = mesh_counts();
    const PoseCounts p0 = pose_counts();
    r34_steps(ed, 30);
    const MeshCounts d = mesh_counts() - c0;
    const PoseCounts pd = pose_counts() - p0;
    std::printf("    30 frames, two views: %llu built whole, %llu in place, %llu refused, %llu spring chains, %llu outline shells\n", (unsigned long long)d.full_builds,
                (unsigned long long)d.in_place, (unsigned long long)d.in_place_refused, (unsigned long long)pd.spring_chains, (unsigned long long)pd.outline_shells);
    CHECK(pd.spring_chains > 0);
    CHECK(d.full_builds <= pd.outline_shells);
    CHECK(d.in_place_refused == 0);
    ed.command("stop");
    r34_steps(ed, 3);
  });

  test("round 474: a Rigidbody ball dropped over the stand-in character in Play comes to rest (the posed character's bounds are still a floor once there is a body)", [] {
    /* The scene's own physics step is what this pins (round 474 changed it). With the Jolt world a mesh without a
     * collider is no floor and the ball falls on: that build is left to the physics group's own tests. */
    if (physics_jolt_available()) return;
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("benchscene avatarlikequick");
    r34_steps(ed, 3);
    AABB all;
    ed.scene().for_each([&](GameObject &g) {
      if (g.get<MeshFilter>() && g.get<MeshRenderer>()) {
        all.add(g.world_bounds());
        if (!g.get<ColliderComponent>()) g.add<ColliderComponent>()->shape = 4;
      }
    });
    CHECK(all.valid());
    GameObject *ball = ed.scene().create("DroppedBall");
    ball->add<MeshFilter>()->mesh = primitives::cube();
    ball->add<MeshRenderer>();
    ball->set_local_scale(Vec3(0.2f));
    ball->add<ColliderComponent>();
    ball->add<Rigidbody>()->bounciness = 0.0f;
    ball->set_local_position({all.center().x, all.max.y + 1.0f, all.center().z});
    ed.mark_changed_for_test("Add the ball");
    const uint64_t id = ball->id;
    ed.command("play");
    r34_steps(ed, 240);
    GameObject *b = ed.scene().find(id);
    CHECK(b != nullptr);
    if (!b) return;
    const float y1 = b->world_position().y;
    r34_steps(ed, 30);
    const float y2 = b->world_position().y;
    std::printf("    ball: dropped from %.2f, rests at %.3f (character spans %.2f..%.2f)\n", all.max.y + 1.0f, y2, all.min.y, all.max.y);
    CHECK(std::fabs(y2 - y1) < 0.05f);
    CHECK(y2 > all.min.y - 0.5f);
    ed.command("stop");
  });

  /* ---------------------------------------------------------------- B: the pins */
  test("round 474: the pins follow every change that moves them (rename, delete, reparent, another rig, clip, contact, playhead, lock, undo / redo, Play / Stop, new scene) with one scene walk each, and none while only transforms change", [] {
    Editor ed;
    ed.init_headless(1200, 900);
    ed.command("assist on physics");
    ed.command("autopose prior off");
    GameObject *made = create_rig(ed.scene(), false, Vec3(0.0f));
    const uint64_t arm = made->id;
    const std::string arm_name = made->name;
    ed.mark_changed_for_test("Add the rig");
    ed.command("select " + arm_name);
    ed.command("anim new Pins474b");
    ed.command("redraw always");  // (every frame is drawn, the handles with it: idle frames really ask for the pins)
    ed.command("autopose on");
    r34_steps(ed, 6);
    auto sorted = [](std::vector<uint64_t> v) {
      std::sort(v.begin(), v.end());
      return v;
    };
    auto pins_of = [&](uint64_t rid) { return sorted(ed.autopose_pin_ids_for_test(rid, rid)); };
    auto feet_of = [&](uint64_t rid) {  // (the rule written out)
      std::vector<uint64_t> v;
      const GameObject *rig = ed.scene().find(rid);
      ed.scene().for_each([&](GameObject &g) {
        if (g.get<Bone>() && rig && ed.scene().is_ancestor(rig, &g) && to_lower(g.name).find("foot") != std::string::npos) v.push_back(g.id);
      });
      return sorted(v);
    };
    auto bone = [&](const char *name) -> GameObject * { return ed.scene().find_by_name(name); };
    auto id_of = [&](const char *name) { return bone(name) ? bone(name)->id : (uint64_t)0; };
    /* One change: the cache made current first, the change, a few frames with the handles drawn, then the answer. */
    const std::vector<uint64_t> RULE = {~(uint64_t)0};  // (as wanted: the feet rule worked out after the change)
    auto change = [&](const char *what, const std::function<void()> &edit, const std::vector<uint64_t> &want_in, size_t walks, size_t most = 0) {
      pins_of(arm);
      const size_t w0 = ed.autopose_pin_walks_for_test();
      edit();
      r34_steps(ed, 12);  // (the handles are drawn in these)
      const size_t by_frames = ed.autopose_pin_walks_for_test() - w0;
      const std::vector<uint64_t> got = pins_of(arm);
      const size_t w = ed.autopose_pin_walks_for_test() - w0;
      const std::vector<uint64_t> want = want_in == RULE ? feet_of(arm) : want_in;
      const bool ok = got == sorted(want) && w >= walks && w <= std::max(walks, most);
      std::printf("    %-52s pins %zu (want %zu), walks %zu (%zu by the handles)%s\n", what, got.size(), want.size(), w, by_frames, ok ? "" : "   <-- STALE?");
      CHECK(got == sorted(want));
      CHECK(w >= walks && w <= std::max(walks, most));
    };
    CHECK(feet_of(arm).size() == 2 && pins_of(arm) == feet_of(arm));
    /* The handles ask for the pins themselves: a change shows a walk before the test asks. */
    {
      const size_t w0 = ed.autopose_pin_walks_for_test();
      ed.scene().find_by_name("LeftFoot")->name = "Mover";
      ed.mark_changed_for_test("Rename a foot");
      r34_steps(ed, 3);
      CHECK(ed.autopose_pin_walks_for_test() <= w0 + 1);  // (the drawn handles walked once, or the Scene view was not redrawn: they were not asked - no pins_of in between)
      ed.scene().find_by_name("Mover")->name = "LeftFoot";
      ed.mark_changed_for_test("Rename it back");
      r34_steps(ed, 3);
    }
    change("a foot renamed away from 'foot'", [&] { bone("LeftFoot")->name = "Mover", ed.mark_changed_for_test("Rename"); }, {id_of("RightFoot")}, 1);
    change("...and back to it", [&] { bone("Mover")->name = "LeftFoot", ed.mark_changed_for_test("Rename"); }, RULE, 1);
    CHECK(feet_of(arm).size() == 2);
    change("a bone renamed into the rule (Hips -> HipsFoot)", [&] { bone("Hips")->name = "HipsFoot", ed.mark_changed_for_test("Rename"); }, RULE, 1);
    CHECK(pins_of(arm) == feet_of(arm) && feet_of(arm).size() == 3);
    change("...and back", [&] { bone("HipsFoot")->name = "Hips", ed.mark_changed_for_test("Rename"); }, RULE, 1);
    CHECK(feet_of(arm).size() == 2);
    /* A bone taken out of the armature and put back: the funnel alone (no mark_changed) must be enough. */
    {
      GameObject *foot = bone("RightFoot");
      const uint64_t parent_id = foot->parent->id;
      const uint64_t foot_id = foot->id;
      const uint64_t before = edit_epoch::structure();
      const std::vector<uint64_t> left_only = {id_of("LeftFoot")};
      change("a foot reparented out of the armature", [&] { ed.scene().set_parent(ed.scene().find(foot_id), nullptr); }, left_only, 1);
      std::printf("    set_parent moved edit_epoch::structure() by %llu\n", (unsigned long long)(edit_epoch::structure() - before));
      CHECK(edit_epoch::structure() != before);
      change("...and back into it", [&] { ed.scene().set_parent(ed.scene().find(foot_id), ed.scene().find(parent_id)); }, RULE, 1);
      CHECK(feet_of(arm).size() == 2);
    }
    /* A bone destroyed. */
    {
      change("a foot destroyed", [&] { ed.scene().destroy(bone("RightFoot")), ed.mark_changed_for_test("Destroy"); }, {id_of("LeftFoot")}, 1, 2);  // (a destroy leaves a second structure bump on the frame after)
      CHECK(feet_of(arm).size() == 1);
      ed.command("undo");
      r34_steps(ed, 3);
      CHECK(pins_of(arm) == feet_of(arm));
      std::printf("    after the undo: %zu feet\n", feet_of(arm).size());
    }
    /* A second rig: its own pins; the first's again when asked. */
    {
      GameObject *second = create_rig(ed.scene(), false, Vec3(4.0f, 0.0f, 0.0f));
      second->name = "SecondRig474";
      const uint64_t arm2 = second->id;
      ed.mark_changed_for_test("Add another rig");
      r34_steps(ed, 3);
      CHECK(feet_of(arm2).size() == 2 && feet_of(arm2) != feet_of(arm));
      const size_t w0 = ed.autopose_pin_walks_for_test();
      CHECK(pins_of(arm2) == feet_of(arm2));
      CHECK(pins_of(arm) == feet_of(arm));
      CHECK(pins_of(arm2) == feet_of(arm2));
      std::printf("    alternating two rigs: %zu walks for three asks\n", ed.autopose_pin_walks_for_test() - w0);
      CHECK(ed.autopose_pin_walks_for_test() - w0 == 3);  // (one answer is kept: each ask for the other rig walks)
      ed.command("select SecondRig474");
      r34_steps(ed, 4);
      CHECK(pins_of(arm2) == feet_of(arm2));
      ed.command("select " + arm_name);
      r34_steps(ed, 4);
      CHECK(pins_of(arm) == feet_of(arm));
      ed.scene().destroy(ed.scene().find(arm2));
      ed.mark_changed_for_test("Remove the other rig");
      r34_steps(ed, 3);
    }
    /* The dragged bone: the pins of a drag of the left hand leave the hand out (and what is above it). */
    {
      const std::vector<uint64_t> drag = sorted(ed.autopose_pin_ids_for_test(arm, id_of("LeftHand")));
      CHECK(drag == feet_of(arm));  // (neither foot is the hand or above it)
      const std::vector<uint64_t> drag_foot = sorted(ed.autopose_pin_ids_for_test(arm, id_of("LeftFoot")));
      CHECK(drag_foot == std::vector<uint64_t>{id_of("RightFoot")});  // (the dragged foot is not its own pin)
      CHECK(pins_of(arm) == feet_of(arm));  // (and the next ask with another dragged bone is not the kept answer)
    }
    /* The clip swapped for another with the same (no) contacts: pins the same, one walk. */
    change("the clip swapped for another with the same contacts", [&] { ed.command("anim new Pins474c"); }, RULE, 1);
    /* A contact edited in place (the clip's own list, no version bump). */
    ed.command("body contacts add RightHand 0 10");
    ed.command("anim frame 5");
    r34_steps(ed, 3);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && clip->contacts.size() == 1);
    if (clip && clip->contacts.size() == 1) {
      CHECK(pins_of(arm) == std::vector<uint64_t>{id_of("RightHand")});
      change("a contact's bone edited in place", [&] { clip->contacts[0].bone = "LeftHand"; }, {id_of("LeftHand")}, 1);
      change("a contact's from edited past the playhead", [&] { clip->contacts[0].from = 6.0f; }, RULE, 1);
      change("a contact's from edited back before it", [&] { clip->contacts[0].from = 2.0f; }, {id_of("LeftHand")}, 1);
      change("a contact's to edited short of the playhead", [&] { clip->contacts[0].to = 4.0f; }, RULE, 1);
      change("a contact's to edited to the playhead's frame", [&] { clip->contacts[0].to = 5.0f; }, {id_of("LeftHand")}, 1);
      change("the playhead out of the contact", [&] { ed.command("anim frame 20"); }, RULE, 1);
      change("the playhead into it again", [&] { ed.command("anim frame 4"); }, {id_of("LeftHand")}, 1);
      change("the contacts cleared", [&] { ed.command("body contacts clear"); }, RULE, 1);
    }
    /* The locks. */
    {
      std::vector<uint64_t> with_head = feet_of(arm);
      with_head.push_back(id_of("Head"));
      change("a lock added (Head)", [&] { ed.command("autopose lock Head"); }, with_head, 1);
      change("the lock removed", [&] { ed.command("autopose unlock Head"); }, RULE, 1);
      ed.command("autopose lock Head");
      r34_steps(ed, 3);
      change("the locked bone destroyed", [&] { ed.scene().destroy(bone("Head")), ed.mark_changed_for_test("Destroy"); }, RULE, 1, 2);
      ed.command("undo");
      r34_steps(ed, 3);
      CHECK(pins_of(arm).size() >= 2);
      ed.command("autopose unlock Head");
    }
    /* Undo and redo of a rename. */
    {
      bone("RightFoot")->name = "Stepper";
      ed.mark_changed_for_test("Rename a foot");
      r34_steps(ed, 3);
      CHECK(feet_of(arm).size() == 1 && pins_of(arm) == feet_of(arm));
      change("the undo of a rename", [&] { ed.command("undo"); }, RULE, 1);
      std::printf("    the undo gave back %zu feet, pins %zu\n", feet_of(arm).size(), pins_of(arm).size());
      CHECK(feet_of(arm).size() == 2 && pins_of(arm) == feet_of(arm));
      change("the redo of it", [&] { ed.command("redo"); }, RULE, 1);
      CHECK(feet_of(arm).size() == 1 && pins_of(arm) == feet_of(arm));
      ed.command("undo");
      r34_steps(ed, 3);
      CHECK(feet_of(arm).size() == 2 && pins_of(arm) == feet_of(arm));
    }
    /* Play and Stop. */
    {
      pins_of(arm);
      const size_t w0 = ed.autopose_pin_walks_for_test();
      ed.command("play");
      r34_steps(ed, 4);
      const std::vector<uint64_t> in_play = pins_of(arm);
      std::printf("    in Play: %zu pins, %zu walks; rule says %zu\n", in_play.size(), ed.autopose_pin_walks_for_test() - w0, feet_of(arm).size());
      CHECK(in_play == feet_of(arm));
      const size_t w1 = ed.autopose_pin_walks_for_test();
      ed.command("stop");
      r34_steps(ed, 4);
      CHECK(pins_of(arm) == feet_of(arm));
      std::printf("    after Stop: %zu walks, %zu pins\n", ed.autopose_pin_walks_for_test() - w1, pins_of(arm).size());
      CHECK(ed.autopose_pin_walks_for_test() > w1 || ed.autopose_pin_walks_for_test() > w0);
    }
    /* Quiet frames: nothing walks over 120 idle frames; transforms alone don't either. */
    {
      pins_of(arm);
      const size_t w0 = ed.autopose_pin_walks_for_test();
      r34_steps(ed, 120);
      CHECK(ed.autopose_pin_walks_for_test() == w0);
      const Vec3 home = bone("Hips")->local().position;
      for (int i = 0; i < 30; i++) {
        bone("Hips")->set_local_position(home + Vec3(0.002f * (float)i, 0.0f, 0.0f));
        ed.step_frame_headless();
      }
      std::printf("    120 idle frames and 30 frames of a moving hips: %zu walks\n", ed.autopose_pin_walks_for_test() - w0);
      CHECK(ed.autopose_pin_walks_for_test() == w0);
      CHECK(pins_of(arm) == feet_of(arm));
      /* For the record: a drag that marks a change each frame (Record's, the Inspector's) does walk each frame. */
      const size_t w1 = ed.autopose_pin_walks_for_test();
      for (int i = 0; i < 10; i++) {
        bone("Hips")->set_local_position(home + Vec3(0.0f, 0.002f * (float)i, 0.0f));
        ed.mark_changed_for_test("Move");
        ed.step_frame_headless();
      }
      std::printf("    10 frames with a mark_changed each: %zu walks\n", ed.autopose_pin_walks_for_test() - w1);
      bone("Hips")->set_local_position(home);
      ed.mark_changed_for_test("Home");
      r34_steps(ed, 3);
      const size_t w2 = ed.autopose_pin_walks_for_test();
      ed.command("autopose drag LeftHand 0.5 1.2 0.3");
      r34_steps(ed, 3);
      std::printf("    one console drag of the left hand: %zu walks\n", ed.autopose_pin_walks_for_test() - w2);
      CHECK(pins_of(arm) == feet_of(arm));
    }
    /* A new scene: the rig is gone, a rig made there gets its own pins even if an id repeats. */
    {
      const uint64_t before_serial = ed.scene().serial;
      ed.command("newscene");
      r34_steps(ed, 3);
      CHECK(ed.scene().serial != before_serial);
      CHECK(pins_of(arm).empty() || pins_of(arm) == feet_of(arm));
      GameObject *fresh = create_rig(ed.scene(), false, Vec3(0.0f));
      const uint64_t fresh_id = fresh->id;
      ed.mark_changed_for_test("Add a rig");
      r34_steps(ed, 3);
      CHECK(feet_of(fresh_id).size() == 2 && pins_of(fresh_id) == feet_of(fresh_id));
      std::printf("    new scene: rig ids %llu then %llu\n", (unsigned long long)arm, (unsigned long long)fresh_id);
    }
  });

  /* ---------------------------------------------------------------- C: the trails */
  test("round 474: after each kind of key edit the trail's points equal a from-scratch sample, and an edit inside a track samples only the frames around it", [] {
    Editor ed;
    r474_trail_rig(ed);
    const size_t whole = ed.trail_frames_for_test();
    std::printf("    the trail holds %zu frames\n", whole);
    CHECK(whole >= 41);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    enum { Partial, Any, Whole };
    auto edit = [&](const char *what, int expect, const std::function<void()> &fn) {
      clip = ed.anim_clip_for_test();
      const size_t s0 = ed.trail_samples_for_test();
      const R474Points before = r474_points(ed);
      fn();
      const R474Edit r = r474_after_edit(ed, s0, before);
      const bool eq = r.same_set && r.worst < 1e-5f;
      const bool count = expect == Any || (expect == Partial ? (r.again >= 1 && r.again < r.whole) : r.again >= r.whole);
      std::printf("    %-58s %3zu of %3zu frames posed again, worst %.2g m%s\n", what, r.again, r.whole, (double)r.worst, eq && count ? "" : "   <-- FAILS");
      CHECK(r.kept_points > 0);
      CHECK(r.same_set);
      CHECK(r.worst < 1e-5f);
      CHECK(count);
      if (expect == Partial) CHECK(r.changed > 0);  // (the edit moved something: a cache that ignored it would pass the rest)
    };
    auto ik = [&] { return r474_track(*clip, "LeftHandIK", "Position", 1); };
    auto spine = [&] { return r474_track(*clip, "Spine", "Rotation", 2); };
    CHECK(ik() != nullptr && spine() != nullptr);
    if (!ik() || !spine()) return;
    edit("one key's value changed (frame 20)", Partial, [&] { ik()->set_key(20.0f, 1.6f), clip->touch_keys(); });
    edit("the first key's value changed", Partial, [&] { ik()->set_key(0.0f, 0.7f), clip->touch_keys(); });
    edit("the last key's value changed", Partial, [&] { ik()->set_key(40.0f, 1.9f), clip->touch_keys(); });
    edit("a key added in the middle (22.5, between keys)", Partial, [&] { ik()->set_key(22.5f, 0.4f), clip->touch_keys(); });
    edit("a key added before the first (frame -4)", Partial, [&] { ik()->set_key(-4.0f, 0.3f), clip->touch_keys(); });
    edit("a key added after the last (frame 47)", Partial, [&] { ik()->set_key(47.0f, 0.2f), clip->touch_keys(); });
    edit("a key removed in the middle (frame 25)", Partial, [&] {
      AnimTrack *t = ik();
      const int k = t->key_at(25.0f);
      CHECK(k >= 0);
      if (k >= 0) t->keys.erase(t->keys.begin() + k);
      clip->touch_keys();
    });
    edit("the first key removed", Partial, [&] { ik()->keys.erase(ik()->keys.begin()), clip->touch_keys(); });
    edit("the last key removed", Partial, [&] { ik()->keys.pop_back(), clip->touch_keys(); });
    edit("a key moved in time (30 -> 32.5)", Partial, [&] {
      AnimTrack *t = ik();
      const int k = t->key_at(30.0f);
      CHECK(k >= 0);
      if (k < 0) return;
      const float v = t->keys[(size_t)k].value;
      t->keys.erase(t->keys.begin() + k);
      t->set_key(32.5f, v);
      clip->touch_keys();
    });
    edit("a key moved past two neighbours (10 -> 26)", Partial, [&] {
      AnimTrack *t = ik();
      const int k = t->key_at(10.0f);
      CHECK(k >= 0);
      if (k < 0) return;
      const float v = t->keys[(size_t)k].value + 0.3f;
      t->keys.erase(t->keys.begin() + k);
      t->set_key(26.0f, v);
      clip->touch_keys();
    });
    edit("a key's tangent made flat (console)", Partial, [&] { ed.command("anim tangent LeftHandIK Position 1 15 flat"); });
    edit("a key's tangent made free with slopes (console)", Partial, [&] { ed.command("anim tangent LeftHandIK Position 1 20 free 0.2 0.4"); });
    edit("a key's interpolation made constant (console)", Partial, [&] { ed.command("anim interp LeftHandIK Position 1 5 constant"); });
    edit("a key's interpolation made linear (console)", Partial, [&] { ed.command("anim interp LeftHandIK Position 1 35 linear"); });
    edit("a key added by the console (anim key)", Partial, [&] { ed.command("anim key LeftHandIK Position 1 12 1.35"); });
    edit("two tracks edited in one step (spine key 5, hand key 35)", Partial, [&] {
      spine()->set_key(5.0f, 20.0f);
      ik()->set_key(35.0f, 1.1f);
      clip->touch_keys();
    });
    edit("another bone's track edited (spine key 30: the hand is under it)", Partial, [&] { spine()->set_key(30.0f, 25.0f), clip->touch_keys(); });
    edit("two tracks edited with a touch each, in one frame", Partial, [&] {
      spine()->set_key(15.0f, -12.0f), clip->touch_keys();
      ik()->set_key(15.0f, 0.5f), clip->touch_keys();
    });
    edit("a track added (the head's rotation)", Whole, [&] {
      AnimTrack &t = clip->track("Hips/Spine/Neck/Head", "Rotation", 0);
      t.set_key(10.0f, 0.0f), t.set_key(30.0f, 20.0f);
      clip->touch();
    });
    edit("a key edited on the track just added", Any, [&] { r474_track(*clip, "Head", "Rotation", 0)->set_key(20.0f, -30.0f), clip->touch_keys(); });
    edit("a track removed (the head's)", Whole, [&] {
      clip->tracks.erase(std::remove_if(clip->tracks.begin(), clip->tracks.end(), [](const AnimTrack &t) { return t.path.size() >= 4 && t.path.compare(t.path.size() - 4, 4, "Head") == 0; }),
                         clip->tracks.end());
      clip->touch();
    });
    edit("a track replaced by another of the same count (spine z -> spine x)", Whole, [&] {
      AnimTrack *t = spine();
      t->axis = 0;
      clip->touch();
    });
    edit("...and the keys of it edited", Any, [&] { r474_track(*clip, "Spine", "Rotation", 0)->set_key(20.0f, 30.0f), clip->touch_keys(); });
    edit("the clip's length shortened (60 -> 45)", Whole, [&] { clip->length = 45.0f, clip->touch(); });
    edit("the clip's frame rate changed (60 -> 30)", Whole, [&] { clip->frame_rate = 30.0f, clip->touch(); });
    edit("the clip's loop flag turned off", Whole, [&] { clip->loop = !clip->loop, clip->touch(); });
    edit("the length changed without a version bump (touch_keys only)", Any, [&] { clip->length = 50.0f, clip->touch_keys(); });
    edit("the clip swapped for a new empty one", Whole, [&] { ed.command("anim new Swapped474"); });
    edit("a key added on the swapped-in clip", Any, [&] { ed.command("anim key LeftHandIK Position 1 20 1.8"); });
    edit("a second key added by the console, then", Any, [&] { ed.command("anim key LeftHandIK Position 1 30 0.2"); });
    edit("...its undo", Any, [&] { ed.command("undo"); });
    edit("...and its redo", Any, [&] { ed.command("redo"); });
    edit("the playhead far off (frame 58), then a key edited behind the window", Any, [&] {
      ed.command("anim frame 58");
      r34_steps(ed, 14);
      r474_track(*clip, "LeftHandIK", "Position", 1)->set_key(10.0f, 2.0f), clip->touch_keys();
    });
    edit("the playhead back at the edited key (frame 10)", Any, [&] { ed.command("anim frame 10"); });
  });

  test("round 474: Record keying while a handle is dragged across 20 frames leaves a trail equal to a from-scratch sample, at a fixed playhead and across frames", [] {
    for (int variant = 0; variant < 2; variant++) {
      Editor ed;
      r474_trail_rig(ed);
      ed.command("anim record on");
      r34_steps(ed, 2);
      GameObject *target = ed.scene().find_by_name("LeftHandIK");
      CHECK(target != nullptr);
      if (!target) return;
      const Vec3 home = target->local().position;
      const size_t s0 = ed.trail_samples_for_test();
      for (int i = 0; i < 20; i++) {
        if (variant == 1) ed.command("anim frame " + std::to_string(10 + i));
        ed.step_frame_headless();
        ed.scene().find_by_name("LeftHandIK")->set_local_position(home + Vec3(0.01f * (float)i, 0.02f * (float)i, 0.0f));
        ed.mark_changed_for_test("Drag");
        ed.step_frame_headless();
      }
      ed.command("anim record off");
      const R474Edit r = r474_after_edit(ed, s0);
      std::printf("    drag %s: %zu frames posed for 20 key edits, trail %zu frames, worst %.2g m\n", variant ? "across frames" : "at one frame", r.again, r.whole, (double)r.worst);
      CHECK(r.kept_points > 0 && r.same_set && r.worst < 1e-5f);
      AnimationClipPtr clip = ed.anim_clip_for_test();
      const AnimTrack *t = clip ? clip->find("LeftHandIK", "Position", 1) : nullptr;
      const int k20 = t ? t->key_at(20.0f) : -1;
      CHECK(k20 >= 0 && t->keys[(size_t)k20].value > 1.4f);  // (the drag keyed the target: frame 20 holds its last place)
      if (variant == 1) CHECK(t->keys.size() > 9);  // (and new keys on the frames it crossed)
    }
  });
}

/* ===================================================================== */
/* Round 541 (task 0521, ADR 0148): quaternion rotation tracks, Convert Rotation, world-space copy / paste, Paste Pose, Align to */
/* Transform Orientation, scrubbing pauses playback, Wrap Playhead                                                                 */
/* ===================================================================== */

static void r541_key(AnimationClip &c, const char *path, const char *prop, int axis, float frame, float value, int interp = AnimLinear) {
  c.track(path, prop, axis).set_key(frame, value, interp, false);
}

static float r541_mat_err(const Mat4 &a, const Mat4 &b) {
  float worst = 0.0f;
  for (int i = 0; i < 16; i++) worst = std::max(worst, std::fabs(a.m[i] - b.m[i]));
  return worst;
}

/* A root with a parent that moves and turns, a child bone under it (moving and turning too), and an unparented target. */
struct R541World {
  Scene s;
  GameObject *root = nullptr, *parent = nullptr, *child = nullptr, *target = nullptr, *target2 = nullptr;
  AnimationClip clip;
  R541World() {
    root = s.create("R");
    parent = s.create("P", root);
    child = s.create("C", parent);
    target = s.create("T", root);
    target2 = s.create("T2", root);
    child->set_local_position({0, 1, 0});
    clip.length = 10;
    r541_key(clip, "P", "Position", 0, 0, 0), r541_key(clip, "P", "Position", 0, 10, 2);
    r541_key(clip, "P", "Rotation", 1, 0, 0), r541_key(clip, "P", "Rotation", 1, 10, 90);
    r541_key(clip, "P/C", "Rotation", 2, 0, 0), r541_key(clip, "P/C", "Rotation", 2, 10, 30);
    r541_key(clip, "P/C", "Position", 1, 0, 1), r541_key(clip, "P/C", "Position", 1, 10, 2);
  }
  /* How far `obj` is from the copied matrices over every frame of the paste (0..10 shifted by `at`). */
  float off_by(GameObject *obj, const WorldCopy &copy, float at = 0.0f) {
    float worst = 0.0f;
    for (int f = copy.first; f <= copy.last; f++) {
      apply_clip(clip, *root, at + (float)(f - copy.first));
      worst = std::max(worst, r541_mat_err(obj->world_matrix(), copy.sources[0].world[(size_t)(f - copy.first)]));
    }
    return worst;
  }
};

/* A rig for the Convert Rotation tests: a bone B with a child B2, Euler keys on both. */
struct R541Rig {
  Scene s;
  GameObject *root = nullptr, *b = nullptr, *b2 = nullptr;
  AnimationClip clip;
  R541Rig() {
    root = s.create("Hero");
    b = s.create("B", root);
    b->add<Bone>();
    b2 = s.create("B2", b);
    b2->set_local_position({0, 1, 0});
    b2->add<Bone>();
    for (int k = 0; k < 4; k++) r541_key(clip, "B", "Rotation", 1, 10.0f * (float)k, 90.0f * (float)k);  // 0 -> 270 degrees about Y
    r541_key(clip, "B", "Rotation", 0, 0, 0), r541_key(clip, "B", "Rotation", 0, 30, 20);
    r541_key(clip, "B/B2", "Rotation", 2, 0, 0), r541_key(clip, "B/B2", "Rotation", 2, 20, 150), r541_key(clip, "B/B2", "Rotation", 2, 30, 100);
    clip.length = 30;
  }
  float worst_difference(const AnimationClip &a, const AnimationClip &c, std::initializer_list<float> frames) {
    float worst = 0.0f;
    for (float f : frames) {
      apply_clip(a, *root, f);
      const Mat4 m1 = b->world_matrix(), m2 = b2->world_matrix();
      apply_clip(c, *root, f);
      worst = std::max(worst, std::max(r541_mat_err(m1, b->world_matrix()), r541_mat_err(m2, b2->world_matrix())));
    }
    return worst;
  }
};

/* A number typed into one of the Adjust Last panel's fields (a double click, Ctrl+A, the digits, Enter). */
static bool r541_type(Editor &ed, const std::string &key, const std::string &text) {
  ed.record_buttons_for_test(true);
  Recti r;
  for (int i = 0; i < 4 && !ed.button_rect_for_test(key, r); i++) ed.step_frame_headless();
  if (!ed.button_rect_for_test(key, r)) return false;
  const int x = r.x + r.w / 2, y = r.y + r.h / 2;
  for (R34ET t : {R34ET::MouseMove, R34ET::MouseDown, R34ET::MouseUp, R34ET::MouseDown, R34ET::MouseUp}) ed.step_frame_headless({r34_mouse(t, x, y)});
  platform::Event all;
  all.type = R34ET::KeyDown, all.key = platform::KEY_A, all.mods = platform::MOD_CTRL;
  ed.step_frame_headless({all});
  for (char c : text) {
    platform::Event e;
    e.type = R34ET::Text, e.codepoint = (uint32_t)c;
    ed.step_frame_headless({e});
  }
  platform::Event enter;
  enter.type = R34ET::KeyDown, enter.key = platform::KEY_ENTER;
  ed.step_frame_headless({enter});
  r34_steps(ed, 3);
  return true;
}

/* A key pressed (and let go) with the pointer at (x, y). */
static void r541_press(Editor &ed, int key, int mods, int x, int y) {
  platform::Event m, d, u;
  m.type = R34ET::MouseMove, d.type = R34ET::KeyDown, u.type = R34ET::KeyUp;
  m.x = d.x = u.x = x;
  m.y = d.y = u.y = y;
  d.key = u.key = key;
  d.mods = u.mods = mods;
  ed.step_frame_headless({m});
  ed.step_frame_headless({d, u});
  r34_steps(ed, 2);
}

/* An editor with Hero (an Animation clip from `anim new`) and a bone Arm under it, the bone selected. */
static GameObject *r541_editor_rig(Editor &ed, const char *clip_name) {
  ed.init_headless(1400, 900);
  GameObject *hero = ed.scene().create("Hero");
  GameObject *arm = ed.scene().create("Arm", hero);
  arm->add<Bone>();
  ed.command("select Hero");
  ed.mark_changed_for_test("r541 rig");
  r34_steps(ed, 2);
  ed.command(std::string("anim new ") + clip_name);
  return arm;
}

static void tests_round541() {
  test("world-space paste: a child bone under a moving parent pasted onto an unparented object has its world position and rotation on every frame", [] {
    R541World w;
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(w.clip, *w.root, {w.child}, 0, 10, copy, why));
    CHECK(copy.sources.size() == 1 && copy.sources[0].name == "C" && copy.sources[0].world.size() == 11);
    CHECK(paste_world_space(w.clip, *w.root, copy, {w.target}, 0, why) == 1);
    const float off_target = w.off_by(w.target, copy), off_source = w.off_by(w.child, copy);
    std::printf("    pasted object off by %g, the source itself by %g (every frame 0..10)\n", (double)off_target, (double)off_source);
    CHECK(off_target < 1e-3f && off_source < 1e-3f);
    CHECK(w.clip.find("T", "Position", 1) != nullptr && w.clip.find("T", "Position", 1)->keys.size() == 11);  // (a key on every frame)
  });

  test("world-space paste: one source goes on every target; two sources and two targets pair by name", [] {
    R541World w;
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(w.clip, *w.root, {w.child}, 0, 10, copy, why));
    CHECK(paste_world_space(w.clip, *w.root, copy, {w.target, w.target2}, 0, why) == 2);
    CHECK(w.off_by(w.target, copy) < 1e-3f && w.off_by(w.target2, copy) < 1e-3f);

    Scene s;
    GameObject *root = s.create("R"), *src = s.create("Src", root), *dst = s.create("Dst", root);
    GameObject *a1 = s.create("A", src), *b1 = s.create("B", src), *a2 = s.create("A", dst), *b2 = s.create("B", dst);
    AnimationClip clip;
    clip.length = 10;
    r541_key(clip, "Src/A", "Position", 0, 0, 0), r541_key(clip, "Src/A", "Position", 0, 10, 1);
    r541_key(clip, "Src/B", "Position", 1, 0, 0), r541_key(clip, "Src/B", "Position", 1, 10, 2);
    WorldCopy two;
    CHECK(copy_world_space(clip, *root, {a1, b1}, 0, 10, two, why) && two.sources.size() == 2);
    CHECK(paste_world_space(clip, *root, two, {b2, a2}, 0, why) == 2);  // (the targets in the other order: by name, not by place)
    apply_clip(clip, *root, 10.0f);
    std::printf("    A pasted to %g,%g, B pasted to %g,%g\n", (double)a2->world_position().x, (double)a2->world_position().y, (double)b2->world_position().x, (double)b2->world_position().y);
    CHECK_NEAR(a2->world_position().x, 1.0f, 1e-3f);
    CHECK_NEAR(a2->world_position().y, 0.0f, 1e-3f);
    CHECK_NEAR(b2->world_position().y, 2.0f, 1e-3f);
    CHECK_NEAR(b2->world_position().x, 0.0f, 1e-3f);
    /* A target no source is named for: refused with a reason, the clip as it was. */
    GameObject *other = s.create("Other", root);
    const std::string before = save_clip_text(clip);
    why.clear();
    CHECK(paste_world_space(clip, *root, two, {other}, 0, why) == 0 && !why.empty());
    CHECK(save_clip_text(clip) == before);
  });

  test("world-space paste: keys outside the pasted range stay and the ones inside are replaced; Offset Start shifts the motion to the playhead", [] {
    R541World w;
    r541_key(w.clip, "T", "Position", 0, 20, 7.0f);   // (after the range: stays)
    r541_key(w.clip, "T", "Position", 0, 5, 99.0f);   // (inside it: replaced)
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(w.clip, *w.root, {w.child}, 0, 10, copy, why));
    CHECK(paste_world_space(w.clip, *w.root, copy, {w.target}, 0, why) == 1);
    const AnimTrack *x = w.clip.find("T", "Position", 0);
    CHECK(x && x->key_at(20.0f) >= 0 && std::fabs(x->keys[(size_t)x->key_at(20.0f)].value - 7.0f) < 1e-6f);
    CHECK(x && std::fabs(x->sample(5.0f) - copy.sources[0].world[5].translation().x) < 1e-4f);
    /* Offset Start: from frame 5 the object has the source's frame 0.. motion. */
    R541World s;
    CHECK(copy_world_space(s.clip, *s.root, {s.child}, 0, 10, copy, why));
    CHECK(paste_world_space(s.clip, *s.root, copy, {s.target}, 5.0f, why) == 1);
    const float off = s.off_by(s.target, copy, 5.0f);
    std::printf("    pasted from frame 5: off by %g\n", (double)off);
    CHECK(off < 1e-3f);
    const AnimTrack *tx = s.clip.find("T", "Position", 1);
    CHECK(tx && tx->keys.front().frame == 5.0f && tx->keys.back().frame == 15.0f);
  });

  test("world-space copy and paste refuse an empty selection, one frame, NaN frames, a clip with no keys, nothing copied, and a target outside the root", [] {
    R541World w;
    WorldCopy copy;
    std::string why;
    const std::string before = save_clip_text(w.clip);
    auto refused = [&](bool ok) {
      CHECK(!ok && !why.empty());
      why.clear();
    };
    refused(copy_world_space(w.clip, *w.root, {}, 0, 10, copy, why));
    refused(copy_world_space(w.clip, *w.root, {w.child}, 4, 4, copy, why));
    refused(copy_world_space(w.clip, *w.root, {w.child}, 0, std::nanf(""), copy, why));
    AnimationClip empty;
    refused(copy_world_space(empty, *w.root, {w.child}, 0, 10, copy, why));
    refused(paste_world_space(w.clip, *w.root, WorldCopy(), {w.target}, 0, why) != 0);  // (nothing copied)
    CHECK(copy_world_space(w.clip, *w.root, {w.child}, 0, 10, copy, why));
    refused(paste_world_space(w.clip, *w.root, copy, {}, 0, why) != 0);
    GameObject *outside = w.s.create("Outside");
    refused(paste_world_space(w.clip, *w.root, copy, {outside}, 0, why) != 0);
    CHECK(save_clip_text(w.clip) == before);
  });

  test("Convert Rotation: Euler keys 0 to 270 degrees become quaternion keys of the same orientation in one hemisphere, and back again without a 360 degree jump", [] {
    R541Rig r;
    const AnimationClip original = r.clip;
    CHECK(convert_rotation_tracks(r.clip, r.root, {"B", "B/B2"}, true, false) == 2);
    for (const char *path : {"B", "B/B2"})
      for (int a = 0; a < 3; a++) CHECK(r.clip.find(path, "Rotation", a) == nullptr);  // (the Rotation tracks are gone)
    const AnimTrack *qx = r.clip.find("B", "RotationQ", 0), *qw = r.clip.find("B", "RotationQ", 3);
    CHECK(qx && qw && qx->keys.size() == 4 && qw->keys.size() == 4);  // (the union of the key frames: 0, 10, 20, 30)
    for (size_t k = 0; qx && k + 1 < qx->keys.size(); k++) {
      float dot = 0.0f;
      for (int a = 0; a < 4; a++) dot += r.clip.find("B", "RotationQ", a)->keys[k].value * r.clip.find("B", "RotationQ", a)->keys[k + 1].value;
      CHECK(dot >= 0.0f);  // (one hemisphere: the curve does not flip between keys)
    }
    const float to_q = r.worst_difference(original, r.clip, {0, 10, 20, 30});
    std::printf("    quaternion clip vs the Euler one at the key frames: worst matrix difference %g\n", (double)to_q);
    CHECK(to_q < 1e-4f);
    CHECK(r.clip.tracks[0].label().find("Rotation (Quaternion)") != std::string::npos);
    /* And back to Euler: continuous keys, the same poses. */
    CHECK(convert_rotation_tracks(r.clip, r.root, {"B", "B/B2"}, false, false) == 2);
    float jump = 0.0f;
    for (const char *path : {"B", "B/B2"})
      for (int a = 0; a < 3; a++) {
        const AnimTrack *t = r.clip.find(path, "Rotation", a);
        CHECK(t && !t->keys.empty());
        for (size_t k = 0; t && k + 1 < t->keys.size(); k++) jump = std::max(jump, std::fabs(t->keys[k + 1].value - t->keys[k].value));
        CHECK(r.clip.find(path, "RotationQ", a) == nullptr);
      }
    const float back = r.worst_difference(original, r.clip, {0, 10, 20, 30});
    std::printf("    back to Euler: the biggest step between neighbouring keys %g degrees, poses off by %g\n", (double)jump, (double)back);
    CHECK(jump < 200.0f && back < 1e-4f);
    const AnimTrack *y = r.clip.find("B", "Rotation", 1);
    CHECK(y && std::fabs(y->keys.back().value - 270.0f) < 1e-2f);  // (270 stays 270, not -90)
  });

  test("Convert Rotation: Bake keys every frame; a path without rotation keys has nothing to convert; the file keeps RotationQ", [] {
    R541Rig r;
    CHECK(convert_rotation_tracks(r.clip, r.root, {"B"}, true, true) == 1);
    const AnimTrack *q = r.clip.find("B", "RotationQ", 0);
    CHECK(q && q->keys.size() == 31);  // (frames 0 to 30, one key each)
    CHECK(convert_rotation_tracks(r.clip, r.root, {"B", "Nobody"}, true, false) == 0);  // (already quaternion; no such path)
    AnimationClip back;
    CHECK(load_clip_text(save_clip_text(r.clip), back));
    const AnimTrack *w = back.find("B", "RotationQ", 3);
    CHECK(w && w->axis == 3 && w->keys.size() == 31);
    CHECK(save_clip_text(back) == save_clip_text(r.clip));
  });

  test("RotationQ in Unity: a converted clip exported (m_RotationCurves) and read back poses the rig the same at the key frames", [] {
    R541Rig r;
    const AnimationClip original = r.clip;
    CHECK(convert_rotation_tracks(r.clip, r.root, {"B", "B/B2"}, true, false) == 2);
    std::vector<std::string> notes;
    const std::string text = clip_to_unity_anim(r.clip, r.root, &notes);
    const size_t at = text.find("m_RotationCurves:\n");
    CHECK(at != std::string::npos && text.find("w: ", at) != std::string::npos);
    CHECK(text.find("m_RotationCurves: []") == std::string::npos);
    AnimationClip read;
    std::string why;
    CHECK(unity_anim_to_clip(text, read, nullptr, &why));
    const float off = r.worst_difference(original, read, {0, 20, 30});  // (the frames both bones are keyed on)
    std::printf("    read back from the exported Unity clip: the rig off by %g at the key frames\n", (double)off);
    CHECK(off < 1e-3f);
    /* An Euler clip still writes none. */
    CHECK(clip_to_unity_anim(original, r.root, nullptr).find("m_RotationCurves: []") != std::string::npos);
  });

  test("RotationQ: a skinned character posed by the quaternion clip has the same vertices as with the Euler clip it was converted from", [] {
    R69Rig t;
    AnimationClip clip;
    clip.length = 20;
    for (int k = 0; k < 3; k++) {
      r541_key(clip, "Lower", "Rotation", 1, 10.0f * (float)k, 80.0f * (float)k);
      r541_key(clip, "Lower/Upper", "Rotation", 2, 10.0f * (float)k, k == 1 ? 100.0f : k == 2 ? 40.0f : 0.0f);
    }
    std::vector<std::vector<Vec3>> euler;
    for (float f : {0.0f, 10.0f, 20.0f}) {
      apply_clip(clip, *t.rig, f);
      euler.push_back(t.tube->evaluated_mesh()->positions);
    }
    CHECK(convert_rotation_tracks(clip, t.rig, {"Lower", "Lower/Upper"}, true, false) == 2);
    float worst = 0.0f;
    size_t i = 0;
    for (float f : {0.0f, 10.0f, 20.0f}) {
      apply_clip(clip, *t.rig, f);
      const std::vector<Vec3> &now = t.tube->evaluated_mesh()->positions;
      CHECK(now.size() == euler[i].size());
      for (size_t v = 0; v < now.size() && v < euler[i].size(); v++) worst = std::max(worst, length(now[v] - euler[i][v]));
      i++;
    }
    std::printf("    skinned vertices: the quaternion clip off by %g from the Euler one\n", (double)worst);
    CHECK(worst < 1e-4f);
  });

  test("Convert Rotation: Ctrl+R with a bone selected converts by real key events, in one undo step; a plain object leaves the keys alone", [] {
    Editor ed;
    GameObject *arm = r541_editor_rig(ed, "R541Convert");
    ed.command("anim key Arm Rotation 1 0 0");
    ed.command("anim key Arm Rotation 1 10 90");
    ed.command("anim key Arm Rotation 1 20 180");
    r34_steps(ed, 2);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Arm", "Rotation", 1) && arm);
    if (!clip) return;
    const Recti view = ed.scene_view_rect();
    ed.command("select Hero");  // (not a bone: the chord is passed on)
    r34_steps(ed, 2);
    r541_press(ed, platform::KEY_R, platform::MOD_CTRL, view.x + view.w / 2, view.y + view.h / 2);
    CHECK(clip->find("Arm", "Rotation", 1) != nullptr && clip->find("Arm", "RotationQ", 0) == nullptr);
    ed.command("select Arm");
    r34_steps(ed, 2);
    const size_t steps = ed.undo_steps_for_test();
    r541_press(ed, platform::KEY_R, platform::MOD_CTRL, view.x + view.w / 2, view.y + view.h / 2);
    clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Arm", "RotationQ", 3) != nullptr && clip->find("Arm", "Rotation", 1) == nullptr);
    CHECK(ed.undo_steps_for_test() == steps + 1);
    /* Ctrl+R again turns it back; the console does the same. */
    r541_press(ed, platform::KEY_R, platform::MOD_CTRL, view.x + view.w / 2, view.y + view.h / 2);
    clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Arm", "Rotation", 1) != nullptr && clip->find("Arm", "RotationQ", 0) == nullptr);
    ed.command("anim rotation quaternion bake");
    clip = ed.anim_clip_for_test();
    const AnimTrack *w = clip ? clip->find("Arm", "RotationQ", 3) : nullptr;
    CHECK(w && w->keys.size() == 21);
    ed.command("undo");  // one step: the clip is as it was
    r34_steps(ed, 2);
    clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Arm", "Rotation", 1) && clip->find("Arm", "Rotation", 1)->keys.size() == 3 && clip->find("Arm", "RotationQ", 3) == nullptr);
    ed.command("anim rotation euler");  // (nothing in quaternion form: nothing to convert)
    CHECK(ed.run_action_for_test("pose.rotation_convert"));
  });

  test("Record keys RotationQ for a path that has it, in the hemisphere of its curve", [] {
    Editor ed;
    GameObject *arm = r541_editor_rig(ed, "R541Record");
    ed.command("anim key Arm Rotation 1 0 0");
    ed.command("anim key Arm Rotation 1 10 90");
    ed.command("select Arm");
    ed.command("anim rotation quaternion");
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Arm", "RotationQ", 3) && arm);
    if (!clip || !arm) return;
    ed.command("anim record on");
    ed.command("anim frame 20");
    r34_steps(ed, 2);
    arm->set_local_euler({0, 135, 0});
    ed.mark_changed_for_test("r541 turn");
    r34_steps(ed, 2);
    clip = ed.anim_clip_for_test();
    const AnimTrack *qy = clip ? clip->find("Arm", "RotationQ", 1) : nullptr;
    CHECK(qy && qy->key_at(20.0f) >= 0);
    CHECK(clip && clip->find("Arm", "Rotation", 1) == nullptr);  // (no Euler track made beside it)
    float dot = 0.0f;
    for (int a = 0; a < 4 && clip; a++) {
      const AnimTrack *t = clip->find("Arm", "RotationQ", a);
      if (t && t->key_at(10.0f) >= 0 && t->key_at(20.0f) >= 0) dot += t->keys[(size_t)t->key_at(10.0f)].value * t->keys[(size_t)t->key_at(20.0f)].value;
    }
    CHECK(dot > 0.0f);
    ed.command("anim record off");
  });

  test("RotationQ is the dopesheet's Rotation (Quaternion), a track a quaternion's w, and the console keys it", [] {
    Editor ed;
    r541_editor_rig(ed, "R541Label");
    ed.command("anim key Arm RotationQ 0 0 0");
    ed.command("anim key Arm RotationQ 3 0 1");
    ed.command("anim key Arm RotationQ 3 10 0.5");
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack *w = clip ? clip->find("Arm", "RotationQ", 3) : nullptr;
    CHECK(w && w->keys.size() == 2 && w->label() == "Arm : Rotation (Quaternion).w");
    CHECK(anim_property_label("RotationQ") == "Rotation (Quaternion)" && anim_property_label("Position") == "Position");
  });

  test("Paste Pose: influence 0.5 puts the position halfway and the rotation on the slerp halfway", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero"), *l = ed.scene().create("Arm.L", hero), *rr = ed.scene().create("Arm.R", hero);
    l->add<Bone>(), rr->add<Bone>();
    l->set_local_position({1, 2, 3}), l->set_local_euler({10, 20, 30});
    rr->set_local_position({-2, 0, 0}), rr->set_local_euler({0, 40, 0});
    ed.mark_changed_for_test("r541 pose");
    ed.command("select Arm.L");
    ed.command("pose copy");
    CHECK(ed.pose_clip_size_for_test() == 1);
    ed.command("select Arm.R");
    r34_steps(ed, 2);
    const Transform src = l->local(), before = rr->local();
    ed.command("pose paste 0.5 selected");  // (Arm.L is not selected, and its name is not Arm.R's: nothing pastes)
    CHECK(length(rr->local().position - before.position) < 1e-6f);
    ed.command("select Arm.L");
    ed.command("pose paste 0.5");  // (the copied Arm.L onto Arm.L itself, half way: it has not moved)
    CHECK(length(l->local().position - src.position) < 1e-5f);
    /* Copy Arm.R, move it, paste at 0.5. */
    ed.command("select Arm.R");
    ed.command("pose copy");
    rr->set_local_position({4, 0, 0}), rr->set_local_euler({0, 0, 80});
    const Transform now = rr->local();
    ed.command("pose paste 0.5");
    const Quat want = slerp(now.rotation, before.rotation, 0.5f);
    std::printf("    position %g (halfway %g), rotation dot with the slerp %g\n", (double)rr->local().position.x, (double)((now.position.x + before.position.x) * 0.5f),
                (double)std::fabs(rr->local().rotation.x * want.x + rr->local().rotation.y * want.y + rr->local().rotation.z * want.z + rr->local().rotation.w * want.w));
    CHECK(length(rr->local().position - (now.position + before.position) * 0.5f) < 1e-5f);
    const Quat got = rr->local().rotation;
    CHECK(std::fabs(got.x * want.x + got.y * want.y + got.z * want.z + got.w * want.w) > 1.0f - 1e-5f);
  });

  test("Paste Pose Flipped puts Arm.L's pose on Arm.R with position X and Euler Y and Z negated; Influence and Flipped are F9's, one undo step", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero"), *l = ed.scene().create("Arm.L", hero), *rr = ed.scene().create("Arm.R", hero);
    l->add<Bone>(), rr->add<Bone>();
    l->set_local_position({1, 2, 3}), l->set_local_euler({10, 20, 30});
    rr->set_local_position({-2, 0, 0}), rr->set_local_euler({0, 40, 0});
    ed.mark_changed_for_test("r541 pose");
    ed.command("select Arm.L");
    ed.command("pose copy");
    ed.command("select Arm.R");
    r34_steps(ed, 2);
    const Transform before = rr->local();
    ed.command("pose paste flipped");
    const Vec3 e = rr->local().euler_hint;
    std::printf("    Arm.R: position %g %g %g, Euler %g %g %g\n", (double)rr->local().position.x, (double)rr->local().position.y, (double)rr->local().position.z, (double)e.x, (double)e.y, (double)e.z);
    CHECK(length(rr->local().position - Vec3(-1, 2, 3)) < 1e-5f);
    const Quat want = Quat::euler({10, -20, -30}), got = rr->local().rotation;
    CHECK(std::fabs(got.x * want.x + got.y * want.y + got.z * want.z + got.w * want.w) > 1.0f - 1e-5f);
    CHECK(length(l->local().position - Vec3(1, 2, 3)) < 1e-6f);  // (the source stays)
    /* F9: the pasted pose is the panel's; Influence 0.5 runs it again from before. */
    r34_steps(ed, 3);
    CHECK(ed.obj_last_valid() && ed.obj_last_for_test().kind == "pose");
    const size_t steps = ed.undo_steps_for_test();
    CHECK(r541_type(ed, "adjust:Influence", "0.5"));
    const Vec3 half = rr->local().position;
    std::printf("    Influence 0.5 flipped: Arm.R at %g %g %g\n", (double)half.x, (double)half.y, (double)half.z);
    CHECK(ed.undo_steps_for_test() == steps);  // (the same step, amended)
    CHECK(std::fabs(half.x - -((before.position.x + 1.0f) * 0.5f)) < 1e-4f && std::fabs(half.y - (before.position.y + 2.0f) * 0.5f) < 1e-4f);  // (blended first, then mirrored)
    ed.command("undo");
    r34_steps(ed, 3);
    rr = ed.scene().find_by_name("Arm.R");  // (an undo restores the scene: look the bone up again)
    CHECK(rr && length(rr->local().position - before.position) < 1e-5f);  // (one undo step goes back to before the paste)
    if (!rr) return;
    /* Flipped at influence 0 mirrors the pose that is there. */
    ed.command("pose paste 0 flipped");
    CHECK(std::fabs(rr->local().position.x - 2.0f) < 1e-5f && std::fabs(rr->local().position.y) < 1e-5f);
  });

  test("Paste Pose keys the pose when Record is on, and the keymap's Ctrl+C / Ctrl+V / Ctrl+Shift+V work in Pose context only", [] {
    Editor ed;
    GameObject *arm = r541_editor_rig(ed, "R541Pose");
    ed.command("anim key Arm Position 0 0 0");
    arm->set_local_position({3, 0, 0});
    ed.command("select Arm");
    r34_steps(ed, 2);
    const Recti view = ed.scene_view_rect();
    const int cx = view.x + view.w / 2, cy = view.y + view.h / 2;
    r541_press(ed, platform::KEY_C, platform::MOD_CTRL, cx, cy);
    CHECK(ed.pose_clip_size_for_test() == 1);
    ed.command("anim record on");
    ed.command("anim frame 12");
    r34_steps(ed, 2);
    r541_press(ed, platform::KEY_V, platform::MOD_CTRL, cx, cy);
    CHECK(length(arm->local().position - Vec3(3, 0, 0)) < 1e-5f);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack *t = clip ? clip->find("Arm", "Position", 0) : nullptr;
    CHECK(t && t->key_at(12.0f) >= 0 && std::fabs(t->keys[(size_t)t->key_at(12.0f)].value - 3.0f) < 1e-4f);
    ed.command("anim record off");
    CHECK(ed.run_action_for_test("pose.copy") && ed.run_action_for_test("pose.paste") && ed.run_action_for_test("pose.paste_flipped"));
    /* A plain object selected: the chord is not the pose's (Ctrl+C copies nothing). */
    ed.command("select Hero");
    r34_steps(ed, 2);
    const size_t held = ed.pose_clip_size_for_test();
    r541_press(ed, platform::KEY_C, platform::MOD_CTRL, cx, cy);
    CHECK(ed.pose_clip_size_for_test() == held);
  });

  test("Align to Transform Orientation: a rotated bone becomes world-aligned, its position stays, its children's world positions are carried", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero"), *p = ed.scene().create("P", hero), *c = ed.scene().create("C", p);
    p->add<Bone>(), c->add<Bone>();
    p->set_local_position({1, 0, 0});
    p->set_local_euler({0, 0, 90});  // (the bone's up is now -X)
    c->set_local_position({0, 1, 0});
    ed.mark_changed_for_test("r541 align");
    ed.command("select P");
    r34_steps(ed, 2);
    const Vec3 child_before = c->world_position();
    CHECK(length(child_before - Vec3(0, 0, 0)) < 1e-4f);  // (1 - 1 along X: the child sits at the origin)
    ed.command("pose align global");
    const Quat r = p->world_rotation();
    std::printf("    P world rotation w %g, position %g %g %g, child at %g %g %g\n", (double)std::fabs(r.w), (double)p->world_position().x, (double)p->world_position().y,
                (double)p->world_position().z, (double)c->world_position().x, (double)c->world_position().y, (double)c->world_position().z);
    CHECK(std::fabs(r.w) > 1.0f - 1e-5f);
    CHECK(length(p->world_position() - Vec3(1, 0, 0)) < 1e-6f);
    CHECK(length(c->world_position() - Vec3(1, 1, 0)) < 1e-5f);  // (the child follows its parent's new rotation)
    /* Local: the selected bones take the active one's rotation. */
    p->set_local_euler({0, 0, 0});
    GameObject *q = ed.scene().create("Q", hero);
    q->add<Bone>();
    q->set_local_euler({0, 50, 0});
    ed.mark_changed_for_test("r541 align 2");
    ed.command("select P");
    ed.command("selectadd Q");
    r34_steps(ed, 2);
    ed.command("pose align local");
    const Quat pr = p->world_rotation(), qr = q->world_rotation();
    CHECK(std::fabs(pr.x * qr.x + pr.y * qr.y + pr.z * qr.z + pr.w * qr.w) > 1.0f - 1e-5f);
    CHECK(ed.run_action_for_test("pose.align"));
    ed.command("pose align global");  // (the orientation is a setting: put back)
  });

  test("scrubbing the ruler pauses playback and release starts it again from the scrubbed frame; not playing before, not playing after", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    GameObject *hero = ed.scene().create("Hero");
    GameObject *arm = ed.scene().create("Arm", hero);
    arm->add<Bone>();
    ed.command("select Hero");
    ed.mark_changed_for_test("r541 scrub");
    ed.command("layout Animation");
    ed.command("anim new R541Scrub");
    ed.command("anim key Arm Position 1 0 0");
    ed.command("anim key Arm Position 1 30 1");
    ed.command("select Arm");
    r34_steps(ed, 3);
    Recti sheet, ruler;
    CHECK(ed.button_rect_for_test("anim_sheet", sheet) && ed.button_rect_for_test("anim_ruler", ruler));
    if (sheet.w <= 0) return;
    const float end = std::max(30.0f, ed.anim_clip_for_test()->end_frame()) * 1.1f;
    auto x_of = [&](float f) { return sheet.x + (int)std::lround(f / end * (float)sheet.w); };
    const int y = ruler.y + ruler.h / 2;
    ed.command("anim play");
    r34_steps(ed, 3);
    CHECK(ed.anim_for_test().playing);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x_of(20), y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, x_of(20), y)});
    CHECK(!ed.anim_for_test().playing);  // (paused while the ruler is held)
    CHECK(std::fabs(ed.anim_for_test().frame - 20.0f) <= 1.0f);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x_of(40), y)});
    r34_steps(ed, 3);
    std::printf("    scrubbing: playing %d, the playhead at %g\n", (int)ed.anim_for_test().playing, (double)ed.anim_for_test().frame);
    CHECK(!ed.anim_for_test().playing && std::fabs(ed.anim_for_test().frame - 40.0f) <= 1.0f);  // (the frame follows the mouse, no clock fighting it)
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, x_of(40), y)});
    CHECK(ed.anim_for_test().playing && std::fabs(ed.anim_for_test().play_from - 40.0f) <= 1.0f);  // (playing again from the scrubbed frame)
    /* Not playing before: not playing after (a plain click on the ruler). */
    ed.command("anim stop");
    r34_steps(ed, 2);
    CHECK(!ed.anim_for_test().playing);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x_of(10), y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, x_of(10), y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, x_of(10), y)});
    r34_steps(ed, 2);
    CHECK(!ed.anim_for_test().playing && std::fabs(ed.anim_for_test().frame - 10.0f) <= 1.0f);
    /* Esc while scrubbing lets it run again too. */
    ed.command("anim play");
    r34_steps(ed, 2);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x_of(25), y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, x_of(25), y)});
    CHECK(!ed.anim_for_test().playing);
    platform::Event esc;
    esc.type = R34ET::KeyDown, esc.key = platform::KEY_ESCAPE;
    ed.step_frame_headless({esc});
    r34_steps(ed, 2);
    CHECK(ed.anim_for_test().playing);
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, x_of(25), y)});
    ed.command("anim stop");
  });

  test("Wrap Playhead: on, the next key at the last key is the first and a frame step past the end is frame 0; off, it stays and clamps", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    GameObject *hero = ed.scene().create("Hero");
    GameObject *arm = ed.scene().create("Arm", hero);
    arm->add<Bone>();
    ed.command("select Hero");
    ed.mark_changed_for_test("r541 wrap");
    ed.command("layout Animation");
    ed.command("anim new R541Wrap");
    ed.command("anim key Arm Position 1 5 0");
    ed.command("anim key Arm Position 1 20 1");
    ed.command("select Arm");
    r34_steps(ed, 3);
    Recti sheet;
    CHECK(ed.button_rect_for_test("anim_sheet", sheet));
    const int mx = sheet.x + sheet.w / 2, my = sheet.y + sheet.h / 2;
    CHECK(!ed.anim_wrap_for_test());  // (off by default)
    ed.command("anim frame 20");
    r541_press(ed, platform::KEY_PERIOD, 0, mx, my);
    std::printf("    wrap off: next key at the last key -> frame %g\n", (double)ed.anim_for_test().frame);
    CHECK(ed.anim_for_test().frame == 20.0f);
    ed.command("anim wrap on");
    CHECK(ed.anim_wrap_for_test());
    r541_press(ed, platform::KEY_PERIOD, 0, mx, my);
    std::printf("    wrap on: next key at the last key -> frame %g\n", (double)ed.anim_for_test().frame);
    CHECK(ed.anim_for_test().frame == 5.0f);  // (round to the first key)
    r541_press(ed, platform::KEY_COMMA, 0, mx, my);
    CHECK(ed.anim_for_test().frame == 20.0f);  // (and back round to the last)
    const float end = ed.anim_clip_for_test()->end_frame();
    ed.command(strprintf("anim frame %g", (double)end));
    ed.command("anim step 1");
    CHECK(ed.anim_for_test().frame == 0.0f);
    ed.command("anim step -1");
    CHECK(ed.anim_for_test().frame == end);
    ed.command("anim wrap off");
    ed.command("anim step -1000");
    CHECK(ed.anim_for_test().frame == 0.0f);  // (clamps at 0)
    ed.command(strprintf("anim frame %g", (double)end));
    ed.command("anim step 1");
    CHECK(ed.anim_for_test().frame == end + 1.0f);  // (off: steps are not wrapped)
  });

  test("the Key menu: Copy / Paste World-Space Animation by the console on a selected bone; the selection pastes the motion in one undo step", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero");
    GameObject *p = ed.scene().create("P", hero), *c = ed.scene().create("C", p), *t = ed.scene().create("T", hero);
    p->add<Bone>(), c->add<Bone>(), t->add<Bone>();
    c->set_local_position({0, 1, 0});
    ed.command("select Hero");
    ed.mark_changed_for_test("r541 world");
    ed.command("anim new R541World");
    ed.command("anim key P Position 0 0 0");
    ed.command("anim key P Position 0 20 4");
    ed.command("anim key P Rotation 2 0 0");
    ed.command("anim key P Rotation 2 20 90");
    ed.command("select C");
    r34_steps(ed, 2);
    ed.command("anim worldcopy 0 20");
    CHECK(!ed.world_clip_for_test().empty() && ed.world_clip_for_test().last == 20);
    ed.command("select T");
    r34_steps(ed, 2);
    const size_t steps = ed.undo_steps_for_test();
    ed.command("anim worldpaste start");
    r34_steps(ed, 2);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("T", "Position", 0) && clip->find("T", "Position", 0)->keys.size() == 21);
    CHECK(ed.undo_steps_for_test() == steps + 1);
    /* The pasted bone is where the child bone was at frame 20: (3, 0, 0) (the parent at x 4, turned 90 degrees about Z). */
    ed.command("anim preview on");
    ed.command("anim frame 20");
    r34_steps(ed, 2);
    const Vec3 wp = t->world_position();
    std::printf("    T at frame 20: %g %g %g\n", (double)wp.x, (double)wp.y, (double)wp.z);
    CHECK(length(wp - c->world_position()) < 1e-3f);
    ed.command("anim preview off");
    ed.command("undo");
    r34_steps(ed, 2);
    clip = ed.anim_clip_for_test();
    CHECK(clip && (!clip->find("T", "Position", 0) || clip->find("T", "Position", 0)->keys.empty()));
    /* Refusals leave the copy as it was: a one-frame range, a NaN. */
    ed.command("anim worldcopy 3 3");
    ed.command("anim worldcopy nan 9");
    CHECK(ed.world_clip_for_test().last == 20);
  });
}

/* ===================================================================== */
/* Round 541, the test engineer's group (independent of the implementer's): edge cases from the spec's criteria                   */
/* ===================================================================== */

static float r541te_dot(const Quat &a, const Quat &b) { return std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w); }

/* An Animation-window editor with Hero / Arm, a Position Y clip keyed 0 -> 30, the bone selected, the sheet and ruler found. */
struct R541TeAnimEd {
  Recti sheet, ruler;
  float end = 33.0f;
  bool ok = false;
  explicit R541TeAnimEd(Editor &ed, const char *clip) {
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    GameObject *hero = ed.scene().create("Hero");
    GameObject *arm = ed.scene().create("Arm", hero);
    arm->add<Bone>();
    ed.command("select Hero");
    ed.mark_changed_for_test("r541te anim");
    ed.command("layout Animation");
    ed.command(std::string("anim new ") + clip);
    ed.command("anim key Arm Position 1 0 0");
    ed.command("anim key Arm Position 1 30 1");
    ed.command("select Arm");
    r34_steps(ed, 3);
    ok = ed.button_rect_for_test("anim_sheet", sheet) && ed.button_rect_for_test("anim_ruler", ruler) && sheet.w > 0;
    if (ok) end = std::max(30.0f, ed.anim_clip_for_test()->end_frame()) * 1.1f;
  }
  int x_of(float f) const { return sheet.x + (int)std::lround(f / end * (float)sheet.w); }
  int y() const { return ruler.y + ruler.h / 2; }
};

static void tests_round541_te() {
  test("world-space paste: a source under a non-uniformly scaled, turning parent lands on an unparented object frame for frame", [] {
    Scene s;
    GameObject *root = s.create("R"), *p = s.create("P", root), *c = s.create("C", p), *t = s.create("T", root);
    p->set_local_scale({2, 0.5f, 3});
    c->set_local_position({0, 1, 0});
    AnimationClip clip;
    clip.length = 10;
    r541_key(clip, "P", "Position", 0, 0, 0), r541_key(clip, "P", "Position", 0, 10, 3);
    r541_key(clip, "P", "Rotation", 1, 0, 0), r541_key(clip, "P", "Rotation", 1, 10, 90);
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(clip, *root, {c}, 0, 10, copy, why));
    CHECK(paste_world_space(clip, *root, copy, {t}, 0, why) == 1);
    float worst = 0.0f, worst_pos = 0.0f;
    for (int f = 0; f <= 10; f++) {
      apply_clip(clip, *root, (float)f);
      worst = std::max(worst, r541_mat_err(t->world_matrix(), copy.sources[0].world[(size_t)f]));
      worst_pos = std::max(worst_pos, length(t->world_position() - copy.sources[0].world[(size_t)f].translation()));
    }
    std::printf("    scaled parent: matrix off by %g, position by %g\n", (double)worst, (double)worst_pos);
    CHECK(worst < 1e-3f && worst_pos < 1e-3f);
  });

  test("world-space paste: a target under a turning (rotated) parent keeps the source's world pose at every frame", [] {
    Scene s;
    GameObject *root = s.create("R"), *src = s.create("Src", root), *q = s.create("Q", root), *t = s.create("T", q);
    q->set_local_position({1, 2, 0});
    AnimationClip clip;
    clip.length = 10;
    r541_key(clip, "Src", "Position", 0, 0, 0), r541_key(clip, "Src", "Position", 0, 10, 4);
    r541_key(clip, "Src", "Rotation", 2, 0, 0), r541_key(clip, "Src", "Rotation", 2, 10, 70);
    r541_key(clip, "Q", "Rotation", 0, 0, 0), r541_key(clip, "Q", "Rotation", 0, 10, 60);
    r541_key(clip, "Q", "Rotation", 1, 0, 20), r541_key(clip, "Q", "Rotation", 1, 10, 20);
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(clip, *root, {src}, 0, 10, copy, why));
    CHECK(paste_world_space(clip, *root, copy, {t}, 0, why) == 1);
    float worst = 0.0f;
    for (int f = 0; f <= 10; f++) {
      apply_clip(clip, *root, (float)f);
      worst = std::max(worst, r541_mat_err(t->world_matrix(), copy.sources[0].world[(size_t)f]));
    }
    std::printf("    rotated parent: matrix off by %g\n", (double)worst);
    CHECK(worst < 1e-3f);
  });

  test("world-space paste: a target under a scaled parent still has the source's world position", [] {
    Scene s;
    GameObject *root = s.create("R"), *src = s.create("Src", root), *q = s.create("Q", root), *t = s.create("T", q);
    q->set_local_scale({2, 0.5f, 3});
    AnimationClip clip;
    clip.length = 10;
    r541_key(clip, "Src", "Position", 0, 0, 0), r541_key(clip, "Src", "Position", 0, 10, 5);
    r541_key(clip, "Src", "Position", 2, 0, 1), r541_key(clip, "Src", "Position", 2, 10, -2);
    r541_key(clip, "Q", "Position", 1, 0, 0), r541_key(clip, "Q", "Position", 1, 10, 3);
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(clip, *root, {src}, 0, 10, copy, why));
    CHECK(paste_world_space(clip, *root, copy, {t}, 0, why) == 1);
    float worst = 0.0f;
    for (int f = 0; f <= 10; f++) {
      apply_clip(clip, *root, (float)f);
      worst = std::max(worst, length(t->world_position() - copy.sources[0].world[(size_t)f].translation()));
    }
    CHECK(worst < 1e-3f);
  });

  test("world-space paste: three sources onto three targets by name with one name missing pastes the two that pair and leaves the third alone", [] {
    Scene s;
    GameObject *root = s.create("R"), *src = s.create("Src", root), *dst = s.create("Dst", root);
    GameObject *a1 = s.create("A", src), *b1 = s.create("B", src), *c1 = s.create("C", src);
    GameObject *a2 = s.create("A", dst), *b2 = s.create("B", dst), *d2 = s.create("D", dst);
    AnimationClip clip;
    clip.length = 10;
    for (const char *n : {"Src/A", "Src/B", "Src/C"}) r541_key(clip, n, "Position", 1, 0, 0), r541_key(clip, n, "Position", 1, 10, n[4] == 'A' ? 1.0f : n[4] == 'B' ? 2.0f : 3.0f);
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(clip, *root, {a1, b1, c1}, 0, 10, copy, why) && copy.sources.size() == 3);
    const Vec3 d_before = d2->local().position;
    const int n = paste_world_space(clip, *root, copy, {a2, b2, d2}, 0, why);
    std::printf("    pasted %d of 3 targets (reason text '%s')\n", n, why.c_str());
    CHECK(n == 2);
    apply_clip(clip, *root, 10.0f);
    CHECK_NEAR(a2->world_position().y, 1.0f, 1e-3f);
    CHECK_NEAR(b2->world_position().y, 2.0f, 1e-3f);
    CHECK(clip.find("Dst/D", "Position", 1) == nullptr && length(d2->local().position - d_before) < 1e-6f);
  });

  test("world-space paste: one target outside the animated root refuses the whole paste and the clip is untouched", [] {
    R541World w;
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(w.clip, *w.root, {w.child}, 0, 10, copy, why));
    GameObject *outside = w.s.create("Outside");
    const std::string before = save_clip_text(w.clip);
    CHECK(paste_world_space(w.clip, *w.root, copy, {w.target, outside}, 0, why) == 0 && !why.empty());
    CHECK(save_clip_text(w.clip) == before);
    CHECK(w.clip.find("T", "Position", 1) == nullptr);
  });

  test("Convert Rotation: a path with only the Y axis keyed takes X and Z from the object's current angles", [] {
    Scene s;
    GameObject *root = s.create("Hero"), *b = s.create("B", root);
    b->set_local_euler({30, 0, 20});
    AnimationClip clip;
    clip.length = 10;
    r541_key(clip, "B", "Rotation", 1, 0, 0), r541_key(clip, "B", "Rotation", 1, 10, 60);
    CHECK(convert_rotation_tracks(clip, root, {"B"}, true, false) == 1);
    for (int a = 0; a < 4; a++) CHECK(clip.find("B", "RotationQ", a) != nullptr);
    apply_clip(clip, *root, 10.0f);
    const float d = r541te_dot(b->local().rotation, Quat::euler({30, 60, 20}));
    std::printf("    Y-only path: dot with the expected orientation %g\n", (double)d);
    CHECK(d > 1.0f - 1e-5f);
    apply_clip(clip, *root, 0.0f);
    CHECK(r541te_dot(b->local().rotation, Quat::euler({30, 0, 20})) > 1.0f - 1e-5f);
  });

  test("Convert Rotation: axes keyed on different frames give quaternion keys on the union of the frames; Bake fills every whole frame", [] {
    Scene s;
    GameObject *root = s.create("Hero"), *b = s.create("B", root);
    AnimationClip clip;
    clip.length = 20;
    r541_key(clip, "B", "Rotation", 0, 4, 0), r541_key(clip, "B", "Rotation", 0, 14, 40);
    r541_key(clip, "B", "Rotation", 2, 9, 0), r541_key(clip, "B", "Rotation", 2, 11, 30);
    AnimationClip baked = clip;
    CHECK(convert_rotation_tracks(clip, root, {"B"}, true, false) == 1);
    for (int a = 0; a < 4; a++) {
      const AnimTrack *t = clip.find("B", "RotationQ", a);
      CHECK(t && t->keys.size() == 4);
      if (t && t->keys.size() == 4) CHECK(t->keys[0].frame == 4 && t->keys[1].frame == 9 && t->keys[2].frame == 11 && t->keys[3].frame == 14);
    }
    CHECK(convert_rotation_tracks(baked, root, {"B"}, true, true) == 1);
    const AnimTrack *w = baked.find("B", "RotationQ", 3);
    CHECK(w && w->keys.size() == 11);  // (frames 4 to 14, every whole frame)
    for (size_t i = 0; w && i < w->keys.size(); i++) CHECK(w->keys[i].frame == 4.0f + (float)i);
    (void)b;
  });

  test("Convert Rotation: the quaternion keys turned back to Euler never jump over 180 degrees between neighbours, whatever sign the quaternions had", [] {
    Scene s;
    GameObject *root = s.create("Hero"), *b = s.create("B", root);
    AnimationClip clip;
    clip.length = 30;
    const float zs[] = {0, 100, 200, 300};
    for (int k = 0; k < 4; k++) {
      Quat q = Quat::euler({0, 0, zs[k]});
      if (k == 2) q = Quat(-q.x, -q.y, -q.z, -q.w);  // (the same turn, the other hemisphere)
      const float comp[4] = {q.x, q.y, q.z, q.w};
      for (int a = 0; a < 4; a++) r541_key(clip, "B", "RotationQ", a, 10.0f * (float)k, comp[a]);
    }
    CHECK(convert_rotation_tracks(clip, root, {"B"}, false, false) == 1);
    float jump = 0.0f;
    for (int a = 0; a < 3; a++) {
      const AnimTrack *t = clip.find("B", "Rotation", a);
      CHECK(t && t->keys.size() == 4);
      for (size_t k = 0; t && k + 1 < t->keys.size(); k++) jump = std::max(jump, std::fabs(t->keys[k + 1].value - t->keys[k].value));
    }
    std::printf("    biggest Euler step between neighbouring keys: %g degrees\n", (double)jump);
    CHECK(jump < 180.0f);
    for (int k = 0; k < 4; k++) {
      apply_clip(clip, *root, 10.0f * (float)k);
      CHECK(r541te_dot(b->local().rotation, Quat::euler({0, 0, zs[k]})) > 1.0f - 1e-4f);
    }
  });

  test("Convert Rotation: the interpolation of the source keys is carried to the new keys", [] {
    Scene s;
    GameObject *root = s.create("Hero");
    s.create("B", root);
    AnimationClip clip;
    clip.length = 10;
    r541_key(clip, "B", "Rotation", 1, 0, 0, AnimConstant), r541_key(clip, "B", "Rotation", 1, 10, 50, AnimLinear);
    r541_key(clip, "B", "Rotation", 2, 5, 10, AnimLinear);
    CHECK(convert_rotation_tracks(clip, root, {"B"}, true, false) == 1);
    const AnimTrack *t = clip.find("B", "RotationQ", 0);
    CHECK(t && t->keys.size() == 3);
    if (t && t->keys.size() == 3) {
      CHECK(t->keys[0].interp == AnimConstant);  // (the key at frame 0: the source's constant)
      CHECK(t->keys[1].interp == AnimLinear);    // (frame 5 is the Z key's)
    }
  });

  test("Convert Rotation: a NaN key leaves finite quaternion keys or refuses, never a NaN curve", [] {
    R541Rig r;
    r541_key(r.clip, "B", "Rotation", 1, 10, std::nanf(""));
    const int n = convert_rotation_tracks(r.clip, r.root, {"B"}, true, false);
    std::printf("    NaN key: converted %d path(s)\n", n);
    bool finite = true;
    for (const AnimTrack &t : r.clip.tracks)
      for (const AnimKey &k : t.keys)
        if (t.property == "RotationQ") finite = finite && std::isfinite(k.value);
    CHECK(finite);
  });

  test("RotationQ: a sample of zero length leaves the object's rotation as it was", [] {
    Scene s;
    GameObject *root = s.create("Hero"), *b = s.create("B", root);
    b->set_local_euler({30, 40, 50});
    const Quat before = b->local().rotation;
    AnimationClip clip;
    clip.length = 10;
    for (int a = 0; a < 4; a++) r541_key(clip, "B", "RotationQ", a, 0, 0), r541_key(clip, "B", "RotationQ", a, 10, 0);
    apply_clip(clip, *root, 5.0f);
    const Quat now = b->local().rotation;
    CHECK(std::isfinite(now.x + now.y + now.z + now.w));
    CHECK(r541te_dot(now, before) > 1.0f - 1e-6f);
  });

  test("Paste Pose: Selected Only changes the selected bone and not the other; without it both take the pose", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero"), *a = ed.scene().create("A", hero), *b = ed.scene().create("B", hero);
    a->add<Bone>(), b->add<Bone>();
    a->set_local_position({1, 0, 0}), b->set_local_position({0, 2, 0});
    ed.mark_changed_for_test("r541te pose");
    ed.command("select A");
    ed.command("selectadd B");
    ed.command("pose copy");
    CHECK(ed.pose_clip_size_for_test() == 2);
    a->set_local_position({9, 9, 9}), b->set_local_position({8, 8, 8});
    ed.command("select B");
    r34_steps(ed, 2);
    ed.command("pose paste selected");
    CHECK(length(b->local().position - Vec3(0, 2, 0)) < 1e-5f);
    CHECK(length(a->local().position - Vec3(9, 9, 9)) < 1e-5f);  // (A was not selected)
    ed.command("pose paste");
    CHECK(length(a->local().position - Vec3(1, 0, 0)) < 1e-5f);
  });

  test("Paste Pose: a bone that was not selected at copy time is not pasted", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero"), *a = ed.scene().create("A", hero), *b = ed.scene().create("B", hero);
    a->add<Bone>(), b->add<Bone>();
    a->set_local_position({1, 0, 0}), b->set_local_position({0, 2, 0});
    ed.mark_changed_for_test("r541te pose");
    ed.command("select A");
    ed.command("pose copy");
    b->set_local_position({5, 5, 5});
    a->set_local_position({7, 7, 7});
    ed.command("select B");
    r34_steps(ed, 2);
    ed.command("pose paste");
    CHECK(length(b->local().position - Vec3(5, 5, 5)) < 1e-5f);  // (B was not copied; A's pose has no B to go on)
    CHECK(length(a->local().position - Vec3(1, 0, 0)) < 1e-5f);  // (A is in the rig: it takes its own copied pose)
  });

  test("Paste Pose Flipped mirrors LeftHand / RightHand names as it does Arm.L / Arm.R", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero"), *l = ed.scene().create("LeftHand", hero), *r = ed.scene().create("RightHand", hero);
    l->add<Bone>(), r->add<Bone>();
    l->set_local_position({2, 3, 4});
    r->set_local_position({-1, 0, 0});
    ed.mark_changed_for_test("r541te pose");
    ed.command("select LeftHand");
    ed.command("pose copy");
    ed.command("select RightHand");
    r34_steps(ed, 2);
    ed.command("pose paste flipped");
    CHECK(length(r->local().position - Vec3(-2, 3, 4)) < 1e-5f);
    CHECK(length(l->local().position - Vec3(2, 3, 4)) < 1e-6f);
    /* and back: RightHand copied, pasted flipped onto LeftHand. */
    ed.command("pose copy");
    ed.command("select LeftHand");
    r34_steps(ed, 2);
    ed.command("pose paste flipped");
    CHECK(length(l->local().position - Vec3(2, 3, 4)) < 1e-5f);
  });

  test("Paste Pose: Influence typed twice in F9 re-runs from the before-state each time and stays one undo step", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero"), *a = ed.scene().create("Arm", hero);
    a->add<Bone>();
    a->set_local_position({4, 0, 0});
    ed.mark_changed_for_test("r541te pose");
    ed.command("select Arm");
    ed.command("pose copy");
    a->set_local_position({0, 0, 0});
    ed.mark_changed_for_test("r541te move");
    r34_steps(ed, 2);
    ed.command("pose paste");
    r34_steps(ed, 3);
    CHECK(length(a->local().position - Vec3(4, 0, 0)) < 1e-5f);
    CHECK(ed.obj_last_valid() && ed.obj_last_for_test().kind == "pose");
    const size_t steps = ed.undo_steps_for_test();
    CHECK(r541_type(ed, "adjust:Influence", "0.5"));
    CHECK(std::fabs(a->local().position.x - 2.0f) < 1e-4f);
    CHECK(r541_type(ed, "adjust:Influence", "0.25"));
    std::printf("    Influence 0.5 then 0.25: x = %g, undo steps %zu (was %zu)\n", (double)a->local().position.x, ed.undo_steps_for_test(), steps);
    CHECK(std::fabs(a->local().position.x - 1.0f) < 1e-4f);  // (from before, not from the 0.5 result)
    CHECK(ed.undo_steps_for_test() == steps);
    ed.command("undo");
    r34_steps(ed, 3);
    a = ed.scene().find_by_name("Arm");
    CHECK(a && length(a->local().position) < 1e-5f);
  });

  test("Align to Transform Orientation: Local with an active object gives the other selected objects its world rotation and leaves their positions", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *a = ed.scene().create("A"), *b = ed.scene().create("B"), *act = ed.scene().create("Act");
    a->set_local_position({1, 2, 3}), a->set_local_euler({10, 20, 30});
    b->set_local_position({-4, 0, 5}), b->set_local_euler({0, 0, 70});
    act->set_local_position({0, 9, 0}), act->set_local_euler({0, 55, 0});
    ed.mark_changed_for_test("r541te align");
    ed.command("select A");
    ed.command("selectadd B");
    ed.command("selectadd Act");
    r34_steps(ed, 2);
    ed.command("pose align local");
    const Quat want = act->world_rotation();
    CHECK(r541te_dot(a->world_rotation(), want) > 1.0f - 1e-5f);
    CHECK(r541te_dot(b->world_rotation(), want) > 1.0f - 1e-5f);
    CHECK(length(a->world_position() - Vec3(1, 2, 3)) < 1e-5f);
    CHECK(length(b->world_position() - Vec3(-4, 0, 5)) < 1e-5f);
    CHECK(length(act->world_position() - Vec3(0, 9, 0)) < 1e-5f);
    ed.command("pose align global");
  });

  test("Align to Transform Orientation: an unselected child keeps its place in its parent's new frame; a selected child is squared up too", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *p = ed.scene().create("P"), *c = ed.scene().create("C", p);
    p->set_local_position({1, 0, 0}), p->set_local_euler({0, 0, 90});
    c->set_local_position({0, 1, 0}), c->set_local_euler({0, 40, 0});
    ed.mark_changed_for_test("r541te align");
    ed.command("select P");
    r34_steps(ed, 2);
    ed.command("pose align global");
    CHECK(r541te_dot(p->world_rotation(), Quat()) > 1.0f - 1e-5f);
    CHECK(length(c->world_position() - Vec3(1, 1, 0)) < 1e-5f);  // (carried by the parent's turn)
    p->set_local_euler({0, 0, 90});
    ed.mark_changed_for_test("r541te align 2");
    ed.command("select P");
    ed.command("selectadd C");
    r34_steps(ed, 2);
    ed.command("pose align global");
    CHECK(r541te_dot(p->world_rotation(), Quat()) > 1.0f - 1e-5f);
    CHECK(r541te_dot(c->world_rotation(), Quat()) > 1.0f - 1e-5f);
    CHECK(length(p->world_position() - Vec3(1, 0, 0)) < 1e-5f);
  });

  test("scrubbing: a click on the ruler while playing, with no drag, pauses and starts playing again from that frame", [] {
    Editor ed;
    R541TeAnimEd w(ed, "R541TeClick");
    CHECK(w.ok);
    if (!w.ok) return;
    ed.command("anim play");
    r34_steps(ed, 3);
    CHECK(ed.anim_for_test().playing);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, w.x_of(12), w.y())});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, w.x_of(12), w.y())});
    CHECK(!ed.anim_for_test().playing);
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, w.x_of(12), w.y())});
    CHECK(ed.anim_for_test().playing && std::fabs(ed.anim_for_test().play_from - 12.0f) <= 1.0f);
    ed.command("anim stop");
  });

  test("scrubbing: a drag along the ruler while not playing follows the mouse and never starts playback", [] {
    Editor ed;
    R541TeAnimEd w(ed, "R541TeDrag");
    CHECK(w.ok);
    if (!w.ok) return;
    CHECK(!ed.anim_for_test().playing);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, w.x_of(5), w.y())});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, w.x_of(5), w.y())});
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, w.x_of(22), w.y())});
    r34_steps(ed, 2);
    CHECK(!ed.anim_for_test().playing && std::fabs(ed.anim_for_test().frame - 22.0f) <= 1.0f);
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, w.x_of(22), w.y())});
    r34_steps(ed, 3);
    CHECK(!ed.anim_for_test().playing && std::fabs(ed.anim_for_test().frame - 22.0f) <= 1.0f);
  });

  test("scrubbing: Esc during a scrub resumes playback and the release afterwards does not stop it", [] {
    Editor ed;
    R541TeAnimEd w(ed, "R541TeEsc");
    CHECK(w.ok);
    if (!w.ok) return;
    ed.command("anim play");
    r34_steps(ed, 2);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, w.x_of(8), w.y())});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, w.x_of(8), w.y())});
    CHECK(!ed.anim_for_test().playing);
    platform::Event esc;
    esc.type = R34ET::KeyDown, esc.key = platform::KEY_ESCAPE;
    ed.step_frame_headless({esc});
    r34_steps(ed, 2);
    CHECK(ed.anim_for_test().playing);
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, w.x_of(8), w.y())});
    r34_steps(ed, 2);
    CHECK(ed.anim_for_test().playing);
    ed.command("anim stop");
  });

  test("Wrap Playhead: the Left arrow at frame 0 goes to the clip's end when on and stays at 0 when off; Right at the end goes to 0", [] {
    Editor ed;
    R541TeAnimEd w(ed, "R541TeWrapKeys");
    CHECK(w.ok);
    if (!w.ok) return;
    const int mx = w.sheet.x + w.sheet.w / 2, my = w.sheet.y + w.sheet.h / 2;
    const float end = ed.anim_clip_for_test()->end_frame();
    ed.command("anim frame 0");
    r541_press(ed, platform::KEY_LEFT, 0, mx, my);
    CHECK(ed.anim_for_test().frame == 0.0f);  // (off: clamps)
    ed.command("anim wrap on");
    r541_press(ed, platform::KEY_LEFT, 0, mx, my);
    std::printf("    wrap on: Left at frame 0 -> %g (end %g)\n", (double)ed.anim_for_test().frame, (double)end);
    CHECK(ed.anim_for_test().frame == end);
    r541_press(ed, platform::KEY_RIGHT, 0, mx, my);
    CHECK(ed.anim_for_test().frame == 0.0f);
    ed.command("anim wrap off");
    ed.command("anim step -1");
    CHECK(ed.anim_for_test().frame == 0.0f);
  });

  test("Wrap Playhead: Previous Key at the first key goes to the last key when on and stays when off", [] {
    Editor ed;
    R541TeAnimEd w(ed, "R541TeWrapPrev");
    CHECK(w.ok);
    if (!w.ok) return;
    const int mx = w.sheet.x + w.sheet.w / 2, my = w.sheet.y + w.sheet.h / 2;
    ed.command("anim frame 0");
    r541_press(ed, platform::KEY_COMMA, 0, mx, my);
    CHECK(ed.anim_for_test().frame == 0.0f);
    ed.command("anim wrap on");
    r541_press(ed, platform::KEY_COMMA, 0, mx, my);
    CHECK(ed.anim_for_test().frame == 30.0f);
    ed.command("anim wrap off");
  });

  test("Unity export of a clip with one Euler path and one RotationQ path writes both m_EulerCurves and m_RotationCurves, and reads back the same", [] {
    R541Rig r;
    const AnimationClip original = r.clip;
    CHECK(convert_rotation_tracks(r.clip, r.root, {"B"}, true, false) == 1);  // (B quaternion, B/B2 stays Euler)
    CHECK(r.clip.find("B", "RotationQ", 0) && r.clip.find("B/B2", "Rotation", 2));
    const std::string text = clip_to_unity_anim(r.clip, r.root, nullptr);
    CHECK(text.find("m_RotationCurves: []") == std::string::npos);
    CHECK(text.find("m_EulerCurves: []") == std::string::npos);
    CHECK(text.find("m_RotationCurves:\n") != std::string::npos && text.find("m_EulerCurves:\n") != std::string::npos);
    AnimationClip read;
    std::string why;
    CHECK(unity_anim_to_clip(text, read, nullptr, &why));
    const float off = r.worst_difference(original, read, {0, 20, 30});
    std::printf("    mixed clip read back: off by %g\n", (double)off);
    CHECK(off < 1e-3f);
  });
}

/* ===================================================================== */
/* Round 541, review fixes: flat curves, F9's Flipped, RotationQ keying, the Unity export, rigs under one group, Align, the chords */
/* ===================================================================== */

static void tests_round541_review() {
  test("world-space paste: a curve the paste made and left flat keeps one key; a track the target already had is never dropped", [] {
    R541World w;
    r541_key(w.clip, "T", "Position", 2, 20, 0.0f);  // (a flat track of the target's own, its key outside the range)
    WorldCopy copy;
    std::string why;
    CHECK(copy_world_space(w.clip, *w.root, {w.child}, 0, 10, copy, why));
    CHECK(paste_world_space(w.clip, *w.root, copy, {w.target}, 0, why) == 1);
    const AnimTrack *own = w.clip.find("T", "Position", 2);
    CHECK(own && own->keys.size() == 12);  // (11 pasted keys and its own: not collapsed, not removed)
    const AnimTrack *made = w.clip.find("T", "Scale", 0);
    CHECK(made && made->keys.size() == 1 && std::fabs(made->keys[0].value - 1.0f) < 1e-6f);  // (made by the paste, flat: one key)
    CHECK(w.off_by(w.target, copy) < 1e-3f);
  });

  test("world-space paste with Preview on: the flat value is a key, so it is still there after Preview goes off", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero");
    GameObject *p = ed.scene().create("P", hero), *c = ed.scene().create("C", p), *t = ed.scene().create("T", hero);
    p->add<Bone>(), c->add<Bone>(), t->add<Bone>();
    t->set_local_position({0, 0, 3});  // (its rest z is not the flat value 0 the paste makes)
    ed.command("select Hero");
    ed.mark_changed_for_test("r541 flat");
    ed.command("anim new R541Flat");
    ed.command("anim key P Position 0 0 0");
    ed.command("anim key P Position 0 10 4");
    ed.command("select C");
    r34_steps(ed, 2);
    ed.command("anim preview on");
    ed.command("anim worldcopy 0 10");
    ed.command("select T");
    r34_steps(ed, 2);
    ed.command("anim worldpaste");
    r34_steps(ed, 2);
    ed.command("anim preview off");
    r34_steps(ed, 2);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    const AnimTrack *z = clip ? clip->find("T", "Position", 2) : nullptr;
    CHECK(z && z->keys.size() == 1 && std::fabs(z->keys[0].value) < 1e-6f);
    ed.command("anim preview on");
    ed.command("anim frame 5");
    r34_steps(ed, 2);
    CHECK(std::fabs(ed.scene().find_by_name("T")->local().position.z) < 1e-5f);
  });

  test("Paste Pose F9: Flipped on then off puts both bones back right in one undo step, and a later Copy Pose does not change what it pastes", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *hero = ed.scene().create("Hero"), *l = ed.scene().create("Arm.L", hero), *rr = ed.scene().create("Arm.R", hero);
    l->add<Bone>(), rr->add<Bone>();
    l->set_local_position({1, 2, 3}), rr->set_local_position({-2, 0, 0});
    ed.mark_changed_for_test("r541 f9");
    ed.command("select Arm.L");
    ed.command("pose copy");
    ed.command("select Arm.R");
    r34_steps(ed, 2);
    ed.command("pose paste flipped");
    r34_steps(ed, 3);
    CHECK(ed.obj_last_valid() && ed.obj_last_for_test().kind == "pose");
    const size_t steps = ed.undo_steps_for_test();
    ed.command("select Arm.R");
    ed.command("pose copy");  // (a later Copy Pose: F9 must still paste Arm.L)
    ed.command("select Arm.R");
    r34_steps(ed, 2);
    Recti flip;
    ed.record_buttons_for_test(true);
    r34_steps(ed, 2);
    CHECK(ed.button_rect_for_test("adjust:Flipped", flip));
    if (flip.w <= 0) return;
    r34_click(ed, flip.x + flip.h / 2, flip.y + flip.h / 2);  // (off)
    r34_steps(ed, 2);
    GameObject *ln = ed.scene().find_by_name("Arm.L"), *rn = ed.scene().find_by_name("Arm.R");
    std::printf("    Flipped off: Arm.L at %g %g %g, Arm.R at %g %g %g\n", (double)ln->local().position.x, (double)ln->local().position.y, (double)ln->local().position.z,
                (double)rn->local().position.x, (double)rn->local().position.y, (double)rn->local().position.z);
    CHECK(length(rn->local().position - Vec3(-2, 0, 0)) < 1e-5f);  // (Arm.R as it was)
    CHECK(length(ln->local().position - Vec3(1, 2, 3)) < 1e-5f);   // (Arm.L onto itself)
    CHECK(ed.button_rect_for_test("adjust:Flipped", flip));
    r34_click(ed, flip.x + flip.h / 2, flip.y + flip.h / 2);  // (on again)
    r34_steps(ed, 2);
    ln = ed.scene().find_by_name("Arm.L"), rn = ed.scene().find_by_name("Arm.R");
    CHECK(length(rn->local().position - Vec3(-1, 2, 3)) < 1e-5f && length(ln->local().position - Vec3(1, 2, 3)) < 1e-5f);
    CHECK(ed.undo_steps_for_test() == steps);
  });

  test("RotationQ keying: Insert Keyframe, Set Key and `anim key` without a value key the quaternion on a path that has it", [] {
    Editor ed;
    GameObject *arm = r541_editor_rig(ed, "R541KeyQ");
    ed.command("anim key Arm Rotation 1 0 0");
    ed.command("anim key Arm Rotation 1 10 90");
    ed.command("select Arm");
    ed.command("anim rotation quaternion");
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && arm && clip->find("Arm", "RotationQ", 3));
    if (!clip || !arm) return;
    arm->set_local_euler({0, 135, 0});
    ed.command("anim frame 20");
    arm->set_local_euler({0, 135, 0});
    ed.anim_key_property_for_test(arm, "Rotation", 3);  // (Insert Keyframe on the Rotation field)
    clip = ed.anim_clip_for_test();
    CHECK(clip->find("Arm", "RotationQ", 1) && clip->find("Arm", "RotationQ", 1)->key_at(20.0f) >= 0);
    CHECK(clip->find("Arm", "Rotation", 1) == nullptr);
    arm->set_local_euler({0, 150, 0});
    ed.command("anim frame 25");
    arm->set_local_euler({0, 150, 0});
    CHECK(ed.run_action_for_test("anim.key"));  // (Set Key)
    clip = ed.anim_clip_for_test();
    CHECK(clip->find("Arm", "RotationQ", 3)->key_at(25.0f) >= 0 && clip->find("Arm", "Rotation", 1) == nullptr);
    arm->set_local_euler({0, 160, 0});
    ed.command("anim key Arm Rotation 1 30");  // (no value)
    clip = ed.anim_clip_for_test();
    CHECK(clip->find("Arm", "RotationQ", 0)->key_at(30.0f) >= 0 && clip->find("Arm", "Rotation", 1) == nullptr);
    float dot = 0.0f;  // (the hemisphere of the curve is kept: 25 -> 30)
    for (int a = 0; a < 4; a++) dot += clip->find("Arm", "RotationQ", a)->keys[(size_t)clip->find("Arm", "RotationQ", a)->key_at(25.0f)].value * clip->find("Arm", "RotationQ", a)->keys[(size_t)clip->find("Arm", "RotationQ", a)->key_at(30.0f)].value;
    CHECK(dot > 0.0f);
  });

  test("Unity export of a RotationQ path: m_LocalRotation editor curves, and a path keyed both ways exports only the quaternion", [] {
    R541Rig r;
    CHECK(convert_rotation_tracks(r.clip, r.root, {"B", "B/B2"}, true, false) == 2);
    r541_key(r.clip, "B", "Rotation", 1, 0, 0.0f), r541_key(r.clip, "B", "Rotation", 1, 30, 45.0f);  // (B keyed both ways now)
    const std::string text = clip_to_unity_anim(r.clip, r.root, nullptr);
    CHECK(text.find("attribute: m_LocalRotation.x") != std::string::npos && text.find("attribute: m_LocalRotation.w") != std::string::npos);
    CHECK(text.find("localEulerAnglesRaw") == std::string::npos);  // (B's Euler is not exported beside its quaternion)
    CHECK(text.find("m_EulerCurves: []") != std::string::npos);
    AnimationClip read;
    std::string why;
    CHECK(unity_anim_to_clip(text, read, nullptr, &why));
    AnimationClip q_only = r.clip;
    for (int a = 0; a < 3; a++) q_only.tracks.erase(std::remove_if(q_only.tracks.begin(), q_only.tracks.end(), [](const AnimTrack &t) { return t.property == "Rotation"; }), q_only.tracks.end());
    CHECK(r.worst_difference(q_only, read, {0, 20, 30}) < 1e-3f);
  });

  test("Paste Pose: two rigs under one group - the paste reaches the active bone's rig only", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *group = ed.scene().create("Group");
    GameObject *rigs[2];
    GameObject *arms[2][2];
    for (int i = 0; i < 2; i++) {
      rigs[i] = ed.scene().create(i ? "RigB" : "RigA", group);
      rigs[i]->add<Armature>();
      arms[i][0] = ed.scene().create("Arm.L", rigs[i]), arms[i][1] = ed.scene().create("Arm.R", rigs[i]);
      arms[i][0]->add<Bone>(), arms[i][1]->add<Bone>();
      arms[i][1]->set_local_position({-2, 0, 0});
    }
    arms[1][0]->set_local_position({1, 2, 3});
    ed.mark_changed_for_test("r541 two rigs");
    ed.select_for_test(arms[1][0]->id, false);
    ed.command("pose copy");
    ed.select_for_test(arms[1][1]->id, false);
    r34_steps(ed, 2);
    ed.command("pose paste flipped");
    CHECK(length(arms[1][1]->local().position - Vec3(-1, 2, 3)) < 1e-5f);  // (RigB's Arm.R)
    CHECK(length(arms[0][1]->local().position - Vec3(-2, 0, 0)) < 1e-6f);  // (RigA's Arm.R, found first by name, is left alone)
  });

  test("Align to Transform Orientation: `pose align local` does not change the transform orientation; the pose chords need the pointer over the Scene view", [] {
    Editor ed;
    GameObject *arm = r541_editor_rig(ed, "R541Chord");
    ed.command("anim key Arm Rotation 1 0 0");
    ed.command("anim key Arm Rotation 1 10 90");
    arm->set_local_euler({0, 0, 90});
    ed.command("select Arm");
    r34_steps(ed, 2);
    ed.command("pose align local");  // (one bone: it is the active one, nothing to change - and the setting stays Global)
    arm->set_local_euler({0, 0, 90});
    ed.command("pose align");
    CHECK(std::fabs(arm->world_rotation().w) > 1.0f - 1e-5f);
    /* Bones selected, the pointer over the Hierarchy: Ctrl+R does not convert. */
    const Recti h = ed.window_rect_for_test(WindowKind::Hierarchy);
    r541_press(ed, platform::KEY_R, platform::MOD_CTRL, h.x + h.w / 2, h.y + h.h / 2);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Arm", "Rotation", 1) != nullptr && clip->find("Arm", "RotationQ", 0) == nullptr);
    const Recti view = ed.scene_view_rect();
    r541_press(ed, platform::KEY_R, platform::MOD_CTRL, view.x + view.w / 2, view.y + view.h / 2);
    clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Arm", "RotationQ", 0) != nullptr);
  });

  test("console nits: `pose paste flip` and `anim worldcopy 5` are refused; `anim stop` during a held scrub ends playback for good", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    GameObject *hero = ed.scene().create("Hero"), *arm = ed.scene().create("Arm", hero);
    arm->add<Bone>();
    arm->set_local_position({1, 0, 0});
    ed.command("select Hero");
    ed.mark_changed_for_test("r541 nits");
    ed.command("layout Animation");
    ed.command("anim new R541Nits");
    ed.command("anim key Arm Position 1 0 0");
    ed.command("anim key Arm Position 1 30 1");
    ed.command("select Arm");
    r34_steps(ed, 3);
    ed.command("pose copy");
    arm->set_local_position({5, 0, 0});
    ed.command("pose paste flip");
    CHECK(std::fabs(arm->local().position.x - 5.0f) < 1e-6f);  // (not taken as influence 0 - and not pasted)
    ed.command("anim worldcopy 5");
    CHECK(ed.world_clip_for_test().empty());
    Recti sheet, ruler;
    CHECK(ed.button_rect_for_test("anim_sheet", sheet) && ed.button_rect_for_test("anim_ruler", ruler));
    if (sheet.w <= 0) return;
    const float end = std::max(30.0f, ed.anim_clip_for_test()->end_frame()) * 1.1f;
    const int x = sheet.x + (int)std::lround(20.0f / end * (float)sheet.w), y = ruler.y + ruler.h / 2;
    ed.command("anim play");
    r34_steps(ed, 3);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, x, y)});
    CHECK(!ed.anim_for_test().playing);
    ed.command("anim stop");
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, x, y)});
    r34_steps(ed, 2);
    CHECK(!ed.anim_for_test().playing);
  });

  /* Round 548 read a chord's modifiers as its key went down: Ctrl pressed and let go within one frame (a quick tap, or a
   * slow frame) used to leave the frame's last modifiers - none - on R, C and V. The Pose chords go through the same
   * keymap dispatch, so each is pressed and released with Ctrl in a single frame here. */
  test("Pose chords pressed and let go within one frame: Ctrl+R converts, Ctrl+C / Ctrl+V copy and paste the pose (round 541 on round 548's chord reading)", [] {
    Editor ed;
    GameObject *arm = r541_editor_rig(ed, "R541QuickChord");
    ed.command("anim key Arm Rotation 1 0 0");
    ed.command("anim key Arm Rotation 1 10 90");
    ed.command("select Arm");
    r34_steps(ed, 2);
    const Recti view = ed.scene_view_rect();
    const int x = view.x + view.w / 2, y = view.y + view.h / 2;
    auto quick = [&](int key) {
      platform::Event m, cd, kd, ku, cu;
      m.type = R34ET::MouseMove, cd.type = kd.type = R34ET::KeyDown, ku.type = cu.type = R34ET::KeyUp;
      m.x = cd.x = kd.x = ku.x = cu.x = x;
      m.y = cd.y = kd.y = ku.y = cu.y = y;
      cd.key = cu.key = platform::KEY_CTRL, kd.key = ku.key = key;
      cd.mods = kd.mods = ku.mods = platform::MOD_CTRL, cu.mods = 0;
      ed.step_frame_headless({m});
      ed.step_frame_headless({cd, kd, ku, cu});
      r34_steps(ed, 2);
    };
    quick(platform::KEY_R);
    AnimationClipPtr clip = ed.anim_clip_for_test();
    CHECK(clip && clip->find("Arm", "RotationQ", 3) != nullptr && clip->find("Arm", "Rotation", 1) == nullptr);
    if (!arm) return;
    arm->set_local_position({0.25f, 0.5f, 0.75f});
    quick(platform::KEY_C);
    arm->set_local_position({3, 3, 3});
    quick(platform::KEY_V);
    CHECK(length(arm->local().position - Vec3(0.25f, 0.5f, 0.75f)) < 1e-5f);
  });
}

/* Round 559 (task 0541): the Key menu's tooltips name the chords the keymap gives, not ones written by hand. The Key
 * button clicked and a row hovered by real mouse events, the clock moved past the tooltip's delay. */
static std::string r559_key_menu_tip(const char *preset, const char *row, const char *rebind = nullptr) {
  Editor ed;
  r541_editor_rig(ed, "R559Tips");
  ed.command("layout Animation");  // (the Animation window, whose toolbar has the Key menu)
  ed.command(std::string("keymap ") + preset);
  if (rebind) ed.command(std::string("keymap bind ") + rebind);
  ed.record_buttons_for_test(true);
  ed.set_clock_for_test(100.0);
  r34_steps(ed, 3);
  Recti key;
  if (!ed.button_rect_for_test("anim:Key", key)) return "(no Key button)";
  const int kx = key.x + key.w / 2, ky = key.y + key.h / 2;
  ed.step_frame_headless({r34_mouse(R34ET::MouseMove, kx, ky)});
  ed.step_frame_headless({r34_mouse(R34ET::MouseDown, kx, ky)});
  ed.step_frame_headless({r34_mouse(R34ET::MouseUp, kx, ky)});
  r34_steps(ed, 2);
  Recti r;
  if (!ed.button_rect_for_test(std::string("menu:") + row, r)) return "(no row)";
  const int x = r.x + r.w / 2, y = r.y + r.h / 2;
  ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
  ed.set_clock_for_test(102.0);
  for (int i = 0; i < 2; i++) ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
  return ed.ui_for_test().tooltip_text_for_test();
}

static void tests_round559() {
  test("the Key menu's tooltips say the preset's own chords: Paste Pose's Adjust Last is F9 in Unity's and Ctrl+F9 in Maya's; Convert to Quaternion names Ctrl+R (round 559)", [] {
    const std::string unity = r559_key_menu_tip("Unity", "Paste Pose"), maya = r559_key_menu_tip("Maya", "Paste Pose");
    std::printf("    Unity: '%s'\n    Maya: '%s'\n", unity.c_str(), maya.c_str());
    CHECK(unity.find("F9 afterwards") != std::string::npos && unity.find("Ctrl+F9") == std::string::npos);
    CHECK(maya.find("Ctrl+F9 afterwards") != std::string::npos);
    const std::string convert = r559_key_menu_tip("Unity", "Convert to Quaternion");
    CHECK(convert.find("Ctrl+R in the Scene view") != std::string::npos);
    /* (Ctrl+R is the chord in every preset, so a rebinding shows the tooltip reads the keymap rather than a literal.) */
    const std::string rebound = r559_key_menu_tip("Unity", "Convert to Quaternion", "pose.rotation_convert Ctrl+Shift+Q");
    CHECK(rebound.find("Ctrl+Shift+Q in the Scene view") != std::string::npos && rebound.find("Ctrl+R") == std::string::npos);
  });
}

/* ---------------------------------------------------------------- round 518 (task 0501, ADR 0146): the skin poses the
 * render mesh - the rest's render vertices moved by the same blend as the deform, normals and tangents turned by the
 * bones (Unity's way), no render mesh built whole or moved in place on a pose. */
/* Whether every posed corner lands where the deform put its vertex: within the spec's 1e-5 of the bounding diagonal
 * (review 518: the two share skin_blend_point, but MSVC's /fp:fast with /GL may inline it into its two call sites
 * differently - build.bat - so bits are not promised; whether they agree is printed). */
static bool r518_render_matches(const Mesh &em, const RenderMesh &rm, float &worst) {
  worst = 0.0f;
  bool bits = true, finite = true;
  for (size_t i = 0; i < rm.indices.size() && i < rm.tri_corner.size(); i++) {
    const Vec3 a = rm.positions[rm.indices[i]], b = em.positions[em.corner_verts[rm.tri_corner[i]]];
    if (std::memcmp(&a, &b, sizeof(Vec3)) != 0) bits = false;
    const float d = length(a - b);
    if (!finite_bits(d)) finite = false;
    worst = std::max(worst, d);
  }
  AABB box;
  for (const Vec3 &p : em.positions) box.add(p);
  const float diag = box.valid() ? length(box.max - box.min) : 1.0f;
  if (!bits) std::printf("    (posed corners off the deform's last bits: worst %.3g of a %.3g diagonal)\n", worst, diag);
  return finite && worst <= 1e-5f * std::max(diag, 1e-3f);
}

static void tests_round518() {
  test("a posed character's render mesh is its rest one posed by the skin (round 518): every corner lands where the deform puts it (to 1e-5 of its size), linear and dual quaternion", [] {
    for (int dq = 0; dq < 2; dq++) {
      Scene s;
      const R469Char c = r469_build(s, true);
      c.rig->get<Armature>()->deform = dq;
      c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.7f));
      c.hip->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.2f));
      const Mesh *em = c.body->evaluated_mesh();
      CHECK(em && em->skin_pose);
      if (!em || !em->skin_pose) continue;
      const MeshCounts m0 = mesh_counts();
      const RenderMesh &rm = em->render_mesh();
      const MeshCounts d = mesh_counts() - m0;
      float worst = 0.0f;
      const bool bits = r518_render_matches(*em, rm, worst);
      std::printf("    %s: worst %.3g, within 1e-5 of the diagonal: %s, %llu skinned, %llu built whole\n", dq ? "dual quaternion" : "linear", worst, bits ? "yes" : "no",
                  (unsigned long long)d.skinned, (unsigned long long)d.full_builds);
      CHECK(bits);
      CHECK(d.skinned == 1);
    }
  });

  test("a posed frame builds no render mesh whole and moves none in place (round 518): ten poses, ten skinned render meshes", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.1f));
    c.body->evaluated_mesh()->render_mesh();  // (the first: the rest's render mesh is built once)
    const MeshCounts m0 = mesh_counts();
    for (int i = 1; i <= 10; i++) {
      c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.1f + 0.07f * (float)i));
      const Mesh *em = c.body->evaluated_mesh();
      float worst = 0.0f;
      CHECK(r518_render_matches(*em, em->render_mesh(), worst));
    }
    const MeshCounts d = mesh_counts() - m0;
    std::printf("    10 poses: %llu skinned, %llu built whole, %llu moved in place, %llu tangents built\n", (unsigned long long)d.skinned,
                (unsigned long long)d.full_builds, (unsigned long long)d.in_place, (unsigned long long)d.tangent_builds);
    CHECK(d.skinned == 10 && d.full_builds == 0 && d.in_place == 0 && d.tangent_builds == 0);
  });

  test("a posed render mesh's normals are its rest normals turned by the bone (round 518, ADR 0146: Unity's way), and come back at rest", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    const Quat q = Quat::axis_angle({0, 0, 1}, 0.9f);
    c.head->set_local_rotation(q);  // (the hair is weighted to the head alone)
    const Mesh *em = c.hair->evaluated_mesh();
    CHECK(em && em->skin_pose && em->skin_pose->rest);
    if (!em || !em->skin_pose || !em->skin_pose->rest) return;
    const RenderMesh &rest = em->skin_pose->rest->render_mesh();
    const RenderMesh &rm = em->render_mesh();
    float worst = 0.0f;
    for (size_t i = 0; i < rm.normals.size() && i < rest.normals.size(); i++) worst = std::max(worst, length(rm.normals[i] - q.rotate(rest.normals[i])));
    std::printf("    the head turned 0.9: normals off the turned rest by %.3g at most\n", worst);
    CHECK(rm.normals.size() == rest.normals.size() && worst < 1e-5f);
    const std::vector<Vec3> rest_normals = rest.normals;
    c.head->set_local_rotation(Quat());
    const Mesh *back = c.hair->evaluated_mesh();
    const RenderMesh &rb = back->render_mesh();
    worst = 0.0f;
    for (size_t i = 0; i < rb.normals.size() && i < rest_normals.size(); i++) worst = std::max(worst, length(rb.normals[i] - rest_normals[i]));
    CHECK(rb.normals.size() == rest_normals.size() && worst < 1e-6f);
  });

  test("a skinned mesh with custom normals: the render normals are the deform's turned custom normals (round 518)", [] {
    Scene s;
    const R469Char c = r469_build(s, true, true);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.6f));
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose && em->custom_normals_fit());
    if (!em || !em->custom_normals_fit()) return;
    const RenderMesh &rm = em->render_mesh();
    float worst = 0.0f;
    for (size_t i = 0; i < rm.indices.size(); i++) worst = std::max(worst, length(rm.normals[rm.indices[i]] - em->custom_normals[em->corner_verts[rm.tri_corner[i]]]));
    std::printf("    custom normals: render normals off the deform's by %.3g at most\n", worst);
    CHECK(worst < 1e-5f);
  });

  test("a Skin with a limit group, or a mesh changed after the skin, keeps the usual render mesh (round 518)", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    c.body->get<SkinModifier>()->vertex_group = "Spine";
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && !em->skin_pose);
    if (em) {
      float worst = 0.0f;
      r518_render_matches(*em, em->render_mesh(), worst);
      CHECK(worst < 1e-5f);
    }
    const Mesh *hair = c.hair->evaluated_mesh();
    CHECK(hair && hair->skin_pose);
    if (!hair) return;
    Mesh copy = *hair;  // (an edit of a copy: Apply Modifiers' path)
    copy.positions[0] = copy.positions[0] + Vec3(0, 5, 0);
    copy.touch();
    const MeshCounts m0 = mesh_counts();
    const RenderMesh &rm = copy.render_mesh();
    CHECK((mesh_counts() - m0).skinned == 0);
    float worst = 0.0f;
    r518_render_matches(copy, rm, worst);
    CHECK(worst < 1e-5f);
  });
}

/* Round 518, second pass (written from the spec's criterion 1 and its risks, not from the diff): the cases that stress
 * the blend - influences, weights, scales - and the places the pose must not appear. */
static bool r518_sane_render(const Mesh &em, const RenderMesh &rm, float &worst, bool &normals_ok, bool &bounds_ok) {
  const bool bits = r518_render_matches(em, rm, worst);
  normals_ok = rm.normals.size() == rm.positions.size();
  bounds_ok = rm.bounds.valid();
  for (size_t i = 0; i < rm.indices.size(); i++) {
    const uint32_t v = rm.indices[i];
    const Vec3 n = rm.normals[v], p = rm.positions[v];
    if (!finite_bits(n.x) || !finite_bits(n.y) || !finite_bits(n.z) || std::fabs(length(n) - 1.0f) > 1e-3f) normals_ok = false;
    if (finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z) &&
        (p.x < rm.bounds.min.x || p.y < rm.bounds.min.y || p.z < rm.bounds.min.z || p.x > rm.bounds.max.x || p.y > rm.bounds.max.y || p.z > rm.bounds.max.z))
      bounds_ok = false;
  }
  return bits;
}
static GameObject *r518_chain(Scene &s, GameObject *rig, int n, float step, std::vector<GameObject *> &bones, std::vector<std::string> &names) {
  GameObject *parent = rig;
  for (int i = 0; i < n; i++) {
    names.push_back("C" + std::to_string(i));
    parent = r469_bone(s, names.back(), parent, {0, i == 0 ? 0.0f : step, 0});
    bones.push_back(parent);
  }
  return parent;
}

static void tests_round518_more() {
  test("a skinned render mesh lands where the deform puts it with 1 to 8 influences, weights under and over 1, an unweighted vertex, and NaN / infinite weights (round 518)", [] {
    for (int dq = 0; dq < 2; dq++)
      for (int influences = 1; influences <= 8; influences++)
        for (int scale_kind = 0; scale_kind < 3; scale_kind++) {  // (weights as made, times 0.4: sums under 1, times 2.5: over 1)
          Scene s;
          GameObject *rig = s.create("Rig");
          rig->add<Armature>()->deform = dq;
          std::vector<GameObject *> bones;
          std::vector<std::string> names;
          r518_chain(s, rig, 8, 1.0f, bones, names);
          const float k = scale_kind == 0 ? 1.0f : scale_kind == 1 ? 0.4f : 2.5f;
          MeshPtr m = r469_tube(0, 0, 8, 33, names, [k](size_t gi, float y) { return k * (std::sin((float)(gi + 1) * 1.7f + y * 2.3f) * 0.5f + 0.5f); }, false);
          for (VertexGroup &g : m->vertex_groups) g.weights[5] = 0.0f;  // (vertex 5: no bone at all)
          m->vertex_groups[2].weights[17] = kNaN;
          m->vertex_groups[4].weights[40] = std::numeric_limits<float>::infinity();
          m->vertex_groups[1].weights[60] = -std::numeric_limits<float>::infinity();
          m->touch();
          GameObject *tube = r469_skinned(s, "Tube", nullptr, m, "Rig");
          tube->get<SkinModifier>()->max_influences = influences;
          for (int i = 0; i < 8; i++) bones[(size_t)i]->set_local_rotation(Quat::axis_angle(normalize(Vec3(1.0f, (float)i * 0.3f, 0.5f)), 0.15f + 0.05f * (float)i));
          const Mesh *em = tube->evaluated_mesh();
          CHECK(em && em->skin_pose);
          if (!em || !em->skin_pose) continue;
          const RenderMesh &rm = em->render_mesh();
          float worst = 0.0f;
          bool nok = false, bok = false;
          const bool bits = r518_sane_render(*em, rm, worst, nok, bok);
          const Vec3 at = em->positions[5], was = em->skin_pose->rest->positions[5];
          if (!bits || !nok || !bok || std::memcmp(&at, &was, sizeof(Vec3)) != 0)
            std::printf("    dq %d influences %d weights x%.1f: bits %d, normals %d, bounds %d, unweighted vertex stayed %d\n", dq, influences, k, (int)bits, (int)nok, (int)bok,
                        (int)(std::memcmp(&at, &was, sizeof(Vec3)) == 0));
          CHECK(bits);
          CHECK(nok);
          CHECK(bok);
          CHECK(std::memcmp(&at, &was, sizeof(Vec3)) == 0);  // (a vertex with no bone stays at rest)
        }
  });

  test("an unevenly scaled and turned owner, and a mirrored bone, skin the render mesh where the deform puts it (round 518): dual quaternions fall back to linear per vertex", [] {
    for (int dq = 0; dq < 2; dq++)
      for (int variant = 0; variant < 3; variant++) {
        Scene s;
        const R469Char c = r469_build(s, true, true);
        c.rig->get<Armature>()->deform = dq;
        if (variant == 0) c.chr->set_local_scale({1.0f, 2.0f, 0.5f}), c.chr->set_local_rotation(Quat::axis_angle({0, 1, 0}, 0.6f));
        if (variant == 1) c.spine->set_local_scale({-1.0f, 1.0f, 1.0f});                    // (a mirrored bone)
        if (variant == 2) c.chr->set_local_scale({-1.0f, 1.0f, 1.0f}), c.hip->set_local_scale({1.0f, 1.5f, 1.0f});  // (a mirrored owner and a stretched bone)
        c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.7f));
        c.head->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.4f));
        const GameObject *objs[3] = {c.body, c.hair, c.glove};
        for (const GameObject *o : objs) {
          const Mesh *em = o->evaluated_mesh();
          CHECK(em && em->skin_pose);
          if (!em || !em->skin_pose) continue;
          float worst = 0.0f;
          bool nok = false, bok = false;
          const bool bits = r518_sane_render(*em, em->render_mesh(), worst, nok, bok);
          if (!bits || !nok || !bok) std::printf("    dq %d variant %d %s: worst %.3g, normals %d, bounds %d\n", dq, variant, o->name.c_str(), worst, (int)nok, (int)bok);
          CHECK(bits);
          CHECK(nok);
          CHECK(bok);
        }
      }
  });

  test("a 292-bone armature skins its render mesh where the deform puts it, normals unit and finite (round 518)", [] {
    for (int dq = 0; dq < 2; dq++) {
      Scene s;
      GameObject *rig = s.create("Rig");
      rig->add<Armature>()->deform = dq;
      std::vector<GameObject *> bones;
      std::vector<std::string> names;
      r518_chain(s, rig, 292, 0.01f, bones, names);
      MeshPtr m = r469_tube(0, 0, 2.9f, 59, names, [](size_t gi, float y) { return std::max(0.0f, 1.0f - std::fabs(y * 100.0f - (float)gi) / 4.0f); }, false);
      GameObject *tube = r469_skinned(s, "Tube", nullptr, m, "Rig");
      tube->get<SkinModifier>()->max_influences = 8;
      for (size_t i = 0; i < bones.size(); i++) bones[i]->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.004f * (float)(i % 7)));
      const Mesh *em = tube->evaluated_mesh();
      CHECK(em && em->skin_pose && em->skin_pose->mats.size() == 292);
      if (!em || !em->skin_pose) continue;
      float worst = 0.0f;
      bool nok = false, bok = false;
      const bool bits = r518_sane_render(*em, em->render_mesh(), worst, nok, bok);
      std::printf("    292 bones, %s: within 1e-5 %s, normals %d, bounds %d\n", dq ? "dual quaternion" : "linear", bits ? "yes" : "no", (int)nok, (int)bok);
      CHECK(bits);
      CHECK(nok);
      CHECK(bok);
    }
  });

  test("a shape key changing while the character is posed keeps the skinned render mesh (round 518): the rest's follows, the posed one matches the evaluated positions", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    Mesh &base = *c.hair->get<MeshFilter>()->mesh;
    base.shape_keys.push_back(ShapeKey{"Fat", std::vector<Vec3>(base.vert_count(), Vec3(0.0f, 0.0f, 0.3f))});
    base.touch();
    MeshRenderer *mr = c.hair->add<MeshRenderer>();
    c.head->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
    c.hair->evaluated_mesh()->render_mesh();
    uint64_t skinned = 0, whole = 0;
    for (int i = 1; i <= 6; i++) {
      mr->set_shape_weight("Fat", 0.15f * (float)i);
      c.head->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f + 0.05f * (float)(i % 2)));
      const Mesh *em = c.hair->evaluated_mesh();
      CHECK(em && em->skin_pose);
      if (!em || !em->skin_pose) continue;
      const MeshCounts m0 = mesh_counts();
      float worst = 0.0f;
      CHECK(r518_render_matches(*em, em->render_mesh(), worst));
      const MeshCounts d = mesh_counts() - m0;
      skinned += d.skinned, whole += d.full_builds;
      // the rest the pose holds is the shaped basis: its first vertex moved with the weight
      CHECK(em->skin_pose->rest && std::fabs(em->skin_pose->rest->positions[0].z - (base.positions[0].z + 0.15f * (float)i * 0.3f)) < 1e-5f);
      CHECK(d.full_builds == 0);  // (a shape key moves the rest's positions only: its render mesh follows in place, and the posed mesh is never built whole)
    }
    std::printf("    6 shape weights while posed: %llu skinned, %llu built whole\n", (unsigned long long)skinned, (unsigned long long)whole);
    CHECK(skinned == 6);
  });

  test("Edit Mode's cage, the Armature's Rest Position, a disabled and a removed Skin give no pose (round 518)", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.7f));
    CHECK(c.body->evaluated_mesh() && c.body->evaluated_mesh()->skin_pose);
    const Mesh *cage = c.body->evaluated_mesh(2);
    CHECK(!cage || !cage->skin_pose);
    if (cage) {
      float worst = 0.0f;
      r518_render_matches(*cage, cage->render_mesh(), worst);
      CHECK(worst < 1e-5f);
    }
    c.rig->get<Armature>()->rest_position = true;
    const Mesh *rest = c.body->evaluated_mesh();
    CHECK(!rest || !rest->skin_pose);
    c.rig->get<Armature>()->rest_position = false;
    CHECK(c.body->evaluated_mesh() && c.body->evaluated_mesh()->skin_pose);  // (and it comes back)
    c.body->get<SkinModifier>()->enabled = false;
    const Mesh *off = c.body->evaluated_mesh();
    CHECK(!off || !off->skin_pose);
    CHECK(off == c.body->get<MeshFilter>()->mesh.get());  // (the base mesh itself, as with no modifier)
    c.body->get<SkinModifier>()->enabled = true;
    CHECK(c.body->evaluated_mesh() && c.body->evaluated_mesh()->skin_pose);
    c.body->remove_component(c.body->get<SkinModifier>());
    const Mesh *gone = c.body->evaluated_mesh();
    CHECK(gone == c.body->get<MeshFilter>()->mesh.get() && !gone->skin_pose);
  });

  test("a posed quad and n-gon keep the rest's diagonals and the bounds hold every posed vertex (round 518)", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    Mesh &hair = *c.hair->get<MeshFilter>()->mesh;
    std::vector<uint32_t> cap;
    for (uint32_t k = 0; k < 12; k++) cap.push_back(k);
    hair.add_face(cap.data(), cap.size());  // (an n-gon on the ring at the bottom)
    hair.touch();
    c.head->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.3f));
    const Mesh *em = c.hair->evaluated_mesh();
    CHECK(em && em->skin_pose && em->skin_pose->rest);
    if (!em || !em->skin_pose || !em->skin_pose->rest) return;
    const RenderMesh &rest = em->skin_pose->rest->render_mesh();
    const RenderMesh &rm = em->render_mesh();
    CHECK(rm.indices == rest.indices);
    CHECK(rm.tri_corner == rest.tri_corner && rm.tri_face == rest.tri_face);
    float worst = 0.0f;
    bool nok = false, bok = false;
    CHECK(r518_sane_render(*em, rm, worst, nok, bok));
    CHECK(nok && bok);
    AABB want;
    for (const Vec3 &p : em->positions) want.add(p);
    CHECK(rm.bounds.min.x <= want.min.x + 1e-6f && rm.bounds.min.y <= want.min.y + 1e-6f && rm.bounds.min.z <= want.min.z + 1e-6f);
    CHECK(rm.bounds.max.x >= want.max.x - 1e-6f && rm.bounds.max.y >= want.max.y - 1e-6f && rm.bounds.max.z >= want.max.z - 1e-6f);
  });

  test("a copy of an evaluated mesh draws the same, and an edited copy falls back (round 518)", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.7f));
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose);
    if (!em) return;
    Mesh copy = *em;  // (as a snapshot does)
    float worst = 0.0f;
    bool nok = false, bok = false;
    CHECK(r518_sane_render(copy, copy.render_mesh(), worst, nok, bok));
    CHECK(nok && bok);
    Mesh edited = *em;
    for (Vec3 &p : edited.positions) p = p * 2.0f;
    edited.deform_version++;  // (positions only: the pose no longer fits)
    const MeshCounts m0 = mesh_counts();
    const RenderMesh &rm = edited.render_mesh();
    CHECK((mesh_counts() - m0).skinned == 0);
    r518_render_matches(edited, rm, worst);
    CHECK(worst < 1e-5f);
    Mesh edited2 = *em;
    edited2.add_vert({0, 9, 0});
    edited2.touch();  // (a version bump with a vertex more)
    const MeshCounts m1 = mesh_counts();
    const RenderMesh &rm2 = edited2.render_mesh();
    CHECK((mesh_counts() - m1).skinned == 0);
    CHECK(rm2.positions.size() >= 1);
    // the original is untouched by its copies
    CHECK(r518_render_matches(*em, em->render_mesh(), worst));
  });

  /* Review 518, finding 1: a worker's copy (Bake Textures, a lightmap bake, an export: mesh_copy_bare) must not reach the
   * rest mesh the editor's frames keep posing from - it builds its own render mesh from the posed positions. */
  test("a bare copy of a posed mesh - an operator's, a bake's - carries no pose and draws its own posed positions (round 518)", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.6f));
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose);
    if (!em) return;
    const MeshPtr bare = mesh_copy_bare(*em);
    CHECK(!bare->skin_pose);
    float worst = 0.0f;
    CHECK(r518_render_matches(*bare, bare->render_mesh_tangents(), worst));
    const Mesh plain = *em;  // (a plain copy - a snapshot's - keeps it, and draws the same)
    CHECK((bool)plain.skin_pose);
    CHECK(r518_render_matches(plain, plain.render_mesh(), worst));
  });

  /* Review 518, finding 2: a shape key moving while posed makes the skin's rest follow in place, with quick tangents;
   * once it rests they are settled with the mesh (ADR 0034: a picture never depends on how the mesh got its shape). */
  test("a shape key that moved while the character was posed leaves exact tangents once it rests: the skin's rest is settled with the mesh (round 518)", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    r470_prepare(c);  // (UVs and smooth by angle: tangents to compare)
    Mesh &base = *c.hair->get<MeshFilter>()->mesh;
    std::vector<Vec3> bulge(base.vert_count());
    for (size_t v = 0; v < bulge.size(); v++) bulge[v] = Vec3(0.2f * base.positions[v].y, 0.0f, 0.3f * base.positions[v].y * base.positions[v].y);
    base.shape_keys.push_back(ShapeKey{"Bulge", bulge});
    base.touch();
    MeshRenderer *mr = c.hair->add<MeshRenderer>();
    c.head->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
    c.hair->evaluated_mesh()->render_mesh_tangents();  // (a normal-mapped draw: the rest's tangents made)
    for (int i = 1; i <= 4; i++) {
      mr->set_shape_weight("Bulge", 0.2f * (float)i);
      c.hair->evaluated_mesh()->render_mesh_tangents();
    }
    const Mesh *em = c.hair->evaluated_mesh();
    CHECK(em && em->skin_pose && em->skin_pose->rest);
    if (!em || !em->skin_pose || !em->skin_pose->rest) return;
    const bool needed = em->needs_settle();
    const bool settled = em->settle();
    const RenderMesh &drawn = em->render_mesh_tangents();
    Mesh fresh = *em->skin_pose->rest;  // (the same rest built from scratch, posed by the same pose)
    fresh.forget_caches();
    const RenderMesh &fr = fresh.render_mesh_tangents();
    std::vector<uint32_t> table;
    skin_render_vertex_table(fresh, fr, table);
    RenderMesh posed;
    skin_render_vertices(*em->skin_pose, fr, table, posed);
    float worst = 0.0f;
    const bool same_size = drawn.tangents.size() == posed.tangents.size() && drawn.positions.size() == posed.positions.size();
    for (size_t i = 0; same_size && i < posed.tangents.size(); i++) worst = std::max(worst, length(drawn.tangents[i].xyz() - posed.tangents[i].xyz()));
    std::printf("    after the shape key rested: settle needed %d, settled %d, tangents off a fresh build's by %.3g\n", (int)needed, (int)settled, worst);
    CHECK(needed && settled);
    CHECK(same_size && worst < 1e-5f);
    CHECK(!em->needs_settle());
  });

  /* Review 518: one lock for every skin's rest, held across the kernel's parallel loop, hung with oneTBB when a thread
   * waiting inside it stole a piece of the outer loop that drew another posed skin (Editor::prebuild_render_meshes, a
   * bake's gather). Each rest has its own lock now, taken inside JobSystem::isolate. A hang here is the failure. */
  test("many posed skins drawn from one parallel loop - the views' warm-up, a bake's gather - all pose, none waits on another (round 518)", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    std::vector<GameObject *> skins;
    for (int i = 0; i < 20; i++)  // (300 rings x 12: over the kernel's 2048-vertex grain, so it runs its own parallel loop)
      skins.push_back(r469_skinned(s, strprintf("Big%d", i), c.chr,
                                   r469_tube(0.05f * (float)i, 0, 2, 300, {"Hip", "Spine"}, [](size_t gi, float y) { return gi == 0 ? std::max(0.0f, 1.0f - y * 0.5f) : std::min(1.0f, y * 0.5f); }, false),
                                   "Rig"));
    const JobSystem::Backend was = JobSystem::global().backend();
    if (JobSystem::tbb_available()) JobSystem::global().set_backend(JobSystem::Backend::TBB);
    size_t matched = 0;
    for (int frame = 0; frame < 3; frame++) {
      c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.3f + 0.2f * (float)frame));
      std::vector<const Mesh *> ems;
      for (GameObject *g : skins) ems.push_back(g->evaluated_mesh());  // (evaluated on this thread, as the editor does)
      JobSystem::global().parallel_for((int64_t)ems.size(), 1, [&](int64_t b, int64_t e) {
        for (int64_t i = b; i < e; i++) (void)ems[(size_t)i]->render_mesh_tangents();
      });
      matched = 0;
      for (const Mesh *em : ems) {
        float worst = 0.0f;
        matched += em->skin_pose && r518_render_matches(*em, em->render_mesh(), worst);
      }
    }
    JobSystem::global().set_backend(was);
    std::printf("    20 skins of 3,600 vertices posed from one parallel loop (%s): %zu of 20 match the deform\n", JobSystem::tbb_available() ? "oneTBB" : "built-in pool", matched);
    CHECK(matched == skins.size());
  });
}

/* ---------------------------------------------------------------- round 519 (task 0502, ADR 0146): the card's skin pass - what it
 * is fed (weights, palette, bounds) and the items a card view's gather makes. The card's own run is in test_gpu.cpp. */

/* The skin pass's shader (kSkinComp in gpu_raster.cpp) written out on the CPU from what the card is given - the packed weights
 * and the palette's floats - a vertex at a time, as the shader does it. A test of the data's layout: the weights' and the
 * palette's meaning is what the card reads. (The shader itself is the card test's.) */
static void r519_emulate(const gpu::SkinWeights &w, const std::vector<float> &pal, const RenderMesh &rest, std::vector<Vec3> &pos, std::vector<Vec3> &nrm,
                         std::vector<Vec4> &tan) {
  const size_t nv = rest.positions.size();
  const size_t head = gpu::kSkinPaletteHeader, rec = gpu::kSkinPaletteBone;
  auto col = [&](size_t base, int c) { return Vec3(pal[base + (size_t)c * 3], pal[base + (size_t)c * 3 + 1], pal[base + (size_t)c * 3 + 2]); };
  auto mpoint = [&](size_t base, Vec3 p) { return col(base, 0) * p.x + col(base, 1) * p.y + col(base, 2) * p.z + col(base, 3); };
  auto mdir = [&](size_t base, Vec3 d) { return col(base, 0) * d.x + col(base, 1) * d.y + col(base, 2) * d.z; };
  auto quat = [&](size_t at) { return Quat(pal[at], pal[at + 1], pal[at + 2], pal[at + 3]); };
  pos.assign(nv, Vec3(0.0f)), nrm.assign(nv, Vec3(0.0f)), tan.assign(w.tangents ? nv : 0, Vec4(0, 0, 0, 0));
  for (size_t r = 0; r < nv; r++) {
    Vec3 p = rest.positions[r], n = r < rest.normals.size() ? rest.normals[r] : Vec3(0, 0, 1);
    Vec4 t = w.tangents ? rest.tangents[r] : Vec4(0, 0, 0, 0);
    const size_t cnt = w.count[r], e0 = r * w.slots;
    if (cnt > 0) {
      bool rigid = pal[24] != 0.0f;
      for (size_t k = 0; k < cnt && rigid; k++) rigid = pal[head + rec * w.bone[e0 + k] + 20] != 0.0f;
      const Vec3 pw = mpoint(0, p);
      Vec3 ob(0.0f);
      Quat turn(0, 0, 0, 1);
      bool ok = true;
      if (rigid) {
        const Quat q0 = quat(head + rec * w.bone[e0] + 12);
        Quat rr(0, 0, 0, 0), dd(0, 0, 0, 0);
        for (size_t k = 0; k < cnt; k++) {
          const size_t qb = head + rec * w.bone[e0 + k];
          const Quat qr = quat(qb + 12), qd = quat(qb + 16);
          float wk = w.weight[e0 + k];
          if (qr.x * q0.x + qr.y * q0.y + qr.z * q0.z + qr.w * q0.w < 0.0f) wk = -wk;
          rr = {rr.x + qr.x * wk, rr.y + qr.y * wk, rr.z + qr.z * wk, rr.w + qr.w * wk};
          dd = {dd.x + qd.x * wk, dd.y + qd.y * wk, dd.z + qd.z * wk, dd.w + qd.w * wk};
        }
        const float len = std::sqrt(rr.x * rr.x + rr.y * rr.y + rr.z * rr.z + rr.w * rr.w);
        if (!(len > 1e-8f)) ok = false;
        else {
          rr = {rr.x / len, rr.y / len, rr.z / len, rr.w / len};
          dd = {dd.x / len, dd.y / len, dd.z / len, dd.w / len};
          const Quat tq = dd * rr.conjugate();
          ob = rr.rotate(pw) + Vec3(tq.x, tq.y, tq.z) * 2.0f;
          turn = rr;
        }
      }
      else
        for (size_t k = 0; k < cnt; k++) ob += mpoint(head + rec * w.bone[e0 + k], pw) * w.weight[e0 + k];
      auto dir = [&](Vec3 d, Vec3 &out) {
        const Vec3 nw = mdir(0, d);
        Vec3 on(0.0f);
        if (rigid) on = turn.rotate(nw);
        else
          for (size_t k = 0; k < cnt; k++) on += mdir(head + rec * w.bone[e0 + k], nw) * w.weight[e0 + k];
        on = mdir(12, on);
        const float len = length(on);
        if (!finite_bits(len) || !(len > 1e-12f)) return false;
        out = on / len;
        return true;
      };
      if (ok) {
        const Vec3 moved = mpoint(12, ob);
        if (finite_bits(moved.x) && finite_bits(moved.y) && finite_bits(moved.z)) p = moved;
        Vec3 d;
        if (dir(n, d)) n = d;
        if (w.tangents && dir(t.xyz(), d)) t = Vec4(d, t.w);
      }
    }
    pos[r] = p, nrm[r] = n;
    if (w.tangents) tan[r] = t;
  }
}

/* One posed mesh through the card's data against the CPU kernel: positions within 1e-5 of the bounding diagonal, normals and
 * tangents within 1e-4. `worst_*` are the worst found. */
static bool r519_card_data_matches(const Mesh &em, bool tangents, float &worst_pos, float &worst_dir) {
  const SkinPose &sp = *em.skin_pose;
  const RenderMesh &r = tangents ? sp.rest->render_mesh_tangents(false) : sp.rest->render_mesh(false);
  std::vector<uint32_t> table;
  skin_render_vertex_table(*sp.rest, r, table);
  gpu::SkinWeights w;
  std::string why;
  if (!skin_card_weights(sp, table, !r.tangents.empty(), w, &why)) {
    std::printf("    the weights were refused: %s\n", why.c_str());
    return false;
  }
  std::vector<float> pal;
  skin_card_palette(sp, pal);
  std::vector<Vec3> pos, nrm;
  std::vector<Vec4> tan;
  r519_emulate(w, pal, r, pos, nrm, tan);
  RenderMesh ref;
  const AABB box = skin_render_vertices(sp, r, table, ref);
  const float diag = box.valid() ? length(box.max - box.min) : 1.0f;
  worst_pos = worst_dir = 0.0f;
  bool ok = pal.size() == gpu::skin_palette_floats((uint32_t)sp.mats.size()) && pos.size() == ref.positions.size();
  for (size_t i = 0; ok && i < pos.size(); i++) {
    worst_pos = std::max(worst_pos, length(pos[i] - ref.positions[i]));
    worst_dir = std::max(worst_dir, length(nrm[i] - ref.normals[i]));
    if (!tan.empty() && ref.tangents.size() == tan.size()) worst_dir = std::max(worst_dir, length(tan[i].xyz() - ref.tangents[i].xyz()) + std::fabs(tan[i].w - ref.tangents[i].w));
  }
  return ok && finite_bits(worst_pos) && finite_bits(worst_dir) && worst_pos <= 1e-5f * std::max(diag, 1e-3f) && worst_dir <= 1e-4f;
}

static void tests_round519() {
  test("the card's skin pass is fed the CPU kernel's numbers (round 519): the packed weights and the palette, read as the shader reads them, pose a mesh where skin_render_vertices does - linear and dual quaternion, 1 to 8 influences, weights under and over 1, an unweighted vertex, NaN and infinite weights", [] {
    size_t cases = 0, bad = 0;
    float worst_pos = 0.0f, worst_dir = 0.0f;
    for (int dq = 0; dq < 2; dq++)
      for (int influences : {1, 2, 4, 8})
        for (int scale_kind = 0; scale_kind < 3; scale_kind++) {
          Scene s;
          GameObject *rig = s.create("Rig");
          rig->add<Armature>()->deform = dq;
          std::vector<GameObject *> bones;
          std::vector<std::string> names;
          r518_chain(s, rig, 8, 1.0f, bones, names);
          const float k = scale_kind == 0 ? 1.0f : scale_kind == 1 ? 0.4f : 2.5f;
          MeshPtr m = r469_tube(0, 0, 8, 33, names, [k](size_t gi, float y) { return k * (std::sin((float)(gi + 1) * 1.7f + y * 2.3f) * 0.5f + 0.5f); }, true);
          for (VertexGroup &g : m->vertex_groups) g.weights[5] = 0.0f;  // (vertex 5: no bone at all)
          m->vertex_groups[2].weights[17] = kNaN;
          m->vertex_groups[4].weights[40] = std::numeric_limits<float>::infinity();
          m->touch();
          GameObject *tube = r469_skinned(s, "Tube", nullptr, m, "Rig");
          tube->get<SkinModifier>()->max_influences = influences;
          for (int i = 0; i < 8; i++) bones[(size_t)i]->set_local_rotation(Quat::axis_angle(normalize(Vec3(1.0f, (float)i * 0.3f, 0.5f)), 0.15f + 0.05f * (float)i));
          const Mesh *em = tube->evaluated_mesh();
          CHECK(em && em->skin_pose);
          if (!em || !em->skin_pose) continue;
          float wp = 0.0f, wd = 0.0f;
          cases++;
          if (!r519_card_data_matches(*em, false, wp, wd)) bad++, std::printf("    dq %d influences %d weights x%.1f: worst position %.3g, direction %.3g\n", dq, influences, k, wp, wd);
          worst_pos = std::max(worst_pos, wp), worst_dir = std::max(worst_dir, wd);
        }
    std::printf("    %zu cases, %zu off; worst position %.3g, worst normal %.3g\n", cases, bad, worst_pos, worst_dir);
    CHECK(cases == 24 && bad == 0);
  });

  test("the card's data holds for an unevenly scaled and turned owner, a mirrored bone, and 292 bones (round 519), dual quaternions falling back to linear per vertex", [] {
    for (int dq = 0; dq < 2; dq++) {
      for (int variant = 0; variant < 3; variant++) {
        Scene s;
        const R469Char c = r469_build(s, true, true);
        c.rig->get<Armature>()->deform = dq;
        if (variant == 0) c.chr->set_local_scale({1.0f, 2.0f, 0.5f}), c.chr->set_local_rotation(Quat::axis_angle({0, 1, 0}, 0.6f));
        if (variant == 1) c.spine->set_local_scale({-1.0f, 1.0f, 1.0f});
        if (variant == 2) c.chr->set_local_scale({-1.0f, 1.0f, 1.0f}), c.hip->set_local_scale({1.0f, 1.5f, 1.0f});
        c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.7f));
        c.head->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.4f));
        for (const GameObject *o : {c.body, c.hair, c.glove}) {
          const Mesh *em = o->evaluated_mesh();
          CHECK(em && em->skin_pose);
          if (!em || !em->skin_pose) continue;
          float wp = 0.0f, wd = 0.0f;
          const bool ok = r519_card_data_matches(*em, false, wp, wd);
          if (!ok) std::printf("    dq %d variant %d %s: worst position %.3g, direction %.3g\n", dq, variant, o->name.c_str(), wp, wd);
          CHECK(ok);
        }
      }
      Scene s;
      GameObject *rig = s.create("Rig");
      rig->add<Armature>()->deform = dq;
      std::vector<GameObject *> bones;
      std::vector<std::string> names;
      r518_chain(s, rig, 292, 0.01f, bones, names);
      MeshPtr m = r469_tube(0, 0, 2.9f, 59, names, [](size_t gi, float y) { return std::max(0.0f, 1.0f - std::fabs(y * 100.0f - (float)gi) / 4.0f); }, false);
      GameObject *tube = r469_skinned(s, "Tube", nullptr, m, "Rig");
      tube->get<SkinModifier>()->max_influences = 8;
      for (size_t i = 0; i < bones.size(); i++) bones[i]->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.004f * (float)(i % 7)));
      const Mesh *em = tube->evaluated_mesh();
      CHECK(em && em->skin_pose && em->skin_pose->mats.size() == 292);
      if (!em || !em->skin_pose) continue;
      float wp = 0.0f, wd = 0.0f;
      const bool ok = r519_card_data_matches(*em, false, wp, wd);
      std::printf("    292 bones, %s: worst position %.3g, direction %.3g\n", dq ? "dual quaternion" : "linear", wp, wd);
      CHECK(ok);
    }
  });

  test("the card's weights refuse what the 16-bit bone indices can't hold, divide by the sum, and leave an unweighted vertex at count 0 (round 519)", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose);
    if (!em || !em->skin_pose) return;
    SkinPose big = *em->skin_pose;
    big.mats.resize(70000), big.duals.resize(70000), big.rigid.resize(70000);
    const RenderMesh &r = em->skin_pose->rest->render_mesh();
    std::vector<uint32_t> table;
    skin_render_vertex_table(*em->skin_pose->rest, r, table);
    gpu::SkinWeights w;
    std::string why;
    CHECK(!skin_card_weights(big, table, false, w, &why) && why.find("65,535") != std::string::npos);
    CHECK(skin_card_weights(*em->skin_pose, table, false, w, &why));
    CHECK(w.slots >= 1 && w.slots <= 8 && w.bones == em->skin_pose->mats.size() && w.count.size() == r.positions.size());
    for (size_t i = 0; i < w.count.size(); i++) {  // (divided by their sum here: the card's weights are the CPU's floats)
      float sum = 0.0f;
      for (size_t k = 0; k < w.count[i]; k++) sum += w.weight[i * w.slots + k];
      CHECK(w.count[i] == 0 || std::fabs(sum - 1.0f) < 1e-5f);
    }
    std::vector<uint32_t> none(table.size(), UINT32_MAX);  // (render vertices no triangle uses: no bone)
    CHECK(skin_card_weights(*em->skin_pose, none, false, w, &why));
    size_t used = 0;
    for (uint8_t n : w.count) used += n;
    CHECK(used == 0);
  });

  test("the bone-box bounds hold every posed vertex (round 519): stretched, turned, mirrored and dual quaternion poses - a character culled at the edge of a view is never cut off", [] {
    for (int dq = 0; dq < 2; dq++)
      for (int variant = 0; variant < 4; variant++) {
        Scene s;
        const R469Char c = r469_build(s, true, true);
        c.rig->get<Armature>()->deform = dq;
        if (variant == 0) c.spine->set_local_scale({3.0f, 0.5f, 2.0f});  // (stretched bones)
        if (variant == 1) c.hip->set_local_scale({1.0f, 4.0f, 1.0f}), c.head->set_local_scale({0.2f, 1.0f, 5.0f});
        if (variant == 2) c.chr->set_local_scale({-1.0f, 2.0f, 0.5f}), c.arm->set_local_scale({1.0f, 1.0f, -2.0f});  // (a mirrored owner and bone)
        if (variant == 3) c.tail->set_local_position({-3.0f, 1.0f, 0.0f});  // (a bone flung far from its rest)
        c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.1f));
        c.head->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.9f));
        c.arm->set_local_rotation(Quat::axis_angle({0, 1, 0}, 2.0f));
        for (const GameObject *o : {c.body, c.hair, c.glove}) {
          const Mesh *em = o->evaluated_mesh();
          CHECK(em && em->skin_pose);
          if (!em || !em->skin_pose) continue;
          const SkinPose &sp = *em->skin_pose;
          const RenderMesh &r = sp.rest->render_mesh();
          std::vector<uint32_t> table;
          skin_render_vertex_table(*sp.rest, r, table);
          gpu::SkinWeights w;
          CHECK(skin_card_weights(sp, table, false, w, nullptr));
          SkinBoneBoxes boxes;
          skin_bone_boxes(sp, r.positions, w, boxes);
          const AABB bound = skin_posed_bounds(sp, boxes);
          RenderMesh ref;
          const AABB kernel = skin_render_vertices(sp, r, table, ref);
          auto in = [&](const Vec3 &p) {
            return p.x >= bound.min.x && p.y >= bound.min.y && p.z >= bound.min.z && p.x <= bound.max.x && p.y <= bound.max.y && p.z <= bound.max.z;
          };
          bool inside = bound.valid();
          for (const Vec3 &p : ref.positions) inside = inside && in(p);
          for (const Vec3 &p : em->positions) inside = inside && in(p);
          const float grow = kernel.valid() && bound.valid() ? length(bound.max - bound.min) / std::max(1e-6f, length(kernel.max - kernel.min)) : 0.0f;
          if (!inside || !(grow < 8.0f)) std::printf("    dq %d variant %d %s: inside %d, the box's diagonal %.2g times the posed mesh's\n", dq, variant, o->name.c_str(), (int)inside, grow);
          CHECK(inside);
          /* Conservative, not absurd. A dual quaternion pose may grow more: its pad now holds a blend about a far pivot (the
           * test engineer's case, which the first pad - half the rest's diagonal - cut off), and a mirrored, squashed owner
           * (variant 2) takes it to 8.5x. */
          CHECK(grow < (dq ? 12.0f : 8.0f));
        }
      }
  });

  test("a card view's gather keeps a skinned mesh as its rest render mesh and never runs the CPU kernel for it (round 519); a CPU reader gets the posed render mesh, a limit group stays on the CPU with its reason", [] {
    Editor ed;
    r34_open(ed, false);
    const R469Char c = r469_build(ed.scene(), true, true);
    for (GameObject *o : {c.body, c.hair, c.glove}) o->add<MeshRenderer>();  // (drawn)
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.8f));
    ed.mark_changed_for_test("R519 setup");
    r34_steps(ed, 3);
    auto find = [](const std::vector<DrawItem> &items, const GameObject *g) -> const DrawItem * {
      for (const DrawItem &it : items)
        if (it.id == (uint32_t)g->id && !it.always_cull) return &it;
      return nullptr;
    };
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose);
    if (!em || !em->skin_pose) return;
    const MeshCounts m0 = mesh_counts();
    std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true);
    const MeshCounts d = mesh_counts() - m0;
    const DrawItem *body = find(items, c.body);
    CHECK(body && body->skin == em && body->mesh && body->skin_box.valid() && body->skin_stamp != 0);
    std::printf("    the gather: %llu render meshes skinned, %llu built whole; %zu stand-ins\n", (unsigned long long)d.skinned, (unsigned long long)d.full_builds, ed.skin_stands_for_test());
    CHECK(d.skinned == 0);  // (nothing asked the posed meshes for their render meshes)
    if (!body) return;
    CHECK(ed.skin_stands_for_test() >= 3);
    const RenderMesh &rest = em->skin_pose->rest->render_mesh();
    CHECK(body->mesh->indices == rest.indices && body->mesh->positions.size() == rest.positions.size());  // (the rest's triangles and vertices)
    bool inside = true;
    for (const Vec3 &p : em->positions)
      inside = inside && p.x >= body->skin_box.min.x && p.y >= body->skin_box.min.y && p.z >= body->skin_box.min.z && p.x <= body->skin_box.max.x && p.y <= body->skin_box.max.y &&
               p.z <= body->skin_box.max.z;
    CHECK(inside);
    /* The same pose: the same stamp; another pose: another. */
    const uint64_t stamp = body->skin_stamp;
    ed.mark_changed_for_test("R519 again");
    items = ed.collect_items_card_for_test(false, true);
    CHECK(find(items, c.body) && find(items, c.body)->skin_stamp == stamp);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.2f));
    ed.mark_changed_for_test("R519 other pose");
    items = ed.collect_items_card_for_test(false, true);
    CHECK(find(items, c.body) && find(items, c.body)->skin_stamp != stamp);
    /* Ten poses, none skinned on the CPU. */
    const MeshCounts m1 = mesh_counts();
    for (int i = 0; i < 10; i++) {
      c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.1f * (float)i));
      ed.mark_changed_for_test("R519 sweep");
      items = ed.collect_items_card_for_test(false, true);
    }
    const MeshCounts d10 = mesh_counts() - m1;
    std::printf("    ten posed gathers: %llu render meshes skinned, %llu built whole, %llu moved in place\n", (unsigned long long)d10.skinned, (unsigned long long)d10.full_builds,
                (unsigned long long)d10.in_place);
    CHECK(d10.skinned == 0 && d10.full_builds == 0 && d10.in_place == 0);
    /* The CPU's gather gives the posed render meshes; the card items turned back do too. */
    const std::vector<DrawItem> cpu = ed.collect_items_for_test(false, Mat4::identity(), Mat4::identity(), Vec3(0.0f));
    CHECK(find(cpu, c.body) && !find(cpu, c.body)->skin && find(cpu, c.body)->mesh == &c.body->evaluated_mesh()->render_mesh());
    const std::vector<DrawItem> back = Editor::skin_items_to_cpu_for_test(items);
    CHECK(find(back, c.body) && !find(back, c.body)->skin && find(back, c.body)->mesh == &c.body->evaluated_mesh()->render_mesh());
    /* A Skin with a limit group is left on the CPU, with the reason. */
    c.body->get<SkinModifier>()->vertex_group = "Hip";
    ed.mark_changed_for_test("R519 limit group");
    items = ed.collect_items_card_for_test(false, true);
    const DrawItem *limited = find(items, c.body);
    CHECK(limited && !limited->skin && limited->skin_note && std::string(limited->skin_note).find("vertex-group") != std::string::npos);
    CHECK(find(items, c.hair) && find(items, c.hair)->skin);  // (the others still on the card)
  });

  test("a view the card doesn't draw gets the posed render meshes (round 519): with card-skin items made, a CPU view draws the same picture as without them", [] {
    Editor ed;
    r34_open(ed, false);
    const R469Char c = r469_build(ed.scene(), true, true);
    for (GameObject *o : {c.body, c.hair, c.glove}) o->add<MeshRenderer>();  // (drawn)
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.8f));
    c.head->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.5f));
    ed.command("camera 0 1.5 6 0 1.5 0");
    ed.viewport_device_for_test(1);
    ed.mark_changed_for_test("R519 CPU view");
    r34_steps(ed, 4);
    const std::vector<uint32_t> first = r34_crop(ed, ed.scene_view_rect());
    /* Another pose, drawn with the hook on and then off (each pose is a new picture: nothing of the first is reused). */
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.6f));
    ed.skin_items_for_test(true);
    ed.mark_changed_for_test("R519 CPU view, card-skin items");
    r34_steps(ed, 4);
    const std::vector<uint32_t> turned = r34_crop(ed, ed.scene_view_rect());
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.8f));
    ed.skin_items_for_test(false);
    ed.mark_changed_for_test("R519 CPU view, first pose again");
    r34_steps(ed, 4);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.6f));
    ed.mark_changed_for_test("R519 CPU view, plain");
    r34_steps(ed, 4);
    const std::vector<uint32_t> plain = r34_crop(ed, ed.scene_view_rect());
    size_t differ = plain.size() == turned.size() ? 0 : plain.size(), moved = 0;
    for (size_t i = 0; i < plain.size() && i < turned.size(); i++) differ += plain[i] != turned[i];
    for (size_t i = 0; i < plain.size() && i < first.size(); i++) moved += plain[i] != first[i];
    std::printf("    the CPU view with and without card-skin items: %zu of %zu pixels differ (the pose itself moves %zu)\n", differ, plain.size(), moved);
    CHECK(!plain.empty() && moved > 200 && differ == 0);  // (the character is drawn: turning it changes the picture)
  });

  test("a shape key moved under a shared mesh's Skin, then held, leaves the views' card stand-ins settled (round 519): drawn frames with card-skin items, two characters of one mesh asset", [] {
    Editor ed;
    r34_open(ed, false);
    ed.command("camera 0 2 10 3 2 0");
    ed.viewport_device_for_test(1);
    ed.skin_items_for_test(true);  // (render_deferred makes card-skin items without a card, then turns them back)
    Scene &s = ed.scene();
    GameObject *tubes[2] = {nullptr, nullptr};
    std::vector<GameObject *> bones[2];
    MeshPtr shared;
    for (int k = 0; k < 2; k++) {
      GameObject *rig = s.create(k ? "RigB" : "RigA");
      rig->set_local_position({(float)k * 4.0f, 0, 0});
      rig->add<Armature>();
      GameObject *parent = rig;
      std::vector<std::string> names;
      for (int i = 0; i < 4; i++) {
        names.push_back("C" + std::to_string(i));
        const Vec3 at(0.0f, i == 0 ? 0.0f : 1.0f, 0.0f);
        parent = s.create(names.back(), parent);
        parent->set_local_position(at);
        parent->add<Bone>()->rest_position = at;
        bones[k].push_back(parent);
      }
      if (!shared) {
        shared = std::make_shared<Mesh>();
        for (int r = 0; r < 21; r++)
          for (int j = 0; j < 12; j++) {
            const float a = (float)j * 2.0f * kPi / 12.0f;
            shared->add_vert({0.3f * std::cos(a), 4.0f * (float)r / 20.0f, 0.3f * std::sin(a)});
          }
        for (int r = 0; r < 20; r++)
          for (int j = 0; j < 12; j++) {
            const uint32_t a = (uint32_t)(r * 12 + j), b = (uint32_t)(r * 12 + (j + 1) % 12);
            shared->add_face({a, a + 12, b + 12, b});
          }
        for (size_t gi = 0; gi < names.size(); gi++) {
          VertexGroup vg{names[gi], {}};
          for (const Vec3 &p : shared->positions) vg.weights.push_back(std::max(0.0f, 1.0f - std::fabs(p.y - (float)gi) / 1.5f));
          shared->vertex_groups.push_back(vg);
        }
        shared->touch();
      }
      tubes[k] = s.create(k ? "TubeB" : "TubeA");
      tubes[k]->add<MeshFilter>()->mesh = shared;
      tubes[k]->add<SkinModifier>()->object = k ? "RigB" : "RigA";
      tubes[k]->set_local_position({(float)k * 4.0f, 0, 0});
      tubes[k]->add<MeshRenderer>();
    }
    for (int k = 0; k < 2; k++)
      for (size_t i = 1; i < bones[k].size(); i++) bones[k][i]->set_local_rotation(Quat::axis_angle({0, 0, 1}, k ? -0.9f : 0.6f));
    auto settle = [&](const char *why) {
      ed.mark_changed_for_test(why);
      r34_steps(ed, 4);
    };
    settle("R519 shared start");
    std::printf("    start: %s\n", ed.skin_stands_text_for_test(tubes[0]).c_str());
    {
      Mesh &m = *mesh_make_mutable(tubes[0]->mesh_filter()->mesh);
      std::vector<Vec3> d(m.vert_count());
      for (size_t i = 0; i < d.size(); i++) d[i] = Vec3(0.1f * std::sin((float)i), 0.0f, 0.05f);
      m.shape_keys.push_back(ShapeKey{"Bulge", d});
      m.touch();
    }
    for (int i = 0; i < 4; i++) {
      tubes[0]->get<MeshRenderer>()->shape_weights = {{"Bulge", 0.2f * (float)(i + 1)}};
      settle("R519 shared shape key");
      std::printf("    shape key %d: %s\n", i, ed.skin_stands_text_for_test(tubes[0]).c_str());
    }
    /* The key held, the pose moving: drawn frames (a frame where nothing changed draws and gathers nothing - the mesh stays
     * posed on the CPU, a right picture, until something is drawn again), so the countdown runs out in three. */
    for (int i = 0; i < 3; i++) {
      for (size_t b = 1; b < bones[0].size(); b++) bones[0][b]->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.6f + 0.05f * (float)(i + 1)));
      settle("R519 shared shape key held");
      std::printf("    held %d: %s\n", i, ed.skin_stands_text_for_test(tubes[0]).c_str());
    }
    const std::string text = ed.skin_stands_text_for_test(tubes[0]);
    CHECK(text.find("moving 0") != std::string::npos && text.find("moving 1") == std::string::npos && text.find("moving 2") == std::string::npos && text.find("moving 3") == std::string::npos);
  });

  test("a card view's gather of the outlined stand-in avatar skins nothing on the CPU (round 519): the outlines' width (the object's box) and shells read the posed positions, never the posed render mesh", [] {
    Editor ed;
    r34_open(ed, false);
    ed.command("benchscene avatarlikequick");
    GameObject *chest = ed.scene().find_by_name("Chest");
    if (!chest) chest = ed.scene().find_by_name("Spine");
    CHECK(chest != nullptr);
    if (!chest) return;
    int outlines = 0;
    ed.scene().for_each([&](GameObject &o) { outlines += o.get<Outline>() && o.get<Outline>()->enabled ? 1 : 0; });
    const Vec3 eye(0.0f, 1.0f, 4.5f);
    ed.collect_items_card_for_test(false, true, &eye);  // (the stand-ins made, the shells' first build)
    const MeshCounts m0 = mesh_counts();
    size_t skins = 0, shells = 0;
    for (int i = 0; i < 6; i++) {
      chest->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.05f * (float)(i + 1)));
      ed.mark_changed_for_test("R519 outlined pose");
      const std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true, &eye);
      for (const DrawItem &it : items) skins += it.skin ? 1 : 0, shells += it.always_cull ? 1 : 0;
    }
    const MeshCounts md = mesh_counts() - m0;
    std::printf("    %d outlines; 6 posed gathers: %zu skins on the card, %zu shells, %llu render meshes skinned on the CPU\n", outlines, skins, shells, (unsigned long long)md.skinned);
    CHECK(outlines > 0 && skins > 0 && shells > 0);
    CHECK(md.skinned == 0);
  });
}

/* ---------------------------------------------------------------- round 519, the test engineer's checks (task 0502, ADR 0146):
 * the card's data at its edges, the bone-box bounds under poses built to break them, and a card view's gather through every
 * way a skin can change (a pose never stale, a fallback never silent). */

static const DrawItem *r519m_find(const std::vector<DrawItem> &items, const GameObject *g) {
  for (const DrawItem &it : items)
    if (g && it.id == (uint32_t)g->id && !it.always_cull) return &it;
  return nullptr;
}

/* What the stamp of this posed mesh's palette is (gpu_skin.cpp: the hash of the palette, | 1). */
static uint64_t r519m_stamp(const Mesh &em) {
  std::vector<float> pal;
  skin_card_palette(*em.skin_pose, pal);
  return mix_bytes(kFnvBasis, pal.data(), pal.size() * sizeof(float)) | 1;
}

/* The item of `g` is the drawn frame's pose: a posed mesh is a card skin whose stamp is its palette's, anything else (rest
 * position, Skin off or gone, Edit Mode) is a plain item that follows no pose. */
static bool r519m_fresh(const std::vector<DrawItem> &items, GameObject *g, const char *what) {
  const DrawItem *it = r519m_find(items, g);
  if (!g || !it) {
    std::printf("    %s: no item for %s\n", what, g ? g->name.c_str() : "(null)");
    return false;
  }
  const Mesh *em = g->evaluated_mesh();
  const bool posed = em && em->skin_pose && em->skin_pose_holds();
  bool ok = true;
  if (posed) ok = it->skin == em && it->skin_stamp == r519m_stamp(*em);
  else ok = it->skin == nullptr;
  if (!ok) std::printf("    %s: %s is %s but the pose %s\n", what, g->name.c_str(), it->skin ? "a card skin" : "a plain item", posed ? "holds" : "is gone");
  return ok;
}

static R469Char r519m_scene(Editor &ed) {
  r34_open(ed, false);
  const R469Char c = r469_build(ed.scene(), true, true);
  for (GameObject *o : {c.body, c.hair, c.glove}) o->add<MeshRenderer>();
  c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.8f));
  c.head->set_local_rotation(Quat::axis_angle({1, 0, 0}, 0.5f));
  ed.mark_changed_for_test("R519m setup");
  r34_steps(ed, 3);
  return c;
}

static void tests_round519_more() {
  test("the bone-box bounds hold a dual quaternion blend about a pivot far from the mesh (round 519): a half-turn, a quarter and a 300 degree twist, a scaled owner, linear as the control", [] {
    size_t cases = 0, bad = 0, bad_linear = 0;
    for (int dq = 0; dq < 2; dq++)
      for (float pivot : {20.0f, -50.0f})
        for (float angle : {1.5707963f, 3.1415927f, 5.2359878f})
          for (int owner = 0; owner < 2; owner++) {
            Scene s;
            GameObject *rig = s.create("Rig");
            rig->add<Armature>()->deform = dq;
            r469_bone(s, "A", rig, {0, 0, 0});
            GameObject *b = r469_bone(s, "B", rig, {pivot, 0, 0});
            MeshPtr m = r469_tube(0, 0, 1, 6, {"A", "B"}, [](size_t, float) { return 0.5f; }, false);
            GameObject *tube = r469_skinned(s, "T", nullptr, m, "Rig");
            if (owner) tube->set_local_scale({1.0f, 3.0f, 0.5f});
            b->set_local_rotation(Quat::axis_angle({0, 0, 1}, angle));
            const Mesh *em = tube->evaluated_mesh();
            CHECK(em && em->skin_pose);
            if (!em || !em->skin_pose) continue;
            const SkinPose &sp = *em->skin_pose;
            const RenderMesh &r = sp.rest->render_mesh();
            std::vector<uint32_t> table;
            skin_render_vertex_table(*sp.rest, r, table);
            gpu::SkinWeights w;
            CHECK(skin_card_weights(sp, table, false, w, nullptr));
            SkinBoneBoxes boxes;
            skin_bone_boxes(sp, r.positions, w, boxes);
            const AABB bound = skin_posed_bounds(sp, boxes);
            RenderMesh ref;
            skin_render_vertices(sp, r, table, ref);
            size_t outside = 0;
            float worst = 0.0f;
            for (const Vec3 &p : ref.positions) {
              const Vec3 lo = bound.min - p, hi = p - bound.max;
              const float out = std::max({lo.x, lo.y, lo.z, hi.x, hi.y, hi.z});
              if (!(out <= 0.0f)) outside++, worst = std::max(worst, out);
            }
            cases++;
            if (outside) {
              (dq ? bad : bad_linear)++;
              std::printf("    %s, pivot %g, %.0f degrees, owner %s: %zu of %zu vertices outside the bounds, by up to %.3g (bounds diagonal %.3g)\n", dq ? "dual quaternion" : "linear", pivot,
                          angle * 57.29578f, owner ? "scaled" : "plain", outside, ref.positions.size(), worst, length(bound.max - bound.min));
            }
          }
    std::printf("    %zu cases: %zu dual quaternion and %zu linear poses with a vertex outside the bounds\n", cases, bad, bad_linear);
    CHECK(cases == 24 && bad_linear == 0);
    CHECK(bad == 0);  // (a culled or shadow-fitted character must never be cut off: the half-the-diagonal pad is a guess)
  });

  test("the bone-box bounds hold for bones with a single vertex, bones that move nothing, and a huge translation (round 519)", [] {
    for (int dq = 0; dq < 2; dq++) {
      Scene s;
      GameObject *rig = s.create("Rig");
      rig->add<Armature>()->deform = dq;
      std::vector<GameObject *> bones;
      std::vector<std::string> names;
      r518_chain(s, rig, 4, 1.0f, bones, names);
      MeshPtr m = r469_tube(0, 0, 4, 21, names, [](size_t gi, float y) { return gi == 0 ? 1.0f : gi == 3 ? (y > 3.99f ? 1.0f : 0.0f) : 0.0f; }, true);
      for (size_t i = 0; i < m->vertex_groups[3].weights.size(); i++) m->vertex_groups[3].weights[i] = i == 7 ? 1.0f : 0.0f;  // (bone 3: one vertex; bones 1, 2: none)
      for (size_t i = 0; i < m->vertex_groups[0].weights.size(); i++) m->vertex_groups[0].weights[i] = i == 7 ? 0.25f : 1.0f;
      m->touch();
      GameObject *tube = r469_skinned(s, "T", nullptr, m, "Rig");
      bones[3]->set_local_position({400.0f, -250.0f, 90.0f});
      bones[0]->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.3f));
      bones[2]->set_local_rotation(Quat::axis_angle({1, 0, 0}, 2.0f));  // (moves no vertex)
      const Mesh *em = tube->evaluated_mesh();
      CHECK(em && em->skin_pose);
      if (!em || !em->skin_pose) continue;
      const SkinPose &sp = *em->skin_pose;
      const RenderMesh &r = sp.rest->render_mesh();
      std::vector<uint32_t> table;
      skin_render_vertex_table(*sp.rest, r, table);
      gpu::SkinWeights w;
      CHECK(skin_card_weights(sp, table, false, w, nullptr));
      SkinBoneBoxes boxes;
      skin_bone_boxes(sp, r.positions, w, boxes);
      const AABB bound = skin_posed_bounds(sp, boxes);
      RenderMesh ref;
      skin_render_vertices(sp, r, table, ref);
      bool inside = bound.valid();
      for (const Vec3 &p : ref.positions) inside = inside && p.x >= bound.min.x && p.y >= bound.min.y && p.z >= bound.min.z && p.x <= bound.max.x && p.y <= bound.max.y && p.z <= bound.max.z;
      std::printf("    %s: bounds diagonal %.4g\n", dq ? "dual quaternion" : "linear", bound.valid() ? length(bound.max - bound.min) : -1.0f);
      CHECK(inside);
    }
  });

  test("the card's weights at their edges (round 519): bone 65,535 fits and 65,536 doesn't, a vertex on a bone the palette lacks stays at rest, an empty mesh and one with no weights at all give a valid, empty weight list", [] {
    Scene s;
    const R469Char c = r469_build(s, true, true);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose);
    if (!em || !em->skin_pose) return;
    const RenderMesh &r = em->skin_pose->rest->render_mesh();
    std::vector<uint32_t> table;
    skin_render_vertex_table(*em->skin_pose->rest, r, table);
    gpu::SkinWeights w;
    std::string why;
    for (size_t n : {(size_t)65535, (size_t)65536, (size_t)65537}) {
      SkinPose big = *em->skin_pose;
      big.mats.resize(n), big.duals.resize(n), big.rigid.resize(n);
      const bool ok = skin_card_weights(big, table, false, w, &why);
      std::printf("    %zu bones: %s\n", n, ok ? "taken" : why.c_str());
      CHECK(ok == (n <= 65535));
      CHECK(ok || !why.empty());
    }
    /* A palette with fewer bones than the weights name: those vertices stay at rest, as the kernel leaves them. */
    SkinPose few = *em->skin_pose;
    CHECK(few.mats.size() >= 2);
    few.mats.resize(1), few.duals.resize(1), few.rigid.resize(1);
    CHECK(skin_card_weights(few, table, false, w, &why));
    size_t on_card = 0;
    for (uint8_t n : w.count) on_card += n > 0;
    CHECK(on_card < w.count.size());  // (the upper body's vertices are on bone 1)
    /* (Not compared with skin_render_vertices: the kernel indexes the palette unchecked, so a pose with fewer bones than its binding
     * names is outside what it is defined for - the card's list must simply never name a bone the palette lacks.) */
    bool in_range = true;
    for (size_t i = 0; i < w.count.size(); i++)
      for (size_t k = 0; k < w.count[i]; k++) in_range = in_range && w.bone[i * w.slots + k] < few.mats.size();
    std::printf("    a palette of 1 of %zu bones: %zu of %zu vertices on a bone, every named bone in range: %d\n", em->skin_pose->mats.size(), on_card, w.count.size(), (int)in_range);
    CHECK(in_range);
    /* An empty render mesh. */
    std::vector<uint32_t> none;
    CHECK(skin_card_weights(*em->skin_pose, none, false, w, &why) && w.count.empty() && w.bone.empty() && w.weight.empty());
    SkinBoneBoxes boxes;
    skin_bone_boxes(*em->skin_pose, std::vector<Vec3>(), w, boxes);
    CHECK(!skin_posed_bounds(*em->skin_pose, boxes).valid());
    /* A palette with no bone at all is refused with a reason. */
    SkinPose zero = *em->skin_pose;
    zero.mats.clear(), zero.duals.clear(), zero.rigid.clear();
    CHECK(!skin_card_weights(zero, table, false, w, &why) && !why.empty());
    /* A pose that lost its binding is refused too. */
    SkinPose unbound = *em->skin_pose;
    unbound.binding = nullptr;
    CHECK(!skin_card_weights(unbound, table, false, w, &why) && !why.empty());
  });


  test("more than 8 influences keep the 8 heaviest (round 519): 12 bones on every vertex pose as the 8 heaviest alone do, the card's data has 8 slots and the CPU kernel's numbers, and Max Influences 3 gives 3 slots", [] {
    auto wa = [](size_t gi, float y) { return 0.05f + 0.07f * (float)((gi * 7 + (size_t)std::floor(y * 3.0f + 0.5f)) % 12); };
    auto wb = [&](size_t gi, float y) {  // (the same with the four lightest bones of the vertex taken out)
      size_t below = 0;
      for (size_t g = 0; g < 12; g++) below += wa(g, y) < wa(gi, y);
      return below >= 4 ? wa(gi, y) : 0.0f;
    };
    for (int dq = 0; dq < 2; dq++) {
      Scene s;
      GameObject *rig = s.create("Rig");
      rig->add<Armature>()->deform = dq;
      std::vector<GameObject *> bones;
      std::vector<std::string> names;
      r518_chain(s, rig, 12, 1.0f, bones, names);
      GameObject *all = r469_skinned(s, "All", nullptr, r469_tube(0, 0, 11, 34, names, wa, true), "Rig");
      GameObject *top = r469_skinned(s, "Top", nullptr, r469_tube(0, 0, 11, 34, names, wb, true), "Rig");
      all->get<SkinModifier>()->max_influences = 8;
      top->get<SkinModifier>()->max_influences = 8;
      for (size_t i = 0; i < bones.size(); i++) bones[i]->set_local_rotation(Quat::axis_angle(normalize(Vec3(1.0f, 0.2f * (float)i, 0.4f)), 0.12f + 0.03f * (float)(i % 5)));
      const Mesh *ea = all->evaluated_mesh(), *et = top->evaluated_mesh();
      CHECK(ea && ea->skin_pose && et && et->skin_pose);
      if (!ea || !ea->skin_pose || !et || !et->skin_pose) continue;
      float differ = 0.0f;
      CHECK(ea->positions.size() == et->positions.size());
      for (size_t i = 0; i < ea->positions.size() && i < et->positions.size(); i++) differ = std::max(differ, length(ea->positions[i] - et->positions[i]));
      std::printf("    %s: 12 bones kept to 8 against the 8 heaviest alone: positions differ by %.3g\n", dq ? "dual quaternion" : "linear", differ);
      CHECK(differ < 1e-4f);  // (a lighter bone kept in place of a heavier one would show here)
      const RenderMesh &r = ea->skin_pose->rest->render_mesh();
      std::vector<uint32_t> table;
      skin_render_vertex_table(*ea->skin_pose->rest, r, table);
      gpu::SkinWeights w;
      CHECK(skin_card_weights(*ea->skin_pose, table, false, w, nullptr));
      size_t eight = 0;
      for (uint8_t n : w.count) {
        CHECK(n <= 8);
        eight += n == 8;
      }
      CHECK(w.slots == 8 && eight > 0 && w.bone.size() == w.count.size() * 8);
      float wp = 0.0f, wd = 0.0f;
      CHECK(r519_card_data_matches(*ea, false, wp, wd));
      all->get<SkinModifier>()->max_influences = 3;
      const Mesh *e3 = all->evaluated_mesh();
      CHECK(e3 && e3->skin_pose);
      if (!e3 || !e3->skin_pose) continue;
      gpu::SkinWeights w3;
      CHECK(skin_card_weights(*e3->skin_pose, table, false, w3, nullptr));
      size_t most = 0;
      for (uint8_t n : w3.count) most = std::max<size_t>(most, n);
      CHECK(w3.slots == 3 && most == 3);
      CHECK(r519_card_data_matches(*e3, false, wp, wd));
    }
  });

  test("a mesh with nothing bound to a bone is drawn where it is (round 519): all weights zero, no vertex group at all, and an empty mesh - a valid weight list, bounds that hold the mesh, nothing claiming a pose it hasn't", [] {
    Editor ed;
    r34_open(ed, false);
    Scene &s = ed.scene();
    GameObject *rig = s.create("Rig");
    rig->add<Armature>();
    std::vector<GameObject *> bones;
    std::vector<std::string> names;
    r518_chain(s, rig, 3, 1.0f, bones, names);
    GameObject *zero = r469_skinned(s, "Zero", nullptr, r469_tube(0, 0, 3, 12, names, [](size_t, float) { return 0.0f; }, true), "Rig");
    GameObject *bare = r469_skinned(s, "Bare", nullptr, r469_tube(2, 0, 3, 12, std::vector<std::string>(), [](size_t, float) { return 0.0f; }, true), "Rig");
    GameObject *empty = r469_skinned(s, "Empty", nullptr, std::make_shared<Mesh>(), "Rig");
    for (GameObject *o : {zero, bare, empty}) o->add<MeshRenderer>();
    bones[1]->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.0f));
    ed.mark_changed_for_test("R519m unbound");
    r34_steps(ed, 3);
    const MeshCounts m0 = mesh_counts();
    const std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true);
    const MeshCounts d = mesh_counts() - m0;
    for (GameObject *o : {zero, bare}) {
      const DrawItem *it = r519m_find(items, o);
      CHECK(it && it->mesh && !it->mesh->indices.empty());
      if (!it) continue;
      CHECK(r519m_fresh(items, o, o->name.c_str()));
      const Mesh *em = o->evaluated_mesh();
      CHECK(em != nullptr);
      if (!em) continue;
      std::printf("    %s: %s\n", o->name.c_str(), it->skin ? "on the card, every vertex at rest" : "a plain item");
      if (it->skin) {
        const AABB at = it->skin_box;
        bool inside = at.valid();
        for (const Vec3 &p : em->positions) inside = inside && p.x >= at.min.x && p.y >= at.min.y && p.z >= at.min.z && p.x <= at.max.x && p.y <= at.max.y && p.z <= at.max.z;
        CHECK(inside);
        float wp = 0.0f, wd = 0.0f;
        CHECK(r519_card_data_matches(*em, false, wp, wd) && wp < 1e-6f);
      }
    }
    /* The empty mesh makes no draw item to pose (or, if it does, a plain one) and nothing breaks. */
    const DrawItem *e = r519m_find(items, empty);
    CHECK(!e || !e->skin || !e->mesh || e->mesh->positions.empty());
    CHECK(d.skinned == 0);
    r34_steps(ed, 2);
    ed.viewport_device_for_test(1);
    r34_steps(ed, 2);
  });

  test("a card view's items follow the drawn pose through a Skin turned off, the rest position, a re-bind and a Skin taken out and put back (round 519): never a stale pose, the same pose the same stamp, no stand-in left behind", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true);
    for (GameObject *o : {c.body, c.hair, c.glove}) CHECK(r519m_fresh(items, o, "at the start"));
    const uint64_t stamp = r519m_find(items, c.body) ? r519m_find(items, c.body)->skin_stamp : 0;
    const size_t stands = ed.skin_stands_for_test();
    CHECK(stamp != 0 && stands >= 3);
    auto again = [&](const char *why) {
      ed.mark_changed_for_test(why);
      r34_steps(ed, 2);
      items = ed.collect_items_card_for_test(false, true);
    };
    /* A Skin turned off: the mesh is plain, the others stay on the card. */
    c.body->get<SkinModifier>()->enabled = false;
    again("R519m skin off");
    CHECK(r519m_fresh(items, c.body, "Skin off") && r519m_find(items, c.body) && !r519m_find(items, c.body)->skin);
    CHECK(r519m_fresh(items, c.hair, "Skin off, hair") && r519m_find(items, c.hair)->skin);
    c.body->get<SkinModifier>()->enabled = true;
    again("R519m skin on");
    CHECK(r519m_fresh(items, c.body, "Skin on again") && r519m_find(items, c.body)->skin_stamp == stamp);
    /* The rest position switch: every skin plain, then back to the same pose. */
    c.rig->get<Armature>()->rest_position = true;
    again("R519m rest position on");
    for (GameObject *o : {c.body, c.hair, c.glove}) CHECK(r519m_fresh(items, o, "rest position") && !r519m_find(items, o)->skin);
    c.rig->get<Armature>()->rest_position = false;
    again("R519m rest position off");
    for (GameObject *o : {c.body, c.hair, c.glove}) CHECK(r519m_fresh(items, o, "rest position off"));
    CHECK(r519m_find(items, c.body)->skin_stamp == stamp);
    /* A re-bind (the weights changed): the stand-in is the same object, the pose is read afresh. */
    const RenderMesh *stand = r519m_find(items, c.body)->mesh;
    {
      Mesh &m = *mesh_make_mutable(c.body->mesh_filter()->mesh);
      for (VertexGroup &g : m.vertex_groups)
        for (size_t i = 0; i < g.weights.size(); i += 3) g.weights[i] = 0.5f;
      m.touch();
    }
    again("R519m re-bind");
    CHECK(r519m_fresh(items, c.body, "re-bound"));
    CHECK(r519m_find(items, c.body)->mesh != nullptr && stand != nullptr);
    CHECK(ed.skin_stands_for_test() == stands);  // (one stand-in an object: not one a bind)
    /* The Skin taken out and put back. */
    c.hair->remove_component(c.hair->get<SkinModifier>());
    again("R519m skin removed");
    CHECK(r519m_fresh(items, c.hair, "Skin removed") && !r519m_find(items, c.hair)->skin);
    c.hair->add<SkinModifier>()->object = "Rig";
    again("R519m skin added");
    CHECK(r519m_fresh(items, c.hair, "Skin added again") && r519m_find(items, c.hair)->skin);
    CHECK(ed.skin_stands_for_test() == stands);
  });

  test("a skinned mesh left on the CPU says why and draws right (round 519): a limit group, a modifier after the Skin, Edit Mode - and the others stay on the card", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    auto gather = [&] {
      ed.mark_changed_for_test("R519m fallback");
      r34_steps(ed, 2);
      return ed.collect_items_card_for_test(false, true);
    };
    c.body->get<SkinModifier>()->vertex_group = "Hip";
    std::vector<DrawItem> items = gather();
    const DrawItem *b = r519m_find(items, c.body);
    CHECK(b && !b->skin && b->skin_note && std::string(b->skin_note).find("vertex-group") != std::string::npos && !b->mesh->positions.empty());
    CHECK(r519m_fresh(items, c.hair, "limit group, hair") && r519m_find(items, c.hair)->skin);
    CHECK(ed.skin_reason_for_test().find("vertex-group") != std::string::npos);
    c.body->get<SkinModifier>()->vertex_group.clear();
    items = gather();
    CHECK(r519m_fresh(items, c.body, "limit group off") && r519m_find(items, c.body)->skin && !r519m_find(items, c.body)->skin_note);
    /* A modifier after the Skin. */
    c.glove->add<MirrorModifier>();
    items = gather();
    const DrawItem *g = r519m_find(items, c.glove);
    CHECK(g && !g->skin && g->skin_note && std::string(g->skin_note).find("modifier after") != std::string::npos);
    CHECK(g && g->mesh == &c.glove->evaluated_mesh()->render_mesh());  // (the CPU's gather hands the posed render mesh)
    CHECK(r519m_fresh(items, c.body, "modifier after, body") && r519m_find(items, c.body)->skin);
    c.glove->remove_component(c.glove->get<MirrorModifier>());
    items = gather();
    CHECK(r519m_fresh(items, c.glove, "modifier taken out") && r519m_find(items, c.glove)->skin);
    /* Edit Mode on one skinned mesh: it is the edit mesh (a plain item), the rest stay posed. */
    ed.command("select Body");
    ed.command("edit on");
    r34_steps(ed, 2);
    items = ed.collect_items_card_for_test(false, true);
    const DrawItem *eb = r519m_find(items, ed.scene().find_by_name("Body"));
    CHECK(eb && !eb->skin);
    CHECK(r519m_fresh(items, ed.scene().find_by_name("Hair"), "Edit Mode, hair") && r519m_find(items, ed.scene().find_by_name("Hair"))->skin);
    ed.command("edit off");
    r34_steps(ed, 2);
    items = ed.collect_items_card_for_test(false, true);
    CHECK(r519m_fresh(items, ed.scene().find_by_name("Body"), "Edit Mode left"));
    CHECK(r519m_find(items, ed.scene().find_by_name("Body")) && r519m_find(items, ed.scene().find_by_name("Body"))->skin);
  });

  test("two characters sharing one mesh asset each get their own pose (round 519): their own stand-in, palette stamp and bounds; posing one leaves the other's items as they were", [] {
    Editor ed;
    r34_open(ed, false);
    Scene &s = ed.scene();
    GameObject *tubes[2] = {nullptr, nullptr};
    std::vector<GameObject *> bones[2];
    std::vector<std::string> names;
    MeshPtr shared;
    for (int k = 0; k < 2; k++) {
      GameObject *rig = s.create(k ? "RigB" : "RigA");
      rig->set_local_position({(float)k * 6.0f, 0, 0});
      rig->add<Armature>();
      names.clear();
      r518_chain(s, rig, 4, 1.0f, bones[k], names);
      if (!shared) shared = r469_tube(0, 0, 4, 21, names, [](size_t gi, float y) { return std::max(0.0f, 1.0f - std::fabs(y - (float)gi) / 1.5f); }, true);
      tubes[k] = r469_skinned(s, k ? "TubeB" : "TubeA", nullptr, shared, k ? "RigB" : "RigA");
      tubes[k]->set_local_position({(float)k * 6.0f, 0, 0});
      tubes[k]->add<MeshRenderer>();
    }
    auto pose = [&](int k, float a) {
      for (size_t i = 1; i < bones[k].size(); i++) bones[k][i]->set_local_rotation(Quat::axis_angle({0, 0, 1}, a));
    };
    pose(0, 0.6f), pose(1, -0.9f);
    ed.mark_changed_for_test("R519m shared");
    r34_steps(ed, 3);
    const MeshCounts m0 = mesh_counts();
    std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true);
    const MeshCounts d = mesh_counts() - m0;
    const DrawItem *a = r519m_find(items, tubes[0]), *b = r519m_find(items, tubes[1]);
    CHECK(a && b && a->skin && b->skin);
    if (!a || !b || !a->skin || !b->skin) return;
    CHECK(a->skin != b->skin && a->skin_stamp != b->skin_stamp && a->mesh != b->mesh);  // (a stand-in an object, a palette a rig)
    CHECK(r519m_fresh(items, tubes[0], "TubeA") && r519m_fresh(items, tubes[1], "TubeB"));
    CHECK(d.skinned == 0);
    for (int k = 0; k < 2; k++) {
      const DrawItem *it = r519m_find(items, tubes[k]);
      bool inside = it->skin_box.valid();
      for (const Vec3 &p : tubes[k]->evaluated_mesh()->positions)
        inside = inside && p.x >= it->skin_box.min.x && p.y >= it->skin_box.min.y && p.z >= it->skin_box.min.z && p.x <= it->skin_box.max.x && p.y <= it->skin_box.max.y && p.z <= it->skin_box.max.z;
      CHECK(inside);
    }
    const uint64_t sa = a->skin_stamp, sb = b->skin_stamp;
    pose(1, 0.2f);
    ed.mark_changed_for_test("R519m shared, B posed");
    r34_steps(ed, 2);
    items = ed.collect_items_card_for_test(false, true);
    CHECK(r519m_find(items, tubes[0])->skin_stamp == sa && r519m_find(items, tubes[1])->skin_stamp != sb);
    CHECK(r519m_fresh(items, tubes[0], "A after B moved") && r519m_fresh(items, tubes[1], "B moved"));
    pose(1, 0.6f);  // (the same pose as A's: the same palette, not the same stand-in)
    ed.mark_changed_for_test("R519m shared, same pose");
    r34_steps(ed, 2);
    items = ed.collect_items_card_for_test(false, true);
    CHECK(r519m_find(items, tubes[0])->mesh != r519m_find(items, tubes[1])->mesh);
  });

  test("a card view's items are the drawn frame's pose through undo, redo, Play and leaving Play (round 519): never the pose before the step back", [] {
    Editor ed;
    const R469Char c0 = r519m_scene(ed);
    auto items_now = [&] { return ed.collect_items_card_for_test(false, true); };
    GameObject *sp = ed.scene().find_by_name("Spine");
    CHECK(sp != nullptr);
    if (!sp) return;
    ed.mark_changed_for_test("R519m pose A");
    ed.step_frame_headless();
    std::vector<DrawItem> items = items_now();
    const DrawItem *first = r519m_find(items, ed.scene().find_by_name("Body"));
    CHECK(first && first->skin);
    if (!first || !first->skin) return;
    const uint64_t stamp_a = first->skin_stamp;
    /* A second pose, its own undo step. */
    ed.scene().find_by_name("Spine")->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.7f));
    ed.mark_changed_for_test("R519m pose B");
    ed.step_frame_headless();
    items = items_now();
    const uint64_t stamp_b = r519m_find(items, ed.scene().find_by_name("Body"))->skin_stamp;
    CHECK(stamp_b != stamp_a && r519m_fresh(items, ed.scene().find_by_name("Body"), "pose B"));
    ed.command("undo");
    r34_steps(ed, 2);
    items = items_now();
    for (const char *n : {"Body", "Hair", "Glove"}) CHECK(r519m_fresh(items, ed.scene().find_by_name(n), "after undo"));
    const DrawItem *undone = r519m_find(items, ed.scene().find_by_name("Body"));
    std::printf("    stamps: A %llx, B %llx, after undo %llx\n", (unsigned long long)stamp_a, (unsigned long long)stamp_b, (unsigned long long)(undone ? undone->skin_stamp : 0));
    CHECK(undone && undone->skin_stamp == stamp_a);
    ed.command("redo");
    r34_steps(ed, 2);
    items = items_now();
    for (const char *n : {"Body", "Hair", "Glove"}) CHECK(r519m_fresh(items, ed.scene().find_by_name(n), "after redo"));
    const DrawItem *redone = r519m_find(items, ed.scene().find_by_name("Body"));
    CHECK(redone && redone->skin_stamp == stamp_b);
    /* Play with the spine turning: the items follow every frame; stopping brings the edit-time pose back. */
    ed.scene().find_by_name("Spine")->add<Rotator>()->degrees_per_second = {0, 0, 400};
    ed.mark_changed_for_test("R519m spinner");
    r34_steps(ed, 2);
    items = items_now();
    const uint64_t before_play = r519m_find(items, ed.scene().find_by_name("Body"))->skin_stamp;
    ed.command("play");
    std::set<uint64_t> stamps;
    bool all_fresh = true;
    for (int i = 0; i < 60 && stamps.size() < 4; i++) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
      r34_steps(ed, 1);
      const std::vector<DrawItem> g = ed.collect_items_card_for_test(true, true);
      GameObject *body = ed.scene().find_by_name("Body");
      const DrawItem *it = r519m_find(g, body);
      if (!it || !it->skin) continue;
      all_fresh = all_fresh && r519m_fresh(g, body, "in Play");
      stamps.insert(it->skin_stamp);
    }
    std::printf("    in Play: %zu different poses seen, every one the frame's own: %d\n", stamps.size(), (int)all_fresh);
    CHECK(all_fresh && stamps.size() >= 2);
    ed.command("stop");
    r34_steps(ed, 3);
    items = items_now();
    CHECK(r519m_fresh(items, ed.scene().find_by_name("Body"), "after Play"));
    CHECK(r519m_find(items, ed.scene().find_by_name("Body")) && r519m_find(items, ed.scene().find_by_name("Body"))->skin_stamp == before_play);
    (void)c0;
  });

  test("an Outline on a posed skin (round 519, round 521): a card-style gather over several poses skins nothing on the CPU, builds the rest's shell once (not a new pose: round 521 skins it) and keeps it for the same pose, and the shell follows the posed positions", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    Outline *ol = c.body->add<Outline>();
    ol->thickness = 0.02f;
    ol->world_space = false;
    ed.mark_changed_for_test("R519m outline");
    r34_steps(ed, 2);
    std::vector<Vec3> prev;
    for (int pose = 0; pose < 4; pose++) {
      c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.3f + 0.5f * (float)pose));
      ed.mark_changed_for_test("R519m outline pose");
      r34_steps(ed, 2);
      const MeshCounts m0 = mesh_counts();
      const PoseCounts p0 = pose_counts_this_thread();
      std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true);
      const DrawItem *it = r519m_find(items, c.body);
      CHECK(it && it->skin);
      if (!it || !it->skin) return;
      /* (slot 2: the views' own frames fill slots 0 and 1 and would have built this pose's shell before it is counted) */
      const Mesh *shell = ol->shell(*it->skin, 1.0f, 2, 1.0f);
      CHECK(shell != nullptr);
      if (!shell) return;
      const PoseCounts built = pose_counts_this_thread() - p0;
      /* The same pose again, gathered again: the same shell, nothing built. */
      items = ed.collect_items_card_for_test(false, true);
      it = r519m_find(items, c.body);
      CHECK(it && it->skin && ol->shell(*it->skin, 1.0f, 2, 1.0f) == shell);
      const PoseCounts again = pose_counts_this_thread() - p0;
      const MeshCounts d = mesh_counts() - m0;
      const std::vector<Vec3> &posed = it->skin->positions;
      CHECK(shell->positions.size() == posed.size());
      float worst = 0.0f, moved = 0.0f;
      for (size_t i = 0; i < posed.size() && i < shell->positions.size(); i++) worst = std::max(worst, length(shell->positions[i] - posed[i]));
      for (size_t i = 0; i < posed.size() && i < prev.size(); i++) moved = std::max(moved, length(posed[i] - prev[i]));
      std::printf("    pose %d: %llu shell built, %llu after the repeat, %llu render meshes skinned; shell %.4f off the posed mesh (the pose moved %.3f since the last)\n", pose,
                  (unsigned long long)built.outline_shells, (unsigned long long)again.outline_shells, (unsigned long long)d.skinned, worst, moved);
      /* (Round 521: the shell is the rest's, skinned - built for the first pose, not for the ones after it; round 519 built one a pose.) */
      CHECK(built.outline_shells == (pose == 0 ? 1u : 0u) && again.outline_shells == built.outline_shells);
      CHECK(d.skinned == 0);
      CHECK(worst <= 0.0201f);                    // (the shell is the posed mesh pushed out by the thickness, not an old pose)
      CHECK(pose == 0 || moved > 0.1f);           // (and the poses really differ)
      prev = posed;
    }
  });

  /* ---- review 519's fixes (M1-M4): the stand-ins by rest, a re-bind with the same rest, a rest that moves, the dual quaternion bound ---- */

  test("a re-bind with the same rest makes the card-skin item's weights and bounds again (round 519, M1): Max Influences 4 to 1 and a bone's Deform off - the box is the new binding's, one stand-in an object", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    auto gather = [&](const char *why) {
      ed.mark_changed_for_test(why);
      r34_steps(ed, 2);
      return ed.collect_items_card_for_test(false, true);
    };
    /* The box a stand-in made now from this pose's binding has (made here from scratch, as the stand-in's own is). */
    auto expected_box = [](const Mesh &em) {
      const SkinPose &sp = *em.skin_pose;
      const RenderMesh &r = sp.rest->render_mesh(false);
      std::vector<uint32_t> table;
      skin_render_vertex_table(*sp.rest, r, table);
      gpu::SkinWeights w;
      CHECK(skin_card_weights(sp, table, false, w, nullptr));
      SkinBoneBoxes boxes;
      skin_bone_boxes(sp, r.positions, w, boxes);
      return skin_posed_bounds(sp, boxes, &em);
    };
    auto same_box = [](const AABB &a, const AABB &b) {
      const float tol = 1e-4f * std::max(1.0f, length(b.max - b.min));
      return a.valid() && b.valid() && length(a.min - b.min) <= tol && length(a.max - b.max) <= tol;
    };
    std::vector<DrawItem> items = gather("R519m M1 start");
    const DrawItem *b0 = r519m_find(items, c.body);
    CHECK(b0 && b0->skin);
    if (!b0 || !b0->skin) return;
    const RenderMesh *stand = b0->mesh;
    const size_t objects = ed.skin_stands_for_test();
    CHECK(same_box(b0->skin_box, expected_box(*c.body->evaluated_mesh())));
    const AABB before = b0->skin_box;
    c.body->get<SkinModifier>()->max_influences = 1;
    items = gather("R519m M1 influences");
    const DrawItem *b1 = r519m_find(items, c.body);
    CHECK(r519m_fresh(items, c.body, "Max Influences 1") && b1 && b1->skin);
    if (!b1 || !b1->skin) return;
    const AABB after = b1->skin_box;
    const bool matches = same_box(after, expected_box(*c.body->evaluated_mesh()));
    std::printf("    Max Influences 4 -> 1: box diagonal %.4f -> %.4f, equal to a fresh one's: %d; stand-in kept: %d, objects with stand-ins %zu -> %zu\n", length(before.max - before.min),
                length(after.max - after.min), (int)matches, (int)(b1->mesh == stand), objects, ed.skin_stands_for_test());
    CHECK(matches);
    CHECK(b1->mesh == stand && ed.skin_stands_for_test() == objects);  // (one stand-in an object, made again in place)
    c.hip->get<Bone>()->deform = false;
    items = gather("R519m M1 deform off");
    const DrawItem *b2 = r519m_find(items, c.body);
    CHECK(r519m_fresh(items, c.body, "Bone Deform off") && b2 && b2->skin);
    if (b2 && b2->skin) {
      CHECK(same_box(b2->skin_box, expected_box(*c.body->evaluated_mesh())));
      CHECK(b2->mesh == stand && ed.skin_stands_for_test() == objects);
    }
    c.hip->get<Bone>()->deform = true;
    c.body->get<SkinModifier>()->max_influences = 4;
    items = gather("R519m M1 back");
    const DrawItem *b3 = r519m_find(items, c.body);
    CHECK(b3 && b3->skin && same_box(b3->skin_box, expected_box(*c.body->evaluated_mesh())) && same_box(b3->skin_box, before));
  });

  test("a modifier before the Skin gives the Scene and Game views each their own stand-in, kept across alternating gathers; without one they share (round 519, M2)", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    /* A Smooth before the Skin that renders (Game view) don't see: the rest differs by view. */
    Scene &s = ed.scene();
    GameObject *sm = s.create("Smoothed", c.chr);
    sm->add<MeshFilter>()->mesh = r469_tube(0.0f, 0.0f, 2.0f, 21, {"Hip", "Spine"}, [](size_t gi, float y) {
      const float t = std::max(0.0f, std::min(1.0f, (y - 0.9f) / 0.2f));
      return gi == 0 ? 1.0f - t : t;
    }, true);
    sm->add<MeshRenderer>();
    SmoothModifier *smooth = sm->add<SmoothModifier>();
    smooth->show_in_render = false;
    smooth->factor = 0.5f;
    smooth->iterations = 8;
    sm->add<SkinModifier>()->object = "Rig";
    auto gather = [&](bool game) {
      ed.mark_changed_for_test("R519m M2");
      r34_steps(ed, 1);
      return ed.collect_items_card_for_test(game, true);
    };
    std::vector<DrawItem> sc = gather(false), gm = gather(true);
    const DrawItem *s0 = r519m_find(sc, sm), *g0 = r519m_find(gm, sm);
    CHECK(s0 && g0 && s0->skin && g0->skin);
    if (!s0 || !g0 || !s0->skin || !g0->skin) return;
    const RenderMesh *scene_stand = s0->mesh, *game_stand = g0->mesh;
    CHECK(scene_stand != game_stand);
    const std::vector<Vec3> scene_pos = scene_stand->positions, game_pos = game_stand->positions;
    float apart = 0.0f;
    for (size_t i = 0; i < scene_pos.size() && i < game_pos.size(); i++) apart = std::max(apart, length(scene_pos[i] - game_pos[i]));
    std::printf("    the Scene view's rest and the Game view's differ by up to %.4f\n", apart);
    CHECK(scene_pos.size() == game_pos.size() && apart > 1e-3f);
    /* Alternating over frames of the same pose: nobody is rebuilt, each view keeps its own. */
    bool kept = true;
    for (int i = 0; i < 6; i++) {
      sc = gather(false);
      gm = gather(true);
      const DrawItem *a = r519m_find(sc, sm), *b = r519m_find(gm, sm);
      kept = kept && a && b && a->skin && b->skin && a->mesh == scene_stand && b->mesh == game_stand && a->mesh->positions == scene_pos && b->mesh->positions == game_pos;
    }
    CHECK(kept);
    /* A pose change: still the same two stand-ins (their contents are the rests, which a pose doesn't touch). */
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.4f));
    sc = gather(false);
    gm = gather(true);
    CHECK(r519m_find(sc, sm)->mesh == scene_stand && r519m_find(gm, sm)->mesh == game_stand);
    CHECK(r519m_find(sc, sm)->skin_stamp == r519m_find(gm, sm)->skin_stamp);  // (the same pose: one palette)
    /* Without a modifier before the Skin the two views share one stand-in. */
    const DrawItem *bs = r519m_find(sc, c.body), *bg = r519m_find(gm, c.body);
    CHECK(bs && bg && bs->skin && bg->skin && bs->mesh == bg->mesh);
  });

  test("a rest that moves - a shape key animated under the Skin - is posed on the CPU with its reason, and returns to the card after it holds still 3 gathers, its stand-in the moved rest (round 519, M3; since round 521 the card takes ranges, so this is the path for a card that refuses them)", [] {
    Editor ed;
    ed.skin_ranges_off_for_test(true);  // (round 521: the card takes a moved rest in ranges; this is round 519's fallback, for a card that says no)
    const R469Char c = r519m_scene(ed);
    {
      Mesh &m = *mesh_make_mutable(c.body->mesh_filter()->mesh);
      std::vector<Vec3> d(m.vert_count());
      for (size_t i = 0; i < d.size(); i++) d[i] = Vec3(0.15f * std::sin((float)i), 0.0f, 0.1f);
      m.shape_keys.push_back(ShapeKey{"Bulge", d});
      m.touch();
    }
    c.body->get<MeshRenderer>()->shape_weights = {{"Bulge", 0.0f}};
    auto gather = [&](const char *why) {
      ed.mark_changed_for_test(why);
      r34_steps(ed, 1);
      return ed.collect_items_card_for_test(false, true);
    };
    std::vector<DrawItem> items = gather("R519m M3 start");
    for (int i = 0; i < 8 && !(r519m_find(items, c.body) && r519m_find(items, c.body)->skin); i++) items = gather("R519m M3 settle");  // (adding the key moved the rest once: back on the card after it holds)
    const DrawItem *b = r519m_find(items, c.body);
    CHECK(b && b->skin);
    if (!b || !b->skin) return;
    const std::vector<Vec3> rest_before = b->mesh->positions;
    /* The weight animates: every gather has a rest the card doesn't hold. */
    size_t on_cpu = 0, reasons = 0;
    for (int i = 0; i < 4; i++) {
      c.body->get<MeshRenderer>()->shape_weights = {{"Bulge", 0.2f + 0.2f * (float)i}};
      items = gather("R519m M3 animate");
      b = r519m_find(items, c.body);
      if (b && b->skin && b->skin->skin_pose) std::printf("    animated gather %d: stand-in %p, rest %p, binding %p\n", i, (const void *)b->mesh, (const void *)b->skin->skin_pose->rest.get(), (const void *)b->skin->skin_pose->binding.get());
      on_cpu += b && !b->skin;
      reasons += b && b->skin_note && std::string(b->skin_note).find("shape keys") != std::string::npos;
      CHECK(b && b->mesh && !b->mesh->positions.empty());
    }
    std::printf("    4 animated gathers: %zu on the CPU, %zu with the shape-key reason\n", on_cpu, reasons);
    CHECK(on_cpu == 4 && reasons == 4);
    CHECK(ed.skin_reason_for_test().find("shape keys") != std::string::npos);
    /* Held still: the CPU for 3 gathers in all (the changing one and two more), the card on the next. */
    int cpu_gathers = 1;  // (the last animated one)
    bool back = false;
    for (int i = 0; i < 6 && !back; i++) {
      items = gather("R519m M3 still");
      b = r519m_find(items, c.body);
      if (b && b->skin) back = true;
      else cpu_gathers++;
    }
    std::printf("    held still: %d gathers on the CPU, then %s\n", cpu_gathers, back ? "back on the card" : "still on the CPU");
    CHECK(back && cpu_gathers == 3);
    b = r519m_find(items, c.body);
    if (!b || !b->skin) return;
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose && r519m_fresh(items, c.body, "shape key held"));
    if (em && em->skin_pose) CHECK(b->mesh->positions == em->skin_pose->rest->render_mesh(false).positions);  // (the moved rest)
    CHECK(b->mesh->positions != rest_before);
  });

  test("the dual quaternion bound holds a three-bone blend that swings about a far pivot (round 519, M4); the old pad alone is only reported; a blend that comes out degenerate stays at rest, inside the box", [] {
    auto build = [](Scene &s, bool degenerate, GameObject **tube_out) {
      GameObject *rig = s.create("Rig");
      rig->add<Armature>()->deform = 1;
      r469_bone(s, "A", rig, {0, 0, 0});
      r469_bone(s, "B", rig, {1.0f, 0, 0});
      r469_bone(s, "C", rig, {1.0f, 0, 0});
      const float wa = degenerate ? 4.4e-8f : 0.01f, wbc = degenerate ? 0.5f : 0.495f;
      MeshPtr m = r469_tube(0, 0, 1, 8, {"A", "B", "C"}, [=](size_t gi, float) { return gi == 0 ? wa : wbc; }, true);
      GameObject *tube = r469_skinned(s, "T", nullptr, m, "Rig");
      tube->get<SkinModifier>()->max_influences = 4;
      const float tilt = 0.05f;
      const Vec3 axis = degenerate ? Vec3(1, 0, 0) : normalize(Vec3(std::sin(tilt), 0.0f, std::cos(tilt)));
      const float angle = degenerate ? kPi : 179.0f * kDeg2Rad;
      s.find_by_name("B")->set_local_rotation(Quat::axis_angle(axis, angle));
      const Vec3 axis_c = degenerate ? axis : normalize(Vec3(-std::sin(tilt), 0.0f, std::cos(tilt)));  // (tilted the other way: the two turns no longer cancel exactly)
      s.find_by_name("C")->set_local_rotation(Quat::axis_angle(axis_c, -angle));
      *tube_out = tube;
    };
    for (int degenerate = 0; degenerate < 2; degenerate++) {
      Scene s;
      GameObject *tube = nullptr;
      build(s, degenerate != 0, &tube);
      const Mesh *em = tube->evaluated_mesh();
      CHECK(em && em->skin_pose);
      if (!em || !em->skin_pose) continue;
      const SkinPose &sp = *em->skin_pose;
      const RenderMesh &r = sp.rest->render_mesh();
      std::vector<uint32_t> table;
      skin_render_vertex_table(*sp.rest, r, table);
      gpu::SkinWeights w;
      CHECK(skin_card_weights(sp, table, false, w, nullptr));
      SkinBoneBoxes boxes;
      skin_bone_boxes(sp, r.positions, w, boxes);
      RenderMesh ref;
      skin_render_vertices(sp, r, table, ref);
      auto contains = [&](const AABB &bound, const std::vector<Vec3> &pts, float &worst) {
        worst = 0.0f;
        size_t out = 0;
        for (const Vec3 &p : pts) {
          if (!(finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z))) continue;
          const Vec3 lo = bound.min - p, hi = p - bound.max;
          const float o = std::max({lo.x, lo.y, lo.z, hi.x, hi.y, hi.z});
          if (!(o <= 0.0f)) out++, worst = std::max(worst, o);
        }
        return out == 0 && bound.valid();
      };
      float worst = 0.0f, worst_old = 0.0f;
      size_t moved = 0;
      for (size_t i = 0; i < ref.positions.size(); i++) moved += length(ref.positions[i] - r.positions[i]) > 1e-4f;
      std::printf("    %s blend: %zu of %zu vertices moved from the rest, %s\n", degenerate ? "degenerate" : "three-bone", moved, ref.positions.size(),
                  degenerate ? (moved == 0 ? "all at rest (the blend was degenerate)" : "the blend did NOT come out degenerate (the scenario missed)") : "");
      if (!degenerate) CHECK(moved > 0);  // (the scenario must really move vertices, or it tests nothing)
      const AABB with_mesh = skin_posed_bounds(sp, boxes, em);
      CHECK(contains(with_mesh, ref.positions, worst));
      const AABB old_pad = skin_posed_bounds(sp, boxes, nullptr);
      const bool old_ok = contains(old_pad, ref.positions, worst_old);
      std::printf("    %s: with the posed mesh: holds (worst %.3g); without it: %s (worst %.3g)\n", degenerate ? "degenerate" : "three-bone", worst, old_ok ? "holds" : "does not hold", worst_old);
      if (degenerate) CHECK(contains(old_pad, ref.positions, worst_old));  // (bound_rest: the degenerate vertices sit at rest, inside)
    }
  });
}

/* ---------------------------------------------------------------- round 520 (task 0503): what a posed frame asks the posed
 * render mesh for - picking, snapping, colliders, exports, renders and bakes see the posed shape from the evaluated mesh,
 * a posed frame on the card builds none, and Sculpt / Weight Paint keep a skinned mesh on the CPU path. */
/* A character whose Arm bone is lifted by 2 m: its glove (a tube 0.4 m tall, x 0.4..0.8) is at y 2.8..3.2 and was at 0.8..1.2. */
static R469Char r520_scene(Editor &ed, bool draw = true) {
  r34_open(ed, false);
  ed.command("select Cube");  // (the sample scene's cube must not stand in a ray's way)
  ed.command("delete");
  const R469Char c = r469_build(ed.scene(), true);
  if (draw)
    for (GameObject *o : {c.body, c.hair, c.glove}) o->add<MeshRenderer>();
  c.arm->set_local_position({0.5f, 2.0f, 0.0f});
  ed.command("camera 0 2 9 0 2 0");
  ed.mark_changed_for_test("R520 setup");
  r34_steps(ed, 4);
  for (int i = 0; i < 400 && ed.scene_camera_for_test().animating; i++) r34_steps(ed, 1);  // (the camera's glide: a click projects with the camera that is drawn)
  r34_steps(ed, 2);
  return c;
}

static void tests_round520() {
  test("a click on a posed character's raised arm picks it, a click where the arm was at rest does not (round 520)", [] {
    Editor ed;
    const R469Char c = r520_scene(ed);
    const Mesh *em = c.glove->evaluated_mesh();
    CHECK(em && em->skin_pose && em->bounds().max.y > 3.1f);
    int x = 0, y = 0;
    CHECK(ed.project_to_window({0.75f, 2.9f, 0.13f}, x, y));
    r34_click(ed, x, y);
    r34_steps(ed, 1);
    CHECK(ed.active_object_for_test() == c.glove);
    CHECK(ed.project_to_window({0.75f, 0.9f, 0.13f}, x, y));
    r34_click(ed, x, y);
    r34_steps(ed, 1);
    CHECK(ed.active_object_for_test() != c.glove);
  });

  test("a ray and a surface snap land on a posed character's raised arm and miss where it was, with no render mesh posed for them (round 520)", [] {
    Editor ed;
    const R469Char c = r520_scene(ed);
    (void)c;
    Vec3 hit, n;
    const Ray up{{0.6f, 3.0f, 6.0f}, {0, 0, -1}}, rest{{0.6f, 1.0f, 6.0f}, {0, 0, -1}};
    const MeshCounts m0 = mesh_counts();
    CHECK(ed.raycast_scene_for_test(up, hit));
    CHECK_NEAR(hit.z, 0.2f, 0.03f);
    CHECK_NEAR(hit.y, 3.0f, 0.01f);
    CHECK(ed.raycast_surface_for_test(up, hit, n));
    CHECK(hit.z > 0.15f && hit.z < 0.25f && dot(n, Vec3(0, 0, 1)) > 0.5f);  // (the side facing the ray)
    CHECK(!ed.raycast_scene_for_test(rest, hit));
    CHECK(!ed.raycast_surface_for_test(rest, hit, n));
    const MeshCounts d = mesh_counts() - m0;
    std::printf("    four rays on a posed character: %llu render meshes skinned\n", (unsigned long long)d.skinned);
    CHECK(d.skinned == 0);
    /* The mesh helper itself: a posed skin's triangles are its own positions', a plain mesh's its render mesh's. */
    const Mesh *em = c.glove->evaluated_mesh();
    if (!em) return;
    const MeshTris posed = mesh_tris(*em);
    CHECK(posed.rm == nullptr && posed.count() == em->tessellation().size() / 4 && posed.count() > 0);
    const MeshPtr cube = primitives::cube();
    const MeshTris plain = mesh_tris(*cube);
    CHECK(plain.rm == &cube->render_mesh() && plain.count() == cube->render_mesh().tri_count());
    CHECK(render_bounds(*em).max.y == em->bounds().max.y && render_bounds(*cube).max.y == cube->render_mesh().bounds.max.y);
  });

  test("a mesh collider of a posed character is the posed shape at the physics step (round 520): a box dropped onto a raised platform rests on it, not where the platform was", [] {
    if (!physics_jolt_available()) return;
    Scene s;
    const R469Char c = r469_build(s, true);
    /* A closed 1 m cube on the Arm bone, over where the glove is: the only mesh with a renderer, so the only collider (the open
     * tubes of the character are no surface a box rests on). It spans y 0.5 .. 1.5 at rest and 2.5 .. 3.5 with the arm lifted. */
    MeshPtr slab = primitives::cube();
    for (Vec3 &p : slab->positions) p = p + Vec3(0.6f, 1.0f, 0.0f);
    slab->vertex_groups.push_back(VertexGroup{"Arm", std::vector<float>(slab->vert_count(), 1.0f)});
    slab->touch();
    GameObject *plat = r469_skinned(s, "Platform", nullptr, slab, "Rig");
    plat->add<MeshRenderer>();
    plat->add<ColliderComponent>()->shape = 4;
    c.arm->set_local_position({0.5f, 2.0f, 0.0f});
    GameObject *box = s.create("Box");
    box->add<MeshFilter>()->mesh = primitives::cube();
    box->add<MeshRenderer>();
    box->add<ColliderComponent>();
    box->add<Rigidbody>()->bounciness = 0.0f;
    box->set_local_position({0.6f, 6.0f, 0.0f});
    const MeshCounts m0 = mesh_counts();
    PlayContext ctx;
    s.start(ctx);
    CHECK(s.physics != nullptr);
    ctx.dt = 1.0f / 60.0f;
    for (int i = 0; i < 300; i++) s.update(ctx);
    const MeshCounts d = mesh_counts() - m0;
    std::printf("    the box rests at y = %.3f (the raised platform's top 3.5 + 0.5; at rest it would be 2.0); %llu render meshes skinned\n", box->world_position().y, (unsigned long long)d.skinned);
    CHECK_NEAR(box->world_position().y, 4.0f, 0.08f);
    CHECK(d.skinned == 0);
  });

  test("a posed export writes the posed positions (round 520): OBJ and PLY of a posed character's evaluated mesh, read back", [] {
    Scene s;
    const R469Char c = r469_build(s, true);
    c.arm->set_local_position({0.5f, 2.0f, 0.0f});
    const std::shared_ptr<const Mesh> em = c.glove->evaluated_mesh_shared(0);
    CHECK(em && em->skin_pose);
    if (!em) return;
    const MeshCounts m0 = mesh_counts();
    for (int f : {(int)ExportFormat::OBJ, (int)ExportFormat::PLY}) {
      ExportItem it;
      it.name = "Glove", it.mesh = em.get(), it.world = Mat4::identity();
      const std::string path = fs::join(test_dir(), f == (int)ExportFormat::OBJ ? "r520posed.obj" : "r520posed.ply");
      std::string err;
      CHECK(export_file(path, {it}, export_defaults(f), &err));
      ImportResult r;
      CHECK(import_model(path, r) && !r.nodes.empty() && r.nodes[0].mesh);
      if (!r.nodes.empty() && r.nodes[0].mesh) {
        float lo = 1e30f, hi = -1e30f;
        for (const Vec3 &p : r.nodes[0].mesh->positions) lo = std::min(lo, p.y), hi = std::max(hi, p.y);
        std::printf("    %s: y from %.3f to %.3f (posed 2.8 .. 3.2)\n", f == (int)ExportFormat::OBJ ? "OBJ" : "PLY", lo, hi);
        CHECK_NEAR(lo, 2.8f, 0.01f);
        CHECK_NEAR(hi, 3.2f, 0.01f);
      }
      fs::remove_file(path);
    }
    CHECK((mesh_counts() - m0).skinned == 0);  // (an export reads the positions, not a posed render mesh)
  });

  test("a render gather and the CPU path tracer see the posed shape, and each asked twice in one pose builds the posed render mesh once (round 520)", [] {
    Editor ed;
    const R469Char c = r520_scene(ed);
    const Mesh *em = c.glove->evaluated_mesh();
    CHECK(em && em->skin_pose);
    if (!em) return;
    const MeshCounts m0 = mesh_counts();
    const RenderMesh &a = em->render_mesh();
    const RenderMesh &b = em->render_mesh();
    const MeshCounts d = mesh_counts() - m0;
    CHECK(&a == &b && d.skinned <= 1);  // (one kernel run: a frame's drawing may have asked already - never twice)
    CHECK(a.bounds.max.y > 3.1f && a.bounds.min.y > 2.7f);
    /* F12's gather (the Game view's items): the posed render mesh, the one already made - no second run. */
    const MeshCounts m1 = mesh_counts();
    const std::vector<DrawItem> items = ed.collect_items_for_test(true, Mat4::identity(), Mat4::identity(), Vec3(0.0f));
    const DrawItem *glove = nullptr;
    for (const DrawItem &it : items)
      if (it.id == (uint32_t)c.glove->id && !it.always_cull) glove = &it;
    CHECK(glove && glove->mesh && glove->mesh->bounds.max.y > 3.1f && !glove->skin);
    std::printf("    the render gather after two asks: %llu more render meshes skinned\n", (unsigned long long)(mesh_counts() - m1).skinned);
    CHECK((mesh_counts() - m1).skinned == 0);
    /* The CPU path tracer: a dark glove in a white furnace shows where the camera looks at it, and not where it was. */
    auto look = [&](Vec3 target) {
      auto mats = std::vector<MaterialPtr>{make_material("Dark", {0.0f, 0.0f, 0.0f})};
      mats[0]->specular = 0.0f;
      Environment env;
      env.mode = Environment::Color;
      env.color = {0.5f, 0.5f, 0.5f};
      PathTracer pt;
      pt.build({{&em->render_mesh_tangents(), Mat4::identity(), &mats}}, {}, env);
      PTSettings st;
      st.denoise = false;
      pt.set_settings(st);
      pt.set_camera(Mat4::look_at(target + Vec3(0, 0, 4), target, {0, 1, 0}), Mat4::perspective(30 * kDeg2Rad, 1, 0.1f, 20), 16, 16);
      pt.render(1e9, 8);
      const std::vector<float> rgb = pt.linear_rgb(false);
      return std::make_pair(rgb[(8 * 16 + 8) * 3 + 1], rgb[1]);
    };
    const auto raised = look({0.6f, 3.0f, 0.0f}), was = look({0.6f, 1.0f, 0.0f});
    std::printf("    path tracer: centre %.3f / background %.3f at the raised arm; centre %.3f where it was\n", raised.first, raised.second, was.first);
    CHECK(raised.first < 0.2f && raised.second > 0.4f);
    CHECK(was.first > 0.4f);
  });

  test("a posed frame builds no render mesh for Solid shading and Display As Bounds on the card's gather (round 520), and Solid on the CPU draws the same picture", [] {
    Editor ed;
    const R469Char c = r520_scene(ed);
    ed.command("shading solid");
    ed.mark_changed_for_test("R520 solid");
    r34_steps(ed, 2);
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose);
    if (!em) return;
    const MeshCounts m0 = mesh_counts();
    const std::vector<DrawItem> items = ed.solid_items_card_for_test();
    const MeshCounts d = mesh_counts() - m0;
    size_t on_card = 0;
    for (GameObject *o : {c.body, c.hair, c.glove})
      for (const DrawItem &it : items)
        if (it.id == (uint32_t)o->id) on_card += it.skin == o->evaluated_mesh() && it.mesh && it.mesh != &o->evaluated_mesh()->render_mesh();
    std::printf("    Solid's items as a card view gathers them: %zu of 3 on the card, %llu render meshes skinned\n", on_card, (unsigned long long)d.skinned);
    CHECK(on_card == 3 && d.skinned == 0);
    /* The CPU draws the posed render meshes: with card-skin items made (the hook) and turned back, the same picture as without. */
    ed.command("camera 0 2 9 0 2 0");
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.4f));
    ed.mark_changed_for_test("R520 solid A");
    r34_steps(ed, 4);
    const std::vector<uint32_t> a = r34_crop(ed, ed.scene_view_rect());
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.5f));
    ed.mark_changed_for_test("R520 solid B");
    r34_steps(ed, 4);
    const std::vector<uint32_t> b = r34_crop(ed, ed.scene_view_rect());
    ed.skin_items_for_test(true);
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.4f));
    ed.mark_changed_for_test("R520 solid A again");
    r34_steps(ed, 4);
    const std::vector<uint32_t> again = r34_crop(ed, ed.scene_view_rect());
    ed.skin_items_for_test(false);
    size_t differ = a.size() == again.size() ? 0 : a.size(), moved = 0;
    for (size_t i = 0; i < a.size() && i < again.size(); i++) differ += a[i] != again[i];
    for (size_t i = 0; i < a.size() && i < b.size(); i++) moved += a[i] != b[i];
    std::printf("    Solid on the CPU with card-skin items made: %zu of %zu pixels differ (the pose itself moves %zu)\n", differ, a.size(), moved);
    CHECK(!a.empty() && moved > 200 && differ == 0);
    /* Display As Bounds: drawn as a box from the positions' box - frames of it pose nothing. */
    for (GameObject *o : {c.body, c.hair, c.glove}) o->get<MeshRenderer>()->display_as = 2;
    ed.mark_changed_for_test("R520 bounds");
    r34_steps(ed, 2);
    const MeshCounts m1 = mesh_counts();
    for (int i = 0; i < 4; i++) {
      c.arm->set_local_position({0.5f, 2.0f + 0.1f * (float)i, 0.0f});
      ed.mark_changed_for_test("R520 bounds frame");
      r34_steps(ed, 2);
    }
    const MeshCounts d2 = mesh_counts() - m1;
    std::printf("    four posed frames as bounds: %llu render meshes skinned\n", (unsigned long long)d2.skinned);
    CHECK(d2.skinned == 0);
  });

  test("Sculpt and Weight Paint on a skinned mesh get no pose (round 520): it is built whole as before round 518, the others keep theirs, the card's gather lists it as left on the CPU", [] {
    Editor ed;
    const R469Char c = r520_scene(ed);
    CHECK(c.body->evaluated_mesh() && c.body->evaluated_mesh()->skin_pose);
    for (int mode = 0; mode < 2; mode++) {
      ed.command("select Body");
      ed.command(mode == 0 ? "sculpt on" : "weightpaint on");
      CHECK(mode == 0 ? ed.sculpt_for_test() : ed.weight_paint_for_test());
      r34_steps(ed, 2);
      const Mesh *em = c.body->evaluated_mesh();
      CHECK(em && !em->skin_pose);
      CHECK(c.hair->evaluated_mesh() && c.hair->evaluated_mesh()->skin_pose && c.glove->evaluated_mesh()->skin_pose);  // (only the held object)
      /* Its positions are still the pose (the deform is every frame's): the glove-less body tube is where the bones put it. */
      const std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true);
      const DrawItem *body = nullptr, *hair = nullptr;
      for (const DrawItem &it : items) {
        if (it.id == (uint32_t)c.body->id && !it.always_cull) body = &it;
        if (it.id == (uint32_t)c.hair->id && !it.always_cull) hair = &it;
      }
      CHECK(body && !body->skin && body->skin_note && std::string(body->skin_note).find("Sculpt or Weight Paint") != std::string::npos);
      CHECK(hair && hair->skin);
      std::printf("    %s: body without a pose, listed '%s'\n", mode == 0 ? "Sculpt" : "Weight Paint", body && body->skin_note ? body->skin_note : "");
      ed.command(mode == 0 ? "sculpt off" : "weightpaint off");
      r34_steps(ed, 2);
      CHECK(c.body->evaluated_mesh() && c.body->evaluated_mesh()->skin_pose);  // (the pose is back with the mode gone)
    }
  });

  test("Texture Bake of a posed skin keeps the views' triangulation and tangent frame (round 520): a bent tube and a cube on a bone, lined up, flat faces bake a flat normal map", [] {
    for (int variant = 0; variant < 2; variant++) {
      Scene s;
      GameObject *tube = nullptr;
      if (variant == 0) {
        const R469Char c = r469_build(s, true);
        c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.7f));
        tube = c.body;
      }
      else {
        GameObject *rig = s.create("Rig");
        rig->add<Armature>();
        GameObject *bone = r469_bone(s, "B", rig, {0, 0, 0});
        MeshPtr cube = primitives::cube();
        VertexGroup g{"B", std::vector<float>(cube->vert_count(), 1.0f)};
        cube->vertex_groups.push_back(g);
        cube->touch();
        tube = r469_skinned(s, "Cube", nullptr, cube, "Rig");
        bone->set_local_rotation(Quat::axis_angle({0, 1, 0}, 0.9f));
      }
      const Mesh *em = tube->evaluated_mesh();
      CHECK(em && em->skin_pose);
      if (!em) continue;
      std::vector<MaterialPtr> mats{make_material("M", {0.8f, 0.8f, 0.8f})};
      TextureBakeSettings st;
      st.size = 64, st.samples = 1;
      const TextureBakeResult r = bake_textures(*em, tube->world_matrix(), mats, st);
      size_t covered = 0, flat = 0;
      for (size_t i = 0; i < r.normal.size(); i++) {
        if (!r.covered[i]) continue;
        covered++;
        const uint32_t p = r.normal[i];
        const int dr = std::abs((int)((p >> 16) & 255) - 128), dg = std::abs((int)((p >> 8) & 255) - 128), db = std::abs((int)(p & 255) - 255);
        if (variant == 1) flat += dr <= 4 && dg <= 4 && db <= 4;
      }
      std::printf("    %s: lined up %d, %zu texels covered, %zu flat\n", variant == 0 ? "a bent tube" : "a cube on a bone", (int)r.lined_up, covered, flat);
      CHECK(r.lined_up && covered > 100);
      if (variant == 1) CHECK(flat * 100 >= covered * 98);  // (a flat face's normal in its own tangent frame is straight out)
    }
  });

  test("a kept Solid list is made again when its stand-ins are let go (round 520, review): never a list pointing at freed stand-ins", [] {
    Editor ed;
    const R469Char c = r520_scene(ed);
    (void)c;
    ed.command("shading solid");
    ed.skin_items_for_test(true);  // (Solid makes card-skin items without a card, then turns them back for the CPU raster)
    ed.mark_changed_for_test("R520 kept solid");
    r34_steps(ed, 4);
    const uint64_t b0 = view_perf::counters.solid_item_builds;
    r34_steps(ed, 3);
    const uint64_t b1 = view_perf::counters.solid_item_builds;
    std::printf("    Solid's item builds: %llu, then %llu after three still frames; stand-ins %zu\n", (unsigned long long)b0, (unsigned long long)b1, ed.skin_stands_for_test());
    CHECK(b1 == b0);  // (the list is kept)
    CHECK(ed.skin_stands_for_test() > 0);
    ed.skin_age_stands_for_test();  // (every stand-in let go, as 600 gathers without them would)
    CHECK(ed.skin_stands_for_test() == 0);
    ed.command("camera 0.5 2 9 0 2 0");  // (another view of the same scene: Solid draws again, its scene hash unchanged)
    for (int i = 0; i < 400 && ed.scene_camera_for_test().animating; i++) r34_steps(ed, 1);
    r34_steps(ed, 3);
    CHECK(view_perf::counters.solid_item_builds > b1);  // (gathered again: the kept list was dropped with the stand-ins)
    CHECK(ed.skin_stands_for_test() > 0);
    ed.skin_items_for_test(false);
  });

  test("Texture Bake keeps the views' triangulation where the posed whole build would differ (round 520): a twisted grid, a pose whose own triangulation is not the rest's", [] {
    bool found = false;
    for (int k = 1; k < 18 && !found; k++) {
      Scene s;
      GameObject *rig = s.create("Rig");
      rig->add<Armature>();
      r469_bone(s, "A", rig, {0, 0, 0});
      GameObject *b = r469_bone(s, "B", rig, {0, 0, 0});
      auto m = std::make_shared<Mesh>();
      const int n = 8;
      for (int j = 0; j <= n; j++)
        for (int i = 0; i <= n; i++) m->add_vert({-1.0f + 2.0f * (float)i / (float)n, 0.0f, -1.0f + 2.0f * (float)j / (float)n});
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
          const uint32_t a = (uint32_t)(j * (n + 1) + i);
          m->add_face({a, a + 1, a + (uint32_t)n + 2, a + (uint32_t)n + 1});
        }
      VertexGroup ga{"A", {}}, gb{"B", {}};
      for (const Vec3 &p : m->positions) {
        const float wb = std::max(0.0f, std::min(1.0f, (p.x + 0.6f) / 1.2f));
        ga.weights.push_back(1.0f - wb), gb.weights.push_back(wb);
      }
      m->vertex_groups = {ga, gb};
      m->touch();
      GameObject *grid = r469_skinned(s, "Grid", nullptr, m, "Rig");
      b->set_local_rotation(Quat::axis_angle({1, 0, 0}, (float)k * 0.35f));
      const Mesh *em = grid->evaluated_mesh();
      CHECK(em && em->skin_pose);
      if (!em || !em->skin_pose) return;
      MeshCopyBare bare;
      const Mesh whole = *em;  // (what the old path built: no pose, the posed positions triangulated afresh)
      const bool differs = whole.render_mesh().tri_corner != em->skin_pose->rest->render_mesh().tri_corner;
      if (!differs) continue;
      found = true;
      std::vector<MaterialPtr> mats{make_material("M", {0.8f, 0.8f, 0.8f})};
      TextureBakeSettings st;
      st.size = 64, st.samples = 1;
      const TextureBakeResult r = bake_textures(*em, grid->world_matrix(), mats, st);
      size_t covered = 0;
      for (uint8_t cv : r.covered) covered += cv != 0;
      std::printf("    twist %.2f rad: the posed whole build's triangles differ from the rest's; the bake lined up: %d, %zu texels\n", (double)k * 0.35, (int)r.lined_up, covered);
      CHECK(r.lined_up && covered > 100);
    }
    CHECK(found);
  });

  test("Weight Paint on a skinned object that has no pose still paints (round 520): one wpstroke over the body raises its weights", [] {
    Editor ed;
    const R469Char c = r520_scene(ed);
    ed.command("select Body");
    ed.command("weightpaint on");
    r34_steps(ed, 3);
    CHECK(ed.weight_paint_for_test());
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && !em->skin_pose);
    auto sum = [&] {
      double t = 0.0;
      for (const VertexGroup &vg : c.body->mesh_filter()->mesh->vertex_groups)
        for (float w : vg.weights) t += w;
      return t;
    };
    const double before = sum();
    int x = 0, y = 0;
    CHECK(ed.project_to_window({0.0f, 1.0f, 0.2f}, x, y));
    ed.command(strprintf("wpstroke %d %d %d %d", x - 6, y, x + 6, y));
    r34_steps(ed, 2);
    const double after = sum();
    std::printf("    the body's weights: %.2f -> %.2f\n", before, after);
    CHECK(after != before);
    CHECK(c.body->evaluated_mesh() && !c.body->evaluated_mesh()->skin_pose);
  });
}

/* ---------------------------------------------------------------- round 521 (task 0504): the outline shell of a posed skin is
 * the rest's shell, skinned (built once, a card skin of its own), and a shape key under a skin goes up in ranges. */
static const DrawItem *r521_shell_item(const std::vector<DrawItem> &items, const GameObject *g) {
  for (const DrawItem &it : items)
    if (g && it.id == (uint32_t)g->id && it.always_cull) return &it;
  return nullptr;
}

/* Today's shell of a posed mesh (round 519: the hull of the posed positions), made from a bare copy that has no pose. */
static std::vector<Vec3> r521_legacy_shell(const Outline &ol, const Mesh &posed, float thickness_scale = 1.0f) {
  MeshCopyBare bare;
  const Mesh copy(posed);
  Outline fresh = ol;
  const Mesh *shell = fresh.shell(copy, 1.0f, 0, thickness_scale);
  return shell ? shell->positions : std::vector<Vec3>();
}

static void tests_round521() {
  test("a posed skin's outline shell is built once for its rest and skinned each pose (round 521): no shell built and no render mesh skinned over four poses, the same pose gives the same shell, the shell is a skin of its own", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    Outline *ol = c.body->add<Outline>();
    ol->thickness = 0.02f;
    ol->world_space = false;
    ed.mark_changed_for_test("R521 outline");
    r34_steps(ed, 2);
    ed.collect_items_card_for_test(false, true);  // (the first gather builds the rest's shell)
    uint64_t shells = 0, skinned = 0;  // (over the gathers alone: the CPU views' own frames pose render meshes of their own)
    const Mesh *last = nullptr;
    for (int pose = 0; pose < 4; pose++) {
      c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.2f + 0.4f * (float)pose));
      ed.mark_changed_for_test("R521 pose");
      r34_steps(ed, 2);
      const PoseCounts p0 = pose_counts_this_thread();
      const MeshCounts m0 = mesh_counts();
      const std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true);
      shells += (pose_counts_this_thread() - p0).outline_shells, skinned += (mesh_counts() - m0).skinned;
      const DrawItem *o = r521_shell_item(items, c.body);
      const DrawItem *b = r519m_find(items, c.body);
      CHECK(o && b && o->skin && b->skin);
      if (!o || !b || !o->skin) return;
      CHECK(o->skin != b->skin && o->mesh != b->mesh && o->skin->skin_pose_holds());
      CHECK(o->skin->skin_pose->rest != b->skin->skin_pose->rest && o->skin->skin_pose->binding == b->skin->skin_pose->binding);
      CHECK(o->skin_stamp == b->skin_stamp);  // (the body's bones)
      CHECK(o->skin != last);
      last = o->skin;
      CHECK(o->skin->vert_count() == b->skin->vert_count());
    }
    std::printf("    4 posed gathers: %llu shells built, %llu render meshes skinned on the CPU\n", (unsigned long long)shells, (unsigned long long)skinned);
    CHECK(shells == 0 && skinned == 0);
    /* The same pose gathered again: the same shell. */
    const Mesh *a = r521_shell_item(ed.collect_items_card_for_test(false, true), c.body)->skin;
    CHECK(a == r521_shell_item(ed.collect_items_card_for_test(false, true), c.body)->skin);
  });

  test("the CPU's picture of a posed outlined character is the shell's render mesh posed by the kernel (round 521), and its offset from today's shell is printed as a share of the thickness: a one-bone part's is exact", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    const float thick = 0.02f;
    for (GameObject *g : {c.body, c.glove}) {
      Outline *ol = g->add<Outline>();
      ol->thickness = thick;
      ol->world_space = false;
    }
    c.arm->set_local_position({0.5f, 2.0f, 0.0f});
    ed.mark_changed_for_test("R521 offset");
    r34_steps(ed, 2);
    const Vec3 eye(0, 1, 6);
    const std::vector<DrawItem> items = ed.collect_items_for_test(false, Mat4::identity(), Mat4::identity(), eye);
    for (GameObject *g : {c.body, c.glove}) {
      const DrawItem *o = r521_shell_item(items, g);
      CHECK(o && o->mesh && !o->skin);  // (a CPU gather: the posed render mesh)
      if (!o || !o->mesh) return;
      const Mesh *em = g->evaluated_mesh();
      const Outline *ol = g->get<Outline>();
      const Mesh *shell = ol->shell(*em, 1.0f, 0, 1.0f);
      CHECK(shell && shell->skin_pose_holds());
      if (!shell) return;
      /* The render mesh is the kernel's on the rest shell: its bounds are those of the shell's own positions. */
      const AABB rb = o->mesh->bounds, sb = shell->bounds();
      CHECK(length(rb.min - sb.min) < 1e-4f && length(rb.max - sb.max) < 1e-4f);
      const std::vector<Vec3> legacy = r521_legacy_shell(*ol, *em);
      CHECK(legacy.size() == shell->positions.size());
      float worst = 0.0f;
      for (size_t i = 0; i < legacy.size() && i < shell->positions.size(); i++) worst = std::max(worst, length(legacy[i] - shell->positions[i]));
      std::printf("    %s: the skinned rest shell is at most %.5f from today's shell (%.1f%% of the thickness)\n", g->name.c_str(), worst, 100.0f * worst / thick);
      CHECK(worst <= 2.0f * thick);
      if (g == c.glove) CHECK(worst <= 1e-5f);
    }
  });

  test("an outline's rest shell is rebuilt once when the thickness, the thickness group or the distance step changes, and by no pose (round 521); a mesh that isn't skinned builds its shell as before", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    Outline *ol = c.body->add<Outline>();
    ol->thickness = 0.02f;
    ol->world_space = false;
    ed.mark_changed_for_test("R521 rebuild");
    r34_steps(ed, 2);
    const Mesh *em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose_holds());
    if (!em) return;
    auto built = [&](const std::function<void()> &change, float scale = 1.0f) {
      const PoseCounts p0 = pose_counts_this_thread();
      change();
      ol->shell(*em, 1.0f, 2, scale);
      ol->shell(*em, 1.0f, 2, scale);  // (asked again: nothing more)
      return (pose_counts_this_thread() - p0).outline_shells;
    };
    CHECK(built([] {}) == 1u);                                  // the first
    CHECK(built([&] { ol->thickness = 0.03f; }) == 1u);         // thickness
    CHECK(built([&] { ol->thickness_group = "Spine"; }) == 1u);  // thickness group
    CHECK(built([] {}, 1.04f) == 1u);                           // a distance step
    CHECK(built([&] { ol->color = {1, 0, 0}; }, 1.04f) == 0u);  // colour: the shell's shape is the same
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 1.1f));
    ed.mark_changed_for_test("R521 rebuild pose");
    r34_steps(ed, 2);
    em = c.body->evaluated_mesh();
    CHECK(em && em->skin_pose_holds());
    if (!em) return;
    CHECK(built([] {}, 1.04f) == 0u);  // a pose
    /* A cube with no skin: the hull of its own positions (each vertex out along the area-weighted smoothed normal), worked out as
     * outline_hull_positions does. Within 2e-7 of the cube's size, not to the bit (round 521, linux-unit): GCC may contract the
     * push into a fused multiply-add in one compilation unit and not the other - an ulp apart, the same shell. */
    const MeshPtr cube = primitives::cube();
    Outline plain;
    plain.thickness = 0.05f;
    plain.world_space = false;
    const Mesh *sh = plain.shell(*cube, 1.0f, 0, 1.0f);
    CHECK(sh && sh->positions.size() == cube->positions.size() && !sh->skin_pose);
    if (!sh) return;
    std::vector<Vec3> vn(cube->positions.size(), Vec3(0.0f));
    for (size_t f = 0; f < cube->face_count(); f++) {
      const uint32_t *v = cube->face_verts(f);
      const uint32_t n = cube->face_size(f);
      Vec3 fn(0.0f);
      for (uint32_t k = 0; k < n; k++) fn += cross(cube->positions[v[k]], cube->positions[v[(k + 1) % n]]);
      for (uint32_t k = 0; k < n; k++) vn[v[k]] += fn;
    }
    bool same = true;
    float worst = 0.0f;
    for (size_t i = 0; i < vn.size(); i++) {
      const float len = length(vn[i]);
      const Vec3 want = cube->positions[i] + (vn[i] / len) * (0.05f * 1.0f);
      const float off = length(want - sh->positions[i]);
      worst = std::max(worst, off);
      same = same && off <= 2e-7f;
    }
    if (!same) std::printf("    the cube's hull against the formula: worst %.3g\n", worst);
    CHECK(same);
  });

  test("a posed outlined character's OBJ export writes the posed shell, and a CPU gather's outline item is the posed shell (round 521)", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    Outline *ol = c.glove->add<Outline>();
    ol->thickness = 0.02f;
    ol->world_space = false;
    c.arm->set_local_position({0.5f, 2.0f, 0.0f});
    ed.mark_changed_for_test("R521 export");
    r34_steps(ed, 2);
    const std::vector<DrawItem> items = ed.collect_items_for_test(false, Mat4::identity(), Mat4::identity(), Vec3(0, 1, 6));
    const DrawItem *o = r521_shell_item(items, c.glove);
    CHECK(o && o->mesh && o->mesh->bounds.max.y > 3.1f);  // (F12 and the path tracers draw this: the raised glove's line, not the glove at rest)
    ed.command("select Glove");
    ExportOptions opt = export_defaults((int)ExportFormat::OBJ);
    const std::string path = fs::join(test_dir(), "r521_outline.obj");
    std::remove(path.c_str());
    ed.export_model_for_test(opt, path);
    std::string text;
    CHECK(fs::read_file(path, text) && !text.empty());
    std::map<std::string, float> top;  // (each object's highest vertex)
    std::string name;
    for (size_t at = 0; at < text.size();) {
      const size_t end = std::min(text.find('\n', at), text.size());
      float x, y, z;
      if (text.compare(at, 2, "o ") == 0) name = text.substr(at + 2, end - at - 2), top.emplace(name, -1e9f);
      if (text.compare(at, 2, "v ") == 0 && std::sscanf(text.c_str() + at + 2, "%f %f %f", &x, &y, &z) == 3) top[name] = std::max(top[name], y);
      at = end + 1;
    }
    float line = -1e9f, body = -1e9f;
    for (const auto &kv : top) {
      float &into = kv.first.find("Outline") != std::string::npos ? line : body;
      into = std::max(into, kv.second);
    }
    std::printf("    %zu objects written; the glove's highest vertex y %.3f, its outline's %.3f (the glove at rest tops out at 1.2)\n", top.size(), body, line);
    CHECK(top.size() == 2 && body > 3.0f && line > 3.0f && line > body - 0.05f);
    std::remove(path.c_str());
  });

  test("a shape key moved while posed stays a card skin (round 521): only the changed render vertices are kept for the card (fewer than the mesh's), no fallback note, and the CPU's posed picture is the kernel on the new rest", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    Outline *ol = c.glove->add<Outline>();
    ol->thickness = 0.02f;
    ol->world_space = false;
    {
      Mesh &m = *mesh_make_mutable(c.glove->mesh_filter()->mesh);
      std::vector<Vec3> d(m.vert_count(), Vec3(0.0f));
      for (size_t i = 0; i < 12; i++) d[i] = Vec3(0.0f, 0.1f, 0.0f);  // (the first ring: a blink)
      m.shape_keys.push_back(ShapeKey{"Blink", d});
      m.touch();
    }
    auto gather = [&](const char *why) {
      ed.mark_changed_for_test(why);
      r34_steps(ed, 2);
      return ed.collect_items_card_for_test(false, true);
    };
    std::vector<DrawItem> items = gather("R521 blink start");
    const DrawItem *g0 = r519m_find(items, c.glove);
    CHECK(g0 && g0->skin);
    if (!g0 || !g0->skin) return;
    int shell_ranges = 0, delta_steps = 0;
    uint64_t hulls = 0;  // (outline hulls built by the blinks: the rest shell follows in place)
    for (int step = 1; step <= 4; step++) {
      c.glove->get<MeshRenderer>()->shape_weights = {{"Blink", 0.25f * (float)step}};
      const PoseCounts blink0 = pose_counts_this_thread();
      items = gather("R521 blink");
      hulls += (pose_counts_this_thread() - blink0).outline_shells;
      const DrawItem *it = r519m_find(items, c.glove), *sh = r521_shell_item(items, c.glove);
      std::printf("    blink %d: body %s%s, shell %s%s; %s\n", step, it && it->skin ? "on the card" : "on the CPU", it && it->skin_note ? it->skin_note : "", sh && sh->skin ? "on the card" : "on the CPU",
                  sh && sh->skin_note ? sh->skin_note : "", ed.skin_stands_text_for_test(c.glove).c_str());
      CHECK(it && it->skin && !it->skin_note);
      if (!it || !it->skin) return;
      size_t ranges = 0, sent = 0, total = 0;
      CHECK(ed.skin_moved_for_test(c.glove, 0, ranges, sent, total));
      std::printf("    blink %d: body %zu ranges, %zu of %zu render vertices\n", step, ranges, sent, total);
      /* (A weight that makes the rest's corners split another way - its render vertices or triangles change - is a new rest, sent whole: no ranges that step.) */
      if (ranges > 0) {
        CHECK(sent > 0 && sent < total);
        delta_steps++;
      }
      /* The shell is a skin of its own too: on the card with ranges, or - when the weight turned one of its quads' diagonals, which
       * changes its triangles - on the CPU with the reason said (the tube's quads are rectangles, so the diagonals tie). */
      CHECK(sh && (sh->skin ? !sh->skin_note : sh->skin_note != nullptr));
      size_t sranges = 0, ssent = 0, stotal = 0;
      if (sh && sh->skin && ed.skin_moved_for_test(c.glove, 2, sranges, ssent, stotal)) {
        std::printf("    blink %d: shell %zu ranges, %zu of %zu render vertices\n", step, sranges, ssent, stotal);
        CHECK(sranges > 0 && ssent > 0 && ssent < stotal);
        shell_ranges++;
      }
      /* The stand-in is the new rest; the CPU's picture of it is the kernel on it. */
      const Mesh &em = *it->skin;
      const SkinPose &sp = *em.skin_pose;
      const RenderMesh &rest = sp.rest->render_mesh();
      CHECK(it->mesh->positions.size() == rest.positions.size() && std::memcmp(it->mesh->positions.data(), rest.positions.data(), rest.positions.size() * sizeof(Vec3)) == 0);
      std::vector<uint32_t> table;
      skin_render_vertex_table(*sp.rest, rest, table);
      RenderMesh ref;
      skin_render_vertices(sp, *it->mesh, table, ref);
      const RenderMesh &cpu = em.render_mesh_tangents(false);
      CHECK(cpu.positions.size() == ref.positions.size() && std::memcmp(cpu.positions.data(), ref.positions.data(), ref.positions.size() * sizeof(Vec3)) == 0);
      /* The bone boxes hold every posed vertex. */
      const AABB box = it->skin_box;
      bool inside = box.valid();
      for (const Vec3 &p : cpu.positions) inside = inside && p.x >= box.min.x - 1e-4f && p.y >= box.min.y - 1e-4f && p.z >= box.min.z - 1e-4f && p.x <= box.max.x + 1e-4f && p.y <= box.max.y + 1e-4f && p.z <= box.max.z + 1e-4f;
      CHECK(inside);
    }
    std::printf("    %d of 4 blink steps went up in ranges, the shell in %d\n", delta_steps, shell_ranges);
    CHECK(delta_steps >= 2 && shell_ranges >= 1);
    CHECK(hulls == 0);  // (a blink moves the rest; the rest shell follows it in place and builds no hull)
  });
  test("the card-path weights of a skin stay those of its rest's render-vertex table across a blink and a whole rebuild (round 521, review): a mesh without UVs, the rest forgotten and built whole while a shape key moves it", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    {
      Mesh &m = *mesh_make_mutable(c.glove->mesh_filter()->mesh);
      std::vector<Vec3> d(m.vert_count(), Vec3(0.0f));
      for (size_t i = 0; i < 12; i++) d[i] = Vec3(0.0f, 0.1f, 0.0f);
      m.shape_keys.push_back(ShapeKey{"Blink", d});
      m.touch();
    }
    CHECK(!c.glove->mesh_filter()->mesh->has_uvs());
    auto gather = [&](const char *why) {
      ed.mark_changed_for_test(why);
      r34_steps(ed, 2);
      return ed.collect_items_card_for_test(false, true);
    };
    auto weights_right = [&](const std::vector<DrawItem> &items, const char *what) {
      const DrawItem *it = r519m_find(items, c.glove);
      const gpu::SkinWeights *have = ed.skin_weights_for_test(c.glove, 0);
      if (!it || !it->skin || !have) {
        std::printf("    %s: not on the card\n", what);
        return false;
      }
      const SkinPose &sp = *it->skin->skin_pose;
      const RenderMesh &r = sp.rest->render_mesh();
      std::vector<uint32_t> table;
      skin_render_vertex_table(*sp.rest, r, table);
      gpu::SkinWeights fresh;
      const bool made = skin_card_weights(sp, table, r.tangents.size() == r.positions.size() && !r.tangents.empty(), fresh, nullptr);
      const bool same = made && have->count == fresh.count && have->bone == fresh.bone && have->weight == fresh.weight && have->slots == fresh.slots;
      if (!same) std::printf("    %s: the stand-in's weights are not a fresh skin's\n", what);
      return same;
    };
    std::vector<DrawItem> items = gather("R521 weights start");
    CHECK(weights_right(items, "start"));
    for (int step = 1; step <= 4; step++) {
      c.glove->get<MeshRenderer>()->shape_weights = {{"Blink", 0.25f * (float)step}};
      if (step == 3) const_cast<Mesh &>(*c.glove->evaluated_mesh()->skin_pose->rest).forget_caches();  // (built whole next, with this weight)
      items = gather("R521 weights blink");
      CHECK(weights_right(items, "blink"));
    }
    items = gather("R521 weights held");
    CHECK(weights_right(items, "held"));
  });

  test("the stand-in avatar's outlines (round 521): no shell built over posed gathers, the skinned rest shell's worst offset from today's shell printed as a share of the thickness, the cost of a pose's shell against building today's, and a blink's moved vertices", [] {
    Editor ed;
    r34_open(ed, false);
    ed.command("benchscene avatarlikequick");
    GameObject *chest = ed.scene().find_by_name("Chest");
    if (!chest) chest = ed.scene().find_by_name("Spine");
    CHECK(chest != nullptr);
    if (!chest) return;
    const Vec3 eye(0.0f, 1.0f, 4.5f);
    ed.collect_items_card_for_test(false, true, &eye);  // (the stand-ins made, the rest shells built)
    uint64_t shells = 0, skinned = 0;
    size_t on_card = 0;
    for (int i = 0; i < 6; i++) {
      chest->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.05f * (float)(i + 1)));
      ed.mark_changed_for_test("R521 avatar pose");
      const PoseCounts p0 = pose_counts_this_thread();
      const MeshCounts m0 = mesh_counts();
      const std::vector<DrawItem> items = ed.collect_items_card_for_test(false, true, &eye);
      shells += (pose_counts_this_thread() - p0).outline_shells, skinned += (mesh_counts() - m0).skinned;
      for (const DrawItem &it : items) on_card += it.always_cull && it.skin ? 1 : 0;
    }
    std::printf("    6 posed gathers: %llu shells built, %llu render meshes skinned on the CPU, %zu outline items drawn as skins\n", (unsigned long long)shells, (unsigned long long)skinned, on_card);
    CHECK(shells == 0 && skinned == 0 && on_card > 0);
    /* The approximation, mesh by mesh: today's shell is the hull of the posed positions. */
    chest->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
    ed.mark_changed_for_test("R521 avatar measure");
    r34_steps(ed, 2);
    float worst_share = 0.0f;
    double ms_new = 0.0, ms_old = 0.0;
    int meshes = 0;
    ed.scene().for_each([&](GameObject &g) {
      const Outline *ol = g.get<Outline>();
      const Mesh *em = ol && ol->enabled ? g.evaluated_mesh() : nullptr;
      if (!em || !em->skin_pose_holds() || !(ol->thickness > 0.0f)) return;
      const float thick = ol->thickness;  // (a world scale of 1: the offset is the thickness)
      Outline fresh = *ol;
      const std::vector<Vec3> legacy = r521_legacy_shell(fresh, *em);
      const Mesh *shell = fresh.shell(*em, 1.0f, 1, 1.0f);
      if (!shell || legacy.size() != shell->positions.size()) return;
      float worst = 0.0f;
      for (size_t i = 0; i < legacy.size(); i++) worst = std::max(worst, length(legacy[i] - shell->positions[i]));
      worst_share = std::max(worst_share, worst / thick);
      meshes++;
      /* The cost of one pose's shell (the rest's built already) against today's build, on this mesh. */
      const auto t0 = std::chrono::steady_clock::now();
      for (int k = 0; k < 3; k++) {
        chest->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f + 0.01f * (float)(k + 1)));
        ed.mark_changed_for_test("R521 avatar cost");
        const Mesh *e2 = g.evaluated_mesh();
        if (e2) fresh.shell(*e2, 1.0f, 1, 1.0f);
      }
      const auto t1 = std::chrono::steady_clock::now();
      for (int k = 0; k < 3; k++) r521_legacy_shell(fresh, *em);
      const auto t2 = std::chrono::steady_clock::now();
      ms_new += std::chrono::duration<double, std::milli>(t1 - t0).count() / 3.0, ms_old += std::chrono::duration<double, std::milli>(t2 - t1).count() / 3.0;
    });
    std::printf("    %d outlined skins: the skinned rest shell is at most %.1f%% of the thickness from today's shell; a pose's shell %.2f ms in all, building today's %.2f ms\n", meshes, 100.0f * worst_share, ms_new, ms_old);
    CHECK(meshes > 0 && worst_share <= 2.0f);
    /* A blink while posed: the vertices a shape key's weight moves, of the mesh's. */
    GameObject *face = nullptr;
    std::string key;
    ed.scene().for_each([&](GameObject &o) {
      const MeshFilter *mf = o.get<MeshFilter>();
      if (!face && mf && mf->mesh && !mf->mesh->shape_keys.empty() && o.get<SkinModifier>() && o.get<MeshRenderer>()) face = &o, key = mf->mesh->shape_keys[0].name;
    });
    CHECK(face != nullptr);
    if (!face) return;
    ed.collect_items_card_for_test(false, true, &eye);
    /* One key at a time, each up and back (a blink, a viseme): the vertices it moves of the head's render vertices. */
    const size_t keys = face->get<MeshFilter>()->mesh->shape_keys.size();
    size_t worst_sent = 0, tried = 0, total = 0;
    for (size_t k = 0; k < keys && tried < 8; k++) {
      face->get<MeshRenderer>()->shape_weights = {{face->get<MeshFilter>()->mesh->shape_keys[k].name, 1.0f}};
      ed.mark_changed_for_test("R521 avatar blink");
      r34_steps(ed, 2);
      ed.collect_items_card_for_test(false, true, &eye);
      size_t ranges = 0, sent = 0;
      if (!ed.skin_moved_for_test(face, 0, ranges, sent, total) || sent == 0) continue;
      tried++;
      worst_sent = std::max(worst_sent, sent);
      std::printf("    key %zu '%s': %zu ranges, %zu of %zu render vertices kept for the card\n", k, face->get<MeshFilter>()->mesh->shape_keys[k].name.c_str(), ranges, sent, total);
      face->get<MeshRenderer>()->shape_weights.clear();
      ed.mark_changed_for_test("R521 avatar blink back");
      r34_steps(ed, 2);
      ed.collect_items_card_for_test(false, true, &eye);
    }
    std::printf("    %zu keys moved the head: the most vertices one sent is %zu of %zu\n", tried, worst_sent, total);
  });
}

/* ---------------------------------------------------------------- round 522 (task 0505): the timed check found every skin in
 * the Game view posed on the CPU and sent whole (8 MB a frame of the stand-in): the Game view turns the flatten view on for
 * every gather, and round 519 kept a skin off the card whenever it was on. A Camera Flatten only moves the item's matrix. */
static void tests_round522() {
  test("the Game view poses a skinned mesh on the card (round 522): its gather makes card-skin items with the flatten view on, runs no CPU kernel; with a Camera Flatten its item stays a card skin under the flattened matrix, and the CPU fallback a flattened view takes reads the posed mesh under that matrix", [] {
    Editor ed;
    r34_open(ed, false);
    const R469Char c = r469_build(ed.scene(), true, true);
    for (GameObject *o : {c.body, c.hair, c.glove}) o->add<MeshRenderer>();
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.8f));
    ed.mark_changed_for_test("R522 setup");
    r34_steps(ed, 3);
    auto find = [](const std::vector<DrawItem> &items, const GameObject *g) -> const DrawItem * {
      for (const DrawItem &it : items)
        if (it.id == (uint32_t)g->id && !it.always_cull) return &it;
      return nullptr;
    };
    const Mesh *em = c.body->evaluated_mesh(1);
    CHECK(em && em->skin_pose);
    if (!em || !em->skin_pose) return;
    const Vec3 eye(0.0f, 1.0f, 6.0f), target(0.0f, 1.0f, 0.0f);
    const MeshCounts m0 = mesh_counts();
    std::vector<DrawItem> items = ed.collect_game_items_card_for_test(eye, target);
    const MeshCounts d = mesh_counts() - m0;
    const DrawItem *body = find(items, c.body);
    std::printf("    the Game view's gather: body a card skin %d, %llu render meshes skinned on the CPU\n", body && body->skin ? 1 : 0, (unsigned long long)d.skinned);
    CHECK(body && body->skin == em && body->skin_box.valid());
    CHECK(d.skinned == 0);
    /* A Camera Flatten on the body: the item's matrix flattened, the item still a card skin in the gather (a view with a flattened
     * item draws on the CPU - item_unsupported - which turns it back below). */
    CameraFlatten *cf = c.body->add<CameraFlatten>();
    cf->amount = 0.6f;
    c.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, 0.5f));
    ed.mark_changed_for_test("R522 flatten");
    r34_steps(ed, 2);
    const MeshCounts m1 = mesh_counts();
    items = ed.collect_game_items_card_for_test(eye, target);
    const MeshCounts d1 = mesh_counts() - m1;
    body = find(items, c.body);
    std::printf("    with a Camera Flatten: flattened %d, a card skin %d, %llu skinned on the CPU\n", body && body->flattened ? 1 : 0, body && body->skin ? 1 : 0, (unsigned long long)d1.skinned);
    CHECK(body && body->flattened && body->skin != nullptr);
    CHECK(d1.skinned == 0);
    /* The CPU's reading of that item (a view on the CPU): the posed render mesh under the same flattened matrix. */
    if (body) {
      const std::vector<DrawItem> cpu = Editor::skin_items_to_cpu_for_test({*body});
      CHECK(cpu.size() == 1 && cpu[0].skin == nullptr && cpu[0].flattened && std::memcmp(cpu[0].model.m, body->model.m, 64) == 0);
    }
  });
}

/* ---------------------------------------------------------------- round 569 (task 0551): the two shell tests round 521's
 * review left. A shape key that moves a posed skin's rest makes its outline's rest shell follow without a hull built
 * (Outline::posed_shell's `moved_only`): written in place when nothing else holds it, else into a copy made under the old
 * lock, so a render job that still draws the old shell keeps reading what it had. Both must give the shell a hull built
 * fresh on the new rest gives. The Outline here is the test's own, not a component: no view asks it for a shell, so
 * which of the two paths runs is decided by what the test holds, not by what a frame happened to keep. */
static void r569_add_blink(GameObject *g) {
  Mesh &m = *mesh_make_mutable(g->mesh_filter()->mesh);
  std::vector<Vec3> d(m.vert_count(), Vec3(0.0f));
  /* The first two rings, sideways and up (the faces above them turn), and - on the body, 12 vertices a ring - rings 9 to
   * 11, where the Spine group's weight goes 0, 0.5, 1: there a thickness group scales a push whose normal the blink
   * changed (review 569: on the first rings alone the group's weight is 0, and a stale normal would not show). */
  for (size_t i = 0; i < d.size(); i++)
    if (i < 24 || (i >= 108 && i < 144)) d[i] = Vec3(0.05f, 0.1f, 0.0f);
  m.shape_keys.push_back(ShapeKey{"Blink", d});
  m.touch();
}

static const Mesh *r569_blink(Editor &ed, GameObject *g, float weight) {
  g->get<MeshRenderer>()->shape_weights = {{"Blink", weight}};
  ed.mark_changed_for_test("R569 blink");
  r34_steps(ed, 2);
  const Mesh *em = g->evaluated_mesh();
  return em && em->skin_pose && em->skin_pose_holds() ? em : nullptr;
}

static bool r569_bits(const std::vector<Vec3> &a, const std::vector<Vec3> &b) {
  return a.size() == b.size() && !a.empty() && std::memcmp(a.data(), b.data(), a.size() * sizeof(Vec3)) == 0;
}

static Outline r569_outline(const char *group) {
  Outline ol;
  ol.thickness = 0.02f;
  ol.world_space = false;
  ol.thickness_group = group;
  return ol;
}

/* `shell` (of `em`, from an Outline that followed a blink) against the shell an Outline that never saw the mesh builds:
 * the rest shell and the posed positions to the bit, and the same picture from the render caches. To the bit is safe
 * here: both sides are the product's own compiled functions (outline_hull_positions, the skin kernel), where round 521's
 * cube check compared with a hull the test worked out itself and met GCC's fused multiply-add on one side only. */
static bool r569_is_fresh_hull(const Mesh &shell, const Mesh &em, const char *group, const char *what) {
  Outline fresh = r569_outline(group);
  const PoseCounts p0 = pose_counts_this_thread();
  const Mesh *f = fresh.shell(em, 1.0f, 0, 1.0f);
  if (!f || !f->skin_pose || !shell.skin_pose || (pose_counts_this_thread() - p0).outline_shells != 1u) return std::printf("    %s: no fresh hull to compare with\n", what), false;
  const bool rest = r569_bits(shell.skin_pose->rest->positions, f->skin_pose->rest->positions);
  const bool posed = r569_bits(shell.positions, f->positions);
  const RenderMesh &a = shell.render_mesh(), &b = f->render_mesh();
  const bool picture = a.tri_corner == b.tri_corner && r569_bits(a.positions, b.positions);
  if (!rest || !posed || !picture) std::printf("    %s: rest shell %d, posed positions %d, render mesh %d (1 = the fresh hull's)\n", what, (int)rest, (int)posed, (int)picture);
  return rest && posed && picture;
}

static void tests_round569() {
  test("a blink moves a posed skin's outline shell in place (round 569, round 521's review): the same rest shell mesh under the same lock, no hull built, and it is the hull a fresh Outline builds on the new rest - with a thickness group too", [] {
    for (const char *group : {"", "Spine"}) {
      Editor ed;
      const R469Char c = r519m_scene(ed);
      r569_add_blink(c.body);
      const Mesh *em = r569_blink(ed, c.body, 0.25f);
      CHECK(em != nullptr);
      if (!em) return;
      Outline mine = r569_outline(group);
      const Mesh *s = mine.shell(*em, 1.0f, 0, 1.0f);
      CHECK(s && s->skin_pose);
      if (!s || !s->skin_pose) return;
      const Mesh *rest_shell = s->skin_pose->rest.get();
      const std::mutex *lock = s->skin_pose->rest_lock.get();
      std::vector<Vec3> before = rest_shell->positions;
      uint64_t deform = rest_shell->deform_version;
      (void)s->render_mesh();  // (its caches filled: what follows the blink must not show these)
      for (float w : {0.5f, 0.75f}) {
        em = r569_blink(ed, c.body, w);
        CHECK(em != nullptr);
        if (!em) return;
        const PoseCounts p0 = pose_counts_this_thread();
        s = mine.shell(*em, 1.0f, 0, 1.0f);
        CHECK((pose_counts_this_thread() - p0).outline_shells == 0u);
        CHECK(s && s->skin_pose);
        if (!s || !s->skin_pose) return;
        CHECK(s->skin_pose->rest.get() == rest_shell && s->skin_pose->rest_lock.get() == lock);  // (in place)
        if (s->skin_pose->rest.get() != rest_shell) return;  // (a hull built anew freed the old one: not read below)
        CHECK(rest_shell->deform_version > deform && !r569_bits(rest_shell->positions, before));  // (and moved)
        CHECK(r569_is_fresh_hull(*s, *em, group, "in place"));
        before = rest_shell->positions, deform = rest_shell->deform_version;
      }
    }
  });

  test("a blink while a render job still holds the outline shell goes into a copy (round 569, round 521's review): the held shell, its rest shell and its picture stay what they were, the new shell has a rest shell and a lock of its own and is a fresh hull's, no hull is built - and once the job lets go the next blink is in place again", [] {
    Editor ed;
    const R469Char c = r519m_scene(ed);
    r569_add_blink(c.body);
    const Mesh *em = r569_blink(ed, c.body, 0.25f);
    CHECK(em != nullptr);
    if (!em) return;
    Outline mine = r569_outline("Spine");
    const Mesh *s = mine.shell(*em, 1.0f, 0, 1.0f);
    std::shared_ptr<const Mesh> held = s ? mine.shell_held(s) : nullptr;  // (what a render job keeps while it draws, round 412)
    CHECK(held && held->skin_pose);
    if (!held || !held->skin_pose) return;
    const Mesh &old_rest = *held->skin_pose->rest;
    const std::mutex *old_lock = held->skin_pose->rest_lock.get();
    const std::vector<Vec3> rest_was = old_rest.positions, posed_was = held->positions, picture_was = held->render_mesh().positions;
    const uint64_t deform_was = old_rest.deform_version;
    em = r569_blink(ed, c.body, 0.5f);
    CHECK(em != nullptr);
    if (!em) return;
    PoseCounts p0 = pose_counts_this_thread();
    s = mine.shell(*em, 1.0f, 0, 1.0f);
    CHECK((pose_counts_this_thread() - p0).outline_shells == 0u);
    CHECK(s && s->skin_pose && s != held.get());
    if (!s || !s->skin_pose) return;
    const Mesh *copy = s->skin_pose->rest.get();
    CHECK(copy != &old_rest && s->skin_pose->rest_lock.get() != old_lock);
    /* What the job holds is what it held: the old rest shell not written, its posed positions and its render mesh the same. */
    CHECK(old_rest.deform_version == deform_was && r569_bits(old_rest.positions, rest_was));
    CHECK(held->skin_pose_holds() && r569_bits(held->positions, posed_was) && r569_bits(held->render_mesh().positions, picture_was));
    CHECK(!r569_bits(copy->positions, rest_was));  // (the copy moved)
    CHECK(r569_is_fresh_hull(*s, *em, "Spine", "the copy"));
    const std::mutex *copy_lock = s->skin_pose->rest_lock.get();
    held.reset();  // (the job is done)
    em = r569_blink(ed, c.body, 0.75f);
    CHECK(em != nullptr);
    if (!em) return;
    p0 = pose_counts_this_thread();
    s = mine.shell(*em, 1.0f, 0, 1.0f);
    CHECK((pose_counts_this_thread() - p0).outline_shells == 0u);
    CHECK(s && s->skin_pose && s->skin_pose->rest.get() == copy && s->skin_pose->rest_lock.get() == copy_lock);  // (in place, on the copy, under the copy's lock)
    CHECK(s && s->skin_pose && r569_is_fresh_hull(*s, *em, "Spine", "in place after the copy"));
  });
}

/* ===================================================================== */
/* Round 646 (task 0628): skin weight transfer with no holes to fill      */
/* ===================================================================== */

static void tests_round646() {
  test("round 646: Transfer Weights copies every group from the surface and keeps the target's custom groups", [] {
    Mesh source;
    source.add_vert({0, 0, 0});
    source.add_vert({8, 0, 0});
    source.add_vert({0, 8, 0});
    source.add_face({0, 1, 2});
    source.vertex_groups = {{"Low", {1.0f, 0.0f, 0.0f}}, {kInpaintMask, {1.0f, 1.0f, 1.0f}},
                            {"High", {0.0f, 0.5f, 1.0f}}, {"Side", {0.0f, 0.5f, 0.0f}}, {"Zero", {0.0f, 0.0f, 0.0f}}};
    Mesh target;
    target.add_vert({2, 1, 0.0625f});
    target.add_vert({4, 2, 0.0625f});
    target.add_vert({1, 4, 0.0625f});
    // Start the face at a different corner so the transfer finds surface points instead of reusing vertex indices.
    target.add_face({1, 2, 0});
    target.vertex_groups = {{"Custom", {0.125f, 0.25f, 0.75f}}, {"High", {1.0f, 1.0f, 1.0f}}, {kInpaintMask, {0.5f, 0.0f, 0.25f}}};
    const std::vector<VertexGroup> original = target.vertex_groups;
    // Each target's projection lies inside the triangle. Its barycentric weights are 1 - (x+y)/8, x/8 and y/8.
    const std::vector<VertexGroup> expected = {{"Custom", original[0].weights}, {"High", {0.25f, 0.5f, 0.5625f}},
                                               {kInpaintMask, original[2].weights}, {"Low", {0.625f, 0.25f, 0.375f}},
                                               {"Side", {0.125f, 0.25f, 0.0625f}}, {"Zero", {0.0f, 0.0f, 0.0f}}};
    std::atomic<float> progress{0.0f};
    std::atomic<bool> cancel{true};
    InpaintOptions opts;
    opts.progress = &progress;
    opts.cancel = &cancel;
    InpaintReport report;
    report.known = 17;
    std::string err;
    CHECK(!transfer_skin_weights(source, target, opts, &report, &err));
    CHECK(progress.load() == 0.02f && report.known == 17 && err.empty());
    CHECK(target.vertex_groups.size() == original.size());
    for (size_t g = 0; g < std::min(target.vertex_groups.size(), original.size()); g++) {
      CHECK(target.vertex_groups[g].name == original[g].name);
      CHECK(target.vertex_groups[g].weights == original[g].weights);
    }

    cancel.store(false);
    CHECK(transfer_skin_weights(source, target, opts, &report, &err));
    CHECK(err.empty() && progress.load() == 1.0f);
    CHECK(report.known == 3 && report.inpainted == 0 && report.fallback == 0 && report.groups == 3);
    CHECK(std::string(report.solver).empty() && report.converged && report.ms >= 0.0);
    CHECK(target.vertex_groups.size() == expected.size());
    for (size_t g = 0; g < std::min(target.vertex_groups.size(), expected.size()); g++) {
      const VertexGroup &got = target.vertex_groups[g];
      CHECK(got.name == expected[g].name);
      CHECK(got.weights == expected[g].weights);
    }

    if (target.find_group(kInpaintMask) < 0) return;
    target.vertex_groups[(size_t)target.find_group(kInpaintMask)].weights = {1.0f, 1.0f, 1.0f};
    progress.store(0.0f);
    CHECK(!transfer_skin_weights(source, target, opts, &report, &err));
    CHECK(err.find("no vertex lies near the source") != std::string::npos && progress.load() == 0.0f);
    CHECK(report.known == 3 && r81_weight(target, "High", 2) == 0.5625f);
  });

  test("round 646: inpainting preserves trusted weights at float precision and counts only groups above the cutoff", [] {
    Mesh mesh;
    mesh.add_vert({0, 0, 0});
    mesh.add_vert({1, 0, 0});
    mesh.add_vert({0.5f, 1, 0});
    mesh.add_vert({2, 2, 2});  // A loose vertex can also be trusted.
    mesh.add_face({0, 1, 2});
    const float cutoff = 1e-12f;
    const std::vector<std::vector<float>> before = {{0.18750001f, 0.33333334f, 0.0f, 0.375f}, {-0.25f, 1.125f, 0.0f, 0.125f},
                                                    {cutoff, std::nextafter(cutoff, 0.0f), 0.0f, 0.0f},
                                                    {0.0f, std::nextafter(cutoff, 1.0f), 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f},
                                                    {-0.25f, -0.5f, -0.125f, -0.75f}};
    std::vector<std::vector<float>> weights = before;
    const std::vector<uint8_t> known = {1, 2, 255, 128};
    std::atomic<float> progress{0.0f};
    std::atomic<bool> cancel{false};
    InpaintOptions opts;
    opts.progress = &progress;
    opts.cancel = &cancel;
    opts.smooth = 2;
    InpaintReport report;
    std::string err;
    CHECK(skinweights::inpaint(mesh, known, weights, true, opts, &report, &err));
    CHECK(err.empty() && progress.load() == 1.0f);
    CHECK(report.known == 4 && report.inpainted == 0 && report.fallback == 0 && report.groups == 3);
    CHECK(std::string(report.solver).empty() && report.converged && report.ms >= 0.0);
    CHECK(weights == before);

    CHECK(skinweights::inpaint(mesh, {1, 0, 1, 0}, weights, false, opts, &report, &err));
    CHECK(err.empty() && progress.load() == 1.0f);
    CHECK(report.known == 2 && report.inpainted == 1 && report.fallback == 1 && report.groups == 2);
    CHECK(*report.solver && report.converged && report.ms >= 0.0);
    for (size_t g = 0; g < before.size(); g++) {
      CHECK(weights[g][0] == before[g][0] && weights[g][2] == before[g][2] && weights[g][3] == before[g][3]);
    }
    CHECK(weights[0][1] > 0.0f && weights[0][1] < before[0][0]);

    weights = before;
    progress.store(0.0f);
    CHECK(skinweights::inpaint(mesh, {0, 0, 0, 0}, weights, true, opts, &report, &err));
    CHECK(err.empty() && progress.load() == 1.0f);
    CHECK(report.known == 0 && report.inpainted == 0 && report.fallback == 4 && report.groups == 3);
    CHECK(std::string(report.solver).empty() && report.converged && weights == before);

    cancel.store(true);
    progress.store(0.0f);
    report.known = 17;
    CHECK(!skinweights::inpaint(mesh, known, weights, true, opts, &report, &err));
    CHECK(err.empty() && progress.load() == 0.02f && report.known == 17 && weights == before);
  });
}

/* ===================================================================== */
/* Round 656 (task 0638): partially trusted weights and Preview transport */
/* ===================================================================== */

static void tests_round656() {
  test("round 656: Transfer Weights fills the masked part of the skin and keeps a detached vertex's surface match", [] {
    Mesh source;
    source.add_vert({0, 0, 0});
    source.add_vert({8, 0, 0});
    source.add_vert({0, 8, 0});
    source.add_face({0, 1, 2});
    source.vertex_groups = {{"Low", {1, 1, 0}}, {"High", {0, 0, 1}}, {"Unused", {0, 0, 0}}, {kInpaintMask, {1, 1, 1}}};
    Mesh target;
    target.add_vert({1, 1, 0.0625f});
    target.add_vert({3, 1, 0.0625f});
    target.add_vert({2, 3, 0.0625f});
    target.add_vert({4, 2, 0.0625f});
    target.add_face({0, 1, 2});
    const std::vector<float> mask = {0.5f, 0, 1, 1};
    const std::vector<float> custom = {0, 0.25f, 0.5f, 0.75f};
    target.vertex_groups = {{kInpaintMask, mask}, {"Custom", custom}};

    std::atomic<float> progress{0.0f};
    InpaintOptions opts;
    opts.progress = &progress;
    InpaintReport report;
    std::string error;
    const bool ok = transfer_skin_weights(source, target, opts, &report, &error);
    std::printf("    transfer: %zu trusted, %zu solved, %zu fallback, %zu active groups (%s) %s\n",
                report.known, report.inpainted, report.fallback, report.groups, report.solver, error.c_str());
    CHECK(ok && error.empty() && progress.load() == 1.0f);
    if (!ok) return;
    CHECK(report.known == 2 && report.inpainted == 1 && report.fallback == 1 && report.groups == 2);
    CHECK(*report.solver && report.converged && report.ms >= 0.0);
    CHECK(target.groups_fit() && target.vertex_groups.size() == 5);
    const int mask_group = target.find_group(kInpaintMask), custom_group = target.find_group("Custom");
    CHECK(mask_group == 0 && target.vertex_groups[0].weights == mask);
    CHECK(custom_group == 1 && target.vertex_groups[1].weights == custom);
    // Low and High vary with Y. Both trusted anchors agree, so their connected hole takes the same weights.
    for (size_t v : {0u, 1u}) {
      CHECK(r81_weight(target, "Low", v) == 0.875f && r81_weight(target, "High", v) == 0.125f);
    }
    CHECK_NEAR(r81_weight(target, "Low", 2), 0.875f, 1e-6f);
    CHECK_NEAR(r81_weight(target, "High", 2), 0.125f, 1e-6f);
    CHECK(r81_weight(target, "Low", 3) == 0.75f && r81_weight(target, "High", 3) == 0.25f);
    for (size_t v = 0; v < target.vert_count(); v++) {
      CHECK(r81_weight(target, "Unused", v) == 0.0f);
      CHECK_NEAR(r81_weight(target, "Low", v) + r81_weight(target, "High", v), 1.0f, 1e-6f);
    }
  });

  test("round 656: Preview Play, ruler scrub and resume, and console Play use the editor clock", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    ed.set_clock_for_test(9000.0);
    std::remove(resolve_asset_path("Assets/Animations/R656PreviewClock.anim").c_str());
    GameObject *root = ed.scene().create("R656Rig");
    GameObject *bone = ed.scene().create("Slider", root);
    bone->add<Bone>();
    ed.command("select R656Rig");
    ed.mark_changed_for_test("R656 preview fixture");
    ed.command("layout Animation");
    ed.command("anim new R656PreviewClock");
    ed.command("anim key Slider Position 0 0 0");
    ed.command("anim key Slider Position 0 60 6");
    ed.command("anim interp Slider Position 0 0 linear");
    ed.command("anim frame 10");
    r34_steps(ed, 3);

    Recti play, ruler;
    const bool ready = ed.button_rect_for_test("anim:Play", play) && ed.button_rect_for_test("anim_ruler", ruler);
    CHECK(ready && ed.anim_clip_for_test() && ed.anim_clip_for_test()->frame_rate == 60.0f);
    if (!ready || !ed.anim_clip_for_test()) return;
    const auto expect = [&](const char *stage, float frame) {
      std::printf("    %s: frame %.4f (want %.4f), bone X %.4f\n", stage, ed.anim_frame_for_test(), frame, bone->local().position.x);
      CHECK_NEAR(ed.anim_frame_for_test(), frame, 1e-3f);
      CHECK_NEAR(bone->local().position.x, frame * 0.1f, 1e-4f);
    };
    r34_click(ed, play.x + play.w / 2, play.y + play.h / 2);
    CHECK(ed.anim_for_test().playing && ed.anim_preview_for_test());
    ed.set_clock_for_test(9000.25);
    ed.step_frame_headless();
    expect("toolbar Play after 15 frames", 25.0f);
    r34_steps(ed, 2);
    expect("toolbar Play with clock held", 25.0f);

    const int y = ruler.y + ruler.h / 2;
    const int first = ruler.x + ruler.w / 3, last = ruler.x + ruler.w / 2;
    const float scrubbed = std::round(ed.anim_frame_at_for_test(last));
    CHECK(scrubbed > 25.0f && scrubbed + 7.5f < 60.0f);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, first, y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, first, y)});
    CHECK(!ed.anim_for_test().playing && ed.anim_for_test().scrub_resume);
    ed.set_clock_for_test(9004.25);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, last, y)});
    expect("ruler held during a long clock step", scrubbed);
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, last, y)});
    CHECK(ed.anim_for_test().playing && !ed.anim_for_test().scrub_resume);
    ed.set_clock_for_test(9004.375);
    ed.step_frame_headless();
    expect("ruler resumes by 7.5 frames", scrubbed + 7.5f);
    r34_click(ed, play.x + play.w / 2, play.y + play.h / 2);
    CHECK(!ed.anim_for_test().playing);
    ed.set_clock_for_test(9010.0);
    ed.step_frame_headless();
    expect("toolbar Pause holds the pose", scrubbed + 7.5f);

    ed.command("anim frame 45");
    ed.command("anim play");
    ed.set_clock_for_test(9010.5);
    ed.step_frame_headless();
    expect("console Play wraps past frame 60", 15.0f);
    ed.command("anim stop");
    ed.set_clock_for_test(9012.0);
    ed.step_frame_headless();
    CHECK(!ed.anim_for_test().playing);
    expect("console Stop holds the pose", 15.0f);
  });
}

static void tests_round657() {
  test("round 657: dense shape keys keep mesh order and the first authored and camera weights", [] {
    Mesh m;
    m.positions = {Vec3(0.0f)};
    m.shape_keys = {
        {"Smile", {Vec3(4.0f, 0.0f, 0.0f)}},
        {"Cheek", {Vec3(0.0f, 8.0f, 0.0f)}},
        {"Correction", {Vec3(0.0f, 0.0f, 2.0f)}},
        {"Cancelled", {Vec3(0.0f, 0.0f, 4.0f)}},
        {"MissingDelta", {}},
        {"Silent", {Vec3(1.0f, 1.0f, 1.0f)}},
        {"Unweighted", {Vec3(1.0f, 1.0f, 1.0f)}},
    };
    MeshRenderer renderer;
    renderer.shape_weights = {{"Cheek", -0.25f}, {"Smile", 0.5f}, {"Smile", 9.0f}, {"Cancelled", 0.75f},
                              {"MissingDelta", 1.0f}, {"Silent", 0.0f}, {"Silent", 1.0f}};
    renderer.view_weights = {{"Correction", 1.5f}, {"Smile", 0.25f}, {"Smile", 9.0f}, {"Cancelled", -0.75f},
                             {"MissingDelta", 1.0f}, {"Silent", 0.0f}, {"Silent", 1.0f}};
    // Both weight lists are long enough to be indexed independently.
    for (int i = 0; i < 40; ++i) {
      const std::string name = "Unused" + std::to_string(i);
      m.shape_keys.push_back({name, {Vec3(1.0f, 1.0f, 1.0f)}});
      renderer.shape_weights.emplace_back(name, 0.0f);
      renderer.view_weights.emplace_back(name, 0.0f);
    }

    const auto expect = [&](bool view, const Vec3 &position,
                            std::initializer_list<std::pair<const char *, float>> ordered_weights) {
      uint64_t expected_hash = kFnvBasis;
      for (const auto &entry : ordered_weights) {
        uint32_t bits;
        std::memcpy(&bits, &entry.second, sizeof(bits));
        expected_hash = (fnv1a_str(entry.first, expected_hash) ^ bits) * kFnvPrime;
      }
      CHECK(shape_key_hash(m, &renderer, view) == expected_hash);
      std::vector<Vec3> positions = m.positions;
      apply_shape_keys(m, &renderer, positions, view);
      CHECK(positions[0].x == position.x && positions[0].y == position.y && positions[0].z == position.z);
    };
    expect(false, Vec3(2.0f, -2.0f, 3.0f), {{"Smile", 0.5f}, {"Cheek", -0.25f}, {"Cancelled", 0.75f}});
    expect(true, Vec3(3.0f, -2.0f, 3.0f), {{"Smile", 0.75f}, {"Cheek", -0.25f}, {"Correction", 1.5f}});

    std::swap(m.shape_keys[0], m.shape_keys[1]);
    expect(true, Vec3(3.0f, -2.0f, 3.0f), {{"Cheek", -0.25f}, {"Smile", 0.75f}, {"Correction", 1.5f}});
    renderer.set_shape_weight("Smile", -0.5f);
    renderer.view_weights.front().second = 0.5f;
    expect(true, Vec3(-1.0f, -2.0f, 1.0f), {{"Cheek", -0.25f}, {"Smile", -0.25f}, {"Correction", 0.5f}});
    m.shape_keys[0].name = "RenamedCheek";
    m.shape_keys.erase(m.shape_keys.begin() + 2);
    expect(true, Vec3(-1.0f, 0.0f, 0.0f), {{"Smile", -0.25f}});
  });

  test("round 657: a single shape key keeps its sparse weights and open edit preview", [] {
    Mesh m;
    m.positions = {Vec3(0.0f)};
    m.shape_keys = {{"Blink", {Vec3(4.0f, 0.0f, 0.0f)}}};
    MeshRenderer renderer;
    renderer.shape_weights = {{"Blink", 0.25f}, {"Blink", 0.75f}};
    renderer.view_weights = {{"Blink", -0.25f}};
    const auto expect_x = [&](const MeshRenderer *mr, bool view, float want) {
      std::vector<Vec3> positions = m.positions;
      apply_shape_keys(m, mr, positions, view);
      CHECK(positions[0].x == want);
    };
    expect_x(&renderer, false, 1.0f);
    expect_x(&renderer, true, 0.0f);
    CHECK(shape_key_hash(m, &renderer, true) == 0);

    m.edit_basis = m.positions;
    m.edit_shape = "Blink";
    m.positions[0].x = 8.0f;
    const uint64_t edit_hash = fnv1a_str("Blink");
    CHECK(shape_key_hash(m, &renderer, true) == edit_hash);
    expect_x(&renderer, false, 2.0f);
    expect_x(&renderer, true, 0.0f);
    expect_x(nullptr, false, 8.0f);
    m.edit_show_full = true;
    CHECK(shape_key_hash(m, &renderer, true) == (edit_hash ^ 0x51u) * kFnvPrime);
    expect_x(&renderer, true, 8.0f);
  });
}

static void tests_round660() {
  test("round 660: dense skins spread verification across requests and recover a direct bone rename", [] {
    constexpr size_t skin_count = 12;
    constexpr int interval = 64, requests = 3 * interval;
    const bool verify = std::getenv("BLENDITY_RENDER_CACHE_VERIFY") != nullptr;
    Scene scene;
    const R469Char character = r469_build(scene, true);
    // Each skin has its own cache. The tip weights and empty dense groups make a check walk real weight arrays.
    const MeshPtr mesh = r469_tube(0, 2, 3, 256, {"Head", "Spine", "Arm", "Tail"}, [](size_t group, float y) {
      if (group == 0) return y > 2.95f ? 1.0f : 0.0f;
      return group == 1 && y <= 2.95f ? 1.0f : 0.0f;
    }, true);
    std::array<GameObject *, skin_count> objects{};
    std::array<SkinModifier *, skin_count> skins{};
    for (size_t i = 0; i < skin_count; i++) {
      objects[i] = r469_skinned(scene, "Dense Skin " + std::to_string(i), character.chr, mesh, character.rig->name);
      skins[i] = objects[i]->get<SkinModifier>();
    }
    r469_pose(character);
    std::array<uint64_t, skin_count> keys{};
    for (size_t i = 0; i < skin_count; i++) keys[i] = skins[i]->modifier_dependency_hash();
    CHECK(std::all_of(keys.begin(), keys.end(), [](uint64_t key) { return key != 0; }));

    std::array<int, skin_count> first_check{}, last_check{}, check_count{};
    bool valid_counts = true, gaps_in_budget = true, unchanged_keys = true;
    const PoseCounts before = pose_counts_this_thread();
    for (int ask = 1; ask <= requests; ask++) {
      for (size_t i = 0; i < skin_count; i++) {
        const PoseCounts previous = pose_counts_this_thread();
        unchanged_keys &= skins[i]->modifier_dependency_hash() == keys[i];
        const PoseCounts change = r469_since(previous);
        valid_counts &= change.skin_keys + change.skin_keys_kept == 1;
        if (change.skin_keys == 0) continue;
        check_count[i]++;
        if (first_check[i] == 0) first_check[i] = ask;
        gaps_in_budget &= ask - last_check[i] <= (verify ? 1 : interval);
        last_check[i] = ask;
      }
    }
    const std::set<int> phases(first_check.begin(), first_check.end());
    const int checks_per_skin = verify ? requests : requests / interval;
    std::printf("    %zu phases for %zu skins, %d requests each (%s)\n", phases.size(), skin_count, requests, verify ? "explicit verify" : "ordinary");
    CHECK(unchanged_keys && valid_counts && gaps_in_budget);
    CHECK(phases.count(0) == 0 && phases.size() == (verify ? 1 : skin_count));
    CHECK(std::all_of(check_count.begin(), check_count.end(), [&](int count) { return count == checks_per_skin; }));
    CHECK(std::all_of(last_check.begin(), last_check.end(), [&](int last) { return requests - last < (verify ? 1 : interval); }));
    const PoseCounts stable = r469_since(before);
    CHECK(stable.skin_keys_stale == 0 && stable.skin_deforms == 0 && stable.skin_bindings == 0);

    const Mesh *posed = objects.front()->evaluated_mesh();
    CHECK(posed && posed->positions != mesh->positions);
    if (!posed) return;
    const std::vector<Vec3> old_positions = posed->positions;
    character.head->name = "HeadRenamedDirectly";  // Bypass the scene change counter on purpose.
    std::array<int, skin_count> repaired{};
    bool stale_counts = true;
    for (int ask = 1; ask <= (verify ? 1 : interval); ask++) {
      for (size_t i = 0; i < skin_count; i++) {
        if (repaired[i] != 0) continue;
        const PoseCounts previous = pose_counts_this_thread();
        const bool changed = skins[i]->modifier_dependency_hash() != keys[i];
        stale_counts &= r469_since(previous).skin_keys_stale == (changed ? 1u : 0u);
        if (changed) repaired[i] = ask;
      }
    }
    const auto slowest = std::max_element(repaired.begin(), repaired.end());
    std::printf("    slowest skin repaired in %d requests\n", *slowest);
    CHECK(stale_counts && std::all_of(repaired.begin(), repaired.end(), [](int ask) { return ask > 0; }));
    CHECK(r469_agrees(*objects.front(), "after the direct rename") && objects.front()->evaluated_mesh()->positions != old_positions);
  });

  test("round 660: moving a bone reuses the binding, and versioned weight edits update the pose on the first request", [] {
    Scene scene;
    const R469Char character = r469_build(scene, true, true);
    r469_pose(character);
    const Mesh *original = character.body->evaluated_mesh();
    CHECK(original && original->skin_pose && original->skin_pose->binding);
    if (!original || !original->skin_pose) return;
    const std::vector<Vec3> original_positions = original->positions;
    const auto binding = original->skin_pose->binding;

    const PoseCounts before_move = pose_counts_this_thread();
    character.spine->set_local_rotation(Quat::axis_angle({0, 0, 1}, -0.8f));
    const Mesh *moved = character.body->evaluated_mesh();
    const PoseCounts motion = r469_since(before_move);
    CHECK(moved && moved->skin_pose && moved->positions != original_positions && moved->skin_pose->binding == binding);
    CHECK(motion.skin_keys == 1 && motion.skin_deforms == 1 && motion.skin_bindings == 0 && motion.skin_keys_stale == 0);
    CHECK(r469_agrees(*character.body, "after moving the spine"));
    if (!moved) return;
    const std::vector<Vec3> moved_positions = moved->positions;

    Mesh &base = *mesh_make_mutable(character.body->mesh_filter()->mesh);
    for (float &weight : base.vertex_groups[1].weights) weight *= 0.5f;
    base.touch();
    const PoseCounts before_weights = pose_counts_this_thread();
    const Mesh *weighted = character.body->evaluated_mesh();
    const PoseCounts weights = r469_since(before_weights);
    CHECK(weighted && weighted->skin_pose && weighted->positions != moved_positions && weighted->skin_pose->binding != binding);
    CHECK(weights.skin_keys == 1 && weights.skin_deforms == 1 && weights.skin_bindings == 1 && weights.skin_keys_stale == 0);
    CHECK(r469_agrees(*character.body, "after editing the weights"));
  });
}

static void tests_round661() {
  test("round 661: moving a bone changes the skin key exactly when its group has a positive finite weight", [] {
    Scene scene;
    const R469Char character = r469_build(scene, true);
    MeshPtr mesh = r469_tube(0, 2, 3, 4, {"Head"}, [](size_t, float) { return 0.0f; }, false);
    GameObject *object = r469_skinned(scene, "Weight Edges", character.chr, mesh, character.rig->name);
    const SkinModifier *skin = object->get<SkinModifier>();
    std::vector<float> &weights = mesh->vertex_groups.front().weights;

    const auto compare = [&](size_t count, size_t index, uint32_t bits) {
      weights.assign(count, 0.0f);
      if (index < count) std::memcpy(&weights[index], &bits, sizeof(bits));
      bool expected = false;
      for (float w : weights) {
        if (!(w > 0.0f) || !finite_bits(w)) continue;
        expected = true;
        break;
      }
      mesh->touch();
      character.head->set_local_position({0, 1, 0});
      const uint64_t before = skin->modifier_dependency_hash();
      character.head->set_local_position({0.25f, 1, 0});
      const uint64_t after = skin->modifier_dependency_hash();
      const bool changed = before != after;
      if (changed != expected || before == 0 || after == 0)
        std::printf("    %zu weights, 0x%08x at %zu: expected dependency %d, got %d\n", count, (unsigned)bits, index, (int)expected, (int)changed);
      CHECK(before != 0 && after != 0 && changed == expected);
    };

    compare(0, 0, 0);
    // Read the encodings at runtime so the reference float comparison uses the active subnormal mode.
    const volatile uint32_t encodings[] = {
        0x00000000u, 0x80000000u, 0x3f800000u, 0xbf800000u,
        0x00000001u, 0x007fffffu, 0x80000001u, 0x807fffffu,
        0x00800000u, 0x80800000u, 0x7f7fffffu, 0xff7fffffu,
        0x7f800000u, 0xff800000u, 0x7f800001u, 0x7fc00000u, 0xffc00000u};
    const size_t sizes[] = {1, 4, 5, 15, 16, 19, 20, 21, 35, 36, 37, 48};
    for (size_t count : sizes) {
      const std::set<size_t> placements{0, 3, 4, 15, 16, 19, 20, 35, 36, count - 1};
      for (size_t index : placements) {
        if (index >= count) continue;
        for (const volatile uint32_t &encoding : encodings) compare(count, index, encoding);
      }
    }
  });

  test("round 661: sparse tail weights preserve the pose, binding reuse and recovery after a raw bone rename", [] {
    Scene scene;
    const R469Char character = r469_build(scene, true);
    MeshPtr mesh = r469_tube(0, 2, 3, 4, {"Head", "Spine"}, [](size_t group, float) { return group == 1 ? 1.0f : 0.0f; }, true);
    mesh->vertex_groups.front().weights.back() = 1.0f;
    mesh->touch();
    GameObject *object = r469_skinned(scene, "Sparse Weight", character.chr, mesh, character.rig->name);
    const SkinModifier *skin = object->get<SkinModifier>();

    r469_pose(character);
    const Mesh *first = object->evaluated_mesh();
    CHECK(first && first->skin_pose && first->skin_pose->binding && r469_agrees(*object, "with one tail weight"));
    if (!first || !first->skin_pose || !first->skin_pose->binding) return;
    const std::vector<Vec3> first_positions = first->positions;
    const auto binding = first->skin_pose->binding;
    const PoseCounts before_move = pose_counts_this_thread();
    character.head->set_local_rotation(Quat::axis_angle({0, 1, 0}, -0.7f));
    const Mesh *moved = object->evaluated_mesh();
    const PoseCounts motion = r469_since(before_move);
    CHECK(moved && moved->skin_pose && moved->skin_pose->binding == binding && moved->positions != first_positions);
    CHECK(motion.skin_bindings == 0 && motion.skin_deforms == 1 && r469_agrees(*object, "after moving the sparse bone"));
    if (!moved) return;
    const std::vector<Vec3> moved_positions = moved->positions;

    Mesh &base = *mesh_make_mutable(object->mesh_filter()->mesh);
    std::vector<float> &head_weights = base.vertex_groups.front().weights;
    head_weights.back() = 0.0f;
    head_weights[head_weights.size() - 2] = 1.0f;
    base.touch();
    const PoseCounts before_edit = pose_counts_this_thread();
    const Mesh *edited = object->evaluated_mesh();
    const PoseCounts edit = r469_since(before_edit);
    CHECK(edited && edited->skin_pose && edited->skin_pose->binding != binding && edited->positions != moved_positions);
    CHECK(edit.skin_keys == 1 && edit.skin_bindings == 1 && edit.skin_keys_stale == 0 && r469_agrees(*object, "after the versioned weight edit"));
    if (!edited) return;
    const std::vector<Vec3> edited_positions = edited->positions;

    const bool verify = std::getenv("BLENDITY_RENDER_CACHE_VERIFY") != nullptr;
    const uint64_t kept = skin->modifier_dependency_hash();
    const PoseCounts before_checks = pose_counts_this_thread();
    bool stable = true;
    for (int ask = 0; ask < 64; ++ask) stable &= skin->modifier_dependency_hash() == kept;
    const PoseCounts checks = r469_since(before_checks);
    CHECK(stable && checks.skin_keys == (verify ? 64u : 1u) && checks.skin_keys_kept == (verify ? 0u : 63u));
    CHECK(checks.skin_keys_stale == 0 && checks.skin_deforms == 0 && checks.skin_bindings == 0);

    character.head->name = "HeadChangedWithoutAnEdit";
    const PoseCounts before_rename = pose_counts_this_thread();
    bool repaired = false;
    for (int ask = 0; ask < (verify ? 1 : 64) && !repaired; ++ask) repaired = skin->modifier_dependency_hash() != kept;
    CHECK(repaired && r469_since(before_rename).skin_keys_stale == 1);
    const Mesh *renamed = object->evaluated_mesh();
    CHECK(renamed && renamed->positions != edited_positions && r469_agrees(*object, "after recovery from an unversioned rename"));
  });
}

static void tests_round672() {
  test("round 672 CPU shadow buckets preserve exact depth and only rebuild a stationary layer for changed inputs", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("viewport device cpu");
    ed.command("shading shaded");
    ed.command("camera 3 2 4 0 0 0");
    ed.set_render_cache_verify(false);
    ed.scene().render.shadow_resolution = 256;
    ed.scene().for_each([](GameObject &g) {
      if (auto *mr = g.get<MeshRenderer>()) mr->cast_shadows = false;
    });
    const auto box = primitives::cube();
    auto add = [&](const char *name) {
      GameObject *g = ed.scene().create(name);
      g->add<MeshFilter>()->mesh = box;
      g->add<MeshRenderer>()->materials = {make_material(name, {0.7f, 0.7f, 0.7f})};
      return g;
    };
    GameObject *anchor = add("Fixed shadow edge"), *mover = add("Moving shadow edge"), *inner = add("Inner shadow caster");
    inner->set_local_scale({0.25f, 0.25f, 0.25f});
    auto direction = [&] {
      for (const auto &light : ed.make_lighting_for_test().lights)
        if (light.type == RenderLight::Directional && light.shadows) return light.direction;
      CHECK(false);
      return Vec3(0, -1, 0);
    };
    auto draw_items = [&] {
      std::vector<DrawItem> items;
      for (const GameObject *g : {anchor, mover, inner}) {
        const MeshRenderer *mr = g->get<MeshRenderer>();
        if (!mr->cast_shadows) continue;
        DrawItem it;
        it.mesh = &box->render_mesh();
        it.model = g->world_matrix();
        it.materials = &mr->materials;
        it.id = (uint32_t)g->id;
        items.push_back(it);
      }
      return items;
    };
    auto equal_projection = [](const Mat4 &a, const Mat4 &b) {
      return std::memcmp(a.m, b.m, sizeof(a.m)) == 0;
    };
    auto fixed_frame = [](Vec3 snapped_center, float bucket_radius) {
      // The ideal center residual is sqrt(3) half-steps, with the specified floating-point slack.
      const float root_three = std::sqrt(3.0f);
      const Vec3 half(bucket_radius * (1.0f + root_three / 32.0f + 0.001f) / root_three);
      return AABB{snapped_center - half, snapped_center + half};
    };
    auto compare_full = [&](const AABB &frame, bool require_coverage = true) {
      const auto items = draw_items();
      const ShadowMap &map = ed.shadow_map_for_test();
      CHECK(map.valid() && map.size == ed.scene().render.shadow_resolution);
      if (!map.valid()) return;
      const Vec3 sun = direction();
      ShadowMap full;
      render_shadow_map(full, items, sun, frame, map.size);
      const bool same_projection = full.valid() && equal_projection(map.view_proj, full.view_proj);
      if (!same_projection) {
        for (int i = 0; i < 16; ++i)
          if (std::memcmp(&map.view_proj.m[i], &full.view_proj.m[i], sizeof(float)) != 0)
            std::printf("    shadow projection element %d: viewport %a, reference %a\n", i,
                        (double)map.view_proj.m[i], (double)full.view_proj.m[i]);
      }
      CHECK(same_projection);
      CHECK(map.depth.size() == full.depth.size() && !full.depth.empty() &&
            std::memcmp(map.depth.data(), full.depth.data(), full.depth.size() * sizeof(float)) == 0);
      if (!require_coverage) return;
      CHECK(std::any_of(full.depth.begin(), full.depth.end(), [](float d) { return d < 1.0f; }));
      for (const auto &it : items) {
        const AABB b = it.mesh->bounds.transformed(it.model);
        for (int corner = 0; corner < 8; ++corner) {
          const Vec3 p(corner & 1 ? b.max.x : b.min.x, corner & 2 ? b.max.y : b.min.y, corner & 4 ? b.max.z : b.min.z);
          const Vec4 clip = map.view_proj * Vec4(p, 1.0f);
          CHECK(std::fabs(clip.x) <= clip.w && std::fabs(clip.y) <= clip.w && clip.z >= 0.0f && clip.z <= clip.w);
        }
      }
    };
    auto move = [&](float x) {
      mover->set_local_position({x, 0, 0});
      ed.step_frame_headless();
    };
    auto compare_bucket = [&](int expected_x, int expected_radius) {
      // Check the hand-derived bucket indices, then reproduce the binary32 frame from runtime bounds.
      // A constant-folded radius can differ from the viewport's runtime pow under MSVC /fp:fast.
      AABB bounds;
      for (const auto &it : draw_items()) bounds.add(it.mesh->bounds.transformed(it.model));
      const float raw_radius = std::max(0.5f, length(bounds.extent()));
      const float exponent = std::ceil(std::log(raw_radius) / std::log(1.1f));
      const float radius = std::pow(1.1f, exponent);
      const float step = radius / 16.0f;
      const Vec3 center = bounds.center();
      const Vec3 cells(std::round(center.x / step), std::round(center.y / step), std::round(center.z / step));
      CHECK(exponent == (float)expected_radius && cells == Vec3((float)expected_x, 0, 0));
      compare_full(fixed_frame(cells * step, radius));
    };
    move(0.44f);
    move(0.45f);
    const auto warm_layer = ed.shadow_layer_renders_for_test();
    CHECK(warm_layer > 0);
    compare_bucket(3, 1);
    const auto first_depth = ed.shadow_map_for_test().depth;
    move(0.47f);  // the center changes from 0.225 to 0.235, still below the 0.240625 boundary
    CHECK(ed.shadow_layer_renders_for_test() == warm_layer && ed.shadow_map_for_test().depth != first_depth);
    compare_bucket(3, 1);
    move(0.51f);
    CHECK(ed.shadow_layer_renders_for_test() == warm_layer + 1);
    compare_bucket(4, 1);
    move(0.46f);
    CHECK(ed.shadow_layer_renders_for_test() == warm_layer + 1);  // revisit the first static-layer entry
    compare_bucket(3, 1);

    auto changed = [&](float x) {
      const auto before = ed.shadow_layer_renders_for_test();
      move(x);
      CHECK(ed.shadow_layer_renders_for_test() == before + 1);
      compare_bucket(3, 1);
    };
    auto mat = anchor->get<MeshRenderer>()->materials.front();
    mat->surface = (int)MaterialSurface::Cutout;
    mat->touch();
    changed(0.465f);
    inner->get<MeshRenderer>()->cast_shadows = false;
    changed(0.466f);
    GameObject *sun = ed.scene().find_by_name("Directional Light");
    CHECK(sun);
    if (!sun) return;
    sun->set_local_euler({48, 77, 0});
    changed(0.467f);
    ed.scene().render.shadow_resolution = 512;
    changed(0.468f);

    mover->set_local_scale({1.24f, 1.24f, 1.24f});
    move(0.0f);
    compare_bucket(0, 1);
    const auto before_radius = ed.shadow_layer_renders_for_test();
    mover->set_local_scale({1.28f, 1.28f, 1.28f});
    ed.step_frame_headless();
    CHECK(ed.shadow_layer_renders_for_test() == before_radius + 1);
    compare_bucket(0, 2);

    // At a large world offset the projection's float cancellation can no longer prove coverage.
    // The CPU route must use the same residual-based frame the viewport used before this round.
    const Vec3 far(3399823.0f, 0, 0);
    anchor->set_local_position(far);
    mover->set_local_position(far + Vec3(0.5f, 0, 0));
    ed.command("camera 3399826 2 4 3399823 0 0");
    ed.step_frame_headless();
    AABB raw;
    for (const auto &it : draw_items()) raw.add(it.mesh->bounds.transformed(it.model));
    const Vec3 center = raw.center();
    const float raw_radius = std::max(0.5f, length(raw.extent()));
    const float bucket = std::pow(1.1f, std::ceil(std::log(raw_radius) / std::log(1.1f)));
    const float step = bucket / 16.0f;
    const Vec3 snap(std::round(center.x / step) * step, std::round(center.y / step) * step, std::round(center.z / step) * step);
    const Vec3 legacy_half((bucket + length(snap - center)) / std::sqrt(3.0f));
    const AABB legacy{snap - legacy_half, snap + legacy_half};
    CHECK(!equal_projection(shadow_view_proj(direction(), legacy), shadow_view_proj(direction(), fixed_frame(snap, bucket))));
    compare_full(legacy, false);
  });

  test("round 672 CPU shadow rejects recentered local cancellation and F12 keeps tight caster bounds", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("viewport device cpu");
    ed.command("shading shaded");
    ed.command("camera 3 2 4 0 0 0");
    ed.set_render_cache_verify(false);
    ed.scene().render.shadow_resolution = 256;
    ed.scene().for_each([](GameObject &g) {
      if (auto *mr = g.get<MeshRenderer>()) mr->cast_shadows = false;
    });
    GameObject *sun = ed.scene().find_by_name("Directional Light");
    CHECK(sun);
    if (!sun) return;
    sun->set_local_rotation(Quat());
    const Vec3 direction(0, 0, 1);

    const auto cube = primitives::cube();
    auto add_caster = [&](const char *name, Vec3 position, Vec3 scale) {
      GameObject *g = ed.scene().create(name);
      g->add<MeshFilter>()->mesh = cube;
      g->add<MeshRenderer>();
      g->set_local_position(position);
      g->set_local_scale(scale);
      return g;
    };
    const auto *left = add_caster("Shadow left", {-0.25f, 0, 0}, Vec3(0.5f));
    auto *right = add_caster("Shadow right", {0.5f, 0, 0}, {1, 0.5f, 0.5f});
    auto draw_items = [&] {
      std::vector<DrawItem> items;
      for (const GameObject *g : {left, static_cast<const GameObject *>(right)}) {
        DrawItem it;
        it.mesh = &g->get<MeshFilter>()->mesh->render_mesh();
        it.model = g->world_matrix();
        it.id = (uint32_t)g->id;
        items.push_back(it);
      }
      return items;
    };
    const AABB tight{{-0.5f, -0.25f, -0.25f}, {1.0f, 0.25f, 0.25f}};
    const float raw_radius = length(tight.extent());
    const float bucket = std::pow(1.1f, std::ceil(std::log(raw_radius) / std::log(1.1f)));
    const float step = bucket / 16.0f;
    const Vec3 center(std::round(0.25f / step) * step, 0, 0);
    const float sqrt_three = std::sqrt(3.0f);
    const Vec3 legacy_half((bucket + std::fabs(center.x - 0.25f)) / sqrt_three);
    const Vec3 stable_half(bucket * (1.0f + sqrt_three / 32.0f + 0.001f) / sqrt_three);
    const AABB legacy{center - legacy_half, center + legacy_half};
    const AABB stable{center - stable_half, center + stable_half};
    auto same_bits = [](const ShadowMap &a, const ShadowMap &b) {
      return a.valid() && a.size == b.size && !b.depth.empty() && a.depth.size() == b.depth.size() &&
             std::memcmp(a.view_proj.m, b.view_proj.m, sizeof(a.view_proj.m)) == 0 &&
             std::memcmp(a.depth.data(), b.depth.data(), b.depth.size() * sizeof(float)) == 0;
    };

    ed.step_frame_headless();
    ShadowMap stable_reference, legacy_reference;
    render_shadow_map(stable_reference, draw_items(), direction, stable, 256);
    render_shadow_map(legacy_reference, draw_items(), direction, legacy, 256);
    const ShadowMap &stable_map = ed.shadow_map_for_test();
    CHECK(same_bits(stable_map, stable_reference));
    CHECK(std::memcmp(stable_map.view_proj.m, legacy_reference.view_proj.m, sizeof(stable_map.view_proj.m)) != 0);
    if (!stable_map.valid()) return;
    // These world receivers are several texels from silhouette edges for both frames.
    // Compare lit/shadowed coverage while allowing the projections to sample different texels at an edge.
    for (float y : {-0.36f, -0.18f, 0.0f, 0.18f, 0.36f})
      for (float x : {-0.65f, -0.35f, -0.10f, 0.10f, 0.45f, 0.80f, 1.15f}) {
        const Vec3 receiver(x, y, 0.45f);
        const bool expected_shadow = x > -0.5f && x < 1.0f && std::fabs(y) < 0.25f;
        CHECK((stable_map.lookup(receiver, 1.0f) < 0.5f) == expected_shadow);
        CHECK((legacy_reference.lookup(receiver, 1.0f) < 0.5f) == expected_shadow);
      }

    // Keep the world geometry fixed while large local and model terms cancel near the origin.
    constexpr float offset = 4194356.0f;
    auto recentered = primitives::cube();
    for (Vec3 &p : recentered->positions) p = {offset + (p.x + 0.5f), p.y * 0.5f, p.z * 0.5f};
    recentered->touch();
    right->get<MeshFilter>()->mesh = recentered;
    right->set_local_scale(Vec3(1.0f));
    right->set_local_position({-offset, 0, 0});
    ed.step_frame_headless();
    const auto items = draw_items();
    const AABB local = items[1].mesh->bounds;
    AABB combined;
    for (const auto &it : items) combined.add(it.mesh->bounds.transformed(it.model));
    CHECK(local.min.x == offset && local.max.x == offset + 1.0f);
    CHECK(combined.min.x == tight.min.x && combined.min.y == tight.min.y && combined.min.z == tight.min.z);
    CHECK(combined.max.x == tight.max.x && combined.max.y == tight.max.y && combined.max.z == tight.max.z);
    auto right_clip_x = [&](const AABB &frame) {
      const Mat4 mvp = shadow_view_proj(direction, frame) * items[1].model;
      const volatile float scaled_x = mvp.at(0, 0) * local.max.x;  // Separate binary32 multiply and add.
      return std::fabs(scaled_x + mvp.at(0, 3));
    };
    const float stable_edge = right_clip_x(stable), legacy_edge = right_clip_x(legacy);
    std::printf("    recentered right clip x: stable %.6g, legacy %.6g\n", stable_edge, legacy_edge);
    CHECK(stable_edge > 1.0f && legacy_edge <= 1.0f);
    render_shadow_map(legacy_reference, items, direction, legacy, 256);
    const ShadowMap &fallback = ed.shadow_map_for_test();
    CHECK(same_bits(fallback, legacy_reference));
    if (fallback.valid()) CHECK(fallback.lookup({0.875f, 0.0f, 0.45f}, 1.0f) < 0.5f);

    ed.scene().render.width = 64;
    ed.scene().render.height = 48;
    ed.set_async_jobs_for_test(true);
    ed.command("render");
    const AABB *f12 = ed.render_shadow_frame_for_test();
    CHECK(f12 && ed.render_shadow_size_for_test() == 256);
    if (f12) {
      CHECK(f12->min.x == tight.min.x && f12->min.y == tight.min.y && f12->min.z == tight.min.z);
      CHECK(f12->max.x == tight.max.x && f12->max.y == tight.max.y && f12->max.z == tight.max.z);
    }
  });
}

static void tests_animation_0858() {
  auto has = [](Editor &ed, const std::string &prefix, const std::string &part = "") {
    for (const auto &kv : ed.ui_for_test().button_rects)
      if (kv.first.rfind(prefix, 0) == 0 && kv.first.find(part) != std::string::npos && !kv.second.empty()) return true;
    return false;
  };
  test("0858: Rigging and Avatar identify a namesake bone and an incomplete rig cannot generate keys", [=] {
    Editor ed;
    ed.init_headless(1700, 960);
    ed.record_buttons_for_test(true);
    auto *arm = ed.scene().create("Rig858");
    arm->add<Armature>();
    auto *bone = ed.scene().create("Twin858", arm);
    bone->add<Bone>();
    ed.scene().create("Twin858")->add<Bone>();
    ed.mark_changed_for_test("Incomplete rig");
    ed.select_for_test(bone->id, false);
    ed.command("assist on walk");
    ed.command("assist on physics");
    ed.command("assist on footsteps");
    ed.dock_reset_for_test("H(0.500,L(15:0),L(25:0))");
    r34_steps(ed, 4);
    const std::string who = "#" + std::to_string(arm->id) + " Rig858";
    const std::string which = "Bone #" + std::to_string(bone->id) + " Twin858";
    CHECK(has(ed, "rig:context:Rig " + who) && has(ed, "avatar:context:Avatar " + who));
    CHECK(has(ed, "rig:context:" + which) && has(ed, "avatar:context:" + which));
    CHECK(ed.button_disabled_why_for_test("Generate into the Clip").find("legs") != std::string::npos);
    CHECK(ed.button_disabled_why_for_test("Walk Along Path").find("curve") != std::string::npos);
    ed.command("create Curve: Path");
    r34_steps(ed, 3);  // Footsteps takes the selected curve as its path.
    ed.select_for_test(bone->id, false);
    r34_steps(ed, 3);
    CHECK(ed.button_disabled_why_for_test("Walk Along Path").find("legs") != std::string::npos);
    ed.dock_reset_for_test("L(16:0)");
    r34_steps(ed, 4);
    const auto depth = ed.undo_steps_for_test();
    Recti walk;
    CHECK(ed.button_rect_for_test("Walk Cycle", walk));
    CHECK(ed.button_disabled_why_for_test("Walk Cycle").find("legs") != std::string::npos);
    CHECK(ed.button_disabled_why_for_test("Contacts").find("Clip") != std::string::npos);
    if (!walk.empty()) r34_click(ed, walk.x + walk.w / 2, walk.y + walk.h / 2);
    CHECK(!ed.anim_clip_for_test() && ed.undo_steps_for_test() == depth);
    ed.command("assist off walk");
    ed.command("assist off footsteps");
    ed.command("assist off physics");
    r34_steps(ed, 2);
    CHECK(!has(ed, "Walk Cycle") && !has(ed, "Contacts"));
    ed.command("assist on physics");  // Restore the process-wide armature display default.
  });

  test("0858: key one bone, preview, scrub, play, stop and undo without changing its sibling track", [=] {
    Editor ed;
    ed.init_headless(1500, 900);
    ed.record_buttons_for_test(true);
    ed.set_clock_for_test(100.0);
    ed.dock_reset_for_test("L(16:0)");
    auto *rig = ed.scene().create("Pose858");
    rig->add<Armature>();
    auto *hand = ed.scene().create("Hand858", rig);
    hand->add<Bone>();
    ed.scene().create("Other858", rig)->add<Bone>();
    ed.mark_changed_for_test("Two bones");
    ed.command("select Pose858");
    ed.command("anim new Pose858");
    ed.command("anim key Other858 Position 1 60 7");
    ed.command("anim key Hand858 Position 0 0 0");
    ed.command("anim key Hand858 Position 0 60 6");
    ed.command("select Hand858");
    r34_steps(ed, 4);
    auto clip = ed.anim_clip_for_test();
    CHECK(clip && clip->tracks.size() == 2);
    if (!clip) return;
    const auto before = save_clip_text(*clip);
    AnimationClip expected = *clip;
    expected.track("Hand858", "Position", 0).set_key(10, 4);
    const auto depth = ed.undo_steps_for_test();
    ed.command("anim key Hand858 Position 0 10 4");
    ed.command("anim frame 10");
    r34_steps(ed, 2);
    const auto keyed = save_clip_text(*clip);
    CHECK(ed.undo_steps_for_test() == depth + 1 && keyed != before && keyed == save_clip_text(expected));
    CHECK(has(ed, "anim:context:Frame 10", "Clip " + clip->name + "  Root #" + std::to_string(rig->id)));
    CHECK(has(ed, "anim:context:Frame 10", "Bone #" + std::to_string(hand->id) + " Hand858"));
    Recti play, ruler;
    const bool ready = ed.button_rect_for_test("anim:Play", play) && ed.button_rect_for_test("anim_ruler", ruler);
    CHECK(ready);
    if (!ready) return;
    r34_click(ed, play.x + play.w / 2, play.y + play.h / 2);
    CHECK(ed.anim_for_test().playing && ed.anim_preview_for_test());
    CHECK_NEAR(hand->local().position.x, 4.0f, 1e-4f);
    ed.set_clock_for_test(100.25);
    r34_steps(ed, 2);
    CHECK(has(ed, "anim:context:Frame 25  Playing"));
    const int x = ruler.x + ruler.w / 2;
    const float frame = std::round(ed.anim_frame_at_for_test(x));
    r34_click(ed, x, ruler.y + ruler.h / 2);
    CHECK(ed.anim_frame_for_test() == frame && ed.anim_for_test().playing);
    ed.command("anim stop");
    ed.command("anim preview off");
    r34_steps(ed, 2);
    CHECK(!ed.anim_for_test().playing && !ed.anim_preview_for_test() && !ed.anim_record_for_test());
    CHECK_NEAR(hand->local().position.x, 0.0f, 1e-4f);
    CHECK(save_clip_text(*clip) == keyed && ed.undo_steps_for_test() == depth + 1);
    ed.command("undo");
    r34_steps(ed, 2);
    clip = ed.anim_clip_for_test();
    CHECK(clip && save_clip_text(*clip) == before);
  });

  test("0858: zooming the clip leaves Sequencer ticks and scrub positions in sequence frames", [=] {
    Editor ed;
    ed.init_headless(1600, 1050);
    ed.record_buttons_for_test(true);
    ed.dock_reset_for_test("V(0.500,L(16:0),L(17:0))");
    ed.command("select Cube");
    ed.command("anim new Timing858");
    ed.command("anim key . Position 0 60 3");
    ed.command("seq new Sequence858");
    const auto clip = ed.anim_clip_for_test();
    const auto seq = ed.seq_for_test_sequence();
    CHECK(clip && seq);
    if (!clip || !seq) return;
    ed.command("seq add \"" + clip->asset_path + "\" 0 12 Cube");
    CHECK(!seq->tracks.empty() && seq->tracks[0].items.size() == 1 &&
          seq->tracks[0].items[0].clip == clip->asset_path && seq->tracks[0].items[0].target == "Cube" &&
          seq->tracks[0].items[0].name == ed.seq_for_test().selected_name);
    ed.command("anim frame 17");
    ed.command("seq frame 3");
    r34_steps(ed, 4);
    const auto clip_text = save_clip_text(*clip), seq_text = save_sequence_text(*seq);
    const auto depth = ed.undo_steps_for_test();
    Recti anim, seqr;
    const bool ready = ed.button_rect_for_test("anim_ruler", anim) && ed.button_rect_for_test("seq_ruler", seqr);
    CHECK(ready);
    if (!ready) return;
    CHECK(has(ed, "seq:context:Frame 3", "Clip " + clip->asset_path + "  Target Cube"));
    auto wheel = r34_mouse(R34ET::Wheel, anim.x + anim.w / 2, anim.y + anim.h / 2);
    wheel.wheel_y = 1.0f;
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, wheel.x, wheel.y)});
    ed.step_frame_headless({wheel});
    r34_steps(ed, 2);
    CHECK(ed.anim_for_test().view_start > 0);
    Recti tick;
    const bool drawn = ed.button_rect_for_test("seq:tick:30", tick);
    CHECK(drawn);
    if (!drawn) return;
    CHECK(tick.x == seqr.x + (int)std::lround(30.0f / (std::max(60.0f, seq->end_frame()) * 1.15f) * seqr.w));
    r34_click(ed, tick.x, tick.y + tick.h / 2);
    r34_steps(ed, 2);
    CHECK(ed.seq_for_test().frame == 30 && ed.anim_frame_for_test() == 17);
    CHECK(has(ed, "seq:context:Frame 30") && has(ed, "anim:context:Frame 17"));
    CHECK(save_clip_text(*clip) == clip_text && save_sequence_text(*seq) == seq_text && ed.undo_steps_for_test() == depth);
  });
}

static void tests_animation_0877() {
  test("0877: offline walk and gesture filter by name category source and duration, install reviewed local data once", [] {
    auto all = motions::starters();
    CHECK(all.size()==2);
    if (all.size()!=2) return;
    CHECK(motions::matches(all[0],"walk locomotion Blendity 1.00s"));
    CHECK(motions::matches(all[1],"UPPER GESTURE 1.50s") && !motions::matches(all[0],"gesture"));
    for (auto &item : all) {
      auto packet = motions::packet(item);
      CHECK(item.bundled && item.license=="CC0-1.0" && item.bytes==packet.size());
      motions::Move copy;
      CHECK(motions::parse(packet,copy) && motions::packet(copy)==packet);
      CHECK(!motions::parse(packet+"1 0 0 nan\n",copy));
      CHECK(!motions::parse(packet+"0 0 1 12\n0 0 1 13\n",copy));
      CHECK(!motions::parse(packet+"99 1 1 0\n",copy));
      CHECK(!motions::parse(std::string(65537,'x'),copy));
    }
    const std::string root = fs::join(test_dir(),"local0877");
    fs::make_dirs(fs::join(root,"Assets"));
    auto m = all[1];
    std::string status;
    m.name = "../escape";
    CHECK(!motions::install(root,motions::packet(m),status));
    m.name = "Sample gesture";
    m.license = "unknown";
    CHECK(!motions::install(root,motions::packet(m),status));
    m.license = "CC0-1.0";
    CHECK(motions::install(root,motions::packet(m),status));
    CHECK(!motions::install(root,motions::packet(m),status));
    auto library = motions::installed(root);
    CHECK(library.size()==3 && !library.back().bundled && library.back().name==m.name);
  });
  test("0877: local packets keep duration and key rows separate and preserve the last valid move on failure", [] {
    const std::string header = "blendity_move 1\r\nWrist turn\r\nGesture\r\nExample\r\nCC0-1.0\r\n";
    motions::Move parsed;
    CHECK(motions::parse(header+"30 0\r\n12\t2 0 -15\r\n12 2 30 0",parsed));
    CHECK(parsed.keys.size()==2 && parsed.keys.front().degrees==-15);
    const auto before = motions::packet(parsed);
    for (const char *bad : {"30\n0 12 2 0 15\n", "30 0\n12 2 0\n15 12 2 30 0\n",
                            "30 0\n12 2 0 15 12 2 30 0\n", "30 0\n12 2 0-15\n"}) {
      CHECK(!motions::parse(header+bad,parsed));
      CHECK(motions::packet(parsed)==before);
    }
  });
  test("0877: open and close Motion Library without assigning a clip or changing the scene", [] {
    Editor ed;
    ed.init_headless(1480,900);
    ed.record_buttons_for_test(true);
    ed.dock_reset_for_test("L(16:0)");
    ed.command("select Cube");
    r34_steps(ed,3);
    const auto before = save_scene_text(ed.scene());
    const auto depth = ed.undo_steps_for_test();
    auto click = [&](const char *name) {
      Recti r;
      if (!ed.button_rect_for_test(name,r) || r.empty()) return false;
      r34_click(ed,r.x+r.w/2,r.y+r.h/2);
      r34_steps(ed,3);
      return true;
    };
    CHECK(click("Motion Library"));
    Recti link;
    CHECK(ed.button_rect_for_test("Open Mixamo",link));
    CHECK(click("Back to Animation"));
    CHECK(save_scene_text(ed.scene())==before && ed.undo_steps_for_test()==depth);
  });
}

static void tests_animation_0878() {
  test("0878: audition maps the same bones after an inverted frame and retains the selected pose", [] {
    Scene scene;
    auto *arm = motions::mannequin(scene, "Acrobat");
    const auto move = motions::starters().front();
    motions::Audition upright, inverted;
    std::string message;
    CHECK(motions::audition(move, &scene, arm->id, false, upright, message));
    arm->set_local_euler({0, 0, 180});
    CHECK(!humanoid::map(scene, *arm).valid());
    const auto before = save_scene_text(scene);
    CHECK(motions::audition(move, &scene, arm->id, false, inverted, message));
    CHECK(inverted.target && inverted.mapping == upright.mapping && inverted.links.size() == upright.links.size());
    CHECK(save_clip_text(inverted.clip) == save_clip_text(upright.clip));
    CHECK(save_scene_text(scene) == before);
  });

  test("0878: neutral and two selected humanoids sample travel, in-place and missing rigs in isolation", [] {
    auto moves = motions::starters();
    Scene s;
    auto *tall = motions::mannequin(s,"Tall");
    auto *shorter = motions::mannequin(s,"Short");
    shorter->set_local_scale({0.75f,0.75f,0.75f});
    auto *empty = s.create("Empty");
    const auto before = save_scene_text(s);
    motions::Audition a;
    std::string msg;
    CHECK(!motions::audition(moves[0],&s,empty->id,false,a,msg) && !a.target && !msg.empty());
    CHECK(motions::audition(moves[1],nullptr,0,false,a,msg) && a.target && !a.links.empty());
    for (auto *root : {tall,shorter}) {
      CHECK(motions::audition(moves[0],&s,root->id,false,a,msg));
      CHECK(a.target && a.target!=root && a.target->id==root->id);
      if (!a.target) continue;
      CHECK(a.mapping.find("Hips = ")!=a.mapping.npos);
      const auto posed = humanoid::map(*a.scene,*a.target);
      auto hip = posed.part[humanoid::Hips];
      for (int leg : {humanoid::LUpperLeg, humanoid::RUpperLeg}) {
        auto *thigh = posed.part[leg];
        CHECK(thigh && thigh->world_rotation().rotate({0,1,0}).y < -0.8f);
      }
      CHECK(hip);
      if (!hip) continue;
      const auto origin = hip->local().position;
      apply_clip(a.clip,*a.target,30);
      CHECK(length(hip->local().position-origin)>0.25f);
      CHECK(motions::audition(moves[0],&s,root->id,true,a,msg));
      if (!a.target) continue;
      hip = humanoid::map(*a.scene,*a.target).part[humanoid::Hips];
      CHECK(hip);
      if (!hip) continue;
      const auto place = hip->local().position;
      apply_clip(a.clip,*a.target,30);
      CHECK(length(hip->local().position-place)<1e-4f);
      CHECK(save_scene_text(s)==before);
    }
  });
  test("0878: pause, loop, switch travel and cancel leave the editor and Undo unchanged", [] {
    Editor ed;
    ed.init_headless(1480,1050);
    ed.record_buttons_for_test(true);
    ed.dock_reset_for_test("L(16:0)");
    auto *rig = motions::mannequin(ed.scene(),"Audition");
    ed.mark_changed_for_test("Set up rig");
    ed.select_for_test(rig->id,false);
    r34_steps(ed,3);
    const auto before = save_scene_text(ed.scene());
    const auto depth = ed.undo_steps_for_test();
    auto click = [&](const char *name) {
      Recti r;
      if (!ed.button_rect_for_test(name,r) || r.empty()) return false;
      r34_click(ed,r.x+r.w/2,r.y+r.h/2);
      r34_steps(ed,3);
      return true;
    };
    CHECK(click("Motion Library") && click("Walking Loop / Locomotion / Blendity") && click("Selected Rig"));
    CHECK(click("Play Motion") && click("Pause Motion") && click("Loop On") && click("With Travel"));
    CHECK(click("Cancel Audition") && click("Back to Animation"));
    CHECK(save_scene_text(ed.scene())==before && ed.undo_steps_for_test()==depth && !ed.anim_clip_for_test());
  });
}

static void tests_animation_0908() {
  test("0908: both Scene views follow a layered hand pose through forward and backward scrubs", [] {
    Editor ed;
    ed.init_headless(960,720);
    ed.force_cpu_views_for_test("0908 CPU picking");
    ed.dock_reset_for_test("L(0:0)");
    auto &scene = ed.scene();
    scene.clear();
    auto *arm = motions::mannequin(scene,"DualRig");
    auto *hand = humanoid::map(scene,*arm).part[humanoid::RHand];
    CHECK(hand);
    if (!hand) return;
    auto *marker = scene.create("HandMarker",hand);
    marker->add<MeshFilter>()->mesh = primitives::cube(0.1f);
    marker->add<MeshRenderer>();
    ed.mark_changed_for_test("Set up two-view rig");
    ed.select_for_test(arm->id,false);
    ed.command("seq new DualView");
    const auto moves = motions::starters();
    for (int i = 0; i < 2; ++i) {
      motions::Audition a;
      std::string message, path;
      CHECK(motions::audition(moves[i],&scene,arm->id,false,a,message));
      CHECK(motions::save_new_clip(fs::parent(ed.assets_dir_for_test()),a.clip,path));
      if (path.empty()) return;
      ed.command("seq add \""+path+"\" "+std::to_string(i)+" 0 DualRig");
    }
    auto seq = ed.seq_for_test_sequence();
    CHECK(seq && seq->tracks.size()==2);
    if (!seq || seq->tracks.size()!=2) return;
    seq->tracks[1].layer.mask = 1;
    seq->touch();
    auto isolated = scene.clone();
    auto *root = isolated->find(arm->id);
    auto *reference = isolated->find(hand->id);
    CHECK(root && reference);
    if (!root || !reference) return;
    auto sample = [&](const Sequence &s, int frame) {
      AnimValues values;
      sample_sequence(s,float(frame),values,isolated.get());
      apply_anim_values(values,root);
      return reference->world_position();
    };
    Sequence walk = *seq;
    walk.tracks.resize(1);
    const Vec3 base = sample(walk,9);
    CHECK(length(sample(*seq,9)-base)>0.01f);

    SceneCamera cam;
    cam.pivot = {0,1,0};
    cam.distance = 4;
    ed.set_scene_camera_for_test(cam);
    ed.step_frame_headless();
    ed.command("dock duplicate Scene");
    ed.step_frame_headless();
    auto *second = ed.window_for_test(1);
    CHECK(second && second->view);
    if (!second || !second->view) return;
    second->view->cam.yaw = 35;
    ed.command("seq preview on");
    for (int frame : {0,9,18,0}) {
      const Vec3 expected = sample(*seq,frame);
      ed.command("seq frame "+std::to_string(frame));
      ed.step_frame_headless();
      ed.step_window_headless(1,{});
      CHECK(length(hand->world_position()-expected)<1e-5f);
      int x = 0, y = 0;
      const auto rect = ed.scene_view_rect();
      CHECK(ed.project_to_window(expected,x,y) && ed.scene_id_for_test(x-rect.x,y-rect.y)==marker->id);
      // The window has swapped its renderer out. Project with its own camera and dimensions.
      const auto &view = *second->view;
      const auto r = view.scene_rect;
      CHECK(!r.empty());
      if (r.empty()) return;
      const Vec4 clip = view.cam.proj((float)r.w/r.h) * view.cam.view() * Vec4(expected,1.0f);
      CHECK(clip.w>0);
      if (!(clip.w>0)) return;
      x = (int)std::lround((0.5f+0.5f*clip.x/clip.w)*r.w);
      y = (int)std::lround((0.5f-0.5f*clip.y/clip.w)*r.h);
      CHECK(view.scene_rt.id_at(x,y)==marker->id);
    }
    ed.command("seq preview off");
  });
}

static void tests_animation_0879() {
  test("0879: combine walk and gesture on two humanoids, preserve hips and planted feet, bake without touching sources", [] {
    Editor ed;
    ed.init_headless(1400,960);
    auto &scene=ed.scene();
    auto moves=motions::starters();
    const auto project=fs::parent(ed.assets_dir_for_test());
    auto *first=motions::mannequin(scene,"CharacterA");
    auto *second=motions::mannequin(scene,"CharacterB");
    second->set_local_position({3,0,0});
    second->set_local_scale({1.25f,1.25f,1.25f});
    for (auto *arm : {first,second}) {
      auto map=humanoid::map(scene,*arm);
      const auto *foot=map.part[humanoid::LFoot];
      const auto *hand=map.part[humanoid::RHand];
      CHECK(foot && hand);
      if (!foot || !hand) return;
      const auto hand_path=anim_path(*arm,*hand);
      std::string a,b,message;
      motions::Audition walk,wave;
      CHECK(motions::audition(moves[0],&scene,arm->id,false,walk,message));
      CHECK(motions::audition(moves[1],&scene,arm->id,false,wave,message));
      CHECK(motions::save_new_clip(project,walk.clip,a) && motions::save_new_clip(project,wave.clip,b));
      if (a.empty() || b.empty()) return;
      auto source=clip_asset(a), gesture=clip_asset(b);
      CHECK(source && gesture);
      if (!source || !gesture) return;
      const auto before=save_clip_text(*source), wave_before=save_clip_text(*gesture);
      Sequence base;
      base.frame_rate=30;
      base.tracks.resize(1);
      SeqInstance bar;
      bar.clip=a;
      bar.name="Walk";
      bar.target=arm->name;
      base.tracks.front().items.push_back(bar);
      CHECK(save_sequence_text(base).find("\nlayer ")==std::string::npos);
      Sequence combined=base;
      bar.name="Wave";
      bar.clip=b;
      combined.tracks.emplace_back();
      combined.tracks[1].items.push_back(bar);
      combined.tracks[1].layer.mask=1;
      auto sample=[&](const Sequence &s,float f) {
        AnimValues vals;
        sample_sequence(s,f,vals,&scene);
        apply_anim_values(vals,arm);
      };
      float peak=0;
      for (int frame=0;frame<30;++frame) {
        sample(base,float(frame));
        const auto f=foot->world_position(), h=hand->world_position();
        const auto hips=map.part[humanoid::Hips]->world_position();
        sample(combined,float(frame));
        CHECK(length(foot->world_position()-f)<1e-5f);
        CHECK(length(map.part[humanoid::Hips]->world_position()-hips)<1e-5f);
        peak=std::max(peak,length(hand->world_position()-h));
      }
      CHECK(peak>0.01f);
      auto &layer=combined.tracks[1].layer;
      layer.mask=3;
      layer.custom=1u<<humanoid::RHand;
      layer.additive=true;
      layer.weight=0.5f;
      layer.fade_in=18;
      layer.fade_out=12;
      layer.solo=true;
      const auto text=save_sequence_text(combined);
      Sequence restored;
      CHECK(load_sequence_text(text,restored) && save_sequence_text(restored)==text);
      CHECK(!load_sequence_text("blendity_seq 1\ntrack Test\nlayer 3 1 0 0 0 1 0 0\n",restored));
      CHECK(load_sequence_text(text,restored));
      sample(base,9);
      const auto old=hand->local().rotation;
      const auto feet=foot->world_position();
      apply_clip(*gesture,*arm,9);
      const auto goal=hand->local().rotation;
      const auto expected=slerp(old,normalize(old*hand->get<Bone>()->rest_rotation.conjugate()*goal),0.25f);
      sample(restored,9);
      const Vec3 axis(1,0,0);
      CHECK(length(hand->local().rotation.rotate(axis)-expected.rotate(axis))<1e-3f);
      CHECK(length(foot->world_position()-feet)<1e-5f);
      // A second overlay restores the original wrist. Solo and order must affect the sampled pose.
      Sequence stack=restored;
      stack.tracks.push_back(base.tracks.front());
      stack.tracks.back().items.front().name="Reset wrist";
      stack.tracks.back().layer.mask=1;
      sample(stack,9);
      CHECK(length(hand->local().rotation.rotate(axis)-expected.rotate(axis))<1e-3f);
      stack.tracks[1].layer.solo=false;
      sample(stack,9);
      CHECK(length(hand->local().rotation.rotate(axis)-old.rotate(axis))<1e-3f);
      std::swap(stack.tracks[1],stack.tracks[2]);
      sample(stack,9);
      CHECK(length(hand->local().rotation.rotate(axis)-expected.rotate(axis))<1e-3f);
      // At frame nine, six frames remain of a twelve-frame fade on a half-weight layer.
      stack.tracks[2].items.front().trim_out=15;
      stack.tracks[2].layer.fade_in=0;
      sample(stack,9);
      CHECK(length(hand->local().rotation.rotate(axis)-expected.rotate(axis))<1e-3f);
      sample(base,15);
      const auto at_end=hand->local().rotation;
      sample(stack,15);
      CHECK(length(hand->local().rotation.rotate(axis)-at_end.rotate(axis))<1e-3f);
      layer.mute=true;
      sample(combined,9);
      CHECK(length(hand->local().rotation.rotate(axis)-old.rotate(axis))<1e-4f);
      layer.mute=false;
      layer.mask=2;
      sample(combined,9);
      CHECK(length(hand->local().rotation.rotate(axis)-old.rotate(axis))<1e-4f);
      // The previous frame can put both feet above the hips. Compare the same
      // wrist sample and bake before applying either one to the inverted rig.
      map.part[humanoid::Hips]->set_local_euler({0,0,180});
      CHECK(!humanoid::map(scene,*arm).valid());
      CHECK(length(expected.rotate(axis)-old.rotate(axis))>0.01f);
      const auto inverted=save_scene_text(scene);
      const auto version=arm->below_version;
      AnimValues sampled;
      sample_sequence(restored,9,sampled,&scene);
      CHECK(arm->below_version==version && save_scene_text(scene)==inverted);
      AnimationClip baked;
      CHECK(bake_motion_layers(restored,scene,*arm,baked,message));
      CHECK(arm->below_version==version && save_scene_text(scene)==inverted);
      apply_anim_values(sampled,arm);
      CHECK(length(hand->local().rotation.rotate(axis)-expected.rotate(axis))<1e-3f);
      sample(base,9);
      std::string path,bytes;
      CHECK(motions::save_new_clip(project,baked,path) && path!=a && path!=b);
      AnimationClip copy;
      CHECK(fs::read_file(fs::join(project,path),bytes) && load_clip_text(bytes,copy));
      CHECK(copy.find(hand_path,"Rotation",2)!=nullptr);
      apply_clip(copy,*arm,9);
      CHECK(length(hand->local().rotation.rotate(axis)-expected.rotate(axis))<1e-3f);
      CHECK(length(foot->world_position()-feet)<1e-5f);
      CHECK(save_clip_text(*source)==before && save_clip_text(*gesture)==wave_before);
    }
  });

  test("0879: use the selected track menu, reorder layers and restore settings by undo and redo", [] {
    Editor ed;
    ed.init_headless(1520,960);
    ed.record_buttons_for_test(true);
    ed.dock_reset_for_test("L(17:0)");
    auto *root=motions::mannequin(ed.scene(),"LayerRig");
    ed.mark_changed_for_test("Set up layer rig");
    ed.select_for_test(root->id,false);
    ed.command("seq new LayerTest");
    auto moves=motions::starters();
    for (int i=0;i<2;++i) {
      motions::Audition a;
      std::string message,path;
      CHECK(motions::audition(moves[i],&ed.scene(),root->id,false,a,message));
      CHECK(motions::save_new_clip(fs::parent(ed.assets_dir_for_test()),a.clip,path));
      if (path.empty()) return;
      ed.command("seq add \""+path+"\" "+std::to_string(i)+" 0 LayerRig");
    }
    r34_steps(ed,3);
    auto seq=ed.seq_for_test_sequence();
    CHECK(seq && seq->tracks.size()==2 && seq->tracks[1].items.size()==1);
    if (!seq || seq->tracks.size()!=2) return;
    auto click=[&](const char *label) {
      Recti box;
      if (!ed.button_rect_for_test(label,box) || box.empty()) return false;
      r34_click(ed,box.x+box.w/2,box.y+box.h/2);
      r34_steps(ed,3);
      return true;
    };
    auto get=[&] {return ed.seq_for_test_sequence();};
    auto mask=[&](int i) {auto s=get(); return s && s->tracks.size()==2 ? s->tracks[i].layer.mask : -1;};
    const auto depth=ed.undo_steps_for_test();
    root->set_local_euler({0,0,180});
    CHECK(!humanoid::map(ed.scene(),*root).valid());
    CHECK(click("Motion Layer") && click("menu:Upper Body"));
    CHECK(mask(1)==1 && ed.undo_steps_for_test()==depth+1);
    ed.command("undo");
    r34_steps(ed,2);
    CHECK(mask(1)==0);
    ed.command("redo");
    r34_steps(ed,2);
    CHECK(mask(1)==1);
    ed.command("seq trackmove 1 0");
    r34_steps(ed,2);
    CHECK(mask(0)==1 && mask(1)==0);
  });
}

static void tests_animation_0900() {
  test("0900: sixteen characters with twelve motion layers match isolated playback after scrubbing and edits", [] {
    Editor ed;
    ed.init_headless(1400,960);
    auto &scene = ed.scene();
    const auto project = fs::parent(ed.assets_dir_for_test());
    const auto moves = motions::starters();
    Sequence stack;
    stack.tracks.resize(13);
    std::string walk, wave, message;
    GameObject *first = nullptr;
    for (int i=0;i<16;++i) {
      auto *arm = motions::mannequin(scene,"Dancer"+std::to_string(i));
      if (!first) {
        first = arm;
        motions::Audition a,b;
        CHECK(motions::audition(moves[0],&scene,arm->id,false,a,message));
        CHECK(motions::audition(moves[1],&scene,arm->id,false,b,message));
        CHECK(motions::save_new_clip(project,a.clip,walk) && motions::save_new_clip(project,b.clip,wave));
        if (walk.empty() || wave.empty()) return;
      }
      for (int j=0;j<=12;++j) {
        auto &track = stack.tracks[j];
        if (j) {
          track.layer.mask = 1;
          track.layer.weight = 0.5f;
        }
        SeqInstance bar;
        bar.name = arm->name+"_"+std::to_string(j);
        bar.clip = j && (i+j)%2 ? wave : walk;
        bar.target = arm->name;
        bar.trim_out = 12;
        track.items.push_back(bar);
      }
    }
    auto compare = [&](float frame) {
      AnimValues all;
      sample_sequence(stack,frame,all,&scene);
      size_t count = 0;
      for (int i=0;i<16;++i) {
        Sequence one = stack;
        for (auto &track : one.tracks) {
          const auto bar = track.items[i];
          track.items.assign(1,bar);
        }
        AnimValues isolated;
        sample_sequence(one,frame,isolated,&scene);
        CHECK(!isolated.values.empty());
        count += isolated.values.size();
        for (const auto &v : isolated.values) {
          const auto *actual = all.get(v.key);
          CHECK(actual && *actual==v.value);
        }
      }
      CHECK(count==all.values.size());
    };
    compare(9);
    compare(2.5f);
    stack.tracks[2].layer.mute = true;
    stack.tracks[3].layer.solo = true;
    compare(3);
    stack.tracks[3].layer.solo = false;
    std::swap(stack.tracks[11],stack.tracks[12]);
    compare(4);
    AnimValues before, after;
    sample_sequence(stack,4,before,&scene);
    AnimationClip baked;
    CHECK(bake_motion_layers(stack,scene,*first,baked,message));
    CHECK(!baked.tracks.empty() && baked.length==12);
    sample_sequence(stack,4,after,&scene);
    CHECK(!before.values.empty() && after.values.size()==before.values.size());
    for (const auto &v : before.values) {
      const auto *value = after.get(v.key);
      CHECK(value && *value==v.value);
    }
  });
}

static void tests_animation_1696() {
  test("1696: Preview and ruler scrubbing leave a saved scene saved and preserve earlier edits", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    GameObject *root = ed.scene().create("R1696Slider");
    root->set_local_position({2, 0, 0});
    ed.command("select R1696Slider");
    ed.command("layout Animation");
    ed.command("anim new R1696Preview");
    ed.command("anim key . Position 0 0 0");
    ed.command("anim key . Position 0 60 6");
    ed.command("anim interp . Position 0 0 linear");
    r34_steps(ed, 3);
    Recti preview, ruler;
    const bool ready = ed.button_rect_for_test("anim:Preview", preview) && ed.button_rect_for_test("anim_ruler", ruler);
    CHECK(ready && ed.anim_clip_for_test());
    if (!ready || !ed.anim_clip_for_test()) return;
    const size_t steps = ed.undo_steps_for_test();
    const auto toggle = [&] { r34_click(ed, preview.x + preview.w / 2, preview.y + preview.h / 2); };
    ed.clear_scene_dirty_for_test();
    toggle();
    CHECK(ed.anim_preview_for_test() && !ed.scene_dirty_for_test());
    r34_click(ed, ruler.x + ruler.w / 2, ruler.y + ruler.h / 2);
    const float frame = ed.anim_frame_for_test();
    CHECK(frame > 0 && frame < 60);
    CHECK_NEAR(root->local().position.x, frame * 0.1f, 1e-4f);
    CHECK(!ed.scene_dirty_for_test());
    toggle();
    CHECK(!ed.anim_preview_for_test() && !ed.scene_dirty_for_test());
    CHECK_NEAR(root->local().position.x, 2.0f, 1e-6f);
    CHECK(ed.undo_steps_for_test() == steps);

    root->set_local_position({4, 0, 0});
    ed.mark_changed_for_test("Move before Preview");
    ed.step_frame_headless();
    toggle();
    CHECK(ed.anim_preview_for_test() && ed.scene_dirty_for_test());
    toggle();
    CHECK(!ed.anim_preview_for_test() && ed.scene_dirty_for_test());
    CHECK_NEAR(root->local().position.x, 4.0f, 1e-6f);
    CHECK(ed.undo_steps_for_test() == steps + 1);
  });

  test("1696: inserting and recording keys during Preview still mark the scene as changed", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    GameObject *root = ed.scene().create("R1696Record");
    ed.command("select R1696Record");
    ed.command("anim new R1696Keys");
    ed.command("anim key . Position 0 0 0");
    ed.step_frame_headless();
    ed.clear_scene_dirty_for_test();
    ed.command("anim preview on");
    ed.command("anim key . Position 0 30 3");
    ed.step_frame_headless();
    ed.command("anim preview off");
    CHECK(ed.scene_dirty_for_test());

    ed.clear_scene_dirty_for_test();
    ed.command("anim record on");
    ed.command("anim frame 15");
    ed.step_frame_headless();
    CHECK(ed.anim_record_for_test() && !ed.scene_dirty_for_test());
    const size_t steps = ed.undo_steps_for_test();
    root->set_local_position({5, 0, 0});
    ed.mark_changed_for_test("Move while recording");
    ed.step_frame_headless();
    ed.command("anim preview off");
    CHECK(ed.scene_dirty_for_test() && ed.undo_steps_for_test() == steps + 1);
    const auto clip = ed.anim_clip_for_test();
    const auto *track = clip ? clip->find("", "Position", 0) : nullptr;
    CHECK(track && track->key_at(15) >= 0);
  });
}

void run_animation_tests() {
  test("1698: a Sequencer clip with spaces can be renamed, retimed and removed", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.scene().create("R1698Actor");
    ed.command("select R1698Actor");
    ed.command("anim new R1698Walk");
    ed.command("anim key . Position 0 30 3");
    const auto clip = ed.anim_clip_for_test();
    CHECK(clip != nullptr);
    if (!clip) return;
    ed.command("seq new R1698Sequence");
    ed.command("seq add \"" + clip->asset_path + "\" 0 0");
    const auto seq = ed.seq_for_test_sequence();
    const auto original = fs::stem(clip->asset_path);
    CHECK(seq && seq->find(original));
    if (!seq || !seq->find(original)) return;
    ed.command("seq rename \"" + original + "\" \"Walk to door\"");
    CHECK(seq->find("Walk to door") && !seq->find(original));
    ed.command("seq speed \"Walk to door\" 2");
    CHECK(seq->find("Walk to door") && seq->find("Walk to door")->speed == 2);
    ed.command("seq remove \"Walk to door\"");
    CHECK(!seq->find("Walk to door"));
  });
  tests_animation_0900();
  tests_animation_0879();
  tests_animation_0878();
  tests_animation_0877();
  tests_animation_0858();
  tests_round300();
  tests_round301();
  tests_animation_0908();
  tests_round302();
  tests_round303();
  tests_round304();
  tests_round309();
  tests_round335();
  tests_round340();
  tests_round346();
  tests_round347();
  tests_round348();
  tests_round349();
  round64_tests();
  round69_tests();
  tests_round81();
  tests_round82();
  tests_round83_to_round85();
  tests_round86_to_round100();
  tests_round89();
  tests_round90();
  tests_round91();
  tests_round92();
  tests_round93();
  tests_round141();
  tests_round149_to_round151();
  tests_round174();
  tests_round226();
  tests_round468();
  tests_round469();
  tests_round469_editor();
  tests_round470();
  tests_round470_editor();
  tests_round472_record();
  tests_round472_playback();
  tests_round473();
  tests_round473_more();
  tests_round474();
  tests_round474_more();
  tests_round541();
  tests_round541_te();
  tests_round541_review();
  tests_round559();
  tests_round518();
  tests_round518_more();
  tests_round519();
  tests_round519_more();
  tests_round520();
  tests_round521();
  tests_round522();
  tests_round569();
  tests_round646();
  tests_round656();
  tests_round657();
  tests_round660();
  tests_round661();
  tests_round672();
  tests_animation_1696();
}
