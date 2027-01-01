// SPDX-License-Identifier: GPL-2.0-or-later
#include "project_git.h"
#include "command_capture.h"
#include "net.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <regex>
#include <random>
#include <cstdio>
#include <set>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
extern char **environ;
#endif

namespace bl::project_git {
namespace {
namespace fs = std::filesystem;
using Args = std::vector<std::string>;
using Op = Operation;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
std::string line(std::string s) {
  if (!s.empty() && s.back() == '\n') s.pop_back();
  if (!s.empty() && s.back() == '\r') s.pop_back();
  return s;
}
bool redirected(const fs::path& p) {
#ifdef _WIN32
  auto attr = GetFileAttributesW(p.c_str());
  if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return true;
#endif
  return fs::is_symlink(fs::symlink_status(p));
}
std::string read(const fs::path& p, size_t limit) {
  auto size = fs::file_size(p);
  require(!redirected(p) && fs::is_regular_file(p) && size <= limit,
          "Unsupported or oversized Git metadata or file");
  std::ifstream f(p, std::ios::binary);
  std::string result(static_cast<size_t>(size), '\0');
  require(result.size() <= limit && bool(f.read(result.data(), result.size())) && f.peek() == EOF,
          "File changed during inspection");
  return result;
}
std::string program(const char* name, bool required = true) {
#ifdef _WIN32
  fs::path path = std::string(name) == "git" ? L"C:/Program Files/Git/cmd/git.exe" :
                                               L"C:/Program Files/GitHub CLI/gh.exe";
#else
  fs::path path = fs::path("/usr/bin") / name;
  if (!fs::exists(path)) path = fs::path("/opt/homebrew/bin") / name;
  if (!fs::exists(path)) path = fs::path("/usr/local/bin") / name;
#endif
  if (!required && !fs::is_regular_file(path)) return {};
  require(fs::is_regular_file(path), "Required installed Git executable is unavailable");
  return path.generic_u8string();
}
Environment environment() {
  Environment env;
  auto inherited = [&](std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    if (name.find("GIT_") == 0 || name.find("GCM_") == 0 || name.find("GH_") == 0 ||
        name.find("CURL_") == 0 || name.find("SSL_") == 0 || name.find("LD_") == 0 ||
        name.find("DYLD_") == 0 || name.find("GITHUB_") == 0) env[name] = std::nullopt;
  };
#ifdef _WIN32
  wchar_t* block = GetEnvironmentStringsW();
  require(block != nullptr, "Cannot inspect process environment");
  for (const wchar_t* p = block; *p; p += wcslen(p) + 1) {
    auto n = std::wstring(p).substr(0, std::wstring(p).find(L'='));
    std::string name;
    for (wchar_t c : n) { if (c > 127) break; name.push_back(static_cast<char>(c)); }
    if (name.size() == n.size()) inherited(name);
  }
  FreeEnvironmentStringsW(block);
  env["PATH"] = "C:/Program Files/Git/cmd;C:/Windows/System32;C:/Windows";
  const char* null_file = "NUL";
#else
  for (char** p = environ; p && *p; ++p) inherited(std::string(*p).substr(0, std::string(*p).find('=')));
  env["PATH"] = "/usr/bin:/bin";
  const char* null_file = "/dev/null";
#endif
  env["GIT_CONFIG_NOSYSTEM"] = "1";
  env["GIT_CONFIG_GLOBAL"] = null_file;
  env["GIT_ATTR_NOSYSTEM"] = "1";
  env["GIT_TERMINAL_PROMPT"] = "0";
  env["GH_PROMPT_DISABLED"] = "1";
  env["GIT_ALLOW_PROTOCOL"] = "https";
  env["GIT_NO_REPLACE_OBJECTS"] = "1";
  env["GIT_OPTIONAL_LOCKS"] = "0";
  env["LC_ALL"] = "C";
  for (auto key : {"HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY", "http_proxy", "https_proxy", "all_proxy",
                   "SSH_ASKPASS", "BASH_ENV", "ENV", "CDPATH"}) env[key] = std::nullopt;
  return env;
}
bool github(const std::string& url) {
  static const std::regex pattern(R"(^https://github\.com/[A-Za-z0-9][A-Za-z0-9-]*/[A-Za-z0-9_-][A-Za-z0-9._-]*$)");
  return url.size() < 300 && std::regex_match(url, pattern);
}
// This fixed exclusion also applies to repositories with a custom ignore file.
constexpr char exclude_recovery[] = ":(top,exclude,icase,literal).blendity-recovery";
bool recovery_path(std::string_view path) {
  auto root = path.substr(0,path.find('/'));
  constexpr std::string_view reserved = ".blendity-recovery";
  return root.size()==reserved.size() && std::equal(root.begin(),root.end(),reserved.begin(),
      [](unsigned char a,char b){ return std::tolower(a)==b; });
}
bool relative_file(const std::string& name) {
  if (recovery_path(name)) return false;
  if (name.empty() || name.find('\0') != name.npos || name.find_first_of("\\:") != name.npos) return false;
  auto p = fs::u8path(name);
  if (p.has_root_path() || p.generic_u8string() != name) return false;
  for (const auto& part : p) {
    std::string s = part.u8string();
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return char(std::tolower(c)); });
    if (s.empty() || s == "." || s == ".." || s == ".git" || s == "git~1") return false;
#ifdef _WIN32
    if (s.back() == '.' || s.back() == ' ' || s.find_first_of("<>\"|?*") != s.npos) return false;
    static const std::regex device(R"(^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\..*)?$)");
    if (std::regex_match(s, device)) return false;
#endif
  }
  return true;
}
struct Repo {
  fs::path root, dir, common;
  std::string origin, config;
  bool has_origin = false, maps_origin = false;
  RepositoryAuthor author;
};
Repo locate(const fs::path& input) {
  require(input.is_absolute() && fs::is_directory(input), "Open an existing absolute project directory");
  Repo r;
  r.root = fs::canonical(input);
  r.dir = r.root / ".git";
  require(!redirected(r.dir), "Redirected .git is unsupported");
  if (!fs::exists(r.dir)) return r;
  if (fs::is_regular_file(r.dir)) {
    auto text = line(read(r.dir, 8192));
    require(text.rfind("gitdir: ", 0) == 0, "Unsupported worktree pointer");
    r.dir = fs::canonical(r.root / fs::u8path(text.substr(8)));
    require(r.dir.parent_path().filename() == "worktrees" &&
            line(read(r.dir / "commondir", 100)) == "../.." &&
            fs::equivalent(r.root / ".git", r.dir / fs::u8path(line(read(r.dir / "gitdir", 8192)))),
            "Worktree registration does not match the project");
    r.common = r.dir.parent_path().parent_path();
  } else {
    require(fs::is_directory(r.dir) && !fs::exists(r.dir / "commondir"), "Unsupported Git metadata directory");
    r.common = r.dir;
  }
  return r;
}
// Accept only this small literal subset of Git's grammar. Quotes, continuations,
// includes, custom drivers, redirects and unknown extensions fail before Git starts.
void inspect_config(Repo& r) {
  r.config = read(r.common / "config", 65536);
  std::istringstream file(r.config);
  std::string row, section;
  static const std::regex subsection(R"git(^\[(branch|remote) "([A-Za-z0-9_./-]+)"\]$)git");
  while (std::getline(file, row)) {
    row = line(row);
    auto start = row.find_first_not_of(" \t");
    if (start == row.npos) continue;
    row.erase(0, start);
    require(row.find_first_of("\\\r") == row.npos && row.find('\0') == row.npos, "Unsupported Git configuration");
    if (row.front() == '#' || row.front() == ';') continue;
    if (row.front() == '[') {
      std::smatch m;
      if (row == "[core]" || row == "[user]") section = row;
      else if (std::regex_match(row, m, subsection)) section = m[1] == "branch" ? "branch" : m[2].str();
      else throw std::runtime_error("Repository configuration uses an unsupported section");
      // Keep remote names distinct from our internal section names.
      if (row.rfind("[remote ", 0) == 0) {
        require(row == "[remote \"origin\"]", "Only origin is supported");
        r.has_origin = true;
      }
      continue;
    }
    auto equals = row.find('=');
    require(equals != row.npos, "Unsupported Git configuration syntax");
    auto key = row.substr(0, equals), value = row.substr(equals + 1);
    key.erase(key.find_last_not_of(" \t") + 1);
    value.erase(0, value.find_first_not_of(" \t"));
    require(value.find_first_of("\"#;") == value.npos, "Unsupported quoted Git configuration");
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c){ return char(std::tolower(c)); });
    if (section == "[core]" && key == "repositoryformatversion" && value == "0") continue;
    if (section == "[core]" && key == "bare" && value == "false") continue;
    static const std::set<std::string> flags{"filemode","logallrefupdates","symlinks","ignorecase","precomposeunicode"};
    if (section == "[core]" && flags.count(key) && (value == "true" || value == "false")) continue;
    if (section == "[user]" && (key == "name" || key == "email")) {
      value.erase(value.find_last_not_of(" \t") + 1);
      (key == "name" ? r.author.name : r.author.email) = value;
      continue;
    }
    if (section == "origin" && key == "url") { r.origin = value; continue; }
    if (section == "origin" && key == "fetch" && value == "+refs/heads/*:refs/remotes/origin/*") {
      r.maps_origin = true;
      continue;
    }
    if (section == "branch" && ((key == "remote" && value == "origin") ||
        (key == "merge" && value.rfind("refs/heads/", 0) == 0))) continue;
    throw std::runtime_error("Repository configuration is unsupported in the editor");
  }
}
void inspect_layout(const Repo& r, const std::atomic<bool>* cancel) {
  for (auto file : {"config.worktree","info/grafts","objects/info/alternates","objects/info/http-alternates",
                    "info/sparse-checkout","shallow","modules","refs/replace","rebase-apply","rebase-merge",
                    "sequencer","CHERRY_PICK_HEAD","REVERT_HEAD","BISECT_START","MERGE_AUTOSTASH"})
    require(!fs::exists(r.common / file) && !fs::exists(r.dir / file), "Advanced Git state requires external handling");
  size_t count = 0;
  for (const auto& entry : fs::recursive_directory_iterator(r.common)) {
    require(!cancel || !cancel->load(),"Operation canceled");
    require(++count < 200000 && !redirected(entry.path()), "Redirected or oversized repository metadata");
    require(entry.is_directory() || (entry.is_regular_file() && fs::hard_link_count(entry.path()) == 1),
            "Linked or special Git metadata requires external handling");
    require(entry.path().extension() != ".promisor", "Partial clones require external handling");
  }
}
CommandResult installed(const Args& a, const Environment& e, const std::atomic<bool>* cancel) {
  auto c = sys::run_captured(a, e, cancel);
  return {c.exit_code, std::move(c.stdout_bytes), std::move(c.stderr_bytes), c.truncated};
}
struct Session {
  Repo repo;
  Runner runner;
  const std::atomic<bool>* cancel;
  Environment env = environment();
  std::string git = program("git");
  void revalidate() const {
    require(!cancel || !cancel->load(), "Operation canceled. Refresh before retrying.");
    auto current=locate(repo.root);
    require(current.dir==repo.dir && current.common==repo.common, "Project repository registration changed");
    if (!repo.common.empty()) {
      require(read(repo.common / "config", 65536) == repo.config &&
              !fs::exists(repo.dir / "config.worktree") &&
              !fs::exists(repo.common / "config.worktree"),
              "Repository configuration changed. Refresh before retrying.");
    }
  }
  CommandResult call(Args args) const {
    revalidate();
    Args a{git, "--no-pager", "--literal-pathspecs", "-C", repo.root.u8string(),
           "--git-dir=" + repo.dir.u8string(), "--work-tree=" + repo.root.u8string(),
           "-c","core.hooksPath=/dev/null","-c","core.fsmonitor=false","-c","core.attributesFile=/dev/null",
           "-c","core.excludesFile=/dev/null","-c","core.untrackedCache=false","-c","gc.auto=0",
           "-c","maintenance.auto=false","-c","rerere.enabled=false","-c","submodule.recurse=false","-c","protocol.allow=never",
           "-c","protocol.https.allow=always","-c","http.followRedirects=false","-c","credential.helper="};
    a.insert(a.end(), args.begin(), args.end());
    auto c = runner(a, env, cancel);
    require(!c.truncated && c.exit_code >= 0, "Git interrupted or output limit reached. Refresh before retrying.");
    return c;
  }
  std::string run(Args a) const {
    auto c = call(std::move(a));
    if (c.exit_code) throw std::runtime_error(c.err.empty() ? "Git rejected the operation" : c.err);
    return c.out;
  }
};
bool oid(const std::string& s) {
  return s.size() == 40 && s.find_first_not_of("0123456789abcdef") == s.npos;
}
std::string committed_oid(const Result& result) {
  // Git's C-locale commit summary identifies the commit created by this process.
  // The current ref can already point elsewhere by the time the command returns.
  auto prefix="["+(result.branch.empty() ? "detached HEAD" : result.branch);
  if (result.head_oid.empty()) prefix+=" (root-commit)";
  prefix+=" ";
  const auto end=prefix.size()+40;
  const auto& text=result.text;
  if (text.size()<end+2 || text.compare(0,prefix.size(),prefix)!=0 ||
      text[end]!=']' || (text[end+1]!=' ' && text[end+1]!='\r' && text[end+1]!='\n'))
    return {};
  auto candidate=text.substr(prefix.size(),40);
  return oid(candidate) ? candidate : std::string{};
}
void checked_file(const Repo& r, const std::string& name) {
  require(relative_file(name), "Invalid project-relative path");
  auto p = r.root;
  for (const auto& part : fs::u8path(name)) {
    p /= part;
    require(!redirected(p), "Symbolic links require external handling");
    if (fs::exists(p)) require(!fs::equivalent(p,r.root/".git"),"Git metadata cannot be selected");
    if (fs::is_directory(p)) require(!fs::exists(p / ".git"), "Nested repositories require external handling");
  }
  require(!fs::exists(p) || (fs::is_regular_file(p) && fs::hard_link_count(p)==1), "Select a regular, unlinked file");
}
std::string checked_index(Session& s) {
  auto index = s.run({"ls-files","--stage","-z"});
  for (size_t p = 0; p < index.size();) {
    auto end = index.find('\0',p);
    require(end != index.npos && (index.compare(p,7,"100644 ") == 0 || index.compare(p,7,"100755 ") == 0),
            "Submodules, symbolic links and unsupported index entries require external handling");
    auto tab = index.find('\t',p);
    require(tab < end && !recovery_path(std::string_view(index).substr(tab+1,end-tab-1)),
            "Tracked recovery files require external Git handling");
    p = end + 1;
  }
  return index;
}
bool branch_name(const std::string& b);
void inventory(const std::string& refs, Result& result, bool tracking) {
  const std::string local = "refs/heads/", remote = "refs/remotes/origin/";
  std::set<std::string> locals;
  result.branches.clear();
  std::istringstream rows(refs);
  // Git ref names cannot contain spaces. Empty upstream and symref fields are significant.
  for (std::string row; std::getline(rows,row);) {
    std::istringstream fields(line(row));
    std::string ref, id, upstream, symbolic;
    std::getline(fields,ref,' ');
    std::getline(fields,id,' ');
    std::getline(fields,upstream,' ');
    std::getline(fields,symbolic);
    bool origin = ref.rfind(remote,0)==0;
    if ((!origin && ref.rfind(local,0)!=0) || !oid(id)) continue;
    auto name = ref.substr(origin ? remote.size() : local.size());
    if (!origin) locals.insert(name);
    if (!symbolic.empty() || (origin && name=="HEAD")) continue;
    BranchInfo info;
    info.name = name;
    info.oid = id;
    info.remote = origin;
    info.current = !origin && name==result.branch;
    if (upstream.rfind(remote,0)==0) info.upstream = "origin/"+upstream.substr(remote.size());
    info.selectable = !info.current && branch_name(name);
    result.branches.push_back(std::move(info));
  }
  for (auto& info : result.branches)
    if (info.remote && (!tracking || locals.count(info.name))) info.selectable = false;
}
void status(Session& s, Result& result) {
  result.repository_author = s.repo.author;
  require(same_root(s.repo.root, fs::u8path(line(s.run({"rev-parse","--show-toplevel"})))), "Wrong Git root");
  auto head = s.call({"rev-parse","--verify","--quiet","HEAD"});
  require(head.exit_code == 0 || head.exit_code == 1, "Cannot read HEAD");
  if (head.exit_code == 0) {
    result.head_oid = line(head.out);
    require(oid(result.head_oid), "Unsupported Git object format");
  }
  auto branch = s.call({"symbolic-ref","--quiet","HEAD"});
  require(branch.exit_code == 0 || (branch.exit_code == 1 && !result.head_oid.empty()), "Cannot read current branch");
  result.branch = line(branch.out);
  if (result.branch.rfind("refs/heads/",0)==0) result.branch.erase(0,11);
  result.has_origin = s.repo.has_origin;
  result.origin_url = github(s.repo.origin) ? s.repo.origin : "";
  auto raw = s.run({"--no-literal-pathspecs","status","--porcelain=v1","-z","--untracked-files=all",
                    "--no-renames","--ignore-submodules=all","--",exclude_recovery});
  if (!parse_status(raw, result.entries, result.error)) throw std::runtime_error(result.error);
  auto index = checked_index(s);
  std::string stamp = s.repo.root.u8string() + '\0' + s.repo.config + '\0' + result.branch + '\0' +
                      result.head_oid + '\0' + raw + '\0' + index;
  uint64_t remaining=512*1024*1024;
  std::vector<char> buffer(1024*1024);
  for (const auto& e : result.entries) {
    checked_file(s.repo, e.path);
    auto p = s.repo.root / fs::u8path(e.path);
    if (!fs::exists(p)) continue;
    std::ifstream file(p,std::ios::binary);
    require(file.is_open() && fs::file_size(p)<=remaining,"Changed files exceed 512 MiB inspection limit");
    std::string chunks;
    while (file) {
      require(!s.cancel || !s.cancel->load(),"Operation canceled");
      file.read(buffer.data(),buffer.size());
      auto size=static_cast<size_t>(file.gcount());
      require(size<=remaining,"Changed files exceed 512 MiB inspection limit");
      remaining-=size;
      if (size) chunks+=net::sha256(std::string(buffer.data(),size));
    }
    require(file.eof() && !file.bad(),"Could not read changed file");
    stamp+=net::sha256(chunks);
  }
  result.merge_pending = fs::exists(s.repo.dir / "MERGE_HEAD");
  if (result.merge_pending) stamp += read(s.repo.dir / "MERGE_HEAD", 256);
  result.checkout_snapshot = net::sha256(stamp);
  auto refs = s.run({"for-each-ref","--format=%(refname) %(objectname) %(upstream) %(symref)",
                     "refs/heads","refs/remotes/origin","refs/blendity/workspaces"});
  inventory(refs,result,s.repo.maps_origin && !result.origin_url.empty());
  stamp += refs;
  result.snapshot = net::sha256(stamp);
}
bool branch_name(const std::string& b) {
  static const std::regex name(R"(^[A-Za-z0-9_][A-Za-z0-9._/-]*$)");
  return b.size() < 240 && std::regex_match(b, name) && b != "HEAD" && b.find("..") == b.npos;
}
bool writer(Op op) {
  return op != Op::Inventory && op != Op::Status && op != Op::Diff && op != Op::History && op != Op::Branches &&
         op != Op::ConflictVersions && op != Op::Manifest && op != Op::HistoryGraph && op != Op::PreviewSetup &&
         op != Op::PreviewBranch && op != Op::BranchDelta;
}
void versions(Session& s, const Request& q, Result& r) {
  checked_file(s.repo,q.path);
  auto data = s.run({"ls-files","-u","-z","--",q.path});
  require(!data.empty(), "This path has no unmerged versions");
  for (size_t p = 0; p < data.size();) {
    auto end = data.find('\0',p);
    require(end != data.npos, "Incomplete conflict stages");
    auto row = data.substr(p,end-p);
    require(row.size() > 50 && row[47] == ' ' && row[49] == '\t' && row.substr(50) == q.path &&
            oid(row.substr(7,40)) && row[48] >= '1' && row[48] <= '3', "Invalid conflict stage");
    Version* sides[] = {&r.base,&r.local,&r.incoming};
    auto& v = *sides[row[48]-'1'];
    v.oid=row.substr(7,40);
    v.mode=row.substr(0,6);
    auto count=line(s.run({"cat-file","-s",v.oid}));
    require(!count.empty() && count.size()<=19 && count.find_first_not_of("0123456789")==count.npos,
            "Invalid Git blob size");
    v.size=std::stoull(count);
    v.metadata_only=v.size>8*1024*1024;
    if (!v.metadata_only) {
      v.bytes=s.run({"cat-file","blob",v.oid});
      require(v.bytes.size()==v.size,"Incomplete conflict version");
    }
    v.present = true;
    p = end+1;
  }
}
void exclusive_file(const fs::path& path, const std::string& bytes) {
#ifdef _WIN32
  auto* file = _wfopen(path.c_str(),L"wbx");
#else
  auto* file = std::fopen(path.c_str(),"wbx");
#endif
  require(file != nullptr, "Cannot create file exclusively. Check for an existing copy or Git lock.");
  bool ok=std::fwrite(bytes.data(),1,bytes.size(),file)==bytes.size();
  if (std::fclose(file)!=0 || !ok) {
    std::error_code ec;
    fs::remove(path,ec);
    throw std::runtime_error("Could not finish writing the file");
  }
}

