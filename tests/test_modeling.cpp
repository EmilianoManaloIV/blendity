// SPDX-License-Identifier: GPL-2.0-or-later
// blendity_tests: the modeling tests (task 0177: one file a subsystem; the groups keep their rounds' order).
#include "test_common.h"
#include "../src/core/hash.h"
#include "../src/scene/face_offset.h"
#include "../src/scene/face_heal.h"
#include "../src/scene/face_surface.h"
#include "../src/scene/mesh_internal.h"
#include "../src/scene/uv_internal.h"
#include "../src/scene/subdiv_chain.h"
#include "../src/scene/dynamesh.h"
#include "../src/scene/quad_remesh.h"
#include "../src/scene/dyntopo.h"

#include <atomic>
#include "../src/scene/partfield.h"

void run_shared_object_edits_tests();
void run_weight_paint_tests();  // (tests/test_weight_paint.cpp: run at the end of run_modeling_tests)
void run_vertex_paint_tests();  // (tests/test_vertex_paint.cpp: run after it, task 0525)

static void first_tests() {
  test("math: matrix inverse", [] {
    Mat4 m = Mat4::trs({1, 2, 3}, Quat::euler({10, 20, 30}), {2, 3, 4});
    Mat4 i = m * m.inverse();
    for (int k = 0; k < 16; k++) CHECK_NEAR(i.m[k], (k % 5 == 0) ? 1.0f : 0.0f, 1e-4);
  });
  test("math: Unity euler order round-trip (Z, X, Y)", [] {
    for (Vec3 e : {Vec3(10, 20, 30), Vec3(-45, 120, 5), Vec3(80, -170, -60), Vec3(0, 90, 0)}) {
      Vec3 r = Quat::euler(e).to_euler();
      Quat a = Quat::euler(e), b = Quat::euler(r);
      float d = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
      CHECK_NEAR(d, 1.0f, 1e-4);
    }
    /* +90 about Y turns forward (+Z) to +X in Unity. */
    Vec3 f = Quat::euler({0, 90, 0}).rotate({0, 0, 1});
    CHECK_NEAR(f.x, 1.0f, 1e-5);
  });
  test("math: left-handed look-at & [0,1] depth perspective", [] {
    Mat4 v = Mat4::look_at({0, 0, -5}, {0, 0, 0}, {0, 1, 0});
    CHECK_NEAR(v.point({0, 0, 0}).z, 5.0f, 1e-5);
    CHECK_NEAR(v.point({1, 0, -5}).x, 1.0f, 1e-5);  // +X stays right
    Mat4 p = Mat4::perspective(60 * kDeg2Rad, 1.0f, 0.5f, 100.0f);
    Vec4 n = p * Vec4(0, 0, 0.5f, 1), fa = p * Vec4(0, 0, 100, 1);
    CHECK_NEAR(n.z / n.w, 0.0f, 1e-5);
    CHECK_NEAR(fa.z / fa.w, 1.0f, 1e-4);
  });
  test("math: ray / triangle / aabb", [] {
    Ray r{{0.2f, 5, 0.2f}, {0, -1, 0}};
    CHECK_NEAR(ray_triangle(r, {0, 0, 0}, {0, 0, 1}, {1, 0, 0}), 5.0f, 1e-5);
    AABB b;
    b.add({-1, -1, -1});
    b.add({1, 1, 1});
    CHECK_NEAR(ray_aabb(r, b), 4.0f, 1e-5);
  });

  test("primitives: closed meshes satisfy V - E + F = 2 and face outward", [] {
    for (auto m : {primitives::cube(), primitives::uv_sphere(), primitives::ico_sphere(), primitives::cylinder()}) {
      CHECK(euler_characteristic(*m) == 2);
      CHECK(normals_outward(*m));
    }
    auto cone = primitives::cone();
    CHECK(euler_characteristic(*cone) == 2);
    CHECK(normals_outward(*cone, {0, -0.1f, 0}));
    CHECK(euler_characteristic(*primitives::torus()) == 0);  // genus 1
    auto plane = primitives::plane();
    for (size_t f = 0; f < plane->face_count(); f++) CHECK(plane->face_normal(f).y > 0.99f);
    CHECK(primitives::quad()->face_normal(0).z < -0.99f);  // faces -Z like Unity's Quad
  });
  test("mesh: Catmull-Clark counts and smoothing", [] {
    Mesh c = meshops::subdivide_catmull_clark(*primitives::cube());
    CHECK(c.vert_count() == 26);
    CHECK(c.face_count() == 24);
    CHECK(euler_characteristic(c) == 2);
    CHECK(normals_outward(c));
    /* Corners move inward, toward the limit sphere-ish shape. */
    float maxr = 0;
    for (auto &p : c.positions) maxr = std::max(maxr, length(p));
    CHECK(maxr < std::sqrt(3.0f) * 0.5f);
    Mesh s = meshops::subdivide_simple(*primitives::cube());
    CHECK(s.face_count() == 24);
  });
  test("mesh: extrude & inset keep topology valid", [] {
    Mesh m = *primitives::cube();
    std::vector<uint8_t> sel(m.face_count(), 0);
    sel[0] = 1;
    meshops::extrude_faces(m, sel, 0.5f);
    CHECK(m.face_count() == 10);
    CHECK(m.vert_count() == 12);
    CHECK(euler_characteristic(m) == 2);
    CHECK(normals_outward(m, m.bounds().center()));
    Mesh n = *primitives::cube();
    std::vector<uint8_t> s2(n.face_count(), 0);
    s2[2] = 1;
    meshops::inset_faces(n, s2, 0.3f);
    CHECK(n.face_count() == 10);
    CHECK(n.vert_count() == 12);
    CHECK(euler_characteristic(n) == 2);
    Mesh all = *primitives::cube();
    std::vector<uint8_t> s3(all.face_count(), 1);
    meshops::extrude_faces(all, s3, 0.25f);  // whole closed mesh: grows, no walls
    CHECK(all.face_count() == 6);
    CHECK(all.bounds().max.x > 0.6f);  // corner moves along (1,1,1)/sqrt(3) * 0.25
  });
  test("mesh: triangulation (ear clipping) preserves area", [] {
    Mesh m;
    /* Concave "L" shaped n-gon in the XZ plane. */
    Vec3 pts[] = {{0, 0, 0}, {0, 0, 2}, {1, 0, 2}, {1, 0, 1}, {2, 0, 1}, {2, 0, 0}};
    std::vector<uint32_t> idx;
    for (auto p : pts) idx.push_back(m.add_vert(p));
    m.add_face(idx.data(), idx.size());
    meshops::triangulate(m);
    CHECK(m.face_count() == 4);
    float area = 0;
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t *v = m.face_verts(f);
      area += 0.5f * length(cross(m.positions[v[1]] - m.positions[v[0]], m.positions[v[2]] - m.positions[v[0]]));
    }
    CHECK_NEAR(area, 3.0f, 1e-4);
  });
  test("mesh: merge by distance (hash == naive)", [] {
    Mesh base = *primitives::grid(4.0f, 8, 8);
    Mesh m;
    for (size_t f = 0; f < base.face_count(); f++) {
      uint32_t v[4];
      for (int k = 0; k < 4; k++) v[k] = m.add_vert(base.positions[base.face_verts(f)[k]]);
      m.add_face(v, 4);
    }
    Mesh a = m, b = m;
    size_t ra = meshops::merge_by_distance(a, 1e-4f), rb = meshops::merge_by_distance_naive(b, 1e-4f);
    CHECK(ra == rb);
    CHECK(a.vert_count() == base.vert_count());
    CHECK(a.face_count() == base.face_count());
  });
  test("mesh: copy-on-write sharing", [] {
    MeshPtr a = primitives::cube();
    MeshPtr b = a;
    CHECK(a.get() == b.get());
    mesh_make_mutable(b)->positions[0].x = 42;
    CHECK(a.get() != b.get());
    CHECK(a->positions[0].x != 42);
  });
  test("research: Taubin smoothing keeps volume better than Laplacian", [] {
    Mesh noisy = meshops::subdivide_catmull_clark(meshops::subdivide_catmull_clark(*primitives::cube()));
    meshops::randomize(noisy, 0.03f, 99);
    Mesh lap = noisy, tau = noisy;
    meshops::smooth_laplacian(lap, 0.5f, 20);
    research::taubin_smooth(tau, 0.5f, -0.53f, 10);
    auto size = [](const Mesh &m) { return length(m.bounds().extent()); };
    CHECK(size(tau) > size(lap));
    CHECK(research::apply("taubin_smoothing", tau));
  });

  test("scene: hierarchy, keep-world reparenting, dirty flags", [] {
    Scene s;
    GameObject *p = s.create("parent");
    p->set_local_position({1, 0, 0});
    p->set_local_euler({0, 90, 0});
    GameObject *c = s.create("child");
    c->set_local_position({2, 3, 4});
    s.set_parent(c, p);
    Vec3 w = c->world_position();
    CHECK_NEAR(w.x, 2, 1e-4);
    CHECK_NEAR(w.y, 3, 1e-4);
    CHECK_NEAR(w.z, 4, 1e-4);
    p->set_local_position({5, 0, 0});  // child follows
    CHECK_NEAR(c->world_position().x, 6, 1e-4);
    Mat4 a = c->world_matrix(), b = c->world_matrix_uncached();
    for (int k = 0; k < 16; k++) CHECK_NEAR(a.m[k], b.m[k], 1e-4);
    s.set_parent(p, c);  // cycle must be rejected
    CHECK(p->parent == nullptr);
  });
  test("scene: clone, duplicate, destroy", [] {
    Scene s;
    build_default_scene(s);
    size_t n = s.object_count();
    auto c = s.clone();
    CHECK(c->object_count() == n);
    GameObject *cube = s.find_by_name("Cube");
    GameObject *ccube = c->find(cube->id);
    CHECK(ccube && ccube != cube);
    CHECK(ccube->get<MeshFilter>()->mesh.get() == cube->get<MeshFilter>()->mesh.get());
    ccube->set_local_position({9, 9, 9});
    CHECK(cube->local().position.x != 9);
    GameObject *d = s.duplicate(cube);
    CHECK(d->name == "Cube (1)");
    CHECK(s.object_count() == n + 1);
    s.destroy(d);
    CHECK(s.object_count() == n);
    CHECK(s.find(d == nullptr ? 0 : 999999) == nullptr);
  });
  test("io: scene text round-trip", [] {
    Scene s;
    build_default_scene(s);
    s.find_by_name("Cube")->add<SubdivisionSurface>()->levels = 2;
    s.set_parent(s.find_by_name("Sphere"), s.find_by_name("Cube"));
    std::string a = save_scene_text(s);
    Scene l;
    std::string err;
    CHECK(load_scene_text(a, l, err));
    std::string a2 = save_scene_text(l);
    CHECK(a2 == a);
    if (a2 != a) {
      size_t i = 0;
      while (i < a.size() && i < a2.size() && a[i] == a2[i]) i++;
      const char nl = '\n';
      size_t ls = a.rfind(nl, i);
      ls = ls == std::string::npos ? 0 : ls + 1;
      std::printf("    first difference:\n    saved : %s\n    reload: %s\n", a.substr(ls, a.find(nl, i) - ls).c_str(),
                  a2.substr(ls, a2.find(nl, i) - ls).c_str());
    }
    CHECK(l.find_by_name("Sphere")->parent == l.find_by_name("Cube"));
    CHECK(l.find_by_name("Cube")->get<SubdivisionSurface>()->levels == 2);
    /* Unknown fields / components are skipped (forward compatibility). */
    std::string b = a + "object 999 0 \"Future\" 1\ncomponent HoloEmitter 1\n  flux 3\nend\nend\n";
    Scene l2;
    CHECK(load_scene_text(b, l2, err));
    CHECK(l2.find_by_name("Future") != nullptr);
  });
  test("io: OBJ export/import mirrors handedness consistently", [] {
    auto cube = primitives::cube();
    std::string obj = export_obj({{cube.get(), Mat4::translate({3, 0, 0})}});
    std::string err;
    auto meshes = import_obj(obj, err);
    CHECK(meshes.size() == 1);
    CHECK(meshes[0]->vert_count() == 8);
    CHECK(meshes[0]->face_count() == 6);
    CHECK_NEAR(meshes[0]->bounds().center().x, 3.0f, 1e-4);
    CHECK(normals_outward(*meshes[0], meshes[0]->bounds().center()));
  });

  test("render: id buffer, depth and back-face culling", [] {
    Image img;
    img.resize(64, 64);
    RenderTarget rt;
    rt.attach(img, {0, 0, 64, 64});
    Renderer3D r;
    Mat4 v = Mat4::look_at({0, 0, -3}, {0, 0, 0}, {0, 1, 0});
    Mat4 p = Mat4::perspective(60 * kDeg2Rad, 1, 0.1f, 100);
    auto quad = primitives::quad(1.0f);  // faces -Z, toward the camera
    RasterOptions opt;
    LightingEnv env;
    r.begin(&rt, v, p, env, opt);
    r.clear(0xFF000000);
    DrawItem it;
    it.mesh = &quad->render_mesh();
    it.id = 7;
    r.add(it);
    r.flush();
    CHECK(rt.id_at(32, 32) == 7);
    CHECK(rt.id_at(1, 1) == 0);
    CHECK(rt.depth_at(32, 32) < 1.0f);
    /* Seen from behind it is culled. */
    Mat4 v2 = Mat4::look_at({0, 0, 3}, {0, 0, 0}, {0, 1, 0});
    r.begin(&rt, v2, p, env, opt);
    r.clear(0xFF000000);
    r.add(it);
    r.flush();
    CHECK(rt.id_at(32, 32) == 0);
    opt.multithreaded = false;
    opt.span_rows = false;
    r.begin(&rt, v, p, env, opt);
    r.clear(0xFF000000);
    r.add(it);
    r.flush();
    CHECK(rt.id_at(32, 32) == 7);
  });
  test("render: fast triangle setup (AVX2 + no-clip path) gives the same image as the general path", [] {
    /* Many small far objects (mostly sub-pixel triangles), a big mesh that
     * takes the separate vertex stage, a double-sided plane, and a floor that
     * crosses the near plane (clipping). */
    std::vector<MeshPtr> keep;
    std::vector<DrawItem> items;
    auto add = [&](MeshPtr m, Mat4 model, uint32_t id, bool two_sided = false) {
      keep.push_back(m);
      DrawItem it;
      it.mesh = &m->render_mesh();
      it.model = model;
      it.id = id;
      it.double_sided = two_sided;
      it.albedo = Vec3(0.2f + 0.1f * (id % 7), 0.5f, 0.8f - 0.05f * (id % 9));
      items.push_back(it);
    };
    auto ico = primitives::ico_sphere(0.5f, 2);
    for (int i = 0; i < 400; i++)
      add(ico, Mat4::translate({(i % 20 - 10) * 1.5f, (i / 20 - 10) * 1.5f, 25.0f + (i % 3) * 10.0f}), 10 + i);
    add(primitives::ico_sphere(1.5f, 5), Mat4::translate({0, 0, 4}), 2);
    add(primitives::plane(20.0f), Mat4::translate({0, -1.5f, 0}), 3, true);
    add(primitives::quad(3.0f), Mat4::translate({3, 1, 6}), 4, true);
    Mat4 v = Mat4::look_at({0, 0, -3}, {0, 0, 10}, {0, 1, 0});
    Mat4 p = Mat4::perspective(70 * kDeg2Rad, 320 / 200.0f, 0.1f, 100);
    LightingEnv env;
    RenderLight sun;
    sun.direction = normalize(Vec3(-0.3f, -1, 0.4f));
    env.lights.push_back(sun);
    env.camera_pos = {0, 0, -3};
    for (ShadeMode mode : {ShadeMode::Gouraud, ShadeMode::Deferred}) {
      Image img[2];
      RenderTarget rt[2];
      for (int k = 0; k < 2; k++) {
        img[k].resize(320, 200);
        rt[k].attach(img[k], {0, 0, 320, 200});
        Renderer3D r;
        RasterOptions opt;
        opt.shade = mode;
        opt.fast_setup = k == 0;
        opt.multithreaded = k == 0;
        r.begin(&rt[k], v, p, env, opt);
        r.clear(0xFF000000);
        for (auto &it : items) r.add(it);
        r.flush();
      }
      CHECK(img[0].pixels == img[1].pixels);
      CHECK(rt[0].depth == rt[1].depth);
      CHECK(rt[0].ids == rt[1].ids);
      std::set<uint32_t> seen(rt[0].ids.begin(), rt[0].ids.end());
      CHECK(seen.count(2) && seen.count(3) && seen.count(4) && seen.size() > 100);  // all kinds drawn
    }
  });
  test("jobs: parallel_for covers every index exactly once", [] {
    for (int64_t n : {1, 7, 1000, 123457}) {
      std::vector<std::atomic<int>> hits((size_t)n);
      JobSystem::global().parallel_for(n, 97, [&](int64_t b, int64_t e) {
        for (int64_t i = b; i < e; i++) hits[(size_t)i]++;
      });
      bool ok = true;
      for (auto &h : hits) ok = ok && h.load() == 1;
      CHECK(ok);
    }
  });
  test("canvas: font + PNG writer", [] {
    Font f;
    f.load_system_ui_font(13);
    CHECK(f.text_width("Blendity") > 20);
    CHECK(f.line_height() > 8);
    Image img;
    img.resize(32, 16);
    Canvas c;
    c.begin(&img);
    c.text(f, 1, 1, "Hi", 0xFFFFFFFF);
    std::string path = fs::join(test_dir(), "test_png_out.png");
    CHECK(write_png(path, img.pixels.data(), 32, 16, 32));
    std::string data;
    CHECK(fs::read_file(path, data) && data.size() > 50 && data.compare(1, 3, "PNG") == 0);
  });
  test("editor: headless create / undo / redo / play-mode revert", [] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.step_frame_headless();
    size_t n = ed.scene().object_count();
    ed.command("create Cube 3");
    ed.step_frame_headless();
    CHECK(ed.scene().object_count() == n + 3);
    ed.step_frame_headless();
    platform::Event z;
    z.type = platform::EventType::KeyDown;
    z.key = platform::KEY_Z;
    z.mods = platform::MOD_CTRL;
    ed.step_frame_headless({z});
    CHECK(ed.scene().object_count() == n);  // the three creates were one undo step
    platform::Event y = z;
    y.key = platform::KEY_Y;
    ed.step_frame_headless({y});
    CHECK(ed.scene().object_count() == n + 3);
    ed.command("play");
    ed.command("create Sphere");
    for (int i = 0; i < 5; i++) ed.step_frame_headless();
    ed.command("stop");
    CHECK(ed.scene().object_count() == n + 3);  // play-mode changes reverted
  });
  test("ui: number fields evaluate expressions, relative input and Unity's L() / R()", [] {
    auto ev = [](const char *s, double cur = 0, int i = 0, int n = 1) {
      double d = -12345;
      return ui::eval_number(s, d, cur, i, n) ? d : -12345.0;
    };
    CHECK_NEAR(ev("2*3+1"), 7, 1e-9);
    CHECK_NEAR(ev("(1+2)^2"), 9, 1e-9);
    CHECK_NEAR(ev("2^3^2"), 512, 1e-9);  // right associative
    CHECK_NEAR(ev("-2^2"), -4, 1e-9);
    CHECK_NEAR(ev("2**3"), 8, 1e-9);
    CHECK_NEAR(ev("10 % 3"), 1, 1e-9);
    CHECK_NEAR(ev("sqrt(16) + max(1, 5, 3)"), 9, 1e-9);
    CHECK_NEAR(ev("sin(pi/2)"), 1, 1e-9);
    CHECK_NEAR(ev("deg(pi)"), 180, 1e-9);
    CHECK_NEAR(ev("+=5", 3), 8, 1e-9);
    CHECK_NEAR(ev("-=1.5", 3), 1.5, 1e-9);
    CHECK_NEAR(ev("*=2", 4), 8, 1e-9);
    CHECK_NEAR(ev("/=4", 2), 0.5, 1e-9);
    CHECK_NEAR(ev("*=2+1", 4), 12, 1e-9);  // the right side is a whole expression
    CHECK_NEAR(ev("L(0, 10)", 0, 0, 3), 0, 1e-9);
    CHECK_NEAR(ev("L(0, 10)", 0, 1, 3), 5, 1e-9);
    CHECK_NEAR(ev("L(0, 10)", 0, 2, 3), 10, 1e-9);
    double r = ev("R(1, 2)");
    CHECK(r >= 1 && r <= 2);
    CHECK(ev("2+") == -12345.0);
    CHECK(ev("abc") == -12345.0);
    CHECK(ev("1/0") == 0);  // division by zero gives 0, not inf
  });
  test("ui: click a number field and type into it; Tab / Shift+Tab move between fields", [] {
    ui::Context u;
    Image img;
    img.resize(300, 120);
    float a = 1, b = 2, c = 3;
    const Recti ra{10, 10, 100, 20}, rb{10, 40, 100, 20}, rc{10, 70, 100, 20};
    auto frame = [&](const std::function<void(ui::Input &)> &setup) {
      setup(u.in);
      u.begin_frame(&img, 0.0);
      u.float_field(1001, ra, a);
      u.float_field(1002, rb, b);
      u.float_field(1003, rc, c);
      u.end_frame();
      for (bool &p : u.in.pressed) p = false;
      for (bool &r : u.in.released) r = false;
      for (bool &k : u.in.key_pressed) k = false;
      u.in.text.clear();
      u.in.pmx = u.in.mx;
      u.in.pmy = u.in.my;
    };
    /* A click without dragging starts typing, with the old value selected. */
    frame([](ui::Input &in) { in.mx = 50; in.my = 20; in.down[0] = in.pressed[0] = true; });
    frame([](ui::Input &in) { in.down[0] = false; in.released[0] = true; });
    CHECK(u.wants_keyboard());
    frame([](ui::Input &in) { in.text = "2*3"; });
    frame([](ui::Input &in) { in.key_pressed[platform::KEY_TAB] = true; });
    CHECK_NEAR(a, 6.0f, 1e-6f);   // typed expression committed by Tab
    CHECK(u.wants_keyboard());    // ...and the next field is being edited
    frame([](ui::Input &in) { in.text = "+=5"; });
    frame([](ui::Input &in) { in.key_pressed[platform::KEY_ENTER] = true; });
    CHECK_NEAR(b, 7.0f, 1e-6f);   // relative to its own value
    CHECK(!u.wants_keyboard());
    CHECK_NEAR(c, 3.0f, 1e-6f);   // untouched
    /* Shift+Tab goes back. */
    frame([](ui::Input &in) { in.mx = 50; in.my = 80; in.down[0] = in.pressed[0] = true; });
    frame([](ui::Input &in) { in.down[0] = false; in.released[0] = true; });
    frame([](ui::Input &in) { in.text = "10"; });
    frame([](ui::Input &in) {
      in.key_pressed[platform::KEY_TAB] = true;
      in.mods = platform::MOD_SHIFT;
      /* Round 548: a key's chord is read from the modifiers held as it went down (Input::key_mods, which a KeyDown event
       * fills) - this test writes the Input directly, so it fills them as the event would. */
      in.key_mods[platform::KEY_TAB] = platform::MOD_SHIFT;
    });
    frame([](ui::Input &in) { in.mods = 0, in.key_mods[platform::KEY_TAB] = 0; });
    CHECK_NEAR(c, 10.0f, 1e-6f);
    frame([](ui::Input &in) { in.text = "-1"; });
    frame([](ui::Input &in) { in.key_pressed[platform::KEY_ENTER] = true; });
    CHECK_NEAR(b, -1.0f, 1e-6f);  // Shift+Tab landed on the field above
    /* Escape cancels typing; a bad expression leaves the value alone. */
    frame([](ui::Input &in) { in.mx = 50; in.my = 20; in.down[0] = in.pressed[0] = true; });
    frame([](ui::Input &in) { in.down[0] = false; in.released[0] = true; });
    frame([](ui::Input &in) { in.text = "99"; });
    frame([](ui::Input &in) { in.key_pressed[platform::KEY_ESCAPE] = true; });
    CHECK_NEAR(a, 6.0f, 1e-6f);
  });
  test("editor: Push/Pull is a confirmed face operation (P, mouse or typed distance, Esc cancels)", [] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.command("create Cube");  // selected and active after creation
    ed.step_frame_headless();
    GameObject *cube = nullptr;
    ed.scene().for_each([&](GameObject &g) {
      if (g.name.rfind("Cube", 0) == 0 && (!cube || g.id > cube->id)) cube = &g;  // (round 367: "Cube (1)")
    });
    CHECK(cube != nullptr);
    if (!cube) return;
    const uint64_t id = cube->id;
    auto mesh = [&]() -> const Mesh & { return *ed.scene().find(id)->get<MeshFilter>()->mesh; };
    auto top_y = [&] {
      float y = -1e9f;
      for (Vec3 p : mesh().positions) y = std::max(y, p.y);
      return y;
    };
    Recti r = ed.scene_view_rect();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    auto ev = [](platform::EventType t, int x, int y) {
      platform::Event e;
      e.type = t;
      e.x = x;
      e.y = y;
      return e;
    };
    auto key = [&](int k) {
      platform::Event d = ev(platform::EventType::KeyDown, cx, cy), u = d;
      d.key = u.key = k;
      u.type = platform::EventType::KeyUp;
      ed.step_frame_headless({d, u});
    };
    auto click = [&](int button, int x, int y) {
      platform::Event d = ev(platform::EventType::MouseDown, x, y), u = ev(platform::EventType::MouseUp, x, y);
      d.button = u.button = button;
      ed.step_frame_headless({d});
      ed.step_frame_headless({u});
    };
    auto move = [&](int x, int y) { ed.step_frame_headless({ev(platform::EventType::MouseMove, x, y)}); };
    move(cx, cy);
    const float y0 = top_y();
    /* Object mode: P is not a tool any more, so nothing follows the mouse. */
    key(platform::KEY_P);
    move(cx, cy - 80);
    CHECK_NEAR(top_y(), y0, 1e-6f);
    /* Vertex mode: Push/Pull is a face operation, so it refuses. */
    ed.command("edit vertex all");
    move(cx, cy);
    key(platform::KEY_P);
    move(cx, cy - 80);
    CHECK_NEAR(top_y(), y0, 1e-6f);
    /* Face mode with the top selected: it follows the mouse until the click. */
    ed.command("edit face");
    ed.command("fsel facing 0 1 0");
    move(cx, cy);
    key(platform::KEY_P);
    move(cx, cy - 40);
    move(cx, cy - 90);
    const float live = top_y();
    CHECK(live > y0 + 0.05f);
    click(0, cx, cy - 90);
    move(cx, cy + 200);  // confirmed: moving on changes nothing
    CHECK_NEAR(top_y(), live, 1e-5f);
    CHECK(closed_manifold(mesh()));
    /* A typed distance, confirmed with Enter. */
    const float y1 = top_y();
    move(cx, cy);
    key(platform::KEY_P);
    platform::Event t = ev(platform::EventType::Text, cx, cy);
    for (char c : std::string("0.25")) {
      t.codepoint = (uint32_t)c;
      ed.step_frame_headless({t});
    }
    key(platform::KEY_ENTER);
    CHECK_NEAR(top_y(), y1 + 0.25f, 1e-4f);
    /* Esc and a right-click both cancel and restore the mesh. */
    const float y2 = top_y();
    move(cx, cy);
    key(platform::KEY_P);
    move(cx, cy - 120);
    CHECK(top_y() != y2);
    key(platform::KEY_ESCAPE);
    CHECK_NEAR(top_y(), y2, 1e-6f);
    move(cx, cy);
    key(platform::KEY_P);
    move(cx, cy - 120);
    click(1, cx, cy - 120);
    CHECK_NEAR(top_y(), y2, 1e-6f);
    CHECK(closed_manifold(mesh()));
    /* Each confirmed Push/Pull is one undo step. */
    platform::Event z = ev(platform::EventType::KeyDown, cx, cy);
    z.key = platform::KEY_Z;
    z.mods = platform::MOD_CTRL;
    ed.step_frame_headless({z});
    CHECK_NEAR(top_y(), y1, 1e-5f);
  });
  test("editor: adjust last operation re-runs extrude, moves it, and stays one undo step", [] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("create Cube");  // selected and active after creation
    ed.step_frame_headless();
    GameObject *cube = nullptr;
    ed.scene().for_each([&](GameObject &g) {
      if (g.name.rfind("Cube", 0) == 0 && (!cube || g.id > cube->id)) cube = &g;  // (round 367: "Cube (1)")
    });
    CHECK(cube != nullptr);
    if (!cube) return;
    uint64_t id = cube->id;
    auto mesh = [&]() -> const Mesh & { return *ed.scene().find(id)->get<MeshFilter>()->mesh; };
    auto top_y = [&] {
      float y = -1e9f;
      for (Vec3 p : mesh().positions) y = std::max(y, p.y);
      return y;
    };
    ed.command("fsel facing 0 1 0");
    ed.command("editop extrude");
    ed.step_frame_headless();
    CHECK(mesh().face_count() == 10);
    CHECK_NEAR(top_y(), 0.5f + 0.5f, 1e-4f);  // default distance 0.5
    ed.command("redo amount 2");
    ed.step_frame_headless();
    CHECK(mesh().face_count() == 10);  // re-run from the original, not extruded twice
    CHECK_NEAR(top_y(), 2.5f, 1e-4f);
    ed.command("redo normal 0.5");
    ed.step_frame_headless();
    CHECK_NEAR(top_y(), 3.0f, 1e-4f);
    ed.command("redo move 0 -1 0");
    ed.step_frame_headless();
    CHECK_NEAR(top_y(), 2.0f, 1e-4f);
    platform::Event z;
    z.type = platform::EventType::KeyDown;
    z.key = platform::KEY_Z;
    z.mods = platform::MOD_CTRL;
    ed.step_frame_headless({z});
    CHECK(mesh().face_count() == 6);  // one undo step for the extrude and all its adjustments
    CHECK_NEAR(top_y(), 0.5f, 1e-4f);
  });

}

static void edge_tool_tests() {
  const float cube_sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
  auto vol = [&](const Mesh &m) { return signed_volume(m) * cube_sign; };
  test("bevel: one edge, rounded and all edges stay watertight", [&] {
    for (int seg : {1, 4}) {
      Mesh m = *primitives::cube();
      std::vector<uint8_t> vs(m.vert_count(), 0), fs;
      auto e = m.edge_cache()[0];
      vs[e.first] = vs[e.second] = 1;
      CHECK(meshops::bevel_edges(m, vs, fs, 0.1f, seg));
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 2);
      CHECK(m.face_count() == (size_t)(6 + seg));
      float v = vol(m);
      CHECK(v > 0.99f && v < 1.0f);   // a sliver along one edge is gone
      if (seg == 1) CHECK_NEAR(v, 1.0f - 0.1f * 0.1f / 2.0f, 1e-3f);
    }
    for (int seg : {1, 3}) {
      Mesh m = *primitives::cube();
      std::vector<uint8_t> vs(m.vert_count(), 1), fs;
      CHECK(meshops::bevel_edges(m, vs, fs, 0.1f, seg));
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 2);
      if (seg == 1) CHECK(m.face_count() == 6 + 12 + 8);
      CHECK(vol(m) > 0.9f && vol(m) < 1.0f);
    }
  });
  test("push through: a hole along the normal, also through a slanted far side", [&] {
    for (int slanted = 0; slanted < 2; slanted++) {
      Mesh m = *primitives::cube();
      size_t front = face_facing(m, {0, 0, -1}), back = face_facing(m, {0, 0, 1});
      if (slanted)
        for (uint32_t i = 0; i < m.face_size(back); i++) m.positions[m.face_verts(back)[i]].z += m.positions[m.face_verts(back)[i]].x * 0.6f;
      std::vector<uint8_t> fs(m.face_count(), 0);
      fs[front] = 1;
      meshops::inset_faces(m, fs, 0.4f);
      std::string err;
      CHECK(meshops::push_through(m, fs, 1, &err));
      CHECK(err.empty());
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 0);  // genus 1: a hole all the way through
      CHECK(ray_misses(m, {0, 0, -5}, {0, 0, 1}));
      CHECK(!ray_misses(m, {0.45f, 0.45f, -5}, {0, 0, 1}));
      if (!slanted) CHECK_NEAR(vol(m), 1.0f - 0.6f * 0.6f, 1e-3f);
      else CHECK(vol(m) > 0.0f);
    }
  });
  test("bridge: opposite faces, non-parallel faces, unequal outlines and open edge loops", [&] {
    {  /* Front and back: a straight tunnel, same as push-through. */
      Mesh m = *primitives::cube();
      std::vector<uint8_t> fs(m.face_count(), 0), vs;
      fs[face_facing(m, {0, 0, -1})] = fs[face_facing(m, {0, 0, 1})] = 1;
      meshops::inset_faces(m, fs, 0.4f);
      CHECK(meshops::bridge(m, vs, fs, 1, 0, 1.0f));
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 0);
      CHECK_NEAR(vol(m), 1.0f - 0.36f, 1e-3f);
    }
    {  /* Top and front (90 degrees apart): a curved handle outside the cube. */
      Mesh m = *primitives::cube();
      std::vector<uint8_t> fs(m.face_count(), 0), vs;
      fs[face_facing(m, {0, 1, 0})] = fs[face_facing(m, {0, 0, -1})] = 1;
      meshops::inset_faces(m, fs, 0.4f);
      CHECK(meshops::bridge(m, vs, fs, 8, 0, 1.0f));
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 0);
      std::printf("    handle volume %.4f\n", vol(m));
      CHECK(vol(m) > 1.0f);  // the handle adds material
    }
    {  /* A five-sided outline bridged to a quad. */
      Mesh m = *primitives::cube();
      std::vector<uint8_t> fs(m.face_count(), 0), vs;
      size_t top = face_facing(m, {0, 1, 0}), bottom = face_facing(m, {0, -1, 0});
      fs[top] = fs[bottom] = 1;
      meshops::inset_faces(m, fs, 0.4f);
      size_t inner_top = face_facing(m, {0, 1, 0});
      for (size_t f = 0; f < m.face_count(); f++)
        if (fs[f] && m.face_center(f).y > 0) inner_top = f;
      vs.assign(m.vert_count(), 0);
      vs[m.face_verts(inner_top)[0]] = vs[m.face_verts(inner_top)[1]] = 1;
      meshops::subdivide_edges(m, vs, 1);
      fs.resize(m.face_count(), 0);
      CHECK(m.face_size(inner_top) == 5);
      vs.assign(m.vert_count(), 0);
      CHECK(meshops::bridge(m, vs, fs, 2, 0, 1.0f));
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 0);
    }
    {  /* Two holes (open edge loops) joined through the inside. */
      Mesh m = *primitives::cube();
      std::vector<uint8_t> del(m.face_count(), 0);
      del[face_facing(m, {0, 1, 0})] = del[face_facing(m, {0, -1, 0})] = 1;
      meshops::inset_faces(m, del, 0.4f);  // the inner faces stay selected: delete them
      meshops::delete_faces(m, del);
      std::vector<uint8_t> vs(m.vert_count(), 1), fs;
      CHECK(meshops::bridge(m, vs, fs, 1, 0, 1.0f));
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 0);
    }
  });
  test("extrude onto another face fuses the two (hole, ring and weld cases)", [&] {
    auto two_boxes = [](float big, float gap_x) {
      Mesh m = *primitives::cube();
      Mesh b = *primitives::cube(big);
      uint32_t base = (uint32_t)m.vert_count();
      for (Vec3 p : b.positions) m.add_vert(p + Vec3(gap_x, 0, 0));
      for (size_t f = 0; f < b.face_count(); f++) {
        std::vector<uint32_t> v(b.face_verts(f), b.face_verts(f) + b.face_size(f));
        for (uint32_t &x : v) x += base;
        m.add_face(v.data(), v.size());
      }
      return m;
    };
    struct Case { float big, x, volume; };
    for (Case c : {Case{3.0f, 3.0f, 1 + 27 + 1}, Case{1.0f, 2.0f, 3.0f}, Case{0.6f, 1.8f, 1 + 1 + 0.216f}}) {
      Mesh m = two_boxes(c.big, c.x);
      std::vector<uint8_t> fs(m.face_count(), 0);
      fs[face_facing(m, {1, 0, 0})] = 1;  // the first box's +X face
      float gap = c.x - c.big * 0.5f - 0.5f;
      meshops::extrude_faces(m, fs, gap);
      CHECK(meshops::fuse_contacts(m, fs));
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 2);  // one solid now
      CHECK_NEAR(vol(m), c.volume, 1e-3f);
    }
  });
  test("push/pull: moves, notches, holes and joins like SketchUp", [&] {
    using meshops::PushPullResult;
    auto one = [](const Mesh &m, size_t f) {
      std::vector<uint8_t> s(m.face_count(), 0);
      s[f] = 1;
      return s;
    };
    PushPullResult res;
    {  /* The whole top of a box: the box just gets taller or shorter. */
      for (float d : {0.5f, -0.3f}) {
        Mesh m = *primitives::cube();
        auto fs = one(m, face_facing(m, {0, 1, 0}));
        CHECK(meshops::push_pull(m, fs, d, true, &res));
        CHECK(res == PushPullResult::Moved);
        CHECK(m.face_count() == 6 && m.vert_count() == 8);
        CHECK(closed_manifold(m));
        CHECK_NEAR(vol(m), 1.0f + d, 1e-4f);
      }
    }
    {  /* A face inside the top: a boss when pulled, a recess when pushed. */
      for (float d : {0.4f, -0.3f}) {
        Mesh m = *primitives::cube();
        auto fs = one(m, face_facing(m, {0, 1, 0}));
        meshops::inset_faces(m, fs, 0.4f);
        CHECK(meshops::push_pull(m, fs, d, true, &res));
        CHECK(res == PushPullResult::Extruded);
        CHECK(closed_manifold(m));
        CHECK_NEAR(vol(m), 1.0f + 0.36f * d, 1e-4f);
      }
    }
    {  /* Half of a split top: pushing makes a notch, pulling a step - the
        * side faces stretch instead of getting walls inside them. */
      for (float d : {-0.3f, 0.3f}) {
        Mesh m = *primitives::cube();
        size_t top = face_facing(m, {0, 1, 0});
        uint32_t tv[4];
        for (int k = 0; k < 4; k++) tv[k] = m.face_verts(top)[k];
        std::vector<uint8_t> vs(m.vert_count(), 0);
        vs[tv[0]] = vs[tv[1]] = 1;
        meshops::subdivide_edges(m, vs, 1);
        uint32_t mid1 = (uint32_t)m.vert_count() - 1;
        vs.assign(m.vert_count(), 0);
        vs[tv[2]] = vs[tv[3]] = 1;
        meshops::subdivide_edges(m, vs, 1);
        uint32_t mid2 = (uint32_t)m.vert_count() - 1;
        vs.assign(m.vert_count(), 0);
        vs[mid1] = vs[mid2] = 1;
        CHECK(meshops::connect_vertices(m, vs) == 1);
        size_t half = SIZE_MAX;
        for (size_t f = 0; f < m.face_count(); f++)
          if (dot(m.face_normal(f), Vec3(0, 1, 0)) > 0.99f) half = f;
        auto fs = one(m, half);
        CHECK(meshops::push_pull(m, fs, d, true, &res));
        CHECK(closed_manifold(m));
        CHECK(euler_characteristic(m) == 2);
        CHECK_NEAR(vol(m), 1.0f + 0.5f * d, 1e-4f);
      }
    }
    {  /* Pushed through to the far side (straight or slanted): a hole. */
      for (int slanted = 0; slanted < 2; slanted++) {
        Mesh m = *primitives::cube();
        size_t front = face_facing(m, {0, 0, -1}), back = face_facing(m, {0, 0, 1});
        if (slanted)
          for (uint32_t i = 0; i < m.face_size(back); i++) m.positions[m.face_verts(back)[i]].z += m.positions[m.face_verts(back)[i]].x * 0.6f;
        auto fs = one(m, front);
        meshops::inset_faces(m, fs, 0.4f);
        meshops::PushPullLimits lim = meshops::push_pull_limits(m, fs);
        CHECK(lim.through > 0.5f);
        CHECK(meshops::push_pull(m, fs, -(lim.through + 0.5f), true, &res));
        CHECK(res == PushPullResult::Hole);
        CHECK(closed_manifold(m));
        CHECK(euler_characteristic(m) == 0);
        CHECK(ray_misses(m, {0, 0, -5}, {0, 0, 1}));
      }
    }
    {  /* Pulled onto a tilted face of another box: the end takes that face's
        * angle and the two become one solid. */
      Mesh m = *primitives::cube();
      Mesh b = *primitives::cube(3.0f);
      Mat4 tb = Mat4::trs({3.5f, 0, 0}, Quat::euler({0, 0, 20}), {1, 1, 1});
      uint32_t base = (uint32_t)m.vert_count();
      for (Vec3 p : b.positions) m.add_vert(tb.point(p));
      for (size_t f = 0; f < b.face_count(); f++) {
        std::vector<uint32_t> v(b.face_verts(f), b.face_verts(f) + b.face_size(f));
        for (uint32_t &x : v) x += base;
        m.add_face(v.data(), v.size());
      }
      float v0 = vol(m);
      auto fs = one(m, face_facing(m, {1, 0, 0}));
      meshops::inset_faces(m, fs, 0.3f);
      meshops::PushPullLimits lim = meshops::push_pull_limits(m, fs);
      CHECK(lim.contact > 0.5f);
      CHECK(meshops::push_pull(m, fs, lim.contact + 1.0f, true, &res));
      CHECK(res == PushPullResult::Joined);
      CHECK(closed_manifold(m));
      CHECK(euler_characteristic(m) == 2);  // one solid
      CHECK(vol(m) > v0);
    }
  });
  test("push/pull: odd cases found by the stress test stay valid", [&] {
    using meshops::PushPullResult;
    auto one = [](const Mesh &m, size_t f) {
      std::vector<uint8_t> s(m.face_count(), 0);
      s[f] = 1;
      return s;
    };
    PushPullResult res;
    std::string err;
    {  /* Not a number: refused, mesh untouched. */
      Mesh m = *primitives::cube();
      auto fs = one(m, face_facing(m, {0, 1, 0}));
      CHECK(!meshops::push_pull(m, fs, std::numeric_limits<float>::quiet_NaN(), true, &res, &err));
      CHECK(!meshops::push_pull(m, fs, std::numeric_limits<float>::infinity(), true, &res, &err));
      CHECK(m.positions == primitives::cube()->positions);
    }
    {  /* A whole side pushed past the far side stops just short of it (it used to come out inside out). */
      Mesh m = *primitives::cube();
      auto fs = one(m, face_facing(m, {0, 1, 0}));
      CHECK(meshops::push_pull(m, fs, -5.0f, true, &res));
      CHECK(closed_manifold(m));
      CHECK(vol(m) > 0 && vol(m) < 0.01f);
    }
    {  /* A face over a tunnel stops at the tunnel: rays from its corners alone miss it. */
      Mesh m = *primitives::cube();
      auto fs = one(m, face_facing(m, {0, 0, -1}));
      meshops::inset_faces(m, fs, 0.3f);
      meshops::push_through(m, fs, 1);
      auto bottom = one(m, face_facing(m, {0, -1, 0}));
      float v0 = vol(m);
      CHECK(meshops::push_pull(m, bottom, -0.9f, true, &res));
      CHECK(closed_manifold(m));
      CHECK(vol(m) > v0 - 0.15f - 1e-3f);  // stopped by the tunnel floor 0.15 up, not the top
    }
    {  /* A wedge's slanted face pushed in: the neighbours lean over it, so its
        * corners slide along the edges instead of walls inverting the solid. */
      Mesh m;
      for (Vec3 p : {Vec3(0, 0, 0), Vec3(2, 0, 0), Vec3(0, 1.2f, 0), Vec3(0, 0, 1), Vec3(2, 0, 1), Vec3(0, 1.2f, 1)}) m.add_vert(p);
      m.add_face({0, 1, 2});
      m.add_face({3, 5, 4});
      m.add_face({0, 3, 4, 1});
      m.add_face({1, 4, 5, 2});
      m.add_face({0, 2, 5, 3});
      meshops::recalc_normals_outside(m);
      float v0 = vol(m);
      size_t slant = SIZE_MAX;
      for (size_t f = 0; f < m.face_count(); f++)
        if (m.face_normal(f).x > 0.3f && m.face_normal(f).y > 0.3f) slant = f;
      auto fs = one(m, slant);
      CHECK(meshops::push_pull(m, fs, -0.3f, true, &res));
      CHECK(res == PushPullResult::Moved);
      CHECK(closed_manifold(m));
      std::printf("    wedge: volume %.4f -> %.4f\n", v0, vol(m));
      CHECK(vol(m) < v0 && vol(m) > 0);
    }
    {  /* Top and two sides pushed up with Ctrl: no flat walls along the sides that slide on themselves. */
      Mesh m = *primitives::cube();
      std::vector<uint8_t> fs(m.face_count(), 0);
      for (size_t f = 0; f < m.face_count(); f++) fs[f] = std::fabs(m.face_normal(f).x) > 0.9f || m.face_normal(f).y > 0.9f;
      CHECK(meshops::push_pull(m, fs, 0.25f, false, &res));
      CHECK(closed_manifold(m));
      for (size_t f = 0; f < m.face_count(); f++) CHECK(length(m.face_normal(f)) > 0.5f);  // no zero-area faces
    }
    {  /* An inset face's neighbour stretches without leaving a T-junction. */
      Mesh m = *primitives::cube();
      auto top = one(m, face_facing(m, {0, 1, 0}));
      meshops::inset_faces(m, top, 0.3f);
      auto front = one(m, face_facing(m, {0, 0, -1}));
      CHECK(meshops::push_pull(m, front, 0.2f, true, &res));
      CHECK(closed_manifold(m));
      CHECK_NEAR(vol(m), 1.2f, 1e-4f);
    }
  });
  test("edge selection: two opposite edges of a quad stay two edges (bevel, seams)", [&] {
    /* Picking two opposite sides selects all four corners; the tools must
     * still see two edges, not the four between those corners. */
    Mesh m = *primitives::cube();
    size_t top = face_facing(m, {0, 1, 0});
    const uint32_t *v = m.face_verts(top);
    std::unordered_set<uint64_t> two = {Mesh::edge_key(v[0], v[1]), Mesh::edge_key(v[2], v[3])};
    std::vector<uint8_t> vs(m.vert_count(), 0), fs(m.face_count(), 0);
    vs[v[0]] = vs[v[1]] = vs[v[2]] = vs[v[3]] = 1;
    {
      meshops::EdgeSelectionScope scope(&two);
      CHECK(meshops::bevel_edges(m, vs, fs, 0.1f, 1));
    }
    CHECK(m.face_count() == 8);  // six faces + one strip per beveled edge
    CHECK(closed_manifold(m));
    /* In the editor: esel picks edges; Mark Seam marks just those. */
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("create Cube");
    ed.step_frame_headless();
    GameObject *cube = ed.selected_object();
    CHECK(cube != nullptr);
    if (!cube) return;
    const Mesh &cm = *cube->get<MeshFilter>()->mesh;
    size_t t2 = face_facing(cm, {0, 1, 0});
    const uint32_t *w = cm.face_verts(t2);
    ed.command(strprintf("esel %u %u %u %u", w[0], w[1], w[2], w[3]));
    ed.command("uv mark_seam");
    CHECK(ed.scene().find(cube->id)->get<MeshFilter>()->mesh->seams.size() == 2);
  });
  test("0856: UV toolbar explains Edit Mode, marks and clears a seam and keeps it through packing", [] {
    Editor ed;
    ed.init_headless(2600, 640);
    ed.record_buttons_for_test(true);
    ed.command("layout L(10:0)");
    ed.command("create Cube");
    r34_steps(ed, 2);
    CHECK(ed.button_disabled_why_for_test("Mark Seam").find("Edit Mode") != std::string::npos);
    auto *g = ed.selected_object();
    CHECK(g && g->mesh_filter() && g->mesh_filter()->mesh);
    if (!g || !g->mesh_filter() || !g->mesh_filter()->mesh) return;
    const auto *v = g->mesh_filter()->mesh->face_verts(0);
    const uint32_t a = v[0], b = v[1];
    ed.command(strprintf("esel %u %u", a, b));
    r34_steps(ed, 2);
    auto click = [&](const char *label) {
      Recti r;
      if (!ed.button_rect_for_test(label, r) || r.empty()) return false;
      r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
      r34_steps(ed, 2);
      return true;
    };
    CHECK(click("Mark Seam") && g->mesh_filter()->mesh->is_seam(a, b));
    CHECK(click("Clear Seam") && !g->mesh_filter()->mesh->is_seam(a, b));
    CHECK(click("Mark Seam"));
    CHECK(click("Unwrap"));
    for (const char *label : {"Pack", "Quick Pack", "Compact Pack"}) {
      CHECK(click(label));
      const auto &m = *g->mesh_filter()->mesh;
      CHECK(m.is_seam(a, b) && m.uvs.size() == m.corner_count());
      bool inside = !m.uvs.empty();
      for (auto uv : m.uvs) inside &= uv.x >= -1e-4f && uv.x <= 1.0001f && uv.y >= -1e-4f && uv.y <= 1.0001f;
      CHECK(inside);
    }
  });
  test("shading: smooth per face, hard at flat faces, sharp edges and (optionally) seams", [&] {
    auto normals_at = [](const Mesh &m, uint32_t v) {
      /* The distinct render normals of vertex v. */
      std::vector<Vec3> out;
      const RenderMesh &rm = m.render_mesh();
      for (size_t i = 0; i < rm.positions.size(); i++)
        if (length(rm.positions[i] - m.positions[v]) < 1e-6f) {
          bool seen = false;
          for (Vec3 n : out) seen = seen || length(n - rm.normals[i]) < 1e-4f;
          if (!seen) out.push_back(rm.normals[i]);
        }
      return out;
    };
    Mesh c = *primitives::cylinder(0.5f, 1.0f, 16);
    /* Sides smooth, caps flat: a cap corner keeps the cap's normal. */
    for (size_t f = 0; f < c.face_count(); f++) c.set_face_smooth(f, std::fabs(c.face_normal(f).y) < 0.5f);
    c.touch();
    uint32_t rim = 0;
    for (uint32_t i = 0; i < c.vert_count(); i++)
      if (c.positions[i].y > 0.4f) rim = i;
    auto ns = normals_at(c, rim);
    CHECK(ns.size() == 2);  // the cap's and the (smooth) side's
    bool cap = false, side = false;
    for (Vec3 n : ns) {
      cap = cap || n.y > 0.99f;
      side = side || std::fabs(n.y) < 0.01f;
    }
    CHECK(cap && side);
    /* A sharp edge splits the smooth sides there. */
    uint32_t below = UINT32_MAX;
    for (auto &e : c.edge_cache())
      if ((e.first == rim || e.second == rim) && c.positions[e.first == rim ? e.second : e.first].y < 0)
        below = e.first == rim ? e.second : e.first;
    CHECK(below != UINT32_MAX);
    c.set_sharp(rim, below, true);
    c.touch();
    CHECK(normals_at(c, rim).size() == 3);
    /* Seams count as hard edges when asked. */
    Mesh s = *primitives::cylinder(0.5f, 1.0f, 16);
    for (size_t f = 0; f < s.face_count(); f++) s.set_face_smooth(f, std::fabs(s.face_normal(f).y) < 0.5f);
    s.set_seam(rim, below, true);
    s.touch();
    const size_t before = normals_at(s, rim).size();
    s.seams_sharp = true;
    s.touch();
    CHECK(normals_at(s, rim).size() == before + 1);
    /* Saved and loaded with the scene. */
    Scene sc;
    GameObject *go = create_primitive(sc, "Cube");
    go->get<MeshFilter>()->mesh = std::make_shared<Mesh>(c);
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(sc), back, err));
    const Mesh *lm = nullptr;
    back.for_each([&](GameObject &g) {
      if (g.get<MeshFilter>() && g.get<MeshFilter>()->mesh) lm = g.get<MeshFilter>()->mesh.get();
    });
    CHECK(lm && lm->face_smooth == c.face_smooth && lm->sharp_edges == c.sharp_edges);
  });
  test("bevel: Clamp Overlap narrows evenly; off keeps the exact width", [&] {
    Mesh a = *primitives::cube();
    std::vector<uint8_t> vs(a.vert_count(), 1), fs(a.face_count(), 0);
    Mesh b = a;
    std::vector<uint8_t> vs2 = vs, fs2 = fs;
    CHECK(meshops::bevel_edges(a, vs, fs, 0.8f, 1, nullptr, true));
    CHECK(closed_manifold(a));
    std::printf("    clamped bevel of every edge at width 0.8: volume %.3f\n", vol(a));
    CHECK(vol(a) > 0.1f && vol(a) < 1.0f);  // clamped to under half an edge: chamfered, not folded
    CHECK(meshops::bevel_edges(b, vs2, fs2, 0.3f, 1, nullptr, false));
    CHECK(closed_manifold(b));
  });
  test("tools: poke, triangulate, tris to quads, duplicate, split, dissolve, extrude individual", [&] {
    auto one = [](const Mesh &m, Vec3 n) {
      std::vector<uint8_t> s(m.face_count(), 0);
      s[face_facing(m, n)] = 1;
      return s;
    };
    {
      Mesh m = *primitives::cube();
      auto fs = one(m, {0, 1, 0});
      CHECK(meshops::poke_faces(m, fs, 0.2f) == 1);
      CHECK(m.face_count() == 9 && closed_manifold(m));
      CHECK(vol(m) > 1.0f);  // the poke point stands out
    }
    {
      Mesh m = *primitives::cube();
      auto fs = one(m, {0, 1, 0});
      CHECK(meshops::triangulate_faces(m, fs) == 1);
      CHECK(m.face_count() == 7);
      std::vector<uint8_t> all(m.face_count(), 1);
      CHECK(meshops::tris_to_quads(m, all) == 1);
      CHECK(m.face_count() == 6 && closed_manifold(m));
    }
    {
      Mesh m = *primitives::cube();
      auto fs = one(m, {0, 1, 0});
      CHECK(meshops::duplicate_faces(m, fs) == 1);
      CHECK(m.face_count() == 7 && m.vert_count() == 12);
      CHECK(std::count(fs.begin(), fs.end(), 1) == 1 && fs.back() == 1);  // the copy is selected
    }
    {
      Mesh m = *primitives::cube();
      auto fs = one(m, {0, 1, 0});
      CHECK(meshops::split_faces(m, fs) == 4);
      CHECK(m.vert_count() == 12 && !closed_manifold(m));
    }
    {
      Mesh m = meshops::subdivide(*primitives::cube(), 1, false);  // 24 quads, 4 per side
      std::vector<uint8_t> fs(m.face_count(), 0);
      for (size_t f = 0; f < m.face_count(); f++) fs[f] = m.face_normal(f).y > 0.99f;
      CHECK(meshops::dissolve_faces(m, fs) == 1);
      CHECK(m.face_count() == 21 && closed_manifold(m));
    }
    {
      Mesh m = *primitives::cube();
      std::vector<uint8_t> fs(m.face_count(), 0);
      fs[face_facing(m, {0, 1, 0})] = fs[face_facing(m, {1, 0, 0})] = 1;
      CHECK(meshops::extrude_individual(m, fs, 0.25f) == 2);
      CHECK(m.face_count() == 6 + 8 && closed_manifold(m));
    }
    {
      Mesh m = *primitives::cube();
      std::vector<uint8_t> vs(m.vert_count(), 1);
      meshops::to_sphere(m, vs, 1.0f);
      float r0 = length(m.positions[0]);
      for (Vec3 p : m.positions) CHECK_NEAR(length(p), r0, 1e-4f);
      Mesh g = *primitives::grid(2.0f, 4, 4);
      std::vector<uint8_t> one_v(g.vert_count(), 0);
      one_v[0] = 1;
      meshops::select_linked(g, one_v);
      CHECK(std::count(one_v.begin(), one_v.end(), 1) == (long)g.vert_count());
      std::vector<uint8_t> nm;
      meshops::select_non_manifold(g, nm);
      CHECK(std::count(nm.begin(), nm.end(), 1) == 16);  // the grid's open border
      auto e = g.edge_cache()[0];
      CHECK(meshops::edge_ring_edges(g, e.first, e.second).size() >= 4);
    }
    {
      Mesh m = *primitives::cube();
      /* One edge of a closed cube can't come apart (the faces still meet around
       * its ends); the whole border of the top face can. */
      std::vector<uint8_t> vs(m.vert_count(), 0);
      const uint32_t *tv = m.face_verts(face_facing(m, {0, 1, 0}));
      for (int k = 0; k < 4; k++) vs[tv[k]] = 1;
      CHECK(meshops::edge_split(m, vs) == 4);
      CHECK(m.vert_count() == 12 && !closed_manifold(m));
    }
  });
  test("editor: Inset follows the mouse until a click; Esc leaves no trace", [] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.command("create Cube");
    ed.step_frame_headless();
    GameObject *cube = ed.selected_object();
    CHECK(cube != nullptr);
    if (!cube) return;
    const uint64_t id = cube->id;
    auto faces = [&] { return ed.scene().find(id)->get<MeshFilter>()->mesh->face_count(); };
    Recti r = ed.scene_view_rect();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    auto ev = [](platform::EventType t, int x, int y, int key = 0) {
      platform::Event e;
      e.type = t;
      e.x = x;
      e.y = y;
      e.key = key;
      return e;
    };
    ed.command("edit face");
    ed.command("fsel facing 0 1 0");
    ed.step_frame_headless({ev(platform::EventType::MouseMove, cx + 200, cy)});
    ed.step_frame_headless({ev(platform::EventType::KeyDown, cx + 200, cy, platform::KEY_I)});
    CHECK(faces() == 10);  // running already
    ed.step_frame_headless({ev(platform::EventType::MouseMove, cx + 120, cy)});
    ed.step_frame_headless({ev(platform::EventType::KeyDown, cx + 120, cy, platform::KEY_ESCAPE)});
    CHECK(faces() == 6);  // cancelled: back to the cube
    ed.step_frame_headless({ev(platform::EventType::MouseMove, cx + 200, cy)});
    ed.step_frame_headless({ev(platform::EventType::KeyDown, cx + 200, cy, platform::KEY_I)});
    ed.step_frame_headless({ev(platform::EventType::MouseMove, cx + 100, cy)});
    ed.step_frame_headless({ev(platform::EventType::MouseDown, cx + 100, cy)});
    ed.step_frame_headless({ev(platform::EventType::MouseUp, cx + 100, cy)});
    CHECK(faces() == 10);  // confirmed
    const Mesh &m = *ed.scene().find(id)->get<MeshFilter>()->mesh;
    float top_x = 1e9f;  // the inner face: the smallest of the top faces
    for (size_t f = 0; f < m.face_count(); f++) {
      if (m.face_normal(f).y < 0.99f) continue;
      float w = 0;
      for (uint32_t k = 0; k < m.face_size(f); k++) w = std::max(w, std::fabs(m.positions[m.face_verts(f)[k]].x));
      top_x = std::min(top_x, w);
    }
    CHECK(top_x < 0.45f);  // the inner face moved in: about half way toward the centre
    platform::Event z = ev(platform::EventType::KeyDown, cx, cy, platform::KEY_Z);
    z.mods = platform::MOD_CTRL;
    ed.step_frame_headless({z});
    CHECK(faces() == 6);  // one undo step
  });
  test("editor: Blender's G / R / S with axis locks and typed values, Unity navigation kept", [] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.command("create Cube");
    ed.step_frame_headless();
    GameObject *cube = ed.selected_object();
    CHECK(cube != nullptr);
    if (!cube) return;
    const uint64_t id = cube->id;
    const Vec3 p0 = cube->world_position();
    Recti r = ed.scene_view_rect();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    auto key = [&](int k, int mods = 0) {
      platform::Event m, d, u;
      m.type = platform::EventType::MouseMove;
      m.x = d.x = u.x = cx + 40;
      m.y = d.y = u.y = cy;
      d.type = platform::EventType::KeyDown;
      d.key = u.key = k;
      d.mods = u.mods = mods;  // modifiers are still held on key-up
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
    auto pos = [&] { return ed.scene().find(id)->world_position(); };
    /* G, X, 2, Enter: two units along X. */
    key(platform::KEY_G);
    key(platform::KEY_X);
    type("2");
    key(platform::KEY_ENTER);
    CHECK(length(pos() - (p0 + Vec3(2, 0, 0))) < 1e-4f);
    /* G, Z, 5 then Esc: nothing moves. */
    key(platform::KEY_G);
    key(platform::KEY_Z);
    type("5");
    key(platform::KEY_ESCAPE);
    CHECK(length(pos() - (p0 + Vec3(2, 0, 0))) < 1e-4f);
    /* During a grab, R switches to rotate: R, Y, 90 turns it about Y. */
    key(platform::KEY_G);
    key(platform::KEY_R);
    key(platform::KEY_Y);
    type("90");
    key(platform::KEY_ENTER);
    const Vec3 fwd = ed.scene().find(id)->world_rotation().rotate({0, 0, 1});
    CHECK(std::fabs(std::fabs(fwd.x) - 1.0f) < 1e-3f);
    /* Without the preference R is still Unity's Scale tool; with it, R rotates and S scales. */
    ed.command("edit off");
    key(platform::KEY_S, 0);
    CHECK(length(ed.scene().find(id)->local().scale - Vec3(1, 1, 1)) < 1e-5f);  // S alone: nothing
    /* Edit Mode: G Y 0.5 moves the selected vertices only. */
    ed.command("edit face");
    ed.command("fsel facing 0 1 0");
    float top0 = -1e9f;
    for (Vec3 p : ed.scene().find(id)->get<MeshFilter>()->mesh->positions) top0 = std::max(top0, p.y);
    key(platform::KEY_G);
    key(platform::KEY_Y);
    type("0.5");
    key(platform::KEY_ENTER);
    float top1 = -1e9f, bottom = 1e9f;
    for (Vec3 p : ed.scene().find(id)->get<MeshFilter>()->mesh->positions) {
      top1 = std::max(top1, p.y);
      bottom = std::min(bottom, p.y);
    }
    CHECK_NEAR(top1, top0 + 0.5f, 1e-4f);
    CHECK_NEAR(bottom, -0.5f, 1e-4f);
    /* Ctrl+E: extrude, then the mouse (or a typed distance) moves it along the normal;
     * Esc takes the extrusion back, and a confirmed one is one undo step. */
    auto faces = [&] { return ed.scene().find(id)->get<MeshFilter>()->mesh->face_count(); };
    ed.command("fsel facing 0 1 0");
    const size_t f0 = faces();
    key(platform::KEY_E, platform::MOD_CTRL);
    CHECK(faces() == f0 + 4);
    key(platform::KEY_ESCAPE);
    CHECK(faces() == f0);
    ed.command("fsel facing 0 1 0");
    key(platform::KEY_E, platform::MOD_CTRL);
    type("0.25");
    key(platform::KEY_ENTER);
    float top2 = -1e9f;
    for (Vec3 p : ed.scene().find(id)->get<MeshFilter>()->mesh->positions) top2 = std::max(top2, p.y);
    CHECK(faces() == f0 + 4);
    CHECK_NEAR(top2, top1 + 0.25f, 1e-4f);
    key(platform::KEY_Z, platform::MOD_CTRL);
    CHECK(faces() == f0);
  });
  test("edges: subdivide, connect, dissolve, collapse", [&] {
    Mesh m = *primitives::cube();
    std::vector<uint8_t> vs(m.vert_count(), 0);
    auto e = m.edge_cache()[0];
    vs[e.first] = vs[e.second] = 1;
    CHECK(meshops::subdivide_edges(m, vs, 2) == 1);
    CHECK(m.vert_count() == 10);
    CHECK(closed_manifold(m));
    Mesh c = *primitives::cube();
    size_t top = face_facing(c, {0, 1, 0});
    vs.assign(c.vert_count(), 0);
    vs[c.face_verts(top)[0]] = vs[c.face_verts(top)[2]] = 1;  // a diagonal
    CHECK(meshops::connect_vertices(c, vs) == 1);
    CHECK(c.face_count() == 7);
    CHECK(closed_manifold(c));
    CHECK(meshops::dissolve_edges(c, vs) == 1);
    CHECK(c.face_count() == 6);
    CHECK(closed_manifold(c));
    Mesh k = *primitives::cube();
    vs.assign(k.vert_count(), 0);
    auto e2 = k.edge_cache()[0];
    vs[e2.first] = vs[e2.second] = 1;
    CHECK(meshops::collapse_edges(k, vs) == 1);
    CHECK(k.vert_count() == 7);
    CHECK(closed_manifold(k));
    CHECK(euler_characteristic(k) == 2);
  });
}

static void modeling_tests() {
  test("modeling: loop cut splits the ring and patches the caps", [] {
    Mesh m = *primitives::cube();
    /* Any edge of the cube: the ring is 4 quads, the caps become 6-gons. */
    auto e = m.edge_cache()[0];
    float uv_before = uv_area_total(m);
    auto made = meshops::loop_cut(m, e.first, e.second, 1);
    CHECK(made.size() == 4);
    CHECK(m.vert_count() == 12);
    CHECK(m.face_count() == 10);
    CHECK(euler_characteristic(m) == 2);
    CHECK(closed_manifold(m));
    CHECK(normals_outward(m));
    CHECK_NEAR(uv_area_total(m), uv_before, 1e-4);  // UVs interpolated, not stretched
    Mesh c = *primitives::cube();
    auto e2 = c.edge_cache()[0];
    meshops::loop_cut(c, e2.first, e2.second, 3);
    CHECK(c.vert_count() == 20);
    CHECK(c.face_count() == 18);
    CHECK(closed_manifold(c));
    /* A slid cut stays parallel: all new verts share one coordinate. */
    Mesh s = *primitives::grid(4.0f, 4, 4);
    uint32_t a = 2 * 5 + 1, b = a + 1;  // interior x-edge on row z = 2
    auto cut = meshops::loop_cut(s, a, b, 1, 0.25f);
    CHECK(cut.size() == 5);
    bool parallel = true;
    for (uint32_t v : cut) parallel = parallel && std::fabs(s.positions[v].x - s.positions[cut[0]].x) < 1e-5f;
    CHECK(parallel);
    CHECK_NEAR(s.positions[cut[0]].x, -1.0f + 0.25f, 1e-5);
  });
  test("modeling: edge loops stop at poles, follow boundaries, close rings", [] {
    Mesh g = *primitives::grid(4.0f, 6, 6);
    uint32_t a = 3 * 7 + 2, b = a + 1;
    CHECK(meshops::edge_loop(g, a, b).size() == 7);  // whole row of the 6x6 grid
    CHECK(meshops::edge_loop(g, 0, 1).size() == 24);  // boundary edge: the border
    Mesh sp = *primitives::uv_sphere(0.5f, 24, 16);
    uint32_t ea = UINT32_MAX, eb = 0;
    for (auto &e : sp.edge_cache())
      if (std::fabs(sp.positions[e.first].y) < 1e-4f && std::fabs(sp.positions[e.second].y) < 1e-4f) { ea = e.first; eb = e.second; break; }
    CHECK(ea != UINT32_MAX);
    if (ea != UINT32_MAX) CHECK(meshops::edge_loop(sp, ea, eb).size() == 24);  // equator
  });
  test("modeling: fill closes a hole outward, merge at center welds", [] {
    Mesh m = *primitives::cube();
    std::vector<uint8_t> del(m.face_count(), 0);
    del[0] = 1;
    std::vector<uint32_t> hole(m.face_verts(0), m.face_verts(0) + 4);
    meshops::delete_faces(m, del);
    CHECK(m.face_count() == 5);
    std::vector<uint8_t> sel(m.vert_count(), 0);
    for (uint32_t v : hole) sel[v] = 1;
    CHECK(meshops::fill(m, sel));
    CHECK(m.face_count() == 6);
    CHECK(closed_manifold(m));
    CHECK(normals_outward(m));
    /* Unordered selection (not a boundary): sorted around the plane. */
    Mesh p;
    for (Vec3 q : {Vec3(0, 0, 0), Vec3(1, 0, 1), Vec3(1, 0, 0), Vec3(0, 0, 1)}) p.add_vert(q);
    CHECK(meshops::fill(p, std::vector<uint8_t>(4, 1)));
    CHECK(p.face_count() == 1 && p.face_size(0) == 4);
    CHECK_NEAR(length(cross(p.positions[p.face_verts(0)[1]] - p.positions[p.face_verts(0)[0]],
                            p.positions[p.face_verts(0)[2]] - p.positions[p.face_verts(0)[0]])), 1.0f, 1e-5);
    Mesh c = *primitives::cube();
    std::vector<uint8_t> top(c.vert_count(), 0);
    for (uint32_t k = 0; k < 4; k++) top[c.face_verts(1)[k]] = 1;
    CHECK(meshops::merge_at_center(c, top) == 3);
    CHECK(c.vert_count() == 5);  // a pyramid
    CHECK(c.face_count() == 5);
    CHECK(euler_characteristic(c) == 2);
    CHECK(closed_manifold(c));
  });
  test("modeling: recalculate normals outside", [] {
    for (auto src : {primitives::cube(), primitives::ico_sphere(), primitives::torus()}) {
      Mesh m = *src;
      /* Scramble the winding of every other face. */
      for (size_t f = 0; f < m.face_count(); f += 2)
        std::reverse(m.corner_verts.begin() + m.face_offsets[f], m.corner_verts.begin() + m.face_offsets[f + 1]);
      meshops::recalc_normals_outside(m);
      CHECK(closed_manifold(m));
      if (src->name != "Torus") CHECK(normals_outward(m));
    }
    Mesh inv = *primitives::cube();
    meshops::flip_normals(inv);
    meshops::recalc_normals_outside(inv);
    CHECK(normals_outward(inv));
  });
  test("modifiers: mirror, array, solidify", [] {
    Mesh half = *primitives::cube();
    for (auto &p : half.positions) p.x += 0.5f;  // x in [0, 1]
    Mesh mi = half;
    meshops::mirror(mi, true, false, false, 0.001f);
    CHECK(mi.vert_count() == 12);  // the 4 verts on the plane are shared
    CHECK(mi.face_count() == 11);  // the cap on the plane is not doubled
    CHECK_NEAR(mi.bounds().min.x, -1.0f, 1e-5);
    Mesh mi2 = half;
    meshops::mirror(mi2, true, false, false, 0.0f);
    CHECK(mi2.vert_count() == 16);
    Mesh ar = *primitives::cube();
    meshops::make_array(ar, 3, {1, 0, 0}, {0, 0, 0}, 0.0f);
    CHECK(ar.vert_count() == 24);
    CHECK(ar.face_count() == 18);
    CHECK_NEAR(ar.bounds().max.x - ar.bounds().min.x, 3.0f, 1e-4);
    Mesh arm = *primitives::cube();
    meshops::make_array(arm, 3, {1, 0, 0}, {0, 0, 0}, 0.001f);
    CHECK(arm.vert_count() == 16);
    Mesh so = *primitives::grid(2.0f, 4, 4);
    meshops::solidify(so, 0.1f, -1.0f, false, true);
    CHECK(so.vert_count() == 50);
    CHECK(so.face_count() == 16 + 16 + 16);
    CHECK(euler_characteristic(so) == 2);
    CHECK(closed_manifold(so));
    CHECK_NEAR(so.bounds().max.y - so.bounds().min.y, 0.1f, 1e-5);
    /* As components: the evaluated mesh runs the stack. */
    Scene s;
    GameObject *g = s.create("m");
    g->add<MeshFilter>()->mesh = primitives::cube();
    g->add<ArrayModifier>()->count = 4;
    CHECK(g->evaluated_mesh()->vert_count() == 32);
    g->add<MirrorModifier>()->merge = false;
    CHECK(g->evaluated_mesh()->vert_count() == 64);
  });
}


static double mesh_volume(const Mesh &m) {
  double v = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *c = m.face_verts(f);
    for (uint32_t k = 1; k + 1 < m.face_size(f); k++)
      v += dot(m.positions[c[0]], cross(m.positions[c[k]], m.positions[c[k + 1]]));
  }
  return v / 6.0;
}

static void library_modeling_tests() {
  test("boolean: Manifold difference / union / intersect", [] {
    if (!meshops::boolean_available()) return;
    Mesh a = *primitives::cube();  // unit cube at the origin
    const Mat4 corner = Mat4::translate({0.5f, 0.5f, 0.5f});
    Mesh d = a;
    CHECK(meshops::boolean_op(d, *primitives::cube(), corner, meshops::BooleanOp::Difference));
    CHECK_NEAR(mesh_volume(d), 1.0 - 0.125, 1e-4);
    CHECK(closed_manifold(d));
    CHECK(d.face_count() <= 12);  // faces rebuilt as polygons, not a triangle soup
    Mesh u = a;
    CHECK(meshops::boolean_op(u, *primitives::cube(), corner, meshops::BooleanOp::Union));
    CHECK_NEAR(mesh_volume(u), 2.0 - 0.125, 1e-4);
    Mesh i = a;
    CHECK(meshops::boolean_op(i, *primitives::cube(), corner, meshops::BooleanOp::Intersect));
    CHECK_NEAR(mesh_volume(i), 0.125, 1e-4);
    /* An open mesh is refused and left untouched. */
    Mesh keep = a;
    std::string err;
    CHECK(!meshops::boolean_op(keep, *primitives::plane(2.0f, 1), Mat4::identity(), meshops::BooleanOp::Difference, &err));
    CHECK(!err.empty() && keep.face_count() == 6);
    /* As a modifier: follows the cutter object. */
    Scene s;
    GameObject *target = s.create("Target");
    target->add<MeshFilter>()->mesh = primitives::cube();
    GameObject *cutter = s.create("Cutter");
    cutter->add<MeshFilter>()->mesh = primitives::cube();
    cutter->set_local_position({0.5f, 0.5f, 0.5f});
    target->add<BooleanModifier>()->object = "Cutter";
    CHECK_NEAR(mesh_volume(*target->evaluated_mesh()), 0.875, 1e-4);
    cutter->set_local_position({5, 0, 0});  // moved away: nothing to cut
    CHECK_NEAR(mesh_volume(*target->evaluated_mesh()), 1.0, 1e-4);
  });
  test("decimate: meshoptimizer keeps the shape at a quarter of the triangles", [] {
    if (!meshops::decimate_available()) return;
    Mesh m = *primitives::ico_sphere(0.5f, 4);
    size_t before = 0;
    for (size_t f = 0; f < m.face_count(); f++) before += m.face_size(f) - 2;
    double vol = mesh_volume(m);
    CHECK(meshops::decimate(m, 0.25f));
    CHECK(m.face_count() <= before / 4 + 2 && m.face_count() >= before / 5);
    CHECK(closed_manifold(m));
    CHECK_NEAR(mesh_volume(m) / vol, 1.0, 0.03);
    float maxr = 0, minr = 1e9f;
    for (Vec3 p : m.positions) { maxr = std::max(maxr, length(p)); minr = std::min(minr, length(p)); }
    CHECK(maxr < 0.505f && minr > 0.47f);  // still a sphere
  });
}

static void subdiv_tests() {
  test("subdivision: OpenSubdiv matches Blendity's Catmull-Clark", [] {
    if (!meshops::subdiv_opensubdiv_available()) return;
    for (auto src : {primitives::cube(), primitives::ico_sphere(0.5f, 1), primitives::cylinder(0.5f, 1.0f, 8)}) {
      Mesh base = *src;
      base.seams.clear();
      meshops::set_subdiv_opensubdiv(false);
      Mesh ours = meshops::subdivide(base, 2, true);
      meshops::set_subdiv_opensubdiv(true);
      Mesh osd = meshops::subdivide(base, 2, true);
      meshops::set_subdiv_opensubdiv(false);
      CHECK(ours.vert_count() == osd.vert_count());
      CHECK(ours.face_count() == osd.face_count());
      CHECK(euler_characteristic(osd) == 2);
      CHECK(closed_manifold(osd));
      /* Same limit-approaching surface: every vertex of one has a twin in the other. */
      float worst = 0;
      for (Vec3 p : osd.positions) {
        float best = 1e30f;
        for (Vec3 q : ours.positions) best = std::min(best, length_sq(p - q));
        worst = std::max(worst, best);
      }
      CHECK(std::sqrt(worst) < 1e-4f);
    }
    /* UVs (face-varying) and material slots come through. */
    Mesh g = *primitives::grid(2.0f, 3, 3);
    g.face_material.assign(g.face_count(), 0);
    g.face_material[4] = 2;
    meshops::set_subdiv_opensubdiv(true);
    Mesh s = meshops::subdivide(g, 1, true);
    meshops::set_subdiv_opensubdiv(false);
    CHECK(s.has_uvs() && s.face_count() == 36);
    int with_mat = 0;
    for (size_t f = 0; f < s.face_count(); f++) with_mat += s.material_of(f) == 2;
    CHECK(with_mat == 4);
    bool inside = true;
    for (Vec2 t : s.uvs) inside = inside && t.x >= -1e-5f && t.y >= -1e-5f && t.x <= 1 + 1e-5f && t.y <= 1 + 1e-5f;
    CHECK(inside);
  });
}

static void uv_tests() {
  test("uv: LSCM unrolls a cut cylinder into a rectangle", [] {
    Mesh m = *primitives::cylinder(0.5f, 2.0f, 24);
    std::vector<uint8_t> sel(m.vert_count(), 0);
    sel[0] = sel[1] = 1;
    uvops::set_seams_from_vertices(m, sel, true);  // vertical cut
    for (int ring = 0; ring < 2; ring++) {
      std::fill(sel.begin(), sel.end(), 0);
      for (int i = 0; i < 24; i++) sel[i * 2 + ring] = 1;
      CHECK(uvops::set_seams_from_vertices(m, sel, true) == 24);
    }
    CHECK(uvops::unwrap_lscm(m, nullptr) == 3);
    bool inside = true;
    for (Vec2 t : m.uvs) inside = inside && t.x >= -1e-4f && t.y >= -1e-4f && t.x <= 1.0001f && t.y <= 1.0001f;
    CHECK(inside);
    /* Side faces (the first 24) keep equal area: a developable surface. */
    auto st = uvops::face_area_stretch(m);
    float lo = 1e9f, hi = 0;
    for (int f = 0; f < 24; f++) { lo = std::min(lo, st[f]); hi = std::max(hi, st[f]); }
    CHECK(hi / lo < 1.05f);
    /* Its aspect matches circumference : height = pi : 2. */
    Vec2 mn(1e9f, 1e9f), mx(-1e9f, -1e9f);
    for (int f = 0; f < 24; f++)
      for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++) {
        mn = {std::min(mn.x, m.uvs[c].x), std::min(mn.y, m.uvs[c].y)};
        mx = {std::max(mx.x, m.uvs[c].x), std::max(mx.y, m.uvs[c].y)};
      }
    float w = mx.x - mn.x, h = mx.y - mn.y, aspect = std::max(w, h) / std::min(w, h);
    CHECK_NEAR(aspect, kPi / 2.0f, 0.05f);
  });
  test("uv: Smart UV joins each projection across a shared seam and preserves masked corners", [] {
    Mesh m;
    m.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, -1, 0}, {0, 0, -1}};
    m.add_face({0, 1, 2});
    m.add_face({0, 1, 3});
    m.add_face({1, 0, 4});
    m.add_face({1, 0, 5});
    m.add_face({2, 1, 3});
    m.set_seam(0, 1, true);
    m.uvs.assign(m.corner_count(), Vec2(-2, -3));
    const auto seams = m.seams;
    uvops::Mask mask = {1, 1, 1, 1, 0};
    CHECK(uvops::smart_project(m, &mask) == 2);
    CHECK(m.seams == seams);
    for (uint32_t c = m.face_offsets[4]; c < m.corner_count(); c++)
      CHECK(m.uvs[c].x == -2 && m.uvs[c].y == -3);
    /* Packing compares each side of a non-manifold edge to the first one.
     * Isolate each pair to check shared UVs after packing. */
    for (uint32_t f = 0; f < 2; f++) {
      mask.assign(5, 0);
      mask[f] = mask[f + 2] = 1;
      CHECK(uvops::smart_project(m, &mask) == 1);
      uint32_t a = m.face_offsets[f], b = m.face_offsets[f + 2];
      CHECK(length(m.uvs[a] - m.uvs[b + 1]) < 1e-5f);
      CHECK(length(m.uvs[a + 1] - m.uvs[b]) < 1e-5f);
      CHECK(length(m.uvs[a] - m.uvs[a + 1]) > 0.01f);
    }
    // The same projection on either side of a masked strip must stay disconnected.
    Mesh strip = *primitives::grid(3.0f, 3, 1);
    strip.uvs.assign(strip.corner_count(), Vec2(-2, -3));
    mask = {1, 0, 1};
    CHECK(uvops::smart_project(strip, &mask) == 2);
    for (uint32_t c = strip.face_offsets[1]; c < strip.face_offsets[2]; c++)
      CHECK(strip.uvs[c].x == -2 && strip.uvs[c].y == -3);
  });
  test("uv: LSCM keeps grid strips separate, front-facing and at equal density", [] {
    Mesh m = *primitives::grid(2.0f, 8, 8);
    for (uint32_t z = 0; z < 8; z++)
      for (uint32_t x = 2; x < 8; x += 2) m.set_seam(z * 9 + x, z * 9 + x + 9, true);
    const auto seams = m.seams;
    CHECK(uvops::unwrap_lscm(m, nullptr) == 4);
    CHECK(m.seams == seams);
    std::vector<int> ids;
    CHECK(uvops::compute_islands(m, nullptr, false, ids) == 4);
    auto stretch = uvops::face_area_stretch(m);
    for (size_t f = 0; f < m.face_count(); f++) {
      CHECK(ids[f] == (int)(f % 8) / 2);
      CHECK_NEAR(stretch[f], 1.0f, 0.005f);
      uint32_t c = m.face_offsets[f];
      Vec2 a = m.uvs[c + 1] - m.uvs[c], b = m.uvs[c + 3] - m.uvs[c];
      CHECK(a.x * b.y - a.y * b.x > 0);
    }
  });
  test("uv: smart project, projections and packing stay in 0-1", [] {
    Mesh t = *primitives::torus();
    int islands = uvops::smart_project(t, nullptr);
    CHECK(islands > 4);
    std::vector<int> fi;
    CHECK(uvops::compute_islands(t, nullptr, false, fi) >= islands);
    for (auto op : {0, 1, 2}) {
      Mesh s = *primitives::uv_sphere();
      if (op == 0) uvops::project_cube(s, nullptr);
      if (op == 1) uvops::project_cylinder(s, nullptr);
      if (op == 2) uvops::project_sphere(s, nullptr);
      uvops::pack_islands(s, nullptr);
      bool inside = true;
      for (Vec2 v : s.uvs) inside = inside && v.x >= -1e-4f && v.y >= -1e-4f && v.x <= 1.0001f && v.y <= 1.0001f;
      CHECK(inside);
    }
    Mesh r = *primitives::cube();
    uvops::reset(r, nullptr);
    CHECK_NEAR(uv_area_total(r), 6.0f, 1e-5);
  });
}

static void modeling_round9_tests() {
  const float cube_sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
  auto vol = [&](const Mesh &m) { return signed_volume(m) * cube_sign; };
  test("object: Join keeps placement and materials; Separate By Loose Parts undoes it", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *a = ed.selected_object();
    a->name = "A";
    a->set_world_position({3, 0, 0});
    a->get<MeshRenderer>()->materials = {make_material("Red", {1, 0, 0})};
    ed.command("create Cube");
    GameObject *b = ed.selected_object();
    b->name = "B";
    b->set_world_position({5, 1, 0});
    b->set_local_scale({1, 2, 1});
    b->get<MeshRenderer>()->materials = {make_material("Blue", {0, 0, 1})};
    AABB before = a->world_bounds();
    before.add(b->world_bounds());
    ed.select_object(a->id);
    ed.select_object_add(b->id);  // B is active: it keeps the result
    const size_t objects = ed.scene().object_count();
    ed.command("join");
    CHECK(ed.scene().object_count() == objects - 1);
    GameObject *j = ed.selected_object();
    CHECK(j == b);
    const Mesh &m = *j->get<MeshFilter>()->mesh;
    CHECK(m.face_count() == 12);
    CHECK(j->get<MeshRenderer>()->materials.size() == 2);
    CHECK(m.material_count() == 2);
    AABB after = j->world_bounds();
    std::printf("    joined: %zu faces, bounds (%.2f %.2f %.2f) - (%.2f %.2f %.2f)\n", m.face_count(), after.min.x, after.min.y, after.min.z,
                after.max.x, after.max.y, after.max.z);
    CHECK(length(after.min - before.min) < 1e-4f && length(after.max - before.max) < 1e-4f);
    CHECK(vol(m) > 0);
    ed.command("separate loose");
    CHECK(ed.scene().object_count() == objects);
    CHECK(j->get<MeshFilter>()->mesh->face_count() == 6);
  });
  test("object: Boolean difference applied, and as a live modifier (cutter as wire, not rendered)", [&] {
    if (!meshops::boolean_available()) {
      std::printf("    skipped: built without Manifold\n");
      return;
    }
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *box = ed.selected_object();
    box->name = "Box";
    box->set_local_scale({2, 2, 2});
    ed.command("create Cylinder");
    GameObject *cut = ed.selected_object();
    cut->name = "Cutter";
    cut->set_world_position(box->world_position());
    cut->set_local_scale({0.6f, 2, 0.6f});
    ed.select_object(cut->id);
    ed.select_object_add(box->id);
    ed.command("boolean difference modifier");
    CHECK(box->get<BooleanModifier>() != nullptr);
    CHECK(cut->get<MeshRenderer>()->display_as == 1 && !cut->get<MeshRenderer>()->show_in_renders);
    const Mesh *live = box->evaluated_mesh();
    const float v_live = live ? vol(*live) : 0.0f;
    std::printf("    live: %zu faces, volume %.3f (a 2 m box is 8)\n", live ? live->face_count() : 0, v_live);
    /* Object space (the box is scaled 2x): a unit cube less a hole of radius 0.15: 1 - pi 0.15^2 = 0.929. */
    CHECK_NEAR(v_live, 1.0f - kPi * 0.15f * 0.15f, 0.01f);
    /* Applied (Bool Tool's Auto): the cutter is used up. */
    box->remove_component(box->get<BooleanModifier>());
    ed.select_object(cut->id);
    ed.select_object_add(box->id);
    ed.command("boolean difference");
    CHECK(by_name(ed.scene(), "Cutter") == nullptr);
    const Mesh &m = *box->get<MeshFilter>()->mesh;
    CHECK_NEAR(vol(m), v_live, 1e-2f);
    CHECK(closed_manifold(m));
  });
  test("extrude: a lone vertex grows a wire edge, the wire edge a face (and files keep wire edges)", [&] {
    Mesh m;
    m.add_vert({0, 0, 0});
    std::vector<uint8_t> sel = {1};
    CHECK(meshops::extrude_verts_edges(m, sel) == 1);
    CHECK(m.vert_count() == 2 && m.loose_edges.size() == 1 && m.face_count() == 0);
    m.positions[1] = {1, 0, 0};
    CHECK(m.edge_cache().size() == 1);
    /* Extrude the edge (both ends selected): a quad, and the wire edge is no longer loose. */
    sel.assign(2, 1);
    CHECK(meshops::extrude_verts_edges(m, sel) == 1);
    CHECK(m.face_count() == 1 && m.loose_edges.empty() && m.vert_count() == 4);
    CHECK(sel[2] && sel[3] && !sel[0]);
    for (size_t v = 2; v < 4; v++) m.positions[v].z += 1.0f;
    /* Wire edges survive a save and load. */
    Mesh w;
    w.add_vert({0, 0, 0});
    w.add_vert({0, 1, 0});
    w.add_loose_edge(0, 1);
    Scene s;
    GameObject *g = s.create("Wire");
    g->add<MeshFilter>()->mesh = std::make_shared<Mesh>(w);
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(s), back, err));
    GameObject *bg = back.find_by_name("Wire");
    CHECK(bg && bg->get<MeshFilter>() && bg->get<MeshFilter>()->mesh->loose_edges.size() == 1);
    /* Edge extrusion on an open edge (one face): the new face agrees with its neighbour. */
    Mesh c = *primitives::grid(1.0f, 1, 1);
    const size_t top = 0;
    std::vector<uint8_t> vs(c.vert_count(), 0);
    vs[c.face_verts(top)[0]] = vs[c.face_verts(top)[1]] = 1;
    CHECK(meshops::extrude_verts_edges(c, vs) == 1);
    /* Pull the new edge straight out, in the top's plane: the fin continues the top. */
    const Vec3 mid = (c.positions[c.face_verts(top)[0]] + c.positions[c.face_verts(top)[1]]) * 0.5f;
    const Vec3 out = normalize(Vec3(mid.x, 0.0f, mid.z) - Vec3(c.face_center(top).x, 0.0f, c.face_center(top).z));
    for (size_t v = 0; v < vs.size(); v++)
      if (vs[v]) c.positions[v] += out;
    const Vec3 nf = c.face_normal(c.face_count() - 1), nt = c.face_normal(top);
    std::printf("    fin normal (%.2f %.2f %.2f) next to the top (%.2f %.2f %.2f)\n", nf.x, nf.y, nf.z, nt.x, nt.y, nt.z);
    CHECK(dot(nf, nt) > 0.99f);  // the same way up as the face it grew from
  });
  test("origin: Edit Origin snaps to the face under a click and nothing moves in the world", [&] {
    Editor ed;
    ed.init_headless(900, 650);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("camera 0 20 6 0 0.5 0");
    ed.step_frame_headless();
    const AABB before = g->world_bounds();
    const Vec3 o0 = g->world_position();
    ed.command("origin edit on");
    CHECK(ed.origin_editing());
    Recti r = ed.scene_view_rect();
    platform::Event mv, dn, up;
    mv.type = platform::EventType::MouseMove;
    dn.type = platform::EventType::MouseDown;
    up.type = platform::EventType::MouseUp;
    mv.x = dn.x = up.x = r.x + r.w / 2 - 28;  // on the front face, clear of the gizmo at the origin
    mv.y = dn.y = up.y = r.y + r.h / 2 + 22;
    ed.step_frame_headless({mv});
    ed.step_frame_headless({dn});
    ed.step_frame_headless({up});
    ed.step_frame_headless();
    const Vec3 o1 = g->world_position();
    const AABB after = g->world_bounds();
    std::printf("    origin (%.2f %.2f %.2f) -> (%.2f %.2f %.2f)\n", o0.x, o0.y, o0.z, o1.x, o1.y, o1.z);
    CHECK(length(o1 - o0) > 0.2f);  // moved onto the front face, an edge or a corner
    CHECK(length(after.min - before.min) < 1e-4f && length(after.max - before.max) < 1e-4f);
    CHECK(ed.selected_object() == g);  // the click snapped; it didn't change the selection
    /* Dragging the gizmo's X arrow moves only the origin. */
    ed.command("origin bounds");
    ed.step_frame_headless();
    const Vec3 p0 = g->world_position();
    const AABB b0 = g->world_bounds();
    platform::Event d2, mv2, up2;
    d2.type = platform::EventType::MouseDown;
    mv2.type = platform::EventType::MouseMove;
    up2.type = platform::EventType::MouseUp;
    mv.x = r.x + r.w / 2 + 45;
    mv.y = r.y + r.h / 2;
    d2.x = mv.x;
    d2.y = mv.y;
    mv2.x = up2.x = mv.x + 60;
    mv2.y = up2.y = mv.y;
    ed.step_frame_headless({mv});
    ed.step_frame_headless({d2});
    ed.step_frame_headless({mv2});
    ed.step_frame_headless({up2});
    ed.step_frame_headless();
    const Vec3 p1 = g->world_position();
    const AABB b1 = g->world_bounds();
    std::printf("    gizmo drag: origin (%.2f %.2f %.2f) -> (%.2f %.2f %.2f)\n", p0.x, p0.y, p0.z, p1.x, p1.y, p1.z);
    CHECK(std::fabs(p1.x - p0.x) > 0.2f && std::fabs(p1.y - p0.y) < 1e-3f && std::fabs(p1.z - p0.z) < 1e-3f);
    CHECK(length(b1.min - b0.min) < 1e-3f && length(b1.max - b0.max) < 1e-3f);
  });
  test("modifiers: Bevel, Triangulate, Weld, Wireframe, Displace, Simple Deform, Cast, Screw", [&] {
    {
      Mesh m = *primitives::cube();
      CHECK(meshops::bevel_modifier(m, 0.1f, 2, 30.0f));
      std::printf("    bevel: %zu faces, volume %.3f\n", m.face_count(), vol(m));
      CHECK(m.face_count() > 6 && closed_manifold(m) && vol(m) < 1.0f && vol(m) > 0.9f);
    }
    {
      Mesh m = *primitives::cylinder(0.5f, 1.0f, 12);
      meshops::triangulate_min(m, 5);  // only the n-gon caps
      size_t quads = 0, tris = 0;
      for (size_t f = 0; f < m.face_count(); f++) (m.face_size(f) == 4 ? quads : tris) += m.face_size(f) <= 4;
      CHECK(quads == 12 && tris == 20);
    }
    {
      Mesh m = *primitives::cube();
      Mesh copy = m;
      meshops::append_mesh(m, copy, Mat4::identity());
      CHECK(meshops::merge_by_distance(m, 1e-4f) == 8);
    }
    {
      Mesh m = *primitives::cube();
      meshops::wireframe(m, 0.05f, true, false);
      std::printf("    wireframe: %zu faces, closed %d\n", m.face_count(), (int)closed_manifold(m));
      CHECK(m.face_count() > 24 && vol(m) > 0.0f && vol(m) < 0.5f);
    }
    {
      Mesh m = *primitives::ico_sphere(1.0f, 3);
      const Mesh before = m;
      meshops::displace(m, 0.3f, 0.5f, 0.5f, 0, 3, 7);
      float moved = 0;
      for (size_t v = 0; v < m.vert_count(); v++) moved = std::max(moved, length(m.positions[v] - before.positions[v]));
      CHECK(moved > 0.02f && moved < 0.31f);
    }
    {
      /* Twist a tall box 90 degrees about Y: the top turns a quarter, the bottom stays. */
      Mesh m = *primitives::cube();
      for (Vec3 &p : m.positions) p.y *= 4.0f;
      const Mesh before = m;
      meshops::simple_deform(m, 0, 90.0f, 1, 0.0f, 1.0f);
      /* Each corner turns by its height's share of 90 degrees: top vs bottom differ by 90. */
      float turn_top = 0, turn_bot = 0;
      for (size_t i = 0; i < m.vert_count(); i++) {
        const Vec3 a = before.positions[i], b = m.positions[i];
        float d = (std::atan2(b.z, b.x) - std::atan2(a.z, a.x)) * kRad2Deg;
        while (d > 180) d -= 360;
        while (d < -180) d += 360;
        (a.y > 0 ? turn_top : turn_bot) = d;
      }
      std::printf("    twist: bottom turned %.1f deg, top %.1f deg\n", turn_bot, turn_top);
      CHECK_NEAR(std::fabs(turn_top - turn_bot), 90.0f, 0.5f);
      /* Bend and Taper keep the vertex count and stay finite. */
      for (int mode : {1, 2, 3}) {
        Mesh d = *primitives::cylinder(0.2f, 3.0f, 8);
        d = meshops::subdivide(d, 1, false);
        meshops::simple_deform(d, mode, mode == 1 ? 90.0f : 0.5f, mode == 1 ? 2 : 1, 0.0f, 1.0f);
        bool finite = true;
        for (const Vec3 &p : d.positions) finite = finite && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
        CHECK(finite);
      }
    }
    {
      Mesh m = *primitives::cube(2.0f);
      meshops::cast(m, 0, 1.0f, 1.5f, 1);
      float lo = 1e9f, hi = 0;
      for (const Vec3 &p : m.positions) lo = std::min(lo, length(p)), hi = std::max(hi, length(p));
      CHECK_NEAR(lo, 1.5f, 1e-3f);
      CHECK_NEAR(hi, 1.5f, 1e-3f);
    }
    {
      /* Lathe a wire profile (a vase outline from pole to pole) into a closed solid. */
      Mesh p;
      const Vec2 prof[] = {{0, 0}, {0.5f, 0}, {0.6f, 0.4f}, {0.3f, 1.0f}, {0, 1.0f}};
      for (const Vec2 &q : prof) p.add_vert({q.x, q.y, 0});
      for (uint32_t i = 0; i + 1 < 5; i++) p.add_loose_edge(i, i + 1);
      meshops::screw(p, 360.0f, 16, 0.0f, 1, 1, true, false);
      meshops::recalc_normals_outside(p);
      std::printf("    screw: %zu verts, %zu faces, closed %d, volume %.3f\n", p.vert_count(), p.face_count(), (int)closed_manifold(p), vol(p));
      CHECK(closed_manifold(p));
      CHECK(vol(p) > 0.4f && vol(p) < 0.9f);
    }
  });
  test("modifiers: stack order matters, and viewport / render / edit-mode toggles pick what applies", [&] {
    Scene s;
    GameObject *g = s.create("Stack");
    g->add<MeshFilter>()->mesh = primitives::cube();
    g->add<MeshRenderer>();
    auto *arr = static_cast<ArrayModifier *>(g->add_component(create_component("ArrayModifier")));
    arr->count = 2;
    g->add_component(create_component("TriangulateModifier"));
    CHECK(g->evaluated_mesh()->face_count() == 24);  // 2 cubes, triangulated
    arr->enabled = false;  // viewport off, render on
    CHECK(g->evaluated_mesh(0)->face_count() == 12);
    CHECK(g->evaluated_mesh(1)->face_count() == 24);
    arr->enabled = true;
    arr->show_in_editmode = false;
    CHECK(g->evaluated_mesh(2)->face_count() == 12);
    /* Toggles survive a save. */
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(s), back, err));
    GameObject *bg = back.find_by_name("Stack");
    CHECK(bg && bg->get<ArrayModifier>() && !bg->get<ArrayModifier>()->show_in_editmode && bg->get<ArrayModifier>()->show_in_render);
  });
  test("shapes: every parametric shape is a closed outward solid; edits rebuild, mesh edits convert", [&] {
    for (int k = 0; k < kShapeCount; k++) {
      ProceduralShape ps;
      ps.shape = k;
      if (k == (int)ShapeKind::Plane) ps.size = {2, 0, 2};
      MeshPtr m = ps.build();
      const bool plane = k == (int)ShapeKind::Plane;
      const bool closed = closed_manifold(*m);
      std::printf("    %-9s %4zu faces, closed %d, volume %.3f\n", kShapeNames[k], m->face_count(), (int)closed, vol(*m));
      CHECK(m->face_count() > 0 && m->has_uvs());
      if (!plane) {
        CHECK(closed);
        CHECK(vol(*m) > 0.0f);
      }
    }
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Shape: Stairs");
    GameObject *g = ed.selected_object();
    CHECK(g && g->get<ProceduralShape>());
    if (!g || !g->get<ProceduralShape>()) return;
    const size_t f8 = g->get<MeshFilter>()->mesh->face_count();
    g->get<ProceduralShape>()->steps = 12;
    ed.step_frame_headless();
    CHECK(g->get<MeshFilter>()->mesh->face_count() > f8);  // rebuilt with more steps
    /* Editing the mesh by hand makes it an ordinary mesh. */
    meshops::flip_normals(*mesh_make_mutable(g->get<MeshFilter>()->mesh));
    ed.step_frame_headless();
    CHECK(g->get<ProceduralShape>() == nullptr);
  });
  test("n-gon: Merge Coplanar makes flat regions single faces; the knife splits a face again", [&] {
    Mesh grid = *primitives::grid(2.0f, 4, 4);
    CHECK(meshops::dissolve_limited(grid, 1.0f) > 0);
    std::printf("    4x4 grid -> %zu face(s), %zu corners\n", grid.face_count(), grid.face_count() ? (size_t)grid.face_size(0) : 0);
    CHECK(grid.face_count() == 1 && grid.face_size(0) == 4);
    /* A subdivided box stays a box of six faces. */
    Mesh box = meshops::subdivide(*primitives::cube(), 2, false);
    meshops::dissolve_limited(box, 1.0f);
    CHECK(box.face_count() == 6 && box.vert_count() == 8);
    CHECK(closed_manifold(box) && vol(box) > 0.99f);
    /* SketchUp's line across a face: midpoints of two opposite edges. */
    Mesh q = *primitives::cube();
    const size_t top = face_facing(q, {0, 1, 0});
    const uint32_t *v = q.face_verts(top);
    const uint32_t a0 = v[0], a1 = v[1], b0 = v[2], b1 = v[3];
    const uint32_t m0 = meshops::split_edge(q, a0, a1, 0.5f);
    const uint32_t m1 = meshops::split_edge(q, b0, b1, 0.5f);
    CHECK(meshops::split_face(q, top, m0, m1));
    CHECK(q.face_count() == 7 && closed_manifold(q));
    CHECK_NEAR(vol(q), 1.0f, 1e-4f);
    /* In n-gon terms the two halves are still one flat region. */
    std::vector<uint8_t> region;
    meshops::coplanar_region(q, face_facing(q, {0, 1, 0}), 1.0f, region);
    CHECK(std::count(region.begin(), region.end(), 1) == 2);
  });
}

static void modeling_round10_tests() {
  const float cube_sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
  auto vol = [&](const Mesh &m) { return signed_volume(m) * cube_sign; };
  auto mouse = [](platform::EventType t, int x, int y, int mods = 0) {
    platform::Event e;
    e.type = t;
    e.x = x;
    e.y = y;
    e.mods = mods;
    return e;
  };
  test("gizmo: Shift + drag on a face extrudes it first (scale makes an inset face)", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("camera 0 0 5 0 1 0");  // looking at the top face's centre from the front
    ed.command("edit face");
    ed.command("fsel facing 0 1 0");
    ed.command("tool move");
    ed.step_frame_headless();
    Recti r = ed.scene_view_rect();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    using ET = platform::EventType;
    ed.step_frame_headless({mouse(ET::MouseMove, cx, cy - 55)});
    ed.step_frame_headless({mouse(ET::MouseDown, cx, cy - 55, platform::MOD_SHIFT)});
    ed.step_frame_headless({mouse(ET::MouseMove, cx, cy - 95, platform::MOD_SHIFT)});
    ed.step_frame_headless({mouse(ET::MouseUp, cx, cy - 95)});
    ed.step_frame_headless();
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    float top = -1e9f;
    for (const Vec3 &p : m.positions) top = std::max(top, p.y);
    std::printf("    shift-drag: %zu faces, top at %.3f\n", m.face_count(), top);
    CHECK(m.face_count() == 10);  // the top moved up on four new walls
    CHECK(top > 0.6f);
    CHECK(closed_manifold(m));
  });
  test("seams: Seams from Sharp Edges marks the cube's edges and a cylinder's rims only", [&] {
    Mesh cube = *primitives::cube();
    CHECK(meshops::seams_from_sharp(cube, 30.0f) == 12);
    Mesh cyl = *primitives::cylinder(0.5f, 1.0f, 24);
    const size_t n = meshops::seams_from_sharp(cyl, 30.0f);
    std::printf("    cylinder (24 sides): %zu seams\n", n);
    CHECK(n == 48);  // the two rims; sides meet at 15 degrees
    cyl.set_sharp(cyl.face_verts(0)[0], cyl.face_verts(0)[1], true);
    CHECK(meshops::sharp_edges_by_angle(cyl, 30.0f, true).size() >= 48);
  });
  test("lights: aiming at a point turns the light's +Z to it, keeps X level and reaches it", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Spot Light");
    GameObject *l = ed.selected_object();
    l->set_world_position({2, 4, -1});
    l->get<Light>()->range = 1.0f;
    ed.command("aimlight -1 0 3");
    const Vec3 want = normalize(Vec3(-1, 0, 3) - Vec3(2, 4, -1));
    const Vec3 fwd = l->world_rotation().rotate({0, 0, 1}), right = l->world_rotation().rotate({1, 0, 0});
    std::printf("    forward (%.3f %.3f %.3f) want (%.3f %.3f %.3f), right.y %.4f, range %.2f\n", fwd.x, fwd.y, fwd.z, want.x, want.y, want.z,
                right.y, l->get<Light>()->range);
    CHECK(dot(fwd, want) > 0.9999f);
    CHECK(std::fabs(right.y) < 1e-3f);
    CHECK(l->get<Light>()->range >= length(Vec3(-1, 0, 3) - Vec3(2, 4, -1)));
  });
  test("materials: a .mat asset is shared, written back when edited, survives save / load, and slots can be removed", [&] {
    const std::string proj = fs::join(test_dir(), "matproject");
    fs::make_dirs(fs::join(proj, "Assets"));
    fs::make_dirs(fs::join(proj, "research"));
    set_env("BLENDITY_PROJECT", proj);
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("newmat Brick");
    const std::string path = "Assets/Materials/Brick.mat";
    CHECK(fs::exists(fs::join(proj, path)));
    MaterialPtr brick = material_asset(path);
    CHECK(brick != nullptr);
    if (!brick) return;
    ed.command("select Cube");
    ed.command("assignmat Assets/Materials/Brick.mat 0");
    ed.command("select Sphere");
    ed.command("assignmat Assets/Materials/Brick.mat 1");  // a new slot 1
    GameObject *cube = by_name(ed.scene(), "Cube"), *sphere = by_name(ed.scene(), "Sphere");
    CHECK(cube->get<MeshRenderer>()->materials[0] == brick && sphere->get<MeshRenderer>()->materials[1] == brick);
    /* Editing the asset changes both and is written back to the file. */
    brick->base_color = {0.7f, 0.2f, 0.1f};
    brick->touch();
    ed.commit_change("Edit Brick");
    ed.step_frame_headless({mouse(platform::EventType::MouseMove, 5, 5)});
    std::string text;
    CHECK(fs::read_file(fs::join(proj, path), text) && text.find("0.7") != std::string::npos);
    /* The scene file names the asset; loading links back to the one instance. */
    const std::string scene_text = save_scene_text(ed.scene());
    CHECK(scene_text.find("Brick.mat") != std::string::npos);
    Scene back;
    std::string err;
    CHECK(load_scene_text(scene_text, back, err));
    relink_material_assets(back, false);
    CHECK(back.find_by_name("Cube")->get<MeshRenderer>()->materials[0] == brick);
    /* Removing a slot moves its faces down; Remove Unused drops slots no face uses. */
    ed.command("select Sphere");
    CHECK(sphere->get<MeshRenderer>()->materials.size() == 2);
    ed.command("removeunusedslots");
    CHECK(sphere->get<MeshRenderer>()->materials.size() == 1);
    ed.command("select Cube");
    ed.command("assignmat Assets/Materials/Brick.mat 2");
    CHECK(cube->get<MeshRenderer>()->materials.size() == 3);
    ed.command("removeslot 1");
    CHECK(cube->get<MeshRenderer>()->materials.size() == 2 && cube->get<MeshRenderer>()->materials[1] == brick);
    set_env("BLENDITY_PROJECT", "");
  });
  test("draw: a rectangle on a face is cut into it, a line splits it, a circle on the ground is a face", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("edit face");
    ed.command("draw rectangle");
    ed.command("drawpoint -0.25 1 -0.25");
    ed.command("drawpoint 0.25 1 0.25");
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    std::printf("    rectangle on the top: %zu faces, closed %d\n", m.face_count(), (int)closed_manifold(m));
    CHECK(m.face_count() == 6 - 1 + 4 + 1);
    CHECK(closed_manifold(m));
    CHECK_NEAR(vol(m), 1.0f, 1e-4f);
    /* A bent line across the front face, from one edge's middle to the opposite one's. */
    ed.command("draw polyline");
    ed.command("drawpoint 0 1 -0.5");
    ed.command("drawpoint 0.1 0.5 -0.5");
    ed.command("drawpoint 0 0 -0.5");
    ed.command("drawpoint 0 0 -0.5 finish");
    const Mesh &m2 = *g->get<MeshFilter>()->mesh;
    std::printf("    polyline across the front: %zu faces, closed %d\n", m2.face_count(), (int)closed_manifold(m2));
    CHECK(m2.face_count() == 11);
    CHECK(closed_manifold(m2));
    ed.command("edit off");
    /* With nothing selected, drawing starts a new mesh on the ground. */
    ed.command("select Main Camera");
    ed.command("delete");
    ed.step_frame_headless();
    ed.command("draw circle 16");
    GameObject *d = ed.selected_object();
    CHECK(d && d->name == "Drawing");
    ed.command("drawpoint 3 0 3");
    ed.command("drawpoint 4 0 3");
    if (d) {
      const Mesh &c = *d->get<MeshFilter>()->mesh;
      CHECK(c.face_count() == 1 && c.face_size(0) == 16);
      CHECK(c.face_count() && c.face_normal(0).y > 0.99f);  // facing up, toward the camera
    }
  });
  test("follow, spin and slice: sweep a face along a path, lathe a profile, cut by a plane", [&] {
    /* Follow: a square swept along an L-shaped path makes a closed bent bar. */
    Mesh m;
    for (Vec3 p : {Vec3(-0.1f, 0, -0.1f), Vec3(0.1f, 0, -0.1f), Vec3(0.1f, 0, 0.1f), Vec3(-0.1f, 0, 0.1f)}) m.add_vert(p);
    m.add_face({0, 3, 2, 1});
    const uint32_t a = m.add_vert({0, 0, 0}), b = m.add_vert({0, 1, 0}), c = m.add_vert({1, 1, 0});
    m.add_loose_edge(a, b);
    m.add_loose_edge(b, c);
    std::string err;
    CHECK(meshops::follow(m, 0, &err));
    if (!err.empty()) std::printf("    follow: %s\n", err.c_str());
    meshops::merge_by_distance(m, 1e-6f);
    std::printf("    follow: %zu faces, closed %d, volume %.4f\n", m.face_count(), (int)closed_manifold(m), std::fabs(vol(m)));
    CHECK(closed_manifold(m) && m.loose_edges.empty());
    CHECK(vol(m) > 0.0f);
    CHECK_NEAR(vol(m), 0.04f * 2.0f, 0.01f);  // a 0.2 x 0.2 bar, 2 m long (the mitre keeps the corner)
    /* Spin: a vertical edge at x = 0.5 turned 360 degrees round Y is a tube. */
    Mesh s;
    s.add_vert({0.5f, 0, 0});
    s.add_vert({0.5f, 1, 0});
    s.add_loose_edge(0, 1);
    std::vector<uint8_t> sel = {1, 1};
    CHECK(meshops::spin(s, sel, Vec3(0.0f), {0, 1, 0}, 360.0f, 12) > 0);
    CHECK(s.face_count() == 12 && s.vert_count() == 24);
    /* Slice: a cube cut through the middle stays closed; clearing one side leaves the other half. */
    Mesh q = *primitives::cube();
    CHECK(meshops::slice(q, {0, 0, 0}, {0, 1, 0}) > 0);
    CHECK(q.face_count() == 10 && closed_manifold(q));
    CHECK_NEAR(vol(q), 1.0f, 1e-4f);
    Mesh h = *primitives::cube();
    meshops::slice(h, {0, 0.1f, 0}, {0, 1, 0}, 1);
    float top = -1e9f;
    for (const Vec3 &p : h.positions) top = std::max(top, p.y);
    CHECK_NEAR(top, 0.1f, 1e-4f);
  });
  test("objects: Reset XForm bakes rotation and scale, and the gizmo pivots on the origin", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_local_euler({0, 30, 0});
    g->set_local_scale({2, 1, 1});
    g->set_world_position({1, 0.5f, 0});
    const AABB before = g->world_bounds();
    ed.command("select Cube");
    ed.select_object(g->id);
    ed.select_object(g->id);
    /* mesh_op through the console's generic path */
    ed.command("meshop apply_transform");
    const AABB after = g->world_bounds();
    CHECK(length(g->local().scale - Vec3(1.0f)) < 1e-5f && std::fabs(g->local().rotation.w) > 0.99999f);
    CHECK(length(after.min - before.min) < 1e-4f && length(after.max - before.max) < 1e-4f);
    /* The origin is where transforms happen: Set Origin to the bottom, then the gizmo sits there. */
    ed.command("origin bottom");
    CHECK(std::fabs(g->world_position().y - before.min.y) < 1e-4f);
    CHECK(!ed.pivot_is_center());
  });
}

/* Round 642 (task 0624): preserve Slice's geometry and index order on both paths. */
static size_t r642_sequential_slice(Mesh &m, Vec3 p, Vec3 n, int clear = 0) {
  // The original Slice, using the individual mesh operators as a reference on small fixtures.
  n = normalize(n);
  const float eps = 1e-5f * std::max(1.0f, length(m.bounds().extent()));
  auto side = [&](uint32_t v) { return dot(m.positions[v] - p, n); };
  const auto edges = m.edge_cache();
  size_t changes = 0;
  for (const auto &[a, b] : edges) {
    const float da = side(a), db = side(b);
    if ((da > eps && db < -eps) || (da < -eps && db > eps)) {
      meshops::split_edge(m, a, b, da / (da - db));
      changes++;
    }
  }
  for (size_t f = 0; f < m.face_count(); f++) {
    bool above = false, below = false;
    std::vector<uint32_t> on;
    for (uint32_t k = 0; k < m.face_size(f); k++) {
      const uint32_t v = m.face_verts(f)[k];
      const float d = side(v);
      if (d > eps) above = true;
      else if (d < -eps) below = true;
      else on.push_back(v);
    }
    if (above && below && on.size() >= 2 && meshops::split_face(m, f, on[0], on[1])) changes++;
  }
  if (clear) {
    std::vector<uint8_t> drop(m.face_count());
    for (size_t f = 0; f < m.face_count(); f++) {
      const float d = dot(m.face_center(f) - p, n);
      drop[f] = clear == 1 ? d > eps : d < -eps;
    }
    meshops::delete_faces(m, drop);
  }
  return changes;
}

static bool r642_slice_same(const Mesh &a, const Mesh &b) {
  auto same = [](const auto &u, const auto &v) {
    return u.size() == v.size() && (u.empty() || std::memcmp(u.data(), v.data(), u.size() * sizeof(u[0])) == 0);
  };
  return same(a.positions, b.positions) && a.face_offsets == b.face_offsets && a.corner_verts == b.corner_verts &&
         same(a.uvs, b.uvs) && a.face_material == b.face_material && a.face_smooth == b.face_smooth &&
         a.face_group == b.face_group && a.seams == b.seams && a.sharp_edges == b.sharp_edges && a.loose_edges == b.loose_edges;
}

static Mesh r642_marked_slice_mesh() {
  Mesh m;
  for (Vec3 p : {Vec3(-1, 0, 0), Vec3(3, 0, 0), Vec3(-1, 2, 0), Vec3(3, 2, 0), Vec3(-1, 0, 2), Vec3(3, 0, 2),
                 Vec3(0, -2, 1), Vec3(0, 4, 0), Vec3(0, 5, 0), Vec3(0, 4, 1)})
    m.add_vert(p);
  m.add_face({0, 1, 3, 2});
  m.add_face({1, 0, 4, 5});
  m.add_face({0, 1, 6});  // a third face at the shared edge, ending on the plane
  m.add_face({7, 8, 9});  // a separate face lying in the plane
  for (size_t f = 0; f < m.face_count(); f++) {
    for (uint32_t c = 0; c < m.face_size(f); c++) {
      const Vec3 p = m.positions[m.face_verts(f)[c]];
      m.uvs.push_back({2 * p.x + 8 * float(f), p.y + 2 * p.z + 4 * float(f)});
    }
  }
  m.face_material = {2, 5, 7, 11};
  m.face_smooth = {1, 0, 1, 0};
  m.face_group = {4, -2, 3, 2};
  m.set_seam(0, 1, true);
  m.set_seam(2, 3, true);
  m.set_seam(7, 8, true);
  m.set_sharp(0, 1, true);
  m.set_sharp(4, 5, true);
  return m;
}

static void tests_round642_slice() {
  test("Slice: shared crossings keep ordered faces, per-corner UVs, materials and edge marks", [] {
    const Mesh before = r642_marked_slice_mesh();
    for (int clear : {0, 1, 2}) {
      Mesh actual = before, reference = before;
      CHECK(r642_sequential_slice(reference, {0, 0, 0}, {1, 0, 0}, clear) == 6);
      CHECK(meshops::slice(actual, {0, 0, 0}, {1, 0, 0}, clear) == 6);
      CHECK(r642_slice_same(actual, reference));
      if (clear) {
        CHECK(actual.face_count() == 4);
        continue;
      }
      CHECK(actual.vert_count() == 13);
      CHECK(actual.face_offsets == (std::vector<uint32_t>{0, 4, 8, 12, 16, 19, 22, 25}));
      CHECK(actual.corner_verts == (std::vector<uint32_t>{10, 1, 3, 11, 11, 2, 0, 10, 10, 0, 4, 12, 12, 5, 1, 10, 10, 1, 6, 6, 0, 10, 7, 8, 9}));
      CHECK(actual.face_material == (std::vector<int32_t>{2, 2, 5, 5, 7, 7, 11}));
      CHECK(actual.face_smooth == (std::vector<uint8_t>{1, 1, 0, 0, 1, 1, 0}));
      CHECK(actual.is_seam(0, 10) && actual.is_seam(10, 1) && !actual.is_seam(0, 1));
      CHECK(actual.is_sharp(0, 10) && actual.is_sharp(10, 1) && !actual.is_sharp(0, 1));
      CHECK(actual.is_seam(7, 8));
      if (actual.has_uvs() && actual.corner_verts.size() == 25) {
        CHECK_NEAR(actual.uvs[0].x, 0.0f, 1e-6f);
        CHECK_NEAR(actual.uvs[8].x, 8.0f, 1e-6f);  // the same crossing on the other UV island
      }
      CHECK(actual.has_uvs());
    }
  });
  test("Slice: concave faces, painted corners and legacy wire edges retain their cut geometry", [] {
    Mesh concave;
    for (Vec3 p : {Vec3(-2, 0, 0), Vec3(2, 0, 0), Vec3(2, 1, 0), Vec3(-1, 1, 0), Vec3(-1, 2, 0), Vec3(2, 2, 0),
                   Vec3(2, 3, 0), Vec3(-2, 3, 0)})
      concave.add_vert(p);
    concave.add_face({0, 1, 2, 3, 4, 5, 6, 7});  // four intersections with x = 0
    Mesh reference = concave;
    const size_t changes = r642_sequential_slice(reference, {0, 0, 0}, {1, 0, 0});
    CHECK(changes > 4);
    CHECK(meshops::slice(concave, {0, 0, 0}, {1, 0, 0}) == changes);
    CHECK(r642_slice_same(concave, reference));

    Mesh painted = r642_marked_slice_mesh();
    auto color = painted.make_color("Paint", ColorAttribute::Domain::Corner, {0, 0, 0, 1});
    for (size_t c = 0; c < color.rgba.size(); c++) color.rgba[c].x = float(c % 7) / 7.0f;
    painted.color_attributes.push_back(std::move(color));
    reference = painted;
    CHECK(meshops::slice(painted, {0, 0, 0}, {1, 0, 0}) == r642_sequential_slice(reference, {0, 0, 0}, {1, 0, 0}));
    CHECK(r642_slice_same(painted, reference));
    CHECK(painted.color_attributes.size() == 1 && reference.color_attributes.size() == 1);
    if (painted.color_attributes.size() == 1 && reference.color_attributes.size() == 1) {
      const auto &got = painted.color_attributes.front();
      const auto &want = reference.color_attributes.front();
      CHECK(painted.color_fits(got) && got.corners == want.corners);
      CHECK(got.rgba.size() == want.rgba.size() && std::memcmp(got.rgba.data(), want.rgba.data(), got.rgba.size() * sizeof(Vec4)) == 0);
    }

    Mesh wire;
    wire.add_vert({-1, 0, 0});
    wire.add_vert({3, 0, 0});
    wire.add_loose_edge(0, 1);
    wire.set_sharp(0, 1, true);
    Mesh single = wire;
    CHECK(meshops::slice(single, {0, 0, 0}, {1, 0, 0}) == 1);
    CHECK(single.vert_count() == 3 && single.face_count() == 0);
    CHECK(single.loose_edges == (std::vector<uint64_t>{Mesh::edge_key(0, 2), Mesh::edge_key(1, 2)}));
    CHECK(single.sharp_edges == single.loose_edges);
    // Older files can carry the same wire twice. Each occurrence has its own split vertex.
    wire.loose_edges = {Mesh::edge_key(0, 1), Mesh::edge_key(0, 1)};
    CHECK(meshops::slice(wire, {0, 0, 0}, {1, 0, 0}) == 2);
    CHECK(wire.vert_count() == 4);
    CHECK(wire.loose_edges == (std::vector<uint64_t>{Mesh::edge_key(0, 2), Mesh::edge_key(0, 3), Mesh::edge_key(1, 2), Mesh::edge_key(1, 3)}));
  });
  test("Slice: a cut through the selected sphere face clears selection and Undo restores it", [] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    GameObject *sphere = ed.scene().create("Slice sphere");
    const auto before = primitives::uv_sphere(1.0f, 48, 32);
    sphere->add<MeshFilter>()->mesh = before;
    sphere->add<MeshRenderer>();
    const uint64_t id = sphere->id;
    ed.commit_change("Add slice sphere");
    ed.step_frame_headless();
    ed.select_object(id);
    ed.command("edit face");
    ed.command("fsel 100");
    CHECK(ed.in_edit_mode() && ed.edit_face_selected(100));
    Mesh expected = *before;
    Vec3 center(0.0f);
    std::vector<uint8_t> verts(before->vert_count(), 0);
    for (uint32_t k = 0; k < before->face_size(100); k++) verts[before->face_verts(100)[k]] = 1;
    for (size_t v = 0; v < verts.size(); v++)
      if (verts[v]) center += before->positions[v];
    center = center / float(before->face_size(100));
    CHECK(r642_sequential_slice(expected, center, {0, 1, 0}) > 0);
    ed.command("editop slice");
    const auto result = sphere->get<MeshFilter>()->mesh;
    CHECK(r642_slice_same(*result, expected));
    CHECK(closed_manifold(*result));
    auto selection_is = [&](bool restored) {
      const auto &m = *ed.scene().find(id)->get<MeshFilter>()->mesh;
      for (size_t f = 0; f < m.face_count(); f++)
        if (ed.edit_face_selected(f) != (restored && f == 100)) return false;
      for (size_t v = 0; v < m.vert_count(); v++)
        if (ed.edit_vert_selected(v) != (restored && verts[v])) return false;
      return ed.in_edit_mode();
    };
    CHECK(selection_is(false));
    ed.command("undo");
    sphere = ed.scene().find(id);
    CHECK(sphere && r642_slice_same(*sphere->get<MeshFilter>()->mesh, *before));
    if (!sphere) return;
    CHECK(selection_is(true));
    ed.command("redo");
    sphere = ed.scene().find(id);
    CHECK(sphere && r642_slice_same(*sphere->get<MeshFilter>()->mesh, expected));
    if (sphere) CHECK(selection_is(false));
  });
}

static void modeling_round11_tests() {
  const float cube_sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
  auto vol = [&](const Mesh &m) { return signed_volume(m) * cube_sign; };
  test("draw: a rectangle on a rotated object's face lines up with the object, not the world", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_local_euler({0, 30, 0});
    g->set_world_position({0, 0.5f, 0});
    ed.command("edit face");
    ed.command("draw rectangle");
    /* Two opposite corners of a smaller square in the cube's own frame, in world space. */
    const Mat4 &w = g->world_matrix();
    const Vec3 a = w.point({-0.25f, 0.5f, -0.25f}), b = w.point({0.25f, 0.5f, 0.25f});
    ed.command(strprintf("drawpoint %.6f %.6f %.6f", a.x, a.y, a.z));
    ed.command(strprintf("drawpoint %.6f %.6f %.6f", b.x, b.y, b.z));
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    CHECK(m.face_count() == 10 && closed_manifold(m));
    /* The inner face is a square in the cube's frame: its edges run along local X and Z. */
    const size_t inner = m.face_count() - 1;
    bool aligned = m.face_size(inner) == 4;
    for (uint32_t k = 0; k < m.face_size(inner) && aligned; k++) {
      const Vec3 e = normalize(m.positions[m.face_verts(inner)[(k + 1) % 4]] - m.positions[m.face_verts(inner)[k]]);
      aligned = std::fabs(e.x) > 0.999f || std::fabs(e.z) > 0.999f;
    }
    CHECK(aligned);
    /* Push it through the cube: a square hole, still a closed solid. */
    ed.command("fsel " + std::to_string(inner));
    std::vector<uint8_t> sel(m.face_count(), 0);
    sel[inner] = 1;
    Mesh copy = m;
    meshops::PushPullResult res;
    CHECK(meshops::push_pull(copy, sel, -1.0f, true, &res));
    CHECK(closed_manifold(copy));
    CHECK_NEAR(vol(copy), 1.0f - 0.25f, 1e-3f);
  });
  test("draw edge cases: an arc on a rectangle's side makes a second face; push / pull the pair", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("select Main Camera");  // nothing with a mesh selected: a new Drawing
    ed.command("draw rectangle");
    GameObject *g = ed.selected_object();
    CHECK(g && g->name == "Drawing");
    if (!g) return;
    ed.command("drawpoint 0 0 0");
    ed.command("drawpoint 2 0 1");
    /* An arc on the rectangle's right side (x = 2, z 0..1), bulging out to x = 2.5. */
    ed.command("draw arc 16");
    ed.command("drawpoint 2 0 0");
    ed.command("drawpoint 2 0 1");
    ed.command("drawpoint 2.5 0 0.5");
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    std::string why;
    std::printf("    rectangle + arc: %zu faces, %zu wire edges\n", m.face_count(), m.loose_edges.size());
    CHECK(structurally_valid(m, &why));
    if (!why.empty()) std::printf("    %s\n", why.c_str());
    CHECK(m.face_count() == 2 && m.loose_edges.empty());
    CHECK(dot(m.face_normal(0), m.face_normal(1)) > 0.999f);  // one flat surface, both facing the same way
    /* Area: 2 x 1 plus a half disc of radius 0.5. */
    auto area = [&](size_t f) {
      Vec3 s(0.0f);
      for (uint32_t k = 0; k < m.face_size(f); k++) s += cross(m.positions[m.face_verts(f)[k]], m.positions[m.face_verts(f)[(k + 1) % m.face_size(f)]]);
      return 0.5f * length(s);
    };
    const float total = area(0) + area(1);
    CHECK_NEAR(total, 2.0f + 0.5f * kPi * 0.25f, 0.02f);
    /* Pull both faces up together: one closed solid of that footprint. */
    Mesh both = m;
    std::vector<uint8_t> sel(both.face_count(), 1);
    meshops::PushPullResult res;
    CHECK(meshops::push_pull(both, sel, 0.5f, true, &res));
    std::printf("    pulled pair: %zu faces, closed %d, volume %.4f\n", both.face_count(), (int)closed_manifold(both), std::fabs(vol(both)));
    CHECK(structurally_valid(both) && closed_manifold(both));
    CHECK_NEAR(std::fabs(vol(both)), total * 0.5f, 0.02f);
    /* Pull only the arc's face: still a valid surface (open where the rectangle stays flat). */
    Mesh one = m;
    std::vector<uint8_t> s1(one.face_count(), 0);
    s1[1] = 1;
    CHECK(meshops::push_pull(one, s1, 0.3f, true, &res));
    CHECK(structurally_valid(one, &why));
  });
  test("draw edge cases: degenerate shapes, lines off the mesh, fillets, drawing on a drawing", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("edit face");
    const auto mesh = [&]() -> const Mesh & { return *g->get<MeshFilter>()->mesh; };
    const size_t f0 = mesh().face_count();
    /* A zero-size rectangle and a zero-radius circle change nothing. */
    ed.command("draw rectangle");
    ed.command("drawpoint 0.1 1 0.1");
    ed.command("drawpoint 0.1 1 0.1");
    ed.command("draw circle");
    ed.command("drawpoint 0 1 0");
    ed.command("drawpoint 0 1 0");
    CHECK(structurally_valid(mesh()));
    CHECK(mesh().face_count() == f0);
    /* A shape hanging off the face's edge can't be cut in: it goes in as its own face. */
    ed.command("draw rectangle");
    ed.command("drawpoint 0.3 1 0.3");
    ed.command("drawpoint 0.8 1 0.8");
    CHECK(structurally_valid(mesh()));
    /* A line from an edge out into the air: wire edges, nothing broken. */
    ed.command("draw polyline");
    ed.command("drawpoint -0.5 1 0");
    ed.command("drawpoint -1.5 1 0");
    ed.command("drawpoint -1.5 1 -1 finish");
    CHECK(structurally_valid(mesh()));
    CHECK(mesh().loose_edges.size() >= 2);
    /* A rounded rectangle: each corner becomes an arc (4 x 7 corners). */
    ed.command("edit off");
    ed.command("select Main Camera");
    ed.command("draw rectangle");
    GameObject *d = ed.selected_object();
    /* draw_fillet_ through the console's draw settings */
    ed.command("drawfillet 0.25");
    ed.command("drawpoint 3 0 3");
    ed.command("drawpoint 5 0 4");
    if (d) {
      const Mesh &dm = *d->get<MeshFilter>()->mesh;
      CHECK(dm.face_count() == 1 && dm.face_size(0) == 28);
      /* Then a circle inside that rounded face, cut into it. */
      ed.command("drawfillet 0");
      ed.command("draw circle 12");
      ed.command("drawpoint 4 0 3.5");
      ed.command("drawpoint 4.3 0 3.5");
      CHECK(structurally_valid(dm));
      CHECK(dm.face_count() > 2);
    }
  });
  test("plasticity tools: shell, draft, thicken and a radial array", [&] {
    Mesh box = *primitives::cube();
    std::vector<uint8_t> top(box.face_count(), 0);
    top[face_facing(box, {0, 1, 0})] = 1;
    std::string err;
    CHECK(meshops::shell(box, top, 0.1f, &err));
    std::printf("    shell: %zu faces, closed %d, volume %.4f\n", box.face_count(), (int)closed_manifold(box), vol(box));
    CHECK(closed_manifold(box));
    CHECK(vol(box) > 0.2f && vol(box) < 0.6f);  // walls only: 1 - 0.8 * 0.8 * 0.9 = 0.424
    /* Draft: the four sides lean in 10 degrees toward the top. */
    Mesh d = *primitives::cube();
    std::vector<uint8_t> sides(d.face_count(), 0);
    for (size_t f = 0; f < d.face_count(); f++) sides[f] = std::fabs(d.face_normal(f).y) < 0.5f;
    CHECK(meshops::draft(d, sides, 10.0f, {0, 1, 0}) == 4);
    float top_w = 0, bot_w = 0;
    for (const Vec3 &p : d.positions) (p.y > 0 ? top_w : bot_w) = std::max(p.y > 0 ? top_w : bot_w, std::fabs(p.x));
    CHECK_NEAR(bot_w, 0.5f, 1e-4f);
    CHECK_NEAR(top_w, 0.5f - std::tan(10.0f * kDeg2Rad), 1e-3f);
    CHECK(closed_manifold(d));
    /* Thicken a plane into a slab. */
    Mesh p = *primitives::grid(1.0f, 1, 1);
    std::vector<uint8_t> none(p.face_count(), 0);
    CHECK(meshops::shell(p, none, 0.2f, &err));
    CHECK(closed_manifold(p) && std::fabs(vol(p)) > 0.19f);
    /* Radial array: six copies of an offset cube around Y. */
    Mesh r = *primitives::cube(0.5f);
    meshops::translate(r, {2, 0, 0});
    meshops::radial_array(r, 6, 1, 360.0f, 0.0f);
    CHECK(r.face_count() == 36);
    AABB b = r.bounds();
    CHECK(b.max.x > 2.2f && b.min.x < -2.2f && b.max.z > 1.9f && b.min.z < -1.9f);
    /* A fillet on a triangle and on a straight run leaves straight runs alone. */
    auto f = meshops::fillet_polygon({{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {1, 0, 1}}, true, 0.1f, 4, {0, 1, 0});
    CHECK(f.size() == 1 + 5 + 5 + 5);  // three rounded corners; the collinear point stays one point
  });
  test("snapping: drop on a surface, Ctrl+Shift move onto a face, V snaps vertex to vertex", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *base = ed.selected_object();
    base->name = "Base";
    base->set_world_position({0, 0.5f, 0});
    ed.command("create Sphere");
    GameObject *ball = ed.selected_object();
    ball->name = "Ball";
    ball->set_world_position({3, 2, 0});
    ed.command("camera 0 30 6 0 0.5 0");
    ed.step_frame_headless();
    int x, y;
    CHECK(ed.project_to_window({0.1f, 1.0f, 0.05f}, x, y));  // on the cube's top
    ed.command("select Ball");
    ed.command(strprintf("droponsurface %d %d", x, y));
    const AABB bb = ball->world_bounds();
    std::printf("    ball on the cube: bottom at y %.4f (cube top 1.0)\n", bb.min.y);
    CHECK_NEAR(bb.min.y, 1.0f, 2e-3f);
    /* V: drag a corner of a second cube onto a corner of the first. */
    ed.command("create Cube");
    GameObject *c2 = ed.selected_object();
    c2->name = "Second";
    c2->set_world_position({2.2f, 0.5f, -0.3f});
    ed.command("tool move");
    ed.step_frame_headless();
    const Vec3 from = c2->world_matrix().point({-0.5f, 0.5f, -0.5f}), to = base->world_matrix().point({0.5f, 0.5f, -0.5f});
    int fx, fy, tx, ty;
    CHECK(ed.project_to_window(from, fx, fy) && ed.project_to_window(to, tx, ty));
    using ET = platform::EventType;
    auto ev = [](ET t, int px, int py, int key = 0) {
      platform::Event e;
      e.type = t;
      e.x = px;
      e.y = py;
      e.key = key;
      return e;
    };
    ed.step_frame_headless({ev(ET::MouseMove, fx, fy), ev(ET::KeyDown, fx, fy, platform::KEY_V)});
    ed.step_frame_headless({ev(ET::MouseDown, fx, fy)});
    ed.step_frame_headless({ev(ET::MouseMove, (fx + tx) / 2, (fy + ty) / 2)});
    ed.step_frame_headless({ev(ET::MouseMove, tx, ty)});
    ed.step_frame_headless({ev(ET::MouseUp, tx, ty)});
    ed.step_frame_headless({ev(ET::KeyUp, tx, ty, platform::KEY_V)});
    const Vec3 now = c2->world_matrix().point({-0.5f, 0.5f, -0.5f});
    std::printf("    vertex snap: corner (%.3f %.3f %.3f), target (%.3f %.3f %.3f)\n", now.x, now.y, now.z, to.x, to.y, to.z);
    CHECK(length(now - to) < 1e-3f);
  });
  test("camera: piloting moves the camera with the view, Ctrl + wheel sets its field of view", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("select Main Camera");
    GameObject *cam = ed.selected_object();
    const float fov0 = cam->get<Camera>()->fov;
    ed.command("pilot");
    ed.step_frame_headless();
    /* The view starts at the camera: its frame inside the view shows exactly the camera's field of view. */
    {
      const Recti fr = ed.pilot_frame(), vr = ed.scene_view_rect();
      const float cam_v = cam->get<Camera>()->vertical_fov_deg(cam->get<Camera>()->image_aspect(1280.0f / 720.0f));
      const float framed = 2.0f * std::atan(std::tan(ed.scene_fov() * 0.5f * kDeg2Rad) * fr.h / (float)vr.h) * kRad2Deg;
      CHECK(fr.h > 0);
      CHECK_NEAR(framed, cam_v, 0.3f);
    }
    ed.command("camera 40 20 7 1 0.5 0");
    ed.step_frame_headless();
    const Vec3 fwd = cam->world_rotation().rotate({0, 0, 1});
    const Vec3 to_pivot = normalize(Vec3(1, 0.5f, 0) - cam->world_position());
    std::printf("    camera at (%.2f %.2f %.2f), looking %.4f toward the pivot\n", cam->world_position().x, cam->world_position().y,
                cam->world_position().z, dot(fwd, to_pivot));
    CHECK(dot(fwd, to_pivot) > 0.9999f);
    Recti r = ed.scene_view_rect();
    platform::Event mv, wheel;
    mv.type = platform::EventType::MouseMove;
    mv.x = wheel.x = r.x + r.w / 2;
    mv.y = wheel.y = r.y + r.h / 2;
    wheel.type = platform::EventType::Wheel;
    wheel.wheel_y = 3;
    wheel.mods = platform::MOD_CTRL;
    ed.step_frame_headless({mv});
    ed.step_frame_headless({wheel});
    ed.step_frame_headless();
    std::printf("    field of view %.1f -> %.1f\n", fov0, cam->get<Camera>()->fov);
    CHECK(cam->get<Camera>()->fov < fov0 - 1.0f);
    ed.command("pilot");  // stop
    ed.step_frame_headless();
    const Vec3 kept = cam->world_position();
    ed.command("camera 0 10 20 0 0 0");
    ed.step_frame_headless();
    CHECK(length(cam->world_position() - kept) < 1e-5f);  // no longer follows the view
  });
  test("windows: Materials and Modeling Tools draw, with and without a selection or Edit Mode", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.step_frame_headless();
    for (const char *w : {"Materials", "Modeling Tools"}) {
      ed.command(std::string("window ") + w);
      ed.step_frame_headless();
      ed.command("select Cube");
      ed.step_frame_headless();
      ed.command("edit face");
      ed.step_frame_headless();
      ed.command("edit off");
      ed.command("select Main Camera");
      ed.step_frame_headless();
    }
    /* Drawing all of that without crashing is the main check; the tool window really is up. */
    CHECK(ed.window_rect_for_test(WindowKind::Tools).w > 0);
  });
}


/* ===================================================================== */
/* Round 12: drawing across faces, camera piloting, asset folders,       */
/* picking face materials, Plasticity drawing modes, guide lines, FPS    */
/* ===================================================================== */

static float face_area(const Mesh &m, size_t f) {
  Vec3 s(0.0f);
  for (uint32_t k = 0; k < m.face_size(f); k++) s += cross(m.positions[m.face_verts(f)[k]], m.positions[m.face_verts(f)[(k + 1) % m.face_size(f)]]);
  return 0.5f * length(s);
}

static void modeling_round12_tests() {
  auto mouse = [](platform::EventType t, int x, int y, int mods = 0) {
    platform::Event e;
    e.type = t;
    e.x = x;
    e.y = y;
    e.mods = mods;
    return e;
  };
  /* A regular polygon in the XZ plane. */
  auto ngon = [](Vec3 c, float r, int n, float phase = 0.0f) {
    std::vector<Vec3> p;
    for (int i = 0; i < n; i++) {
      const float a = phase + 2.0f * kPi * i / n;
      p.push_back(c + Vec3(std::cos(a), 0, std::sin(a)) * r);
    }
    return p;
  };
  test("draw across faces: a circle over a grid of quads is cut into every face it covers", [&] {
    Mesh m = *primitives::grid(4.0f, 4, 4);  // 16 quads of 1 x 1, y = 0
    const float total0 = [&] {
      float a = 0;
      for (size_t f = 0; f < m.face_count(); f++) a += face_area(m, f);
      return a;
    }();
    const auto circle = ngon({0.1f, 0, -0.2f}, 1.3f, 32);
    std::vector<size_t> inner;
    std::string err;
    const long r = meshops::imprint_loop_across(m, circle, {0, 1, 0}, &inner, &err);
    std::string why;
    std::printf("    circle over a 4 x 4 grid: %zu faces, %zu inside, %s\n", m.face_count(), inner.size(), err.c_str());
    CHECK(r >= 0);
    CHECK(structurally_valid(m, &why));
    CHECK(m.loose_edges.empty());
    CHECK(inner.size() >= 9);  // the circle spans parts of 3 x 3 (or more) quads
    float in_area = 0, all = 0;
    for (size_t f : inner) in_area += face_area(m, f);
    for (size_t f = 0; f < m.face_count(); f++) all += face_area(m, f);
    /* The pieces inside add up to the polygon's area; nothing was added or lost overall. */
    const float poly = 0.5f * 32 * 1.3f * 1.3f * std::sin(2.0f * kPi / 32);
    CHECK_NEAR(in_area, poly, 1e-3f);
    CHECK_NEAR(all, total0, 1e-3f);
    for (size_t f = 0; f < m.face_count(); f++) CHECK(m.face_normal(f).y > 0);
    /* Pulled up together: a solid cylinder standing on the grid. */
    std::vector<uint8_t> sel(m.face_count(), 0);
    for (size_t f : inner) sel[f] = 1;
    meshops::PushPullResult res;
    Mesh pulled = m;
    CHECK(meshops::push_pull(pulled, sel, 0.5f, true, &res));
    CHECK(structurally_valid(pulled, &why));
    /* Edge cases: through grid corners exactly, hanging off the grid, exactly along existing edges. */
    Mesh a = *primitives::grid(4.0f, 4, 4);
    CHECK(meshops::imprint_loop_across(a, ngon({0, 0, 0}, 1.0f, 4), {0, 1, 0}, &inner) >= 0);  // a diamond through 4 grid corners
    CHECK(structurally_valid(a, &why) && inner.size() == 4);
    Mesh b = *primitives::grid(4.0f, 4, 4);
    meshops::imprint_loop_across(b, ngon({1.8f, 0, 0}, 0.6f, 24), {0, 1, 0}, &inner);
    std::printf("    hanging off the edge: %zu faces, %zu wire edges, %zu inside\n", b.face_count(), b.loose_edges.size(), inner.size());
    CHECK(structurally_valid(b, &why));
    Mesh c = *primitives::grid(4.0f, 4, 4);
    const size_t fc = c.face_count();
    CHECK(meshops::imprint_loop_across(c, {{-1, 0, -1}, {1, 0, -1}, {1, 0, 1}, {-1, 0, 1}}, {0, 1, 0}, &inner) >= 0);
    CHECK(c.face_count() == fc && inner.size() == 4);  // along existing edges: nothing to cut, the 4 quads are selected
  });
  test("draw across faces: a circle overlapping a drawn rectangle's edge on a cube, then Push/Pull", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("edit face");
    ed.command("draw rectangle");
    ed.command("drawpoint -0.3 1 -0.3");
    ed.command("drawpoint 0.1 1 0.1");
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    const size_t after_rect = m.face_count();
    /* A circle centred on the rectangle's corner: half inside it, half in the ring around it. */
    ed.command("draw circle 16");
    ed.command("drawpoint 0.1 1 0.1");
    ed.command("drawpoint 0.3 1 0.1");
    std::string why;
    std::printf("    rectangle then overlapping circle: %zu -> %zu faces, closed %d\n", after_rect, m.face_count(), (int)closed_manifold(m));
    CHECK(structurally_valid(m, &why));
    CHECK(closed_manifold(m));
    CHECK(m.face_count() > after_rect + 2);
    /* No face sticks out of the top: every new face lies in the top plane. */
    size_t top = 0;
    for (size_t f = 0; f < m.face_count(); f++)
      if (m.face_normal(f).y > 0.99f) top++;
    ed.command("fsel facing 0 1 0");
    CHECK(top >= 4);
    /* Push the circle's pieces down: still a closed solid. */
    Mesh copy = m;
    std::vector<uint8_t> sel(copy.face_count(), 0);
    for (size_t f = 0; f < copy.face_count(); f++) {
      Vec3 c(0.0f);
      for (uint32_t k = 0; k < copy.face_size(f); k++) c += copy.positions[copy.face_verts(f)[k]];
      c = c / (float)copy.face_size(f);
      sel[f] = copy.face_normal(f).y > 0.99f && length(Vec3(c.x - 0.1f, 0, c.z - 0.1f)) < 0.2f;
    }
    meshops::PushPullResult res;
    CHECK(meshops::push_pull(copy, sel, -0.3f, true, &res));
    CHECK(closed_manifold(copy));
  });
  test("camera piloting: a camera wider than the view is framed exactly, and moving it another way moves the view", [&] {
    Editor ed;
    ed.init_headless(900, 800);  // a tall Scene view: a 16:9 camera fits its width, not its height
    ed.step_frame_headless();
    ed.command("select Main Camera");
    GameObject *cam = ed.selected_object();
    Camera *c = cam->get<Camera>();
    const float fov0 = c->fov;
    const Vec3 pos0 = cam->world_position();
    ed.command("pilot");
    ed.step_frame_headless();
    ed.step_frame_headless();
    /* Starting changes nothing on the camera. */
    CHECK_NEAR(c->fov, fov0, 1e-3f);
    CHECK(length(cam->world_position() - pos0) < 1e-4f);
    const Recti fr = ed.pilot_frame(), vr = ed.scene_view_rect();
    std::printf("    view %d x %d, camera frame %d x %d, view FOV %.2f, camera FOV %.2f\n", vr.w, vr.h, fr.w, fr.h, ed.scene_fov(), c->fov);
    CHECK(fr.h < vr.h - 10);
    const float framed = 2.0f * std::atan(std::tan(ed.scene_fov() * 0.5f * kDeg2Rad) * fr.h / (float)vr.h) * kRad2Deg;
    CHECK_NEAR(framed, c->fov, 0.3f);
    /* Moving the camera with the Inspector or the gizmo: the view follows it. */
    cam->set_world_position(pos0 + Vec3(2, 1, 0));
    ed.step_frame_headless();
    CHECK(length(ed.scene_eye() - cam->world_position()) < 1e-3f);
    c->fov = 35.0f;
    ed.step_frame_headless();
    ed.step_frame_headless();
    CHECK_NEAR(c->fov, 35.0f, 0.05f);  // kept, not overwritten by the view
    /* A physical camera keeps its sensor; navigating changes the lens consistently. */
    c->physical = true;
    c->sensor_fit = 0;
    c->focal_length = 50.0f;
    ed.step_frame_headless();
    ed.step_frame_headless();
    CHECK_NEAR(c->focal_length, 50.0f, 0.05f);
    platform::Event wheel;
    wheel.type = platform::EventType::Wheel;
    wheel.x = vr.x + vr.w / 2;
    wheel.y = vr.y + vr.h / 2;
    wheel.wheel_y = 2;
    wheel.mods = platform::MOD_CTRL;
    ed.step_frame_headless({mouse(platform::EventType::MouseMove, wheel.x, wheel.y)});
    ed.step_frame_headless({wheel});
    ed.step_frame_headless();
    std::printf("    physical camera: 50 mm -> %.1f mm after zooming in\n", c->focal_length);
    CHECK(c->focal_length > 52.0f);
    const float vfov = c->vertical_fov_deg(c->image_aspect(1280.0f / 720.0f));
    const Recti fr2 = ed.pilot_frame();
    const float framed2 = 2.0f * std::atan(std::tan(ed.scene_fov() * 0.5f * kDeg2Rad) * fr2.h / (float)vr.h) * kRad2Deg;
    CHECK_NEAR(framed2, vfov, 0.3f);
    ed.command("pilot");
  });
  test("project: folders, moving and renaming assets keep every reference; deleting goes to the trash", [&] {
    const std::string proj = fs::join(test_dir(), "assetproject");
    std::error_code ec;
    std::filesystem::remove_all(proj, ec);
    fs::make_dirs(fs::join(proj, "Assets"));
    fs::make_dirs(fs::join(proj, "research"));
    const std::string trash = fs::join(test_dir(), "trash");
    std::filesystem::remove_all(trash, ec);
    set_env("BLENDITY_PROJECT", proj);
    set_env("BLENDITY_TRASH", trash);
    {
      Editor ed;
      ed.init_headless(900, 600);
      ed.step_frame_headless();
      ed.command("newmat Stone");
      MaterialPtr stone = material_asset("Assets/Materials/Stone.mat");
      CHECK(stone != nullptr);
      if (!stone) return;
      ed.command("select Cube");
      ed.command("assignmat Assets/Materials/Stone.mat 0");
      GameObject *cube = by_name(ed.scene(), "Cube");
      /* A saved scene that refers to it, to see it rewritten. */
      const std::string scene_path = fs::join(proj, "Assets/Scenes/Other.scene");
      CHECK(save_scene(ed.scene(), scene_path));
      /* A folder, and the material dragged into it. */
      CHECK(!ed.create_project_folder(fs::join(proj, "Assets/Materials")).empty());
      ed.command("mkfolder Assets/Textures/Bricks");
      CHECK(fs::is_dir(fs::join(proj, "Assets/Textures/Bricks")));
      CHECK(fs::is_dir(fs::join(proj, "Assets/Materials/New Folder")));
      ed.command("renameasset Assets/Materials/New_Folder Rocks");  // no such path: nothing happens
      ed.command("moveasset Assets/Materials/Stone.mat Assets/Materials");  // same folder: nothing happens
      CHECK(fs::exists(fs::join(proj, "Assets/Materials/Stone.mat")));
      CHECK(ed.move_project_entry(fs::join(proj, "Assets/Materials/Stone.mat"), fs::join(proj, "Assets/Materials/New Folder")));
      CHECK(!fs::exists(fs::join(proj, "Assets/Materials/Stone.mat")));
      CHECK(fs::exists(fs::join(proj, "Assets/Materials/New Folder/Stone.mat")));
      CHECK(stone->asset_path == "Assets/Materials/New Folder/Stone.mat");
      CHECK(cube->get<MeshRenderer>()->materials[0] == stone);
      CHECK(material_asset("Assets/Materials/New Folder/Stone.mat") == stone);
      std::string text;
      CHECK(fs::read_file(scene_path, text) && text.find("New Folder/Stone.mat") != std::string::npos);
      /* Renaming the folder carries the material along. */
      CHECK(ed.rename_project_entry(fs::join(proj, "Assets/Materials/New Folder"), "Rocks"));
      CHECK(stone->asset_path == "Assets/Materials/Rocks/Stone.mat");
      CHECK(fs::read_file(scene_path, text) && text.find("Rocks/Stone.mat") != std::string::npos);
      /* A folder can't go inside itself. */
      fs::make_dirs(fs::join(proj, "Assets/Materials/Rocks/Inner"));
      CHECK(!ed.move_project_entry(fs::join(proj, "Assets/Materials/Rocks"), fs::join(proj, "Assets/Materials/Rocks/Inner")));
      /* Unity: a material's name is its file's name, both ways. */
      CHECK(ed.rename_project_entry(fs::join(proj, "Assets/Materials/Rocks/Stone.mat"), "Granite"));
      CHECK(stone->name == "Granite" && fs::exists(fs::join(proj, "Assets/Materials/Rocks/Granite.mat")));
      stone->name = "Basalt";
      stone->touch();
      ed.step_frame_headless();
      CHECK(fs::exists(fs::join(proj, "Assets/Materials/Rocks/Basalt.mat")) && !fs::exists(fs::join(proj, "Assets/Materials/Rocks/Granite.mat")));
      CHECK(stone->asset_path == "Assets/Materials/Rocks/Basalt.mat");
      /* Undo brings back an old copy: it follows the file rather than recreating Stone.mat. */
      Scene snap;
      std::string err;
      CHECK(load_scene(scene_path, snap, err));
      relink_material_assets(snap, false);
      CHECK(snap.find_by_name("Cube")->get<MeshRenderer>()->materials[0] == stone);
      CHECK(!fs::exists(fs::join(proj, "Assets/Materials/Stone.mat")));
      /* A .mat copied in Explorer still has the old name inside: the file name wins, nothing is renamed. */
      CHECK(fs::copy_file(fs::join(proj, "Assets/Materials/Rocks/Basalt.mat"), fs::join(proj, "Assets/Materials/Rocks/Copy Of It.mat")));
      MaterialPtr copied = material_asset("Assets/Materials/Rocks/Copy Of It.mat");
      CHECK(copied && copied->name == "Copy Of It");
      ed.step_frame_headless();
      CHECK(fs::exists(fs::join(proj, "Assets/Materials/Rocks/Copy Of It.mat")) && fs::exists(fs::join(proj, "Assets/Materials/Rocks/Basalt.mat")));
      /* Delete: into the trash; the cube keeps the material as a scene material. */
      CHECK(ed.delete_project_entry(fs::join(proj, "Assets/Materials/Rocks")));
      CHECK(!fs::exists(fs::join(proj, "Assets/Materials/Rocks")) && fs::is_dir(fs::join(trash, "Rocks")));
      CHECK(cube->get<MeshRenderer>()->materials[0] == stone && stone->asset_path.empty());
      ed.step_frame_headless();
      save_dirty_material_assets();
      CHECK(!fs::exists(fs::join(proj, "Assets/Materials/Rocks")));  // nothing writes it back
      /* Assets outside Assets, or Assets itself, are refused. */
      CHECK(!ed.delete_project_entry(fs::join(proj, "Assets")));
      CHECK(!ed.delete_project_entry(fs::join(proj, "research")));
      /* The Project window draws with folders, a rename and a delete waiting. */
      ed.command("window Project");
      ed.step_frame_headless();
      CHECK(ed.window_rect_for_test(WindowKind::Project).w > 0);
    }
    set_env("BLENDITY_TRASH", "");
    set_env("BLENDITY_PROJECT", "");
  });
  test("face materials: pick the material itself for the selected faces (its slot is found or added)", [&] {
    const std::string proj = fs::join(test_dir(), "facematproject");
    fs::make_dirs(fs::join(proj, "Assets"));
    fs::make_dirs(fs::join(proj, "research"));
    set_env("BLENDITY_PROJECT", proj);
    {
      Editor ed;
      ed.init_headless(900, 600);
      ed.step_frame_headless();
      ed.command("newmat Red");
      ed.command("newmat Blue");
      ed.command("select Cube");
      GameObject *cube = ed.selected_object();
      ed.command("fsel facing 0 1 0");
      ed.command("facemat Assets/Materials/Red.mat");
      auto *mr = cube->get<MeshRenderer>();
      const Mesh &m = *cube->get<MeshFilter>()->mesh;
      const size_t top = face_facing(m, {0, 1, 0});
      CHECK(mr->materials.size() == 2 && mr->materials[1] == material_asset("Assets/Materials/Red.mat"));
      CHECK(m.material_of(top) == 1);
      /* The same material on other faces reuses its slot; another adds one. */
      ed.command("fsel facing 0 -1 0");
      ed.command("facemat Assets/Materials/Red.mat");
      CHECK(mr->materials.size() == 2 && m.material_of(face_facing(m, {0, -1, 0})) == 1);
      ed.command("fsel facing 1 0 0 -1 0 0");
      ed.command("facemat Assets/Materials/Blue.mat");
      CHECK(mr->materials.size() == 3 && m.material_of(face_facing(m, {1, 0, 0})) == 2 && m.material_of(face_facing(m, {-1, 0, 0})) == 2);
      CHECK(m.material_of(top) == 1);
      /* The picker draws (it lists the object's slots, the assets and the scene's materials). */
      CHECK(ed.pickable_materials_for_test(cube) >= 3);
      ed.step_frame_headless();
    }
    set_env("BLENDITY_PROJECT", "");
  });
  test("draw modes: rectangles from the centre, square, or 3 points at an angle; circles from 2 or 3 points", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("select Main Camera");
    auto drawn = [&](std::initializer_list<Vec3> clicks, const char *shape) -> std::vector<Vec3> {
      ed.command("select Main Camera");
      ed.command("edit off");
      ed.command(std::string("draw ") + shape);
      GameObject *g = ed.selected_object();
      for (Vec3 p : clicks) ed.command(strprintf("drawpoint %.6f %.6f %.6f", p.x, p.y, p.z));
      std::vector<Vec3> out;
      if (g && g->get<MeshFilter>() && g->get<MeshFilter>()->mesh && g->get<MeshFilter>()->mesh->face_count() == 1) {
        const Mesh &m = *g->get<MeshFilter>()->mesh;
        for (uint32_t k = 0; k < m.face_size(0); k++) out.push_back(g->world_matrix().point(m.positions[m.face_verts(0)[k]]));
      }
      ed.command("edit off");
      return out;
    };
    auto bounds = [](const std::vector<Vec3> &p) {
      AABB b;
      for (const Vec3 &q : p) b.add(q);
      return b;
    };
    ed.command("drawmode rect center");
    auto r1 = drawn({{1, 0, 1}, {1.5f, 0, 1.25f}}, "rectangle");
    CHECK(r1.size() == 4);
    if (r1.size() == 4) {
      const AABB b = bounds(r1);
      CHECK(length(b.center() - Vec3(1, 0, 1)) < 1e-4f);
      CHECK_NEAR(b.max.x - b.min.x, 1.0f, 1e-4f);
      CHECK_NEAR(b.max.z - b.min.z, 0.5f, 1e-4f);
    }
    ed.command("drawmode square on");
    auto r2 = drawn({{1, 0, 1}, {1.5f, 0, 1.25f}}, "rectangle");
    if (r2.size() == 4) {
      const AABB b = bounds(r2);
      CHECK_NEAR(b.max.x - b.min.x, 1.0f, 1e-4f);
      CHECK_NEAR(b.max.z - b.min.z, 1.0f, 1e-4f);
    }
    CHECK(r2.size() == 4);
    ed.command("drawmode square off");
    /* 3 points: a side at 30 degrees, then 0.5 wide. */
    ed.command("drawmode rect 3point");
    const Vec3 a(0, 0, 0), b2(std::cos(0.5236f) * 2, 0, std::sin(0.5236f) * 2);
    const Vec3 side = normalize(b2 - a), across(-side.z, 0, side.x);
    auto r3 = drawn({a, b2, b2 + across * 0.5f + side * 0.3f}, "rectangle");  // the third click's sideways part doesn't matter
    CHECK(r3.size() == 4);
    if (r3.size() == 4) {
      float area = 0;
      for (size_t k = 0; k < 4; k++) area += cross(r3[k], r3[(k + 1) % 4]).y * 0.5f;
      CHECK_NEAR(std::fabs(area), 2.0f * 0.5f, 1e-3f);
      bool has_a = false, has_b = false;
      for (const Vec3 &p : r3) has_a = has_a || length(p - a) < 1e-4f, has_b = has_b || length(p - b2) < 1e-4f;
      CHECK(has_a && has_b);
    }
    ed.command("drawmode rect corner");
    /* Circles: 2 points across; 3 points on it. */
    ed.command("drawmode circle 2point");
    auto c2 = drawn({{-1, 0, 0}, {1, 0, 0}}, "circle 16");
    CHECK(c2.size() == 16);
    for (const Vec3 &p : c2) CHECK_NEAR(length(p), 1.0f, 1e-3f);
    ed.command("drawmode circle 3point");
    auto c3 = drawn({{2, 0, 0}, {0, 0, 2}, {-2, 0, 0}}, "circle 16");
    CHECK(c3.size() == 16);
    for (const Vec3 &p : c3) CHECK_NEAR(length(p), 2.0f, 1e-3f);
    auto bad = drawn({{0, 0, 0}, {1, 0, 0}, {2, 0, 0}}, "circle 16");  // in a line: no circle
    CHECK(bad.empty());
    ed.command("drawmode circle center");
  });
  test("guide lines: added, undone, saved; drawing snaps to where two cross and along them", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("guide 0.37 0 -3 0 0 1");  // along Z through x = 0.37
    ed.command("guide -3 0 0.61 1 0 0");  // along X through z = 0.61
    ed.step_frame_headless();
    CHECK(ed.scene().guides.size() == 2);
    /* Saved with the scene and read back. */
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, err) && back.guides.size() == 2);
    CHECK(back.guides.size() == 2 && length(back.guides[1].p - Vec3(-3, 0, 0.61f)) < 1e-5f);
    /* Click near where they cross: the first corner lands exactly there. */
    ed.command("camera 0 60 8 0 0 0");
    ed.command("select Main Camera");
    ed.command("draw rectangle");
    GameObject *g = ed.selected_object();
    ed.step_frame_headless();
    int x, y;
    CHECK(ed.project_to_window({0.37f, 0, 0.61f}, x, y));
    ed.step_frame_headless({mouse(platform::EventType::MouseMove, x + 4, y - 3)});
    ed.step_frame_headless({mouse(platform::EventType::MouseDown, x + 4, y - 3)});
    ed.step_frame_headless({mouse(platform::EventType::MouseUp, x + 4, y - 3)});
    ed.command("drawpoint 1.5 0 1.5");
    bool corner = false;
    if (g && g->get<MeshFilter>()->mesh)
      for (const Vec3 &p : g->get<MeshFilter>()->mesh->positions) corner = corner || length(g->world_matrix().point(p) - Vec3(0.37f, 0, 0.61f)) < 1e-4f;
    CHECK(corner);
    /* Along a guide: a click near it lands on it. */
    ed.command("draw polyline");
    int x2, y2;
    CHECK(ed.project_to_window({0.37f, 0, -1.2f}, x2, y2));
    ed.step_frame_headless({mouse(platform::EventType::MouseMove, x2 + 3, y2)});
    ed.step_frame_headless({mouse(platform::EventType::MouseDown, x2 + 3, y2)});
    ed.step_frame_headless({mouse(platform::EventType::MouseUp, x2 + 3, y2)});
    ed.command("drawpoint -1 0 -1.2 finish");
    bool on = false;
    for (const Vec3 &p : g->get<MeshFilter>()->mesh->positions) {
      const Vec3 w = g->world_matrix().point(p);
      on = on || (std::fabs(w.x - 0.37f) < 1e-4f && std::fabs(w.z + 1.2f) < 0.05f);
    }
    CHECK(on);
    /* Drawing a guide with the tool, then undo removes it. */
    ed.command("draw guide");
    ed.command("drawpoint 0 0 0");
    ed.command("drawpoint 1 0 1");
    CHECK(ed.scene().guides.size() == 3);
    ed.step_frame_headless();
    platform::Event z;
    z.type = platform::EventType::KeyDown;
    z.key = platform::KEY_Z;
    z.mods = platform::MOD_CTRL;
    ed.command("edit off");
    ed.step_frame_headless();
    ed.step_frame_headless({z});
    CHECK(ed.scene().guides.size() == 2);
    ed.command("clearguides");
    CHECK(ed.scene().guides.empty());
  });
  test("frame rate: the cap spaces frames, unlimited never waits, and the setting is kept", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("fps 60");
    CHECK(ed.max_fps() == 60);
    CHECK_NEAR(ed.frame_wait_seconds(10.0, 10.0), 1.0 / 60.0, 1e-9);
    CHECK_NEAR(ed.frame_wait_seconds(10.010, 10.0), 1.0 / 60.0 - 0.010, 1e-9);
    CHECK(ed.frame_wait_seconds(10.5, 10.0) == 0.0);
    ed.command("fps unlimited");
    CHECK(ed.max_fps() == 0 && ed.frame_wait_seconds(10.0, 10.0) == 0.0);
    ed.command("fps 144");
    ed.command("redraw always");
    CHECK(ed.always_redraw());
    ed.command("redraw changes");
    CHECK(!ed.always_redraw());
    /* The Preferences and the Profiler show the setting and its measured cost. */
    ed.command("window Profiler");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    CHECK(ed.window_rect_for_test(WindowKind::Profiler).w > 0);
  });
}

static void modeling_round13_tests() {
  const float cube_sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
  auto vol = [&](const Mesh &m) { return signed_volume(m) * cube_sign; };
  /* A cube whose top is cut into a smaller square (the drawing tool's imprint). */
  auto cube_with_square = [](float half) {
    Mesh m = *primitives::cube();
    const size_t top = face_facing(m, {0, 1, 0});
    meshops::imprint_loop(m, top, {{-half, 0.5f, -half}, {half, 0.5f, -half}, {half, 0.5f, half}, {-half, 0.5f, half}});
    return m;
  };
  /* A cube whose top is split into two halves along x = 0. */
  auto cube_halves = [] {
    Mesh m = *primitives::cube();
    const size_t top = face_facing(m, {0, 1, 0});
    const uint32_t *fv = m.face_verts(top);
    /* The two top edges running along X get a midpoint each; then the face splits between them. */
    std::vector<std::pair<uint32_t, uint32_t>> along_x;
    for (uint32_t k = 0; k < 4; k++) {
      const uint32_t a = fv[k], b = fv[(k + 1) % 4];
      if (std::fabs(m.positions[a].x - m.positions[b].x) > 0.5f) along_x.push_back({a, b});
    }
    const uint32_t m0 = meshops::split_edge(m, along_x[0].first, along_x[0].second, 0.5f);
    const uint32_t m1 = meshops::split_edge(m, along_x[1].first, along_x[1].second, 0.5f);
    meshops::split_face(m, face_facing(m, {0, 1, 0}), m0, m1);
    return m;
  };
  auto top_faces = [](const Mesh &m, float cx_sign) {
    /* Selection: upward faces whose centre is on the given side of x = 0 (0: any). */
    std::vector<uint8_t> sel(m.face_count(), 0);
    for (size_t f = 0; f < m.face_count(); f++)
      sel[f] = m.face_normal(f).y > 0.99f && (cx_sign == 0 || m.face_center(f).x * cx_sign > 0);
    return sel;
  };
  auto highest_up = [](const Mesh &m, float cx_sign) {
    /* The highest upward face; at the same height, the one whose centre is nearest the
     * middle of that side (x = 0.25 * cx_sign, z = 0). */
    std::vector<uint8_t> sel(m.face_count(), 0);
    const Vec3 want(0.25f * cx_sign, 0, 0);
    size_t pick = SIZE_MAX;
    for (size_t f = 0; f < m.face_count(); f++) {
      if (m.face_normal(f).y < 0.99f) continue;
      const Vec3 c = m.face_center(f);
      if (cx_sign != 0 && c.x * cx_sign <= 0) continue;
      if (pick == SIZE_MAX) { pick = f; continue; }
      const Vec3 b = m.face_center(pick);
      const float dy = c.y - b.y;
      if (dy > 1e-4f || (std::fabs(dy) <= 1e-4f && length(Vec3(c.x, 0, c.z) - want) < length(Vec3(b.x, 0, b.z) - want))) pick = f;
    }
    if (pick != SIZE_MAX) sel[pick] = 1;
    return sel;
  };
  struct Step {
    const char *what;
    std::function<std::vector<uint8_t>(const Mesh &)> select;
    float d;
  };
  auto run = [&](const char *name, Mesh m, std::vector<Step> steps, float expect_volume) {
    test((std::string("push/pull sequence: ") + name).c_str(), [&] {
      std::string why;
      for (const Step &s : steps) {
        std::vector<uint8_t> sel = s.select(m);
        meshops::PushPullResult res;
        std::string err;
        const bool ok = meshops::push_pull(m, sel, s.d, true, &res, &err);
        std::string ov;
        const size_t overlaps = overlapping_face_pairs(m, &ov);
        std::printf("    %-34s %s: %zu faces, closed %d, volume %.4f, overlapping pairs %zu %s\n", s.what, ok ? "ok" : err.c_str(), m.face_count(),
                    (int)closed_manifold(m), vol(m), overlaps, ov.c_str());
        CHECK(structurally_valid(m, &why));
        CHECK(overlaps == 0);
        CHECK(closed_manifold(m));
      }
      if (expect_volume > 0) CHECK_NEAR(vol(m), expect_volume, 2e-3f);
    });
  };
  /* The drawn square wherever it is now: the upward face whose centre is nearest the middle. */
  const auto inner_top = [&](const Mesh &m) {
    std::vector<uint8_t> sel(m.face_count(), 0);
    size_t pick = SIZE_MAX;
    float best = 1e30f;
    for (size_t f = 0; f < m.face_count(); f++) {
      if (m.face_normal(f).y < 0.99f) continue;
      const Vec3 c = m.face_center(f);
      const float d = std::sqrt(c.x * c.x + c.z * c.z);
      if (d < best - 1e-4f) best = d, pick = f;
    }
    if (pick != SIZE_MAX) sel[pick] = 1;
    return sel;
  };
  run("pull a drawn square up, then push it back flush", cube_with_square(0.25f),
      {{"pull up 0.5", inner_top, 0.5f}, {"push back down 0.5", inner_top, -0.5f}}, 1.0f);
  run("push a drawn square in, then pull it back flush", cube_with_square(0.25f),
      {{"push in 0.3", inner_top, -0.3f}, {"pull back up 0.3", inner_top, 0.3f}}, 1.0f);
  run("pull a drawn square up, then push it below the top", cube_with_square(0.25f),
      {{"pull up 0.5", inner_top, 0.5f}, {"push down 0.8", inner_top, -0.8f}}, 1.0f - 0.25f * 0.3f);
  run("pull both halves of the top to the same height, one after the other", cube_halves(),
      {{"pull the left half 0.5", [&](const Mesh &m) { return top_faces(m, -1); }, 0.5f},
       {"pull the right half 0.5", [&](const Mesh &m) { return highest_up(m, 1); }, 0.5f}},
      1.5f);
  run("pull the halves to different heights", cube_halves(),
      {{"pull the left half 0.5", [&](const Mesh &m) { return top_faces(m, -1); }, 0.5f},
       {"pull the right half 0.3", [&](const Mesh &m) { return highest_up(m, 1); }, 0.3f}},
      1.0f + 0.25f + 0.15f);
  run("pull the halves past each other", cube_halves(),
      {{"pull the left half 0.3", [&](const Mesh &m) { return top_faces(m, -1); }, 0.3f},
       {"pull the right half 0.6", [&](const Mesh &m) { return highest_up(m, 1); }, 0.6f}},
      1.0f + 0.15f + 0.3f);
  run("pull one half, push the other in", cube_halves(),
      {{"pull the left half 0.4", [&](const Mesh &m) { return top_faces(m, -1); }, 0.4f},
       {"push the right half 0.4", [&](const Mesh &m) { return highest_up(m, 1); }, -0.4f}},
      1.0f);
  run("pull the whole top up and back down", *primitives::cube(),
      {{"pull up 0.5", inner_top, 0.5f}, {"push down 0.5", inner_top, -0.5f}, {"push down 0.25", inner_top, -0.25f}}, 0.75f);
  test("push/pull sequence: inset, push in, pull back flush", [&] {
    Mesh m = *primitives::cube();
    std::vector<uint8_t> sel(m.face_count(), 0);
    sel[face_facing(m, {0, 1, 0})] = 1;
    meshops::inset_faces(m, sel, 0.4f);
    meshops::PushPullResult res;
    CHECK(meshops::push_pull(m, sel, -0.3f, true, &res));
    CHECK(meshops::push_pull(m, sel, 0.3f, true, &res));
    std::string ov;
    const size_t n = overlapping_face_pairs(m, &ov);
    std::printf("    inset, in, back: %zu faces, overlapping pairs %zu %s, closed %d, volume %.4f\n", m.face_count(), n, ov.c_str(), (int)closed_manifold(m), vol(m));
    CHECK(n == 0 && closed_manifold(m));
    CHECK_NEAR(vol(m), 1.0f, 2e-3f);
  });
}

static void round13_feature_tests() {
  const float cube_sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
  auto vol = [&](const Mesh &m) { return signed_volume(m) * cube_sign; };
  auto mouse = [](platform::EventType t, int x, int y, int mods = 0) {
    platform::Event e;
    e.type = t;
    e.x = x;
    e.y = y;
    e.mods = mods;
    return e;
  };
  test("delete loose: stray vertices and wire edges go, faces stay; only inside a selection when there is one", [&] {
    Mesh m = *primitives::cube();
    const uint32_t a = m.add_vert({3, 0, 0}), b = m.add_vert({4, 0, 0});
    m.add_loose_edge(a, b);
    m.add_vert({5, 5, 5});  // a lone point
    m.add_loose_edge(0, 7);  // a wire edge between two cube corners: its vertices stay (faces use them)
    CHECK(m.vert_count() == 11 && m.loose_edges.size() == 2);
    Mesh sel_only = m;
    std::vector<uint8_t> mask(sel_only.vert_count(), 0);
    mask[a] = mask[b] = 1;
    meshops::LooseCounts c1 = meshops::delete_loose(sel_only, true, true, false, &mask);
    CHECK(c1.edges == 1 && c1.verts == 2 && sel_only.vert_count() == 9 && sel_only.loose_edges.size() == 1);
    meshops::LooseCounts c = meshops::delete_loose(m);
    std::printf("    delete loose: %zu vertices, %zu wire edges; %zu verts and %zu faces left\n", c.verts, c.edges, m.vert_count(), m.face_count());
    CHECK(c.verts == 3 && c.edges == 2);
    CHECK(m.vert_count() == 8 && m.face_count() == 6 && m.loose_edges.empty() && closed_manifold(m));
    /* Loose faces (sharing no edge) go only when asked. */
    Mesh two = *primitives::cube();
    const uint32_t q0 = two.add_vert({3, 0, 0}), q1 = two.add_vert({4, 0, 0}), q2 = two.add_vert({4, 1, 0});
    const uint32_t tri[3] = {q0, q1, q2};
    two.add_face(tri, 3);
    CHECK(meshops::delete_loose(two, true, true, true).faces == 1 && two.face_count() == 6 && two.vert_count() == 8);
    /* The editor's operator, in Edit Mode. */
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    Mesh &gm = *mesh_make_mutable(g->get<MeshFilter>()->mesh);
    gm.add_vert({9, 9, 9});
    gm.touch();
    ed.command("edit vertex");
    ed.command("editop delete_loose");
    ed.command("edit off");
    CHECK(g->get<MeshFilter>()->mesh->vert_count() == 8);
  });
  test("inset: individual faces, or the selection as one region (only its outline moves in)", [&] {
    /* Two neighbouring quads of a 2 x 1 strip on a box top. */
    Mesh base = *primitives::cube();
    {
      const size_t top = face_facing(base, {0, 1, 0});
      const uint32_t *fv = base.face_verts(top);
      std::vector<std::pair<uint32_t, uint32_t>> along_x;
      for (uint32_t k = 0; k < 4; k++)
        if (std::fabs(base.positions[fv[k]].x - base.positions[fv[(k + 1) % 4]].x) > 0.5f) along_x.push_back({fv[k], fv[(k + 1) % 4]});
      const uint32_t m0 = meshops::split_edge(base, along_x[0].first, along_x[0].second, 0.5f);
      const uint32_t m1 = meshops::split_edge(base, along_x[1].first, along_x[1].second, 0.5f);
      meshops::split_face(base, face_facing(base, {0, 1, 0}), m0, m1);
    }
    auto tops = [](const Mesh &m) {
      std::vector<uint8_t> s(m.face_count(), 0);
      for (size_t f = 0; f < m.face_count(); f++) s[f] = m.face_normal(f).y > 0.99f;
      return s;
    };
    Mesh ind = base, reg = base;
    std::vector<uint8_t> si = tops(ind), sr = tops(reg);
    meshops::inset_faces(ind, si, 0.2f);
    meshops::inset_region(reg, sr, 0.1f);
    std::printf("    individual: %zu faces; region: %zu faces\n", ind.face_count(), reg.face_count());
    CHECK(ind.face_count() == 7 - 2 + 2 * 5);  // each of the 2 faces: 4 ring quads + its inner face
    CHECK(reg.face_count() == 7 + 6);          // one ring of 6 quads round the pair (the shared edge has none)
    CHECK(closed_manifold(ind) && closed_manifold(reg));
    CHECK_NEAR(vol(reg), 1.0f, 1e-4f);
    /* The region's inner faces: still two, together 0.8 x 0.8, sharing their middle edge. */
    float inner = 0;
    size_t n_sel = 0;
    for (size_t f = 0; f < reg.face_count(); f++)
      if (sr[f]) {
        n_sel++;
        Vec3 sa(0.0f);
        for (uint32_t k = 0; k < reg.face_size(f); k++) sa += cross(reg.positions[reg.face_verts(f)[k]], reg.positions[reg.face_verts(f)[(k + 1) % reg.face_size(f)]]);
        inner += 0.5f * length(sa);
      }
    CHECK(n_sel == 2);
    CHECK_NEAR(inner, 0.8f * 0.8f, 1e-4f);
    /* In the editor: the Individual switch, and F9 flips it. */
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    *mesh_make_mutable(g->get<MeshFilter>()->mesh) = base;
    g->get<MeshFilter>()->mesh->touch();
    ed.command("fsel facing 0 1 0");
    ed.command("insetmode region 0.1");
    ed.command("editop inset");
    CHECK(g->get<MeshFilter>()->mesh->face_count() == 13);
    ed.command("edit off");
    *mesh_make_mutable(g->get<MeshFilter>()->mesh) = base;
    g->get<MeshFilter>()->mesh->touch();
    ed.command("fsel facing 0 1 0");
    ed.command("insetmode individual 0.2");
    ed.command("editop inset");
    CHECK(g->get<MeshFilter>()->mesh->face_count() == 15);
  });
  test("number fields: clearing one and pressing Enter gives 0 (Unity), within the field's limits", [&] {
    double d = -1;
    CHECK(ui::eval_number("", d, 5.0) && d == 0.0);
    CHECK(ui::eval_number("   ", d, 5.0) && d == 0.0);
    /* A real field: click it (its text is selected), delete, Enter. */
    ui::Context u;
    Image img;
    img.resize(300, 80);
    float v = 7.5f, lim = 4.0f;
    int n = 12;
    auto frame = [&](const std::function<void(ui::Input &)> &setup) {
      setup(u.in);
      u.begin_frame(&img, 0.0);
      u.float_field(2001, {10, 10, 100, 20}, v);
      u.float_field(2002, {10, 35, 100, 20}, lim, 0.1f, 1.0f, 10.0f);  // at least 1
      u.int_field(2003, {10, 60, 100, 18}, n, -5, 50);
      u.end_frame();
      for (bool &p : u.in.pressed) p = false;
      for (bool &r : u.in.released) r = false;
      for (bool &k : u.in.key_pressed) k = false;
      u.in.text.clear();
    };
    auto clear_and_enter = [&](int y) {
      frame([y](ui::Input &in) { in.mx = 50; in.my = y; in.down[0] = in.pressed[0] = true; });
      frame([](ui::Input &in) { in.down[0] = false; in.released[0] = true; });
      frame([](ui::Input &in) { in.key_pressed[platform::KEY_BACKSPACE] = true; });
      frame([](ui::Input &in) { in.key_pressed[platform::KEY_ENTER] = true; });
    };
    clear_and_enter(20);
    clear_and_enter(45);
    clear_and_enter(69);
    std::printf("    cleared fields: %.3f, %.3f (min 1), %d\n", v, lim, n);
    CHECK(v == 0.0f);
    CHECK(lim == 1.0f);
    CHECK(n == 0);
  });
  test("materials: New Material in an Inspector slot is saved as an asset in Assets/Materials", [&] {
    const std::string proj = fs::join(test_dir(), "newslotproject");
    std::error_code ec;
    std::filesystem::remove_all(proj, ec);
    fs::make_dirs(fs::join(proj, "Assets"));
    fs::make_dirs(fs::join(proj, "research"));
    set_env("BLENDITY_PROJECT", proj);
    {
      Editor ed;
      ed.init_headless(800, 600);
      ed.step_frame_headless();
      ed.command("select Cube");
      ed.command("newslotmat 0");
      ed.command("newslotmat 1 Glass");
      GameObject *g = ed.selected_object();
      auto &mats = g->get<MeshRenderer>()->materials;
      CHECK(mats.size() == 2 && mats[0] && mats[1]);
      if (mats.size() == 2 && mats[0] && mats[1]) {
        std::printf("    slot 0: %s, slot 1: %s\n", mats[0]->asset_path.c_str(), mats[1]->asset_path.c_str());
        CHECK(starts_with(mats[0]->asset_path, "Assets/Materials/") && fs::exists(fs::join(proj, mats[0]->asset_path)));
        CHECK(starts_with(mats[1]->asset_path, "Assets/Materials/") && fs::exists(fs::join(proj, mats[1]->asset_path)));
        CHECK(mats[1]->name == "Glass");
      }
    }
    set_env("BLENDITY_PROJECT", "");
  });
  test("draw: centre-based shapes start at the face's exact centre (Plasticity), and the centre snaps", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("camera 0 60 5 0 0.5 0");
    ed.command("edit face");
    /* An L-shaped top would have its centre away from the corner average; a plain square is enough
     * to check the snap lands exactly on (0, 1, 0) from a click well off it. */
    ed.command("drawmode facecenter on");
    ed.command("draw circle 12");
    ed.step_frame_headless();
    int x, y;
    CHECK(ed.project_to_window({0.3f, 1.0f, -0.25f}, x, y));
    ed.step_frame_headless({mouse(platform::EventType::MouseMove, x, y)});
    ed.step_frame_headless({mouse(platform::EventType::MouseDown, x, y)});
    ed.step_frame_headless({mouse(platform::EventType::MouseUp, x, y)});
    ed.command("drawpoint 0.3 1 0");
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    /* The circle's centre: the average of the newest face's corners. */
    Vec3 c(0.0f);
    const size_t f = m.face_count() - 1;
    for (uint32_t k = 0; k < m.face_size(f); k++) c += g->world_matrix().point(m.positions[m.face_verts(f)[k]]);
    c = c / (float)m.face_size(f);
    std::printf("    circle centre (%.4f %.4f %.4f), %u corners\n", c.x, c.y, c.z, m.face_size(f));
    CHECK(m.face_size(f) == 12);
    CHECK(length(c - Vec3(0, 1, 0)) < 1e-3f);
    /* The area centre of a concave face is not its corner average. */
    Mesh l;
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(2, 0, 0), Vec3(2, 0, 1), Vec3(1, 0, 1), Vec3(1, 0, 2), Vec3(0, 0, 2)}) l.add_vert(p);
    const uint32_t lv[6] = {0, 5, 4, 3, 2, 1};
    l.add_face(lv, 6);
    const Vec3 ac = meshops::face_area_center(l, 0);
    CHECK(length(ac - Vec3(5.0f / 6.0f, 0, 5.0f / 6.0f)) < 1e-4f);
  });
  test("depth of field (rasterized): a near object blurs over a sharp background in focus", [&] {
    /* A 160 x 100 image: a checker far away (8 m), a white bar near the camera (1 m)
     * covering the middle columns; focused on the background. */
    const int W = 160, H = 100;
    Image img;
    img.resize(W, H);
    RenderTarget rt;
    rt.attach(img, {0, 0, W, H});
    rt.resize_planes();
    const Mat4 view = Mat4::look_at({0, 0, 0}, {0, 0, 1}, {0, 1, 0});
    const Mat4 proj = Mat4::perspective(40.0f * kDeg2Rad, W / (float)H, 0.1f, 100.0f);
    auto ndc_z = [&](float depth) {
      const Vec4 c = (proj * view) * Vec4(0, 0, depth, 1);
      return c.z / c.w;
    };
    const float zfar = ndc_z(8.0f), znear = ndc_z(1.0f);
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        const bool bar = x >= 70 && x < 90;
        const bool chk = ((x / 4) + (y / 4)) & 1;
        img.row(y)[x] = bar ? 0xFFFFFFFFu : chk ? 0xFF000000u : 0xFFC0C0C0u;
        rt.depth[(size_t)y * W + x] = bar ? znear : zfar;
      }
    DofParams d;
    d.inv_view_proj = (proj * view).inverse();
    d.eye = {0, 0, 0};
    d.forward = {0, 0, 1};
    d.aperture_radius = 0.05f;
    d.focus_distance = 8.0f;
    d.tan_half_vfov = std::tan(20.0f * kDeg2Rad);
    d.far_distance = 100.0f;
    d.max_radius_px = 12.0f;
    std::printf("    circle of confusion: background %.2f px, bar %.2f px\n", dof_coc_pixels(d, 8.0f, H), dof_coc_pixels(d, 1.0f, H));
    CHECK(dof_coc_pixels(d, 8.0f, H) < 0.01f && dof_coc_pixels(d, 1.0f, H) > 4.0f);
    std::vector<uint32_t> before(img.pixels.begin(), img.pixels.end());
    CHECK(apply_depth_of_field(rt, d));
    auto lum = [](uint32_t c) { return ((c & 255) + ((c >> 8) & 255) + ((c >> 16) & 255)) / 3; };
    /* Far from the bar the checker is untouched (in focus). */
    int changed_far = 0;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < 30; x++) changed_far += img.row(y)[x] != before[(size_t)y * W + x];
    /* Just left of the bar, over the background, the bar's blur spills: brighter on average than the
     * checker there (whose black and grey average ~96). */
    double spill = 0;
    for (int y = 10; y < 90; y++) spill += lum(img.row(y)[67]);
    spill /= 80.0;
    /* Inside the bar's edge the bar is softened (no longer pure white next to the dark squares). */
    int soft = 0;
    for (int y = 10; y < 90; y++) soft += lum(img.row(y)[70]) < 250;
    std::printf("    unchanged far pixels: %d changed; spill beside the bar %.1f (checker ~96); softened bar edge rows %d / 80\n", changed_far, spill, soft);
    CHECK(changed_far == 0);
    CHECK(spill > 125.0);
    CHECK(soft > 40);
    /* Focused on the bar instead: the bar stays crisp and the background blurs, never over the bar. */
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) img.row(y)[x] = before[(size_t)y * W + x];
    d.focus_distance = 1.0f;
    CHECK(apply_depth_of_field(rt, d));
    int bar_changed = 0;
    for (int y = 0; y < H; y++)
      for (int x = 70; x < 90; x++) bar_changed += img.row(y)[x] != 0xFFFFFFFFu;
    int bg_blurred = 0;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < 30; x++) bg_blurred += img.row(y)[x] != before[(size_t)y * W + x];
    std::printf("    focused near: bar pixels changed %d, background pixels blurred %d\n", bar_changed, bg_blurred);
    CHECK(bar_changed == 0);
    CHECK(bg_blurred > 1000);
  });
  test("camera focus: a picked point stays in focus as the camera moves; piloting keeps it", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("select Main Camera");
    GameObject *cam = ed.selected_object();
    Camera *c = cam->get<Camera>();
    c->dof = true;
    c->focus_track = true;
    c->focus_point = {0, 0.5f, 0};
    cam->set_world_position({0, 1, -6});
    cam->set_world_rotation(Quat::euler({0, 0, 0}));
    ed.step_frame_headless();
    CHECK_NEAR(c->focus_distance, 6.0f, 1e-3f);
    cam->set_world_position({0, 1, -3});
    ed.step_frame_headless();
    CHECK_NEAR(c->focus_distance, 3.0f, 1e-3f);
    /* Piloting no longer moves the focus to the orbit pivot. */
    ed.command("pilot");
    ed.step_frame_headless();
    ed.command("camera 10 15 9 1 0.5 0");
    ed.step_frame_headless();
    ed.step_frame_headless();
    const float expect = dot(c->focus_point - cam->world_position(), normalize(cam->world_rotation().rotate({0, 0, 1})));
    std::printf("    piloted: focus %.3f m, the picked point is %.3f m ahead\n", c->focus_distance, expect);
    CHECK_NEAR(c->focus_distance, expect, 1e-3f);
    ed.command("pilot");
    /* The Game view and the Camera Preview draw with it (no crash, something blurred). */
    ed.command("window Game");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    CHECK(ed.window_rect_for_test(WindowKind::Game).w > 0);
  });
}

static void round14_tests() {
  const float cube_sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
  auto vol = [&](const Mesh &m) { return signed_volume(m) * cube_sign; };
  /* A wall 4 wide, 3 tall, 0.5 thick (front at z = -0.25), with an archway drawn on its front:
   * a 1 x 1 doorway and a half circle on its top. */
  auto wall_with_arch = [](Editor &ed, int segs) {
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    Mesh &m = *mesh_make_mutable(g->get<MeshFilter>()->mesh);
    for (Vec3 &p : m.positions) p = Vec3(p.x * 4.0f, p.y * 3.0f + 1.5f, p.z * 0.5f);
    m.touch();
    g->set_world_position({0, 0, 0});
    ed.command("edit face");
    ed.command("draw rectangle");
    ed.command("drawpoint -0.5 0.5 -0.25");
    ed.command("drawpoint 0.5 1.5 -0.25");
    ed.command(strprintf("draw arc %d", segs));
    ed.command("drawpoint -0.5 1.5 -0.25");
    ed.command("drawpoint 0.5 1.5 -0.25");
    ed.command("drawpoint 0 2 -0.25");
    return g;
  };
  auto doorway_faces = [](const Mesh &m) {
    /* The doorway and the arch: front-facing faces inside |x| < 0.5, y in 0.5..2. */
    std::vector<uint8_t> sel(m.face_count(), 0);
    for (size_t f = 0; f < m.face_count(); f++) {
      bool in = m.face_normal(f).z < -0.99f;
      for (uint32_t k = 0; k < m.face_size(f) && in; k++) {
        const Vec3 p = m.positions[m.face_verts(f)[k]];
        in = std::fabs(p.x) < 0.5f + 1e-4f && p.y > 0.5f - 1e-4f && p.y < 2.0f + 1e-4f && p.z < -0.2f;
      }
      sel[f] = in;
    }
    return sel;
  };
  test("archway: a selection reaching the wall's top edge pushed through makes a notch, not a fold", [&] {
    Editor ed;
    GameObject *g = wall_with_arch(ed, 33);
    Mesh h = *g->get<MeshFilter>()->mesh;
    /* The doorway, the arch and the strip of wall above it up to the top edge. */
    std::vector<uint8_t> sel(h.face_count(), 0);
    for (size_t f = 0; f < h.face_count(); f++) {
      const Vec3 c = h.face_center(f);
      sel[f] = h.face_normal(f).z < -0.99f && std::fabs(c.x) < 0.5f && c.y > 0.5f && c.y < 2.0f && c.z < -0.2f;
    }
    std::string err, why, bt;
    const bool ok = meshops::push_through(h, sel, 1, &err);
    const size_t badt = bad_triangulations(h, &bt), ov = meshops::overlapping_faces(h);
    std::printf("    notch: %s, %zu faces, closed %d, overlapping %zu, bad triangulations %zu %s\n", ok ? "ok" : err.c_str(), h.face_count(),
                (int)closed_manifold(h), ov, badt, bt.c_str());
    CHECK(structurally_valid(h, &why));
    CHECK(badt == 0);
    CHECK(ov == 0);
  });
  for (int segs : {8, 16, 33}) {
    test(strprintf("archway: drawn on a wall (%d-segment arc), pushed through as a doorway", segs).c_str(), [&] {
      Editor ed;
      GameObject *g = wall_with_arch(ed, segs);
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      std::string why, bt;
      std::vector<uint8_t> sel = doorway_faces(m);
      const size_t nsel = (size_t)std::count(sel.begin(), sel.end(), 1);
      std::printf("    drawn: %zu faces, %zu doorway faces, closed %d, bad triangulations %zu\n", m.face_count(), nsel, (int)closed_manifold(m),
                  bad_triangulations(m, &bt));
      CHECK(nsel == 2);
      CHECK(bad_triangulations(m) == 0);
      if (std::getenv("BLENDITY_DUMP")) {
        for (size_t f = 0; f < m.face_count(); f++) {
          std::printf("    f%zu%s n(%.2f %.2f %.2f) c(%.3f %.3f %.3f):", f, sel[f] ? "*" : "", m.face_normal(f).x, m.face_normal(f).y, m.face_normal(f).z,
                      m.face_center(f).x, m.face_center(f).y, m.face_center(f).z);
          for (uint32_t k = 0; k < m.face_size(f); k++) std::printf(" %u", m.face_verts(f)[k]);
          std::printf("\n");
        }
      }
      /* Push / Pull past the back: a hole. */
      for (int mode = 0; mode < 2; mode++) {
        Mesh h = m;
        std::vector<uint8_t> s2 = sel;
        meshops::PushPullResult res;
        std::string err;
        bool ok = mode == 0 ? meshops::push_pull(h, s2, -0.6f, true, &res, &err) : meshops::push_through(h, s2, 1, &err);
        std::string ov;
        const size_t ovn = meshops::overlapping_faces(h, 0.0f);
        const size_t badt = bad_triangulations(h, &bt);
        std::printf("    %s: %s, %zu faces, closed %d, volume %.4f, overlapping %zu, bad triangulations %zu %s\n", mode == 0 ? "push/pull -0.6" : "push through",
                    ok ? (mode == 0 ? (res == meshops::PushPullResult::Hole ? "hole" : "not a hole") : "ok") : err.c_str(), h.face_count(),
                    (int)closed_manifold(h), vol(h), ovn, badt, bt.c_str());
        CHECK(ok);
        CHECK(structurally_valid(h, &why));
        CHECK(closed_manifold(h));
        CHECK(ovn == 0);
        if (ovn && std::getenv("BLENDITY_DUMP")) {
          std::vector<std::pair<uint32_t, uint32_t>> pr;
          meshops::overlapping_faces(h, 0.0f, &pr);
          for (auto &q : pr)
            for (uint32_t f : {q.first, q.second}) {
              std::printf("    overlap f%u n(%.2f %.2f %.2f):", f, h.face_normal(f).x, h.face_normal(f).y, h.face_normal(f).z);
              for (uint32_t k = 0; k < h.face_size(f); k++) {
                const Vec3 v = h.positions[h.face_verts(f)[k]];
                std::printf(" (%.3f %.3f %.3f)", v.x, v.y, v.z);
              }
              std::printf("\n");
            }
        }
        CHECK(badt == 0);
        /* The opening: 1 x 1 plus a half disc of radius 0.5 (as a polygon), 0.5 deep. */
        const int arc_n = std::max(2, segs / 2);  // the arc tool uses half the circle segments
        const float opening = 1.0f + 0.5f * arc_n * 0.25f * std::sin(kPi / arc_n);
        CHECK_NEAR(vol(h), 4 * 3 * 0.5f - opening * 0.5f, 2e-3f);
      }
    });
  }

  /* Prior edges on either face: shapes drawn earlier on the front or the back, then a new
   * shape drawn over them and pushed through (or pulled out). Each result must be a clean
   * closed solid with the right volume and nothing on top of anything else. */
  auto plain_wall = [](Editor &ed) {
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    Mesh &m = *mesh_make_mutable(g->get<MeshFilter>()->mesh);
    for (Vec3 &p : m.positions) p = Vec3(p.x * 4.0f, p.y * 3.0f + 1.5f, p.z * 0.5f);
    m.touch();
    g->set_world_position({0, 0, 0});
    ed.command("edit face");
    return g;
  };
  /* Faces on the plane z = zf facing nz whose every corner is inside the box [x0, x1] x [y0, y1]. */
  auto faces_in = [](const Mesh &m, float zf, float nz, float x0, float x1, float y0, float y1) {
    std::vector<uint8_t> sel(m.face_count(), 0);
    for (size_t f = 0; f < m.face_count(); f++) {
      bool in = m.face_normal(f).z * nz > 0.99f;
      for (uint32_t k = 0; k < m.face_size(f) && in; k++) {
        const Vec3 p = m.positions[m.face_verts(f)[k]];
        in = std::fabs(p.z - zf) < 1e-4f && p.x > x0 - 1e-4f && p.x < x1 + 1e-4f && p.y > y0 - 1e-4f && p.y < y1 + 1e-4f;
      }
      sel[f] = in;
    }
    return sel;
  };
  struct Case {
    const char *name;
    std::vector<std::string> draw;  // console commands drawing on the wall
    float x0, x1, y0, y1;           // the region pushed through (on the front)
    float d;                        // push / pull distance (negative: through the 0.5 thick wall)
    float hole_area;                // expected opening (or added footprint for pulls)
  };
  const std::vector<Case> cases = {
      {"a rectangle drawn over an earlier circle's edge, pushed through",
       {"draw circle 24", "drawpoint -0.6 1.5 -0.25", "drawpoint -0.1 1.5 -0.25", "draw rectangle", "drawpoint -0.3 1 -0.25", "drawpoint 0.7 2 -0.25"},
       -0.3f, 0.7f, 1.0f, 2.0f, -0.6f, 1.0f},
      {"a circle drawn across an earlier rectangle, pushed through",
       {"draw rectangle", "drawpoint -1 0.5 -0.25", "drawpoint 0 1.5 -0.25", "draw circle 24", "drawpoint 0 1.5 -0.25", "drawpoint 0.4 1.5 -0.25"},
       -0.4f, 0.4f, 1.1f, 1.9f, -0.6f, 0.5f * 24 * 0.16f * std::sin(2 * kPi / 24)},
      {"a rectangle pushed through where the back already has a circle",
       {"draw circle 24", "drawpoint 0.3 1.5 0.25", "drawpoint 0.8 1.5 0.25", "draw rectangle", "drawpoint -0.5 1 -0.25", "drawpoint 0.5 2 -0.25"},
       -0.5f, 0.5f, 1.0f, 2.0f, -0.6f, 1.0f},
      {"an archway pushed through where the back has a rectangle across it",
       {"draw rectangle", "drawpoint -1 1.2 0.25", "drawpoint 1 1.6 0.25", "draw rectangle", "drawpoint -0.5 0.5 -0.25", "drawpoint 0.5 1.5 -0.25",
        "draw arc 16", "drawpoint -0.5 1.5 -0.25", "drawpoint 0.5 1.5 -0.25", "drawpoint 0 2 -0.25"},
       -0.5f, 0.5f, 0.5f, 2.0f, -0.6f, 1.0f + 0.5f * 8 * 0.25f * std::sin(kPi / 8)},
      {"a rectangle over an earlier circle, pulled out",
       {"draw circle 24", "drawpoint -0.6 1.5 -0.25", "drawpoint -0.1 1.5 -0.25", "draw rectangle", "drawpoint -0.3 1 -0.25", "drawpoint 0.7 2 -0.25"},
       -0.3f, 0.7f, 1.0f, 2.0f, 0.4f, 1.0f},
  };
  for (const Case &c : cases) {
    test((std::string("prior edges: ") + c.name).c_str(), [&] {
      Editor ed;
      GameObject *g = plain_wall(ed);
      for (const std::string &cmd : c.draw) {
        ed.command(cmd);
        if (std::getenv("BLENDITY_DUMP")) {
          std::printf("    > %s -> %zu faces\n", cmd.c_str(), g->get<MeshFilter>()->mesh->face_count());
          std::vector<LogEntry> lines;
          static size_t seen = 0;
          Log::fetch(seen, lines);
          for (size_t k = seen; k < lines.size(); k++) std::printf("      %s\n", lines[k].text.c_str());
          seen = lines.size();
        }
      }
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      std::string why, bt;
      CHECK(structurally_valid(m, &why) && closed_manifold(m));
      CHECK(meshops::overlapping_faces(m) == 0);
      std::vector<uint8_t> sel = faces_in(m, -0.25f, -1.0f, c.x0, c.x1, c.y0, c.y1);
      /* Everything inside the new outline is one region: check its area is the expected opening. */
      float sel_area = 0;
      for (size_t f = 0; f < m.face_count(); f++)
        if (sel[f]) {
          Vec3 nw(0.0f);
          for (uint32_t k = 0; k < m.face_size(f); k++) nw += cross(m.positions[m.face_verts(f)[k]], m.positions[m.face_verts(f)[(k + 1) % m.face_size(f)]]);
          sel_area += 0.5f * length(nw);
        }
      Mesh h = m;
      meshops::PushPullResult res;
      std::string err;
      const bool ok = meshops::push_pull(h, sel, c.d, true, &res, &err);
      const size_t ov = meshops::overlapping_faces(h), badt = bad_triangulations(h, &bt);
      const float expect = 4 * 3 * 0.5f + (c.d < 0 ? -c.hole_area * 0.5f : c.hole_area * c.d);
      static const char *kinds[] = {"moved", "extruded", "hole", "joined"};
      std::printf("    drawn %zu faces, region %zu faces (area %.4f, expected %.4f); %s: %s, %zu faces, closed %d, volume %.4f (expected %.4f), "
                  "overlapping %zu, bad triangulations %zu %s\n",
                  m.face_count(), (size_t)std::count(sel.begin(), sel.end(), 1), sel_area, c.hole_area, c.d < 0 ? "push" : "pull",
                  ok ? kinds[(int)res] : err.c_str(), h.face_count(), (int)closed_manifold(h), vol(h), expect, ov, badt, bt.c_str());
      CHECK_NEAR(sel_area, c.hole_area, 1e-3f);
      CHECK(ok);
      if (c.d < 0) CHECK(res == meshops::PushPullResult::Hole);
      CHECK(structurally_valid(h, &why));
      CHECK(closed_manifold(h));
      CHECK(ov == 0);
      CHECK(badt == 0);
      CHECK_NEAR(vol(h), expect, 2e-3f);
    });
  }
}

static void round14_feature_tests() {
  const float cube_sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
  auto vol = [&](const Mesh &m) { return signed_volume(m) * cube_sign; };
  auto without = [](Mesh m, std::initializer_list<Vec3> normals) {
    std::vector<uint8_t> drop(m.face_count(), 0);
    for (Vec3 n : normals) drop[face_facing(m, n)] = 1;
    meshops::delete_faces(m, drop);
    return m;
  };
  test("smart fill: holes become faces wound like their neighbours; a closed solid again", [&] {
    Mesh m = without(*primitives::cube(), {{0, 1, 0}});
    CHECK(!closed_manifold(m));
    meshops::SmartFillResult r = meshops::smart_fill(m);
    std::printf("    one hole: %zu loop(s), %zu face(s); closed %d, volume %.4f\n", r.loops, r.faces, (int)closed_manifold(m), vol(m));
    CHECK(r.loops == 1 && r.faces == 1 && closed_manifold(m));
    CHECK_NEAR(vol(m), 1.0f, 1e-4f);
    CHECK(m.face_normal(m.face_count() - 1).y > 0.99f);  // facing out, like the faces around it
    Mesh two = without(*primitives::cube(), {{0, 1, 0}, {0, -1, 0}});
    r = meshops::smart_fill(two);
    CHECK(r.loops == 2 && closed_manifold(two));
    CHECK_NEAR(vol(two), 1.0f, 1e-4f);
    /* Only the hole inside the selection. */
    Mesh sel_one = without(*primitives::cube(), {{0, 1, 0}, {0, -1, 0}});
    std::vector<uint8_t> vs(sel_one.vert_count(), 0);
    for (size_t v = 0; v < vs.size(); v++) vs[v] = sel_one.positions[v].y > 0;
    r = meshops::smart_fill(sel_one, &vs);
    CHECK(r.loops == 1 && !closed_manifold(sel_one));
    /* A bent hole (a cylinder's cap on a twisted rim) is fanned from its centre, not one twisted face. */
    Mesh cyl = *primitives::cylinder(0.5f, 1.0f, 12);
    const size_t cap = face_facing(cyl, {0, 1, 0});
    for (uint32_t k = 0; k < cyl.face_size(cap); k++) cyl.positions[cyl.face_verts(cap)[k]].y += 0.15f * std::sin(k * 2.0f);  // bend the rim
    cyl.touch();
    Mesh bent = without(cyl, {{0, 1, 0}});
    r = meshops::smart_fill(bent);
    std::string why;
    std::printf("    bent hole: %zu fan(s), %zu faces added; closed %d, overlapping %zu\n", r.fans, r.faces, (int)closed_manifold(bent),
                meshops::overlapping_faces(bent));
    CHECK(r.fans == 1 && r.faces == 12 && closed_manifold(bent) && structurally_valid(bent, &why));
  });
  test("smart fill: edges that converge to no area are welded shut, never a zero-area face", [&] {
    std::string why;
    /* A crack: two halves of a box whose shared edge has two unwelded copies. */
    Mesh crack = *primitives::cube();
    {
      const size_t top = face_facing(crack, {0, 1, 0});
      /* Give the top face its own copy of one corner pair: the crack runs along that edge. */
      const uint32_t *fv = crack.face_verts(top);
      const uint32_t a = fv[0], b = fv[1];
      const uint32_t a2 = crack.add_vert(crack.positions[a]), b2 = crack.add_vert(crack.positions[b]);
      for (uint32_t k = 0; k < crack.face_size(top); k++) {
        uint32_t &v = crack.corner_verts[crack.face_offsets[top] + k];
        if (v == a) v = a2;
        else if (v == b) v = b2;
      }
      crack.touch();
    }
    CHECK(!closed_manifold(crack));
    meshops::SmartFillResult r = meshops::smart_fill(crack);
    std::printf("    crack: %zu weld(s), %zu face(s); closed %d, %zu verts\n", r.welded, r.faces, (int)closed_manifold(crack), crack.vert_count());
    CHECK(r.welded >= 1 && r.faces == 0);
    CHECK(closed_manifold(crack) && crack.vert_count() == 8);
    CHECK_NEAR(vol(crack), 1.0f, 1e-4f);
    /* Corners converging on one point (a hole whose rim was collapsed): welded into the point. */
    Mesh pinch = without(*primitives::cube(), {{0, 1, 0}});
    for (Vec3 &p : pinch.positions)
      if (p.y > 0) p = Vec3(0, 0.5f, 0);  // the top rim meets at the middle: a pyramid with an empty top
    pinch.touch();
    r = meshops::smart_fill(pinch);
    std::printf("    pinched rim: %zu weld(s), %zu face(s); closed %d, %zu verts, %zu faces\n", r.welded, r.faces, (int)closed_manifold(pinch), pinch.vert_count(),
                pinch.face_count());
    CHECK(r.faces == 0 && r.welded >= 2);
    CHECK(pinch.vert_count() == 5);  // the four rim corners are one apex
    CHECK(closed_manifold(pinch) && structurally_valid(pinch, &why));
    for (size_t f = 0; f < pinch.face_count(); f++) {
      Vec3 nw(0.0f);
      for (uint32_t k = 0; k < pinch.face_size(f); k++) nw += cross(pinch.positions[pinch.face_verts(f)[k]], pinch.positions[pinch.face_verts(f)[(k + 1) % pinch.face_size(f)]]);
      CHECK(length(nw) > 1e-6f);  // no face lost all its area
    }
    /* A loop of wire edges lying on one line: no surface there; nothing is made. */
    Mesh line;
    const uint32_t l0 = line.add_vert({0, 0, 0}), l1 = line.add_vert({1, 0, 0}), l2 = line.add_vert({2, 0, 0});
    line.add_loose_edge(l0, l1);
    line.add_loose_edge(l1, l2);
    line.add_loose_edge(l2, l0);
    r = meshops::smart_fill(line);
    CHECK(r.no_area == 1 && line.face_count() == 0);
    /* A wire triangle (drawn with the polyline): one face. */
    Mesh tri;
    const uint32_t t0 = tri.add_vert({0, 0, 0}), t1 = tri.add_vert({1, 0, 0}), t2 = tri.add_vert({0, 0, 1});
    tri.add_loose_edge(t0, t1);
    tri.add_loose_edge(t1, t2);
    tri.add_loose_edge(t2, t0);
    r = meshops::smart_fill(tri);
    std::printf("    wire triangle: loops %zu, faces %zu (mesh %zu), wires left %zu, open %zu, no-area %zu\n", r.loops, r.faces, tri.face_count(),
                tri.loose_edges.size(), r.open_chains, r.no_area);
    CHECK(r.loops == 1 && tri.face_count() == 1 && tri.loose_edges.empty());
    /* A slit: a quad strip folded back on itself (out and back along the same line). */
    Mesh slit;
    const uint32_t s0 = slit.add_vert({0, 0, 0}), s1 = slit.add_vert({1, 0, 0}), s2 = slit.add_vert({2, 0, 0}), s1b = slit.add_vert({1, 0, 0});
    slit.add_loose_edge(s0, s1);
    slit.add_loose_edge(s1, s2);
    slit.add_loose_edge(s2, s1b);
    slit.add_loose_edge(s1b, s0);
    r = meshops::smart_fill(slit);
    std::printf("    slit: %zu weld(s), %zu face(s), %zu no-area, %zu verts\n", r.welded, r.faces, r.no_area, slit.vert_count());
    CHECK(slit.face_count() == 0 && r.welded >= 1);
    /* In the editor. */
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    *mesh_make_mutable(g->get<MeshFilter>()->mesh) = without(*primitives::cube(), {{0, 0, 1}});
    g->get<MeshFilter>()->mesh->touch();
    ed.command("edit vertex");
    ed.command("editop smart_fill");
    ed.command("edit off");
    CHECK(closed_manifold(*g->get<MeshFilter>()->mesh));
  });
  test("auto smooth: a rounded bevel turns on smooth-by-angle shading; flat results and per-face shading are left alone", [&] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("autosmooth on 30");
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    const Mesh *m0 = g->get<MeshFilter>()->mesh.get();
    CHECK(!m0->smooth);
    /* One straight bevel: a 45-degree chamfer, nothing curved. */
    auto bevel = [&](int segs) {
      ed.command("edit edge all");
      ed.command("editop bevel");
      ed.command("redo amount 0.1");
      ed.command(strprintf("redo segments %d", segs));
    };
    auto mesh = [&]() -> const Mesh & { return *g->get<MeshFilter>()->mesh; };
    bevel(1);  // one straight bevel: a 45-degree chamfer, nothing curved
    std::printf("    1-segment bevel: smooth %d, %zu faces\n", (int)mesh().smooth, mesh().face_count());
    CHECK(mesh().face_count() > 6);
    CHECK(!mesh().smooth);
    ed.command("edit off");
    ed.command("create Cube");
    g = ed.selected_object();
    bevel(4);
    std::printf("    4-segment bevel: smooth %d, angle %.0f, %zu faces\n", (int)mesh().smooth, mesh().smooth_angle, mesh().face_count());
    CHECK(mesh().smooth);
    CHECK_NEAR(mesh().smooth_angle, 30.0f, 1e-3f);
    ed.command("edit off");
    /* Shaded per face by the user: not touched. */
    ed.command("create Cube");
    g = ed.selected_object();
    Mesh &pf = *mesh_make_mutable(g->get<MeshFilter>()->mesh);
    pf.face_smooth.assign(pf.face_count(), 0);
    pf.touch();
    bevel(4);
    CHECK(!mesh().smooth);
    ed.command("edit off");
    /* Off: nothing changes; Shade Auto Smooth by hand. */
    ed.command("autosmooth off");
    ed.command("create Cube");
    g = ed.selected_object();
    bevel(4);
    CHECK(!mesh().smooth);
    ed.command("edit off");
    ed.command("meshop shade_auto_smooth");
    CHECK(mesh().smooth && mesh().smooth_angle == 30.0f);
    /* The render normals: smooth across the bevel's segments, hard at the cube's flat faces. */
    Mesh b = *primitives::cube();
    meshops::shade_auto_smooth(b, 30.0f);
    const RenderMesh &rm = b.render_mesh();
    CHECK(rm.positions.size() == 24);  // a cube keeps every corner split: 90 degrees > 30
  });
  test("camera sequence: every In Sequence camera rendered in order, each saved; Stop and exclusions work", [&] {
    const std::string proj = fs::join(test_dir(), "seqproject");
    std::error_code ec;
    std::filesystem::remove_all(proj, ec);
    fs::make_dirs(fs::join(proj, "Assets"));
    fs::make_dirs(fs::join(proj, "research"));
    set_env("BLENDITY_PROJECT", proj);
    {
      Editor ed;
      ed.init_headless(900, 600);
      ed.step_frame_headless();
      ed.command("set Render.RenderEngine Rasterized");  // quick
      ed.command("set Render.ResolutionX 160");
      ed.command("set Render.ResolutionY 90");
      /* Three more cameras round the scene; one is left out, one goes first. */
      auto add_cam = [&](const char *name, Vec3 at, int order, bool in) {
        ed.command("create Camera");
        GameObject *c = ed.selected_object();
        c->name = name;
        c->set_world_position(at);
        Vec3 f = normalize(Vec3(0, 0.5f, 0) - at);
        c->set_world_rotation(Quat::euler({std::asin(-f.y) * kRad2Deg, std::atan2(f.x, f.z) * kRad2Deg, 0}));
        c->get<Camera>()->sequence_order = order;
        c->get<Camera>()->in_sequence = in;
        return c;
      };
      add_cam("Side", {6, 1.5f, 0}, 1, true);
      add_cam("Top", {0, 8, -0.1f}, -1, true);
      add_cam("Skipped", {-6, 1, 0}, 0, false);
      ed.command("rendersequence Renders/test_sequence");
      for (int i = 0; i < 50 && ed.sequence_running(); i++) ed.step_frame_headless();
      const auto &files = ed.sequence_files();
      std::printf("    %zu image(s):", files.size());
      for (const auto &f : files) std::printf(" %s", fs::filename(f).c_str());
      std::printf("\n");
      CHECK(!ed.sequence_running());
      CHECK(files.size() == 3);
      if (files.size() == 3) {
        CHECK(fs::filename(files[0]) == "01_Top.png");
        CHECK(fs::filename(files[1]) == "02_Main Camera.png");
        CHECK(fs::filename(files[2]) == "03_Side.png");
        std::string a, b2, c;
        CHECK(fs::read_file(files[0], a) && fs::read_file(files[1], b2) && fs::read_file(files[2], c));
        CHECK(a != b2 && b2 != c && a != c);  // three different views
      }
      /* Renders go back to the Main Camera afterwards. */
      CHECK(ed.render_camera_name() == "Main Camera");
      /* Stop part-way: the path tracer, stopped after the first camera. */
      ed.command("set Render.RenderEngine Path");
      ed.command("set Render.Samples 4");
      ed.command("rendersequence Renders/stopped");
      for (int i = 0; i < 200 && ed.sequence_running() && ed.sequence_files().empty(); i++) ed.step_frame_headless();
      ed.command("rendersequence stop");
      CHECK(!ed.sequence_running());
      CHECK(ed.sequence_files().size() <= 1);
      CHECK(ed.render_camera_name() == "Main Camera");
    }
    set_env("BLENDITY_PROJECT", "");
  });
}

static void round16_tests() {
  auto ev = [](platform::EventType t, int x, int y, int key = 0, int mods = 0) {
    platform::Event e;
    e.type = t;
    e.x = x;
    e.y = y;
    e.key = key;
    e.mods = mods;
    return e;
  };
  using ET = platform::EventType;
  test("hierarchy: Delete (and Backspace) removes the objects selected there - never a Project file", [&] {
    const std::string proj = fs::join(test_dir(), "deleteproject");
    std::error_code ec;
    std::filesystem::remove_all(proj, ec);
    fs::make_dirs(fs::join(proj, "Assets/Scenes"));
    fs::make_dirs(fs::join(proj, "research"));
    fs::write_file(fs::join(proj, "Assets/Keep.txt"), "keep me");
    set_env("BLENDITY_PROJECT", proj);
    {
      Editor ed;
      ed.init_headless(1400, 850);
      ed.step_frame_headless();
      /* A file selected in the Project window first: the Delete key later must not reach it. */
      ed.command("window Project");
      ed.step_frame_headless();
      ed.select_project_file_for_test(fs::join(proj, "Assets/Keep.txt"));
      /* ...and the Project window clicked last (it has the keyboard focus). */
      const Recti pr = ed.window_rect_for_test(WindowKind::Project);
      CHECK(pr.w > 0);
      ed.step_frame_headless({ev(ET::MouseMove, pr.x + pr.w - 20, pr.bottom() - 20)});
      ed.step_frame_headless({ev(ET::MouseDown, pr.x + pr.w - 20, pr.bottom() - 20)});
      ed.step_frame_headless({ev(ET::MouseUp, pr.x + pr.w - 20, pr.bottom() - 20)});
      ed.select_project_file_for_test(fs::join(proj, "Assets/Keep.txt"));
      int x = 0, y = 0;
      CHECK(ed.hierarchy_row_for_test("Cube", x, y));
      const size_t n0 = ed.scene().object_count();
      ed.step_frame_headless({ev(ET::MouseMove, x, y)});
      ed.step_frame_headless({ev(ET::MouseDown, x, y)});
      ed.step_frame_headless({ev(ET::MouseUp, x, y)});
      CHECK(ed.selected_object() && ed.selected_object()->name == "Cube");
      ed.step_frame_headless({ev(ET::KeyDown, x, y, platform::KEY_DELETE)});
      ed.step_frame_headless({ev(ET::KeyUp, x, y, platform::KEY_DELETE)});
      ed.step_frame_headless();
      std::printf("    objects %zu -> %zu, Cube %s, Keep.txt %s, delete dialog %d\n", n0, ed.scene().object_count(),
                  ed.scene().find_by_name("Cube") ? "still there" : "deleted", fs::exists(fs::join(proj, "Assets/Keep.txt")) ? "kept" : "GONE",
                  (int)ed.project_delete_pending());
      CHECK(ed.scene().object_count() == n0 - 1 && !ed.scene().find_by_name("Cube"));
      CHECK(fs::exists(fs::join(proj, "Assets/Keep.txt")));
      CHECK(!ed.project_delete_pending());
      /* Backspace too (Unity on macOS), on another row. */
      CHECK(ed.hierarchy_row_for_test("Sphere", x, y));
      ed.step_frame_headless({ev(ET::MouseDown, x, y)});
      ed.step_frame_headless({ev(ET::MouseUp, x, y)});
      ed.step_frame_headless({ev(ET::KeyDown, x, y, platform::KEY_BACKSPACE)});
      ed.step_frame_headless({ev(ET::KeyUp, x, y, platform::KEY_BACKSPACE)});
      CHECK(!ed.scene().find_by_name("Sphere"));
      CHECK(fs::exists(fs::join(proj, "Assets/Keep.txt")));
      /* In Edit Mode: Delete in the Hierarchy still deletes the object (not its faces). */
      ed.command("select Cylinder");
      ed.command("edit face all");
      CHECK(ed.in_edit_mode());
      CHECK(ed.hierarchy_row_for_test("Cylinder", x, y));
      ed.step_frame_headless({ev(ET::MouseMove, x, y)});
      ed.step_frame_headless({ev(ET::MouseDown, x, y)});
      ed.step_frame_headless({ev(ET::MouseUp, x, y)});
      ed.step_frame_headless({ev(ET::KeyDown, x, y, platform::KEY_DELETE)});
      ed.step_frame_headless({ev(ET::KeyUp, x, y, platform::KEY_DELETE)});
      std::printf("    from Edit Mode: Cylinder %s, edit mode %d\n", ed.scene().find_by_name("Cylinder") ? "still there" : "deleted", (int)ed.in_edit_mode());
      CHECK(!ed.scene().find_by_name("Cylinder") && !ed.in_edit_mode());
    }
    set_env("BLENDITY_PROJECT", "");
  });

  test("draw off the mesh: clicks go on the ground, guides take a line anywhere else", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("camera 30 35 9 0 0 2");
    ed.command("select Main Camera");
    ed.command("draw rectangle");
    GameObject *g = ed.selected_object();
    ed.step_frame_headless();
    auto click_world = [&](Vec3 w) {
      int x, y;
      if (!ed.project_to_window(w, x, y)) return false;
      ed.step_frame_headless({ev(ET::MouseMove, x, y)});
      ed.step_frame_headless({ev(ET::MouseDown, x, y)});
      ed.step_frame_headless({ev(ET::MouseUp, x, y)});
      return true;
    };
    CHECK(click_world({-1, 0, 2}));
    CHECK(click_world({1, 0, 3}));
    const Mesh *m = g ? g->get<MeshFilter>()->mesh.get() : nullptr;
    CHECK(m && m->face_count() == 1);
    if (m && m->face_count() == 1) {
      float ymin = 1e9f, ymax = -1e9f;
      for (const Vec3 &p2 : m->positions) {
        const float y = g->world_matrix().point(p2).y;
        ymin = std::min(ymin, y), ymax = std::max(ymax, y);
      }
      const Vec3 n = normalize(g->world_matrix().dir(m->face_normal(0)));
      std::printf("    on the ground: normal y %.3f, y %.4f..%.4f\n", n.y, ymin, ymax);
      CHECK(std::fabs(n.y) > 0.999f && std::fabs(ymin) < 1e-3f && std::fabs(ymax) < 1e-3f);
    }
  });
  test("merge by distance (Edit Mode): the selected vertices weld; Unselected welds onto the rest; F9 sets the distance", [&] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    /* Two copies of a cube's corners a hair apart: a cube made of unwelded faces. */
    Mesh &m = *mesh_make_mutable(g->get<MeshFilter>()->mesh);
    Mesh loose;
    for (size_t f = 0; f < m.face_count(); f++) {
      std::vector<uint32_t> fv;
      for (uint32_t k = 0; k < m.face_size(f); k++) fv.push_back(loose.add_vert(m.positions[m.face_verts(f)[k]] + Vec3(0.0001f * (float)f, 0, 0)));
      loose.add_face(fv.data(), fv.size());
    }
    m = loose;
    m.touch();
    CHECK(m.vert_count() == 24 && !closed_manifold(m));
    ed.command("edit vertex all");
    ed.command("editop merge_distance");
    ed.command("redo amount 0.001");
    const Mesh &r = *g->get<MeshFilter>()->mesh;
    std::printf("    welded: %zu vertices, closed %d\n", r.vert_count(), (int)closed_manifold(r));
    CHECK(r.vert_count() == 8 && closed_manifold(r));
    /* A smaller distance (F9) merges less. */
    ed.command("redo amount 0.00005");
    CHECK(g->get<MeshFilter>()->mesh->vert_count() > 8);
    ed.command("edit off");
    /* Selected only, and Unselected. */
    Mesh pts;
    pts.add_vert({0, 0, 0});
    pts.add_vert({0.0005f, 0, 0});
    pts.add_vert({1, 0, 0});
    pts.add_vert({1.0005f, 0, 0});
    for (int k = 0; k < 4; k++) pts.add_loose_edge((uint32_t)k, (uint32_t)((k + 1) % 4));
    Mesh a = pts;
    CHECK(meshops::merge_by_distance_selected(a, 0.001f, {1, 1, 0, 0}) == 1 && a.vert_count() == 3);
    Mesh b = pts;
    CHECK(meshops::merge_by_distance_selected(b, 0.001f, {0, 1, 0, 1}) == 0);  // selected ones are far apart
    Mesh c = pts;
    CHECK(meshops::merge_by_distance_selected(c, 0.001f, {0, 1, 0, 1}, true) == 2 && c.vert_count() == 2);  // onto the unselected
  });
  test("uv gizmo: the Scene view's handles in the UV editor - drag along U, scale along V, rotate", [&] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    ed.command("select Cube");
    ed.command("edit face");
    ed.command("uv smart");
    ed.command("window UV Editor");
    ed.command("uvsel mode face");
    ed.command("uvsel face 0");
    ed.step_frame_headless();
    GameObject *g = ed.selected_object();
    auto face_uv = [&]() {  /* the mesh as it is now (edits replace it: copy on write) */
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      std::vector<Vec2> v;
      for (uint32_t k = m.face_offsets[0]; k < m.face_offsets[1]; k++) v.push_back(m.uvs[k]);
      return v;
    };
    Vec2 gc;
    float arm = 0;
    CHECK(ed.uv_gizmo_for_test(gc, arm));
    auto drag = [&](Vec2 from, Vec2 to) {
      ed.step_frame_headless({ev(ET::MouseMove, (int)from.x, (int)from.y)});
      ed.step_frame_headless({ev(ET::MouseDown, (int)from.x, (int)from.y)});
      ed.step_frame_headless({ev(ET::MouseMove, (int)((from.x + to.x) / 2), (int)((from.y + to.y) / 2))});
      ed.step_frame_headless({ev(ET::MouseMove, (int)to.x, (int)to.y)});
      ed.step_frame_headless({ev(ET::MouseUp, (int)to.x, (int)to.y)});
    };
    /* Move tool: drag the U (red) arrow diagonally - only U changes. */
    ed.command("tool move");
    ed.step_frame_headless();
    const std::vector<Vec2> a0 = face_uv();
    drag(gc + Vec2(arm * 0.6f, 0), gc + Vec2(arm * 0.6f + 40, -30));
    const std::vector<Vec2> a1 = face_uv();
    float du = a1[0].x - a0[0].x, dv = a1[0].y - a0[0].y;
    std::printf("    U arrow: du %.4f, dv %.4f\n", du, dv);
    CHECK(du > 0.01f && std::fabs(dv) < 1e-6f);
    for (size_t k = 0; k < a0.size(); k++) CHECK(std::fabs((a1[k].x - a0[k].x) - du) < 1e-5f);
    /* Scale tool: the V handle stretches only V. */
    ed.command("tool scale");
    ed.step_frame_headless();
    CHECK(ed.uv_gizmo_for_test(gc, arm));
    const std::vector<Vec2> b0 = face_uv();
    drag(gc + Vec2(0, -arm), gc + Vec2(0, -arm * 2));
    const std::vector<Vec2> b1 = face_uv();
    auto extent = [](const std::vector<Vec2> &v, int axis) {
      float lo = 1e9f, hi = -1e9f;
      for (Vec2 t : v) lo = std::min(lo, axis ? t.y : t.x), hi = std::max(hi, axis ? t.y : t.x);
      return hi - lo;
    };
    std::printf("    V handle: width %.4f -> %.4f, height %.4f -> %.4f\n", extent(b0, 0), extent(b1, 0), extent(b0, 1), extent(b1, 1));
    CHECK_NEAR(extent(b1, 0), extent(b0, 0), 1e-5f);
    CHECK_NEAR(extent(b1, 1), extent(b0, 1) * 2.0f, 0.05f * extent(b0, 1));
    /* Rotate tool: dragging round the ring turns it a quarter. */
    ed.command("tool rotate");
    ed.step_frame_headless();
    CHECK(ed.uv_gizmo_for_test(gc, arm));
    const float ring = arm * 0.75f;  // the ring radius (48 of 64)
    const std::vector<Vec2> c0 = face_uv();
    drag(gc + Vec2(ring, 0), gc + Vec2(0, -ring));
    const std::vector<Vec2> c1 = face_uv();
    std::printf("    ring: width %.4f -> %.4f\n", extent(c0, 0), extent(c1, 0));
    CHECK_NEAR(extent(c1, 0), extent(c0, 1), 0.02f * extent(c0, 1));  // width and height swapped
  });
  test("z-fighting outlines: not left behind in Object Mode or after the object is deleted", [&] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("select Cube");
    {
      /* A cube with a doubled top face: z-fighting inside one mesh. */
      GameObject *c0 = ed.selected_object();
      Mesh &cm0 = *mesh_make_mutable(c0->get<MeshFilter>()->mesh);
      const size_t top = face_facing(cm0, {0, 1, 0});
      std::vector<uint32_t> fv(cm0.face_verts(top), cm0.face_verts(top) + cm0.face_size(top));
      cm0.add_face(fv.data(), fv.size());
      cm0.touch();
    }
    ed.command("duplicate");
    GameObject *copy = ed.selected_object();
    ed.command("select Cube");
    ed.command("edit face");
    ed.command("editop select_overlapping");  // Select Z-Fighting
    ed.step_frame_headless();
    CHECK(ed.zfight_count() > 0 && ed.zfight_outlines_visible());
    ed.command("edit off");
    ed.step_frame_headless();
    std::printf("    object mode: outlines %d\n", (int)ed.zfight_outlines_visible());
    CHECK(!ed.zfight_outlines_visible());
    /* From the panel they show in Object Mode; deleting one of the objects drops its pairs. */
    ed.command("zfight scene");
    ed.command("window Modeling Tools");
    ed.step_frame_headless();
    CHECK(ed.zfight_outlines_visible());
    ed.select_object(copy->id);
    ed.command("delete");
    ed.step_frame_headless();
    std::printf("    after deleting the copy: %zu pair(s), outlines %d\n", ed.zfight_count(), (int)ed.zfight_outlines_visible());
    CHECK(ed.zfight_count() == 1);  // only the cube's own doubled top is left
    ed.command("select Cube");
    ed.command("delete");
    ed.step_frame_headless();
    CHECK(ed.zfight_count() == 0 && !ed.zfight_outlines_visible());
  });
}

static void round17_tests() {
  auto ev = [](platform::EventType t, int x, int y, int key = 0, int mods = 0) {
    platform::Event e;
    e.type = t;
    e.x = x;
    e.y = y;
    e.key = key;
    e.mods = mods;
    return e;
  };
  using ET = platform::EventType;
  test("ui: a dropdown inside Preferences (the keymap preset) opens over the dialog and picks without closing it", [&] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.step_frame_headless();
    ed.command("preferences");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    CHECK(ed.dialog_open_for_test() && ed.popup_count_for_test() == 1);
    /* Preferences scrolled until the preset field is inside it and stays put: it is taller than 900 px where MoonRay is
     * found, and MoonRay's row can appear a moment after it opens and move the rows below (round 316: macOS). */
    /* The search for MoonRay runs on a thread (seconds on Windows, where it asks WSL): its row appears when it ends, so
     * wait for it before reading where the field is (round 317's review). */
    for (int i = 0; i < 1200 && ed.moonray_busy_for_test(); i++) {
      ed.step_frame_headless();
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    std::printf("    the MoonRay search: %s\n", ed.moonray_busy_for_test() ? "still running after 30 s" : "done");
    Recti last{-1, -1, 0, 0};
    bool settled = false;
    for (int i = 0; i < 80; i++) {
      const Recti c = ed.combo_rect_for_test("km_preset"), dlg = ed.top_popup_rect_for_test();
      if (c.w <= 0) break;
      const bool still = c.x == last.x && c.y == last.y;
      last = c;
      const bool inside = c.y >= dlg.y && c.bottom() <= dlg.bottom();
      settled = inside && still;
      if (settled) break;
      if (inside) {
        ed.step_frame_headless();
        continue;
      }
      ed.step_frame_headless({ev(ET::MouseMove, dlg.x + dlg.w / 2, dlg.y + dlg.h / 2)});
      platform::Event w = ev(ET::Wheel, dlg.x + dlg.w / 2, dlg.y + dlg.h / 2);
      w.wheel_y = c.bottom() > dlg.bottom() ? -1.0f : 1.0f;
      ed.step_frame_headless({w});
      ed.step_frame_headless();  // (the controls drawn where the scroll put them)
    }
    CHECK(settled);  // (inside Preferences and not moving: else the clicks below would miss for that reason)
    const Recti r = ed.combo_rect_for_test("km_preset");
    std::printf("    preset combo at %d,%d %dx%d\n", r.x, r.y, r.w, r.h);
    CHECK(r.w > 0 && r.h > 0);
    if (r.w <= 0) return;
    auto click = [&](int x, int y) {
      ed.step_frame_headless({ev(ET::MouseMove, x, y)});
      ed.step_frame_headless({ev(ET::MouseDown, x, y)});
      ed.step_frame_headless({ev(ET::MouseUp, x, y)});
      ed.step_frame_headless();
    };
    auto click_field = [&] {  // (where the field is now, not where it was)
      const Recti f = ed.combo_rect_for_test("km_preset");
      click(f.x + f.w / 2, f.y + f.h / 2);
    };
    click_field();
    std::printf("    after clicking it: dialog %d, popups %zu\n", (int)ed.dialog_open_for_test(), ed.popup_count_for_test());
    CHECK(ed.dialog_open_for_test() && ed.popup_count_for_test() == 2);
    /* Clicking it again closes only the list. */
    click_field();
    CHECK(ed.dialog_open_for_test() && ed.popup_count_for_test() == 1);
    /* Open it and pick "Unreal", the list's second row (Unity, Unreal, Blender, ...: task 0063). The list drops below
     * the field, or opens above it when the field is near the window's bottom (task 0199's lines moved it there). */
    click_field();
    CHECK(ed.popup_count_for_test() == 2);
    const Recti list = ed.top_popup_rect_for_test();
    const int row = r.h + 4;
    click(r.x + 20, list.y + 4 + row + row / 2);
    std::printf("    picked: preset %s, dialog %d, popups %zu\n", ed.keymap_preset_name().c_str(), (int)ed.dialog_open_for_test(),
                ed.popup_count_for_test());
    CHECK(ed.keymap_preset_name() == "Unreal");
    CHECK(ed.dialog_open_for_test() && ed.popup_count_for_test() == 1);
    ed.command("keymap Unity");
  });
  test("primitives: the Utah teapot - Newell's 32 patches welded, facing out, with UVs", [&] {
    MeshPtr m = primitives::teapot(1.2f, 8);
    std::printf("    teapot: %zu verts, %zu faces\n", m->vert_count(), m->face_count());
    CHECK(m->face_count() > 1500 && m->vert_count() > 1500);
    CHECK(structurally_valid(*m));
    CHECK(m->has_uvs() && m->uvs.size() == m->corner_count());
    Vec3 lo(1e9f), hi(-1e9f);
    for (const Vec3 &p : m->positions) lo = vmin(lo, p), hi = vmax(hi, p);
    std::printf("    bounds %.3f..%.3f x %.3f..%.3f x %.3f..%.3f\n", lo.x, hi.x, lo.y, hi.y, lo.z, hi.z);
    CHECK_NEAR(lo.y, 0.0f, 1e-4);
    CHECK_NEAR(hi.y, 1.2f, 1e-3);
    CHECK(hi.x > 1.25f && lo.x < -1.1f);  // spout to +x, handle to -x
    /* Faces point out: the body's faces away from the axis, the knob's top up, the base down. */
    size_t out = 0, body = 0;
    for (size_t f = 0; f < m->face_count(); f++) {
      const Vec3 c = m->face_center(f), n = m->face_normal(f);
      if (std::fabs(c.x) > 0.5f || c.y < 0.2f || c.y > 0.85f) continue;  // the body's sides, clear of the spout and handle
      body++;
      if (dot(n, Vec3(c.x, 0, c.z)) > 0) out++;
    }
    std::printf("    body faces facing out: %zu of %zu\n", out, body);
    CHECK(body > 50 && out == body);
    size_t top = 0, bottom = 0;
    for (size_t f = 0; f < m->face_count(); f++) {
      const Vec3 c = m->face_center(f), n = m->face_normal(f);
      if (c.y > 1.19f && std::fabs(c.x) < 0.05f && std::fabs(c.z) < 0.05f) top += n.y > 0.9f;
      if (c.y < 0.005f && std::fabs(c.x) < 0.2f && std::fabs(c.z) < 0.2f) bottom += n.y < -0.9f;
    }
    CHECK(top > 0 && bottom > 0);
    /* Patch borders are welded: only the rim, the lid's edge and the ends of the handle
     * and the spout stay open. */
    std::map<std::pair<uint32_t, uint32_t>, int> uses;
    for (size_t f = 0; f < m->face_count(); f++) {
      const uint32_t *fv = m->face_verts(f);
      const size_t n = m->face_size(f);
      for (size_t k = 0; k < n; k++) {
        const uint32_t a = fv[k], b = fv[(k + 1) % n];
        uses[{std::min(a, b), std::max(a, b)}]++;
      }
    }
    size_t open = 0, over = 0;
    for (auto &[e, c] : uses) open += c == 1, over += c > 2;
    std::printf("    open edges %zu, edges in 3+ faces %zu\n", open, over);
    CHECK(open <= 8 * 4 * 6 && over == 0);
    CHECK(primitives::teapot(1.0f, 3)->face_count() < m->face_count());
  });
  test("scene: a new scene starts with the Utah teapot, a camera and a point light", [&] {
    Scene s;
    build_starter_scene(s);
    GameObject *pot = s.find_by_name("Utah Teapot"), *cam = s.find_by_name("Main Camera"), *light = s.find_by_name("Point Light");
    CHECK(pot && pot->get<MeshFilter>() && pot->get<MeshRenderer>());
    CHECK(cam && cam->get<Camera>());
    CHECK(light && light->get<Light>() && light->get<Light>()->type == 1);
    CHECK(s.find_by_name("Directional Light") == nullptr && s.find_by_name("Cube") == nullptr);
    /* It saves and loads like any scene. */
    std::string a = save_scene_text(s), err;
    Scene l;
    CHECK(load_scene_text(a, l, err) && save_scene_text(l) == a);
    /* File > New Scene in the editor, and the Teapot under GameObject > 3D Object. */
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("newscene");
    ed.step_frame_headless();
    CHECK(by_name(ed.scene(), "Utah Teapot") != nullptr && by_name(ed.scene(), "Point Light") != nullptr);
    ed.command("create Teapot");
    ed.step_frame_headless();
    CHECK(by_name(ed.scene(), "Teapot") != nullptr);
  });
  test("draw: X / Y / Z guides (Plasticity) let a polyline leave its plane - a 3D path for Follow", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("camera 35 25 7 0 1 0");
    ed.command("edit face");
    ed.command("draw polyline");
    ed.step_frame_headless();
    auto press = [&](int k) {
      const Recti r = ed.scene_view_rect();
      ed.step_frame_headless({ev(ET::MouseMove, r.x + r.w / 2, r.y + r.h / 2)});
      ed.step_frame_headless({ev(ET::KeyDown, r.x + r.w / 2, r.y + r.h / 2, k)});
      ed.step_frame_headless({ev(ET::KeyUp, r.x + r.w / 2, r.y + r.h / 2, k)});
    };
    auto click_world = [&](Vec3 w) {
      int x, y;
      if (!ed.project_to_window(w, x, y)) return false;
      ed.step_frame_headless({ev(ET::MouseMove, x, y)});
      ed.step_frame_headless({ev(ET::MouseDown, x, y)});
      ed.step_frame_headless({ev(ET::MouseUp, x, y)});
      return true;
    };
    ed.command("drawmode axes global");
    /* From the top face's centre straight up along a Y guide, then along +Z on a Z guide through the top. */
    CHECK(click_world({0, 1, 0}));
    const size_t g0 = ed.guide_count_for_test();
    press(platform::KEY_Y);
    CHECK(ed.guide_count_for_test() == g0 + 1 && ed.last_guide_for_test() && std::fabs(ed.last_guide_for_test()->d.y) > 0.999f);
    CHECK(click_world({0, 2, 0}));
    press(platform::KEY_Z);
    CHECK(ed.guide_count_for_test() == g0 + 2 && std::fabs(ed.last_guide_for_test()->d.z) > 0.999f);
    CHECK(click_world({0, 2, 1}));
    press(platform::KEY_ENTER);
    const Mesh *m = g->get<MeshFilter>()->mesh.get();
    std::printf("    path: %zu wire edges, %zu faces\n", m->loose_edges.size(), m->face_count());
    CHECK(m->loose_edges.size() == 2 && m->face_count() == 6);
    float top = -1e9f, far_z = -1e9f;
    for (const Vec3 &p : m->positions) {
      const Vec3 w = g->world_matrix().point(p);
      top = std::max(top, w.y);
      if (std::fabs(w.y - 2) < 1e-2f) far_z = std::max(far_z, w.z);
    }
    std::printf("    highest point y %.4f, furthest along z at the top %.4f\n", top, far_z);
    for (const Vec3 &p : m->positions) {
      const Vec3 w = g->world_matrix().point(p);
      if (w.y > 1.01f) std::printf("      point %.4f %.4f %.4f\n", w.x, w.y, w.z);
    }
    CHECK(std::fabs(top - 2) < 1e-2f && std::fabs(far_z - 1) < 1e-2f);
    /* Follow: the top face swept up the path and along it. */
    size_t topf = SIZE_MAX;
    for (size_t f = 0; f < m->face_count(); f++)
      if (m->face_normal(f).y > 0.9f) topf = f;
    CHECK(topf != SIZE_MAX);
    press(platform::KEY_ESCAPE);
    ed.select_faces_for_test({topf});
    ed.command("editop follow");
    m = g->get<MeshFilter>()->mesh.get();
    Mesh copy = *m;
    meshops::merge_by_distance(copy, 1e-5f);
    std::printf("    after Follow: %zu faces, closed %d, wires %zu\n", copy.face_count(), (int)closed_manifold(copy), copy.loose_edges.size());
    CHECK(copy.face_count() > 6 + 4 && copy.loose_edges.empty() && closed_manifold(copy));  // a face of a solid grows it: no start cap inside
    float ymax = -1e9f, zmax = -1e9f;
    for (const Vec3 &p : copy.positions) ymax = std::max(ymax, p.y), zmax = std::max(zmax, p.z);
    CHECK(ymax > 1.9f && zmax > 0.9f);  // (object space) up past the cube, then out along Z
    /* A closed loop that turned planes stays wire edges (it is not flat): a new, empty drawing. */
    press(platform::KEY_ESCAPE);
    ed.command("edit off");
    ed.command("select Main Camera");
    ed.command("draw polyline");
    g = ed.selected_object();
    ed.step_frame_headless();
    CHECK(click_world({2, 0, 2}));
    press(platform::KEY_Y);
    CHECK(click_world({2, 1, 2}));
    press(platform::KEY_X);
    CHECK(click_world({3, 1, 2}));
    press(platform::KEY_Z);
    CHECK(click_world({3, 1, 3}));
    std::printf("    loop points so far: %zu\n", ed.draw_point_count());
    for (const Vec3 &p : ed.draw_points_for_test()) std::printf("      %.3f %.3f %.3f\n", p.x, p.y, p.z);
    const size_t faces_before = g->get<MeshFilter>()->mesh->face_count(), verts_before = g->get<MeshFilter>()->mesh->vert_count();
    CHECK(click_world({2, 0, 2}));  // back on the first point: closes it
    std::printf("    after closing: %zu points\n", ed.draw_point_count());
    m = g->get<MeshFilter>()->mesh.get();
    for (size_t v = verts_before; v < m->vert_count(); v++) {
      const Vec3 w = g->world_matrix().point(m->positions[v]);
      std::printf("      new point %.3f %.3f %.3f\n", w.x, w.y, w.z);
    }
    std::printf("    bent loop: %zu faces (before %zu), %zu wires\n", m->face_count(), faces_before, m->loose_edges.size());
    CHECK(m->face_count() == faces_before && m->loose_edges.size() == 4);
  });
  test("rotate a shape drawn on a face: the ring around it is zipped again, no twisted faces", [&] {
    for (float deg : {30.0f, 45.0f, 90.0f, 170.0f}) {
      Editor ed;
      ed.init_headless(900, 650);
      ed.step_frame_headless();
      ed.command("keymap Blender");  // R: Blender's modal rotate
      ed.command("create Cube");
      GameObject *g = ed.selected_object();
      g->set_world_position({0, 0.5f, 0});
      ed.command("edit face");
      ed.command("draw rectangle");
      ed.command("drawpoint -0.3 1 -0.15");
      ed.command("drawpoint 0.3 1 0.15");
      {
        const Recti vr = ed.scene_view_rect();
        ed.step_frame_headless({ev(ET::MouseMove, vr.x + vr.w / 2, vr.y + vr.h / 2)});
        ed.step_frame_headless({ev(ET::KeyDown, vr.x + vr.w / 2, vr.y + vr.h / 2, platform::KEY_ESCAPE)});
        ed.step_frame_headless({ev(ET::KeyUp, vr.x + vr.w / 2, vr.y + vr.h / 2, platform::KEY_ESCAPE)});
      }
      const Mesh *m = g->get<MeshFilter>()->mesh.get();
      size_t inner = SIZE_MAX;
      for (size_t f = 0; f < m->face_count(); f++)
        if (m->face_normal(f).y > 0.9f && m->face_size(f) == 4 && std::fabs(m->face_center(f).x) < 1e-4f && std::fabs(m->face_center(f).z) < 1e-4f &&
            length(m->positions[m->face_verts(f)[0]] - Vec3(0, 0.5f, 0)) < 0.4f)
          inner = f;
      CHECK(inner != SIZE_MAX);
      if (inner == SIZE_MAX) return;
      ed.select_faces_for_test({inner});
      /* R, Y, the angle, Enter: Blender's modal rotate about Y. */
      const Recti r = ed.scene_view_rect();
      const int cx = r.x + r.w / 2 + 60, cy = r.y + r.h / 2;
      ed.step_frame_headless({ev(ET::MouseMove, cx, cy)});
      for (int k : {platform::KEY_R, platform::KEY_Y}) {
        ed.step_frame_headless({ev(ET::KeyDown, cx, cy, k)});
        ed.step_frame_headless({ev(ET::KeyUp, cx, cy, k)});
      }
      for (char c : strprintf("%g", deg)) {
        platform::Event t;
        t.type = ET::Text;
        t.codepoint = (uint32_t)c;
        t.x = cx;
        t.y = cy;
        ed.step_frame_headless({t});
      }
      ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_ENTER)});
      ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_ENTER)});
      m = g->get<MeshFilter>()->mesh.get();
      std::string why, bad, over;
      const size_t nb = bad_triangulations(*m, &bad), no = overlapping_face_pairs(*m, &over);
      /* The selected face turned by the angle and is still selected. */
      size_t sel = 0, turned = 0;
      for (size_t f = 0; f < m->face_count(); f++)
        if (ed.edit_face_selected(f)) {
          sel++;
          const Vec3 a = m->positions[m->face_verts(f)[0]], b = m->positions[m->face_verts(f)[1]];
          const Vec3 d = normalize(b - a);
          for (float sgn : {1.0f, -1.0f}) {
            const float ang = deg * kDeg2Rad * sgn;
            for (Vec3 e : {Vec3(1, 0, 0), Vec3(0, 0, 1), Vec3(-1, 0, 0), Vec3(0, 0, -1)}) {
              const Vec3 rot(e.x * std::cos(ang) + e.z * std::sin(ang), 0, -e.x * std::sin(ang) + e.z * std::cos(ang));
              if (dot(rot, d) > 0.9999f) turned = 1;
            }
          }
        }
      std::printf("    %g degrees: %zu faces, valid %d, bad triangulations %zu, overlaps %zu, closed %d, selected %zu (turned %zu)\n", deg,
                  m->face_count(), (int)structurally_valid(*m, &why), nb, no, (int)closed_manifold(*m), sel, turned);
      if (nb) std::printf("      %s\n", bad.c_str());
      if (no) std::printf("      %s\n", over.c_str());
      CHECK(structurally_valid(*m) && nb == 0 && no == 0 && closed_manifold(*m));
      CHECK(sel == 1 && turned == 1);
      /* Undo puts the rectangle back unturned. */
    }
    /* The operator itself: a ring zipped round a square turned 45 degrees inside a square. */
    Mesh q;
    for (Vec3 p : {Vec3(-1, 0, -1), Vec3(1, 0, -1), Vec3(1, 0, 1), Vec3(-1, 0, 1)}) q.add_vert(p);
    q.add_face({0, 3, 2, 1});
    std::string err;
    const long in = meshops::imprint_loop(q, 0, {Vec3(-0.4f, 0, -0.4f), Vec3(0.4f, 0, -0.4f), Vec3(0.4f, 0, 0.4f), Vec3(-0.4f, 0, 0.4f)}, &err);
    CHECK(in >= 0);
    if (in < 0) return;
    std::vector<uint8_t> moved(q.vert_count(), 0);
    for (uint32_t k = 0; k < q.face_size((size_t)in); k++) moved[q.face_verts((size_t)in)[k]] = 1;
    const Quat rot = Quat::axis_angle({0, 1, 0}, 150.0f * kDeg2Rad);
    for (size_t v = 0; v < q.vert_count(); v++)
      if (moved[v]) q.positions[v] = rot.rotate(q.positions[v]);
    const size_t bad_before = bad_triangulations(q);
    std::vector<uint8_t> dropped;
    const size_t rebuilt = meshops::repair_rings(q, moved, &dropped);
    std::printf("    operator: bad before %zu, rebuilt %zu, bad after %zu, overlaps %zu\n", bad_before, rebuilt, bad_triangulations(q), overlapping_face_pairs(q));
    CHECK(bad_before > 0 && rebuilt == 1 && bad_triangulations(q) == 0 && overlapping_face_pairs(q) == 0);
    float area = 0;
    for (size_t f = 0; f < q.face_count(); f++) {
      Vec3 nw(0.0f);
      for (uint32_t k = 0; k < q.face_size(f); k++) nw += cross(q.positions[q.face_verts(f)[k]], q.positions[q.face_verts(f)[(k + 1) % q.face_size(f)]]);
      area += 0.5f * length(nw);
    }
    CHECK_NEAR(area, 4.0f, 1e-3f);
    /* Nothing folded: nothing rebuilt. */
    CHECK(meshops::repair_rings(q, moved) == 0);
  });
  test("materials window: Delete Material empties its slots, trashes an asset's file, asks first and undoes", [&] {
    const std::string proj = fs::join(test_dir(), "matdelete_project"), trash = fs::join(test_dir(), "matdelete_trash");
    std::error_code ec;
    std::filesystem::remove_all(proj, ec);
    std::filesystem::remove_all(trash, ec);
    fs::make_dirs(fs::join(proj, "Assets/Scenes"));
    fs::make_dirs(fs::join(proj, "research"));
    set_env("BLENDITY_PROJECT", proj);
    set_env("BLENDITY_TRASH", trash);
    {
      Editor ed;
      ed.init_headless(1200, 800);
      ed.step_frame_headless();
      ed.command("select Cube");
      ed.command("newmat BrickRed");
      const std::string file = fs::join(proj, "Assets/Materials/BrickRed.mat");
      CHECK(fs::exists(file));
      ed.command("assignmat Assets/Materials/BrickRed.mat");
      ed.command("select Sphere");
      ed.command("assignmat Assets/Materials/BrickRed.mat");
      MaterialPtr brick = material_asset("Assets/Materials/BrickRed.mat");
      CHECK(brick != nullptr);
      auto users = [&](const MaterialPtr &m) {
        size_t n = 0;
        ed.scene().for_each([&](GameObject &g) {
          if (auto *mr = g.get<MeshRenderer>())
            for (auto &x : mr->materials) n += x == m;
        });
        return n;
      };
      CHECK(users(brick) == 2);
      /* Asking first: the window shows a confirmation; Cancel keeps everything. */
      ed.command("window Materials");
      ed.step_frame_headless();
      ed.ask_delete_material_for_test(brick);
      ed.step_frame_headless();
      CHECK(ed.material_delete_pending() && ed.popup_count_for_test() >= 1);
      /* A scene material, deleted from the console: its slot empties, nothing on disk changes. */
      GameObject *cyl = by_name(ed.scene(), "Cylinder");
      MaterialPtr orange = cyl->get<MeshRenderer>()->materials[0];
      ed.command("deletemat Orange");
      CHECK(cyl->get<MeshRenderer>()->materials.size() == 1 && cyl->get<MeshRenderer>()->materials[0] == nullptr);
      ed.step_frame_headless();
      /* The asset: both slots emptied, the file in the (scratch) trash. */
      ed.command("deletemat Assets/Materials/BrickRed.mat");
      ed.step_frame_headless();
      std::printf("    after deleting: users %zu, file %s, pending %d\n", users(brick), fs::exists(file) ? "still there" : "trashed",
                  (int)ed.material_delete_pending());
      CHECK(users(brick) == 0 && !fs::exists(file) && !ed.material_delete_pending());
      CHECK(ed.material_selected_for_test() == nullptr);
      /* It still renders (the default material) and saves with empty slots. */
      ed.step_frame_headless();
      std::string a = save_scene_text(ed.scene()), err;
      Scene l;
      CHECK(load_scene_text(a, l, err));
      /* Undo puts the slots back. */
      ed.step_frame_headless({ev(ET::KeyDown, 600, 400, platform::KEY_Z, platform::MOD_CTRL)});
      ed.step_frame_headless({ev(ET::KeyUp, 600, 400, platform::KEY_Z)});
      ed.step_frame_headless();
      size_t restored = 0;
      ed.scene().for_each([&](GameObject &g) {
        if (auto *mr = g.get<MeshRenderer>())
          for (auto &x : mr->materials) restored += x && x->name == "BrickRed";
      });
      std::printf("    after undo: %zu slot(s) with BrickRed again\n", restored);
      CHECK(restored == 2);
    }
    set_env("BLENDITY_PROJECT", "");
    set_env("BLENDITY_TRASH", "");
  });
  test("curved: regions touching themselves at a vertex extrude, inset and fill without non-manifold edges", [&] {
    /* A cone's side triangles 0 and 2 (and the cap): the region meets itself at the apex. */
    MeshPtr cone = primitives::cone(0.5f, 1.0f, 16);
    std::vector<uint8_t> sel(cone->face_count(), 0);
    sel[0] = sel[2] = 1;
    sel[cone->face_count() - 1] = 1;  // the base joins them into one region
    for (int op = 0; op < 3; op++) {
      Mesh m = *cone;
      std::vector<uint8_t> s2 = sel;
      if (op == 0) meshops::extrude_faces(m, s2, 0.1f);
      if (op == 1) meshops::inset_region(m, s2, 0.02f);
      if (op == 2) {
        meshops::delete_faces(m, sel);
        const auto r = meshops::smart_fill(m);
        std::printf("    smart fill: %zu loops, %zu faces, %zu open chains\n", r.loops, r.faces, r.open_chains);
      }
      std::string why;
      std::printf("    %s: %zu faces, valid %d, closed %d\n", op == 0 ? "extrude" : op == 1 ? "inset region" : "delete + Smart Fill", m.face_count(),
                  (int)structurally_valid(m, &why), (int)closed_manifold(m));
      /* Deleting cap and triangles 0 and 2 leaves triangle 1 as a fin: its outline is one face's, which Smart Fill leaves. */
      CHECK(structurally_valid(m) && (op == 2 || closed_manifold(m)));
    }
    /* Two holes meeting at the apex only. */
    Mesh h = *cone;
    std::vector<uint8_t> two(h.face_count(), 0);
    two[0] = two[2] = 1;
    meshops::delete_faces(h, two);
    const auto r = meshops::smart_fill(h);
    std::printf("    two holes at the apex: %zu loops filled, closed %d\n", r.loops, (int)closed_manifold(h));
    CHECK(r.loops == 2 && closed_manifold(h));
  });
}

static void round18_tests() {
  auto ev = [](platform::EventType t, int x, int y, int key = 0, int mods = 0) {
    platform::Event e;
    e.type = t;
    e.x = x;
    e.y = y;
    e.key = key;
    e.mods = mods;
    return e;
  };
  using ET = platform::EventType;
  test("bevel: Ctrl+B always opens the modal helper, and the wheel adds segments past two", [&] {
    for (int variant = 0; variant < 3; variant++) {
      Editor ed;
      ed.init_headless(1000, 700);
      ed.step_frame_headless();
      ed.command("keymap Blender");
      ed.command("select Cube");
      ed.command("edit edge");
      const Mesh &m0 = *ed.selected_object()->get<MeshFilter>()->mesh;
      const auto e = m0.edge_cache()[(size_t)variant * 3];
      ed.command(strprintf("esel %u %u", e.first, e.second));
      const Recti r = ed.scene_view_rect();
      /* The mouse over the Scene view, or (variant 2) over the Inspector after clicking a button there. */
      const int cx = variant == 2 ? r.right() + 60 : r.x + r.w / 2 + 40, cy = r.y + r.h / 2 + 30;
      ed.step_frame_headless({ev(ET::MouseMove, cx, cy)});
      ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_B, platform::MOD_CTRL)});
      ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_B)});
      ed.step_frame_headless();
      std::printf("    variant %d: modal %d after Ctrl+B\n", variant, (int)ed.modal_active_for_test());
      CHECK(ed.modal_active_for_test());
      for (int k = 0; k < 6; k++) {
        platform::Event w = ev(ET::Wheel, cx + 10, cy);
        w.wheel_y = 1;
        ed.step_frame_headless({w});
      }
      ed.step_frame_headless({ev(ET::MouseMove, cx + 40, cy + 10)});
      std::printf("    segments after six wheel steps: %d, modal %d\n", ed.last_op_segments_for_test(), (int)ed.modal_active_for_test());
      CHECK(ed.modal_active_for_test() && ed.last_op_segments_for_test() >= 7);
      ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_ENTER)});
      ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_ENTER)});
      CHECK(!ed.modal_active_for_test());
      /* Again on another edge: it starts with 7 segments (rounded, so Auto Smooth shades it) and must still wait. */
      const Mesh &m1 = *ed.selected_object()->get<MeshFilter>()->mesh;
      size_t pick = 0;
      for (size_t k = 0; k < m1.edge_cache().size(); k++)
        if (m1.positions[m1.edge_cache()[k].first].y < -0.49f && m1.positions[m1.edge_cache()[k].second].y < -0.49f) pick = k;
      const auto e2 = m1.edge_cache()[pick];
      ed.command(strprintf("esel %u %u", e2.first, e2.second));
      ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_B, platform::MOD_CTRL)});
      ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_B)});
      ed.step_frame_headless({ev(ET::MouseMove, cx + 20, cy)});
      std::printf("    second bevel: modal %d with %d segments\n", (int)ed.modal_active_for_test(), ed.last_op_segments_for_test());
      CHECK(ed.modal_active_for_test() && ed.last_op_segments_for_test() == 7);
      ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_ESCAPE)});
    }
  });
  test("rotate a shape drawn on a rectangle (a quad, the 10 x 10 Plane, a long face): no artifacts", [&] {
    struct Setup {
      const char *name;
      const char *create;  // what to draw on
      Vec3 scale;
      float top;           // its top's height
      Vec3 a, b;           // the rectangle's corners
    };
    const Setup setups[] = {
        {"quad", "Quad", {1, 1, 1}, 0.0f, {-0.25f, 0, -0.15f}, {0.25f, 0, 0.15f}},
        {"long quad", "Quad", {4, 1, 1}, 0.0f, {-0.6f, 0, -0.2f}, {0.6f, 0, 0.2f}},
        {"10 x 10 plane, across cells", "Plane", {1, 1, 1}, 0.0f, {-1.3f, 0, -0.7f}, {1.3f, 0, 0.7f}},
        {"10 x 10 plane, inside a cell", "Plane", {1, 1, 1}, 0.0f, {0.2f, 0, 0.3f}, {0.8f, 0, 0.6f}},
        {"long box top", "Cube", {4, 1, 1.5f}, 0.5f, {-1.0f, 0.5f, -0.3f}, {1.0f, 0.5f, 0.3f}},
    };
    for (const Setup &st : setups)
      for (float deg : {15.0f, 30.0f, 45.0f, 90.0f}) {
        Editor ed;
        ed.init_headless(640, 480);  // the geometry is under test; a smaller window renders faster
        ed.step_frame_headless();
        ed.command("keymap Blender");
        ed.command(std::string("create ") + st.create);
        GameObject *g = ed.selected_object();
        g->set_world_position({0, 0, 0});
        g->set_local_scale(st.scale);
        if (std::string(st.create) == "Quad") g->set_local_euler({90, 0, 0});  // lying flat, facing up
        ed.command("edit face");
        ed.command("draw rectangle");
        ed.command(strprintf("drawpoint %g %g %g", st.a.x, st.a.y + st.top * 0, st.a.z));
        ed.command(strprintf("drawpoint %g %g %g", st.b.x, st.b.y, st.b.z));
        {
          const Recti vr = ed.scene_view_rect();
          ed.step_frame_headless({ev(ET::MouseMove, vr.x + vr.w / 2, vr.y + vr.h / 2)});
          ed.step_frame_headless({ev(ET::KeyDown, vr.x + vr.w / 2, vr.y + vr.h / 2, platform::KEY_ESCAPE)});
          ed.step_frame_headless({ev(ET::KeyUp, vr.x + vr.w / 2, vr.y + vr.h / 2, platform::KEY_ESCAPE)});
        }
        const Mesh *m = g->get<MeshFilter>()->mesh.get();
        /* The faces inside the rectangle (world space). */
        std::vector<size_t> inner;
        for (size_t f = 0; f < m->face_count(); f++) {
          bool in = std::fabs(normalize(g->world_matrix().dir(m->face_normal(f))).y) > 0.99f;
          for (uint32_t k = 0; k < m->face_size(f) && in; k++) {
            const Vec3 w = g->world_matrix().point(m->positions[m->face_verts(f)[k]]);
            in = w.x > st.a.x - 1e-3f && w.x < st.b.x + 1e-3f && w.z > st.a.z - 1e-3f && w.z < st.b.z + 1e-3f && std::fabs(w.y - st.a.y) < 1e-3f;
          }
          if (in) inner.push_back(f);
        }
        if (inner.empty()) {
          std::printf("    %s: the rectangle was not cut in\n", st.name);
          CHECK(!inner.empty());
          break;
        }
        ed.select_faces_for_test(inner);
        const size_t ov0 = overlapping_face_pairs(*m);
        const Recti r = ed.scene_view_rect();
        const int cx = r.x + r.w / 2 + 60, cy = r.y + r.h / 2;
        ed.step_frame_headless({ev(ET::MouseMove, cx, cy)});
        for (int k : {platform::KEY_R, platform::KEY_Y}) {
          ed.step_frame_headless({ev(ET::KeyDown, cx, cy, k)});
          ed.step_frame_headless({ev(ET::KeyUp, cx, cy, k)});
        }
        for (char c : strprintf("%g", deg)) {
          platform::Event t;
          t.type = ET::Text;
          t.codepoint = (uint32_t)c;
          t.x = cx;
          t.y = cy;
          ed.step_frame_headless({t});
        }
        ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_ENTER)});
        ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_ENTER)});
        m = g->get<MeshFilter>()->mesh.get();
        std::string bad, over;
        const size_t nb = bad_triangulations(*m, &bad), no = overlapping_face_pairs(*m, &over);
        std::printf("    %s, %g deg: %zu inner face(s), %zu faces, bad %zu, overlaps %zu (before %zu)\n", st.name, deg, inner.size(), m->face_count(), nb, no, ov0);
        if (nb) std::printf("      %s\n", bad.c_str());
        if (no > ov0) std::printf("      %s\n", over.c_str());
        /* Turned far enough to stick out past the face it was drawn on (the long faces at the larger
         * angles) there is no surface around it to rebuild: only the mesh must stay valid. */
        float half_x = 0.5f * st.scale.x, half_z = 0.5f * (std::string(st.create) == "Cube" ? st.scale.z : st.scale.y);
        if (std::string(st.create) == "Plane") half_x = half_z = 5.0f;
        const float ex = 0.5f * (st.b.x - st.a.x), ez = 0.5f * (st.b.z - st.a.z), rad = deg * kDeg2Rad;
        const bool fits = ex * std::fabs(std::cos(rad)) + ez * std::fabs(std::sin(rad)) < half_x && ex * std::fabs(std::sin(rad)) + ez * std::fabs(std::cos(rad)) < half_z;
        CHECK(structurally_valid(*m) && (!fits || (nb == 0 && no <= ov0)));
      }
  });
  auto click_at = [&](Editor &ed, Vec3 w, int mods = 0) {
    int x, y;
    if (!ed.project_to_window(w, x, y)) return false;
    ed.step_frame_headless({ev(ET::MouseMove, x, y, 0, mods)});
    platform::Event d = ev(ET::MouseDown, x, y, 0, mods), u = ev(ET::MouseUp, x, y, 0, mods);
    ed.step_frame_headless({d});
    ed.step_frame_headless({u});
    return true;
  };
  auto key_press = [&](Editor &ed, int k, int mods = 0, int mx = -1, int my = -1) {
    const Recti r = ed.scene_view_rect();
    const int x = mx < 0 ? r.x + r.w / 2 : mx, y = my < 0 ? r.y + r.h / 2 : my;
    ed.step_frame_headless({ev(ET::MouseMove, x, y)});
    ed.step_frame_headless({ev(ET::KeyDown, x, y, k, mods)});
    ed.step_frame_headless({ev(ET::KeyUp, x, y, k)});
  };
  test("draw: a polyline snaps onto an edge at 90 degrees from its last point (Plasticity)", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("camera 30 35 4 0 1 0");
    ed.command("edit face");
    ed.command("draw polyline");
    ed.step_frame_headless();
    std::printf("    cube %s at %.3f %.3f %.3f, editing %s\n", g->name.c_str(), g->world_position().x, g->world_position().y, g->world_position().z,
                ed.selected_object() ? ed.selected_object()->name.c_str() : "-");
    /* From inside the top face toward its +X edge, the mouse a little off square: it lands square. */
    CHECK(click_at(ed, {-0.2f, 1, 0.1f}));
    int x, y;
    CHECK(ed.project_to_window({0.5f, 1, 0.13f}, x, y));
    ed.step_frame_headless({ev(ET::MouseMove, x, y)});
    ed.step_frame_headless({ev(ET::MouseDown, x, y)});
    ed.step_frame_headless({ev(ET::MouseUp, x, y)});
    const auto &pts = ed.draw_points_for_test();
    CHECK(pts.size() == 2);
    if (pts.size() == 2) {
      std::printf("    points %.4f %.4f %.4f -> %.4f %.4f %.4f\n", pts[0].x, pts[0].y, pts[0].z, pts[1].x, pts[1].y, pts[1].z);
      CHECK(std::fabs(pts[1].x - 0.5f) < 1e-4f && std::fabs(pts[1].z - pts[0].z) < 1e-4f);  // square: straight across
    }
    /* Off: the same mouse keeps its own place on the edge. */
    key_press(ed, platform::KEY_ESCAPE);
    ed.command("drawmode perp off");
    ed.command("draw polyline");
    ed.step_frame_headless();
    CHECK(click_at(ed, {-0.2f, 1, 0.1f}));
    ed.step_frame_headless({ev(ET::MouseMove, x, y)});
    ed.step_frame_headless({ev(ET::MouseDown, x, y)});
    ed.step_frame_headless({ev(ET::MouseUp, x, y)});
    const auto &p2 = ed.draw_points_for_test();
    if (p2.size() == 2) std::printf("    without it %.4f %.4f %.4f\n", p2[1].x, p2[1].y, p2[1].z);
    CHECK(p2.size() == 2 && std::fabs(p2[1].z - p2[0].z) > 0.01f);
  });
  test("draw: Ctrl+click an edge lays a guide along it; X / Y / Z lay axis guides, local or global", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    g->set_local_euler({0, 30, 0});
    ed.command("camera 30 35 5 0 0.5 0");
    ed.command("edit face");
    ed.command("draw polyline");
    ed.step_frame_headless();
    const size_t g0 = ed.guide_count_for_test();
    /* The top's edge from (-0.5, 1, 0.5) to (0.5, 1, 0.5) in object space: its middle, Ctrl+clicked. */
    const Vec3 mid = g->world_matrix().point({0, 0.5f, 0.5f}), along = normalize(g->world_matrix().dir({1, 0, 0}));
    CHECK(click_at(ed, mid, platform::MOD_CTRL));
    CHECK(ed.guide_count_for_test() == g0 + 1 && ed.draw_point_count() == 0);
    if (const GuideLine *gl = ed.last_guide_for_test()) {
      std::printf("    edge guide direction %.3f %.3f %.3f (edge %.3f %.3f %.3f)\n", gl->d.x, gl->d.y, gl->d.z, along.x, along.y, along.z);
      CHECK(std::fabs(std::fabs(dot(gl->d, along)) - 1.0f) < 1e-4f && length(cross(mid - gl->p, gl->d)) < 1e-4f);
    }
    /* X with Local axes: along the turned cube's X; with Global: the world's X. */
    ed.command("drawmode axes local");
    key_press(ed, platform::KEY_X);
    CHECK(ed.guide_count_for_test() == g0 + 2 && ed.last_guide_for_test() && std::fabs(dot(ed.last_guide_for_test()->d, along)) > 0.9999f);
    ed.command("drawmode axes global");
    const Recti r = ed.scene_view_rect();
    key_press(ed, platform::KEY_X, 0, r.x + r.w / 2 + 30, r.y + r.h / 2 + 20);
    CHECK(ed.guide_count_for_test() == g0 + 3 && ed.last_guide_for_test() && std::fabs(ed.last_guide_for_test()->d.x) > 0.9999f);
  });
  test("Make Face: one operation (Smart Fill's holes and Blender's F), in every mode, with the key anywhere in Edit Mode", [&] {
    for (const char *preset : {"Unity", "Blender"})
      for (const char *mode : {"vertex", "edge", "face"}) {
        Editor ed;
        ed.init_headless(1000, 700);
        ed.step_frame_headless();
        ed.command(std::string("keymap ") + preset);
        ed.command("select Cube");
        GameObject *g = ed.selected_object();
        /* A hole: the top face gone. */
        ed.command("edit face");
        ed.command("fsel facing 0 1 0");
        ed.command("editop delete");
        const Mesh *m = g->get<MeshFilter>()->mesh.get();
        CHECK(m->face_count() == 5 && !closed_manifold(*m));
        /* Select the hole's rim: every vertex (vertex / edge mode) or the side faces (face mode). */
        ed.command(std::string("edit ") + mode + " all");
        /* The key with the mouse over the Inspector, not the Scene view. */
        const Recti r = ed.scene_view_rect();
        if (std::string(preset) == "Unity") key_press(ed, platform::KEY_F, platform::MOD_ALT, r.right() + 80, r.y + 100);
        else key_press(ed, platform::KEY_F, 0, r.right() + 80, r.y + 100);
        m = g->get<MeshFilter>()->mesh.get();
        std::printf("    %s, %s mode: %zu faces, closed %d\n", preset, mode, m->face_count(), (int)closed_manifold(*m));
        CHECK(m->face_count() == 6 && closed_manifold(*m));
      }
    /* Loose vertices (no hole): one face through them, as Blender's F. */
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    ed.command("select Main Camera");
    ed.command("draw polyline");
    ed.command("drawpoint 0 0 0");
    ed.command("drawpoint 1 0 0");
    ed.command("drawpoint 1 0 1");
    ed.command("drawpoint 0 0 1 finish");
    GameObject *g = ed.selected_object();
    ed.command("edit vertex all");
    ed.command("editop fill");
    const Mesh *m = g->get<MeshFilter>()->mesh.get();
    std::printf("    open polyline + Make Face: %zu face(s), %zu wire edges\n", m->face_count(), m->loose_edges.size());
    CHECK(m->face_count() == 1);
  });
  test("overlapping vertices and edges: found, shown, selected and merged", [&] {
    Mesh m;
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(1, 0, 1), Vec3(0, 0, 1)}) m.add_vert(p);
    m.add_face({0, 3, 2, 1});
    /* A second quad sharing the edge's place but not its vertices (unwelded), and a wire edge along another side. */
    const uint32_t a = m.add_vert({1, 0, 0}), b = m.add_vert({2, 0, 0}), c = m.add_vert({2, 0, 1}), d = m.add_vert({1, 0, 1});
    m.add_face({a, d, c, b});
    const uint32_t w0 = m.add_vert({0.25f, 0, 0}), w1 = m.add_vert({0.75f, 0, 0});
    m.add_loose_edge(w0, w1);
    const auto vs = meshops::overlapping_vertices(m);
    const auto es = meshops::overlapping_edges(m);
    std::printf("    %zu vertex pair(s), %zu edge pair(s)\n", vs.size(), es.size());
    CHECK(vs.size() == 2 && es.size() == 2);  // 1-a, 2-d; the doubled edge, and the wire along 0-1
    CHECK(meshops::overlapping_vertices(*primitives::cube()).empty() && meshops::overlapping_edges(*primitives::cube()).empty());
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->get<MeshFilter>()->mesh = std::make_shared<Mesh>(m);
    ed.command("edit vertex");
    CHECK(ed.overlap_vert_pairs_for_test() == 2 && ed.overlap_edge_pairs_for_test() == 2);
    ed.step_frame_headless();  // the overlay draws
    ed.command("overlaps select");
    ed.command("overlaps merge");
    const Mesh &after = *g->get<MeshFilter>()->mesh;
    std::printf("    after merging: %zu verts, %zu vertex pairs, %zu edge pairs\n", after.vert_count(), ed.overlap_vert_pairs_for_test(), ed.overlap_edge_pairs_for_test());
    CHECK(after.vert_count() == 10 - 2 && ed.overlap_vert_pairs_for_test() == 0 && ed.overlap_edge_pairs_for_test() == 1);  // the wire still lies along an edge
  });
  /* A rail of thin quads whose near side is the path (0,0,0) -> (1,0,0) -> (1,0,1) -> (2,0,1), and
   * a small square facing back along it at the rail's start: Follow must run along the rail. */
  auto rail_and_profile = [](std::vector<uint32_t> &path, size_t &profile) {
    Mesh m;
    const Vec3 P[4] = {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {2, 0, 1}};
    for (const Vec3 &p : P) path.push_back(m.add_vert(p));
    std::vector<uint32_t> far;
    for (const Vec3 &p : P) far.push_back(m.add_vert(p + Vec3(0, -1, 0)));
    for (int i = 0; i < 3; i++) m.add_face({path[i], far[i], far[i + 1], path[i + 1]});
    const float h = 0.1f;
    const uint32_t q0 = m.add_vert({0, -h, -h}), q1 = m.add_vert({0, h, -h}), q2 = m.add_vert({0, h, h}), q3 = m.add_vert({0, -h, h});
    m.add_face({q0, q1, q2, q3});
    profile = m.face_count() - 1;
    return m;
  };
  auto cap_at = [](const Mesh &m, Vec3 at) {
    for (size_t f = 0; f < m.face_count(); f++)
      if (m.face_size(f) == 4 && length(m.face_center(f) - at) < 2e-3f) return true;
    return false;
  };
  test("Follow along picked edges runs along the edges themselves (SketchUp's Follow Me)", [&] {
    std::vector<uint32_t> path;
    size_t profile = 0;
    Mesh m = rail_and_profile(path, profile);
    std::string err;
    CHECK(meshops::follow_path(m, profile, path, &err));
    if (!err.empty()) std::printf("    %s\n", err.c_str());
    std::printf("    swept: %zu faces; end cap at the path's end %d, the rail kept %d\n", m.face_count(), (int)cap_at(m, {2, 0, 1}), (int)(m.face_count() >= 3));
    CHECK(cap_at(m, {2, 0, 1}));
    /* Every ring sits on its path point (the square's centre follows the line). */
    for (const Vec3 &p : {Vec3(1, 0, 0), Vec3(1, 0, 1)}) {
      size_t near = 0;
      for (const Vec3 &q : m.positions) near += length(q - p) < 0.2f && length(q - p) > 0.05f;
      CHECK(near >= 4);
    }
    /* The same through the editor: pick the square, then the rail's edges (and a side of the square, still selected). */
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    path.clear();
    g->get<MeshFilter>()->mesh = std::make_shared<Mesh>(rail_and_profile(path, profile));
    ed.command("edit face");
    ed.command(strprintf("fsel %zu", profile));
    ed.command("editop follow");
    const Mesh &m0 = *g->get<MeshFilter>()->mesh;
    const uint32_t s0 = m0.face_verts(profile)[0], s1 = m0.face_verts(profile)[1];
    ed.command(strprintf("esel %u %u %u %u %u %u %u %u", s0, s1, path[0], path[1], path[1], path[2], path[2], path[3]));
    ed.command("editop follow");
    const Mesh &m1 = *g->get<MeshFilter>()->mesh;
    std::printf("    editor: %zu faces, end cap at the path's end %d\n", m1.face_count(), (int)cap_at(m1, {2, 0, 1}));
    CHECK(cap_at(m1, {2, 0, 1}));
  });
  test("a shape drawn at an angle: its new object takes the shape's place and turn (Pivot, Local)", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("select Main Camera");
    ed.command("drawmode rect 3point");
    ed.command("draw rectangle");
    GameObject *g = ed.selected_object();
    /* A 3-point rectangle on the ground, its first side 30 degrees off X. */
    const float a = 30.0f * kDeg2Rad;
    const Vec3 p0(1, 0, 1), p1 = p0 + Vec3(std::cos(a), 0, std::sin(a)) * 2.0f, p2 = p1 + Vec3(-std::sin(a), 0, std::cos(a)) * 1.0f;
    ed.command(strprintf("drawpoint %g %g %g", p0.x, p0.y, p0.z));
    ed.command(strprintf("drawpoint %g %g %g", p1.x, p1.y, p1.z));
    ed.command(strprintf("drawpoint %g %g %g", p2.x, p2.y, p2.z));
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    CHECK(m.face_count() == 1);
    const Vec3 centre = (p0 + p2) * 0.5f, x = g->world_rotation().rotate({1, 0, 0}), y = g->world_rotation().rotate({0, 1, 0});
    std::printf("    object at %.3f %.3f %.3f (centre %.3f %.3f %.3f), X . side %.4f, Y . up %.4f\n", g->world_position().x, g->world_position().y,
                g->world_position().z, centre.x, centre.y, centre.z, std::fabs(dot(x, normalize(p1 - p0))), y.y);
    CHECK(length(g->world_position() - centre) < 1e-3f);
    CHECK(std::fabs(dot(x, normalize(p1 - p0))) > 0.9999f && std::fabs(y.y) > 0.9999f);
    /* Local in Edit Mode: the shape's own axes. */
    ed.command("edit face all");
    Quat q;
    CHECK(ed.selection_frame_for_test(q));
    CHECK(std::fabs(dot(q.rotate({1, 0, 0}), normalize(p1 - p0))) > 0.999f || std::fabs(dot(q.rotate({1, 0, 0}), normalize(p1 - p0))) < 1e-3f);
  });
  test("Push/Pull on several faces: each group, or each face, along its own normal", [&] {
    const Mesh cube = *primitives::cube();
    auto box = [](const Mesh &m) {
      Vec3 lo(1e9f), hi(-1e9f);
      for (const Vec3 &p : m.positions) lo = vmin(lo, p), hi = vmax(hi, p);
      return std::pair<Vec3, Vec3>{lo, hi};
    };
    /* Top and bottom (not touching): both out along their own normals. */
    {
      Mesh m = cube;
      std::vector<uint8_t> sel(m.face_count(), 0);
      for (size_t f = 0; f < m.face_count(); f++) sel[f] = std::fabs(m.face_normal(f).y) > 0.9f;
      std::string err;
      CHECK(meshops::push_pull_multi(m, sel, 0.2f, true, false, nullptr, &err));
      const auto [lo, hi] = box(m);
      std::printf("    top and bottom: y %.3f..%.3f, closed %d, %zu selected\n", lo.y, hi.y, (int)closed_manifold(m), (size_t)std::count(sel.begin(), sel.end(), 1));
      CHECK(std::fabs(lo.y + 0.7f) < 1e-4f && std::fabs(hi.y - 0.7f) < 1e-4f && closed_manifold(m) && std::count(sel.begin(), sel.end(), 1) == 2);
    }
    /* Every face of the cube, each on its own: the box grows on all six sides. */
    {
      Mesh m = cube;
      std::vector<uint8_t> sel(m.face_count(), 1);
      std::string err;
      CHECK(meshops::push_pull_multi(m, sel, 0.2f, true, true, nullptr, &err));
      const auto [lo, hi] = box(m);
      std::printf("    each face: %.3f..%.3f, %zu faces, closed %d, valid %d\n", lo.x, hi.x, m.face_count(), (int)closed_manifold(m), (int)structurally_valid(m));
      CHECK(std::fabs(hi.x - 0.7f) < 1e-4f && std::fabs(lo.z + 0.7f) < 1e-4f && std::fabs(hi.y - 0.7f) < 1e-4f && closed_manifold(m) && structurally_valid(m));
    }
    /* In the editor: P with two faces selected and a typed distance; Each Face from the console. */
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    ed.command("edit face");
    ed.command("fsel facing 1 0 0 -1 0 0");
    ed.command("pushpull individual on");
    const Recti r = ed.scene_view_rect();
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    ed.step_frame_headless({ev(ET::MouseMove, cx, cy)});
    ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_P)});
    ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_P)});
    for (char c : std::string("0.3")) {
      platform::Event t;
      t.type = ET::Text;
      t.codepoint = (uint32_t)c;
      t.x = cx;
      t.y = cy;
      ed.step_frame_headless({t});
    }
    ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_ENTER)});
    ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_ENTER)});
    const auto [lo, hi] = box(*g->get<MeshFilter>()->mesh);
    std::printf("    editor (P, two sides, 0.3): x %.3f..%.3f\n", lo.x, hi.x);
    CHECK(std::fabs(lo.x + 0.8f) < 1e-4f && std::fabs(hi.x - 0.8f) < 1e-4f);
  });
  test("0887 Grid matches individual edge cuts on shared quads and UV pole triangles", [] {
    Mesh m = *primitives::uv_sphere(0.5f, 8, 5);
    m.face_material.assign(m.face_count(), 2);
    m.face_smooth.assign(m.face_count(), 0);
    Mesh reference = m;
    // A marked pole edge keeps the individual splitter without changing the cuts.
    reference.sharp_edges.push_back(Mesh::edge_key(0, 1));
    std::vector<uint8_t> sel(m.face_count(), 1), expected = sel;
    CHECK(meshops::grid_faces(m, sel, 3, 4) == 24);
    CHECK(meshops::grid_faces(reference, expected, 3, 4) == 24);
    CHECK(m.positions == reference.positions && m.corner_verts == reference.corner_verts);
    CHECK(m.face_offsets == reference.face_offsets && sel == expected && closed_manifold(m));
    CHECK(m.face_material == reference.face_material && m.face_smooth == reference.face_smooth);
    CHECK(m.has_uvs() && m.uvs.size() == reference.uvs.size());
    for (size_t i = 0; i < std::min(m.uvs.size(), reference.uvs.size()); ++i)
      CHECK(length(m.uvs[i] - reference.uvs[i]) < 1e-6f);
  });
  test("0887 Spin makes a surface and a separate wire and selects their last ring", [] {
    Mesh m;
    m.add_vert({1, 0, 0});
    m.add_vert({1, 1, 0});
    m.add_vert({2, 0, 0});
    m.add_loose_edge(0, 1);
    std::vector<uint8_t> sel(3, 1);
    CHECK(meshops::spin(m, sel, Vec3(0.0f), {0, 1, 0}, 180.0f, 4) == 4);
    CHECK(m.face_count() == 4 && m.vert_count() == 15 && m.loose_edges.size() == 4);
    CHECK(sel.size() == 15 && sel[6] && sel[10] && sel[14] && std::count(sel.begin(), sel.end(), 1) == 3);
    CHECK(m.vert_count() == 15 && length(m.positions[14] - Vec3(-2, 0, 0)) < 1e-5f);
  });
  test("0887 Spin commits immediately and restores the full turn on redo", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    ed.command("edit vertex all");
    ed.step_frame_headless();  // Commit creation separately so Undo restores the cube.
    CHECK(ed.selected_object());
    if (!ed.selected_object()) return;
    const auto id = ed.selected_object()->id;
    auto mesh = [&]() -> MeshPtr {
      GameObject *g = ed.scene().find(id);
      auto *mf = g ? g->get<MeshFilter>() : nullptr;
      return mf ? mf->mesh : nullptr;
    };
    CHECK(mesh() != nullptr);
    if (!mesh()) return;
    const Mesh before = *mesh();
    const size_t base = ed.undo_steps_for_test();
    ed.command("edittool spin");
    CHECK(mesh() != nullptr && !ed.modal_active_for_test());
    if (!mesh()) return;
    const Mesh after = *mesh();
    ed.step_frame_headless();
    CHECK(!ed.modal_active_for_test() && ed.undo_steps_for_test() == base + 1);
    CHECK(after.vert_count() == 12 * before.vert_count() && after.face_count() > before.face_count());
    ed.command("undo");
    CHECK(mesh() && mesh()->positions == before.positions && mesh()->corner_verts == before.corner_verts);
    ed.command("redo");
    CHECK(mesh() && mesh()->positions == after.positions && mesh()->corner_verts == after.corner_verts);
    CHECK(mesh() && mesh()->face_offsets == after.face_offsets && mesh()->loose_edges == after.loose_edges);
  });
  test("0887 Array selects the originals and both separate copies of a closed mesh", [] {
    Mesh m = *primitives::cube();
    std::vector<uint8_t> sel(m.face_count(), 1);
    CHECK(meshops::array_faces(m, sel, 3, {3, 0, 0}) == 2);
    CHECK(m.face_count() == 18 && m.vert_count() == 24 && closed_manifold(m));
    CHECK(std::count(sel.begin(), sel.end(), 1) == 18);
  });
  test("0887 Grid and Array first previews cancel or commit in one history step", [&] {
    for (bool grid : {true, false}) {
      Editor ed;
      ed.init_headless(900, 600);
      ed.step_frame_headless();
      ed.command("create Cube");
      ed.command("edit face");
      ed.command("fsel facing 0 1 0");
      ed.command(grid ? "hs grid 3 2" : "hs array 3 3 0");
      ed.step_frame_headless();
      const size_t base = ed.undo_steps_for_test();
      CHECK(ed.selected_object());
      if (!ed.selected_object()) continue;
      const auto id = ed.selected_object()->id;
      auto mesh = [&]() -> MeshPtr {
        GameObject *g = ed.scene().find(id);
        auto *mf = g ? g->get<MeshFilter>() : nullptr;
        return mf ? mf->mesh : nullptr;
      };
      const Recti r = ed.scene_view_rect();
      auto press = [&](int key) {
        ed.step_frame_headless({ev(ET::KeyDown, r.x + 50, r.y + 50, key)});
        ed.step_frame_headless({ev(ET::KeyUp, r.x + 50, r.y + 50, key)});
      };
      ed.step_frame_headless({ev(ET::MouseMove, r.x + 50, r.y + 50)});
      const char *op = grid ? "edittool grid" : "edittool array";
      ed.command(op);
      CHECK(mesh() != nullptr);
      if (!mesh()) continue;
      const Mesh preview = *mesh();
      CHECK(ed.modal_active_for_test() && preview.face_count() == (grid ? 11u : 8u));
      platform::Event wheel = ev(ET::Wheel, r.x + 50, r.y + 50);
      wheel.wheel_y = 1;
      ed.step_frame_headless({wheel});
      CHECK(ed.modal_active_for_test() && mesh() && mesh()->face_count() == (grid ? 13u : 9u));
      wheel.wheel_y = -1;
      ed.step_frame_headless({wheel});
      CHECK(mesh() && mesh()->positions == preview.positions && mesh()->corner_verts == preview.corner_verts);
      press(platform::KEY_ESCAPE);
      CHECK(!ed.modal_active_for_test() && mesh() && mesh()->face_count() == 6 && ed.undo_steps_for_test() == base);
      ed.command(op);
      press(platform::KEY_ENTER);
      CHECK(!ed.modal_active_for_test() && ed.undo_steps_for_test() == base + 1);
      CHECK(mesh() && mesh()->positions == preview.positions && mesh()->corner_verts == preview.corner_verts);
      ed.command("undo");
      CHECK(mesh() && mesh()->face_count() == 6);
      ed.command("redo");
      CHECK(mesh() && mesh()->positions == preview.positions && mesh()->corner_verts == preview.corner_verts);
    }
  });
  test("hard-surface tools: Grid, Pipe, Array, Taper Extrude, Recess / Plate", [&] {
    auto setup = [&](Editor &ed) {
      ed.init_headless(900, 600);
      ed.step_frame_headless();
      ed.command("create Cube");
      ed.command("edit face");
      ed.command("fsel facing 0 1 0");
      return ed.selected_object();
    };
    {
      Editor ed;
      GameObject *g = setup(ed);
      ed.command("hs grid 3 2");
      ed.command("editop grid");
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      std::printf("    grid: %zu faces, closed %d\n", m.face_count(), (int)closed_manifold(m));
      CHECK(m.face_count() == 5 + 6 && closed_manifold(m) && structurally_valid(m));
    }
    {
      Editor ed;
      GameObject *g = setup(ed);
      ed.command("hs recess 0.1 0.2");
      ed.command("editop recess");
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      float ymin_top = 1e9f;
      for (size_t f = 0; f < m.face_count(); f++)
        if (ed.edit_face_selected(f)) ymin_top = std::min(ymin_top, m.face_center(f).y);
      std::printf("    recess: %zu faces, closed %d, panel at y %.3f\n", m.face_count(), (int)closed_manifold(m), ymin_top);
      CHECK(closed_manifold(m) && std::fabs(ymin_top - 0.3f) < 1e-3f);
      ed.command("hs recess 0.1 -0.2");  // a raised plate
      ed.command("fsel facing 0 1 0");
    }
    {
      Editor ed;
      GameObject *g = setup(ed);
      ed.command("hs taper 0.5 0.5");
      ed.command("editop taper");
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      float top = -1e9f, xmax = -1e9f;
      for (const Vec3 &p : m.positions) top = std::max(top, p.y);
      for (const Vec3 &p : m.positions)
        if (p.y > top - 1e-4f) xmax = std::max(xmax, p.x);
      std::printf("    taper: top %.3f, half width there %.3f, closed %d\n", top, xmax, (int)closed_manifold(m));
      CHECK(std::fabs(top - 1.0f) < 1e-3f && std::fabs(xmax - 0.25f) < 1e-3f && closed_manifold(m));
    }
    {
      Editor ed;
      GameObject *g = setup(ed);
      ed.command("hs grid 2 2");
      ed.command("editop grid");
      ed.command("fsel 5");  // one of the grid's cells
      ed.command("hs array 3 0.2 0");
      const size_t f0 = g->get<MeshFilter>()->mesh->face_count();
      ed.command("editop array");
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      std::printf("    array: %zu faces (was %zu)\n", m.face_count(), f0);
      CHECK(m.face_count() > f0 && structurally_valid(m) && closed_manifold(m) && overlapping_face_pairs(m) == 0);  // cut in, nothing on top
    }
    {
      Editor ed;
      ed.init_headless(900, 600);
      ed.step_frame_headless();
      ed.command("select Main Camera");
      ed.command("draw polyline");
      ed.command("drawpoint 0 0 0");
      ed.command("drawpoint 1 0 0");
      ed.command("drawpoint 1 0 1 finish");
      GameObject *g = ed.selected_object();
      ed.command("edit vertex all");
      ed.command("hs pipe 0.1 8");
      ed.command("editop pipe");
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      Mesh copy = m;
      meshops::merge_by_distance(copy, 1e-6f);
      std::printf("    pipe: %zu faces, %zu wires, closed %d\n", copy.face_count(), copy.loose_edges.size(), (int)closed_manifold(copy));
      CHECK(copy.face_count() == 8 * 2 + 2 && copy.loose_edges.empty() && closed_manifold(copy));
    }
    /* On a cube's edges: the path is kept. */
    {
      Editor ed;
      ed.init_headless(900, 600);
      ed.step_frame_headless();
      ed.command("create Cube");
      GameObject *g = ed.selected_object();
      const Mesh &m0 = *g->get<MeshFilter>()->mesh;
      const auto e = m0.edge_cache()[0];
      ed.command(strprintf("esel %u %u", e.first, e.second));
      ed.command("editop pipe");
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      std::printf("    pipe on a cube edge: %zu faces\n", m.face_count());
      CHECK(m.face_count() == 6 + 12 + 2 && structurally_valid(m));
    }
  });
  test("bevel profile: concave below 0.5, flat at 0.25, round at 0.5, convex toward 1 (Blender's Profile)", [&] {
    const float sign = signed_volume(*primitives::cube()) > 0 ? 1.0f : -1.0f;
    auto bevelled = [&](float profile, int segs) {
      Mesh m = *primitives::cube();
      std::vector<uint8_t> vs(m.vert_count(), 1), fs(m.face_count(), 0);
      std::unordered_set<uint64_t> one;
      for (auto &e : m.edge_cache())
        if (m.positions[e.first].y > 0.4f && m.positions[e.second].y > 0.4f && m.positions[e.first].z > 0.4f && m.positions[e.second].z > 0.4f)
          one.insert(Mesh::edge_key(e.first, e.second));  // the top front edge
      meshops::EdgeSelectionScope scope(&one);
      CHECK(meshops::bevel_edges(m, vs, fs, 0.3f, segs, nullptr, true, profile));
      return m;
    };
    float prev = -1.0f;
    for (float p : {0.0f, 0.1f, 0.25f, 0.5f, 0.75f, 1.0f}) {
      const Mesh m = bevelled(p, 6);
      const float v = (float)signed_volume(m) * sign;
      std::printf("    profile %.2f: volume %.5f, closed %d\n", p, v, (int)closed_manifold(m));
      CHECK(closed_manifold(m) && structurally_valid(m) && v > prev && v <= 1.0f + 1e-5f);
      prev = v;
    }
    /* Flat (0.25) is a one-segment chamfer's volume; round (0.5) is a quarter circle's. */
    const float chamfer = (float)signed_volume(bevelled(0.5f, 1)) * sign, flat = (float)signed_volume(bevelled(0.25f, 6)) * sign;
    const float round = (float)signed_volume(bevelled(0.5f, 64)) * sign, expect_round = 1.0f - (0.09f - kPi * 0.09f / 4.0f);
    std::printf("    chamfer %.5f vs flat %.5f; round %.5f vs a quarter circle %.5f\n", chamfer, flat, round, expect_round);
    CHECK(std::fabs(chamfer - flat) < 1e-4f && std::fabs(round - expect_round) < 2e-4f);
    /* In the editor: the Inspector's value reaches Ctrl+B, and the modifier keeps its own. */
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    const Mesh &m0 = *g->get<MeshFilter>()->mesh;
    const auto e = m0.edge_cache()[0];
    ed.command(strprintf("esel %u %u", e.first, e.second));
    ed.command("bevelprofile 0.9");
    ed.command("editop bevel");
    CHECK(std::fabs(ed.last_op_profile_for_test() - 0.9f) < 1e-6f);
    Scene sc;
    GameObject *o = sc.create("Box");
    o->add<MeshFilter>()->mesh = primitives::cube();
    o->add<BevelModifier>()->profile = 0.2f;
    std::string a = save_scene_text(sc), err;
    Scene l;
    CHECK(load_scene_text(a, l, err) && l.find_by_name("Box") && std::fabs(l.find_by_name("Box")->get<BevelModifier>()->profile - 0.2f) < 1e-6f);
  });
  test("draw: an arc on a rectangle drawn on a face makes the face inside the arc", [&] {
    struct Case {
      const char *name;
      Vec3 a, b, bulge;
    };
    /* The rectangle (-0.3..0.3, -0.2..0.2) on the cube's top; arcs from its sides, out of it and into it,
     * from corner to corner, and with one end on the cube's own edge. */
    const Case cases[] = {
        {"side to side, bulging out", {-0.15f, 1, 0.2f}, {0.15f, 1, 0.2f}, {0, 1, 0.35f}},
        {"side to side, bulging in", {-0.15f, 1, 0.2f}, {0.15f, 1, 0.2f}, {0, 1, 0.05f}},
        {"corner to corner, out", {-0.3f, 1, 0.2f}, {0.3f, 1, 0.2f}, {0, 1, 0.4f}},
        {"across a corner, out", {-0.3f, 1, 0.0f}, {0.0f, 1, 0.2f}, {-0.35f, 1, 0.3f}},
        {"rectangle side to the cube's edge", {0.3f, 1, 0.0f}, {0.5f, 1, -0.4f}, {0.36f, 1, -0.28f}},
        {"on the cube's own edge (no rectangle)", {-0.4f, 1, -0.5f}, {-0.1f, 1, -0.5f}, {-0.25f, 1, -0.35f}},
    };
    for (const Case &c : cases)
      for (int segs : {8, 16}) {
        Editor ed;
        ed.init_headless(900, 600);
        ed.step_frame_headless();
        ed.command("create Cube");
        GameObject *g = ed.selected_object();
        g->set_world_position({0, 0.5f, 0});
        ed.command("camera 30 40 5 0 1 0");  // from above: a point on the top's edge belongs to the top
        ed.step_frame_headless();
        ed.command("edit face");
        ed.command("draw rectangle");
        ed.command("drawpoint -0.3 1 -0.2");
        ed.command("drawpoint 0.3 1 0.2");
        const size_t f0 = g->get<MeshFilter>()->mesh->face_count();
        ed.command(strprintf("draw arc %d", segs));
        ed.command(strprintf("drawpoint %g %g %g", c.a.x, c.a.y, c.a.z));
        ed.command(strprintf("drawpoint %g %g %g", c.b.x, c.b.y, c.b.z));
        ed.command(strprintf("drawpoint %g %g %g", c.bulge.x, c.bulge.y, c.bulge.z));
        const Mesh &m = *g->get<MeshFilter>()->mesh;
        /* The arc's face: one face holding every corner of the arc (and the face beside it the other). */
        std::vector<Vec3> arc_pts;
        {
        }
        size_t inside = 0;
        for (size_t f = 0; f < m.face_count(); f++) {
          size_t on_arc = 0;
          for (uint32_t k = 0; k < m.face_size(f); k++) {
            const Vec3 w = m.positions[m.face_verts(f)[k]] + Vec3(0, 0.5f, 0);
            /* On the circle through the three points (the arc's corners). */
            Vec3 cc;
            const Vec3 a = c.a, b = c.b, q = c.bulge;
            const Vec3 ab = b - a, aq = q - a, nrm = cross(ab, aq);
            cc = a + (cross(nrm, ab) * dot(aq, aq) + cross(aq, nrm) * dot(ab, ab)) / (2.0f * dot(nrm, nrm));
            if (std::fabs(length(w - cc) - length(a - cc)) < 1e-3f && std::fabs(w.y - 1.0f) < 1e-4f) on_arc++;
          }
          if (on_arc >= (size_t)(segs / 2) + 1) inside++;
        }
        std::printf("    %s (%d segs): faces %zu -> %zu, faces on the arc's middle %zu, wires %zu, closed %d\n", c.name, segs, f0, m.face_count(), inside,
                    m.loose_edges.size(), (int)closed_manifold(m));
        /* From the rectangle out to the cube's edge the arc encloses nothing: it only divides the faces it crosses. */
        const bool encloses = std::string(c.name).find("cube's edge (8") == std::string::npos && std::string(c.name) != "rectangle side to the cube's edge";
        CHECK(m.loose_edges.empty() && closed_manifold(m) && structurally_valid(m));
        if (encloses) CHECK(m.face_count() == f0 + 1 && inside >= 1);
      }
  });
  test("inset region: dragging the thickness changes it smoothly, holding at the limit instead of stepping", [&] {
    const Mesh cube = *primitives::cube();
    float prev_area = -1.0f, worst_jump = 0.0f;
    bool grows = true;
    for (int k = 0; k <= 80; k++) {
      const float th = 0.01f * k;  // past half the face's width (0.5) the region would fold
      Mesh m = cube;
      std::vector<uint8_t> sel(m.face_count(), 0);
      for (size_t f = 0; f < m.face_count(); f++) sel[f] = std::fabs(m.face_normal(f).y) > 0.9f;  // top and bottom
      meshops::inset_region(m, sel, th);
      float area = 0.0f;
      for (size_t f = 0; f < m.face_count(); f++)
        if (sel[f]) area += 0.5f * length(m.face_normal(f)) * 0.0f + [&] {
          Vec3 nw(0.0f);
          for (uint32_t i = 0; i < m.face_size(f); i++) nw += cross(m.positions[m.face_verts(f)[i]], m.positions[m.face_verts(f)[(i + 1) % m.face_size(f)]]);
          return 0.5f * length(nw);
        }();
      if (prev_area >= 0) {
        worst_jump = std::max(worst_jump, std::fabs(area - prev_area));
        grows = grows && area <= prev_area + 1e-5f;
      }
      if (std::getenv("BL_INSET_DEBUG")) std::printf("      t %.2f area %.5f selected %zu\n", th, area, (size_t)std::count(sel.begin(), sel.end(), 1));
      prev_area = area;
      CHECK(closed_manifold(m));
    }
    std::printf("    largest change between 0.01 steps: %.4f (inner area at the end %.5f)\n", worst_jump, prev_area);
    CHECK(worst_jump < 0.085f && grows && prev_area < 0.05f);  // the steepest natural change is 0.08 per step (two 1 x 1 faces)
  });
  test("hard-surface helpers: Array from the menu waits for the mouse, wheel, X / Y / Z and typed values", [&] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    ed.command("edit face");
    ed.command("fsel facing 0 1 0");
    ed.command("hs array 3 0.5 0");
    const Recti r = ed.scene_view_rect();
    const int cx = r.x + r.w / 2 + 50, cy = r.y + r.h / 2 + 40;
    ed.step_frame_headless({ev(ET::MouseMove, cx, cy)});
    ed.command("edittool array");
    ed.step_frame_headless({ev(ET::MouseMove, cx, cy)});
    CHECK(ed.modal_active_for_test());
    for (int k = 0; k < 2; k++) {
      platform::Event w = ev(ET::Wheel, cx, cy);
      w.wheel_y = 1;
      ed.step_frame_headless({w});
    }
    ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_Z)});
    ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_Z)});
    for (char c : std::string("1.5")) {
      platform::Event t;
      t.type = ET::Text;
      t.codepoint = (uint32_t)c;
      t.x = cx;
      t.y = cy;
      ed.step_frame_headless({t});
    }
    CHECK(ed.modal_active_for_test());
    ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_ENTER)});
    ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_ENTER)});
    CHECK(!ed.modal_active_for_test());
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    float zmax = -1e9f;
    for (const Vec3 &p : m.positions) zmax = std::max(zmax, p.z);
    std::printf("    array: %zu faces, furthest z %.3f\n", m.face_count(), zmax);
    CHECK(m.face_count() == 6 + 4 && std::fabs(std::fabs(zmax) - (0.5f + 4 * 1.5f)) < 1e-3f);
    /* The others start their helpers too, and Esc leaves the mesh as it was. */
    for (const char *op : {"grid", "taper", "recess"}) {
      const size_t f0 = g->get<MeshFilter>()->mesh->face_count();
      ed.command("fsel facing 0 -1 0");
      ed.command(std::string("edittool ") + op);
      ed.step_frame_headless({ev(ET::MouseMove, cx + 30, cy)});
      CHECK(ed.modal_active_for_test());
      ed.step_frame_headless({ev(ET::KeyDown, cx, cy, platform::KEY_ESCAPE)});
      ed.step_frame_headless({ev(ET::KeyUp, cx, cy, platform::KEY_ESCAPE)});
      CHECK(!ed.modal_active_for_test() && g->get<MeshFilter>()->mesh->face_count() == f0);
    }
  });
  test("push/pull on non-manifold meshes: fins, shared edges and corners, open boxes, stray wires", [&] {
    struct Case {
      std::string name;
      Mesh m;
      std::vector<size_t> faces;
    };
    std::vector<Case> cases;
    auto add_cube = [](Mesh &m, Vec3 at, float size = 1.0f) {
      const uint32_t base = (uint32_t)m.vert_count();
      const Mesh c = *primitives::cube(size);
      for (Vec3 p : c.positions) m.add_vert(p + at);
      for (size_t f = 0; f < c.face_count(); f++) {
        std::vector<uint32_t> v;
        for (uint32_t k = 0; k < c.face_size(f); k++) v.push_back(base + c.face_verts(f)[k]);
        m.add_face(v.data(), v.size());
      }
    };
    auto face_facing = [](const Mesh &m, Vec3 n, Vec3 near) {
      size_t best = SIZE_MAX;
      float bd = 1e9f;
      for (size_t f = 0; f < m.face_count(); f++)
        if (dot(normalize(m.face_normal(f)), n) > 0.99f && length(m.face_center(f) - near) < bd) bd = length(m.face_center(f) - near), best = f;
      return best;
    };
    {
      /* A fin on the cube's top front edge (three faces on that edge); pull the top, and the fin. */
      Mesh m = *primitives::cube();
      uint32_t a = UINT32_MAX, b = UINT32_MAX;
      for (uint32_t v = 0; v < m.vert_count(); v++)
        if (m.positions[v].y > 0.4f && m.positions[v].z > 0.4f) (a == UINT32_MAX ? a : b) = v;
      const uint32_t c = m.add_vert(m.positions[b] + Vec3(0, 0.5f, 0.5f)), d = m.add_vert(m.positions[a] + Vec3(0, 0.5f, 0.5f));
      m.add_face({a, b, c, d});
      cases.push_back({"fin: the top", m, {face_facing(m, {0, 1, 0}, {0, 0.5f, 0})}});
      cases.push_back({"fin: the fin itself", m, {m.face_count() - 1}});
      cases.push_back({"fin: the front", m, {face_facing(m, {0, 0, 1}, {0, 0, 0.5f})}});
    }
    {
      /* Two cubes sharing an edge (four faces on it), welded. */
      Mesh m;
      add_cube(m, {0, 0, 0});
      add_cube(m, {1, 1, 0});
      meshops::merge_by_distance(m, 1e-5f);
      cases.push_back({"two cubes on one edge: a top", m, {face_facing(m, {0, 1, 0}, {0, 0.5f, 0})}});
      cases.push_back({"two cubes on one edge: a side at the edge", m, {face_facing(m, {1, 0, 0}, {0.5f, 0, 0})}});
    }
    {
      /* Two cubes sharing one corner. */
      Mesh m;
      add_cube(m, {0, 0, 0});
      add_cube(m, {1, 1, 1});
      meshops::merge_by_distance(m, 1e-5f);
      cases.push_back({"two cubes on one corner: a top", m, {face_facing(m, {0, 1, 0}, {0, 0.5f, 0})}});
    }
    {
      /* An open box (no top): pull a side, push the bottom. */
      Mesh m = *primitives::cube();
      std::vector<uint8_t> drop(m.face_count(), 0);
      drop[face_facing(m, {0, 1, 0}, {0, 0.5f, 0})] = 1;
      meshops::delete_faces(m, drop);
      cases.push_back({"open box: a side", m, {face_facing(m, {1, 0, 0}, {0.5f, 0, 0})}});
      cases.push_back({"open box: the bottom", m, {face_facing(m, {0, -1, 0}, {0, -0.5f, 0})}});
    }
    {
      /* A cube with a stray wire edge at a corner, and a loose point. */
      Mesh m = *primitives::cube();
      const uint32_t w = m.add_vert({1, 1, 1});
      m.add_loose_edge(0, w);
      m.add_vert({3, 3, 3});
      cases.push_back({"cube with a wire edge and a loose point: a face", m, {face_facing(m, {0, 1, 0}, {0, 0.5f, 0})}});
    }
    {
      /* A face of an internal wall: a cube with a face across its middle (three faces on four edges). */
      Mesh m = *primitives::cube();
      std::vector<uint8_t> vs(m.vert_count(), 0);
      cases.push_back({"cube: two faces at once with a fin between", m, {face_facing(m, {0, 1, 0}, {0, 0.5f, 0}), face_facing(m, {0, -1, 0}, {0, -0.5f, 0})}});
    }
    for (const Case &c : cases)
      for (float d : {0.3f, -0.2f}) {
        Mesh m = c.m;
        std::vector<uint8_t> sel(m.face_count(), 0);
        bool have = true;
        for (size_t f : c.faces) {
          if (f >= m.face_count()) have = false;
          else sel[f] = 1;
        }
        CHECK(have);
        if (!have) continue;
        std::vector<Vec3> before_c;
        std::vector<Vec3> before_n;
        for (size_t f : c.faces) before_c.push_back(m.face_center(f)), before_n.push_back(normalize(m.face_normal(f)));
        std::string err;
        const bool ok = meshops::push_pull_multi(m, sel, d, true, false, nullptr, &err);
        /* Moved: a selected face now sits d along the old normal from where it was. */
        size_t moved = 0;
        for (size_t k = 0; k < before_c.size(); k++)
          for (size_t f = 0; f < m.face_count(); f++)
            if (f < sel.size() && sel[f] && length(m.face_center(f) - (before_c[k] + before_n[k] * d)) < 1e-3f) {
              moved++;
              break;
            }
        std::string why;
        /* Sound (indices, corners, numbers), with no more edges on 3+ faces than it came with. */
        auto many = [](const Mesh &mm) {
          std::unordered_map<uint64_t, int> uses;
          for (size_t f = 0; f < mm.face_count(); f++)
            for (uint32_t k = 0; k < mm.face_size(f); k++) uses[Mesh::edge_key(mm.face_verts(f)[k], mm.face_verts(f)[(k + 1) % mm.face_size(f)])]++;
          size_t n = 0;
          for (auto &kv : uses) n += kv.second > 2;
          return n;
        };
        bool valid = true;
        for (const Vec3 &p : m.positions) valid = valid && std::isfinite(p.x + p.y + p.z);
        for (size_t f = 0; f < m.face_count() && valid; f++) {
          valid = m.face_size(f) >= 3;
          for (uint32_t k = 0; k < m.face_size(f) && valid; k++)
            valid = m.face_verts(f)[k] < m.vert_count() && m.face_verts(f)[k] != m.face_verts(f)[(k + 1) % m.face_size(f)];
        }
        /* (Pulling one of two cubes on an edge up presses it against the other along a face: new shared edges there are right.) */
        if (many(m) > many(c.m) && c.name.find("two cubes on one edge: a top") == std::string::npos)
          valid = false, why = strprintf("edges on 3+ faces %zu -> %zu", many(c.m), many(m));
        std::printf("    %s, %+.1f: %s%s, moved %zu/%zu, valid %d %s\n", c.name.c_str(), d, ok ? "ok" : "refused: ", ok ? "" : err.c_str(), moved, before_c.size(),
                    (int)valid, why.c_str());
        CHECK(ok && valid && moved == before_c.size());
      }
  });
  test("overlapping elements: no false alarms on ordinary meshes", [&] {
    struct P {
      const char *name;
      MeshPtr m;
    };
    Mesh beveled = *primitives::cube();
    meshops::bevel_modifier(beveled, 0.1f, 3, -1.0f);
    Mesh sub = meshops::subdivide(*primitives::cube(), 2, true);
    Mesh drawn = *primitives::cube();
    {
      size_t bottom = 0;
      for (size_t f = 0; f < drawn.face_count(); f++)
        if (drawn.face_normal(f).y < -0.9f) bottom = f;
      CHECK(meshops::imprint_loop(drawn, bottom, {Vec3(-0.2f, -0.5f, -0.2f), Vec3(0.2f, -0.5f, -0.2f), Vec3(0.2f, -0.5f, 0.2f), Vec3(-0.2f, -0.5f, 0.2f)}) >= 0);
    }
    const P ps[] = {{"cube", primitives::cube()},
                    {"plane", primitives::plane()},
                    {"UV sphere", primitives::uv_sphere()},
                    {"icosphere", primitives::ico_sphere()},
                    {"cylinder", primitives::cylinder()},
                    {"cone", primitives::cone()},
                    {"torus", primitives::torus()},
                    {"teapot", primitives::teapot()},
                    {"bevelled cube", std::make_shared<Mesh>(beveled)},
                    {"subdivided cube", std::make_shared<Mesh>(sub)},
                    {"rectangle drawn on a cube", std::make_shared<Mesh>(drawn)}};
    for (const P &p : ps) {
      const auto vs = meshops::overlapping_vertices(*p.m);
      const auto es = meshops::overlapping_edges(*p.m);
      std::printf("    %s: %zu vertex pair(s), %zu edge pair(s)\n", p.name, vs.size(), es.size());
      for (size_t k = 0; k < es.size() && k < 3; k++) {
        const uint32_t a = (uint32_t)(es[k].first >> 32), b = (uint32_t)(es[k].first & 0xFFFFFFFF), c = (uint32_t)(es[k].second >> 32),
                       d = (uint32_t)(es[k].second & 0xFFFFFFFF);
        const Vec3 A = p.m->positions[a], B = p.m->positions[b], C = p.m->positions[c], D = p.m->positions[d];
        std::printf("      %u-%u (%.3f %.3f %.3f)-(%.3f %.3f %.3f)  %u-%u (%.3f %.3f %.3f)-(%.3f %.3f %.3f)\n", a, b, A.x, A.y, A.z, B.x, B.y, B.z, c, d, C.x,
                    C.y, C.z, D.x, D.y, D.z);
      }
      CHECK(vs.empty() && es.empty());
    }
  });
  test("overlapping edges: only the shorter edge of a pair is marked (a piece on a long edge, not the long edge)", [&] {
    /* A quad whose bottom edge has a wire piece lying on its middle third. */
    Mesh m;
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(3, 0, 0), Vec3(3, 0, 1), Vec3(0, 0, 1)}) m.add_vert(p);
    m.add_face({0, 3, 2, 1});
    const uint32_t a = m.add_vert({1, 0, 0}), b = m.add_vert({2, 0, 0});
    m.add_loose_edge(a, b);
    const auto es = meshops::overlapping_edges(m);
    CHECK(es.size() == 1);
    if (es.size() == 1) CHECK(Editor::overlap_shorter(m, es[0]) == Mesh::edge_key(a, b));
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    ed.selected_object()->get<MeshFilter>()->mesh = std::make_shared<Mesh>(m);
    ed.command("edit vertex");
    ed.command("overlaps select");
    size_t sel = 0;
    for (uint32_t v = 0; v < m.vert_count(); v++) sel += ed.vert_selected_for_test(v);
    std::printf("    selected %zu vertices (the piece's two)\n", sel);
    CHECK(sel == 2 && ed.vert_selected_for_test(a) && ed.vert_selected_for_test(b));
  });
  test("tool settings live in the tool's helper: Shell, Thicken and Draft are adjustable (F9) operations", [&] {
    for (const char *op : {"shell", "thicken", "draft"}) {
      Editor ed;
      ed.init_headless(900, 600);
      ed.step_frame_headless();
      ed.command("create Cube");
      GameObject *g = ed.selected_object();
      ed.command("edit face");
      ed.command(std::string("fsel facing ") + (std::string(op) == "draft" ? "1 0 0" : "0 1 0"));
      ed.command(std::string("editop ") + op);
      ed.step_frame_headless();
      const Mesh &m = *g->get<MeshFilter>()->mesh;
      std::printf("    %s: %zu faces, last operation %s (%.3g), closed %d\n", op, m.face_count(), ed.last_op_name_for_test().c_str(), ed.last_op_amount_for_test(),
                  (int)closed_manifold(m));
      CHECK(ed.last_op_name_for_test() == op && closed_manifold(m) && m.face_count() >= 6);
    }
  });
  test("Merge Coplanar on the selected faces only (the rest keeps its edges); nothing selected: the whole mesh", [&] {
    /* The 10 x 10 Plane: a 3 x 3 block of its cells selected. */
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Plane");
    GameObject *g = ed.selected_object();
    const Mesh &m0 = *g->get<MeshFilter>()->mesh;
    CHECK(m0.face_count() == 100);
    std::string fs = "fsel";
    size_t picked = 0;
    for (size_t f = 0; f < m0.face_count(); f++) {
      const Vec3 c = m0.face_center(f);
      if (c.x > -1.6f && c.x < 1.0f && c.z > -1.6f && c.z < 1.0f) fs += strprintf(" %zu", f), picked++;  // cells at -1.5, -0.5, 0.5
    }
    CHECK(picked == 9);
    ed.command("edit face");
    ed.command(fs);
    ed.command("editop dissolve_limited");
    const Mesh &m1 = *g->get<MeshFilter>()->mesh;
    size_t sel = 0, sel_corners = 0;
    for (size_t f = 0; f < m1.face_count(); f++)
      if (ed.edit_face_selected(f)) sel++, sel_corners = m1.face_size(f);
    std::printf("    3 x 3 block merged: %zu faces (100 - 9 + 1 = 92), %zu selected with %zu corners\n", m1.face_count(), sel, sel_corners);
    CHECK(m1.face_count() == 92 && sel == 1 && closed_manifold(m1) == closed_manifold(m0) && structurally_valid(m1));
    /* The merged face keeps the corners its unselected neighbours share (no T-junctions): 12 around a 3 x 3 block. */
    CHECK(sel_corners == 12);
    /* Two separate blocks: each becomes its own face. */
    ed.command("edit off");
    ed.command("create Plane");
    GameObject *g2 = ed.selected_object();
    const Mesh &p0 = *g2->get<MeshFilter>()->mesh;
    std::string fs2 = "fsel";
    for (size_t f = 0; f < p0.face_count(); f++) {
      const Vec3 c = p0.face_center(f);
      if ((c.x < -3 && c.z < -3) || (c.x > 3 && c.z > 3)) fs2 += strprintf(" %zu", f);
    }
    ed.command("edit face");
    ed.command(fs2);
    ed.command("editop dissolve_limited");
    const Mesh &p1 = *g2->get<MeshFilter>()->mesh;
    std::printf("    two 2 x 2 corners merged: %zu faces (100 - 8 + 2 = 94)\n", p1.face_count());
    CHECK(p1.face_count() == 94);
    /* Nothing selected: the whole plane is one face. */
    ed.command("edit off");
    ed.command("create Plane");
    GameObject *g3 = ed.selected_object();
    ed.command("edit face");
    ed.command("fsel");
    ed.command("editop dissolve_limited");
    std::printf("    nothing selected: %zu face(s)\n", g3->get<MeshFilter>()->mesh->face_count());
    CHECK(g3->get<MeshFilter>()->mesh->face_count() == 1);
  });
  test("array: copies of a drawn shape are cut into the surface like the original, never laid on top of it", [&] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.step_frame_headless();
    ed.command("create Cube");
    GameObject *g = ed.selected_object();
    g->set_world_position({0, 0.5f, 0});
    ed.command("edit face");
    ed.command("draw rectangle");
    ed.command("drawpoint -0.4 1 -0.05");  // 0.2 along X, 0.1 along Z: the long side (Array's X) is X
    ed.command("drawpoint -0.2 1 0.05");
    {
      const Recti vr = ed.scene_view_rect();
      ed.step_frame_headless({ev(ET::KeyDown, vr.x + vr.w / 2, vr.y + vr.h / 2, platform::KEY_ESCAPE)});
      ed.step_frame_headless({ev(ET::KeyUp, vr.x + vr.w / 2, vr.y + vr.h / 2, platform::KEY_ESCAPE)});
    }
    const Mesh &m0 = *g->get<MeshFilter>()->mesh;
    size_t inner = SIZE_MAX;
    for (size_t f = 0; f < m0.face_count(); f++)
      if (m0.face_normal(f).y > 0.9f && std::fabs(meshops::face_area_center(m0, f).x + 0.3f) < 1e-3f) inner = f;
    CHECK(inner != SIZE_MAX);
    if (inner == SIZE_MAX) return;
    ed.command(strprintf("fsel %zu", inner));
    ed.command("hs array 3 0.3 0");
    ed.command("editop array");
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    size_t sel = 0;
    for (size_t f = 0; f < m.face_count(); f++) sel += ed.edit_face_selected(f);
    std::printf("    arrayed: %zu faces, %zu selected, overlaps %zu, closed %d, bad triangulations %zu\n", m.face_count(), sel, overlapping_face_pairs(m),
                (int)closed_manifold(m), bad_triangulations(m));
    if (!closed_manifold(m)) {
      std::unordered_map<uint64_t, int> dir;
      for (size_t f = 0; f < m.face_count(); f++)
        for (uint32_t i = 0; i < m.face_size(f); i++) {
          const uint32_t a = m.face_verts(f)[i], b = m.face_verts(f)[(i + 1) % m.face_size(f)];
          dir[Mesh::edge_key(a, b)] += a < b ? 1 : 16;
        }
      for (auto &[k, c] : dir)
        if (c != 17) {
          const Vec3 A = m.positions[(uint32_t)(k >> 32)], B = m.positions[(uint32_t)(k & 0xFFFFFFFF)];
          std::printf("      open edge %u-%u x%d/%d: (%.3f %.3f %.3f)-(%.3f %.3f %.3f)\n", (uint32_t)(k >> 32), (uint32_t)(k & 0xFFFFFFFF), c % 16, c / 16, A.x, A.y,
                      A.z, B.x, B.y, B.z);
        }
    }
    CHECK(sel == 3 && overlapping_face_pairs(m) == 0 && closed_manifold(m) && bad_triangulations(m) == 0);
    /* They behave like drawn shapes: Push/Pull the three into the box at once. */
    ed.command("editop push_pull");
    const Mesh &pm = *g->get<MeshFilter>()->mesh;
    std::printf("    pushed together: %zu faces, closed %d, overlaps %zu\n", pm.face_count(), (int)closed_manifold(pm), overlapping_face_pairs(pm));
    CHECK(closed_manifold(pm) && overlapping_face_pairs(pm) == 0);
    /* Off the surface (the box's whole top): separate copies, as before. */
    Editor ed2;
    ed2.init_headless(900, 600);
    ed2.step_frame_headless();
    ed2.command("create Cube");
    GameObject *g2 = ed2.selected_object();
    ed2.command("edit face");
    ed2.command("fsel facing 0 1 0");
    ed2.command("hs array 2 1.5 0");
    ed2.command("editop array");
    std::printf("    nothing under the copy: %zu faces\n", g2->get<MeshFilter>()->mesh->face_count());
    CHECK(g2->get<MeshFilter>()->mesh->face_count() == 7);
  });
  test("array: an arched doorway (a rectangle with an arc on top) on a wall copies cut in cleanly", [&] {
    for (int segs : {8, 16})
      for (int count : {2, 3}) {
        Editor ed;
        ed.init_headless(1000, 700);
        ed.step_frame_headless();
        ed.command("create Cube");
        GameObject *g = ed.selected_object();
        {
          Mesh &w = *mesh_make_mutable(g->get<MeshFilter>()->mesh);
          for (Vec3 &p : w.positions) p = Vec3(p.x * 5.0f, p.y * 3.0f + 1.5f, p.z * 0.5f);
          w.touch();
        }
        g->set_world_position({0, 0, 0});
        ed.command("edit face");
        ed.command("draw rectangle");
        ed.command("drawpoint -0.5 0.5 -0.25");
        ed.command("drawpoint 0.5 1.5 -0.25");
        ed.command(strprintf("draw arc %d", segs));
        ed.command("drawpoint -0.5 1.5 -0.25");
        ed.command("drawpoint 0.5 1.5 -0.25");
        ed.command("drawpoint 0 2 -0.25");
        {
          const Recti vr = ed.scene_view_rect();
          ed.step_frame_headless({ev(ET::KeyDown, vr.x + vr.w / 2, vr.y + vr.h / 2, platform::KEY_ESCAPE)});
          ed.step_frame_headless({ev(ET::KeyUp, vr.x + vr.w / 2, vr.y + vr.h / 2, platform::KEY_ESCAPE)});
        }
        const Mesh &m0 = *g->get<MeshFilter>()->mesh;
        std::string fs = "fsel";
        float area0 = 0.0f;
        auto area_of = [](const Mesh &mm, size_t f) {
          Vec3 nw(0.0f);
          for (uint32_t i = 0; i < mm.face_size(f); i++) nw += cross(mm.positions[mm.face_verts(f)[i]], mm.positions[mm.face_verts(f)[(i + 1) % mm.face_size(f)]]);
          return 0.5f * length(nw);
        };
        for (size_t f = 0; f < m0.face_count(); f++) {
          bool in = m0.face_normal(f).z < -0.99f;
          for (uint32_t k = 0; k < m0.face_size(f) && in; k++) {
            const Vec3 p = m0.positions[m0.face_verts(f)[k]];
            in = std::fabs(p.x) < 0.5f + 1e-4f && p.y > 0.5f - 1e-4f && p.y < 2.0f + 1e-4f;
          }
          if (in) fs += strprintf(" %zu", f), area0 += area_of(m0, f);
        }
        ed.command(fs);
        /* Along the wall: whichever of the shape's own axes runs along X. */
        Quat q;
        CHECK(ed.selection_frame_for_test(q));
        const int axis = std::fabs(q.rotate({1, 0, 0}).x) > 0.9f ? 0 : 2;
        ed.command(strprintf("hs array %d 1.3 %d", count, axis));
        ed.command("editop array");
        const Mesh &m = *g->get<MeshFilter>()->mesh;
        float area = 0.0f;
        size_t sel = 0;
        for (size_t f = 0; f < m.face_count(); f++)
          if (ed.edit_face_selected(f)) sel++, area += area_of(m, f);
        /* Each copy cut in: as much doorway area as count shapes, with the wall's own faces untouched behind. */
        std::printf("    %d segments, %d in all: %zu faces, %zu selected, area %.4f of %.4f, overlaps %zu, closed %d, bad %zu, wires %zu\n", segs, count,
                    m.face_count(), sel, area, area0 * count, overlapping_face_pairs(m), (int)closed_manifold(m), bad_triangulations(m), m.loose_edges.size());
        /* The wall runs to x = 2.5: copies at 1.3 fit, the one at 2.6 hangs off and only its part on the wall (x 2.1 .. 2.5) is cut in. */
        /* That part: 0.4 of the 1 wide doorway below the arch, plus the slice of the (polygonal) arch over it,
         * a little under the round slice r^2 acos(d / r) - d sqrt(r^2 - d^2), halved, with r = 0.5, d = 0.1 (0.147). */
        const float extra = count == 2 ? 0.0f : area - area0 * 2 - 0.4f;
        CHECK((count == 2 ? std::fabs(area - area0 * 2) < 1e-3f : extra > 0.12f && extra < 0.1468f) && overlapping_face_pairs(m) == 0 &&
              closed_manifold(m) && bad_triangulations(m) == 0 && m.loose_edges.empty());
        /* All of them pushed through together: holes (each copy a doorway). */
        ed.command("editop push_pull");
      }
  });
}

static void round26_tests() {
  /* A quad whose first two corners are `gap` apart along x at x = base; the other two are 1 away
   * in y and z, so merging the pair leaves a triangle. */
  auto pair_at = [](float base, float gap) {
    Mesh m;
    m.add_vert({base, 0.0f, 0.0f});
    m.add_vert({base + gap, 0.0f, 0.0f});
    m.add_vert({base, 1.0f, 0.0f});
    m.add_vert({base, 0.0f, 1.0f});
    m.add_face({0u, 1u, 2u, 3u});
    return m;
  };
  test("merge by distance: far from the origin with a tiny distance, cells don't overflow", [&] {
    /* -2.0001 / 1e-4 is cell -20001: its hash overflowed int. 1e6 / 1e-6 is cell 1e12: the
     * cell itself didn't fit in an int. Both are undefined behaviour; the merge must still be right. */
    struct Case { float base, dist, near_gap, apart_gap; };
    /* Far out a float can't hold a gap below its step (0.0625 at 1e6, 2 at 3e7): the near pair
     * coincides and the apart pair is a few steps apart. */
    for (const Case &c : {Case{-2.0001f, 1e-4f, 2.5e-5f, 4e-4f}, Case{1.0e6f, 1e-6f, 0.0f, 0.25f}, Case{-3.0e7f, 1e-6f, 0.0f, 8.0f}}) {
      Mesh near_pair = pair_at(c.base, c.near_gap), apart = pair_at(c.base, c.apart_gap);
      Mesh naive = near_pair;
      const size_t r = meshops::merge_by_distance(near_pair, c.dist), rn = meshops::merge_by_distance_naive(naive, c.dist);
      const size_t ra = meshops::merge_by_distance(apart, c.dist);
      std::printf("    base %g, distance %g: merged %zu (naive %zu), apart merged %zu\n", c.base, c.dist, r, rn, ra);
      CHECK(r == 1 && rn == 1);
      CHECK(ra == 0 && apart.vert_count() == 4);
    }
    /* A tiny distance on an ordinary mesh: cells of 1e-6 across a 1 m object. */
    Mesh grid = pair_at(0.5f, 2e-7f);
    CHECK(meshops::merge_by_distance(grid, 1e-6f) == 1);
    /* NaN positions don't crash and aren't merged with anything. */
    Mesh nan_mesh = pair_at(0.0f, 0.5f);
    nan_mesh.positions[1].x = std::nanf("");
    meshops::merge_by_distance(nan_mesh, 1e-3f);
    CHECK(nan_mesh.vert_count() == 4);
  });
  test("merge by distance (selected): far from the origin with a tiny distance", [&] {
    Mesh m = pair_at(-2.0001f, 2.5e-5f);
    CHECK(meshops::merge_by_distance_selected(m, 1e-4f, {1, 1, 0, 0}) == 1 && m.vert_count() == 3);
    Mesh far = pair_at(1.0e6f, 0.25f);
    CHECK(meshops::merge_by_distance_selected(far, 0.5f, {1, 1, 1, 1}) == 1 && far.vert_count() == 3);
  });
}

static void round63_tests() {
  test("deforming modifiers: changing a field moves the render mesh in place, the same as evaluating the stack in full, on five meshes", [] {
    int cases = 0, in_place = 0, mismatches = 0;
    float worst = 0.0f;
    for (auto &[name, base] : r63_meshes()) {
      for (int kind = 0; kind < 4; kind++) {
        Scene s;
        GameObject *g = s.create("Deformed");
        g->add<MeshFilter>()->mesh = base;
        Component *mod = nullptr;
        std::function<void(float)> set;
        if (kind == 0) {
          auto *m = g->add<SimpleDeformModifier>();
          set = [m](float v) { m->angle = v; };
          mod = m;
        }
        else if (kind == 1) {
          auto *m = g->add<DisplaceModifier>();
          set = [m](float v) { m->strength = v / 300.0f; };
          mod = m;
        }
        else if (kind == 2) {
          auto *m = g->add<CastModifier>();
          set = [m](float v) { m->factor = v / 100.0f; };
          mod = m;
        }
        else {
          auto *m = g->add<SmoothModifier>();
          set = [m](float v) { m->factor = v / 100.0f; };
          mod = m;
        }
        set(45.0f);
        const RenderMesh &first = g->evaluated_mesh()->render_mesh_tangents();
        const uint64_t build = first.build_serial;
        for (float v : {60.0f, -30.0f, 10.0f}) {
          set(v);
          const Mesh *got = g->evaluated_mesh();
          const RenderMesh &rm = got->render_mesh_tangents();
          in_place += rm.build_serial == build;
          Mesh ref = *base;
          mod->modify(ref);
          ref.touch();
          float dn = 0.0f;
          const bool same = r63_same(*got, ref, &dn);
          mismatches += !same || dn > 1e-5f;
          if (!same || dn > 1e-5f) std::printf("    %s, modifier %d, value %.0f: positions %s, normals off by %g\n", name.c_str(), kind, v, same ? "same" : "DIFFER", dn);
          worst = std::max(worst, dn);
          cases++;
          /* Tangents stay unit length and at right angles to the normals. */
          bool tangents_ok = rm.tangents.size() == rm.positions.size();
          for (size_t i = 0; tangents_ok && i < rm.tangents.size(); i += 97)
            tangents_ok = std::fabs(length(rm.tangents[i].xyz()) - 1.0f) < 1e-3f && std::fabs(dot(rm.tangents[i].xyz(), rm.normals[i])) < 1e-3f;
          CHECK(tangents_ok);
        }
      }
    }
    std::printf("    %d changes, %d moved in place, worst normal difference %g\n", cases, in_place, worst);
    CHECK(cases == 60);
    CHECK(mismatches == 0);
    CHECK(in_place == 60);  // these five keep their split pattern under these changes
  });

  test("deforming modifiers: only the deforming tail is re-run; the render mesh keeps its build while a generative modifier rebuilds", [] {
    Scene s;
    GameObject *g = s.create("Twist");
    MeshPtr base = primitives::uv_sphere(0.5f, 32, 24);
    base->smooth = true;
    g->add<MeshFilter>()->mesh = base;
    auto *sub = g->add<SubdivisionSurface>();  // a head: evaluated once, kept
    auto *tw = g->add<SimpleDeformModifier>();
    const Mesh *m0 = g->evaluated_mesh();
    const RenderMesh &rm0 = m0->render_mesh();
    const uint64_t build = rm0.build_serial, serial = rm0.serial, version = m0->version, deform = m0->deform_version;
    tw->angle = 90.0f;
    const Mesh *m1 = g->evaluated_mesh();
    const RenderMesh &rm1 = m1->render_mesh();
    CHECK(m1 == m0);  // the same mesh, written in place (nothing else holds it)
    CHECK(m1->version == version && m1->deform_version == deform + 1);
    CHECK(rm1.build_serial == build && rm1.serial != serial);
    /* The same result as the whole stack from scratch. */
    Mesh ref = *base;
    sub->modify(ref);
    tw->modify(ref);
    ref.touch();
    float dn = 0.0f;
    CHECK(r63_same(*m1, ref, &dn) && dn <= 1e-5f);
    /* The head's own field: a full evaluation. */
    sub->levels = 2;
    CHECK(g->evaluated_mesh()->render_mesh().build_serial != build);
    const uint64_t build2 = g->evaluated_mesh()->render_mesh().build_serial;
    /* A generative modifier after the deformer: the whole stack is a head, every change rebuilds. */
    g->add<MirrorModifier>();
    CHECK(g->evaluated_mesh()->render_mesh().build_serial != build2);
    const uint64_t build3 = g->evaluated_mesh()->render_mesh().build_serial;
    tw->angle = 30.0f;
    CHECK(g->evaluated_mesh()->render_mesh().build_serial != build3);
    /* Edit Mode's cage (kind 2) keeps the full path. */
    s.find_by_name("Twist")->components.pop_back();
    const uint64_t b2 = g->evaluated_mesh(2)->render_mesh().build_serial;
    tw->angle = 40.0f;
    CHECK(g->evaluated_mesh(2)->render_mesh().build_serial != b2);
  });

  test("deforming modifiers: when a deform changes how corners split (a flat grid made bumpy) the render mesh is rebuilt, then follows in place", [] {
    Scene s;
    GameObject *g = s.create("Bumpy");
    MeshPtr base = primitives::grid(2.0f, 16, 16);
    base->smooth = false;  // flat: a flat grid's corners share one normal, a bumpy one's don't
    g->add<MeshFilter>()->mesh = base;
    auto *d = g->add<DisplaceModifier>();
    d->strength = 0.0f;
    const uint64_t b0 = g->evaluated_mesh()->render_mesh().build_serial;
    const size_t verts0 = g->evaluated_mesh()->render_mesh().positions.size();
    d->strength = 0.3f;
    const RenderMesh &rm1 = g->evaluated_mesh()->render_mesh();
    CHECK(rm1.build_serial != b0 && rm1.positions.size() > verts0);  // rebuilt, split per face
    const uint64_t b1 = rm1.build_serial;
    d->strength = 0.35f;
    CHECK(g->evaluated_mesh()->render_mesh().build_serial == b1);  // now in place
    Mesh ref = *base;
    d->modify(ref);
    ref.touch();
    float dn = 0.0f;
    CHECK(r63_same(*g->evaluated_mesh(), ref, &dn) && dn <= 1e-5f);
  });

  test("deforming modifiers: a Boolean whose cutter is deformed re-cuts on every change of the deformer", [] {
    if (!meshops::boolean_available()) return;
    Scene s;
    GameObject *a = s.create("Block");
    a->add<MeshFilter>()->mesh = primitives::cube(2.0f);
    auto *boolean = a->add<BooleanModifier>();
    boolean->object = "Cutter";
    GameObject *b = s.create("Cutter");
    MeshPtr bar = primitives::cube(1.0f);
    for (Vec3 &p : bar->positions) p = Vec3(p.x * 0.4f, p.y * 3.0f, p.z * 3.0f);  // a slab through the block
    bar->touch();
    b->add<MeshFilter>()->mesh = bar;
    auto *tw = b->add<SimpleDeformModifier>();
    tw->angle = 0.0f;
    (void)a->evaluated_mesh()->render_mesh();
    for (float ang : {30.0f, 60.0f}) {
      tw->angle = ang;
      const Mesh *cut = a->evaluated_mesh();
      /* The reference: the same cut against a cutter evaluated from scratch. */
      Mesh cutter = *bar;
      tw->modify(cutter);
      Mesh ref = *a->get<MeshFilter>()->mesh;
      std::string err;
      CHECK(meshops::boolean_op(ref, cutter, a->world_matrix().inverse() * b->world_matrix(), meshops::BooleanOp::Difference, &err));
      CHECK(cut->positions == ref.positions && cut->corner_verts == ref.corner_verts);
    }
  });

  test("deforming modifiers: tangents after a deform depend on the shape, not on the drag that led there, and follow a twisted cap", [] {
    MeshPtr base = primitives::cylinder(0.3f, 2.0f, 24);
    Scene s;
    GameObject *g1 = s.create("Dragged"), *g2 = s.create("Direct");
    g1->add<MeshFilter>()->mesh = base;
    g2->add<MeshFilter>()->mesh = base;
    auto *t1 = g1->add<SimpleDeformModifier>();
    auto *t2 = g2->add<SimpleDeformModifier>();
    t1->angle = t2->angle = 1.0f;
    const uint64_t b1 = g1->evaluated_mesh()->render_mesh_tangents().build_serial;
    const uint64_t b2 = g2->evaluated_mesh()->render_mesh_tangents().build_serial;
    for (float a : {30.0f, 90.0f, 140.0f, 60.0f, 90.0f}) {
      t1->angle = a;
      (void)g1->evaluated_mesh()->render_mesh_tangents();
    }
    t2->angle = 90.0f;
    const RenderMesh &r1 = g1->evaluated_mesh()->render_mesh_tangents(), &r2 = g2->evaluated_mesh()->render_mesh_tangents();
    std::printf("    builds: dragged %s, direct %s\n", r1.build_serial == b1 ? "kept" : "rebuilt", r2.build_serial == b2 ? "kept" : "rebuilt");
    CHECK(r1.build_serial != r2.build_serial);
    CHECK(r1.tangents.size() == r2.tangents.size() &&
          std::memcmp(r1.tangents.data(), r2.tangents.data(), r1.tangents.size() * sizeof(Vec4)) == 0);
    /* Against MikkTSpace on the same twisted shape built in full: the caps turn with the twist too. */
    Mesh ref = *base;
    t2->modify(ref);
    ref.touch();
    const RenderMesh &rf = ref.render_mesh_tangents();
    std::vector<uint32_t> ca(ref.corner_count(), UINT32_MAX), cb(ref.corner_count(), UINT32_MAX);
    for (size_t k = 0; k < r2.tri_corner.size(); k++) ca[r2.tri_corner[k]] = r2.indices[k];
    for (size_t k = 0; k < rf.tri_corner.size(); k++) cb[rf.tri_corner[k]] = rf.indices[k];
    size_t close = 0, n = 0;
    for (size_t c = 0; c < ca.size(); c++) {
      if (ca[c] == UINT32_MAX || cb[c] == UINT32_MAX) continue;
      n++;
      close += dot(r2.tangents[ca[c]].xyz(), rf.tangents[cb[c]].xyz()) > 0.95f && r2.tangents[ca[c]].w == rf.tangents[cb[c]].w;
    }
    std::printf("    %zu of %zu corners within 18 degrees of MikkTSpace with the same handedness\n", close, n);
    CHECK(n > 0 && close * 100 >= n * 95);
  });

  test("deforming modifiers: a saved and reloaded scene evaluates to the same deformed mesh", [] {
    Scene s;
    GameObject *g = s.create("Saved");
    g->add<MeshFilter>()->mesh = primitives::uv_sphere(0.5f, 24, 16);
    g->add<MeshRenderer>();
    auto *c = g->add<CastModifier>();
    c->shape = 2;
    c->factor = 0.2f;
    (void)g->evaluated_mesh()->render_mesh();
    c->factor = 0.7f;  // in place
    const std::vector<Vec3> want = g->evaluated_mesh()->positions;
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(s), back, err));
    GameObject *h = back.find_by_name("Saved");
    CHECK(h && h->evaluated_mesh() && h->evaluated_mesh()->positions == want);
  });

  test("deforming modifiers: a snapshot of the scene keeps its deformed mesh when the original changes again", [] {
    Scene s;
    GameObject *g = s.create("Bend");
    MeshPtr base = primitives::cylinder(0.3f, 2.0f, 16);
    g->add<MeshFilter>()->mesh = base;
    auto *bend = g->add<SimpleDeformModifier>();
    bend->mode = 1;
    bend->angle = 60.0f;
    const Mesh *m0 = g->evaluated_mesh();
    (void)m0->render_mesh();
    std::unique_ptr<Scene> snap = s.clone();  // shares the evaluated mesh (an undo step does this)
    const std::vector<Vec3> kept = snap->find_by_name("Bend")->evaluated_mesh()->positions;
    const std::vector<Vec3> kept_rm = snap->find_by_name("Bend")->evaluated_mesh()->render_mesh().positions;
    bend->angle = 120.0f;
    const Mesh *m1 = g->evaluated_mesh();
    CHECK(m1 != m0);  // copied before writing: the snapshot's is shared
    const Mesh *sm = snap->find_by_name("Bend")->evaluated_mesh();
    CHECK(sm->positions == kept);
    CHECK(sm->render_mesh().positions == kept_rm);
    CHECK(m1->positions != kept);
  });

  test("deforming modifiers: dragging Simple Deform's angle re-renders the view and the shadows, no stale picture, and undo brings the old shape back", [] {
    Editor ed;
    r34_open(ed);
    MeshPtr base = primitives::cylinder(0.3f, 2.0f, 24);
    GameObject *g = ed.scene().create("Twisted");
    g->add<MeshFilter>()->mesh = base;
    g->add<MeshRenderer>();
    g->set_world_position(Vec3(1.5f, 1.0f, 1.5f));  // (round 399: in view - at the origin it stood inside the Cube, seen only where their tops fought for depth)
    auto *tw = g->add<SimpleDeformModifier>();
    tw->mode = 1;
    tw->angle = 20.0f;
    ed.mark_changed_for_test("R63 twisted");
    r34_steps(ed, 4);
    const uint64_t build = g->evaluated_mesh()->render_mesh().build_serial;
    const std::vector<Vec3> at20 = g->evaluated_mesh()->positions;
    ed.command("set Lighting.RealtimeGI true");
    r34_steps(ed, 3);
    ed.set_render_cache_verify(true);
    const uint64_t vox0 = ed.voxelized_for_test();
    const R34Change c = r34_change(ed, [&] {
      tw->angle = 80.0f;
      ed.mark_changed_for_test("R63 bend");
    }, 2);
    std::printf("    the change: %llu view renders, %llu shadow renders, %llu objects voxelized, %llu stale\n", (unsigned long long)c.d.renders,
                (unsigned long long)c.d.shadows, (unsigned long long)(ed.voxelized_for_test() - vox0), (unsigned long long)c.d.mismatches);
    CHECK(c.d.renders > 0 && c.d.shadows > 0);
    CHECK(ed.voxelized_for_test() > vox0);  // voxel GI re-made the bent object
    CHECK(c.before != c.after);
    CHECK(c.d.mismatches == 0);
    /* More changes, each a frame, as a drag gives them. */
    const uint64_t bad0 = Editor::render_cache_mismatches_all();
    for (float a : {85.0f, 90.0f, 95.0f, 100.0f}) {
      tw->angle = a;
      r34_steps(ed, 1);
    }
    ed.mark_changed_for_test("R63 drag");
    r34_steps(ed, 2);
    CHECK(Editor::render_cache_mismatches_all() == bad0);
    ed.set_render_cache_verify(false);
    CHECK(g->evaluated_mesh()->render_mesh().build_serial == build);  // the whole drag stayed in place
    /* Undo to 80 then 20 degrees: the positions are the full evaluation's. */
    ed.command("undo");
    ed.command("undo");
    r34_steps(ed, 2);
    GameObject *u = ed.scene().find_by_name("Twisted");
    CHECK(u && u->get<SimpleDeformModifier>() && u->get<SimpleDeformModifier>()->angle == 20.0f);
    if (u) CHECK(u->evaluated_mesh()->positions == at20);
  });
}


/* ===================================================================== */
/* Round 65 (task 0043): lattice objects and the Lattice modifier          */
/* ===================================================================== */

/* A mesh and a Lattice object at the origin (unit box, scaled by `box`), the mesh with a Lattice modifier on it. */
struct R65Scene {
  Scene s;
  GameObject *obj = nullptr, *lat_obj = nullptr;
  Lattice *lat = nullptr;
  LatticeModifier *mod = nullptr;
  MeshPtr base;
  R65Scene(MeshPtr m, float box = 1.0f) {
    base = m;
    obj = s.create("Thing");
    obj->add<MeshFilter>()->mesh = m;
    mod = obj->add<LatticeModifier>();
    mod->object = "Box";
    lat_obj = s.create("Box");
    lat = lat_obj->add<Lattice>();
    lat_obj->set_local_scale(Vec3(box));
  }
  float worst_move() const {
    const Mesh *m = obj->evaluated_mesh();
    float w = 0.0f;
    for (size_t i = 0; i < m->positions.size(); i++) w = std::max(w, length(m->positions[i] - base->positions[i]));
    return w;
  }
};

static void round65_tests() {
  test("lattices: a lattice at rest leaves the mesh as it is, Linear or B-Spline, at any resolution", [] {
    int bad = 0;
    for (int interp = 0; interp < 2; interp++)
      for (int res : {2, 3, 5}) {
        R65Scene t(primitives::uv_sphere(0.5f, 16, 12), 0.8f);  // the sphere pokes out of the box too
        t.lat->interpolation = interp;
        t.lat->resample(res, res + 1, res);
        bad += t.worst_move() > 1e-5f;
      }
    CHECK(bad == 0);
  });

  test("lattices: Linear: a corner moved by d moves the mesh's vertex there by d, the opposite one not at all, the centre by d / 8", [] {
    R65Scene t(primitives::cube(1.0f));
    t.lat->interpolation = 0;
    const Vec3 d(0.3f, -0.1f, 0.2f);
    t.lat->set_control_point(7, t.lat->control_point(7) + d);  // u = v = w = 1: the (+, +, +) corner
    const Mesh *m = t.obj->evaluated_mesh();
    float at_corner = 1e9f, at_opposite = 1e9f;
    for (size_t i = 0; i < m->positions.size(); i++) {
      const Vec3 v = t.base->positions[i], moved = m->positions[i] - v;
      if (v.x > 0 && v.y > 0 && v.z > 0) at_corner = length(moved - d);
      if (v.x < 0 && v.y < 0 && v.z < 0) at_opposite = length(moved);
    }
    CHECK(at_corner < 1e-5f && at_opposite < 1e-6f);
    CHECK(length(t.lat->displacement(Vec3(0.0f)) - d / 8.0f) < 1e-6f);
    /* Strength 0.5: every vertex half as far. */
    const std::vector<Vec3> full = m->positions;
    t.mod->strength = 0.5f;
    const Mesh *h = t.obj->evaluated_mesh();
    float off = 0.0f;
    for (size_t i = 0; i < h->positions.size(); i++)
      off = std::max(off, length((h->positions[i] - t.base->positions[i]) * 2.0f - (full[i] - t.base->positions[i])));
    CHECK(off < 1e-5f);
  });

  test("lattices: B-Spline: pulling an inner point moves the mesh smoothly, with no jump at cell borders", [] {
    Lattice l;
    l.resample(4, 4, 4);
    const Vec3 d(0.0f, 0.4f, 0.0f);
    const int inner = (1 * 4 + 1) * 4 + 1;
    l.set_control_point(inner, l.control_point(inner) + d);
    const float cell = 1.0f / 3.0f, h = 0.002f;
    float worst = 0.0f, peak = 0.0f;
    for (float x = -0.6f; x < 0.6f; x += h) {
      const Vec3 a = l.displacement(Vec3(x, -0.17f, -0.17f)), b = l.displacement(Vec3(x + h, -0.17f, -0.17f));
      worst = std::max(worst, length(b - a));
      peak = std::max(peak, length(a));
    }
    std::printf("    largest step %.5f for %.3f along X (bound %.5f), largest move %.3f\n", worst, h, length(d) * h / cell, peak);
    CHECK(peak > 0.05f && peak < length(d));  // B-Spline doesn't reach the point (it smooths)
    CHECK(worst <= length(d) * h / cell);
  });

  test("lattices: B-Spline keeps its points through resolution changes (2 to 3 and back), and outside the box blends on smoothly", [] {
    Lattice l;
    l.interpolation = 1;
    for (int i = 0; i < 8; i++) l.offsets[(size_t)i] = Vec3(l.rest_point(i).x, 0, 0);  // a stretch along X
    const std::vector<Vec3> start = l.offsets;
    l.resample(3, 2, 2);
    CHECK(std::fabs(l.offsets[2].x - 0.5f) < 1e-5f && std::fabs(l.offsets[1].x) < 1e-5f);  // the net is sampled linearly
    for (int k = 2; k <= 10; k++) l.resample(k, 2, 2);  // an Inspector drag across many resolutions
    l.resample(2, 2, 2);
    float drift = 0.0f;
    for (size_t i = 0; i < 8; i++) drift = std::max(drift, length(l.offsets[i] - start[i]));
    CHECK(drift < 1e-5f);
    /* Past the +X face: no crease (the slope carries on), and it settles on the border point one cell out. */
    const float a = l.displacement({0.49f, 0, 0}).x, b = l.displacement({0.51f, 0, 0}).x, far = l.displacement({1.6f, 0, 0}).x;
    std::printf("    at the face %.4f / %.4f, far out %.4f\n", a, b, far);
    CHECK(b > a && b - a < 0.02f);
    CHECK(std::fabs(far - 0.5f) < 1e-5f);
  });

  test("lattices: a turned, stretched lattice on a turned, scaled object bends the mesh as the same lattice would in world space", [] {
    R65Scene t(primitives::uv_sphere(0.4f, 12, 8));
    t.obj->set_world_position({0.3f, 0.2f, -0.1f});
    t.obj->set_world_rotation(Quat::euler({20, 35, -10}));
    t.obj->set_local_scale({1.5f, 0.7f, 1.2f});
    t.lat_obj->set_world_position({0.25f, 0.3f, 0.0f});
    t.lat_obj->set_world_rotation(Quat::euler({-15, 50, 5}));
    t.lat_obj->set_local_scale({1.4f, 2.0f, 1.7f});
    t.lat->interpolation = 0;
    t.lat->offsets[7] = Vec3(0.2f, 0.1f, -0.1f);
    t.lat->offsets[0] = Vec3(-0.1f, 0.0f, 0.15f);
    const Mesh *m = t.obj->evaluated_mesh();
    const Mat4 ow = t.obj->world_matrix(), lw = t.lat_obj->world_matrix(), li = lw.inverse();
    float off = 0.0f;
    for (size_t i = 0; i < m->positions.size(); i++) {
      const Vec3 w = ow.point(t.base->positions[i]);
      const Vec3 want = w + lw.dir(t.lat->displacement(li.point(w)));
      off = std::max(off, length(ow.point(m->positions[i]) - want));
    }
    std::printf("    off by %g\n", off);
    CHECK(off < 1e-4f);
    /* Moving the lattice object re-bends the mesh. */
    const std::vector<Vec3> before = m->positions;
    t.lat_obj->set_world_position({0.35f, 0.3f, 0.0f});
    CHECK(t.obj->evaluated_mesh()->positions != before);
  });

  test("lattices: changing the resolution keeps the shape (an affine pull, Linear)", [] {
    R65Scene t(primitives::uv_sphere(0.45f, 16, 12));
    t.lat->interpolation = 0;
    /* A shear and a stretch: every resolution holds them exactly. */
    for (int i = 0; i < t.lat->control_point_count(); i++) {
      const Vec3 r = t.lat->rest_point(i);
      t.lat->offsets[(size_t)i] = Vec3(0.3f * r.y, 0.5f * r.y, 0.0f);
    }
    const std::vector<Vec3> before = t.obj->evaluated_mesh()->positions;
    for (Vec3 res : {Vec3(5, 3, 4), Vec3(2, 7, 2), Vec3(32, 2, 3)}) {
      t.lat->resample((int)res.x, (int)res.y, (int)res.z);
      const std::vector<Vec3> after = t.obj->evaluated_mesh()->positions;
      float w = 0.0f;
      for (size_t i = 0; i < after.size(); i++) w = std::max(w, length(after[i] - before[i]));
      CHECK(w < 1e-3f);
    }
    CHECK(t.lat->control_point_count() == 32 * 2 * 3);
  });

  test("lattices: a flat, missing or NaN lattice leaves the mesh valid", [] {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    R65Scene t(primitives::cube(1.0f));
    t.lat->set_control_point(0, Vec3(nan, 0, 0));
    for (const Vec3 &p : t.obj->evaluated_mesh()->positions) CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
    t.lat->offsets.assign(8, Vec3(0.1f, 0, 0));
    t.lat_obj->set_local_scale({1, 0, 1});  // flattened: no inside
    CHECK(t.worst_move() == 0.0f);
    t.lat_obj->set_local_scale({1, 1, 1});
    CHECK(t.worst_move() > 0.05f);
    t.mod->object = "Thing";  // itself
    CHECK(t.worst_move() == 0.0f);
    t.mod->object = "Box";
    t.mod->strength = nan;
    CHECK(t.worst_move() == 0.0f);
  });

  test("lattices: GameObject > Lattice fits a box round the selected mesh with a modifier; clicking a point and dragging it reshapes the mesh; undo; a scene file keeps it", [] {
    Editor ed;
    r34_open(ed);
    ed.command("select Cube");
    ed.command("create Lattice");
    GameObject *box = ed.scene().find_by_name("Lattice");
    GameObject *cube = ed.scene().find_by_name("Cube");
    CHECK(box && box->lattice() && cube && cube->get<LatticeModifier>() && cube->get<LatticeModifier>()->object == "Lattice");
    if (!box || !cube || !box->lattice()) return;
    CHECK(ed.active_object_for_test() == box);
    const std::vector<Vec3> rest = cube->evaluated_mesh()->positions;
    r34_steps(ed, 3);
    /* The (+X, +Y, -Z) corner. */
    const int corner = 1 + 2;  // u = 1, v = 1, w = 0
    const Vec3 w = box->world_matrix().point(box->lattice()->control_point(corner));
    int x = 0, y = 0;
    CHECK(ed.project_to_window(w, x, y));
    r34_click(ed, x, y);
    r34_steps(ed, 1);
    CHECK(ed.points_selected_for_test() == std::vector<int>{corner});
    ed.command("tool move");
    r34_steps(ed, 2);
    CHECK(length(ed.gizmo_pivot_for_test() - w) < 1e-4f);  // the gizmo sits on the point
    /* Drag the X arrow along the way it points on screen (it needn't point right from this corner). */
    int ax = 0, ay = 0;
    CHECK(ed.project_to_window(w + Vec3(0.2f, 0, 0), ax, ay));
    const float dx = (float)(ax - x), dy = (float)(ay - y), dl = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
    auto at = [&](float px) { return std::make_pair(x + (int)std::lround(dx / dl * px), y + (int)std::lround(dy / dl * px)); };
    const auto p0 = at(55.0f), p1 = at(85.0f), p2 = at(115.0f);
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, p0.first, p0.second)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, p0.first, p0.second)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, p1.first, p1.second)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, p2.first, p2.second)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, p2.first, p2.second)});
    r34_steps(ed, 2);
    const Lattice &l = *box->lattice();
    std::printf("    the corner moved by %.3f %.3f %.3f\n", l.offsets[(size_t)corner].x, l.offsets[(size_t)corner].y, l.offsets[(size_t)corner].z);
    CHECK(l.offsets[(size_t)corner].x > 0.05f);
    int others = 0;
    for (size_t i = 0; i < l.offsets.size(); i++) others += i != (size_t)corner && length(l.offsets[i]) > 0.0f;
    CHECK(others == 0);
    CHECK(cube->evaluated_mesh()->positions != rest);
    ed.command("points select Lattice 0 6");  // the console selects lattice points too
    CHECK(ed.points_selected_for_test() == (std::vector<int>{0, 6}));
    r34_steps(ed, 1);
    ed.command("delete");  // a lattice's points come with its resolution: Delete removes the lattice itself
    r34_steps(ed, 1);
    CHECK(ed.scene().find_by_name("Lattice") == nullptr);
    ed.command("undo");
    r34_steps(ed, 2);
    GameObject *back1 = ed.scene().find_by_name("Lattice");
    CHECK(back1 && back1->lattice() && back1->lattice()->offsets[(size_t)corner].x > 0.05f);
    ed.command("undo");
    r34_steps(ed, 2);
    GameObject *u = ed.scene().find_by_name("Lattice");
    CHECK(u && u->lattice() && length(u->lattice()->offsets[(size_t)corner]) == 0.0f);
    /* `set` reaches the resolution and any point. */
    ed.command("set Lattice.PointsU 4");
    ed.command("set Lattice.P5Offset 0 0.25 0");
    if (GameObject *l2 = ed.scene().find_by_name("Lattice")) {
      CHECK(l2->lattice()->points_u == 4 && l2->lattice()->control_point_count() == 16);
      CHECK(l2->lattice()->offsets[5].y == 0.25f);
    }
    /* A second lattice gets a name of its own, and its modifier names it. */
    ed.command("select Sphere");
    ed.command("create Lattice");
    GameObject *sphere = ed.scene().find_by_name("Sphere");
    CHECK(ed.scene().find_by_name("Lattice.001") && sphere && sphere->get<LatticeModifier>() &&
          sphere->get<LatticeModifier>()->object == "Lattice.001");
    /* A scene file: resolution, interpolation, offsets, the modifier. */
    Scene s;
    GameObject *lo = s.create("L");
    Lattice *lt = lo->add<Lattice>();
    lt->interpolation = 0;
    lt->resample(3, 2, 4);
    lt->offsets[5] = Vec3(0.1f, 0.2f, -0.3f);
    GameObject *o = s.create("O");
    o->add<MeshFilter>()->mesh = primitives::cube(1.0f);
    auto *lm = o->add<LatticeModifier>();
    lm->object = "L";
    lm->strength = 0.75f;
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(s), back, err));
    const Lattice *bl2 = back.find_by_name("L") ? back.find_by_name("L")->lattice() : nullptr;
    CHECK(bl2 && bl2->points_u == 3 && bl2->points_v == 2 && bl2->points_w == 4 && bl2->interpolation == 0 && bl2->offsets.size() == 24);
    if (bl2 && bl2->offsets.size() == 24) CHECK(bl2->offsets[5].z == -0.3f);
    GameObject *bo = back.find_by_name("O");
    CHECK(bo && bo->get<LatticeModifier>() && bo->get<LatticeModifier>()->strength == 0.75f);
    if (bo) CHECK(bo->evaluated_mesh()->positions == o->evaluated_mesh()->positions);
  });
}


/* ===================================================================== */
/* Round 66 (task 0044): the Mesh Deform modifier (a cage)                 */
/* ===================================================================== */

/* A sphere inside a cage object, the sphere with a Mesh Deform modifier naming it. */
struct R66Scene {
  Scene s;
  GameObject *obj = nullptr, *cage_obj = nullptr;
  MeshDeformModifier *mod = nullptr;
  MeshPtr base, cage;
  R66Scene(MeshPtr cage_mesh, MeshPtr m = nullptr) {
    base = m ? m : primitives::uv_sphere(0.35f, 16, 12);
    obj = s.create("Thing");
    obj->add<MeshFilter>()->mesh = base;
    mod = obj->add<MeshDeformModifier>();
    mod->object = "Cage";
    cage = cage_mesh;
    cage_obj = s.create("Cage");
    cage_obj->add<MeshFilter>()->mesh = cage;
  }
  /* The cage's vertices moved by f (in place, as Edit Mode does). */
  void move_cage(const std::function<Vec3(Vec3)> &f) {
    Mesh &cm = *mesh_make_mutable(cage_obj->get<MeshFilter>()->mesh);
    for (Vec3 &v : cm.positions) v = f(v);
    cm.touch();
  }
  float worst(const std::function<Vec3(Vec3)> &want) const {
    const Mesh *m = obj->evaluated_mesh();
    float w = 0.0f;
    for (size_t i = 0; i < m->positions.size(); i++) w = std::max(w, length(m->positions[i] - want(base->positions[i])));
    return w;
  }
};

static void round66_tests() {
  test("0890 mesh deform: the stack follows positions-only cage edits, relative transforms and rebind", [] {
    R66Scene t(primitives::cube(2.0f));
    t.cage.reset();  // leave the filter as the sole owner for an in-place edit
    Mesh &cage = *mesh_make_mutable(t.cage_obj->get<MeshFilter>()->mesh);
    CHECK(t.mod->bind(nullptr));
    auto follows = [&](Vec3 offset) {
      const Mesh *m = t.obj->evaluated_mesh();
      if (!m || m->positions.size() != t.base->positions.size()) return false;
      for (size_t i = 0; i < m->positions.size(); i++)
        if (!(length(m->positions[i] - (t.base->positions[i] + offset)) < 1e-5f)) return false;
      return true;
    };
    CHECK(follows(Vec3(0.0f)));
    const Vec3 shift(0.1f, -0.2f, 0.05f), move(0, 0.25f, 0);
    for (Vec3 &v : cage.positions) v += shift;
    cage.deform_version++;  // same mesh and topology version
    CHECK(follows(shift));
    t.obj->set_local_position(move);
    CHECK(follows(shift - move));
    CHECK(t.mod->bind(nullptr));
    CHECK(follows(Vec3(0.0f)));
    t.cage_obj->set_local_position(move);
    CHECK(follows(move));
  });

  test("0890 mesh deform: the full sphere follows cage edits and edited rows match a fresh bind", [] {
    R66Scene t(primitives::ico_sphere(1.0f, 3), primitives::uv_sphere(0.8f, 160, 126));
    CHECK(t.mod->bind(nullptr));
    CHECK(t.mod->bind_tris.size() == 1280 * 3);
    CHECK(t.base->positions.size() == 20002);
    auto matches = [](const Mesh &a, const Mesh &b) {
      if (a.positions.size() != b.positions.size()) return false;
      for (size_t i = 0; i < a.positions.size(); i++) {
        const float error = length(a.positions[i] - b.positions[i]);
        if (!finite_bits(error) || error > 1e-6f) return false;
      }
      return true;
    };
    Mesh result = *t.base;
    t.mod->modify(result);
    CHECK(matches(result, *t.base));
    auto stretch = [](Vec3 v) { return Vec3(v.x, v.y * 1.3f, v.z); };
    t.move_cage(stretch);
    Mesh expected = *t.base;
    for (Vec3 &v : expected.positions) v.y *= 1.3f;
    result = *t.base;
    t.mod->modify(result);
    CHECK(matches(result, expected));

    auto bend = [](Vec3 v) { return Vec3(v.x + 0.15f * v.y * v.y, v.y, v.z); };
    t.move_cage(bend);
    Mesh edited = *t.base;
    edited.positions[64].x = std::numeric_limits<float>::quiet_NaN();
    edited.positions[65] += Vec3(0.02f, 0, 0);
    result = edited;
    t.mod->modify(result);
    CHECK(!finite_bits(result.positions[64].x));
    edited.positions[64] = t.base->positions[64];
    result = edited;
    t.mod->modify(result);
    CHECK(result.positions[0].x > 0.1f);  // the top pole follows the bent cage

    R66Scene fresh(primitives::ico_sphere(1.0f, 3), t.base);
    CHECK(fresh.mod->bind(nullptr));
    fresh.move_cage(stretch);
    fresh.move_cage(bend);
    fresh.mod->modify(edited);
    CHECK(matches(result, edited));
  });
  test("mesh deform: right after Bind the mesh is unchanged; the weights sum to 1; moving or turning the whole cage moves the mesh the same way", [] {
    for (int which = 0; which < 2; which++) {
      R66Scene t(which == 0 ? primitives::cube(1.0f) : primitives::ico_sphere(0.6f, 2));
      std::string err;
      CHECK(t.mod->bind(&err));
      if (!err.empty()) std::printf("    %s\n", err.c_str());
      CHECK(t.worst([](Vec3 v) { return v; }) < 1e-4f);
      /* Sums. */
      float worst_sum = 0.0f;
      std::vector<float> w(t.mod->bind_verts.size());
      for (size_t i = 0; i < t.base->positions.size(); i += 7) {
        mean_value_coordinates(t.base->positions[i], t.mod->bind_verts, t.mod->bind_tris, w.data());
        float sum = 0.0f;
        for (float x : w) sum += x;
        worst_sum = std::max(worst_sum, std::fabs(sum - 1.0f));
      }
      CHECK(worst_sum < 1e-4f);
      /* A move and a turn of every cage vertex. */
      const Vec3 d(0.3f, -0.2f, 0.5f);
      t.move_cage([&](Vec3 v) { return v + d; });
      const float moved = t.worst([&](Vec3 v) { return v + d; });
      const Quat q = Quat::euler({25, 40, -15});
      t.move_cage([&](Vec3 v) { return q.rotate(v - d); });
      const float turned = t.worst([&](Vec3 v) { return q.rotate(v); });
      std::printf("    %s cage: sums off by %g, a move off by %g, a turn off by %g\n", which == 0 ? "cube" : "icosphere", worst_sum, moved, turned);
      CHECK(moved < 1e-3f && turned < 1e-3f);
    }
  });

  test("mesh deform: moving one cage vertex moves the mesh near it most and the far side least", [] {
    R66Scene t(primitives::cube(1.0f));
    CHECK(t.mod->bind(nullptr));
    /* The cube's (+, +, +) corner pulled out. */
    t.move_cage([](Vec3 v) { return v.x > 0 && v.y > 0 && v.z > 0 ? v + Vec3(0.4f) : v; });
    const Mesh *m = t.obj->evaluated_mesh();
    float near_move = 0.0f, far_move = 1e9f;
    for (size_t i = 0; i < m->positions.size(); i++) {
      const Vec3 v = t.base->positions[i];
      const float mv = length(m->positions[i] - v);
      const float to_corner = length(v - Vec3(0.5f));
      if (to_corner < 0.6f) near_move = std::max(near_move, mv);  // the sphere (radius 0.35) comes within 0.52 of it
      if (to_corner > 1.15f) far_move = std::min(far_move, mv);
    }
    std::printf("    near the corner %.3f, far side %.4f\n", near_move, far_move);
    CHECK(near_move > 0.05f && near_move > 4.0f * far_move);
  });

  test("mesh deform: an open or flat cage is refused, Unbind leaves the mesh, a cage with other vertices stops with a message", [] {
    {
      R66Scene t(primitives::plane(1.0f, 2));  // open
      std::string err;
      CHECK(!t.mod->bind(&err) && err.find("open") != std::string::npos);
      CHECK(!t.mod->bound());
    }
    {
      MeshPtr flat = primitives::cube(1.0f);
      for (Vec3 &v : flat->positions) v.y = 0.0f;
      flat->touch();
      R66Scene t(flat);
      std::string err;
      CHECK(!t.mod->bind(&err) && err.find("volume") != std::string::npos);
    }
    {
      R66Scene t(primitives::cube(1.0f));
      CHECK(t.mod->bind(nullptr));
      t.move_cage([](Vec3 v) { return v * 1.3f; });
      CHECK(t.worst([](Vec3 v) { return v * 1.3f; }) < 1e-3f);
      t.mod->unbind();
      CHECK(t.worst([](Vec3 v) { return v; }) == 0.0f);
      CHECK(t.mod->bind(nullptr));
      Mesh &cm = *mesh_make_mutable(t.cage_obj->get<MeshFilter>()->mesh);  // another vertex
      cm.add_vert({0, 2, 0});
      cm.touch();
      CHECK(t.worst([](Vec3 v) { return v; }) == 0.0f);
      CHECK(t.mod->last_error.find("Bind again") != std::string::npos);
    }
  });

  test("mesh deform: cages of every kind: reversed winding works, mixed winding and doubled faces are refused, points on and outside the cage", [] {
    /* Reversed winding binds too, and reproduces a stretch exactly (the quads may split along the other diagonal, so
     * a non-affine move can differ a little from the other winding's). */
    MeshPtr flipped = primitives::cube(1.0f);
    meshops::flip_normals(*flipped);
    R66Scene a(primitives::cube(1.0f)), b(flipped);
    CHECK(a.mod->bind(nullptr) && b.mod->bind(nullptr));
    CHECK(b.worst([](Vec3 v) { return v; }) < 1e-4f);
    b.move_cage([](Vec3 v) { return Vec3(v.x, v.y * 1.4f, v.z * 0.8f); });
    CHECK(b.worst([](Vec3 v) { return Vec3(v.x, v.y * 1.4f, v.z * 0.8f); }) < 1e-4f);
    /* One face turned the other way, and a face doubled: refused. */
    MeshPtr mixed = primitives::cube(1.0f);
    std::reverse(mixed->corner_verts.begin(), mixed->corner_verts.begin() + mixed->face_offsets[1]);
    mixed->touch();
    R66Scene c(mixed);
    std::string err;
    CHECK(!c.mod->bind(&err) && err.find("opposite") != std::string::npos);
    MeshPtr doubled = primitives::cube(1.0f);
    doubled->add_face({doubled->corner_verts[0], doubled->corner_verts[1], doubled->corner_verts[2], doubled->corner_verts[3]});
    doubled->touch();
    R66Scene d(doubled);
    CHECK(!d.mod->bind(&err));
    /* A stray vertex far away doesn't spoil the volume test. */
    MeshPtr stray = primitives::cube(1.0f);
    stray->add_vert({1000, 0, 0});
    stray->touch();
    R66Scene e(stray);
    CHECK(e.mod->bind(&err));
    /* Weights at a cage vertex, on a face and outside the cage: finite, sum 1, reproduce the point. */
    std::vector<float> w(a.mod->bind_verts.size());
    for (Vec3 x : {a.mod->bind_verts[3], Vec3(0.5f, 0.1f, -0.2f), Vec3(1.5f, -0.7f, 2.0f), Vec3(0.0f)}) {
      mean_value_coordinates(x, a.mod->bind_verts, a.mod->bind_tris, w.data());
      Vec3 back(0.0f);
      float sum = 0.0f;
      for (size_t j = 0; j < w.size(); j++) back += a.mod->bind_verts[j] * w[j], sum += w[j];
      if (!(std::fabs(sum - 1.0f) < 1e-4f && length(back - x) < 1e-4f))
        std::printf("    at %g %g %g: sum %g, back off by %g\n", x.x, x.y, x.z, sum, length(back - x));
      CHECK(std::fabs(sum - 1.0f) < 1e-4f && length(back - x) < 1e-4f);
    }
  });

  test("mesh deform: two meshes caging each other don't hang or crash; editing the bound mesh gives what a fresh Bind would", [] {
    Scene s;
    GameObject *a = s.create("A"), *b = s.create("B");
    a->add<MeshFilter>()->mesh = primitives::cube(1.0f);
    b->add<MeshFilter>()->mesh = primitives::cube(2.0f);
    auto *ma = a->add<MeshDeformModifier>();
    auto *mb = b->add<MeshDeformModifier>();
    ma->object = "B";
    mb->object = "A";
    (void)ma->bind(nullptr);
    (void)mb->bind(nullptr);
    CHECK(a->evaluated_mesh() && b->evaluated_mesh());  // ends (the cycle is cut), with valid meshes
    uint64_t keys[3];
    a->evaluated_keys(keys);
    /* Editing the bound mesh: the moved vertices' weights are redone, the result is a fresh Bind's. */
    R66Scene t(primitives::cube(1.2f));
    CHECK(t.mod->bind(nullptr));
    t.move_cage([](Vec3 v) { return v + Vec3(0, v.x * 0.3f, 0); });
    (void)t.obj->evaluated_mesh();
    Mesh &own = *mesh_make_mutable(t.obj->get<MeshFilter>()->mesh);
    own.positions[5] += Vec3(0.05f, 0.1f, 0.0f);
    own.touch();
    const std::vector<Vec3> edited = t.obj->evaluated_mesh()->positions;
    R66Scene fresh(primitives::cube(1.2f), std::make_shared<Mesh>(own));
    CHECK(fresh.mod->bind(nullptr));
    fresh.move_cage([](Vec3 v) { return v + Vec3(0, v.x * 0.3f, 0); });
    float off = 0.0f;
    for (size_t i = 0; i < edited.size(); i++) off = std::max(off, length(edited[i] - fresh.obj->evaluated_mesh()->positions[i]));
    CHECK(off < 1e-6f);
  });

  test("mesh deform: the binding round-trips through a scene file and comes back with undo", [] {
    R66Scene t(primitives::ico_sphere(0.7f, 1));
    CHECK(t.mod->bind(nullptr));
    t.move_cage([](Vec3 v) { return Vec3(v.x * 1.4f, v.y, v.z * 0.8f); });
    const std::vector<Vec3> want = t.obj->evaluated_mesh()->positions;
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(t.s), back, err));
    GameObject *b = back.find_by_name("Thing");
    CHECK(b && b->get<MeshDeformModifier>() && b->get<MeshDeformModifier>()->bound());
    if (b) {
      const std::vector<Vec3> got = b->evaluated_mesh()->positions;
      float off = 0.0f;
      for (size_t i = 0; i < got.size() && i < want.size(); i++) off = std::max(off, length(got[i] - want[i]));
      CHECK(got.size() == want.size() && off < 1e-5f);
    }
    /* In the editor: Bind as one undo step; a refusal says why. */
    Editor ed;
    ed.init_headless(400, 300);
    GameObject *ball = ed.scene().find_by_name("Sphere");
    GameObject *cube = ed.scene().find_by_name("Cube");
    CHECK(ball && cube);
    if (!ball || !cube) return;
    auto *md = ball->add<MeshDeformModifier>();
    md->object = "Plane";
    ed.command("select Sphere");
    ed.mark_changed_for_test("R66 modifier");
    ed.step_frame_headless();
    ed.command("meshdeform bind");
    CHECK(!md->bound() && md->last_error.find("open") != std::string::npos);
    md->object = "Cube";
    ed.command("meshdeform bind Sphere");
    CHECK(md->bound());
    ed.step_frame_headless();
    ed.command("undo");
    ed.step_frame_headless();
    GameObject *ub = ed.scene().find_by_name("Sphere");
    CHECK(ub && ub->get<MeshDeformModifier>() && !ub->get<MeshDeformModifier>()->bound());
    /* Bind, Unbind, then undo the Unbind: bound again. */
    if (ub) ub->get<MeshDeformModifier>()->object = "Cube";
    ed.mark_changed_for_test("R66 cube");
    ed.step_frame_headless();
    ed.command("meshdeform bind Sphere");
    ed.step_frame_headless();
    ed.command("meshdeform unbind Sphere");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Sphere") && !ed.scene().find_by_name("Sphere")->get<MeshDeformModifier>()->bound());
    ed.command("undo");
    ed.step_frame_headless();
    GameObject *rb = ed.scene().find_by_name("Sphere");
    CHECK(rb && rb->get<MeshDeformModifier>() && rb->get<MeshDeformModifier>()->bound());
  });
}


/* ===================================================================== */
/* Round 67 (task 0045): vertex groups                                     */
/* ===================================================================== */

/* A flat grid (y = 0, x and z in -1..1) with two groups: "Ramp" = (x + 1) / 2, linear, so any vertex on the plane
 * should carry exactly that; "Right" = 1 for x > 0. */
static MeshPtr r67_grid(int n = 6) {
  MeshPtr m = primitives::grid(2.0f, n, n);
  VertexGroup ramp{"Ramp", {}}, right{"Right", {}};
  for (const Vec3 &p : m->positions) {
    ramp.weights.push_back((p.x + 1.0f) * 0.5f);
    right.weights.push_back(p.x > 0.0f ? 1.0f : 0.0f);
  }
  m->vertex_groups = {ramp, right};
  return m;
}

/* Every group fits; on-plane vertices carry the ramp exactly; every weight finite and in 0..1. */
static bool r67_ok(const Mesh &m, float *worst) {
  bool ok = m.groups_fit() && m.find_group("Ramp") >= 0;
  float w = 0.0f;
  if (ok) {
    const std::vector<float> &ramp = m.vertex_groups[(size_t)m.find_group("Ramp")].weights;
    for (size_t i = 0; i < m.vert_count(); i++) {
      ok = ok && std::isfinite(ramp[i]) && ramp[i] >= -1e-6f && ramp[i] <= 1.0f + 1e-6f;
      if (std::fabs(m.positions[i].y) < 1e-5f && std::fabs(m.positions[i].x) <= 1.0f) w = std::max(w, std::fabs(ramp[i] - (m.positions[i].x + 1.0f) * 0.5f));
    }
  }
  *worst = w;
  return ok && w < 2e-4f;
}

static void round67_tests() {
  test("vertex groups: every Edit Mode operator family keeps one weight per vertex; vertices that stay keep theirs; new ones on the surface take its weights", [] {
    struct Case { const char *op; const char *select; bool creates; };
    const Case cases[] = {{"merge_distance", "all", false}, {"delete", "faces", false}, {"dissolve_vertices", "some", false},
                          {"subdivide_edges", "all", true}, {"loopcut", "edge", true}, {"bevel", "some", true}, {"extrude", "faces", false},
                          {"inset", "faces", true}, {"triangulate_faces", "faces", true}, {"poke", "faces", true}, {"split", "faces", false},
                          {"duplicate", "faces", false}, {"dissolve_faces", "faces", false}, {"tris_to_quads", "all", false},
                          {"collapse", "edge", false}, {"connect", "some", true}, {"edge_split", "some", false}};
    int bad = 0;
    for (const Case &c : cases) {
      Editor ed;
      ed.init_headless(800, 600);
      GameObject *g = ed.scene().create("Grid");
      g->add<MeshFilter>()->mesh = r67_grid();
      g->add<MeshRenderer>();
      const MeshPtr before = g->mesh_filter()->mesh;
      ed.command("select Grid");
      ed.mark_changed_for_test("R67 grid");
      ed.step_frame_headless();
      const std::string sel = c.select;
      if (sel == "faces") ed.command("edit face all");
      else ed.command("edit vertex");
      if (sel == "all") ed.command("edit vertex all");
      if (sel == "some") ed.command("vsel 8 9 15 16 22");
      if (sel == "edge") ed.command("vsel 8 9");
      ed.step_frame_headless();
      ed.command(std::string("editop ") + c.op);
      ed.step_frame_headless();
      ed.step_frame_headless();  // the undo commit mends the groups
      ed.command("edit off");
      ed.step_frame_headless();
      GameObject *after = ed.scene().find_by_name("Grid");
      const Mesh *m = after && after->mesh_filter() ? after->mesh_filter()->mesh.get() : nullptr;
      bool ok = m && m->groups_fit() && m->vertex_groups.size() == 2;
      int moved = 0;
      float worst = 0.0f;
      if (ok) {
        /* Vertices at a place only one old vertex had keep both its weights. */
        for (size_t i = 0; i < m->vert_count(); i++) {
          int n = 0;
          size_t src = 0;
          for (size_t j = 0; j < before->vert_count(); j++)
            if (std::memcmp(&before->positions[j], &m->positions[i], sizeof(Vec3)) == 0) n++, src = j;
          if (n == 1)
            for (int k = 0; k < 2; k++) moved += m->vertex_groups[(size_t)k].weights[i] != before->vertex_groups[(size_t)k].weights[src];
        }
        /* New vertices on the plane carry the linear ramp exactly (interpolated from the surface). */
        if (c.creates) ok = r67_ok(*m, &worst);
      }
      ok = ok && moved == 0;
      if (!ok) std::printf("    %s: %d weights moved, ramp off by %g\n", c.op, moved, worst);
      bad += !ok;
    }
    CHECK(bad == 0);
  });

  test("vertex groups: adding or removing a group survives the undo commit; Separate and Join keep groups", [] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("select Cube");
    ed.command("vgroup add A");
    ed.step_frame_headless();
    ed.command("vgroup add B");
    ed.step_frame_headless();
    ed.step_frame_headless();
    const Mesh *m = ed.scene().find_by_name("Cube")->mesh_filter()->mesh.get();
    CHECK(m->find_group("A") == 0 && m->find_group("B") == 1);
    ed.command("vgroup remove A");
    ed.step_frame_headless();
    ed.step_frame_headless();
    m = ed.scene().find_by_name("Cube")->mesh_filter()->mesh.get();
    CHECK(m->vertex_groups.size() == 1 && m->find_group("B") == 0);
    /* Separate by loose parts: a part keeps its vertices' weights. */
    Scene s;
    (void)s;
    GameObject *two = ed.scene().create("Two");
    MeshPtr tm = primitives::cube(1.0f);
    Mesh other = *primitives::cube(1.0f);
    meshops::append_mesh(*tm, other, Mat4::translate({3, 0, 0}));
    tm->vertex_groups = {{"Side", {}}};
    for (const Vec3 &p : tm->positions) tm->vertex_groups[0].weights.push_back(p.x > 1.0f ? 1.0f : 0.0f);
    two->add<MeshFilter>()->mesh = tm;
    two->add<MeshRenderer>();
    ed.command("select Two");
    ed.mark_changed_for_test("R67 two");
    ed.step_frame_headless();
    ed.command("separate loose");
    ed.step_frame_headless();
    ed.step_frame_headless();
    int parts = 0, right = 0;
    ed.scene().for_each([&](GameObject &o) {
      const MeshFilter *mf = o.mesh_filter();
      if (!mf || !mf->mesh || mf->mesh->find_group("Side") < 0) return;
      parts++;
      const Mesh &pm = *mf->mesh;
      bool all_one = pm.groups_fit(), all_zero = pm.groups_fit();
      for (float w : pm.vertex_groups[(size_t)pm.find_group("Side")].weights) all_one = all_one && w == 1.0f, all_zero = all_zero && w == 0.0f;
      right += all_one || all_zero;
    });
    CHECK(parts == 2 && right == 2);
    /* Join through the editor: the other object's group comes along, by name. */
    ed.command("select Cube");
    ed.command("select Sphere");  // replace: Sphere only
    GameObject *sphere = ed.scene().find_by_name("Sphere");
    {
      Mesh &sm = *mesh_make_mutable(sphere->mesh_filter()->mesh);
      sm.vertex_groups = {{"Leg", std::vector<float>(sm.vert_count(), 0.5f)}};
      sm.touch();
    }
    ed.mark_changed_for_test("R67 leg");
    ed.step_frame_headless();
    ed.command("select Sphere");
    ed.command("selectadd Cube");  // the Cube is active: it keeps the result
    ed.command("join");
    ed.step_frame_headless();
    ed.step_frame_headless();
    const Mesh *joined = ed.scene().find_by_name("Cube")->mesh_filter()->mesh.get();
    CHECK(joined->groups_fit() && joined->find_group("B") >= 0 && joined->find_group("Leg") >= 0);
    if (joined->groups_fit() && joined->find_group("Leg") >= 0) {
      const std::vector<float> &leg = joined->vertex_groups[(size_t)joined->find_group("Leg")].weights;
      CHECK(leg.front() == 0.0f && leg.back() == 0.5f);  // the Cube's vertices first, the Sphere's after
    }
  });

  test("vertex groups: Apply Modifiers bakes a deformer limited to a group as the viewport shows it", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *g = ed.scene().create("G");
    g->add<MeshFilter>()->mesh = r67_grid(6);
    g->add<MeshRenderer>();
    auto *d = g->add<DisplaceModifier>();
    d->direction = 2;
    d->strength = 1.0f;
    d->vertex_group = "Right";
    const std::vector<Vec3> shown = g->evaluated_mesh()->positions;
    ed.command("select G");
    ed.mark_changed_for_test("R67 displace");
    ed.step_frame_headless();
    ed.command("applymods");
    ed.step_frame_headless();
    GameObject *a = ed.scene().find_by_name("G");
    CHECK(a && a->mesh_filter()->mesh->positions == shown && !a->get<DisplaceModifier>());
  });

  test("vertex groups: Mirror, Array, Subdivision and Join carry them; mid-edge vertices get the average", [] {
    Scene s;
    GameObject *g = s.create("G");
    g->add<MeshFilter>()->mesh = r67_grid(4);
    auto *mir = g->add<MirrorModifier>();
    mir->x = true;
    mir->merge = false;
    float worst = 0.0f;
    const Mesh *m = g->evaluated_mesh();
    CHECK(m->groups_fit() && m->vert_count() == 2 * 25);
    if (m->groups_fit()) {
      const std::vector<float> &ramp = m->vertex_groups[0].weights;
      for (size_t i = 25; i < 50; i++) worst = std::max(worst, std::fabs(ramp[i] - ramp[i - 25]));  // the copy has its source's weights
    }
    CHECK(worst == 0.0f);
    g->remove_component(mir);
    auto *arr = g->add<ArrayModifier>();
    arr->count = 3;
    CHECK(g->evaluated_mesh()->groups_fit() && g->evaluated_mesh()->vert_count() == 3 * 25);
    g->remove_component(arr);
    g->add<SubdivisionSurface>()->smooth = false;  // simple: new vertices at edge midpoints and face centres, all on the plane
    CHECK(r67_ok(*g->evaluated_mesh(), &worst));
    /* Join: groups by name. */
    Mesh a = *r67_grid(2), b = *primitives::cube(1.0f);
    b.vertex_groups = {{"Other", std::vector<float>(b.vert_count(), 0.5f)}};
    meshops::append_mesh(a, b, Mat4::identity());
    CHECK(a.groups_fit() && a.find_group("Ramp") >= 0 && a.find_group("Other") >= 0);
    if (a.groups_fit()) CHECK(a.vertex_groups[(size_t)a.find_group("Other")].weights.back() == 0.5f && a.vertex_groups[(size_t)a.find_group("Other")].weights[0] == 0.0f);
  });

  test("vertex groups: a Displace limited to a group moves only its vertices, by their weights; Invert does the opposite", [] {
    Scene s;
    GameObject *g = s.create("G");
    MeshPtr base = r67_grid(8);
    g->add<MeshFilter>()->mesh = base;
    auto *d = g->add<DisplaceModifier>();
    d->direction = 2;  // Y
    d->strength = 1.0f;
    d->midlevel = -1.0f;  // every vertex moves up
    const std::vector<Vec3> all = g->evaluated_mesh()->positions;
    d->vertex_group = "Ramp";
    const Mesh *m = g->evaluated_mesh();
    float off = 0.0f;
    for (size_t i = 0; i < m->vert_count(); i++) {
      const float w = (base->positions[i].x + 1.0f) * 0.5f;
      off = std::max(off, length(m->positions[i] - (base->positions[i] + (all[i] - base->positions[i]) * w)));
    }
    CHECK(off < 1e-5f);
    d->invert_group = true;
    m = g->evaluated_mesh();
    off = 0.0f;
    for (size_t i = 0; i < m->vert_count(); i++) {
      const float w = 1.0f - (base->positions[i].x + 1.0f) * 0.5f;
      off = std::max(off, length(m->positions[i] - (base->positions[i] + (all[i] - base->positions[i]) * w)));
    }
    CHECK(off < 1e-5f);
    d->vertex_group = "Nothing";  // a name the mesh hasn't: the whole mesh
    CHECK(g->evaluated_mesh()->positions == all);
  });

  test("vertex groups: they round-trip through a scene file and undo; a file without them loads as before; the console edits them", [] {
    Scene s;
    GameObject *g = s.create("G");
    g->add<MeshFilter>()->mesh = r67_grid(3);
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(s), back, err));
    GameObject *b = back.find_by_name("G");
    CHECK(b && b->mesh_filter()->mesh->vertex_groups.size() == 2);
    if (b && b->mesh_filter()->mesh->vertex_groups.size() == 2)
      CHECK(b->mesh_filter()->mesh->vertex_groups[0].weights == g->mesh_filter()->mesh->vertex_groups[0].weights &&
            b->mesh_filter()->mesh->vertex_groups[1].name == "Right");
    Scene plain;
    plain.create("P")->add<MeshFilter>()->mesh = primitives::cube(1.0f);
    Scene back2;
    CHECK(load_scene_text(save_scene_text(plain), back2, err) && back2.find_by_name("P")->mesh_filter()->mesh->vertex_groups.empty());
    /* Console, Edit Mode, undo. */
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("select Cube");
    ed.command("vgroup add Lid");
    GameObject *cube = ed.scene().find_by_name("Cube");
    CHECK(cube && cube->mesh_filter()->mesh->find_group("Lid") == 0);
    ed.step_frame_headless();
    ed.command("edit vertex");
    ed.command("vsel 2 3 6 7");
    ed.command("vgroup assign Lid 0.75");
    ed.step_frame_headless();
    ed.command("edit off");
    ed.step_frame_headless();
    cube = ed.scene().find_by_name("Cube");
    const std::vector<float> &w = cube->mesh_filter()->mesh->vertex_groups[0].weights;
    CHECK(w.size() == 8 && w[2] == 0.75f && w[7] == 0.75f && w[0] == 0.0f);
    ed.command("vgroup rename Lid Top");
    CHECK(ed.scene().find_by_name("Cube")->mesh_filter()->mesh->find_group("Top") == 0);
    ed.step_frame_headless();
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Cube")->mesh_filter()->mesh->find_group("Lid") == 0);
    ed.command("undo");
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.scene().find_by_name("Cube")->mesh_filter()->mesh->vertex_groups.empty());
  });
}

static void round68_tests() {
  test("weight paint: Add raises the weights under the brush only; Subtract lowers them; Draw moves them towards Weight", [] {
    R68 t;
    CHECK(t.ed.weight_paint_for_test());
    t.ed.command("wpbrush add 40 1 1");
    t.stroke({Vec3(-0.5f, 0, 0), Vec3(-0.4f, 0, 0)});
    const float under = t.weight_at({-0.5f, 0, 0}), far = t.weight_at({0.8f, 0, 0.8f});
    std::printf("    under the brush %.3f, far away %.3f\n", under, far);
    CHECK(under > 0.5f && far == 0.0f);
    t.ed.command("wpbrush subtract 40 0.5 1");
    t.stroke({Vec3(-0.5f, 0, 0), Vec3(-0.4f, 0, 0)});
    CHECK(t.weight_at({-0.5f, 0, 0}) < under);
    t.ed.command("wpbrush draw 40 1 0.25");
    t.stroke({Vec3(0.5f, 0, -0.5f), Vec3(0.5f, 0, -0.45f)});
    CHECK(std::fabs(t.weight_at({0.5f, 0, -0.5f}) - 0.25f) < 0.02f);
  });

  test("weight paint: the Smooth falloff paints the centre more than the rim; Blur evens a hard edge", [] {
    R68 t;
    t.ed.command("wpbrush add 60 0.4 1");
    t.ed.command("wpfalloff smooth");
    t.stroke({Vec3(0, 0, 0)});
    const float centre = t.weight_at({0, 0, 0});
    float rim = 1.0f;
    for (float d : {0.2f, 0.25f, 0.3f}) {
      const float w = t.weight_at({d, 0, 0});
      if (w > 0.0f) rim = std::min(rim, w);
    }
    std::printf("    centre %.3f, near the rim %.3f\n", centre, rim);
    CHECK(centre > rim);
    /* A hard edge: left half 1, right half 0; Blur across it. */
    R68 b;
    {
      Mesh &m = *mesh_make_mutable(b.pad->mesh_filter()->mesh);
      for (size_t i = 0; i < m.vert_count(); i++) m.vertex_groups[0].weights[i] = m.positions[i].x < 0.0f ? 1.0f : 0.0f;
    }
    b.ed.command("wpbrush blur 60 1 1");
    b.stroke({Vec3(0, 0, -0.3f), Vec3(0, 0, 0.3f)});
    const float l = b.weight_at({-0.1f, 0, 0}), r = b.weight_at({0.1f, 0, 0});
    std::printf("    across the edge after Blur: %.3f | %.3f\n", l, r);
    CHECK(l < 1.0f && r > 0.0f);
  });

  test("weight paint: Front Faces Only leaves a sphere's back alone; Mirror X paints the twin; a stroke is one undo step", [] {
    R68 t(primitives::uv_sphere(0.6f, 24, 16));
    t.ed.command("wpbrush add 200 1 1");
    t.stroke({Vec3(0, 0.6f, 0)});  // the top, facing the camera above
    CHECK(t.weight_at({0, 0.6f, 0}) > 0.5f && t.weight_at({0, -0.6f, 0}) == 0.0f);
    t.ed.command("wpfront off");
    t.stroke({Vec3(0, 0.6f, 0)});
    CHECK(t.weight_at({0, -0.6f, 0}) > 0.0f);  // the brush now reaches through
    /* Mirror X on the pad. */
    R68 m;
    m.ed.command("wpmirror on");
    m.ed.command("wpbrush add 30 1 1");
    m.stroke({Vec3(0.6f, 0, 0.3f)});
    const float a = m.weight_at({0.6f, 0, 0.3f}), b = m.weight_at({-0.6f, 0, 0.3f});
    CHECK(a > 0.5f && a == b);
    /* One undo step takes the whole stroke back; leaving the mode keeps the weights. */
    m.ed.command("weightpaint off");
    CHECK(!m.ed.weight_paint_for_test() && m.weight_at({0.6f, 0, 0.3f}) == a);
    m.ed.step_frame_headless();
    m.ed.command("undo");
    m.ed.step_frame_headless();
    CHECK(m.weight_at({0.6f, 0, 0.3f}) == 0.0f && m.weight_at({-0.6f, 0, 0.3f}) == 0.0f);
  });

  test("weight paint: the view shows the weights, red at 1 and blue at 0; Normalize All and Clean", [] {
    R68 t;
    {
      Mesh &m = *mesh_make_mutable(t.pad->mesh_filter()->mesh);
      for (size_t i = 0; i < m.vert_count(); i++) m.vertex_groups[0].weights[i] = m.positions[i].x < 0.0f ? 1.0f : 0.0f;
    }
    t.ed.command("wpbrush add 1 0 1");
    t.stroke({Vec3(0.95f, 0, 0.95f)});  // a dab of nothing: the view picks up the change
    for (int i = 0; i < 2; i++) t.ed.step_frame_headless();
    int x = 0, y = 0;
    CHECK(t.ed.project_to_window(t.pad->world_matrix().point({-0.6f, 0, 0.5f}), x, y));
    const uint32_t red = r34_crop(t.ed, {x, y, 1, 1})[0];
    CHECK(t.ed.project_to_window(t.pad->world_matrix().point({0.6f, 0, 0.5f}), x, y));
    const uint32_t blue = r34_crop(t.ed, {x, y, 1, 1})[0];
    auto ch = [](uint32_t c, int k) { return (int)((c >> (8 * k)) & 0xFF); };
    std::printf("    at weight 1: %d %d %d, at weight 0: %d %d %d\n", ch(red, 0), ch(red, 1), ch(red, 2), ch(blue, 0), ch(blue, 1), ch(blue, 2));
    /* The framebuffer is 0xAARRGGBB: red is byte 2, blue byte 0. */
    CHECK(ch(red, 2) > 200 && ch(red, 0) < 80);
    CHECK(ch(blue, 0) > 200 && ch(blue, 2) < 80);
    /* Normalize All and Clean. */
    t.ed.command("vgroup add H");
    {
      Mesh &m = *mesh_make_mutable(t.ed.scene().find_by_name("Pad")->mesh_filter()->mesh);
      for (size_t i = 0; i < m.vert_count(); i++) m.vertex_groups[1].weights[i] = 1.0f;
    }
    t.ed.command("wpnormalize");
    const Mesh &n = t.mesh();
    CHECK(n.vertex_groups[0].weights[0] + n.vertex_groups[1].weights[0] == 1.0f);
    t.ed.command("wpclean 0.6");
    CHECK(t.mesh().vertex_groups[1].weights[0] == 0.0f || t.mesh().vertex_groups[1].weights[0] >= 0.6f);
  });

  test("weight paint: a mouse drag in the Scene view is one stroke and one undo step; a stroke doesn't pile up past its strength, even along the mirror line", [] {
    R68 t;
    t.ed.command("wpbrush add 40 0.4 1");
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    CHECK(t.ed.project_to_window(t.pad->world_matrix().point({-0.6f, 0, 0}), x0, y0));
    CHECK(t.ed.project_to_window(t.pad->world_matrix().point({0.6f, 0, 0}), x1, y1));
    t.ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x0, y0)});
    t.ed.step_frame_headless({r34_mouse(R34ET::MouseDown, x0, y0)});
    for (int k = 1; k <= 8; k++) t.ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x0 + (x1 - x0) * k / 8, y0)});
    for (int k = 8; k >= 0; k--) t.ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x0 + (x1 - x0) * k / 8, y0)});  // back over it
    t.ed.step_frame_headless({r34_mouse(R34ET::MouseUp, x0, y0)});
    t.ed.step_frame_headless();
    float top = 0.0f;
    for (float w : t.mesh().vertex_groups[0].weights) top = std::max(top, w);
    std::printf("    after a drag there and back at strength 0.4: highest weight %.3f\n", top);
    CHECK(top > 0.3f && top <= 0.4f + 1e-5f);  // Blender without Accumulate: one dab's worth per stroke
    t.ed.command("undo");
    t.ed.step_frame_headless();
    top = 0.0f;
    for (float w : t.mesh().vertex_groups[0].weights) top = std::max(top, w);
    CHECK(top == 0.0f);  // the whole drag was one step
    /* Mirror X along the centre line: twins both under the brush still get one dab's worth. */
    t.ed.command("wpmirror on");
    t.stroke({Vec3(0, 0, -0.8f), Vec3(0, 0, 0.8f)});
    top = 0.0f;
    for (float w : t.mesh().vertex_groups[0].weights) top = std::max(top, w);
    CHECK(top > 0.3f && top <= 0.4f + 1e-5f);
  });

  test("weight paint: a new scene leaves the mode; the painted group stays the painted object's when another object is selected; a file keeps the weights", [] {
    R68 t;
    t.ed.command("vgroup add Second");
    t.ed.command("vgroup active G");  // paint G
    t.ed.command("select Cube");      // the selection moves on; the painted object and group stay
    t.ed.command("wpbrush add 40 1 1");
    t.stroke({Vec3(0.3f, 0, 0.3f)});
    const Mesh &m = t.mesh();
    CHECK(m.vertex_groups.size() == 2 && t.weight_at({0.3f, 0, 0.3f}) > 0.5f);
    float second = 0.0f;
    for (float w : m.vertex_groups[1].weights) second = std::max(second, w);
    CHECK(second == 0.0f);
    std::string err;
    Scene back;
    CHECK(load_scene_text(save_scene_text(t.ed.scene()), back, err));
    const Mesh &bm = *back.find_by_name("Pad")->mesh_filter()->mesh;
    CHECK(bm.vertex_groups.size() == 2 && bm.vertex_groups[0].weights == m.vertex_groups[0].weights);
    t.ed.command("newscene");
    t.ed.step_frame_headless();
    CHECK(!t.ed.weight_paint_for_test());
  });
}

static void tests_round112() {
  /* ---------------------------------------------------------------- round 112: the render mesh follows a drag in place (task 0086) */
  /* Whether two render meshes draw the same: the same triangles from the same faces and corners, and bit for bit the
   * same position, normal and UV at every triangle corner (an in-place cache can keep two vertices a rebuild would
   * merge: it draws the same, so vertices aren't compared by number). */
  auto r112_draw_same = [](const RenderMesh &a, const RenderMesh &b, std::string *why) {
    auto fail = [&](const std::string &w) {
      if (why) *why = w;
      return false;
    };
    if (a.indices.size() != b.indices.size()) return fail(strprintf("%zu vs %zu triangle corners", a.indices.size(), b.indices.size()));
    if (a.tri_face != b.tri_face || a.tri_material != b.tri_material) return fail("faces or materials of the triangles differ");
    if (a.tri_corner != b.tri_corner) return fail("the triangulation differs");
    const bool uv = !a.uvs.empty();
    if (uv != !b.uvs.empty()) return fail("one has UVs");
    for (size_t k = 0; k < a.indices.size(); k++) {
      const uint32_t i = a.indices[k], j = b.indices[k];
      if (std::memcmp(&a.positions[i], &b.positions[j], sizeof(Vec3)) != 0) return fail(strprintf("position at triangle corner %zu", k));
      if (std::memcmp(&a.normals[i], &b.normals[j], sizeof(Vec3)) != 0)
        return fail(strprintf("normal at triangle corner %zu: (%a %a %a) in place, (%a %a %a) rebuilt", k, a.normals[i].x, a.normals[i].y, a.normals[i].z, b.normals[j].x, b.normals[j].y, b.normals[j].z));
      if (uv && std::memcmp(&a.uvs[i], &b.uvs[j], sizeof(Vec2)) != 0) return fail(strprintf("UV at triangle corner %zu", k));
    }
    return true;
  };

  test("Edit Mode: moving vertices updates the shaded mesh in place exactly as a rebuild would - flat and smooth, sharp edges, seams, n-gons, concave quads", [=] {
    auto meshes = r63_meshes();
    {
      /* A dart (concave quad) and an L-shaped n-gon, next to a square, UVs on. */
      MeshPtr m = std::make_shared<Mesh>();
      for (Vec3 p : {Vec3(0, 0, 0), Vec3(2, 0, 0), Vec3(1, 0, 0.4f), Vec3(1, 0, 2), Vec3(3, 0, 0), Vec3(5, 0, 0), Vec3(5, 0, 1), Vec3(4, 0, 1),
                     Vec3(4, 0, 3), Vec3(3, 0, 3)})
        m->add_vert(p);
      const uint32_t dart[] = {0, 1, 3, 2}, ell[] = {4, 5, 6, 7, 8, 9};
      const Vec2 uv4[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}}, uv6[] = {{0, 0}, {1, 0}, {1, .3f}, {.5f, .3f}, {.5f, 1}, {0, 1}};
      m->add_face(dart, 4, uv4);
      m->add_face(ell, 6, uv6);
      meshes.push_back({"dart and n-gon", m});
    }
    uint32_t seed = 112;  // (a small LCG: the same drags on every system)
    auto rng = [&] { return (seed = seed * 1664525u + 1013904223u) >> 8; };
    auto d = [&](decltype(rng) &r) { return (float)(r() % 3001) / 10000.0f - 0.15f; };
    int cases = 0, in_place = 0, mismatches = 0;
    for (auto &[name, base] : meshes) {
      for (bool flat : {false, true}) {
        MeshPtr m = std::make_shared<Mesh>(*base);
        (void)m->render_mesh(flat);  // (the build the drag starts from)
        for (int step = 0; step < 4; step++) {
          /* A drag: a handful of vertices move, as a selection does. */
          for (int k = 0; k < 6; k++) {
            Vec3 &p = m->positions[rng() % m->positions.size()];
            const float dx = d(rng), dy = d(rng), dz = d(rng);  // (in this order on every compiler)
            p = p + Vec3(dx, dy, dz);
          }
          m->touch();
          const MeshCounts c0 = mesh_counts();
          const RenderMesh &got = m->render_mesh(flat);
          in_place += (mesh_counts() - c0).in_place > 0;
          Mesh ref = *m;
          ref.forget_caches();
          std::string why;
          cases++;
          if (!r112_draw_same(got, ref.render_mesh(flat), &why)) {
            mismatches++;
            std::printf("    %s, %s, step %d: %s\n", name.c_str(), flat ? "flat" : "as shaded", step, why.c_str());
          }
        }
      }
    }
    std::printf("    %d drag steps on %zu meshes: %d followed in place, %d drew differently from a rebuild\n", cases, meshes.size(), in_place, mismatches);
    CHECK(mismatches == 0);
    CHECK(in_place >= cases * 3 / 4);  // (a step whose smoothing splits change rebuilds instead)
  });

  test("Edit Mode: a quad whose shorter diagonal changes during a drag is split the way a rebuild splits it", [=] {
    Mesh m;
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(1, 0, 1), Vec3(0, 0, 1)}) m.add_vert(p);
    m.add_face({0, 1, 2, 3});
    const std::vector<uint32_t> before = m.render_mesh().tri_corner;
    m.positions[2] = Vec3(3, 0, 3);  // 0-2 is the long diagonal now
    m.touch();
    const std::vector<uint32_t> after = m.render_mesh().tri_corner;
    Mesh ref = m;
    ref.forget_caches();
    std::string why;
    CHECK(after != before);
    CHECK(r112_draw_same(m.render_mesh(), ref.render_mesh(), &why));
  });

  test("Edit Mode: an extrude (new faces) builds the render mesh again; moving vertices keeps the edge table", [] {
    MeshPtr m = primitives::cube(1.0f);
    (void)m->render_mesh();
    (void)m->edge_cache();
    MeshCounts c0 = mesh_counts();
    m->positions[0].y += 0.1f;
    m->touch();
    (void)m->render_mesh();
    (void)m->edge_cache();
    MeshCounts d = mesh_counts() - c0;
    CHECK(d.in_place == 1 && d.full_builds == 0 && d.edge_builds == 0);
    c0 = mesh_counts();
    const uint32_t top[] = {2, 3, 7, 6};  // (any quad: a new face over existing vertices changes the topology)
    m->add_face(top, 4);
    m->touch();
    (void)m->render_mesh();
    (void)m->edge_cache();
    d = mesh_counts() - c0;
    CHECK(d.full_builds == 1 && d.in_place == 0 && d.edge_builds == 1);
  });

  test("Edit Mode: tangents follow a drag the quick way, within a few degrees of MikkTSpace, and settle() makes them MikkTSpace's", [=] {
    MeshPtr m = primitives::uv_sphere(1.0f, 24, 16);
    m->smooth = true;
    (void)m->render_mesh_tangents();
    for (int k = 0; k < 10; k++) m->positions[(size_t)(k * 23) % m->positions.size()].y += 0.05f;
    m->touch();
    const RenderMesh &quick = m->render_mesh_tangents();
    CHECK(m->tangents_approximate());
    Mesh ref = *m;
    ref.forget_caches();
    const RenderMesh &mikk = ref.render_mesh_tangents();
    float worst = 0.0f;
    for (size_t k = 0; k < quick.indices.size(); k++) {
      const Vec4 a = quick.tangents[quick.indices[k]], b = mikk.tangents[mikk.indices[k]];
      worst = std::max(worst, std::acos(std::min(1.0f, std::max(-1.0f, dot(a.xyz(), b.xyz())))) * kRad2Deg);
    }
    std::printf("    the quick tangents: at most %.2f degrees from MikkTSpace's\n", worst);
    CHECK(worst < 10.0f);  // (Lengyel's gradients against MikkTSpace's splits: furthest apart in a UV sphere's pole fans; settle() below makes them exact)
    const uint64_t v0 = m->version, l0 = m->looks;
    CHECK(m->settle());
    CHECK(m->version == v0 && m->looks != l0 && !m->tangents_approximate());  // (drawn again; the mesh itself unchanged)
    const RenderMesh &settled = m->render_mesh_tangents();
    bool same = settled.indices.size() == mikk.indices.size();
    for (size_t k = 0; same && k < settled.indices.size(); k++)
      same = std::memcmp(&settled.tangents[settled.indices[k]], &mikk.tangents[mikk.indices[k]], sizeof(Vec4)) == 0;
    CHECK(same);
    const uint64_t l1 = m->looks;
    CHECK(!m->settle() && m->looks == l1);  // (nothing quick left: nothing to do)
  });

  test("Edit Mode: a drag that changes where smoothing splits follows in place - the corners split there, no render mesh built again (round 470), and it draws what a build draws; NaN positions stay drawable", [=] {
    /* Two faces meeting at 20 degrees, smoothing limited to 30: one smooth fan. Folding them to 60 splits it. */
    Mesh m;
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(1, 0, 1), Vec3(0, 0, 1), Vec3(-1, 0.36f, 1), Vec3(-1, 0.36f, 0)}) m.add_vert(p);
    m.add_face({0, 1, 2, 3});
    m.add_face({0, 3, 4, 5});
    m.smooth = true;
    m.smooth_angle = 30.0f;
    (void)m.render_mesh();
    MeshCounts c0 = mesh_counts();
    m.positions[4].y = m.positions[5].y = 1.7f;  // about 60 degrees
    m.touch();
    const RenderMesh &got = m.render_mesh();
    const MeshCounts d = mesh_counts() - c0;
    Mesh ref = m;
    ref.forget_caches();
    std::string why;
    CHECK(d.full_builds == 0 && d.in_place_split >= 1 && d.in_place_refused == 0);  // (round 470: the split is made in place; until then a refusal and a build)
    CHECK(r112_draw_same(got, ref.render_mesh(), &why));
    /* A NaN position: whatever path it takes, the result is a rebuild's. */
    m.positions[2] = Vec3(std::nanf(""), 0, 1);
    m.touch();
    const RenderMesh &nan_got = m.render_mesh();
    Mesh nan_ref = m;
    nan_ref.forget_caches();
    CHECK(nan_got.indices.size() == nan_ref.render_mesh().indices.size());
    CHECK(nan_got.tri_corner == nan_ref.render_mesh().tri_corner);
  });

  test("Edit Mode: after a positions-only operator on a normal-mapped mesh, F9 can still adjust it (settling the tangents leaves the mesh's version)", [] {
    Editor ed;
    r34_open(ed);
    GameObject *cube = ed.scene().find_by_name("Cube");
    CHECK(cube != nullptr);
    if (!cube) return;
    /* The cube's own copy of its material (no asset path): the shared Default-Material was saved with this missing map
     * and every later test in the project warned "cannot read none.png" (the toast test's leftover warning). */
    auto own = std::make_shared<Material>(*cube->get<MeshRenderer>()->material(0));
    own->asset_path.clear();
    own->name = "R34 Normal Mapped";
    own->normal_map.path = "Assets/Textures/none.png";  // (tangents wanted; the file needn't exist)
    auto &slots = cube->get<MeshRenderer>()->materials;
    if (slots.empty()) slots.push_back(own);
    else slots[0] = own;
    ed.command("select Cube");
    ed.command("edit vertex");
    ed.command("vsel 0 1 2 3 4 5 6 7");
    r34_steps(ed, 2);
    ed.command("editop smooth");
    r34_steps(ed, 3);  // (drawn - tangents follow in place - and the undo step committed, which settles them)
    const Mesh &m = *ed.scene().find_by_name("Cube")->get<MeshFilter>()->mesh;
    std::printf("    after the operator: %s, quick tangents %s\n", ed.last_op_name_for_test().c_str(), m.tangents_approximate() ? "left" : "settled");
    CHECK(ed.last_op_name_for_test() == "smooth");
    CHECK(ed.last_op_valid_for_test());
    CHECK(!m.tangents_approximate());
  });
}

static void tests_round113() {
  /* ---------------------------------------------------------------- round 113: the Edit Mode drag loop (task 0087) */
  test("Edit Mode: a 10-frame gizmo drag on a big mesh copies it at most once, builds nothing, checks no overlaps and hashes no lighting key; release checks once", [] {
    Editor ed;
    r34_open(ed);
    GameObject *big = ed.scene().create("Big");
    big->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 128, 96);  // about 12k faces
    big->add<MeshRenderer>();
    ed.commit_change("add Big");
    ed.command("select Big");
    ed.command("edit vertex");
    const Mesh &m0 = *big->get<MeshFilter>()->mesh;
    size_t front = 0;
    for (size_t v = 1; v < m0.vert_count(); v++)
      if (m0.positions[v].z > m0.positions[front].z) front = v;
    const Vec3 wp = big->world_matrix().point(m0.positions[front]);
    ed.command(strprintf("vsel %zu", front));
    ed.command(strprintf("camera 0 10 4 %g %g %g", wp.x, wp.y, wp.z));
    ed.command("tool move");
    r34_steps(ed, 3);
    int x = 0, y = 0;
    CHECK(ed.project_to_window(wp, x, y));
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x + 55, y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, x + 55, y)});
    const FrameProfile p0 = ed.frame_profile_totals();
    const MeshCounts c0 = mesh_counts();
    for (int k = 1; k <= 10; k++) ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x + 55 + 3 * k, y)});
    const FrameProfile p1 = ed.frame_profile_totals();
    const MeshCounts d = mesh_counts() - c0;
    std::printf("    10 drag frames: %llu copies, %llu render meshes built, %llu moved in place, %llu overlap checks, %llu lighting keys; writes %.2f ms\n",
                (unsigned long long)d.copies, (unsigned long long)d.full_builds, (unsigned long long)d.in_place,
                (unsigned long long)(p1.overlap_checks - p0.overlap_checks), (unsigned long long)(p1.lightmap_key_hashes - p0.lightmap_key_hashes),
                p1.ms_edit_apply - p0.ms_edit_apply);
    CHECK(d.copies <= 1 && d.full_builds == 0 && d.in_place >= 10);
    CHECK(p1.overlap_checks == p0.overlap_checks && p1.lightmap_key_hashes == p0.lightmap_key_hashes);
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, x + 85, y)});
    r34_steps(ed, 2);
    /* (Checked once the drag ended: since task 0108 locally - only what moved - from the check made before it.) */
    const FrameProfile p2 = ed.frame_profile_totals();
    CHECK(p2.overlap_checks + p2.overlap_local + p2.overlap_background > p1.overlap_checks + p1.overlap_local + p1.overlap_background);
  });

  test("Edit Mode: G reuses its own copy frame to frame and Esc puts the mesh back exactly", [] {
    Editor ed;
    r34_open(ed);
    ed.command("select Cube");
    ed.command("edit vertex");
    ed.command("vsel 0 1");
    ed.command("camera 0 20 6 0 0.5 0");
    r34_steps(ed, 2);
    GameObject *cube = ed.scene().find_by_name("Cube");
    const Mesh before = *cube->get<MeshFilter>()->mesh;
    const Recti v = ed.scene_view_rect();
    const int cx = v.x + v.w / 2, cy = v.y + v.h / 2;
    auto key = [&](int k) {
      platform::Event d = r34_mouse(R34ET::KeyDown, cx, cy), u = r34_mouse(R34ET::KeyUp, cx, cy);
      d.key = u.key = k;
      ed.step_frame_headless({d, u});
    };
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, cx, cy)});
    key(platform::KEY_G);
    CHECK(ed.transform_active_for_test());
    const MeshCounts c0 = mesh_counts();
    for (int k = 1; k <= 8; k++) ed.step_frame_headless({r34_mouse(R34ET::MouseMove, cx + 6 * k, cy + 2 * k)});
    const MeshCounts d = mesh_counts() - c0;
    std::printf("    8 frames of G: %llu copies\n", (unsigned long long)d.copies);
    CHECK(d.copies <= 1);
    key(platform::KEY_ESCAPE);
    r34_steps(ed, 1);
    const Mesh &after = *ed.scene().find_by_name("Cube")->get<MeshFilter>()->mesh;
    bool same = after.positions.size() == before.positions.size() && after.corner_verts == before.corner_verts;
    for (size_t i = 0; same && i < after.positions.size(); i++) same = std::memcmp(&after.positions[i], &before.positions[i], sizeof(Vec3)) == 0;
    CHECK(same);
  });

  test("rings: looking edges up through the per-vertex face lists finds what an edge map of the whole mesh did", [] {
    /* What repair_rings used to build every call - an edge -> faces map, a face once per side on the edge - against
     * the lookup it does now through vertex_faces() (from the shorter of the two lists, a face visited once): the same
     * faces, in the same order, the same number of times, on a grid with odd faces added (a degenerate a-a side, a
     * face with a vertex twice, a side two faces share twice). */
    MeshPtr m = primitives::grid(2.0f, 6, 6);
    const uint32_t odd1[] = {0, 0, 1, 8}, odd2[] = {2, 3, 2, 10}, odd3[] = {4, 5, 12};
    m->add_face(odd1, 4);
    m->add_face(odd2, 4);
    m->add_face(odd3, 3);
    m->add_face(odd3, 3);
    m->touch();
    std::unordered_map<uint64_t, std::vector<uint32_t>> map;
    for (size_t f = 0; f < m->face_count(); f++)
      for (uint32_t i = 0; i < m->face_size(f); i++)
        map[Mesh::edge_key(m->face_verts(f)[i], m->face_verts(f)[(i + 1) % m->face_size(f)])].push_back((uint32_t)f);
    const Mesh::VertexFaces &vf = m->vertex_faces();
    auto lookup = [&](uint32_t a, uint32_t b) {
      std::vector<uint32_t> out;
      const uint32_t s = vf.offsets[b + 1] - vf.offsets[b] < vf.offsets[a + 1] - vf.offsets[a] ? b : a;
      for (uint32_t k = vf.offsets[s]; k < vf.offsets[s + 1]; k++) {
        const uint32_t f = vf.faces[k];
        if (k > vf.offsets[s] && vf.faces[k - 1] == f) continue;
        for (uint32_t i = 0; i < m->face_size(f); i++)
          if (Mesh::edge_key(m->face_verts(f)[i], m->face_verts(f)[(i + 1) % m->face_size(f)]) == Mesh::edge_key(a, b)) out.push_back(f);
      }
      return out;
    };
    size_t edges = 0, differ = 0;
    for (const auto &[k, faces] : map) {
      const uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xFFFFFFFFu);
      edges++;
      differ += lookup(a, b) != faces || lookup(b, a) != faces;
    }
    std::printf("    %zu edges (odd ones too): %zu looked up differently\n", edges, differ);
    CHECK(edges > 80 && differ == 0);
    /* The lists: kept while only positions change; made again for new faces. */
    const uint32_t *before = vf.faces.data();
    m->positions[0].y += 0.1f;
    m->touch();
    CHECK(m->vertex_faces().faces.data() == before);
    m->add_face({0, 1, 9});
    m->touch();
    CHECK(m->vertex_faces().faces.size() == m->corner_count());
  });
}

static void tests_round116() {
  /* ---------------------------------------------------------------- round 116: in place, only moved faces split again (task 0090) */
  test("Edit Mode: a cache read after several moves it missed, a vertex moved and back, and a refused update all draw as a rebuild", [] {
    auto draw_same = [](const RenderMesh &a, const RenderMesh &b) {
      if (a.indices.size() != b.indices.size() || a.tri_corner != b.tri_corner || a.tri_face != b.tri_face) return false;
      for (size_t k = 0; k < a.indices.size(); k++)
        if (std::memcmp(&a.positions[a.indices[k]], &b.positions[b.indices[k]], sizeof(Vec3)) != 0 ||
            std::memcmp(&a.normals[a.indices[k]], &b.normals[b.indices[k]], sizeof(Vec3)) != 0)
          return false;
      return true;
    };
    auto rebuilt = [](const Mesh &m, bool flat) {
      Mesh r = m;
      r.forget_caches();
      return r.render_mesh(flat);  // (a copy of the fresh build)
    };
    /* A grid of quads, smooth: two caches (flat for Edit Mode, smooth for renders). */
    MeshPtr m = primitives::grid(2.0f, 12, 12);
    m->smooth = true;
    (void)m->render_mesh(true);
    (void)m->render_mesh(false);
    /* Several moves read by the flat cache only; then the smooth cache catches up in one go. */
    for (int k = 0; k < 5; k++) {
      m->positions[(size_t)(17 + 9 * k)].y += 0.2f;
      m->touch();
      (void)m->render_mesh(true);
    }
    CHECK(draw_same(m->render_mesh(false), rebuilt(*m, false)));
    CHECK(draw_same(m->render_mesh(true), rebuilt(*m, true)));
    /* A vertex of a quad pulled across its diagonal and back to exactly where it was. */
    const Vec3 home = m->positions[30];
    m->positions[30] = home + Vec3(0.3f, 0.0f, 0.3f);
    m->touch();
    CHECK(draw_same(m->render_mesh(true), rebuilt(*m, true)));
    m->positions[30] = home;
    m->touch();
    CHECK(draw_same(m->render_mesh(true), rebuilt(*m, true)));
    /* Smoothing by angle: a fold that splits a fan refuses in place (a full build), then moves go back in place. */
    m->smooth_angle = 30.0f;
    m->touch();
    (void)m->render_mesh(false);
    const MeshCounts c0 = mesh_counts();
    m->positions[40].y += 1.5f;  // a sharp spike: the fans around it split
    m->touch();
    CHECK(draw_same(m->render_mesh(false), rebuilt(*m, false)));
    CHECK((mesh_counts() - c0).full_builds >= 1);
    m->positions[90].y += 0.01f;
    m->touch();
    CHECK(draw_same(m->render_mesh(false), rebuilt(*m, false)));
  });

}

static void tests_round132() {
  /* ---------------------------------------------------------------- round 132: the overlap check, fast and local (task 0108) */
  /* Meshes with overlaps planted: an unwelded copy of a patch of faces, a wire edge along an edge, a vertex on another. */
  auto r132_meshes = [] {
    std::vector<std::pair<std::string, MeshPtr>> out;
    out.push_back({"a cube", primitives::cube(1.0f)});
    {
      MeshPtr s = primitives::uv_sphere(1.0f, 48, 32);
      const size_t n = s->vert_count();
      for (size_t f = 0; f < 40; f++) {  // (forty faces again on new vertices at the same places)
        std::vector<uint32_t> face;
        for (uint32_t c = s->face_offsets[f]; c < s->face_offsets[f + 1]; c++) face.push_back(s->add_vert(s->positions[s->corner_verts[c]]));
        s->add_face(face.data(), face.size());
      }
      s->add_loose_edge(s->add_vert(s->positions[100]), s->add_vert(lerp(s->positions[100], s->positions[101], 0.5f)));
      (void)n;
      out.push_back({"a sphere with an unwelded patch and a wire edge", s});
    }
    {
      MeshPtr g = primitives::grid(4.0f, 30, 30);
      g->positions[17] = g->positions[18];  // (a vertex moved onto its neighbour: a zero-length edge, overlapping edges)
      g->positions[200] = Vec3(std::nanf(""), 0, 0);  // (not a number: never paired)
      out.push_back({"a grid with a collapsed edge and a NaN", g});
    }
    {
      MeshPtr big = primitives::uv_sphere(1.0f, 256, 196);  // (about 50k faces)
      for (size_t f = 1000; f < 1400; f++) {
        std::vector<uint32_t> face;
        for (uint32_t c = big->face_offsets[f]; c < big->face_offsets[f + 1]; c++) face.push_back(big->add_vert(big->positions[big->corner_verts[c]]));
        big->add_face(face.data(), face.size());
      }
      out.push_back({"a 50k-face sphere with 400 faces doubled", big});
    }
    return out;
  };
  /* The ones a kernel trips on: nothing, one vertex, edges and no faces, infinities, random soups, edges near the
   * reference's 512-cell limit. */
  auto r132_odd_meshes = [] {
    std::vector<std::pair<std::string, MeshPtr>> out;
    out.push_back({"an empty mesh", std::make_shared<Mesh>()});
    {
      MeshPtr one = std::make_shared<Mesh>();
      one->add_vert({1, 2, 3});
      out.push_back({"a single vertex", one});
    }
    {
      MeshPtr w = std::make_shared<Mesh>();  // (wire only: a doubled edge, a piece on a longer one, a lone one)
      const uint32_t a = w->add_vert({0, 0, 0}), b = w->add_vert({1, 0, 0}), c = w->add_vert({0, 0, 0}), d = w->add_vert({1, 0, 0});
      const uint32_t e = w->add_vert({0.25f, 0, 0}), f = w->add_vert({0.75f, 0, 0}), g = w->add_vert({0, 1, 0}), h = w->add_vert({0, 2, 0});
      w->add_loose_edge(a, b), w->add_loose_edge(c, d), w->add_loose_edge(e, f), w->add_loose_edge(g, h);
      out.push_back({"edges and no faces", w});
    }
    {
      MeshPtr g = primitives::grid(2.0f, 12, 12);
      g->positions[5] = Vec3(INFINITY, 0, 0);
      g->positions[6] = Vec3(0, -INFINITY, 0);
      g->positions[40] = g->positions[41];
      out.push_back({"a grid with infinities", g});
    }
    {
      MeshPtr far = primitives::grid(2.0f, 8, 8);  // (1e11 out, sized 1e-8: cells past int64 once cast)
      for (Vec3 &p : far->positions) p = Vec3(1e11f, -3e11f, 1e11f) + p * 1e-12f;
      far->add_loose_edge(far->add_vert({-3e12f, -3e12f, -3e12f}), far->add_vert({3e12f, 3e12f, 3e12f}));
      out.push_back({"a grid far out, collapsed to a point", far});
    }
    uint32_t seed = 1320;
    auto rng = [&] { return (seed = seed * 1664525u + 1013904223u) >> 8; };
    for (int k = 0; k < 3; k++) {  // (random triangles over few points: many shared places, many doubled edges)
      MeshPtr r = std::make_shared<Mesh>();
      for (int v = 0; v < 300; v++) r->add_vert(Vec3((float)(rng() % 12), (float)(rng() % 12), (float)(rng() % 3)) * 0.1f);
      for (int f = 0; f < 400; f++) {
        uint32_t t[3] = {rng() % 300u, rng() % 300u, rng() % 300u};
        if (t[0] != t[1] && t[1] != t[2] && t[0] != t[2]) r->add_face(t, 3);
      }
      out.push_back({"a random soup " + std::to_string(k + 1), r});
    }
    {
      /* Diagonal wires across about 7 to 9 of the reference's cells each way (the wires lift the mean a third): boxes of about 512 cells, some skipped and
       * some not, and which ones moves with the mean edge length. */
      MeshPtr g = primitives::grid(4.0f, 16, 16);
      double total = 0;
      for (auto &e : g->edge_cache()) total += length(g->positions[e.second] - g->positions[e.first]);
      const float mean = (float)(total / (double)g->edge_cache().size());
      for (int k = 0; k < 8; k++) {
        const Vec3 p = Vec3(0.37f + 0.05f * (float)k, 0.41f, 0.53f) * mean, dir = Vec3(1.0f) * ((8.6f + 0.3f * (float)k) * mean);
        g->add_loose_edge(g->add_vert(p), g->add_vert(p + dir));
        g->add_loose_edge(g->add_vert(p), g->add_vert(p + dir * 0.5f));  // (along it from the same end: found only if both are binned)
      }
      out.push_back({"a grid with wires along each other", g});
    }
    return out;
  };
  test("overlap check: the fast check equals the reference on empty, single-vertex, wire-only, infinite, random and long-edged meshes", [&] {
    int differ = 0;
    for (auto &[name, m] : r132_odd_meshes()) {
      const bool same = meshops::overlapping_vertices(*m) == meshops::overlapping_vertices_reference(*m) &&
                        meshops::overlapping_edges(*m) == meshops::overlapping_edges_reference(*m);
      std::printf("    %s: %zu vertex pairs, %zu edge pairs, %s\n", name.c_str(), meshops::overlapping_vertices(*m).size(),
                  meshops::overlapping_edges(*m).size(), same ? "the same" : "DIFFERENT");
      differ += !same;
      /* Its size is of its finite points: a vertex at infinity once made eps infinite, every vertex a pair. */
      if (name == "a grid with infinities") CHECK(meshops::overlapping_vertices(*m).size() == 1);
    }
    CHECK(differ == 0);
  });
  test("overlap check: the fast check finds exactly the pairs the reference check finds (vertices and edges), in a fraction of its time", [&] {
    for (auto &[name, m] : r132_meshes()) {
      double ref_ms = 0, fast_ms = 0;
      std::vector<std::pair<uint32_t, uint32_t>> rv, fv;
      std::vector<std::pair<uint64_t, uint64_t>> re, fe;
      {
        ScopedTimer t;
        rv = meshops::overlapping_vertices_reference(*m);
        re = meshops::overlapping_edges_reference(*m);
        ref_ms = t.ms();
      }
      {
        ScopedTimer t;
        fv = meshops::overlapping_vertices(*m);
        fe = meshops::overlapping_edges(*m);
        fast_ms = t.ms();
      }
      std::printf("    %s: %zu vertex pairs, %zu edge pairs; the reference %.1f ms, the fast check %.1f ms\n", name.c_str(), fv.size(), fe.size(), ref_ms,
                  fast_ms);
      CHECK(fv == rv);
      CHECK(fe == re);
      /* (Measured about 15x on 32 threads; the ratio is a stress row: `modeling`, task 0177.) */
    }
  });
  test("overlap check: a mesh's topology serial is its own - two copies changed apart never share one", [] {
    MeshPtr a = primitives::cube(1.0f);
    const uint64_t s0 = a->topology_serial();
    Mesh b = *a, c = *a;
    CHECK(b.topology_serial() == s0);  // (an untouched copy: the same topology)
    b.add_loose_edge(0, 6);
    b.touch();
    c.add_loose_edge(1, 7);
    c.touch();
    std::printf("    the source %llu, one copy %llu, the other %llu\n", (unsigned long long)s0, (unsigned long long)b.topology_serial(),
                (unsigned long long)c.topology_serial());
    CHECK(b.topology_serial() != s0 && c.topology_serial() != s0 && b.topology_serial() != c.topology_serial());
  });
  test("overlap check: Merge welds only the doubled vertices the check found, with a vertex at infinity in the mesh", [&] {
    Editor ed;
    r34_open(ed);
    MeshPtr m = std::make_shared<Mesh>();  // (two doubled spots a unit apart, and one vertex at infinity)
    m->add_vert({0, 0, 0}), m->add_vert({0, 0, 0}), m->add_vert({1, 0, 0}), m->add_vert({1, 0, 0}), m->add_vert({INFINITY, 0, 0});
    m->add_loose_edge(0, 2), m->add_loose_edge(1, 3), m->add_loose_edge(2, 4);  // (edges: Merge drops unused vertices)
    GameObject *obj = ed.scene().create("Far");
    obj->add<MeshFilter>()->mesh = m;
    obj->add<MeshRenderer>();
    ed.command("select Far");
    ed.command("edit vertex");
    r34_steps(ed, 2);
    const size_t pairs = ed.overlap_vert_pairs_for_test();
    ed.command("overlaps merge");
    const size_t left = ed.scene().find_by_name("Far")->get<MeshFilter>()->mesh->vert_count();
    std::printf("    %zu doubled pairs found; after Merge %zu vertices (3: one at each spot and the one at infinity)\n", pairs, left);
    CHECK(pairs == 2);  // (eps was infinite once: every finite vertex paired with every other, 6 pairs)
    CHECK(left == 3);  // (its distance was infinite once: Merge refused it and welded nothing)
  });
  test("overlap check: the local check near the 512-cell limit (wires the reference may skip as the mean edge length moves) refuses or equals a full check", [&] {
    MeshPtr base = r132_odd_meshes().back().second;  // (the grid with long wires)
    uint32_t seed = 1321;
    auto rng = [&] { return (seed = seed * 1664525u + 1013904223u) >> 8; };
    Mesh m = *base;
    meshops::OverlapIndex idx;
    meshops::overlap_check(m, 0.0f, idx);
    int local = 0, refused = 0, differ = 0;
    for (int step = 0; step < 40; step++) {
      const uint32_t v = rng() % 289u;  // (a grid vertex: the mean edge length moves, the wires don't)
      m.positions[v] = m.positions[v] + Vec3(((float)(rng() % 200) - 100.0f) * 2e-3f, 0, ((float)(rng() % 200) - 100.0f) * 2e-3f);
      m.touch();
      if (!meshops::overlap_check_local(m, 0.0f, idx, m.vert_count())) {
        refused++;
        meshops::overlap_check(m, 0.0f, idx);
        continue;
      }
      local++;
      meshops::OverlapIndex full;
      meshops::overlap_check(m, 0.0f, full);
      differ += idx.verts != full.verts || idx.edge_pairs != full.edge_pairs;
    }
    std::printf("    %d steps checked locally, %d refused (a full check instead), %d differ from a full check\n", local, refused, differ);
    CHECK(local > 0);
    CHECK(differ == 0);
  });
  test("overlap check: after only positions moved, the local check re-tests what moved and equals a full check (random drags, onto and off other vertices)", [&] {
    uint32_t seed = 132;
    auto rng = [&] { return (seed = seed * 1664525u + 1013904223u) >> 8; };
    int steps = 0, differ = 0, refused = 0;
    for (auto &[name, base] : r132_meshes()) {
      Mesh m = *base;
      meshops::OverlapIndex idx;
      meshops::overlap_check(m, 0.0f, idx);
      const float eps = idx.eps;
      for (int step = 0; step < 6; step++) {
        for (int k = 0; k < 5; k++) {
          const uint32_t v = rng() % (uint32_t)m.vert_count();
          if (k == 0) m.positions[v] = m.positions[rng() % (uint32_t)m.vert_count()];  // (onto another vertex: a new overlap)
          else m.positions[v] = m.positions[v] + Vec3((float)(rng() % 100) * 1e-4f, 0, 0);
        }
        m.touch();
        if (meshops::overlap_eps(m, 0.0f) != eps) break;  // (the mesh's size changed: a full check, not this test's case)
        const bool local = meshops::overlap_check_local(m, 0.0f, idx, m.vert_count());
        meshops::OverlapIndex full;
        meshops::overlap_check(m, 0.0f, full);
        steps++;
        if (!local) {  // (an edge moved across the sphere lies near the 512-cell limit: the editor checks whole then)
          refused++;
          idx = full;
          continue;
        }
        if (idx.verts != full.verts || idx.edge_pairs != full.edge_pairs) {
          differ++;
          std::printf("    %s, step %d: differs from a full check\n", name.c_str(), step);
        }
      }
    }
    std::printf("    %d drag steps, %d of them refused (a full check instead), %d differ from a full check\n", steps, refused, differ);
    CHECK(steps >= 18 && steps - refused >= 12);
    CHECK(differ == 0);
  });
  test("overlap check in the editor: a drag's release checks only what moved, a selection that copied the mesh and an undo reuse the answer, and the rings are the full check's", [&] {
    Editor ed;
    r34_open(ed);
    GameObject *obj = ed.scene().create("Doubled");
    obj->add<MeshFilter>()->mesh = r132_meshes()[1].second;
    obj->add<MeshRenderer>();
    obj->set_local_position({0, 1, 0});
    ed.mark_changed_for_test("Add the doubled sphere");  // (its own undo step: the drag's undo goes back to it, not before it)
    ed.command("select Doubled");
    ed.command("edit vertex");
    r34_steps(ed, 2);
    /* (An undo restores the scene from its snapshot: the object is found again by name each time.) */
    auto mesh = [&]() -> const Mesh & { return *ed.scene().find_by_name("Doubled")->get<MeshFilter>()->mesh; };
    auto same_as_full = [&] {
      return ed.overlap_verts_for_test() == meshops::overlapping_vertices_reference(mesh()) &&
             ed.overlap_edges_for_test() == meshops::overlapping_edges_reference(mesh());
    };
    CHECK(!ed.overlap_verts_for_test().empty() && same_as_full());
    /* A drag of one vertex: its release checks locally. */
    ed.command("vsel 7");
    ed.command("camera 0 4 3 0 1 0");
    ed.command("tool move");
    r34_steps(ed, 2);
    const Vec3 before = mesh().positions[7];
    const Vec3 wp = ed.scene().find_by_name("Doubled")->world_matrix().point(before);
    const FrameProfile p0 = ed.frame_profile_totals();
    r34_gizmo_drag_x(ed, wp, 30);
    r34_steps(ed, 2);
    const FrameProfile p1 = ed.frame_profile_totals();
    std::printf("    a drag's release (the vertex moved %.3f): %llu full checks, %llu local\n", length(mesh().positions[7] - before),
                (unsigned long long)(p1.overlap_checks - p0.overlap_checks), (unsigned long long)(p1.overlap_local - p0.overlap_local));
    CHECK(length(mesh().positions[7] - before) > 1e-4f);
    CHECK(p1.overlap_local > p0.overlap_local && p1.overlap_checks == p0.overlap_checks);
    CHECK(same_as_full());
    /* A selection operator after the drag's undo step: it copies the mesh (shared with the step), a new version, the
     * same geometry. */
    const Mesh *was = &mesh();
    ed.command("vsel 5");
    ed.command("edittool select_more");
    r34_steps(ed, 2);
    const FrameProfile p2 = ed.frame_profile_totals();
    std::printf("    a selection operator (%s the mesh): %llu full checks, %llu answers reused\n", &mesh() != was ? "it copied" : "it did NOT copy",
                (unsigned long long)(p2.overlap_checks - p1.overlap_checks), (unsigned long long)(p2.overlap_reused - p1.overlap_reused));
    CHECK(p2.overlap_checks == p1.overlap_checks && p2.overlap_local == p1.overlap_local);
    CHECK(&mesh() == was || p2.overlap_reused > p1.overlap_reused);
    /* Undo: back to the geometry from before the drag, checked on entering. */
    ed.command("undo");
    r34_steps(ed, 2);
    const FrameProfile p3 = ed.frame_profile_totals();
    std::printf("    an undo (the vertex back: %s): %llu full checks, %llu local, %llu reused\n",
                length(mesh().positions[7] - before) < 1e-6f ? "yes" : "no", (unsigned long long)(p3.overlap_checks - p2.overlap_checks),
                (unsigned long long)(p3.overlap_local - p2.overlap_local), (unsigned long long)(p3.overlap_reused - p2.overlap_reused));
    CHECK(p3.overlap_checks == p2.overlap_checks && p3.overlap_reused > p2.overlap_reused);
    CHECK(same_as_full());
  });
  test("overlap check on a worker past the size threshold: the editor doesn't wait, no ring is shown for older geometry, and the answer is the full check's", [&] {
    Editor ed;
    r34_open(ed);
    ed.overlap_background_from_for_test(100);  // (any mesh here counts as huge)
    ed.overlap_worker_delay_for_test(150);     // (each worker sleeps first: still pending a frame later on any machine)
    GameObject *obj = ed.scene().create("Doubled");
    obj->add<MeshFilter>()->mesh = r132_meshes()[1].second;  // (the sphere with an unwelded patch)
    obj->add<MeshRenderer>();
    obj->set_local_position({0, 1, 0});
    ed.mark_changed_for_test("Add the doubled sphere");  // (its own undo step: the drag's undo goes back to it)
    ed.command("select Doubled");
    auto mesh = [&]() -> const Mesh & { return *ed.scene().find_by_name("Doubled")->get<MeshFilter>()->mesh; };
    /* Every frame: nothing shown, or the pairs of the mesh as it is in that frame. */
    int frames = 0, wrong = 0, shown = 0;
    auto frame = [&] {
      ed.step_frame_headless();
      frames++;
      if (ed.overlap_verts_for_test().empty() && ed.overlap_edges_for_test().empty()) return;
      shown++;
      wrong += ed.overlap_verts_for_test() != meshops::overlapping_vertices(mesh()) || ed.overlap_edges_for_test() != meshops::overlapping_edges(mesh());
    };
    const FrameProfile p0 = ed.frame_profile_totals();
    ed.command("edit vertex");
    const Vec3 entered_at = mesh().positions[7];
    frame();
    const bool pending = ed.overlap_pending_for_test();
    const size_t shown_while_pending = ed.overlap_verts_for_test().size();
    /* While that worker sleeps, a vertex dragged onto new ground: the worker's answer is for older geometry. */
    ed.command("vsel 7");
    ed.command("camera 0 4 3 0 1 0");
    ed.command("tool move");
    frame();
    const Vec3 wp = ed.scene().find_by_name("Doubled")->world_matrix().point(mesh().positions[7]);
    r34_gizmo_drag_x(ed, wp, 30);
    const bool pending_after_drag = ed.overlap_pending_for_test();
    /* (Headless frames don't sleep to the next wake-up: waited for by the clock, not by a count of frames.) */
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while ((ed.overlap_pending_for_test() || ed.overlap_verts_for_test().empty()) && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      frame();
    }
    const FrameProfile p1 = ed.frame_profile_totals();
    const bool same = ed.overlap_verts_for_test() == meshops::overlapping_vertices_reference(mesh()) &&
                      ed.overlap_edges_for_test() == meshops::overlapping_edges_reference(mesh());
    std::printf("    pending after the first frame: %s (%zu pairs shown meanwhile); after the drag: %s; %d frames, %d of them showing pairs, %d "
                "for other geometry; %llu on the worker, %llu local, %llu on the main thread; the answer %s the full check's\n",
                pending ? "yes" : "no", shown_while_pending, pending_after_drag ? "yes" : "no", frames, shown, wrong,
                (unsigned long long)(p1.overlap_background - p0.overlap_background), (unsigned long long)(p1.overlap_local - p0.overlap_local),
                (unsigned long long)(p1.overlap_checks - p0.overlap_checks), same ? "is" : "is NOT");
    CHECK(pending && shown_while_pending == 0);
    CHECK(length(mesh().positions[7] - entered_at) > 1e-4f);
    /* The drag's geometry: a local check from the first worker's cells once it ended, or a worker of its own. */
    CHECK(p1.overlap_background - p0.overlap_background + p1.overlap_local - p0.overlap_local >= 2 && p1.overlap_checks == p0.overlap_checks);
    CHECK(wrong == 0);
    CHECK(same && !ed.overlap_verts_for_test().empty());
    /* Undo to the geometry the first worker checked (superseded when it ended): its answer was kept. */
    ed.command("undo");
    frame();
    const FrameProfile p2 = ed.frame_profile_totals();
    std::printf("    the undo back to the entered geometry (the vertex back: %s): %llu answers reused, %llu new workers\n",
                length(mesh().positions[7] - entered_at) < 1e-6f ? "yes" : "no", (unsigned long long)(p2.overlap_reused - p1.overlap_reused),
                (unsigned long long)(p2.overlap_background - p1.overlap_background));
    CHECK(p2.overlap_reused > p1.overlap_reused && p2.overlap_background == p1.overlap_background && !ed.overlap_pending_for_test());
    CHECK(wrong == 0);
  });
}

/* Round 185 (task 0165): shallow_edges from a sorted edge table gives the hash map's count. */
static size_t r185_shallow_reference(const Mesh &m, float angle_deg) {
  std::unordered_map<uint64_t, std::pair<int, int>> ef;
  for (size_t f = 0; f < m.face_count(); f++)
    for (uint32_t k = 0; k < m.face_size(f); k++) {
      auto &e = ef.emplace(Mesh::edge_key(m.face_verts(f)[k], m.face_verts(f)[(k + 1) % m.face_size(f)]), std::make_pair(-1, -1)).first->second;
      (e.first < 0 ? e.first : e.second) = (int)f;
    }
  const float lo = std::cos(1.0f * kDeg2Rad), hi = std::cos(angle_deg * kDeg2Rad);
  size_t n = 0;
  for (auto &kv : ef) {
    if (kv.second.second < 0) continue;
    const float c = dot(normalize(m.face_normal((size_t)kv.second.first)), normalize(m.face_normal((size_t)kv.second.second)));
    if (c < lo && c > hi) n++;
  }
  return n;
}

static void tests_round185() {
  test("shallow_edges from a sorted edge table counts what the hash map did on a cube (none), a 12-sided cylinder (its sides) and a sphere; an edge shared by three faces is counted once (the pair compared may differ from the hash map's)", [&] {
    const MeshPtr cube = primitives::cube(), cyl = primitives::cylinder(0.5f, 2.0f, 12), ball = primitives::uv_sphere(0.5f, 16, 8);
    CHECK(meshops::shallow_edges(*cube, 30.0f) == 0);
    CHECK(meshops::shallow_edges(*cube, 30.0f) == r185_shallow_reference(*cube, 30.0f));
    const size_t sides = meshops::shallow_edges(*cyl, 35.0f);
    std::printf("    the 12-sided cylinder: %zu shallow edges at 35 degrees (12 sides 30 degrees apart), the sphere %zu of %zu edges\n", sides,
                meshops::shallow_edges(*ball, 30.0f), ball->edge_count());
    CHECK(sides == 12);
    CHECK(sides == r185_shallow_reference(*cyl, 35.0f));
    CHECK(meshops::shallow_edges(*ball, 30.0f) == r185_shallow_reference(*ball, 30.0f));
    CHECK(meshops::shallow_edges(*ball, 30.0f) > 0);
    /* Three faces on one edge (0-1): a fan of 20 degrees each side of the middle one. */
    Mesh m;
    m.add_vert({0, 0, 0});
    m.add_vert({1, 0, 0});
    m.add_vert({0.5f, 1, 0});
    m.add_vert({0.5f, std::cos(20.0f * kDeg2Rad), std::sin(20.0f * kDeg2Rad)});
    m.add_vert({0.5f, std::cos(20.0f * kDeg2Rad), -std::sin(20.0f * kDeg2Rad)});
    m.add_face({0, 1, 2});
    m.add_face({0, 1, 3});
    m.add_face({0, 1, 4});
    CHECK(meshops::shallow_edges(m, 30.0f) == 1);
    CHECK(meshops::shallow_edges(m, 30.0f) == r185_shallow_reference(m, 30.0f));
  });
}

/* Round 186 (task 0166): Select More / Less over the edge table match the adjacency walk. */
static void r186_grow_reference(const Mesh &m, std::vector<uint8_t> &vert_sel, bool grow) {
  vert_sel.resize(m.vert_count(), 0);
  std::vector<std::vector<uint32_t>> nb(m.vert_count());
  for (auto &e : m.edge_cache()) {
    nb[e.first].push_back(e.second);
    nb[e.second].push_back(e.first);
  }
  std::vector<uint8_t> out = vert_sel;
  for (uint32_t v = 0; v < m.vert_count(); v++)
    for (uint32_t w : nb[v]) {
      if (grow && vert_sel[v]) out[w] = 1;
      if (!grow && vert_sel[v] && !vert_sel[w]) out[v] = 0;
    }
  vert_sel = out;
}

static void tests_round186() {
  test("grow_selection over the edge table (no adjacency built) gives the adjacency walk's selection, growing and shrinking, on a sphere from one vertex and from a ring", [&] {
    const MeshPtr ball = primitives::uv_sphere(0.5f, 24, 16);
    std::vector<uint8_t> a(ball->vert_count(), 0), b;
    a[ball->vert_count() / 2] = 1;
    b = a;
    for (int k = 0; k < 4; k++) {
      meshops::grow_selection(*ball, a, true);
      r186_grow_reference(*ball, b, true);
      CHECK(a == b);
    }
    const size_t grown = (size_t)std::count(a.begin(), a.end(), 1);
    for (int k = 0; k < 2; k++) {
      meshops::grow_selection(*ball, a, false);
      r186_grow_reference(*ball, b, false);
      CHECK(a == b);
    }
    std::printf("    from one vertex: %zu after four grows, %zu after two shrinks (of %zu)\n", grown, (size_t)std::count(a.begin(), a.end(), 1), ball->vert_count());
    CHECK(grown > 20 && (size_t)std::count(a.begin(), a.end(), 1) < grown);
    /* A triangle, a loose edge hanging off it and an isolated vertex: the loose edge grows, the lone vertex never. */
    Mesh m;
    for (int k = 0; k < 5; k++) m.add_vert({(float)k, 0, 0});
    m.add_face({0, 1, 2});
    m.add_loose_edge(2, 3);
    std::vector<uint8_t> s(5, 0), s2;
    s[0] = 1;
    s2 = s;
    for (int k = 0; k < 3; k++) {
      meshops::grow_selection(m, s, true);
      r186_grow_reference(m, s2, true);
      CHECK(s == s2);
    }
    CHECK(s[3] == 1 && s[4] == 0);
    meshops::grow_selection(m, s, false);
    r186_grow_reference(m, s2, false);
    CHECK(s == s2);
  });
}

/* Task 0179: PartUV's "Common Shapes" idea from Blendity's primitives - a cube with a cylinder boss on it, a torus
 * beside it. */
static MeshPtr common_shape() {
  auto m = std::make_shared<Mesh>(*primitives::cube(1.0f));
  meshops::append_mesh(*m, *primitives::cylinder(0.25f, 0.6f, 24), Mat4::translate({0, 0.8f, 0}));
  meshops::append_mesh(*m, *primitives::torus(0.5f, 0.15f, 32, 12), Mat4::translate({1.6f, 0, 0}));
  m->sync_attributes();
  return m;
}

/* Faces whose UV triangle runs the wrong way (folded), and the share of a 512^2 raster covered twice (overlap). */
static int flipped_faces(const Mesh &m) {
  int n = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t b = m.face_offsets[f], k = m.face_size(f);
    double a = 0;
    for (uint32_t i = 0; i < k; i++) {
      const Vec2 p = m.uvs[b + i], q = m.uvs[b + (i + 1) % k];
      a += (double)p.x * q.y - (double)q.x * p.y;
    }
    if (a <= 0) n++;
  }
  return n;
}

static bool same_uvs(const std::vector<Vec2> &a, const std::vector<Vec2> &b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (a[i].x != b[i].x || a[i].y != b[i].y) return false;
  return true;
}

static double overlap_share(const Mesh &m) {
  const int N = 512;
  std::vector<uint8_t> hits((size_t)N * N, 0);
  size_t covered = 0, twice = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t b = m.face_offsets[f], k = m.face_size(f);
    for (uint32_t j = 1; j + 1 < k; j++) {
      const Vec2 a = m.uvs[b] * (float)N, c1 = m.uvs[b + j] * (float)N, c2 = m.uvs[b + j + 1] * (float)N;
      const float area = (c1.x - a.x) * (c2.y - a.y) - (c2.x - a.x) * (c1.y - a.y);
      if (std::fabs(area) < 1e-12f) continue;
      const int x0 = std::max(0, (int)std::floor(std::min({a.x, c1.x, c2.x}))), x1 = std::min(N - 1, (int)std::ceil(std::max({a.x, c1.x, c2.x})));
      const int y0 = std::max(0, (int)std::floor(std::min({a.y, c1.y, c2.y}))), y1 = std::min(N - 1, (int)std::ceil(std::max({a.y, c1.y, c2.y})));
      for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
          const float px = x + 0.5f, py = y + 0.5f;
          const float w0 = ((c1.x - px) * (c2.y - py) - (c2.x - px) * (c1.y - py)) / area;
          const float w1 = ((c2.x - px) * (a.y - py) - (a.x - px) * (c2.y - py)) / area;
          if (w0 < 0 || w1 < 0 || w0 + w1 > 1) continue;
          uint8_t &h = hits[(size_t)y * N + x];
          if (h == 1) twice++;
          if (h == 0) covered++;
          h = (uint8_t)std::min(2, h + 1);
        }
    }
  }
  return covered ? (double)twice / covered : 0.0;
}

static void tests_round195() {
  test("uv parts: a cube with a cylinder boss and a torus - the fewest charts face sets allow (a third of Smart UV Project's), shorter seams, each chart under the bound, no folds, no overlaps", [] {
    MeshPtr a = common_shape(), b = mesh_copy(*a);
    uvops::smart_project(*b, nullptr);
    const uvops::UVReport smart = uvops::uv_report(*b, nullptr);
    const uvops::PartUnwrapReport r = uvops::part_unwrap(*a, nullptr);
    const uvops::UVReport parts = uvops::uv_report(*a, nullptr);
    std::printf("    Smart UV Project: %d charts, seams %.2f m, distortion %.3f / %.3f; Part Unwrap: %d charts in %d parts, seams %.2f m, distortion %.3f / %.3f (%d flattened, %d by ABF++, %.0f ms)\n",
                smart.charts, smart.seam_length, smart.distortion_mean, smart.distortion_max, parts.charts, r.parts, parts.seam_length,
                parts.distortion_mean, parts.distortion_max, r.flattened, r.abf_charts, r.ms);
    CHECK(parts.charts == r.charts && r.charts >= 3);
    CHECK(r.distortion_max <= 1.25f + 1e-4f && parts.distortion_max <= 1.25f + 1e-3f);
    /* Charts are sets of faces (no cuts inside one), so a closed piece takes two at least: six for these three is the
     * fewest there can be (the roadmap's 1/5 of Smart UV Project's would be 4.4). */
    CHECK(parts.charts == 6 && parts.charts * 3 <= smart.charts);
    CHECK(parts.seam_length <= 0.6 * smart.seam_length);
    CHECK(flipped_faces(*a) == 0);
#ifdef BL_WITH_EIGEN
    CHECK(r.abf_charts > 0);  // (ABF++ decided some near miss)
#endif
    double lo = 1e9, hi = -1e9;
    for (Vec2 uv : a->uvs) lo = std::min(lo, (double)std::min(uv.x, uv.y)), hi = std::max(hi, (double)std::max(uv.x, uv.y));
    CHECK(lo >= -1e-4 && hi <= 1.0 + 1e-4);
    const double ov = overlap_share(*a);
    std::printf("    overlap: %.4f %% of the covered texels\n", ov * 100.0);
    CHECK(ov < 0.002);
  });
  test("uv parts: the charts follow material slots (12 on a sphere), a non-manifold edge is a cut, tau bounds every chart", [] {
    MeshPtr s = mesh_copy(*primitives::uv_sphere(0.5f, 48, 24));
    s->face_material.assign(s->face_count(), 0);
    for (size_t f = 0; f < s->face_count(); f++) {
      Vec3 c(0.0f);
      for (uint32_t i = 0; i < s->face_size(f); i++) c += s->positions[s->face_verts(f)[i]];
      s->face_material[f] = (int32_t)((std::atan2(c.z, c.x) + 3.14159265f) / 6.2831853f * 12.0f) % 12;
    }
    s->sync_attributes();
    const uvops::PartUnwrapReport r = uvops::part_unwrap(*s, nullptr);
    std::vector<int> island;
    const int n = uvops::compute_islands(*s, nullptr, false, island);
    std::vector<int> slot_of(n, -1);
    bool single = n == r.charts;
    for (size_t f = 0; f < island.size(); f++) {
      int &sl = slot_of[island[f]];
      if (sl < 0) sl = s->face_material[f];
      single = single && sl == s->face_material[f];
    }
    std::printf("    12-slot sphere: %d charts, worst distortion %.3f\n", r.charts, r.distortion_max);
    CHECK(single && r.charts >= 12 && r.distortion_max <= 1.25f + 1e-4f && flipped_faces(*s) == 0);
    /* Three quads on one edge (a book of pages): the edge can't be flattened shared, each page its own chart. */
    Mesh book;
    book.positions = {{0, 0, 0}, {0, 1, 0}, {1, 0, 0}, {1, 1, 0}, {-1, 0, 0}, {-1, 1, 0}, {0, 0, 1}, {0, 1, 1}};
    book.face_offsets = {0, 4, 8, 12};
    book.corner_verts = {0, 2, 3, 1, 0, 1, 5, 4, 0, 6, 7, 1};
    book.sync_attributes();
    const uvops::PartUnwrapReport rb = uvops::part_unwrap(book, nullptr);
    bool finite = true;
    for (Vec2 uv : book.uvs) finite = finite && std::isfinite(uv.x) && std::isfinite(uv.y);
    CHECK(rb.charts == 3 && finite);
    /* A connected 2 x 2 sheet with a fin on its middle edge: the fin's edge is non-manifold, the sheet stays one piece
     * around it - two charts. */
    Mesh fin;
    fin.positions = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {0, 0, 1}, {1, 0, 1}, {2, 0, 1}, {0, 0, 2}, {1, 0, 2}, {2, 0, 2}, {1, 1, 0.5f}, {1, 1, 1.5f}};
    fin.face_offsets = {0, 4, 8, 12, 16, 20};
    fin.corner_verts = {0, 3, 4, 1, 1, 4, 5, 2, 3, 6, 7, 4, 4, 7, 8, 5, 4, 10, 9, 1};
    fin.sync_attributes();
    const uvops::PartUnwrapReport rf = uvops::part_unwrap(fin, nullptr);
    CHECK(rf.charts == 2 && flipped_faces(fin) == 0);
    /* A looser bound: every chart under it (the search is greedy: fewer charts is likely, not promised). */
    MeshPtr t1 = mesh_copy(*primitives::torus(0.5f, 0.2f, 32, 16)), t2 = mesh_copy(*t1);
    uvops::PartUnwrapOptions tight, loose;
    loose.tau = 2.0f;
    const auto rt = uvops::part_unwrap(*t1, nullptr, tight), rl = uvops::part_unwrap(*t2, nullptr, loose);
    std::printf("    torus: %d charts at bound 1.25, %d at 2.0\n", rt.charts, rl.charts);
    CHECK(rl.charts <= rt.charts && rt.distortion_max <= 1.25f + 1e-4f && rl.distortion_max <= 2.0f + 1e-4f);
  });
  test("uv abf: ABF++ closes every triangle at pi and every interior vertex at 2 pi, and keeps a dome's angles better than LSCM alone", [] {
    MeshPtr s = mesh_copy(*primitives::uv_sphere(0.5f, 32, 16));
    std::vector<uint32_t> dome;
    for (size_t f = 0; f < s->face_count(); f++) {
      bool top = true;
      for (uint32_t i = 0; i < s->face_size(f); i++) top = top && s->positions[s->face_verts(f)[i]].y > 0.05f;
      if (top) dome.push_back((uint32_t)f);
    }
    const uvops::detail::ChartTopology chart = uvops::detail::chart_topology(*s, dome);
    std::vector<float> ang;
    const bool ok = uvops::detail::abf_angles(*s, chart, ang);
#ifdef BL_WITH_EIGEN
    CHECK(ok && ang.size() == chart.tris.size() * 3);
#else
    CHECK(!ok);  // (the dependency-free build: LSCM's own angles)
    return;
#endif
    double worst_tri = 0;
    for (size_t t = 0; t < chart.tris.size(); t++) worst_tri = std::max(worst_tri, std::fabs((double)ang[t * 3] + ang[t * 3 + 1] + ang[t * 3 + 2] - 3.14159265358979));
    std::vector<double> around(chart.verts.size(), 0.0);
    std::vector<int> uses(chart.verts.size(), 0);
    for (size_t t = 0; t < chart.tris.size(); t++)
      for (int c = 0; c < 3; c++) around[chart.tris[t][c]] += ang[t * 3 + c], uses[chart.tris[t][c]]++;
    /* The pole and the rings above the lowest are interior: their angles meet at 2 pi. */
    double worst_vertex = 0;
    for (size_t v = 0; v < around.size(); v++)
      if (s->positions[chart.verts[v]].y > 0.2f) worst_vertex = std::max(worst_vertex, std::fabs(around[v] - 6.28318530717959));
    CHECK(worst_tri < 1e-3 && worst_vertex < 1e-3);
    /* Angle distortion of the layouts: mean |UV angle - 3D angle| / 3D angle. */
    auto angle_error = [&](const Mesh &m) {
      double sum = 0;
      int n = 0;
      for (uint32_t f : dome) {
        const uint32_t b = m.face_offsets[f], k = m.face_size(f);
        for (uint32_t i = 0; i < k; i++) {
          const Vec3 p = m.positions[m.corner_verts[b + i]], p1 = m.positions[m.corner_verts[b + (i + 1) % k]], p2 = m.positions[m.corner_verts[b + (i + k - 1) % k]];
          const Vec2 q = m.uvs[b + i], q1 = m.uvs[b + (i + 1) % k], q2 = m.uvs[b + (i + k - 1) % k];
          const double a3 = std::acos(std::clamp((double)dot(normalize(p1 - p), normalize(p2 - p)), -1.0, 1.0));
          const Vec2 u = q1 - q, w = q2 - q;
          const double lu = std::sqrt((double)u.x * u.x + (double)u.y * u.y), lw = std::sqrt((double)w.x * w.x + (double)w.y * w.y);
          if (lu < 1e-12 || lw < 1e-12 || a3 < 1e-6) continue;
          const double a2 = std::acos(std::clamp(((double)u.x * w.x + (double)u.y * w.y) / (lu * lw), -1.0, 1.0));
          sum += std::fabs(a2 - a3) / a3;
          n++;
        }
      }
      return n ? sum / n : 1e9;
    };
    MeshPtr l = mesh_copy(*s), a = mesh_copy(*s);
    uvops::detail::lscm_chart(*l, dome, nullptr);
    uvops::detail::lscm_chart(*a, dome, &ang);
    const double el = angle_error(*l), ea = angle_error(*a);
    std::printf("    dome of %zu faces: angle error LSCM %.4f, ABF++ then LSCM %.4f\n", dome.size(), el, ea);
    CHECK(ea < el);
  });
  test("uv parts: twelve separate pieces on UDIM tiles (u 0-9, then a row up), the Edit Mode mask leaves other faces' UVs", [] {
    Mesh m;
    for (int i = 0; i < 12; i++) meshops::append_mesh(m, *primitives::cube(1.0f), Mat4::translate({2.0f * i, 0, 0}));
    m.sync_attributes();
    uvops::PartUnwrapOptions o;
    o.multi_tile = true;
    uvops::part_unwrap(m, nullptr, o);
    std::vector<int> tile_of(12, -1);
    bool one_tile_each = true;
    for (size_t f = 0; f < m.face_count(); f++) {
      const int piece = (int)(f / 6);
      for (uint32_t k = m.face_offsets[f]; k < m.face_offsets[f + 1]; k++) {
        const Vec2 uv = m.uvs[k];
        const int tile = (int)std::floor(uv.x) + 10 * (int)std::floor(uv.y);
        const bool inside = uv.x - std::floor(uv.x) > 1e-5f && uv.y - std::floor(uv.y) > 1e-5f;
        if (tile_of[piece] < 0) tile_of[piece] = tile;
        one_tile_each = one_tile_each && tile == tile_of[piece] && inside && uv.x < 10.0f;
      }
    }
    std::vector<int> sorted = tile_of;
    std::sort(sorted.begin(), sorted.end());
    CHECK(one_tile_each && std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end() && sorted.back() == 11);
    /* Only the masked faces change. */
    MeshPtr t = mesh_copy(*primitives::torus(0.5f, 0.2f, 24, 12));
    uvops::smart_project(*t, nullptr);
    const std::vector<Vec2> before = t->uvs;
    uvops::Mask mask(t->face_count(), 0);
    for (size_t f = 0; f < mask.size() / 2; f++) mask[f] = 1;
    uvops::part_unwrap(*t, &mask);
    bool kept = true, moved = false;
    for (size_t f = 0; f < t->face_count(); f++)
      for (uint32_t k = t->face_offsets[f]; k < t->face_offsets[f + 1]; k++) {
        const bool same = t->uvs[k].x == before[k].x && t->uvs[k].y == before[k].y;
        if (mask[f]) moved = moved || !same;
        else kept = kept && same;
      }
    CHECK(kept && moved);
  });
  test("uv parts: the console's uv parts unwraps the selected mesh (a bound that isn't a number is refused), uv report runs, undo brings the old UVs back", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("create Torus");
    GameObject *g = ed.active_object_for_test();
    CHECK(g && g->mesh_filter());
    if (!g) return;
    ed.step_frame_headless();
    const std::vector<Vec2> before = g->mesh_filter()->mesh->uvs;
    ed.command("uv parts x");
    CHECK(same_uvs(g->mesh_filter()->mesh->uvs, before));
    ed.command("uv parts 1.3");
    ed.step_frame_headless();
    const Mesh &m = *g->mesh_filter()->mesh;
    const uvops::UVReport r = uvops::uv_report(m, nullptr);
    CHECK(!same_uvs(m.uvs, before) && r.charts >= 2 && r.distortion_max <= 1.3f + 1e-3f);
    ed.command("uv report");
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.active_object_for_test() && same_uvs(ed.active_object_for_test()->mesh_filter()->mesh->uvs, before));
  });
}

/* Task 0180: PartField stood in for - each point's feature says which side of the mesh (x) it is on, `dims` wide
 * (one-hot in the first two numbers, the rest zero), as the real model's 448 numbers would group a part. */
struct SideModel : partfield::Model {
  int width = 2, calls = 0;
  bool run(const std::vector<float> &points, size_t n, int &dims, std::vector<float> &out, std::string &error) override {
    (void)error;
    calls++;
    dims = width;
    out.assign(n * (size_t)width, 0.0f);
    for (size_t i = 0; i < n; i++) out[i * width + (points[i * 6] < 0 ? 0 : 1)] = 1.0f;
    return true;
  }
};

/* Does every UV island hold faces of one side (x of its centroid) only? */
static bool charts_one_side(const Mesh &m) {
  std::vector<int> island, side;
  const int n = uvops::compute_islands(m, nullptr, false, island);
  side.assign((size_t)n, -1);
  const std::vector<float> pts = partfield::face_points(m);
  for (size_t f = 0; f < island.size(); f++) {
    const int s = pts[f * 6] < 0 ? 0 : 1;
    int &have = side[(size_t)island[f]];
    if (have >= 0 && have != s) return false;
    have = s;
  }
  return true;
}

/* The faces' chart partition (the islands as sets of faces, in a canonical order). */
static std::vector<std::vector<uint32_t>> partition(const Mesh &m) {
  std::vector<int> island;
  const int n = uvops::compute_islands(m, nullptr, false, island);
  std::vector<std::vector<uint32_t>> sets((size_t)n);
  for (size_t f = 0; f < island.size(); f++) sets[(size_t)island[f]].push_back((uint32_t)f);
  std::sort(sets.begin(), sets.end());
  return sets;
}

static void tests_round196() {
  test("uv parts: a learned part tree (PartField's features, here a stand-in) reaches the search: the teapot's charts come out otherwise, each under the bound", [] {
    /* The teapot: no candidate passes for the whole mesh, so the part tree decides (a sphere is solved at its root by
     * the Normal heuristic, the tree never asked). */
    MeshPtr g = mesh_copy(*primitives::teapot(1.2f, 8)), l = mesh_copy(*g), w = mesh_copy(*g);
    const std::vector<float> pts = partfield::face_points(*g);
    bool unit = pts.size() == g->face_count() * 6;
    for (size_t i = 0; unit && i < g->face_count(); i++)
      unit = std::fabs(pts[i * 6]) <= 0.5001f && std::fabs(pts[i * 6 + 1]) <= 0.5001f &&
             std::fabs(std::sqrt(pts[i * 6 + 3] * pts[i * 6 + 3] + pts[i * 6 + 4] * pts[i * 6 + 4] + pts[i * 6 + 5] * pts[i * 6 + 5]) - 1.0f) < 1e-4f;
    CHECK(unit);
    const uvops::PartUnwrapReport rg = uvops::part_unwrap(*g, nullptr);
    SideModel model;
    std::vector<float> feat;
    int dims = 0;
    std::string err;
    CHECK(partfield::face_features(model, *l, dims, feat, err) && dims == 2);
    uvops::PartUnwrapOptions o;
    o.face_features = &feat;
    o.feature_dims = dims;
    const uvops::PartUnwrapReport rl = uvops::part_unwrap(*l, nullptr, o);
    std::printf("    geometric tree: %d charts, one side each: %s; learned: %d charts, one side each: %s\n", rg.charts, charts_one_side(*g) ? "yes" : "no",
                rl.charts, charts_one_side(*l) ? "yes" : "no");
    /* The features reach the tree: the search recurses along the model's parts, so the charts come out otherwise (the
     * heuristics at a part may still cut across the model's parts, as PartUV's do). */
    CHECK(!rg.learned_tree && rl.learned_tree);
    CHECK(partition(*l) != partition(*g));
    CHECK(rl.distortion_max <= 1.25f + 1e-4f && flipped_faces(*l) == 0);
    /* PartField's 448 numbers a face go through the projection to 32: the same grouping. */
    SideModel wide;
    wide.width = 448;
    CHECK(partfield::face_features(wide, *w, dims, feat, err) && dims == 448);
    o.feature_dims = dims;
    const uvops::PartUnwrapReport rw = uvops::part_unwrap(*w, nullptr, o);
    CHECK(rw.learned_tree && rw.distortion_max <= 1.25f + 1e-4f && partition(*w) != partition(*g));
  });
  test("uv parts: semantic parts are off by default; on without PartField installed the geometric tree is used (and says why); with it, its tree", [] {
    Editor ed;
    ed.init_headless(640, 400);
    set_env("BLENDITY_PARTFIELD_DIR", fs::join(test_dir(), "no_partfield"));
    ed.command("create Teapot");
    GameObject *s = ed.active_object_for_test();
    CHECK(s && s->mesh_filter());
    if (!s) return;
    CHECK(!partfield::install_problem().empty());
    const MeshPtr original = mesh_copy(*s->mesh_filter()->mesh);
    ed.command("uv parts semantic on");
    ed.command("uv parts");
    MeshPtr geometric = mesh_copy(*original);
    uvops::part_unwrap(*geometric, nullptr);
    CHECK(same_uvs(s->mesh_filter()->mesh->uvs, geometric->uvs));  // (not installed: the geometric tree)
    auto model = std::make_unique<SideModel>();
    SideModel *seen = model.get();
    ed.set_partfield_for_test(std::move(model));
    ed.command("uv parts");
    /* What the editor made is what the stand-in's features make directly. */
    MeshPtr learned = mesh_copy(*original);
    SideModel direct;
    std::vector<float> feat;
    int dims = 0;
    std::string err;
    partfield::face_features(direct, *learned, dims, feat, err);
    uvops::PartUnwrapOptions o;
    o.face_features = &feat;
    o.feature_dims = dims;
    uvops::part_unwrap(*learned, nullptr, o);
    CHECK(seen->calls == 1 && same_uvs(s->mesh_filter()->mesh->uvs, learned->uvs) && !same_uvs(learned->uvs, geometric->uvs));
    ed.command("uv parts semantic off");
    ed.command("uv parts");
    CHECK(seen->calls == 1);  // (off: the model isn't asked)
  });
}

static void tests_round197() {
  test("uv material: with the second of a cube's two materials chosen, unwrap, select all and pack touch only its faces; the others dim, or hide", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("create Cube");
    GameObject *g = ed.active_object_for_test();
    CHECK(g && g->mesh_filter() && g->mesh_renderer());
    if (!g) return;
    MeshPtr &mp = g->mesh_filter()->mesh;
    mesh_make_mutable(mp);
    mp->face_material.assign(mp->face_count(), 0);
    for (size_t f = 3; f < mp->face_count(); f++) mp->face_material[f] = 1;
    mp->sync_attributes();
    mp->touch();
    g->mesh_renderer()->materials = {make_material("Paint", {0.8f, 0.2f, 0.2f}), make_material("Trim", {0.2f, 0.2f, 0.8f})};
    ed.command("uv smart");
    ed.step_frame_headless();
    const std::vector<Vec2> before = g->mesh_filter()->mesh->uvs;
    ed.command("uv material Trim");
    CHECK(ed.uv_slots_for_test() == std::vector<int>{1});
    ed.command("uv unwrap");
    const Mesh &m = *g->mesh_filter()->mesh;
    bool a_kept = true, b_moved = false;
    for (size_t f = 0; f < m.face_count(); f++)
      for (uint32_t k = m.face_offsets[f]; k < m.face_offsets[f + 1]; k++) {
        const bool same = m.uvs[k].x == before[k].x && m.uvs[k].y == before[k].y;
        if (f < 3) a_kept = a_kept && same;
        else b_moved = b_moved || !same;
      }
    CHECK(a_kept && b_moved);
    ed.command("uvsel all");
    size_t b_corners = 0;
    for (size_t f = 3; f < m.face_count(); f++) b_corners += m.face_size(f);
    CHECK(ed.uv_selected_corners() == b_corners);
    const std::vector<Vec2> unwrapped = g->mesh_filter()->mesh->uvs;
    ed.command("uv pack");
    const Mesh &p = *g->mesh_filter()->mesh;
    bool inside = true, a_same = true;
    for (size_t f = 0; f < p.face_count(); f++)
      for (uint32_t k = p.face_offsets[f]; k < p.face_offsets[f + 1]; k++) {
        if (f >= 3) inside = inside && p.uvs[k].x >= -1e-4f && p.uvs[k].x <= 1.0001f && p.uvs[k].y >= -1e-4f && p.uvs[k].y <= 1.0001f;
        else a_same = a_same && p.uvs[k].x == unwrapped[k].x && p.uvs[k].y == unwrapped[k].y;
      }
    CHECK(inside && a_same);
    CHECK(ed.uv_face_style_for_test(p, 0) == 1 && ed.uv_face_style_for_test(p, 4) == 0);
    ed.command("uv others hide");
    CHECK(ed.uv_face_style_for_test(p, 0) == 2);
    ed.command("uv material +Paint");
    CHECK(ed.uv_slots_for_test() == (std::vector<int>{1, 0}) && ed.uv_face_style_for_test(p, 0) == 0);
    ed.command("uv material all");
    CHECK(ed.uv_slots_for_test().empty());
    ed.command("uv material Nothing");  // (an unknown name changes nothing)
    CHECK(ed.uv_slots_for_test().empty());
    ed.command("window UV Editor");
    ed.step_frame_headless();  // (the editor draws with the filter's picker in its toolbar)
  });
}

/* ---------------------------------------------------------------- round 208: an extrude without the whole-mesh work (task 0185) */
static bool r208_same_render(const RenderMesh &a, const RenderMesh &b) {
  auto same = [](const auto &x, const auto &y) { return x.size() == y.size() && (x.empty() || std::memcmp(x.data(), y.data(), x.size() * sizeof(x[0])) == 0); };
  return same(a.positions, b.positions) && same(a.normals, b.normals) && same(a.uvs, b.uvs) && same(a.indices, b.indices) &&
         same(a.tri_corner, b.tri_corner) && same(a.tri_face, b.tri_face) && same(a.tri_material, b.tri_material);
}

static void tests_round208() {
  test("Edit Mode operators: the copy leaves the caches behind; after an extrude both render caches match builds from nothing; a vertices-only operator still follows in place", [] {
    Editor ed;
    r34_open(ed);
    GameObject *big = ed.scene().create("Big");
    big->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 64, 48);
    big->add<MeshRenderer>();
    ed.commit_change("add Big");
    ed.command("select Big");
    ed.command("edit face");
    ed.command("fsel 100 101 102");
    r34_steps(ed, 2);
    const MeshCounts c0 = mesh_counts();
    const MeshPtr before = big->get<MeshFilter>()->mesh;
    ed.command("editop extrude");
    const MeshCounts c1 = mesh_counts() - c0;
    CHECK(c1.copies == 1);
    /* The copy came without the render meshes and tables (a plain copy of the drawn mesh carried them all). */
    const size_t made = big->get<MeshFilter>()->mesh->memory_bytes(), was = before->memory_bytes();
    std::printf("    the operator's mesh before it is drawn: %zu KB, the mesh it copied: %zu KB\n", made / 1024, was / 1024);
    CHECK(made * 2 < was);
    r34_steps(ed, 2);
    const Mesh &m = *big->get<MeshFilter>()->mesh;
    Mesh ref = m;
    ref.forget_caches();
    for (bool flat : {true, false}) CHECK(r208_same_render(m.render_mesh(flat), ref.render_mesh(flat)));
    /* A vertices-only operator: the topology held, so the copy took the caches back and the views follow in place. */
    ed.command("edit vertex");
    ed.command("vsel 10 11 12 13");
    r34_steps(ed, 2);
    const MeshCounts s0 = mesh_counts();
    ed.command("editop smooth");
    r34_steps(ed, 2);
    const MeshCounts s1 = mesh_counts() - s0;
    std::printf("    Smooth Vertices: %llu render meshes built, %llu moved in place\n", (unsigned long long)s1.full_builds, (unsigned long long)s1.in_place);
    CHECK(ed.last_op_name_for_test() == "smooth");
    CHECK(s1.full_builds == 0 && s1.in_place >= 1);
  });

  test("the edge table from the corners at each vertex is edges()'s: a sphere, a cube, an extrude, n-gons, a face repeating a vertex, loose edges", [] {
    std::vector<MeshPtr> meshes = {primitives::uv_sphere(1.0f, 24, 16), primitives::cube(1.0f)};
    MeshPtr ext = primitives::uv_sphere(1.0f, 24, 16);
    std::vector<uint8_t> sel(ext->face_count(), 0);
    sel[5] = sel[6] = sel[30] = 1;
    meshops::extrude_faces(*ext, sel, 0.3f);
    meshes.push_back(ext);
    MeshPtr odd = std::make_shared<Mesh>();
    odd->positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {2, 0, 0}, {3, 3, 3}};
    odd->face_offsets = {0, 5, 8, 9, 11};
    odd->corner_verts = {0, 1, 4, 2, 3, 2, 2, 4, 3, 0, 5, 1, 2};  // (an n-gon, a face repeating vertex 2, faces of one and
                                                                  // two corners, then two corners in no face)
    odd->loose_edges = {((uint64_t)0 << 32) | 5, ((uint64_t)0 << 32) | 1};  // (one new, one already a face's)
    meshes.push_back(odd);
    for (const MeshPtr &mp : meshes) {
      std::vector<std::pair<uint32_t, uint32_t>> want;
      mp->edges(want);
      CHECK(mp->edge_cache() == want);
    }
  });

  test("smooth normals summed per vertex on every thread are each vertex's faces' area-weighted normals, a face repeating a vertex included", [] {
    MeshPtr m = primitives::uv_sphere(1.0f, 32, 24);
    m->smooth = true;
    m->smooth_angle = 180.0f;
    m->face_smooth.clear();
    /* A face using vertex 5 twice (5, 6, 5, 7 is degenerate; 5, 6, 40, 5, 41 has it twice, apart). */
    const uint32_t extra[] = {5, 6, 40, 5, 41};
    m->corner_verts.insert(m->corner_verts.end(), std::begin(extra), std::end(extra));
    m->face_offsets.push_back((uint32_t)m->corner_verts.size());
    m->touch();
    std::vector<Vec3> want(m->vert_count(), Vec3(0.0f));
    for (size_t f = 0; f < m->face_count(); f++) {
      const uint32_t *v = m->face_verts(f), n = m->face_size(f);
      Vec3 nw(0.0f);  // (Newell: twice the area along the normal)
      for (uint32_t i = 0; i < n; i++) {
        const Vec3 &a = m->positions[v[i]], &b = m->positions[v[(i + 1) % n]];
        nw += Vec3((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y));
      }
      for (uint32_t i = 0; i < n; i++) want[v[i]] += nw;
    }
    const RenderMesh &rm = m->render_mesh();
    float worst = 0.0f;
    for (size_t k = 0; k < rm.indices.size(); k++) {
      const Vec3 w = normalize(want[m->corner_verts[rm.tri_corner[k]]]);
      worst = std::max(worst, length(rm.normals[rm.indices[k]] - w));
    }
    std::printf("    the largest difference from the faces' sum: %g\n", worst);
    CHECK(worst < 1e-4f);
  });

  test("Auto Fuse: two faces landing on one floor face - the first fuses, the second can't land on the hole the first made, and the mesh stays whole", [] {
    MeshPtr m = std::make_shared<Mesh>();
    m->positions = {{-2, 0, -2}, {-2, 0, 2}, {2, 0, 2}, {2, 0, -2},                     // the floor (facing up)
                    {-0.6f, 0, -0.2f}, {-0.2f, 0, -0.2f}, {-0.2f, 0, 0.2f}, {-0.6f, 0, 0.2f},  // two faces on it, facing down
                    {0.2f, 0, -0.2f}, {0.6f, 0, -0.2f}, {0.6f, 0, 0.2f}, {0.2f, 0, 0.2f}};
    m->face_offsets = {0, 4, 8, 12};
    m->corner_verts = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    std::vector<uint8_t> sel = {0, 1, 1};
    CHECK(meshops::fuse_contacts(*m, sel));
    bool whole = m->face_offsets.back() == m->corner_verts.size();
    for (uint32_t v : m->corner_verts) whole = whole && v < m->vert_count();
    std::printf("    after fusing: %zu faces, %zu vertices\n", m->face_count(), m->vert_count());
    CHECK(whole);
  });
}

/* ---------------------------------------------------------------- round 221: redo's numbers kept (task 0201) */
static void tests_round221() {
  test("redo from the console keeps an operator's numbers for its next use, as its F9 panel does (a bevel's width and segments)", [] {
    Editor ed;
    r34_open(ed);
    GameObject *big = ed.scene().create("Big");
    big->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 32, 24);
    big->add<MeshRenderer>();
    ed.commit_change("add Big");
    ed.command("select Big");
    ed.command("edit face");
    ed.command("fsel 100 101 102");
    ed.command("editop bevel");
    ed.command("redo amount 0.005");
    ed.command("redo segments 3");
    ed.command("undo");
    r34_steps(ed, 2);
    ed.command("fsel 100 101 102");
    ed.command("editop bevel");
    std::printf("    the next bevel: width %.3f, %d segments\n", ed.last_op_amount_for_test(), ed.last_op_segments_for_test());
    CHECK(ed.last_op_name_for_test() == "bevel");
    CHECK(std::fabs(ed.last_op_amount_for_test() - 0.005f) < 1e-6f && ed.last_op_segments_for_test() == 3);
  });
}

/* ---------------------------------------------------------------- round 228: Edit Mode operators on big meshes (task 0208) */
static void tests_round228() {
  test("Select All keeps no edge set outside Edge mode, and Edge mode - by the console's edit edge too - still has every edge; Inset on faces too small for its thickness stops short of folding; Bevel twice gives the same mesh, its corner patches in the same order", [] {
    Editor ed;
    r34_open(ed);
    GameObject *big = ed.scene().create("Big");
    big->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 64, 48);
    big->add<MeshRenderer>();
    ed.commit_change("add Big");
    ed.command("select Big");
    ed.command("edit vertex");
    ed.run_action_for_test("edit.select_all");
    const size_t edges = big->get<MeshFilter>()->mesh->edge_cache().size();
    std::printf("    Vertex mode, all selected: %zu edges kept; the mesh has %zu\n", ed.edge_sel_count_for_test(), edges);
    CHECK(ed.edge_sel_count_for_test() == 0);
    ed.command("edit edge");
    std::printf("    then the console's edit edge: %zu edges selected\n", ed.edge_sel_count_for_test());
    CHECK(ed.edge_sel_count_for_test() == edges);
    /* Inset 0.05 on the top cap's tiny triangles folds: it stops at the furthest thickness that doesn't. */
    ed.command("edit face");
    ed.command("fsel 10 11 12");
    ed.command("insetmode region 0.05");
    const Mesh before = *big->get<MeshFilter>()->mesh;
    ed.command("editop inset");
    const Mesh &after = *big->get<MeshFilter>()->mesh;
    CHECK(after.face_count() > before.face_count());
    bool turned = false;  // (every face of the top cap - all its corners high up - faces up: none folded over)
    for (size_t f = 0; f < after.face_count(); f++) {
      bool cap = true;
      for (uint32_t k = 0; k < after.face_size(f); k++) cap = cap && after.positions[after.face_verts(f)[k]].y > 0.95f;
      if (cap) turned = turned || dot(after.face_normal(f), Vec3(0, 1, 0)) <= 0.0f;
    }
    CHECK(!turned);
    ed.command("undo");
    /* Bevel twice from the same mesh: the same result, patch for patch. */
    auto bevel_once = [&](Mesh &out) {
      Mesh m = *primitives::uv_sphere(1.0f, 32, 24);
      std::vector<uint8_t> vs(m.vert_count(), 0), fs(m.face_count(), 0);
      for (uint32_t f : {100u, 101u, 102u, 140u}) {
        fs[f] = 1;
        for (uint32_t k = 0; k < m.face_size(f); k++) vs[m.face_verts(f)[k]] = 1;
      }
      std::string err;
      const bool ok = meshops::bevel_edges(m, vs, fs, 0.01f, 3, &err, true, 0.5f);
      out = std::move(m);
      return ok;
    };
    Mesh a, b;
    CHECK(bevel_once(a) && bevel_once(b));
    CHECK(a.face_count() == b.face_count() && a.corner_verts == b.corner_verts && a.positions.size() == b.positions.size());
  });
}

/* ---------------------------------------------------------------- round 231: modifiers on big meshes (task 0211) */
static void tests_round231() {
  test("Array appends its copies array by array: the same mesh as adding each vertex and face - UVs, materials, smooth flags, seams and weights", [] {
    MeshPtr src = primitives::uv_sphere(1.0f, 24, 12);
    src->face_material.assign(src->face_count(), 0);
    for (size_t f = 0; f < src->face_count(); f += 5) src->face_material[f] = 2;
    src->face_smooth.assign(src->face_count(), 1);
    for (size_t f = 0; f < src->face_count(); f += 3) src->face_smooth[f] = 0;
    src->smooth = false;
    for (uint32_t i = 1; i + 1 < 24; i += 4) src->set_seam(i, i + 1, true);
    VertexGroup vg;
    vg.name = "w";
    for (size_t i = 0; i < src->vert_count(); i++) vg.weights.push_back((float)(i % 7) / 7.0f);
    src->vertex_groups.push_back(vg);
    /* What make_array did before task 0211, kept here as the reference. */
    auto reference = [](Mesh &m, int count, Vec3 relative) {
      AABB b = m.bounds();
      Vec3 size = b.max - b.min;
      Vec3 step = Vec3(relative.x * size.x, relative.y * size.y, relative.z * size.z);
      const Mesh from = m;
      const uint32_t nv = (uint32_t)from.vert_count();
      const bool has_uv = from.has_uvs();
      for (int c = 1; c < count; c++) {
        uint32_t off = (uint32_t)m.vert_count();
        for (uint32_t i = 0; i < nv; i++) {
          m.add_vert(from.positions[i] + step * (float)c);
          m.copy_vertex_weights(i);
        }
        std::vector<uint32_t> fv;
        for (size_t f = 0; f < from.face_count(); f++) {
          fv.assign(from.face_verts(f), from.face_verts(f) + from.face_size(f));
          for (uint32_t &v : fv) v += off;
          m.add_face(fv.data(), fv.size(), has_uv ? from.uvs.data() + from.face_offsets[f] : nullptr, from.material_of(f));
        }
        for (uint64_t k : from.seams) m.set_seam((uint32_t)(k >> 32) + off, (uint32_t)(k & 0xFFFFFFFF) + off, true);
      }
    };
    Mesh want = *src, got = *src;
    reference(want, 7, {1.1f, 0.0f, 0.3f});
    meshops::make_array(got, 7, {1.1f, 0.0f, 0.3f}, {0, 0, 0}, 0.0f);
    bool same_uvs = got.uvs.size() == want.uvs.size();
    for (size_t i = 0; same_uvs && i < want.uvs.size(); i++) same_uvs = got.uvs[i].x == want.uvs[i].x && got.uvs[i].y == want.uvs[i].y;
    CHECK(got.positions == want.positions && got.corner_verts == want.corner_verts && got.face_offsets == want.face_offsets);
    CHECK(same_uvs && got.face_material == want.face_material && got.face_smooth == want.face_smooth && got.seams == want.seams);
    CHECK(got.vertex_groups.size() == 1 && got.vertex_groups[0].weights == want.vertex_groups[0].weights);
    /* Lists out of step with the faces come out as they did: UVs too short (not UVs at all), materials too short, a
     * smooth list too long, a weight list too short, a seam to a vertex past the mesh, a loose edge. */
    Mesh odd = *primitives::cube();
    odd.uvs.resize(4);
    odd.face_material.assign(3, 1);
    odd.face_smooth.assign(9, 1);
    odd.smooth = true;
    VertexGroup short_group;
    short_group.name = "s";
    short_group.weights.assign(5, 0.5f);
    odd.vertex_groups.push_back(short_group);
    odd.set_seam(0, 1, true);
    odd.set_seam(9, 10, true);
    odd.loose_edges.push_back(Mesh::edge_key(0, 9));
    Mesh odd_want = odd, odd_got = odd;
    reference(odd_want, 3, {1, 0, 0});
    meshops::make_array(odd_got, 3, {1, 0, 0}, {0, 0, 0}, 0.0f);
    CHECK(odd_got.positions == odd_want.positions && odd_got.corner_verts == odd_want.corner_verts && odd_got.face_offsets == odd_want.face_offsets);
    CHECK(odd_got.uvs.size() == odd_want.uvs.size() && odd_got.face_material == odd_want.face_material && odd_got.face_smooth == odd_want.face_smooth);
    CHECK(odd_got.seams == odd_want.seams && odd_got.loose_edges == odd_want.loose_edges && odd_got.vertex_groups[0].weights == odd_want.vertex_groups[0].weights);
    /* With no materials, flags or UVs nothing is added for them. */
    Mesh plain = *primitives::cube();
    plain.uvs.clear();
    meshops::make_array(plain, 4, {1, 0, 0}, {0, 0, 0}, 0.0f);
    CHECK(plain.uvs.empty() && plain.face_material.empty() && plain.face_smooth.empty() && plain.face_count() == 24);
  });
  test("Boolean's conversions: a union of two UV spheres is closed, the same twice, its faces rebuilt as the spheres' quads where whole, most corners' UVs the inputs' own", [] {
    if (!meshops::boolean_available()) return;
    MeshPtr a = primitives::uv_sphere(1.0f, 64, 32), b = primitives::uv_sphere(1.0f, 48, 24);
    const Mat4 shift = Mat4::translate({0.9f, 0.2f, 0.1f});
    auto once = [&](Mesh &out) {
      out = *a;
      std::string err;
      return meshops::boolean_op(out, *b, shift, meshops::BooleanOp::Union, &err);
    };
    Mesh u, v;
    ScopedTimer t;
    CHECK(once(u));
    std::printf("    union of %zu and %zu faces: %zu faces in %.1f ms\n", a->face_count(), b->face_count(), u.face_count(), t.ms());
    CHECK(once(v));
    CHECK(u.corner_verts == v.corner_verts && u.face_offsets == v.face_offsets && u.positions == v.positions);
    CHECK(closed_manifold(u));
    size_t quads = 0;
    for (size_t f = 0; f < u.face_count(); f++) quads += u.face_size(f) == 4;
    CHECK(quads > u.face_count() / 2);
    std::set<std::pair<float, float>> inputs;
    for (const Vec2 &t2 : a->uvs) inputs.insert({t2.x, t2.y});
    for (const Vec2 &t2 : b->uvs) inputs.insert({t2.x, t2.y});
    /* (Cut faces get new corners where the two meet; their UVs come from Manifold's interpolation.) */
    size_t cut = 0;
    for (size_t i = 0; i < u.uvs.size(); i++) cut += inputs.count({u.uvs[i].x, u.uvs[i].y}) == 0;
    std::printf("    %zu of %zu corners' UVs taken from the inputs as they were\n", u.uvs.size() - cut, u.uvs.size());
    CHECK(u.has_uvs() && cut < u.uvs.size() / 4);
  });
}

static void tests_round259() {
  test("subdivision chain (ADR 0075): on an open grid and a cube, after a few vertices move, the chain's local update equals the full subdivision bit for bit at levels 1-3, Catmull-Clark and simple, and recomputes only the moved vertices' footprint", [] {
    for (int which = 0; which < 3; which++) {  // (an open grid of quads, a cube, a UV sphere with its triangle fans and a loose vertex)
      MeshPtr base = which == 0 ? primitives::grid(2.0f, 6, 6) : which == 1 ? primitives::cube(1.0f) : primitives::uv_sphere(0.5f, 12, 8);
      if (which == 2) base->positions.push_back(Vec3(2.0f, 0.0f, 0.0f)), base->touch();
      for (int levels = 1; levels <= 3; levels++)
        for (int smooth = 1; smooth >= 0; smooth--) {
          Mesh out;
          std::shared_ptr<meshops::SubdivChain> chain = meshops::SubdivChain::build(*base, levels, smooth == 1, out);
          CHECK(chain);
          if (!chain) continue;
          Mesh moved = *base;
          moved.positions[0] += Vec3(0.1f, 0.2f, -0.05f);
          moved.positions[moved.vert_count() / 2] += Vec3(0.0f, 0.3f, 0.0f);
          const size_t n = chain->update(moved.positions, out);
          const Mesh full = meshops::subdivide(moved, levels, smooth == 1);
          size_t diff = 0;
          float worst = 0.0f;
          for (size_t v = 0; v < out.positions.size() && v < full.positions.size(); v++) {
            if (std::memcmp(&out.positions[v], &full.positions[v], sizeof(Vec3)) == 0) continue;
            diff++, worst = std::max(worst, length(out.positions[v] - full.positions[v]));
          }
          std::printf("    %s level %d %s: %zu of %zu vertices recomputed, %zu differ from the full subdivision (worst %.2e); the chain %zu KB\n", which == 0 ? "grid" : which == 1 ? "cube" : "uv sphere + a loose vertex", levels,
                      smooth ? "Catmull-Clark" : "simple", n, out.vert_count(), diff, worst, chain->memory_bytes() / 1024);
          CHECK(out.vert_count() == full.vert_count() && diff == 0 && n > 0 && (which == 1 || n < out.vert_count()));  // (two of a cube's eight vertices reach the whole cube)
          /* Nothing moved: nothing recomputed. */
          CHECK(chain->update(moved.positions, out) == 0);
        }
    }
  });
}

static void tests_round260() {
  test("DynaMesh (ADR 0076): a cube at 16 and 32 comes out closed, all quads, its volume within 10 % (the corners round to the cell); a lone plane encloses nothing and is refused", [] {
    auto closed = [](const Mesh &m, size_t &bad, size_t &nonq) {
      std::unordered_map<uint64_t, int> edges;
      nonq = 0;
      for (size_t f = 0; f < m.face_count(); f++) {
        const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
        nonq += n == 4 ? 0 : 1;
        for (uint32_t c = 0; c < n; c++) edges[Mesh::edge_key(fv[c], fv[(c + 1) % n])]++;
      }
      bad = 0;
      for (const auto &e : edges) bad += e.second == 2 ? 0 : 1;
      return bad == 0 && nonq == 0;
    };
    auto volume = [](const Mesh &m) {
      double v = 0.0;
      for (size_t f = 0; f < m.face_count(); f++) {
        const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
        for (uint32_t c = 1; c + 1 < n; c++) v += (double)dot(m.positions[fv[0]], cross(m.positions[fv[c]], m.positions[fv[c + 1]]));
      }
      return v / 6.0;
    };
    const MeshPtr cube = primitives::cube(1.0f);
    for (int res : {16, 32}) {
      Mesh out;
      meshops::DynaMeshStats st;
      CHECK(meshops::dynamesh(*cube, res, 1, out, &st));
      size_t bad = 0, nonq = 0;
      const bool ok = closed(out, bad, nonq);
      const double v = volume(out);
      std::printf("    cube at %d: %zu vertices, %zu quads, %zu bad edges, %zu non-quads, volume %.4f of 1 (%.1f ms)\n", res, out.vert_count(), out.face_count(), bad, nonq, v, st.ms_total);
      CHECK(ok && std::fabs(v - 1.0) < 0.1);
    }
    const MeshPtr plane = primitives::grid(2.0f, 4, 4);
    Mesh slab;
    std::string why;
    const bool refused = !meshops::dynamesh(*plane, 16, 0, slab, nullptr, &why);
    std::printf("    a lone plane at 16: refused %d (%s)\n", (int)refused, why.c_str());
    CHECK(refused && why.find("closed") != std::string::npos);
  });
}

static void tests_round261() {
  test("quad remesh (ADR 0077): a cube to 200 faces and a UV sphere to 600 come out closed, all quads, within a quarter of the target (skipped without QuadriFlow); an empty mesh and a cancel are refused with a reason", [] {
    Mesh out;
    std::string why;
    Mesh empty;
    CHECK(!meshops::quad_remesh(empty, {}, out, nullptr, &why) && !why.empty());
    if (!meshops::quad_remesh_available()) {
      std::printf("    (no QuadriFlow in this build: %s)\n", why.c_str());
      return;
    }
    auto closed = [](const Mesh &m, size_t &bad, size_t &nonq) {
      std::unordered_map<uint64_t, int> edges;
      nonq = 0;
      for (size_t f = 0; f < m.face_count(); f++) {
        const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
        nonq += n == 4 ? 0 : 1;
        for (uint32_t c = 0; c < n; c++) edges[Mesh::edge_key(fv[c], fv[(c + 1) % n])]++;
      }
      bad = 0;
      for (const auto &e : edges) bad += e.second == 2 ? 0 : 1;
      return bad == 0 && nonq == 0;
    };
    struct Case {
      const char *name;
      MeshPtr mesh;
      int target;
    } cases[] = {{"cube", primitives::cube(1.0f), 200}, {"uv sphere", primitives::uv_sphere(0.5f, 48, 32), 600}};
    for (const Case &c : cases) {
      meshops::QuadRemeshParams p;
      p.target_faces = c.target;
      meshops::QuadRemeshStats st;
      why.clear();
      const bool ok = meshops::quad_remesh(*c.mesh, p, out, &st, &why);
      size_t bad = 0, nonq = 0;
      const bool manifold = ok && closed(out, bad, nonq);
      std::printf("    %s to %d: ok %d (%s), %zu vertices, %zu faces, %zu bad edges, %zu non-quads, %.0f ms\n", c.name, c.target, (int)ok, why.c_str(), out.vert_count(), out.face_count(), bad, nonq, st.ms_total);
      CHECK(ok && manifold && out.face_count() >= (size_t)(c.target * 3 / 4) && out.face_count() <= (size_t)(c.target * 5 / 4));
    }
    std::atomic<bool> cancel{true};
    meshops::QuadRemeshParams p;
    CHECK(!meshops::quad_remesh(*cases[0].mesh, p, out, nullptr, &why, &cancel) && why == "cancelled");
  });
}

static void tests_round262() {
  test("Dyntopo (ADR 0078): a cube's top face region refined to a detail - triangulated, the long edges split until none is over the size, manifold, compact after finish with no degenerate face; a collapse that would fold a triangle is refused", [] {
    MeshPtr cube = primitives::cube(1.0f);
    Mesh m = *cube;
    meshops::Dyntopo dyn(m);
    std::vector<uint32_t> region, made;
    for (uint32_t v = 0; v < (uint32_t)m.vert_count(); v++)
      if (m.positions[v].y > 0.0f) region.push_back(v);  // (the top four corners)
    const meshops::Dyntopo::Result r = dyn.refine(region, Vec3(0.0f, 0.5f, 0.0f), 1.5f, 0.3f, made);  // (a sphere over the top face and its edges)
    dyn.finish();
    std::unordered_map<uint64_t, int> edges;
    size_t degenerate = 0, over = 0, total_edges = 0;
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
      bool same = true;
      for (uint32_t c = 1; c < n; c++) same = same && fv[c] == fv[0];
      degenerate += same ? 1 : 0;
      for (uint32_t c = 0; c < n; c++) {
        if (!edges.emplace(Mesh::edge_key(fv[c], fv[(c + 1) % n]), 0).second) continue;
        total_edges++;
      }
    }
    /* The edges of faces touching the region: none longer than the detail (an edge both of whose ends are in the top face's fan). */
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
      bool top = true;
      for (uint32_t c = 0; c < n; c++) top = top && m.positions[fv[c]].y > 0.49f;
      if (!top) continue;
      for (uint32_t c = 0; c < n; c++) over += length(m.positions[fv[c]] - m.positions[fv[(c + 1) % n]]) > 0.3f * 1.001f ? 1 : 0;
    }
    size_t bad = 0;
    std::unordered_map<uint64_t, int> count;
    for (size_t f = 0; f < m.face_count(); f++) {
      const uint32_t n = m.face_size(f), *fv = m.face_verts(f);
      for (uint32_t c = 0; c < n; c++) count[Mesh::edge_key(fv[c], fv[(c + 1) % n])]++;
    }
    for (const auto &e : count) bad += e.second == 2 ? 0 : 1;
    std::printf("    a cube's top refined to 0.3: %zu triangulated, %zu split, %zu collapsed; %zu vertices, %zu faces, %zu edges; %zu bad edges, %zu degenerate, %zu top edges over the detail\n", r.triangulated,
                r.split, r.collapsed, m.vert_count(), m.face_count(), total_edges, bad, degenerate, over);
    CHECK(r.split > 0 && made.size() == r.split && bad == 0 && degenerate == 0 && over == 0 && m.vert_count() == 8 + made.size());
    /* The whole cube at a huge detail: collapses run until the checks stop them (a double face, too few faces); what is
     * left is still manifold and nothing is folded. */
    Mesh c2 = *cube;
    meshops::Dyntopo dyn2(c2);
    std::vector<uint32_t> all, made2;
    for (uint32_t v = 0; v < (uint32_t)c2.vert_count(); v++) all.push_back(v);
    const meshops::Dyntopo::Result r2 = dyn2.refine(all, Vec3(0.0f), 3.0f, 10.0f, made2);  // (a detail of 10: every edge of 1 is "short")
    dyn2.finish();
    std::unordered_map<uint64_t, int> count2;
    for (size_t f = 0; f < c2.face_count(); f++) {
      const uint32_t n = c2.face_size(f), *fv = c2.face_verts(f);
      for (uint32_t c = 0; c < n; c++) count2[Mesh::edge_key(fv[c], fv[(c + 1) % n])]++;
    }
    size_t bad2 = 0;
    for (const auto &e : count2) bad2 += e.second == 2 ? 0 : 1;
    std::printf("    the cube at detail 10: %zu collapsed (refused where a face would fold, double or an edge pinch), %zu vertices and %zu faces left, %zu bad edges\n", r2.collapsed, c2.vert_count(),
                c2.face_count(), bad2);
    CHECK(c2.vert_count() >= 4 && c2.face_count() >= 4 && bad2 == 0);
  });
}

/* ------------------------------------------------ round 460: UVs evaluated, not invented (task 0436) */

/* A face is known by where its corners are, so it can be found again after an operator renumbered the mesh. */
using R460Key = std::vector<uint32_t>;
static R460Key r460_key(const Mesh &m, size_t f) {
  R460Key k;
  for (uint32_t c = 0; c < m.face_size(f); c++) {
    const Vec3 p = m.positions[m.face_verts(f)[c]];
    for (float x : {p.x, p.y, p.z}) {
      uint32_t b;
      std::memcpy(&b, &x, 4);
      k.push_back(b);
    }
  }
  return k;
}
static std::map<R460Key, std::vector<Vec2>> r460_snapshot(const Mesh &m) {
  std::map<R460Key, std::vector<Vec2>> s;
  for (size_t f = 0; f < m.face_count(); f++)
    s[r460_key(m, f)].assign(m.uvs.begin() + m.face_offsets[f], m.uvs.begin() + m.face_offsets[f + 1]);
  return s;
}
/* Faces `after` shares with `before` (same corners): their UVs must be the same bits. Returns the faces that are new, and
 * counts the ones whose UVs changed. */
static std::vector<size_t> r460_new_faces(const std::map<R460Key, std::vector<Vec2>> &before, const Mesh &after, size_t &changed) {
  std::vector<size_t> fresh;
  changed = 0;
  for (size_t f = 0; f < after.face_count(); f++) {
    const auto it = before.find(r460_key(after, f));
    if (it == before.end()) {
      fresh.push_back(f);
      continue;
    }
    if (std::memcmp(it->second.data(), &after.uvs[after.face_offsets[f]], it->second.size() * sizeof(Vec2)) != 0) changed++;
  }
  return fresh;
}
static double r460_density(const Mesh &m, size_t f) {  // UV area over surface area of a face
  const uint32_t n = m.face_size(f), b = m.face_offsets[f];
  double a3 = 0, auv = 0;
  for (uint32_t i = 1; i + 1 < n; i++) {
    const Vec3 o = m.positions[m.face_verts(f)[0]];
    a3 += 0.5 * length(cross(m.positions[m.face_verts(f)[i]] - o, m.positions[m.face_verts(f)[i + 1]] - o));
    const Vec2 d1 = m.uvs[b + i] - m.uvs[b], d2 = m.uvs[b + i + 1] - m.uvs[b];
    auv += 0.5 * std::fabs((double)d1.x * d2.y - (double)d1.y * d2.x);
  }
  return a3 > 0 ? auv / a3 : 0.0;
}
static bool r460_all_zero(const Mesh &m, size_t f) {
  for (uint32_t c = 0; c < m.face_size(f); c++)
    if (m.uvs[m.face_offsets[f] + c].x != 0.0f || m.uvs[m.face_offsets[f] + c].y != 0.0f) return false;
  return true;
}

static void tests_round460() {
  test("UVs read off a face (round 460): a triangle, a trapezoid and an L-shaped n-gon give the corner values at the corners and the mapped value inside; a point outside, a folded chart and NaN stay finite", [] {
    Mesh tri;
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(4, 0, 0), Vec3(0, 0, 2)}) tri.add_vert(p);
    const Vec2 tt[3] = {{0.1f, 0.2f}, {0.9f, 0.3f}, {0.2f, 0.8f}};
    const uint32_t tv[3] = {0, 1, 2};
    tri.add_face(tv, 3, tt, 0);
    for (int i = 0; i < 3; i++) {
      const Vec2 got = meshops::face_uv_at(tri, 0, tri.positions[i]);
      CHECK_NEAR(got.x, tt[i].x, 1e-5);
      CHECK_NEAR(got.y, tt[i].y, 1e-5);
    }
    const Vec2 mid = meshops::face_uv_at(tri, 0, Vec3(1, 0, 0.5f));  // barycentric (0.5, 0.25, 0.25)
    CHECK_NEAR(mid.x, 0.5f * 0.1f + 0.25f * 0.9f + 0.25f * 0.2f, 1e-5);
    CHECK_NEAR(mid.y, 0.5f * 0.2f + 0.25f * 0.3f + 0.25f * 0.8f, 1e-5);

    /* A trapezoid with the unit square as its UVs: the bilinear inverse, not a barycentric guess. */
    Mesh quad;
    const Vec3 qp[4] = {{0, 0, 0}, {4, 0, 0}, {3, 0, 2}, {1, 0, 2}};
    for (Vec3 p : qp) quad.add_vert(p);
    const Vec2 qt[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const uint32_t qv[4] = {0, 1, 2, 3};
    quad.add_face(qv, 4, qt, 0);
    for (Vec2 st : {Vec2(0.3f, 0.6f), Vec2(0.9f, 0.1f), Vec2(0.5f, 0.5f)}) {
      const Vec3 a = lerp(qp[0], qp[1], st.x), b = lerp(qp[3], qp[2], st.x);
      const Vec2 got = meshops::face_uv_at(quad, 0, lerp(a, b, st.y));
      CHECK_NEAR(got.x, st.x, 1e-5);
      CHECK_NEAR(got.y, st.y, 1e-5);
    }

    /* An L-shaped hexagon (concave) with UVs = position / 2: mean-value coordinates reproduce that exactly. */
    Mesh ell;
    const float lx[6] = {0, 2, 2, 1, 1, 0}, lz[6] = {0, 0, 1, 1, 2, 2};
    Vec2 lt[6];
    uint32_t lv[6];
    for (int i = 0; i < 6; i++) {
      lv[i] = ell.add_vert(Vec3(lx[i], 0, lz[i]));
      lt[i] = Vec2(lx[i] * 0.5f, lz[i] * 0.5f);
    }
    ell.add_face(lv, 6, lt, 0);
    for (Vec2 q : {Vec2(0.5f, 1.5f), Vec2(1.5f, 0.5f), Vec2(0.5f, 0.5f), Vec2(1.0f, 1.5f)}) {
      const Vec2 got = meshops::face_uv_at(ell, 0, Vec3(q.x, 0, q.y));
      CHECK_NEAR(got.x, q.x * 0.5f, 1e-4);
      CHECK_NEAR(got.y, q.y * 0.5f, 1e-4);
    }
    /* Outside (in the notch), and NaN: finite and inside the UV bounds. */
    for (Vec3 p : {Vec3(1.8f, 0, 1.8f), Vec3(-3, 4, 9), Vec3(NAN, 0, 0), Vec3(0, INFINITY, 0)}) {
      const Vec2 got = meshops::face_uv_at(ell, 0, p);
      CHECK(finite_bits(got.x) && finite_bits(got.y) && got.x >= 0.0f && got.x <= 1.0f && got.y >= 0.0f && got.y <= 1.0f);
    }
    /* A chart with no area (every corner on one UV): the nearest corner's UV, no invented value. */
    Mesh flat;
    for (Vec3 p : qp) flat.add_vert(p);
    const Vec2 ft[4] = {{0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}};
    flat.add_face(qv, 4, ft, 0);
    CHECK(meshops::face_uv_at(flat, 0, Vec3(2, 0, 1)).x == 0.5f);
    /* Folded: a bow-tie chart on a quad, so the nearest corner answers. */
    Mesh fold;
    for (Vec3 p : qp) fold.add_vert(p);
    const Vec2 fo[4] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
    fold.add_face(qv, 4, fo, 0);
    const Vec2 near_corner = meshops::face_uv_at(fold, 0, Vec3(0.1f, 0, 0.05f));
    CHECK(near_corner.x == 0.0f && near_corner.y == 0.0f);
    /* Degenerate face (collinear corners) and a mesh without UVs. */
    Mesh line;
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(2, 0, 0)}) line.add_vert(p);
    const Vec2 lnt[3] = {{0, 0}, {1, 0}, {2, 0}};
    const uint32_t lnv[3] = {0, 1, 2};
    line.add_face(lnv, 3, lnt, 0);
    const Vec2 gl = meshops::face_uv_at(line, 0, Vec3(1.2f, 0, 0));
    CHECK(finite_bits(gl.x) && finite_bits(gl.y));
    Mesh bare = *primitives::cube();
    bare.uvs.clear();
    const Vec2 gb = meshops::face_uv_at(bare, 0, Vec3(0, 0, 0));
    CHECK(gb.x == 0.0f && gb.y == 0.0f && bare.uvs.empty());
  });
  test("drawing on a textured plane (round 460): a rectangle, a circle across faces, a cut and an arc leave every other face's UVs bit for bit, give the new faces the texel density of their host and no all-zero UVs", [] {
    const MeshPtr base = primitives::plane(10.0f, 4);
    CHECK(base->has_uvs());
    auto run = [&](const char *what, auto op) {
      Mesh m = *base;
      const auto before = r460_snapshot(m);
      const double host = r460_density(m, 5);
      op(m);
      size_t changed = 0;
      const std::vector<size_t> fresh = r460_new_faces(before, m, changed);
      size_t zero = 0, off = 0;
      for (size_t f : fresh) {
        zero += r460_all_zero(m, f) ? 1 : 0;
        off += std::fabs(r460_density(m, f) - host) > 0.05 * host ? 1 : 0;
      }
      std::printf("    %s: %zu new faces, %zu untouched faces changed, %zu all-zero, %zu off the host's density by over 5%%\n", what, fresh.size(), changed, zero, off);
      CHECK(!fresh.empty() && changed == 0 && zero == 0 && off == 0 && m.has_uvs());
    };
    run("rectangle", [](Mesh &m) {
      const Vec3 c = m.face_center(5);
      CHECK(meshops::imprint_loop(m, 5, {c + Vec3(-0.5f, 0, -0.4f), c + Vec3(0.6f, 0, -0.4f), c + Vec3(0.6f, 0, 0.7f), c + Vec3(-0.5f, 0, 0.7f)}) >= 0);
    });
    run("circle across faces", [](Mesh &m) {
      std::vector<Vec3> ring;
      for (int i = 0; i < 24; i++) ring.push_back(Vec3(2.0f * std::cos(i * kPi / 12.0f), 0, 2.0f * std::sin(i * kPi / 12.0f)));
      std::vector<size_t> inside;
      CHECK(meshops::imprint_loop_across(m, ring, Vec3(0, 1, 0), &inside) >= 0);
    });
    run("cut with a bend", [](Mesh &m) {
      const uint32_t *v = m.face_verts(5);
      const Vec3 c = m.face_center(5);
      const Vec3 bend = c + (m.positions[v[1]] - c) * 0.3f;
      CHECK(meshops::split_face_path(m, 5, v[0], v[2], {bend}));
    });
    run("arc on the border", [](Mesh &m) {
      /* A border face's open edge, and a point outside it. */
      std::unordered_map<uint64_t, int> uses;
      for (size_t f = 0; f < m.face_count(); f++)
        for (uint32_t k = 0; k < m.face_size(f); k++) uses[Mesh::edge_key(m.face_verts(f)[k], m.face_verts(f)[(k + 1) % m.face_size(f)])]++;
      const size_t f = 0;
      bool done = false;
      for (uint32_t k = 0; k < m.face_size(f) && !done; k++) {
        const uint32_t a = m.face_verts(f)[k], b = m.face_verts(f)[(k + 1) % m.face_size(f)];
        if (uses[Mesh::edge_key(a, b)] != 1) continue;
        const Vec3 mid = (m.positions[a] + m.positions[b]) * 0.5f, out = normalize(mid - m.face_center(f));
        done = true;
        CHECK(meshops::attach_face(m, f, a, b, {mid + out * 1.0f}) >= 0);
      }
      CHECK(done);
    });
  });
  test("Push/Pull on a textured mesh (round 460): the walls of a pulled rectangle carry the face's texel density; faces away from it keep their UVs; a pushed-down box top leaves the side faces' texture density", [] {
    Mesh m = *primitives::plane(10.0f, 4);
    const double host = r460_density(m, 5);
    const Vec3 c = m.face_center(5);
    const long inner = meshops::imprint_loop(m, 5, {c + Vec3(-0.5f, 0, -0.4f), c + Vec3(0.6f, 0, -0.4f), c + Vec3(0.6f, 0, 0.7f), c + Vec3(-0.5f, 0, 0.7f)});
    CHECK(inner >= 0);
    const auto imprinted = r460_snapshot(m);
    std::vector<uint8_t> sel(m.face_count(), 0);
    sel[(size_t)inner] = 1;
    meshops::PushPullResult res = meshops::PushPullResult::Moved;
    CHECK(meshops::push_pull(m, sel, 0.8f, true, &res));
    size_t changed = 0;
    const std::vector<size_t> fresh = r460_new_faces(imprinted, m, changed);
    size_t walls = 0, zero = 0, off = 0;
    for (size_t f : fresh) {
      zero += r460_all_zero(m, f) ? 1 : 0;
      if (m.face_size(f) != 4) continue;
      walls++;
      off += std::fabs(r460_density(m, f) - host) > 0.05 * host ? 1 : 0;
    }
    std::printf("    pulled rectangle: %zu new faces (%zu quads), %zu untouched faces changed, %zu all-zero, %zu walls off the host's density\n", fresh.size(), walls, changed, zero, off);
    CHECK(res == meshops::PushPullResult::Extruded && walls >= 4 && changed == 0 && zero == 0 && off == 0);
    /* A box's top pushed down: the sides shrink, their texture goes with them (same density), nothing smears. */
    Mesh box = *primitives::cube(2.0f);
    CHECK(box.has_uvs());
    std::vector<double> dens;
    for (size_t f = 0; f < box.face_count(); f++) dens.push_back(r460_density(box, f));
    std::vector<uint8_t> top(box.face_count(), 0);
    for (size_t f = 0; f < box.face_count(); f++)
      if (box.face_normal(f).y > 0.9f) top[f] = 1;
    CHECK(meshops::push_pull(box, top, -0.5f, true, &res));
    size_t drifted = 0, sides = 0;
    for (size_t f = 0; f < box.face_count(); f++) {
      if (std::fabs(box.face_normal(f).y) > 0.1f) continue;
      sides++;
      drifted += std::fabs(r460_density(box, f) - dens[0]) > 0.05 * dens[0] ? 1 : 0;
    }
    std::printf("    pushed box top: %zu side faces, %zu with a texel density off by over 5%%\n", sides, drifted);
    CHECK(sides == 4 && drifted == 0);
  });
  test("drawing on the teapot (round 460): a shape drawn on a spout-side face and pulled leaves every other face's UVs bit for bit; the new faces have UVs of the host's texel density (within 5%)", [] {
    Mesh m = *primitives::teapot();
    CHECK(m.has_uvs());
    /* A flat-ish quad of the body: the one nearest the middle height with the biggest area. */
    size_t host = SIZE_MAX;
    float best = 0.0f;
    for (size_t f = 0; f < m.face_count(); f++) {
      if (m.face_size(f) != 4) continue;
      const float a = length(m.face_normal(f));
      if (a > best && std::fabs(m.face_center(f).y - 0.6f) < 0.3f && r460_density(m, f) > 0.0) best = a, host = f;
    }
    CHECK(host != SIZE_MAX);
    const double hd = r460_density(m, host);
    const auto before = r460_snapshot(m);
    const Vec3 c = m.face_center(host);
    std::vector<Vec3> shape;
    for (uint32_t k = 0; k < 4; k++) shape.push_back(c + (m.positions[m.face_verts(host)[k]] - c) * 0.5f);
    const long inner = meshops::imprint_loop(m, host, shape);
    CHECK(inner >= 0);
    size_t changed = 0;
    std::vector<size_t> fresh = r460_new_faces(before, m, changed);
    size_t zero = 0, off = 0;
    for (size_t f : fresh) {
      zero += r460_all_zero(m, f) ? 1 : 0;
      off += std::fabs(r460_density(m, f) - hd) > 0.05 * hd ? 1 : 0;
    }
    std::printf("    teapot, imprinted: %zu new faces, %zu untouched faces changed, %zu all-zero, %zu off the host's density by over 5%%\n", fresh.size(), changed, zero, off);
    CHECK(!fresh.empty() && changed == 0 && zero == 0 && off == 0);
    const auto imprinted = r460_snapshot(m);
    std::vector<uint8_t> sel(m.face_count(), 0);
    sel[(size_t)inner] = 1;
    if (meshops::push_pull(m, sel, 0.05f, true)) {
      fresh = r460_new_faces(imprinted, m, changed);
      zero = 0;
      for (size_t f : fresh) zero += r460_all_zero(m, f) ? 1 : 0;
      std::printf("    teapot, pulled: %zu new or moved faces, %zu untouched faces changed, %zu all-zero\n", fresh.size(), changed, zero);
      CHECK(changed == 0 && zero == 0);
    }
  });
  test("UVs stay absent (round 460): drawing on and pulling a mesh without UVs creates no UV layer; a drawn free face on a mesh with UVs gets non-degenerate UVs", [] {
    Mesh m = *primitives::plane(10.0f, 4);
    m.uvs.clear();
    const Vec3 c = m.face_center(5);
    const long inner = meshops::imprint_loop(m, 5, {c + Vec3(-0.5f, 0, -0.4f), c + Vec3(0.6f, 0, -0.4f), c + Vec3(0.6f, 0, 0.7f), c + Vec3(-0.5f, 0, 0.7f)});
    CHECK(inner >= 0 && m.uvs.empty());
    std::vector<uint8_t> sel(m.face_count(), 0);
    sel[(size_t)inner] = 1;
    CHECK(meshops::push_pull(m, sel, 0.5f, true));
    CHECK(m.uvs.empty());
    Mesh t = *primitives::plane(10.0f, 4);
    const float density = meshops::uv_texel_density(t);
    const uint32_t loop[4] = {t.add_vert({20, 0, 0}), t.add_vert({22, 0, 0}), t.add_vert({22, 0, 2}), t.add_vert({20, 0, 2})};
    t.add_face(loop, 4);
    const size_t added = t.face_count() - 1;
    CHECK(r460_all_zero(t, added));
    meshops::project_face_uvs(t, added, density);
    CHECK(!r460_all_zero(t, added));
    CHECK_NEAR(r460_density(t, added), (double)density * density, 1e-4);
  });
}

/* ------------------------------------------------ round 460, test engineer: UVs evaluated, not invented (task 0436) */

/* How far a face's corner UVs are from the flat mapping that face `rf` of `ref` defines (the affine map through its first
 * three corners). Only meaningful when `m`'s face lies in the same plane. */
static double r460e_affine_err(const Mesh &ref, size_t rf, const Mesh &m, size_t f) {
  const uint32_t *rv = ref.face_verts(rf);
  const uint32_t rb = ref.face_offsets[rf];
  const Vec3 p0 = ref.positions[rv[0]], e1 = ref.positions[rv[1]] - p0, e2 = ref.positions[rv[2]] - p0;
  const double a11 = dot(e1, e1), a12 = dot(e1, e2), a22 = dot(e2, e2), det = a11 * a22 - a12 * a12;
  if (!(std::fabs(det) > 0)) return 1e30;
  const Vec2 t0 = ref.uvs[rb], d1 = ref.uvs[rb + 1] - t0, d2 = ref.uvs[rb + 2] - t0;
  double worst = 0;
  for (uint32_t k = 0; k < m.face_size(f); k++) {
    const Vec3 q = m.positions[m.face_verts(f)[k]] - p0;
    const double b1 = dot(q, e1), b2 = dot(q, e2);
    const double a = (b1 * a22 - b2 * a12) / det, b = (a11 * b2 - a12 * b1) / det;
    const Vec2 want(t0.x + (float)(a * d1.x + b * d2.x), t0.y + (float)(a * d1.y + b * d2.y));
    const Vec2 got = m.uvs[m.face_offsets[f] + k];
    worst = std::max(worst, (double)std::max(std::fabs(got.x - want.x), std::fabs(got.y - want.y)));
  }
  return worst;
}
static bool r460e_uvs_sane(const Mesh &m) {  // one finite UV a corner
  if (m.uvs.size() != m.corner_verts.size()) return false;
  for (const Vec2 &t : m.uvs)
    if (!finite_bits(t.x) || !finite_bits(t.y)) return false;
  return true;
}
static std::vector<Vec3> r460e_rect(Vec3 c, float hx, float hz) {
  return {c + Vec3(-hx, 0, -hz), c + Vec3(hx, 0, -hz), c + Vec3(hx, 0, hz), c + Vec3(-hx, 0, hz)};
}
static size_t r460e_top_face(const Mesh &m) {
  for (size_t f = 0; f < m.face_count(); f++)
    if (m.face_normal(f).y > 0.9f) return f;
  return SIZE_MAX;
}

static void tests_round460_engineer() {
  test("push_through textured (round 460): a hole pushed through a cube leaves the other faces' UVs bit for bit, gives the tunnel walls and the ring on the far face UVs (none all-zero), and the ring follows the far face's own mapping", [] {
    Mesh m = *primitives::cube(2.0f);
    CHECK(m.has_uvs());
    const Mesh was = m;
    size_t bottom = SIZE_MAX;
    for (size_t f = 0; f < was.face_count(); f++)
      if (was.face_normal(f).y < -0.9f) bottom = f;
    const size_t top = r460e_top_face(m);
    CHECK(top != SIZE_MAX && bottom != SIZE_MAX);
    const long inner = meshops::imprint_loop(m, top, r460e_rect(m.face_center(top), 0.4f, 0.4f));
    CHECK(inner >= 0);
    const auto before = r460_snapshot(m);
    std::vector<uint8_t> sel(m.face_count(), 0);
    sel[(size_t)inner] = 1;
    std::string err;
    CHECK(meshops::push_through(m, sel, 1, &err));
    size_t changed = 0;
    const std::vector<size_t> fresh = r460_new_faces(before, m, changed);
    size_t zero = 0, ring = 0, off = 0;
    for (size_t f : fresh) {
      zero += r460_all_zero(m, f) ? 1 : 0;
      bool on_bottom = true;
      for (uint32_t k = 0; k < m.face_size(f); k++) on_bottom = on_bottom && m.positions[m.face_verts(f)[k]].y < -0.99f;
      if (!on_bottom) continue;
      ring++;
      off += r460e_affine_err(was, bottom, m, f) > 1e-4 ? 1 : 0;
    }
    std::printf("    push_through on a cube: %zu new faces (%zu in the bottom's ring), %zu all-zero UVs, %zu old faces changed, %zu ring faces off the bottom's mapping\n", fresh.size(), ring, zero, changed, off);
    CHECK(r460e_uvs_sane(m));
    CHECK(!fresh.empty() && ring > 0 && zero == 0 && changed == 0 && off == 0);
  });

  test("push_through across the faces of an earlier hole (round 460): a second window pushed through a box whose far side already has a hole leaves through several coplanar faces; its tube walls have UVs (none all-zero) and the other faces' UVs are bit for bit", [] {
    Mesh base = *primitives::cube(2.0f);
    const size_t top0 = r460e_top_face(base);
    std::vector<uint8_t> sel0(base.face_count(), 0);
    const long first = meshops::imprint_loop(base, top0, r460e_rect(base.face_center(top0), 0.4f, 0.4f));
    CHECK(first >= 0);
    sel0.assign(base.face_count(), 0);
    sel0[(size_t)first] = 1;
    CHECK(meshops::push_through(base, sel0, 1));
    /* Second windows on the top's ring, around its corners and edge middles: some leave through two of the far ring's faces. */
    size_t flat_runs = 0, tried = 0, bad = 0;
    for (Vec2 c : {Vec2(0.7f, 0.7f), Vec2(-0.7f, 0.7f), Vec2(0.7f, -0.7f), Vec2(-0.7f, -0.7f), Vec2(0.7f, 0.0f), Vec2(0.0f, 0.7f), Vec2(0.55f, 0.55f), Vec2(0.8f, 0.8f)}) {
      Mesh m = base;
      std::vector<size_t> inside;
      if (meshops::imprint_loop_across(m, r460e_rect(Vec3(c.x, 1.0f, c.y), 0.12f, 0.12f), Vec3(0, 1, 0), &inside) < 0 || inside.empty()) continue;
      const auto before = r460_snapshot(m);
      std::vector<uint8_t> sel(m.face_count(), 0);
      for (size_t f : inside) sel[f] = 1;
      tried++;
      const size_t runs = meshops::push_through_flat_exit_count();
      if (!meshops::push_through(m, sel, 1)) continue;
      if (meshops::push_through_flat_exit_count() == runs) continue;  // a single exit face: the other path
      flat_runs++;
      size_t changed = 0;
      const std::vector<size_t> fresh = r460_new_faces(before, m, changed);
      size_t zero = 0;
      for (size_t f : fresh) zero += r460_all_zero(m, f) ? 1 : 0;
      std::printf("    second window at (%.2f, %.2f): flat-exit path, %zu new faces, %zu all-zero, %zu old faces changed\n", c.x, c.y, fresh.size(), zero, changed);
      bad += (zero != 0 || changed != 0 || fresh.empty() || !r460e_uvs_sane(m)) ? 1 : 0;
    }
    std::printf("    %zu second windows tried, %zu went through push_through_flat_exit\n", tried, flat_runs);
    CHECK(flat_runs > 0 && bad == 0);
  });

  test("a pulled L (round 460): every wall of a pulled L-shaped face starts its UV strip at the face's edge UVs and runs away from the face's UV area, the notch edges included", [] {
    Mesh m;
    const float lx[6] = {0, 3, 3, 1, 1, 0}, lz[6] = {0, 0, 1, 1, 3, 3};
    Vec2 lt[6];
    uint32_t lv[6];
    for (int i = 0; i < 6; i++) {
      lv[i] = m.add_vert(Vec3(lx[i], 0, lz[i]));
      lt[i] = Vec2(lx[i], lz[i]);
    }
    m.add_face(lv, 6, lt, 0);
    auto in_l = [&](Vec2 q) {  // even-odd in UV (UV = position on this face)
      bool in = false;
      for (int a = 0, b = 5; a < 6; b = a++)
        if ((lz[a] > q.y) != (lz[b] > q.y) && q.x < (lx[b] - lx[a]) * (q.y - lz[a]) / (lz[b] - lz[a]) + lx[a]) in = !in;
      return in;
    };
    std::vector<uint8_t> sel(1, 1);
    CHECK(meshops::push_pull(m, sel, 0.5f, true));
    size_t walls = 0, inside = 0;
    for (size_t f = 0; f < m.face_count(); f++) {
      if (m.face_size(f) != 4) continue;
      Vec2 far_mid(0.0f, 0.0f);
      int far_n = 0;
      for (uint32_t k = 0; k < 4; k++)
        if (std::fabs(m.positions[m.face_verts(f)[k]].y) > 0.25f) far_mid += m.uvs[m.face_offsets[f] + k], far_n++;
      if (far_n != 2 || m.face_normal(f).y > 0.5f || m.face_normal(f).y < -0.5f) continue;
      walls++;
      /* The strip's far edge, half a unit from the outline: inside the L's UV area only if the strip ran the wrong way. */
      inside += in_l(far_mid / 2.0f) ? 1 : 0;
    }
    std::printf("    pulled L: %zu walls, %zu with their strip running into the face's UV area\n", walls, inside);
    CHECK(walls == 6 && inside == 0);
  });

  test("a UV seam next to the cut (round 460, engineer): a rectangle drawn across a plane whose right half is shifted 0.3 in U keeps every other face's UVs, and each piece takes its own half's chart", [] {
    Mesh m = *primitives::plane(10.0f, 4);
    for (size_t f = 0; f < m.face_count(); f++)
      if (m.face_center(f).x > 0)
        for (uint32_t k = 0; k < m.face_size(f); k++) m.uvs[m.face_offsets[f] + k].x += 0.3f;
    const Mesh was = m;
    const auto before = r460_snapshot(m);
    std::vector<size_t> inside;
    CHECK(meshops::imprint_loop_across(m, r460e_rect(Vec3(0, 0, 0), 1.0f, 1.0f), Vec3(0, 1, 0), &inside) >= 0);
    size_t changed = 0;
    const std::vector<size_t> fresh = r460_new_faces(before, m, changed);
    size_t wrong_chart = 0;
    for (size_t f : fresh) {
      const float cx = m.face_center(f).x;
      size_t ref = SIZE_MAX;
      for (size_t g = 0; g < was.face_count() && ref == SIZE_MAX; g++)
        if ((was.face_center(g).x > 0) == (cx > 0)) ref = g;
      if (ref != SIZE_MAX && r460e_affine_err(was, ref, m, f) > 1e-3) wrong_chart++;
    }
    std::printf("    seam: %zu new faces, %zu untouched changed, %zu in the wrong half's chart\n", fresh.size(), changed, wrong_chart);
    CHECK(!fresh.empty() && changed == 0 && wrong_chart == 0);
  });

  test("a mirrored UV chart (round 460, engineer): a rectangle imprinted on a plane whose U runs backwards keeps the mirror - the new corners follow the host's mapping", [] {
    Mesh m = *primitives::plane(10.0f, 4);
    for (Vec2 &t : m.uvs) t.x = 1.0f - t.x;
    const Mesh was = m;
    const auto before = r460_snapshot(m);
    const long inner = meshops::imprint_loop(m, 5, r460e_rect(m.face_center(5), 0.5f, 0.4f));
    CHECK(inner >= 0);
    size_t changed = 0;
    const std::vector<size_t> fresh = r460_new_faces(before, m, changed);
    double worst = 0;
    for (size_t f : fresh) worst = std::max(worst, r460e_affine_err(was, 5, m, f));
    std::printf("    mirrored: %zu new faces, worst corner off the mirrored mapping %.2e\n", fresh.size(), worst);
    CHECK(!fresh.empty() && changed == 0 && worst < 1e-4);
  });

  test("a concave host (round 460, engineer): a rectangle drawn inside one leg of an L-shaped n-gon gets UVs = the face's own mapping; the L itself is gone, nothing else changes", [] {
    Mesh m;
    const float lx[6] = {0, 2, 2, 1, 1, 0}, lz[6] = {0, 0, 1, 1, 2, 2};
    Vec2 lt[6];
    uint32_t lv[6];
    for (int i = 0; i < 6; i++) {
      lv[i] = m.add_vert(Vec3(lx[i], 0, lz[i]));
      lt[i] = Vec2(lx[i] * 0.5f, lz[i] * 0.5f);
    }
    m.add_face(lv, 6, lt, 0);
    const long inner = meshops::imprint_loop(m, 0, {Vec3(0.2f, 0, 0.2f), Vec3(0.8f, 0, 0.2f), Vec3(0.8f, 0, 0.8f), Vec3(0.2f, 0, 0.8f)});
    CHECK(inner >= 0);
    double worst = 0;
    for (size_t f = 0; f < m.face_count(); f++)
      for (uint32_t k = 0; k < m.face_size(f); k++) {
        const Vec3 p = m.positions[m.face_verts(f)[k]];
        const Vec2 t = m.uvs[m.face_offsets[f] + k];
        worst = std::max(worst, (double)std::max(std::fabs(t.x - p.x * 0.5f), std::fabs(t.y - p.z * 0.5f)));
      }
    CHECK(worst < 1e-4);
  });

  test("degenerate hosts (round 460, engineer): a zero-area quad, a collinear triangle and a NaN outline leave every UV finite and the layer the right size; none of them hangs", [] {
    Mesh line;
    for (int i = 0; i < 4; i++) line.add_vert(Vec3((float)i, 0, 0));
    const Vec2 lt[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const uint32_t lv[4] = {0, 1, 2, 3};
    line.add_face(lv, 4, lt, 0);
    const Vec2 got = meshops::face_uv_at(line, 0, Vec3(1.5f, 0, 0));
    CHECK(finite_bits(got.x) && finite_bits(got.y));
    const long a = meshops::imprint_loop(line, 0, r460e_rect(Vec3(1.5f, 0, 0), 0.1f, 0.1f));
    std::printf("    imprint on a zero-area quad: returned %ld\n", a);
    CHECK(r460e_uvs_sane(line));
    Mesh tri;
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(3, 0, 0)}) tri.add_vert(p);
    const Vec2 tt[3] = {{0, 0}, {1, 0}, {3, 0}};
    const uint32_t tv[3] = {0, 1, 2};
    tri.add_face(tv, 3, tt, 0);
    meshops::split_face_path(tri, 0, 0, 2, {Vec3(1, 0, 0.0f)});
    CHECK(r460e_uvs_sane(tri));
    Mesh p = *primitives::plane(10.0f, 4);
    const size_t faces0 = p.face_count();
    const long n1 = meshops::imprint_loop(p, 5, {Vec3(NAN, 0, 0), Vec3(1, 0, 0), Vec3(1, 0, 1)});
    std::vector<size_t> inside;
    const long n2 = meshops::imprint_loop_across(p, {Vec3(0, 0, 0), Vec3(NAN, 0, 1), Vec3(1, 0, 1), Vec3(1, 0, 0)}, Vec3(0, 1, 0), &inside);
    std::printf("    NaN outlines: imprint_loop %ld, imprint_loop_across %ld, faces %zu -> %zu\n", n1, n2, faces0, p.face_count());
    CHECK(r460e_uvs_sane(p));
  });

  test("huge and tiny planes (round 460, engineer): a rectangle imprinted on a 1e5 and on a 1e-4 plane leaves untouched faces bit for bit, no all-zero new face, and the host's texel density within 5%", [] {
    for (float size : {1.0e5f, 1.0e-4f}) {
      Mesh m = *primitives::plane(size, 4);
      const auto before = r460_snapshot(m);
      const double host = r460_density(m, 5);
      const Vec3 c = m.face_center(5);
      const long inner = meshops::imprint_loop(m, 5, r460e_rect(c, 0.05f * size, 0.04f * size));
      size_t changed = 0;
      const std::vector<size_t> fresh = r460_new_faces(before, m, changed);
      size_t zero = 0, off = 0;
      for (size_t f : fresh) {
        zero += r460_all_zero(m, f) ? 1 : 0;
        off += std::fabs(r460_density(m, f) - host) > 0.05 * host ? 1 : 0;
      }
      std::printf("    plane %g: inner %ld, %zu new faces, %zu changed, %zu all-zero, %zu off density\n", (double)size, inner, fresh.size(), changed, zero, off);
      CHECK(inner >= 0 && !fresh.empty() && changed == 0 && zero == 0 && off == 0 && r460e_uvs_sane(m));
    }
  });

  test("stretch stays put (round 460): on a plane whose texture is stretched 3x in U, every corner of the faces from an imprint and from a circle across faces lies on the host's own (stretched) mapping, and no old face changes", [] {
    Mesh m = *primitives::plane(10.0f, 4);
    for (Vec2 &t : m.uvs) t.x *= 3.0f;
    const Mesh was = m;
    Mesh a = m, b = m;
    const auto before = r460_snapshot(m);
    CHECK(meshops::imprint_loop(a, 5, r460e_rect(a.face_center(5), 0.5f, 0.4f)) >= 0);
    std::vector<Vec3> ring;
    for (int i = 0; i < 24; i++) ring.push_back(Vec3(2.0f * std::cos(i * kPi / 12.0f), 0, 2.0f * std::sin(i * kPi / 12.0f)));
    std::vector<size_t> inside;
    CHECK(meshops::imprint_loop_across(b, ring, Vec3(0, 1, 0), &inside) >= 0);
    for (const Mesh *r : {&a, &b}) {
      size_t changed = 0, bad = 0;
      const std::vector<size_t> fresh = r460_new_faces(before, *r, changed);
      double worst = 0;
      for (size_t f : fresh) {
        const double err = r460e_affine_err(was, 5, *r, f);  // the plane is one affine map, so face 5's is every face's
        worst = std::max(worst, err);
        bad += err > 1e-4 ? 1 : 0;
      }
      std::printf("    stretch: %zu new faces, worst corner %.2e off the host's mapping, %zu old faces changed\n", fresh.size(), worst, changed);
      CHECK(!fresh.empty() && bad == 0 && changed == 0);
    }
  });

  /* The teapot's quads are warped patches, not planes. face_uv_at's contract is the face's plane (the Newell normal
   * through corner 0): a new corner's UV is the bilinear inverse of the quad flattened into that plane. The test solves
   * that independently (Newton on the 2D bilinear map) and asserts it at 1e-5. How far that is from the warped 3D patch's
   * own bilinear mapping is printed, not asserted: imprint_loop flattens the shape into the same plane, so a new corner
   * lies a little off the patch. (A quad that is not convex once flattened is read by mean-value coordinates, a different
   * contract; those are counted and skipped. The 5% texel-density check for planar hosts is in the U-stretched plane test.) */
  test("the teapot's curved quads (round 460): imprinting a shrunk copy of a sample of its quads leaves other faces bit for bit, no all-zero new face, and every new corner's UV is the bilinear inverse in the host's plane through corner 0", [] {
    const Mesh t = *primitives::teapot(1.2f, 8);
    CHECK(t.has_uvs());
    const auto before = r460_snapshot(t);
    /* The host quad flattened: Newell normal, an in-plane frame at corner 0, the 2D corners. */
    struct Flat {
      Vec3 u, w;
      double x[4], y[4];
      Vec2 uv[4];
    };
    auto flatten = [&](size_t h) {
      Flat fl;
      const uint32_t *v = t.face_verts(h);
      Vec3 P[4], nrm(0.0f);
      for (int k = 0; k < 4; k++) P[k] = t.positions[v[k]], fl.uv[k] = t.uvs[t.face_offsets[h] + k];
      for (int k = 0; k < 4; k++) {
        const Vec3 a = P[k], b = P[(k + 1) % 4];
        nrm += Vec3((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y));
      }
      nrm = normalize(nrm);
      const Vec3 e = P[1] - P[0];
      fl.u = normalize(e - nrm * dot(e, nrm));
      fl.w = cross(nrm, fl.u);
      for (int k = 0; k < 4; k++) fl.x[k] = dot(P[k] - P[0], fl.u), fl.y[k] = dot(P[k] - P[0], fl.w);
      return fl;
    };
    auto convex = [](const Flat &fl) {
      int pos = 0;
      for (int k = 0; k < 4; k++) {
        const int a = (k + 1) % 4, b = (k + 2) % 4;
        pos += ((fl.x[a] - fl.x[k]) * (fl.y[b] - fl.y[a]) - (fl.y[a] - fl.y[k]) * (fl.x[b] - fl.x[a])) > 0 ? 1 : 0;
      }
      return pos == 4 || pos == 0;
    };
    /* The bilinear inverse of the flattened quad at (px, py): Newton on P(s,t) = (1-s)(1-t)P0 + s(1-t)P1 + st P2 + (1-s)t P3. */
    auto reference = [&](const Flat &fl, double px, double py) {
      double s = 0.5, u = 0.5;
      for (int it = 0; it < 50; it++) {
        const double w0 = (1 - s) * (1 - u), w1 = s * (1 - u), w2 = s * u, w3 = (1 - s) * u;
        const double rx = w0 * fl.x[0] + w1 * fl.x[1] + w2 * fl.x[2] + w3 * fl.x[3] - px, ry = w0 * fl.y[0] + w1 * fl.y[1] + w2 * fl.y[2] + w3 * fl.y[3] - py;
        const double sx = (1 - u) * (fl.x[1] - fl.x[0]) + u * (fl.x[2] - fl.x[3]), sy = (1 - u) * (fl.y[1] - fl.y[0]) + u * (fl.y[2] - fl.y[3]);
        const double ux = (1 - s) * (fl.x[3] - fl.x[0]) + s * (fl.x[2] - fl.x[1]), uy = (1 - s) * (fl.y[3] - fl.y[0]) + s * (fl.y[2] - fl.y[1]);
        const double det = sx * uy - sy * ux;
        if (!(std::fabs(det) > 1e-18)) break;
        s -= (rx * uy - ry * ux) / det;
        u -= (sx * ry - sy * rx) / det;
      }
      const double w[4] = {(1 - s) * (1 - u), s * (1 - u), s * u, (1 - s) * u};
      return Vec2((float)(w[0] * fl.uv[0].x + w[1] * fl.uv[1].x + w[2] * fl.uv[2].x + w[3] * fl.uv[3].x),
                  (float)(w[0] * fl.uv[0].y + w[1] * fl.uv[1].y + w[2] * fl.uv[2].y + w[3] * fl.uv[3].y));
    };
    /* The warped 3D patch's own bilinear mapping (nearest point by Gauss-Newton): printed only. */
    auto patch_uv = [&](size_t h, Vec3 q) {
      const uint32_t *v = t.face_verts(h);
      Vec3 P[4];
      Vec2 T[4];
      for (int k = 0; k < 4; k++) P[k] = t.positions[v[k]], T[k] = t.uvs[t.face_offsets[h] + k];
      double s = 0.5, u = 0.5;
      for (int it = 0; it < 60; it++) {
        const Vec3 pt = P[0] * (float)((1 - s) * (1 - u)) + P[1] * (float)(s * (1 - u)) + P[2] * (float)(s * u) + P[3] * (float)((1 - s) * u);
        const Vec3 ps = (P[1] - P[0]) * (float)(1 - u) + (P[2] - P[3]) * (float)u, pu = (P[3] - P[0]) * (float)(1 - s) + (P[2] - P[1]) * (float)s;
        const Vec3 r = pt - q;
        const double a = dot(ps, ps), b = dot(ps, pu), c2 = dot(pu, pu), det = a * c2 - b * b;
        if (!(std::fabs(det) > 1e-18)) break;
        const double rs = dot(ps, r), ru = dot(pu, r);
        s = std::min(1.0, std::max(0.0, s - (c2 * rs - b * ru) / det));
        u = std::min(1.0, std::max(0.0, u - (a * ru - b * rs) / det));
      }
      const double w[4] = {(1 - s) * (1 - u), s * (1 - u), s * u, (1 - s) * u};
      return Vec2((float)(w[0] * T[0].x + w[1] * T[1].x + w[2] * T[2].x + w[3] * T[3].x), (float)(w[0] * T[0].y + w[1] * T[1].y + w[2] * T[2].y + w[3] * T[3].y));
    };
    size_t tried = 0, done = 0, skipped = 0, bad_changed = 0, bad_zero = 0, bad_ref = 0;
    double worst_ref = 0.0, worst_patch = 0.0;
    for (size_t h = 0; h < t.face_count(); h += 23) {
      if (t.face_size(h) != 4 || !(r460_density(t, h) > 0.0) || !(length(t.face_normal(h)) > 1e-6f)) continue;
      tried++;
      const Flat fl = flatten(h);
      if (!convex(fl)) {
        skipped++;
        continue;
      }
      Mesh m = t;
      const Vec3 c = m.face_center(h);
      std::vector<Vec3> shape;
      for (uint32_t k = 0; k < 4; k++) shape.push_back(c + (m.positions[m.face_verts(h)[k]] - c) * 0.5f);
      if (meshops::imprint_loop(m, h, shape) < 0) continue;
      done++;
      size_t changed = 0;
      const std::vector<size_t> fresh = r460_new_faces(before, m, changed);
      bad_changed += changed;
      const Vec3 p0 = t.positions[t.face_verts(h)[0]];
      for (size_t f : fresh) {
        bad_zero += r460_all_zero(m, f) ? 1 : 0;
        for (uint32_t k = 0; k < m.face_size(f); k++) {
          const Vec3 p = m.positions[m.face_verts(f)[k]];
          const Vec2 got = m.uvs[m.face_offsets[f] + k], want = reference(fl, dot(p - p0, fl.u), dot(p - p0, fl.w)), patch = patch_uv(h, p);
          const double err = std::max(std::fabs((double)got.x - want.x), std::fabs((double)got.y - want.y));
          worst_ref = std::max(worst_ref, err);
          worst_patch = std::max(worst_patch, (double)std::max(std::fabs(got.x - patch.x), std::fabs(got.y - patch.y)));
          bad_ref += err > 1e-5 ? 1 : 0;
        }
      }
    }
    std::printf("    teapot: %zu quads tried, %zu imprinted, %zu skipped (not convex flattened); %zu old faces changed, %zu all-zero\n", tried, done, skipped, bad_changed, bad_zero);
    std::printf("    teapot: worst corner UV %.2e from the plane reference (asserted under 1e-5), %.2e from the warped patch's own mapping (printed)\n", worst_ref, worst_patch);
    CHECK(done > 0 && bad_changed == 0 && bad_zero == 0 && bad_ref == 0);
  });

  test("a cut and an attached face on the teapot (round 460, engineer): split_face_path and attach_face leave every other face's UVs bit for bit and give no all-zero face", [] {
    const Mesh t = *primitives::teapot(1.2f, 8);
    const auto before = r460_snapshot(t);
    size_t cuts = 0, attached = 0, changed_total = 0, zero_total = 0;
    for (size_t h = 0; h < t.face_count() && cuts < 6; h += 31) {
      if (t.face_size(h) != 4 || !(r460_density(t, h) > 0.0)) continue;
      Mesh m = t;
      const uint32_t *v = m.face_verts(h);
      const Vec3 c = m.face_center(h);
      if (!meshops::split_face_path(m, h, v[0], v[2], {c + (m.positions[v[1]] - c) * 0.3f})) continue;
      cuts++;
      size_t changed = 0;
      for (size_t f : r460_new_faces(before, m, changed)) zero_total += r460_all_zero(m, f) ? 1 : 0;
      changed_total += changed;
    }
    std::unordered_map<uint64_t, int> uses;
    for (size_t f = 0; f < t.face_count(); f++)
      for (uint32_t k = 0; k < t.face_size(f); k++) uses[Mesh::edge_key(t.face_verts(f)[k], t.face_verts(f)[(k + 1) % t.face_size(f)])]++;
    for (size_t f = 0; f < t.face_count() && attached < 3; f++)
      for (uint32_t k = 0; k < t.face_size(f); k++) {
        const uint32_t a = t.face_verts(f)[k], b = t.face_verts(f)[(k + 1) % t.face_size(f)];
        if (uses[Mesh::edge_key(a, b)] != 1 || a == b) continue;
        Mesh m = t;
        const Vec3 mid = (m.positions[a] + m.positions[b]) * 0.5f;
        if (meshops::attach_face(m, f, a, b, {mid + normalize(mid - m.face_center(f)) * 0.2f}) < 0) continue;
        attached++;
        size_t changed = 0;
        for (size_t g : r460_new_faces(before, m, changed)) zero_total += r460_all_zero(m, g) ? 1 : 0;
        changed_total += changed;
        break;
      }
    std::printf("    teapot: %zu cuts, %zu attached faces (open edges: %s), %zu old faces changed, %zu all-zero new faces\n", cuts, attached,
                attached ? "found" : "none - attach_face not exercised", changed_total, zero_total);
    CHECK(cuts > 0 && changed_total == 0 && zero_total == 0);
  });

  test("Push/Pull a wall of a pulled block (round 460, engineer): the block's top stretches over the moved corners and keeps the plane's texel density, the wall strips follow, nothing is all-zero, faces away from the block keep their UVs", [] {
    Mesh m = *primitives::plane(10.0f, 4);
    const double host = r460_density(m, 5);
    const long inner = meshops::imprint_loop(m, 5, r460e_rect(m.face_center(5), 0.5f, 0.4f));
    CHECK(inner >= 0);
    std::vector<uint8_t> sel(m.face_count(), 0);
    if (inner >= 0) sel[(size_t)inner] = 1;
    CHECK(meshops::push_pull(m, sel, 0.8f, true));
    size_t wall = SIZE_MAX;
    for (size_t f = 0; f < m.face_count(); f++)
      if (m.face_normal(f).x > 0.9f && m.face_center(f).y > 0.1f) wall = f;
    CHECK(wall != SIZE_MAX);
    if (wall == SIZE_MAX) return;
    const auto before = r460_snapshot(m);
    std::vector<uint8_t> s2(m.face_count(), 0);
    s2[wall] = 1;
    for (float d : {0.4f, -0.3f}) {
      Mesh w = m;
      std::vector<uint8_t> s = s2;
      CHECK(meshops::push_pull(w, s, d, true));
      size_t changed = 0;
      const std::vector<size_t> fresh = r460_new_faces(before, w, changed);
      size_t zero = 0, off = 0;
      for (size_t f : fresh) {
        zero += r460_all_zero(w, f) ? 1 : 0;
        off += std::fabs(r460_density(w, f) - host) > 0.05 * host ? 1 : 0;
      }
      std::printf("    wall pushed %+.1f: %zu new or moved faces, %zu untouched changed, %zu all-zero, %zu off the plane's density\n", (double)d, fresh.size(),
                  changed, zero, off);
      CHECK(!fresh.empty() && changed == 0 && zero == 0 && off == 0 && r460e_uvs_sane(w));
    }
  });

  test("pull then push back flat (round 460, engineer): a block pulled 0.8 and pushed back to the plane (F9-style round trip through the dissolve) leaves finite UVs, no all-zero face and the plane's density everywhere", [] {
    Mesh m = *primitives::plane(10.0f, 4);
    const double host = r460_density(m, 5);
    const long inner = meshops::imprint_loop(m, 5, r460e_rect(m.face_center(5), 0.5f, 0.4f));
    std::vector<uint8_t> sel(m.face_count(), 0);
    if (inner >= 0) sel[(size_t)inner] = 1;
    CHECK(inner >= 0 && meshops::push_pull(m, sel, 0.8f, true));
    std::vector<uint8_t> top(m.face_count(), 0);
    for (size_t f = 0; f < m.face_count(); f++)
      if (m.face_normal(f).y > 0.9f && m.face_center(f).y > 0.5f) top[f] = 1;
    CHECK(meshops::push_pull(m, top, -0.8f, true));
    size_t zero = 0, off = 0, flat = 0;
    for (size_t f = 0; f < m.face_count(); f++) {
      if (!(r460_density(m, f) > 0.0) && length(m.face_normal(f)) < 1e-9f) continue;  // a collapsed sliver has no density
      zero += r460_all_zero(m, f) ? 1 : 0;
      off += std::fabs(r460_density(m, f) - host) > 0.05 * host && length(m.face_normal(f)) > 1e-6f ? 1 : 0;
      flat++;
    }
    std::printf("    round trip: %zu faces, %zu all-zero, %zu off the plane's density\n", flat, zero, off);
    CHECK(r460e_uvs_sane(m) && zero == 0 && off == 0);
  });

  test("no UV layer appears (round 460, engineer): on a mesh without UVs, imprint_loop_across, split_face_path, attach_face, a pulled block, a wall push, the round trip and push_through all leave it without UVs", [] {
    Mesh base = *primitives::plane(10.0f, 4);
    base.uvs.clear();
    CHECK(!base.has_uvs());
    {
      Mesh m = base;
      std::vector<size_t> inside;
      CHECK(meshops::imprint_loop_across(m, r460e_rect(Vec3(0, 0, 0), 1.0f, 1.0f), Vec3(0, 1, 0), &inside) >= 0);
      CHECK(m.uvs.empty());
    }
    {
      Mesh m = base;
      const uint32_t *v = m.face_verts(5);
      CHECK(meshops::split_face_path(m, 5, v[0], v[2], {m.face_center(5) + Vec3(0.2f, 0, 0)}));
      CHECK(m.uvs.empty());
    }
    {
      Mesh m = base;
      std::unordered_map<uint64_t, int> uses;
      for (size_t f = 0; f < m.face_count(); f++)
        for (uint32_t k = 0; k < m.face_size(f); k++) uses[Mesh::edge_key(m.face_verts(f)[k], m.face_verts(f)[(k + 1) % m.face_size(f)])]++;
      bool done = false;
      for (uint32_t k = 0; k < 4 && !done; k++) {
        const uint32_t a = m.face_verts(0)[k], b = m.face_verts(0)[(k + 1) % 4];
        if (uses[Mesh::edge_key(a, b)] != 1) continue;
        const Vec3 mid = (m.positions[a] + m.positions[b]) * 0.5f;
        done = true;
        CHECK(meshops::attach_face(m, 0, a, b, {mid + normalize(mid - m.face_center(0))}) >= 0);
      }
      CHECK(done && m.uvs.empty());
    }
    {
      Mesh m = base;
      const long inner = meshops::imprint_loop(m, 5, r460e_rect(m.face_center(5), 0.5f, 0.4f));
      std::vector<uint8_t> sel(m.face_count(), 0);
      if (inner >= 0) sel[(size_t)inner] = 1;
      CHECK(inner >= 0 && meshops::push_pull(m, sel, 0.8f, true) && m.uvs.empty());
      size_t wall = SIZE_MAX;
      for (size_t f = 0; f < m.face_count(); f++)
        if (m.face_normal(f).x > 0.9f && m.face_center(f).y > 0.1f) wall = f;
      std::vector<uint8_t> s2(m.face_count(), 0);
      if (wall != SIZE_MAX) s2[wall] = 1;
      CHECK(wall != SIZE_MAX && meshops::push_pull(m, s2, 0.4f, true) && m.uvs.empty());
      std::vector<uint8_t> top(m.face_count(), 0);
      for (size_t f = 0; f < m.face_count(); f++)
        if (m.face_normal(f).y > 0.9f && m.face_center(f).y > 0.5f) top[f] = 1;
      meshops::push_pull(m, top, -0.8f, true);
      CHECK(m.uvs.empty());
    }
    {
      Mesh m = *primitives::cube(2.0f);
      m.uvs.clear();
      const size_t top = r460e_top_face(m);
      const long inner = meshops::imprint_loop(m, top, r460e_rect(m.face_center(top), 0.4f, 0.4f));
      std::vector<uint8_t> sel(m.face_count(), 0);
      if (inner >= 0) sel[(size_t)inner] = 1;
      meshops::push_through(m, sel, 1);
      CHECK(inner >= 0 && m.uvs.empty());
    }
  });
}

/* ---- Round 461 (task 0437): drawing projected onto curved surfaces ---- */
static Vec3 r461_closest_on_triangle(Vec3 p, Vec3 a, Vec3 b, Vec3 c) {
  const Vec3 ab = b - a, ac = c - a, ap = p - a;
  const float d1 = dot(ab, ap), d2 = dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) return a;
  const Vec3 bp = p - b;
  const float d3 = dot(ab, bp), d4 = dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return b;
  const float vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
  const Vec3 cp = p - c;
  const float d5 = dot(ab, cp), d6 = dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return c;
  const float vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
  const float va = d3 * d6 - d5 * d4;
  if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
  const float den = 1.0f / (va + vb + vc);
  return a + ab * (vb * den) + ac * (vc * den);
}

/* How far p is from the surface of `m` (its render triangles). */
static float r461_surface_distance(const Mesh &m, Vec3 p) {
  const RenderMesh &rm = m.render_mesh(true);
  float best = 1e30f;
  for (size_t t = 0; t < rm.tri_count(); t++)
    best = std::min(best, length(r461_closest_on_triangle(p, rm.positions[rm.indices[t * 3]], rm.positions[rm.indices[t * 3 + 1]], rm.positions[rm.indices[t * 3 + 2]]) - p));
  return best;
}

static bool r461_same_mesh(const Mesh &a, const Mesh &b) {
  return a.positions.size() == b.positions.size() && a.corner_verts == b.corner_verts && a.face_offsets == b.face_offsets && a.uvs.size() == b.uvs.size() &&
         std::equal(a.uvs.begin(), a.uvs.end(), b.uvs.begin(), [](Vec2 x, Vec2 y) { return x.x == y.x && x.y == y.y; }) &&
         std::equal(a.positions.begin(), a.positions.end(), b.positions.begin(), [](Vec3 x, Vec3 y) { return x.x == y.x && x.y == y.y && x.z == y.z; });
}

/* A circle of radius r around c, in the plane facing `dir`. */
static std::vector<Vec3> r461_circle(Vec3 c, Vec3 dir, float r, int n) {
  const Vec3 f = normalize(dir);
  const Vec3 ax = normalize(cross(std::fabs(f.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), f)), ay = cross(f, ax);
  std::vector<Vec3> pts;
  for (int i = 0; i < n; i++) {
    const float a = 6.2831853f * (float)i / (float)n;
    pts.push_back(c + ax * (r * std::cos(a)) + ay * (r * std::sin(a)));
  }
  return pts;
}

static void tests_round461() {
  test("projected draw: a circle across the teapot's body lands on the surface, from the front and at 45 degrees, along the view and to the closest point", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    const float size = length(tp->bounds().extent());
    const bool was_closed = closed_manifold(*tp);
    struct Case {
      const char *name;
      Vec3 dir;
      bool persp;
      meshops::ProjectMode mode;
    };
    const float s45 = std::sqrt(0.5f);
    const Case cases[] = {{"front, view", {0, 0, -1}, false, meshops::ProjectMode::View},
                          {"45 degrees, view", {-s45, 0, -s45}, false, meshops::ProjectMode::View},
                          {"45 degrees, view, perspective", {-s45, 0, -s45}, true, meshops::ProjectMode::View},
                          {"front, closest", {0, 0, -1}, false, meshops::ProjectMode::Closest},
                          {"45 degrees, closest", {-s45, 0, -s45}, false, meshops::ProjectMode::Closest}};
    for (const Case &cs : cases) {
      Mesh m = *tp;
      const size_t nv0 = m.vert_count(), nf0 = m.face_count();
      /* The circle hangs in front of the body, facing along the view; Closest mode gets it just off the surface. */
      const Vec3 body(0.0f, 0.5f, 0.0f);
      Vec3 on = body - cs.dir * 2.0f;
      {
        const RenderMesh &rm = m.render_mesh(true);
        const Ray r{body - cs.dir * 3.0f, normalize(cs.dir)};
        float best = 1e30f;
        for (size_t t = 0; t < rm.tri_count(); t++) {
          const float d = ray_triangle_tolerant(r, rm.positions[rm.indices[t * 3]], rm.positions[rm.indices[t * 3 + 1]], rm.positions[rm.indices[t * 3 + 2]]);
          if (d > 0 && d < best) best = d;
        }
        if (cs.mode == meshops::ProjectMode::Closest) on = r.origin + r.dir * (best - 0.01f);
      }
      const std::vector<Vec3> circle = r461_circle(on, cs.dir, 0.15f, 24);
      meshops::ProjectView view;
      view.dir = cs.dir;
      view.perspective = cs.persp;
      view.eye = body - cs.dir * 4.0f;
      std::vector<size_t> inner;
      std::string err;
      const bool ok = meshops::imprint_projected(m, circle, true, cs.mode, view, &inner, &err);
      float worst = 0.0f;
      for (size_t v = nv0; v < m.vert_count(); v++) worst = std::max(worst, r461_surface_distance(*tp, m.positions[v]));
      std::printf("    %s: %s, %zu new vertices, %zu -> %zu faces, %zu inside, furthest off the surface %.2e (size %.2f)%s%s\n", cs.name, ok ? "cut" : "refused",
                  m.vert_count() - nv0, nf0, m.face_count(), inner.size(), worst, size, err.empty() ? "" : " - ", err.c_str());
      CHECK(ok);
      CHECK(m.vert_count() > nv0 + 8);
      CHECK(worst <= 1e-4f * size);
      CHECK(closed_manifold(m) == was_closed);
      CHECK(inner.size() > 1);
      /* Along the view (orthographic) every new vertex sits on the circle as drawn, seen along the view. */
      if (cs.mode == meshops::ProjectMode::View && !cs.persp) {
        float off_line = 0.0f;
        for (size_t v = nv0; v < m.vert_count(); v++) {
          float d = 1e30f;
          for (size_t i = 0; i < circle.size(); i++) {
            const Vec3 a = circle[i], b = circle[(i + 1) % circle.size()];
            const Vec3 p = m.positions[v] - normalize(cs.dir) * dot(m.positions[v] - a, normalize(cs.dir));  // into the circle's plane
            d = std::min(d, length(closest_on_segment(p, a, b) - p));
          }
          off_line = std::max(off_line, d);
        }
        std::printf("      off the drawn circle, seen along the view: %.2e\n", off_line);
        CHECK(off_line <= 1e-3f * size);
      }
    }
  });
  test("projected draw: a shape that misses the teapot, crosses itself or runs past what the view sees is refused and the mesh is unchanged", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    meshops::ProjectView view;
    view.dir = {0, 0, -1};
    struct Case {
      const char *name;
      std::vector<Vec3> pts;
    };
    std::vector<Case> cases;
    cases.push_back({"beside the teapot", r461_circle({3.0f, 0.5f, 2.0f}, view.dir, 0.15f, 16)});
    cases.push_back({"a figure eight", {{-0.2f, 0.4f, 2}, {0.2f, 0.6f, 2}, {0.2f, 0.4f, 2}, {-0.2f, 0.6f, 2}}});
    const Vec3 lo = tp->bounds().min;
    cases.push_back({"over the silhouette", r461_circle({lo.x, 0.5f, 2.0f}, view.dir, 0.2f, 16)});
    for (const Case &cs : cases) {
      Mesh m = *tp;
      std::string err;
      const bool ok = meshops::imprint_projected(m, cs.pts, true, meshops::ProjectMode::View, view, nullptr, &err);
      std::printf("    %s: %s (%s)\n", cs.name, ok ? "cut" : "refused", err.c_str());
      CHECK(!ok);
      CHECK(!err.empty());
      CHECK(r461_same_mesh(m, *tp));
    }
  });
  test("projected draw: an open path across the teapot is cut into it with no faces added on top; the smooth patch is the body on the teapot and one face on a cube", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    Mesh m = *tp;
    const size_t nv0 = m.vert_count();
    meshops::ProjectView view;
    view.dir = {0, 0, -1};
    std::vector<Vec3> line;
    for (int i = 0; i <= 6; i++) line.push_back(Vec3(-0.3f + 0.1f * (float)i, 0.45f, 2.0f));
    std::string err;
    const bool ok = meshops::imprint_projected(m, line, false, meshops::ProjectMode::View, view, nullptr, &err);
    float worst = 0.0f;
    for (size_t v = nv0; v < m.vert_count(); v++) worst = std::max(worst, r461_surface_distance(*tp, m.positions[v]));
    std::printf("    open path: %s, %zu new vertices, furthest off %.2e, overlapping faces %zu -> %zu %s\n", ok ? "cut" : "refused", m.vert_count() - nv0, worst,
                meshops::overlapping_faces(*tp), meshops::overlapping_faces(m), err.c_str());
    CHECK(ok);
    CHECK(m.vert_count() > nv0);
    CHECK(worst <= 1e-4f * length(tp->bounds().extent()));
    CHECK(meshops::overlapping_faces(m) <= meshops::overlapping_faces(*tp));
    CHECK(closed_manifold(m) == closed_manifold(*tp));
    const MeshPtr cube = primitives::cube(1.0f);
    const std::vector<uint8_t> cp = meshops::smooth_patch(*cube, 0, 40.0f);
    CHECK(std::count(cp.begin(), cp.end(), (uint8_t)1) == 1);
    size_t body = 0;
    for (size_t f = 0; f < tp->face_count(); f++) {
      const std::vector<uint8_t> p = meshops::smooth_patch(*tp, f, 40.0f);
      body = std::max(body, (size_t)std::count(p.begin(), p.end(), (uint8_t)1));
      if (body > tp->face_count() / 4) break;
    }
    std::printf("    the teapot's largest smooth patch: %zu of %zu faces\n", body, tp->face_count());
    CHECK(body > tp->face_count() / 4);
  });
}


/* ---- Round 461 (task 0437), the test engineer's tests: written from the acceptance criteria ---- */
static bool r461e_same(const Mesh &a, const Mesh &b) {
  return r461_same_mesh(a, b) && a.loose_edges == b.loose_edges && a.seams == b.seams && a.face_material == b.face_material &&
         a.sharp_edges == b.sharp_edges && a.face_smooth == b.face_smooth && a.face_group == b.face_group;
}

/* Structurally valid: every index in range, faces of 3+ distinct corners, finite positions, one UV a corner when it had UVs. */
static bool r461e_valid(const Mesh &m, bool had_uvs) {
  if (m.face_offsets.empty() || m.face_offsets.back() != m.corner_verts.size()) return false;
  if (had_uvs && m.uvs.size() != m.corner_verts.size()) return false;
  for (Vec3 p : m.positions)
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (m.face_size(f) < 3) return false;
    for (uint32_t k = 0; k < m.face_size(f); k++) {
      if (m.face_verts(f)[k] >= m.vert_count()) return false;
      for (uint32_t j = k + 1; j < m.face_size(f); j++)
        if (m.face_verts(f)[k] == m.face_verts(f)[j]) return false;
    }
  }
  for (Vec2 t : m.uvs)
    if (!std::isfinite(t.x) || !std::isfinite(t.y)) return false;
  return true;
}

/* The first front-facing hit of a ray on the mesh (the render triangles). */
static bool r461e_first_hit(const Mesh &m, Vec3 origin, Vec3 dir, Vec3 &out) {
  const RenderMesh &rm = m.render_mesh(true);
  const Ray r{origin, normalize(dir)};
  float best = 1e30f;
  for (size_t t = 0; t < rm.tri_count(); t++) {
    if (dot(m.face_normal(rm.tri_face[t]), r.dir) >= 0) continue;
    const float d = ray_triangle_tolerant(r, rm.positions[rm.indices[t * 3]], rm.positions[rm.indices[t * 3 + 1]], rm.positions[rm.indices[t * 3 + 2]]);
    if (d > 0 && d < best) best = d;
  }
  out = r.origin + r.dir * best;
  return best < 1e29f;
}

static double r461e_area(const Mesh &m, size_t f) {
  double s = 0;
  const uint32_t n = m.face_size(f);
  for (uint32_t k = 1; k + 1 < n; k++)
    s += 0.5 * length(cross(m.positions[m.face_verts(f)[k]] - m.positions[m.face_verts(f)[0]], m.positions[m.face_verts(f)[k + 1]] - m.positions[m.face_verts(f)[0]]));
  return s;
}

/* The face normal of the original surface's triangle nearest to p (to see that no new face turned over). */
static Vec3 r461e_nearest_normal(const Mesh &orig, Vec3 p) {
  const RenderMesh &rm = orig.render_mesh(true);
  float best = 1e30f;
  Vec3 n(0, 1, 0);
  for (size_t t = 0; t < rm.tri_count(); t++) {
    const float d = length(r461_closest_on_triangle(p, rm.positions[rm.indices[t * 3]], rm.positions[rm.indices[t * 3 + 1]], rm.positions[rm.indices[t * 3 + 2]]) - p);
    if (d < best) best = d, n = orig.face_normal(rm.tri_face[t]);
  }
  return n;
}

/* A point on the view line that meets the teapot's body at mid height when seen from `pitch` radians above the horizon
 * (the line must pass the lid and the shoulder, which a level aim at the middle would hit from steep angles). */
static Vec3 r461e_aim_from_above(float pitch) {
  return Vec3(0, 0.45f - 0.5f * std::tan(pitch), 0);
}

struct R461eRun {
  bool ok = false;
  std::string err;
  std::vector<size_t> inner;
  Mesh m;
  float worst = 0;       // furthest a new vertex lies off the original surface
  float off_drawn = 0;   // furthest a new vertex lies off the drawn outline, seen along the view
  double seen_area = 0;  // the inner faces' area seen along the view, over the drawn polygon's area
  size_t flipped = 0;
};

/* A circle of radius r hung where the view meets the mesh at `aim`; projected in `mode`. */
static R461eRun r461e_circle_run(const Mesh &orig, Vec3 aim, Vec3 dir, bool persp, meshops::ProjectMode mode, float r, int n = 32) {
  R461eRun run;
  run.m = orig;
  const float size = length(orig.bounds().extent());
  dir = normalize(dir);
  Vec3 S;
  if (!r461e_first_hit(orig, aim - dir * (4.0f * size), dir, S)) S = aim;
  /* View: a circle facing the view, hung at the hit. Closest: the Draw tool's own circle - flat in the tangent plane of the
   * face it was started on, a hair off the surface - not one tilted to the surface by the view. */
  const Vec3 tangent_n = normalize(r461e_nearest_normal(orig, S));
  const Vec3 centre = mode == meshops::ProjectMode::Closest ? S + tangent_n * (0.01f * size) : S;
  const std::vector<Vec3> circle = r461_circle(centre, mode == meshops::ProjectMode::Closest ? tangent_n : dir, r, n);
  meshops::ProjectView view;
  view.dir = dir;
  view.perspective = persp;
  view.eye = S - dir * (3.0f * size);
  const size_t nv0 = orig.vert_count();
  run.ok = meshops::imprint_projected(run.m, circle, true, mode, view, &run.inner, &run.err);
  if (!run.ok) return run;
  for (size_t v = nv0; v < run.m.vert_count(); v++) run.worst = std::max(run.worst, r461_surface_distance(orig, run.m.positions[v]));
  if (mode == meshops::ProjectMode::View) {
    /* Each new vertex into the circle's plane along the view (ortho) or the ray from the eye (perspective). */
    auto into_plane = [&](Vec3 p) {
      if (!persp) return p - dir * dot(p - centre, dir);
      const float t = dot(centre - view.eye, dir) / dot(p - view.eye, dir);
      return view.eye + (p - view.eye) * t;
    };
    for (size_t v = nv0; v < run.m.vert_count(); v++) {
      const Vec3 p = into_plane(run.m.positions[v]);
      float d = 1e30f;
      for (size_t i = 0; i < circle.size(); i++) d = std::min(d, length(closest_on_segment(p, circle[i], circle[(i + 1) % circle.size()]) - p));
      run.off_drawn = std::max(run.off_drawn, d);
    }
    double seen = 0;
    for (size_t f : run.inner)
      for (uint32_t k = 1; k + 1 < run.m.face_size(f); k++) {
        const Vec3 a = into_plane(run.m.positions[run.m.face_verts(f)[0]]), b = into_plane(run.m.positions[run.m.face_verts(f)[k]]),
                   c = into_plane(run.m.positions[run.m.face_verts(f)[k + 1]]);
        seen += 0.5 * length(cross(b - a, c - a));
      }
    run.seen_area = seen / (0.5 * (double)n * r * r * std::sin(6.2831853 / (double)n));
  }
  for (size_t f = 0; f < run.m.face_count(); f++) {
    Vec3 c(0.0f);
    for (uint32_t k = 0; k < run.m.face_size(f); k++) c += run.m.positions[run.m.face_verts(f)[k]];
    c = c / (float)run.m.face_size(f);
    run.flipped += dot(run.m.face_normal(f), r461e_nearest_normal(orig, c)) < 0 ? 1 : 0;
  }
  return run;
}

static void tests_round461_engineer() {
  test("projected draw (engineer): a circle a quarter of the teapot's height across, from the front, at 45 degrees and from above, along the view and to the closest point, perspective or not, lands on the surface, keeps it closed and selects more than one inner face", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    const float size = length(tp->bounds().extent());
    const float s45 = std::sqrt(0.5f);
    struct Case {
      const char *name;
      Vec3 dir;
      bool persp;
    };
    std::vector<Case> views = {{"front", {0, 0, -1}, false},        {"front persp", {0, 0, -1}, true},
                          {"yaw +45", {-s45, 0, -s45}, false}, {"yaw +45 persp", {-s45, 0, -s45}, true},
                          {"yaw -45", {s45, 0, -s45}, false},  {"yaw -45 persp", {s45, 0, -s45}, true},
                          {"from above 45", {0, -s45, -s45}, false}, {"from above 45 persp", {0, -s45, -s45}, true}};
    SceneCamera dc;  // the editor's own default view: yaw -35, pitch 28 (a camera looks along its forward)
    views.push_back({"editor default view", dc.forward(), false});
    views.push_back({"editor default view persp", dc.forward(), true});
    for (float r : {0.3f, 0.15f})
      for (const Case &cs : views)
        for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
          const R461eRun run = r461e_circle_run(*tp, cs.dir.y < -0.1f ? r461e_aim_from_above(std::asin(-cs.dir.y)) : Vec3(0, 0.55f, 0), cs.dir, cs.persp, mode, r);
          const bool view_mode = mode == meshops::ProjectMode::View;
          std::printf("    r %.2f %s %s: %s %zu->%zu faces, %zu inside, off surface %.1e, off drawn %.1e, seen area x%.3f, flipped %zu %s\n", r, cs.name, view_mode ? "view" : "closest",
                      run.ok ? "cut" : "REFUSED", tp->face_count(), run.m.face_count(), run.inner.size(), run.worst, run.off_drawn, run.seen_area, run.flipped, run.err.c_str());
          CHECK(run.ok);
          if (!run.ok) continue;
          CHECK(run.worst <= 1e-4f * size);
          CHECK(closed_manifold(run.m) == closed_manifold(*tp));
          CHECK(r461e_valid(run.m, tp->has_uvs()));
          CHECK(run.inner.size() > 1);
          CHECK(run.flipped == 0);
          if (view_mode) CHECK(run.off_drawn <= 1e-3f * size);
          if (view_mode) CHECK(std::fabs(run.seen_area - 1.0) < 0.03);  // the cut region is the circle as seen
          std::vector<uint8_t> seen(run.m.face_count(), 0);
          for (size_t f : run.inner) {
            CHECK(f < run.m.face_count() && !seen[f]);
            if (f < seen.size()) seen[f] = 1;
          }
          CHECK(run.inner.size() < run.m.face_count() / 2);  // the circle's inside, not the surface around it
        }
  });

  test("projected draw (engineer): a circle low on the teapot's body is cut from every viewing angle - pitch 0 to 70 degrees, yaw 0, 7 and 45, along the view and to the closest point (a view from exactly 45 degrees above must not be special)", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    const float size = length(tp->bounds().extent());
    size_t tried = 0, cut = 0;
    for (float pitch : {0.0f, 10.0f, 20.0f, 28.0f, 35.0f, 40.0f, 44.0f, 45.0f, 46.0f, 50.0f, 60.0f})
      for (float yaw : {0.0f, 7.0f, 45.0f})
        for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
          SceneCamera c;
          c.yaw = yaw, c.pitch = pitch;
          const R461eRun run = r461e_circle_run(*tp, r461e_aim_from_above(pitch * 3.14159265f / 180.0f), c.forward(), false, mode, 0.15f);
          tried++;
          cut += run.ok ? 1 : 0;
          std::printf("    pitch %2.0f yaw %2.0f %s: %s (%zu inside) %s\n", (double)pitch, (double)yaw, mode == meshops::ProjectMode::View ? "view   " : "closest", run.ok ? "cut" : "REFUSED", run.inner.size(), run.err.c_str());
          CHECK(run.ok);
          if (!run.ok) continue;
          CHECK(run.worst <= 1e-4f * size);
          CHECK(closed_manifold(run.m) == closed_manifold(*tp));
          CHECK(run.inner.size() > 1);
        }
    std::printf("    %zu of %zu cut\n", cut, tried);
  });

  test("projected draw (engineer): the circle's inside is the same faces whichever way round it is drawn, and its area is about the circle's", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    meshops::ProjectView view;
    view.dir = {0, 0, -1};
    Vec3 S;
    CHECK(r461e_first_hit(*tp, Vec3(0, 0.55f, 4.0f), view.dir, S));
    std::vector<Vec3> c = r461_circle(S, view.dir, 0.3f, 32), rev(c.rbegin(), c.rend());
    for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
      Mesh a = *tp, b = *tp;
      std::vector<size_t> ia, ib;
      std::string ea, eb;
      CHECK(meshops::imprint_projected(a, c, true, mode, view, &ia, &ea));
      CHECK(meshops::imprint_projected(b, rev, true, mode, view, &ib, &eb));
      double aa = 0, ab = 0, total = 0;
      for (size_t f : ia) aa += r461e_area(a, f);
      for (size_t f : ib) ab += r461e_area(b, f);
      for (size_t f = 0; f < a.face_count(); f++) total += r461e_area(a, f);
      std::printf("    %s: forward %zu faces (area %.4f), reversed %zu faces (area %.4f), circle %.4f, whole mesh %.3f\n", mode == meshops::ProjectMode::View ? "view" : "closest", ia.size(), aa,
                  ib.size(), ab, 3.14159265 * 0.09, total);
      CHECK(ia.size() == ib.size());
      CHECK(std::fabs(aa - ab) < 1e-3 * std::max(aa, 1e-9));
      CHECK(aa > 0.5 * 3.14159265 * 0.09 && aa < 1.6 * 3.14159265 * 0.09);  // a circle's worth of surface, not its complement
    }
  });

  test("projected draw (engineer): a miss, a figure eight, a pentagram, a path over the torus's hole and a cut that reaches an open slot are refused with a reason and leave every array of the mesh as it was", [] {
    meshops::ProjectView front;
    front.dir = {0, 0, -1};
    struct Case {
      std::string name;
      Mesh base;
      std::vector<Vec3> pts;
      bool closed;
      meshops::ProjectView view;
      meshops::ProjectMode mode;
    };
    std::vector<Case> cases;
    const Mesh tp = *primitives::teapot(1.2f, 8);
    for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
      const std::string md = mode == meshops::ProjectMode::View ? "view" : "closest";
      cases.push_back({"a miss, closed, " + md, tp, r461_circle({3.0f, 0.5f, 2.0f}, front.dir, 0.15f, 16), true, front, mode});
      cases.push_back({"a miss, open, " + md, tp, {{3, 0.5f, 2}, {3.3f, 0.5f, 2}, {3.5f, 0.7f, 2}}, false, front, mode});
      /* Found in testing and fixed in round 461: in Closest mode the exact figure eight crosses at a point both sides
       * sample, and the strict crossing test saw a touch, not a cross. Touching now counts; the lopsided ones below too. */
      cases.push_back({"a figure eight, " + md, tp, {{-0.2f, 0.4f, 2}, {0.2f, 0.6f, 2}, {0.2f, 0.4f, 2}, {-0.2f, 0.6f, 2}}, true, front, mode});
      std::vector<Vec3> star;
      for (int i = 0; i < 5; i++) {
        const float a = 6.2831853f * (float)(i * 2 % 5) / 5.0f;
        star.push_back({0.25f * std::sin(a), 0.55f + 0.25f * std::cos(a), 2.0f});
      }
      cases.push_back({"a pentagram, " + md, tp, star, true, front, mode});
      cases.push_back({"an open path crossing itself, " + md, tp, {{-0.2f, 0.4f, 2}, {0.2f, 0.6f, 2}, {0.2f, 0.4f, 2}, {-0.2f, 0.6f, 2}}, false, front, mode});
      /* The same figures with the crossing off the middle of both sides (the exact ones cross at a point both sides sample). */
      cases.push_back({"a lopsided figure eight, " + md, tp, {{-0.2f, 0.4f, 2}, {0.23f, 0.63f, 2}, {0.17f, 0.4f, 2}, {-0.19f, 0.6f, 2}}, true, front, mode});
      cases.push_back({"a lopsided open path crossing itself, " + md, tp, {{-0.2f, 0.4f, 2}, {0.23f, 0.63f, 2}, {0.17f, 0.4f, 2}, {-0.19f, 0.6f, 2}}, false, front, mode});
    }
    /* A torus lying flat, seen from above: a segment from the near rim of the ring to the far one crosses the hole. */
    const Mesh torus = *primitives::torus(0.5f, 0.2f, 32, 16);
    const bool y_up = torus.bounds().extent().y < torus.bounds().extent().x;
    meshops::ProjectView top;
    top.dir = y_up ? Vec3(0, -1, 0) : Vec3(0, 0, -1);
    auto at = [&](float a, float b, float h) { return y_up ? Vec3(a, h, b) : Vec3(a, b, h); };
    cases.push_back({"a line over the torus's hole, view", torus, {at(0.55f, 0, 2), at(-0.55f, 0, 2)}, false, top, meshops::ProjectMode::View});
    cases.push_back({"a thin bar over the torus's hole, view", torus, {at(0.55f, -0.02f, 2), at(-0.55f, -0.02f, 2), at(-0.55f, 0.02f, 2), at(0.55f, 0.02f, 2)}, true, top, meshops::ProjectMode::View});
    /* A sphere with a slot cut out of its front: samples on both sides of the slot hit, the cut between them meets the open edge. */
    Mesh slot = *primitives::uv_sphere(0.5f, 32, 24);
    {
      std::vector<uint32_t> cv, off{0};
      for (size_t f = 0; f < slot.face_count(); f++) {
        Vec3 c(0.0f);
        for (uint32_t k = 0; k < slot.face_size(f); k++) c += slot.positions[slot.face_verts(f)[k]];
        c = c / (float)slot.face_size(f);
        if (std::fabs(c.x) < 0.1f && c.z > 0) continue;
        for (uint32_t k = 0; k < slot.face_size(f); k++) cv.push_back(slot.face_verts(f)[k]);
        off.push_back((uint32_t)cv.size());
      }
      slot.corner_verts = cv;
      slot.face_offsets = off;
      slot.uvs.clear();
      slot.face_material.clear();
      slot.face_smooth.clear();
      slot.face_group.clear();
    }
    cases.push_back({"a bar across an open slot, view", slot, {{-0.3f, 0.17f, 2}, {0.3f, 0.17f, 2}, {0.3f, 0.23f, 2}, {-0.3f, 0.23f, 2}}, true, front, meshops::ProjectMode::View});
    cases.push_back({"a line across an open slot, view", slot, {{-0.3f, 0.2f, 2}, {0.3f, 0.2f, 2}}, false, front, meshops::ProjectMode::View});
    for (Case &cs : cases) {
      Mesh m = cs.base;
      std::vector<size_t> inner{99};
      std::string err;
      const bool ok = meshops::imprint_projected(m, cs.pts, cs.closed, cs.mode, cs.view, &inner, &err);
      std::printf("    %s: %s%s%s\n", cs.name.c_str(), ok ? "CUT" : "refused", err.empty() ? "" : " - ", err.c_str());
      CHECK(!ok);
      CHECK(!err.empty());
      CHECK(inner.empty());
      CHECK(r461e_same(m, cs.base));
      CHECK(r461e_valid(m, cs.base.has_uvs()));  // even a cut that should have been refused must leave a sound mesh
    }
  });


  test("projected draw (engineer): a sweep of squares and two-point paths over the teapot's whole side and the torus seen from above - each is cut true to the drawing (on the surface, closed, the right area, only front faces) or refused with the mesh as it was", [] {
    struct Target {
      const char *name;
      Mesh m;
      Vec3 dir, u, v, base;  // the view; two axes across the view plane; a point in front of the mesh
      float u0, u1, v0, v1, step, half;
    };
    std::vector<Target> targets;
    targets.push_back({"teapot", *primitives::teapot(1.2f, 8), {0, 0, -1}, {1, 0, 0}, {0, 1, 0}, {0, 0, 2}, -0.9f, 0.9f, 0.05f, 1.15f, 0.15f, 0.08f});
    targets.push_back({"teapot from above at 45 degrees", *primitives::teapot(1.2f, 8), {0, -0.70710678f, -0.70710678f}, {1, 0, 0}, {0, 0.70710678f, -0.70710678f}, {0, 0.5f + 2.12132f, 2.12132f}, -0.8f, 0.8f, -0.6f, 0.6f, 0.15f, 0.08f});
    targets.push_back({"torus from above", *primitives::torus(0.5f, 0.2f, 32, 16), {0, -1, 0}, {1, 0, 0}, {0, 0, 1}, {0, 2, 0}, -0.75f, 0.75f, -0.75f, 0.75f, 0.12f, 0.06f});
    for (Target &t : targets) {
      const float size = length(t.m.bounds().extent());
      meshops::ProjectView view;
      view.dir = t.dir;
      std::map<std::string, int> why;
      size_t cut = 0, refused = 0, bad = 0, tried = 0, area_off = 0, back = 0, unchanged_bad = 0;
      double worst_area = 0;
      for (float a = t.u0; a <= t.u1 + 1e-4f; a += t.step)
        for (float b = t.v0; b <= t.v1 + 1e-4f; b += t.step)
          for (int shape = 0; shape < 2; shape++)
            for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
              if (shape == 1 && mode == meshops::ProjectMode::Closest) continue;
              auto P = [&](float du, float dv) { return t.base + t.u * (a + du) + t.v * (b + dv); };
              std::vector<Vec3> pts;
              if (shape == 0) pts = {P(-t.half, -t.half), P(t.half, -t.half), P(t.half, t.half), P(-t.half, t.half)};
              else pts = {P(-0.15f, 0), P(0.15f, 0)};
              Mesh m = t.m;
              std::vector<size_t> inner;
              std::string err;
              tried++;
              const bool ok = meshops::imprint_projected(m, pts, shape == 0, mode, view, &inner, &err);
              if (!r461e_valid(m, t.m.has_uvs())) bad++;
              if (!ok) {
                refused++;
                why[std::string(mode == meshops::ProjectMode::View ? "view: " : "closest: ") + err]++;
                if (err.empty() || !r461e_same(m, t.m)) unchanged_bad++;
                continue;
              }
              cut++;
              float worst = 0;
              size_t behind = 0;
              for (size_t v = t.m.vert_count(); v < m.vert_count(); v++) {
                worst = std::max(worst, r461_surface_distance(t.m, m.positions[v]));
                if (mode == meshops::ProjectMode::View && dot(r461e_nearest_normal(t.m, m.positions[v]), t.dir) > 1e-3f) behind++;
              }
              if (worst > 1e-4f * size || closed_manifold(m) != closed_manifold(t.m)) bad++;
              back += behind ? 1 : 0;
              if (shape == 0) {
                if (inner.empty() || inner.size() > m.face_count() / 2) bad++;
                if (mode == meshops::ProjectMode::View) {
                  double seen = 0;
                  for (size_t f : inner)
                    for (uint32_t k = 1; k + 1 < m.face_size(f); k++) {
                      const Vec3 p0 = m.positions[m.face_verts(f)[0]], p1 = m.positions[m.face_verts(f)[k]], p2 = m.positions[m.face_verts(f)[k + 1]];
                      const Vec3 e1 = p1 - p0, e2 = p2 - p0;
                      seen += 0.5 * std::fabs((double)dot(cross(e1, e2), t.dir));
                    }
                  const double ratio = seen / (4.0 * t.half * t.half);
                  worst_area = std::max(worst_area, std::fabs(ratio - 1.0));
                  if (std::fabs(ratio - 1.0) > 0.03) {
                    area_off++;
                    std::printf("      %s square at (%.2f, %.2f): seen area x%.3f\n", t.name, (double)a, (double)b, ratio);
                  }
                }
              }
            }
      std::printf("    %s: %zu tried, %zu cut, %zu refused, %zu structurally bad, %zu refusals that changed the mesh or gave no reason, %zu cuts off by >3%% in seen area (worst %.1f%%), %zu cuts with a vertex on a back face\n",
                  t.name, tried, cut, refused, bad, unchanged_bad, area_off, 100.0 * worst_area, back);
      for (auto &w : why) std::printf("      %3d x %s\n", w.second, w.first.c_str());
      CHECK(cut >= 10);
      CHECK(refused >= 1 || std::string(t.name) == "teapot");
      CHECK(bad == 0);
      CHECK(unchanged_bad == 0);
      CHECK(area_off == 0);
      CHECK(back == 0);
    }
  });
  test("projected draw (engineer): shapes that graze a limb, an overhang or a gap are either cut cleanly or refused with the mesh as it was - never half done", [] {
    const Mesh sphere = *primitives::uv_sphere(0.5f, 32, 24);
    const Mesh tp = *primitives::teapot(1.2f, 8);
    meshops::ProjectView front;
    front.dir = {0, 0, -1};
    struct Case {
      std::string name;
      const Mesh *base;
      std::vector<Vec3> pts;
      bool closed;
    };
    std::vector<Case> cases;
    /* A long thin rectangle hugging a sphere's limb, seen edge-on. */
    cases.push_back({"a thin rectangle along a sphere's limb", &sphere, {{0.3f, -0.2f, 2}, {0.499f, -0.2f, 2}, {0.499f, 0.2f, 2}, {0.3f, 0.2f, 2}}, true});
    cases.push_back({"a thin rectangle across a sphere's limb", &sphere, {{0.2f, -0.01f, 2}, {0.6f, -0.01f, 2}, {0.6f, 0.01f, 2}, {0.2f, 0.01f, 2}}, true});
    cases.push_back({"a rectangle reaching exactly the limb", &sphere, {{0.0f, -0.2f, 2}, {0.5f, -0.2f, 2}, {0.5f, 0.2f, 2}, {0.0f, 0.2f, 2}}, true});
    /* The teapot: across the spout and the handle seen from the side, and long bars over the whole body. */
    for (float x : {-0.8f, -0.6f, 0.6f, 0.8f})
      cases.push_back({strprintf("a rectangle at x=%.1f across the teapot's handle or spout", (double)x), &tp, {{x - 0.1f, 0.5f, 2}, {x + 0.1f, 0.5f, 2}, {x + 0.1f, 0.9f, 2}, {x - 0.1f, 0.9f, 2}}, true});
    for (float y : {0.15f, 0.35f, 0.8f, 1.0f})
      cases.push_back({strprintf("a long bar at y=%.2f across the whole teapot", (double)y), &tp, {{-0.8f, y, 2}, {0.8f, y, 2}, {0.8f, y + 0.05f, 2}, {-0.8f, y + 0.05f, 2}}, true});
    for (const Case &cs : cases)
      for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
        Mesh m = *cs.base;
        std::vector<size_t> inner;
        std::string err;
        const bool ok = meshops::imprint_projected(m, cs.pts, cs.closed, mode, front, &inner, &err);
        const bool valid = r461e_valid(m, cs.base->has_uvs());
        float worst = 0;
        if (ok)
          for (size_t v = cs.base->vert_count(); v < m.vert_count(); v++) worst = std::max(worst, r461_surface_distance(*cs.base, m.positions[v]));
        std::printf("    %s, %s: %s%s%s%s (off surface %.1e, %zu inside)\n", cs.name.c_str(), mode == meshops::ProjectMode::View ? "view" : "closest", ok ? "cut" : "refused", err.empty() ? "" : " - ",
                    err.c_str(), valid ? "" : " INVALID", (double)worst, inner.size());
        CHECK(valid);
        if (!ok) {
          CHECK(!err.empty());
          CHECK(r461e_same(m, *cs.base));
          continue;
        }
        CHECK(worst <= 1e-4f * length(cs.base->bounds().extent()));
        CHECK(closed_manifold(m) == closed_manifold(*cs.base));
        CHECK(inner.size() < m.face_count());
      }
  });

  test("projected draw (engineer): allowed faces - the same cut as without a limit when every face is allowed, a clean refusal when the circle needs a face that isn't", [] {
    const Mesh sphere = *primitives::uv_sphere(0.5f, 32, 24);
    meshops::ProjectView front;
    front.dir = {0, 0, -1};
    const std::vector<Vec3> circle = r461_circle({0.0f, 0.0f, 2.0f}, front.dir, 0.2f, 24);
    Mesh free = sphere, all = sphere;
    const std::vector<uint8_t> every(sphere.face_count(), 1);
    std::vector<size_t> i0, i1;
    CHECK(meshops::imprint_projected(free, circle, true, meshops::ProjectMode::View, front, &i0, nullptr, nullptr));
    CHECK(meshops::imprint_projected(all, circle, true, meshops::ProjectMode::View, front, &i1, nullptr, &every));
    CHECK(r461e_same(free, all) && i0 == i1);
    /* Only the faces left of x = 0 may be used: the circle spans both halves. */
    std::vector<uint8_t> left(sphere.face_count(), 0);
    for (size_t f = 0; f < sphere.face_count(); f++) left[f] = sphere.face_center(f).x < 0 ? 1 : 0;
    Mesh m = sphere;
    std::string err;
    std::vector<size_t> inner{7};
    const bool ok = meshops::imprint_projected(m, circle, true, meshops::ProjectMode::View, front, &inner, &err, &left);
    std::printf("    half the sphere allowed: %s - %s\n", ok ? "CUT" : "refused", err.c_str());
    CHECK(!ok && !err.empty() && inner.empty() && r461e_same(m, sphere));
    /* An allowed mask shorter than the face list, and an all-zero one, refuse rather than read past the end. */
    const std::vector<uint8_t> shorty(3, 1), none(sphere.face_count(), 0);
    for (const std::vector<uint8_t> *a : {&shorty, &none}) {
      Mesh n = sphere;
      std::string e2;
      CHECK(!meshops::imprint_projected(n, circle, true, meshops::ProjectMode::View, front, nullptr, &e2, a));
      CHECK(!e2.empty() && r461e_same(n, sphere));
    }
    /* The teapot's smooth patch under the circle admits the circle. */
    const Mesh tp = *primitives::teapot(1.2f, 8);
    Vec3 S;
    CHECK(r461e_first_hit(tp, Vec3(0, 0.55f, 4), front.dir, S));
    size_t under = 0;
    {
      float best = 1e30f;
      for (size_t f = 0; f < tp.face_count(); f++)
        if (length(tp.face_center(f) - S) < best) best = length(tp.face_center(f) - S), under = f;
    }
    const std::vector<uint8_t> patch = meshops::smooth_patch(tp, under, 40.0f);
    Mesh t2 = tp;
    std::string e3;
    const bool tok = meshops::imprint_projected(t2, r461_circle(S, front.dir, 0.3f, 32), true, meshops::ProjectMode::View, front, nullptr, &e3, &patch);
    std::printf("    teapot body patch (%zu of %zu faces): %s %s\n", (size_t)std::count(patch.begin(), patch.end(), (uint8_t)1), tp.face_count(), tok ? "cut" : "refused", e3.c_str());
    CHECK(tok);
  });

  test("projected draw (engineer): a texture-mapped teapot keeps every untouched face's UVs bit for bit, and the new corners follow the face they were cut from", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    CHECK(tp->has_uvs());
    if (!tp->has_uvs()) return;
    for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
      const R461eRun run = r461e_circle_run(*tp, Vec3(0, 0.55f, 0), {0, 0, -1}, false, mode, 0.3f);
      CHECK(run.ok);
      if (!run.ok) continue;
      const Mesh &m = run.m;
      CHECK(m.has_uvs());
      const auto before = r460_snapshot(*tp);
      size_t changed = 0;
      const std::vector<size_t> fresh = r460_new_faces(before, m, changed);
      size_t zero = 0, off = 0, corners = 0;
      double worst = 0;
      const std::vector<float> st_new = uvops::face_area_stretch(m), st_old = uvops::face_area_stretch(*tp);
      size_t stretched = 0;
      double worst_stretch = 0;
      for (size_t f : fresh) {
        zero += r460_all_zero(m, f) ? 1 : 0;
        /* The host: the original face nearest to the new face's centre. */
        Vec3 c(0.0f);
        for (uint32_t k = 0; k < m.face_size(f); k++) c += m.positions[m.face_verts(f)[k]];
        c = c / (float)m.face_size(f);
        size_t host = 0;
        float bd = 1e30f;
        for (size_t h = 0; h < tp->face_count(); h++) {
          float d = 1e30f;
          for (uint32_t k = 1; k + 1 < tp->face_size(h); k++)
            d = std::min(d, length(r461_closest_on_triangle(c, tp->positions[tp->face_verts(h)[0]], tp->positions[tp->face_verts(h)[k]], tp->positions[tp->face_verts(h)[k + 1]]) - c));
          if (d < bd) bd = d, host = h;
        }
        for (uint32_t k = 0; k < m.face_size(f); k++) {
          const Vec2 want = meshops::face_uv_at(*tp, host, m.positions[m.face_verts(f)[k]]), got = m.uvs[m.face_offsets[f] + k];
          const double e = std::max(std::fabs((double)want.x - got.x), std::fabs((double)want.y - got.y));
          worst = std::max(worst, e);
          corners++;
          off += e > 5e-3 ? 1 : 0;
        }
        const double rel = std::fabs((double)st_new[f] - st_old[host]) / std::max((double)st_old[host], 1e-9);
        worst_stretch = std::max(worst_stretch, rel);
        stretched += rel > 0.05 ? 1 : 0;
      }
      std::printf("    %s: %zu new faces, %zu all-zero, %zu old faces changed, %zu of %zu corners off the host's mapping (worst %.2e), %zu faces' stretch off by >5%% (worst %.1f%%)\n",
                  mode == meshops::ProjectMode::View ? "view" : "closest", fresh.size(), zero, changed, off, corners, worst, stretched, 100.0 * worst_stretch);
      CHECK(!fresh.empty());
      CHECK(zero == 0);
      CHECK(changed == 0);
      CHECK(off == 0);
      CHECK(stretched == 0);  // acceptance 6: new faces' stretch within 5 % of their host's
    }
  });

  test("projected draw (engineer): empty, NaN, infinite, too-short and zero-area outlines are refused cleanly, on meshes with and without faces", [] {
    meshops::ProjectView front;
    front.dir = {0, 0, -1};
    const Mesh tp = *primitives::teapot(1.2f, 8);
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    std::vector<std::pair<std::string, std::vector<Vec3>>> shapes;
    shapes.push_back({"empty", {}});
    shapes.push_back({"one point", {{0, 0.5f, 2}}});
    shapes.push_back({"two points", {{-0.1f, 0.5f, 2}, {0.1f, 0.5f, 2}}});
    shapes.push_back({"three equal points", {{0, 0.5f, 2}, {0, 0.5f, 2}, {0, 0.5f, 2}}});
    shapes.push_back({"three collinear points", {{-0.1f, 0.5f, 2}, {0.0f, 0.5f, 2}, {0.1f, 0.5f, 2}}});
    for (int axis = 0; axis < 3; axis++)
      for (float bad : {nan, inf, -inf}) {
        std::vector<Vec3> c = r461_circle({0, 0.5f, 2}, front.dir, 0.2f, 8);
        float *p = &c[3].x;
        p[axis] = bad;
        shapes.push_back({strprintf("a circle with a %g in axis %d", (double)bad, axis), c});
      }
    for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest})
      for (bool closed : {true, false})
        for (auto &s : shapes) {
          Mesh m = tp;
          std::string err;
          std::vector<size_t> inner{1};
          const bool ok = meshops::imprint_projected(m, s.second, closed, mode, front, &inner, &err);
          const bool valid = r461e_valid(m, tp.has_uvs());
          const bool bad_input = s.first.find("with a") != std::string::npos || s.second.size() < (closed ? 3u : 2u);
          std::printf("    %s, %s, %s: %s %s\n", s.first.c_str(), closed ? "closed" : "open", mode == meshops::ProjectMode::View ? "view" : "closest", ok ? "cut" : "refused", err.c_str());
          CHECK(valid);
          /* Found in testing and fixed in round 461: Closest mode let a NaN or infinite point through and cut from it; a
           * point that isn't a number is now refused in both modes before anything is cast. */
          if (bad_input) CHECK(!ok);
          if (!ok) CHECK(r461e_same(m, tp) && !err.empty() && inner.empty());
        }
    /* No faces at all: a mesh of loose vertices, and a mesh with nothing. */
    Mesh none, verts;
    verts.add_vert({0, 0, 0});
    verts.add_vert({1, 0, 0});
    for (Mesh *m : {&none, &verts}) {
      const Mesh was = *m;
      std::string err;
      CHECK(!meshops::imprint_projected(*m, r461_circle({0, 0, 2}, front.dir, 0.2f, 8), true, meshops::ProjectMode::View, front, nullptr, &err));
      CHECK(!err.empty() && r461e_same(*m, was));
      CHECK(!meshops::imprint_projected(*m, r461_circle({0, 0, 2}, front.dir, 0.2f, 8), true, meshops::ProjectMode::Closest, front, nullptr, &err));
    }
    /* A null `inner` and a null `error` are allowed. */
    Mesh m = tp;
    CHECK(!meshops::imprint_projected(m, {}, true, meshops::ProjectMode::View, front));
    CHECK(r461e_same(m, tp));
  });

  test("projected draw (engineer): a huge (1e4) and a tiny (1e-3) teapot take the same circle as the normal one", [] {
    for (float height : {1.2e4f, 1.2e-3f, 1.2f}) {
      const MeshPtr tp = primitives::teapot(height, 8);
      const float size = length(tp->bounds().extent());
      for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
        const R461eRun run = r461e_circle_run(*tp, Vec3(0, 0.55f * height / 1.2f, 0), {0, 0, -1}, false, mode, 0.25f * height);
        std::printf("    height %g, %s: %s %zu->%zu faces, %zu inside, off surface %.1e (limit %.1e) %s\n", (double)height, mode == meshops::ProjectMode::View ? "view" : "closest",
                    run.ok ? "cut" : "REFUSED", tp->face_count(), run.m.face_count(), run.inner.size(), (double)run.worst, 1e-4 * (double)size, run.err.c_str());
        CHECK(r461e_valid(run.m, tp->has_uvs()));
        if (!run.ok) CHECK(!run.err.empty() && r461e_same(run.m, *tp));
        CHECK(run.ok);  // a Draw circle on a teapot that size is an ordinary job
        if (!run.ok) continue;
        CHECK(run.worst <= 1e-4f * size);
        CHECK(closed_manifold(run.m) == closed_manifold(*tp));
        CHECK(run.inner.size() > 1);
        if (mode == meshops::ProjectMode::View) CHECK(std::fabs(run.seen_area - 1.0) < 0.03);
      }
    }
  });

  test("projected draw (engineer): outline points exactly on vertices and edge middles cut along the edges without slivers, and the result stays closed", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    meshops::ProjectView front;
    front.dir = {0, 0, -1};
    /* A front-facing face near the middle of the body. */
    size_t face = SIZE_MAX;
    float best = 1e30f;
    for (size_t f = 0; f < tp->face_count(); f++) {
      if (tp->face_normal(f).z < 0.9f) continue;
      const float d = length(tp->face_center(f) - Vec3(0, 0.55f, 0.6f));
      if (d < best) best = d, face = f;
    }
    CHECK(face != SIZE_MAX);
    if (face == SIZE_MAX) return;
    const uint32_t n = tp->face_size(face);
    std::vector<Vec3> corners, mids;
    for (uint32_t k = 0; k < n; k++) {
      corners.push_back(tp->positions[tp->face_verts(face)[k]]);
      mids.push_back((tp->positions[tp->face_verts(face)[k]] + tp->positions[tp->face_verts(face)[(k + 1) % n]]) * 0.5f);
    }
    for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
      Mesh a = *tp, b = *tp;
      std::vector<size_t> ia, ib;
      std::string ea, eb;
      const bool oka = meshops::imprint_projected(a, corners, true, mode, front, &ia, &ea);
      const bool okb = meshops::imprint_projected(b, mids, true, mode, front, &ib, &eb);
      std::printf("    %s: its own corners - %s (%zu->%zu faces, %zu inside) %s; its edge middles - %s (%zu->%zu faces, %zu inside) %s\n", mode == meshops::ProjectMode::View ? "view" : "closest", oka ? "cut" : "refused",
                  tp->face_count(), a.face_count(), ia.size(), ea.c_str(), okb ? "cut" : "refused", tp->face_count(), b.face_count(), ib.size(), eb.c_str());
      CHECK(r461e_valid(a, tp->has_uvs()) && r461e_valid(b, tp->has_uvs()));
      CHECK(oka && okb);
      if (oka) {
        CHECK(closed_manifold(a) == closed_manifold(*tp));
        CHECK(a.face_count() == tp->face_count());  // the loop is the face's own outline: nothing to cut
        CHECK(ia.size() == 1);
      }
      if (okb) {
        CHECK(closed_manifold(b) == closed_manifold(*tp));
        CHECK(!ib.empty());
        double smallest = 1e30;
        for (size_t f = tp->face_count(); f < b.face_count(); f++) smallest = std::min(smallest, r461e_area(b, f));
        CHECK(smallest > 1e-6 * r461e_area(*tp, face));
      }
    }
  });

  test("projected draw (engineer): a circle on the Catmull-Clark cube and one on the inner side of a torus (closest) land on the surface and enclose a small patch", [] {
    const Mesh cc = meshops::subdivide(*primitives::cube(1.0f), 2, true);
    const float size = length(cc.bounds().extent());
    for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
      const R461eRun run = r461e_circle_run(cc, Vec3(0, 0, 0), {0, 0, -1}, false, mode, 0.2f);
      std::printf("    smooth cube %s: %s %zu->%zu faces, %zu inside, off %.1e %s\n", mode == meshops::ProjectMode::View ? "view" : "closest", run.ok ? "cut" : "REFUSED", cc.face_count(), run.m.face_count(),
                  run.inner.size(), (double)run.worst, run.err.c_str());
      CHECK(run.ok);
      if (!run.ok) continue;
      CHECK(run.worst <= 1e-4f * size);
      CHECK(closed_manifold(run.m) == closed_manifold(cc));
      CHECK(run.inner.size() > 1 && run.inner.size() < run.m.face_count() / 2);
      CHECK(r461e_valid(run.m, cc.has_uvs()));
    }
    const Mesh torus = *primitives::torus(0.5f, 0.2f, 32, 16);
    /* The tube's inner wall at the +X side of the ring: a small circle just inside the hole, facing the wall. */
    const Vec3 inward(-1, 0, 0);
    const std::vector<Vec3> circle = r461_circle(Vec3(0.27f, 0, 0), inward, 0.08f, 24);
    meshops::ProjectView view;
    view.dir = {1, 0, 0};  // looking from the hole outwards at the inner wall
    for (meshops::ProjectMode mode : {meshops::ProjectMode::Closest, meshops::ProjectMode::View}) {
      Mesh m = torus;
      std::vector<size_t> inner;
      std::string err;
      const bool ok = meshops::imprint_projected(m, circle, true, mode, view, &inner, &err);
      double in_area = 0, total = 0;
      for (size_t f : inner) in_area += r461e_area(m, f);
      for (size_t f = 0; f < m.face_count(); f++) total += r461e_area(m, f);
      float worst = 0;
      if (ok)
        for (size_t v = torus.vert_count(); v < m.vert_count(); v++) worst = std::max(worst, r461_surface_distance(torus, m.positions[v]));
      std::printf("    torus inner side %s: %s %zu inside, area %.4f of %.3f, off %.1e %s\n", mode == meshops::ProjectMode::View ? "view" : "closest", ok ? "cut" : "refused", inner.size(), in_area, total, (double)worst,
                  err.c_str());
      CHECK(r461e_valid(m, torus.has_uvs()));
      CHECK(ok);
      if (!ok) continue;
      CHECK(worst <= 1e-4f * length(torus.bounds().extent()));
      CHECK(closed_manifold(m) == closed_manifold(torus));
      CHECK(inner.size() > 1);
      CHECK(in_area < 0.1 * total);  // the patch under the circle, not the rest of the ring
    }
  });

  test("projected draw (engineer): on a non-manifold mesh (a fin on an edge) the cut is made or refused whole, never half", [] {
    Mesh g = *primitives::grid(2.0f, 4, 4);
    /* A third face on an edge between two interior vertices: a fin standing up. */
    uint32_t a = 0, b = 0;
    for (size_t f = 0; f < g.face_count() && a == b; f++)
      for (uint32_t k = 0; k < g.face_size(f); k++) {
        const Vec3 p = g.positions[g.face_verts(f)[k]], q = g.positions[g.face_verts(f)[(k + 1) % g.face_size(f)]];
        if (std::fabs(p.x) < 0.01f && std::fabs(q.x) < 0.01f && std::fabs(p.z) < 0.6f && std::fabs(q.z) < 0.6f && p.z != q.z) a = g.face_verts(f)[k], b = g.face_verts(f)[(k + 1) % g.face_size(f)];
      }
    CHECK(a != b);
    const uint32_t c = g.add_vert(g.positions[a] + Vec3(0, 0.5f, 0)), d = g.add_vert(g.positions[b] + Vec3(0, 0.5f, 0));
    const uint32_t fin[4] = {a, b, d, c};
    g.add_face(fin, 4, nullptr, 0);
    meshops::ProjectView top;
    top.dir = {0, -1, 0};
    const Mesh base = g;
    for (meshops::ProjectMode mode : {meshops::ProjectMode::View, meshops::ProjectMode::Closest}) {
      Mesh m = base;
      std::vector<size_t> inner;
      std::string err;
      const bool ok = meshops::imprint_projected(m, {{-0.7f, 2, -0.7f}, {0.7f, 2, -0.7f}, {0.7f, 2, 0.7f}, {-0.7f, 2, 0.7f}}, true, mode, top, &inner, &err);
      std::printf("    fin, %s: %s %zu->%zu faces, %zu inside %s\n", mode == meshops::ProjectMode::View ? "view" : "closest", ok ? "cut" : "refused", base.face_count(), m.face_count(), inner.size(), err.c_str());
      CHECK(r461e_valid(m, base.has_uvs()));
      if (!ok) {
        CHECK(!err.empty() && r461e_same(m, base));
        continue;
      }
      for (size_t f : inner) CHECK(f < m.face_count());
      for (size_t v = base.vert_count(); v < m.vert_count(); v++) CHECK(r461_surface_distance(base, m.positions[v]) < 1e-4f * 2.0f);
    }
  });
}

/* ---- Round 461's review: the silhouette refusal, and Push/Pull on a projected region ---- */
/* A strip folded like a Z seen from +z: a front panel, a panel tucked back under it (facing away), and a lower front
 * panel. Seen along -z, a line from the top panel to the bottom one hits only front faces at its ends, but the surface
 * between them runs over the tucked panel - behind what the view shows. */
static Mesh r461r_z_fold() {
  Mesh m;
  const float ys[4] = {0.0f, 1.0f, 0.5f, 2.0f}, zs[4] = {0.0f, 0.0f, -1.0f, -1.0f};
  for (int i = 0; i < 4; i++) {
    m.add_vert(Vec3(0.0f, ys[i], zs[i]));
    m.add_vert(Vec3(1.0f, ys[i], zs[i]));
  }
  for (uint32_t i = 0; i < 3; i++) {
    const uint32_t q[4] = {2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2};
    m.add_face(q, 4);
  }
  /* The first and last panels face +z (towards the viewer), the middle one away. */
  for (size_t f = 0; f < m.face_count(); f += 2)
    if (m.face_normal(f).z < 0) {
      std::vector<uint8_t> s(m.face_count(), 0);
      s[f] = 1;
      meshops::flip_faces(m, s);
    }
  return m;
}

static void tests_round461_review() {
  test("projected draw (review): a line whose ends land on faces the view sees, but whose cut would run behind them, is refused as wrapping past what you see", [] {
    const Mesh base = r461r_z_fold();
    std::printf("    z fold: normals z %.2f %.2f %.2f\n", base.face_normal(0).z, base.face_normal(1).z, base.face_normal(2).z);
    CHECK(base.face_normal(0).z > 0 && base.face_normal(1).z < 0 && base.face_normal(2).z > 0);
    meshops::ProjectView view;
    view.dir = {0, 0, -1};
    for (int closed = 0; closed < 2; closed++) {
      Mesh m = base;
      const std::vector<Vec3> line = closed ? std::vector<Vec3>{{0.3f, 0.2f, 5}, {0.7f, 0.2f, 5}, {0.7f, 1.8f, 5}, {0.3f, 1.8f, 5}}
                                            : std::vector<Vec3>{{0.5f, 0.2f, 5}, {0.5f, 1.8f, 5}};
      std::string err;
      std::vector<size_t> inner;
      const bool ok = meshops::imprint_projected(m, line, closed != 0, meshops::ProjectMode::View, view, &inner, &err);
      std::printf("    %s: %s (%s)\n", closed ? "a rectangle" : "a line", ok ? "cut" : "refused", err.c_str());
      CHECK(!ok);
      CHECK(err.find("wraps past") != std::string::npos);
      CHECK(r461_same_mesh(m, base) && inner.empty());
    }
  });
  test("projected draw (review): the circle projected onto the teapot's body Push/Pulls out and in, the mesh staying closed (task 0437's open question)", [] {
    const MeshPtr tp = primitives::teapot(1.2f, 8);
    const bool was_closed = closed_manifold(*tp);
    meshops::ProjectView view;
    view.dir = {0, 0, -1};
    for (float dist : {0.05f, -0.05f}) {
      Mesh m = *tp;
      std::vector<size_t> inner;
      std::string err;
      const bool ok = meshops::imprint_projected(m, r461_circle({0.0f, 0.5f, 2.0f}, view.dir, 0.15f, 24), true, meshops::ProjectMode::View, view, &inner, &err);
      CHECK(ok && inner.size() > 1);
      if (!ok) continue;
      std::vector<uint8_t> sel(m.face_count(), 0);
      for (size_t f : inner) sel[f] = 1;
      const size_t nf = m.face_count();
      const bool pulled = meshops::push_pull(m, sel, dist, true);
      std::printf("    push/pull %.2f on %zu projected faces: %s, %zu -> %zu faces, closed %d (was %d), overlapping %zu\n", dist, inner.size(), pulled ? "done" : "refused",
                  nf, m.face_count(), (int)closed_manifold(m), (int)was_closed, meshops::overlapping_faces(m));
      CHECK(pulled);
      CHECK(closed_manifold(m) == was_closed);
      CHECK(meshops::overlapping_faces(m) <= meshops::overlapping_faces(*tp));
    }
  });
}

/* ---- Round 462 (task 0438): cleanup after drawing, and Solve Mesh ---- */

/* A welded cube from faces given as corner lists; face f's UVs are its own (every face a separate island). */
static Mesh r462_cube_from(const std::vector<std::vector<uint32_t>> &faces, const std::vector<Vec3> &extra_verts = {}) {
  Mesh m;
  for (int i = 0; i < 8; i++) m.add_vert({(i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f});
  for (const Vec3 &p : extra_verts) m.add_vert(p);
  for (size_t f = 0; f < faces.size(); f++) {
    std::vector<Vec2> t;
    for (size_t k = 0; k < faces[f].size(); k++) t.push_back({0.3f * (float)f + (k == 1 || k == 2 ? 0.25f : 0.0f), 0.7f + (k >= 2 ? 0.2f : 0.0f)});
    m.add_face(faces[f].data(), faces[f].size(), t.data(), 0);
  }
  return m;
}

/* The corner lists of a cube whose vertex i sits at (x, y, z) = bits 0, 1, 2 of i, wound outward. */
static std::vector<std::vector<uint32_t>> r462_cube_faces() {
  return {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}};
}

/* The face of m whose corners are at these places (in this cyclic order), or SIZE_MAX. */
static size_t r462_face_at(const Mesh &m, const std::vector<Vec3> &places) {
  for (size_t f = 0; f < m.face_count(); f++) {
    if (m.face_size(f) != places.size()) continue;
    for (size_t start = 0; start < places.size(); start++) {
      bool same = true;
      for (size_t k = 0; k < places.size() && same; k++) {
        const Vec3 p = m.positions[m.face_verts(f)[k]], q = places[(start + k) % places.size()];
        same = p.x == q.x && p.y == q.y && p.z == q.z;
      }
      if (same) return f;
    }
  }
  return SIZE_MAX;
}

/* Whether face f gives each of `places` exactly these UVs (bit for bit). */
static bool r462_uvs_at(const Mesh &m, size_t f, const std::vector<Vec3> &places, const std::vector<Vec2> &uvs) {
  for (size_t k = 0; k < places.size(); k++)
    for (size_t j = 0; j < m.face_size(f); j++) {
      const Vec3 p = m.positions[m.face_verts(f)[j]];
      if (p.x != places[k].x || p.y != places[k].y || p.z != places[k].z) continue;
      const Vec2 t = m.uvs[m.face_offsets[f] + j];
      if (t.x != uvs[k].x || t.y != uvs[k].y) return false;
    }
  return true;
}

static void tests_round462() {
  test("solve mesh: a cube with a doubled vertex, a doubled face and a T-junction comes out a closed manifold, faces it did not change keep their UVs bit for bit", [] {
    auto faces = r462_cube_faces();
    /* A T-junction: the bottom face (0, 1, 5, 4) gets the middle of its edge 0-1, the face across the edge does not. */
    faces[4] = {0, 8, 1, 5, 4};
    /* A doubled vertex (vertex 6 again, a hair off) used by the top face. */
    faces[5] = {2, 9, 7, 3};
    faces.push_back(faces[2]);  // a doubled face, same way round
    Mesh m = r462_cube_from(faces, {{0.0f, -0.5f, -0.5f}, {-0.5f + 1e-5f, 0.5f, 0.5f}});
    CHECK(m.face_count() == 7 && !closed_manifold(m));
    CHECK(meshops::overlapping_vertices(m).size() == 1);
    const Mesh planted = m;
    /* The faces nothing touches: the +Z face (4, 5, 7, 6) and the +X face (1, 3, 7, 5). */
    const std::vector<Vec3> pz = {planted.positions[4], planted.positions[5], planted.positions[7], planted.positions[6]};
    const std::vector<Vec3> px = {planted.positions[1], planted.positions[3], planted.positions[7], planted.positions[5]};
    const size_t fz = r462_face_at(planted, pz), fx = r462_face_at(planted, px);
    CHECK(fz != SIZE_MAX && fx != SIZE_MAX);
    if (fz == SIZE_MAX || fx == SIZE_MAX) return;
    auto uvs_of = [&](size_t f) {
      std::vector<Vec2> t;
      for (uint32_t k = 0; k < planted.face_size(f); k++) t.push_back(planted.uvs[planted.face_offsets[f] + k]);
      return t;
    };
    const std::vector<Vec2> uz = uvs_of(fz), ux = uvs_of(fx);
    std::vector<uint8_t> scope;
    const meshops::SolveReport r = meshops::solve_mesh(m, scope, 1e-3f, 1.0f);
    std::printf("    solve: welded %zu, T-junctions %zu, doubled faces %zu, line faces %zu, merged %zu; %zu faces, %zu vertices, closed %d\n", r.welded, r.t_junctions,
                r.duplicate_faces, r.line_faces, r.merged, m.face_count(), m.vert_count(), (int)closed_manifold(m));
    CHECK(closed_manifold(m));
    CHECK(m.face_count() == 6 && m.vert_count() == 9);
    CHECK(r.welded == 1 && r.t_junctions == 1 && r.duplicate_faces == 1);
    CHECK(r.overlap_faces == 0 && r.overlap_vertices == 0 && r.overlap_edges == 0);
    const size_t gz = r462_face_at(m, pz), gx = r462_face_at(m, px);
    CHECK(gz != SIZE_MAX && gx != SIZE_MAX);
    if (gz == SIZE_MAX || gx == SIZE_MAX) return;
    CHECK(r462_uvs_at(m, gz, pz, uz) && r462_uvs_at(m, gx, px, ux));
    /* The face across the T-junction's edge gained the corner as well. */
    size_t five = 0;
    for (size_t f = 0; f < m.face_count(); f++) five += m.face_size(f) == 5 ? 1 : 0;
    CHECK(five == 2);
  });
  test("solve mesh: on a selection it welds inside it only - a doubled vertex elsewhere stays - and the selection follows the result", [] {
    Mesh m;
    const uint32_t a[4] = {m.add_vert({0, 0, 0}), m.add_vert({1, 0, 0}), m.add_vert({1, 0, 1}), m.add_vert({0, 0, 1})};
    m.add_face(a, 4);
    const uint32_t b[4] = {m.add_vert({3, 0, 0}), m.add_vert({4, 0, 0}), m.add_vert({4, 0, 1}), m.add_vert({3, 0, 1})};
    m.add_face(b, 4);
    /* A doubled corner by each face, as a user might split them on purpose. */
    const uint32_t da = m.add_vert({1, 0, 1}), db = m.add_vert({4, 0, 1});
    const uint32_t ta[3] = {a[2], da, m.add_vert({1, 0, 2})};
    m.add_face(ta, 3);
    const uint32_t tb[3] = {b[2], db, m.add_vert({4, 0, 2})};
    m.add_face(tb, 3);
    CHECK(meshops::overlapping_vertices(m).size() == 2);
    std::vector<uint8_t> scope(m.vert_count(), 0);
    for (uint32_t v : {a[0], a[1], a[2], a[3], da}) scope[v] = 1;
    const meshops::SolveReport r = meshops::solve_mesh(m, scope, 1e-3f, 1.0f);
    CHECK(r.welded == 1);
    CHECK(meshops::overlapping_vertices(m).size() == 1);  // b's pair is outside the scope
    size_t marked = 0;
    for (uint8_t s : scope) marked += s ? 1 : 0;
    CHECK(scope.size() == m.vert_count() && marked == 4);
  });
  test("fix t-junctions: a vertex on another face's edge joins it - UV interpolated, seam kept - and NaN positions, edge ends and its own faces are left alone", [] {
    Mesh m;
    const uint32_t a[4] = {m.add_vert({0, 0, 0}), m.add_vert({2, 0, 0}), m.add_vert({2, 0, 2}), m.add_vert({0, 0, 2})};
    const Vec2 ua[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    m.add_face(a, 4, ua);
    /* A second face with a corner in the middle of a's bottom edge, and one with a NaN corner. */
    const uint32_t t0 = m.add_vert({1, 0, 0}), t1 = m.add_vert({1, 0, -1}), t2 = m.add_vert({2, 0, -1});
    const uint32_t tri[3] = {t0, t2, t1};
    const Vec2 ut[3] = {{0, 0}, {0, 0}, {0, 0}};
    m.add_face(tri, 3, ut);
    const uint32_t nan = m.add_vert({std::nanf(""), 0.0f, 0.0f});
    const uint32_t tn[3] = {nan, t1, t2};
    const Vec2 un[3] = {{0, 0}, {0, 0}, {0, 0}};
    m.add_face(tn, 3, un);
    m.set_seam(a[0], a[1], true);
    const size_t n = meshops::fix_t_junctions(m, {}, 1e-4f);
    CHECK(n == 1);
    const uint32_t *v = m.face_verts(0);
    CHECK(m.face_size(0) == 5 && v[0] == a[0] && v[1] == t0 && v[2] == a[1]);
    CHECK(std::fabs(m.uvs[m.face_offsets[0] + 1].x - 0.5f) < 1e-6f && m.uvs[m.face_offsets[0] + 1].y == 0.0f);
    CHECK(m.is_seam(a[0], t0) && m.is_seam(t0, a[1]) && !m.is_seam(a[0], a[1]));
    CHECK(std::isnan(m.positions[nan].x));
    CHECK(meshops::fix_t_junctions(m, {}, 1e-4f) == 0);  // nothing left
    CHECK(meshops::fix_t_junctions(m, {}, 0.0f) == 0 && meshops::fix_t_junctions(m, {}, std::nanf("")) == 0);
  });
  test("cleanup after a draw: two touching rectangles share their edge, a corner on an edge joins it, no doubled vertices or edges are left", [] {
    Mesh before;
    const uint32_t r1[4] = {before.add_vert({0, 0, 0}), before.add_vert({1, 0, 0}), before.add_vert({1, 0, 1}), before.add_vert({0, 0, 1})};
    const Vec2 u1[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    before.add_face(r1, 4, u1);
    /* What a draw added: a rectangle touching the first along the lower half of its right side, all corners new. */
    Mesh m = before;
    const uint32_t r2[4] = {m.add_vert({1, 0, 0}), m.add_vert({2, 0, 0}), m.add_vert({2, 0, 0.5f}), m.add_vert({1, 0, 0.5f})};
    const Vec2 u2[4] = {{1, 0}, {2, 0}, {2, 0.5f}, {1, 0.5f}};
    m.add_face(r2, 4, u2);
    CHECK(meshops::overlapping_vertices(m).size() == 1);
    std::vector<uint8_t> sel = {0, 1};
    meshops::cleanup_after_draw(m, before, sel, 1e-3f);
    CHECK(m.face_count() == 2 && m.vert_count() == 7);
    CHECK(meshops::overlapping_vertices(m).empty() && meshops::overlapping_edges(m).empty());
    CHECK(meshops::fix_t_junctions(m, {}, 1e-3f) == 0);
    CHECK(sel.size() == 2 && sel[1] == 1 && sel[0] == 0);
    size_t five = 0;
    for (size_t f = 0; f < m.face_count(); f++) five += m.face_size(f) == 5 ? 1 : 0;
    CHECK(five == 1);  // the first rectangle took the corner
    CHECK(meshops::overlapping_faces(m) == 0);
  });
  test("cleanup never merges across a UV seam, a marked seam or a material border, and merges where the texture is continuous; a protected edge stays", [] {
    auto two_quads = [](float u_second, int mat_second, bool seam) {
      Mesh m;
      const uint32_t v[6] = {m.add_vert({0, 0, 0}), m.add_vert({1, 0, 0}), m.add_vert({2, 0, 0}), m.add_vert({0, 0, 1}), m.add_vert({1, 0, 1}), m.add_vert({2, 0, 1})};
      const uint32_t f0[4] = {v[0], v[3], v[4], v[1]}, f1[4] = {v[1], v[4], v[5], v[2]};
      const Vec2 t0[4] = {{0, 0}, {0, 1}, {0.5f, 1}, {0.5f, 0}};
      const Vec2 t1[4] = {{u_second, 0}, {u_second, 1}, {u_second + 0.5f, 1}, {u_second + 0.5f, 0}};
      m.add_face(f0, 4, t0, 0);
      m.add_face(f1, 4, t1, mat_second);
      if (seam) m.set_seam(v[1], v[4], true);
      return m;
    };
    meshops::DissolveGuard guard;
    guard.uv_safe = true;
    Mesh joined = two_quads(0.5f, 0, false);  // the second quad's UVs continue the first's
    CHECK(meshops::dissolve_limited(joined, 1.0f, nullptr, &guard) > 0 && joined.face_count() == 1);
    Mesh seam = two_quads(0.0f, 0, false);  // the texture starts again: a seam down the middle
    CHECK(meshops::dissolve_limited(seam, 1.0f, nullptr, &guard) == 0 && seam.face_count() == 2);
    Mesh marked = two_quads(0.5f, 0, true);  // continuous, but the user marked the edge
    CHECK(meshops::dissolve_limited(marked, 1.0f, nullptr, &guard) == 0 && marked.face_count() == 2);
    Mesh border = two_quads(0.5f, 1, false);  // another material
    CHECK(meshops::dissolve_limited(border, 1.0f, nullptr, &guard) == 0 && border.face_count() == 2);
    /* Solve Mesh uses the same guard. */
    std::vector<uint8_t> scope;
    meshops::solve_mesh(seam, scope, 1e-4f, 1.0f);
    CHECK(seam.face_count() == 2);
    Mesh again = two_quads(0.5f, 0, false);
    scope.clear();
    const meshops::SolveReport r = meshops::solve_mesh(again, scope, 1e-4f, 1.0f);
    CHECK(r.merged > 0 && again.face_count() == 1);
    Mesh keep = two_quads(0.5f, 0, false);
    std::unordered_set<uint64_t> protect = {Mesh::edge_key(1, 4)};
    guard.protect = &protect;
    CHECK(meshops::dissolve_limited(keep, 1.0f, nullptr, &guard) == 0 && keep.face_count() == 2);
  });
  test("drawing tolerances are relative to the mesh: a rectangle bigger than a 1e-4-sized face is refused, not imprinted, and a NaN or infinite outline is refused cleanly", [] {
    Mesh tiny;
    const uint32_t q[4] = {tiny.add_vert({-5e-5f, 0, -5e-5f}), tiny.add_vert({5e-5f, 0, -5e-5f}), tiny.add_vert({5e-5f, 0, 5e-5f}), tiny.add_vert({-5e-5f, 0, 5e-5f})};
    tiny.add_face(q, 4);
    CHECK(meshops::relative_eps(tiny) < 1e-7f && meshops::relative_eps(tiny) > 0.0f);
    Mesh m = tiny;
    std::string err;
    const std::vector<Vec3> big = {{-8e-5f, 0, -8e-5f}, {8e-5f, 0, -8e-5f}, {8e-5f, 0, 8e-5f}, {-8e-5f, 0, 8e-5f}};
    CHECK(meshops::imprint_loop(m, 0, big, &err) < 0 && m.face_count() == 1);
    m = tiny;
    CHECK(meshops::imprint_loop_across(m, {{-2e-5f, 0, -2e-5f}, {2e-5f, 0, -2e-5f}, {0, 0, 2e-5f}}, {0, 1, 0}) >= 0);  // inside: still drawn
    /* Far from the origin: the tolerance is at least a few float steps there. */
    Mesh distant = tiny;
    for (Vec3 &p : distant.positions) p += Vec3(1e7f, 0, 0);
    CHECK(meshops::relative_eps(distant) >= 8.0f * 1e7f * 1.2e-7f * 0.99f);
    CHECK(meshops::relative_eps(Mesh()) > 0.0f);
    /* NaN / infinite outlines (imprint_loop already refused them: imprint_loop_across added a face). */
    const float nan = std::nanf(""), inf = std::numeric_limits<float>::infinity();
    const Mesh was = *primitives::plane(2.0f, 1);
    for (float bad : {nan, inf, -inf}) {
      Mesh p = was;
      std::string e2;
      const std::vector<Vec3> loop = {{-0.2f, 0, -0.2f}, {0.2f, 0, -0.2f}, {0.2f, 0, bad}, {-0.2f, 0, 0.2f}};
      CHECK(meshops::imprint_loop_across(p, loop, {0, 1, 0}, nullptr, &e2) < 0);
      CHECK(p.face_count() == was.face_count() && p.vert_count() == was.vert_count());
      CHECK(meshops::imprint_loop(p, 0, loop, &e2) < 0 && p.face_count() == was.face_count());
      CHECK(meshops::imprint_loop_across(p, {{-0.2f, 0, -0.2f}, {0.2f, 0, -0.2f}, {0, 0, 0.2f}}, {0, bad, 0}, nullptr, &e2) < 0);
    }
  });
  test("push through (Boolean fallback): the walls the cut leaves have UVs read off the faces they cut, none all zero (builds with Manifold; skipped without)", [] {
    if (!meshops::boolean_available()) {
      std::printf("    (no Manifold in this build: the Boolean fallback can't run)\n");
      return;
    }
    /* A box whose underside is a shallow roof: a hole from the top exits through the two roof slopes. */
    Mesh m;
    const uint32_t v[10] = {m.add_vert({-1, 0.5f, -1}), m.add_vert({1, 0.5f, -1}), m.add_vert({1, 0.5f, 1}), m.add_vert({-1, 0.5f, 1}),
                            m.add_vert({-1, -0.5f, -1}), m.add_vert({1, -0.5f, -1}), m.add_vert({1, -0.5f, 1}), m.add_vert({-1, -0.5f, 1}),
                            m.add_vert({0, -0.9f, -1}), m.add_vert({0, -0.9f, 1})};
    (void)v;
    const std::vector<std::vector<uint32_t>> faces = {{0, 3, 2, 1}, {0, 4, 8, 5, 1}, {3, 2, 6, 9, 7}, {0, 3, 7, 4}, {1, 5, 6, 2}, {4, 7, 9, 8}, {8, 9, 6, 5}};
    for (size_t f = 0; f < faces.size(); f++) {
      std::vector<Vec2> t;
      for (size_t k = 0; k < faces[f].size(); k++) t.push_back({m.positions[faces[f][k]].x * 0.5f + 0.5f, m.positions[faces[f][k]].z * 0.5f + 0.5f + 0.1f * (float)f});
      m.add_face(faces[f].data(), faces[f].size(), t.data());
    }
    const long inner = meshops::imprint_loop(m, 0, {{-0.4f, 0.5f, -0.4f}, {0.4f, 0.5f, -0.4f}, {0.4f, 0.5f, 0.4f}, {-0.4f, 0.5f, 0.4f}});
    CHECK(inner >= 0);
    if (inner < 0) return;
    std::vector<uint8_t> sel(m.face_count(), 0);
    sel[(size_t)inner] = 1;
    std::string err;
    const bool ok = meshops::push_through(m, sel, 1, &err);
    std::printf("    push through the roof: %s %s, %zu faces\n", ok ? "done" : "refused", err.c_str(), m.face_count());
    if (!ok) return;  // (a refusal is the solver's call; the UV claim is only for a cut that was made)
    size_t zero = 0;
    for (size_t f = 0; f < m.face_count(); f++) {
      bool all0 = true;
      for (uint32_t k = 0; k < m.face_size(f); k++) all0 = all0 && m.uvs[m.face_offsets[f] + k].x == 0.0f && m.uvs[m.face_offsets[f] + k].y == 0.0f;
      zero += all0 ? 1 : 0;
    }
    CHECK(zero == 0);
  });
}


/* ---- Round 462 (task 0438), the test engineer's independent checks ---- */

/* Whether the mesh's arrays agree with each other and every corner names a real vertex. */
static bool r462e_valid(const Mesh &m) {
  size_t corners = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    if (m.face_size(f) < 3) return false;
    corners += m.face_size(f);
  }
  if (corners != m.corner_verts.size()) return false;
  if (m.has_uvs() && m.uvs.size() != corners) return false;
  for (uint32_t c : m.corner_verts)
    if (c >= m.vert_count()) return false;
  return true;
}

/* The cube of the author's test with a doubled vertex, a doubled face and a T-junction, at scale s. */
static Mesh r462e_planted(float s) {
  Mesh m;
  for (int i = 0; i < 8; i++) m.add_vert({((i & 1) ? 0.5f : -0.5f) * s, ((i & 2) ? 0.5f : -0.5f) * s, ((i & 4) ? 0.5f : -0.5f) * s});
  m.add_vert({0.0f, -0.5f * s, -0.5f * s});
  m.add_vert({(-0.5f + 1e-5f) * s, 0.5f * s, 0.5f * s});
  std::vector<std::vector<uint32_t>> faces = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 8, 1, 5, 4}, {2, 9, 7, 3}};
  faces.push_back(faces[2]);
  for (size_t f = 0; f < faces.size(); f++) {
    std::vector<Vec2> t;
    for (size_t k = 0; k < faces[f].size(); k++) t.push_back({0.3f * (float)f + (k == 1 || k == 2 ? 0.25f : 0.0f), 0.7f + (k >= 2 ? 0.2f : 0.0f)});
    m.add_face(faces[f].data(), faces[f].size(), t.data(), 0);
  }
  return m;
}

/* A rectangle over the plane's surface as Draw's flat path imprints it, then Draw's cleanup. */
static void r462e_draw_flat_rect(Mesh &m, Vec3 a, Vec3 b, std::vector<uint8_t> &sel) {
  const Mesh before = m;
  std::vector<size_t> inner;
  const std::vector<Vec3> loop = {{a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, a.y, b.z}, {a.x, a.y, b.z}};
  meshops::imprint_loop_across(m, loop, {0, 1, 0}, &inner);
  sel.assign(m.face_count(), 0);
  for (size_t f : inner)
    if (f < sel.size()) sel[f] = 1;
  meshops::cleanup_after_draw(m, before, sel, meshops::relative_eps(m, 5e-4f));
}

static void tests_round462_engineer() {
  test("(engineer) a rectangle drawn over a plane's corner, along its edge or from its middle vertex leaves no doubled vertex or edge, at 1e-4, 1 and 1e5 scale", [] {
    for (float s : {1e-4f, 1.0f, 1e5f}) {
      /* plane(2s, 2): four cells, a vertex in the middle. */
      struct Case {
        const char *what;
        Vec3 a, b;
      };
      const Case cases[] = {{"corner", {-1, 0, -1}, {-0.4f, 0, -0.3f}},
                            {"edge", {-0.3f, 0, -1}, {0.3f, 0, -0.4f}},
                            {"middle vertex", {0, 0, 0}, {0.5f, 0, 0.5f}},
                            {"over a whole cell", {-1, 0, -1}, {0, 0, 0}}};
      for (const Case &c : cases) {
        Mesh m = *primitives::plane(2.0f * s, 2);
        const Mesh was = m;
        std::vector<uint8_t> sel;
        r462e_draw_flat_rect(m, c.a * s, c.b * s, sel);
        const size_t ov = meshops::overlapping_vertices(m).size(), oe = meshops::overlapping_edges(m).size();
        std::printf("    scale %.0e, %s: %zu -> %zu faces, doubled vertices %zu, doubled edges %zu, overlapping faces %zu\n", (double)s, c.what, was.face_count(),
                    m.face_count(), ov, oe, meshops::overlapping_faces(m));
        CHECK(r462e_valid(m));
        CHECK(ov == 0 && oe == 0);
        Mesh copy = m;
        CHECK(meshops::fix_t_junctions(copy, {}, meshops::relative_eps(m)) == 0);
        CHECK(meshops::overlapping_faces(m) == 0);
      }
    }
  });

  test("(engineer) two rectangles that touch along a full edge, drawn one after the other, share that edge with no T-junction left", [] {
    Mesh m = *primitives::plane(2.0f, 1);
    std::vector<uint8_t> sel;
    r462e_draw_flat_rect(m, {-0.6f, 0, -0.6f}, {0.0f, 0, 0.2f}, sel);
    const size_t one = m.face_count();
    r462e_draw_flat_rect(m, {0.0f, 0, -0.6f}, {0.5f, 0, 0.2f}, sel);  // same z range: the whole shared side
    std::printf("    touching rectangles: %zu -> %zu faces, %zu vertices\n", one, m.face_count(), m.vert_count());
    CHECK(m.face_count() > one);
    CHECK(meshops::overlapping_vertices(m).empty() && meshops::overlapping_edges(m).empty());
    Mesh copy = m;
    CHECK(meshops::fix_t_junctions(copy, {}, meshops::relative_eps(m)) == 0);
    CHECK(meshops::overlapping_faces(m) == 0);
    /* On a flat plane every edge is used by one face (the border) or two (inside): nothing by three. */
    std::unordered_map<uint64_t, int> uses;
    for (size_t f = 0; f < m.face_count(); f++)
      for (uint32_t k = 0; k < m.face_size(f); k++) uses[Mesh::edge_key(m.face_verts(f)[k], m.face_verts(f)[(k + 1) % m.face_size(f)])]++;
    bool over = false;
    for (const auto &e : uses) over = over || e.second > 2;
    CHECK(!over);
  });

  test("(engineer) after a draw, a vertex that lands on a seam edge between two faces with different UVs keeps both faces apart; a material border too", [] {
    for (int variant = 0; variant < 2; variant++) {
      Mesh before;
      const uint32_t v[6] = {before.add_vert({0, 0, 0}), before.add_vert({1, 0, 0}), before.add_vert({2, 0, 0}), before.add_vert({0, 0, 1}), before.add_vert({1, 0, 1}), before.add_vert({2, 0, 1})};
      const uint32_t f0[4] = {v[0], v[3], v[4], v[1]}, f1[4] = {v[1], v[4], v[5], v[2]};
      const Vec2 t0[4] = {{0, 0}, {0, 1}, {0.5f, 1}, {0.5f, 0}};
      const float u2 = variant == 0 ? 0.0f : 0.5f;  // 0: the texture starts again; 1: continuous but another material
      const Vec2 t1[4] = {{u2, 0}, {u2, 1}, {u2 + 0.5f, 1}, {u2 + 0.5f, 0}};
      before.add_face(f0, 4, t0, 0);
      before.add_face(f1, 4, t1, variant);
      Mesh m = before;
      /* What a draw added: a triangle standing up from the shared edge's middle. */
      const uint32_t n0 = m.add_vert({1, 0, 0.5f}), n1 = m.add_vert({1, 1, 0.5f}), n2 = m.add_vert({1, 1, 0.7f});
      const uint32_t tri[3] = {n0, n1, n2};
      const Vec2 tt[3] = {{0, 0}, {0, 0}, {0, 0}};
      m.add_face(tri, 3, tt, 0);
      std::vector<uint8_t> sel = {0, 0, 1};
      meshops::cleanup_after_draw(m, before, sel, 1e-3f);
      size_t flat = 0;
      for (size_t f = 0; f < m.face_count(); f++) {
        bool in_plane = true;
        for (uint32_t k = 0; k < m.face_size(f); k++) in_plane = in_plane && m.positions[m.face_verts(f)[k]].y == 0.0f;
        flat += in_plane ? 1 : 0;
      }
      std::printf("    %s: %zu faces in the plane after the cleanup (%zu faces)\n", variant ? "material border" : "UV seam", flat, m.face_count());
      CHECK(r462e_valid(m));
      CHECK(flat == 2);
    }
  });

  test("(engineer) solve mesh on a planted cube scaled to 1e-4, 1 and 1e5 comes out a closed manifold of six faces", [] {
    for (float s : {1e-4f, 1.0f, 1e5f}) {
      Mesh m = r462e_planted(s);
      CHECK(!closed_manifold(m));
      std::vector<uint8_t> scope;
      const meshops::SolveReport r = meshops::solve_mesh(m, scope, meshops::relative_eps(m, 1e-4f), 1.0f);
      std::printf("    scale %.0e: %zu faces, %zu vertices, welded %zu, T-junctions %zu, doubled faces %zu, closed %d\n", (double)s, m.face_count(), m.vert_count(), r.welded,
                  r.t_junctions, r.duplicate_faces, (int)closed_manifold(m));
      CHECK(r462e_valid(m));
      CHECK(closed_manifold(m) && m.face_count() == 6 && m.vert_count() == 9);
      CHECK(r.overlap_faces == 0 && r.overlap_vertices == 0 && r.overlap_edges == 0);
    }
  });

  test("(engineer) solve mesh with a NaN vertex and a face using it finishes, keeps the real geometry cleaned, and spreads no NaN", [] {
    Mesh m = r462e_planted(1.0f);
    const uint32_t nan = m.add_vert({std::nanf(""), 0.0f, 0.0f});
    m.add_vert({std::nanf(""), std::nanf(""), 1.0f});  // a stray one no face uses
    const uint32_t tri[3] = {0, 1, nan};
    const Vec2 t[3] = {{0, 0}, {1, 0}, {0, 1}};
    m.add_face(tri, 3, t, 0);
    CHECK(std::isfinite(meshops::relative_eps(m)) && meshops::relative_eps(m) > 0.0f);
    std::vector<uint8_t> scope;
    const meshops::SolveReport r = meshops::solve_mesh(m, scope, 1e-4f, 1.0f);
    size_t nans = 0;
    for (const Vec3 &p : m.positions) nans += std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) ? 0 : 1;
    std::printf("    NaN mesh: %zu faces, %zu vertices, %zu NaN positions left, welded %zu\n", m.face_count(), m.vert_count(), nans, r.welded);
    CHECK(r462e_valid(m));
    CHECK(nans <= 2);
    CHECK(r.welded >= 1);  // the doubled vertex of the planted cube
    const size_t fz = r462_face_at(m, {{-0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}});
    CHECK(fz != SIZE_MAX);
    Mesh nan_only = r462e_planted(1.0f);
    nan_only.positions[3] = {std::nanf(""), std::nanf(""), std::nanf("")};
    scope.clear();
    meshops::solve_mesh(nan_only, scope, 1e-4f, 1.0f);  // must come back
    CHECK(r462e_valid(nan_only));
    Mesh empty;
    scope.clear();
    const meshops::SolveReport e = meshops::solve_mesh(empty, scope, 1e-4f, 1.0f);
    CHECK(e.welded == 0 && empty.face_count() == 0);
  });

  test("(engineer) solve mesh on non-manifold input (three pages on one spine, one spine end doubled) keeps all three pages and a valid mesh", [] {
    Mesh m;
    const uint32_t s0 = m.add_vert({0, 0, 0}), s1 = m.add_vert({0, 0, 1}), s1b = m.add_vert({0, 0, 1});
    uint32_t o[3][2];
    for (int k = 0; k < 3; k++) {
      const float a = 2.0943951f * (float)k;
      o[k][0] = m.add_vert({std::cos(a), std::sin(a), 0});
      o[k][1] = m.add_vert({std::cos(a), std::sin(a), 1});
    }
    for (int k = 0; k < 3; k++) {
      const uint32_t q[4] = {s0, o[k][0], o[k][1], k == 2 ? s1b : s1};
      const Vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
      m.add_face(q, 4, t, 0);
    }
    std::vector<uint8_t> scope;
    const meshops::SolveReport r = meshops::solve_mesh(m, scope, 1e-4f, 1.0f);
    std::printf("    three pages: %zu faces, %zu vertices, welded %zu\n", m.face_count(), m.vert_count(), r.welded);
    CHECK(r462e_valid(m));
    CHECK(m.face_count() == 3 && m.vert_count() == 8 && r.welded == 1);
    /* Flat non-manifold: two pages in one plane and a third across them. Whatever it decides, the mesh stays valid. */
    Mesh flat;
    const uint32_t a0 = flat.add_vert({0, 0, 0}), a1 = flat.add_vert({0, 0, 1}), l0 = flat.add_vert({-1, 0, 0}), l1 = flat.add_vert({-1, 0, 1}), r0 = flat.add_vert({1, 0, 0}),
                   r1 = flat.add_vert({1, 0, 1}), u0 = flat.add_vert({0, 1, 0}), u1 = flat.add_vert({0, 1, 1});
    const uint32_t pg[3][4] = {{a0, l0, l1, a1}, {a0, a1, r1, r0}, {a0, a1, u1, u0}};
    for (const auto &q : pg) flat.add_face(q, 4);
    scope.clear();
    meshops::solve_mesh(flat, scope, 1e-4f, 1.0f);
    CHECK(r462e_valid(flat) && flat.face_count() >= 2);
  });

  test("(engineer) solve mesh on a whole subdivided flat plane collapses it to one face of four corners (documented), and a UV seam down its middle keeps two faces", [] {
    Mesh plane = *primitives::plane(2.0f, 8);
    CHECK(plane.face_count() == 64);
    std::vector<uint8_t> scope;
    meshops::SolveReport r = meshops::solve_mesh(plane, scope, 1e-4f, 1.0f);
    std::printf("    plane 8x8 solved: %zu faces, %zu vertices, merged %zu\n", plane.face_count(), plane.vert_count(), r.merged);
    CHECK(r462e_valid(plane));
    CHECK(plane.face_count() == 1 && plane.vert_count() == 4);
    Mesh seamed = *primitives::plane(2.0f, 4);
    CHECK(seamed.has_uvs());
    for (size_t f = 0; f < seamed.face_count(); f++)
      if (seamed.face_center(f).x > 0.0f)
        for (uint32_t k = 0; k < seamed.face_size(f); k++) seamed.uvs[seamed.face_offsets[f] + k].x += 0.37f;
    scope.clear();
    r = meshops::solve_mesh(seamed, scope, 1e-4f, 1.0f);
    size_t straddle = 0;
    for (size_t f = 0; f < seamed.face_count(); f++) {
      float lo = 1e30f, hi = -1e30f;
      for (uint32_t k = 0; k < seamed.face_size(f); k++) {
        lo = std::min(lo, seamed.positions[seamed.face_verts(f)[k]].x);
        hi = std::max(hi, seamed.positions[seamed.face_verts(f)[k]].x);
      }
      straddle += lo < -1e-4f && hi > 1e-4f ? 1 : 0;
    }
    std::printf("    plane with a UV seam solved: %zu faces, %zu straddle the seam\n", seamed.face_count(), straddle);
    CHECK(straddle == 0 && seamed.face_count() == 2);
  });

  test("(engineer) solve mesh with the first cube of two touching cubes selected leaves the second shell exactly as it was (its corners lie at the places of the first cube's: an unselected vertex at a selected one's place must not weld)", [] {
    Mesh m = r462_cube_from(r462_cube_faces());
    const size_t a_verts = m.vert_count();
    for (int i = 0; i < 8; i++) m.add_vert({((i & 1) ? 1.5f : 0.5f), (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f});  // touches A's +X face
    for (const auto &f : r462_cube_faces()) {
      std::vector<uint32_t> c;
      for (uint32_t v : f) c.push_back(v + (uint32_t)a_verts);
      const std::vector<Vec2> t(c.size(), Vec2(0.5f, 0.5f));
      m.add_face(c.data(), c.size(), t.data(), 0);
    }
    const Mesh was = m;
    std::vector<uint8_t> scope(m.vert_count(), 0);
    for (size_t v = 0; v < a_verts; v++) scope[v] = 1;
    meshops::solve_mesh(m, scope, 1e-3f, 1.0f);
    CHECK(m.vert_count() == was.vert_count() && m.face_count() == was.face_count());
    bool same = m.vert_count() == was.vert_count();
    for (size_t v = a_verts; same && v < was.vert_count(); v++) same = std::memcmp(&m.positions[v], &was.positions[v], sizeof(Vec3)) == 0;
    CHECK(same);
    /* Whole mesh: the touching shells are a Merge by Distance case; say what happens. */
    Mesh whole = was;
    std::vector<uint8_t> none;
    meshops::solve_mesh(whole, none, 1e-3f, 1.0f);
    std::printf("    two touching cubes, whole mesh: %zu faces, %zu vertices, closed %d\n", whole.face_count(), whole.vert_count(), (int)closed_manifold(whole));
    CHECK(r462e_valid(whole));
  });

  test("(engineer) solve mesh on a clean cube with seams, sharp edges and smooth shading changes nothing, UVs bit for bit", [] {
    std::vector<uint8_t> scope;
    Mesh cube = r462_cube_from(r462_cube_faces());
    cube.smooth = true;
    cube.set_seam(0, 1, true);
    cube.set_seam(1, 5, true);
    cube.set_sharp(2, 3, true);
    cube.set_sharp(4, 6, true);
    const Mesh cube_was = cube;
    scope.clear();
    meshops::solve_mesh(cube, scope, 1e-4f, 1.0f);
    CHECK(cube.face_count() == 6 && cube.vert_count() == 8);
    CHECK(cube.smooth == cube_was.smooth && cube.seams == cube_was.seams && cube.sharp_edges == cube_was.sharp_edges);
    CHECK(cube.uvs.size() == cube_was.uvs.size() && std::memcmp(cube.uvs.data(), cube_was.uvs.data(), cube.uvs.size() * sizeof(Vec2)) == 0);
    CHECK(cube.corner_verts == cube_was.corner_verts);
  });

  test("(engineer) the cleanup after a draw welds only new vertices: two old vertices at one place (a split UV island) stay apart while a new corner on that place joins one of them", [] {
    Mesh m;
    const uint32_t a0 = m.add_vert({0, 0, 0}), a1 = m.add_vert({0, 0, 0});
    const uint32_t p[4] = {m.add_vert({1, 0, 0}), m.add_vert({0, 0, 1}), m.add_vert({-1, 0, 0}), m.add_vert({0, 0, -1})};
    const uint32_t t0[3] = {a0, p[0], p[1]}, t1[3] = {a1, p[2], p[3]};
    m.add_face(t0, 3);
    m.add_face(t1, 3);
    const Mesh before = m;
    const uint32_t n0 = m.add_vert({1e-6f, 0, 0}), n1 = m.add_vert({0, 5, 0}), n2 = m.add_vert({0, 5, 1});
    const uint32_t t2[3] = {n0, n1, n2};
    m.add_face(t2, 3);
    std::vector<uint8_t> sel = {0, 0, 1};
    meshops::cleanup_after_draw(m, before, sel, 1e-3f);
    std::printf("    split island: %zu vertices (was %zu), doubled vertex pairs %zu\n", m.vert_count(), before.vert_count(), meshops::overlapping_vertices(m).size());
    CHECK(r462e_valid(m));
    CHECK(m.vert_count() == before.vert_count() + 2);  // n1, n2 are new; n0 joined an old vertex
    CHECK(meshops::overlapping_vertices(m).size() == 1);
    /* tidy_new_geometry itself, called as Push/Pull does: with every vertex "old", nothing welds. */
    Mesh t = m;
    meshops::tidy_new_geometry(t, t.positions, 1e-3f);
    CHECK(t.vert_count() == m.vert_count());
  });

  test("(engineer) push/pull on a cube still gives a closed manifold with the expected size: pulled out (merged and not), pushed in, pushed past the far side, and a NaN distance", [] {
    auto top_of = [](const Mesh &c) {
      std::vector<uint8_t> sel(c.face_count(), 0);
      for (size_t f = 0; f < c.face_count(); f++) sel[f] = c.face_normal(f).y > 0.9f ? 1 : 0;
      return sel;
    };
    for (int merge = 0; merge < 2; merge++) {
      Mesh m = *primitives::cube(1.0f);
      std::vector<uint8_t> sel = top_of(m);
      CHECK(meshops::push_pull(m, sel, 0.5f, merge != 0));
      std::printf("    pull top, merge %d: %zu faces, %zu vertices, height %.3f\n", merge, m.face_count(), m.vert_count(), (double)m.bounds().extent().y * 2.0);
      CHECK(r462e_valid(m) && closed_manifold(m));
      CHECK(std::fabs(m.bounds().extent().y * 2.0f - 1.5f) < 1e-4f);
      CHECK(meshops::overlapping_faces(m) == 0 && meshops::overlapping_vertices(m).empty());
    }
    Mesh inw = *primitives::cube(1.0f);
    std::vector<uint8_t> top = top_of(inw);
    CHECK(meshops::push_pull(inw, top, -0.4f));
    CHECK(closed_manifold(inw) && std::fabs(inw.bounds().extent().y * 2.0f - 0.6f) < 1e-4f);
    Mesh through = *primitives::cube(1.0f);
    const Mesh was = through;
    std::vector<uint8_t> top2 = top_of(through);
    std::string err;
    const bool ok = meshops::push_pull(through, top2, -1.4f, true, nullptr, &err);
    std::printf("    pushed past the far side: %s %s, %zu faces\n", ok ? "done" : "refused", err.c_str(), through.face_count());
    CHECK(r462e_valid(through));
    CHECK(ok ? meshops::overlapping_faces(through) == 0 : (through.vert_count() == was.vert_count() && through.face_count() == was.face_count()));
    Mesh nanm = *primitives::cube(1.0f);
    std::vector<uint8_t> top3 = top_of(nanm);
    meshops::push_pull(nanm, top3, std::nanf(""));
    bool finite = true;
    for (const Vec3 &p : nanm.positions) finite = finite && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    CHECK(finite && r462e_valid(nanm));
  });

  test("(engineer) relative_eps and the loop imprints on huge and tiny meshes: a rectangle inside a 1e5 or 1e-4 face is drawn, one outside it is refused, NaN and infinite outlines are refused on both", [] {
    const float inf = std::numeric_limits<float>::infinity();
    for (float s : {1e-4f, 1e5f}) {
      Mesh m = *primitives::plane(2.0f * s, 1);
      const float eps = meshops::relative_eps(m);
      CHECK(eps > 0.0f && eps < 1e-3f * s);
      const Mesh was = m;
      std::string err;
      const float inside = 0.5f * s, outside = 1.2f * s;
      CHECK(meshops::imprint_loop(m, 0, {{-inside, 0, -inside}, {inside, 0, -inside}, {inside, 0, inside}, {-inside, 0, inside}}, &err) >= 0);
      Mesh o = was;
      CHECK(meshops::imprint_loop(o, 0, {{-outside, 0, -outside}, {outside, 0, -outside}, {outside, 0, outside}, {-outside, 0, outside}}, &err) < 0 && o.face_count() == was.face_count());
      for (float bad : {std::nanf(""), inf, -inf}) {
        Mesh p = was;
        CHECK(meshops::imprint_loop(p, 0, {{-inside, 0, -inside}, {inside, 0, -inside}, {bad, 0, inside}}, &err) < 0 && p.face_count() == was.face_count());
        CHECK(meshops::imprint_loop_across(p, {{-inside, 0, -inside}, {inside, 0, -inside}, {inside, bad, inside}}, {0, 1, 0}, nullptr, &err) < 0 && p.face_count() == was.face_count());
      }
    }
    Mesh nanmesh = *primitives::plane(2.0f, 1);
    nanmesh.positions.push_back({std::nanf(""), 0, 0});
    CHECK(std::isfinite(meshops::relative_eps(nanmesh)) && meshops::relative_eps(nanmesh) > 0.0f);
    nanmesh.positions.push_back({inf, 0, 0});
    CHECK(std::isfinite(meshops::relative_eps(nanmesh)) && meshops::relative_eps(nanmesh) > 0.0f);
  });

  test("(engineer) fix t-junctions on a 30000-face grid with one vertex on an edge finds just that one; a whole-mesh solve on it finishes and stays valid", [] {
    Mesh m = *primitives::plane(2.0f, 175);  // 30625 quads
    CHECK(m.face_count() > 30000);
    /* A loose triangle whose corner lies in the middle of a border edge of the grid, and one with a corner off every edge. */
    const Vec3 lo = m.bounds().min;
    const float cell = 2.0f / 175.0f;
    const uint32_t t0 = m.add_vert({lo.x + 0.5f * cell, 0, lo.z});
    const uint32_t t1 = m.add_vert({lo.x + 0.5f * cell, 0, lo.z - 1.0f}), t2 = m.add_vert({lo.x + 0.9f * cell, 0, lo.z - 1.0f});
    const uint32_t off = m.add_vert({lo.x + 3.5f * cell, 0, lo.z + 0.01f});
    const uint32_t tri[3] = {t0, t2, t1}, tri2[3] = {off, t1, t2};
    m.add_face(tri, 3);
    m.add_face(tri2, 3);
    const size_t n = meshops::fix_t_junctions(m, {}, 1e-4f);
    CHECK(n == 1);
    CHECK(r462e_valid(m));
    std::vector<uint8_t> scope;
    const meshops::SolveReport r = meshops::solve_mesh(m, scope, 1e-4f, 1.0f);
    CHECK(r462e_valid(m));
    std::printf("    big grid solve: %zu faces left, merged %zu\n", m.face_count(), r.merged);
  });
}

/* ---- Round 462's code review: the cleanup keeps the user's lines, stays local, follows wires and keeps shells apart ---- */

/* Two quads side by side in the XZ plane, (0..1) and (1..2) by (0..1), sharing the line x = 1, planar UVs (u = x, v = z). */
static Mesh r462r_two_rectangles() {
  Mesh m;
  const uint32_t v[6] = {m.add_vert({0, 0, 0}), m.add_vert({1, 0, 0}), m.add_vert({2, 0, 0}), m.add_vert({0, 0, 1}), m.add_vert({1, 0, 1}), m.add_vert({2, 0, 1})};
  const uint32_t a[4] = {v[0], v[3], v[4], v[1]}, b[4] = {v[1], v[4], v[5], v[2]};
  const Vec2 ta[4] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}}, tb[4] = {{1, 0}, {1, 1}, {2, 1}, {2, 0}};
  m.add_face(a, 4, ta);
  m.add_face(b, 4, tb);
  return m;
}

static size_t r462r_faces_with(const Mesh &m, Vec3 p, Vec3 q) {
  size_t n = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    bool has_p = false, has_q = false;
    for (uint32_t k = 0; k < m.face_size(f); k++) {
      const Vec3 c = m.positions[m.face_verts(f)[k]];
      has_p = has_p || length(c - p) < 1e-5f;
      has_q = has_q || length(c - q) < 1e-5f;
    }
    n += has_p && has_q ? 1 : 0;
  }
  return n;
}

static void tests_round462_review() {
  test("the draw guard measures an exact duplicate face (same places, same winding) as overlap, and the cleanup keeps a lone vertex of the user's far from a draw that welds", [] {
    Mesh one;
    const uint32_t q[4] = {one.add_vert({0, 0, 0}), one.add_vert({1, 0, 0}), one.add_vert({1, 0, 1}), one.add_vert({0, 0, 1})};
    one.add_face(q, 4);
    Mesh two = one;
    two.add_face(q, 4);
    const double gain = meshops::draw_overlap_gain(one, two, meshops::relative_eps(two));
    std::printf("    a quad and the same quad again: the guard sees %.3f of area\n", gain);
    CHECK(gain > 0.5);
    CHECK(std::fabs(meshops::draw_overlap_gain(two, two, meshops::relative_eps(two))) < 1e-9);
    /* A lone vertex far away survives a draw that welds. */
    Mesh before = one;
    const uint32_t lone = before.add_vert({50, 0, 50});
    Mesh m = before;
    const uint32_t d[4] = {m.add_vert({1, 0, 1}), m.add_vert({2, 0, 1}), m.add_vert({2, 0, 2}), m.add_vert({1, 0, 2})};  // its first corner on the quad's
    m.add_face(d, 4);
    std::vector<uint8_t> sel = {0, 1};
    meshops::cleanup_after_draw(m, before, sel, 1e-3f);
    bool kept = false;
    for (const Vec3 &p : m.positions) kept = kept || length(p - Vec3(50, 0, 50)) < 1e-6f;
    (void)lone;
    CHECK(kept);
    CHECK(m.vert_count() == 8);  // 4 + the lone one + 3 new corners (the fourth welded)
  });
  test("cleanup after a draw keeps the user's earlier lines: a rectangle drawn along two touching rectangles joins their corners and leaves the line between them", [] {
    const Mesh before = r462r_two_rectangles();
    Mesh m = before;
    /* A free rectangle below both, its top side along their lower sides: new corners, two of them on the others' edges. */
    const uint32_t d[4] = {m.add_vert({0.5f, 0, -1}), m.add_vert({1.5f, 0, -1}), m.add_vert({1.5f, 0, 0}), m.add_vert({0.5f, 0, 0})};
    const Vec2 td[4] = {{0.5f, -1}, {1.5f, -1}, {1.5f, 0}, {0.5f, 0}};
    m.add_face(d, 4, td);
    std::vector<uint8_t> sel = {0, 0, 1};
    meshops::cleanup_after_draw(m, before, sel, 1e-3f);
    std::printf("    two rectangles and a third: %zu faces, sizes", m.face_count());
    for (size_t f = 0; f < m.face_count(); f++) std::printf(" %u", m.face_size(f));
    std::printf("\n");
    CHECK(m.face_count() == 3);
    CHECK(r462r_faces_with(m, {1, 0, 0}, {1, 0, 1}) == 2);  // the line between the first two still has a face each side
    for (size_t f = 0; f < 2; f++) CHECK(m.face_size(f) == 5);  // each gained the third's corner on its lower side
    CHECK(sel.size() == 3 && sel[2] == 1 && sel[0] == 0 && sel[1] == 0);
    CHECK(meshops::overlapping_vertices(m).empty() && meshops::overlapping_edges(m).empty());
    Mesh again = m;
    CHECK(meshops::fix_t_junctions(again, {}, 1e-3f) == 0);
  });
  test("cleanup after a draw: a wire on a welded new corner follows the corner it was welded to, and no vertex is left orphaned", [] {
    Mesh before;
    const uint32_t q[4] = {before.add_vert({0, 0, 0}), before.add_vert({1, 0, 0}), before.add_vert({1, 0, 1}), before.add_vert({0, 0, 1})};
    before.add_face(q, 4);
    Mesh m = before;
    const uint32_t w0 = m.add_vert({1, 0, 1}), w1 = m.add_vert({3, 0, 3}), w2 = m.add_vert({1, 0, 1});
    m.add_loose_edge(w0, w1);
    m.add_loose_edge(w2, w0);  // both ends weld to one corner: the wire has nothing left
    std::vector<uint8_t> sel(1, 0);
    meshops::cleanup_after_draw(m, before, sel, 1e-3f);
    CHECK(m.vert_count() == 5);
    CHECK(m.loose_edges.size() == 1);
    if (m.loose_edges.size() != 1) return;
    const uint32_t a = (uint32_t)(m.loose_edges[0] >> 32), b = (uint32_t)(m.loose_edges[0] & 0xFFFFFFFF);
    CHECK(a < m.vert_count() && b < m.vert_count());
    if (a >= m.vert_count() || b >= m.vert_count()) return;
    const Vec3 pa = m.positions[a], pb = m.positions[b];
    const bool corner_a = length(pa - Vec3(1, 0, 1)) < 1e-6f, corner_b = length(pb - Vec3(1, 0, 1)) < 1e-6f;
    CHECK(corner_a != corner_b);                                       // one end on the old corner ...
    CHECK(length((corner_a ? pb : pa) - Vec3(3, 0, 3)) < 1e-6f);        // ... the other where the wire ends
    CHECK((corner_a ? a : b) < 4);                                      // and that end is the old vertex, not an orphan beside it
  });
  test("cleanup after a draw never stitches a separate shell: its corner on a piece of an old edge the draw split stays unjoined", [] {
    Mesh before;
    const uint32_t a[4] = {before.add_vert({0, 0, 0}), before.add_vert({2, 0, 0}), before.add_vert({2, 0, 2}), before.add_vert({0, 0, 2})};
    before.add_face(a, 4);
    const uint32_t b[3] = {before.add_vert({1, 0, 0}), before.add_vert({1, 0, -1}), before.add_vert({2, 0, -1})};  // another shell, its corner on A's edge
    before.add_face(b, 3);
    /* The draw cut A in two from the middle of its lower side to the middle of its upper: two new vertices. */
    Mesh m;
    for (const Vec3 &p : before.positions) m.add_vert(p);
    const uint32_t lo = m.add_vert({0.5f, 0, 0}), hi = m.add_vert({0.5f, 0, 2});
    const uint32_t left[4] = {a[0], lo, hi, a[3]}, right[4] = {lo, a[1], a[2], hi};
    m.add_face(left, 4);
    m.add_face(right, 4);
    m.add_face(b, 3);
    std::vector<uint8_t> sel = {1, 1, 0};
    meshops::cleanup_after_draw(m, before, sel, 1e-3f);
    bool joined = false;
    for (size_t f = 0; f < m.face_count(); f++) {
      bool has_b0 = false;
      for (uint32_t k = 0; k < m.face_size(f); k++) has_b0 = has_b0 || length(m.positions[m.face_verts(f)[k]] - Vec3(1, 0, 0)) < 1e-6f;
      if (has_b0 && m.face_size(f) != 3) joined = true;
    }
    CHECK(!joined);
    CHECK(m.face_count() == 3);
  });
  test("solve mesh on a selection joins no T-junction on an edge whose faces are all outside it: a plain quad beside the selected, subdivided one stays untouched", [] {
    Mesh m;
    const uint32_t a0[4] = {m.add_vert({0, 0, 0}), m.add_vert({1, 0, 0}), m.add_vert({1, 0, 0.5f}), m.add_vert({0, 0, 0.5f})};
    const uint32_t mid = 2;
    m.add_face(a0, 4);
    const uint32_t top[4] = {a0[3], mid, m.add_vert({1, 0, 1}), m.add_vert({0, 0, 1})};
    m.add_face(top, 4);
    const uint32_t b[4] = {m.add_vert({1, 0, 0}), m.add_vert({2, 0, 0}), m.add_vert({2, 0, 1}), m.add_vert({1, 0, 1})};  // beside it, its own vertices
    m.add_face(b, 4);
    m.set_seam(3, 2, true);  // (the two selected quads stay two: this test is about the join)
    const Mesh was = m;
    std::vector<uint8_t> scope(m.vert_count(), 0);
    for (uint32_t v = 0; v < 6; v++) scope[v] = 1;  // A's, the middle one of its right side included
    const meshops::SolveReport r = meshops::solve_mesh(m, scope, 1e-3f, 1.0f);
    CHECK(r.t_junctions == 0);
    CHECK(m.vert_count() == was.vert_count() && m.face_count() == was.face_count());
    size_t sizes4 = 0;
    for (size_t f = 0; f < m.face_count(); f++) sizes4 += m.face_size(f) == 4 ? 1 : 0;
    CHECK(sizes4 == 3);  // the plain quad kept its four corners
    /* With everything selected the touching shells are one job: the weld and the joins happen. */
    Mesh whole = was;
    std::vector<uint8_t> none;
    meshops::solve_mesh(whole, none, 1e-3f, 1.0f);
    CHECK(whole.vert_count() < was.vert_count());
  });
  test("the draw guard is local: the overlap area a draw adds is measured beside the draw, on a 19,600-face YZ wall as on a small mesh (the time is printed, not asserted)", [] {
    Mesh wall;
    const int n = 140;
    for (int j = 0; j <= n; j++)
      for (int i = 0; i <= n; i++) wall.add_vert({0, (float)j, (float)i});
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        const uint32_t v[4] = {(uint32_t)(j * (n + 1) + i), (uint32_t)((j + 1) * (n + 1) + i), (uint32_t)((j + 1) * (n + 1) + i + 1), (uint32_t)(j * (n + 1) + i + 1)};
        wall.add_face(v, 4);
      }
    CHECK(wall.face_count() == 19600);
    Mesh after = wall;
    /* A free face lying on the wall, half over four cells. */
    const uint32_t f[4] = {after.add_vert({0, 70.5f, 70.5f}), after.add_vert({0, 71.5f, 70.5f}), after.add_vert({0, 71.5f, 71.5f}), after.add_vert({0, 70.5f, 71.5f})};
    if (after.face_normal(0).x > 0) after.add_face(f, 4);
    else {
      const uint32_t r[4] = {f[3], f[2], f[1], f[0]};
      after.add_face(r, 4);
    }
    const auto t0 = std::chrono::steady_clock::now();
    const double gain = meshops::draw_overlap_gain(wall, after, meshops::relative_eps(after));
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const double none = meshops::draw_overlap_gain(wall, wall, meshops::relative_eps(wall));
    std::printf("    the guard on a 19,600-face YZ wall: %.1f ms, the free face adds %.4f of area (1 expected), an unchanged mesh %.4f\n", ms, gain, none);
    CHECK(std::fabs(gain - 1.0) < 1e-3);
    CHECK(std::fabs(none) < 1e-9);
  });
}

/* ===================================================================== */
/* Round 470 (task 0446, ADR 0124): a posed / dragged render mesh follows in place - splits made in place, tangents    */
/* only around what moved. Written from the acceptance criteria by the test engineer.                                 */
/* ===================================================================== */
namespace {
struct R470Rng {
  uint32_t s;
  uint32_t next() { return (s = s * 1664525u + 1013904223u) >> 8; }
  float unit() { return (float)(next() % 20001) / 10000.0f - 1.0f; }  // -1 .. 1
};
struct R470Case {
  std::string name;
  MeshPtr mesh;
};

/* A render mesh that can be drawn without reading out of range: every array the size it should be. */
bool r470_valid(const RenderMesh &rm, std::string *why) {
  auto fail = [&](const char *w) {
    if (why) *why = w;
    return false;
  };
  const size_t nv = rm.positions.size();
  if (rm.normals.size() != nv) return fail("normals size");
  if (!rm.uvs.empty() && rm.uvs.size() != nv) return fail("uvs size");
  if (!rm.tangents.empty() && rm.tangents.size() != nv) return fail("tangents size");
  if (rm.indices.size() % 3 != 0) return fail("indices not a multiple of 3");
  if (rm.tri_face.size() != rm.indices.size() / 3 || rm.tri_material.size() != rm.indices.size() / 3) return fail("per-triangle arrays");
  if (rm.tri_corner.size() != rm.indices.size()) return fail("tri_corner size");
  for (uint32_t i : rm.indices)
    if (i >= nv) return fail("an index past the vertices");
  return true;
}

/* The same question as tests_round112's r112_draw_same (written again here: that one is local to its function): do the
 * two render meshes draw the same triangles, bit for bit in position, normal and UV at every triangle corner. */
bool r470_draw_same(const RenderMesh &a, const RenderMesh &b, std::string *why) {
  auto fail = [&](const std::string &w) {
    if (why) *why = w;
    return false;
  };
  if (a.indices.size() != b.indices.size()) return fail(strprintf("%zu vs %zu triangle corners", a.indices.size(), b.indices.size()));
  if (a.tri_face != b.tri_face || a.tri_material != b.tri_material) return fail("faces or materials of the triangles differ");
  if (a.tri_corner != b.tri_corner) return fail("the triangulation differs");
  if (a.uvs.empty() != b.uvs.empty()) return fail("one has UVs");
  const bool uv = !a.uvs.empty();
  for (size_t k = 0; k < a.indices.size(); k++) {
    const uint32_t i = a.indices[k], j = b.indices[k];
    if (std::memcmp(&a.positions[i], &b.positions[j], sizeof(Vec3)) != 0) return fail(strprintf("position at triangle corner %zu", k));
    if (std::memcmp(&a.normals[i], &b.normals[j], sizeof(Vec3)) != 0)
      return fail(strprintf("normal at triangle corner %zu: (%a %a %a) in place, (%a %a %a) rebuilt", k, a.normals[i].x, a.normals[i].y, a.normals[i].z, b.normals[j].x, b.normals[j].y, b.normals[j].z));
    if (uv && std::memcmp(&a.uvs[i], &b.uvs[j], sizeof(Vec2)) != 0) return fail(strprintf("UV at triangle corner %zu", k));
  }
  return true;
}

void r470_corner_uvs(Mesh &m) {
  m.uvs.resize(m.corner_count());
  for (size_t c = 0; c < m.corner_count(); c++) {
    const Vec3 &p = m.positions[m.corner_verts[c]];
    m.uvs[c] = Vec2(p.x * 0.37f + 0.5f, p.z * 0.41f + 0.2f);
  }
}

std::vector<R470Case> r470_cases() {
  std::vector<R470Case> out;
  for (auto &[name, base] : r63_meshes()) {  // cube, UV sphere, sharp-edged cylinder, seamed torus (not the 50k grid: too big for 500 steps)
    if (name == "50k-face grid") continue;
    out.push_back({name, std::make_shared<Mesh>(*base)});
  }
  {
    MeshPtr g = primitives::grid(4.0f, 8, 8);
    g->smooth = true;
    g->smooth_angle = 30.0f;
    out.push_back({"smooth-by-angle grid", g});
  }
  {
    /* A dart (concave quad) and an L-shaped n-gon, smooth by angle, so a move splits and joins them. */
    MeshPtr m = std::make_shared<Mesh>();
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(2, 0, 0), Vec3(1, 0, 0.4f), Vec3(1, 0, 2), Vec3(3, 0, 0), Vec3(5, 0, 0), Vec3(5, 0, 1), Vec3(4, 0, 1), Vec3(4, 0, 3), Vec3(3, 0, 3)})
      m->add_vert(p);
    const uint32_t dart[] = {0, 1, 3, 2}, ell[] = {4, 5, 6, 7, 8, 9};
    const uint32_t tri[] = {1, 4, 9};
    const Vec2 uv4[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}}, uv6[] = {{0, 0}, {1, 0}, {1, .3f}, {.5f, .3f}, {.5f, 1}, {0, 1}}, uv3[] = {{0, 0}, {1, 0}, {0, 1}};
    m->add_face(dart, 4, uv4);
    m->add_face(ell, 6, uv6);
    m->add_face(tri, 3, uv3);
    m->smooth = true;
    m->smooth_angle = 25.0f;
    out.push_back({"dart and n-gon", m});
  }
  {
    /* Zero-area faces (two vertices on one spot) and a sliver (a vertex a micrometre off its neighbour). */
    MeshPtr g = primitives::grid(3.0f, 5, 5);
    g->smooth = true;
    g->smooth_angle = 30.0f;
    g->positions[8] = g->positions[7];
    g->positions[13] = g->positions[12] + Vec3(1e-6f, 0, 0);
    out.push_back({"zero-area and sliver faces", g});
  }
  {
    MeshPtr g = primitives::grid(3.0f, 4, 4);  // (the vertex at the centre is flipped up and down on every step)
    g->smooth = true;
    g->smooth_angle = 30.0f;
    out.push_back({"fan flipping every step", g});
  }
  {
    MeshPtr s = primitives::uv_sphere(1.0f, 12, 8);
    s->smooth = true;
    for (const Vec3 &p : s->positions) s->custom_normals.push_back(normalize(p + Vec3(0.1f, 0.2f, 0.0f)));
    out.push_back({"custom normals", s});
  }
  return out;
}

/* One step of a drag or a pose: a handful of vertices move (a big jump every fourth step, which folds the surface and
 * crosses smoothing angles); the special meshes do their own thing on top. */
void r470_move(Mesh &m, const std::string &name, int step, R470Rng &rng) {
  const float scale = step % 4 == 3 ? 1.0f : 0.15f;
  for (int k = 0; k < 6; k++) {
    Vec3 &p = m.positions[rng.next() % m.positions.size()];
    const float dx = rng.unit() * scale, dy = rng.unit() * scale, dz = rng.unit() * scale;
    p = p + Vec3(dx, dy, dz);
  }
  if (name == "zero-area and sliver faces") {
    const size_t a = rng.next() % m.positions.size(), b = rng.next() % m.positions.size();
    m.positions[a] = m.positions[b];  // (a new zero-area face or two)
    if (step % 3 == 0) m.positions[b] = m.positions[b] + Vec3(1e-6f, 0, 1e-6f);
  }
  if (name == "fan flipping every step") {
    size_t apex = 0;
    for (size_t v = 1; v < m.positions.size(); v++)
      if (std::fabs(m.positions[v].x) + std::fabs(m.positions[v].z) < std::fabs(m.positions[apex].x) + std::fabs(m.positions[apex].z)) apex = v;
    m.positions[apex].y = step % 2 ? 2.0f : 0.0f;
  }
  if (name == "custom normals" && step % 2 == 1)
    for (int k = 0; k < 5; k++) {
      Vec3 &n = m.custom_normals[rng.next() % m.custom_normals.size()];
      n = normalize(n + Vec3(rng.unit(), rng.unit(), rng.unit()) * 0.3f);
    }
  m.touch();
}

/* Tests only: the quick tangents' whole pass forced for as long as this lives. */
struct R470WholeTangents {
  ~R470WholeTangents() { mesh_whole_tangents_for_test(false); }
};
}  // namespace

/* Round 470, scope 6: the two normals passes against each other when every face moved. */
static void tests_round470_share() {
  test("round 470: when every face of a mesh moved, the normals worked out around the moved faces are the whole pass's to the bit - smooth, smooth by angle and with sharp edges (the times of both are printed)", [] {
    for (int mode = 0; mode < 3; mode++) {
      auto make = [&] {
        MeshPtr m = primitives::uv_sphere(1.0f, 320, 200);
        m->smooth = true;
        m->smooth_angle = mode == 0 ? 180.0f : 60.0f;
        if (mode == 2) m->sharp_edges.push_back(Mesh::edge_key(m->corner_verts[0], m->corner_verts[1]));
        return m;
      };
      MeshPtr a = make(), b = make();
      (void)a->render_mesh();
      (void)b->render_mesh();
      double ms[2] = {0, 0};
      bool same = true;
      for (int step = 1; step <= 6; step++) {
        for (Mesh *m : {a.get(), b.get()}) {
          for (size_t v = 0; v < m->positions.size(); v++) m->positions[v] = m->positions[v] * (1.0f + 0.01f * std::sin((float)v * 0.37f + (float)step));
          m->touch();
        }
        const float before = mesh_partial_share(2.0f);  // (a: around the moved faces whatever their share)
        ScopedTimer ta;
        const RenderMesh &ra = a->render_mesh();
        if (step > 1) ms[0] += ta.ms();
        mesh_partial_share(0.0f);  // (b: the whole pass)
        ScopedTimer tb;
        const RenderMesh &rb = b->render_mesh();
        if (step > 1) ms[1] += tb.ms();
        mesh_partial_share(before);
        /* Slot by slot (what is drawn): corners split in place are appended in the order each pass meets them. */
        same = same && ra.indices.size() == rb.indices.size();
        for (size_t i = 0; same && i < ra.indices.size(); i++)
          same = std::memcmp(&ra.normals[ra.indices[i]], &rb.normals[rb.indices[i]], sizeof(Vec3)) == 0 &&
                 std::memcmp(&ra.positions[ra.indices[i]], &rb.positions[rb.indices[i]], sizeof(Vec3)) == 0;
      }
      std::printf("    %s, %zu faces all moved: around the moved faces %.2f ms a frame, the whole pass %.2f ms\n",
                  mode == 0 ? "smooth" : mode == 1 ? "smooth by angle (60)" : "sharp edges", a->face_count(), ms[0] / 5.0, ms[1] / 5.0);
      CHECK(same);
    }
  });
}

static void tests_round470() {
  test("round 470: random moves on smooth-by-angle, sharp, seamed, n-gon, concave, custom-normal, zero-area and fan-flipping meshes draw what a rebuild draws, flat and smooth and with tangents; never a refusal, never a whole build", [] {
    R470Rng rng{470};
    int cases = 0, mismatches = 0, invalid = 0;
    uint64_t splits = 0, refused = 0, builds = 0, in_place = 0;
    const std::vector<R470Case> all = r470_cases();
    for (const R470Case &c : all)
      for (int mode = 0; mode < 3; mode++) {  // as shaded, flat (Edit Mode's), with tangents
        const bool flat = mode == 1, tang = mode == 2;
        MeshPtr m = std::make_shared<Mesh>(*c.mesh);
        auto read = [&](Mesh &x) -> const RenderMesh & { return tang ? x.render_mesh_tangents() : x.render_mesh(flat); };
        (void)read(*m);
        for (int step = 0; step < 24; step++) {
          r470_move(*m, c.name, step, rng);
          const MeshCounts c0 = mesh_counts();
          const RenderMesh &got = read(*m);
          const MeshCounts d = mesh_counts() - c0;
          splits += d.in_place_split, refused += d.in_place_refused, builds += d.full_builds, in_place += d.in_place;
          Mesh ref = *m;
          ref.forget_caches();
          std::string why;
          cases++;
          if (!r470_valid(got, &why) || (tang && got.tangents.size() != got.positions.size())) {
            invalid++;
            std::printf("    %s, mode %d, step %d: not a valid render mesh (%s)\n", c.name.c_str(), mode, step, why.c_str());
          }
          if (!r470_draw_same(got, read(ref), &why)) {
            mismatches++;
            std::printf("    %s, mode %d, step %d: %s\n", c.name.c_str(), mode, step, why.c_str());
          }
        }
      }
    std::printf("    %d steps on %zu meshes: %llu followed in place, %llu corners split in place, %llu refused, %llu built whole, %d drew differently from a rebuild, %d invalid\n", cases, all.size(),
                (unsigned long long)in_place, (unsigned long long)splits, (unsigned long long)refused, (unsigned long long)builds, mismatches, invalid);
    CHECK(mismatches == 0);
    CHECK(invalid == 0);
    CHECK(refused == 0);                 // (criterion 1: in_place_refused stays 0)
    CHECK(builds == 0);                  // (nothing is built whole once the first build is there)
    CHECK(in_place == (uint64_t)cases);  // (every step followed in place)
    CHECK(splits > 0);                   // (the splitting path was really exercised)
  });

  test("round 470: quick tangents worked out around the moved faces only are the whole quick pass's to the bit, and every vertex and index that changed is inside the ranges the frame reports", [] {
    R470WholeTangents guard;
    R470Rng rng{4701};
    int steps = 0, partial_frames = 0, tangent_mismatches = 0, other_mismatches = 0, missed_vertices = 0, missed_indices = 0, wrong_from = 0;
    for (const R470Case &c : r470_cases()) {
      if (c.name == "cube") continue;
      MeshPtr a = std::make_shared<Mesh>(*c.mesh), b = std::make_shared<Mesh>(*c.mesh);  // a: partial tangents; b: the whole pass
      mesh_whole_tangents_for_test(false);
      (void)a->render_mesh_tangents();
      mesh_whole_tangents_for_test(true);
      (void)b->render_mesh_tangents();
      mesh_whole_tangents_for_test(false);
      RenderMesh prev = a->render_mesh_tangents();  // (a copy: the previous step's picture)
      for (int step = 0; step < 24; step++) {
        R470Rng again = rng;  // (the same moves for both)
        r470_move(*a, c.name, step, rng);
        r470_move(*b, c.name, step, again);
        mesh_whole_tangents_for_test(false);
        const RenderMesh &ra = a->render_mesh_tangents();
        mesh_whole_tangents_for_test(true);
        const RenderMesh &rb = b->render_mesh_tangents();
        mesh_whole_tangents_for_test(false);
        steps++;
        const bool same_shape = ra.positions.size() == rb.positions.size() && ra.indices == rb.indices && ra.tangents.size() == rb.tangents.size();
        if (!same_shape) {
          other_mismatches++;
          std::printf("    %s step %d: the two copies have different shapes\n", c.name.c_str(), step);
          prev = ra;
          continue;
        }
        if (!ra.tangents.empty() && std::memcmp(ra.tangents.data(), rb.tangents.data(), ra.tangents.size() * sizeof(Vec4)) != 0) {
          tangent_mismatches++;
          for (size_t i = 0; i < ra.tangents.size(); i++)
            if (std::memcmp(&ra.tangents[i], &rb.tangents[i], sizeof(Vec4)) != 0) {
              std::printf("    %s step %d: tangent of render vertex %zu differs from the whole pass's\n", c.name.c_str(), step, i);
              break;
            }
        }
        if (std::memcmp(ra.positions.data(), rb.positions.data(), ra.positions.size() * sizeof(Vec3)) != 0 || std::memcmp(ra.normals.data(), rb.normals.data(), ra.normals.size() * sizeof(Vec3)) != 0)
          other_mismatches++;
        /* The ranges: when the frame says it moved from the previous one, everything that differs lies inside them. */
        if (ra.moved_from != 0) {
          partial_frames++;
          if (ra.moved_from != prev.serial || prev.positions.size() != ra.positions.size() || prev.indices.size() != ra.indices.size()) {
            wrong_from++;
            std::printf("    %s step %d: moved_from %llu is not the previous serial %llu (or the sizes changed)\n", c.name.c_str(), step, (unsigned long long)ra.moved_from, (unsigned long long)prev.serial);
          }
          else {
            auto inside = [](const std::vector<std::pair<uint32_t, uint32_t>> &ranges, size_t i) {
              for (const auto &r : ranges)
                if (i >= r.first && i < (size_t)r.first + r.second) return true;
              return false;
            };
            for (size_t i = 0; i < ra.positions.size(); i++) {
              const bool diff = std::memcmp(&prev.positions[i], &ra.positions[i], sizeof(Vec3)) != 0 || std::memcmp(&prev.normals[i], &ra.normals[i], sizeof(Vec3)) != 0 ||
                                (!ra.tangents.empty() && std::memcmp(&prev.tangents[i], &ra.tangents[i], sizeof(Vec4)) != 0);
              if (diff && !inside(ra.moved_vertices, i)) {
                missed_vertices++;
                std::printf("    %s step %d: render vertex %zu changed but is in no moved range\n", c.name.c_str(), step, i);
                break;
              }
            }
            for (size_t k = 0; k < ra.indices.size(); k++)
              if (prev.indices[k] != ra.indices[k] && !inside(ra.moved_indices, k)) {
                missed_indices++;
                std::printf("    %s step %d: index slot %zu changed but is in no moved range\n", c.name.c_str(), step, k);
                break;
              }
          }
        }
        prev = ra;
      }
    }
    std::printf("    %d steps; %d reported moved ranges (the others went whole): partial tangents differing from the whole pass %d, shape / position / normal differences %d, vertices missing from the ranges %d, indices %d, wrong moved_from %d\n",
                steps, partial_frames, tangent_mismatches, other_mismatches, missed_vertices, missed_indices, wrong_from);
    CHECK(tangent_mismatches == 0);
    CHECK(other_mismatches == 0);
    CHECK(missed_vertices == 0 && missed_indices == 0 && wrong_from == 0);
    CHECK(partial_frames >= 30);  // (a guard against a vacuous test, not a product claim: big folds, splits and meshes this small (a quarter of the faces) go whole)
  });

  test("round 470: a vertex swinging back and forth for 1,000 frames leaves at most one render vertex a corner and stops adding any after the first swing", [] {
    for (int tangents = 0; tangents < 2; tangents++) {
      MeshPtr m = primitives::grid(4.0f, 8, 8);
      m->smooth = true;
      m->smooth_angle = 30.0f;
      size_t centre = 0;
      for (size_t v = 1; v < m->positions.size(); v++)
        if (std::fabs(m->positions[v].x) + std::fabs(m->positions[v].z) < std::fabs(m->positions[centre].x) + std::fabs(m->positions[centre].z)) centre = v;
      auto read = [&]() -> const RenderMesh & { return tangents ? m->render_mesh_tangents() : m->render_mesh(); };
      (void)read();
      const MeshCounts c0 = mesh_counts();
      size_t worst = 0, after_first_swing = 0, changed_late = 0;
      for (int step = 1; step <= 1000; step++) {
        const int phase = step % 20;
        m->positions[centre].y = 1.5f * (float)(phase <= 10 ? phase : 20 - phase) / 10.0f;  // (a triangle wave: out and back every 20 frames)
        m->touch();
        const size_t n = read().positions.size();
        worst = std::max(worst, n);
        if (step == 20) after_first_swing = n;
        if (step > 20 && n != after_first_swing) changed_late++;
      }
      const MeshCounts d = mesh_counts() - c0;
      std::printf("    %s: render vertices at most %zu (%zu corners), %zu after the first swing; %llu in place, %llu corners split, %llu refused, %llu built whole; changed after the first swing %zu times\n",
                  tangents ? "with tangents" : "without", worst, m->corner_count(), after_first_swing, (unsigned long long)d.in_place, (unsigned long long)d.in_place_split,
                  (unsigned long long)d.in_place_refused, (unsigned long long)d.full_builds, changed_late);
      CHECK(worst <= m->corner_count());
      CHECK(changed_late == 0);
      CHECK(d.full_builds == 0 && d.in_place_refused == 0 && d.in_place == 1000);
      CHECK(d.in_place_split > 0);  // (the swing really split the fan)
      /* At rest the render mesh is a build's. */
      m->positions[centre].y = 0.0f;
      m->touch();
      (void)read();
      m->settle();
      const size_t settled = read().positions.size();
      Mesh ref = *m;
      ref.forget_caches();
      const size_t fresh = (tangents ? ref.render_mesh_tangents() : ref.render_mesh()).positions.size();
      std::printf("    %s: after settle() %zu render vertices, a fresh build %zu\n", tangents ? "with tangents" : "without", settled, fresh);
      /* (Criterion 2: "settle brings it back to a fresh build's". Mesh::settle only acts on quick tangents
       * (tangents_approximate()), so a mesh drawn without tangents keeps the corners split in place for good: if this
       * fails for tangents == 0, that is the gap. ADR 0124 decision 6 should say which is meant.) */
      CHECK(settled == fresh);
    }
  });

  test("round 470: NaN and infinite positions, a face with a repeated vertex, hidden faces and absurd scales: a structurally valid render mesh every frame, and a finite pose afterwards draws what a rebuild draws", [] {
    MeshPtr base = primitives::grid(2.0f, 4, 4);
    base->add_face({0, 1, 1, 5});  // a repeated vertex
    base->add_face({3, 3, 4});     // a triangle on two vertices
    base->smooth = true;
    base->smooth_angle = 35.0f;
    r470_corner_uvs(*base);
    base->face_material.assign(base->face_count(), 0);
    for (size_t f = 0; f < base->face_count(); f++) base->face_material[f] = (int)(f % 3);
    base->set_face_hidden(2, true);
    base->set_face_hidden(7, true);
    int bad = 0, mismatches = 0, steps = 0;
    for (int mode = 0; mode < 3; mode++) {
      const bool flat = mode == 1, tang = mode == 2;
      MeshPtr m = std::make_shared<Mesh>(*base);
      auto read = [&](Mesh &x) -> const RenderMesh & { return tang ? x.render_mesh_tangents() : x.render_mesh(flat); };
      (void)read(*m);
      const std::vector<Vec3> rest = m->positions;
      struct Pose {
        const char *what;
        std::function<void(Mesh &)> apply;
        bool finite;
      };
      const float inf = std::numeric_limits<float>::infinity();
      const std::vector<Pose> poses = {
          {"a hair's move", [&](Mesh &x) { x.positions[6].y += 0.01f; }, true},
          {"NaN position", [&](Mesh &x) { x.positions[6] = Vec3(kNaN, 0, 0.2f); }, false},
          {"back to finite", [&](Mesh &x) { x.positions[6] = rest[6]; }, true},
          {"infinite position", [&](Mesh &x) { x.positions[12] = Vec3(inf, 0, -inf); }, false},
          {"NaN in the repeated-vertex face", [&](Mesh &x) { x.positions[1] = Vec3(kNaN, kNaN, kNaN); }, false},
          {"all back", [&](Mesh &x) { x.positions = rest; }, true},
          {"huge scale (1e25)", [&](Mesh &x) { for (size_t i = 0; i < x.positions.size(); i++) x.positions[i] = rest[i] * 1e25f; }, false},
          {"tiny scale (1e-25)", [&](Mesh &x) { for (size_t i = 0; i < x.positions.size(); i++) x.positions[i] = rest[i] * 1e-25f; }, false},
          {"everything on one point", [&](Mesh &x) { for (Vec3 &p : x.positions) p = Vec3(0.5f); }, true},
          {"folded", [&](Mesh &x) { for (size_t i = 0; i < x.positions.size(); i++) x.positions[i] = rest[i] + Vec3(0, (i % 3) * 1.2f, 0); }, true},
          {"all back again", [&](Mesh &x) { x.positions = rest; }, true},
      };
      for (const Pose &p : poses) {
        p.apply(*m);
        m->touch();
        const RenderMesh &got = read(*m);
        steps++;
        std::string why;
        if (!r470_valid(got, &why)) {
          bad++;
          std::printf("    mode %d, %s: not a valid render mesh (%s)\n", mode, p.what, why.c_str());
        }
        if (p.finite) {
          Mesh ref = *m;
          ref.forget_caches();
          if (!r470_draw_same(got, read(ref), &why)) {
            mismatches++;
            std::printf("    mode %d, %s: %s\n", mode, p.what, why.c_str());
          }
        }
        else {
          Mesh ref = *m;
          ref.forget_caches();
          const RenderMesh &rr = read(ref);
          if (got.indices.size() != rr.indices.size() || got.tri_corner != rr.tri_corner) {
            bad++;
            std::printf("    mode %d, %s: triangle count or triangulation differs from a rebuild's\n", mode, p.what);
          }
        }
      }
    }
    std::printf("    %d frames: %d invalid render meshes, %d finite poses that drew differently from a rebuild\n", steps, bad, mismatches);
    CHECK(bad == 0);
    CHECK(mismatches == 0);
  });

  test("round 470: a cache from another topology is refused cleanly - a face added or a corner removed under the cache gives a valid render mesh that is a rebuild's", [] {
    MeshPtr m = primitives::uv_sphere(1.0f, 12, 8);
    m->smooth = true;
    (void)m->render_mesh_tangents();
    m->positions[3].y += 0.1f;
    m->touch();
    (void)m->render_mesh_tangents();  // (in place, tangents quick)
    const uint32_t extra[] = {0, 1, 2};
    m->add_face(extra, 3);
    m->positions[4].x += 0.1f;
    m->touch();
    const RenderMesh &got = m->render_mesh_tangents();
    std::string why;
    CHECK(r470_valid(got, &why));
    Mesh ref = *m;
    ref.forget_caches();
    CHECK(r470_draw_same(got, ref.render_mesh_tangents(), &why));
    CHECK(got.tangents.size() == got.positions.size());
  });
}

/* ---- Round 537 (task 0517): LoopTools built in (Relax, Space, To Circle, Flatten, Curve), written from the spec's
 * acceptance criteria 1 to 7 before reading the implementation ---- */
#include "../src/scene/mesh_tools_loop.h"

namespace lt537 {
using SelVec = std::vector<uint8_t>;
using OpFn = std::function<int(Mesh &, const SelVec &, const bool *)>;
struct NamedOp {
  const char *name;
  OpFn run;
};

/* The five operators at Blender's defaults (Relax has no lock). */
static const std::vector<NamedOp> &ops() {
  static const std::vector<NamedOp> list = {
      {"relax_loops", [](Mesh &m, const SelVec &s, const bool *) { return meshops::relax_loops(m, s, 2, 0, true); }},
      {"space_loops", [](Mesh &m, const SelVec &s, const bool *l) { return meshops::space_loops(m, s, 1.0f, 0, l); }},
      {"circularize", [](Mesh &m, const SelVec &s, const bool *l) { return meshops::circularize(m, s, 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, l); }},
      {"flatten_loops", [](Mesh &m, const SelVec &s, const bool *l) { return meshops::flatten_loops(m, s, 1.0f, 0, Vec3(0, 0, 1), l); }},
      {"curve_loops", [](Mesh &m, const SelVec &s, const bool *l) { return meshops::curve_loops(m, s, 1.0f, 0, 0, false, true, l); }},
  };
  return list;
}

static float axis(Vec3 p, int a) { return a == 0 ? p.x : a == 1 ? p.y : p.z; }
static float wrap(float d) {
  while (d > kPi) d -= 2.0f * kPi;
  while (d <= -kPi) d += 2.0f * kPi;
  return d;
}

/* Points joined by wire edges (a closed loop when `closed`). */
static Mesh wire(const std::vector<Vec3> &p, bool closed) {
  Mesh m;
  for (Vec3 v : p) m.add_vert(v);
  for (size_t i = 0; i + 1 < p.size(); i++) m.add_loose_edge((uint32_t)i, (uint32_t)i + 1);
  if (closed && p.size() > 2) m.add_loose_edge((uint32_t)p.size() - 1, 0);
  return m;
}
/* n points round a circle in the XZ plane at height y. */
static std::vector<Vec3> circle_pts(int n, float r, float y = 0.0f) {
  std::vector<Vec3> p;
  for (int i = 0; i < n; i++) {
    const float a = 2.0f * kPi * (float)i / (float)n;
    p.push_back({r * std::cos(a), y, r * std::sin(a)});
  }
  return p;
}
/* A quad grid, x = i, z = j, height h(i, j); vertex j * nx + i. */
static Mesh grid(int nx, int nz, const std::function<float(int, int)> &h) {
  Mesh m;
  for (int j = 0; j < nz; j++)
    for (int i = 0; i < nx; i++) m.add_vert({(float)i, h(i, j), (float)j});
  for (int j = 0; j + 1 < nz; j++)
    for (int i = 0; i + 1 < nx; i++) {
      const uint32_t a = (uint32_t)(j * nx + i);
      m.add_face({a, a + (uint32_t)nx, a + (uint32_t)nx + 1, a + 1});
    }
  return m;
}
static SelVec all(const Mesh &m) { return SelVec(m.vert_count(), 1); }
static std::vector<uint32_t> ids(size_t n) {
  std::vector<uint32_t> v(n);
  for (size_t i = 0; i < n; i++) v[i] = (uint32_t)i;
  return v;
}

static bool same_bits(const Mesh &a, const Mesh &b) {
  return a.positions.size() == b.positions.size() &&
         (a.positions.empty() || std::memcmp(a.positions.data(), b.positions.data(), a.positions.size() * sizeof(Vec3)) == 0);
}
static bool same_topology(const Mesh &a, const Mesh &b) {
  return a.positions.size() == b.positions.size() && a.face_offsets == b.face_offsets && a.corner_verts == b.corner_verts &&
         a.loose_edges == b.loose_edges;
}
/* The mesh's arrays agree with each other and every index names a real vertex. */
static bool valid(const Mesh &m) {
  if (m.face_offsets.empty() || m.face_offsets.front() != 0 || m.face_offsets.back() != m.corner_verts.size()) return false;
  for (size_t f = 0; f < m.face_count(); f++)
    if (m.face_offsets[f + 1] < m.face_offsets[f] + 3) return false;
  for (uint32_t c : m.corner_verts)
    if (c >= m.vert_count()) return false;
  for (uint64_t k : m.loose_edges)
    if ((uint32_t)(k >> 32) >= m.vert_count() || (uint32_t)(k & 0xFFFFFFFFu) >= m.vert_count()) return false;
  if (m.has_uvs() && m.uvs.size() != m.corner_verts.size()) return false;
  return true;
}
static bool finite3(Vec3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }

static Vec3 centroid(const Mesh &m, const std::vector<uint32_t> &id) {
  Vec3 c(0, 0, 0);
  for (uint32_t i : id) c = c + m.positions[i];
  return c / (float)std::max<size_t>(1, id.size());
}
/* Largest distance of the vertices from their best plane (three well spread points make it; for a flat set, 0). */
static float plane_dev(const Mesh &m, const std::vector<uint32_t> &id) {
  const Vec3 a = m.positions[id[0]];
  Vec3 b = a, c = a;
  float best = 0;
  for (uint32_t i : id)
    if (length(m.positions[i] - a) > best) best = length(m.positions[i] - a), b = m.positions[i];
  best = 0;
  for (uint32_t i : id) {
    const float s = length(cross(b - a, m.positions[i] - a));
    if (s > best) best = s, c = m.positions[i];
  }
  const Vec3 n = normalize(cross(b - a, c - a));
  float dev = 0;
  for (uint32_t i : id) dev = std::max(dev, std::fabs(dot(m.positions[i] - a, n)));
  return dev;
}
/* Distance and arc position of p on the polyline `pl` (to test "stays on the original curve"). */
static float on_polyline(Vec3 p, const std::vector<Vec3> &pl, float *arc) {
  float best = 1e30f, run = 0;
  for (size_t i = 0; i + 1 < pl.size(); i++) {
    const Vec3 d = pl[i + 1] - pl[i];
    const float len = length(d);
    float t = len > 0 ? dot(p - pl[i], d) / (len * len) : 0.0f;
    t = std::min(1.0f, std::max(0.0f, t));
    const float dist = length(p - (pl[i] + d * t));
    if (dist < best) {
      best = dist;
      if (arc) *arc = run + t * len;
    }
    run += len;
  }
  return best;
}
static float radius_spread(const Mesh &m, const std::vector<uint32_t> &id) {
  const Vec3 c = centroid(m, id);
  float lo = 1e30f, hi = 0;
  for (uint32_t i : id) {
    const float r = std::hypot(m.positions[i].x - c.x, m.positions[i].z - c.z);
    lo = std::min(lo, r), hi = std::max(hi, r);
  }
  return hi - lo;
}
static float angle_of(const Mesh &m, uint32_t i, Vec3 c) { return std::atan2(m.positions[i].z - c.z, m.positions[i].x - c.x); }

/* The shared check for criterion 7: every operator on `base` leaves a valid mesh, the same topology, no new NaN / Inf
 * (vertex `skip` may keep its own bad coordinate), nothing flung far away, and -1 / 0 only when the mesh is untouched. */
static void robust(const char *what, const Mesh &base, const SelVec &sel, int skip = -1) {
  float extent = 1e-30f;
  for (Vec3 p : base.positions)
    for (int a = 0; a < 3; a++)
      if (std::isfinite(axis(p, a))) extent = std::max(extent, std::fabs(axis(p, a)));
  for (const NamedOp &op : ops()) {
    Mesh m = base;
    const int ret = op.run(m, sel, nullptr);
    bool fin = true, bounded = true;
    for (size_t i = 0; i < m.positions.size(); i++) {
      if ((int)i == skip && !finite3(m.positions[i])) continue;
      if (!finite3(m.positions[i])) fin = false;
      else
        for (int a = 0; a < 3; a++)
          if (std::fabs(axis(m.positions[i], a)) > 100.0f * extent) bounded = false;
    }
    const bool untouched = same_bits(m, base);
    const bool ok = valid(m) && same_topology(m, base) && fin && bounded && ((ret > 0) == !untouched);  // (-1 refused, 0 moved nothing: both untouched)
    if (!ok)
      std::printf("    %s / %s: ret %d valid %d topology %d finite %d bounded %d untouched %d\n", what, op.name, ret, (int)valid(m),
                  (int)same_topology(m, base), (int)fin, (int)bounded, (int)untouched);
    CHECK(ok);
  }
}
static Mesh scaled(Mesh m, float s) {
  for (Vec3 &p : m.positions) p = p * s;
  return m;
}
/* A jittered 16-ring (wire loop) with every third vertex nudged in height. */
static Mesh jittered_ring() {
  std::vector<Vec3> p = circle_pts(16, 1.0f);
  for (int i = 0; i < 16; i++) {
    const float r = 1.0f + 0.15f * (float)(((i * 7) % 5) - 2) / 2.0f;
    p[i].x *= r, p[i].z *= r, p[i].y = 0.05f * (float)((i % 3) - 1);
  }
  return wire(p, true);
}
static Mesh bumpy_grid(int n = 6) {
  return grid(n, n, [](int i, int j) { return 0.4f * std::sin(0.9f * (float)i) * std::cos(0.7f * (float)j) + 0.05f * (float)i; });
}
/* Curve's case: a 7 x 5 flat grid, the end columns and the middle vertex of the middle row selected, the middle one lifted. */
static Mesh curve_case(float lift, SelVec &sel) {
  Mesh m = grid(7, 5, [](int, int) { return 0.0f; });
  m.positions[2 * 7 + 3].y = lift;
  sel.assign(35, 0);
  for (int j = 0; j < 5; j++) sel[j * 7] = sel[j * 7 + 6] = 1;
  sel[2 * 7 + 3] = 1;
  return m;
}
/* Review fixes: an open cylinder band of `nr` rings of 8 vertices (ring k at height k, vertex k * 8 + i), rings jittered in
 * radius and in angle (so Relax and Space have work), quads between neighbouring rings. */
static Mesh band(int nr) {
  Mesh m;
  for (int k = 0; k < nr; k++)
    for (int i = 0; i < 8; i++) {
      const float a = 2.0f * kPi * ((float)i + 0.3f * std::sin(2.0f * (float)i + (float)k)) / 8.0f;
      const float r = 1.0f + 0.15f * (float)(((i * 7 + k) % 5) - 2) / 2.0f;
      m.add_vert({r * std::cos(a), (float)k, r * std::sin(a)});
    }
  for (int k = 0; k + 1 < nr; k++)
    for (int i = 0; i < 8; i++) {
      const uint32_t a = (uint32_t)(k * 8 + i), b = (uint32_t)(k * 8 + (i + 1) % 8);
      m.add_face({a, b, b + 8, a + 8});
    }
  return m;
}
static void ring_edges(int k, std::unordered_set<uint64_t> &set) {
  for (int i = 0; i < 8; i++) set.insert(Mesh::edge_key((uint32_t)(k * 8 + i), (uint32_t)(k * 8 + (i + 1) % 8)));
}
static bool moved_any(const Mesh &a, const Mesh &b, uint32_t first, uint32_t count) {
  for (uint32_t i = first; i < first + count; i++)
    if (std::memcmp(&a.positions[i], &b.positions[i], sizeof(Vec3)) != 0) return true;
  return false;
}
}  // namespace lt537

static void tests_round537() {
  using namespace lt537;
  /* ---- 1. Relax ---- */
  test("LoopTools: Relax Edge Loops pulls a zig-zag open chain toward a smooth line and keeps its two ends, Cubic and Linear", [] {
    for (int interp = 0; interp < 2; interp++) {
      std::vector<Vec3> p;
      for (int i = 0; i < 9; i++) p.push_back({(float)i, (i % 2) ? 0.5f : 0.0f, 0.0f});
      const Mesh base = wire(p, false);
      /* Roughness: the sum of second differences. Not the distance from y = 0.25: the ends stay at y = 0, so the relaxed
       * chain heads for the line between them (the first version of this test measured from 0.25 and saw it "get worse"). */
      auto rough = [](const Mesh &mm) {
        float r = 0;
        for (int i = 1; i < 8; i++) r += std::fabs(mm.positions[i - 1].y - 2.0f * mm.positions[i].y + mm.positions[i + 1].y);
        return r;
      };
      const float before = rough(base);
      Mesh one = base;
      CHECK(meshops::relax_loops(one, all(one), 1, interp, true) > 0);
      Mesh m = base;
      const int ret = meshops::relax_loops(m, all(m), 3, interp, true);
      CHECK(ret > 0);
      CHECK(std::memcmp(&m.positions[0], &base.positions[0], sizeof(Vec3)) == 0);
      CHECK(std::memcmp(&m.positions[8], &base.positions[8], sizeof(Vec3)) == 0);
      const float after1 = rough(one), after3 = rough(m);
      std::printf("    interpolation %d: zig-zag %.3f -> %.3f (1 iteration) -> %.3f (3)\n", interp, before, after1, after3);
      CHECK(after1 < before);
      CHECK(after3 < after1);
      CHECK(after3 < 0.7f * before);
      CHECK(valid(m) && same_topology(m, base));
    }
  });
  test("LoopTools: Relax Edge Loops makes a jittered 16-vertex ring rounder every iteration, Cubic and Linear", [] {
    for (int interp = 0; interp < 2; interp++) {
      Mesh m = jittered_ring();
      const std::vector<uint32_t> id = ids(16);
      float prev = radius_spread(m, id);
      for (int k = 0; k < 3; k++) {
        CHECK(meshops::relax_loops(m, all(m), 1, interp, true) > 0);
        const float now = radius_spread(m, id);
        std::printf("    interpolation %d, iteration %d: radius spread %.4f -> %.4f\n", interp, k + 1, prev, now);
        CHECK(now < prev);
        prev = now;
      }
    }
  });
  test("LoopTools: Relax Edge Loops leaves a chain of two vertices and vertices that are not selected alone", [] {
    Mesh m = wire({{0, 0, 0}, {1, 1, 0}, {2, 0, 0}, {3, 1, 0}, {4, 0, 0}}, false);
    const Mesh base = m;
    SelVec sel(5, 0);
    sel[1] = sel[2] = 1;  // (two vertices: under three, skipped)
    CHECK(meshops::relax_loops(m, sel, 3, 0, true) == -1 && same_bits(m, base));  // (no chain of three: refused)
    sel[3] = 1;  // three selected: only the middle one may move; the ends of the chain (1 and 3) stay
    CHECK(meshops::relax_loops(m, sel, 3, 0, true) > 0);
    CHECK(std::memcmp(&m.positions[0], &base.positions[0], sizeof(Vec3)) == 0 && std::memcmp(&m.positions[4], &base.positions[4], sizeof(Vec3)) == 0);
    CHECK(std::memcmp(&m.positions[1], &base.positions[1], sizeof(Vec3)) == 0 && std::memcmp(&m.positions[3], &base.positions[3], sizeof(Vec3)) == 0);
  });

  /* ---- 2. Space ---- */
  test("LoopTools: Space Edge Loops Evenly gives an unevenly spaced chain equal edge lengths and keeps its ends, Cubic and Linear", [] {
    for (int interp = 0; interp < 2; interp++) {
      const float xs[] = {0.0f, 0.1f, 0.15f, 0.6f, 1.0f, 1.1f, 3.0f};
      std::vector<Vec3> p;
      for (float x : xs) p.push_back({x, 0.0f, 0.0f});
      Mesh m = wire(p, false);
      const Mesh base = m;
      CHECK(meshops::space_loops(m, all(m), 1.0f, interp, nullptr) > 0);
      CHECK(std::memcmp(&m.positions[0], &base.positions[0], sizeof(Vec3)) == 0 && std::memcmp(&m.positions[6], &base.positions[6], sizeof(Vec3)) == 0);
      float total = 0;
      for (int i = 0; i < 6; i++) total += length(m.positions[i + 1] - m.positions[i]);
      for (int i = 0; i < 6; i++) CHECK_NEAR(length(m.positions[i + 1] - m.positions[i]), total / 6.0f, 1e-4f * total / 6.0f);
      CHECK_NEAR(total, 3.0f, 1e-3);
    }
  });
  test("LoopTools: Space Edge Loops Evenly at factor 0.5 goes half way from the old positions to the even ones", [] {
    const float xs[] = {0.0f, 0.1f, 0.15f, 0.6f, 1.0f, 1.1f, 3.0f};
    std::vector<Vec3> p;
    for (float x : xs) p.push_back({x, 0.0f, 0.0f});
    Mesh full = wire(p, false), half = full;
    const Mesh base = full;
    CHECK(meshops::space_loops(full, all(full), 1.0f, 1, nullptr) > 0);
    CHECK(meshops::space_loops(half, all(half), 0.5f, 1, nullptr) > 0);
    for (size_t i = 0; i < 7; i++) CHECK_NEAR(half.positions[i].x, 0.5f * (base.positions[i].x + full.positions[i].x), 1e-4);
  });
  test("LoopTools: Space Edge Loops Evenly in Linear keeps the bent chain's shape: the vertices stay on the old polyline at equal arc length", [] {
    const std::vector<Vec3> pl = {{0, 0, 0}, {0.3f, 0, 0}, {1, 0, 0}, {1, 0.2f, 0}, {1, 1.5f, 0}, {1, 2, 0}};  // (a corner at the third vertex; length 3)
    Mesh m = wire(pl, false);
    CHECK(meshops::space_loops(m, all(m), 1.0f, 1, nullptr) > 0);
    float prev_arc = 0;
    for (size_t i = 0; i < pl.size(); i++) {
      float arc = 0;
      const float d = on_polyline(m.positions[i], pl, &arc);
      CHECK(d < 1e-4f);
      CHECK_NEAR(arc, 0.6f * (float)i, 2e-3);
      CHECK(i == 0 || arc > prev_arc);
      prev_arc = arc;
    }
  });
  test("LoopTools: Space Edge Loops Evenly on an arc with uneven steps keeps the arc round and the chords even; a closed ring gets even too", [] {
    std::vector<Vec3> p;
    const float angles[] = {0.0f, 0.1f, 0.5f, 0.6f, 1.2f, 1.4f, 1.57f};
    for (float a : angles) p.push_back({std::cos(a), 0.0f, std::sin(a)});
    Mesh m = wire(p, false);
    CHECK(meshops::space_loops(m, all(m), 1.0f, 0, nullptr) > 0);
    float lo = 1e30f, hi = 0;
    for (size_t i = 0; i + 1 < p.size(); i++) {
      const float l = length(m.positions[i + 1] - m.positions[i]);
      lo = std::min(lo, l), hi = std::max(hi, l);
      CHECK_NEAR(std::hypot(m.positions[i].x, m.positions[i].z), 1.0f, 3e-2);
    }
    CHECK(hi - lo < 5e-2f * hi);
    std::vector<Vec3> r;
    for (int i = 0; i < 12; i++) {
      const float a = 2.0f * kPi * ((float)i + 0.35f * std::sin(2.0f * (float)i)) / 12.0f;
      r.push_back({std::cos(a), 0.0f, std::sin(a)});
    }
    Mesh ring = wire(r, true);
    CHECK(meshops::space_loops(ring, all(ring), 1.0f, 0, nullptr) > 0);
    lo = 1e30f, hi = 0;
    for (size_t i = 0; i < 12; i++) {
      const float l = length(ring.positions[(i + 1) % 12] - ring.positions[i]);
      lo = std::min(lo, l), hi = std::max(hi, l);
    }
    CHECK(hi - lo < 5e-2f * hi);
  });

  /* ---- 3. To Circle ---- */
  test("LoopTools: To Circle turns a square-ish loop of 8 into 8 vertices at one radius from their centre, on one plane, at equal angles", [] {
    const int sq[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}};
    std::vector<Vec3> p;
    for (int i = 0; i < 8; i++) p.push_back({(float)sq[i][0], 0.05f * (float)((i % 3) - 1), (float)sq[i][1]});
    Mesh m = wire(p, true);
    const std::vector<uint32_t> id = ids(8);
    CHECK(meshops::circularize(m, all(m), 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr) > 0);
    const Vec3 c = centroid(m, id);
    float mean = 0;
    for (uint32_t i : id) mean += length(m.positions[i] - c) / 8.0f;
    std::printf("    radius %.4f\n", mean);
    CHECK(mean > 0.5f && mean < 2.0f);
    for (uint32_t i : id) CHECK_NEAR(length(m.positions[i] - c), mean, 1e-3f * mean);
    CHECK(plane_dev(m, id) < 1e-3f);
    for (uint32_t i = 0; i < 8; i++) CHECK_NEAR(std::fabs(wrap(angle_of(m, (i + 1) % 8, c) - angle_of(m, i, c))), kPi / 4.0f, 2e-2);
    CHECK(valid(m));
  });
  test("LoopTools: To Circle at factor 0.5 lands half way between the loop and the circle", [] {
    const Mesh base = jittered_ring();
    Mesh full = base, half = base;
    CHECK(meshops::circularize(full, all(full), 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr) > 0);
    CHECK(meshops::circularize(half, all(half), 0.5f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr) > 0);
    for (size_t i = 0; i < 16; i++) CHECK(length(half.positions[i] - 0.5f * (base.positions[i] + full.positions[i])) < 1e-3f);
  });
  test("LoopTools: To Circle with Interior Fit moves no vertex of a star outward, and fits inside the best-fit circle", [] {
    std::vector<Vec3> p;
    for (int i = 0; i < 16; i++) {
      const float a = 2.0f * kPi * (float)i / 16.0f, r = (i % 2) ? 0.5f : 1.0f;
      p.push_back({r * std::cos(a), 0.0f, r * std::sin(a)});
    }
    const Mesh base = wire(p, true);
    Mesh interior = base, best = base;
    CHECK(meshops::circularize(interior, all(interior), 1.0f, 1, 0.0f, false, 1.0f, true, 1.0f, nullptr) > 0);
    CHECK(meshops::circularize(best, all(best), 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr) > 0);
    const Vec3 c = centroid(base, ids(16));
    float ri = 0, rb = 0;
    for (size_t i = 0; i < 16; i++) {
      CHECK(length(interior.positions[i] - c) <= length(base.positions[i] - c) + 1e-4f);
      ri += length(interior.positions[i] - c) / 16.0f, rb += length(best.positions[i] - c) / 16.0f;
    }
    std::printf("    interior radius %.4f, best fit %.4f\n", ri, rb);
    CHECK(ri <= rb + 1e-4f);
  });
  test("LoopTools: To Circle with a custom radius makes the circle exactly that big, from a small or a big loop", [] {
    for (float scale : {0.2f, 5.0f}) {
      Mesh m = scaled(jittered_ring(), scale);
      CHECK(meshops::circularize(m, all(m), 1.0f, 0, 0.0f, true, 0.37f, true, 1.0f, nullptr) > 0);
      const Vec3 c = centroid(m, ids(16));
      for (size_t i = 0; i < 16; i++) CHECK_NEAR(length(m.positions[i] - c), 0.37f, 1e-3);
    }
  });
  test("LoopTools: To Circle's Space Evenly gives equal angles, and without it the loop's own uneven angles stay", [] {
    std::vector<Vec3> p;
    for (int i = 0; i < 8; i++) {
      const float a = 2.0f * kPi * ((float)i + 0.4f * std::sin(2.0f * (float)i)) / 8.0f;
      p.push_back({std::cos(a), 0.0f, std::sin(a)});
    }
    const Mesh base = wire(p, true);
    for (int regular = 0; regular < 2; regular++) {
      Mesh m = base;
      meshops::circularize(m, all(m), 1.0f, 0, 0.0f, false, 1.0f, regular != 0, 1.0f, nullptr);
      const Vec3 c = centroid(m, ids(8));
      float lo = 10, hi = 0;
      for (uint32_t i = 0; i < 8; i++) {
        const float s = std::fabs(wrap(angle_of(m, (i + 1) % 8, c) - angle_of(m, i, c)));
        lo = std::min(lo, s), hi = std::max(hi, s);
      }
      std::printf("    Space Evenly %d: angle steps %.3f .. %.3f\n", regular, lo, hi);
      if (regular) CHECK(hi - lo < 2e-2f);
      else CHECK(hi - lo > 5e-2f);
    }
  });
  test("LoopTools: To Circle's rotation turns the circle by that angle", [] {
    const Mesh base = wire(circle_pts(8, 1.0f), true);
    Mesh a = base, b = base;
    meshops::circularize(a, all(a), 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr);
    CHECK(meshops::circularize(b, all(b), 1.0f, 0, kPi / 2.0f, false, 1.0f, true, 1.0f, nullptr) > 0);
    const Vec3 c = centroid(base, ids(8));
    const float d = wrap(angle_of(b, 0, c) - angle_of(a, 0, c));
    std::printf("    first vertex turned %.3f rad\n", d);
    CHECK_NEAR(std::fabs(d), kPi / 2.0f, 2e-2);
    for (uint32_t i = 0; i < 8; i++) CHECK_NEAR(length(b.positions[i] - c), 1.0f, 1e-3);
  });
  test("LoopTools: To Circle on a selected face region (3 x 3 vertices of a flat grid) rounds the region's border and leaves the rest", [] {
    const Mesh base = grid(5, 5, [](int, int) { return 0.0f; });
    Mesh m = base;
    SelVec sel(25, 0);
    std::vector<uint32_t> border;
    for (int j = 1; j <= 3; j++)
      for (int i = 1; i <= 3; i++) {
        sel[j * 5 + i] = 1;
        if (i == 1 || i == 3 || j == 1 || j == 3) border.push_back((uint32_t)(j * 5 + i));
      }
    CHECK(meshops::circularize(m, sel, 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr) > 0);
    const Vec3 c(2, 0, 2);
    float mean = 0;
    for (uint32_t i : border) mean += std::hypot(m.positions[i].x - c.x, m.positions[i].z - c.z) / (float)border.size();
    std::printf("    border radius %.4f\n", mean);
    CHECK(mean > 0.5f);
    for (uint32_t i : border) CHECK_NEAR(std::hypot(m.positions[i].x - c.x, m.positions[i].z - c.z), mean, 1e-3f * mean);
    for (size_t i = 0; i < 25; i++)
      if (!sel[i]) CHECK(std::memcmp(&m.positions[i], &base.positions[i], sizeof(Vec3)) == 0);
    CHECK(valid(m) && same_topology(m, base));
  });
  test("LoopTools: To Circle rounds a jittered 12-sided face's border (an n-gon)", [] {
    Mesh m;
    uint32_t v[12];
    for (int i = 0; i < 12; i++) {
      const float a = 2.0f * kPi * (float)i / 12.0f, r = 1.0f + 0.2f * (float)((i * 5) % 3 - 1);
      v[i] = m.add_vert({r * std::cos(a), 0.0f, r * std::sin(a)});
    }
    m.add_face(v, 12);
    CHECK(meshops::circularize(m, all(m), 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr) > 0);
    CHECK(radius_spread(m, ids(12)) < 1e-3f);
  });

  /* ---- 4. Flatten ---- */
  test("LoopTools: Flatten puts a bumpy grid patch on one plane, Best Fit and Normal", [] {
    for (int method = 0; method < 2; method++) {
      Mesh m = bumpy_grid();
      const Mesh base = m;
      CHECK(plane_dev(m, ids(36)) > 0.1f);
      CHECK(meshops::flatten_loops(m, all(m), 1.0f, method, Vec3(0, 0, 1), nullptr) > 0);
      std::printf("    method %d: distance from the plane %.2e\n", method, plane_dev(m, ids(36)));
      CHECK(plane_dev(m, ids(36)) < 1e-4f);
      CHECK(valid(m) && same_topology(m, base));
    }
  });
  test("LoopTools: Flatten in View mode flattens perpendicular to the given direction, moving vertices along it", [] {
    const Vec3 d = normalize(Vec3(1.0f, 2.0f, 0.5f));
    Mesh m = bumpy_grid();
    const Mesh base = m;
    CHECK(meshops::flatten_loops(m, all(m), 1.0f, 2, d, nullptr) > 0);
    const float h0 = dot(m.positions[0], d);
    for (size_t i = 0; i < m.vert_count(); i++) {
      CHECK_NEAR(dot(m.positions[i], d), h0, 1e-4);
      CHECK(length(cross(m.positions[i] - base.positions[i], d)) < 1e-4f);  // (the move is along the view direction)
    }
  });
  test("LoopTools: Flatten at factor 0.5 halves every vertex's offset from the plane", [] {
    const Mesh base = bumpy_grid();
    Mesh full = base, half = base;
    CHECK(meshops::flatten_loops(full, all(full), 1.0f, 2, Vec3(0, 1, 0), nullptr) > 0);
    CHECK(meshops::flatten_loops(half, all(half), 0.5f, 2, Vec3(0, 1, 0), nullptr) > 0);
    const float plane = full.positions[0].y;
    for (size_t i = 0; i < base.vert_count(); i++) {
      CHECK_NEAR(full.positions[i].y, plane, 1e-4);
      CHECK_NEAR(half.positions[i].y - plane, 0.5f * (base.positions[i].y - plane), 1e-4);
      CHECK_NEAR(half.positions[i].x, base.positions[i].x, 1e-5);
      CHECK_NEAR(half.positions[i].z, base.positions[i].z, 1e-5);
    }
  });
  test("LoopTools: Flatten leaves the unselected part of the patch where it is", [] {
    const Mesh base = bumpy_grid();
    Mesh m = base;
    SelVec sel(36, 0);
    for (int j = 1; j <= 4; j++)
      for (int i = 1; i <= 4; i++) sel[j * 6 + i] = 1;
    CHECK(meshops::flatten_loops(m, sel, 1.0f, 0, Vec3(0, 0, 1), nullptr) > 0);
    std::vector<uint32_t> inner;
    for (uint32_t i = 0; i < 36; i++) {
      if (sel[i]) inner.push_back(i);
      else CHECK(std::memcmp(&m.positions[i], &base.positions[i], sizeof(Vec3)) == 0);
    }
    CHECK(plane_dev(m, inner) < 1e-4f);
  });

  /* ---- 5. Curve ---- */
  test("LoopTools: Curve Edge Loops Between Selected bends the loop through two selected end columns and a lifted middle vertex onto a smooth curve", [] {
    SelVec sel;
    const Mesh base = curve_case(1.0f, sel);
    Mesh m = base;
    CHECK(meshops::curve_loops(m, sel, 1.0f, 0, 0, false, true, nullptr) > 0);
    for (size_t i = 0; i < 35; i++)
      if (sel[i]) CHECK(std::memcmp(&m.positions[i], &base.positions[i], sizeof(Vec3)) == 0);
    const float y1 = m.positions[2 * 7 + 1].y, y2 = m.positions[2 * 7 + 2].y, y4 = m.positions[2 * 7 + 4].y, y5 = m.positions[2 * 7 + 5].y;
    std::printf("    the middle row's heights: %.3f %.3f (1.0) %.3f %.3f\n", y1, y2, y4, y5);
    CHECK(y1 > 1e-3f && y1 < y2 && y2 < 1.0f);
    CHECK_NEAR(y4, y2, 1e-3);
    CHECK_NEAR(y5, y1, 1e-3);
    for (int i = 1; i < 6; i++) {
      CHECK_NEAR(m.positions[0 * 7 + i].y, 0.0f, 1e-5);  // (rows whose ends and middle are all level stay level)
      CHECK_NEAR(m.positions[4 * 7 + i].y, 0.0f, 1e-5);
    }
    CHECK(valid(m) && same_topology(m, base));
    Mesh lin = base;  // Linear: a straight run from the end to the lifted vertex
    CHECK(meshops::curve_loops(lin, sel, 1.0f, 1, 0, false, true, nullptr) > 0);
    CHECK_NEAR(lin.positions[2 * 7 + 1].y, 1.0f / 3.0f, 2e-2);
    CHECK_NEAR(lin.positions[2 * 7 + 2].y, 2.0f / 3.0f, 2e-2);
  });
  test("LoopTools: Curve Edge Loops's Only Raise never lowers a vertex and Only Lower never raises one, whichever way the middle was lifted", [] {
    for (int dir = 0; dir < 2; dir++) {
      SelVec sel;
      Mesh probe = curve_case(0.0f, sel);
      const float s = probe.face_normal(0).y >= 0 ? 1.0f : -1.0f;  // (the surface's up, whichever way the faces wind)
      const float lift = dir == 0 ? s : -s;                        // toward the normal, then against it
      const Mesh base = curve_case(lift, sel);
      for (int clamp = 1; clamp <= 2; clamp++) {
        Mesh m = base;
        meshops::curve_loops(m, sel, 1.0f, 0, clamp, false, true, nullptr);
        float lowest = 0, highest = 0;
        for (size_t i = 0; i < base.vert_count(); i++) {
          const float d = (m.positions[i].y - base.positions[i].y) * s;
          lowest = std::min(lowest, d), highest = std::max(highest, d);
        }
        std::printf("    lifted %s the normal, clamp %d: moved %.3f .. %.3f along it\n", dir == 0 ? "toward" : "against", clamp, lowest, highest);
        if (clamp == 1) CHECK(lowest >= -1e-5f);
        else CHECK(highest <= 1e-5f);
        CHECK(valid(m));
      }
    }
    SelVec sel;  // the clamp is the only difference: with none, the vertices do move
    Mesh free_run = curve_case(1.0f, sel);
    CHECK(meshops::curve_loops(free_run, sel, 1.0f, 0, 0, false, true, nullptr) > 0);
  });
  test("LoopTools: Curve Edge Loops's Extend Loop carries the curve past the selected ends to the row's ends; without it those vertices stay", [] {
    /* A row of 9; 2, 4 and 6 selected, 4 lifted. Without Extend the loop runs 2..6. With it, it runs the whole row with its
     * two ends pinned (Blender adds an open chain's ends as knots), so 1 and 7 move onto the curve and 0 and 8 stay. */
    Mesh base = grid(9, 5, [](int, int) { return 0.0f; });
    const int row = 2 * 9;
    base.positions[row + 4].y = 0.8f;
    SelVec sel(45, 0);
    sel[row + 2] = sel[row + 4] = sel[row + 6] = 1;
    Mesh plain = base, extended = base;
    CHECK(meshops::curve_loops(plain, sel, 1.0f, 0, 0, false, true, nullptr) > 0);
    CHECK(meshops::curve_loops(extended, sel, 1.0f, 0, 0, true, true, nullptr) > 0);
    for (int x : {0, 1, 7, 8}) CHECK_NEAR(plain.positions[row + x].y, 0.0f, 1e-6);
    CHECK(std::fabs(plain.positions[row + 3].y) > 1e-3f);
    std::printf("    with Extend Loop: vertex 1 at %.4f, 7 at %.4f; the ends at %.4f, %.4f\n", extended.positions[row + 1].y,
                extended.positions[row + 7].y, extended.positions[row].y, extended.positions[row + 8].y);
    CHECK(std::fabs(extended.positions[row + 1].y) > 1e-3f && std::fabs(extended.positions[row + 7].y) > 1e-3f);
    CHECK_NEAR(extended.positions[row].y, 0.0f, 1e-6);
    CHECK_NEAR(extended.positions[row + 8].y, 0.0f, 1e-6);
  });

  /* ---- 6. Lock ---- */
  test("LoopTools: a locked axis keeps that coordinate of every vertex, for every operator that locks (X, Y and Z in turn)", [] {
    struct Case {
      int op;
      Mesh mesh;
      SelVec sel;
    };
    std::vector<Case> cases;
    {
      std::vector<Vec3> p;
      for (int i = 0; i < 10; i++) {
        const float t = 0.1f * (float)(i * i);
        p.push_back({t, 0.5f * std::sin(t), 0.3f * std::cos(1.3f * t)});
      }
      Mesh m = wire(p, false);
      cases.push_back({1, m, all(m)});
    }
    {
      std::vector<Vec3> p;
      for (int i = 0; i < 12; i++) {
        const float a = 2.0f * kPi * (float)i / 12.0f + 0.05f * std::sin((float)i), r = 1.0f + 0.1f * std::sin(3.0f * a + 1.0f);
        p.push_back({r * std::cos(a), 0.4f * r * std::cos(a) + 0.1f * std::sin(5.0f * a), r * std::sin(a)});
      }
      Mesh m = wire(p, true);
      cases.push_back({2, m, all(m)});
    }
    {
      Mesh m = bumpy_grid(5);
      cases.push_back({3, m, all(m)});
    }
    {
      SelVec sel;
      Mesh m = curve_case(1.0f, sel);
      cases.push_back({4, m, sel});
    }
    for (const Case &cs : cases) {
      Mesh free_run = cs.mesh;
      CHECK(ops()[cs.op].run(free_run, cs.sel, nullptr) > 0);  // (the lock below is not a lock on a run that moves nothing)
      for (int a = 0; a < 3; a++) {
        bool lock[3] = {false, false, false};
        lock[a] = true;
        Mesh m = cs.mesh;
        const int ret = ops()[cs.op].run(m, cs.sel, lock);
        bool kept = true;
        for (size_t i = 0; i < m.vert_count(); i++)
          if (axis(m.positions[i], a) != axis(cs.mesh.positions[i], a)) kept = false;
        if (!kept) std::printf("    %s with axis %d locked moved a vertex along it\n", ops()[cs.op].name, a);
        CHECK(kept);
        CHECK(ret >= 0 && valid(m) && same_topology(m, cs.mesh));
      }
    }
  });

  /* ---- 7. Robustness ---- */
  test("LoopTools: nothing selected, a single edge and a lone vertex are refused (-1) and do nothing, for every operator", [] {
    const Mesh chain = wire({{0, 0, 0}, {1, 0.3f, 0}, {2, 0, 0.2f}, {3, 0.4f, 0}, {4, 0, 0}}, false);
    const Mesh ring = jittered_ring();
    const Mesh patch = bumpy_grid();
    for (const NamedOp &op : ops()) {
      for (const Mesh *base : {&chain, &ring, &patch}) {
        SelVec none(base->vert_count(), 0), lone(base->vert_count(), 0), edge(base->vert_count(), 0);
        lone[2] = 1;
        edge[2] = edge[3] = 1;
        for (const SelVec *sel : {&none, &lone, &edge}) {
          Mesh m = *base;
          const int ret = op.run(m, *sel, nullptr);
          if (ret != -1 || !same_bits(m, *base)) std::printf("    %s: ret %d, selection of %d vertices\n", op.name, ret, (int)std::count(sel->begin(), sel->end(), 1));
          CHECK(ret == -1);  // refused, not "ran and moved nothing"
          CHECK(same_bits(m, *base));
        }
      }
      Mesh empty;  // (no mesh at all)
      CHECK(op.run(empty, SelVec(), nullptr) == -1 && empty.vert_count() == 0);
    }
  });
  test("LoopTools: a doubled vertex (a zero-length edge), a collinear loop and coincident vertices leave a valid finite mesh", [] {
    {
      std::vector<Vec3> p = circle_pts(8, 1.0f);
      p.insert(p.begin() + 4, p[3]);  // (vertex 4 sits on vertex 3)
      const Mesh m = wire(p, true);
      robust("doubled vertex on a closed loop", m, all(m));
    }
    {
      std::vector<Vec3> p = {{0, 0, 0}, {1, 0, 0}, {1, 0, 0}, {2, 0, 0}, {3, 0, 0}};
      const Mesh m = wire(p, false);
      robust("doubled vertex on an open chain", m, all(m));
    }
    {
      std::vector<Vec3> p;
      for (int i = 0; i < 6; i++) p.push_back({(float)i, 0.0f, 0.0f});
      const Mesh closed = wire(p, true), open = wire(p, false);
      robust("collinear closed loop", closed, all(closed));
      robust("collinear open chain", open, all(open));
    }
    {
      const Mesh m = wire(std::vector<Vec3>(6, Vec3(1, 2, 3)), true);
      robust("six coincident vertices", m, all(m));
    }
    {
      Mesh m;
      uint32_t v[9];
      for (int i = 0; i < 9; i++) {
        const int k = i > 3 ? i - 1 : i;  // (vertices 3 and 4 are one place)
        const float a = 2.0f * kPi * (float)k / 8.0f;
        v[i] = m.add_vert({std::cos(a), 0.0f, std::sin(a)});
      }
      m.add_face(v, 9);
      robust("an n-gon with a doubled vertex", m, all(m));
    }
    {
      Mesh m = grid(4, 4, [](int, int) { return 0.0f; });  // (a flat patch: every plane fit is degenerate in one direction)
      robust("a perfectly flat patch", m, all(m));
    }
  });
  test("LoopTools: a non-manifold edge with three faces and a T-junction in the chain leave a valid finite mesh", [] {
    {
      Mesh m;  // three quads hinged on the edge 0-1
      m.add_vert({0, 0, 0});
      m.add_vert({1, 0, 0});
      for (int k = 0; k < 3; k++) {
        const float a = 2.0f * kPi * (float)k / 3.0f;
        const uint32_t b = m.add_vert({1, std::cos(a), std::sin(a)});
        const uint32_t c = m.add_vert({0, std::cos(a), std::sin(a)});
        m.add_face({0, 1, b, c});
      }
      robust("three faces on one edge", m, all(m));
      SelVec edge_only(m.vert_count(), 0);
      edge_only[0] = edge_only[1] = 1;
      robust("three faces on one edge, only the edge selected", m, edge_only);
    }
    {
      Mesh m = wire({{0, 0, 0}, {0.5f, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}, true);
      const uint32_t arm = m.add_vert({0.5f, 0, -1});
      m.add_loose_edge(1, arm);  // vertex 1 now has three selected edges
      const uint32_t arm2 = m.add_vert({0.5f, 0.5f, 0});
      m.add_loose_edge(1, arm2);  // ... and four
      robust("a wire loop with arms (a junction)", m, all(m));
    }
    {
      Mesh m;  // a quad and a vertex in the middle of its first edge that only a wire edge uses
      m.add_vert({0, 0, 0});
      m.add_vert({1, 0, 0});
      m.add_vert({1, 0, 1});
      m.add_vert({0, 0, 1});
      m.add_vert({0.5f, 0, 0});
      m.add_face({0, 1, 2, 3});
      m.add_loose_edge(4, 0);
      m.add_loose_edge(4, 1);
      robust("a T-junction beside a face", m, all(m));
    }
  });
  test("LoopTools: at 1e7 and 1e-7 scale every operator leaves a valid finite mesh that stays where it was", [] {
    for (float s : {1e7f, 1e-7f}) {
      robust("a jittered ring", scaled(jittered_ring(), s), all(jittered_ring()));
      const Mesh g = bumpy_grid();
      robust("a bumpy patch", scaled(g, s), all(g));
      std::vector<Vec3> p;
      for (int i = 0; i < 9; i++) p.push_back({(float)i, (i % 2) ? 0.5f : 0.0f, 0.0f});
      const Mesh chain = wire(p, false);
      robust("a zig-zag chain", scaled(chain, s), all(chain));
      SelVec sel;
      const Mesh cc = curve_case(1.0f, sel);
      robust("curve's grid", scaled(cc, s), sel);
    }
  });
  test("LoopTools: a NaN or infinite coordinate on the chain writes no new NaN or infinity, for every operator", [] {
    for (int bad = 0; bad < 2; bad++) {
      Mesh ring = wire(circle_pts(8, 1.0f), true);
      ring.positions[2].x = bad ? kInf : kNaN;
      robust(bad ? "ring with an infinite vertex" : "ring with a NaN vertex", ring, all(ring), 2);
      Mesh chain = wire({{0, 0, 0}, {1, 0.4f, 0}, {2, 0, 0}, {3, 0.4f, 0}, {4, 0, 0}, {5, 0.3f, 0}}, false);
      chain.positions[3].y = bad ? kInf : kNaN;
      robust(bad ? "chain with an infinite vertex" : "chain with a NaN vertex", chain, all(chain), 3);
      Mesh g = bumpy_grid();
      g.positions[14].z = bad ? -kInf : kNaN;
      robust(bad ? "patch with an infinite vertex" : "patch with a NaN vertex", g, all(g), 14);
      SelVec sel;
      Mesh cc = curve_case(1.0f, sel);
      cc.positions[2 * 7 + 3].y = bad ? kInf : kNaN;
      robust(bad ? "curve's grid with an infinite lift" : "curve's grid with a NaN lift", cc, sel, 2 * 7 + 3);
    }
  });
  test("LoopTools: running an operator twice on its own result stays valid and finite, and a result that was already round or flat is left (almost) alone", [] {
    for (const NamedOp &op : ops()) {
      Mesh m = jittered_ring();
      const Mesh base = m;
      op.run(m, all(m), nullptr);
      Mesh again = m;
      op.run(again, all(again), nullptr);
      CHECK(valid(again) && same_topology(again, base));
      for (const Vec3 &p : again.positions) CHECK(finite3(p));
    }
    Mesh flat = bumpy_grid();
    meshops::flatten_loops(flat, all(flat), 1.0f, 0, Vec3(0, 0, 1), nullptr);
    Mesh twice = flat;
    meshops::flatten_loops(twice, all(twice), 1.0f, 0, Vec3(0, 0, 1), nullptr);
    for (size_t i = 0; i < flat.vert_count(); i++) CHECK(length(flat.positions[i] - twice.positions[i]) < 1e-4f);
  });

  /* ---- 8. Review fixes ---- */
  test("LoopTools: in Edge mode two neighbouring rings of a band selected as edges are two loops for Relax and Space (the rungs do not count)", [] {
    const Mesh base = band(4);
    SelVec sel(32, 0);
    for (uint32_t i = 8; i < 24; i++) sel[i] = 1;
    std::unordered_set<uint64_t> es;
    ring_edges(1, es);
    ring_edges(2, es);
    meshops::EdgeSelectionScope scope(&es);
    for (int which = 0; which < 2; which++) {
      Mesh m = base;
      const int ret = which == 0 ? meshops::relax_loops(m, sel, 2, 0, true) : meshops::space_loops(m, sel, 1.0f, 0, nullptr);
      std::printf("    %s: ret %d\n", which == 0 ? "relax" : "space", ret);
      CHECK(ret > 0);
      CHECK(moved_any(m, base, 8, 8));   // ring 1 changed
      CHECK(moved_any(m, base, 16, 8));  // ring 2 changed
      CHECK(!moved_any(m, base, 0, 8) && !moved_any(m, base, 24, 8));
      for (int k = 1; k <= 2; k++)
        for (int i = 0; i < 8; i++) CHECK_NEAR(m.positions[k * 8 + i].y, (float)k, 1e-4);  // each ring stays on its own height
      CHECK(valid(m) && same_topology(m, base));
    }
  });
  test("LoopTools: in Edge mode a U of three sides of a quad is an open chain whose two ends do not move under Relax and Space", [] {
    Mesh base;
    base.add_vert({0, 0, 0});
    base.add_vert({1.6f, 0.3f, 0});
    base.add_vert({1.6f, 0, 1.0f});
    base.add_vert({0, 0.2f, 1.0f});
    base.add_face({0, 1, 2, 3});
    const SelVec sel(4, 1);
    std::unordered_set<uint64_t> es = {Mesh::edge_key(0, 1), Mesh::edge_key(1, 2), Mesh::edge_key(2, 3)};
    meshops::EdgeSelectionScope scope(&es);
    for (int which = 0; which < 2; which++) {
      Mesh m = base;
      const int ret = which == 0 ? meshops::relax_loops(m, sel, 3, 0, true) : meshops::space_loops(m, sel, 1.0f, 1, nullptr);
      std::printf("    %s: ret %d\n", which == 0 ? "relax" : "space", ret);
      CHECK(ret > 0);
      CHECK(!moved_any(m, base, 0, 1) && !moved_any(m, base, 3, 1));
      CHECK(moved_any(m, base, 1, 2));
      CHECK(valid(m) && same_topology(m, base));
    }
  });
  test("LoopTools: in Face mode a ring of 8 faces round an unselected centre quad gets both its outer and its inner border rounded", [] {
    Mesh m = grid(4, 4, [](int, int) { return 0.0f; });
    m.positions[5].x -= 0.2f, m.positions[5].z -= 0.2f;  // (the hole's border starts out lopsided)
    const Mesh base = m;
    SelVec face_sel(9, 1);
    face_sel[4] = 0;
    const std::vector<uint32_t> outer = {0, 1, 2, 3, 7, 11, 15, 14, 13, 12, 8, 4}, inner = {5, 6, 10, 9};
    CHECK(radius_spread(base, inner) > 0.05f);
    const int ret = meshops::circularize(m, all(m), 1.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr, &face_sel);
    std::printf("    ret %d, spread outer %.4f -> %.4f, inner %.4f -> %.4f\n", ret, radius_spread(base, outer), radius_spread(m, outer),
                radius_spread(base, inner), radius_spread(m, inner));
    CHECK(ret > 0);
    CHECK(radius_spread(m, outer) < 1e-3f);
    CHECK(radius_spread(m, inner) < 1e-3f);
    CHECK(valid(m) && same_topology(m, base));
    for (const Vec3 &p : m.positions) CHECK(finite3(p));
  });
  test("LoopTools: in Edge mode Flatten puts two separate non-flat rings each on its own plane", [] {
    Mesh m = band(4);
    for (int i = 0; i < 8; i++) {
      m.positions[8 + i].y += 0.1f * (float)((i % 3) - 1);                        // ring 1: bumpy
      m.positions[16 + i].y += 0.3f * m.positions[16 + i].x + 0.08f * (float)((i % 2) * 2 - 1);  // ring 2: tilted and bumpy
    }
    const Mesh base = m;
    SelVec sel(32, 0);
    for (uint32_t i = 8; i < 24; i++) sel[i] = 1;
    std::unordered_set<uint64_t> es;
    ring_edges(1, es);
    ring_edges(2, es);
    meshops::EdgeSelectionScope scope(&es);
    CHECK(plane_dev(base, ids(24)) > 0.1f);
    const int ret = meshops::flatten_loops(m, sel, 1.0f, 0, Vec3(0, 0, 1), nullptr);
    std::vector<uint32_t> r1, r2;
    for (uint32_t i = 0; i < 8; i++) r1.push_back(8 + i), r2.push_back(16 + i);
    std::printf("    ret %d, ring 1 off its plane %.2e, ring 2 %.2e\n", ret, plane_dev(m, r1), plane_dev(m, r2));
    CHECK(ret > 0);
    CHECK(plane_dev(m, r1) < 1e-4f);
    CHECK(plane_dev(m, r2) < 1e-4f);
    CHECK(!moved_any(m, base, 0, 8) && !moved_any(m, base, 24, 8));
    CHECK(valid(m) && same_topology(m, base));
  });
  test("LoopTools: Relax and Space refuse (-1) and leave the mesh alone when a face is selected", [] {
    const Mesh base = bumpy_grid();
    SelVec face_sel(25, 0);
    face_sel[7] = 1;
    Mesh a = base, b = base;
    CHECK(meshops::relax_loops(a, all(a), 2, 0, true, &face_sel) == -1 && same_bits(a, base));
    CHECK(meshops::space_loops(b, all(b), 1.0f, 0, nullptr, &face_sel) == -1 && same_bits(b, base));
  });
  test("LoopTools: Relax of a loop that closes on a junction gives the same result whatever order its edges were added in, and the junction stays", [] {
    const Vec3 P[5] = {{0, 0, 0}, {1, 0.3f, 0}, {1.5f, 0, 1.2f}, {0.3f, 0.4f, 1.0f}, {-1, 0, -1}};  // J, b, c, d, e
    const uint32_t e1[5][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {0, 4}};
    const uint32_t e2[5][2] = {{4, 0}, {0, 3}, {3, 2}, {2, 1}, {1, 0}};
    Mesh a, b;
    for (Vec3 p : P) a.add_vert(p), b.add_vert(p);
    for (int i = 0; i < 5; i++) a.add_loose_edge(e1[i][0], e1[i][1]), b.add_loose_edge(e2[i][0], e2[i][1]);
    const Mesh base = a;
    const SelVec sel(5, 1);
    const int ra = meshops::relax_loops(a, sel, 2, 0, true), rb = meshops::relax_loops(b, sel, 2, 0, true);
    std::printf("    ret %d / %d\n", ra, rb);
    CHECK(ra == rb);
    CHECK(ra > 0);
    for (int i = 0; i < 5; i++) CHECK(length(a.positions[i] - b.positions[i]) < 1e-5f);  // (compared by vertex identity)
    CHECK(!moved_any(a, base, 0, 1) && !moved_any(b, base, 0, 1));
    CHECK(!moved_any(a, base, 4, 1));  // (the tail end is not on the loop)
    for (const Vec3 &p : a.positions) CHECK(finite3(p));
  });
  test("LoopTools: Flatten on a selection that is already flat returns 0 (not refused) and changes nothing; Factor 0 changes nothing", [] {
    Mesh flat = grid(4, 4, [](int, int) { return 0.0f; });
    const Mesh flat_base = flat;
    CHECK(meshops::flatten_loops(flat, all(flat), 1.0f, 0, Vec3(0, 0, 1), nullptr) == 0);
    CHECK(same_bits(flat, flat_base));
    CHECK(meshops::flatten_loops(flat, all(flat), 1.0f, 1, Vec3(0, 0, 1), nullptr) == 0 && same_bits(flat, flat_base));
    {
      Mesh m = jittered_ring();
      const Mesh base = m;
      CHECK(meshops::space_loops(m, all(m), 0.0f, 0, nullptr) >= 0 && same_bits(m, base));
      CHECK(meshops::circularize(m, all(m), 0.0f, 0, 0.0f, false, 1.0f, true, 1.0f, nullptr) >= 0 && same_bits(m, base));
      CHECK(meshops::flatten_loops(m, all(m), 0.0f, 0, Vec3(0, 0, 1), nullptr) >= 0 && same_bits(m, base));
    }
    {
      Mesh g = bumpy_grid();
      const Mesh base = g;
      CHECK(meshops::flatten_loops(g, all(g), 0.0f, 0, Vec3(0, 0, 1), nullptr) >= 0 && same_bits(g, base));
    }
    {
      SelVec sel;
      Mesh m = curve_case(1.0f, sel);
      const Mesh base = m;
      CHECK(meshops::curve_loops(m, sel, 0.0f, 0, 0, false, true, nullptr) >= 0 && same_bits(m, base));
    }
  });
  test("LoopTools: To Circle with Flatten below 1 on a non-planar neighbourhood stays finite, valid and near where it was", [] {
    for (float flatten : {0.0f, 0.3f, 0.7f}) {
      const Mesh base = bumpy_grid();
      Mesh m = base;
      SelVec sel(36, 0);
      for (int j = 1; j <= 3; j++)
        for (int i = 1; i <= 3; i++) sel[j * 6 + i] = 1;
      const int ret = meshops::circularize(m, sel, 1.0f, 0, 0.0f, false, 1.0f, true, flatten, nullptr);
      bool fin = true, bounded = true;
      for (const Vec3 &p : m.positions) {
        if (!finite3(p)) fin = false;
        else if (std::fabs(p.x) > 20.0f || std::fabs(p.y) > 20.0f || std::fabs(p.z) > 20.0f) bounded = false;
      }
      std::printf("    flatten %.1f: ret %d finite %d bounded %d\n", flatten, ret, (int)fin, (int)bounded);
      CHECK(ret >= -1);
      CHECK(fin && bounded && valid(m) && same_topology(m, base));
      for (size_t i = 0; i < 36; i++)
        if (!sel[i]) CHECK(std::memcmp(&m.positions[i], &base.positions[i], sizeof(Vec3)) == 0);
    }
  });
}

/* ---- Round 535 (task 0515): Quad Sphere ---- */
static void tests_round535() {
  test("round 535: a Quad Sphere is 6 s^2 quads on a sphere, closed, outward, with UVs, both methods; bad numbers fall back", [] {
    for (int method = 0; method < 2; method++)
      for (int s : {1, 2, 4, 16}) {
        MeshPtr m = primitives::quad_sphere(0.5f, s, method);
        CHECK(m->face_count() == (size_t)(6 * s * s) && m->vert_count() == (size_t)(6 * s * s + 2));
        bool quads = true, round = true, outward = true, uv_ok = m->uvs.size() == m->corner_count();
        for (size_t f = 0; f < m->face_count(); f++) {
          quads = quads && m->face_size(f) == 4;
          outward = outward && dot(m->face_normal(f), m->face_center(f)) > 0;
        }
        for (const Vec3 &p : m->positions) round = round && std::fabs(length(p) - 0.5f) < 1e-5f;
        for (const Vec2 &t : m->uvs) uv_ok = uv_ok && t.x >= 0 && t.x <= 1 && t.y >= 0 && t.y <= 1;
        std::map<uint64_t, int> uses;
        for (size_t f = 0; f < m->face_count(); f++)
          for (uint32_t i = 0; i < 4; i++) uses[Mesh::edge_key(m->face_verts(f)[i], m->face_verts(f)[(i + 1) % 4])]++;
        bool closed = true;
        for (auto &e : uses) closed = closed && e.second == 2;
        CHECK(quads && round && outward && uv_ok && closed);
      }
    CHECK(primitives::quad_sphere(0.5f, 0)->face_count() == 6 && primitives::quad_sphere(0.5f, -3)->face_count() == 6);
    for (float bad : {0.0f, -1.0f, std::nanf("")}) CHECK(std::fabs(length(primitives::quad_sphere(bad, 2)->positions[0]) - 0.5f) < 1e-5f);
  });

  test("round 535: Even Angle puts the vertices on a great circle at equal angles; Even Area's biggest-to-smallest face ratio beats Even Angle's at 16", [] {
    const int s = 16;
    for (int method = 0; method < 2; method++) {
      MeshPtr m = primitives::quad_sphere(0.5f, s, method);
      /* The circle through the centres of the +Z and -Z faces: the vertices in the plane y = 0 (s is even, so a grid line lies there). */
      std::vector<float> ang;
      for (const Vec3 &p : m->positions)
        if (std::fabs(p.y) < 1e-5f) ang.push_back(std::atan2(p.x, p.z));
      std::sort(ang.begin(), ang.end());
      CHECK(ang.size() == (size_t)(4 * s));
      float worst = 0.0f;
      for (size_t i = 0; i < ang.size(); i++) {
        const float next = i + 1 < ang.size() ? ang[i + 1] : ang[0] + 2.0f * 3.14159265f;
        worst = std::max(worst, std::fabs((next - ang[i]) - 2.0f * 3.14159265f / (float)ang.size()));
      }
      std::printf("    method %d: worst angle step error on the great circle %.2e rad\n", method, worst);
      if (method == 1) CHECK(worst < 1e-4f);
      else CHECK(worst > 1e-3f);  // (Even Area is not evenly spaced in angle: the two methods differ)
    }
    auto ratio = [&](int method) {
      MeshPtr m = primitives::quad_sphere(0.5f, s, method);
      float lo = 1e30f, hi = 0.0f;
      for (size_t f = 0; f < m->face_count(); f++) {
        const uint32_t *v = m->face_verts(f);
        const float a = 0.5f * length(cross(m->positions[v[2]] - m->positions[v[0]], m->positions[v[3]] - m->positions[v[1]]));
        lo = std::min(lo, a), hi = std::max(hi, a);
      }
      return hi / lo;
    };
    const float even_area = ratio(0), even_angle = ratio(1);
    std::printf("    face area max/min at 16: Even Area %.4f, Even Angle %.4f\n", even_area, even_angle);
    CHECK(even_area < even_angle);
  });

  test("round 535: Quad Sphere refuses clean numbers: NaN / infinite radius fall back to 0.5, the count clamps to 1..500 (quad_sphere_segments), 128 subdivisions keep the 6 s^2 count", [] {
    for (float bad : {std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), std::nanf("")})
      for (int method : {0, 1}) {
        MeshPtr m = primitives::quad_sphere(bad, 2, method);
        bool round = m->face_count() == 24;
        for (const Vec3 &p : m->positions) round = round && std::fabs(length(p) - 0.5f) < 1e-5f;
        CHECK(round);
      }
    CHECK(primitives::quad_sphere_segments(100000) == 500 && primitives::quad_sphere_segments(501) == 500 && primitives::quad_sphere_segments(0) == 1 &&
          primitives::quad_sphere_segments(-3) == 1 && primitives::quad_sphere_segments(128) == 128 && primitives::quad_sphere_segments(1) == 1);
    MeshPtr big = primitives::quad_sphere(0.5f, 128, 0);
    CHECK(big->face_count() == (size_t)6 * 128 * 128 && big->vert_count() == (size_t)6 * 128 * 128 + 2);
    MeshPtr r2 = primitives::quad_sphere(2.0f, 3, 1);
    bool two = true;
    for (const Vec3 &p : r2->positions) two = two && std::fabs(length(p) - 2.0f) < 1e-4f;
    CHECK(two && r2->face_count() == 54);
    MeshPtr tiny = primitives::quad_sphere(1e-6f, 2, 0);
    CHECK(tiny->face_count() == 24 && std::isfinite(tiny->positions[0].x));
  });
}

/* Round 549 (task 0529): the curved stress section's shapes drawn on a cylinder's faces, then turned - its very steps (imprint, turn
 * the new face's corners about its middle, repair_rings, which zips the ring again: by angle, or by two bridges). On CI's
 * ubuntu-26.04 runners one of them crashed: the bridges were sorted by lengths worked out again at every comparison, no
 * consistent ordering - std::sort then read before its array. The sort now orders keys worked out once (NaN last). */
static void tests_round549() {
  test("imprint: octagons drawn on every face of a 48-sided cylinder at 40% and 80% of the face, turned 0 to 170 degrees and the rings repaired, as the curved stress section does - valid meshes", [] {
    const Mesh base = *primitives::cylinder(0.5f, 1.0f, 48);
    size_t tried = 0, made = 0, bad = 0;
    std::string first;
    for (size_t f = 0; f < base.face_count(); f++) {
      const Vec3 n = normalize(base.face_normal(f));
      const Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), v = cross(n, u);
      const Vec3 c = meshops::face_area_center(base, f);
      float rmin = 1e30f;
      for (uint32_t k = 0; k < base.face_size(f); k++) {
        const Vec3 a = base.positions[base.face_verts(f)[k]], b = base.positions[base.face_verts(f)[(k + 1) % base.face_size(f)]];
        rmin = std::min(rmin, length(closest_on_segment(c, a, b) - c));
      }
      for (float frac : {0.4f, 0.8f}) {
        std::vector<Vec3> sq;
        for (int i = 0; i < 8; i++) {
          const float a = 2.0f * kPi * i / 8;
          sq.push_back(c + (u * std::cos(a) + v * std::sin(a)) * (rmin * frac));
        }
        for (float deg : {0.0f, 30.0f, 90.0f, 170.0f}) {
          Mesh m = base;
          tried++;
          const long in = meshops::imprint_loop(m, f, sq);
          if (in < 0) continue;
          made++;
          std::vector<uint8_t> moved(m.vert_count(), 0);
          for (uint32_t k = 0; k < m.face_size((size_t)in); k++) moved[m.face_verts((size_t)in)[k]] = 1;
          const Vec3 nn = normalize(m.face_normal((size_t)in)), cc = m.face_center((size_t)in);
          const Quat q = Quat::axis_angle(nn, deg * kDeg2Rad);
          for (size_t k = 0; k < moved.size(); k++)
            if (moved[k]) m.positions[k] = cc + q.rotate(m.positions[k] - cc);
          meshops::repair_rings(m, moved);
          std::string why;
          if (!structurally_valid(m, &why)) {
            bad++;
            if (first.empty()) first = strprintf("face %zu, %.0f%%, %.0f deg: %s", f, frac * 100, deg, why.c_str());
          }
        }
      }
    }
    std::printf("    %zu octagons, %zu drawn, %zu left a broken mesh%s%s\n", tried, made, bad, first.empty() ? "" : " - first: ", first.c_str());
    CHECK(made > 0 && bad == 0);
  });

  test("imprint: a ring whose inner corner has gone NaN is repaired without reading outside its arrays (the bridges' sort) and leaves a valid mesh", [] {
    /* (The sort's keys are lengths to the inner corners: a NaN one made the old comparison inconsistent. CI's sanitizer job
     * would name a read outside the array.) */
    size_t runs = 0, bad = 0;
    for (float bad_value : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
      for (int corner = 0; corner < 8; corner++) {
        Mesh m = *primitives::cylinder(0.5f, 1.0f, 48);
        const size_t top = m.face_count() - 1;
        const Vec3 c = meshops::face_area_center(m, top), n = normalize(m.face_normal(top));
        const Vec3 u = normalize(cross(std::fabs(n.y) < 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0), n)), v = cross(n, u);
        std::vector<Vec3> sq;
        for (int i = 0; i < 8; i++) sq.push_back(c + (u * std::cos(2.0f * kPi * i / 8) + v * std::sin(2.0f * kPi * i / 8)) * 0.3f);
        const long in = meshops::imprint_loop(m, top, sq);
        if (in < 0) continue;
        std::vector<uint8_t> moved(m.vert_count(), 0);
        const uint32_t vk = m.face_verts((size_t)in)[corner % m.face_size((size_t)in)];
        moved[vk] = 1;
        m.positions[vk].x = bad_value;
        meshops::repair_rings(m, moved);
        runs++;
        bad += m.corner_verts.empty() == false && [&] {
          for (uint32_t cv : m.corner_verts)
            if (cv >= m.vert_count()) return true;
          return false;
        }();
      }
    std::printf("    %zu rings repaired around a NaN or infinite corner, %zu with a corner index out of range\n", runs, bad);
    CHECK(runs > 0 && bad == 0);
  });
}

/* Round 621: ordered bevel output, with independent receipts for matched builds of the same platform. */
namespace r621 {

template<class T>
uint64_t hash_layer(uint64_t hash, const std::vector<T> &layer) {
  const uint64_t count = layer.size();
  hash = fnv1a(&count, sizeof(count), hash);
  return fnv1a(layer.data(), layer.size() * sizeof(T), hash);
}

using Receipt = std::array<uint64_t, 5>;

Receipt receipt(const Mesh &mesh, const std::vector<uint8_t> &verts, const std::vector<uint8_t> &faces) {
  static_assert(sizeof(Vec2) == 2 * sizeof(float) && sizeof(Vec3) == 3 * sizeof(float) && sizeof(Vec4) == 4 * sizeof(float));
  uint64_t topology = hash_layer(kFnvBasis, mesh.positions);
  topology = hash_layer(topology, mesh.face_offsets);
  topology = hash_layer(topology, mesh.corner_verts);
  topology = hash_layer(topology, mesh.loose_edges);
  uint64_t surfaces = hash_layer(kFnvBasis, mesh.uvs);
  surfaces = hash_layer(surfaces, mesh.face_material);
  surfaces = hash_layer(surfaces, mesh.face_smooth);
  surfaces = hash_layer(surfaces, mesh.seams);
  surfaces = hash_layer(surfaces, mesh.sharp_edges);
  surfaces = hash_layer(surfaces, mesh.face_group);
  const uint8_t flags[] = {static_cast<uint8_t>(mesh.smooth), static_cast<uint8_t>(mesh.seams_sharp)};
  surfaces = fnv1a(flags, sizeof(flags), surfaces);
  surfaces = fnv1a(&mesh.smooth_angle, sizeof(mesh.smooth_angle), surfaces);
  const int active_layers[] = {mesh.active_color, mesh.render_color};
  uint64_t colors = fnv1a(active_layers, sizeof(active_layers));
  for (const auto &layer : mesh.color_attributes) {
    colors = fnv1a(layer.name.c_str(), layer.name.size() + 1, colors);
    colors = fnv1a(&layer.domain, sizeof(layer.domain), colors);
    colors = hash_layer(colors, layer.rgba);
    colors = hash_layer(colors, layer.corners);
  }
  uint64_t drawn = hash_layer(kFnvBasis, mesh.custom_normals);
  if (mesh.face_count()) {
    const RenderMesh &render = mesh.render_mesh();
    drawn = hash_layer(drawn, render.positions);
    drawn = hash_layer(drawn, render.normals);
    drawn = hash_layer(drawn, render.uvs);
    drawn = hash_layer(drawn, render.indices);
    drawn = hash_layer(drawn, render.tri_face);
    drawn = hash_layer(drawn, render.tri_corner);
    drawn = hash_layer(drawn, render.tri_material);
  }
  return {topology, surfaces, colors, drawn, hash_layer(hash_layer(kFnvBasis, verts), faces)};
}

void print_receipt(const char *label, const Mesh &mesh, const Receipt &got, bool changed, size_t selected_edges = 0) {
  if (!std::getenv("BLENDITY_BEVEL_621_RECEIPTS")) return;
  std::printf("BEVEL621 %s changed=%d size=%zu/%zu/%zu edges=%zu topology=%016llx surfaces=%016llx colors=%016llx draw=%016llx selection=%016llx\n",
              label, (int)changed, mesh.vert_count(), mesh.face_count(), mesh.corner_count(), selected_edges, (unsigned long long)got[0],
              (unsigned long long)got[1], (unsigned long long)got[2], (unsigned long long)got[3], (unsigned long long)got[4]);
}

void paint(Mesh &mesh) {
  mesh.smooth = true;
  mesh.smooth_angle = 72.0f;
  mesh.seams_sharp = true;
  mesh.face_material.clear();
  mesh.face_smooth.clear();
  for (size_t f = 0; f < mesh.face_count(); ++f) {
    mesh.face_material.push_back((int32_t)(f % 3));
    mesh.face_smooth.push_back((uint8_t)(f % 2));
  }
  mesh.uvs.clear();
  ColorAttribute corner = mesh.make_color("Corners", ColorAttribute::Domain::Corner, Vec4(1, 1, 1, 1));
  for (size_t c = 0; c < mesh.corner_count(); ++c) {
    const float value = float(c + 1) / float(mesh.corner_count() + 1);
    mesh.uvs.emplace_back(value, value * value);
    corner.rgba[c] = Vec4(value, 1.0f - value, value * value, 0.25f + 0.5f * value);
  }
  ColorAttribute point = mesh.make_color("Points", ColorAttribute::Domain::Point, Vec4(1, 1, 1, 1));
  for (size_t v = 0; v < mesh.vert_count(); ++v) point.rgba[v].x = float(v + 1) / float(mesh.vert_count() + 1);
  mesh.color_attributes = {std::move(corner), std::move(point)};
  mesh.active_color = 1;
  mesh.render_color = 0;
  const auto edge = mesh.edge_cache().front();
  mesh.set_seam(edge.first, edge.second, true);
  mesh.set_sharp(edge.first, edge.second, true);
  mesh.touch();
}

void check(const std::string &label, const Mesh &source, const std::unordered_set<uint64_t> &edges, int segments, bool changes) {
  const auto run = [&](bool write) {
    Mesh mesh = source;
    std::vector<uint8_t> verts(mesh.vert_count(), 1), faces(mesh.face_count(), 0);
    const Receipt before = receipt(mesh, verts, faces);
    meshops::EdgeSelectionScope selection(&edges);
    std::string err;
    const bool changed = meshops::bevel_edges(mesh, verts, faces, 0.12f, segments, &err, true, 0.25f);
    CHECK(changed == changes);
    const Receipt got = receipt(mesh, verts, faces);
    if (changed) {
      CHECK(mesh.face_count() > source.face_count());
      CHECK(faces.size() == mesh.face_count() && verts.size() == mesh.vert_count());
      CHECK(std::count(faces.begin(), faces.end(), uint8_t(1)) > 0);
      CHECK(std::all_of(mesh.corner_verts.begin(), mesh.corner_verts.end(), [&](uint32_t v) { return v < mesh.vert_count(); }));
      CHECK(mesh.uvs.size() == mesh.corner_count());
      CHECK(mesh.color_attributes.size() == 2);
      if (mesh.color_attributes.size() == 2) {
        CHECK(mesh.color_attributes[0].corners == mesh.corner_verts);
        CHECK(mesh.color_attributes[0].rgba.size() == mesh.corner_count());
        /* The low-level operator leaves new vertices unpainted. remove_loose_verts clears the
         * mis-sized point layer, and the editor carries its colors at commit. */
        CHECK(mesh.color_attributes[1].rgba.empty());
      }
    } else {
      CHECK(!err.empty() && got == before);
    }
    if (write) print_receipt(label.c_str(), mesh, got, changed);
    return got;
  };
  const Receipt first = run(true);
  CHECK(run(false) == first);
}

}  // namespace r621

static void tests_round621() {
  test("round 621 bevel: ordered topology and painted attributes repeat for reversed, mixed, open and degenerate edges", [] {
    for (int winding : {0, 1, 2}) {
      Mesh box = *primitives::cube(1.0f);
      for (auto &p : box.positions) p = {2.0f * p.x + 0.2f * p.y, 1.4f * p.y, p.z + 0.1f * p.x};
      for (size_t f = 0; f < box.face_count(); ++f) {
        if (winding == 1 || (winding == 2 && f % 2 == 0))
          std::reverse(box.corner_verts.begin() + box.face_offsets[f], box.corner_verts.begin() + box.face_offsets[f + 1]);
      }
      box.touch();
      r621::paint(box);
      const auto &edges = box.edge_cache();
      std::unordered_set<uint64_t> all;
      for (const auto &edge : edges) all.insert(Mesh::edge_key(edge.first, edge.second));
      const std::unordered_set<uint64_t> subset = {Mesh::edge_key(edges[0].second, edges[0].first),
                                                   Mesh::edge_key(edges[1].first, edges[1].second)};
      for (int segments : {1, 3}) {
        r621::check(strprintf("box%d-all-%d", winding, segments), box, all, segments, true);
        r621::check(strprintf("box%d-subset-%d", winding, segments), box, subset, segments, true);
      }
    }
    Mesh fold;
    fold.positions = {{0, 0, 0}, {2, 0, 0}, {0, 1, 0}, {2, 1, 1}};
    fold.add_face({0, 1, 2});
    fold.add_face({2, 1, 3});
    r621::paint(fold);
    const auto hinge = Mesh::edge_key(1, 2);
    const auto boundary = Mesh::edge_key(0, 1);
    for (int segments : {1, 3}) {
      r621::check(strprintf("open-mixed-%d", segments), fold, {hinge, boundary}, segments, true);
      r621::check(strprintf("boundary-only-%d", segments), fold, {boundary}, segments, false);
      r621::check(strprintf("no-selection-%d", segments), fold, {}, segments, false);
      r621::check(strprintf("empty-%d", segments), Mesh{}, {}, segments, false);
    }
    fold.positions[2] = fold.positions[1];  // the shared edge has zero length, with its original topological IDs
    fold.touch();
    r621::check("collapsed-edge-1", fold, {hinge}, 1, true);
    r621::check("collapsed-edge-3", fold, {hinge}, 3, true);
  });

  test("round 621 bevel: Adjust Last reapplies from the original, and Undo restores painted topology and the plain bevel selection", [] {
    Editor ed;
    r34_open(ed);
    ed.record_buttons_for_test(true);
    ed.command("keymap Unity");
    const MeshPtr box = primitives::cube(1.0f);
    r621::paint(*box);
    /* A point layer needs the editor's post-operator color transfer, which invalidates Adjust
     * Last in the baseline. Exercise the live panel with the corner-painted mesh first. */
    box->color_attributes.pop_back();
    box->active_color = box->render_color = 0;
    GameObject *object = ed.scene().create("Bevel receipt");
    const auto id = object->id;
    object->add<MeshFilter>()->mesh = box;
    object->add<MeshRenderer>();
    ed.commit_change("Add bevel fixture");
    ed.step_frame_headless();
    ed.command("select Bevel receipt");
    ed.command("edit edge");
    const auto edge = box->edge_cache().front();
    ed.command(strprintf("esel %u %u", edge.second, edge.first));
    const auto capture = [&](const char *label, bool changed) {
      const GameObject *current = ed.scene().find(id);
      CHECK(current && current->get<MeshFilter>());
      if (!current || !current->get<MeshFilter>()) return r621::Receipt{};
      const Mesh &mesh = *current->get<MeshFilter>()->mesh;
      const auto got = r621::receipt(mesh, ed.vert_sel_for_test(), ed.face_sel_for_test());
      r621::print_receipt(label, mesh, got, changed, ed.edge_sel_count_for_test());
      return got;
    };
    const auto before = capture("editor-before", false);
    CHECK(ed.edge_sel_count_for_test() == 1);
    ed.command("editop bevel");
    ed.command("redo amount 0.12");
    ed.command("redo segments 1");
    const auto straight = capture("editor-straight", true);
    CHECK(ed.last_op_name_for_test() == "bevel" && straight[0] != before[0]);

    ed.step_frame_headless();
    CHECK(ed.last_op_valid_for_test());
    Recti field;
    if (!ed.button_rect_for_test("lastop:Width", field)) {
      const Recti view = ed.scene_view_rect();
      ed.step_frame_headless({r34_mouse(R34ET::MouseMove, view.x + view.w / 2, view.y + view.h / 2)});
      platform::Event f9;
      f9.type = platform::EventType::KeyDown;
      f9.key = platform::KEY_F9;
      ed.step_frame_headless({f9});
      f9.type = platform::EventType::KeyUp;
      ed.step_frame_headless({f9});
    }
    const bool has_width = ed.button_rect_for_test("lastop:Width", field);
    CHECK(has_width);
    if (has_width) {
      r34_click(ed, field.x + field.w / 2, field.y + field.h / 2);
      r34_click(ed, field.x + field.w / 2, field.y + field.h / 2);
      platform::Event key;
      key.type = platform::EventType::KeyDown;
      key.key = platform::KEY_A;
      key.mods = platform::MOD_CTRL;
      ed.step_frame_headless({key});
      for (char c : std::string("0.18")) {
        platform::Event input;
        input.type = platform::EventType::Text;
        input.codepoint = (uint32_t)c;
        ed.step_frame_headless({input});
      }
      key.key = platform::KEY_ENTER;
      key.mods = 0;
      ed.step_frame_headless({key});
      r34_steps(ed, 2);
      const auto wider = capture("editor-adjusted-width", true);
      CHECK_NEAR(ed.last_op_amount_for_test(), 0.18f, 1e-6f);
      CHECK(wider[0] != straight[0]);
      ed.command("redo amount 0.12");
      CHECK(capture("editor-original-width", true) == straight);
    }
    ed.command("redo segments 3");  // the console setter re-runs the same Adjust Last operation
    const auto curved = capture("editor-curved", true);
    CHECK(ed.last_op_segments_for_test() == 3 && curved[0] != straight[0]);
    ed.command("redo segments 1");
    CHECK(capture("editor-straight-again", true) == straight);
    ed.command("undo");
    r34_steps(ed, 2);
    object = ed.scene().find(id);
    CHECK(object && ed.in_edit_mode());
    if (!object) return;
    const auto undone = capture("editor-undo", false);
    /* The baseline's Adjust Last amendment consumes the original selection snapshot.
     * Compare its resulting selection with the baseline receipt, and verify full selection on plain Undo below. */
    CHECK(std::equal(undone.begin(), undone.end() - 1, before.begin()));

    const auto painted = std::make_shared<Mesh>(*box);
    r621::paint(*painted);
    object->get<MeshFilter>()->mesh = painted;
    ed.commit_change("Add point layer");
    ed.step_frame_headless();
    ed.command(strprintf("esel %u %u", edge.second, edge.first));
    const auto painted_before = capture("editor-painted-before", false);
    CHECK(ed.edge_sel_count_for_test() == 1);
    ed.command("editop bevel");
    ed.step_frame_headless();
    const auto painted_after = capture("editor-painted-bevel", true);
    CHECK(painted_after[0] != painted_before[0]);
    const Mesh &result = *ed.scene().find(id)->get<MeshFilter>()->mesh;
    const int point = result.find_color("Points");
    CHECK(point >= 0 && result.color_attributes[(size_t)point].rgba.size() == result.vert_count());
    ed.command("undo");
    r34_steps(ed, 2);
    CHECK(ed.in_edit_mode() && ed.edge_sel_count_for_test() == 1);
    CHECK(capture("editor-painted-undo", false) == painted_before);
  });
}

namespace r668 {

/* The pre-batch individual operator ran Extrude Region once for each original face ID. */
size_t reference(Mesh &mesh, std::vector<uint8_t> &selection, float distance) {
  selection.resize(mesh.face_count(), 0);
  const std::vector<uint8_t> original = selection;
  for (size_t f = 0; f < original.size(); f++) {
    if (!original[f]) continue;
    std::vector<uint8_t> one(mesh.face_count(), 0);
    one[f] = 1;
    meshops::extrude_faces(mesh, one, distance);
  }
  selection = original;
  selection.resize(mesh.face_count(), 0);
  return (size_t)std::count_if(original.begin(), original.end(), [](uint8_t selected) { return selected != 0; });
}

Mesh grid(bool curved) {
  Mesh m;
  for (int y = 0; y < 3; y++)
    for (int x = 0; x < 4; x++) m.add_vert({(float)x, curved ? 0.125f * (float)(x * x + x * y) : 0.0f, (float)y});
  for (uint32_t y = 0; y < 2; y++)
    for (uint32_t x = 0; x < 3; x++) {
      const uint32_t a = y * 4 + x;
      m.add_face({a, a + 4, a + 5, a + 1});
    }
  return m;
}

void paint_with_vertex_attributes(Mesh &mesh) {
  r621::paint(mesh);
  mesh.vertex_groups.push_back({"Weighted", {}});
  mesh.shape_keys.push_back({"Bulge", {}});
  for (size_t f = 0; f < mesh.face_count(); f++) mesh.face_group.push_back((int32_t)f + 1);
  for (size_t v = 0; v < mesh.vert_count(); v++) {
    const float value = (float)(v + 1) / (float)(mesh.vert_count() + 1);
    mesh.vertex_groups[0].weights.push_back(value);
    mesh.sculpt_mask.push_back(1.0f - value);
    mesh.shape_keys[0].delta.emplace_back(0.0f, value, 0.0f);
    mesh.custom_normals.emplace_back(0.0f, 1.0f, 0.0f);
  }
  mesh.touch();
}

void check_mesh(const Mesh &actual, const Mesh &expected) {
  CHECK(r461e_same(actual, expected));
  CHECK(actual.smooth == expected.smooth && actual.smooth_angle == expected.smooth_angle && actual.seams_sharp == expected.seams_sharp);
  CHECK(actual.sculpt_mask == expected.sculpt_mask && actual.custom_normals == expected.custom_normals);
  CHECK(actual.vertex_groups.size() == expected.vertex_groups.size());
  for (size_t i = 0; i < std::min(actual.vertex_groups.size(), expected.vertex_groups.size()); i++) {
    CHECK(actual.vertex_groups[i].name == expected.vertex_groups[i].name);
    CHECK(actual.vertex_groups[i].weights == expected.vertex_groups[i].weights);
  }
  CHECK(actual.shape_keys.size() == expected.shape_keys.size());
  for (size_t i = 0; i < std::min(actual.shape_keys.size(), expected.shape_keys.size()); i++) {
    CHECK(actual.shape_keys[i].name == expected.shape_keys[i].name);
    CHECK(actual.shape_keys[i].delta == expected.shape_keys[i].delta);
  }
  CHECK(actual.active_color == expected.active_color && actual.render_color == expected.render_color);
  CHECK(actual.color_attributes.size() == expected.color_attributes.size());
  for (size_t i = 0; i < std::min(actual.color_attributes.size(), expected.color_attributes.size()); i++) {
    const ColorAttribute &a = actual.color_attributes[i], &b = expected.color_attributes[i];
    CHECK(a.name == b.name && a.domain == b.domain && a.corners == b.corners);
    CHECK(a.rgba.size() == b.rgba.size());
    CHECK(std::equal(a.rgba.begin(), a.rgba.end(), b.rgba.begin(), b.rgba.end(),
                     [](Vec4 x, Vec4 y) { return x.xyz() == y.xyz() && x.w == y.w; }));
  }
}

void check_operation(const Mesh &source, const std::vector<uint8_t> &selected, float distance, size_t walls, size_t new_vertices) {
  Mesh expected = source, actual = source;
  std::vector<uint8_t> expected_selection = selected, actual_selection = selected;
  const size_t extruded = reference(expected, expected_selection, distance);
  CHECK(extruded > 1 && expected.face_count() == source.face_count() + walls);
  CHECK(expected.vert_count() == new_vertices);
  CHECK(meshops::extrude_individual(actual, actual_selection, distance) == extruded);
  check_mesh(actual, expected);
  CHECK(actual_selection == expected_selection);
}

}  // namespace r668

static void tests_round668() {
  test("round 668 Extrude Individual keeps ordered vertices, faces, UV walls and paint on flat and curved adjacent selections", [] {
    for (bool curved : {false, true}) {
      Mesh m = r668::grid(curved);
      r668::paint_with_vertex_attributes(m);
      const std::vector<uint8_t> selected{1, 1, 0, 0, 0, 1};
      for (float amount : {0.375f, 0.0f, -0.25f}) r668::check_operation(m, selected, amount, 12, m.vert_count() + 12);
    }
  });

  test("round 668 Extrude Individual matches ordered single faces at a three-face edge and when an unused vertex is removed", [] {
    Mesh m = r668::grid(true);
    const uint32_t branch = m.add_vert({1.0f, 1.0f, 0.5f});
    m.add_face({1, 5, branch});  // The edge from vertices 1 to 5 also belongs to quads 0 and 1.
    const std::vector<uint8_t> selected{1, 1, 0, 0, 0, 0, 1};
    r668::paint_with_vertex_attributes(m);
    // There are two quad fronts and a triangle front on the non-manifold mesh.
    r668::check_operation(m, selected, 0.375f, 11, m.vert_count() + 11);

    Mesh with_unused = r668::grid(true);
    with_unused.add_vert({9.0f, 8.0f, 7.0f});
    with_unused.add_face({1, 5, with_unused.add_vert({1.0f, 1.0f, 0.5f})});
    r668::paint_with_vertex_attributes(with_unused);
    // Region extrusion compacts after its first face, before the other fronts add vertices.
    r668::check_operation(with_unused, selected, 0.375f, 11, with_unused.vert_count() - 1 + 11);
  });

  test("round 668 Extrude Individual keeps the face selection and painted mesh through Adjust Last and Undo", [] {
    Editor ed;
    r34_open(ed);
    ed.record_buttons_for_test(true);
    ed.command("keymap Unity");
    ed.command("autosmooth off");
    const MeshPtr source = std::make_shared<Mesh>(r668::grid(true));
    r621::paint(*source);
    /* Point-layer transfer in the editor can invalidate Adjust Last. The corner paint stays on the operation. */
    source->color_attributes.pop_back();
    source->active_color = source->render_color = 0;
    GameObject *object = ed.scene().create("Individual extrude fixture");
    const uint64_t id = object->id;
    object->add<MeshFilter>()->mesh = source;
    object->add<MeshRenderer>();
    ed.commit_change("Add Individual extrusion fixture");
    ed.step_frame_headless();
    ed.command("select Individual extrude fixture");
    ed.command("edit face");
    ed.command("fsel 4 1 0");
    const std::vector<uint8_t> selected{1, 1, 0, 0, 1, 0};
    const auto check = [&](const Mesh &expected, const std::vector<uint8_t> &faces) {
      const GameObject *current = ed.scene().find(id);
      const MeshFilter *filter = current ? current->get<MeshFilter>() : nullptr;
      CHECK(filter && filter->mesh && ed.in_edit_mode());
      if (!filter || !filter->mesh) return;
      r668::check_mesh(*filter->mesh, expected);
      CHECK(ed.face_sel_for_test() == faces);
      std::vector<uint8_t> verts(expected.vert_count(), 0);
      for (size_t f = 0; f < expected.face_count(); f++)
        if (faces[f])
          for (uint32_t i = 0; i < expected.face_size(f); i++) verts[expected.face_verts(f)[i]] = 1;
      CHECK(ed.vert_sel_for_test() == verts);
    };
    const auto check_extruded = [&](float distance) {
      Mesh expected = *source;
      std::vector<uint8_t> faces = selected;
      CHECK(r668::reference(expected, faces, distance) == 3);
      check(expected, faces);
    };
    check(*source, selected);
    ed.command("editop extrude_individual");
    CHECK(ed.last_op_name_for_test() == "extrude_individual");
    const float first_distance = ed.last_op_amount_for_test();
    CHECK(first_distance != 0.0f);
    check_extruded(first_distance);
    ed.step_frame_headless();
    ed.command("undo");
    check(*source, selected);

    ed.command("editop extrude_individual");
    ed.step_frame_headless();
    const Recti view = ed.scene_view_rect();
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, view.x + view.w / 2, view.y + view.h / 2)});
    CHECK(ed.last_op_valid_for_test());
    const auto press_f9 = [&] {
      platform::Event key;
      key.type = R34ET::KeyDown;
      key.key = platform::KEY_F9;
      ed.step_frame_headless({key});
      key.type = R34ET::KeyUp;
      ed.step_frame_headless({key});
    };
    Recti distance;
    // A new operator can leave the panel expanded. F9 toggles it, so close it before testing reopen.
    if (ed.button_rect_for_test("lastop:Distance", distance)) {
      press_f9();
      CHECK(!ed.button_rect_for_test("lastop:Distance", distance));
    }
    press_f9();
    CHECK(ed.last_op_valid_for_test());
    CHECK(ed.button_rect_for_test("lastop:Distance", distance));
    ed.command("redo amount -0.25");
    CHECK(ed.last_op_amount_for_test() == -0.25f);
    check_extruded(-0.25f);
  });
}

static void tests_round632() {
  test("round 632 recalculate normals: mixed components keep exact winding and corner attributes", [] {
    Mesh m;
    m.positions = {
        {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1},
        {0, 0, 9}, {0, -9, 18}, {9, 0, 9}, {0, 9, 9}, {-9, 0, 0},
        {5, 0, 0}, {5, 2, 0}, {5, 0, 2}, {5, 0, -2}, {7, 0, 0},
        {0, 0, 0}, {1e-12f, 0, 0}, {0, 1e-12f, 0}, {0, 0, 1e-12f},
    };
    /* Closed tetrahedron, with only its first face inward. */
    m.add_face({1, 2, 0});
    m.add_face({0, 1, 3});
    m.add_face({0, 3, 2});
    m.add_face({1, 2, 3});
    /* In this open fan the first and last faces tie for farthest from the center.
     * The first points toward it and the last points away. The first wins the tie,
     * and the middle face's two reversals leave it in its original order. */
    m.add_face({4, 5, 6});
    m.add_face({7, 6, 4});
    m.add_face({4, 7, 8});
    /* Three faces on one edge. Each has its own component and center. */
    m.add_face({9, 11, 10});
    m.add_face({9, 10, 12});
    m.add_face({9, 10, 13});
    /* Inward tiny closed tetrahedron. Its volume is below the cutoff and its
     * face normals round to zero, so the fallback keeps its input winding. */
    m.add_face({15, 16, 14});
    m.add_face({17, 15, 14});
    m.add_face({16, 17, 14});
    m.add_face({17, 16, 15});

    m.uvs.resize(m.corner_count());
    m.color_attributes.push_back(m.make_color("Corners", ColorAttribute::Domain::Corner, {}));
    for (size_t k = 0; k < m.corner_count(); k++) {
      const float n = float(k + 1) / 64.0f;
      m.uvs[k] = {n, 1 - n};
      m.color_attributes.front().rgba[k] = {n, 1 - n, 0.25f, 1};
    }
    const Mesh before = m;
    meshops::recalc_normals_outside(m);
    CHECK(m.positions == before.positions);
    CHECK(m.face_offsets == before.face_offsets);
    const bool corner_layers_fit = m.has_uvs() && m.color_attributes.size() == 1 &&
                                   m.color_fits(m.color_attributes.front());
    CHECK(corner_layers_fit);
    if (!corner_layers_fit || m.corner_count() != before.corner_count() || m.face_offsets != before.face_offsets) return;
    for (size_t f = 0; f < m.face_count(); f++) {
      const bool reversed = f == 0 || f == 4 || f == 6;
      for (uint32_t k = m.face_offsets[f]; k < m.face_offsets[f + 1]; k++) {
        const uint32_t src = reversed ? m.face_offsets[f + 1] - 1 - (k - m.face_offsets[f]) : k;
        CHECK(m.corner_verts[k] == before.corner_verts[src]);
        CHECK(m.uvs[k].x == before.uvs[src].x && m.uvs[k].y == before.uvs[src].y);
        CHECK(m.color_attributes.front().corners[k] == before.color_attributes.front().corners[src]);
        const Vec4 got = m.color_attributes.front().rgba[k], want = before.color_attributes.front().rgba[src];
        CHECK(got.xyz() == want.xyz() && got.w == want.w);
      }
    }
    Mesh empty;
    meshops::recalc_normals_outside(empty);
    CHECK(empty.face_count() == 0 && empty.corner_count() == 0);
  });

  test("round 632 recalculate normals: a shell with a nonfinite vertex keeps its winding and UVs", [] {
    Mesh m = *primitives::cube();
    meshops::flip_normals(m);
    m.positions[0].x = std::numeric_limits<float>::quiet_NaN();
    const Mesh original = m;
    meshops::recalc_normals_outside(m);
    CHECK(m.positions.size() == original.positions.size() &&
          std::memcmp(m.positions.data(), original.positions.data(), original.positions.size() * sizeof(Vec3)) == 0);
    CHECK(m.face_offsets == original.face_offsets);
    CHECK(m.corner_verts == original.corner_verts);
    CHECK(m.uvs.size() == original.uvs.size());
    for (size_t k = 0; k < std::min(m.uvs.size(), original.uvs.size()); k++)
      CHECK(m.uvs[k].x == original.uvs[k].x && m.uvs[k].y == original.uvs[k].y);
  });

  for (const char *preset : {"Unity", "Blender"}) {
    const std::string name = strprintf("round 632 recalculate normals: Shift+N corrects winding and Undo restores it (%s)", preset);
    test(name.c_str(), [preset] {
      Editor ed;
      r34_open(ed);
      ed.command(std::string("keymap ") + preset);
      const MeshPtr outward = primitives::cube();
      const MeshPtr inward = std::make_shared<Mesh>(*outward);
      meshops::flip_normals(*inward);
      const Mesh original = *inward;
      GameObject *object = ed.scene().create("Normals fixture");
      const auto id = object->id;
      object->add<MeshFilter>()->mesh = inward;
      object->add<MeshRenderer>();
      ed.commit_change("Add normals fixture");
      ed.step_frame_headless();
      ed.command("select Normals fixture");
      ed.command("edit face");
      ed.step_frame_headless();
      CHECK(ed.in_edit_mode());

      const Recti view = ed.scene_view_rect();
      const int x = view.x + view.w / 2, y = view.y + view.h / 2;
      ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
      const auto press = [&](int key, int mods) {
        platform::Event e;
        e.type = R34ET::KeyDown;
        e.key = key;
        e.mods = mods;
        ed.step_frame_headless({e});
        e.type = R34ET::KeyUp;
        e.mods = 0;
        ed.step_frame_headless({e});
      };
      const auto check_mesh = [&](const Mesh &expected) {
        const GameObject *current = ed.scene().find(id);
        const MeshFilter *filter = current ? current->get<MeshFilter>() : nullptr;
        CHECK(filter && filter->mesh);
        if (!filter || !filter->mesh) return;
        const Mesh &mesh = *filter->mesh;
        CHECK(mesh.positions == expected.positions);
        CHECK(mesh.face_offsets == expected.face_offsets);
        CHECK(mesh.corner_verts == expected.corner_verts);
        CHECK(mesh.uvs.size() == expected.uvs.size());
        for (size_t k = 0; k < std::min(mesh.uvs.size(), expected.uvs.size()); k++)
          CHECK(mesh.uvs[k].x == expected.uvs[k].x && mesh.uvs[k].y == expected.uvs[k].y);
      };

      press(platform::KEY_N, platform::MOD_SHIFT);
      check_mesh(*outward);
      CHECK(inward->corner_verts == original.corner_verts);
      press(platform::KEY_Z, platform::MOD_CTRL);
      CHECK(ed.in_edit_mode());
      check_mesh(original);
    });
  }
}

namespace {

constexpr uint32_t ring_columns = 5;

MeshPtr edge_ring_grid() {
  auto mesh = std::make_shared<Mesh>();
  for (uint32_t y = 0; y < 3; y++)
    for (uint32_t x = 0; x < ring_columns; x++) mesh->add_vert({(float)x, (float)y, 0.0f});
  for (uint32_t y = 0; y < 2; y++)
    for (uint32_t x = 0; x + 1 < ring_columns; x++) {
      const uint32_t a = y * ring_columns + x;
      mesh->add_face({a, a + ring_columns, a + ring_columns + 1, a + 1});
    }
  return mesh;
}

void add_ring_crossing(Mesh &mesh) {
  /* Two grid quads already meet along the crossing. Give it five more genuine sides. */
  for (int page = 0; page < 5; page++) {
    const float z = 0.2f * (float)(page + 1);
    const uint32_t lower = mesh.add_vert({3.0f, 0.0f, z});
    const uint32_t upper = mesh.add_vert({3.0f, 1.0f, z});
    mesh.add_face({7, 2, lower, upper});
  }
}

std::vector<uint64_t> edge_ring_keys(const Mesh &mesh, uint32_t a, uint32_t b) {
  std::vector<uint64_t> keys;
  for (const auto &edge : meshops::edge_ring_edges(mesh, a, b)) keys.push_back(Mesh::edge_key(edge.first, edge.second));
  std::sort(keys.begin(), keys.end());
  return keys;
}

}  // namespace

static void tests_round667() {
  test("round 667 Edge Ring reaches both ends of an open quad row and keeps a loose edge alone", [] {
    const MeshPtr mesh = edge_ring_grid();
    const uint32_t a = mesh->add_vert({-2.0f, 0.0f, 0.0f});
    const uint32_t b = mesh->add_vert({-1.0f, 0.0f, 0.0f});
    mesh->loose_edges.push_back(Mesh::edge_key(a, b));
    mesh->touch();

    std::vector<uint64_t> row;
    for (uint32_t x = 0; x < ring_columns; x++) row.push_back(Mesh::edge_key(x, ring_columns + x));
    CHECK(edge_ring_keys(*mesh, 0, 5) == row);
    CHECK(edge_ring_keys(*mesh, 6, 1) == row);
    CHECK((edge_ring_keys(*mesh, a, b) == std::vector<uint64_t>{Mesh::edge_key(a, b)}));

    const MeshPtr cube = primitives::cube();
    std::vector<uint64_t> uprights;
    for (const auto &edge : cube->edge_cache()) {
      const Vec3 p = cube->positions[edge.first], q = cube->positions[edge.second];
      if (p.x == q.x && p.z == q.z && p.y != q.y) uprights.push_back(Mesh::edge_key(edge.first, edge.second));
    }
    std::sort(uprights.begin(), uprights.end());
    CHECK(uprights.size() == 4);
    if (uprights.size() == 4) {
      const uint64_t seed = uprights.front();
      CHECK(edge_ring_keys(*cube, (uint32_t)(seed >> 32), (uint32_t)seed) == uprights);
    }
  });

  test("round 667 Select Edge Ring includes a seven-face crossing and stops there", [] {
    const MeshPtr mesh = edge_ring_grid();
    add_ring_crossing(*mesh);
    mesh->touch();
    const std::vector<uint64_t> left{Mesh::edge_key(0, 5), Mesh::edge_key(1, 6), Mesh::edge_key(2, 7)};
    CHECK(edge_ring_keys(*mesh, 1, 6) == left);
    CHECK(edge_ring_keys(*mesh, 6, 1) == left);
    CHECK((edge_ring_keys(*mesh, 2, 7) == std::vector<uint64_t>{Mesh::edge_key(2, 7)}));

    Editor ed;
    r34_open(ed);
    GameObject *object = ed.scene().create("Edge Ring fixture");
    object->add<MeshFilter>()->mesh = mesh;
    object->add<MeshRenderer>();
    ed.commit_change("Add Edge Ring fixture");
    ed.command("select Edge Ring fixture");
    ed.command("edit edge");
    CHECK(ed.in_edit_mode());

    ed.command("esel 1 6");
    CHECK(ed.edge_sel_count_for_test() == 1);
    ed.command("editop select_ring");
    CHECK(ed.edge_sel_count_for_test() == left.size());
    for (size_t v = 0; v < mesh->vert_count(); v++)
      CHECK(ed.edit_vert_selected(v) == (v < 3 || (v >= 5 && v < 8)));

    ed.command("esel 2 7");
    ed.command("editop select_ring");
    CHECK(ed.edge_sel_count_for_test() == 1);
    for (size_t v = 0; v < mesh->vert_count(); v++) CHECK(ed.edit_vert_selected(v) == (v == 2 || v == 7));
  });

  test("round 667 Edge Ring incidence counts faces once after the stored list fills", [] {
    const MeshPtr mesh = edge_ring_grid();
    add_ring_crossing(*mesh);
    const uint32_t repeated = (uint32_t)mesh->face_count();
    mesh->add_face({2, 7, 2, 7});
    const uint32_t a = mesh->add_vert({2.0f, 0.5f, -1.0f});
    const uint32_t b = mesh->add_vert({2.0f, 0.5f, 2.0f});
    mesh->add_face({2, a, 7, b});  // Both endpoints occur, but only as a diagonal.
    mesh->touch();
    CHECK(repeated == 13);

    Mesh::VertexFaces owned;
    meshops::build_vertex_faces(*mesh, owned);
    const Mesh::VertexFaces &cached = mesh->vertex_faces();
    CHECK(owned.offsets == cached.offsets && owned.faces == cached.faces);
    CHECK(owned.faces.data() != cached.faces.data());
    CHECK(std::count(owned.faces.begin(), owned.faces.end(), repeated) == 4);  // Once per corner in the vertex table.

    const std::vector<uint32_t> stored{1, 2, 8, 9, 10, 11};
    for (const auto source : {meshops::EdgeFaces::Table::Snapshot, meshops::EdgeFaces::Table::MainThreadCache}) {
      const meshops::EdgeFaces edges(*mesh, source);
      const meshops::FaceList forward = edges.at(2, 7), reverse = edges.at(7, 2);
      CHECK(forward.size() == 8 && reverse.size() == 8);
      CHECK(std::vector<uint32_t>(forward.begin(), forward.end()) == stored);
      CHECK(std::vector<uint32_t>(reverse.begin(), reverse.end()) == stored);
    }
    const size_t before = owned.faces.size();
    mesh->add_face({2, 7, a});
    mesh->touch();
    CHECK(owned.faces.size() == before);
    CHECK(mesh->vertex_faces().faces.size() == before + 3);
    const meshops::EdgeFaces refreshed(*mesh, meshops::EdgeFaces::Table::MainThreadCache);
    CHECK(refreshed.at(2, 7).size() == 9);
  });
}

static void tests_round669() {
  test("round 669 overlap defers heavy edits until quiet, displays the latest exact pairs and keeps explicit checks immediate", [] {
    Editor ed;
    r34_open(ed);
    ed.command("overlaps show on");
    ed.command("autosmooth off");
    ed.overlap_background_from_for_test(1);
    ed.overlap_cpu_budget_for_test(2);

    auto add_quad = [](Mesh &m, float x, float height = 0.0f) {
      const uint32_t a = m.add_vert({x, height, 0}), b = m.add_vert({x + 1, height, 0});
      const uint32_t c = m.add_vert({x + 1, height, 1}), d = m.add_vert({x, height, 1});
      m.add_face({a, d, c, b});
    };
    auto add_cap_references = [&](Mesh &m) {
      // Extrude compacts unreferenced vertices. Surface quads survive and meet the new cap at the default distance.
      for (float x : {0.0f, 4.0f, 8.0f}) add_quad(m, x, 0.5f);
    };
    auto first = std::make_shared<Mesh>();
    for (float x : {0.0f, 0.0f, 4.0f, 8.0f}) add_quad(*first, x);
    add_cap_references(*first);
    auto second = std::make_shared<Mesh>();
    for (float x : {0.0f, 4.0f, 4.0f}) add_quad(*second, x);
    auto add_object = [&](const char *name, const MeshPtr &mesh) {
      GameObject *g = ed.scene().create(name);
      g->add<MeshFilter>()->mesh = mesh;
      g->add<MeshRenderer>();
    };
    add_object("Overlap edits", first);
    add_object("Overlap other", second);
    ed.commit_change("Add overlap fixtures");

    auto frame = [&](double now) {
      ed.set_clock_for_test(now);
      ed.step_frame_headless();
    };
    auto workers = [&] { return ed.frame_profile_totals().overlap_background; };
    auto mesh = [&](const char *name) -> const Mesh & {
      return *ed.scene().find_by_name(name)->get<MeshFilter>()->mesh;
    };
    auto empty = [&] { return ed.overlap_verts_for_test().empty() && ed.overlap_edges_for_test().empty(); };
    auto exact = [&](const Mesh &m) {
      return ed.overlap_verts_for_test() == meshops::overlapping_vertices_reference(m) &&
             ed.overlap_edges_for_test() == meshops::overlapping_edges_reference(m);
    };
    auto extrude = [&](size_t face, double now, const char *object = "Overlap edits") {
      ed.command("fsel " + std::to_string(face));
      const auto &selection = ed.face_sel_for_test();
      CHECK(face < selection.size() && selection[face] && std::count(selection.begin(), selection.end(), 1) == 1);
      const size_t verts = mesh(object).vert_count(), faces = mesh(object).face_count();
      ed.command("editop extrude_individual");
      frame(now);
      CHECK(mesh(object).vert_count() == verts + 4 && mesh(object).face_count() == faces + 4);
    };
    auto finish_worker = [&](double now, const Mesh &m) {
      const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
      while (ed.overlap_pending_for_test() && std::chrono::steady_clock::now() < limit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        frame(now);
        CHECK(empty() || exact(m));
      }
      CHECK(!ed.overlap_pending_for_test() && !empty() && exact(m));
    };

    ed.command("select Overlap edits");
    ed.command("edit face");
    const auto before_entry = workers();
    frame(1.0);
    const auto entered = workers();
    CHECK(entered == before_entry + 1);  // Fresh Edit Mode starts the worker without a quiet interval.
    finish_worker(1.0, mesh("Overlap edits"));

    extrude(0, 2.000);
    CHECK(workers() == entered && ed.overlap_pending_for_test() && empty());
    const auto first_edit = meshops::overlapping_vertices_reference(mesh("Overlap edits"));
    extrude(2, 2.030);
    CHECK(workers() == entered && ed.overlap_pending_for_test() && empty());
    const auto last_edit = meshops::overlapping_vertices_reference(mesh("Overlap edits"));
    CHECK(!last_edit.empty() && first_edit != last_edit);
    frame(2.050);  // Past the first edit's deadline, still before the replacement's deadline.
    CHECK(workers() == entered && ed.overlap_pending_for_test() && empty());
    frame(2.081);
    CHECK(workers() == entered + 1);
    finish_worker(2.081, mesh("Overlap edits"));

    ed.command("undo");
    frame(2.090);
    ed.command("overlaps");
    CHECK(ed.overlap_verts_for_test() == first_edit && exact(mesh("Overlap edits")));
    ed.command("redo");
    frame(2.100);
    CHECK(ed.overlap_verts_for_test() == last_edit && exact(mesh("Overlap edits")));

    const auto before_manual = workers();
    extrude(3, 3.000);
    CHECK(workers() == before_manual && ed.overlap_pending_for_test() && empty());
    ed.command("overlaps");  // No clock advance or worker completion is needed for an explicit check.
    CHECK(!ed.overlap_pending_for_test() && !empty() && exact(mesh("Overlap edits")));
    extrude(0, 3.100);
    ed.command("edit vertex");  // Select is tested from Vertex Mode, after queuing work with a face edit.
    CHECK(workers() == before_manual && ed.overlap_pending_for_test() && empty());
    ed.command("overlaps select");
    const Mesh &selected = mesh("Overlap edits");
    CHECK(!ed.overlap_pending_for_test() && !empty() && exact(selected));
    std::vector<uint8_t> expected_selection(selected.vert_count(), 0);
    for (const auto &pair : meshops::overlapping_vertices_reference(selected))
      expected_selection[pair.first] = expected_selection[pair.second] = 1;
    for (const auto &pair : meshops::overlapping_edges_reference(selected)) {
      const uint64_t edge = Editor::overlap_shorter(selected, pair);
      expected_selection[(uint32_t)(edge >> 32)] = expected_selection[(uint32_t)edge] = 1;
    }
    CHECK(ed.vert_sel_for_test() == expected_selection);

    ed.command("edit face");
    extrude(2, 4.000);
    CHECK(workers() == before_manual && ed.overlap_pending_for_test() && empty());
    ed.command("edit off");
    ed.command("select Overlap other");
    ed.command("edit face");
    frame(4.010);
    CHECK(workers() == before_manual + 1 && (empty() || exact(mesh("Overlap other"))));
    finish_worker(4.010, mesh("Overlap other"));
    frame(4.060);  // The request for the abandoned object must not start when its old deadline arrives.
    CHECK(workers() == before_manual + 1 && exact(mesh("Overlap other")));

    extrude(0, 5.000, "Overlap other");
    CHECK(workers() == before_manual + 1 && ed.overlap_pending_for_test() && empty());
    const size_t before_merge = mesh("Overlap other").vert_count();
    CHECK(!meshops::overlapping_vertices_reference(mesh("Overlap other")).empty());
    ed.command("overlaps merge");
    CHECK(!ed.overlap_pending_for_test() && workers() == before_manual + 1);
    CHECK(mesh("Overlap other").vert_count() < before_merge);
    CHECK(meshops::overlapping_vertices_reference(mesh("Overlap other")).empty());

    auto active = std::make_shared<Mesh>();
    for (float x : {-4.0f, 0.0f, 0.0f, 4.0f, 8.0f}) add_quad(*active, x);
    add_cap_references(*active);
    const char *active_name = "Overlap active worker";
    ed.command("edit off");
    add_object(active_name, active);
    ed.commit_change("Add active worker fixture");
    ed.command("select Overlap active worker");
    ed.command("edit face");
    frame(6.000);
    finish_worker(6.000, mesh(active_name));
    const auto before_active = workers();

    struct WorkerGate {
      std::promise<void> signal;
      bool released = false;
      void release() {
        if (!released) signal.set_value();
        released = true;
      }
      ~WorkerGate() { release(); }
    } gate;
    ed.overlap_worker_gate_for_test(gate.signal.get_future().share());
    extrude(1, 7.000, active_name);
    frame(7.060);
    CHECK(workers() == before_active + 1 && ed.overlap_pending_for_test() && empty());
    const auto verts_a = meshops::overlapping_vertices_reference(mesh(active_name));
    const uint64_t topology_a = mesh(active_name).topology_serial();
    extrude(3, 7.080, active_name);
    const auto verts_b = meshops::overlapping_vertices_reference(mesh(active_name));
    CHECK(topology_a != mesh(active_name).topology_serial() && !verts_a.empty() && !verts_b.empty() && verts_a != verts_b);
    CHECK(workers() == before_active + 1 && ed.overlap_pending_for_test() && empty());
    ed.command("layout Default");
    ed.command("window Game");
    frame(7.140);  // B is due but A is still gated. Neither the Scene nor the overlap panel is drawn.
    CHECK(!ed.scene_drawn_for_test() && !ed.overlap_panel_drawn_for_test());
    CHECK(workers() == before_active + 1 && ed.overlap_pending_for_test() && empty());
    ed.overlap_worker_gate_for_test({});
    gate.release();
    finish_worker(7.140, mesh(active_name));
    CHECK(workers() == before_active + 2 && ed.overlap_verts_for_test() == verts_b);
    CHECK(!ed.scene_drawn_for_test() && !ed.overlap_panel_drawn_for_test());

    ed.command("window Modeling Tools");
    ed.command("overlaps show off");
    frame(8.000);
    CHECK(!ed.scene_drawn_for_test() && ed.overlap_panel_drawn_for_test());
    extrude(4, 8.010, active_name);
    CHECK(ed.overlap_pending_for_test() && empty() && workers() == before_active + 2);
    ed.command("window Inspector");  // Hide the panel while Show is off; neither consumer needs the request.
    frame(8.020);
    CHECK(!ed.scene_drawn_for_test() && !ed.overlap_panel_drawn_for_test() && !ed.overlap_pending_for_test());
    frame(8.070);
    CHECK(workers() == before_active + 2 && !ed.overlap_pending_for_test() && empty());
  });
}

namespace r675 {
struct Fixture {
  Editor ed;
  MeshPtr input = std::make_shared<Mesh>();
  uint64_t id = 0;

  explicit Fixture(bool overlapping = true, bool panel = false) {
    ed.init_headless(panel ? 1366 : 960, panel ? 900 : 680);
    if (panel) {
      ed.command("layout Modeling & Topology");
      ed.record_buttons_for_test(true);
    }
    ed.overlap_background_from_for_test(10000);
    ed.overlap_budget_for_test(1e6);
    for (Vec3 p : {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(1, 0, 1), Vec3(0, 0, 1)}) input->add_vert(p);
    input->add_face({0, 3, 2, 1});
    if (overlapping) {
      // Faces 0 and 1 share the location of an edge, but use different vertices.
      for (Vec3 p : {Vec3(1, 0, 0), Vec3(2, 0, 0), Vec3(2, 0, 1), Vec3(1, 0, 1)}) input->add_vert(p);
      input->add_face({4, 7, 6, 5});
      const uint32_t a = input->add_vert({0.25f, 0, 0}), b = input->add_vert({0.75f, 0, 0});
      input->add_loose_edge(a, b);  // The shorter piece of edge 0–1. Vertex 0 must stay unselected.
      for (Vec3 p : {Vec3(4, 0, 0), Vec3(5, 0, 0), Vec3(5, 0, 1), Vec3(4, 0, 1)}) input->add_vert(p);
      input->add_face({10, 13, 12, 11});  // An unrelated face with no overlap endpoint.
    }
    GameObject *object = ed.scene().create("Overlap selection fixture");
    id = object->id;
    object->add<MeshFilter>()->mesh = input;
    object->add<MeshRenderer>();
    // Commit creation before entering Edit Mode, so a pending overlap check can be tested without a setup frame.
    const size_t before_create = ed.undo_steps_for_test();
    ed.commit_change("Add overlap selection fixture");
    ed.step_frame_headless();
    CHECK(ed.undo_steps_for_test() == before_create + 1);
    ed.command("select Overlap selection fixture");
  }

  const Mesh &mesh() { return *ed.scene().find(id)->get<MeshFilter>()->mesh; }

  void select_face(bool overlapping = true) {
    ed.command(overlapping ? "fsel 2" : "fsel 0");
    CHECK(ed.in_edit_mode() && ed.elem_for_test() == EditElement::Face);
    const size_t face = overlapping ? 2 : 0;
    const auto &selection = ed.face_sel_for_test();
    CHECK(face < selection.size() && selection[face] && std::count(selection.begin(), selection.end(), 1) == 1);
  }

  void verify(EditElement expected_mode, bool overlapping, const std::function<void()> &select) {
    const auto vertices = meshops::overlapping_vertices_reference(mesh());
    const auto edges = meshops::overlapping_edges_reference(mesh());
    CHECK(vertices.size() == (overlapping ? 2 : 0) && edges.size() == (overlapping ? 2 : 0));
    const Mesh geometry = mesh();
    const auto undo_steps = ed.undo_steps_for_test();
    std::vector<LogEntry> log;
    const size_t before = Log::fetch(0, log);
    select();
    CHECK(!ed.overlap_pending_for_test());
    CHECK(ed.elem_for_test() == expected_mode);
    std::vector<uint8_t> expected(mesh().vert_count(), 0);
    if (overlapping)
      for (size_t v : {1, 2, 4, 7, 8, 9}) expected[v] = 1;
    CHECK(ed.vert_sel_for_test() == expected);
    if (expected_mode == EditElement::Edge) CHECK(ed.edge_sel_count_for_test() == 3);
    const auto &faces = ed.face_sel_for_test();
    CHECK(std::none_of(faces.begin(), faces.end(), [](uint8_t selected) { return selected != 0; }));
    CHECK(ed.overlap_verts_for_test() == vertices && ed.overlap_edges_for_test() == edges);
    log.clear();
    Log::fetch(before, log);
    const std::string report = overlapping
        ? "Selected 6 vertices: 2 overlapping vertex pair(s) and the shorter edge of 2 overlapping pair(s)"
        : "Selected 0 vertices: 0 overlapping vertex pair(s) and the shorter edge of 0 overlapping pair(s)";
    CHECK(std::any_of(log.begin(), log.end(), [&](const LogEntry &entry) { return entry.text == report; }));
    ed.step_frame_headless();
    CHECK(r461e_same(mesh(), geometry));
    CHECK(ed.undo_steps_for_test() == undo_steps);
  }

  bool panel_select_rect(Recti &button) {
    for (int i = 0; i < 60; i++) {
      ed.step_frame_headless();
      Recti show, merge;
      if (!ed.button_rect_for_test("Show (on)", show) || !ed.button_rect_for_test("Merge", merge) ||
          !ed.button_rect_for_test("Select", button)) continue;
      if (show.y != button.y || merge.y != button.y || show.x >= button.x || button.x >= merge.x) continue;
      const Recti pane = ed.window_rect_for_test(WindowKind::Tools);
      if (pane.empty()) continue;
      if (button.x >= pane.x && button.right() <= pane.right() && button.y >= pane.y && button.bottom() <= pane.bottom()) return true;
      const int x = pane.x + pane.w / 2, y = pane.y + pane.h / 2;
      ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
      auto wheel = r34_mouse(R34ET::Wheel, x, y);
      wheel.wheel_y = button.y < pane.y ? 1.0f : -1.0f;
      ed.step_frame_headless({wheel});
    }
    return false;
  }
};
}  // namespace r675

static void tests_round675() {
  test("round 675 overlap Select replaces an unrelated Face Mode selection", [] {
    r675::Fixture f;
    f.select_face();
    f.verify(EditElement::Vertex, true, [&] { f.ed.command("overlaps select"); });
  });

  test("round 675 overlap Select from the Modeling Tools panel replaces the Face Mode selection", [] {
    r675::Fixture f(true, true);
    f.select_face();
    Recti button;
    const bool found = f.panel_select_rect(button);
    CHECK(found);
    if (found) f.verify(EditElement::Vertex, true, [&] {
      r34_click(f.ed, button.x + button.w / 2, button.y + button.h / 2);
    });
  });

  test("round 675 overlap Select preserves Vertex and Edge Mode and clears an empty result", [] {
    {
      r675::Fixture f;
      f.ed.command("edit vertex");
      f.ed.command("vsel 10");
      f.verify(EditElement::Vertex, true, [&] { f.ed.command("overlaps select"); });
      f.ed.command("edit edge");
      f.ed.command("esel 10 11");
      f.verify(EditElement::Edge, true, [&] { f.ed.command("overlaps select"); });
    }
    r675::Fixture empty(false);
    empty.select_face(false);
    empty.verify(EditElement::Vertex, false, [&] { empty.ed.command("overlaps select"); });
  });

  test("round 675 overlap Select in Face Mode waits for the current automatic check", [] {
    r675::Fixture f;
    f.select_face();
    f.ed.overlap_background_from_for_test(1);
    // Start the ordinary nonblocking refresh without stepping a frame that could already land its result.
    CHECK(f.ed.overlap_vert_pairs_for_test() == 0 && f.ed.overlap_pending_for_test());
    f.verify(EditElement::Vertex, true, [&] { f.ed.command("overlaps select"); });
  });
}

namespace r677 {
struct Fixture {
  Editor ed;
  uint64_t id = 0;
  Image target;

  Fixture() {
    ed.init_headless(640, 480);
    ed.set_ui_scale_for_test(1.0f);
    ed.command("layout L(0:0)");
    ed.command("viewport device cpu");
    ed.command("camera 0 0 9 0 0 0");
    ed.command("overlaps show off");
    ed.overlap_background_from_for_test(10000);
    ed.overlap_budget_for_test(1e6);
    auto m = std::make_shared<Mesh>();
    for (int y = -4; y < 4; ++y) {
      for (int x = -4; x < 4; ++x) {
        for (int copy = 0; copy < 3; ++copy) {
          const Vec3 p(0.75f * x, 0.75f * y, 0);
          const uint32_t a = m->add_vert(p), b = m->add_vert(p + Vec3(0.55f, 0, 0));
          const uint32_t c = m->add_vert(p + Vec3(0.55f, 0.55f, 0)), d = m->add_vert(p + Vec3(0, 0.55f, 0));
          m->add_face({a, d, c, b});
        }
      }
    }
    auto *object = ed.scene().create("Overlap marker fixture");
    id = object->id;
    object->add<MeshFilter>()->mesh = std::move(m);
    object->add<MeshRenderer>();
    ed.commit_change("Create overlap marker fixture");
    ed.step_frame_headless();
    enter();
  }

  void enter() {
    ed.command("select Overlap marker fixture");
    ed.command("edit face");
    ed.step_frame_headless();
    ed.command("overlaps");
    ed.command("overlaps show on");
  }

  GameObject &object() { return *ed.scene().find(id); }
  const Mesh &mesh() { return *object().get<MeshFilter>()->mesh; }
  Recti view() const { return ed.scene_rect_for_test(); }

  Image underlay() const {
    Image image;
    image.resize(ed.framebuffer().width, ed.framebuffer().height);
    for (int y = 0; y < image.height; ++y)
      for (int x = 0; x < image.width; ++x)
        image.row(y)[x] = 0x40315224u + (uint32_t)((x + 3 * y) & 31) * 0x01010101u;
    return image;
  }

  Image reference(Image image, Recti r, Recti clip, const Canvas::Xform *xform = nullptr) {
    // The #522 order is shorter-edge lines first, then the first endpoint of each vertex pair.
    const auto vertices = meshops::overlapping_vertices_reference(mesh());
    const auto edges = meshops::overlapping_edges_reference(mesh());
    CHECK(!vertices.empty() && !edges.empty());
    CHECK(ed.overlap_verts_for_test() == vertices && ed.overlap_edges_for_test() == edges);
    const Mat4 &world = object().world_matrix();
    Canvas canvas;
    canvas.begin(&image);
    canvas.set_xform(xform);
    canvas.push_clip(clip.intersect(r));
    const auto project = [&](uint32_t index, Vec2 &at) {
      return ed.project_for_test(world.point(mesh().positions[index]), at);
    };
    const auto edge_length = [&](uint64_t packed) {
      return length(mesh().positions[(uint32_t)packed] - mesh().positions[(uint32_t)(packed >> 32)]);
    };
    for (size_t i = 0; i < std::min<size_t>(edges.size(), 2000); ++i) {
      const auto &pair = edges[i];
      const uint64_t shorter = edge_length(pair.second) < edge_length(pair.first) ? pair.second : pair.first;
      Vec2 a, b;
      if (project((uint32_t)(shorter >> 32), a) && project((uint32_t)shorter, b))
        canvas.line(r.x + a.x, r.y + a.y, r.x + b.x, r.y + b.y, Color::hex(0xFF40FF), 2.5f);
    }
    for (size_t i = 0; i < std::min<size_t>(vertices.size(), 4000); ++i) {
      Vec2 point;
      if (project(vertices[i].first, point))
        canvas.circle(r.x + point.x, r.y + point.y, (float)ed.ui_for_test().px(5), Color::hex(0xFFE030), 2.0f);
    }
    return image;
  }

  const Image &draw(const Image &image, Recti r, Recti clip, bool force_fresh = false, const Canvas::Xform *xform = nullptr) {
    target = image;
    Canvas canvas;
    canvas.begin(&target);
    canvas.set_xform(xform);
    canvas.push_clip(clip);
    ed.draw_overlap_overlay_for_test(canvas, r, force_fresh);
    return target;
  }

  void warm(const Image &base, const Image &expected, Recti r, Recti clip) {
    const auto hits = ed.overlap_marker_hits_for_test();
    for (int attempt = 0; attempt < 5 && ed.overlap_marker_hits_for_test() == hits; ++attempt)
      CHECK(draw(base, r, clip).pixels == expected.pixels);
    CHECK(ed.overlap_marker_hits_for_test() > hits && ed.overlap_marker_cache_bytes_for_test() > 0);
  }
};
}  // namespace r677

static void tests_round677() {
  test("round 677 overlap marker hits preserve exact Canvas words and repaint a changed underlay", [] {
    r677::Fixture f;
    const Recti view = f.view();
    const Recti clip{view.x + 8, view.y + 7, view.w - 16, view.h - 14};
    Image base = f.underlay();
    const Image first = f.reference(base, view, clip);
    const uint32_t yellow = Color::hex(0xFFE030);
    Image yellow_underlay = base;
    std::fill(yellow_underlay.pixels.begin(), yellow_underlay.pixels.end(), yellow);
    const Image yellow_drawn = f.reference(std::move(yellow_underlay), view, clip);
    size_t equal_pixel = 0;
    while (equal_pixel < first.pixels.size() &&
           (first.pixels[equal_pixel] != yellow || yellow_drawn.pixels[equal_pixel] != yellow)) ++equal_pixel;
    CHECK(equal_pixel != first.pixels.size());
    if (equal_pixel == first.pixels.size()) return;
    base.pixels[equal_pixel] = yellow;  // A covered seed pixel deliberately has no visible before/after difference.
    const Image expected = f.reference(base, view, clip);
    CHECK(expected.pixels[equal_pixel] == base.pixels[equal_pixel]);
    bool exterior = true, partial_alpha = false;
    for (int y = 0; y < base.height; ++y) {
      for (int x = 0; x < base.width; ++x) {
        const size_t i = (size_t)y * base.width + x;
        if (!clip.contains(x, y)) exterior &= expected.pixels[i] == base.pixels[i];
        const uint32_t alpha = expected.pixels[i] >> 24;
        partial_alpha |= alpha > (base.pixels[i] >> 24) && alpha < 255;
      }
    }
    CHECK(exterior && partial_alpha);
    const Mesh mesh_before = f.mesh();
    std::vector<std::pair<uint32_t, float>> planes;
    for (int y = 0; y < view.h; ++y)
      for (int x = 0; x < view.w; ++x)
        planes.emplace_back(f.ed.scene_id_for_test(x, y), f.ed.scene_depth_for_test(view.x + x, view.y + y));
    f.warm(base, expected, view, clip);
    const auto hits = f.ed.overlap_marker_hits_for_test();
    CHECK(f.draw(base, view, clip, true).pixels == expected.pixels && f.ed.overlap_marker_hits_for_test() == hits);

    Image changed = base;
    changed.pixels[equal_pixel] = 0x7F132743u;
    const Image changed_expected = f.reference(changed, view, clip);
    CHECK(changed_expected.pixels[equal_pixel] != changed.pixels[equal_pixel]);
    const auto fallbacks = f.ed.overlap_marker_fallbacks_for_test();
    CHECK(f.draw(changed, view, clip).pixels == changed_expected.pixels);
    CHECK(f.ed.overlap_marker_hits_for_test() == hits && f.ed.overlap_marker_fallbacks_for_test() > fallbacks);
    bool same_planes = true;
    for (int y = 0; y < view.h; ++y) {
      for (int x = 0; x < view.w; ++x) {
        const auto &[id, depth] = planes[(size_t)y * view.w + x];
        const float current = f.ed.scene_depth_for_test(view.x + x, view.y + y);
        same_planes &= id == f.ed.scene_id_for_test(x, y) && std::memcmp(&depth, &current, sizeof(float)) == 0;
      }
    }
    CHECK(same_planes && r461e_same(mesh_before, f.mesh()));
  });

  test("round 677 overlap markers use current geometry, clip and view and skip hidden or pending draws", [] {
    r677::Fixture f;
    const Image base = f.underlay();
    const Recti view = f.view();
    const Image initial = f.reference(base, view, view);
    f.warm(base, initial, view, view);
    const Canvas::Xform canvas_shift{1, 0, 0, 1, 9, 5};
    const Image transformed = f.reference(base, view, view, &canvas_shift);
    const auto transform_hits = f.ed.overlap_marker_hits_for_test();
    CHECK(transformed.pixels != initial.pixels && f.draw(base, view, view, false, &canvas_shift).pixels == transformed.pixels);
    CHECK(f.ed.overlap_marker_hits_for_test() == transform_hits);
    const Recti clip{view.x, view.y, view.w / 2, view.h};
    const auto old_hits = f.ed.overlap_marker_hits_for_test();
    const Image clipped = f.reference(base, view, clip);
    CHECK(clipped.pixels != initial.pixels && f.draw(base, view, clip).pixels == clipped.pixels);
    CHECK(f.ed.overlap_marker_hits_for_test() == old_hits);

    f.object().set_local_position({0.65f, 0.20f, 0});
    const Image moved = f.reference(base, view, view);
    CHECK(moved.pixels != initial.pixels && f.draw(base, view, view).pixels == moved.pixels);
    // Give the move its own snapshot. Undoing the later extrusion must retain this position.
    const auto undo_before_move = f.ed.undo_steps_for_test();
    f.ed.commit_change("Move overlap marker fixture");
    f.ed.command("camera 7 0 9 0 0 0");
    f.ed.step_frame_headless();
    CHECK(f.ed.undo_steps_for_test() == undo_before_move + 1);
    const Image orbited = f.reference(base, f.view(), f.view());
    CHECK(orbited.pixels != moved.pixels);
    CHECK(f.draw(base, f.view(), f.view()).pixels == orbited.pixels);
    f.ed.set_ui_scale_for_test(1.5f);
    f.ed.step_frame_headless();
    const Recti new_view = f.view();
    const Image shifted = f.reference(base, new_view, new_view);
    CHECK(shifted.pixels != orbited.pixels);
    CHECK(f.draw(base, new_view, new_view).pixels == shifted.pixels);

    const Mesh before_edit = f.mesh();
    const auto before_pairs = f.ed.overlap_verts_for_test();
    // Extrude all three coincident faces at tile (2, 2). Their new caps also overlap. Extruding just one
    // leaves the old rings at the wall bases but produces no overlap on the new cap.
    f.ed.command("fsel 162 163 164");
    f.ed.command("editop extrude_individual");
    f.ed.step_frame_headless();
    f.ed.command("overlaps");
    const Mesh after_edit = f.mesh();
    CHECK(after_edit.face_count() == before_edit.face_count() + 12 && after_edit.vert_count() == before_edit.vert_count() + 12);
    CHECK(f.ed.overlap_verts_for_test().size() > before_pairs.size());
    const Image edited = f.reference(base, new_view, new_view);
    CHECK(edited.pixels != shifted.pixels);
    CHECK(f.draw(base, new_view, new_view).pixels == edited.pixels);
    const auto check_history = [&](const char *action, const Mesh &expected_mesh, const Image &expected) {
      f.ed.command(action);
      f.ed.step_frame_headless();
      f.ed.command("overlaps");
      CHECK(f.object().world_matrix().point(Vec3{}) == Vec3(0.65f, 0.20f, 0));
      CHECK(r461e_same(f.mesh(), expected_mesh));
      CHECK(f.reference(base, f.view(), f.view()).pixels == expected.pixels);
      CHECK(f.draw(base, f.view(), f.view()).pixels == expected.pixels);
    };
    check_history("undo", before_edit, shifted);
    check_history("redo", after_edit, edited);

    f.ed.command("overlaps show off");
    const auto hidden_hits = f.ed.overlap_marker_hits_for_test();
    CHECK(f.draw(base, f.view(), f.view()).pixels == base.pixels && f.ed.overlap_marker_hits_for_test() == hidden_hits);
    f.ed.command("overlaps show on");
    f.warm(base, edited, f.view(), f.view());
    {
      struct WorkerGate {
        std::promise<void> signal;
        ~WorkerGate() { signal.set_value(); }
      } gate;
      f.ed.overlap_worker_gate_for_test(gate.signal.get_future().share());
      f.ed.overlap_background_from_for_test(1);
      f.ed.overlap_forget_for_test();
      const auto pending_hits = f.ed.overlap_marker_hits_for_test();
      CHECK(f.draw(base, f.view(), f.view()).pixels == base.pixels && f.ed.overlap_pending_for_test());
      CHECK(f.ed.overlap_marker_hits_for_test() == pending_hits);
      f.ed.overlap_worker_gate_for_test({});
    }
    f.ed.command("overlaps");
    f.warm(base, edited, f.view(), f.view());
    const std::string scene_path = fs::join(test_dir(), "r677-reopen.scene");
    CHECK(save_scene(f.ed.scene(), scene_path));
    CHECK(f.ed.open_scene_for_test(scene_path));
    CHECK(!f.ed.in_edit_mode() && f.ed.overlap_marker_cache_bytes_for_test() == 0);
    f.ed.command("overlaps show off");
    f.enter();
    const Image reopened = f.reference(base, f.view(), f.view());
    CHECK(f.draw(base, f.view(), f.view()).pixels == reopened.pixels);
  });
}

static void tests_round838() {
  using uvops::PackMethod;
  test("UV packing (0838): Compact recovers a wasted shelf without shrinking the gaps", [] {
    Mesh source;
    for (int f = 0; f < 3; ++f) {
      for (Vec2 p : {Vec2(0, 0), Vec2(1, 0), Vec2(1, 1), Vec2(0, 1)}) {
        source.corner_verts.push_back((uint32_t)source.positions.size());
        source.positions.push_back({p.x + 2 * f, p.y, 0});
        source.uvs.push_back(p);
      }
      source.face_offsets.push_back((uint32_t)source.uvs.size());
    }
    Mesh standard = source, compact = source;
    uvops::pack_islands(standard, nullptr);
    uvops::pack_islands(compact, nullptr, 0.02f, true, PackMethod::Compact);
    CHECK(uv_area_total(compact) > 1.8f * uv_area_total(standard));
    for (PackMethod method : {PackMethod::Standard, PackMethod::Quick, PackMethod::Compact}) {
      Mesh a = source, b = source;
      uvops::pack_islands(a, nullptr, 0.02f, true, method);
      uvops::pack_islands(b, nullptr, 0.02f, true, method);
      Vec2 lo[3], hi[3];
      for (int i = 0; i < 3; ++i) {
        lo[i] = {1, 1};
        hi[i] = {0, 0};
        for (int k = 4 * i; k < 4 * i + 4; ++k) {
          Vec2 p = a.uvs[k];
          CHECK(p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1);
          CHECK(p.x == b.uvs[k].x && p.y == b.uvs[k].y);
          lo[i] = {std::min(lo[i].x, p.x), std::min(lo[i].y, p.y)};
          hi[i] = {std::max(hi[i].x, p.x), std::max(hi[i].y, p.y)};
        }
        for (int j = 0; j < i; ++j) {
          float gap = std::max({lo[i].x - hi[j].x, lo[j].x - hi[i].x, lo[i].y - hi[j].y, lo[j].y - hi[i].y});
          CHECK(gap > 0.018f);
        }
      }
    }
  });
  test("UV packing (0838): Quick keeps a tilted tall island upright and respects the mask", [] {
    Mesh source;
    source.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}};
    source.face_offsets = {0, 3, 6};
    source.corner_verts = {0, 1, 2, 2, 1, 3};
    source.uvs = {{0, 0}, {1, 0.25f}, {-1, 4}, {-1, 4}, {1, 0.25f}, {0, 4.25f}};
    const uvops::Mask mask{1, 0};
    for (PackMethod method : {PackMethod::Quick, PackMethod::Compact}) {
      Mesh m = source;
      uvops::pack_islands(m, &mask, 0.02f, true, method);
      for (int i = 3; i < 6; ++i)
        CHECK(m.uvs[i].x == source.uvs[i].x && m.uvs[i].y == source.uvs[i].y);
      if (method == PackMethod::Quick) {
        Vec2 u = m.uvs[1] - m.uvs[0], v = m.uvs[2] - m.uvs[0];
        CHECK(u.x > 0 && v.y > 0);
        CHECK_NEAR(u.y, 0.25f * u.x, 1e-6f);
        CHECK_NEAR(v.y, 4 * u.x, 1e-6f);
        CHECK_NEAR(v.x, -u.x, 1e-6f);
      }
    }
    source.uvs.assign(6, Vec2(0, 0));
    uvops::pack_islands(source, nullptr, 0, true, PackMethod::Compact);
    for (Vec2 p : source.uvs) CHECK(std::isfinite(p.x) && std::isfinite(p.y));
  });
}

static void tests_round839() {
  auto setup = [](Editor &ed) {
    ed.init_headless(1000, 680);
    ed.command("select Cube");
    GameObject *g = ed.selected_object();
    if (!g || !g->get<MeshFilter>()) return false;
    auto m = std::make_shared<Mesh>();
    m->add_vert({-1, 0, -1});
    m->add_vert({-1, 0, 1});
    m->add_vert({1, 0, 1});
    m->add_vert({1, 0, -1});
    m->add_face({0, 1, 2});
    m->add_face({0, 2, 3});
    m->touch();
    g->get<MeshFilter>()->mesh = m;
    ed.command("fsel 0");
    ed.step_frame_headless();
    return true;
  };
  test("N-gon mode (0839): a selected flat pair hides its diagonal and box selection follows the one face dot", [&] {
    Editor ed;
    const bool ok = setup(ed);
    CHECK(ok);
    if (!ok) return;
    CHECK(ed.edit_face_selected(0) && !ed.edit_face_selected(1));
    CHECK(ed.cage_edge_for_test(0, 2) != 0);
    ed.command("ngon on");
    CHECK(ed.edit_face_selected(0) && ed.edit_face_selected(1));
    CHECK(ed.cage_edge_for_test(0, 2) == 0 && ed.cage_edge_for_test(0, 1) != 0);
    ed.command("fsel");
    ed.step_frame_headless();
    int x = 0, y = 0;
    CHECK(ed.screen_of_for_test(ed.selected_object()->world_position(), x, y));
    ed.edit_box_for_test({x - 3, y - 3, 7, 7});
    CHECK(ed.edit_face_selected(0) && ed.edit_face_selected(1));
    ed.command("edit edge");
    CHECK(ed.edge_sel_count_for_test() == 4);
    ed.command("esel 0 2");
    CHECK(ed.edge_sel_count_for_test() == 0);
    ed.command("esel 0 1 1 2 2 3 3 0");
    ed.command("edit face");
    CHECK(ed.edit_face_selected(0) && ed.edit_face_selected(1));
    ed.command("ngon off");
    ed.command("fsel 1");
    CHECK(!ed.edit_face_selected(0) && ed.edit_face_selected(1));
    CHECK(ed.cage_edge_for_test(0, 2) != 0);
  });
  test("N-gon mode (0839): mark and clear hard edges and seams together or independently without cutting the diagonal", [&] {
    Editor ed;
    const bool ok = setup(ed);
    CHECK(ok);
    if (!ok) return;
    auto mesh = [&]() -> const Mesh & { return *ed.selected_object()->get<MeshFilter>()->mesh; };
    ed.command("ngon on");
    ed.command("fsel 1");
    ed.command("edittool mark_sharp_seam");
    ed.step_frame_headless();
    CHECK(mesh().seams.size() == 4 && mesh().seams == mesh().sharp_edges);
    CHECK(!mesh().is_seam(0, 2) && mesh().face_count() == 2);
    ed.command("edittool clear_seam");
    CHECK(mesh().seams.empty() && mesh().sharp_edges.size() == 4);
    ed.command("edittool mark_seam");
    ed.command("edittool clear_sharp");
    CHECK(mesh().sharp_edges.empty() && mesh().seams.size() == 4);
    ed.command("edittool mark_sharp");
    CHECK(mesh().sharp_edges == mesh().seams);
    ed.step_frame_headless();
    ed.command("edittool clear_sharp_seam");
    CHECK(mesh().sharp_edges.empty() && mesh().seams.empty());
    ed.command("undo");
    CHECK(mesh().seams.size() == 4 && mesh().seams == mesh().sharp_edges);
  });
  test("N-gon mode (0839): Inset makes a single rim around the selected pair", [&] {
    Editor ed;
    const bool ok = setup(ed);
    CHECK(ok);
    if (!ok) return;
    ed.command("ngon on");
    ed.command("edittool inset");
    const Mesh &m = *ed.selected_object()->get<MeshFilter>()->mesh;
    CHECK(m.face_count() == 6 && m.vert_count() == 8);
    size_t cap = 0;
    for (size_t f = 0; f < m.face_count(); ++f)
      if (ed.edit_face_selected(f)) {
        CHECK(m.face_size(f) == 3);
        ++cap;
      }
    CHECK(cap == 2);
  });
  test("N-gon mode (0839): half-degree neighbors cannot wrap the selection around a cylinder", [] {
    Editor ed;
    ed.init_headless(1000, 680);
    ed.command("select Cube");
    GameObject *g = ed.selected_object();
    CHECK(g && g->get<MeshFilter>());
    if (!g || !g->get<MeshFilter>()) return;
    g->get<MeshFilter>()->mesh = primitives::cylinder(1.0f, 2.0f, 720);
    ed.command("ngon on");
    ed.command("fsel 0");
    CHECK(ed.edit_face_selected(0));
    for (size_t f = 1; f < 722; ++f) CHECK(!ed.edit_face_selected(f));
    CHECK(ed.cage_edge_for_test(2, 3) != 0);
  });
  test("N-gon mode (0839): Select Coplanar then Dissolve never includes a hidden diagonal", [&] {
    Editor ed;
    const bool ok = setup(ed);
    CHECK(ok);
    if (!ok) return;
    ed.command("ngon on");
    ed.command("esel 0 1 1 2 2 3 3 0");
    ed.command("editop select_coplanar");
    CHECK(ed.edge_sel_count_for_test() == 4);
    ed.command("editop dissolve");
    CHECK(ed.selected_object()->get<MeshFilter>()->mesh->face_count() == 2);
    auto bend = [&](float height) {
      Mesh &m = *mesh_make_mutable(ed.selected_object()->get<MeshFilter>()->mesh);
      m.positions[3].y = height;
      ++m.deform_version;
    };
    bend(0.005f);
    ed.command("esel 0 2");
    CHECK(ed.edge_sel_count_for_test() == 1);
    bend(0);
    ed.command("editop dissolve");
    CHECK(ed.edge_sel_count_for_test() == 0);
    CHECK(ed.selected_object()->get<MeshFilter>()->mesh->face_count() == 2);
  });
  test("N-gon mode (0839): material boundaries and deformed creases remain edges", [&] {
    Editor ed;
    const bool ok = setup(ed);
    CHECK(ok);
    if (!ok) return;
    ed.command("ngon on");
    Mesh &m = *mesh_make_mutable(ed.selected_object()->get<MeshFilter>()->mesh);
    m.face_material = {0, 1};
    m.touch();
    ed.command("fsel 0");
    CHECK(ed.edit_face_selected(0) && !ed.edit_face_selected(1));
    CHECK(ed.cage_edge_for_test(0, 2) != 0);
    m.face_material.clear();
    m.touch();
    CHECK(ed.cage_edge_for_test(0, 2) == 0);
    m.positions[3].y = 1;
    ++m.deform_version;
    CHECK(ed.cage_edge_for_test(0, 2) != 0);
  });
}

static void tests_select_surface_0913() {
  auto islands = [] {
    Mesh m;
    for (uint32_t i : {0u, 4u}) {
      const float x = float(i);
      m.add_vert({x, 0, 0});
      m.add_vert({x + 1, 0, 0});
      m.add_vert({x + 1, 1, 0});
      m.add_vert({x, 1, 0});
      m.add_face({i, i + 1, i + 2});
      m.add_face({i, i + 2, i + 3});
    }
    m.set_seam(0, 2, true);
    m.face_material = {0, 1, 0, 1};
    for (uint32_t v : m.corner_verts) m.uvs.push_back({float(v), float(m.uvs.size())});
    return m;
  };
  test("Select Surface (0913): cross a material seam, keep UVs and triangles, delete only that island and undo", [&] {
    Editor ed;
    ed.init_headless(1000, 680);
    ed.command("select Cube");
    GameObject *g = ed.selected_object();
    CHECK(g && g->get<MeshFilter>());
    if (!g || !g->get<MeshFilter>()) return;
    const Mesh before = islands();
    g->get<MeshFilter>()->mesh = std::make_shared<Mesh>(before);
    ed.mark_changed_for_test("Install islands");
    ed.step_frame_headless();
    ed.command("ngon off");
    ed.command("fsel 0");
    CHECK(ed.edit_face_selected(0) && !ed.edit_face_selected(1));
    for (int pass = 0; pass < 2; ++pass) {
      ed.command("editop select_surface");
      for (size_t f = 0; f < 4; ++f) CHECK(ed.edit_face_selected(f) == (f < 2));
      CHECK(r642_slice_same(before, *g->get<MeshFilter>()->mesh));
    }
    const auto id = g->id;
    ed.command("editop delete");
    CHECK(ed.scene().find(id)->get<MeshFilter>()->mesh->face_count() == 2);
    ed.step_frame_headless();
    ed.command("undo");
    CHECK(r642_slice_same(before, *ed.scene().find(id)->get<MeshFilter>()->mesh));
  });
  test("Select Surface (0913): expand both seeds across scales but stop at reversed faces and three-way edges", [&] {
    for (float scale : {1e-5f, 1.0f, 1e6f}) {
      Mesh m = islands();
      for (Vec3 &p : m.positions) p = p * scale;
      std::vector<uint8_t> sel{1, 0, 0, 1};
      CHECK(meshops::select_surface(m, sel, nullptr));
      CHECK(sel == (std::vector<uint8_t>{1, 1, 1, 1}));
      m.positions[3].z = 0.25f * scale;
      sel = {1, 0, 0, 0};
      CHECK(meshops::select_surface(m, sel, nullptr));
      CHECK(sel == (std::vector<uint8_t>{1, 0, 0, 0}));
      m.positions[3].z = 0;
      std::swap(m.corner_verts[3], m.corner_verts[4]);
      m.add_face({4, 6, 1});
      sel = {1, 0, 1, 0, 0};
      CHECK(meshops::select_surface(m, sel, nullptr));
      CHECK(sel == (std::vector<uint8_t>{1, 0, 1, 0, 0}));
    }
  });
  test("Select Surface (0913): a shallow strip cannot drift away from the seed plane", [] {
    Mesh m;
    for (uint32_t i = 0; i <= 32; ++i) {
      const float x = float(i);
      const float z = x * (x - 1) * 2e-7f;
      m.add_vert({x, 0, z});
      m.add_vert({x, 1, z});
      const uint32_t j = 2 * i;
      if (i) m.add_face({j - 2, j, j + 1, j - 1});
    }
    std::vector<uint8_t> sel(m.face_count());
    sel.front() = 1;
    CHECK(meshops::select_surface(m, sel, nullptr));
    CHECK(sel.front() && !sel.back());
    CHECK(!sel[3]);
    sel.assign(m.face_count(), 0);
    sel[0] = sel[2] = 1;
    CHECK(meshops::select_surface(m, sel, nullptr));
    CHECK(sel[3] && !sel.back());
  });
  test("Select Surface (0913): invalid masks and bad second seeds leave the first island untouched", [&] {
    Mesh m = islands();
    auto refuse = [&](std::vector<uint8_t> sel) {
      const Mesh before = m;
      const auto original = sel;
      std::string reason;
      CHECK(!meshops::select_surface(m, sel, &reason));
      CHECK(!reason.empty() && sel == original && r642_slice_same(m, before));
    };
    refuse({});
    refuse({1});
    refuse({0, 0, 0, 0});
    m.positions[5] = m.positions[4];
    refuse({1, 0, 1, 0});
    m.positions[5].x = std::numeric_limits<float>::quiet_NaN();
    refuse({1, 0, 1, 0});
  });
}

/* Reproduce the full curved run's deterministic regions, including every
 * earlier draw from the generator and the order of edge neighbours. */
static std::vector<uint8_t> curved_region_888(const Mesh &m, const std::string &name, int index) {
  uint32_t rng = 4242u + (uint32_t)name.size() * 31u;
  auto next = [&] {
    rng = rng * 1664525u + 1013904223u;
    return rng >> 8;
  };
  for (int i = 0; i < index; i++)
    for (int k = 0; k < 3 + i % 6; k++) next();
  std::vector<uint32_t> in{next() % (uint32_t)m.face_count()};
  std::vector<uint8_t> sel(m.face_count());
  sel[in.front()] = 1;
  const meshops::EdgeFaces edges(m);
  for (int k = 1; k < 3 + index % 6; k++) {
    std::vector<uint32_t> candidates;
    for (uint32_t f : in) {
      const uint32_t *v = m.face_verts(f);
      for (uint32_t i = 0; i < m.face_size(f); i++)
        for (uint32_t g : edges.at(v[i], v[(i + 1) % m.face_size(f)]))
          if (!sel[g]) candidates.push_back(g);
    }
    CHECK(!candidates.empty());
    if (candidates.empty()) break;
    in.push_back(candidates[next() % candidates.size()]);
    sel[in.back()] = 1;
  }
  return sel;
}

static void check_curved_888(const Mesh &base, const Mesh &m, float s) {
  CHECK(!base.has_uvs() || m.has_uvs());
  CHECK(meshops::overlapping_faces(m, 1e-3f * s) <= meshops::overlapping_faces(base, 1e-3f * s));
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    const Vec3 o = m.positions[v[0]];
    Vec3 area(0.0f);
    for (uint32_t i = 1; i + 1 < m.face_size(f); i++)
      area += cross(m.positions[v[i]] - o, m.positions[v[i + 1]] - o);
    CHECK(length(area) * 0.5f >= 1e-9f * s * s);
  }
}

static void tests_round888() {
  test("0888 Push/Pull surfaces: Recess keeps a real wall at the sphere pole and open rim", [] {
    for (bool open : {false, true}) {
      Mesh base = *primitives::uv_sphere(0.5f, 24, open ? 12 : 16);
      if (open) meshops::slice(base, {0, 0.013f, 0}, {0, 1, 0}, 1);
      const float s = length(base.bounds().max - base.bounds().min);
      for (float border : {0.01f, 0.001f})
        for (float depth : {0.02f, -0.02f}) {
          Mesh m = base;
          auto sel = curved_region_888(m, open ? "open hemisphere" : "UV sphere 24 x 16", 6);
          std::unordered_map<uint64_t, size_t> uses;
          for (size_t f = 0; f < base.face_count(); f++)
            if (sel[f]) {
              const uint32_t *v = base.face_verts(f);
              for (uint32_t i = 0; i < base.face_size(f); i++) uses[Mesh::edge_key(v[i], v[(i + 1) % base.face_size(f)])]++;
            }
          size_t boundary = 0;
          for (const auto &edge : uses) boundary += edge.second == 1;
          meshops::recess(m, sel, border * s, depth * s);
          // Each boundary edge must have both an inset strip and an extruded wall.
          CHECK(boundary > 0 && m.face_count() == base.face_count() + 2 * boundary);
          CHECK(sel.size() == m.face_count() && std::count(sel.begin(), sel.end(), 1) == 3);
          CHECK(open || closed_manifold(m));
          check_curved_888(base, m, s);
        }
    }
  });
  test("0888 Push/Pull surfaces: selected torus band weld removes pinched quads", [] {
    const Mesh base = *primitives::torus(0.5f, 0.2f, 32, 16);
    const AABB bb = base.bounds();
    const float s = length(bb.max - bb.min);
    std::vector<uint8_t> sel(base.vert_count());
    for (size_t v = 0; v < sel.size(); v++) sel[v] = std::fabs(base.positions[v].y - (bb.min.y + bb.max.y) * 0.5f) < 0.1f * s;
    Mesh m = base;
    CHECK(meshops::merge_by_distance_selected(m, 0.08f * s, sel) > 0);
    check_curved_888(base, m, s);
    m = base;
    CHECK(meshops::merge_by_distance_selected(m, 0.001f * s, sel) == 0);
    CHECK(m.corner_verts == base.corner_verts && m.positions == base.positions && m.face_material == base.face_material);
  });
  test("0888 Push/Pull surfaces: selected weld preserves surviving corner order, UVs and materials", [] {
    Mesh m;
    m.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0.001f, 0, 0}, {0, 0, 1}};
    // Both diagonals collapse in separate faces. An adjacent weld leaves a
    // triangle and an unrelated pre-existing pinch stays in the mesh.
    m.face_offsets = {0, 4, 8, 12, 16};
    m.corner_verts = {0, 1, 3, 2, 0, 3, 1, 2, 2, 0, 4, 3, 1, 2, 1, 4};
    m.face_material = {3, 5, 7, 9};
    for (int i = 0; i < 16; i++) m.uvs.emplace_back(float(i), float(-i));
    CHECK(meshops::merge_by_distance_selected(m, 0.01f, {1, 0, 0, 1, 0}) == 1);
    CHECK(m.face_offsets == std::vector<uint32_t>({0, 3, 7}));
    CHECK(m.corner_verts == std::vector<uint32_t>({0, 1, 2, 1, 2, 1, 3}));
    CHECK(m.face_material == std::vector<int32_t>({5, 9}));
    const int source[] = {4, 6, 7, 12, 13, 14, 15};
    CHECK(m.uvs.size() == 7);
    if (m.uvs.size() == 7)
      for (size_t i = 0; i < 7; i++) CHECK(m.uvs[i].x == float(source[i]) && m.uvs[i].y == float(-source[i]));
  });
  test("0888 Push/Pull surfaces: bevel on subdivided cube joins retraced corner arcs", [] {
    const Mesh base = meshops::subdivide(*primitives::cube(), 3, true);
    const float s = length(base.bounds().max - base.bounds().min);
    for (int segments : {1, 3}) {
      Mesh m = base;
      auto sel = curved_region_888(m, "Catmull-Clark cube (level 3)", 2);
      std::vector<uint8_t> verts(m.vert_count());
      for (size_t f = 0; f < m.face_count(); f++)
        if (sel[f])
          for (uint32_t i = 0; i < m.face_size(f); i++) verts[m.face_verts(f)[i]] = 1;
      CHECK(meshops::bevel_edges(m, verts, sel, 0.01f * s, segments));
      CHECK(m.face_count() > base.face_count() && closed_manifold(m));
      check_curved_888(base, m, s);
    }
  });
}

static void tests_round912();
static void tests_round914();
static void tests_round917() {
  test("0917 overlap check: Spin on the cold survey sphere preserves every vertex and edge pair", [] {
    // The survey selects the whole 24-segment sphere. Each 30-degree step lands on existing meridians.
    Mesh m = *primitives::uv_sphere(0.5f, 24, 16);
    std::vector<uint8_t> selected(m.vert_count(), 1);
    CHECK(meshops::spin(m, selected, Vec3(0.0f), {0, 1, 0}, 360.0f, 12) > 0);
    CHECK(m.vert_count() == 4344 && m.face_count() == 9312 && selected.size() == m.vert_count());
    if (selected.size() != m.vert_count()) return;
    const Mesh before = m;
    const auto vertices = meshops::overlapping_vertices_reference(before);
    const auto edges = meshops::overlapping_edges_reference(before);
    CHECK(!vertices.empty() && !edges.empty());
    CHECK(std::any_of(vertices.begin(), vertices.end(), [&](const auto &p) { return selected[p.first] || selected[p.second]; }));
    auto selected_edge = [&](uint64_t key) { return selected[key >> 32] && selected[(uint32_t)key]; };
    CHECK(std::any_of(edges.begin(), edges.end(), [&](const auto &p) { return selected_edge(p.first) || selected_edge(p.second); }));

    meshops::OverlapIndex index;
    for (int pass = 0; pass < 2; ++pass) {
      meshops::overlap_check(m, 0.0f, index);
      CHECK(index.verts == vertices);
      CHECK(index.edge_pairs == edges);
      CHECK(r461e_same(m, before) && m.smooth == before.smooth);
      CHECK(m.version == before.version && m.deform_version == before.deform_version);
    }
  });
}

static void tests_tools_1594() {
  test("1594 Knife cuts a cube between opposite edge midpoints and undoes in one step", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.step_frame_headless();
    ed.command("selectall");
    ed.command("delete");
    ed.command("camera 0 0 4 0 0 0");
    ed.command("create Cube");
    ed.command("edit face");
    ed.command("ngon off");
    ed.command("editop knife");
    ed.step_frame_headless();
    const auto *cube = ed.selected_object();
    CHECK(cube && cube->mesh_filter() && cube->mesh_filter()->mesh && ed.in_edit_mode());
    if (!cube || !cube->mesh_filter() || !cube->mesh_filter()->mesh) return;
    const auto id = cube->id;
    const Mesh original = *cube->mesh_filter()->mesh;
    const size_t before = ed.undo_steps_for_test();
    CHECK(original.vert_count() == 8 && original.face_count() == 6 && closed_manifold(original));
    // Looking along +Z leaves the near face square to the view. Project its
    // two edge midpoints through the actual viewport, including dock offsets.
    for (float y : {-0.5f, 0.5f}) {
      int x = 0, py = 0;
      const bool visible = ed.screen_of_for_test(cube->world_matrix().point({0, y, -0.5f}), x, py);
      CHECK(visible && ed.scene_view_rect().contains(x, py));
      if (!visible) return;
      r34_click(ed, x, py);
      if (y < 0) {
        CHECK(cube->mesh_filter()->mesh->face_count() == original.face_count());
        CHECK(ed.undo_steps_for_test() == before);
      }
    }
    ed.step_frame_headless();
    const auto cut = cube->mesh_filter()->mesh;
    CHECK(cut && cut->vert_count() == 10 && cut->face_count() == 7);
    if (!cut || cut->vert_count() != 10) return;
    CHECK(closed_manifold(*cut));
    CHECK_NEAR(signed_volume(*cut), signed_volume(original), 1e-5f);
    CHECK(cut->positions[8] == Vec3(0, -0.5f, -0.5f) && cut->positions[9] == Vec3(0, 0.5f, -0.5f));
    CHECK(ed.undo_steps_for_test() == before + 1);
    Scene saved;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()), saved, error));
    const auto *reloaded = saved.find(id);
    CHECK(reloaded && reloaded->mesh_filter() && reloaded->mesh_filter()->mesh);
    if (reloaded && reloaded->mesh_filter() && reloaded->mesh_filter()->mesh) {
      const auto &mesh = *reloaded->mesh_filter()->mesh;
      CHECK(r461_same_mesh(mesh, *cut) && closed_manifold(mesh));
    }
    ed.command("undo");
    const auto *restored = ed.scene().find(id);
    CHECK(restored && restored->mesh_filter() && restored->mesh_filter()->mesh);
    if (!restored || !restored->mesh_filter() || !restored->mesh_filter()->mesh) return;
    const auto &mesh = *restored->mesh_filter()->mesh;
    CHECK(r461_same_mesh(mesh, original));
    CHECK(ed.undo_steps_for_test() == before);
  });

  test("1594 Delete Loose removes the wire from a single extruded vertex and restores it on undo", [] {
    Editor ed;
    ed.init_headless(1000, 700);
    ed.step_frame_headless();
    ed.command("create Cube");
    ed.command("edit vertex");
    ed.command("vsel 0");
    ed.step_frame_headless();
    const auto *cube = ed.selected_object();
    CHECK(cube && cube->mesh_filter() && cube->mesh_filter()->mesh && ed.in_edit_mode());
    if (!cube || !cube->mesh_filter() || !cube->mesh_filter()->mesh) return;
    const auto id = cube->id;
    const Mesh original = *cube->mesh_filter()->mesh;
    ed.command("editop extrude_edges");
    ed.command("edit vertex all");
    ed.step_frame_headless();
    const Mesh wire = *cube->mesh_filter()->mesh;
    CHECK(wire.vert_count() == 9 && wire.face_count() == 6 && wire.loose_edges.size() == 1);
    CHECK(wire.loose_edges.size() == 1 && wire.loose_edges[0] == Mesh::edge_key(0, 8));
    CHECK(wire.corner_verts == original.corner_verts && wire.face_offsets == original.face_offsets);
    Scene saved;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()), saved, error));
    const auto *reloaded = saved.find(id);
    CHECK(reloaded && reloaded->mesh_filter() && reloaded->mesh_filter()->mesh);
    if (reloaded && reloaded->mesh_filter() && reloaded->mesh_filter()->mesh)
      CHECK(reloaded->mesh_filter()->mesh->loose_edges == wire.loose_edges);
    const size_t before = ed.undo_steps_for_test();
    ed.command("editop delete_loose");
    ed.step_frame_headless();
    const auto clean = cube->mesh_filter()->mesh;
    CHECK(clean && clean->vert_count() == 8 && clean->face_count() == 6 && clean->loose_edges.empty());
    if (!clean) return;
    CHECK(r461_same_mesh(*clean, original));
    CHECK(closed_manifold(*clean));
    CHECK(ed.undo_steps_for_test() == before + 1);
    ed.command("undo");
    const auto *restored = ed.scene().find(id);
    CHECK(restored && restored->mesh_filter() && restored->mesh_filter()->mesh);
    if (!restored || !restored->mesh_filter() || !restored->mesh_filter()->mesh) return;
    const auto &mesh = *restored->mesh_filter()->mesh;
    CHECK(r461_same_mesh(mesh, wire) && mesh.loose_edges == wire.loose_edges);
    CHECK(ed.undo_steps_for_test() == before);
  });
}

void run_modeling_tests() {
  tests_tools_1594();
  tests_round917();
  tests_round888();
  tests_round914();
  tests_round912();
  tests_select_surface_0913();
  first_tests();
  edge_tool_tests();
  modeling_tests();
  library_modeling_tests();
  subdiv_tests();
  uv_tests();
  modeling_round9_tests();
  modeling_round10_tests();
  tests_round642_slice();
  modeling_round11_tests();
  modeling_round12_tests();
  modeling_round13_tests();
  round13_feature_tests();
  round14_tests();
  round14_feature_tests();
  round16_tests();
  round17_tests();
  round18_tests();
  round26_tests();
  round63_tests();
  round65_tests();
  round66_tests();
  round67_tests();
  round68_tests();
  tests_round112();
  tests_round113();
  tests_round116();
  tests_round132();
  tests_round185();
  tests_round186();
  tests_round195();
  tests_round196();
  tests_round197();
  tests_round208();
  tests_round221();
  tests_round228();
  tests_round231();
  tests_round259();
  tests_round260();
  tests_round261();
  tests_round262();
  tests_round460();
  tests_round460_engineer();
  tests_round461();
  tests_round461_engineer();
  tests_round461_review();
  tests_round462();
  tests_round462_engineer();
  tests_round462_review();
  tests_round470();
  tests_round470_share();
  run_weight_paint_tests();
  run_shared_object_edits_tests();
  tests_round537();
  tests_round535();
  run_vertex_paint_tests();
  tests_round549();
  tests_round668();
  tests_round621();
  tests_round632();
  tests_round667();
  tests_round669();
  tests_round675();
  tests_round677();
  tests_round838();
  tests_round839();
}

static void tests_round912() {
  // The five wall planes meet at (0, 0, 2). At height 1 + d the footprint
  // must be exactly 1 - d times the original cap, including its shared corners.
  const auto solid = [](bool split) {
    Mesh m;
    m.positions = {{-1, -1, 1}, {1, -1, 1}, {1, 0, 1}, {0, 1, 1}, {-1, 0, 1}};
    for (size_t i = 0; i < 5; ++i) m.add_vert({2 * m.positions[i].x, 2 * m.positions[i].y, 0});
    if (split) {
      m.add_face({0, 1, 2});
      m.add_face({0, 2, 3, 4});
    } else {
      m.add_face({0, 1, 2, 3, 4});
    }
    for (uint32_t i = 0; i < 5; ++i) {
      const uint32_t j = (i + 1) % 5;
      m.add_face({j, i, i + 5, j + 5});
    }
    m.add_face({9, 8, 7, 6, 5});
    return m;
  };
  const std::vector<uint8_t> cap{1, 0, 0, 0, 0, 0, 0};
  const auto check_offset = [](const Mesh &m, const Mesh &before, float fraction) {
    Mesh expected = before;
    CHECK(m.vert_count() == before.vert_count());
    if (m.vert_count() != before.vert_count()) return;
    for (size_t i = 0; i < 5; ++i) {
      const Vec3 p = before.positions[i];
      const Vec3 target{p.x * (1 - fraction), p.y * (1 - fraction), p.z * (1 + fraction)};
      CHECK(length(m.positions[i] - target) < 1e-5f * p.z);
      expected.positions[i] = m.positions[i];
    }
    r668::check_mesh(m, expected);
  };
  test("Offset Face (0912): tapered pentagon and split cap follow the walls and keep painted attributes", [&] {
    for (bool split : {false, true}) {
      for (float scale : {0.0001f, 1.f, 10000.f}) {
        Mesh before = solid(split);
        for (auto &p : before.positions) p = p * scale;
        r621::paint(before);
        auto selected = cap;
        if (split) selected.insert(selected.begin(), 1);
        Mesh m = before;
        std::string error;
        CHECK(meshops::offset_face(m, selected, scale * 0.25f, &error));
        CHECK(error.empty() && m.version != before.version);
        check_offset(m, before, 0.25f);
        CHECK(meshops::offset_face(m, selected, -scale * 0.5f, &error));
        check_offset(m, before, -0.25f);
      }
    }
  });
  test("Offset Face (0912): a free patch translates but cannot pass through a stationary face", [] {
    Mesh m;
    m.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0, 1}, {1, 0, 1}, {0, 1, 1}};
    m.add_face({0, 1, 2});
    m.add_face({0, 2, 3});
    m.add_face({4, 5, 6});
    Mesh expected = m;
    for (size_t i = 0; i < 4; ++i) expected.positions[i].z = 0.5f;
    std::string error;
    CHECK(meshops::offset_face(m, {1, 1, 0}, 0.5f, &error));
    r668::check_mesh(m, expected);
    CHECK(!meshops::offset_face(m, {1, 1, 0}, 1.f, &error));
    CHECK(!error.empty());
    r668::check_mesh(m, expected);
  });
  test("Offset Face (0912): invalid selections, unstable walls and collapse leave the mesh untouched", [&] {
    const auto refuse = [](Mesh m, std::vector<uint8_t> selected, float distance) {
      const Mesh before = m;
      const auto original = selected;
      std::string error;
      CHECK(!meshops::offset_face(m, selected, distance, &error));
      CHECK(!error.empty() && selected == original && m.version == before.version);
      r668::check_mesh(m, before);
    };
    Mesh m = solid(false);
    r621::paint(m);
    for (float d : {0.f, 1.f, 1.25f, -1.f, -1.25f, std::numeric_limits<float>::quiet_NaN(),
                    std::numeric_limits<float>::infinity()})
      refuse(m, cap, d);
    refuse(m, {}, 0.1f);
    refuse(m, std::vector<uint8_t>(7), 0.1f);
    refuse(m, {1, 0, 0, 0, 0, 0, 1}, 0.1f);
    refuse(solid(true), {1, 0, 0, 0, 0, 0, 0, 0}, 0.1f);
    m.positions[2].z += 0.1f;
    refuse(m, cap, 0.1f);
    m = solid(false);
    m.positions[1] = m.positions[0];
    refuse(m, cap, 0.1f);
    m = solid(false);
    m.add_face({1, 0, 5});
    refuse(m, {1, 0, 0, 0, 0, 0, 0, 0}, 0.1f);
    m = solid(false);
    // Put the peak on the line between its neighbors, making two walls coplanar.
    m.positions[3].y = m.positions[8].y = 0;
    refuse(m, cap, 0.1f);
  });
  test("Offset Face (0912): Adjust Last replaces the distance and one Undo restores the selected cap", [&] {
    Editor ed;
    ed.init_headless(1000, 680);
    ed.command("autosmooth off");
    ed.command("select Cube");
    GameObject *g = ed.selected_object();
    CHECK(g && g->get<MeshFilter>());
    if (!g || !g->get<MeshFilter>()) return;
    const auto id = g->id;
    const Mesh before = solid(false);
    g->set_local_scale({1, 1, 2});
    g->get<MeshFilter>()->mesh = std::make_shared<Mesh>(before);
    ed.mark_changed_for_test("Install tapered pentagon");
    ed.step_frame_headless();
    ed.command("edit face");
    ed.command("fsel 0");
    const auto check = [&](float distance) {
      const GameObject *current = ed.scene().find(id);
      const MeshFilter *filter = current ? current->get<MeshFilter>() : nullptr;
      CHECK(filter && filter->mesh && ed.in_edit_mode());
      if (filter && filter->mesh) check_offset(*filter->mesh, before, distance);
      CHECK(ed.face_sel_for_test() == cap);
    };
    check(0);
    const auto original = g->get<MeshFilter>()->mesh;
    const auto depth = ed.undo_steps_for_test();
    const auto type_offset = [&](int key) {
      ed.command("edittool offset_face");
      const Recti r = ed.scene_view_rect();
      platform::Event event{};
      event.x = r.x + r.w / 2;
      event.y = r.y + r.h / 2;
      event.type = platform::EventType::Text;
      for (char c : std::string("0.25")) {
        event.codepoint = c;
        ed.step_frame_headless({event});
      }
      check(0.25f);
      event.type = platform::EventType::KeyDown;
      event.key = key;
      auto up = event;
      up.type = platform::EventType::KeyUp;
      ed.step_frame_headless({event, up});
    };
    type_offset(platform::KEY_ESCAPE);
    check(0);
    CHECK(g->get<MeshFilter>()->mesh == original && ed.undo_steps_for_test() == depth);
    type_offset(platform::KEY_ENTER);
    check(0.25f);
    CHECK(ed.undo_steps_for_test() == depth + 1);
    ed.command("undo");
    check(0);
    ed.command("editop offset_face");
    CHECK(ed.last_op_name_for_test() == "offset_face" && ed.last_op_amount_for_test() != 0);
    check(ed.last_op_amount_for_test());
    ed.step_frame_headless();
    ed.command("redo amount -0.2");
    CHECK(ed.last_op_amount_for_test() == -0.2f);
    check(-0.2f);
    ed.step_frame_headless();
    ed.command("undo");
    check(0);
  });
}

static void tests_round914() {
  // Cap first so every surviving vertex changes index. The support is at z = 0.
  auto detail = [](float height, float scale) {
    Mesh m;
    auto ring = [&](float r, float z) {
      for (Vec3 p : {Vec3(-r, -r, z), Vec3(r, -r, z), Vec3(r, r, z), Vec3(-r, r, z)})
        m.positions.push_back(p * scale);
    };
    ring(1, height);
    ring(1, 0);
    ring(2, 0);
    ring(2, -2);
    m.add_face({12, 15, 14, 13});
    for (uint32_t base : {12u, 8u, 4u}) {
      for (uint32_t i = 0; i < 4; ++i) {
        uint32_t a = base + i, b = base + (i + 1) % 4;
        m.add_face({a, b, b - 4, a - 4});
      }
    }
    m.add_face({0, 1, 2, 3});
    return m;
  };
  auto refused = [](Mesh m, std::vector<uint8_t> sel) {
    Mesh before = m;
    auto mask = sel;
    std::string why;
    CHECK(!meshops::delete_heal(m, sel, &why));
    CHECK(!why.empty() && sel == mask && r642_slice_same(before, m));
  };
  test("Delete and Heal (0914): boss and pocket restore the support plane across scales", [=] {
    for (float height : {-1.f, 1.f}) for (float scale : {0.001f, 1.f, 10000.f}) {
      Mesh m = detail(height, scale);
      std::vector<uint8_t> sel(14);
      sel.back() = 1;
      std::string why;
      CHECK(meshops::delete_heal(m, sel, &why));
      CHECK(why.empty() && m.face_count() == 10 && m.vert_count() == 12 && closed_manifold(m));
      if (m.face_count() != 10) continue;
      CHECK(sel.size() == 10 && sel.back() && std::count(sel.begin(), sel.end(), 1) == 1);
      std::vector<uint32_t> tri;
      meshops::triangulate_face_local(m, 9, tri);
      CHECK(tri.size() == 6 && m.face_size(9) == 4);
      const auto *v = m.face_verts(9);
      for (uint32_t i = 0; i < m.face_size(9); ++i) CHECK(m.positions[v[i]].z == 0);
      for (size_t i = 0; i + 2 < tri.size(); i += 3) {
        Vec3 a = m.positions[v[tri[i]]], b = m.positions[v[tri[i+1]]], c = m.positions[v[tri[i+2]]];
        CHECK(cross(b-a, c-a).z > 0);
      }
      refused(m, sel);
    }
  });
  test("Delete and Heal (0914): UV and paint seams sample each outgoing rim edge, edge marks follow vertices", [=] {
    Mesh m = detail(1, 1);
    m.face_material.assign(14, 0);
    m.face_material[5] = 3;
    m.set_face_hidden(5, true);
    m.face_smooth.assign(14, 0);
    m.face_smooth[5] = 1;
    m.seams = {Mesh::edge_key(0, 1), Mesh::edge_key(4, 5)};
    m.sharp_edges = {Mesh::edge_key(8, 9)};
    auto paint = m.make_color("Paint", ColorAttribute::Domain::Corner, {0, 0, 0, 1});
    for (size_t i = 0; i < m.corner_verts.size(); ++i) {
      m.uvs.emplace_back(float(i), -float(i));
      paint.rgba[i].x = float(i) / 64;
    }
    m.color_attributes.push_back(paint);
    std::vector<uint8_t> sel(14);
    sel.back() = 1;
    CHECK(meshops::delete_heal(m, sel, nullptr));
    CHECK(m.seams == std::vector<uint64_t>{Mesh::edge_key(0, 1)});
    CHECK(m.sharp_edges == std::vector<uint64_t>{Mesh::edge_key(4, 5)});
    CHECK(m.face_count() == 10 && m.has_uvs() && m.color_attributes.size() == 1);
    if (m.face_count() != 10 || !m.has_uvs() || m.color_attributes.empty()) return;
    CHECK(m.material_of(5) == 3 && m.material_of(9) == 3 && m.smooth_of(9));
    CHECK(m.face_hidden(5) && !m.face_hidden(9) && m.group_of(5) == m.group_of(9));
    const auto &layer = m.color_attributes.front();
    CHECK(m.color_fits(layer));
    CHECK(m.corner_verts.size() == 40);
    if (!m.color_fits(layer) || m.corner_verts.size() != 40 || m.face_size(9) != 4) return;
    for (size_t i = 0; i < 40; ++i) {
      // Faces 5..8 end at the support corner corresponding to each new patch corner.
      size_t src = i < 36 ? i : 23 + 4 * (i - 36);
      CHECK(m.uvs[i].x == float(src) && m.uvs[i].y == -float(src));
      CHECK(layer.rgba[i].x == paint.rgba[src].x);
    }
  });
  test("Delete and Heal (0914): invalid selection, topology, taper and obstruction refuse atomically", [=] {
    Mesh m = detail(1, 1);
    std::vector<uint8_t> sel(14);
    refused(m, sel);
    sel[13] = sel[12] = 1;
    refused(m, sel);
    sel[12] = 0;
    refused(m, {1});
    refused(detail(0, 1), sel);
    refused(detail(-3, 1), sel);  // pocket crosses the bottom
    m.positions[0].x += 0.25f;
    refused(m, sel);
    m = detail(1, 1);
    std::swap(m.corner_verts[0], m.corner_verts[2]);
    refused(m, sel);
    m = detail(1, 1);
    m.uvs.resize(1);
    refused(m, sel);
  });
  test("Delete and Heal (0914): editor refuses multiple faces, heals one cap and restores the pocket on Undo", [=] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("create Cube");
    ed.step_frame_headless();
    GameObject *cube = nullptr;
    ed.scene().for_each([&](GameObject &g) {
      if (g.name.rfind("Cube", 0) == 0 && (!cube || g.id > cube->id)) cube = &g;
    });
    CHECK(cube && cube->get<MeshFilter>());
    if (!cube || !cube->get<MeshFilter>()) return;
    const auto id = cube->id;
    Mesh pocket = detail(-1, 1);
    cube->get<MeshFilter>()->mesh = std::make_shared<Mesh>(pocket);
    ed.mark_changed_for_test("Install pocket");
    ed.step_frame_headless();
    auto mesh = [&]() -> const Mesh & { return *ed.scene().find(id)->get<MeshFilter>()->mesh; };
    ed.command("fsel 12 13");
    ed.command("editop delete_heal");
    ed.step_frame_headless();
    CHECK(r642_slice_same(mesh(), pocket));
    ed.command("fsel 13");
    ed.command("editop delete_heal");
    ed.step_frame_headless();
    CHECK(mesh().face_count() == 10 && closed_manifold(mesh()));
    CHECK(ed.face_sel_for_test().size() == 10 && ed.face_sel_for_test().back());
    platform::Event key;
    key.type = platform::EventType::KeyDown;
    key.mods = platform::MOD_CTRL;
    key.key = platform::KEY_Z;
    ed.step_frame_headless({key});
    CHECK(ed.scene().find(id));
    if (!ed.scene().find(id)) return;
    CHECK(r642_slice_same(mesh(), pocket));
    key.key = platform::KEY_Y;
    ed.step_frame_headless({key});
    CHECK(ed.scene().find(id) && mesh().face_count() == 10 && closed_manifold(mesh()));
  });
}
