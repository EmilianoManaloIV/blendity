// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/material/a126_material_transfer.h"
#include "../../../src/editor/artist126/material/a126_material_maps.h"

void test_a126_material_maps() {
  using namespace bl::artist126::material;
  test("An approval and an outstanding bake expire on edit or reconnect", [] {
    Transfer state;
    Material source;
    source.procedural = int(Procedural::Checker);
    auto ask = [&](int hash, const char *session) {
      return state.refresh(source, "paint", hash, "ask", session).action;
    };
    CHECK(ask(1, "one") == EffectAction::Ask);
    const EffectRevision first_prompt = state.ticket;
    CHECK(state.answer(first_prompt, true));
    CHECK(ask(1, "one") == EffectAction::Bake);
    std::promise<std::string> late;
    state.pending = late.get_future();
    CHECK(state.images.request(state.request()));
    CHECK(ask(2, "one") == EffectAction::Ask);
    late.set_value("old");
    CHECK(!state.finish() && !state.images.saved());
    CHECK(!state.answer(first_prompt, true));
    CHECK(ask(2, "one") == EffectAction::Ask);
    const EffectRevision edited_prompt = state.ticket;
    CHECK(state.answer(edited_prompt, false));
    CHECK(ask(2, "one") == EffectAction::KeepPrevious);
    CHECK(ask(2, "two") == EffectAction::Ask);
    CHECK(!state.answer(edited_prompt, false));
    const EffectRevision reconnect_prompt = state.ticket;
    CHECK(state.answer(reconnect_prompt, true));
    std::promise<std::string> current;
    state.pending = current.get_future();
    CHECK(state.images.request(state.request()));
    current.set_value("new");
    CHECK(state.finish() && *state.images.saved() == "new");
    const auto installed = state.images.saved();
    CHECK(state.refresh(source, "paint", 2, "editable", "two").action == EffectAction::ClosestNative);
    CHECK(ask(2, "two") == EffectAction::Ask);
    CHECK(!state.answer(reconnect_prompt, true));
    CHECK(state.images.saved() == installed);
    CHECK(ask(2, "") == EffectAction::KeepPrevious);
  });
  test("A renamed ceiling map keeps the old image until a current replacement arrives", [] {
    MapSlot<std::string> slot;
    MapRequest old{"room/wall/0", "paint", "base", map_key("A/tile.png", false), 1};
    auto a = std::make_shared<std::string>("a");
    auto b = std::make_shared<std::string>("b");
    CHECK(slot.request(old));
    CHECK(slot.deliver(old, a));
    MapRequest next = old;
    next.resource = map_key("B/tile.png", false);
    CHECK(!slot.request(next));
    CHECK(next.resource != map_key("B/tile.png", true));
    next.revision++;
    next.preview = true;
    CHECK(slot.request(next));
    CHECK(slot.deliver(next, b));
    CHECK(slot.displayed() == b && slot.saved() == a);
    const auto preview = next;
    next.preview = false;
    CHECK(slot.request(next));
    auto wrong = next;
    wrong.binding = "room/floor/0";
    CHECK(!slot.deliver(wrong, a));
    wrong.revision++;
    CHECK(!slot.request(wrong));
    wrong = next;
    wrong.channel = "normal";
    CHECK(!slot.deliver(wrong, a));
    wrong.revision++;
    CHECK(!slot.request(wrong));
    wrong = next;
    wrong.material = "floor_paint";
    CHECK(!slot.deliver(wrong, a));
    CHECK(!slot.deliver(preview, a));
    CHECK(!slot.deliver(next, nullptr));
    CHECK(slot.retry_needed() && slot.saved() == a);
    CHECK(!slot.request(next));
    CHECK(!slot.deliver(next, b));
    auto failed = next;
    next.attempt++;
    CHECK(slot.request(next));
    CHECK(!slot.deliver(failed, a));
    CHECK(slot.deliver(next, b));
    CHECK(!slot.request(preview));
    CHECK(!slot.deliver(old, a));
    CHECK(slot.saved() == b);
    old.revision = 3;  // Undo issues a new revision even when the resource is reused.
    CHECK(slot.request(old));
    CHECK(!slot.deliver(next, b));
    CHECK(slot.deliver(old, a));
    CHECK(slot.saved() == a);
  });
}