constexpr char project_ignore[] =
    "/.blendity-recovery/\n"
    "/.blendity-collaboration/\n"
    "/.blendity-enrollment-*/\n"
    ".blendity-export-*/\n"
    "/.blendity-source-import-*/\n"
    "/Library/\n";

void setup(Session& s, const Request& q, Result& r) {
  require(q.origin_url.empty() || github(q.origin_url), "Enter a GitHub.com HTTPS repository URL");
  if (!q.origin_url.empty() && r.has_repository)
    require(s.run({"remote"}).empty(), "This project already has a remote. Setup keeps its remote unchanged.");
  const auto path = s.repo.root / ".gitignore";
  require(!redirected(path), "A redirected .gitignore requires external handling");
  r.keep_gitignore = fs::exists(path);
  require(!r.keep_gitignore || fs::is_regular_file(path), "An existing .gitignore must be a regular file");
  r.snapshot = net::sha256(s.repo.root.generic_u8string() + '\0' + r.snapshot + '\0' +
                           (r.keep_gitignore ? "keep" : project_ignore) + '\0' + q.origin_url);
  if (q.operation == Op::PreviewSetup) {
    r.text = r.keep_gitignore ? "Keep the existing .gitignore unchanged." : project_ignore;
    return;
  }
  if (!q.confirmed || q.snapshot.empty() || q.snapshot != r.snapshot) {
    r.stale = q.confirmed;
    throw std::runtime_error("Review the current setup before confirming");
  }
  if (!r.has_repository) {
    s.run({"init","--template=","--initial-branch=main"});
    s.repo = locate(s.repo.root);
    inspect_config(s.repo);
  }
  s.revalidate();
  if (!r.keep_gitignore) exclusive_file(path, project_ignore);
  if (!q.origin_url.empty()) s.run({"remote","add","origin",q.origin_url});
  r.has_repository = true;
}

