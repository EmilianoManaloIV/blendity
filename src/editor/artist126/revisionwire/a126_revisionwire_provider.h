// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../identity/a126_identity_revision.h"
#include "../transport/a126_transport_queue.h"

namespace bl::artist126::revisionwire {

struct Context {
  std::string storage, root, file, scene;
  uint64_t generation = 0;
  bool operator==(const Context &other) const;
};

// Editor thread only. A new session claims the registry by advancing its durable
// ceiling. Unused numbers are intentionally lost on close, Undo or reconnect.
class Provider {
 public:
  Provider() = default;
  Provider(const Provider &) = delete;
  Provider &operator=(const Provider &) = delete;
  Provider &operator=(Provider &&) = default;
  bool open(const Context &context);
  const identity::Scope &scope() const { return scope_; }
  bool current() const;
  std::optional<uint64_t> reserve(const identity::Target &target);

 private:
  Context context_;
  identity::Scope scope_;
  std::string directory_, snapshot_, branch_;
  std::map<std::string, std::string> branches_;
  uint64_t issued_ = 0, ceiling_ = 0;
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
