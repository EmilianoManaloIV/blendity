// SPDX-License-Identifier: GPL-2.0-or-later
// Modifiers on a Blockout piece (round 514, task 0496, ADR 0138): a piece's stack is ordinary modifier components on its object,
// shown in its Inspector, refused where a piece cannot take one, keyed by its numbers and stack but never its place.
#include "test_common.h"

#include "../src/scene/blockout_object.h"
#include "../src/scene/blockout_piece_stack.h"
#include "../src/scene/raycast.h"

#include <cstring>
#include <functional>
#include <limits>
#include <map>

using namespace bl;

namespace {

using R514ET = platform::EventType;

platform::Event r514_ev(R514ET t, int x, int y) {
  platform::Event e;
  e.type = t, e.x = x, e.y = y;
  return e;
}

platform::Event r514_key(int key) {
  platform::Event e;
  e.type = R514ET::KeyDown, e.key = key;
  return e;
}

void r514_settle(Editor &ed, int frames = 2) {
  for (int i = 0; i < frames; i++) ed.step_frame_headless();
}

void r514_click(Editor &ed, int x, int y) {
  ed.step_frame_headless({r514_ev(R514ET::MouseMove, x, y)});
  ed.step_frame_headless({r514_ev(R514ET::MouseDown, x, y)});
  ed.step_frame_headless({r514_ev(R514ET::MouseUp, x, y)});
}

/* A recorded control clicked by its key; false when it is not showing. */
bool r514_click_key(Editor &ed, const std::string &key) {
  ed.record_buttons_for_test(true);
  r514_settle(ed, 2);
  Recti r;
  if (!ed.button_rect_for_test(key, r)) return false;
  r514_click(ed, r.x + r.w / 2, r.y + r.h / 2);
  r514_settle(ed, 2);
  return true;
}

/* A new Blockout with its 2 m box selected (what `blockout new` makes). */
GameObject *r514_box(Editor &ed) {
  ed.command("blockout new");
  ed.command("blockout wait");
  GameObject *box = nullptr;
  ed.scene().for_each([&](GameObject &g) {
    if (g.get<BlockoutPiece>() && !box) box = &g;
  });
  return box;
}

const Mesh *r514_mesh(const GameObject &bo) {
  const MeshFilter *mf = bo.get<MeshFilter>();
  return mf && mf->mesh ? mf->mesh.get() : nullptr;
}

AABB r514_bounds(const GameObject &bo) {
  AABB b;
  if (const Mesh *m = r514_mesh(bo))
    for (const Vec3 &v : m->positions) b.add(v);
  return b;
}

/* The Blockout's mesh is what its pieces build as numbers alone (no stack): the path a piece without modifiers takes, bit for bit. */
bool r514_numbers_build(const GameObject &bo) {
  std::vector<blockout::Piece> pieces;
  blockout::Settings st;
  blockout_snapshot(bo, pieces, st);
  Mesh ref;
  const Mesh *m = r514_mesh(bo);
  return m && blockout::build(pieces, st, ref) && ref.positions.size() == m->positions.size() && ref.face_offsets == m->face_offsets &&
         ref.corner_verts == m->corner_verts && (ref.positions.empty() || std::memcmp(ref.positions.data(), m->positions.data(), ref.positions.size() * sizeof(Vec3)) == 0);
}

/* Whether Decimate does anything in this build: it is meshoptimizer's (BL_WITH_MESHOPT), and without Blender's libraries it leaves the mesh
 * as it was - so a stack can't be decimated to nothing there, and the tests of that refusal have nothing to see. */
bool r514_decimate_here() { return meshops::decimate_available(); }

size_t r514_count(const GameObject &g, const char *type) {
  size_t n = 0;
  for (const auto &c : g.components) n += std::string(c->type_name()) == type;
  return n;
}

/* Edges with other than two faces (0: closed). */
size_t r514_open_edges(const Mesh &m) {
  std::map<std::pair<uint32_t, uint32_t>, int> n;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t a0 = m.face_offsets[f], a1 = m.face_offsets[f + 1];
    for (uint32_t c = a0; c < a1; c++) {
      uint32_t u = m.corner_verts[c], v = m.corner_verts[c + 1 < a1 ? c + 1 : a0];
      if (u > v) std::swap(u, v);
      n[{u, v}]++;
    }
  }
  size_t bad = 0;
  for (const auto &e : n) bad += e.second != 2;
  return bad;
}

void r514_shapes() {
  test("blockout piece modifiers: a piece's shape is one closed outward surface - a Bevel gives 26 faces as on the Cube primitive; an Array of touching boxes is one long box, with gaps three boxes; workers off and on alike", [] {
    {
      BevelModifier bev;
      MeshPtr cube = primitives::cube(2.0f);
      Mesh c = *cube;
      run_modifier(bev, c);
      blockout::Piece numbers;
      numbers.shape = blockout::Shape::Box, numbers.size = Vec3(2.0f);
      Mesh k;
      blockout::piece_shape_mesh(numbers, k);
      const size_t kv = k.vert_count(), kf = k.face_count();
      run_modifier(bev, k);
      std::printf("    primitives::cube %zu points -> bevel %zu faces, %zu open edges; the kernel's box %zu points %zu faces -> bevel %zu faces, %zu open edges\n", cube->vert_count(),
                  c.face_count(), r514_open_edges(c), kv, kf, k.face_count(), r514_open_edges(k));
      /* Found while building round 514: the kernel's local box is not wound one way before it is placed, and a Bevel over it left four
       * corners open (22 faces, 12 open edges) - the Blockout then meshed the piece on the grid. piece_shape_mesh winds it outward. */
      CHECK(r514_open_edges(k) == 0 && k.face_count() == c.face_count());
    }
    for (const char *type : {"BevelModifier", "ArrayModifier", "ArrayGap"})
      for (int workers = 0; workers < 2; workers++) {
        blockout_piece_stack_cache_clear();
        Editor ed;
        ed.init_headless(900, 600);
        ed.set_async_jobs_for_test(workers != 0);
        GameObject *box = r514_box(ed);
        if (!box) continue;
        GameObject *bo = blockout_of_piece(*box);
        ed.command("select " + box->name);
        const bool gap = std::string(type) == "ArrayGap";
        ed.command(std::string("component ") + (gap ? "ArrayModifier" : type));
        if (gap) box->get<ArrayModifier>()->relative_offset = Vec3(1.5f, 0.0f, 0.0f);
        ed.command("blockout wait");
        blockout::Piece numbers = box->get<BlockoutPiece>()->to_piece(box->id, Mat4::identity());
        Mesh shape;
        blockout::piece_shape_mesh(numbers, shape);
        std::vector<const Component *> stack;
        blockout_piece_stack(*box, stack);
        blockout_piece_stack_run(stack, shape);
        const Mesh *m = r514_mesh(*bo);
        const BlockoutStatus &st = bo->get<Blockout>()->state.status;
        std::printf("    %s workers %d: stack mesh %zu faces, %zu open edges; result %zu faces, %zu points; refusal '%s'\n", type, workers, shape.face_count(),
                    r514_open_edges(shape), m ? m->face_count() : 0, m ? m->vert_count() : 0, st.refusal.c_str());
        CHECK(r514_open_edges(shape) == 0 && st.refusal.empty());
        const size_t want = std::string(type) == "BevelModifier" ? 26 : gap ? 18 : 6;  // (touching boxes are one box; apart, three)
        /* The face count is the exact path's. A build without it (no Blender libraries: CI's Linux) meshes the bevelled box on the grid, which
         * keeps the chamfers but not one face each (19 faces seen there): there it is closed and more than a box. */
        if (blockout::crisp_available() || std::string(type) != "BevelModifier") CHECK(m && m->face_count() == want);
        else CHECK(m && m->face_count() > 6 && r514_open_edges(*m) == 0);
      }
  });
}

void tests_round514() {
  test("blockout piece modifiers: a selected piece shows a Modifiers section; Add Modifier > Bevel puts a Bevel on the piece, Boolean is off for a piece", [] {
    Editor ed;
    ed.init_headless(1500, 1400);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    ed.command("select " + box->name);
    CHECK(r514_click_key(ed, "Add Modifier"));  // (the section is there for a piece)
    CHECK(r514_click_key(ed, "menu:Bevel"));
    CHECK(r514_count(*box, "BevelModifier") == 1);
    CHECK(blockout_piece_stack_live(*box));
    CHECK(r514_click_key(ed, "Add Modifier"));
    CHECK(r514_click_key(ed, "menu:Boolean"));  // (off: clicking it adds nothing - and the menu stays open, as for any item that is off)
    CHECK(r514_count(*box, "BooleanModifier") == 0);
    ed.step_frame_headless({r514_key(platform::KEY_ESCAPE)});
    ed.command("undo");
    r514_settle(ed, 2);
    GameObject *again = ed.scene().find_by_name(box->name);
    CHECK(again && r514_count(*again, "BevelModifier") == 0);
  });

  test("blockout piece modifiers: Bevel, Array, Mirror, Subdivision and Curve are offered; Boolean, Lattice, Armature and Smooth Normals each have a refusal reason", [] {
    // ADR 0177 replaces Curve's original refusal with a detached reference.
    for (const char *t : {"BevelModifier", "ArrayModifier", "MirrorModifier", "SolidifyModifier", "SubdivisionSurface", "DisplaceModifier", "DecimateModifier",
                          "TriangulateModifier", "WeldModifier", "WireframeModifier", "ScrewModifier", "CastModifier", "SimpleDeformModifier", "SmoothModifier", "CurveModifier"})
      CHECK(blockout_piece_modifier_refusal(t).empty());
    for (const char *t : {"BooleanModifier", "LatticeModifier", "MeshDeformModifier", "SkinModifier", "NormalTransferModifier", "SmoothNormalsModifier"}) {
      const std::string why = blockout_piece_modifier_refusal(t);
      std::printf("    %s: %s\n", t, why.c_str());
      CHECK(!why.empty());
    }
  });

  /* (Round 546 changed this on purpose, ADR 0150: a door or window takes a stack now - its Array and Mirror repeat it, the rest reshape its
   * hole - so the door and window rows went from both tests below; tests/test_blockout_opening_modifiers.cpp checks what it does.) */
  test("blockout piece modifiers: room and Intersect stacks preserve shell, air and trim roles", [] {
    Editor ed;
    ed.init_headless(1500, 1400);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    BlockoutPiece *bp = box->get<BlockoutPiece>();
    CHECK(blockout_piece_stack_refusal(*bp).empty());
    ed.command("select " + box->name);
    ed.command("component BevelModifier");
    CHECK(r514_count(*box, "BevelModifier") == 1);
    for (bool room_piece : {true, false}) {
      const BlockoutPiece keep = *bp;
      bp->room = room_piece;
      bp->operation = room_piece ? (int)blockout::Op::Add : (int)blockout::Op::Intersect;
      CHECK(blockout_piece_stack_refusal(*bp).empty());
      CHECK(blockout_piece_stack_live(*box));
      CHECK(blockout_piece_stack_hash(*box) != 0);
      std::vector<blockout::Piece> pieces{bp->to_piece(box->id, Mat4::identity())};
      BlockoutSurface surface;
      blockout_piece_stack_note(*box, pieces[0], 0, surface);
      blockout_piece_stacks_apply(pieces, surface);
      CHECK(blockout_piece_stacked(surface, 0, pieces[0]));
      if (bp->room) {
        const auto &room = pieces[0].room_stack;
        CHECK(room && room->parts.size() == 2);
        if (room && room->parts.size() == 2) CHECK(!room->parts[0].air && room->parts[1].air);
      } else {
        CHECK(pieces[0].stacked_intersect && pieces[0].op == blockout::Op::Intersect);
        blockout::Piece stock;
        stock.id = box->id + 100;
        stock.size = Vec3(4.0f);
        pieces.insert(pieces.begin(), stock);
      }
      blockout::Settings settings;
      settings.path = blockout::Path::Field;
      Mesh built;
      blockout::Faces faces;
      blockout::Report report;
      CHECK(blockout::build(pieces, settings, built, &faces, &report));
      CHECK(report.skipped.empty());
      CHECK(built.face_count() != 0);
      CHECK(std::find(faces.piece.begin(), faces.piece.end(), box->id) != faces.piece.end());
      *bp = keep;
    }
    CHECK(blockout_piece_stack_live(*box));
    CHECK(r514_click_key(ed, "Add Modifier"));  // (the section shows for every piece; a door's says why it takes none)
  });

  test("blockout piece modifiers: the stack's key follows its modifiers' fields and order, a switched-off modifier, and never the piece's place", [] {
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    CHECK(blockout_piece_stack_hash(*box) == 0);
    ed.command("select " + box->name);
    ed.command("component BevelModifier");
    const uint64_t one = blockout_piece_stack_hash(*box);
    CHECK(one != 0);
    box->set_local_position(box->local().position + Vec3(3.0f, 1.0f, -2.0f));
    box->set_local_rotation(Quat::euler(Vec3(0.0f, 30.0f, 0.0f)));
    CHECK(blockout_piece_stack_hash(*box) == one);  // (moved and turned: the same evaluated mesh)
    box->get<BevelModifier>()->width = 0.2f;
    const uint64_t wider = blockout_piece_stack_hash(*box);
    CHECK(wider != one);
    ed.command("component ArrayModifier");
    const uint64_t two = blockout_piece_stack_hash(*box);
    CHECK(two != wider);
    box->get<ArrayModifier>()->enabled = false;
    CHECK(blockout_piece_stack_hash(*box) == wider);  // (off: as if it were not there)
    ed.command("component BooleanModifier");          // (not taken: no part of the stack)
    CHECK(blockout_piece_stack_hash(*box) == wider);
  });

  test("blockout piece modifiers: Ctrl+D on a piece with a stack makes a piece with the same stack; save and open keep it", [] {
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    ed.command("select " + box->name);
    ed.command("component ArrayModifier");
    box->get<ArrayModifier>()->count = 4;
    const uint64_t key = blockout_piece_stack_hash(*box);
    ed.command("duplicate");
    r514_settle(ed, 2);
    size_t with = 0;
    ed.scene().for_each([&](GameObject &g) {
      if (g.get<BlockoutPiece>() && blockout_piece_stack_hash(g) == key) with++;
    });
    CHECK(with == 2);
    const std::string path = std::string(std::getenv("BLENDITY_PROJECT") ? std::getenv("BLENDITY_PROJECT") : ".") + "/r514_piece_stack.scene";
    ed.command("save " + path);
    Editor ed2;
    ed2.init_headless(900, 600);
    ed2.command("open " + path);
    size_t loaded = 0;
    ed2.scene().for_each([&](GameObject &g) {
      if (g.get<BlockoutPiece>() && blockout_piece_stack_hash(g) == key && g.get<ArrayModifier>() && g.get<ArrayModifier>()->count == 4) loaded++;
    });
    CHECK(loaded == 2);
  });

  test("blockout piece modifiers: a Bevel on a piece bevels that piece in the Blockout's mesh; an Array of 3 makes it three long; a piece with no modifier builds as before, bit for bit", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    CHECK(bo && r514_numbers_build(*bo));  // (no modifier: the numbers' build)
    ed.mark_changed_for_test("the box");  // (the step the undo below goes back to)
    r514_settle(ed, 2);
    const size_t faces0 = r514_mesh(*bo)->face_count();
    const AABB b0 = r514_bounds(*bo);
    ed.command("select " + box->name);
    ed.command("component BevelModifier");
    box->get<BevelModifier>()->width = 0.2f;
    box->get<BevelModifier>()->limit_method = 0;  // (every edge)
    ed.command("blockout wait");
    {
      blockout::Piece numbers = box->get<BlockoutPiece>()->to_piece(box->id, Mat4::identity());
      Mesh shape;
      CHECK(blockout::piece_shape_mesh(numbers, shape));
      std::vector<const Component *> stack;
      blockout_piece_stack(*box, stack);
      blockout_piece_stack_run(stack, shape);
      std::printf("    the box's shape: %zu faces; bevelled by its stack: %zu faces, %zu points\n", (size_t)6, shape.face_count(), shape.vert_count());
    }
    const size_t faces1 = r514_mesh(*bo)->face_count();
    const AABB b1 = r514_bounds(*bo);
    std::printf("    a 2 m box: %zu faces; bevelled 0.2 m: %zu faces\n", faces0, faces1);
    CHECK(faces1 > faces0);
    CHECK(std::fabs(b1.max.x - b0.max.x) < 1e-3f && std::fabs(b1.min.y - b0.min.y) < 1e-3f);  // (a bevel keeps the box's bounds)
    CHECK(!r514_numbers_build(*bo));
    const std::string bo_name = bo->name;  // (the undo replaces the scene's objects: names, not pointers)
    ed.command("undo");
    ed.command("blockout wait");
    bo = ed.scene().find_by_name(bo_name);
    CHECK(bo && r514_numbers_build(*bo));  // (undo: the numbers again)
    GameObject *box2 = nullptr;
    ed.scene().for_each([&](GameObject &g) {
      if (g.get<BlockoutPiece>() && !box2) box2 = &g;
    });
    CHECK(box2 != nullptr);
    if (!box2 || !bo) return;
    ed.command("select " + box2->name);
    ed.command("component ArrayModifier");
    box2->get<ArrayModifier>()->count = 3;
    ed.command("blockout wait");
    const AABB b3 = r514_bounds(*bo);
    std::printf("    an Array of 3: x %.3f .. %.3f\n", b3.min.x, b3.max.x);
    CHECK(std::fabs((b3.max.x - b3.min.x) - 3.0f * (b0.max.x - b0.min.x)) < 1e-3f);
  });

  test("blockout piece modifiers: moving and turning a piece with a stack takes its mesh from the cache; changing a modifier's number or the piece's size evaluates it once", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    ed.command("select " + box->name);
    ed.command("component BevelModifier");
    ed.command("blockout wait");
    const uint64_t e0 = blockout_piece_stack_evaluations();
    for (int k = 1; k <= 5; k++) {
      box->set_local_position(Vec3(0.5f * (float)k, 0.0f, 0.0f));
      box->set_local_rotation(Quat::euler(Vec3(0.0f, 10.0f * (float)k, 0.0f)));
      ed.command("blockout wait");
    }
    CHECK(blockout_piece_stack_evaluations() == e0);  // (five moves, no evaluation)
    box->get<BevelModifier>()->width = 0.15f;
    ed.command("blockout wait");
    CHECK(blockout_piece_stack_evaluations() == e0 + 1);
    box->get<BlockoutPiece>()->size.x = 3.0f;
    ed.command("blockout wait");
    CHECK(blockout_piece_stack_evaluations() == e0 + 2);
  });

  test("blockout piece modifiers: with workers on, a drag of a stacked piece evaluates nothing and the mesh follows; the Blockout's status names the piece", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    ed.set_async_jobs_for_test(true);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    ed.command("select " + box->name);
    ed.command("component ArrayModifier");
    ed.command("blockout wait");
    const uint64_t e0 = blockout_piece_stack_evaluations();
    for (int k = 1; k <= 30; k++) {
      box->set_local_position(Vec3(0.1f * (float)k, 0.0f, 0.0f));
      ed.step_frame_headless();
    }
    ed.command("blockout wait");
    CHECK(blockout_piece_stack_evaluations() == e0);
    if (bo) std::printf("    after the drag: x %.3f .. %.3f, the piece at x %.3f\n", r514_bounds(*bo).min.x, r514_bounds(*bo).max.x, box->local().position.x);
    CHECK(bo && std::fabs(r514_bounds(*bo).min.x - (3.0f - 1.0f)) < 1e-3f);  // (the array's first box where the piece is now: x 3 - 1)
    std::vector<std::pair<std::string, bool>> lines;
    if (bo) blockout_piece_stack_status(*bo, lines);
    bool named = false;
    for (const auto &l : lines) named = named || (l.first.find(box->name) != std::string::npos && l.first.find("built as a mesh") != std::string::npos);
    CHECK(named);
  });

  test("blockout piece modifiers: a thousand changed stacks keep the cache of evaluated meshes under its caps; New Scene empties it; the status says how full it is", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    ed.command("select " + box->name);
    ed.command("component BevelModifier");
    size_t most = 0, most_bytes = 0;
    for (int k = 0; k < 1000; k++) {
      box->get<BevelModifier>()->width = 0.01f + 0.0003f * (float)k;  // (a new key each time)
      ed.command("blockout wait");
      size_t entries = 0, bytes = 0;
      blockout_piece_stack_cache_size(entries, bytes);
      most = std::max(most, entries), most_bytes = std::max(most_bytes, bytes);
    }
    std::printf("    1000 changed stacks: at most %zu entries (cap %zu), %.2f MB (cap %.0f MB)\n", most, blockout_piece_stack_cache_limit(false), (double)most_bytes / 1048576.0,
                (double)blockout_piece_stack_cache_limit(true) / 1048576.0);
    CHECK(most <= blockout_piece_stack_cache_limit(false));
    CHECK(most_bytes <= blockout_piece_stack_cache_limit(true));
    CHECK(most > 0);
    std::vector<std::pair<std::string, bool>> lines;
    if (bo) blockout_piece_stack_status(*bo, lines);
    bool said = false;
    for (const auto &l : lines) said = said || l.first.find("Evaluated piece stacks kept") != std::string::npos;
    CHECK(said);
    ed.command("newscene");
    size_t entries = 1, bytes = 1;
    blockout_piece_stack_cache_size(entries, bytes);
    CHECK(entries == 0 && bytes == 0);
  });
}


/* ================================================================================================================================
 * Round 514, the test engineer's part (spec 0496's acceptance criteria, each with real events where it says so). Helpers are copies
 * of the ones in test_blockout_modifiers.cpp and test_blockout_join.cpp (those live in anonymous namespaces), prefixed r514e_.
 * ================================================================================================================================ */

GameObject *r514e_hand(Editor &ed, const char *name = "Blockout") {
  GameObject *g = ed.scene().create(name);
  g->add<Blockout>();
  g->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  g->add<MeshRenderer>();
  return g;
}