void history_graph(Session& s, const Request& q, Result& r) {
  const Args head_args{"rev-parse","--verify","--quiet","HEAD"};
  const Args ref_args{"for-each-ref","--format=%(objectname) %(refname)","refs/heads","refs/remotes/origin"};
  const auto head = s.call(head_args);
  require(head.exit_code == 0 || head.exit_code == 1, "Cannot read history HEAD");
  r.head_oid = line(head.out);
  require(r.head_oid.empty() || oid(r.head_oid), "Unsupported Git object format");
  auto raw_refs = s.run(ref_args);
  r.history_anchor = net::sha256(r.head_oid + '\0' + raw_refs);
  if ((!q.history_anchor.empty() && q.history_anchor != r.history_anchor) ||
      (q.history_offset != 0 && q.history_anchor.empty())) {
    r.stale = true;
    throw std::runtime_error("History changed while loading. Refresh history to try again.");
  }
  require(q.history_offset <= 2147483647, "History offset exceeds Git's supported range");
  std::map<std::string, Args> refs;
  if (!r.head_oid.empty()) refs[r.head_oid].push_back("HEAD");
  std::istringstream rows(raw_refs);
  std::string row;
  size_t count = 0;
  while (std::getline(rows, row)) {
    require(row.size() > 41 && row[40] == ' ' && oid(row.substr(0,40)), "Invalid history ref");
    if (++count > 128) { r.history_limited = true; break; }
    const bool local = row.compare(41,11,"refs/heads/") == 0;
    refs[row.substr(0,40)].push_back(row.substr(local ? 52 : 54));
  }
  if (refs.empty()) return;
  Args args{"log","--topo-order","--skip="+std::to_string(q.history_offset),"-61","--no-show-signature","--no-decorate","-z",
            "--format=tformat:%H%x00%P%x00%an%x00%aI%x00%s%x00%B"};
  for (const auto& ref : refs) args.push_back(ref.first);
  args.push_back("--");
  const auto data = s.run(std::move(args));
  size_t pos = 0;
  const auto field = [&] {
    auto end = data.find('\0',pos);
    require(end != data.npos, "Incomplete history record");
    auto value = data.substr(pos,end-pos);
    pos = end+1;
    return value;
  };
  while (pos < data.size() && r.history.size() < 60) {
    HistoryCommit commit;
    commit.oid = field();
    require(oid(commit.oid), "Invalid history commit");
    std::istringstream parents(field());
    std::string parent;
    while (parents >> parent) {
      require(oid(parent) && commit.parents.size() < 128, "Invalid or oversized history parent list");
      commit.parents.push_back(std::move(parent));
    }
    commit.author = field();
    commit.date = field();
    commit.subject = field();
    commit.message = field();
    if (auto found = refs.find(commit.oid); found != refs.end()) commit.refs = std::move(found->second);
    r.history.push_back(std::move(commit));
  }
  r.history_more = pos < data.size();
  const auto current = s.call(head_args);
  if (current.exit_code != head.exit_code || current.out != head.out || s.run(ref_args) != raw_refs) {
    r.history.clear();
    r.stale = true;
    throw std::runtime_error("History changed while loading. Refresh history to try again.");
  }
}
struct Temporary {
  fs::path path;
  ~Temporary() { if (!path.empty()) {std::error_code ec; fs::remove(path,ec);} }
};
void replace_file(const fs::path& source,const fs::path& target) {
#ifdef _WIN32
  require(MoveFileExW(source.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0,
          "File replacement failed. Refresh before retrying.");
#else
  fs::rename(source,target);
#endif
}
void resolve(Session& s,const Request& q,Result& r) {
  require(q.editor_ready && q.confirmed, "Confirm whole-file resolution after saving the scene");
  versions(s,q,r);
  auto& chosen=q.side==Side::Local ? r.local : q.side==Side::Incoming ? r.incoming : r.base;
  auto& other=q.side==Side::Incoming ? r.local : r.incoming;
  require(!chosen.metadata_only && (q.preserve_as.empty() || !other.metadata_only),
          "Resolve versions above 8 MiB with external Git");
  auto target=s.repo.root/fs::u8path(q.path);
  fs::path copy;
  if (!q.preserve_as.empty()) {
    require(q.side!=Side::Base && other.present, "There is no opposite version to preserve");
    checked_file(s.repo,q.preserve_as);
    copy=s.repo.root/fs::u8path(q.preserve_as);
    require(copy!=target && !fs::exists(copy) && fs::is_directory(copy.parent_path()) &&
            s.run({"ls-files","-z","--",q.preserve_as}).empty(), "Choose an unused copy path");
  }
  auto index=s.repo.dir/"index", lock=s.repo.dir/"index.lock";
  // Acquire Git's ordinary lock before reading the index that will be published.
  s.revalidate();
  exclusive_file(lock,{});
  Temporary lock_cleanup{lock};
  auto index_bytes=read(index,64*1024*1024);
  std::ofstream temp_index(lock,std::ios::binary|std::ios::trunc);
  temp_index.write(index_bytes.data(),index_bytes.size());
  temp_index.close();
  require(bool(temp_index),"Cannot prepare index transaction");
  s.env["GIT_INDEX_FILE"]=lock.u8string();
  Result locked;
  status(s,locked);
  require(locked.snapshot==q.snapshot, "Conflict changed. Refresh before retrying.");
  if (chosen.present) s.run({"update-index","--add","--cacheinfo",chosen.mode,chosen.oid,q.path});
  else s.run({"update-index","--force-remove","--",q.path});
  Temporary replacement{};
  if (chosen.present) {
    auto temp=target.parent_path()/(".blendity-resolution-"+std::to_string(std::random_device{}()));
    exclusive_file(temp,chosen.bytes);
    replacement.path=temp;
#ifndef _WIN32
    if (chosen.mode=="100755") fs::permissions(temp,fs::perms::owner_exec|fs::perms::group_exec|
                                                    fs::perms::others_exec,fs::perm_options::add);
#endif
  }
  s.revalidate();
  if (!copy.empty()) exclusive_file(copy,other.bytes);
  try {
    if (chosen.present) replace_file(replacement.path,target);
    else fs::remove(target);
    replace_file(lock,index);
  } catch (const std::exception&) {
    throw std::runtime_error("Resolution stopped during publication. Refresh and check the working file and any saved copy before retrying.");
  }
  lock_cleanup.path.clear();
}
void safe_checkout_tree(Session& s, const std::string& revision) {
  auto data = s.run({"ls-tree","-r","-z",revision});
  for (size_t p=0; p<data.size();) {
    auto end=data.find('\0',p), tab=data.find('\t',p);
    require(end != data.npos && tab < end && (data.compare(p,12,"100644 blob ") == 0 ||
            data.compare(p,12,"100755 blob ") == 0), "Switch and pull support only regular files");
    auto path = data.substr(tab+1,end-tab-1);
    auto leaf = fs::u8path(path).filename().u8string();
    std::transform(leaf.begin(),leaf.end(),leaf.begin(),[](unsigned char c){return char(std::tolower(c));});
    require(relative_file(path) && leaf != ".gitattributes" && leaf != ".gitmodules",
            "Trees with attributes, submodules or special paths require external checkout");
    checked_file(s.repo,path);
    p=end+1;
  }
}
void visible_index(Session& s) {
  auto flags=s.run({"ls-files","-v","-z"});
  for (size_t i=0;i<flags.size();) {
    auto end=flags.find('\0',i);
    require(flags[i]=='H' && end!=flags.npos, "Hidden or sparse index entries require external checkout");
    i=end+1;
  }
}
void clean_checkout(Session& s, const Request& q, const Result& r, const std::string& target) {
  require(q.editor_ready && r.entries.empty() && !fs::exists(s.repo.dir/"MERGE_HEAD") && !r.head_oid.empty(),
          "Save the scene and start from a clean working tree and index");
  require(!fs::exists(s.repo.common/"info"/"attributes"), "Repository attributes require external checkout");
  require(s.run({"--no-literal-pathspecs","ls-files","--others","--ignored","--exclude-standard",
                 "-z","--",exclude_recovery}).empty(),
          "Move ignored project files aside before switching or pulling in the editor");
  visible_index(s);
  safe_checkout_tree(s,r.head_oid);
  safe_checkout_tree(s,target);
}
Args network(Session& s, const Result& r) {
  require(github(s.repo.origin) && !r.head_oid.empty() && branch_name(r.branch),
          "A GitHub HTTPS origin and committed local branch are required");
  // This helper is a fixed installed program, with no repository-controlled command text.
  project_github::configure_cli_environment(s.env);
  auto gh=program("gh",false);
  Args args{"-c","fetch.fsckObjects=true"};
  if (!gh.empty()) args.insert(args.end(),{"-c","credential.helper=!'"+gh+"' auth git-credential"});
  return args;
}
void commit_index(Session& s,const Request& q,Result& r,Args args) {
  if (!q.paths.empty())
    require(!fs::exists(s.repo.dir/"MERGE_HEAD") && q.paths.size()<=256 &&
            std::none_of(r.entries.begin(),r.entries.end(),[](const StatusEntry& e){return e.conflicted();}),
            "Commit the full index to finish a merge, or select up to 256 staged files");
  auto lock=s.repo.dir/"index.lock";
  s.revalidate();
  exclusive_file(lock,{});
  Temporary cleanup{lock};
  // Keep the real index byte-for-byte. Ordinary Git writers are excluded by
  // its lock while Git commits either the copied index or the selected entries.
  const auto index=s.repo.dir/"index";
  const bool existing=fs::exists(index);
  if (existing) fs::copy_file(index,lock,fs::copy_options::overwrite_existing);
  Session partial=s;
  partial.env["GIT_INDEX_FILE"]=lock.u8string();
  if (!q.paths.empty() || !existing)
    partial.run({"read-tree",r.head_oid.empty() ? "--empty" : r.head_oid});
  for (const auto& path:q.paths) {
    checked_file(s.repo,path);
    auto entry=std::find_if(r.entries.begin(),r.entries.end(),[&](const StatusEntry& e){return e.path==path;});
    require(entry!=r.entries.end() && entry->index!='?' && entry->index!=' ',"Select staged files for this commit");
    if (entry->index=='D') {
      partial.run({"update-index","--force-remove","--",path});
      continue;
    }
    auto data=s.run({"ls-files","--stage","-z","--",path});
    require(data.size()==51+path.size() && data.back()=='\0' && data.substr(47,3)==" 0\t" &&
            data.substr(50,path.size())==path && oid(data.substr(7,40)), "Selected staged version is unavailable");
    partial.run({"update-index","--add","--cacheinfo",data.substr(0,6),data.substr(7,40),path});
  }
  Result current;
  status(s,current);
  if (current.snapshot!=q.snapshot) {
    r.stale=true;
    throw std::runtime_error("Staged files changed. Refresh before retrying.");
  }
  checked_index(partial);
  r.text=partial.run(std::move(args));
}
void commit_working(Session& s,const Request& q,Result& r,Args args) {
  require(!q.paths.empty() && !fs::exists(s.repo.dir/"MERGE_HEAD"),
          "Review changed files before committing");
  visible_index(s);
  std::set<std::string> eligible;
  for (const auto& e:r.entries) {
    require(!e.conflicted() && (e.index==' ' || e.index=='?'), "Review staged files first");
    eligible.insert(e.path);
  }
  for (const auto& path:q.paths) {
    require(eligible.erase(path)==1,"Select each changed file only once");
    checked_file(s.repo,path);
  }
  // A failed add or commit must leave the artist's index untouched.
  auto lock=s.repo.dir/"index.lock";
  s.revalidate();
  exclusive_file(lock,{});
  Temporary cleanup{lock};
  Session staged=s;
  staged.env["GIT_INDEX_FILE"]=lock.u8string();
  staged.run({"read-tree",r.head_oid.empty() ? "--empty" : r.head_oid});
  for (size_t first=0;first<q.paths.size();) {
    Args batch{"add","--"};
    size_t bytes=0;
    while (first<q.paths.size() && bytes<12000) {
      bytes+=q.paths[first].size()+3;
      batch.push_back(q.paths[first++]);
    }
    staged.run(std::move(batch));
  }
  checked_index(staged);
  Result current;
  status(s,current);
  if (current.snapshot!=q.snapshot) {
    r.stale=true;
    throw std::runtime_error("Files changed while preparing the commit. Review again.");
  }
  r.text=staged.run(std::move(args));
  cleanup.path.clear();
  try {
    replace_file(lock,s.repo.dir/"index");
  } catch (const std::exception&) {
    r.error="Commit saved. Index replacement failed. Inspect index.lock in Git before continuing.";
  }
}

void workspace(Session& s,const Request& q,Result& r) {
  require(q.confirmed && q.editor_ready && branch_name(r.branch) && !r.head_oid.empty() &&
          !fs::exists(s.repo.dir/"MERGE_HEAD"),"Save the scene and confirm a committed, named branch");
  visible_index(s);
  require(!fs::exists(s.repo.common/"info"/"attributes"), "Repository attributes require external checkout");
  auto ref="refs/blendity/workspaces/"+net::sha256(r.branch);
  auto saved=s.call({"rev-parse","--verify","--quiet",ref});
  auto id=line(saved.out);
  bool saving=q.operation==Op::SaveWorkspace;
  if (saving) {
    require(saved.exit_code==1 && !r.entries.empty(),"Restore the previous snapshot first or make changes");
    for (const auto& e:r.entries) {
      require(!e.conflicted(),"Resolve conflicts before saving a workspace");
      for (const auto& part:fs::u8path(e.path)) {
        auto name=part.u8string();
        std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
        require(!recovery_path(name) && name!=".gitattributes" && name!=".gitmodules",
                "Exclude recovery data and handle attributes or submodules before saving a workspace");
      }
    }
  } else {
    require(saved.exit_code==0 && oid(id) && r.entries.empty(),"Return to a clean branch with a saved workspace");
    safe_checkout_tree(s,id);
    safe_checkout_tree(s,id+"^1");
    safe_checkout_tree(s,id+"^2");
    safe_checkout_tree(s,id+"^3");
  }
  safe_checkout_tree(s,r.head_oid);
  Result current;
  status(s,current);
  require(current.snapshot==q.snapshot,"Workspace changed. Refresh and review again.");
  if (saving) {
    auto message="Blendity workspace "+r.branch;
    auto args=author_options(q, s.repo.author);
    args.insert(args.end(),{"--no-literal-pathspecs","stash","push","--include-untracked",
                            "-m",message,"--",exclude_recovery});
    s.run(std::move(args));
    // Keep the ordinary stash for independent recovery even after a successful restore.
    id=line(s.run({"rev-parse","--verify","refs/stash"}));
    require(oid(id) && line(s.run({"rev-parse",id+"^1"}))==r.head_oid &&
            line(s.run({"log","-1","--format=%s",id}))=="On "+r.branch+": "+message,
            "Verify the new stash in Git before switching branches");
    s.run({"update-ref",ref,id,std::string(40,'0')});
    Result after;
    status(s,after);
    require(after.entries.empty(),"Snapshot saved in Git. Review remaining files before switching.");
    r.text="Workspace saved on "+r.branch;
  } else {
    auto applied=s.call({"-c","merge.default=binary","stash","apply","--index",id});
    require(applied.exit_code==0,"Restore stopped. Snapshot retained. Review conflicts before retrying.");
    s.run({"update-ref","-d",ref,id});
    r.text="Workspace restored. A backup remains in Git stash.";
  }
}

const BranchInfo& selected_branch(const Request& q, const Result& r, bool switching) {
  const auto selected = std::find_if(r.branches.begin(), r.branches.end(), [&](const BranchInfo& b) {
    return b.remote == q.remote_branch && b.name == q.branch && (!switching || b.selectable);
  });
  require(selected != r.branches.end(), "Select an available local or cached origin branch");
  return *selected;
}

std::string merge_target(Session& s, const Request& q, const Result& r) {
  require(!r.branch.empty(), "Switch to a named branch before merging");
  auto destination = r.branch;
  std::transform(destination.begin(), destination.end(), destination.begin(),
                 [](unsigned char c) { return char(std::tolower(c)); });
  require(destination != "main" && destination != "master",
          "Merge to the protected branch through your normal Git review workflow");
  const auto tip = selected_branch(q, r, false).oid;
  const auto already_merged = s.call({"merge-base", "--is-ancestor", tip, r.head_oid});
  require(already_merged.exit_code <= 1, "Cannot compare branch histories");
  if (already_merged.exit_code == 0) return r.head_oid;
  const auto fast_forward = s.call({"merge-base", "--is-ancestor", r.head_oid, tip});
  require(fast_forward.exit_code <= 1, "Cannot compare branch histories");
  require(fast_forward.exit_code == 0, "Branches have divergent history. Merge in Git and refresh Blendity.");
  return tip;
}

std::string asset_delta(Session& s, const std::string& before, const std::string& after) {
  if (before == after) return {};
  return s.run({"diff", "--name-status", "-z", "--no-renames", "--no-ext-diff",
                "--no-textconv", before, after, "--"});
}

void require_branch_tip(const Request& q, Result& r, const std::string& target) {
  if (!q.expected_branch_tip.empty() && q.expected_branch_tip != target) {
    r.stale = true;
    throw std::runtime_error("Branch target moved. Refresh and review before retrying.");
  }
}

void preview_branch(Session& s, const Request& q, Result& r) {
  require(!r.head_oid.empty(), "Commit the project before reviewing branch actions");
  auto target = r.head_oid;
  if (q.branch_action == Op::CreateBranch) {
    require(branch_name(q.branch), "Invalid branch name");
    s.run({"check-ref-format", "refs/heads/"+q.branch});
    for (const auto& b : r.branches) {
      if (b.remote) continue;
      require(b.name != q.branch && b.name.rfind(q.branch+"/", 0) != 0 &&
              q.branch.rfind(b.name+"/", 0) != 0, "A local branch already uses this name");
    }
  } else {
    require(r.entries.empty() && !fs::exists(s.repo.dir/"MERGE_HEAD"),
            "Commit or set aside project changes before switching or merging");
    if (q.branch_action == Op::SwitchBranch) target = selected_branch(q, r, true).oid;
    else if (q.branch_action == Op::MergeBranch) target = merge_target(s, q, r);
    else throw std::runtime_error("Invalid branch preview operation");
  }
  r.branch_target_oid = target;
  r.text = asset_delta(s, r.head_oid, target);
  Result current;
  status(s, current);
  if (r.snapshot != current.snapshot) {
    r.stale = true;
    throw std::runtime_error("Project changed while reviewing branch assets. Refresh and try again.");
  }
}

void load_tracking(Session& s, Result& r) {
  const auto data = s.run({"for-each-ref", "--format=%(refname) %(upstream:track,nobracket)",
                           "refs/heads"});
  std::map<std::string, std::pair<unsigned, unsigned>> counts;
  std::istringstream rows(data);
  for (std::string row; std::getline(rows, row);) {
    const auto space = row.find(' ');
    if (space == row.npos || space < 11) continue;
    const auto track = std::string_view(row).substr(space + 1);
    if (track == "gone") continue;
    std::pair<unsigned, unsigned> pair{};
    std::istringstream fields{std::string(track)};
    for (std::string word; fields >> word;) {
      if (word == "ahead") fields >> pair.first;
      if (word == "behind") fields >> pair.second;
    }
    counts.emplace(row.substr(11, space - 11), pair);
  }
  for (auto& branch : r.branches) {
    if (branch.upstream.empty() || branch.remote) continue;
    if (const auto count = counts.find(branch.name); count != counts.end()) branch.tracking = count->second;
  }
}

#include "../scene/git_partial.inl"

#include "git_stage.inl"

void perform(Session& s, const Request& q, Result& r) {
  if (q.operation == Op::Status || q.operation == Op::Inventory) {
    load_tracking(s, r);
    std::string raw;
    if (q.operation == Op::Inventory)
      raw = s.run({"ls-files","--others","--ignored","--exclude-standard","-z"});
    raw += s.run({"ls-files","--cached","--ignored","--exclude-standard","-z"});
    for (size_t p=0;p<raw.size();) {
      auto end=raw.find('\0',p);
      require(end!=raw.npos && end>p, "Incomplete ignored path list");
      r.ignored_paths.push_back(raw.substr(p,end-p));
      p=end+1;
    }
    return;
  }
  if ((writer(q.operation) || q.operation == Op::PreviewBranch) && (q.snapshot.empty() || q.snapshot != r.snapshot)) {
    r.stale = true;
    throw std::runtime_error("Project changed. Refresh and review before retrying.");
  }
  if (!q.partial_index.empty() || !q.partial_saved.empty() || !q.partial_candidate.empty()) {
    require(q.operation == Op::Stage && !q.partial_candidate.empty(),
            "Review the complete partial scene before staging");
    stage_partial(s, q, r);
    return;
  }
  Args args;
  switch (q.operation) {
    case Op::History:
      if (r.head_oid.empty()) return;
      args = {"log","-50","--no-show-signature","--format=%h %ad %s","--date=short","HEAD","--"}; break;
    case Op::PreviewBranch:
      preview_branch(s, q, r);
      return;
    case Op::BranchDelta:
      require(oid(q.expected_head) && oid(r.head_oid), "Both branch commits are required");
      r.branch_target_oid = r.head_oid;
      require_branch_tip(q, r, r.head_oid);
      r.text = asset_delta(s, q.expected_head, r.head_oid);
      if (line(s.run({"rev-parse", "--verify", "HEAD"})) != r.head_oid) {
        r.stale = true;
        throw std::runtime_error("HEAD moved while reading the branch diff. Refresh and try again.");
      }
      return;
    case Op::Branches:
      for (const auto& b : r.branches) if (!b.remote) r.text += b.name + "\n";
      return;
    case Op::Manifest: {
      require(!r.head_oid.empty(), "Commit the project before publication");
      auto data = s.run({"ls-tree","-r","-z",r.head_oid});
      r.initial_publish_safe=line(s.run({"rev-list","--parents","-1",r.head_oid}))==r.head_oid;
      for (size_t p=0; p<data.size();) {
        auto end=data.find('\0',p);
        require(end!=data.npos, "Incomplete manifest");
        auto tab=data.find('\t',p);
        require(tab<end && r.tracked_paths.size()<50000,"Incomplete or oversized manifest");
        auto path=data.substr(tab+1,end-tab-1);
        if (!relative_file(path) || (data.compare(p,12,"100644 blob ") && data.compare(p,12,"100755 blob ")))
          r.initial_publish_safe=false;
        r.tracked_paths.push_back(std::move(path));
        p=end+1;
      }
      return;
    }
    case Op::Diff:
      checked_file(s.repo,q.path);
      if (!q.paths.empty()) {
        constexpr size_t limit = 8 * 1024 * 1024;
        auto blob = [&](Version& v, const std::string& rev) {
          auto resolved = s.call({"rev-parse","--verify","--quiet",rev});
          if (resolved.exit_code) return;
          v.oid = line(resolved.out);
          if (!oid(v.oid) || line(s.run({"cat-file","-t",v.oid})) != "blob") return;
          v.present = true;
          v.size = std::stoull(line(s.run({"cat-file","-s",v.oid})));
          v.metadata_only = v.size > limit;
          if (!v.metadata_only) {
            v.bytes = s.run({"cat-file","blob",v.oid});
            require(v.bytes.size() == v.size, "Incomplete preview");
          }
        };
        if (q.staged) {
          if (!r.head_oid.empty()) blob(r.local,r.head_oid + ":" + q.path);
          blob(r.incoming,":" + q.path);
        } else {
          blob(r.local,":" + q.path);
          const auto file = s.repo.root / fs::u8path(q.path);
          if (fs::is_regular_file(file)) {
            r.incoming.present = true;
            r.incoming.size = fs::file_size(file);
            r.incoming.metadata_only = r.incoming.size > limit;
            if (!r.incoming.metadata_only) r.incoming.bytes = read(file,limit);
          }
        }
        if (r.local.metadata_only || r.incoming.metadata_only) {
          r.text = "File exceeds the visual preview limit.";
          return;
        }
      }
      args = {"diff","--no-ext-diff","--no-textconv","--ignore-submodules=all"};
      if (q.staged) args.push_back("--cached");
      args.insert(args.end(),{"--",q.path}); break;
    case Op::Stage:
    case Op::Unstage:
      require(!q.paths.empty(), "Select files first");
      if (q.operation == Op::Stage) args = {"add","--"};
      else if (r.head_oid.empty()) args = {"rm","--cached","--"};
      else args = {"restore","--staged","--"};
      for (const auto& name : q.paths) {
        checked_file(s.repo,name);
        auto entry = std::find_if(r.entries.begin(), r.entries.end(), [&](const StatusEntry& e){return e.path==name;});
        require(entry != r.entries.end() && !entry->conflicted(), "Select a changed, non-conflicting file");
        args.push_back(name);
      }
      if (q.operation == Op::Unstage && r.head_oid.empty() && unstage_initial(s, q, r)) return;
      break;
    case Op::Commit:
      require(!q.message.empty() && q.message.find('\0') == q.message.npos, "Enter a commit message");
      args=author_options(q, s.repo.author);
      args.insert(args.end(),{"-c","core.abbrev=40","commit","--no-gpg-sign","--no-verify",
                              "--cleanup=verbatim","-m",q.message});
      if (q.auto_stage) commit_working(s,q,r,std::move(args));
      else commit_index(s,q,r,std::move(args));
      return;
    case Op::SaveWorkspace:
    case Op::RestoreWorkspace:
      workspace(s,q,r);
      return;
    case Op::CreateBranch:
      require(branch_name(q.branch), "Invalid branch name");
      require_branch_tip(q, r, r.head_oid);
      args = {"branch","--no-track",q.branch,"HEAD"}; break;
    case Op::AttachRemote:
      require(q.confirmed && github(q.origin_url) && !r.head_oid.empty() && q.expected_head==r.head_oid &&
              s.run({"remote"}).empty(), "Confirm a new GitHub HTTPS origin for this exact HEAD");
      args = {"remote","add","origin",q.origin_url}; break;
    case Op::Fetch:
    case Op::Push: {
      args = network(s,r);
      auto ref="refs/heads/"+r.branch;
      if (q.operation == Op::Push) {
        require(q.confirmed, "Confirm the branch and GitHub push destination");
        if (!q.expected_head.empty())
          require(q.expected_head==r.head_oid && q.branch==r.branch && q.origin_url==r.origin_url,
                  "Push target changed. Review the branch and destination again.");
        if (q.verified_account) {
          const auto &account = *q.verified_account;
          require(account.valid(),
                  "Check the GitHub account and review the push again.");
          // Ask the CLI helper for the reviewed user even if the active login changes after review.
          args.insert(args.end(), {"-c", "credential.username=" + account.login});
        }
        args.insert(args.end(),{"push","--no-verify","--recurse-submodules=no","--",r.origin_url,r.head_oid+":"+ref});
      } else {
        args.insert(args.end(),{"fetch","--no-tags","--no-recurse-submodules","--",r.origin_url,
                                ref+":refs/remotes/origin/"+r.branch});
      }
      break;
    }
    case Op::SwitchBranch: {
      const auto& selected = selected_branch(q, r, true);
      require_branch_tip(q, r, selected.oid);
      clean_checkout(s,q,r,selected.oid);
      args={"switch","--no-guess","--no-overwrite-ignore","--no-recurse-submodules"};
      if (q.remote_branch)
        args.insert(args.end(),{"--track","-c",q.branch,"refs/remotes/origin/"+q.branch});
      else args.push_back(q.branch);
      break;
    }
    case Op::MergeBranch: {
      require(q.confirmed && !q.expected_branch_tip.empty(), "Review and confirm the branch merge");
      const auto target = merge_target(s, q, r);
      require_branch_tip(q, r, target);
      clean_checkout(s, q, r, target);
      args = {"merge", "--ff-only", "--no-overwrite-ignore", target};
      break;
    }
    case Op::PullFastForward:
    case Op::PullMerge: {
      require(branch_name(r.branch) && !r.origin_url.empty(), "Fetch this GitHub branch first");
      auto target=line(s.run({"rev-parse","--verify","refs/remotes/origin/"+r.branch+"^{commit}"}));
      require(oid(target),"Fetch this branch first");
      clean_checkout(s,q,r,target);
      if (q.operation == Op::PullFastForward) args={"merge","--ff-only","--no-overwrite-ignore",target};
      else {
        require(q.confirmed, "Confirm merging the fetched branch");
        auto base=line(s.run({"merge-base",r.head_oid,target}));
        require(oid(base),"Unrelated histories require external handling");
        safe_checkout_tree(s,base);
        // No text auto-merge of concurrent scene edits. Leave the merge open for review.
        args=author_options(q, s.repo.author);
        args.insert(args.end(),{"-c","merge.default=binary","merge","--no-edit","--no-commit","--no-overwrite-ignore",target});
      }
      break;
    }
    case Op::ConflictVersions: {
      versions(s,q,r);
      Result current;
      status(s,current);
      if (current.snapshot!=r.snapshot) {
        r.base=r.local=r.incoming={};
        r.stale=true;
        throw std::runtime_error("Conflict versions changed. Refresh before reviewing them.");
      }
      return;
    }
    case Op::Resolve: resolve(s,q,r); return;
    default: throw std::runtime_error("This operation requires external Git until its safety checks are verified");
  }
  if (writer(q.operation)) {
    Result current;
    status(s,current);
    if (current.snapshot!=q.snapshot) {
      r.stale=true;
      throw std::runtime_error("Project changed during preflight. Refresh before retrying.");
    }
  }
  if (q.operation==Op::PullMerge) {
    auto merged=s.call(std::move(args));
    if (merged.exit_code==1 && fs::exists(s.repo.dir/"MERGE_HEAD")) {
      status(s,r);
      require(std::any_of(r.entries.begin(),r.entries.end(),[](const StatusEntry& e){return e.conflicted();}),
              "Merge stopped. Inspect repository state before retrying.");
      r.text="Merge paused. Review and resolve conflicting files.";
      return;
    }
    if (merged.exit_code) throw std::runtime_error(merged.err.empty() ? "Git rejected the merge" : merged.err);
    r.text=merged.out;
    return;
  }
  if (q.operation == Op::Push && q.verified_account) {
    auto pushed = s.call(std::move(args));
    require(!pushed.exit_code,
            "Check the selected account in GitHub, refresh branch status and review write access before retrying.");
    r.text = std::move(pushed.out);
    return;
  }
  r.text = s.run(std::move(args));
}
}  // namespace

