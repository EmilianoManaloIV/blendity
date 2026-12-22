// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/json.h"
#include "../../src/scene/ac123/wire.h"

namespace {
using namespace bl::ac123;

// Literal streams from task 0935, sections 6 and 7.
const char kLegacy868[] = R"jsonl({"t":"hello","protocol":"blendity-livelink/1","app":"Blendity","axes":"gltf","units":"m"}
{"t":"collider","id":868,"shape":"sphere","center":[-1,2,3],"size":[1,1,1],"radius":0.25,"height":1}
{"t":"collider","id":868,"shape":"none","parts":[{"part":"1","shape":"box","center":[-0.75,1,0],"size":[0.5,2,0.25],"rotation":[0,0,0,1],"radius":0,"height":0},{"part":"2","shape":"box","center":[0.75,1,0],"size":[0.5,2,0.25],"rotation":[0,0,0,1],"radius":0,"height":0}]}
{"t":"collider","id":868,"shape":"none"}
)jsonl";

const char kOffer[] = R"jsonl({"t":"client","app":"Replay","caps":[],"ac":{"versions":[2],"mode":"native","features":["hull","trigger","material","filter","mixed"],"parts":64,"vertices":64,"triangles":124}}
)jsonl";

const char kNew868[] = R"jsonl({"t":"hello","protocol":"blendity-livelink/1","app":"Blendity","axes":"gltf","units":"m"}
{"t":"colliderSet","v":2,"id":868,"seq":"1","op":"set","source":"71","motion":"static","parts":[{"part":"1","shape":"box","center":[-0.75,1,0],"rotation":[0,0,0,1],"size":[0.5,2,0.25],"material":"","layer":0,"mask":4294967295,"trigger":false},{"part":"2","shape":"box","center":[0.75,1,0],"rotation":[0,0,0,1],"size":[0.5,2,0.25],"material":"","layer":0,"mask":4294967295,"trigger":false}]}
{"t":"colliderSet","v":2,"id":868,"seq":"2","op":"set","source":"72","motion":"static","parts":[{"part":"1","shape":"box","center":[-1,1,0],"rotation":[0,0,0,1],"size":[0.5,2,0.25],"material":"","layer":0,"mask":4294967295,"trigger":false},{"part":"2","shape":"box","center":[1,1,0],"rotation":[0,0,0,1],"size":[0.5,2,0.25],"material":"","layer":0,"mask":4294967295,"trigger":false}]}
{"t":"colliderSet","v":2,"id":868,"seq":"3","op":"set","source":"73","motion":"static","parts":[{"part":"3","shape":"sphere","center":[-1,2,3],"rotation":[0,0,0,1],"radius":0.25,"material":"stone","layer":1,"mask":4,"trigger":false},{"part":"4","shape":"capsule","center":[2,1,0],"rotation":[0.5,0.5,0.5,0.5],"radius":0.25,"height":2,"material":"","layer":2,"mask":2,"trigger":true},{"part":"5","shape":"hull","center":[0,0,0],"rotation":[0,0,0,1],"vertices":[[0,0,0],[0,0,1],[0,1,0],[-1,0,0]],"triangles":[[0,2,1],[0,3,2],[0,1,3],[1,2,3]],"material":"","layer":0,"mask":4294967295,"trigger":false}]}
{"t":"colliderSet","v":2,"id":868,"seq":"4","op":"unavailable","reason":"stale"}
{"t":"colliderSet","v":2,"id":868,"seq":"5","op":"set","source":"74","motion":"static","parts":[{"part":"5","shape":"hull","center":[0,0,0],"rotation":[0,0,0,1],"vertices":[[0,0,0],[0,0,1],[0,1,0],[-1,0,0]],"triangles":[[0,2,1],[0,3,2],[0,1,3],[1,2,3]],"material":"","layer":0,"mask":4294967295,"trigger":false}]}
{"t":"colliderSet","v":2,"id":868,"seq":"6","op":"remove"}
)jsonl";

const char kLegacy42[] = R"jsonl({"t":"collider","id":42,"shape":"none","parts":[{"part":"7","shape":"box","center":[-0.5,0.5,0.5],"size":[1,1,1],"rotation":[0,0,0,1],"radius":0,"height":0}]}
)jsonl";