GameObject *r514e_piece(Editor &ed, GameObject &parent, const char *name, int shape, int op, Vec3 at, Vec3 size = Vec3(1.0f), float radius = 0.5f, float height = 1.0f) {
  GameObject *g = ed.scene().create(name, &parent);
  BlockoutPiece *p = g->add<BlockoutPiece>();
  p->shape = shape, p->operation = op, p->size = size, p->radius = radius, p->height = height;
  g->set_local_position(at);
  return g;
}

void r514e_empty(Editor &ed) {
  std::vector<GameObject *> roots;
  ed.scene().for_each([&](GameObject &g) {
    if (!g.parent) roots.push_back(&g);
  });
  ed.scene().destroy(roots);
  ed.clear_selection_for_test();
}

/* The Blockout's build landed and the Blockout's own stack (round 502) is adopted, workers on or off. */
void r514e_land(Editor &ed, GameObject &bo) {
  ed.command("blockout wait");
  for (int f = 0; f < 3000; f++) {
    ed.step_frame_headless();
    (void)bo.evaluated_mesh();
    if (!ed.eval_jobs_running_for_test() && !ed.blockout_jobs_running_for_test() && !bo.evaluation_pending(0)) break;
  }
  ed.step_frame_headless();
}

size_t r514e_mark() {
  std::vector<LogEntry> tmp;
  return Log::fetch((size_t)1 << 40, tmp);
}
std::string r514e_log_since(size_t mark) {
  std::vector<LogEntry> v;
  Log::fetch(mark, v);
  std::string s;
  for (const LogEntry &e : v) s += e.text + "\n";
  return s;
}

/* A key with the mouse over the Scene view, as a user presses it. */
void r514e_press(Editor &ed, int key, int mods = 0) {
  const Recti r = ed.scene_view_rect();
  ed.step_frame_headless({r514_ev(R514ET::MouseMove, r.x + r.w / 2, r.y + r.h / 2)});
  platform::Event d;
  d.type = R514ET::KeyDown, d.key = key, d.mods = mods;
  ed.step_frame_headless({d});
  platform::Event u = d;
  u.type = R514ET::KeyUp;
  ed.step_frame_headless({u});
  ed.step_frame_headless();
}

/* A face handle taken, pulled to the pixel of a world point and let go. */
bool r514e_pull(Editor &ed, const char *handle, Vec3 to, int mods = 0) {
  int hx = 0, hy = 0, tx = 0, ty = 0;
  if (!ed.blockout_handle_pixel_for_test(handle, hx, hy) || !ed.project_to_window(to, tx, ty)) return false;
  platform::Event e = r514_ev(R514ET::MouseMove, hx, hy);
  e.mods = mods;
  ed.step_frame_headless({e});
  e.type = R514ET::MouseDown;
  ed.step_frame_headless({e});
  if (!ed.blockout_dragging_for_test()) return false;
  e = r514_ev(R514ET::MouseMove, tx, ty), e.mods = mods;
  ed.step_frame_headless({e});
  e.type = R514ET::MouseUp;
  ed.step_frame_headless({e});
  r514_settle(ed, 3);
  return true;
}

GameObject *r514e_click_world(Editor &ed, Vec3 world) {
  int x = 0, y = 0;
  if (!ed.project_to_window(world, x, y)) return nullptr;
  ed.clear_selection_for_test();
  r514_click(ed, x, y);
  r34_steps(ed, 2);
  return ed.selection_size_for_test() == 1 ? ed.active_object_for_test() : nullptr;
}

/* A face as its corners' coordinates, starting at its least corner: what "the same face" means whatever the point order of the mesh. */
using R514Poly = std::vector<float>;
std::vector<R514Poly> r514e_faces(const Mesh &m, const std::function<bool(Vec3)> &keep) {
  std::vector<R514Poly> out;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t a = m.face_offsets[f], b = m.face_offsets[f + 1];
    if (b <= a) continue;
    float cx = 0, cy = 0, cz = 0;
    for (uint32_t i = a; i < b; i++) {
      const Vec3 &p = m.positions[m.corner_verts[i]];
      cx += p.x, cy += p.y, cz += p.z;
    }
    const float n = (float)(b - a);
    if (!keep(Vec3(cx / n, cy / n, cz / n))) continue;
    auto less = [](const Vec3 &p, const Vec3 &q) { return p.x != q.x ? p.x < q.x : p.y != q.y ? p.y < q.y : p.z < q.z; };
    uint32_t first = a;
    for (uint32_t i = a + 1; i < b; i++)
      if (less(m.positions[m.corner_verts[i]], m.positions[m.corner_verts[first]])) first = i;
    R514Poly poly;
    for (uint32_t k = 0; k < b - a; k++) {
      const Vec3 &p = m.positions[m.corner_verts[a + (first - a + k) % (b - a)]];
      poly.push_back(p.x), poly.push_back(p.y), poly.push_back(p.z);
    }
    out.push_back(poly);
  }
  std::sort(out.begin(), out.end());
  return out;
}
std::vector<R514Poly> r514e_all_faces(const Mesh &m) {
  return r514e_faces(m, [](Vec3) { return true; });
}

/* Pieces of the surface the faces `take` make, joined by shared points. */
size_t r514e_components(const Mesh &m, const std::function<bool(size_t)> &take) {
  std::vector<uint32_t> parent(m.positions.size());
  for (size_t i = 0; i < parent.size(); i++) parent[i] = (uint32_t)i;
  std::function<uint32_t(uint32_t)> find = [&](uint32_t v) {
    while (parent[v] != v) v = parent[v] = parent[parent[v]];
    return v;
  };
  std::vector<char> used(parent.size(), 0);
  for (size_t f = 0; f < m.face_count(); f++) {
    if (!take(f)) continue;
    const uint32_t a = m.face_offsets[f], b = m.face_offsets[f + 1];
    for (uint32_t i = a; i < b; i++) {
      used[m.corner_verts[i]] = 1;
      parent[find(m.corner_verts[i])] = find(m.corner_verts[a]);
    }
  }
  size_t roots = 0;
  for (size_t i = 0; i < parent.size(); i++) roots += used[i] && find((uint32_t)i) == (uint32_t)i;
  return roots;
}

/* The mesh's points in a piece's own space. */
AABB r514e_local_bounds(const Mesh &m, const Mat4 &to_piece) {
  AABB b;
  for (const Vec3 &v : m.positions) b.add(to_piece.point(v));
  return b;
}

/* Structurally valid and finite, closed, outward. */
bool r514e_valid(const Mesh &m) {
  if (m.face_offsets.empty()) return m.corner_verts.empty();
  if (m.face_offsets.front() != 0 || m.face_offsets.back() != m.corner_verts.size()) return false;
  for (size_t f = 0; f + 1 < m.face_offsets.size(); f++)
    if (m.face_offsets[f + 1] < m.face_offsets[f]) return false;
  for (uint32_t v : m.corner_verts)
    if (v >= m.positions.size()) return false;
  for (const Vec3 &p : m.positions)
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
  return true;
}
double r514e_volume(const Mesh &m) {
  double v = 0;
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t a = m.face_offsets[f], b = m.face_offsets[f + 1];
    const Vec3 p0 = m.positions[m.corner_verts[a]];
    for (uint32_t i = a + 1; i + 1 < b; i++) {
      const Vec3 p1 = m.positions[m.corner_verts[i]], p2 = m.positions[m.corner_verts[i + 1]];
      v += (double)dot(p0, cross(p1, p2)) / 6.0;
    }
  }
  return v;
}

/* The same mesh, point for point. Coordinates compare by value, not by bits: the build makes -0 and 0 one point (a Mirror through 0 welds), so a
 * stack's mesh holds 0 where the modifier alone wrote -0 - the same place. */
bool r514e_bits(const Mesh &a, const Mesh &b) {
  if (a.positions.size() != b.positions.size() || a.face_offsets != b.face_offsets || a.corner_verts != b.corner_verts) return false;
  for (size_t i = 0; i < a.positions.size(); i++)
    if (a.positions[i].x != b.positions[i].x || a.positions[i].y != b.positions[i].y || a.positions[i].z != b.positions[i].z) return false;
  return true;
}

/* What the Blockout's pieces build from scratch: the stacks evaluated again with an emptied cache (so not a mesh the cache kept). */
bool r514e_scratch(const GameObject &bo, Mesh &out) {
  blockout_piece_stack_cache_clear();
  std::vector<blockout::Piece> pieces;
  blockout::Settings st;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(bo, pieces, st, &notes);
  blockout_piece_stacks_apply(pieces, notes.surface);
  return blockout::build(pieces, st, out);
}

size_t r514e_modifiers(const GameObject &g) {
  size_t n = 0;
  for (const auto &c : g.components) n += c->is_modifier();
  return n;
}

GameObject *r514e_find_piece(Editor &ed, const char *name) {
  GameObject *g = ed.scene().find_by_name(name);
  return g && g->get<BlockoutPiece>() ? g : nullptr;
}

/* A column and a far box: the scene of the first criterion. */
struct R514eColumn {
  GameObject *bo = nullptr, *col = nullptr, *far_box = nullptr;
};
R514eColumn r514e_column_scene(Editor &ed) {
  r514e_empty(ed);
  R514eColumn s;
  s.bo = r514e_hand(ed);
  s.col = r514e_piece(ed, *s.bo, "Column", 1, 0, {0.0f, 0.75f, 0.0f}, Vec3(1.0f), 0.5f, 1.5f);
  s.far_box = r514e_piece(ed, *s.bo, "Far", 0, 0, {20.0f, 0.5f, 0.0f}, {2.0f, 1.0f, 2.0f});
  ed.mark_changed_for_test("r514e setup");
  r514e_land(ed, *s.bo);
  return s;
}
const auto r514e_far = [](Vec3 c) { return c.x > 10.0f; };
const auto r514e_near = [](Vec3 c) { return c.x <= 10.0f; };

void tests_round514_engineer_a() {
  /* ---- Criterion 1 ---- */
  test("blockout piece modifiers: Add Modifier > Bevel clicked on a selected column bevels it in the Blockout and leaves the far box face for face; `component BevelModifier` gives the same mesh; undo removes it in one step, redo brings it back", [] {
    blockout_piece_stack_cache_clear();
    std::vector<R514Poly> via_ui;
    {
      Editor ed;
      ed.init_headless(1500, 1400);
      R514eColumn s = r514e_column_scene(ed);
      CHECK(s.bo && s.col && s.far_box);
      if (!s.bo) return;
      const std::vector<R514Poly> far0 = r514e_faces(*r514_mesh(*s.bo), r514e_far);
      const size_t near0 = r514e_faces(*r514_mesh(*s.bo), r514e_near).size();
      CHECK(!far0.empty() && near0 > 0);
      ed.select_for_test(s.col->id, false);
      const size_t depth = ed.undo_depth_for_test();
      CHECK(r514_click_key(ed, "Add Modifier"));
      CHECK(r514_click_key(ed, "menu:Bevel"));
      r514e_land(ed, *s.bo);
      CHECK(r514_count(*s.col, "BevelModifier") == 1);
      CHECK(ed.undo_depth_for_test() == depth + 1);  // (one click, one step)
      const size_t near1 = r514e_faces(*r514_mesh(*s.bo), r514e_near).size();
      std::printf("    the column: %zu faces, bevelled %zu faces; the far box %zu faces\n", near0, near1, far0.size());
      CHECK(near1 > near0);                                                             // (the column is bevelled)
      CHECK(r514e_faces(*r514_mesh(*s.bo), r514e_far) == far0);                          // (the far box: the same faces, bit for bit)
      CHECK(!r514_numbers_build(*s.bo));
      via_ui = r514e_all_faces(*r514_mesh(*s.bo));
      const std::vector<R514Poly> far1 = far0;
      ed.command("undo");
      r514_settle(ed, 2);
      GameObject *bo = ed.scene().find_by_name("Blockout");
      GameObject *col = r514e_find_piece(ed, "Column");
      CHECK(bo && col);
      if (!bo || !col) return;
      r514e_land(ed, *bo);
      CHECK(r514_count(*col, "BevelModifier") == 0 && ed.undo_depth_for_test() == depth);  // (one undo took the whole add away)
      CHECK(r514_numbers_build(*bo));
      CHECK(r514e_faces(*r514_mesh(*bo), r514e_near).size() == near0 && r514e_faces(*r514_mesh(*bo), r514e_far) == far1);
      ed.command("redo");
      r514_settle(ed, 2);
      bo = ed.scene().find_by_name("Blockout");
      col = r514e_find_piece(ed, "Column");
      CHECK(bo && col);
      if (!bo || !col) return;
      r514e_land(ed, *bo);
      CHECK(r514_count(*col, "BevelModifier") == 1);
      CHECK(r514e_all_faces(*r514_mesh(*bo)) == via_ui);  // (redo: the same bevelled mesh)
    }
    {
      Editor ed;
      ed.init_headless(900, 600);
      R514eColumn s = r514e_column_scene(ed);
      if (!s.bo) return;
      ed.select_for_test(s.col->id, false);
      ed.command("component BevelModifier");
      r514e_land(ed, *s.bo);
      CHECK(r514_count(*s.col, "BevelModifier") == 1);
      CHECK(r514e_all_faces(*r514_mesh(*s.bo)) == via_ui);  // (the console and the Inspector make the same result)
    }
  });

  test("blockout piece modifiers: Ctrl+D on a stacked piece makes a piece with its own copy of the stack; the saved scene opens and builds the same bevelled mesh, evaluating the stack again", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    R514eColumn s = r514e_column_scene(ed);
    if (!s.bo) return;
    ed.select_for_test(s.col->id, false);
    ed.command("component BevelModifier");
    r514e_land(ed, *s.bo);
    const std::vector<R514Poly> bevelled = r514e_all_faces(*r514_mesh(*s.bo));
    const Mesh one_mesh = *r514_mesh(*s.bo);
    const AABB one_bounds = r514_bounds(*s.bo);
    r514e_press(ed, platform::KEY_D, platform::MOD_CTRL);
    std::vector<GameObject *> stacked;
    ed.scene().for_each([&](GameObject &g) {
      if (g.get<BlockoutPiece>() && g.get<BevelModifier>()) stacked.push_back(&g);
    });
    CHECK(stacked.size() == 2);
    if (stacked.size() != 2) return;
    CHECK(blockout_piece_stack_hash(*stacked[0]) == blockout_piece_stack_hash(*stacked[1]) && blockout_piece_stack_hash(*stacked[0]) != 0);
    CHECK(stacked[0]->get<BevelModifier>() != stacked[1]->get<BevelModifier>());
    stacked[1]->get<BevelModifier>()->width = 0.2f;  // (its own: the other keeps its width)
    CHECK(stacked[0]->get<BevelModifier>()->width == 0.05f);
    CHECK(blockout_piece_stack_hash(*stacked[0]) != blockout_piece_stack_hash(*stacked[1]));
    stacked[1]->get<BevelModifier>()->width = 0.05f;
    r514e_land(ed, *s.bo);
    /* The copy sits exactly on the column: a union of two coincident mesh pieces. Its faces need not be the single column's, bit for bit
     * (that is a boolean of two identical meshes), so what is pinned is: the same box, closed, the same volume - and, below, that the opened
     * scene gives this very mesh. */
    const Mesh &two = *r514_mesh(*s.bo);
    const AABB tb = r514_bounds(*s.bo);
    std::printf("    one bevelled column: %zu faces, volume %.4f; two on one place: %zu faces, volume %.4f, %zu open edges\n", bevelled.size(), r514e_volume(Mesh(one_mesh)),
                two.face_count(), r514e_volume(two), r514_open_edges(two));
    CHECK(r514_open_edges(two) == 0 && r514e_valid(two));
    CHECK(std::fabs(r514e_volume(two) - r514e_volume(Mesh(one_mesh))) < 1e-3 * std::fabs(r514e_volume(Mesh(one_mesh))));
    CHECK(std::fabs(tb.max.x - one_bounds.max.x) < 1e-4f && std::fabs(tb.min.y - one_bounds.min.y) < 1e-4f);
    const std::vector<R514Poly> two_faces = r514e_all_faces(two);
    const std::string dir = ed.resolve_asset_path_for_test("Assets/Scenes");
    fs::make_dirs(dir);
    const std::string path = fs::join(dir, "r514e_stacked.scene");
    fs::remove_file(path);
    ed.command("save " + path);
    for (int i = 0; i < 400 && (!fs::exists(path) || ed.save_job_running_for_test()); i++) ed.step_frame_headless();
    ed.command("newscene");
    const uint64_t evals = blockout_piece_stack_evaluations();
    CHECK(ed.open_scene_for_test(path));
    GameObject *loaded = nullptr;
    for (int i = 0; i < 400 && !loaded; i++) {
      ed.step_frame_headless();
      ed.scene().for_each([&](GameObject &g) {
        if (g.get<Blockout>()) loaded = &g;
      });
    }
    CHECK(loaded != nullptr);
    if (!loaded) return;
    size_t with = 0;
    ed.scene().for_each([&](GameObject &g) { with += g.get<BlockoutPiece>() && g.get<BevelModifier>() && g.get<BevelModifier>()->width == 0.05f; });
    CHECK(with == 2);
    r514e_land(ed, *loaded);
    CHECK(r514e_all_faces(*r514_mesh(*loaded)) == two_faces);  // (the same two pieces, built again from the file: the same bits)
    CHECK(blockout_piece_stack_evaluations() > evals);  // (the cache was emptied by the open: the stack ran again)
    fs::remove_file(path);
  });

  /* ---- Criterion 2 ---- */
  test("blockout piece modifiers: an Array of 10 on a turned column piece gives ten columns along the piece's own turned X, as one added result", [] {
    for (int workers = 0; workers < 2; workers++) {
      blockout_piece_stack_cache_clear();
      Editor ed;
      ed.init_headless(900, 600);
      ed.set_async_jobs_for_test(workers != 0);
      r514e_empty(ed);
      GameObject *bo = r514e_hand(ed);
      GameObject *col = r514e_piece(ed, *bo, "Col", 0, 0, {3.0f, 0.5f, 2.0f}, Vec3(1.0f));
      col->set_local_rotation(Quat::euler(Vec3(0.0f, 30.0f, 0.0f)));
      ed.select_for_test(col->id, false);
      ed.command("component ArrayModifier");
      ArrayModifier *ar = col->get<ArrayModifier>();
      ar->count = 10, ar->relative_offset = Vec3(2.0f, 0.0f, 0.0f), ar->constant_offset = Vec3(0.0f), ar->merge = false;
      r514e_land(ed, *bo);
      const Mesh *m = r514_mesh(*bo);
      CHECK(m != nullptr && r514e_valid(*m));
      if (!m) continue;
      const AABB lb = r514e_local_bounds(*m, blockout_piece_matrix(*col, *bo).inverse());
      std::printf("    workers %d: %zu separate columns; in the piece's own axes x %.3f .. %.3f, y %.3f .. %.3f, z %.3f .. %.3f\n", workers, r514e_components(*m, [](size_t) { return true; }),
                  lb.min.x, lb.max.x, lb.min.y, lb.max.y, lb.min.z, lb.max.z);
      CHECK(r514e_components(*m, [](size_t) { return true; }) == 10);
      CHECK_NEAR(lb.min.x, -0.5, 1e-3);
      CHECK_NEAR(lb.max.x, 18.5, 1e-3);  // (ten 1 m columns 2 m apart along the TURNED x)
      CHECK_NEAR(lb.min.z, -0.5, 1e-3);
      CHECK_NEAR(lb.max.z, 0.5, 1e-3);
      CHECK_NEAR(lb.min.y, -0.5, 1e-3);
      CHECK_NEAR(lb.max.y, 0.5, 1e-3);
      const AABB wb = r514_bounds(*bo);
      CHECK(wb.max.z - wb.min.z > 5.0f);  // (turned: in the world's axes the row is not square to z)
    }
  });

  test("blockout piece modifiers: an Array of 10 on a Subtract column piece cuts ten holes in the slab it passes through", [] {
    for (int workers = 0; workers < 2; workers++) {
      blockout_piece_stack_cache_clear();
      Editor ed;
      ed.init_headless(900, 600);
      ed.set_async_jobs_for_test(workers != 0);
      r514e_empty(ed);
      GameObject *bo = r514e_hand(ed);
      r514e_piece(ed, *bo, "Slab", 0, 0, {5.4f, 0.0f, 0.0f}, {13.0f, 1.0f, 3.0f});
      GameObject *col = r514e_piece(ed, *bo, "Hole", 1, 1, {0.0f, 0.0f, 0.0f}, Vec3(1.0f), 0.3f, 3.0f);
      ed.select_for_test(col->id, false);
      ed.command("component ArrayModifier");
      ArrayModifier *ar = col->get<ArrayModifier>();
      ar->count = 10, ar->relative_offset = Vec3(2.0f, 0.0f, 0.0f), ar->constant_offset = Vec3(0.0f), ar->merge = false;
      r514e_land(ed, *bo);
      const Mesh *m = r514_mesh(*bo);
      const blockout::Faces &faces = bo->get<Blockout>()->state.faces;
      CHECK(m != nullptr && r514e_valid(*m) && r514_open_edges(*m) == 0);
      if (!m || faces.piece.size() != m->face_count()) {
        CHECK(false);
        continue;
      }
      const size_t holes = r514e_components(*m, [&](size_t f) { return faces.piece[f] == col->id; });
      std::printf("    workers %d: %zu faces, %zu hole walls apart (ten wanted)\n", workers, m->face_count(), holes);
      CHECK(holes == 10);
      CHECK(r514e_volume(*m) > 0.0 && r514e_volume(*m) < 13.0 * 3.0 - 10.0 * 3.1415926 * 0.09 + 0.2);  // (the slab less ten bores: 39 - 2.83 m3 at most)
    }
  });

  test("blockout piece modifiers: a Mirror on a turned wing piece (an outline off its origin) mirrors across the piece's own plane, not the world's", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    GameObject *bo = r514e_hand(ed);
    GameObject *wing = r514e_piece(ed, *bo, "Wing", 6, 0, {10.0f, 0.0f, 5.0f}, Vec3(1.0f), 0.5f, 1.0f);
    wing->get<BlockoutPiece>()->outline = {Vec2(1.0f, 0.0f), Vec2(3.0f, 0.0f), Vec2(3.0f, 1.0f), Vec2(1.0f, 1.0f)};
    wing->set_local_rotation(Quat::euler(Vec3(0.0f, 40.0f, 0.0f)));
    r514e_land(ed, *bo);
    const Mesh one = *r514_mesh(*bo);
    CHECK(one.face_count() > 0 && r514e_components(one, [](size_t) { return true; }) == 1);
    ed.select_for_test(wing->id, false);
    ed.command("component MirrorModifier");
    r514e_land(ed, *bo);
    const Mesh *m = r514_mesh(*bo);
    CHECK(m && r514e_valid(*m) && r514_open_edges(*m) == 0);
    if (!m) return;
    const Mat4 inv = blockout_piece_matrix(*wing, *bo).inverse();
    const AABB lb = r514e_local_bounds(*m, inv);
    std::printf("    wing alone %zu faces; mirrored %zu faces in %zu parts; piece-space x %.3f .. %.3f\n", one.face_count(), m->face_count(),
                r514e_components(*m, [](size_t) { return true; }), lb.min.x, lb.max.x);
    CHECK(r514e_components(*m, [](size_t) { return true; }) == 2);
    CHECK_NEAR(lb.min.x, -3.0, 1e-3);
    CHECK_NEAR(lb.max.x, 3.0, 1e-3);
    size_t unmatched = 0;
    for (const Vec3 &v : m->positions) {
      const Vec3 p = inv.point(v);
      bool found = false;
      for (const Vec3 &w : m->positions) {
        const Vec3 q = inv.point(w);
        found = found || (std::fabs(q.x + p.x) < 2e-3f && std::fabs(q.y - p.y) < 2e-3f && std::fabs(q.z - p.z) < 2e-3f);
      }
      unmatched += !found;
    }
    CHECK(unmatched == 0);  // (every point has its twin across the piece's own x = 0 plane)
  });
}

