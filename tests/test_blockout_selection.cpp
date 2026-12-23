// SPDX-License-Identifier: GPL-2.0-or-later
// Grouped command targets and selection-only operations (0992).
#include "test_common.h"

using namespace bl;

namespace {
struct Group992 {
  Editor ed;
  GameObject *group, *a, *b, *other, *folder, *piece, *plain;

  GameObject *root(const char *name, GameObject *parent) {
    auto *g = ed.scene().create(name,parent);
    g->add<Blockout>();
    g->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
    g->add<MeshRenderer>();
    return g;
  }
  Group992() {
    ed.init_headless(900,600);
    ed.scene().destroy(std::vector<GameObject *>(ed.scene().roots));
    ed.clear_selection_for_test();
    group = ed.scene().create("Building992");
    a = root("West992",group);
    b = root("East992",ed.scene().create("Wing992",group));
    b->set_local_position({5,0,0});
    other = root("Outside992",nullptr);
    other->set_local_position({10,0,0});
    folder = ed.scene().create("Walls992",a);
    piece = ed.scene().create("Panel992",folder);
    piece->add<BlockoutPiece>();
    ed.scene().create("EastBox992",b)->add<BlockoutPiece>();
    ed.scene().create("OtherBox992",other)->add<BlockoutPiece>();
    plain = ed.scene().create("Camera992");
    plain->add<Camera>();
    ed.mark_changed_for_test("Arrange Blockouts");
    ed.command("blockout rebuild");
    ed.command("blockout wait");
    ed.step_frame_headless();  // Keep the fixture as its own history step.
  }
  void select(GameObject *g, bool add = false) { ed.select_for_test(g->id,add); }
};
}  // namespace

void tests_round992() {
  test("0992: a folder inside a Blockout scopes texture and material changes to its owner", [] {
    Group992 s;
    const std::string path = "Assets/Materials/Selection992.mat";
    create_material_asset(*make_material("Selection992", Vec3(0.5f)),path);
    s.select(s.folder);
    s.ed.command("blockout set material solid "+path);
    CHECK(s.a->get<Blockout>()->material[kClassSolid]==path);
    CHECK(s.b->get<Blockout>()->material[kClassSolid].empty() && s.other->get<Blockout>()->material[kClassSolid].empty());
    CHECK(s.piece->get<BlockoutPiece>()->material[kClassSolid].empty());
    s.ed.command("blockout set texscale 2");
    CHECK(s.a->get<Blockout>()->texture_scale==2 && s.b->get<Blockout>()->texture_scale==1);
    CHECK(s.other->get<Blockout>()->texture_scale==1);
    s.select(s.piece,true);
    s.ed.command("blockout set material solid "+path);
    CHECK(s.piece->get<BlockoutPiece>()->material[kClassSolid]==path);
    s.ed.command("blockout set material solid none");
    CHECK(s.piece->get<BlockoutPiece>()->material[kClassSolid].empty());
    CHECK(s.a->get<Blockout>()->material[kClassSolid]==path);
  });

  test("0992: settings stop at grouped Blockouts, overlapping selections edit once, Undo restores both", [] {
    Group992 s;
    s.select(s.group);
    s.ed.command("blockout set cell 0.25");
    s.ed.step_frame_headless();
    CHECK(s.a->get<Blockout>()->cell==0.25f && s.b->get<Blockout>()->cell==0.25f);
    CHECK(s.other->get<Blockout>()->cell!=0.25f);
    s.select(s.a,true);
    s.select(s.piece,true);
    const auto depth = s.ed.undo_depth_for_test();
    s.ed.command("blockout set texscale 3");
    s.ed.step_frame_headless();  // Undo commits at the frame boundary.
    CHECK(s.ed.undo_depth_for_test()==depth+1);
    CHECK(s.a->get<Blockout>()->texture_scale==3 && s.b->get<Blockout>()->texture_scale==3);
    CHECK(s.other->get<Blockout>()->texture_scale==1);
    s.ed.command("undo");
    for (const char *name : {"West992","East992","Outside992"}) {
      auto *g = s.ed.scene().find_by_name(name);
      CHECK(g && g->get<Blockout>() && g->get<Blockout>()->texture_scale==1);
    }
  });

  test("0992: unrelated selection never edits or bakes the whole scene, empty scale remains global", [] {
    Group992 s;
    s.select(s.plain);
    const auto depth = s.ed.undo_depth_for_test();
    s.ed.command("blockout set texscale 9");
    s.ed.command("blockout set method field");
    s.ed.command("blockout bake");
    s.ed.step_frame_headless();
    CHECK(s.ed.undo_depth_for_test()==depth);
    for (auto *g : {s.a,s.b,s.other}) {
      const auto *bo = g->get<Blockout>();
      CHECK(bo && bo->texture_scale==1 && bo->method==0);
    }
    s.ed.clear_selection_for_test();
    s.ed.command("blockout set texscale 4");
    s.ed.command("blockout bake");
    for (auto *g : {s.a,s.b,s.other}) CHECK(g->get<Blockout>() && g->get<Blockout>()->texture_scale==4);
  });

  test("0992: Apply Scale and Bake on nested groups respect the selected branch", [] {
    Group992 s;
    for (auto *g : {s.a,s.b,s.other}) g->set_local_scale({2,2,2});
    s.select(s.group);
    s.select(s.folder,true);
    s.ed.command("blockout applyscale");
    CHECK(s.a->local().scale.x==1 && s.b->local().scale.x==1 && s.other->local().scale.x==2);
    CHECK(s.piece->get<BlockoutPiece>()->size.x==2);
    s.ed.command("blockout wait");
    s.select(s.group);
    s.ed.command("blockout bake");
    CHECK(s.a->get<BlockoutBaked>() && s.b->get<BlockoutBaked>() && s.other->get<Blockout>());
    CHECK(!s.other->get<BlockoutBaked>());
  });

  test("0992: selected group plus descendants export and duplicate each Blockout exactly once", [] {
    Group992 s;
    s.select(s.piece);
    s.select(s.a,true);
    s.select(s.group,true);
    ExportOptions o;
    o.format = (int)ExportFormat::OBJ;
    o.selection_only = true;
    o.materials = false;
    const auto path = s.ed.export_model_for_test(o,fs::join(test_dir(),"Grouped992.obj"));
    std::string text;
    CHECK(!path.empty() && fs::read_file(path,text));
    CHECK(text.find("o West992\n")!=std::string::npos && text.find("o East992\n")!=std::string::npos);
    CHECK(text.find("Outside992")==std::string::npos);
    size_t meshes = 0;
    for (size_t at=0; (at=text.find("\no ",at))!=std::string::npos; at+=3) ++meshes;
    CHECK(meshes==2);
    s.ed.command("duplicate");
    const auto copies = s.ed.selected_objects_for_test();
    CHECK(copies.size()==1 && copies[0]!=s.group && copies[0]->children.size()==2);
    int roots = 0, pieces = 0;
    s.ed.scene().for_each([&](GameObject &g) {
      roots += g.get<Blockout>()!=nullptr;
      pieces += g.get<BlockoutPiece>()!=nullptr;
    });
    CHECK(roots==5 && pieces==5);
  });
}
