#include "OWWorldArchive.h"
#include "OWLinksIn.h"
#include "OWShareMedia.h"
#include "OWUnicode.h"
#include "OWWorld.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <set>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

namespace OnlyWorlds {
namespace OWWorldArchive {

const char* const MediaType = "application/vnd.onlyworlds.world+zip";
const char* const Marker = "mimetype";
const char* const Extension = "owworld";
const char* const Reasons[13] = {"unsafe_path", "too_big", "too_many", "not_a_world", "more_than_one", "not_openable",
                                 "duplicate",   "collision", "link",   "method",      "name",          "marker",
                                 "name_case"};

namespace {

const char* const World = "world.json";
constexpr uint32_t SIfReg = 0x8000;
constexpr uint32_t SIfDir = 0x4000;

std::vector<std::string> Split(const std::string& s) {
    std::vector<std::string> out;
    size_t a = 0;
    while (true) {
        size_t b = s.find('/', a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) return out;
        a = b + 1;
    }
}

bool EndsWith(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

bool StartsWith(const std::string& s, const std::string& head) { return s.compare(0, head.size(), head) == 0; }

std::string RStripSlash(std::string s) {
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}

// A name for a message: printable ASCII as itself, anything else as \xNN.
std::string Show(const std::string& s) {
    static const char* d = "0123456789abcdef";
    std::string out = "'";
    for (unsigned char c : s) {
        if (c >= 0x20 && c < 0x7F && c != '\\' && c != '\'') {
            out.push_back(static_cast<char>(c));
        } else {
            out += "\\x";
            out.push_back(d[c >> 4]);
            out.push_back(d[c & 15]);
        }
    }
    return out + "'";
}

// Whether `rel` sits under a folder whose name starts with a dot, at any depth (its last segment, the file, not
// counted). The names are already plain paths: OW-16 refused a segment that is exactly "." or "..".
bool UnderADotFolder(const std::string& rel) {
    size_t start = 0;
    for (size_t slash = rel.find('/'); slash != std::string::npos; slash = rel.find('/', start)) {
        if (slash > start && rel[start] == '.') return true;
        start = slash + 1;
    }
    return false;
}

OWArchiveRead& Refuse(OWArchiveRead& r, const char* reason, std::string message) {
    r.ok = false;
    r.reason = reason;
    r.message = std::move(message);
    r.files.clear();
    r.world = OWJsonValue();
    return r;
}

bool IsReserved(const std::string& seg) {
    // The base before the first dot, upper-cased as ASCII (the reserved names are ASCII).
    std::string base = seg.substr(0, seg.find('.'));
    for (char& c : base)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    static const std::set<std::string> reserved = {"CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2", "COM3", "COM4",
                                                   "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3",
                                                   "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    return reserved.count(base) > 0;
}

}  // namespace

namespace {

// OW-18: why two of `names` (entry names, a folder's ending in "/"), or two folders above them, are one name after
// folding (NFC, then simple case folding), or "". Read and EntryNamesFault both ask it.
std::string CollisionFault(const std::vector<std::string>& names) {
    std::unordered_set<std::string> prefixes;
    std::unordered_map<std::string, std::string> folded;
    for (const std::string& name : names) {
        std::string prefix;
        for (const std::string& seg : Split(RStripSlash(name))) {
            prefix = prefix.empty() ? seg : prefix + "/" + seg;
            if (!prefixes.insert(prefix).second) continue;
            std::string key = OWUnicode::Fold(prefix);
            auto it = folded.find(key);
            if (it != folded.end()) return "names collide after NFC and case folding: " + Show(it->second) + ", " + Show(prefix);
            folded.emplace(std::move(key), prefix);
        }
    }
    return "";
}

// OW-19: why a path among `file_names` is also a folder above another of them, or "".
std::string FileAndFolderFault(const std::vector<std::string>& file_names) {
    std::unordered_set<std::string> names(file_names.begin(), file_names.end());
    for (const std::string& name : file_names) {
        std::string prefix;
        std::vector<std::string> segs = Split(name);
        for (size_t i = 0; i + 1 < segs.size(); ++i) {
            prefix = i == 0 ? segs[i] : prefix + "/" + segs[i];
            if (names.count(prefix)) return Show(prefix) + " is a file and a folder";
        }
    }
    return "";
}

}  // namespace

bool IsJunk(const std::string& path) {
    for (const std::string& seg : Split(path))
        if (seg == "__MACOSX" || seg == ".DS_Store" || seg == "Thumbs.db") return true;
    return false;
}

std::string PathFault(const std::string& name) {
    if (name.find('\\') != std::string::npos) return "holds a backslash";
    if (!name.empty() && name[0] == '/') return "is absolute";
    if (name.size() >= 2 && name[1] == ':' &&
        ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= 'a' && name[0] <= 'z')))
        return "names a drive";
    for (const std::string& seg : Split(name))
        if (seg.empty() || seg == "." || seg == "..") return "has an empty, '.' or '..' segment";
    return "";
}

std::string SegmentFault(const std::string& seg) {
    const std::u32string cps = OWUnicode::Decode(seg);
    // Half of a surrogate pair, alone (held as WTF-8, OWUnicode.h): a name that is not well-formed Unicode, which no
    // archive name (UTF-8) can carry; written out it would become another name (U+FFFD). First, as the TypeScript SDK
    // asks it. A whole pair is one code point here, so any surrogate code point is a lone half.
    for (char32_t c : cps)
        if (c >= 0xD800 && c <= 0xDFFF) return "is not well-formed Unicode: it holds half of a surrogate pair";
    for (char32_t c : cps) {
        // General category Cc (U+0000..U+001F, U+007F..U+009F), or one of <>:"|?*
        if (c < 0x20 || (c >= 0x7F && c <= 0x9F) || (c < 0x80 && std::string("<>:\"|?*").find(static_cast<char>(c)) != std::string::npos))
            return "holds a reserved or control character";
    }
    if (!seg.empty() && (seg.back() == '.' || seg.back() == ' ')) return "ends in a dot or a space";
    if (IsReserved(seg)) return "is a Windows device name";
    return "";
}

std::string NameFault(const std::string& name) {
    for (const std::string& seg : Split(name))
        if (std::string fault = SegmentFault(seg); !fault.empty()) return "segment " + Show(seg) + " " + fault;
    return "";
}

std::string EntryNamesFault(const std::vector<std::string>& names, std::string& reason) {
    std::unordered_set<std::string> seen;
    for (const std::string& name : names) {
        if (std::string fault = PathFault(name); !fault.empty()) {
            reason = "unsafe_path";
            return "entry " + Show(name) + " " + fault;
        }
        if (std::string fault = NameFault(name); !fault.empty()) {
            reason = "name";
            return "entry " + Show(name) + ": " + fault;
        }
        if (!seen.insert(name).second) {
            reason = "unsafe_path";  // the TypeScript SDK's writeWorldFile's cause; a reader answers duplicate
            return "entry " + Show(name) + " is listed twice";
        }
    }
    if (std::string why = CollisionFault(names); !why.empty()) {
        reason = "collision";
        return why;
    }
    if (std::string why = FileAndFolderFault(names); !why.empty()) {
        reason = "unsafe_path";
        return why;
    }
    reason.clear();
    return "";
}

OWArchiveRead Read(const OWBytes& raw, const OWArchiveBudget& budget) {
    OWArchiveRead r;
    OWZipWalk w = OWZip::Walk(raw.data(), raw.size());
    if (!w.error.empty()) return Refuse(r, w.error == "name" ? "name" : "not_openable", w.message);
    r.entries = w.entries;

    // Every entry, from the central directory alone, before anything is inflated.
    std::unordered_set<std::string> seen;
    std::vector<std::string> seen_order;
    std::vector<const OWZipEntry*> files;
    uint64_t declared = 0;
    for (const OWZipEntry& e : r.entries) {
        const std::string& name = e.name;
        bool is_dir = e.IsDir();
        std::string fault = PathFault(is_dir ? name.substr(0, name.size() - 1) : name);
        if (!fault.empty()) return Refuse(r, "unsafe_path", "entry " + Show(name) + " " + fault);
        uint32_t kind = e.UnixType();
        if (kind != 0 && kind != SIfReg && kind != SIfDir)
            return Refuse(r, "link", "entry " + Show(name) + " has a Unix type that is a link or a special file");
        if (e.flags & (OWZip::FlagEncrypted | OWZip::FlagStrong))
            return Refuse(r, "method", "entry " + Show(name) + " is encrypted");
        if (e.method != 0 && e.method != 8)
            return Refuse(r, "method", "entry " + Show(name) + " uses method " + std::to_string(e.method) + " (only 0 and 8)");
        if (!e.Utf8Flag() && !OWUnicode::IsAscii(name))
            return Refuse(r, "name", "entry " + Show(name) + " is not ASCII and lacks the UTF-8 flag");
        fault = NameFault(RStripSlash(name));
        if (!fault.empty()) return Refuse(r, "name", "entry " + Show(name) + ": " + fault);
        if (!seen.insert(name).second) return Refuse(r, "duplicate", "entry " + Show(name) + " appears twice");
        seen_order.push_back(name);
        if (is_dir) continue;
        files.push_back(&e);
        if (files.size() > budget.max_entries)
            return Refuse(r, "too_many", "more than " + std::to_string(budget.max_entries) + " files");
        declared += e.usize;
        if (declared > budget.max_bytes)
            return Refuse(r, "too_big", "declares more than " + std::to_string(budget.max_bytes) + " bytes");
    }

    // OW-18: no two names (or folders) one after folding (NFC, then simple case folding).
    if (std::string why = CollisionFault(seen_order); !why.empty()) return Refuse(r, "collision", why);

    // OW-19: no path is both a file and a folder.
    std::unordered_map<std::string, const OWZipEntry*> names;
    std::vector<std::string> file_names;
    for (const OWZipEntry* e : files) {
        names.emplace(e->name, e);
        file_names.push_back(e->name);
    }
    if (std::string why = FileAndFolderFault(file_names); !why.empty()) return Refuse(r, "unsafe_path", why);

    std::string reason, message;
    // OW-6: a marker is never required; one present with other bytes is refused. Its shape binds the writer only.
    auto marker = names.find(Marker);
    if (marker != names.end()) {
        OWBytes got;
        if (!OWZip::Inflate(raw.data(), raw.size(), *marker->second, got, reason, message, &r.largest_allocation))
            return Refuse(r, reason == "too_big" ? "too_big" : "not_openable", message);
        std::string want = MediaType;
        if (got != OWBytes(want.begin(), want.end()))
            return Refuse(r, "marker", "mimetype holds other bytes than the media type");
    }

    // OW-2: exactly one world; OW-4: anything beside its folder is ignored, a dot-folder never a world.
    std::vector<std::string> candidates;
    for (const OWZipEntry* e : files)
        if (e->name != Marker && !IsJunk(e->name)) candidates.push_back(e->name);
    if (std::find(candidates.begin(), candidates.end(), World) != candidates.end()) {
        r.prefix = "";
    } else {
        std::set<std::string> roots;
        for (const std::string& n : candidates)
            if (std::count(n.begin(), n.end(), '/') == 1 && EndsWith(n, std::string("/") + World) && n[0] != '.')
                roots.insert(n.substr(0, n.find('/') + 1));
        if (roots.empty()) {
            // Section 4.8 (ruled 2026-11-25): a world.json in another case, where a world would sit, is said as its cause.
            std::string cased;
            for (const std::string& n : candidates)
                if (std::count(n.begin(), n.end(), '/') <= 1 && n[0] != '.' &&
                    !OWWorld::FixedNameFault({n.substr(n.rfind('/') + 1)}, {World}).empty())
                    cased += (cased.empty() ? "" : ", ") + Show(n);
            if (!cased.empty()) return Refuse(r, "name_case", "world.json in another case and no world.json: " + cased);
            return Refuse(r, "not_a_world", "no world.json at the root or in one top-level folder");
        }
        if (roots.size() > 1) {
            std::string list;
            for (const std::string& x : roots) list += (list.empty() ? "" : ", ") + Show(x);
            return Refuse(r, "more_than_one", "worlds in " + list);
        }
        r.prefix = *roots.begin();
    }

    // OW-5: no world.json inside the world but its own, except a producer's under records/, and except under a folder
    // whose name starts with a dot: a dot-folder is never a world, wherever it sits (ruled 2026-11-24; ..atlas/ too).
    // Only this check skips them: every other check reads their entries.
    std::vector<std::string> inside;
    for (const std::string& n : candidates) {
        if (!StartsWith(n, r.prefix)) continue;
        inside.push_back(n);
        std::string rel = n.substr(r.prefix.size());
        if (rel != World && EndsWith(rel, std::string("/") + World) && !StartsWith(rel, "records/") && !UnderADotFolder(rel))
            return Refuse(r, "more_than_one", "a second world.json inside the world: " + Show(n));
    }

    // Section 4.8 (ruled 2026-11-25): world.json, elements/ and spatial/ are read as written, and one held in another
    // case without the name itself refuses the archive, never reads as an empty world (OW-18 refuses the two side by
    // side; this, the one alone). Before one byte is inflated, as the reference checker orders it.
    {
        std::vector<std::string> tops;
        for (const std::string& n : inside) {
            std::string rel = n.substr(r.prefix.size());
            tops.push_back(rel.substr(0, rel.find('/')));
        }
        if (std::string why = OWWorld::FixedNameFault(tops); !why.empty()) return Refuse(r, "name_case", why);
    }

    // OW-14: every entry inflated within what it declares, its CRC and length right.
    std::unordered_map<std::string, OWBytes> content;
    for (const OWZipEntry* e : files) {
        OWBytes data;
        if (!OWZip::Inflate(raw.data(), raw.size(), *e, data, reason, message, &r.largest_allocation))
            return Refuse(r, reason == "too_big" ? "too_big" : "not_openable", message);
        content[e->name] = std::move(data);
    }

    // OW-3: the world's own world.json is a JSON object whose id is a non-empty string once trimmed.
    r.held_world_json = content[r.prefix + World];
    OWJsonParseResult parsed = OWJson::Parse(r.held_world_json);
    if (!parsed.ok) {
        r.world_fault = parsed.too_deep ? OWJson::TooDeep : "not_json";
        // Too deep, the words alone, the code being world_fault (the TypeScript SDK 4.212.3).
        if (parsed.too_deep) return Refuse(r, "not_a_world", std::string("world.json is ") + OWJson::TooDeepWords);
        return Refuse(r, "not_a_world", "world.json does not parse: " + parsed.error);
    }
    if (!parsed.value.IsObject()) return Refuse(r, "not_a_world", "world.json is not an object");
    const OWJsonValue* id = parsed.value.Find("id");
    if (!id || !id->IsString() || OWUnicode::StripWhite(id->Text()).empty())
        return Refuse(r, "not_a_world", "world.json has no id that is a non-empty string");

    for (const std::string& n : inside) r.files[n.substr(r.prefix.size())] = std::move(content[n]);
    r.world_id = id->Text();
    r.world = std::move(parsed.value);
    if (r.world.Erase("api"))  // OW-10: stripped, never returned, the file still read
        r.files[World] = OWJson::ToBytes(r.world);
    r.ok = true;
    r.message = "world " + r.world_id + ", " + std::to_string(r.files.size()) + " files";
    return r;
}

OWArchiveRead ReadFile(const std::string& path, const OWArchiveBudget& budget) {
    OWBytes raw;
    if (!OWFiles::Read(path, raw)) {
        OWArchiveRead r;
        return Refuse(r, "not_openable", "no file can be read at " + path);
    }
    return Read(raw, budget);
}

// -- pack ---------------------------------------------------------------------------------------------------------------

OWPacked PackFiles(const OWFileMap& files, const std::string& top) {
    OWPacked out;
    OWZip::Writer zw;
    std::string marker = MediaType;
    zw.Add(Marker, OWBytes(marker.begin(), marker.end()), false);
    out.names.push_back(Marker);
    std::string pre = top.empty() ? "" : top + "/";
    for (const auto& kv : files) {  // std::map: UTF-8 byte order (OW-13)
        if (IsJunk(kv.first)) continue;  // OW-4: the operating system's, never the world's
        if (!zw.Add(pre + kv.first, kv.second, true)) {
            out.message = "could not deflate " + kv.first;
            return out;
        }
        out.names.push_back(pre + kv.first);
    }
    out.bytes = zw.Finish();
    out.ok = true;
    return out;
}

namespace {

bool EndsWithMeta(const std::string& name) {
    if (name.size() < 5) return false;
    std::string tail = name.substr(name.size() - 5);
    for (char& c : tail)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return tail == ".meta";
}

// Unity's own .meta: named after a file or folder beside it, and opening with Unity's two lines
// ("fileFormatVersion: N" and "guid: " with 32 lowercase hex digits).
bool IsUnityMeta(const std::string& dir, const std::string& name) {
    if (!EndsWithMeta(name)) return false;
    std::string owner = dir + "/" + name.substr(0, name.size() - 5);
    if (!OWFiles::IsFile(owner) && !OWFiles::IsDir(owner)) return false;
    OWBytes head;
    if (!OWFiles::Read(dir + "/" + name, head)) return false;
    std::string s(head.begin(), head.begin() + std::min<size_t>(head.size(), 128));
    const std::string a = "fileFormatVersion: ";
    if (!StartsWith(s, a)) return false;
    size_t i = a.size(), digits = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i, ++digits;
    if (!digits) return false;
    if (i < s.size() && s[i] == '\r') ++i;
    if (i >= s.size() || s[i] != '\n') return false;
    ++i;
    const std::string g = "guid: ";
    if (s.compare(i, g.size(), g) != 0) return false;
    i += g.size();
    for (int k = 0; k < 32; ++k, ++i)
        if (i >= s.size() || !((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    if (i < s.size() && s[i] == '\r') ++i;
    return i >= s.size() || s[i] == '\n';
}

// A producer's directory whole: its files are its own, dot-files and its own .meta included; only Unity's .meta goes,
// and the operating system's three names (IsJunk, OW-4), a folder so named with everything under it.
// records/ itself is walked the same way. Every link met is named in `links`, and none is followed.
void CollectProducer(const std::string& dir, const std::string& rel, OWFileMap& into, std::vector<std::string>& links) {
    const OWFiles::Entries in = OWFiles::Look(dir);
    for (const std::string& name : in.files)
        if (!IsJunk(name) && !IsUnityMeta(dir, name)) OWFiles::Read(dir + "/" + name, into[rel + "/" + name]);
    for (const std::string& name : in.links)
        if (!IsJunk(name)) links.push_back(rel + "/" + name);
    for (const std::string& name : in.dirs)
        if (!IsJunk(name)) CollectProducer(dir + "/" + name, rel + "/" + name, into, links);
}

// A content folder that is no link itself.
void CollectContentFolder(const std::string& dir, const std::string& rel, OWFileMap& into, std::vector<std::string>& links) {
    const OWFiles::Entries in = OWFiles::Look(dir);
    for (const std::string& name : in.files) {
        if (name[0] == '.' || IsJunk(name) || EndsWithMeta(name)) continue;
        OWFiles::Read(dir + "/" + name, into[rel + "/" + name]);
    }
    LinksCarried(dir, rel, in.links, links);
    for (const std::string& name : in.dirs)
        if (name[0] != '.' && !IsJunk(name)) CollectContentFolder(dir + "/" + name, rel + "/" + name, into, links);
}

const char* const RecordsManifest = "records/RECORDS.json";

// Why which records are private cannot be told from `files` for the manifest's name, or "": records/ holds no
// RECORDS.json but a file whose name is that one by OW-18's fold (records/records.json), which every reader passes over.
// The first in byte order is named. A file of that name deeper down is a producer's own, and a reader that only opens a
// world asks nothing of this.
std::string RecordsNameFault(const OWFileMap& files) {
    if (files.count(RecordsManifest)) return "";
    static const std::string key = OWUnicode::Fold("RECORDS.json");
    const std::string dir = "records/";
    for (auto it = files.lower_bound(dir); it != files.end() && StartsWith(it->first, dir); ++it) {
        const std::string name = it->first.substr(dir.size());
        if (name.find('/') == std::string::npos && OWUnicode::Fold(name) == key)
            return "name_case: " + it->first + " has to be called RECORDS.json: under its own name nothing says which "
                   "records are private. Rename it, or ask for the private records too";
    }
    return "";
}

// The producers a RECORDS.json marks "private": true, each by OW-18's fold. "" or why it cannot be told.
std::string PrivateProducers(const OWBytes& manifest, std::set<std::string>& into) {
    OWJsonParseResult m = OWJson::Parse(manifest);
    auto why = [](const std::string& what) {
        return "records/RECORDS.json " + what +
               ", so which records are private cannot be told; fix it, or pack with include_private";
    };
    if (!m.ok) return why("does not parse");
    if (!m.value.IsArray()) return why("is not a JSON array");
    for (const OWJsonValue& entry : m.value.Items()) {
        if (!entry.IsObject()) return why("holds an entry that is not an object");
        const OWJsonValue* p = entry.Find("private");
        if (!p || !p->IsBool() || !p->AsBool()) continue;  // anything but the boolean true marks nothing
        const OWJsonValue* producer = entry.Find("producer");
        if (!producer || !producer->IsString() || producer->Text().empty() || producer->Text() == "." ||
            producer->Text() == ".." || producer->Text().find_first_of("/\\") != std::string::npos)
            return why("marks private an entry whose producer is not one directory name");
        into.insert(OWUnicode::Fold(producer->Text()));
    }
    return "";
}

}  // namespace

void LinksCarried(const std::string& dir, const std::string& rel, const std::vector<std::string>& names,
                  std::vector<std::string>& links) {
    for (const std::string& name : names) {
        if (name[0] == '.' || IsJunk(name)) continue;
        // Only a file is left out for ending in .meta: what the link leads to is asked its kind, never read.
        if (EndsWithMeta(name) && !OWFiles::IsDir(dir + "/" + name)) continue;
        links.push_back(rel + "/" + name);
    }
}

void CollectContent(const std::string& dir, const std::string& rel, OWFileMap& into, std::vector<std::string>* links) {
    std::vector<std::string> met;
    if (OWFiles::IsLink(dir)) met.push_back(rel);
    else CollectContentFolder(dir, rel, into, met);
    if (links) links->insert(links->end(), met.begin(), met.end());
}

void CollectRecords(const std::string& folder, OWFileMap& into, std::vector<std::string>* links) {
    std::vector<std::string> met;
    if (OWFiles::IsLink(folder + "/records")) met.push_back("records");
    else CollectProducer(folder + "/records", "records", into, met);
    if (links) links->insert(links->end(), met.begin(), met.end());
}

const char* const AuthorFields[6] = {"created_by", "changed_by", "changed_via", "changed_client", "doors", "came_in"};

namespace {

// The deepest nesting the npm SDK reads a file it did not write to (OUTSIDE_JSON_MAX_DEPTH): an object or an array at
// the top is 1. The core's parser reads to 512.
constexpr int OutsideJsonMaxDepth = 200;

// Whether a number's text, which the core writes back in section 5's spelling (OWJson::CanonicalNumber), is written
// as JSON.stringify writes it after JSON.parse. A number with a fraction or an exponent is read to the nearest double
// either way, so it is, unless it is past the largest double (the core keeps its text, JavaScript has no form for it).
// An integer the core writes as written, where JavaScript writes the double it reads: past 2^53 the two can differ.
bool WrittenAsJavaScriptWrites(const std::string& text) {
    double d = 0;
    auto res = std::from_chars(text.data(), text.data() + text.size(), d);
    if (res.ec == std::errc::result_out_of_range) {
        // Too large keeps its text in the core; too small is 0 in both. An integer is never too small.
        return text.find_first_of(".eE") != std::string::npos && OWJson::CanonicalNumber(text) == "0";
    }
    if (res.ec != std::errc()) return false;
    return OWJson::CanonicalNumber(text) == OWJson::NumberToString(d);
}

// Whether a parsed value nests at most OutsideJsonMaxDepth deep and holds only numbers written as JavaScript writes
// them. A loop with its own stack, never recursion.
bool AsTheNpmReaderReadsIt(const OWJsonValue& top) {
    std::vector<std::pair<const OWJsonValue*, int>> stack{{&top, 1}};
    while (!stack.empty()) {
        auto [v, depth] = stack.back();
        stack.pop_back();
        if (v->IsNumber()) {
            if (!WrittenAsJavaScriptWrites(v->Text())) return false;
        } else if (v->IsArray() || v->IsObject()) {
            if (depth > OutsideJsonMaxDepth) return false;
            for (const OWJsonValue& child : v->Items()) stack.push_back({&child, depth + 1});
        }
    }
    return true;
}

}  // namespace

bool WithoutAuthorFields(const OWBytes& bytes, OWBytes& out) {
    // The core's parser is the npm SDK's grammar: strict UTF-8 (a byte order mark read past), RFC 8259, no raw control
    // character in a string, one value and only white space after it; a key given twice keeps its first place and its
    // last value; a lone surrogate's escape is kept and written back escaped. Then the npm reader's depth and numbers.
    OWJsonParseResult r = OWJson::Parse(bytes);
    if (!r.ok || !r.value.IsObject()) return false;
    bool present = false;
    for (const char* field : AuthorFields) present = present || r.value.Has(field);
    if (!present || !AsTheNpmReaderReadsIt(r.value)) return false;
    for (const char* field : AuthorFields) r.value.Erase(field);
    out = OWJson::ToBytes(r.value);
    return true;
}

std::vector<std::string> StripAuthorFields(OWFileMap& files) {
    std::vector<std::string> left;
    for (auto& [rel, bytes] : files) {  // std::map: UTF-8 byte order
        if (!StartsWith(rel, "elements/") && !StartsWith(rel, "spatial/")) continue;
        OWBytes bare;
        if (!WithoutAuthorFields(bytes, bare)) continue;
        bytes = std::move(bare);
        left.push_back(rel);
    }
    return left;
}

namespace {

// The hidden mark of section 4.8: any value but absent, null and false (the Unity package's OWPayload.IsHiddenMark).
bool IsHiddenMark(const OWJsonValue* mark) {
    return mark && !mark->IsNull() && !(mark->IsBool() && !mark->AsBool());
}

// Whether the path is one of the world's own, which any world file carries: world.json, records/ whole, and under
// elements/, spatial/ and media/ what has no dot-name on its way and does not end in .meta, as written.
bool InAWorldFile(const std::string& rel) {
    if (rel == World || StartsWith(rel, "records/")) return true;
    if (!StartsWith(rel, "elements/") && !StartsWith(rel, "spatial/") && !StartsWith(rel, "media/")) return false;
    for (const std::string& seg : Split(rel))
        if (!seg.empty() && seg[0] == '.') return false;
    return !EndsWith(rel, ".meta");
}

// Whether the path lies in a tool's dot-folder at the top of the world's folder (.atlas/cast.json): a copy carries one it
// is handed, a share never does.
bool InADotFolder(const std::string& rel) { return rel[0] == '.' && rel.find('/') != std::string::npos; }

// What a share leaves out of `files` (schema-dist's README, "Handing a world on"), by the four rules, each named, in
// UTF-8 byte order: in `hidden` a hidden element's file; in `unread` a file under elements/ or spatial/ the folder reader
// does not serve as an element, or whose id another file holds too (the one the reader serves travels when none of them
// is hidden, else none does); in `media` a file under media/ that nothing which travels names. `info` is world.json as it
// travels.
void LeaveOutForShare(OWFileMap& files, const OWJsonValue& info, std::vector<std::string>& hidden,
                      std::vector<std::string>& unread, std::vector<std::string>& media) {
    OWFileMap view;  // what the folder reader reads, and nothing it does not
    for (const auto& [rel, bytes] : files)
        if (rel == World || StartsWith(rel, "elements/") || StartsWith(rel, "spatial/")) view[rel] = bytes;
    const std::unique_ptr<OWWorld> world = OWWorld::FromFiles(view);
    std::vector<const OWElement*> stay;
    std::set<std::string> kept, marked;  // the files of elements that travel, and of the hidden ones
    if (world) {
        std::map<std::string, int> files_of;
        std::set<std::string> hidden_ids;
        for (const OWElement& e : world->elements) {
            ++files_of[e.Id()];
            if (IsHiddenMark(e.body.Find("hidden"))) hidden_ids.insert(e.Id());
        }
        for (const OWElement& e : world->elements) {
            const std::string id = e.Id();
            if (hidden_ids.count(id)) {
                if (files_of[id] == 1) marked.insert(e.source_path);
            } else if (world->Get(id) == &e) {  // of several with one id, the one the reader serves
                stay.push_back(&e);
                kept.insert(e.source_path);
            }
        }
    }
    kept.merge(MediaNamed(files, info, stay));
    for (auto it = files.begin(); it != files.end();) {
        const std::string& rel = it->first;
        if (rel == World || StartsWith(rel, "records/") || kept.count(rel)) {
            ++it;
            continue;
        }
        (StartsWith(rel, "media/") ? media : marked.count(rel) ? hidden : unread).push_back(rel);
        it = files.erase(it);
    }
}

}  // namespace

OWPacked PackWorld(const OWFileMap& files_in, const std::string& top, bool keep_api, bool include_private,
                   bool include_author_fields, bool include_hidden) {
    OWPacked out;
    // Section 4.8: files holding world.json, elements/ or spatial/ only in another case are a world the readers refuse,
    // so they are refused here and nothing is written (the TypeScript SDK's writeWorldFile, 4.212.3): written, Spatial/
    // beside elements/ would hand on a file no reader opens.
    {
        std::vector<std::string> tops;
        for (const auto& kv : files_in) tops.push_back(kv.first.substr(0, kv.first.find('/')));
        if (std::string why = OWWorld::FixedNameFault(tops); !why.empty()) {
            out.message = "the world's files are refused, " + why;
            return out;
        }
    }
    auto world = files_in.find(World);
    if (world == files_in.end()) {
        out.message = "no world.json";
        return out;
    }
    OWJsonParseResult info = OWJson::Parse(world->second);
    if (!info.ok && info.too_deep) {
        out.message = std::string("world.json is ") + OWJson::TooDeepWords;  // as writeWorldFile refuses it (4.212.3)
        return out;
    }
    const OWJsonValue* id = info.ok && info.value.IsObject() ? info.value.Find("id") : nullptr;
    if (!id || !id->IsString() || OWUnicode::StripWhite(id->Text()).empty()) {
        out.message = "world.json is not an object with an id (a non-empty string)";
        return out;
    }
    OWFileMap files = files_in;
    // OW-4: a path the operating system wrote is never the world's, so nothing below counts or writes it.
    for (auto it = files.begin(); it != files.end();) it = IsJunk(it->first) ? files.erase(it) : std::next(it);
    // OW-10; and a share never has one, asked or not: it can hold a key, and the file is somebody else's.
    bool rewritten = (!keep_api || !include_hidden) && info.value.Erase("api");
    // By which way a world's elements came in, which a server tells a visitor, says nothing of the copy.
    if (!include_author_fields && info.value.Has("came_in") && AsTheNpmReaderReadsIt(info.value))
        rewritten = info.value.Erase("came_in") || rewritten;
    if (rewritten) files[World] = OWJson::ToBytes(info.value);
    std::vector<std::string> left_out;
    if (!include_private) {
        if (std::string why = RecordsNameFault(files); !why.empty()) {
            out.message = "the world's files are refused, " + why + "; nothing was written";
            return out;
        }
    }
    auto manifest = files.find(RecordsManifest);
    if (!include_private && manifest != files.end()) {
        // Section 4.5 rule 11: a producer marked private is left out whole; RECORDS.json travels byte-exact.
        std::set<std::string> excluded;
        std::string err = PrivateProducers(manifest->second, excluded);
        if (!err.empty()) {
            out.message = err;
            return out;
        }
        for (auto it = files.begin(); it != files.end();) {
            const std::string& rel = it->first;
            size_t slash = rel.compare(0, 8, "records/") == 0 ? rel.find('/', 8) : std::string::npos;
            std::string producer = slash == std::string::npos ? "" : rel.substr(8, slash - 8);
            if (!producer.empty() && excluded.count(OWUnicode::Fold(producer))) {
                if (std::find(left_out.begin(), left_out.end(), producer) == left_out.end()) left_out.push_back(producer);
                it = files.erase(it);
            } else {
                ++it;
            }
        }
    }
    // A path that is none (../x) refuses the pack, before what no world file carries is dropped.
    for (const auto& kv : files) {
        if (std::string fault = PathFault(kv.first); !fault.empty()) {
            out.message = "the world's files are refused, unsafe_path: entry " + Show(kv.first) + " " + fault + "; nothing was written";
            return out;
        }
    }
    // Only the world's own files go in, as the TypeScript SDK's writeWorldFile takes them: never an .env beside them. A
    // tool's dot-folder goes along in a copy, where the caller handed it over; it can hold whole copies of hidden elements,
    // so a share never has one.
    for (auto it = files.begin(); it != files.end();) {
        const bool goes = InAWorldFile(it->first) || (include_hidden && InADotFolder(it->first));
        it = goes ? std::next(it) : files.erase(it);
    }
    std::vector<std::string> hidden, unread, media;
    if (!include_hidden) LeaveOutForShare(files, info.value, hidden, unread, media);
    std::vector<std::string> authored;
    if (!include_author_fields) authored = StripAuthorFields(files);
    // Section 4.7: a writer never emits a file its reader refuses for a name, so the top and the names about to be
    // written go through the reader's own checks first (EntryNamesFault), and nothing is written on a fault. A top
    // that is no single plain name is unsafe_path, as the TypeScript SDK's writeWorldFile answers it.
    {
        std::string reason, why;
        if (std::string fault = PathFault(top); !fault.empty() || top.find('/') != std::string::npos) {
            reason = "unsafe_path";
            why = "the top folder " + Show(top) + " " + (fault.empty() ? std::string("holds a '/'") : fault);
        } else {
            std::vector<std::string> names = {Marker};
            for (const auto& kv : files) names.push_back(top + "/" + kv.first);
            why = EntryNamesFault(names, reason);
        }
        if (!why.empty()) {
            out.message = "the world's files are refused, " + reason + ": " + why + "; nothing was written";
            return out;
        }
    }
    out = PackFiles(files, top);
    out.left_out = left_out;
    out.author_fields_left_out = authored;
    out.hidden_left_out = hidden;
    out.unread_left_out = unread;
    out.media_left_out = media;
    return out;
}

namespace {

// Why a folder whose carried parts hold `links` is not packed, or "" (cause `link`). A link in a producer's directory
// that is left out as private refuses nothing; where the manifest cannot say which are, PackWorld refuses for that.
std::string LinkFault(const std::vector<std::string>& links, const OWFileMap& files, bool include_private) {
    std::set<std::string> left_out;
    bool told = include_private;
    for (const std::string& rel : links) {
        if (StartsWith(rel, "records/") && !include_private) {
            if (!told) {
                if (!RecordsNameFault(files).empty()) return "";
                auto manifest = files.find(RecordsManifest);
                if (manifest != files.end() && !PrivateProducers(manifest->second, left_out).empty()) return "";
                told = true;
            }
            if (left_out.count(OWUnicode::Fold(rel.substr(8, rel.find('/', 8) - 8)))) continue;
        }
        return "link: " + Show(rel) + " is a link, and an archive holds files only; put the file or folder itself there";
    }
    return "";
}

}  // namespace

OWPacked PackFolder(const std::string& folder_in, bool keep_api, bool include_private, bool include_author_fields,
                    bool include_hidden) {
    OWPacked out;
    std::string folder = folder_in;
    while (!folder.empty() && (folder.back() == '/' || folder.back() == '\\')) folder.pop_back();
    if (!OWFiles::IsDir(folder)) {
        out.message = "no world folder at " + folder;
        return out;
    }
    // Section 4.8: a folder its own reader refuses is never packed, so the file system's fold never turns Elements/
    // into elements/ in the archive (Windows, macOS), nor packs a world without it (Linux).
    if (std::string why = OWWorld::FolderFault(folder); !why.empty()) {
        out.message = "the world folder " + folder + " is refused, " + why;
        return out;
    }
    OWFileMap files;
    if (!OWFiles::Read(folder + "/" + World, files[World])) {
        out.message = "no world.json in " + folder;
        return out;
    }
    std::vector<std::string> links;
    for (const char* part : {"elements", "spatial", "media"}) CollectContent(folder + "/" + part, part, files, &links);
    CollectRecords(folder, files, &links);
    if (std::string why = LinkFault(links, files, include_private); !why.empty()) {
        out.message = "the world folder " + folder + " is refused, " + why + "; nothing was written";
        return out;
    }
    std::string top = OWFiles::LastSegment(OWFiles::Absolute(folder));
    if (top.empty() || top.find(':') != std::string::npos) top = "world";
    out = PackWorld(files, top, keep_api, include_private, include_author_fields, include_hidden);
    if (!out.ok) out.message += " (" + folder + ")";
    return out;
}

OWPacked Pack(const std::string& folder, const std::string& archive_path, bool keep_api, bool include_private,
              bool include_author_fields, bool include_hidden) {
    std::string abs_folder = OWUnicode::Fold(OWFiles::Absolute(folder));
    std::string abs_archive = OWUnicode::Fold(OWFiles::Absolute(archive_path));
    if (StartsWith(abs_archive, abs_folder + "/")) {
        OWPacked bad;
        bad.message = "the archive " + archive_path + " would be written inside the folder it packs";
        return bad;
    }
    OWPacked p = PackFolder(folder, keep_api, include_private, include_author_fields, include_hidden);
    if (!p.ok) return p;
    if (!OWFiles::Write(archive_path, p.bytes)) {
        p.ok = false;
        p.message = "cannot write " + archive_path;
    }
    return p;
}

}  // namespace OWWorldArchive
}  // namespace OnlyWorlds