/* A stack whose result is not a closed surface, found among candidates by running it over a box: the modifier, the box's own mesh. */
struct R514eOpen {
  const char *name;
  std::function<std::shared_ptr<Component>()> make;
};

template <class T, class F>
std::shared_ptr<Component> r514e_mod(F set) {
  auto m = std::make_shared<T>();
  set(*m);
  return m;
}

std::vector<R514eOpen> r514e_open_candidates() {
  return {{"Screw 90 degrees, 4 steps, no merge", [] { return r514e_mod<ScrewModifier>([](ScrewModifier &m) { m.angle = 90.0f, m.steps = 4, m.merge = false; }); }},
          {"Solidify without its rim", [] { return r514e_mod<SolidifyModifier>([](SolidifyModifier &m) { m.fill_rim = false, m.thickness = 0.2f; }); }},
          {"Decimate to 2 percent", [] { return r514e_mod<DecimateModifier>([](DecimateModifier &m) { m.ratio = 0.02f; }); }},
          {"Decimate to nothing", [] { return r514e_mod<DecimateModifier>([](DecimateModifier &m) { m.ratio = 0.0f; }); }},
          {"Wireframe keeping the original", [] { return r514e_mod<WireframeModifier>([](WireframeModifier &m) { m.replace_original = false; }); }},
          {"Wireframe", [] { return r514e_mod<WireframeModifier>([](WireframeModifier &) {}); }},
          {"Weld at 2 m", [] { return r514e_mod<WeldModifier>([](WeldModifier &m) { m.distance = 2.0f; }); }},
          {"Mirror on a centred box", [] { return r514e_mod<MirrorModifier>([](MirrorModifier &) {}); }}};
}

void tests_round514_engineer_b() {
  /* ---- Criterion 3 ---- */
  test("blockout piece modifiers: turning or moving a stacked piece evaluates nothing; a modifier's field set by the console, or a number of the piece, evaluates it once", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    R514eColumn s = r514e_column_scene(ed);
    if (!s.bo) return;
    ed.select_for_test(s.col->id, false);
    ed.command("component BevelModifier");
    r514e_land(ed, *s.bo);
    const uint64_t e0 = blockout_piece_stack_evaluations();
    for (int k = 1; k <= 6; k++) {  // (turned and moved, each a new build)
      s.col->set_local_rotation(Quat::euler(Vec3(0.0f, 15.0f * (float)k, 0.0f)));
      s.col->set_local_position(Vec3(0.3f * (float)k, 0.75f, 0.1f * (float)k));
      r514e_land(ed, *s.bo);
    }
    CHECK(blockout_piece_stack_evaluations() == e0);
    s.far_box->set_local_position(Vec3(22.0f, 0.5f, 1.0f));  // (another piece moving: the column's stack is not asked either)
    r514e_land(ed, *s.bo);
    CHECK(blockout_piece_stack_evaluations() == e0);
    ed.command("set BevelModifier.Width 0.11");
    r514e_land(ed, *s.bo);
    CHECK(s.col->get<BevelModifier>()->width == 0.11f);
    CHECK(blockout_piece_stack_evaluations() == e0 + 1);
    ed.command("set BevelModifier.Segments 2");
    r514e_land(ed, *s.bo);
    CHECK(blockout_piece_stack_evaluations() == e0 + 2);
    s.col->get<BlockoutPiece>()->radius = 0.4f;
    r514e_land(ed, *s.bo);
    CHECK(blockout_piece_stack_evaluations() == e0 + 3);
    s.col->get<BevelModifier>()->enabled = false;  // (off: no stack, the numbers' build; nothing evaluated)
    r514e_land(ed, *s.bo);
    CHECK(blockout_piece_stack_evaluations() == e0 + 3 && r514_numbers_build(*s.bo));
    s.col->get<BevelModifier>()->enabled = true;  // (back on: the same key as before, so the cache gives it)
    r514e_land(ed, *s.bo);
    CHECK(blockout_piece_stack_evaluations() == e0 + 3 && !r514_numbers_build(*s.bo));
  });

  test("blockout piece modifiers: with workers on, dragging the stacked piece and dragging another piece evaluate nothing and build nothing on the main thread; a changed number evaluates once, on a worker; the mesh ends equal to a from-scratch build", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    ed.set_async_jobs_for_test(true);
    R514eColumn s = r514e_column_scene(ed);
    if (!s.bo) return;
    ed.select_for_test(s.col->id, false);
    ed.command("component BevelModifier");
    r514e_land(ed, *s.bo);
    const uint64_t e0 = blockout_piece_stack_evaluations(), main0 = ed.blockout_main_builds_for_test();
    for (int k = 1; k <= 40; k++) {  // (a drag of the column, one frame per move)
      s.col->set_local_position(Vec3(0.1f * (float)k, 0.75f, 0.0f));
      ed.step_frame_headless();
    }
    r514e_land(ed, *s.bo);
    for (int k = 1; k <= 40; k++) {  // (a drag of the far box)
      s.far_box->set_local_position(Vec3(20.0f + 0.1f * (float)k, 0.5f, 0.0f));
      ed.step_frame_headless();
    }
    r514e_land(ed, *s.bo);
    CHECK(blockout_piece_stack_evaluations() == e0);
    CHECK(ed.blockout_main_builds_for_test() == main0);
    s.col->get<BevelModifier>()->width = 0.09f;
    ed.step_frame_headless();
    r514e_land(ed, *s.bo);
    CHECK(blockout_piece_stack_evaluations() == e0 + 1);
    CHECK(ed.blockout_main_builds_for_test() == main0);  // (the evaluation was the worker's)
    Mesh ref;
    const bool ok = r514e_scratch(*s.bo, ref);
    CHECK(ok && r514e_bits(*r514_mesh(*s.bo), ref));
  });

  test("blockout piece modifiers: two Blockouts with the same stacked piece share one evaluation (the key is the numbers and the stack, never the Blockout or the place)", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    GameObject *a = r514e_hand(ed, "A"), *b = r514e_hand(ed, "B");
    GameObject *pa = r514e_piece(ed, *a, "Pa", 0, 0, {0.0f, 0.5f, 0.0f}, {2.0f, 1.0f, 2.0f});
    GameObject *pb = r514e_piece(ed, *b, "Pb", 0, 0, {7.0f, 0.5f, 3.0f}, {2.0f, 1.0f, 2.0f});
    pb->set_local_rotation(Quat::euler(Vec3(0.0f, 20.0f, 0.0f)));
    for (GameObject *p : {pa, pb}) {
      ed.select_for_test(p->id, false);
      ed.command("component BevelModifier");
    }
    const uint64_t e0 = blockout_piece_stack_evaluations();
    r514e_land(ed, *a);
    r514e_land(ed, *b);
    CHECK(blockout_piece_stack_evaluations() == e0 + 1);
    size_t entries = 0, bytes = 0;
    blockout_piece_stack_cache_size(entries, bytes);
    CHECK(entries == 1 && bytes > 0);
    Mesh ra, rb;
    CHECK(r514e_scratch(*a, ra) && r514e_scratch(*b, rb));
    CHECK(r514e_bits(*r514_mesh(*a), ra) && r514e_bits(*r514_mesh(*b), rb));
  });

  /* ---- Criterion 4: refusals ---- */
  test("blockout piece modifiers: every modifier a piece does not take is off in its Add Modifier list - clicking it adds nothing - while the ones it takes add (tooltips are not readable from a test)", [] {
    Editor ed;
    ed.init_headless(1500, 1400);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    ed.select_for_test(box->id, false);
    // Curve moved to the enabled menu cases because its path is captured for the worker.
    const char *const refused[][2] = {{"Boolean", "BooleanModifier"}, {"Lattice", "LatticeModifier"},
                                      {"Mesh Deform", "MeshDeformModifier"}, {"Armature (Skin)", "SkinModifier"}, {"Smooth Normals", "SmoothNormalsModifier"},
                                      {"Normal Transfer", "NormalTransferModifier"}};
    for (const auto &r : refused) {
      CHECK(r514_click_key(ed, "Add Modifier"));
      CHECK(r514_click_key(ed, std::string("menu:") + r[0]));
      ed.step_frame_headless({r514_key(platform::KEY_ESCAPE)});
      r514_settle(ed, 2);
      std::printf("    %s: %zu modifiers on the piece after the click; the reason the code gives: %s\n", r[0], r514e_modifiers(*box), blockout_piece_modifier_refusal(r[1]).c_str());
      CHECK(r514e_modifiers(*box) == 0);
      CHECK(!blockout_piece_modifier_refusal(r[1]).empty());
    }
    size_t want = 0;
    for (const char *label : {"Weld", "Array", "Mirror", "Decimate", "Curve"}) {
      CHECK(r514_click_key(ed, "Add Modifier"));
      CHECK(r514_click_key(ed, std::string("menu:") + label));
      CHECK(r514e_modifiers(*box) == ++want);
    }
    CHECK(box->get<CurveModifier>() != nullptr);
  });

  test("blockout piece modifiers: room and Intersect stacks are reported as active", [] {
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    BlockoutPiece *bp = box->get<BlockoutPiece>();
    ed.select_for_test(box->id, false);
    ed.command("component BevelModifier");
    ed.command("component ArrayModifier");
    for (bool room_piece : {true, false}) {
      const BlockoutPiece keep = *bp;
      bp->room = room_piece;
      bp->operation = room_piece ? (int)blockout::Op::Add : (int)blockout::Op::Intersect;
      ed.command("blockout wait");
      const size_t mark = r514e_mark();
      ed.command("blockout info");
      const std::string log = r514e_log_since(mark);
      CHECK(log.find("'" + box->name + "': its modifiers do nothing") == std::string::npos);
      CHECK(log.find("is built as a mesh") != std::string::npos);
      *bp = keep;
    }
    ed.command("blockout wait");
    CHECK(!r514_numbers_build(*bo));  // (an ordinary Add box again: the stack is live)
  });

  test("blockout piece modifiers: a stack whose result is not a closed surface - found by running candidates over a box - is built as the kernel's mesh-piece rules decide: valid result on every path, and on the exact path the piece is skipped and the status names it", [] {
    const std::vector<R514eOpen> cands = r514e_open_candidates();
    size_t open_found = 0;
    for (const R514eOpen &c : cands) {
      blockout::Piece numbers;
      numbers.shape = blockout::Shape::Box, numbers.size = Vec3(2.0f);
      Mesh shape;
      blockout::piece_shape_mesh(numbers, shape);
      std::vector<std::shared_ptr<Component>> hold = {c.make()};
      std::vector<const Component *> stack = {hold[0].get()};
      blockout_piece_stack_run(stack, shape);
      const size_t open = r514_open_edges(shape);
      std::printf("    %s: %zu faces, %zu edges not on two faces\n", c.name, shape.face_count(), open);
      if (!open || shape.face_count() == 0) continue;
      open_found++;
      for (int method = 0; method < 3; method++) {  // (Auto, Exact, Field)
        if (method == 1 && !blockout::crisp_available()) continue;
        blockout_piece_stack_cache_clear();
        Editor ed;
        ed.init_headless(900, 600);
        r514e_empty(ed);
        GameObject *bo = r514e_hand(ed);
        GameObject *p = r514e_piece(ed, *bo, "Piece", 0, 0, {0.0f, 1.0f, 0.0f}, Vec3(2.0f));
        bo->get<Blockout>()->method = method;
        ed.select_for_test(p->id, false);
        p->add_component(hold[0]->clone());
        r514e_land(ed, *bo);
        const Mesh *m = r514_mesh(*bo);
        const BlockoutStatus &st = bo->get<Blockout>()->state.status;
        const size_t mark = r514e_mark();
        ed.command("blockout info");
        const std::string log = r514e_log_since(mark);
        std::printf("      method %d: %zu faces, %zu open edges, %zu skipped, refusal '%s'\n", method, m ? m->face_count() : 0, m ? r514_open_edges(*m) : 0, st.skipped.size(), st.refusal.c_str());
        CHECK(m && r514e_valid(*m));
        if (m) CHECK(r514_open_edges(*m) == 0);  // (whatever the path decided, the Blockout's own mesh is closed)
        /* Changed after round 514's code review (ADR 0138 "As built", decision 5 refined): an open result is refused before the kernel, on
         * every path - the piece builds from its numbers and the status says why - instead of being skipped on the exact path and sending
         * its cluster to the grid on Auto. */
        (void)st;
        CHECK(r514_numbers_build(*bo));
        CHECK(log.find("'" + p->name + "': its modifiers leave the surface open") != std::string::npos);
      }
    }
    CHECK(open_found > 0);  // (if no candidate opens the surface, the spec's example is not reachable and the test needs a new one)
  });

  test("blockout piece modifiers: NaN and infinity in a modifier's fields leave a valid, closed, finite Blockout (the piece stays as its numbers or the stack's finite result)", [] {
    blockout_piece_stack_cache_clear();
    const float nan = std::nanf(""), inf = std::numeric_limits<float>::infinity();
    struct Case {
      const char *what;
      std::function<std::shared_ptr<Component>()> make;
    };
    const std::vector<Case> cases = {
        {"Bevel width NaN", [&] { return r514e_mod<BevelModifier>([&](BevelModifier &m) { m.width = nan; }); }},
        {"Bevel width inf", [&] { return r514e_mod<BevelModifier>([&](BevelModifier &m) { m.width = inf; }); }},
        {"Array offset NaN", [&] { return r514e_mod<ArrayModifier>([&](ArrayModifier &m) { m.relative_offset = Vec3(nan, 0.0f, 0.0f); }); }},
        {"Array constant offset inf", [&] { return r514e_mod<ArrayModifier>([&](ArrayModifier &m) { m.constant_offset = Vec3(inf, 0.0f, 0.0f); }); }},
        {"Solidify thickness inf", [&] { return r514e_mod<SolidifyModifier>([&](SolidifyModifier &m) { m.thickness = inf; }); }},
        {"Displace strength NaN", [&] { return r514e_mod<DisplaceModifier>([&](DisplaceModifier &m) { m.strength = nan; }); }},
        {"Decimate ratio NaN", [&] { return r514e_mod<DecimateModifier>([&](DecimateModifier &m) { m.ratio = nan; }); }},
        {"Weld distance NaN", [&] { return r514e_mod<WeldModifier>([&](WeldModifier &m) { m.distance = nan; }); }},
        {"Wireframe thickness NaN", [&] { return r514e_mod<WireframeModifier>([&](WireframeModifier &m) { m.thickness = nan; }); }},
        {"Screw angle NaN", [&] { return r514e_mod<ScrewModifier>([&](ScrewModifier &m) { m.angle = nan; }); }},
        {"Cast factor inf", [&] { return r514e_mod<CastModifier>([&](CastModifier &m) { m.factor = inf; }); }},
        {"Simple Deform factor NaN", [&] { return r514e_mod<SimpleDeformModifier>([&](SimpleDeformModifier &m) { m.mode = 2, m.factor = nan; }); }},
        {"Smooth factor inf", [&] { return r514e_mod<SmoothModifier>([&](SmoothModifier &m) { m.factor = inf; }); }},
        {"Mirror merge distance NaN", [&] { return r514e_mod<MirrorModifier>([&](MirrorModifier &m) { m.merge_distance = nan; }); }},
        {"Displace strength inf, noise scale NaN", [&] { return r514e_mod<DisplaceModifier>([&](DisplaceModifier &m) { m.strength = inf, m.noise_scale = nan; }); }}};
    for (int workers = 0; workers < 2; workers++) {
      Editor ed;
      ed.init_headless(900, 600);
      ed.set_async_jobs_for_test(workers != 0);
      r514e_empty(ed);
      GameObject *bo = r514e_hand(ed);
      GameObject *p = r514e_piece(ed, *bo, "Piece", 0, 0, {0.0f, 1.0f, 0.0f}, Vec3(2.0f));
      GameObject *p2 = r514e_piece(ed, *bo, "Ball", 2, 1, {1.0f, 1.0f, 0.0f}, Vec3(1.0f), 0.5f);
      (void)p2;
      for (const Case &c : cases) {
        p->add_component(c.make()->clone());
        r514e_land(ed, *bo);
        const Mesh *m = r514_mesh(*bo);
        const bool ok = m && r514e_valid(*m) && r514_open_edges(*m) == 0;
        if (!ok) std::printf("    workers %d, %s: INVALID (faces %zu)\n", workers, c.what, m ? m->face_count() : 0);
        CHECK(ok);
        for (auto it = p->components.begin(); it != p->components.end(); ++it)
          if ((*it)->is_modifier()) {
            p->components.erase(it);
            break;
          }
      }
    }
  });

  /* ---- Criterion 5 ---- */
  test("blockout piece modifiers: rooms with doors, stairs, an arch, an outline and Blend radii build bit for bit as the numbers do, with and without an unrelated stacked piece far away - the unstacked clusters are the same, face for face", [] {
    for (int workers = 0; workers < 2; workers++) {
      blockout_piece_stack_cache_clear();
      Editor ed;
      ed.init_headless(900, 600);
      ed.set_async_jobs_for_test(workers != 0);
      r514e_empty(ed);
      GameObject *bo = r514e_hand(ed);
      GameObject *room = r514e_piece(ed, *bo, "Room", 0, 0, {0.0f, 1.5f, 0.0f}, {4.0f, 3.0f, 4.0f});
      room->get<BlockoutPiece>()->room = true;
      GameObject *door = r514e_piece(ed, *bo, "Door", 0, 1, {2.0f, 0.0f, 0.0f}, Vec3(1.0f));
      door->get<BlockoutPiece>()->opening = 1;
      GameObject *stairs = r514e_piece(ed, *bo, "Stairs", 4, 0, {10.0f, 1.0f, 0.0f}, {2.0f, 2.0f, 3.0f});
      stairs->get<BlockoutPiece>()->steps = 4;
      GameObject *arch = r514e_piece(ed, *bo, "Arch", 5, 0, {15.0f, 0.0f, 0.0f});
      arch->get<BlockoutPiece>()->radius = 1.2f, arch->get<BlockoutPiece>()->inner_radius = 0.6f, arch->get<BlockoutPiece>()->segments = 8, arch->get<BlockoutPiece>()->height = 0.5f;
      GameObject *outline = r514e_piece(ed, *bo, "Outline", 6, 0, {20.0f, 0.0f, 0.0f}, Vec3(1.0f), 0.5f, 1.5f);
      outline->get<BlockoutPiece>()->outline = {Vec2(-1, -1), Vec2(1, -1), Vec2(1, 0), Vec2(0, 0), Vec2(0, 1), Vec2(-1, 1)};
      GameObject *ba = r514e_piece(ed, *bo, "BlendA", 0, 0, {25.0f, 1.0f, 0.0f}, Vec3(2.0f));
      GameObject *bb = r514e_piece(ed, *bo, "BlendB", 2, 0, {26.4f, 1.5f, 0.0f}, Vec3(1.0f), 0.8f);
      ba->get<BlockoutPiece>()->blend = 0.15f, bb->get<BlockoutPiece>()->blend = 0.15f;
      ed.mark_changed_for_test("r514e unstacked scene");
      r514e_land(ed, *bo);
      CHECK(r514_numbers_build(*bo));
      const auto left = [](Vec3 c) { return c.x < 40.0f; };
      const std::vector<R514Poly> before = r514e_faces(*r514_mesh(*bo), left);
      const size_t all0 = r514_mesh(*bo)->face_count();
      CHECK(before.size() == all0 && all0 > 20);
      GameObject *col = r514e_piece(ed, *bo, "FarColumn", 1, 0, {60.0f, 0.75f, 0.0f}, Vec3(1.0f), 0.5f, 1.5f);
      r514e_land(ed, *bo);
      CHECK(r514e_faces(*r514_mesh(*bo), left) == before);  // (an unstacked piece added far away: the others as they were)
      ed.select_for_test(col->id, false);
      ed.command("component BevelModifier");
      r514e_land(ed, *bo);
      const size_t far_faces = r514e_faces(*r514_mesh(*bo), [](Vec3 c) { return c.x >= 40.0f; }).size();
      std::printf("    workers %d: %zu faces in the building, the far column bevelled has %zu\n", workers, all0, far_faces);
      CHECK(r514e_faces(*r514_mesh(*bo), left) == before);  // (and with a stack on it)
      CHECK(far_faces > 26);                                // (a bevelled cylinder of 24 sides has more than its 26 faces)
      col->get<BevelModifier>()->enabled = false;
      r514e_land(ed, *bo);
      CHECK(r514_numbers_build(*bo));  // (the stack off: bit for bit the numbers again)
    }
  });

  /* ---- Criterion 6 ---- */
  test("blockout piece modifiers: the Blockout's own Mirror runs after the piece stacks - it mirrors the bevelled column, and the result is the Blockout's stack run by hand over the bevelled build", [] {
    for (int workers = 0; workers < 2; workers++) {
      blockout_piece_stack_cache_clear();
      Editor ed;
      ed.init_headless(900, 600);
      ed.set_async_jobs_for_test(workers != 0);
      r514e_empty(ed);
      GameObject *bo = r514e_hand(ed);
      GameObject *col = r514e_piece(ed, *bo, "Column", 1, 0, {3.0f, 0.75f, 0.0f}, Vec3(1.0f), 0.5f, 1.5f);
      ed.select_for_test(col->id, false);
      ed.command("component BevelModifier");
      r514e_land(ed, *bo);
      const size_t plain = [&] {
        Mesh m;
        r514e_scratch(*bo, m);
        return m.face_count();
      }();
      ed.select_for_test(bo->id, false);
      ed.command("component MirrorModifier");
      r514e_land(ed, *bo);
      const Mesh *base = bo->get<MeshFilter>()->mesh.get();
      const Mesh *ev = bo->evaluated_mesh();
      CHECK(base && ev && ev != base);
      if (!base || !ev) continue;
      CHECK(base->face_count() == plain && !r514_numbers_build(*bo));  // (the base is the bevelled column)
      CHECK(ev->face_count() == 2 * base->face_count());              // (the bevelled column twice, across the Blockout's plane)
      Mesh by_hand = *base;
      for (const auto &c : bo->components)
        if (c->is_modifier() && c->enabled) run_modifier(*c, by_hand);
      CHECK(r514e_bits(*ev, by_hand));
      const AABB b = ev->render_mesh().bounds;
      CHECK(b.min.x < -3.4f && b.max.x > 3.4f);
      CHECK(r514_count(*col, "BevelModifier") == 1 && r514_count(*bo, "MirrorModifier") == 1 && r514e_modifiers(*col) == 1);  // (each stack on its own object)
    }
  });
}

