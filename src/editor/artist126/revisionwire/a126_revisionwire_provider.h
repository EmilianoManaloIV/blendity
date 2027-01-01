// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../identity/a126_identity_revision.h"
#include "../transport/a126_transport_queue.h"
#include <tuple>

namespace bl::artist126::revisionwire {

struct Context {
  std::string storage, root, file, scene;
  uint64_t generation = 0;
  bool operator==(const Context &other) const;
};

struct Root {
  uint64_t revision;
  bool restore;
};
using Roots = std::map<std::tuple<std::string, std::string, uint64_t>, Root>;

// Editor thread only. A new session claims the registry by advancing its durable
// ceiling. Unused numbers are intentionally lost on close, Undo or reconnect.
class Provider {
 public:
  Provider() = default;
  Provider(const Provider &) = delete;
  Provider &operator=(const Provider &) = delete;
  Provider &operator=(Provider &&) = default;
  bool open(const Context &context);
  // Resolve only an existing registry without claiming its revision ceiling.
  static std::optional<identity::Scope> inspect(const Context &context);
  const identity::Scope &scope() const { return scope_; }
  bool current() const;
  std::string history_scope(const std::string &root, const std::string &file,
                            const std::string &scene, uint64_t generation) const;
  bool record(const std::vector<uint64_t> &owners, bool restore);
  std::map<uint64_t, Root> roots() const;
  std::optional<uint64_t> reserve(const identity::Target &target);

 private:
  Context context_;
  identity::Scope scope_;
  std::string directory_, snapshot_, branch_;
  std::map<std::string, std::string> branches_;
  uint64_t issued_ = 0, ceiling_ = 0;
  Roots roots_;
  bool load(const Context &context, bool inspect_only);
  bool extend();
};

// Only another exact release supersedes a pending final. A final also
// retires older standalone previews. The editor owns these tickets.
struct Outstanding {
  uint64_t preview = 0, final = 0;
  void issue(uint64_t n, bool transient) {
    preview = n;
    if (!transient) final = n;
  }
  bool current(uint64_t n, bool transient) const {
    return n && (transient ? preview : final) == n;
  }
};

// Map aliases are local to a connection. More than one owner or channel
// makes a legacy shared texture key unsuitable for a scoped operation.
struct Alias {
  uint64_t owner = 0;
  std::string material, channel;
  bool operator==(const Alias &other) const;
  identity::Target target(const identity::Scope &scope, transport::Key key) const;
};

}  // namespace bl::artist126::revisionwire
