// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/material/a126_material_bake.h"

void test_a126_material_bake() {
  using namespace bl::artist126::material;
  test("Ceiling edits refresh only ceiling and adjoining seam textures", [] {
    auto surface = std::make_shared<ll125::TextureSlot>();
    ll125::TextureBake request;
    request.size = 2;
    request.revisions[0] = 1;
    std::vector<BakeChart> charts{{"top", "ceiling", "", surface, request, true},
                                  {"edge", "wall", "ceiling", surface, request, true},
                                  {"bottom", "floor", "", surface, request, true},
                                  {"trim", "ceiling", "", surface, request, true}};
    const auto seam = static_cast<unsigned>(ll125::Channel::SeamA);
    charts[1].request.revisions[seam] = 1;
    charts[1].request.distance = [](Vec2 uv) { return uv.x; };
    surface->seam.width_a = 1;
    EffectRevision ticket{"ceiling", 1, 7};
    BakeCache live, staged;
    int calls = 0;
    auto render = [&](const ll125::TextureSlot &, const ll125::TextureBake &job, ll125::TextureBatch &out) {
      ++calls;
      for (size_t i = 0; i < job.revisions.size(); ++i) {
        if (!job.revisions[i]) continue;
        auto image = std::make_shared<ll125::BakedTexture>();
        image->size = job.size;
        image->revision = job.revisions[i];
        image->pixels.assign(4, Vec4(1, 0, 0, 1));
        out.images[i] = image;
      }
      return true;
    };
    auto stage = [&] { return stage_charts(live, charts, {"ceiling"}, ticket, staged, render); };
    CHECK(stage() && calls == 4);
    CHECK(commit_charts(live, std::move(staged), ticket, EffectAction::Bake));
    const auto floor = live.charts.at("bottom").batch.images[0];
    const auto top = live.charts.at("top").batch.images[0];
    const auto edge = live.charts.at("edge").batch.images[seam];
    ticket.source_revision++;
    CHECK(stage() && calls == 7);
    CHECK(staged.charts.at("bottom").batch.images[0] == floor);
    CHECK(staged.charts.at("top").batch.images[0]->revision == 2);
    CHECK(staged.charts.at("trim").batch.images[0]->revision == 2);
    CHECK(staged.charts.at("edge").batch.images[seam]->revision == 2);
    CHECK(!commit_charts(live, std::move(staged), ticket, EffectAction::Ask));
    ticket.binding_generation++;
    CHECK(!commit_charts(live, std::move(staged), ticket, EffectAction::Bake));
    ticket.binding_generation--;
    charts[1].request.cancelled = [] { return true; };
    CHECK(!stage() && live.ticket.source_revision == 1);
    charts[1].request.cancelled = {};
    charts[1].resources_ready = false;
    CHECK(!stage() && live.ticket.source_revision == 1);
    charts[1].resources_ready = true;
    const auto staged_top = staged.charts.at("top").batch.images[0];
    int attempts = 0;
    auto failed_render = [&](const ll125::TextureSlot &slot, const ll125::TextureBake &job,
                             ll125::TextureBatch &out) {
      ++attempts;
      render(slot, job, out);
      return attempts == 1;
    };
    CHECK(!stage_charts(live, charts, {"ceiling"}, ticket, staged, failed_render));
    CHECK(attempts == 2);
    CHECK(staged.charts.at("top").batch.images[0] == staged_top);
    CHECK(live.charts.at("top").batch.images[0] == top);
    CHECK(live.charts.at("edge").batch.images[seam] == edge);
    CHECK(live.charts.at("bottom").batch.images[0] == floor);
    CHECK(!stage_charts(live, charts, {"ceiling"}, live.ticket, staged, render));
#ifndef BL_MATERIAL_FOCUSED
    surface->source.base_color = {0.2f, 0.4f, 0.6f};
    CHECK(bake_changes(live, charts, ticket, staged));
    CHECK(commit_charts(live, std::move(staged), ticket, EffectAction::Bake));
    CHECK(live.charts.at("bottom").batch.images[0] == floor);
    CHECK_NEAR(live.charts.at("top").batch.images[0]->pixels.at(0).y, 0.4f, 1e-5f);
#endif
  });
}