size_t r514e_tris(const Mesh &m) {
  size_t n = 0;
  for (size_t f = 0; f < m.face_count(); f++) n += m.face_size(f) >= 3 ? m.face_size(f) - 2 : 0;
  return n;
}

/* ---- the shapes and modifiers of criterion 9, at the kernel's door: the stack as `blockout_piece_stacks_apply` runs it ---- */
struct R514eShape {
  const char *name;
  std::function<void(blockout::Piece &)> set;
};
std::vector<R514eShape> r514e_shapes() {
  return {{"box", [](blockout::Piece &p) { p.shape = blockout::Shape::Box, p.size = Vec3(2.0f); }},
          {"cylinder", [](blockout::Piece &p) { p.shape = blockout::Shape::Cylinder, p.radius = 0.8f, p.height = 2.0f, p.segments = 16; }},
          {"sphere", [](blockout::Piece &p) { p.shape = blockout::Shape::Sphere, p.radius = 0.9f, p.segments = 16, p.rings = 8; }},
          {"wedge", [](blockout::Piece &p) { p.shape = blockout::Shape::Wedge, p.size = Vec3(2.0f, 1.5f, 2.0f); }},
          {"stairs", [](blockout::Piece &p) { p.shape = blockout::Shape::Stairs, p.size = Vec3(2.0f, 2.0f, 3.0f), p.steps = 4; }},
          {"arch", [](blockout::Piece &p) { p.shape = blockout::Shape::Arch, p.radius = 1.2f, p.inner_radius = 0.6f, p.angle = 180.0f, p.segments = 6, p.height = 0.6f; }},
          {"outline", [](blockout::Piece &p) {
             p.shape = blockout::Shape::Outline, p.height = 1.5f;
             p.outline = {Vec2(-1, -1), Vec2(1, -1), Vec2(1, 0), Vec2(0, 0), Vec2(0, 1), Vec2(-1, 1)};
           }},
          {"mesh piece", [](blockout::Piece &p) { p.shape = blockout::Shape::Mesh, p.mesh = primitives::cube(1.8f), p.mesh_key = 77; }}};
}
struct R514eMod {
  const char *name;
  std::function<std::shared_ptr<Component>()> make;
};
std::vector<R514eMod> r514e_mods() {
  return {{"Bevel", [] { return r514e_mod<BevelModifier>([](BevelModifier &m) { m.width = 0.1f, m.limit_method = 0; }); }},
          {"Array", [] { return r514e_mod<ArrayModifier>([](ArrayModifier &m) { m.count = 3, m.relative_offset = Vec3(1.3f, 0.0f, 0.0f); }); }},
          {"Mirror", [] { return r514e_mod<MirrorModifier>([](MirrorModifier &) {}); }},
          {"Solidify", [] { return r514e_mod<SolidifyModifier>([](SolidifyModifier &m) { m.thickness = 0.1f; }); }},
          {"Subdivision 1", [] { return r514e_mod<SubdivisionSurface>([](SubdivisionSurface &m) { m.levels = 1; }); }},
          {"Displace", [] { return r514e_mod<DisplaceModifier>([](DisplaceModifier &m) { m.strength = 0.1f; }); }},
          {"Triangulate", [] { return r514e_mod<TriangulateModifier>([](TriangulateModifier &) {}); }},
          {"Weld", [] { return r514e_mod<WeldModifier>([](WeldModifier &m) { m.distance = 0.01f; }); }},
          {"Smooth", [] { return r514e_mod<SmoothModifier>([](SmoothModifier &m) { m.factor = 0.5f, m.iterations = 2; }); }},
          {"Cast", [] { return r514e_mod<CastModifier>([](CastModifier &m) { m.factor = 0.5f; }); }},
          {"Simple Deform", [] { return r514e_mod<SimpleDeformModifier>([](SimpleDeformModifier &m) { m.mode = 0, m.angle = 45.0f; }); }},
          {"Screw", [] { return r514e_mod<ScrewModifier>([](ScrewModifier &m) { m.angle = 360.0f, m.steps = 8; }); }},
          {"Wireframe", [] { return r514e_mod<WireframeModifier>([](WireframeModifier &m) { m.thickness = 0.05f; }); }},
          {"Decimate", [] { return r514e_mod<DecimateModifier>([](DecimateModifier &m) { m.ratio = 0.3f; }); }}};
}

struct R514eSweep {
  size_t cases = 0, built = 0, refused = 0, skipped = 0, problems = 0;
  std::string first;
};

/* One shape with one modifier, added (alone) or subtracted (from a slab it pokes through); false when the result is a problem. */
bool r514e_thinner_than_cell(const Component &c, float cell) {
  if (const auto *w = dynamic_cast<const WireframeModifier *>(&c)) return std::fabs(w->thickness) < cell;
  if (const auto *sh = dynamic_cast<const SolidifyModifier *>(&c)) return std::fabs(sh->thickness) < cell;
  return false;
}

bool r514e_sweep_case(size_t s, size_t k, const R514eShape &shape, const R514eMod &mod, bool subtract, bool field, R514eSweep &t) {
  std::vector<blockout::Piece> pieces;
  if (subtract) {
    blockout::Piece slab;
    slab.id = 1, slab.shape = blockout::Shape::Box, slab.size = Vec3(6.0f, 3.0f, 6.0f), slab.to_blockout = Mat4::trs(Vec3(0.0f, 1.5f, 0.0f), Quat(), Vec3(1.0f));
    pieces.push_back(slab);
  }
  blockout::Piece p;
  p.id = 2, p.op = subtract ? blockout::Op::Subtract : blockout::Op::Add;
  shape.set(p);
  p.to_blockout = Mat4::trs(Vec3(subtract ? 2.5f : 0.0f, 1.5f, 0.0f), Quat(), Vec3(1.0f));
  pieces.push_back(p);
  BlockoutSurface surf;
  BlockoutSurface::Stack st;
  st.index = pieces.size() - 1, st.key = 0x514e0000ULL + s * 100 + k + 1;
  st.modifiers.push_back(mod.make());
  surf.stacks.push_back(st);
  blockout_piece_stacks_apply(pieces, surf);
  blockout::Settings set;
  set.path = field ? blockout::Path::Field : blockout::Path::Auto;
  Mesh out;
  blockout::Report rep;
  t.cases++;
  const bool ok = blockout::build(pieces, set, out, nullptr, &rep);
  t.skipped += !rep.skipped.empty();
  std::string bad;
  if (!ok) {
    t.refused++;
    if (rep.why.empty()) bad = "refused without a reason";
  } else {
    t.built++;
    if (!r514e_valid(out)) bad = "structurally invalid or not finite";
    else if (r514_open_edges(out) != 0) bad = "not closed";
    else if (out.face_count() && r514e_volume(out) <= 0.0) bad = "inside out";
    /* (On the grid a wire or shell thinner than the cell can be lost: ADR 0138 decision 5 accepts it, and the Blockout's status warns of it -
     * "...thinner than the Field Cell..." - which the editor test below reads. Only that case is let through here.) */
    else if (!subtract && out.face_count() == 0 && rep.skipped.empty() && rep.notes.empty() &&
             !((field || !blockout::crisp_available()) && r514e_thinner_than_cell(*st.modifiers[0], set.cell)))  // (Auto is the grid too where there is no exact path)
      bad = "empty with nothing skipped or noted";  // (the status shows skipped pieces and notes; an Add piece that makes nothing with neither is a silent loss)
  }
  if (!bad.empty()) {
    t.problems++;
    if (t.first.empty() || t.problems <= 6) {
      const Mesh *pm = pieces.back().mesh.get();
      std::printf("      PROBLEM: %s + %s, %s, %s path: %s (the stacked piece's mesh: %zu faces, %zu open edges, volume %.4f; report: %zu skipped, %zu notes, why '%s')\n", shape.name, mod.name,
                  subtract ? "subtracted" : "added", field ? "field" : "auto", bad.c_str(), pm ? pm->face_count() : 0, pm ? r514_open_edges(*pm) : 0, pm ? r514e_volume(*pm) : 0.0,
                  rep.skipped.size(), rep.notes.size(), rep.why.c_str());
    }
    if (t.first.empty()) t.first = std::string(shape.name) + " + " + mod.name + ": " + bad;
  }
  return bad.empty();
}

