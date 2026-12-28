#include "OWFiles.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

namespace OnlyWorlds {
namespace OWFiles {

namespace {
// UTF-8 in and out of a path, in C++17 (build.cmd) and C++20 (the Unreal module: 5.8 builds no module as C++17),
// where u8path is deprecated and u8string() returns std::u8string.
#if defined(__cpp_char8_t)
fs::path P(const std::string& utf8) {
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
}
std::string U8(const fs::path& p) {
    std::u8string s = p.u8string();
    return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}
#else
fs::path P(const std::string& utf8) { return fs::u8path(utf8); }
std::string U8(const fs::path& p) { return p.u8string(); }
#endif

// The path the disk is asked by. Windows' plain paths end at 259 characters for a file and 247 for a folder, unless the
// program carries the long-path mark (Unreal's do) and the machine's LongPathsEnabled is on (Windows' default is off): past
// them a file does not open and counts as none, and no folder is made. The form that starts with \\?\ has no limit, and is
// taken as written: absolute, no "..", every separator a backslash. A short path is asked as it was given, but for `within`:
// a folder that is walked, whose names may pass the limit where its own path doesn't.
fs::path D(const std::string& utf8, bool within = false) {
    fs::path p = P(utf8);
#ifdef _WIN32
    if (utf8.empty()) return p;  // no path, never the working folder
    std::error_code ec;
    fs::path full = fs::absolute(p, ec);
    if (ec) return p;
    const std::wstring given = full.native();
    if (given.rfind(L"\\\\?\\", 0) == 0 || given.rfind(L"\\\\.\\", 0) == 0) return p;
    const std::wstring w = full.lexically_normal().make_preferred().native();
    if (!within && w.size() < 248) return p;
    return w.rfind(L"\\\\", 0) == 0 ? fs::path(L"\\\\?\\UNC\\" + w.substr(2)) : fs::path(L"\\\\?\\" + w);
#else
    (void)within;
    return p;
#endif
}

// The one place that says what a link is. MSVC's library answers these two for exactly two reparse tags, the symbolic
// link's and the mount point's, and calls every other reparse point the file or folder it is.
bool IsLinkType(fs::file_type type) {
#if defined(_MSC_VER)
    if (type == fs::file_type::junction) return true;
#endif
    return type == fs::file_type::symlink;
}
}  // namespace

bool Read(const std::string& path, OWBytes& out) {
    out.clear();
#ifdef _WIN32
    FILE* f = nullptr;
    if (_wfopen_s(&f, D(path).c_str(), L"rb") != 0) f = nullptr;
#else
    FILE* f = std::fopen(D(path).c_str(), "rb");
#endif
    if (!f) return false;
    bool ok = true;
    if (std::fseek(f, 0, SEEK_END) == 0) {
#ifdef _WIN32
        long long size = _ftelli64(f);
#else
        long long size = ftello(f);
#endif
        if (size < 0 || std::fseek(f, 0, SEEK_SET) != 0) {
            ok = false;
        } else {
            out.resize(static_cast<size_t>(size));
            if (size > 0 && std::fread(out.data(), 1, out.size(), f) != out.size()) ok = false;
        }
    } else {
        ok = false;
    }
    std::fclose(f);
    if (!ok) out.clear();
    return ok;
}

bool MakeDirs(const std::string& dir) {
    std::error_code ec;
    fs::create_directories(D(dir), ec);
    return fs::is_directory(D(dir), ec);
}

bool Write(const std::string& path, const OWBytes& data, bool make_dirs) {
    fs::path p = D(path);
    std::error_code ec;
    if (make_dirs && p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
#ifdef _WIN32
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"wb") != 0) f = nullptr;
#else
    FILE* f = std::fopen(p.c_str(), "wb");
#endif
    if (!f) return false;
    bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
    return std::fclose(f) == 0 && ok;
}

bool IsFile(const std::string& path) {
    std::error_code ec;
    return fs::is_regular_file(D(path), ec);
}

bool IsDir(const std::string& path) {
    std::error_code ec;
    return fs::is_directory(D(path), ec);
}

bool IsLink(const std::string& path) {
    std::error_code ec;
    return IsLinkType(fs::symlink_status(D(path), ec).type());
}

Entries Look(const std::string& dir) {
    Entries out;
    std::error_code ec;
    for (fs::directory_iterator it(D(dir, true), ec), end; !ec && it != end; it.increment(ec)) {
        // What the listing itself says of the entry: an ordinary one costs no call of its own.
        std::error_code e2;
        std::vector<std::string>* into = nullptr;
        if (IsLinkType(it->symlink_status(e2).type())) into = &out.links;
        else if (it->is_directory(e2)) into = &out.dirs;
        else if (it->is_regular_file(e2)) into = &out.files;
        if (into) into->push_back(U8(it->path().filename()));
    }
    for (std::vector<std::string>* names : {&out.files, &out.dirs, &out.links}) std::sort(names->begin(), names->end());
    return out;
}

std::vector<std::string> List(const std::string& dir, bool dirs) {
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(D(dir, true), ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        bool is_dir = it->is_directory(e2);
        if (is_dir == dirs && (dirs || it->is_regular_file(e2))) out.push_back(U8(it->path().filename()));
    }
    std::sort(out.begin(), out.end());  // std::string orders by unsigned bytes: UTF-8 byte order
    return out;
}

bool RemoveTree(const std::string& dir) {
    std::error_code ec;
    fs::remove_all(D(dir, true), ec);
    return !fs::exists(D(dir), ec);
}

bool Remove(const std::string& path) {
    std::error_code ec;
    if (!fs::is_regular_file(D(path), ec)) return false;
    fs::remove(D(path), ec);
    return !ec && !fs::exists(D(path), ec);
}

bool Move(const std::string& from, const std::string& to) {
    std::error_code ec;
    if (fs::exists(D(to), ec)) return false;
    fs::rename(D(from), D(to), ec);
    return !ec;
}

std::string Absolute(const std::string& path) {
    std::error_code ec;
    fs::path p = fs::absolute(P(path), ec).lexically_normal();
    std::string s = U8(p);
    std::replace(s.begin(), s.end(), '\\', '/');
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    return s;
}

std::string LastSegment(const std::string& path) {
    std::string s = path;
    std::replace(s.begin(), s.end(), '\\', '/');
    while (!s.empty() && s.back() == '/') s.pop_back();
    size_t at = s.rfind('/');
    return at == std::string::npos ? s : s.substr(at + 1);
}

}  // namespace OWFiles
}  // namespace OnlyWorlds
