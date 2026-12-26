// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>

namespace bl::transaction {

using Record = std::map<std::string, std::variant<std::nullptr_t, std::int64_t, std::string>>;
using Shot = std::map<std::string, Record>;
namespace fs = std::filesystem;

namespace detail {

// Only flat objects with visible ASCII string values, nonnegative integers
// and null. Do not round sequence numbers through a floating point parser.
class Reader {
    std::string_view input;

    static void check(bool ok)
    {
        if (!ok) throw std::runtime_error("Invalid capture JSON");
    }

    bool take(char c)
    {
        const auto pos = input.find_first_not_of(" \r\n\t");
        if (pos == input.npos || input[pos] != c) return false;
        input.remove_prefix(pos + 1);
        return true;
    }

    char next()
    {
        check(!input.empty());
        const char c = input.front();
        input.remove_prefix(1);
        return c;
    }

    std::string text()
    {
        check(take('"'));
        std::string s;
        for (char c = next(); c != '"'; c = next()) {
            if (c == '\\') {
                c = next();
                if (c == 'u') {
                    unsigned code = 0;
                    check(input.size() >= 4);
                    const auto end = input.data() + 4;
                    const auto result = std::from_chars(input.data(), end, code, 16);
                    check(result.ptr == end && code <= 126);
                    input.remove_prefix(4);
                    c = static_cast<char>(code);
                } else {
                    check(c == '"' || c == '\\' || c == '/');
                }
            }
            check(c >= 33 && c <= 126 && s.size() < 128);
            s += c;
        }
        check(!s.empty());
        return s;
    }

    Record::mapped_type value()
    {
        const auto pos = input.find_first_not_of(" \r\n\t");
        check(pos != input.npos);
        input.remove_prefix(pos);
        if (input.front() == '"') return text();
        if (input.substr(0, 4) == "null") {
            input.remove_prefix(4);
            return nullptr;
        }
        check(input.front() >= '0' && input.front() <= '9');
        std::int64_t n;
        const auto r = std::from_chars(input.data(), input.data() + input.size(), n);
        check(r.ec == std::errc{} && (input.front() != '0' || r.ptr == input.data() + 1));
        input.remove_prefix(r.ptr - input.data());
        return n;
    }

public:
    explicit Reader(std::string_view data) : input(data) {}

    Record parse()
    {
        Record record;
        check(take('{'));
        do {
            auto name = text();
            check(take(':'));
            check(record.emplace(name, value()).second);
        } while (take(','));
        check(take('}') && input.find_first_not_of(" \r\n\t") == input.npos);
        return record;
    }
};

inline bool id(const std::string &s)
{
    return !s.empty() && s.size() <= 128 &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= 33 && c <= 126; });
}

inline bool hex(const std::string &s, size_t length)
{
    return s.size() == length && s.find_first_not_of("0123456789abcdef") == s.npos;
}

inline std::string quote(const std::string &s)
{
    if (!id(s)) throw std::runtime_error("Invalid capture identifier");
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + '"';
}

inline const std::string &str(const Record &r, const char *name)
{
    return std::get<std::string>(r.at(name));
}

inline std::int64_t num(const Record &r, const char *name)
{
    return std::get<std::int64_t>(r.at(name));
}

inline bool binding(const Record &p)
{
    const auto tick = num(p, "tick");
    return p.size() == 13 && num(p, "version") == 1 && hex(str(p, "capture_id"), 32) &&
           str(p, "scene") == "mansion" && id(str(p, "revision")) && id(str(p, "session")) &&
           id(str(p, "camera")) && num(p, "sequence") > 0 && (tick == 0 || tick == 66) &&
           num(p, "rate_num") == 60 && num(p, "rate_den") == 1 &&
           num(p, "time_us") == (tick == 0 ? 0 : 1100000) &&
           str(p, "eye") == "Mono" && str(p, "policy") == "center1-ev0-v1";
}

} // namespace detail