void tests_round514_engineer_c() {
  /* ---- Criterion 7 ---- */
  test("blockout piece modifiers: a face handle dragged with the mouse changes the stacked piece's numbers (one undo step) and the Blockout follows with the stack evaluated again, equal to a from-scratch build", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(1600, 1000);
    r514e_empty(ed);
    ed.command("camera 30 40 12 0 0 0");
    GameObject *bo = r514e_hand(ed);
    GameObject *box = r514e_piece(ed, *bo, "Box", 0, 0, {2.0f, 0.0f, 0.0f}, {2.0f, 2.0f, 2.0f});
    ed.select_for_test(box->id, false);
    ed.command("component BevelModifier");
    ed.select_for_test(box->id, false);
    ed.mark_changed_for_test("r514e handles");
    r514e_land(ed, *bo);
    r514_settle(ed, 3);
    const size_t depth = ed.undo_depth_for_test();
    const uint64_t e0 = blockout_piece_stack_evaluations();
    CHECK(r514e_pull(ed, "+x", {4.0f, 0.0f, 0.0f}, platform::MOD_CTRL));
    const BlockoutPiece *bp = box->get<BlockoutPiece>();
    CHECK_NEAR(bp->size.x, 3.0, 0.05);
    CHECK(ed.undo_depth_for_test() == depth + 1);
    r514e_land(ed, *bo);
    CHECK(blockout_piece_stack_evaluations() > e0);
    CHECK(box->get<BevelModifier>() != nullptr);
    const Mesh *m = r514_mesh(*bo);
    CHECK(m && m->render_mesh().bounds.max.x > 3.9f && !r514_numbers_build(*bo));
    Mesh ref;
    CHECK(r514e_scratch(*bo, ref) && m && r514e_bits(*m, ref));
  });

  test("blockout piece modifiers: a click on a face the stack made (the second copy of an Array) selects the piece that carries the stack", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(1600, 1000);
    r514e_empty(ed);
    ed.command("camera 25 60 9 0 0 0");
    GameObject *bo = r514e_hand(ed);
    GameObject *left = r514e_piece(ed, *bo, "Left", 0, 0, {-1.0f, 0.0f, 0.0f}, {2.0f, 1.0f, 2.0f});
    GameObject *right = r514e_piece(ed, *bo, "Right", 0, 0, {1.0f, 0.0f, 0.0f}, {2.0f, 1.0f, 2.0f});
    ed.select_for_test(left->id, false);
    ed.command("component ArrayModifier");
    ArrayModifier *ar = left->get<ArrayModifier>();
    ar->count = 3, ar->relative_offset = Vec3(0.0f, 0.0f, 1.0f), ar->constant_offset = Vec3(0.0f);
    r34_steps(ed, 4);
    r514e_land(ed, *bo);
    r514_settle(ed, 3);
    const AABB b = r514_bounds(*bo);
    CHECK(b.max.z > 4.9f);  // (the copies are there, 2 and 4 m along z)
    CHECK(r514e_click_world(ed, {-1.0f, 0.5f, 0.0f}) == left);  // (the original's top)
    CHECK(r514e_click_world(ed, {-1.0f, 0.5f, 2.0f}) == left);  // (the first copy's top: a face only the stack made)
    CHECK(r514e_click_world(ed, {1.0f, 0.5f, 0.0f}) == right);  // (the unstacked piece beside it)
  });

  /* ---- Criterion 8 ---- */
  test("blockout piece modifiers: Bake to Mesh keeps the bevelled mesh and each piece's Bevel under the pieces' folder, one undo step; Unbake brings the stack back live and the mesh the same", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    R514eColumn s = r514e_column_scene(ed);
    if (!s.bo) return;
    const uint64_t id = s.bo->id;
    ed.select_for_test(s.col->id, false);
    ed.command("component BevelModifier");
    ed.command("component TriangulateModifier");
    s.col->get<BevelModifier>()->width = 0.02f;
    r514e_land(ed, *s.bo);
    ed.mark_changed_for_test("r514e before bake");
    r514_settle(ed, 2);
    const std::vector<R514Poly> faces = r514e_all_faces(*r514_mesh(*s.bo));
    const size_t depth = ed.undo_depth_for_test();
    ed.select_for_test(id, false);
    ed.command("blockout bake");
    r514_settle(ed, 3);
    GameObject *bo = ed.scene().find(id);
    CHECK(bo && bo->get<BlockoutBaked>() && !bo->get<Blockout>() && ed.undo_depth_for_test() == depth + 1);
    if (!bo) return;
    CHECK(r514e_all_faces(*r514_mesh(*bo)) == faces);
    GameObject *holder = blockout_pieces_holder(*bo);
    CHECK(holder != nullptr);
    size_t kept = 0;
    std::string order;
    if (holder)
      for (GameObject *c : holder->children)
        if (c->get<BlockoutPiece>() && c->get<BevelModifier>()) {
          kept++;
          for (const auto &m : c->components)
            if (m->is_modifier()) order += std::string(m->type_name()) + ",";
          CHECK(c->get<BevelModifier>()->width == 0.02f);
        }
    CHECK(kept == 1 && order == "BevelModifier,TriangulateModifier,");
    ed.select_for_test(id, false);
    ed.command("blockout unbake");
    r514_settle(ed, 3);
    bo = ed.scene().find(id);
    CHECK(bo && bo->get<Blockout>() && ed.undo_depth_for_test() == depth + 2);
    if (!bo) return;
    r514e_land(ed, *bo);
    GameObject *col = r514e_find_piece(ed, "Column");
    CHECK(col && col->get<BevelModifier>() && col->get<TriangulateModifier>() && col->get<BevelModifier>()->width == 0.02f);
    CHECK(col && blockout_piece_stack_live(*col));
    CHECK(r514e_all_faces(*r514_mesh(*bo)) == faces);
    const uint64_t evals_before = blockout_piece_stack_evaluations();
    const uint64_t key_before = blockout_piece_stack_hash(*col);
    col->get<BevelModifier>()->width = 0.04f;  // (live again: an edit changes the mesh)
    r514e_land(ed, *bo);
    size_t named_column = 0;
    ed.scene().for_each([&](GameObject &g) { named_column += g.name == "Column"; });
    std::printf("    after the width edit: the piece's Blockout is %s, stack key %s, %llu evaluations, mesh %zu faces (before %zu), %zu 'Column' objects\n",
                blockout_of_piece(*col) == bo ? "the unbaked one" : "ANOTHER object", key_before != blockout_piece_stack_hash(*col) ? "changed" : "the same",
                (unsigned long long)(blockout_piece_stack_evaluations() - evals_before), r514_mesh(*bo)->face_count(), faces.size(), named_column);
    CHECK(r514e_all_faces(*r514_mesh(*bo)) != faces);
  });

  test("blockout piece modifiers: OBJ, FBX and GLB exports hold the stacked result (the Array's ten columns, not the piece's one)", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    GameObject *bo = r514e_hand(ed, "Hall");
    GameObject *col = r514e_piece(ed, *bo, "Col", 1, 0, {0.0f, 0.5f, 0.0f}, Vec3(1.0f), 0.3f, 1.0f);
    ed.select_for_test(col->id, false);
    ed.command("component ArrayModifier");
    ArrayModifier *ar = col->get<ArrayModifier>();
    ar->count = 10, ar->relative_offset = Vec3(2.0f, 0.0f, 0.0f), ar->constant_offset = Vec3(0.0f), ar->merge = false;
    r514e_land(ed, *bo);
    const Mesh &ev = *r514_mesh(*bo);
    const size_t want = r514e_tris(ev);
    CHECK(r514e_components(ev, [](size_t) { return true; }) == 10);
    for (const char *format : {"obj", "fbx", "glb"}) {
      const std::string dir = ed.resolve_asset_path_for_test("Assets/Exports");
      fs::make_dirs(dir);
      const std::string path = fs::join(dir, std::string("r514e_array.") + format);
      fs::remove_file(path);
      ed.command(std::string("export ") + format + " all " + path);
      r514_settle(ed, 5);
      for (int i = 0; i < 400 && (!fs::exists(path) || ed.file_export_running_for_test()); i++) ed.step_frame_headless();
      ImportResult r;
      CHECK(import_model(path, r));
      size_t tris = 0, nodes = 0;
      float max_x = -1e30f;
      for (const ImportedNode &n : r.nodes) {
        if (!n.mesh || n.mesh->face_count() == 0) continue;
        nodes++;
        tris += r514e_tris(*n.mesh);
        max_x = std::max(max_x, n.mesh->render_mesh().bounds.max.x);
      }
      std::printf("    %s: %zu mesh node(s), %zu triangles (the Blockout shows %zu), max x %.2f\n", format, nodes, tris, want, (double)max_x);
      CHECK(nodes == 1 && tris == want);
      CHECK(max_x > 11.0f && max_x < 11.2f);  // (ten columns 0.6 m wide, 1.2 m apart - an Array's relative offset is in multiples of the mesh's own width: the tenth ends at 9 * 1.2 + 0.3; the piece's own numbers end at 0.3)
      fs::remove_file(path);
    }
  });

  test("blockout piece modifiers: Generate Lighting lays out and bakes the stacked result (the lightmap has the bevelled column's triangles)", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    r35_open(ed);
    LightingSettings &ls = ed.scene().lighting;
    ls.texels_per_unit = 1.0f, ls.max_size = 256, ls.indirect_samples = 2, ls.direct_samples = 2;
    GameObject *bo = r514e_hand(ed);
    MeshRenderer *mr = bo->get<MeshRenderer>();
    mr->contribute_gi = true, mr->generate_lightmap_uvs = true;
    GameObject *col = r514e_piece(ed, *bo, "Column", 1, 0, {3.0f, 0.5f, 0.0f}, Vec3(1.0f), 0.5f, 1.0f);
    ed.select_for_test(col->id, false);
    ed.command("component BevelModifier");
    r514e_land(ed, *bo);
    const uint64_t id = bo->id;
    const size_t tris = r514_mesh(*bo)->render_mesh().tri_count();
    std::vector<blockout::Piece> pieces;
    blockout::Settings st;
    blockout_snapshot(*bo, pieces, st);
    Mesh numbers;
    blockout::build(pieces, st, numbers);
    CHECK(tris > numbers.render_mesh().tri_count());  // (the bevel's triangles are in what is lit)
    ed.commit_change("r514e bevelled column");
    r35_bake(ed);
    const auto it = ed.lighting_data_for_test().entries.find(id);
    CHECK(it != ed.lighting_data_for_test().entries.end());
    if (it != ed.lighting_data_for_test().entries.end()) {
      std::printf("    lightmap triangles %zu (the stacked mesh has %zu, the numbers' %zu)\n", it->second.tri_uv.size() / 3, tris, numbers.render_mesh().tri_count());
      CHECK(it->second.tri_uv.size() == 3 * tris);
    }
  });

  /* ---- Criterion 9 ---- */
  test("blockout piece modifiers: every shape that takes a stack with every allowed modifier, added and subtracted, builds a closed outward result or is refused with a reason (the exact path where there is one: sample of the whole sweep, which is in stress)", [] {
    const std::vector<R514eShape> shapes = r514e_shapes();
    const std::vector<R514eMod> mods = r514e_mods();
    R514eSweep t;
    for (size_t k = 0; k < mods.size(); k++) CHECK(blockout_piece_modifier_refusal(mods[k].make()->type_name()).empty());
    for (size_t s = 0; s < shapes.size(); s++)
      for (size_t k = 0; k < mods.size(); k++)
        for (int sub = 0; sub < 2; sub++) r514e_sweep_case(s, k, shapes[s], mods[k], sub != 0, false, t);
    std::printf("    auto path (%s): %zu cases, %zu built, %zu refused, %zu with a piece skipped, %zu problems\n", blockout::crisp_available() ? "exact" : "field", t.cases, t.built,
                t.refused, t.skipped, t.problems);
    CHECK(t.problems == 0);
    if (!t.first.empty()) std::printf("    first problem: %s\n", t.first.c_str());
  });

  test("blockout piece modifiers: the grid path (Blockout method Field) takes the same sweep's sample - Bevel, Array, Solidify, Subdivision, Wireframe, Decimate on each shape - closed or refused with a reason", [] {
    const std::vector<R514eShape> shapes = r514e_shapes();
    const std::vector<R514eMod> mods = r514e_mods();
    R514eSweep t;
    for (size_t s = 0; s < shapes.size(); s++)
      for (size_t k : {(size_t)0, (size_t)1, (size_t)3, (size_t)4, (size_t)12, (size_t)13})
        for (int sub = 0; sub < 2; sub++) r514e_sweep_case(s, k, shapes[s], mods[k], sub != 0, true, t);
    std::printf("    field path: %zu cases, %zu built, %zu refused, %zu with a piece skipped, %zu problems\n", t.cases, t.built, t.refused, t.skipped, t.problems);
    CHECK(t.problems == 0);
  });

  test("blockout piece modifiers: in the editor, a Bevel on each shape, added and subtracted, on the Blockout's exact and field methods, leaves a closed finite mesh and no refusal", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    GameObject *src = ed.scene().create("Source");
    src->add<MeshFilter>()->mesh = primitives::cube(1.8f);
    src->set_local_position(Vec3(40.0f, 0.0f, 0.0f));
    GameObject *bo = r514e_hand(ed);
    r514e_piece(ed, *bo, "Slab", 0, 0, {0.0f, 1.5f, 0.0f}, {6.0f, 3.0f, 6.0f});
    GameObject *piece = r514e_piece(ed, *bo, "Piece", 0, 0, {0.0f, 1.5f, 0.0f});
    ed.select_for_test(piece->id, false);
    ed.command("component BevelModifier");
    piece->get<BevelModifier>()->limit_method = 0;
    piece->get<BevelModifier>()->width = 0.1f;
    const std::vector<R514eShape> shapes = r514e_shapes();
    size_t cases = 0, bad = 0;
    for (size_t s = 0; s < shapes.size(); s++)
      for (int op = 0; op < 2; op++)
        for (int method : {1, 2}) {
          if (method == 1 && !blockout::crisp_available()) continue;
          BlockoutPiece *bp = piece->get<BlockoutPiece>();
          blockout::Piece tmp;
          shapes[s].set(tmp);
          bp->shape = (int)tmp.shape, bp->size = tmp.shape == blockout::Shape::Mesh ? Vec3(1.0f) : tmp.size;
          bp->radius = tmp.radius, bp->height = tmp.height, bp->segments = tmp.segments, bp->rings = tmp.rings, bp->steps = tmp.steps;
          bp->inner_radius = tmp.inner_radius, bp->angle = tmp.angle, bp->outline = tmp.outline;
          bp->mesh_object = tmp.shape == blockout::Shape::Mesh ? "Source" : "";
          bp->operation = op;
          piece->set_local_position(Vec3(op ? 2.5f : 0.0f, 1.5f, 0.0f));
          bo->get<Blockout>()->method = method;
          r514e_land(ed, *bo);
          const Mesh *m = r514_mesh(*bo);
          const BlockoutStatus &st = bo->get<Blockout>()->state.status;
          const bool ok = m && r514e_valid(*m) && r514_open_edges(*m) == 0 && st.refusal.empty() && (m->face_count() == 0 || r514e_volume(*m) > 0.0);
          cases++;
          bad += !ok;
          if (!ok) std::printf("    PROBLEM: %s, %s, method %s: %zu faces, refusal '%s'\n", shapes[s].name, op ? "subtracted" : "added", method == 1 ? "exact" : "field", m ? m->face_count() : 0,
                               st.refusal.c_str());
          CHECK(ok);
        }
    std::printf("    %zu editor cases, %zu bad\n", cases, bad);
  });

  test("blockout piece modifiers: tiny and huge pieces with a Bevel or an Array leave a valid closed mesh (or the piece as its numbers) - never a broken one", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    GameObject *bo = r514e_hand(ed);
    GameObject *piece = r514e_piece(ed, *bo, "Piece", 0, 0, {0.0f, 0.0f, 0.0f}, Vec3(1.0f));
    ed.select_for_test(piece->id, false);
    for (const char *type : {"BevelModifier", "ArrayModifier", "SubdivisionSurface"}) {
      ed.command(std::string("component ") + type);
      for (float scale : {0.002f, 1.0f, 5000.0f}) {
        piece->get<BlockoutPiece>()->size = Vec3(scale);
        piece->set_local_position(Vec3(0.0f, scale * 0.5f, 0.0f));
        r514e_land(ed, *bo);
        const Mesh *m = r514_mesh(*bo);
        const bool ok = m && r514e_valid(*m) && r514_open_edges(*m) == 0;
        if (!ok) std::printf("    PROBLEM: %s at scale %g: %zu faces\n", type, (double)scale, m ? m->face_count() : 0);
        CHECK(ok);
      }
      for (auto it = piece->components.begin(); it != piece->components.end(); ++it)
        if ((*it)->is_modifier()) {
          piece->components.erase(it);
          break;
        }
    }
  });

  /* ---- A build overtaken by an edit or an undo ---- */
  test("blockout piece modifiers: a piece deleted, and the delete undone, while its stack is being evaluated on a worker, leaves the final mesh equal to a from-scratch build with no refusal", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    ed.set_async_jobs_for_test(true);
    R514eColumn s = r514e_column_scene(ed);
    if (!s.bo) return;
    ed.select_for_test(s.col->id, false);
    ed.command("component BevelModifier");
    r514e_land(ed, *s.bo);
    ed.mark_changed_for_test("r514e before the edit");
    ed.set_blockout_delay_ms_for_test(150);
    s.col->get<BevelModifier>()->width = 0.07f;  // (a build starts: it waits 150 ms on its worker before the stack runs)
    ed.step_frame_headless();
    ed.select_for_test(s.col->id, false);
    ed.command("delete");
    r514_settle(ed, 2);
    r514e_land(ed, *ed.scene().find_by_name("Blockout"));
    GameObject *bo = ed.scene().find_by_name("Blockout");
    CHECK(bo && r514e_find_piece(ed, "Column") == nullptr);
    if (!bo) return;
    CHECK(r514_mesh(*bo) && r514_bounds(*bo).max.x > 10.0f && r514_bounds(*bo).min.x > 10.0f);  // (only the far box is left)
    CHECK(bo->get<Blockout>()->state.status.refusal.empty());
    ed.set_blockout_delay_ms_for_test(150);
    ed.command("undo");
    r514_settle(ed, 1);
    bo = ed.scene().find_by_name("Blockout");
    CHECK(bo != nullptr);
    if (!bo) return;
    ed.set_blockout_delay_ms_for_test(0);
    r514e_land(ed, *bo);
    GameObject *col = r514e_find_piece(ed, "Column");
    CHECK(col && col->get<BevelModifier>());
    Mesh ref;
    CHECK(r514e_scratch(*bo, ref) && r514e_bits(*r514_mesh(*bo), ref) && bo->get<Blockout>()->state.status.refusal.empty());
    CHECK(r514_bounds(*bo).min.x < 0.0f);  // (the column is back)
  });

  /* ---- Criterion 10: the cache ---- */
  test("blockout piece modifiers: the cache's byte cap holds with large meshes (Subdivision 3 of many spheres), keeps the newest, and every mesh it returns is the one a from-scratch evaluation makes", [] {
    blockout_piece_stack_cache_clear();
    const size_t cap = blockout_piece_stack_cache_limit(true);
    size_t most = 0, most_bytes = 0;
    const int n = 300;
    std::shared_ptr<const Mesh> last;
    for (int k = 0; k < n; k++) {
      std::vector<blockout::Piece> pieces(1);
      pieces[0].id = 1, pieces[0].shape = blockout::Shape::Sphere, pieces[0].radius = 0.5f + 0.001f * (float)k, pieces[0].segments = 24, pieces[0].rings = 12;
      BlockoutSurface surf;
      BlockoutSurface::Stack st;
      st.index = 0, st.key = 0x514e5000ULL + (uint64_t)k;
      st.modifiers.push_back(r514e_mod<SubdivisionSurface>([](SubdivisionSurface &m) { m.levels = 3; }));
      surf.stacks.push_back(st);
      blockout_piece_stacks_apply(pieces, surf);
      CHECK(pieces[0].shape == blockout::Shape::Mesh && pieces[0].mesh && pieces[0].mesh->face_count() > 1000);
      last = pieces[0].mesh;
      size_t entries = 0, bytes = 0;
      blockout_piece_stack_cache_size(entries, bytes);
      most = std::max(most, entries), most_bytes = std::max(most_bytes, bytes);
    }
    size_t entries = 0, bytes = 0;
    blockout_piece_stack_cache_size(entries, bytes);
    std::printf("    %d evaluated meshes of %.2f MB each: at most %zu entries (cap %zu), %.1f MB (cap %.0f MB); %zu kept at the end\n", n,
                last ? (double)(last->positions.size() * sizeof(Vec3) + (last->corner_verts.size() + last->face_offsets.size()) * 4) / 1048576.0 : 0.0, most,
                blockout_piece_stack_cache_limit(false), (double)most_bytes / 1048576.0, (double)cap / 1048576.0, entries);
    CHECK(most_bytes <= cap);
    CHECK(most <= blockout_piece_stack_cache_limit(false));
    CHECK(entries > 0 && entries < (size_t)n);  // (the byte cap, not the entry cap, was what bounded it: it dropped some)
    /* The newest key is in the cache and is the scratch mesh; an old one was dropped and is evaluated again. */
    for (int k : {n - 1, 0}) {
      std::vector<blockout::Piece> pieces(1);
      pieces[0].id = 1, pieces[0].shape = blockout::Shape::Sphere, pieces[0].radius = 0.5f + 0.001f * (float)k, pieces[0].segments = 24, pieces[0].rings = 12;
      BlockoutSurface surf;
      BlockoutSurface::Stack st;
      st.index = 0, st.key = 0x514e5000ULL + (uint64_t)k;
      st.modifiers.push_back(r514e_mod<SubdivisionSurface>([](SubdivisionSurface &m) { m.levels = 3; }));
      surf.stacks.push_back(st);
      const uint64_t e0 = blockout_piece_stack_evaluations();
      blockout_piece_stacks_apply(pieces, surf);
      std::printf("    key %d: %s\n", k, blockout_piece_stack_evaluations() == e0 ? "from the cache" : "evaluated again");
      if (k == n - 1) CHECK(blockout_piece_stack_evaluations() == e0);
      blockout::Piece numbers;
      numbers.id = 1, numbers.shape = blockout::Shape::Sphere, numbers.radius = 0.5f + 0.001f * (float)k, numbers.segments = 24, numbers.rings = 12;
      Mesh scratch;
      blockout::piece_shape_mesh(numbers, scratch);
      SubdivisionSurface sd;
      sd.levels = 3;
      run_modifier(sd, scratch);
      CHECK(pieces[0].mesh && r514e_bits(*pieces[0].mesh, scratch));
    }
  });

  test("blockout piece modifiers: opening a scene empties the cache of evaluated meshes, as New Scene does", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    R514eColumn s = r514e_column_scene(ed);
    if (!s.bo) return;
    const std::string dir = ed.resolve_asset_path_for_test("Assets/Scenes");
    fs::make_dirs(dir);
    const std::string path = fs::join(dir, "r514e_plain.scene");
    fs::remove_file(path);
    ed.command("save " + path);  // (a scene with no stack at all)
    for (int i = 0; i < 400 && (!fs::exists(path) || ed.save_job_running_for_test()); i++) ed.step_frame_headless();
    ed.select_for_test(s.col->id, false);
    ed.command("component BevelModifier");
    r514e_land(ed, *s.bo);
    size_t entries = 0, bytes = 0;
    blockout_piece_stack_cache_size(entries, bytes);
    CHECK(entries == 1 && bytes > 0);
    CHECK(ed.open_scene_for_test(path));
    for (int i = 0; i < 200; i++) ed.step_frame_headless();
    blockout_piece_stack_cache_size(entries, bytes);
    CHECK(entries == 0 && bytes == 0);
    fs::remove_file(path);
  });

  test("blockout piece modifiers: eight threads taking stacked pieces' meshes from the cache while it is emptied and refilled all get the exact from-scratch mesh, no crash", [] {
    blockout_piece_stack_cache_clear();
    constexpr int kKeys = 6;
    std::vector<Mesh> ref(kKeys);
    for (int k = 0; k < kKeys; k++) {
      blockout::Piece p;
      p.shape = blockout::Shape::Box, p.size = Vec3(2.0f);
      blockout::piece_shape_mesh(p, ref[(size_t)k]);
      BevelModifier bev;
      bev.width = 0.02f * (float)(k + 1), bev.limit_method = 0;
      run_modifier(bev, ref[(size_t)k]);
    }
    std::atomic<int> bad{0}, done{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; t++)
      threads.emplace_back([&, t] {
        for (int round = 0; round < 40; round++) {
          std::vector<blockout::Piece> pieces(kKeys);
          BlockoutSurface surf;
          for (int k = 0; k < kKeys; k++) {
            pieces[(size_t)k].id = (uint64_t)k + 1, pieces[(size_t)k].shape = blockout::Shape::Box, pieces[(size_t)k].size = Vec3(2.0f);
            BlockoutSurface::Stack st;
            st.index = (size_t)((k + t) % kKeys), st.key = 0x514e7000ULL + (uint64_t)((k + t) % kKeys);
            st.modifiers.push_back(r514e_mod<BevelModifier>([&](BevelModifier &m) { m.width = 0.02f * (float)(((k + t) % kKeys) + 1), m.limit_method = 0; }));
            surf.stacks.push_back(st);
          }
          blockout_piece_stacks_apply(pieces, surf);
          for (int k = 0; k < kKeys; k++) {
            const size_t slot = (size_t)((k + t) % kKeys);
            if (!pieces[slot].mesh || !r514e_bits(*pieces[slot].mesh, ref[slot])) bad++;
          }
        }
        done++;
      });
    for (int i = 0; i < 300 && done.load() < 8; i++) {  // (the main thread empties it and reads its size while they work)
      blockout_piece_stack_cache_clear();
      size_t entries = 0, bytes = 0;
      blockout_piece_stack_cache_size(entries, bytes);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    for (auto &th : threads) th.join();
    CHECK(bad.load() == 0 && done.load() == 8);
  });

  test("blockout piece modifiers: twelve Blockouts with workers on, their stacked pieces changed again and again, all end equal to a from-scratch build with no refusal", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    ed.set_async_jobs_for_test(true);
    r514e_empty(ed);
    std::vector<GameObject *> bos, pieces;
    for (int i = 0; i < 12; i++) {
      GameObject *bo = r514e_hand(ed, ("Blockout" + std::to_string(i)).c_str());
      GameObject *p = r514e_piece(ed, *bo, ("Piece" + std::to_string(i)).c_str(), i % 3, 0, {0.0f, 0.75f, 0.0f}, Vec3(1.5f), 0.6f, 1.5f);
      bo->set_local_position(Vec3(10.0f * (float)i, 0.0f, 0.0f));
      ed.select_for_test(p->id, false);
      ed.command(i % 2 ? "component BevelModifier" : "component ArrayModifier");
      bos.push_back(bo), pieces.push_back(p);
    }
    for (int round = 0; round < 6; round++) {
      for (int i = 0; i < 12; i++) {
        if (BevelModifier *b = pieces[(size_t)i]->get<BevelModifier>()) b->width = 0.02f + 0.01f * (float)((round + i) % 5);
        if (ArrayModifier *a = pieces[(size_t)i]->get<ArrayModifier>()) a->count = 2 + (round + i) % 3;
        if (i % 4 == 0) pieces[(size_t)i]->get<BlockoutPiece>()->radius = 0.5f + 0.02f * (float)round;
      }
      ed.step_frame_headless();
      ed.step_frame_headless();
    }
    for (GameObject *bo : bos) r514e_land(ed, *bo);
    size_t differ = 0, refused = 0;
    for (GameObject *bo : bos) {
      Mesh ref;
      const bool ok = r514e_scratch(*bo, ref);
      differ += !(ok && r514_mesh(*bo) && r514e_bits(*r514_mesh(*bo), ref));
      refused += !bo->get<Blockout>()->state.status.refusal.empty();
    }
    std::printf("    12 Blockouts: %zu differ from a from-scratch build, %zu refused\n", differ, refused);
    CHECK(differ == 0 && refused == 0);
  });
}