const char kNew42[] = R"jsonl({"t":"colliderSet","v":2,"id":42,"seq":"1","op":"set","source":"5913101056977467139","motion":"static","parts":[{"part":"8","shape":"box","center":[-1,2,3],"rotation":[0,0,-0.70710677,0.70710677],"size":[2,4,6],"material":"","layer":0,"mask":4294967295,"trigger":false}]}
{"t":"colliderSet","v":2,"id":42,"seq":"2","op":"set","source":"5913101056977467139","motion":"static","parts":[{"part":"9","shape":"sphere","center":[0,0,0],"rotation":[0,0,0,1],"radius":0.5,"material":"floor","layer":3,"mask":1,"trigger":true}]}
{"t":"colliderSet","v":2,"id":42,"seq":"3","op":"set","source":"5913101056977467139","motion":"static","parts":[{"part":"10","shape":"capsule","center":[0,0,0],"rotation":[0,0,0,1],"radius":0.25,"height":2,"material":"","layer":0,"mask":4294967295,"trigger":false}]}
{"t":"colliderSet","v":2,"id":42,"seq":"4","op":"set","source":"5913101056977467139","motion":"static","parts":[{"part":"9007199254740993","shape":"hull","center":[0,0,0],"rotation":[0,0,0,1],"vertices":[[0,0,0],[0,0,1],[0,1,0],[-1,0,0]],"triangles":[[0,2,1],[0,3,2],[0,1,3],[1,2,3]],"material":"","layer":0,"mask":4294967295,"trigger":false}]}
{"t":"colliderSet","v":2,"id":42,"seq":"5","op":"remove"}
)jsonl";

std::vector<std::string> lines(const char *stream) {
  std::istringstream input(stream);
  std::vector<std::string> out;
  for (std::string line; std::getline(input, line);) out.push_back(line);
  return out;
}

Json read_json(const std::string &line) {
  JsonParser parser{line.data(), line.data() + line.size()};
  auto value = parser.value();
  CHECK(parser.ok && parser.p == parser.e);
  return value;
}

std::string replace(std::string line, const std::string &from, const std::string &to) {
  auto at = line.find(from);
  CHECK(at != std::string::npos);
  if (at != std::string::npos) line.replace(at, from.size(), to);
  return line;
}

Part box(uint64_t id, Vec3 center, Vec3 size) {
  Part p;
  p.id = id;
  p.center = center;
  p.size = size;
  return p;
}

Part sphere(uint64_t id, Vec3 center, float radius) {
  Part p;
  p.id = id;
  p.shape = Shape::Sphere;
  p.center = center;
  p.radius = radius;
  return p;
}

Part capsule(uint64_t id) {
  Part p = sphere(id, {}, 0.25f);
  p.shape = Shape::Capsule;
  p.height = 2;
  return p;
}

Part tetrahedron(uint64_t id) {
  Part p;
  p.id = id;
  p.shape = Shape::Hull;
  p.hull.vertices = {{0,0,0}, {1,0,0}, {0,1,0}, {0,0,1}};
  p.hull.triangles = {{0,2,1}, {0,1,3}, {0,3,2}, {1,2,3}};
  return p;
}

WireEvent snapshot(uint64_t owner, uint64_t seq, uint64_t source, std::vector<Part> parts) {
  WireEvent e;
  e.owner = owner;
  e.seq = seq;
  e.source = source;
  e.parts = std::move(parts);
  return e;
}

WireEvent retire(uint64_t owner, uint64_t seq, std::string reason = {}) {
  WireEvent e;
  e.owner = owner;
  e.seq = seq;
  e.op = reason.empty() ? WireOp::Remove : WireOp::Unavailable;
  e.reason = std::move(reason);
  return e;
}

WireEvent doorway(uint64_t seq, float jamb_center) {
  // Supply reversed ID order to pin numeric ordering on encode.
  return snapshot(868, seq, seq == 1 ? 71 : 72,
                  {box(2, {-jamb_center, 1, 0}, {0.5f, 2, 0.25f}),
                   box(1, {jamb_center, 1, 0}, {0.5f, 2, 0.25f})});
}

WireEvent mixed_shapes() {
  auto ball = sphere(3, {1, 2, 3}, 0.25f);
  ball.material = "stone";
  ball.layer = 1;
  ball.mask = 4;
  auto cap = capsule(4);
  cap.center = {-2, 1, 0};
  cap.rotation = {0.5f, -0.5f, -0.5f, 0.5f};
  cap.layer = 2;
  cap.mask = 2;
  cap.trigger = true;
  return snapshot(868, 3, 73, {ball, cap, tetrahedron(5)});
}

void check_vec(Vec3 actual, Vec3 expected) {
  CHECK_NEAR(actual.x, expected.x, 1e-6);
  CHECK_NEAR(actual.y, expected.y, 1e-6);
  CHECK_NEAR(actual.z, expected.z, 1e-6);
}

double hull_volume(const Hull &hull) {
  double volume = 0;
  for (const auto &t : hull.triangles)
    volume += dot(hull.vertices[t[0]], cross(hull.vertices[t[1]], hull.vertices[t[2]]));
  return volume / 6;
}

