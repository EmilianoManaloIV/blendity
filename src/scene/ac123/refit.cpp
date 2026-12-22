// SPDX-License-Identifier: GPL-2.0-or-later
#include "refit.h"

#include <algorithm>
#include <set>

namespace bl::ac123 {
namespace {
using Faces = std::vector<uint64_t>;
using Ids = std::set<uint64_t>;

bool protected_part(const Part &p) {
  return p.locked || p.manual || p.trigger || !p.material.empty() || p.layer || p.mask;
}

bool intersects(const Faces &a, const Faces &b) {
  auto i = a.begin(), j = b.begin();
  while (i != a.end() && j != b.end()) {
    if (*i == *j) return true;
    if (*i < *j) ++i;
    else ++j;
  }
  return false;
}

struct Region {
  const Part *part;
  Faces faces;
  std::vector<const Region *> matches;
};
}  // namespace

RefitResult refit(const FitInput &input, const PartFaces &previous,
                  const Compound &generated, const PartFaces &current) {
  auto fail = [&](Status status, const char *code, uint64_t part = 0, uint64_t face = 0) {
    RefitResult failure;
    failure.status = status;
    auto &d = failure.diagnostic;
    d.stage = "refit";
    d.code = code;
    d.owner = input.token.owner;
    d.part = part;
    d.feature = face;
    d.repair = "Check source faces, selection, exclusions and protected parts before refitting.";
    return failure;
  };
  const Compound *old = input.previous ? &*input.previous : nullptr;
  if (!input.token.owner || generated.owner != input.token.owner ||
      generated.source != input.token.source || !generated.source ||
      (old && (old->owner != generated.owner || !valid_compound(*old))) ||
      (!old && !previous.empty()) || generated.parts.size() > kMaxParts ||
      (!generated.parts.empty() && !valid_compound(generated)))
    return fail(Status::Invalid, "invalid_compound");

  Ids live(input.face_ids.begin(), input.face_ids.end());
  Ids selected(input.selected_faces.begin(), input.selected_faces.end());
  Ids excluded(input.excluded_faces.begin(), input.excluded_faces.end());
  if (live.count(0) || live.size() != input.face_ids.size() ||
      selected.size() != input.selected_faces.size() || excluded.size() != input.excluded_faces.size())
    return fail(Status::Invalid, "invalid_faces");
  for (auto face : selected)
    if (!live.count(face)) return fail(Status::Unresolved, "missing_selection", 0, face);
  for (auto face : excluded)
    if (!live.count(face)) return fail(Status::Unresolved, "missing_exclusion", 0, face);

  RefitResult result;
  auto &out = result.compound;
  out = generated;
  out.parts.clear();
  out.high_water = std::max(input.allocation_floor, old ? old->high_water : uint64_t{0});
  auto append = [&](const Part &part, const Faces &faces) {
    out.parts.push_back(part);
    result.faces.emplace(part.id, faces);
  };

  std::vector<Region> before, after;
  for (bool prior : {true, false}) {
    if (prior && !old) continue;
    const auto &parts = prior ? old->parts : generated.parts;
    const auto &map = prior ? previous : current;
    if (map.size() != parts.size()) return fail(Status::Unresolved, "missing_provenance");
    for (const Part &p : parts) {
      auto it = map.find(p.id);
      if (it == map.end() || it->second.empty())
        return fail(Status::Unresolved, "missing_provenance", p.id);
      Faces faces = it->second;
      std::sort(faces.begin(), faces.end());
      if (!faces.front() || std::adjacent_find(faces.begin(), faces.end()) != faces.end())
        return fail(Status::Invalid, "invalid_provenance", p.id);

      // Outside a selection, preserve the original part as a unit. Never
      // silently resize a collider that also covers untouched faces.
      size_t outside = 0, omitted = 0;
      for (auto face : faces) {
        if (!live.count(face)) {
          if (!prior || protected_part(p) || !selected.empty())
            return fail(Status::Unresolved, "lost_face", p.id, face);
        } else if (!selected.empty() && !selected.count(face)) ++outside;
        else if (excluded.count(face)) ++omitted;
      }
      if (outside == faces.size()) {
        if (prior) append(p, faces);
        continue;
      }
      if (outside || (!prior && omitted && omitted != faces.size()))
        return fail(Status::Unresolved, "crosses_boundary", p.id);
      if (omitted) {
        if (prior && protected_part(p))
          return fail(Status::Unresolved, "excluded_edit", p.id);
        if (omitted == faces.size()) continue;
        // A regenerated automatic part may cover just the surviving faces.
        faces.erase(std::remove_if(faces.begin(), faces.end(),
                                   [&](uint64_t id) { return excluded.count(id) != 0; }),
                    faces.end());
      }
      (prior ? before : after).push_back({&p, std::move(faces), {}});
    }
  }

  // Order by provenance before linking, so temporary IDs and candidate
  // enumeration cannot affect allocation. No vector moves after linking.
  std::sort(after.begin(), after.end(), [](const Region &a, const Region &b) {
    return a.faces < b.faces;
  });
  for (size_t i = 1; i < after.size(); ++i)
    if (after[i].faces == after[i - 1].faces)
      return fail(Status::Unresolved, "duplicate_region", after[i].part->id);
  for (auto &a : before)
    for (auto &b : after)
      if (intersects(a.faces, b.faces)) {
        a.matches.push_back(&b);
        b.matches.push_back(&a);
      }
  for (const auto &a : before)
    if (protected_part(*a.part) &&
        (a.matches.size() != 1 || a.matches.front()->matches.size() != 1))
      return fail(Status::Unresolved, "orphaned_edit", a.part->id);

  for (const auto &b : after) {
    Part p = *b.part;
    if (b.matches.size() == 1 && b.matches.front()->matches.size() == 1) {
      const auto &original = *b.matches.front()->part;
      if (original.manual || original.locked) p = original;
      else {
        p.id = original.id;
        p.trigger = original.trigger;
        p.material = original.material;
        p.layer = original.layer;
        p.mask = original.mask;
      }
    } else {
      auto id = allocate_id(out.high_water);
      if (!id) return fail(Status::Unresolved, "id_exhausted");
      p.id = *id;
    }
    append(p, b.faces);
  }
  std::sort(out.parts.begin(), out.parts.end(), [](const Part &a, const Part &b) {
    return a.id < b.id;
  });
  if (out.limit < 1 || out.parts.size() > static_cast<size_t>(out.limit))
    return fail(Status::BudgetExceeded, "part_limit");
  if (!valid_compound(out)) return fail(Status::Invalid, "invalid_result");
  result.status = Status::Ready;
  return result;
}
}  // namespace bl::ac123