/* Round 514, the test engineer's tests: spec 0496's acceptance criteria 1 to 10. */
void tests_round514_engineer() {
  tests_round514_engineer_a();
  tests_round514_engineer_b();
  tests_round514_engineer_c();

  test("blockout piece modifiers: Decimate without a solid retains previous geometry and reports the failure; thin Wireframe is warned on the grid", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    ed.command("select " + box->name);
    ed.command("component DecimateModifier");
    box->get<DecimateModifier>()->ratio = 0.3f;
    ed.command("blockout wait");
    const bool decimates = r514_decimate_here();
    if (!decimates) std::printf("    (no Decimate in this build - no meshoptimizer: its part is not checked)\n");
    if (decimates) CHECK(bo && r514_numbers_build(*bo));  // (the box from its numbers, not nothing)
    std::vector<std::pair<std::string, bool>> lines;
    if (bo) blockout_piece_stack_status(*bo, lines);
    bool said = false;
    for (const auto &l : lines) said = said || (l.second && l.first.find(box->name) != std::string::npos && l.first.find("the last mesh stays") != std::string::npos);
    for (const auto &l : lines) std::printf("    status: %s\n", l.first.c_str());
    if (decimates) CHECK(said);
    box->get<DecimateModifier>()->enabled = false;
    ed.command("component WireframeModifier");
    box->get<WireframeModifier>()->thickness = 0.05f;
    if (bo) bo->get<Blockout>()->method = 2;  // (Field: the grid)
    ed.command("blockout wait");
    lines.clear();
    if (bo) blockout_piece_stack_status(*bo, lines);
    bool warned = false;
    for (const auto &l : lines) warned = warned || (l.second && l.first.find("thinner than the Field Cell") != std::string::npos);
    CHECK(warned);
  });

  /* ---- Round 514's code review ---- */
  test("blockout piece modifiers: a refusal follows the stack in use - undo back to a good stack shows it built as a mesh again, and a refused stack is not run again at every build", [] {
    if (!r514_decimate_here()) {
      std::printf("    (no Decimate in this build - no meshoptimizer: the refusal it makes can't be made)\n");
      return;
    }
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    const std::string box_name = box->name, bo_name = bo ? bo->name : std::string();
    ed.command("select " + box_name);
    ed.command("component BevelModifier");
    ed.command("blockout wait");
    ed.mark_changed_for_test("bevel");
    r514_settle(ed, 2);
    ed.command("component DecimateModifier");
    box->get<DecimateModifier>()->ratio = 0.01f;
    ed.command("blockout wait");
    auto said = [&](const char *what) {
      GameObject *b = ed.scene().find_by_name(bo_name);
      std::vector<std::pair<std::string, bool>> lines;
      if (b) blockout_piece_stack_status(*b, lines);
      for (const auto &l : lines)
        if (l.first.find(what) != std::string::npos) return true;
      return false;
    };
    CHECK(said("the last mesh stays"));
    const uint64_t e0 = blockout_piece_stack_evaluations();
    for (int k = 1; k <= 4; k++) {  // (moves of the refused piece: the refusal is kept, nothing runs again)
      box->set_local_position(Vec3(0.3f * (float)k, 0.0f, 0.0f));
      ed.command("blockout wait");
    }
    CHECK(blockout_piece_stack_evaluations() == e0);
    ed.command("undo");
    ed.command("blockout wait");
    CHECK(!said("the last mesh stays"));  // (the Bevel alone again: no stale refusal)
    CHECK(said("built as a mesh"));
  });

  test("blockout piece modifiers: Copy to Selected copies a Bevel to a room and another piece", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(1500, 1400);
    GameObject *a = r514_box(ed);
    CHECK(a != nullptr);
    if (!a) return;
    ed.command("blockout add box 1 1 1");
    ed.command("blockout add box 1 1 1");
    std::vector<GameObject *> pieces;
    ed.scene().for_each([&](GameObject &g) {
      if (g.get<BlockoutPiece>()) pieces.push_back(&g);
    });
    CHECK(pieces.size() == 3);
    if (pieces.size() != 3) return;
    GameObject *room = pieces[1], *src = pieces[2];
    room->get<BlockoutPiece>()->room = true;
    ed.command("select " + a->name);
    ed.command("selectadd " + room->name);
    ed.command("selectadd " + src->name);  // (the last selected: the Inspector's object)
    // #1230. Set up only the source before reviewing Copy to Selected.
    src->add<BevelModifier>();
    ed.commit_change("Add source bevel");
    CHECK(r514_count(*src, "BevelModifier") == 1 && r514_count(*a, "BevelModifier") == 0);
    CHECK(r514_count(*room, "BevelModifier") == 0);
    ed.record_buttons_for_test(true);
    r514_settle(ed, 2);
    size_t at = 0;
    for (size_t i = 0; i < src->components.size(); i++)
      if (std::string(src->components[i]->type_name()) == "BevelModifier") at = i;
    const Recti m = ed.inspector_menu_rect_for_test("mod" + std::to_string(at));
    CHECK(m.w > 0);
    r514_click(ed, m.x + m.w / 2, m.y + m.h / 2);
    r514_settle(ed, 2);
    const size_t mark = r514e_mark();
    CHECK(r514_click_key(ed, "menu:Copy to Selected"));
    CHECK(r514_count(*a, "BevelModifier") == 0 && r514_count(*room, "BevelModifier") == 0);
    CHECK(r514_click_key(ed, "Apply to Compatible"));
    CHECK(r514e_log_since(mark).find("not to '" + room->name + "'") == std::string::npos);
    CHECK(r514_count(*a, "BevelModifier") == 1);     // (a piece takes it)
    CHECK(r514_count(*room, "BevelModifier") == 1);
  });

  test("blockout piece modifiers: touching Array copies and a Mirror of a centred piece build on the exact path as one closed solid, not on the grid", [] {
    if (!blockout::crisp_available()) return std::printf("    (no exact path in this build)\n"), void();
    for (const char *type : {"ArrayModifier", "MirrorModifier"}) {
      blockout_piece_stack_cache_clear();
      Editor ed;
      ed.init_headless(900, 600);
      GameObject *box = r514_box(ed);
      CHECK(box != nullptr);
      if (!box) return;
      GameObject *bo = blockout_of_piece(*box);
      ed.command("select " + box->name);
      ed.command(std::string("component ") + type);
      ed.command("blockout wait");
      const BlockoutStatus &st = bo->get<Blockout>()->state.status;
      std::printf("    %s: path '%s', %zu faces\n", type, st.path.c_str(), r514_mesh(*bo) ? r514_mesh(*bo)->face_count() : 0);
      CHECK(st.path == "exact");
      CHECK(r514_mesh(*bo) && r514_mesh(*bo)->face_count() == 6);  // (one box: three long, or the box itself mirrored onto itself)
    }
  });

  test("blockout piece modifiers: Array Fit Curve snapshots its length and invalidates reused geometry on curve edits", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    CHECK(bo != nullptr);
    if (!bo) return;
    const std::string box_name = box->name, bo_name = bo->name;
    auto *curve_obj = ed.scene().create("LengthCurve");
    auto *curve = curve_obj->add<Curve>();
    curve->type = 2;
    curve->points = {{Vec3(0, 0, 0), 0, 1}, {Vec3(9.5f, 0, 0), 0, 1}};
    auto *array = box->add<ArrayModifier>();
    array->fit_type = 2;
    array->curve = curve_obj->name;
    array->relative_offset = Vec3(0);
    array->constant_offset = Vec3(3, 0, 0);
    auto *ordinary = ed.scene().create("OrdinaryArray")->add<ArrayModifier>();
    ordinary->fit_type = array->fit_type;
    ordinary->curve = array->curve;
    ordinary->relative_offset = array->relative_offset;
    ordinary->constant_offset = array->constant_offset;
    const auto check_ordinary_copies = [&] {
      Mesh triangle;
      triangle.positions = {Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0)};
      triangle.add_face({0, 1, 2});
      ordinary->modify(triangle);
      CHECK(triangle.positions.size() == 9);
      CHECK(triangle.bounds().max.x == 7.0f);
    };
    check_ordinary_copies();
    r514e_land(ed, *bo);
    CHECK(std::fabs(r514_bounds(*bo).max.x - 7.0f) < 0.15f);
    CHECK(array->fit_type == 2 && array->curve == "LengthCurve");

    std::vector<blockout::Piece> frozen, fresh;
    blockout::Settings settings;
    BlockoutSnapshotNotes snapshot, current;
    blockout_snapshot(*bo, frozen, settings, &snapshot);
    CHECK(snapshot.surface.stacks.size() == 1);
    if (snapshot.surface.stacks.size() != 1) return;
    const auto *capture = dynamic_cast<const ArrayModifier *>(snapshot.surface.stacks[0].modifiers[0].get());
    CHECK(capture && capture->owner == nullptr && capture->fit_type == 1 && capture->fit_length == 9.5f && capture->curve.empty());
    const uint64_t old_hash = blockout_snapshot_hash(frozen, settings, &snapshot);

    curve_obj->set_local_position(Vec3(134217728.0f, 0, 0));  // a 9.5-unit segment rounds to 16 at this translation
    check_ordinary_copies();
    blockout_snapshot(*bo, fresh, settings, &current);
    CHECK(blockout_snapshot_hash(fresh, settings, &current) == old_hash);  // translation does not change length
    r514e_land(ed, *bo);
    CHECK(std::fabs(r514_bounds(*bo).max.x - 7.0f) < 0.15f);
    curve->points[1].position.x = 12.5f;
    blockout_snapshot(*bo, fresh, settings, &current);
    CHECK(blockout_snapshot_hash(fresh, settings, &current) != old_hash);
    r514e_land(ed, *bo);
    CHECK(std::fabs(r514_bounds(*bo).max.x - 10.0f) < 0.15f);
    curve_obj->set_local_scale(Vec3(2, 1, 1));
    r514e_land(ed, *bo);
    CHECK(std::fabs(r514_bounds(*bo).max.x - 22.0f) < 0.15f);
    std::string failure;
    blockout_piece_stacks_apply(frozen, snapshot.surface, &failure);
    CHECK(failure.empty() && frozen[0].mesh && std::fabs(frozen[0].mesh->bounds().max.x - 7.0f) < 1e-5f);

    ed.mark_changed_for_test("valid Fit Curve reference");
    r514_settle(ed);
    const MeshPtr prior = bo->get<MeshFilter>()->mesh;
    array->curve = box_name;
    ed.mark_changed_for_test("self Fit Curve reference");
    r514e_land(ed, *bo);
    CHECK(bo->get<MeshFilter>()->mesh == prior);
    const auto &refused = bo->get<Blockout>()->state.status.stack_failures;
    CHECK(refused.size() == 1 && refused[0].id == box->id && refused[0].why.find("piece itself") != std::string::npos);
    ed.command("undo");
    ed.command("blockout wait");
    bo = ed.scene().find_by_name(bo_name);
    box = ed.scene().find_by_name(box_name);
    CHECK(bo && box && box->get<ArrayModifier>() && box->get<ArrayModifier>()->curve == "LengthCurve");
    CHECK(bo && std::fabs(r514_bounds(*bo).max.x - 22.0f) < 0.15f);
  });

  test("blockout piece modifiers: missing Fit Curve is refused under its owner while Boolean remains unsupported", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    CHECK(bo != nullptr);
    if (!bo) return;
    const MeshPtr prior = bo->get<MeshFilter>()->mesh;
    auto *array = box->add<ArrayModifier>();
    array->fit_type = 2;
    box->add<BooleanModifier>();
    r514e_land(ed, *bo);
    CHECK(blockout_piece_stack_live(*box));
    std::vector<std::pair<std::string, bool>> lines;
    blockout_piece_stack_status(*bo, lines);
    bool fit = false, boolean = false;
    for (const auto &l : lines) {
      fit = fit || (l.second && l.first.find("Fit Curve target is missing") != std::string::npos &&
                    l.first.find("the last mesh stays") != std::string::npos);
      boolean = boolean || l.first.find("its Boolean does nothing on a piece") != std::string::npos;
    }
    CHECK(fit && boolean);
    CHECK(bo->get<MeshFilter>()->mesh == prior);
  });

  test("blockout piece modifiers: generated architectural operands share the same detached Fit Curve capture", [] {
    blockout_piece_stack_cache_clear();
    Scene scene;
    auto *owner = scene.create("Blockout");
    owner->add<Blockout>();
    auto *rail = scene.create("Railing", owner);
    auto *piece = rail->add<BlockoutPiece>();
    blockout_preset_defaults(*piece, kPresetRailing);
    auto *array = rail->add<ArrayModifier>();
    array->fit_type = 2;
    array->curve = "Path";
    array->relative_offset = Vec3(0);
    array->constant_offset = Vec3(8, 0, 0);
    auto *source = scene.create("Path");
    auto *curve = source->add<Curve>();
    curve->type = 2;
    curve->points = {{Vec3(0, 0, 0), 0, 1}, {Vec3(16.5f, 0, 0), 0, 1}};
    std::vector<blockout::Piece> pieces;
    blockout::Settings settings;
    BlockoutSnapshotNotes notes;
    blockout_snapshot(*owner, pieces, settings, &notes);
    CHECK(notes.surface.stacks.size() > 1 && notes.surface.stacks.size() == pieces.size());
    if (notes.surface.stacks.size() < 2) return;
    const auto &first = notes.surface.stacks.front();
    const auto *capture = dynamic_cast<const ArrayModifier *>(first.modifiers.front().get());
    CHECK(capture && capture->fit_type == 1 && capture->fit_length == 16.5f);
    for (const auto &st : notes.surface.stacks)
      CHECK(st.modifiers.front() == first.modifiers.front() && st.authored_owner == rail->id);
    scene.destroy(source);
    std::string failure;
    blockout_piece_stacks_apply(pieces, notes.surface, &failure);
    CHECK(failure.empty());
    for (const auto &p : pieces) CHECK(p.shape == blockout::Shape::Mesh && p.mesh != nullptr);
  });

  test("blockout piece modifiers: a click on an Array copy whose top merged with an earlier piece's, and on a bevelled face, selects the stacked piece (the owners are named from the meshes the build used)", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(1600, 1000);
    r514e_empty(ed);
    ed.command("camera 25 60 9 0 0 0");
    GameObject *bo = r514e_hand(ed);
    /* The unstacked piece FIRST: the merged top face is named for it, and only the stacked meshes can say the copy's part is Left's. */
    GameObject *right = r514e_piece(ed, *bo, "Right", 0, 0, {1.0f, 0.0f, 0.0f}, {2.0f, 1.0f, 6.0f});
    GameObject *left = r514e_piece(ed, *bo, "Left", 0, 0, {-1.0f, 0.0f, 0.0f}, {2.0f, 1.0f, 2.0f});
    ed.select_for_test(left->id, false);
    ed.command("component ArrayModifier");
    ArrayModifier *ar = left->get<ArrayModifier>();
    ar->count = 3, ar->relative_offset = Vec3(0.0f, 0.0f, 1.0f), ar->constant_offset = Vec3(0.0f);
    r34_steps(ed, 4);
    r514e_land(ed, *bo);
    r514_settle(ed, 3);
    CHECK(r514e_click_world(ed, {1.0f, 0.5f, 2.0f}) == right);  // (Right's own part of the merged top)
    CHECK(r514e_click_world(ed, {-1.0f, 0.5f, 2.0f}) == left);  // (the first copy's part: not Left's numbers - its stacked mesh)
    CHECK(r514e_click_world(ed, {-1.0f, 0.5f, -2.0f}) != left);  // (nothing of Left there: Right's side or empty)
    /* A Bevel on Left instead: a click on its chamfer selects it. */
    ar->enabled = false;
    ed.select_for_test(left->id, false);
    ed.command("component BevelModifier");
    left->get<BevelModifier>()->width = 0.3f;
    r34_steps(ed, 4);
    r514e_land(ed, *bo);
    r514_settle(ed, 3);
    CHECK(r514e_click_world(ed, {-1.9f, 0.4f, 0.0f}) == left);  // (on the chamfer between Left's top and its -x side)
  });

  test("blockout piece modifiers: a convex shape's corners are part of its stack key and preset contributions receive stacks", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    ed.command("select " + box->name);
    ed.command("component BevelModifier");
    blockout::Piece cube;
    cube.shape = blockout::Shape::Convex;
    for (int i = 0; i < 8; i++) cube.points.push_back(Vec3(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f));
    blockout::Piece moved = cube;
    moved.points[7].y = 0.9f;  // (one corner raised: a different shape)
    BlockoutSurface a, b, c;
    blockout_piece_stack_note(*box, cube, 0, a);
    blockout_piece_stack_note(*box, moved, 0, b);
    blockout_piece_stack_note(*box, cube, 0, c);
    CHECK(a.stacks.size() == 1 && b.stacks.size() == 1 && c.stacks.size() == 1);
    if (a.stacks.size() != 1 || b.stacks.size() != 1 || c.stacks.size() != 1) return;
    CHECK(a.stacks[0].key != b.stacks[0].key);  // (otherwise the raised corner would take the cube's cached mesh)
    CHECK(a.stacks[0].key == c.stacks[0].key);
    Mesh hull;
    CHECK(blockout::piece_shape_mesh(cube, hull));
    CHECK(hull.positions.size() == 8 && hull.face_count() == 6);  // (the cube's hull: 8 corners, 6 quads)
    std::vector<blockout::Piece> pieces{cube};
    CHECK(blockout_piece_stacks_apply(pieces, a) == 1);
    CHECK(pieces[0].shape == blockout::Shape::Mesh && pieces[0].mesh && pieces[0].mesh->face_count() > 6);  // (bevelled: more faces than the cube)
    BlockoutPiece *bp = box->get<BlockoutPiece>();
    bp->preset = 1;
    CHECK(bp->is_preset());
    CHECK(blockout_piece_stack_refusal(*bp).empty());
    CHECK(blockout_piece_stack_live(*box));
    GameObject *owner = blockout_of_piece(*box);
    CHECK(owner != nullptr);
    if (!owner) return;
    for (int preset = kPresetColumn; preset < kBlockoutPresets; ++preset) {
      blockout_preset_defaults(*bp, preset);
      BlockoutSnapshotNotes notes;
      blockout::Settings settings;
      blockout_snapshot(*owner, pieces, settings, &notes);
      CHECK(!pieces.empty());
      CHECK(pieces.size() == notes.surface.stacks.size());
      for (const auto &piece : pieces) CHECK(blockout_piece_owner(piece.id) == box->id);
    }
  });

  test("blockout piece modifiers: a mesh piece whose stack is refused (a Screw part way round leaves it open) stays flat - only a stack's mesh that landed shades smooth", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    GameObject *src = ed.scene().create("Source");
    src->add<MeshFilter>()->mesh = primitives::cube(1.8f);
    src->set_local_position(Vec3(40.0f, 0.0f, 0.0f));
    GameObject *bo = r514e_hand(ed);
    GameObject *piece = r514e_piece(ed, *bo, "Piece", 0, 0, {0.0f, 1.5f, 0.0f});
    BlockoutPiece *bp = piece->get<BlockoutPiece>();
    bp->shape = (int)blockout::Shape::Mesh, bp->size = Vec3(1.0f), bp->mesh_object = "Source";
    ed.select_for_test(piece->id, false);
    ed.command("component ScrewModifier");
    ScrewModifier *sc = piece->get<ScrewModifier>();
    sc->angle = 90.0f, sc->steps = 4, sc->merge = false;
    r514e_land(ed, *bo);
    std::vector<std::pair<std::string, bool>> lines;
    blockout_piece_stack_status(*bo, lines);
    bool refused = false;
    for (const auto &l : lines) refused = refused || l.first.find("built from its numbers") != std::string::npos;
    const Mesh *m = r514_mesh(*bo);
    size_t smooth = 0;
    for (size_t f = 0; m && f < m->face_smooth.size(); f++) smooth += m->face_smooth[f] != 0;
    std::printf("    refused %d; %zu of %zu faces smooth\n", (int)refused, smooth, m ? m->face_count() : 0);
    CHECK(refused);
    CHECK(m && m->face_count() > 0 && smooth == 0);  // (the source's cube, flat)
  });

  test("blockout piece modifiers: stacked mesh cleanup carries UVs and corner colours with triangulated corners", [] {
    blockout_piece_stack_cache_clear();
    auto mesh = primitives::cube(2.0f);
    mesh->uvs.resize(mesh->corner_verts.size(), Vec2(0.25f, 0.75f));
    mesh->color_attributes.push_back(mesh->make_color("Paint", ColorAttribute::Domain::Corner, Vec4(0.2f, 0.4f, 0.6f, 0.8f)));
    mesh->active_color = mesh->render_color = 0;
    blockout::Piece piece;
    piece.shape = blockout::Shape::Mesh;
    piece.mesh = mesh;
    piece.mesh_key = 17;
    BlockoutSurface surface;
    BlockoutSurface::Stack stack;
    stack.key = 137;
    stack.modifiers.push_back(std::make_shared<TriangulateModifier>());
    surface.stacks.push_back(std::move(stack));
    std::vector<blockout::Piece> pieces{piece};
    CHECK(blockout_piece_stacks_apply(pieces, surface) == 1);
    CHECK(blockout_piece_stacked(surface, 0, pieces[0]));
    const Mesh &result = *pieces[0].mesh;
    CHECK(result.face_count() > mesh->face_count());
    CHECK(result.has_uvs());
    const ColorAttribute *paint = result.render_colors();
    CHECK(paint && paint->domain == ColorAttribute::Domain::Corner && paint->corners == result.corner_verts);
    if (paint) for (const auto &c : paint->rgba) CHECK(std::fabs(c.w - 0.8f) < 1e-6f);
  });

  test("blockout piece modifiers: relative Array repeats every railing operand at the current full preset extent", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *rail = r514_box(ed);
    CHECK(rail != nullptr);
    if (!rail) return;
    GameObject *owner = blockout_of_piece(*rail);
    CHECK(owner != nullptr);
    if (!owner) return;
    blockout_preset_defaults(*rail->get<BlockoutPiece>(), kPresetRailing);
    auto *first = rail->add<ArrayModifier>();
    first->count = 2;
    first->relative_offset = Vec3(0);
    first->constant_offset = Vec3(10, 0, 0);
    auto *relative = rail->add<ArrayModifier>();
    relative->count = 2;
    relative->relative_offset = Vec3(1, 0, 0);
    relative->constant_offset = Vec3(1, 0, 0);
    std::vector<blockout::Piece> pieces;
    blockout::Settings settings;
    BlockoutSnapshotNotes notes;
    blockout_snapshot(*owner, pieces, settings, &notes);
    CHECK(pieces.size() > 2 && notes.surface.stacks.size() == pieces.size());
    if (pieces.size() <= 2 || notes.surface.stacks.size() != pieces.size()) return;
    std::vector<AABB> operands(pieces.size());
    AABB original;
    for (size_t i = 0; i < pieces.size(); ++i) {
      Mesh mesh;
      CHECK(blockout::piece_shape_mesh(pieces[i], mesh));
      for (const Vec3 &v : mesh.positions) {
        const Vec3 positioned = notes.surface.stacks[i].operand_to_piece.point(v);
        operands[i].add(positioned);
        original.add(positioned);
      }
    }
    // The first Array expands the full bounds by 10 before the second measures them.
    const float expected_extension = 10.0f + ((original.max.x - original.min.x) + 10.0f + 1.0f);
    std::string failure;
    CHECK(blockout_piece_stacks_apply(pieces, notes.surface, &failure) == pieces.size());
    CHECK(failure.empty());
    for (size_t i = 0; i < pieces.size(); ++i) {
      CHECK(blockout_piece_stacked(notes.surface, i, pieces[i]));
      if (!pieces[i].mesh) continue;
      AABB repeated;
      for (const Vec3 &v : pieces[i].mesh->positions) repeated.add(notes.surface.stacks[i].operand_to_piece.point(v));
      CHECK(std::fabs(repeated.min.x - operands[i].min.x) < 1e-4f);
      CHECK(std::fabs(repeated.max.x - operands[i].max.x - expected_extension) < 1e-4f);
      CHECK(blockout_piece_owner(pieces[i].id) == rail->id);
    }
    const uint64_t first_key = notes.surface.stacks.front().key;
    rail->set_local_scale(Vec3(0.00001f));
    blockout_snapshot(*owner, pieces, settings, &notes);
    CHECK(!notes.surface.stacks.empty() && notes.surface.stacks.front().key == first_key);
    CHECK(blockout_piece_stacks_apply(pieces, notes.surface, &failure) == 0);
    CHECK(failure.empty());
    relative->merge = true;
    blockout_snapshot(*owner, pieces, settings, &notes);
    blockout_piece_stacks_apply(pieces, notes.surface, &failure);
    CHECK(failure.find("cannot merge vertices across Blockout operands") != std::string::npos);
    for (size_t i = 0; i < pieces.size(); ++i) CHECK(!blockout_piece_stacked(notes.surface, i, pieces[i]));
  });

  test("blockout piece modifiers: repeated room shell and air keep the second cavity centred and enclosed", [] {
    blockout_piece_stack_cache_clear();
    blockout::Piece piece;
    piece.id = 11;
    piece.room = true;
    piece.size = Vec3(4);
    BlockoutSurface surface;
    BlockoutSurface::Stack stack;
    stack.key = 142;
    auto array = std::make_shared<ArrayModifier>();
    array->count = 2;
    array->relative_offset = Vec3(2, 0, 0);
    stack.modifiers.push_back(array);
    surface.stacks.push_back(std::move(stack));
    std::vector<blockout::Piece> pieces{piece};
    std::string failure;
    CHECK(blockout_piece_stacks_apply(pieces, surface, &failure) == 1);
    CHECK(failure.empty());
    const auto &room = pieces[0].room_stack;
    CHECK(room && room->parts.size() == 2);
    if (!room || room->parts.size() != 2) return;
    constexpr float step = 8.8f;
    CHECK(std::fabs(room->parts[0].mesh->bounds().max.x - (step + 2.2f)) < 1e-5f);
    CHECK(std::fabs(room->parts[1].mesh->bounds().max.x - (step + 2.0f)) < 1e-5f);
    blockout::Settings settings;
    settings.cell = 0.05f;
    settings.path = blockout::Path::Field;
    auto built = std::make_shared<Mesh>();
    CHECK(blockout::build(pieces, settings, *built));
    Scene scene;
    auto *g = scene.create("Repeated room");
    g->add<MeshFilter>()->mesh = built;
    g->add<MeshRenderer>();
    for (float centre : {0.0f, step})
      for (float direction : {-1.0f, 1.0f}) {
        SceneHit hit;
        CHECK(scene_raycast(scene, Vec3(centre, 0.1f, 0.1f), Vec3(direction, 0, 0), 2.5f, hit));
        CHECK(std::fabs(hit.distance - 2.0f) < 0.08f);
      }
  });

  test("blockout piece modifiers: a refused compound Array is reported once under its logical owner", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    auto *owner = r514e_hand(ed);
    auto *rail = r514e_piece(ed, *owner, "Grouped railing", 0, 0, Vec3(0));
    blockout_preset_defaults(*rail->get<BlockoutPiece>(), kPresetRailing);
    auto *array = rail->add<ArrayModifier>();
    array->count = 2;
    array->merge = true;
    array->relative_offset = Vec3(2, 0, 0);
    auto *blockout = owner->get<Blockout>();
    CHECK(blockout->state.faces_mesh == nullptr);
    r514e_land(ed, *owner);
    const auto check_status = [&](const char *result) {
      const auto &failures = blockout->state.status.stack_failures;
      CHECK(failures.size() == 1);
      if (failures.size() == 1) CHECK(failures.front().id == rail->id);
      std::vector<std::pair<std::string, bool>> lines;
      blockout_piece_stack_status(*owner, lines);
      CHECK(std::any_of(lines.begin(), lines.end(), [&](const auto &line) {
        return line.second && line.first.find("'Grouped railing'") != std::string::npos &&
               line.first.find("cannot merge vertices across Blockout operands") != std::string::npos &&
               line.first.find(result) != std::string::npos;
      }));
    };
    check_status("built from its numbers");
    array->merge = false;
    r514e_land(ed, *owner);
    CHECK(blockout->state.status.stack_failures.empty());
    const MeshPtr previous = owner->get<MeshFilter>()->mesh;
    CHECK(previous && previous->face_count() > 0);
    array->merge = true;
    r514e_land(ed, *owner);
    CHECK(owner->get<MeshFilter>()->mesh == previous);
    check_status("the last mesh stays");
  });

  test("blockout piece modifiers: a first build cannot land a partial preset when the kernel skips a modified operand", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    auto *owner = r514e_hand(ed);
    auto *rail = r514e_piece(ed, *owner, "Far railing", 0, 0, Vec3(10000000, 0, 0));
    blockout_preset_defaults(*rail->get<BlockoutPiece>(), kPresetRailing);
    rail->add<TriangulateModifier>();
    const auto *blockout = owner->get<Blockout>();
    CHECK(blockout->state.faces_mesh == nullptr);
    r514e_land(ed, *owner);
    CHECK(blockout->state.faces_mesh == nullptr);
    CHECK(owner->get<MeshFilter>()->mesh->face_count() == 0);
    CHECK(blockout->state.status.refusal.find("modified piece") != std::string::npos);
    const auto &failures = blockout->state.status.stack_failures;
    CHECK(failures.size() == 1 && failures[0].id == rail->id);
    std::vector<std::pair<std::string, bool>> lines;
    blockout_piece_stack_status(*owner, lines);
    CHECK(std::any_of(lines.begin(), lines.end(), [](const auto &line) {
      return line.second && line.first.find("'Far railing'") != std::string::npos &&
             line.first.find("the build was refused") != std::string::npos;
    }));
  });

  test("blockout piece modifiers: a failed primitive stack retains the previously landed bevel", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *piece = r514_box(ed);
    CHECK(piece != nullptr);
    if (!piece) return;
    GameObject *owner = blockout_of_piece(*piece);
    CHECK(owner != nullptr);
    if (!owner) return;
    ed.select_for_test(piece->id, false);
    ed.command("component BevelModifier");
    ed.command("blockout wait");
    auto *filter = owner->get<MeshFilter>();
    CHECK(filter && filter->mesh && filter->mesh->face_count() > 6);
    if (!filter || !filter->mesh) return;
    const MeshPtr before = filter->mesh;
    ed.command("component ScrewModifier");
    auto *screw = piece->get<ScrewModifier>();
    CHECK(screw != nullptr);
    if (!screw) return;
    screw->angle = 90.0f;
    screw->steps = 4;
    screw->merge = false;
    ed.command("blockout wait");
    CHECK(filter->mesh == before);
    const auto &reason = owner->get<Blockout>()->state.status.refusal;
    CHECK(reason.find("Screw") != std::string::npos);
  });

  test("blockout piece modifiers: reciprocal Fit Curve references use authored lengths and keep the last mesh after a target loses its curve", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    r514e_empty(ed);
    auto *owner = r514e_hand(ed);
    auto *blockout = owner->get<Blockout>();
    blockout->method = (int)blockout::Path::Field;
    blockout->cell = 0.25f;
    auto *a = r514e_piece(ed, *owner, "Curve A", 0, 0, Vec3(0));
    auto *b = r514e_piece(ed, *owner, "Curve B", 0, 0, Vec3(0, 0, 4));
    auto *curve_a = a->add<Curve>();
    auto *curve_b = b->add<Curve>();
    curve_a->type = curve_b->type = 2;
    curve_a->points = {{Vec3(0), 0, 1}, {Vec3(6.5f, 0, 0), 0, 1}};
    curve_b->points = {{Vec3(0), 0, 1}, {Vec3(9.5f, 0, 0), 0, 1}};
    for (auto *piece : {a, b}) {
      auto *array = piece->add<ArrayModifier>();
      array->fit_type = 2;
      array->curve = piece == a ? b->name : a->name;
      array->relative_offset = Vec3(0);
      array->constant_offset = Vec3(3, 0, 0);
    }
    r514e_land(ed, *owner);
    CHECK(blockout->state.status.stack_failures.empty());
    CHECK_NEAR(r514_bounds(*owner).max.x, 6.5f, 0.25f);

    std::vector<blockout::Piece> frozen;
    blockout::Settings settings;
    BlockoutSnapshotNotes notes;
    blockout_snapshot(*owner, frozen, settings, &notes);
    CHECK(frozen.size() == 2 && notes.surface.stacks.size() == 2);
    if (frozen.size() != 2 || notes.surface.stacks.size() != 2) return;
    for (const auto &stack : notes.surface.stacks) {
      CHECK(stack.reference_refusal.empty() && stack.modifiers.size() == 1);
      if (stack.modifiers.size() != 1) return;
      const auto *capture = dynamic_cast<const ArrayModifier *>(stack.modifiers.front().get());
      CHECK(capture && !capture->owner && capture->fit_type == 1 && capture->curve.empty());
      if (capture) CHECK_NEAR(capture->fit_length, stack.authored_owner == a->id ? 9.5f : 6.5f, 1e-5f);
    }

    curve_b->points.back().position.x = 12.5f;
    r514e_land(ed, *owner);
    CHECK(blockout->state.status.stack_failures.empty());
    CHECK_NEAR(r514_bounds(*owner).max.x, 9.5f, 0.25f);
    const MeshPtr previous = owner->get<MeshFilter>()->mesh;
    b->remove_component(curve_b);
    r514e_land(ed, *owner);
    CHECK(owner->get<MeshFilter>()->mesh == previous);
    const auto &failed = blockout->state.status.stack_failures;
    CHECK(failed.size() == 1);
    if (failed.size() == 1) CHECK(failed[0].id == a->id && failed[0].why.find("target has no Curve") != std::string::npos);

    std::string refusal;
    blockout_piece_stacks_apply(frozen, notes.surface, &refusal);
    CHECK(refusal.empty());
    for (const auto &piece : frozen) {
      CHECK(piece.mesh != nullptr);
      if (piece.mesh) CHECK_NEAR(piece.mesh->bounds().max.x, piece.id == a->id ? 6.5f : 3.5f, 1e-5f);
    }
  });

  test("blockout piece modifiers: a bevelled cylinder column shades smooth by angle - every face of its stacked mesh is marked smooth, a plain box's are not", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    GameObject *box = r514_box(ed);
    CHECK(box != nullptr);
    if (!box) return;
    GameObject *bo = blockout_of_piece(*box);
    const Mesh *m0 = r514_mesh(*bo);
    size_t smooth0 = 0;
    for (size_t f = 0; m0 && f < m0->face_smooth.size(); f++) smooth0 += m0->face_smooth[f] != 0;
    CHECK(smooth0 == 0);  // (a plain box: flat)
    BlockoutPiece *bp = box->get<BlockoutPiece>();
    bp->shape = 1, bp->radius = 0.5f, bp->height = 3.0f, bp->segments = 24;
    ed.command("select " + box->name);
    ed.command("component BevelModifier");
    ed.command("blockout wait");
    const Mesh *m = r514_mesh(*bo);
    size_t smooth = 0;
    for (size_t f = 0; m && f < m->face_smooth.size(); f++) smooth += m->face_smooth[f] != 0;
    std::printf("    bevelled cylinder: %zu of %zu faces smooth\n", smooth, m ? m->face_count() : 0);
    CHECK(m && m->face_count() > 0 && smooth == m->face_count());
  });
}