bool hits_jamb(const WireEvent &e, float x) {
  // Probe along Z at y=1 in model space. These fixtures are symmetrical in X.
  for (const Part &p : e.parts)
    if (p.shape == Shape::Box && std::abs(x - p.center.x) <= p.size.x * 0.5f &&
        std::abs(1 - p.center.y) <= p.size.y * 0.5f) return true;
  return false;
}

void exact_record(const WireEvent &input, const std::string &gold, const WireCaps &caps) {
  const auto sent = wire_encode(input, caps);
  CHECK(sent.error.empty());
  CHECK(!sent.unsupported);
  CHECK(sent.line + "\n" == gold + "\n");
  WireEvent decoded;
  std::string error = "previous error";
  const bool accepted = wire_decode(gold, decoded, error);
  CHECK(accepted);
  if (!accepted) return;
  CHECK(error.empty());
  CHECK(decoded.owner == input.owner && decoded.seq == input.seq && decoded.source == input.source);
  CHECK(decoded.op == input.op && decoded.moving == input.moving && decoded.reason == input.reason);
  CHECK(decoded.parts.size() == input.parts.size());
  CHECK(wire_encode(decoded, caps).line == gold);
}

void rejected_line(const std::string &bad) {
  auto untouched = snapshot(91, 12, 97, {box(15, {2, 0, 0}, {1, 1, 1})});
  std::string error;
  CHECK(!wire_decode(bad, untouched, error));
  CHECK(!error.empty());
  CHECK(untouched.owner == 91 && untouched.seq == 12 && untouched.source == 97);
  CHECK(untouched.op == WireOp::Set && untouched.parts.size() == 1);
  if (untouched.parts.size() == 1) CHECK(untouched.parts.front().id == 15);
}

Part bipyramid(int ring) {
  Part p;
  p.id = 1;
  p.shape = Shape::Hull;
  p.hull.vertices = {{0, 0, 1}, {0, 0, -1}};
  for (int i = 0; i < ring; ++i) {
    const double angle = i * 6.283185307179586 / ring;
    p.hull.vertices.push_back({float(std::cos(angle)), float(std::sin(angle)), 0});
    const uint32_t a = uint32_t(i + 2);
    const uint32_t b = uint32_t((i + 1) % ring + 2);
    p.hull.triangles.push_back({0, a, b});
    p.hull.triangles.push_back({1, b, a});
  }
  return p;
}
}  // namespace