inline bool valid(const Record &r, const std::string &phase, const Record &prepare)
{
    using namespace detail;
    try {
        if (!binding(prepare)) return false;
        if (phase == "prepare" || phase == "ready" || phase == "capture" ||
            phase == "complete" || phase == "ack") return r == prepare;
        const bool sender = phase == "sender";
        if (!sender && phase != "receiver") return false;
        for (const auto &field : prepare)
            if (r.at(field.first) != field.second) return false;
        return r.size() == prepare.size() + 11 &&
               id(str(r, "state_before")) && str(r, "state_before") == str(r, "state_after") &&
               hex(str(r, "linear_sha256"), 64) && hex(str(r, "display_sha256"), 64) &&
               num(r, "evaluated_tick") == num(prepare, "tick") &&
               num(r, "shader_time_us") == num(prepare, "time_us") && num(r, "samples") == 1 &&
               str(r, "algorithm") == (sender ? "path-center" : "urp-center") &&
               (sender ? num(r, "seed") == 1 : std::holds_alternative<std::nullptr_t>(r.at("seed"))) &&
               num(r, "exposure_ev") == 0 && str(r, "view") == "Standard-sRGB";
    } catch (const std::out_of_range &) {
        return false;
    } catch (const std::bad_variant_access &) {
        return false;
    }
}

inline std::string encode(const Record &r)
{
    std::string out = "{";
    for (const auto &[key, value] : r) {
        if (out.size() > 1) out += ',';
        out += detail::quote(key) + ':';
        if (auto s = std::get_if<std::string>(&value)) out += detail::quote(*s);
        else if (auto n = std::get_if<std::int64_t>(&value)) out += std::to_string(*n);
        else out += "null";
    }
    return out + '}';
}

inline Record read(const fs::path &path)
{
    if (!fs::is_regular_file(fs::symlink_status(path)))
        throw std::runtime_error("Expected regular capture record");
    std::ifstream file(path, std::ios::binary);
    std::array<char, 16385> data;
    file.read(data.data(), data.size());
    if (!file.eof() || file.bad() || file.gcount() >= 16385)
        throw std::runtime_error("Unreadable or oversized capture record");
    return detail::Reader({data.data(), static_cast<size_t>(file.gcount())}).parse();
}

inline void check_folder(const fs::path &folder)
{
    if (!fs::is_directory(fs::symlink_status(folder)))
        throw std::runtime_error("Expected capture directory");
    for (const char *name : {"pilot.abort", "sender.abort", "receiver.abort"})
        if (fs::exists(fs::symlink_status(folder / name)))
            throw std::runtime_error("Aborted capture");
}

inline Shot validate_shot(fs::path folder)
{
    // Match pathlib for trailing separators and dot components without resolving links.
    while (folder.has_relative_path() && (folder.filename().empty() || folder.filename() == "."))
        folder = folder.parent_path();
    check_folder(folder);
    Shot shot;
    for (std::string phase : {"prepare", "ready", "capture", "sender", "receiver", "complete", "ack"}) {
        shot[phase] = read(folder / (phase + ".json"));
        if (!valid(shot.at(phase), phase, shot.at("prepare")))
            throw std::runtime_error("Invalid capture phase " + phase);
    }
    if (folder.filename() != std::to_string(detail::num(shot.at("prepare"), "tick")))
        throw std::runtime_error("Wrong capture tick");
    return shot;
}

inline std::array<Shot, 2> validate_run(const fs::path &root)
{
    check_folder(root);
    std::array<Shot, 2> shots{validate_shot(root / "0"), validate_shot(root / "66")};
    const auto &a = shots[0].at("prepare"), &b = shots[1].at("prepare");
    if (a.at("session") != b.at("session") || a.at("camera") != b.at("camera") ||
        a.at("capture_id") == b.at("capture_id") || a.at("revision") == b.at("revision") ||
        detail::num(a, "sequence") >= detail::num(b, "sequence"))
        throw std::runtime_error("Inconsistent capture run");
    return shots;
}

} // namespace bl::transaction
