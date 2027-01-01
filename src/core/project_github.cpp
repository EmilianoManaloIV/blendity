// SPDX-License-Identifier: GPL-2.0-or-later
#include "project_github.h"

#include "command_capture.h"
#include "core.h"
#include "json.h"
#include "project_git_status.h"

#include <algorithm>
#include <cctype>

namespace bl::project_github {
namespace {

bool ascii_alnum(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

bool login_name(const std::string &s) {
  if (s.empty() || s.size() > 100 || !ascii_alnum(s.front()) || !ascii_alnum(s.back())) return false;
  return std::all_of(s.begin(), s.end(), [](char c) { return ascii_alnum(c) || c == '-' || c == '_'; });
}

bool same_ascii_text(const std::string &a, const std::string &b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
    return std::tolower(x) == std::tolower(y);
  });
}

std::string single_line(std::string value) {
  if (!value.empty() && value.back() == '\n') value.pop_back();
  if (!value.empty() && value.back() == '\r') value.pop_back();
  return value;
}

Result fail(State state, const char *message) {
  Result result;
  result.state = state;
  result.message = message;
  return result;
}

bool good(const Output &o) { return o.code == 0 && !o.truncated; }

std::optional<Json> parsed(const Output &o) {
  if (!good(o) || o.out.empty()) return {};
  JsonParser parser{o.out.data(), o.out.data() + o.out.size()};
  auto value = parser.value();
  parser.ws();
  if (!parser.ok || parser.p != parser.e) return {};
  return value;
}

Commands installed_commands() {
  return {[](const std::string &name) { return sys::find_executable(name); },
          [](const std::vector<std::string> &argv, const Env &env, const std::atomic<bool> *cancel) {
            const bool login = argv.size() >= 3 && argv[1] == "auth" && argv[2] == "login";
            auto captured = sys::run_captured(argv, env, cancel, login ? 900 : 120);
            int code = captured.exit_code;
            if (code != 0 && captured.stderr_bytes.find("HTTP 403") != std::string::npos) code = 403;
            if (code != 0 && captured.stderr_bytes.find("HTTP 401") != std::string::npos) code = 401;
            const auto &errors = captured.stderr_bytes;
            const bool offline = code == 1 && (errors.find("error connecting to") != errors.npos ||
                errors.find("dial tcp") != errors.npos || errors.find("network is unreachable") != errors.npos ||
                errors.find("i/o timeout") != errors.npos);
            return Output{code, std::move(captured.stdout_bytes), captured.truncated, offline};
          }, fs::open_external};
}

struct Session {
  const Commands &commands;
  const std::atomic<bool> *cancel;
  std::string gh_path, git_path;

  Output invoke(std::vector<std::string> argv, Env env = {}) {
    if (cancel && cancel->load()) return {-1, {}};
    configure_cli_environment(env);
    return commands.run(argv, env, cancel);
  }