struct R820FieldScene {
  Scene scene;
  MeshPtr source = primitives::cube(2.0f);
  GameObject *owner = scene.create("Blockout");
  GameObject *painted = scene.create("Painted piece", owner);
  GameObject *plain = scene.create("Plain piece", owner);
  BlockoutPiece *painted_piece = painted->add<BlockoutPiece>();

  R820FieldScene() {
    blockout_piece_stack_cache_clear();
    GameObject *source_object = scene.create("Painted source");
    source_object->add<MeshFilter>()->mesh = source;
    auto *blockout = owner->add<Blockout>();
    blockout->method = (int)blockout::Path::Field;
    blockout->cell = 0.25f;
    blockout->texture_scale = 2.0f;
    blockout->material[kClassSolid] = "Fallback.mat";
    painted_piece->shape = (int)blockout::Shape::Mesh;
    painted_piece->mesh_object = source_object->name;
    painted_piece->material[kClassSolid] = "Override.mat";
    painted_piece->texture_offset_u = 2.0f;
    painted_piece->texture_offset_v = 3.0f;
    painted->add<TriangulateModifier>();
    plain->set_local_position(Vec3(4, 0, 0));
    auto *plain_piece = plain->add<BlockoutPiece>();
    plain_piece->texture_offset_u = 0.25f;
    plain_piece->texture_offset_v = -0.5f;
    plain_piece->texture_rotation = 90.0f;

    source->color_attributes.push_back(source->make_color("Paint", ColorAttribute::Domain::Corner, Vec4()));
    source->active_color = source->render_color = 0;
    for (size_t f = 0; f < source->face_count(); ++f) {
      const int side = side_of(*source, f);
      for (uint32_t c = source->face_offsets[f]; c < source->face_offsets[f + 1]; ++c) {
        const Vec3 p = source->positions[source->corner_verts[c]];
        source->uvs[c] = uv_of(side, p);
        source->color_attributes[0].rgba[c] = color_of(side, p);
      }
    }
    source->touch();
  }

  static int side_of(const Mesh &mesh, size_t f) {
    const Vec3 normal = mesh.face_normal(f);
    for (int axis = 0; axis < 3; ++axis)
      if (std::fabs(normal[axis]) > 0.99f) return 2 * axis + (normal[axis] > 0.0f);
    return -1;
  }

  static Vec2 uv_of(int side, Vec3 p) {
    return Vec2(17.0f + 4.0f * side + p.x + 2.0f * p.y, 31.0f + 2.0f * side + p.z - p.y);
  }

  static Vec4 color_of(int side, Vec3 p) {
    return Vec4((side + 1) * 0.125f, (p.x + p.z + 2.0f) * 0.125f, (p.y + 1.0f) * 0.25f, 0.75f);
  }

  struct Result {
    Mesh mesh, projected;
    blockout::Faces faces;
    blockout::Report report;
    BlockoutSnapshotNotes notes;
    std::vector<std::string> slots;
  };

  bool build(Result &out, blockout::Cache *cache = nullptr) const {
    std::vector<blockout::Piece> pieces;
    blockout::Settings settings;
    blockout_snapshot(*owner, pieces, settings, &out.notes);
    std::string refusal;
    blockout_piece_stacks_apply(pieces, out.notes.surface, &refusal);
    CHECK(refusal.empty());
    if (!refusal.empty()) return false;
    for (const auto &stack : out.notes.surface.stacks) {
      CHECK(stack.index < pieces.size());
      if (stack.index >= pieces.size()) return false;
      const auto &piece = pieces[stack.index];
      CHECK(blockout_piece_stacked(out.notes.surface, stack.index, piece));
      CHECK(piece.mesh && piece.mesh->face_count() == 12 && piece.mesh->has_uvs());
      if (piece.mesh) CHECK((piece.mesh->render_colors() != nullptr) == (source->render_colors() != nullptr));
    }
    if (!blockout::build(pieces, settings, out.mesh, &out.faces, &out.report, cache)) return false;
    CHECK(out.report.skipped.empty());
    CHECK(out.mesh.face_count() > 0 && out.faces.piece.size() == out.mesh.face_count());
    if (!out.mesh.face_count() || out.faces.piece.size() != out.mesh.face_count()) return false;

    out.projected = out.mesh;
    out.slots = blockout_finish_mesh(out.mesh, out.faces, pieces, out.notes.surface);
    for (auto &piece : pieces) {
      if (!piece.mesh) continue;
      auto bare = std::make_shared<Mesh>(*piece.mesh);
      bare->uvs.clear();
      bare->color_attributes.clear();
      bare->active_color = bare->render_color = -1;
      piece.mesh = std::move(bare);
    }
    const auto projected_slots = blockout_finish_mesh(out.projected, out.faces, pieces, out.notes.surface);
    CHECK(out.slots == projected_slots && out.mesh.face_material == out.projected.face_material);
    CHECK(out.mesh.has_uvs() && out.projected.has_uvs());
    return out.mesh.has_uvs() && out.projected.has_uvs();
  }

  unsigned check_materials(const Result &out) const {
    unsigned owners = 0;
    for (size_t f = 0; f < out.mesh.face_count(); ++f) {
      const bool from_paint = out.faces.piece[f] == painted->id, from_plain = out.faces.piece[f] == plain->id;
      const int slot = out.mesh.material_of(f);
      CHECK((from_paint || from_plain) && slot >= 0 && (size_t)slot < out.slots.size());
      if (slot < 0 || (size_t)slot >= out.slots.size()) continue;
      CHECK(out.slots[(size_t)slot] == (from_paint ? "Override.mat" : "Fallback.mat"));
      if (from_paint) owners |= 1u;
      if (from_plain) owners |= 2u;
    }
    return owners;
  }

  void check_charts(const Result &out, int projected_side = -1, int white_side = -1) const {
    const ColorAttribute *paint = out.mesh.render_colors();
    if (source->render_colors()) {
      CHECK(paint && paint->name == "Paint" && paint->domain == ColorAttribute::Domain::Corner &&
            paint->corners == out.mesh.corner_verts);
    }
    else CHECK(paint == nullptr);
    unsigned seen = 0;
    bool checked_plain_projection = false;
    for (size_t f = 0; f < out.mesh.face_count(); ++f) {
      const bool authored = out.faces.piece[f] == painted->id;
      const int side = side_of(out.mesh, f);
      if (authored) {
        CHECK(side >= 0);
        if (side >= 0) seen |= 1u << side;
      }
      for (uint32_t c = out.mesh.face_offsets[f]; c < out.mesh.face_offsets[f + 1]; ++c) {
        const Vec3 p = out.mesh.positions[out.mesh.corner_verts[c]];
        const Vec2 expected_uv = authored && side >= 0 && side != projected_side ? uv_of(side, p) : out.projected.uvs[c];
        CHECK_NEAR(out.mesh.uvs[c].x, expected_uv.x, 1e-5);
        CHECK_NEAR(out.mesh.uvs[c].y, expected_uv.y, 1e-5);
        if (!authored && side == 1) {
          // On +X, 90 degrees rotates (-z, y) into (-y, -z) before the tile offsets.
          CHECK_NEAR(out.mesh.uvs[c].x, -p.y / 2.0f + 0.25f, 1e-5);
          CHECK_NEAR(out.mesh.uvs[c].y, -p.z / 2.0f - 0.5f, 1e-5);
          checked_plain_projection = true;
        }
        if (paint) {
          const Vec4 expected_color = authored && side != white_side ? color_of(side, p) : Vec4(1, 1, 1, 1);
          for (int k = 0; k < 4; ++k) CHECK_NEAR(paint->rgba[c][k], expected_color[k], 1e-5);
        }
      }
    }
    CHECK(seen == 63 && checked_plain_projection);
  }

  static void check_projection(const Result &out) {
    CHECK(out.mesh.render_colors() == nullptr);
    for (size_t c = 0; c < out.mesh.uvs.size(); ++c) {
      CHECK(out.mesh.uvs[c].x == out.projected.uvs[c].x);
      CHECK(out.mesh.uvs[c].y == out.projected.uvs[c].y);
    }
  }
};

void tests_round820() {
  test("blockout piece modifiers: Field surface retains each triangulated box side's affine UV and paint", [] {
    R820FieldScene fixture;
    blockout::Cache cache;
    R820FieldScene::Result fresh, cached;
    const bool first_built = fixture.build(fresh, &cache);
    CHECK(first_built);
    if (!first_built) return;
    CHECK(fresh.notes.refused.empty() && fresh.notes.surface.stacks.size() == 1);
    CHECK(fixture.check_materials(fresh) == 3);
    CHECK(fresh.report.clusters.size() == 2);
    fixture.check_charts(fresh);
    const bool rebuilt = fixture.build(cached, &cache);
    CHECK(rebuilt);
    if (!rebuilt) return;
    CHECK(cached.report.cached == 2);
    CHECK(fixture.check_materials(cached) == 3);
    fixture.check_charts(cached);
  });

  test("blockout piece modifiers: Field surface keeps the constant authored UV and paint beside a plain box", [] {
    R820FieldScene fixture;
    const Vec2 uv(17.0f, 31.0f);
    const Vec4 rgba(0.2f, 0.4f, 0.6f, 0.8f);
    std::fill(fixture.source->uvs.begin(), fixture.source->uvs.end(), uv);
    auto &source_paint = fixture.source->color_attributes[0].rgba;
    std::fill(source_paint.begin(), source_paint.end(), rgba);
    fixture.source->touch();
    R820FieldScene::Result out;
    const bool built = fixture.build(out);
    CHECK(built);
    if (!built) return;
    CHECK(fixture.check_materials(out) == 3);
    const ColorAttribute *paint = out.mesh.render_colors();
    CHECK(paint && paint->name == "Paint");
    for (size_t f = 0; f < out.mesh.face_count(); ++f) {
      if (out.faces.piece[f] != fixture.painted->id) continue;
      for (uint32_t c = out.mesh.face_offsets[f]; c < out.mesh.face_offsets[f + 1]; ++c) {
        CHECK(out.mesh.uvs[c].x == uv.x && out.mesh.uvs[c].y == uv.y);
        if (paint)
          for (int k = 0; k < 4; ++k) CHECK(paint->rgba[c][k] == rgba[k]);
      }
    }
  });

  test("blockout piece modifiers: Field surface falls back only for a channel whose triangles disagree", [] {
    R820FieldScene fixture;
    meshops::triangulate(*fixture.source);
    Mesh &mesh = *fixture.source;
    auto split_corner = [&](int side) -> uint32_t {
      // A repeated vertex among triangles on one side sits on the original quad's diagonal.
      std::set<uint32_t> seen;
      for (size_t f = 0; f < mesh.face_count(); ++f) {
        if (R820FieldScene::side_of(mesh, f) != side) continue;
        for (uint32_t c = mesh.face_offsets[f]; c < mesh.face_offsets[f + 1]; ++c)
          if (!seen.insert(mesh.corner_verts[c]).second) return c;
      }
      return UINT32_MAX;
    };
    const uint32_t uv_corner = split_corner(0), color_corner = split_corner(1);
    CHECK(uv_corner != UINT32_MAX && color_corner != UINT32_MAX);
    if (uv_corner == UINT32_MAX || color_corner == UINT32_MAX) return;
    mesh.uvs[uv_corner].x += 10.0f;
    mesh.color_attributes[0].rgba[color_corner].x += 0.125f;
    mesh.touch();
    R820FieldScene::Result out;
    const bool built = fixture.build(out);
    CHECK(built);
    if (!built) return;
    CHECK(fixture.check_materials(out) == 3);
    fixture.check_charts(out, 0, 1);
  });

  test("blockout piece modifiers: Field surface keeps valid UVs when the render paint has stale corners", [] {
    R820FieldScene fixture;
    auto &paint = fixture.source->color_attributes[0];
    paint.corners[0] = (paint.corners[0] + 1) % 8;
    CHECK(fixture.source->render_colors() == nullptr);
    fixture.source->touch();
    R820FieldScene::Result out;
    const bool built = fixture.build(out);
    CHECK(built);
    if (!built) return;
    CHECK(fixture.check_materials(out) == 3);
    fixture.check_charts(out);
  });

  test("blockout piece modifiers: Field surface projects a continuous but non-affine UV chart", [] {
    R820FieldScene fixture;
    Mesh &mesh = *fixture.source;
    size_t face = 0;
    while (face < mesh.face_count() && R820FieldScene::side_of(mesh, face) != 0) ++face;
    CHECK(face < mesh.face_count() && mesh.face_size(face) == 4);
    if (face >= mesh.face_count() || mesh.face_size(face) != 4) return;
    // The modifier copies both occurrences of a shared corner from this quad.
    mesh.uvs[mesh.face_offsets[face]].x += 1.0f;
    mesh.touch();
    R820FieldScene::Result out;
    const bool built = fixture.build(out);
    CHECK(built);
    if (!built) return;
    CHECK(fixture.check_materials(out) == 3);
    fixture.check_charts(out, 0);
  });

  test("blockout piece modifiers: Field surface keeps both UV charts when the boxes use different render paint names", [] {
    R820FieldScene fixture;
    auto second = primitives::cube(2.0f);
    const Vec2 second_uv(83.0f, 13.0f);
    std::fill(second->uvs.begin(), second->uvs.end(), second_uv);
    second->color_attributes.push_back(second->make_color("Other paint", ColorAttribute::Domain::Corner, Vec4(0, 0, 0, 1)));
    second->active_color = second->render_color = 0;
    fixture.scene.create("Second mesh source")->add<MeshFilter>()->mesh = second;
    auto *plain_piece = fixture.plain->get<BlockoutPiece>();
    plain_piece->shape = (int)blockout::Shape::Mesh;
    plain_piece->mesh_object = "Second mesh source";
    // Only the first box has a Triangulate modifier. The second contributes six quads.
    CHECK(second->face_count() == 6 && second->corner_count() == 24);
    R820FieldScene::Result out;
    const bool built = fixture.build(out);
    CHECK(built);
    if (!built) return;
    CHECK(out.notes.refused.empty() && out.notes.surface.stacks.size() == 1 && out.report.clusters.size() == 2);
    CHECK(fixture.check_materials(out) == 3);
    CHECK(out.mesh.render_colors() == nullptr);
    for (size_t f = 0; f < out.mesh.face_count(); ++f) {
      const bool first = out.faces.piece[f] == fixture.painted->id;
      const int side = R820FieldScene::side_of(out.mesh, f);
      CHECK(side >= 0);
      for (uint32_t c = out.mesh.face_offsets[f]; c < out.mesh.face_offsets[f + 1]; ++c) {
        const Vec3 p = out.mesh.positions[out.mesh.corner_verts[c]];
        const Vec2 uv = first ? R820FieldScene::uv_of(side, p) : second_uv;
        CHECK_NEAR(out.mesh.uvs[c].x, uv.x, 1e-5);
        CHECK_NEAR(out.mesh.uvs[c].y, uv.y, 1e-5);
      }
    }
  });


  test("blockout piece modifiers: Field surface keeps projection on joined and turned operands", [] {
    for (const bool joined : {true, false}) {
      R820FieldScene fixture;
      if (joined) fixture.plain->set_local_position(Vec3(1.5f, 0.5f, 0.25f));
      else fixture.painted->set_local_rotation(Quat::euler(Vec3(0, 30, 0)));
      R820FieldScene::Result out;
      const bool built = fixture.build(out);
      CHECK(built);
      if (!built) continue;
      CHECK(out.notes.refused.empty());
      CHECK(out.report.clusters.size() == (joined ? 1u : 2u));
      CHECK(fixture.check_materials(out) == 3);
      fixture.check_projection(out);
    }
  });

  test("blockout piece modifiers: Field surface reports a missing mesh reference and keeps the plain piece projected", [] {
    R820FieldScene fixture;
    fixture.painted_piece->mesh_object = "Missing source";
    R820FieldScene::Result out;
    const bool built = fixture.build(out);
    CHECK(built);
    if (!built) return;
    CHECK(out.notes.refused.size() == 1);
    if (out.notes.refused.size() == 1) {
      CHECK(out.notes.refused[0].first == fixture.painted->id);
      CHECK(out.notes.refused[0].second.find("Missing source") != std::string::npos);
    }
    CHECK(fixture.check_materials(out) == 2);
    fixture.check_projection(out);
  });
}