void run_ac123_wire_tests() {
  test("Auto Colliders wire negotiates capabilities only from a bounded first line", [] {
    const auto offer = lines(kOffer)[0];
    const auto caps = wire_caps(offer);
    CHECK(caps.version == 2 && !caps.metadata);
    CHECK(caps.hull && caps.trigger && caps.material && caps.filter && caps.mixed && !caps.moving);
    CHECK(caps.parts == 64 && caps.vertices == 64 && caps.triangles == 124);
    const auto padded = offer + std::string(511 - offer.size(), ' ');
    CHECK(wire_caps(padded).version == 2);
    CHECK(wire_caps(padded + " ").version == 0);
    CHECK(wire_caps(replace(offer, "[2]", "[1,2,65535]")).version == 2);
    CHECK(wire_caps(replace(offer, "[2]", "[1,3]")).version == 0);
    const auto clamped = wire_caps(replace(offer, "\"parts\":64,\"vertices\":64,\"triangles\":124",
                                           "\"parts\":99,\"vertices\":96,\"triangles\":200"));
    CHECK(clamped.parts == 99 && clamped.vertices == 64 && clamped.triangles == 124);
    const auto unknown = wire_caps(replace(offer, "\"hull\"", "\"future-hull\""));
    CHECK(unknown.version == 2 && !unknown.hull && unknown.trigger);
    CHECK(wire_caps(replace(offer, "\"native\"", "\"metadata\"")).metadata);
    for (const auto &bad : {std::string{}, std::string(R"({"t":"client","app":"Unity","caps":[]})"),
         offer.substr(0, offer.size() - 1), replace(offer, "[2]", "[\"2\"]"),
         replace(offer, "\"native\"", "\"simulation\""), replace(offer, "\"hull\"", "true"),
         replace(offer, "\"parts\":64", "\"parts\":0"), replace(offer, "\"parts\":64", "\"parts\":true"),
         replace(offer, "\"parts\":64", "\"parts\":64,\"parts\":1"),
         replace(offer, "\"triangles\":124", "\"triangles\":124.5")})
      CHECK(wire_caps(bad).version == 0);
  });

  test("Auto Colliders wire leaves legacy fixtures intact and clears unsupported cc2", [] {
    const auto legacy = lines(kLegacy868);
    const auto hello = read_json(legacy[0]);
    CHECK(hello["protocol"].str == "blendity-livelink/1");
    CHECK(hello["axes"].str == "gltf" && hello["units"].str == "m");
    const auto single = read_json(legacy[1]);
    CHECK(single["id"].num == 868 && single["shape"].str == "sphere");
    CHECK(single["center"][0].num == -1 && single["radius"].num == 0.25);
    const auto jambs = read_json(legacy[2]);
    CHECK(jambs["shape"].str == "none" && jambs["parts"].size() == 2);
    CHECK(jambs["parts"][0]["center"][0].num + jambs["parts"][0]["size"][0].num / 2 == -0.5);
    CHECK(jambs["parts"][1]["center"][0].num - jambs["parts"][1]["size"][0].num / 2 == 0.5);
    const auto legacy42 = lines(kLegacy42)[0];
    const auto manual = read_json(legacy42);
    CHECK(manual["id"].num == 42 && manual["shape"].str == "none");
    CHECK(manual["parts"].size() == 1 && manual["parts"][0]["part"].str == "7");
    CHECK(manual["parts"][0]["center"][0].num == -0.5);
    // The old Live Link writer owns singles and cc1. The cc2 codec can only retire to a legacy client.
    for (const auto &ev : {doorway(1, 0.75f), mixed_shapes()}) {
      const auto sent = wire_encode(ev, {});
      CHECK(sent.unsupported && sent.error == "unsupported");
      CHECK(sent.line == legacy[3]);
    }
    CHECK(wire_encode(retire(868, 6), {}).line == legacy[3]);
    CHECK(wire_encode(retire(868, 4, "stale"), {}).line == legacy[3]);
    for (const auto &line : legacy) rejected_line(line);
    rejected_line(legacy42);
  });

  test("Auto Colliders wire replaces doorway and owner 868 shapes with exact records", [] {
    const auto caps = wire_caps(lines(kOffer)[0]);
    const auto golden = lines(kNew868);
    CHECK(golden[0] == lines(kLegacy868)[0]);
    exact_record(doorway(1, 0.75f), golden[1], caps);
    exact_record(doorway(2, 1), golden[2], caps);
    exact_record(mixed_shapes(), golden[3], caps);
    exact_record(retire(868, 4, "stale"), golden[4], caps);
    exact_record(snapshot(868, 5, 74, {tetrahedron(5)}), golden[5], caps);
    exact_record(retire(868, 6), golden[6], caps);
    WireEvent before, after, shapes;
    std::string error;
    CHECK(wire_decode(golden[1], before, error));
    CHECK(wire_decode(golden[2], after, error));
    CHECK(!hits_jamb(before, 0) && !hits_jamb(after, 0));
    CHECK(hits_jamb(before, 0.625f) && !hits_jamb(after, 0.625f));
    CHECK(wire_decode(golden[3], shapes, error));
    if (shapes.parts.size() != 3) return;
    const auto &ball = shapes.parts[0];
    const auto &cap = shapes.parts[1];
    check_vec(ball.center, {1, 2, 3});
    CHECK(ball.material == "stone" && ball.layer == 1 && ball.mask == 4 && !ball.trigger);
    CHECK(cap.layer == 2 && cap.mask == 2 && cap.trigger);
    check_vec(cap.rotation.rotate({0, 1, 0}), {0, 0, 1});
    const auto rotation = read_json(golden[3])["parts"][1]["rotation"];
    const Quat wire_q{float(rotation[0].num), float(rotation[1].num), float(rotation[2].num), float(rotation[3].num)};
    check_vec(wire_q.rotate({0, 1, 0}), {0, 0, 1});
    CHECK_NEAR(hull_volume(shapes.parts[2].hull), 1.0 / 6, 1e-6);
  });

  test("Auto Colliders wire preserves owner 42 geometry, masks and exact large IDs", [] {
    const auto caps = wire_caps(lines(kOffer)[0]);
    const auto golden = lines(kNew42);
    const uint64_t source = 5913101056977467139ULL;
    auto rotated = box(8, {1, 2, 3}, {2, 4, 6});
    rotated.rotation = {0, 0, 0.70710677f, 0.70710677f};
    auto sensor = sphere(9, {}, 0.5f);
    sensor.material = "floor";
    sensor.layer = 3;
    sensor.mask = 1;
    sensor.trigger = true;
    const uint64_t large = 9007199254740993ULL;
    exact_record(snapshot(42, 1, source, {rotated}), golden[0], caps);
    exact_record(snapshot(42, 2, source, {sensor}), golden[1], caps);
    exact_record(snapshot(42, 3, source, {capsule(10)}), golden[2], caps);
    exact_record(snapshot(42, 4, source, {tetrahedron(large)}), golden[3], caps);
    exact_record(retire(42, 5), golden[4], caps);

    std::string error;
    WireEvent e;
    if (!wire_decode(golden[0], e, error) || e.parts.size() != 1) { CHECK(false); return; }
    const auto &p = e.parts[0];
    const Vec3 half = p.rotation.rotate(p.size * 0.5f);
    const Vec3 extent(std::abs(half.x), std::abs(half.y), std::abs(half.z));
    check_vec(p.center - extent, {-1, 1, 0});
    check_vec(p.center + extent, {3, 3, 6});
    const auto mirror = Mat4::trs({10, 0, 0}, {}, {-2, 3, 4});
    Part transformed;
    CHECK(world_part(mirror, p, transformed));
    check_vec(transformed.center, {8, 6, 12});
    check_vec(transformed.size, {6, 8, 24});
    CHECK(!world_part(mirror, sensor, transformed));
    CHECK(!world_part(mirror, capsule(10), transformed));
    CHECK(world_part(mirror, tetrahedron(large), transformed));
    CHECK_NEAR(hull_volume(transformed.hull), 4, 1e-6);

    if (!wire_decode(golden[2], e, error) || e.parts.size() != 1) { CHECK(false); return; }
    const auto &cap = e.parts[0];
    const auto end = cap.rotation.rotate({0, cap.height * 0.5f - cap.radius, 0});
    check_vec(cap.center + end, {0, 0.75f, 0});
    check_vec(cap.center - end, {0, -0.75f, 0});
    if (!wire_decode(golden[3], e, error) || e.parts.size() != 1) { CHECK(false); return; }
    CHECK(e.parts[0].id == large);
    CHECK_NEAR(hull_volume(e.parts[0].hull), 1.0 / 6, 1e-6);
  });

  test("Auto Colliders wire retires the whole owner when required features cannot be represented", [] {
    const auto offer = lines(kOffer)[0];
    const auto caps = wire_caps(offer);
    const auto input = mixed_shapes();
    const auto unavailable = R"({"t":"colliderSet","v":2,"id":868,"seq":"3","op":"unavailable","reason":"unsupported"})";
    const auto check_refusal = [&](const std::string &offer_line) {
      const auto sent = wire_encode(input, wire_caps(offer_line));
      CHECK(sent.unsupported && sent.error == "unsupported");
      CHECK(sent.line == unavailable);
    };
    for (const char *feature : {"\"hull\"", "\"trigger\"", "\"material\"", "\"filter\"", "\"mixed\""})
      check_refusal(replace(offer, feature, "\"unknown\""));
    check_refusal(replace(offer, "\"parts\":64", "\"parts\":2"));
    check_refusal(replace(offer, "\"vertices\":64", "\"vertices\":3"));
    check_refusal(replace(offer, "\"triangles\":124", "\"triangles\":3"));
    CHECK(wire_encode(input, caps).line == lines(kNew868)[3]);

    const auto metadata = wire_caps(replace(replace(offer, "\"native\"", "\"metadata\""),
                                           "[\"hull\",\"trigger\",\"material\",\"filter\",\"mixed\"]", "[]"));
    CHECK(wire_encode(input, metadata).line == lines(kNew868)[3]);
    auto moving = input;
    moving.moving = true;
    CHECK(wire_encode(moving, caps).line == unavailable);
    auto with_moving = caps;
    with_moving.moving = true;
    CHECK(wire_encode(moving, with_moving).line ==
          replace(lines(kNew868)[3], "\"static\"", "\"moving\""));
    CHECK(wire_encode(moving, metadata).line == wire_encode(moving, with_moving).line);
    moving.parts = {moving.parts[1]};
    CHECK(wire_encode(moving, with_moving).line.empty());
    rejected_line(replace(lines(kNew42)[1], "\"static\"", "\"moving\""));
  });

  test("Auto Colliders wire rejects malformed envelopes and parts without mutating the destination", [] {
    const auto golden = lines(kNew42);
    const auto &base = golden[0];
    const auto &remove = golden[4];
    for (const auto &bad : {std::string{}, base.substr(0, base.size() - 1), base + "{}",
         base + "\n", replace(base, "\"v\":2", "\"v\":3"), replace(base, "\"v\":2", "\"v\":\"2\""),
         replace(base, "\"id\":42", "\"id\":0"), replace(base, "\"id\":42", "\"id\":\"42\""),
         replace(remove, "\"id\":42", "\"id\":9007199254740992"),
         replace(remove, "\"id\":42", "\"id\":9007199254740990.5"),
         replace(remove, "\"id\":42", "\"id\":42,\"id\":43"),
         replace(base, "\"seq\":\"1\"", "\"seq\":\"0\""), replace(base, "\"seq\":\"1\"", "\"seq\":\"01\""),
         replace(base, "\"seq\":\"1\"", "\"seq\":\"18446744073709551616\""),
         replace(base, "\"seq\":\"1\"", "\"seq\":1"), replace(base, "\"op\":\"set\"", "\"op\":\"clear\""),
         replace(base, "\"source\":\"5913101056977467139\"", "\"source\":\"0\""),
         replace(base, "\"motion\":\"static\"", "\"motion\":\"kinematic\""),
         replace(base, "\"part\":\"8\"", "\"part\":\"0\""), replace(base, "\"part\":\"8\"", "\"part\":\"+8\""),
         replace(base, "\"part\":\"8\"", "\"part\":\"18446744073709551616\""),
         replace(base, "\"center\":[-1,2,3]", "\"center\":[NaN,2,3]"),
         replace(base, "\"center\":[-1,2,3]", "\"center\":[1e700,2,3]"),
         replace(base, "\"center\":[-1,2,3]", "\"center\":[1000001,2,3]"),
         replace(base, "\"rotation\":[0,0,-0.70710677,0.70710677]", "\"rotation\":[0,0,0,0]"),
         replace(base, "\"size\":[2,4,6]", "\"size\":[0.001,4,6]"),
         replace(base, "\"size\":[2,4,6]", "\"radius\":1,\"size\":[2,4,6]"),
         replace(base, "\"material\":\"\"", "\"material\":\"\\ud800\\u0041\""),
         replace(base, "\"material\":\"\"", "\"material\":null"),
         replace(base, "\"layer\":0", "\"layer\":32"), replace(base, "\"layer\":0", "\"layer\":true"),
         replace(base, "\"mask\":4294967295", "\"mask\":4294967296"),
         replace(base, "\"trigger\":false", "\"trigger\":0"),
         replace(golden[1], "\"radius\":0.5", "\"radius\":0.0009"),
         replace(golden[2], "\"height\":2", "\"height\":0.5"),
         replace(golden[3], "[0,2,1]", "[0,1,2]"),
         replace(golden[3], "[0,2,1]", "[0,4,1]"),
         replace(golden[3], "[0,2,1]", "[0,2,2]"),
         replace(golden[3], "[0,2,1]", "[0,3,2]"),
         replace(golden[3], "[-1,0,0]", "[0,1,1]"),
         replace(golden[3], ",[-1,0,0]", ""),
         replace(golden[3], ",[1,2,3]", "")})
      rejected_line(bad);
    const auto two_parts = lines(kNew868)[1];
    rejected_line(replace(two_parts, "\"part\":\"2\"", "\"part\":\"1\""));
    rejected_line(replace(two_parts, "\"part\":\"1\"", "\"part\":\"3\""));
    rejected_line(replace(base, base.substr(base.find("\"parts\":")), "\"parts\":[]}"));
    rejected_line(replace(base, "\"material\":\"\"", std::string("\"material\":\"") + char(0xff) + "\""));
    rejected_line(replace(remove, "\"op\":\"remove\"", "\"op\":\"unavailable\""));
    rejected_line(replace(remove, "\"op\":\"remove\"", "\"op\":\"remove\",\"reason\":\"stale\""));
  });

  test("Auto Colliders wire enforces hard bounds, canonical values and multipart limits", [] {
    const auto caps = wire_caps(lines(kOffer)[0]);
    auto e = snapshot(9007199254740991ULL, UINT64_MAX, UINT64_MAX, {});
    CHECK(wire_encode(e, caps).line.empty());
    for (uint64_t id = 64; id > 0; --id) e.parts.push_back(box(id, {}, {1, 1, 1}));
    e.parts.front().id = UINT64_MAX;
    const auto encoded = wire_encode(e, caps);
    WireEvent decoded;
    std::string error;
    CHECK(wire_decode(encoded.line, decoded, error));
    CHECK(decoded.owner == e.owner && decoded.seq == e.seq && decoded.source == e.source);
    CHECK(decoded.parts.size() == 64);
    if (decoded.parts.size() == 64) CHECK(decoded.parts.front().id == 1 && decoded.parts.back().id == UINT64_MAX);
    const auto item_begin = encoded.line.rfind("{");
    if (item_begin != std::string::npos) {
      const auto item_end = encoded.line.find("}", item_begin);
      const auto extra = replace(encoded.line.substr(item_begin, item_end - item_begin + 1),
                                 "\"part\":\"18446744073709551615\"", "\"part\":\"18446744073709551614\"");
      auto expanded = encoded.line;
      expanded.insert(item_begin, extra + ",");
      CHECK(wire_decode(expanded, decoded, error) && decoded.parts.size() == 65);
    }
    e.parts.push_back(box(65, {}, {1, 1, 1}));
    const auto refused = wire_encode(e, caps);
    CHECK(refused.unsupported && wire_decode(refused.line, decoded, error));
    CHECK(decoded.op == WireOp::Unavailable && decoded.parts.empty());
    // A modern peer can receive Exchange-sized sets past both old array limits.
    const auto large = wire_caps(replace(lines(kOffer)[0], "\"parts\":64", "\"parts\":65535"));
    for (uint64_t id = 66; id <= 156; ++id) e.parts.push_back(box(id, {}, {1, 1, 1}));
    auto full = wire_encode(e, large);
    CHECK(!full.unsupported && wire_decode(full.line, decoded, error) && decoded.parts.size() == 156);
    auto small = large;
    small.bytes = int(full.line.size()) - 1;
    auto retired = wire_encode(e, small);
    CHECK(retired.unsupported && wire_decode(retired.line, decoded, error));
    CHECK(decoded.op == WireOp::Unavailable && decoded.parts.empty());
    for (uint64_t id = 157; id <= 3200; ++id) e.parts.push_back(box(id, {}, {1, 1, 1}));
    const auto dense = wire_encode(e, large);
    CHECK(!dense.unsupported && wire_decode(dense.line, decoded, error) && decoded.parts.size() == 3200);
    e.parts = {box(1, {}, {1, 1, 1}), box(1, {}, {2, 2, 2})};
    CHECK(wire_encode(e, caps).line.empty());

    e = snapshot(42, 1, 1, {bipyramid(62)});
    const auto max_hull = wire_encode(e, caps);
    CHECK(wire_decode(max_hull.line, decoded, error));
    if (decoded.parts.size() == 1) {
      CHECK(decoded.parts[0].hull.vertices.size() == 64);
      CHECK(decoded.parts[0].hull.triangles.size() == 124);
    }
    auto one_less = caps;
    one_less.triangles = 123;
    CHECK(wire_encode(e, one_less).unsupported);
    e.parts[0].hull.triangles.push_back({0, 2, 3});
    CHECK(wire_encode(e, caps).line.empty());
    e.parts[0] = bipyramid(63);
    CHECK(wire_encode(e, caps).line.empty());

    auto canonical = box(1, {-0.0f, -0.0f, 0}, {1, 1, 1});
    canonical.rotation = {0, 1, 0, 0};
    canonical.mask = 0;
    e.parts = {canonical};
    const auto half_turn = wire_encode(e, caps);
    CHECK(half_turn.line.find("\"rotation\":[0,1,0,0]") != std::string::npos);
    CHECK(half_turn.line.find("\"center\":[0,0,0]") != std::string::npos);
    CHECK(wire_decode(half_turn.line, decoded, error));
    if (decoded.parts.size() == 1) {
      CHECK(decoded.parts[0].mask == 0);
      check_vec(decoded.parts[0].rotation.rotate({1, 0, 0}), {-1, 0, 0});
    }
    e.parts[0].center.x = kNaN;
    CHECK(wire_encode(e, caps).line.empty());
    e.parts[0] = canonical;
    e.source = 0;
    CHECK(wire_encode(e, caps).line.empty());
    e.source = 1;
    e.owner = 9007199254740992ULL;
    CHECK(wire_encode(e, caps).line.empty());
    e.owner = 42;
    e.seq = 0;
    CHECK(wire_encode(e, caps).line.empty());

    const auto remove = lines(kNew42)[4];
    const auto max_line = remove + std::string(1024 * 1024 - remove.size(), ' ');
    CHECK(wire_decode(max_line, decoded, error));
    rejected_line(max_line + " ");
  });

  test("Auto Colliders wire counts escaped UTF-8 bytes before sending an owner", [] {
    const auto offer = lines(kOffer)[0];
    const auto offer_bytes = [&](const std::string &limit) {
      return replace(offer, "\"triangles\":124", "\"triangles\":124,\"bytes\":" + limit);
    };
    CHECK(wire_caps(offer).bytes == 1048576);
    CHECK(wire_caps(offer_bytes("256")).version == 2 && wire_caps(offer_bytes("256")).bytes == 256);
    CHECK(wire_caps(offer_bytes("4294967295")).bytes == 1048576);
    for (const char *invalid : {"255", "256.5", "\"256\"", "null", "4294967296"})
      CHECK(wire_caps(offer_bytes(invalid)).version == 0);

    auto sensor = sphere(9, {}, 0.5f);
    sensor.material = std::string(24, '"') + "\\\n" + "\xc3\xa9";
    sensor.layer = 3;
    sensor.mask = 1;
    sensor.trigger = true;
    const auto input = snapshot(42, 2, 5913101056977467139ULL, {sensor});
    std::string escaped;
    for (int i = 0; i < 24; ++i) escaped += "\\\"";
    escaped += R"(\\\n)";
    escaped += "\xc3\xa9";
    const auto expected = replace(lines(kNew42)[1], "\"floor\"", "\"" + escaped + "\"");
    const auto limit = expected.size();
    CHECK(limit > 256);
    const auto exact_fit = wire_caps(offer_bytes(std::to_string(limit)));
    CHECK(exact_fit.version == 2 && size_t(exact_fit.bytes) == limit);
    exact_record(input, expected, exact_fit);

    const auto short_cap = wire_caps(offer_bytes(std::to_string(limit - 1)));
    const auto retired = wire_encode(input, short_cap);
    CHECK(short_cap.version == 2 && size_t(short_cap.bytes) == limit - 1);
    CHECK(retired.unsupported && retired.error == "unsupported");
    auto oversized = input;
    oversized.parts[0].material.assign(1024 * 1024 + 1, 'a');
    const auto full = wire_encode(oversized, wire_caps(offer));
    CHECK(full.unsupported && full.line == retired.line);
    CHECK(wire_encode(oversized, {}).line == R"({"t":"collider","id":42,"shape":"none"})");
    oversized.parts[0].material.resize(600000);
    oversized.parts.push_back(oversized.parts.front());
    oversized.parts.back().id = 10;
    CHECK(wire_encode(oversized, wire_caps(offer)).line == retired.line);
    CHECK(retired.line == R"({"t":"colliderSet","v":2,"id":42,"seq":"2","op":"unavailable","reason":"unsupported"})");
  });

  test("Auto Colliders wire preserves adjacent coordinates and maximum IDs in exact bytes", [] {
    const auto caps = wire_caps(lines(kOffer)[0]);
    const Vec3 center{0x1.47ae1cp-7f, std::nextafter(1.0f, 2.0f),
                      std::nextafter(std::nextafter(1.0f, 2.0f), 2.0f)};
    auto part = box(UINT64_MAX, center, {1, 1, 1});
    part.rotation.x = -0.0f;
    const auto input = snapshot(9007199254740991ULL, UINT64_MAX, UINT64_MAX, {part});
    // The reflected X coordinate needs nine significant digits. Y and Z are adjacent floats.
    const std::string golden =
        R"({"t":"colliderSet","v":2,"id":9007199254740991,"seq":"18446744073709551615","op":"set",)"
        R"("source":"18446744073709551615","motion":"static","parts":[{"part":"18446744073709551615",)"
        R"("shape":"box","center":[-0.0100000035,1.0000001,1.0000002],"rotation":[0,0,0,1],"size":[1,1,1],)"
        R"("material":"","layer":0,"mask":4294967295,"trigger":false}]})";
    const auto first = wire_encode(input, caps);
    CHECK(first.error.empty() && !first.unsupported);
    CHECK(first.line == golden);
    WireEvent decoded;
    std::string error;
    const bool accepted = wire_decode(first.line, decoded, error);
    CHECK(accepted && error.empty() && decoded.parts.size() == 1);
    if (!accepted || decoded.parts.size() != 1) return;
    CHECK(decoded.owner == input.owner && decoded.seq == UINT64_MAX && decoded.source == UINT64_MAX);
    const auto &replayed = decoded.parts[0];
    CHECK(replayed.id == UINT64_MAX);
    CHECK(replayed.center.x == center.x && replayed.center.y == center.y && replayed.center.z == center.z);
    const auto second = wire_encode(decoded, caps);
    CHECK(second.error.empty() && !second.unsupported && second.line == golden);

    // At this power of two the nearest eight-digit decimal is just below
    // the rounding interval, but the next one up still decodes exactly.
    part.center.x = 0x1p-96f;
    const auto asymmetric = snapshot(input.owner, input.seq, input.source, {part});
    const auto expected = replace(golden, "-0.0100000035", "-1.2621775e-29");
    exact_record(asymmetric, expected, caps);
    WireEvent tiny;
    CHECK(wire_decode(expected, tiny, error));
    CHECK(tiny.parts.size() == 1 && tiny.parts[0].center.x == part.center.x);
  });

  test("Auto Colliders wire preserves asymmetric rotations across a byte round trip", [] {
    const auto caps = wire_caps(lines(kOffer)[0]);
    const double norm = std::sqrt(55.0);
    auto rotated = box(8, {}, {2, 4, 6});
    rotated.rotation = {float(1 / norm), float(2 / norm), float(1 / norm), float(7 / norm)};
    const auto first = wire_encode(snapshot(42, 1, 9, {rotated}), caps);
    CHECK(!first.line.empty() && first.error.empty());
    WireEvent decoded;
    std::string error;
    const bool accepted = wire_decode(first.line, decoded, error);
    CHECK(accepted && error.empty() && decoded.parts.size() == 1);
    if (!accepted || decoded.parts.size() != 1) return;
    check_vec(decoded.parts[0].rotation.rotate({1, 0, 0}), rotated.rotation.rotate({1, 0, 0}));
    const auto second = wire_encode(decoded, caps);
    CHECK(second.error.empty() && second.line == first.line);
  });
}
