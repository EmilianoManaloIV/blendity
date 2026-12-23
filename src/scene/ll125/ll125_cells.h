// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../vg124/profiles.h"
#include <cstddef>
#include <tuple>

namespace bl::ll125::cells {

using Id = std::uint64_t;
enum class Kind : unsigned { Room, Collection, Cell };
enum class Resource : unsigned { Object, Asset, Sensor, Group, Profile };
enum class State { Unloaded, Loading, Loaded, Unloading };

template<class T> struct Key {
  T kind;
  Id id;
  bool operator<(const Key &other) const {
    return std::tie(kind, id) < std::tie(other.kind, other.id);
  }
};
using Scope = Key<Kind>;
using Ref = Key<Resource>;

// One serialized owner per project and connection. Only commit changes residency.
class Registry {
 public:
  bool load(Scope scope, Id revision, const std::vector<Ref> &refs);
  bool unload(Scope scope, Id revision);
  bool commit(Scope scope, Id revision);
  bool cancel(Scope scope, Id revision);
  State state(Scope scope) const;
  std::size_t references(Ref ref) const;

 private:
  struct Entry {
    Id revision = 0;
    State state = State::Unloaded;
    bool resident = false;
    std::vector<Ref> current, pending;
  };
  Entry *transaction(Scope scope, Id revision);
  std::map<Scope, Entry> entries_;
  std::map<Ref, std::size_t> counts_;
};

struct LocalBinding {
  Id group = 0;
  vg124::Profile approved;
  bool enabled = false;
};

// Caller verifies VG1 membership, installed geometry and adapter support first.
bool eligible(Id group, const vg124::Profile &effect, const std::vector<LocalBinding> &local);

} // namespace bl::ll125::cells