  Output gh(std::vector<std::string> args) {
    args.insert(args.begin(), gh_path);
    return invoke(std::move(args));
  }
};

Env github_git_env(const std::filesystem::path &project, bool network) {
  Env env;
  // Do not inherit the invoking checkout, command-scope config, alternate transport, or trace sinks.
  for (const char *key : {
           "GIT_CONFIG", "GIT_CONFIG_PARAMETERS", "GIT_DIR", "GIT_COMMON_DIR", "GIT_WORK_TREE",
           "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES",
           "GIT_NAMESPACE", "GIT_SHALLOW_FILE", "GIT_REPLACE_REF_BASE", "GIT_GRAFT_FILE",
           "GIT_REPLACEMENT_REF_BASE", "GIT_REFERENCE_BACKEND", "GIT_EXEC_PATH", "GIT_TEMPLATE_DIR",
           "GIT_ATTR_SOURCE", "GIT_ASKPASS", "SSH_ASKPASS", "GIT_SSL_NO_VERIFY",
           "GIT_SSL_CAINFO", "GIT_SSL_CAPATH", "GIT_SSL_CERT", "GIT_SSL_KEY", "GIT_CONFIG_SYSTEM",
           "GIT_TRACE", "GIT_TRACE_SETUP", "GIT_TRACE_PACKET", "GIT_TRACE_PACK_ACCESS",
           "GIT_TRACE_PACKFILE", "GIT_TRACE_PERFORMANCE", "GIT_TRACE_CURL", "GIT_CURL_VERBOSE",
           "GIT_TRACE2", "GIT_TRACE2_EVENT", "GIT_TRACE2_PERF", "GIT_TRACE_REFS", "SSLKEYLOGFILE"}) {
    env[key] = std::nullopt;
  }
  env["GIT_CONFIG_NOSYSTEM"] = "1";
  env["GIT_CONFIG_GLOBAL"] = "/dev/null";
  env["GIT_CONFIG_COUNT"] = "0";
  env["GIT_ALLOW_PROTOCOL"] = network ? "https" : "";
  env["GIT_TERMINAL_PROMPT"] = "0";
  env["GIT_ATTR_NOSYSTEM"] = "1";
  env["GIT_NO_REPLACE_OBJECTS"] = "1";
  env["GIT_NO_LAZY_FETCH"] = "1";
  env["GIT_OPTIONAL_LOCKS"] = "0";
  env["GIT_CEILING_DIRECTORIES"] = project.parent_path().u8string();
  return env;
}

Output local_git(Session &s, const std::filesystem::path &project, std::vector<std::string> args, bool network = false) {
  std::vector<std::string> argv{s.git_path, "-C", project.u8string(), "--no-pager",
                                "-c", "core.hooksPath=/dev/null", "-c", "core.fsmonitor=false",
                                "-c", "core.attributesFile=/dev/null"};
  argv.insert(argv.end(), args.begin(), args.end());
  return s.invoke(std::move(argv), github_git_env(project, network));
}

// Git parses a helper as shell syntax, even when the Git process itself receives argv.
std::string github_credential_helper(const std::string &installed_gh) {
  std::string command = "credential.https://github.com.helper=!'";
  for (char c : std::filesystem::u8path(installed_gh).generic_u8string()) {
    if (c == '\'') command += "'\\''";
    else command += c;
  }
  return command + "' auth git-credential";
}

bool safe_clone_component(std::string name) {
  if (name.empty() || name == "." || name == ".." || name.find('\0') != std::string::npos) return false;
  for (char &c : name) if (c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
  if (name == ".git") return false;
#ifdef _WIN32
  if (name.find_first_of("<>:\"|?*") != std::string::npos || name.back() == '.' || name.back() == ' ')
    return false;
  const auto stem = name.substr(0, name.find('.'));
  if (stem == "con" || stem == "nul" || stem == "aux" || stem == "prn") return false;
  if (stem.size() == 4 && (stem.compare(0, 3, "com") == 0 || stem.compare(0, 3, "lpt") == 0) &&
      stem[3] >= '0' && stem[3] <= '9') return false;
#endif
  return true;
}

std::optional<std::filesystem::path> clone_destination(std::filesystem::path path) {
  namespace fs = std::filesystem;
  if (!path.is_absolute()) return std::nullopt;
  if (!path.has_filename()) path = path.parent_path();
  if (path == path.root_path()) return std::nullopt;
#ifdef _WIN32
  if (path.root_name().u8string().size() != 2 || path.parent_path().u8string().find(';') != std::string::npos)
    return std::nullopt;
#else
  if (path.parent_path().u8string().find(':') != std::string::npos) return std::nullopt;
#endif
  for (const auto &part : path.relative_path())
    if (!safe_clone_component(part.u8string())) return std::nullopt;
  std::error_code ec;
  const auto parent = fs::canonical(path.parent_path(), ec);
  if (ec || parent != path.parent_path() || !fs::is_directory(parent, ec) || ec) return std::nullopt;
  // Avoid writing into repository administration, including bare repositories and path aliases.
  for (auto dir = parent; dir != dir.root_path(); dir = dir.parent_path()) {
    if (fs::exists(dir / "HEAD", ec) && fs::exists(dir / "objects", ec) && fs::exists(dir / "refs", ec))
      return std::nullopt;
    if (ec) return std::nullopt;
  }
  auto info = fs::symlink_status(path, ec);
  if (info.type() == fs::file_type::not_found) {
    ec.clear();
    if (!fs::create_directory(path, ec) || ec) return std::nullopt;
  } else if (ec || !fs::is_directory(info)) {
    return std::nullopt;
  }
  if (fs::canonical(path, ec) != path || ec || !fs::is_empty(path, ec) || ec) return std::nullopt;
  return path;
}

Result clone_project(Session &s, const Request &q, const Repo &r) {
  const auto destination = clone_destination(q.project);
  if (!destination) return fail(State::Invalid, "Choose a new or empty project folder under an existing directory.");
  std::vector<std::string> args{"-c", "credential.helper=", "-c", github_credential_helper(s.gh_path),
                                "-c", "http.followRedirects=false", "-c", "http.proxy=",
                                "-c", "http.sslVerify=true",
                                "-c", "core.protectNTFS=true", "-c", "core.protectHFS=true",
                                "-c", "fetch.fsckObjects=true"};
#ifdef _WIN32
  args.insert(args.end(), {"-c", "http.sslBackend=schannel"});
#endif
  args.insert(args.end(), {"clone", "--config", "core.symlinks=false", "--no-local", "--no-recurse-submodules", "--template=", "--", r.url(), "."});
  if (!good(local_git(s, *destination, std::move(args), true)))
    return fail(State::Failed, "Clone did not finish. Check repository access and inspect the destination before retrying.");
  Result result;
  result.state = State::Ok;
  result.repo_url = r.url();
  result.message = "Cloned the repository.";
  return result;
}

// gh pr list/view return GraphQL fields. Keep remote prose as data and construct
// the only actionable URL from the validated repository and integer PR number.
const std::string pull_fields = "number,title,baseRefName,headRefName,isDraft,url";
const std::string detail_fields = pull_fields + ",body,commits,files,statusCheckRollup";

std::string pull_repository_id(Session &s, const Repo &r) {
  const auto slug = r.owner + "/" + r.name;
  auto row = parsed(s.gh({"api", "--hostname", "github.com", "repos/" + slug}));
  if (!row || !same_ascii_text((*row)["full_name"].str, slug)) return {};
  const auto &id = (*row)["node_id"].str;
  if (id.size() > 256 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/+=") != std::string::npos)
    return {};
  return id;
}

int pull_integer(const Json &v) {
  if (v.type != Json::Num || !(v.num >= 0 && v.num <= 2147483647)) return -1;
  const int n = static_cast<int>(v.num);
  return n == v.num ? n : -1;
}

bool read_details(const Json &row, Pull &p) {
  const bool has_checks = std::any_of(row.obj.begin(), row.obj.end(), [](const auto &field) {
    return field.first == "statusCheckRollup";
  });
  const auto &checks = row["statusCheckRollup"];
  if (!has_checks || (checks.type != Json::Arr && checks.type != Json::Null)) return false;
  if (row["body"].type != Json::Str || row["commits"].type != Json::Arr || row["files"].type != Json::Arr)
    return false;
  p.body = row["body"].str;
  for (const auto &c : row["commits"].arr) {
    if (c["oid"].type != Json::Str || c["messageHeadline"].type != Json::Str) return false;
    p.commits.push_back({c["oid"].str, c["messageHeadline"].str});
  }
  for (const auto &f : row["files"].arr) {
    const int add = pull_integer(f["additions"]), del = pull_integer(f["deletions"]);
    if (f["path"].type != Json::Str || add < 0 || del < 0) return false;
    p.files.push_back({f["path"].str, add, del});
  }
  for (const auto &c : checks.arr) {
    if (c["__typename"].str == "CheckRun") {
      const auto &state = c["conclusion"].str.empty() ? c["status"].str : c["conclusion"].str;
      if (c["name"].str.empty() || state.empty()) return false;
      p.checks.push_back({c["name"].str, state});
    } else if (c["__typename"].str == "StatusContext") {
      if (c["context"].str.empty() || c["state"].str.empty()) return false;
      p.checks.push_back({c["context"].str, c["state"].str});
    } else return false;
  }
  return true;
}

std::optional<Pull> read_pull(const Json &row, const Repo &r, bool details) {
  Pull p;
  p.number = pull_integer(row["number"]);
  if (p.number <= 0 || row["title"].type != Json::Str || row["isDraft"].type != Json::Bool ||
      row["baseRefName"].str.empty() || row["headRefName"].str.empty()) return {};
  p.title = row["title"].str;
  p.base = row["baseRefName"].str;
  p.head = row["headRefName"].str;
  p.draft = row["isDraft"].b;
  p.url = r.url() + "/pull/" + std::to_string(p.number);
  if (!same_ascii_text(row["url"].str, p.url)) return {};
  if (details && !read_details(row, p)) return {};
  return p;
}

Result list_pulls(Session &s, const Repo &r, const Request *match, const std::string &repository_id) {
  std::vector<std::string> args{"pr", "list", "--repo", "github.com/" + r.owner + "/" + r.name,
                                "--state", "open", "--limit", "100", "--json",
                                match ? pull_fields + ",isCrossRepository,headRepository" : pull_fields};
  if (match) args.insert(args.end(), {"--base", match->base, "--head", match->branch});
  const auto rows = parsed(s.gh(args));
  if (!rows || rows->type != Json::Arr) return fail(State::Failed, "Cannot read open pull requests.");
  Result result;
  result.state = State::Ok;
  for (const auto &row : rows->arr) {
    auto p = read_pull(row, r, false);
    if (!p || (match && row["isCrossRepository"].type != Json::Bool))
      return fail(State::Failed, "Incomplete pull request list.");
    if (match && (row["isCrossRepository"].b || p->base != match->base || p->head != match->branch))
      continue;
    if (match && row["headRepository"]["id"].str != repository_id)
      return fail(State::VerifyRemote, "The pull request repository changed. Confirm the repository on GitHub.");
    result.pulls.push_back(std::move(*p));
  }
  if (match && rows->size() >= 100 && result.pulls.empty())
    return fail(State::VerifyRemote, "Too many matching branches. Check the repository on GitHub.");
  if (!match && rows->size() >= 100) result.message = "Showing the first 100 open pull requests.";
  return result;
}

bool draft_ref(const std::string &ref) {
  // Conservative subset fits both Git ref components and the REST endpoint.
  if (ref.empty() || ref.size() > 255 || ref == "HEAD" || ref.front() == '-' ||
      ref.back() == '.' || ref.find("..") != std::string::npos) return false;
  if (ref.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._/-") !=
      std::string::npos) return false;
  size_t start = 0;
  while (start <= ref.size()) {
    const auto slash = ref.find('/', start);
    const auto part = ref.substr(start, slash - start);
    if (part.empty() || part.front() == '.' ||
        (part.size() >= 5 && part.compare(part.size() - 5, 5, ".lock") == 0)) return false;
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  return true;
}

bool exact_root(Session &s, const std::filesystem::path &root) {
  if (!root.is_absolute()) return false;
  auto top = local_git(s, root, {"rev-parse", "--show-toplevel"});
  return good(top) && project_git::same_root(root, std::filesystem::u8path(single_line(top.out)));
}

bool confirmed_account(Session &s, const Request &q) {
  auto account = s.gh({"api", "--hostname", "github.com", "user", "--jq", ".login"});
  return good(account) && same_ascii_text(single_line(account.out), q.account);
}

Result draft_pull(Session &s, const Request &q, const Repo &r, const std::string &repository_id) {
  if (!q.confirmed || !draft_ref(q.branch) || !draft_ref(q.base) || q.branch == q.base ||
      q.title.find_first_not_of(" \t\r\n") == std::string::npos || q.title.size() > 256 ||
      q.title.find('\0') != std::string::npos || q.body.find('\0') != std::string::npos ||
      q.body.size() > 65536)
    return fail(State::Invalid, "Confirm a title and two distinct supported branches.");
  if (!exact_root(s, q.project)) return fail(State::Invalid, "Choose the top level of the project checkout.");
  auto origin = local_git(s, q.project, {"remote", "get-url", "--all", "origin"});
  const auto bound = good(origin) ? parse_repo(single_line(origin.out)) : std::nullopt;
  if (!bound || !same_ascii_text(bound->owner, r.owner) || !same_ascii_text(bound->name, r.name))
    return fail(State::Invalid, "The project origin must match the selected GitHub repository.");
  auto existing = list_pulls(s, r, &q, repository_id);
  if (existing.state != State::Ok) return existing;
  if (!existing.pulls.empty()) {
    existing.message = "This branch already has an open pull request.";
    return existing;
  }
  const auto path = "repos/" + r.owner + "/" + r.name;
  auto ref = parsed(s.gh({"api", "--hostname", "github.com", path + "/git/ref/heads/" + q.branch}));
  if (!ref || (*ref)["ref"].str != "refs/heads/" + q.branch || (*ref)["object"]["type"].str != "commit")
    return fail(State::Failed, "Cannot verify the pushed head branch on GitHub.");

  if (pull_repository_id(s, r) != repository_id)
    return fail(State::Invalid, "The repository changed. Confirm the repository again.");
  if (!confirmed_account(s, q)) return fail(State::Invalid, "Confirm the active GitHub account again.");
  // Pin creation to the resolved repository even if the slug moves between requests.
  const std::string mutation =
      "mutation($repositoryId:ID!,$head:String!,$base:String!,$title:String!,$body:String!){"
      "createPullRequest(input:{repositoryId:$repositoryId,headRefName:$head,baseRefName:$base,"
      "title:$title,body:$body,draft:true}){pullRequest{number title url isDraft headRefName "
      "baseRefName repository{id} headRepository{id}}}}";
  const auto response = parsed(s.gh({"api", "graphql", "--hostname", "github.com", "-f", "query=" + mutation,
                                     "-f", "repositoryId=" + repository_id, "-f", "title=" + q.title,
                                     "-f", "body=" + q.body, "-f", "head=" + q.branch, "-f", "base=" + q.base}));
  if (response) {
    const auto &row = (*response)["data"]["createPullRequest"]["pullRequest"];
    auto p = read_pull(row, r, false);
    if (p && p->draft && p->base == q.base && p->head == q.branch &&
        row["repository"]["id"].str == repository_id && row["headRepository"]["id"].str == repository_id) {
      p->body = q.body;
      Result created;
      created.state = State::Ok;
      created.pulls.push_back(std::move(*p));
      return created;
    }
  }
  if (pull_repository_id(s, r) != repository_id)
    return fail(State::VerifyRemote, "Cannot verify draft creation in the original repository. Check GitHub.");
  auto recovered = list_pulls(s, r, &q, repository_id);
  if (recovered.state == State::Ok && !recovered.pulls.empty()) {
    recovered.message = "Found the open pull request after checking GitHub.";
    return recovered;
  }
  return fail(State::VerifyRemote, "Could not confirm draft creation. Check open pull requests on GitHub.");
}

Result pulls(Session &s, const Request &q, const Repo &r) {
  const auto repository_id = pull_repository_id(s, r);
  if (repository_id.empty()) return fail(State::Invalid, "Cannot confirm the selected GitHub repository.");
  if (q.op == Op::Draft) return draft_pull(s, q, r, repository_id);
  if (q.op == Op::List) return list_pulls(s, r, nullptr, repository_id);
  if (q.op != Op::View || q.number <= 0) return fail(State::Invalid, "Choose a pull request number.");
  const auto row = parsed(s.gh({"pr", "view", std::to_string(q.number), "--repo",
                                "github.com/" + r.owner + "/" + r.name, "--json", detail_fields}));
  auto p = row ? read_pull(*row, r, true) : std::optional<Pull>{};
  if (!p || p->number != q.number) return fail(State::Failed, "Cannot read the selected pull request.");
  Result result;
  result.state = State::Ok;
  if (p->commits.size() >= 100 || p->files.size() >= 100 || p->checks.size() >= 100)
    result.message = "GitHub CLI reached a detail limit. Open the pull request on GitHub for the full list.";
  result.pulls.push_back(std::move(*p));
  return result;
}

bool hex_oid(std::string_view oid, size_t length) {
  return oid.size() == length && std::all_of(oid.begin(), oid.end(), [](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
  });
}

bool initial_commit(const Output &object, size_t oid_length) {
  // History walkers honor shallow boundaries. Read the stored commit's headers instead.
  if (!good(object)) return false;
  const std::string_view raw(object.out);
  const auto end = raw.find("\n\n");
  if (end == raw.npos) return false;
  const auto headers = raw.substr(0, end);
  const auto tree_end = headers.find('\n');
  if (tree_end != 5 + oid_length || headers.substr(0, 5) != "tree " ||
      !hex_oid(headers.substr(5, oid_length), oid_length)) return false;
  return headers.find('\0') == headers.npos && headers.find("\nparent ") == headers.npos &&
         headers.substr(tree_end, 8) == "\nauthor " && headers.find("\ncommitter ") != headers.npos;
}
Result publish_head(Session &session, const Request &q) {
  const auto &root = q.project;
  if (!exact_root(session, root)) return fail(State::Invalid, "Choose the top level of the project checkout.");
  auto remotes = local_git(session, root, {"remote"});
  if (!good(remotes) || !remotes.out.empty())
    return fail(State::Invalid, "Publishing requires a checkout without existing remotes.");
  auto head = local_git(session, root, {"rev-parse", "--verify", "HEAD^{commit}"});
  auto oid = single_line(head.out);
  if (!good(head) || (oid.size() != 40 && oid.size() != 64) ||
      !hex_oid(oid, oid.size()))
    return fail(State::Invalid, "Commit the initial files before publishing.");
  if (!initial_commit(local_git(session, root, {"cat-file", "commit", oid}), oid.size()))
    return fail(State::Invalid, "Initial publication requires a single parentless commit.");
  Result result = fail(State::Ok, "Review the files in the initial commit before publishing.");
  result.commit = std::move(oid);
  return result;
}

Result prepare(Session &session, const Request &q) {
  auto result = publish_head(session, q);
  if (result.state != State::Ok) return result;
  auto tree = local_git(session, q.project, {"ls-tree", "-r", "-z", result.commit});
  if (!good(tree)) return fail(State::Failed, "Could not read the complete committed file list.");
  size_t pos = 0;
  while (pos < tree.out.size()) {
    const auto end = tree.out.find('\0', pos);
    if (end == std::string::npos || pos == end || result.files.size() >= 20000)
      return fail(State::Failed, "The committed file list is incomplete or exceeds the review limit.");
    const std::string_view record(tree.out.data() + pos, end - pos);
    constexpr size_t oid_start = 12; // "100644 blob " or "100755 blob "
    const auto tab = record.find('\t');
    if ((record.substr(0, oid_start) != "100644 blob " && record.substr(0, oid_start) != "100755 blob ") ||
        tab != oid_start + result.commit.size() || tab + 1 >= record.size() ||
        !hex_oid(record.substr(oid_start, result.commit.size()), result.commit.size()))
      return fail(State::Invalid, "Initial publication supports only regular files.");
    result.files.emplace_back(record.substr(tab + 1));
    pos = end + 1;
  }
  if (result.files.empty()) return fail(State::Invalid, "Commit at least one regular file before publishing.");
  return result;
}

Result create_private(Session &session, const Request &q, const Repo &r) {
  if (!q.confirmed || q.commit.empty())
    return fail(State::Invalid, "Confirm the private repository and reviewed commit first.");
  auto reviewed = prepare(session, q);
  if (reviewed.state != State::Ok) return reviewed;
  if (q.commit != reviewed.commit) return fail(State::Invalid, "HEAD changed. Review the committed files again.");
  std::vector<std::string> args{"repo", "create", r.owner + "/" + r.name, "--private"};
  if (q.commit.size() != 40)
    return fail(State::Invalid, "Private repository creation currently supports SHA-1 checkouts.");
  if (!confirmed_account(session, q)) return fail(State::Invalid, "Confirm the active GitHub account again.");
  auto created = session.gh(std::move(args));
  if (created.code == 403) return fail(State::Denied, "GitHub denied permission to create the repository.");
  auto actual = good(created) ? parse_repo(single_line(created.out)) : std::nullopt;
  if (!actual || !same_ascii_text(actual->owner, r.owner) || !same_ascii_text(actual->name, r.name))
    return fail(State::VerifyRemote, "Check this exact repository on GitHub before retrying. No files were pushed.");
  return fail(State::PushRequired, "Private repository created. Confirm a separate push of the reviewed initial commit.");
}

} // namespace

void configure_cli_environment(Env &env) {
  // An inherited per-checkout directory could select a different account or receive login data.
  for (const char *key : {"GH_CONFIG_DIR", "GH_TOKEN", "GITHUB_TOKEN", "GH_ENTERPRISE_TOKEN",
                          "GITHUB_ENTERPRISE_TOKEN", "GH_BROWSER", "GH_EDITOR", "GH_DEBUG", "GH_REPO",
                          "GH_FORCE_TTY", "DEBUG", "GH_HTTP_UNIX_SOCKET", "SSLKEYLOGFILE"})
    env[key] = std::nullopt;
  env["GH_HOST"] = "github.com";
  env["GH_PROMPT_DISABLED"] = "1";
  env["GH_NO_UPDATE_NOTIFIER"] = "1";
  env["GH_NO_EXTENSION_UPDATE_NOTIFIER"] = "1";
  env["GH_NO_TELEMETRY"] = "1";
  env["GH_PAGER"] = "cat";
}

std::string Repo::url() const { return "https://github.com/" + owner + "/" + name; }

std::optional<Repo> parse_repo(const std::string &input) {
  constexpr std::string_view prefix = "https://github.com/";
  if (input.size() > 256 || input.compare(0, prefix.size(), prefix) != 0) return {};
  auto path = input.substr(prefix.size());
  if (!path.empty() && path.back() == '/') path.pop_back();
  auto sep = path.find('/');
  if (sep == std::string::npos) return {};
  Repo repo{path.substr(0, sep), path.substr(sep + 1)};
  if (repo.name.size() >= 4 && repo.name.compare(repo.name.size() - 4, 4, ".git") == 0)
    repo.name.resize(repo.name.size() - 4);
  if (!login_name(repo.owner) || repo.name.empty() || repo.name.size() > 100 ||
      repo.name == "." || repo.name == ".." || repo.name.front() == '-' ||
      (repo.name.size() >= 4 && repo.name.compare(repo.name.size() - 4, 4, ".git") == 0)) return {};
  for (char c : repo.name)
    if (!ascii_alnum(c) && c != '.' && c != '_' && c != '-') return {};
  return repo;
}

Result execute(const Request &q, const std::atomic<bool> *cancel, const Commands *commands) {
  const auto defaults = installed_commands();
  Session s{commands ? *commands : defaults, cancel, {}, {}};
  if (cancel && cancel->load()) return fail(State::Cancelled, "Cancelled.");
  const bool local = q.op == Op::PreparePublish;
  const auto repo = parse_repo(q.repo_url);
  const bool browser = q.op == Op::BrowserLogin;
  if (!local && !browser && q.op != Op::Account && (!repo || !login_name(q.account)))
    return fail(State::Invalid, "Select a GitHub.com HTTPS repository and an account.");
  if (local || q.op == Op::Clone || q.op == Op::CreatePrivate || q.op == Op::Draft) {
    s.git_path = s.commands.find("git");
    if (s.git_path.empty()) return fail(State::MissingTool, "Install Git to use this operation.");
  }
  if (local) return prepare(s, q);
  s.gh_path = s.commands.find("gh");
  if (s.gh_path.empty()) return fail(State::MissingTool, "GitHub CLI is unavailable.");
  if (browser) {
    // Without a terminal gh only prints the URL. Never open a URL from command output.
    if (cancel && cancel->load()) return fail(State::Cancelled, "Cancelled.");
    if (!s.commands.open_browser) return fail(State::Failed, "Browser sign-in is unavailable.");
    s.commands.open_browser(device_login_url);
    const auto opened = s.gh({"auth", "login", "--hostname", "github.com", "--git-protocol", "https",
                              "--web", "--clipboard"});
    if ((cancel && cancel->load()) || opened.code == 2)
      return fail(State::Cancelled, "Sign-in cancelled. Refresh the active account before retrying.");
    if (opened.offline) return fail(State::Failed, "Cannot reach GitHub. Work locally and retry when connected.");
    if (opened.code == sys::kExitTimedOut)
      return fail(State::Failed, "Sign-in expired. Start again for a new code.");
    if (opened.code == 403) return fail(State::Denied, "GitHub denied sign-in.");
    if (opened.code == 401) return fail(State::SignIn, "GitHub rejected sign-in. Sign in again.");
    if (!good(opened))
      return fail(State::Failed, "Sign-in failed. Check connectivity, clipboard access and your GitHub CLI version.");
  }
  const auto account = s.gh({"api", "--hostname", "github.com", "user", "--jq", ".login"});
  if (cancel && cancel->load()) return fail(State::Cancelled, "Cancelled.");
  if (account.code == 401) return fail(State::SignIn, "GitHub access expired or was revoked. Sign in again.");
  if (account.offline || account.code == sys::kExitTimedOut)
    return fail(State::Failed, "Cannot reach GitHub. Work locally and retry when connected.");
  if (account.code == 403) return fail(State::Denied, "GitHub denied access to the account.");
  auto login = single_line(account.out);
  if (!good(account) || !login_name(login))
    return fail(State::SignIn, "Could not verify the active account. Check connectivity and GitHub CLI sign-in.");
  Result result;
  if (browser || q.op == Op::Account) {
    result.state = State::Ok;
    result.message = "Signed in.";
    result.account = login;
    if (!browser && repo) result.repo_url = repo->url();
    return result;
  }
  if (!same_ascii_text(login, q.account)) result = fail(State::Invalid, "The active GitHub account changed. Confirm the account again.");
  else if (q.op == Op::Clone) result = clone_project(s, q, *repo);
  else if (q.op == Op::CreatePrivate) result = create_private(s, q, *repo);
  else result = pulls(s, q, *repo);
  if (cancel && cancel->load() && result.state != State::VerifyRemote && result.state != State::PushRequired &&
      !(q.op == Op::Draft && result.state == State::Ok))
    result = fail(State::Cancelled, "Cancelled. Inspect any partially cloned destination before retrying.");
  result.account = login;
  if (repo) result.repo_url = repo->url();
  return result;
}

} // namespace bl::project_github