Curve *r830_bent_path(GameObject &path) {
  auto *curve = path.add<Curve>();
  curve->type = 2;
  curve->points = {{Vec3(0), 0, 1}, {Vec3(1, 0, 0), 10, 1.1f}, {Vec3(9, 0, 4), 20, 1.25f}};
  return curve;
}

bool r830_same_points(const Mesh &a, const Mesh &b, const Mat4 &a_to_b = Mat4::identity()) {
  if (a.vert_count() != b.vert_count()) return false;
  std::vector<bool> matched(b.vert_count(), false);
  for (const Vec3 &v : a.positions) {
    const Vec3 p = a_to_b.point(v);
    size_t i = 0;
    while (i < b.vert_count() && (matched[i] || !(length(p - b.positions[i]) < 1e-4f))) ++i;
    if (i == b.vert_count()) return false;
    matched[i] = true;
  }
  return true;
}

void tests_round830() {
  test("blockout piece modifiers: Curve bends an Array along the chosen axis in ordinary stack order", [] {
    blockout_piece_stack_cache_clear();
    Scene scene;
    auto *owner = scene.create("Blockout");
    owner->add<Blockout>();
    auto *path = scene.create("Bending path");
    path->set_local_position(Vec3(3, 1, 2));
    r830_bent_path(*path);
    Mesh array_first;

    for (int scenario = 0; scenario < 3; ++scenario) {
      const bool bend_first = scenario == 1;
      const int axis = scenario == 2 ? 2 : 0;
      auto *piece = scene.create("Box", owner);
      auto *shape = piece->add<BlockoutPiece>();
      // Keep the asymmetric source and Array step fixed while changing the deform axis.
      shape->size = Vec3(6.0f, 0.8f, 0.8f);
      piece->set_local_position(Vec3(3, 1, 2));
      piece->set_local_rotation(Quat::euler(Vec3(0, 15, 0)));

      auto *ordinary = scene.create("Ordinary mesh");
      ordinary->set_local(piece->local());
      const auto add_array = [](GameObject &obj) {
        auto *array = obj.add<ArrayModifier>();
        array->count = 2;
        array->relative_offset = Vec3(0);
        array->constant_offset = Vec3(8.0f, 0, 0);
      };
      for (GameObject *obj : {piece, ordinary}) {
        if (!bend_first) add_array(*obj);
        auto *bend = obj->add<CurveModifier>();
        bend->object = path->name;
        bend->deform_axis = axis;
        if (bend_first) add_array(*obj);
      }

      BlockoutSnapshotNotes notes;
      blockout::Settings settings;
      std::vector<blockout::Piece> pieces;
      blockout_snapshot(*owner, pieces, settings, &notes);
      CHECK(pieces.size() == 1 && notes.surface.stacks.size() == 1);
      if (pieces.size() != 1) return;
      Mesh stock;
      CHECK(blockout::piece_shape_mesh(pieces.front(), stock));
      ordinary->add<MeshFilter>()->mesh = std::make_shared<Mesh>(stock);
      const Mesh *reference = ordinary->evaluated_mesh();
      std::string refusal;
      blockout_piece_stacks_apply(pieces, notes.surface, &refusal);
      const auto &bent = pieces.front().mesh;
      CHECK(refusal.empty() && bent && reference);
      if (!bent || !reference) return;
      CHECK(bent->vert_count() == 2 * stock.vert_count() && r514_open_edges(*bent) == 0);
      CHECK(r830_same_points(*bent, *reference));
      if (scenario == 0) {
        CHECK(bent->bounds().max.z > stock.bounds().max.z + 2.0f);
        array_first = *bent;
      } else {
        CHECK(!r830_same_points(*bent, array_first));
      }
      scene.destroy(piece);
      scene.destroy(ordinary);
    }
  });

  test("blockout piece modifiers: Curve uses vertex group weights from a referenced mesh", [] {
    Scene scene;
    auto *owner = scene.create("Blockout");
    owner->add<Blockout>();
    auto *source = scene.create("Mesh source");
    auto box = primitives::cube(2.0f);
    std::vector<float> weights;
    for (const Vec3 &v : box->positions) weights.push_back(v.x < 0.0f ? 0.0f : 0.5f);
    box->vertex_groups.push_back({"Bend here", weights});
    source->add<MeshFilter>()->mesh = box;

    auto *path = scene.create("Offset path");
    auto *curve = path->add<Curve>();
    curve->type = 2;
    curve->points = {{Vec3(0, 0, 2), 0, 1}, {Vec3(4, 0, 2), 0, 1}};
    auto *piece = scene.create("Weighted box", owner);
    auto *shape = piece->add<BlockoutPiece>();
    shape->shape = (int)blockout::Shape::Mesh;
    shape->mesh_object = source->name;
    auto *bend = piece->add<CurveModifier>();
    bend->object = path->name;
    bend->vertex_group = "Bend here";

    BlockoutSnapshotNotes notes;
    blockout::Settings settings;
    std::vector<blockout::Piece> pieces;
    blockout_snapshot(*owner, pieces, settings, &notes);
    std::string refusal;
    blockout_piece_stacks_apply(pieces, notes.surface, &refusal);
    CHECK(refusal.empty() && pieces.size() == 1 && pieces.front().mesh);
    if (pieces.size() != 1 || !pieces.front().mesh) return;
    Mesh expected = *box;
    for (size_t i = 0; i < expected.vert_count(); ++i) expected.positions[i].z += 2.0f * weights[i];
    CHECK(r830_same_points(*pieces.front().mesh, expected));
    CHECK(!r830_same_points(*box, expected));
  });

  test("blockout piece modifiers: Curve snapshots survive deleted paths and fresh translation and point edits rebuild geometry", [] {
    Scene scene;
    auto *owner = scene.create("Blockout");
    owner->add<Blockout>();
    auto *piece = scene.create("Box", owner);
    piece->add<BlockoutPiece>()->size = Vec3(6, 1, 1);
    auto *path = scene.create("Path");
    auto *curve = r830_bent_path(*path);
    auto *bend = piece->add<CurveModifier>();
    bend->object = path->name;

    BlockoutSnapshotNotes frozen_notes;
    blockout::Settings frozen_settings;
    std::vector<blockout::Piece> frozen;
    blockout_snapshot(*owner, frozen, frozen_settings, &frozen_notes);
    const uint64_t original_key = blockout_snapshot_hash(frozen, frozen_settings, &frozen_notes);
    BlockoutSnapshotNotes original_notes;
    std::vector<blockout::Piece> original;
    blockout_snapshot(*owner, original, frozen_settings, &original_notes);
    blockout_piece_stack_cache_clear();
    std::string refusal;
    blockout_piece_stacks_apply(original, original_notes.surface, &refusal);
    CHECK(refusal.empty() && original.size() == 1 && original.front().mesh);
    if (original.size() != 1 || !original.front().mesh) return;

    path->set_local_position(Vec3(0, 0, 3));
    BlockoutSnapshotNotes moved_notes;
    blockout::Settings moved_settings;
    std::vector<blockout::Piece> moved;
    blockout_snapshot(*owner, moved, moved_settings, &moved_notes);
    const uint64_t moved_key = blockout_snapshot_hash(moved, moved_settings, &moved_notes);
    CHECK(moved_key != original_key);
    blockout_piece_stacks_apply(moved, moved_notes.surface, &refusal);
    CHECK(refusal.empty() && moved.size() == 1 && moved.front().mesh);
    if (moved.size() != 1 || !moved.front().mesh) return;
    CHECK(r830_same_points(*original.front().mesh, *moved.front().mesh, Mat4::translate(Vec3(0, 0, 3))));

    // Reflect the final point across Z without changing either straight segment's length.
    curve->points.back().position.z = -4.0f;
    BlockoutSnapshotNotes edited_notes;
    blockout::Settings edited_settings;
    std::vector<blockout::Piece> edited;
    blockout_snapshot(*owner, edited, edited_settings, &edited_notes);
    CHECK(blockout_snapshot_hash(edited, edited_settings, &edited_notes) != moved_key);
    blockout_piece_stacks_apply(edited, edited_notes.surface, &refusal);
    CHECK(refusal.empty() && edited.size() == 1 && edited.front().mesh);
    if (edited.size() == 1 && edited.front().mesh) CHECK(!r830_same_points(*edited.front().mesh, *moved.front().mesh));

    scene.destroy(path);
    blockout_piece_stack_cache_clear();  // Force the old snapshot to evaluate after losing its scene reference.
    CHECK(blockout_piece_stacks_apply(frozen, frozen_notes.surface, &refusal) == 1);
    CHECK(refusal.empty() && frozen.size() == 1 && frozen.front().mesh);
    if (frozen.size() == 1 && frozen.front().mesh) CHECK(r514e_bits(*frozen.front().mesh, *original.front().mesh));

    bend->enabled = false;
    BlockoutSnapshotNotes inactive_notes;
    blockout::Settings inactive_settings;
    std::vector<blockout::Piece> inactive;
    blockout_snapshot(*owner, inactive, inactive_settings, &inactive_notes);
    CHECK(inactive_notes.surface.stacks.empty() && inactive_notes.refused.empty());
    CHECK(inactive.size() == 1 && inactive.front().shape == blockout::Shape::Box && !inactive.front().mesh);
  });

  test("blockout piece modifiers: invalid Curve references retain the last landed shape and Undo restores the reference", [] {
    blockout_piece_stack_cache_clear();
    Editor ed;
    ed.init_headless(900, 600);
    auto *piece = r514_box(ed);
    CHECK(piece != nullptr);
    if (!piece) return;
    auto *owner = blockout_of_piece(*piece);
    CHECK(owner != nullptr);
    if (!owner) return;
    const std::string piece_name = piece->name, owner_name = owner->name;
    piece->get<BlockoutPiece>()->size = Vec3(6, 1, 1);
    auto *path = ed.scene().create("Bend Path");
    path->set_local_position(piece->world_matrix().point(Vec3(0)));
    r830_bent_path(*path);
    auto *wrong = ed.scene().create("No Curve here");
    wrong->add<MeshFilter>()->mesh = primitives::cube(1.0f);
    auto *unusable = ed.scene().create("Zero length path");
    auto *zero = unusable->add<Curve>();
    zero->type = 2;
    zero->points = {{Vec3(0), 0, 1}, {Vec3(0), 0, 1}};
    auto *bend = piece->add<CurveModifier>();
    bend->object = path->name;
    r514e_land(ed, *owner);
    CHECK(owner->get<Blockout>()->state.status.refusal.empty());
    const MeshPtr landed = owner->get<MeshFilter>()->mesh;
    CHECK(landed && landed->face_count() > 0 && !r514_numbers_build(*owner));
    if (!landed || landed->face_count() == 0) return;
    ed.mark_changed_for_test("Valid Curve reference");
    r514_settle(ed);

    const std::pair<std::string, const char *> failures[] = {{"Unknown target", "missing"}, {wrong->name, "has no Curve"},
                                                           {unusable->name, "no usable length"}, {piece_name, "piece itself"}};
    for (const auto &failure : failures) {
      bend->object = failure.first;
      r514e_land(ed, *owner);
      CHECK(owner->get<MeshFilter>()->mesh == landed);
      const auto &status = owner->get<Blockout>()->state.status.stack_failures;
      CHECK(status.size() == 1);
      if (status.size() == 1) {
        CHECK(status.front().id == piece->id);
        CHECK(status.front().why.find("Curve") != std::string::npos);
        CHECK(status.front().why.find(failure.second) != std::string::npos);
      }
    }
    ed.mark_changed_for_test("Invalid Curve reference");
    ed.command("undo");
    owner = ed.scene().find_by_name(owner_name);
    piece = ed.scene().find_by_name(piece_name);
    CHECK(owner && piece && piece->get<CurveModifier>() && piece->get<CurveModifier>()->object == "Bend Path");
    if (!owner) return;
    r514e_land(ed, *owner);
    CHECK(owner->get<Blockout>()->state.status.stack_failures.empty());
    CHECK(r514_mesh(*owner) && r514e_bits(*r514_mesh(*owner), *landed));
  });

  test("blockout piece modifiers: Curve bends railing posts and rails in their shared piece space", [] {
    Scene scene;
    auto *owner = scene.create("Blockout");
    owner->add<Blockout>();
    auto *rail = scene.create("Railing", owner);
    auto *shape = rail->add<BlockoutPiece>();
    blockout_preset_defaults(*shape, kPresetRailing);
    auto *path = scene.create("Rail path");
    r830_bent_path(*path);
    auto *bend = rail->add<CurveModifier>();
    bend->object = path->name;
    auto *ordinary = scene.create("Undeformed railing operand");
    auto *ordinary_curve = ordinary->add<CurveModifier>();
    ordinary_curve->object = path->name;

    std::vector<blockout::Piece> pieces;
    BlockoutSnapshotNotes notes;
    blockout::Settings settings;
    blockout_piece_stack_cache_clear();
    const uint64_t samples = blockout_piece_curve_samples();
    blockout_snapshot(*owner, pieces, settings, &notes);
    CHECK(blockout_piece_curve_samples() == samples);
    CHECK(pieces.size() > 2 && notes.surface.stacks.size() == pieces.size());
    const auto inputs = pieces;
    std::string refusal;
    blockout_piece_stacks_apply(pieces, notes.surface, &refusal);
    CHECK(refusal.empty());
    CHECK(blockout_piece_curve_samples() == samples + 1);
    auto replay = inputs;
    CHECK(blockout_piece_stacks_apply(replay, notes.surface, &refusal) == 0);
    CHECK(blockout_piece_curve_samples() == samples + 1);
    size_t changed = 0;
    for (size_t i = 0; i < pieces.size(); ++i) {
      Mesh stock;
      CHECK(blockout::piece_shape_mesh(inputs[i], stock));
      for (Vec3 &v : stock.positions) v = inputs[i].to_blockout.point(v);
      Mesh expected = stock;
      run_modifier(*ordinary_curve, expected);
      changed += !r830_same_points(stock, expected);
      CHECK(pieces[i].mesh && r514_open_edges(*pieces[i].mesh) == 0);
      if (pieces[i].mesh) CHECK(r830_same_points(*pieces[i].mesh, expected, pieces[i].to_blockout));
    }
    CHECK(changed > 1);
  });

  test("blockout piece modifiers: Curve bends the raised cutter of a window before Array repeats it", [] {
    Scene scene;
    auto *owner = scene.create("Blockout");
    owner->add<Blockout>();
    auto *window = scene.create("Window", owner);
    auto *opening = window->add<BlockoutPiece>();
    opening->opening = 2;
    opening->width = 1.0f;
    opening->sill = 1.0f;
    opening->head = 2.0f;
    opening->depth = 0.4f;
    auto *path = scene.create("Twisted path");
    auto *curve = path->add<Curve>();
    curve->type = 2;
    curve->points = {{Vec3(0), 90, 1}, {Vec3(5, 0, 0), 90, 1}};
    auto *repeat = window->add<ArrayModifier>();
    repeat->count = 2;
    repeat->relative_offset = Vec3(0);
    repeat->constant_offset = Vec3(4, 0, 0);
    window->add<CurveModifier>()->object = path->name;

    std::vector<blockout::Piece> pieces;
    blockout::Settings settings;
    BlockoutSnapshotNotes notes;
    blockout_snapshot(*owner, pieces, settings, &notes);
    CHECK(pieces.size() == 2 && notes.surface.stacks.size() == 2);
    if (pieces.size() != 2) return;
    std::string refusal;
    blockout_piece_stacks_apply(pieces, notes.surface, &refusal);
    CHECK(refusal.empty());
    for (size_t i = 0; i < pieces.size(); ++i) {
      const auto &cutter = pieces[i];
      CHECK(cutter.op == blockout::Op::Subtract && blockout_copy_of(cutter.id) == i);
      CHECK(cutter.mesh && r514_open_edges(*cutter.mesh) == 0);
      if (!cutter.mesh) continue;
      AABB bounds;
      for (const Vec3 &v : cutter.mesh->positions) bounds.add(cutter.to_blockout.point(v));
      const Vec3 center = (bounds.min + bounds.max) * 0.5f;
      CHECK_NEAR(center.x, 4.0f * (float)i, 1e-4f);
      CHECK_NEAR(center.y, 0.0f, 1e-4f);
      CHECK_NEAR(center.z, 1.5f, 1e-4f);
    }
  });
}

}  // namespace

void run_blockout_piece_modifiers_tests() {
  test("1623 Removing the path keeps five straight Blockout copies and Undo restores the bend", [] {
    Editor ed;
    ed.init_headless(640, 400);
    for (const char *cmd : {"create Curve: Circle", "scale 3 3 3", "select Main Camera", "blockout add box 1 1 1",
                            "blockout wait", "select Box", "component ArrayModifier", "set ArrayModifier.Count 5",
                            "set ArrayModifier.RelativeOffset 1.6 0 0"}) {
      ed.command(cmd);
      if (std::string(cmd) == "blockout wait") r514_settle(ed);
    }
    auto *piece = ed.scene().find_by_name("Box");
    CHECK(piece && piece->parent);
    if (!piece || !piece->parent) return;
    auto *owner = piece->parent;
    r514e_land(ed, *owner);
    CHECK(r514_mesh(*owner) && r514_mesh(*owner)->positions.size() == 40);
    if (!r514_mesh(*owner)) return;
    const Mesh straight = *r514_mesh(*owner);

    ed.command("component CurveModifier");
    ed.command("set CurveModifier.Object BezierCircle");
    r514e_land(ed, *owner);
    CHECK(r514_mesh(*owner) && !r830_same_points(*r514_mesh(*owner), straight));
    if (!r514_mesh(*owner)) return;
    const Mesh bent = *r514_mesh(*owner);
    ed.command("select BezierCircle");
    ed.command("delete");
    ed.command("blockout wait");
    piece = ed.scene().find_by_name("Box");
    CHECK(piece && piece->get<CurveModifier>() && !piece->get<CurveModifier>()->enabled);
    if (!piece || !piece->parent) return;
    CHECK(piece->get<ArrayModifier>() && piece->get<ArrayModifier>()->count == 5);
    owner = piece->parent;
    r514e_land(ed, *owner);
    CHECK(owner->get<Blockout>() && owner->get<Blockout>()->state.status.refusal.empty());
    CHECK(r514_mesh(*owner) && r514_mesh(*owner)->positions.size() == 40);
    CHECK(r514_mesh(*owner) && r830_same_points(*r514_mesh(*owner), straight));
    auto *bend = piece->get<CurveModifier>();
    CHECK(bend && bend->object == "BezierCircle" && !bend->show_in_render);
    CHECK(!ed.scene().find_by_name("BezierCircle"));
    const std::string path = fs::join(test_dir(), "r1623_straight.scene");
    const bool saved = save_scene(ed.scene(), path);
    CHECK(saved);
    ed.command("undo");
    ed.command("blockout wait");
    piece = ed.scene().find_by_name("Box");
    CHECK(piece && piece->get<CurveModifier>() && piece->get<CurveModifier>()->enabled);
    CHECK(ed.scene().find_by_name("BezierCircle") != nullptr);
    if (piece && piece->parent) {
      bend = piece->get<CurveModifier>();
      CHECK(bend && bend->object == "BezierCircle" && bend->show_in_render);
      r514e_land(ed, *piece->parent);
      const Mesh *restored = r514_mesh(*piece->parent);
      CHECK(restored && r830_same_points(*restored, bent));
    }

    if (!saved) return;
    Editor fresh;
    fresh.init_headless(640, 400);
    CHECK(fresh.open_scene_for_test(path));
    GameObject *loaded = nullptr;
    for (int i = 0; i < 400 && !loaded; ++i) {
      fresh.step_frame_headless();
      loaded = fresh.scene().find_by_name("Box");
    }
    fs::remove_file(path);
    CHECK(loaded && loaded->parent && !fresh.scene().find_by_name("BezierCircle"));
    if (!loaded || !loaded->parent) return;
    bend = loaded->get<CurveModifier>();
    CHECK(bend && bend->object == "BezierCircle" && !bend->enabled && !bend->show_in_render);
    auto *array = loaded->get<ArrayModifier>();
    CHECK(array && array->count == 5 && array->enabled && array->show_in_render);
    r514e_land(fresh, *loaded->parent);
    CHECK(loaded->parent->get<Blockout>() && loaded->parent->get<Blockout>()->state.status.refusal.empty());
    const Mesh *reopened = r514_mesh(*loaded->parent);
    CHECK(reopened && reopened->positions.size() == 40 && r830_same_points(*reopened, straight));
  });
  r514_shapes();
  tests_round514();
  tests_round514_engineer();
  tests_round820();
  tests_round830();
}