Result execute(const Request& q, const std::atomic<bool>* cancel, Runner runner) {
  static std::mutex gate;
  std::lock_guard<std::mutex> lock(gate);
  Result r;
  try {
    Session s{locate(q.root),runner ? std::move(runner) : installed,cancel};
    if (s.repo.common.empty()) {
      for (auto p = s.repo.root.parent_path(); !p.empty(); p = p.parent_path()) {
        require(!fs::exists(p / ".git"), "Project is inside another repository");
        if (p == p.parent_path()) break;
      }
      require(q.operation == Op::Status || q.operation == Op::Init || q.operation == Op::PreviewSetup ||
              q.operation == Op::ApplySetup, "Initialize this project first");
      if (q.operation == Op::Init) s.run({"init","--template=","--initial-branch=main"});
      if (q.operation == Op::PreviewSetup || q.operation == Op::ApplySetup) setup(s,q,r);
    } else {
      r.has_repository = true;
      inspect_layout(s.repo,cancel);
      inspect_config(s.repo);
      if (q.operation == Op::HistoryGraph) history_graph(s,q,r);
      else {
        status(s,r);
        if (q.operation == Op::PreviewSetup || q.operation == Op::ApplySetup) setup(s,q,r);
        else perform(s,q,r);
        if (q.operation==Op::Commit) {
          // The commit succeeded. An interrupted refresh must never trigger another commit.
          const auto actual=committed_oid(r);
          r.head_oid.clear();
          r.snapshot.clear();
          if (!r.error.empty()) { r.ok=true; return r; }
          try {
            Result refreshed;
            if (!actual.empty()) status(s,refreshed);
            if (!actual.empty() && refreshed.head_oid==actual && refreshed.branch==r.branch) {
              r.head_oid=actual;
              r.snapshot=refreshed.snapshot;
            } else {
              r.error="Commit saved. Could not verify the current branch points to that commit.";
            }
          } catch (const std::exception&) {
            r.error="Commit saved. Refresh to inspect the committed revision.";
          }
        }
      }
    }
    r.ok = true;
  } catch (const std::exception& e) { r.error = e.what(); }
  return r;
}

}  // namespace bl::project_git
