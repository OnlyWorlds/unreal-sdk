// OWWorldArchive's pack: its own zip bytes, held to the writer's MUST rules (the marker stored first and bare, only the
// folder's parts, UTF-8 byte order, 1980 stamps, methods 0 and 8), read back by the reader, and the folder rules
// (records/ whole, private producers left out unless asked, tool litter dropped). Each archive made here is also
// written to build/out/ for the reference checker's own check_writer: `python tests/check_writer.py build/out/*.owworld`.

#include "ow_test.h"
#include "sha256.h"
#include "worlds.h"

#include "OWJson.h"
#include "OWUnicode.h"
#include "OWWorldArchive.h"
#include "OWZip.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iterator>
#include <map>
#include <set>

using namespace OnlyWorlds;
using owtest::P;

namespace {

OWJsonValue VerdictsDoc() {
    OWBytes bytes;
    OWFiles::Read(P().fixtures + "/verdicts.json", bytes);
    return OWJson::Parse(bytes).value;
}

OWBytes B(const std::string& s) { return OWBytes(s.begin(), s.end()); }

uint16_t U16(const OWBytes& b, size_t at) { return static_cast<uint16_t>(b[at] | (b[at + 1] << 8)); }

// The writer's MUST rules on an archive's bytes (the Godot SDK's test_pack faults, the reference checker's
// check_writer in C++); `source` is a verdicts.json source: the files a conforming writer carries byte-exact.
std::vector<std::string> WriterFaults(const OWBytes& bytes, const OWJsonValue& source) {
    std::vector<std::string> faults;
    OWZipWalk w = OWZip::Walk(bytes.data(), bytes.size());
    if (!w.error.empty() || w.entries.empty()) return {"does not walk: " + w.message};
    const OWZipEntry& first = w.entries[0];
    if (first.name != OWWorldArchive::Marker || first.offset != 0) faults.push_back("OW-6: the marker is not the first entry");
    if (first.method != 0 || !first.extra.empty() || U16(bytes, 28) != 0)
        faults.push_back("OW-6: the marker is compressed or carries an extra field");
    for (size_t i = 0; i < w.entries.size(); ++i) {
        const OWZipEntry& e = w.entries[i];
        if (U16(bytes, e.offset + 10) != 0 || U16(bytes, e.offset + 12) != 0x21)
            faults.push_back("OW-12: " + e.name + "'s local header is not stamped 1980-01-01 00:00");
        if (e.dos_time != 0 || e.dos_date != 0x21) faults.push_back("OW-12: " + e.name + "'s directory record is not stamped 1980");
        if (e.method != 0 && e.method != 8) faults.push_back("OW-21: " + e.name + " uses method " + std::to_string(e.method));
        if (i > 0 && e.usize > 0 && e.method != 8) faults.push_back(e.name + " is stored, not deflated");
        if (i > 1 && !(w.entries[i - 1].name < e.name)) faults.push_back("OW-12/13: " + e.name + " is out of UTF-8 byte order");
        if (e.Utf8Flag() != !OWUnicode::IsAscii(e.name)) faults.push_back("OW-22: " + e.name + "'s UTF-8 flag is wrong");
        if (e.UnixType() != 0) faults.push_back(e.name + " claims a Unix mode");
    }
    OWArchiveRead r = OWWorldArchive::Read(bytes);
    if (!r.ok) {
        faults.push_back("the reader refuses it: " + r.message);
        return faults;
    }
    const OWJsonValue* files = source.Find("files");
    if (!files) return {"the source lists no files"};
    for (size_t i = 0; i < files->Size(); ++i) {
        const std::string& rel = files->Keys()[i];
        auto it = r.files.find(rel);
        if (it == r.files.end()) faults.push_back("OW-8/9: " + rel + " from the source is missing");
        else if (owtest::Sha256Hex(it->second) != files->Items()[i].Text()) faults.push_back("OW-8/11: " + rel + " differs from the source's bytes");
    }
    if (r.files.size() != files->Size())
        faults.push_back(std::to_string(r.files.size()) + " files, the source has " + std::to_string(files->Size()));
    return faults;
}

std::string Join(const std::vector<std::string>& v) {
    std::string s;
    for (auto& x : v) s += (s.empty() ? "" : "; ") + x;
    return s.empty() ? "none" : s;
}

void WriteTree(const std::string& root, const OWFileMap& files) {
    for (auto& kv : files) OWFiles::Write(root + "/" + kv.first, kv.second);
}

}  // namespace

OW_TEST(pack_base_world_packs_to_a_conforming_file) {
    OWJsonValue doc = VerdictsDoc();
    OWArchiveRead r = OWWorldArchive::ReadFile(P().fixtures + "/pass-good.owworld");
    t.Ok(r.ok, "the base world reads");
    OWPacked packed = OWWorldArchive::PackFiles(r.files, "abbey");
    t.Ok(packed.ok, "packed");
    t.Eq(packed.names.empty() ? std::string() : packed.names[0], std::string("mimetype"), "the marker first");
    std::vector<std::string> faults = WriterFaults(packed.bytes, *doc.Find("source"));
    t.Ok(faults.empty(), "writer faults: " + Join(faults));
    t.Ok(OWWorldArchive::PackFiles(r.files, "abbey").bytes == packed.bytes, "same input, same bytes (OW-12)");
    OWFiles::Write(P().out + "/pass-good-repacked.owworld", packed.bytes);
}

OW_TEST(pack_folder_on_disk_packs_the_parts_only) {
    OWJsonValue doc = VerdictsDoc();
    std::string root = P().tmp + "/abbey";
    OWFiles::RemoveTree(P().tmp + "/abbey");
    OWArchiveRead r = OWWorldArchive::ReadFile(P().fixtures + "/pass-good.owworld");
    WriteTree(root, r.files);
    // What a folder in a repository carries that is not the world.
    OWFileMap litter;
    litter["README.md"] = B("# abbey");
    litter[".git/HEAD"] = B("ref");
    litter[".atlas/charts.json"] = B("{}");
    litter["elements/character/.DS_Store"] = OWBytes(1, 0);
    litter["elements/character/ana--0000ab01.json.meta"] = B("fileFormatVersion: 2\nguid: 0123456789abcdef0123456789abcdef\n");
    WriteTree(root, litter);
    OWPacked packed = OWWorldArchive::PackFolder(root);
    t.Ok(packed.ok, "packed (" + packed.message + ")");
    std::vector<std::string> faults = WriterFaults(packed.bytes, *doc.Find("source"));
    t.Ok(faults.empty(), "writer faults: " + Join(faults));
    OWArchiveRead back = OWWorldArchive::Read(packed.bytes);
    t.Ok(back.files.count("records/lab/ledger.bin.meta") == 1, "a producer's own .meta travels");
    t.Ok(back.files.count("records/lab/.cursor") == 1, "a producer's dot-file travels");
    std::string out = P().tmp + "/abbey.owworld";
    OWPacked written = OWWorldArchive::Pack(root, out);
    t.Ok(written.ok, "written to disk (" + written.message + ")");
    OWBytes on_disk;
    OWFiles::Read(out, on_disk);
    t.Ok(on_disk == packed.bytes, "the file is the bytes");
    t.Ok(!OWWorldArchive::Pack(root, root + "/self.owworld").ok, "refuses to write inside the folder it packs");
    OWFiles::Write(P().out + "/abbey-from-folder.owworld", packed.bytes);
    OWFiles::RemoveTree(root);
    OWFiles::RemoveTree(out);
}

OW_TEST(pack_private_records_left_out_unless_asked) {
    OWJsonValue doc = VerdictsDoc();
    OWArchiveRead asked = OWWorldArchive::ReadFile(P().fixtures + "/pass-OW-8-private-asked.owworld");
    OWArchiveRead left = OWWorldArchive::ReadFile(P().fixtures + "/pass-OW-8-private-left-out.owworld");
    t.Ok(asked.ok && left.ok, "both sides read");
    std::string root = P().tmp + "/abbey";
    OWFiles::RemoveTree(root);
    WriteTree(root, asked.files);
    OWPacked by_default = OWWorldArchive::PackFolder(root);
    t.Ok(OWWorldArchive::Read(by_default.bytes).files == left.files, "the default side: records/fold/ out whole, RECORDS.json byte-exact");
    t.Ok(by_default.left_out == std::vector<std::string>{"fold"}, "and the pack names what it left out");
    OWPacked when_asked = OWWorldArchive::PackFolder(root, false, true);
    t.Ok(OWWorldArchive::Read(when_asked.bytes).files == asked.files, "the asked side: records/fold/ whole");
    std::vector<std::string> faults = WriterFaults(when_asked.bytes, *doc.Find("sources")->Find("private"));
    t.Ok(faults.empty(), "writer faults, asked: " + Join(faults));
    // The same from a world in memory (OWWorld::Pack goes through PackWorld too).
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles(asked.files);
    t.Ok(OWWorldArchive::Read(w->Pack("abbey").bytes).files == left.files, "a world's pack: private left out by default");
    t.Ok(OWWorldArchive::Read(w->Pack("abbey", false, true).bytes).files == asked.files, "and kept when asked");
    OWFiles::Write(P().out + "/private-asked.owworld", when_asked.bytes);
    OWFiles::Write(P().out + "/private-left-out.owworld", by_default.bytes);
    OWFiles::RemoveTree(root);
}

// The share (folder spec section 4.8, OW-23): the copy side's world packed again as a share gives the share side's files
// and names what the side's left_out names, the hidden, the unread and the media each apart; packed as a copy, the copy
// side's. What a share carries case by case: test_share_cases.cpp.
OW_TEST(pack_share_leaves_hidden_and_unread_out) {
    OWJsonValue doc = VerdictsDoc();
    OWArchiveRead copy = OWWorldArchive::ReadFile(P().fixtures + "/pass-OW-23-copy-carries-unread.owworld");
    OWArchiveRead share = OWWorldArchive::ReadFile(P().fixtures + "/pass-OW-23-share-leaves-unread-out.owworld");
    t.Ok(copy.ok && share.ok, "both sides read");
    const OWJsonValue* left = nullptr;
    const OWJsonValue* fixtures = doc.Find("fixtures");
    for (size_t i = 0; fixtures && i < fixtures->Size(); ++i) {
        const OWJsonValue& f = fixtures->Items()[i];
        const OWJsonValue* file = f.Find("file");
        if (file && file->Text() == "pass-OW-23-share-leaves-unread-out.owworld") left = f.Find("left_out");
    }
    t.Ok(left != nullptr, "the share side names what it leaves out");
    auto list = [&](const char* key) {
        std::vector<std::string> out;
        const OWJsonValue* v = left ? left->Find(key) : nullptr;
        for (size_t i = 0; v && i < v->Size(); ++i) out.push_back(v->Items()[i].Text());
        return out;
    };
    std::string root = P().tmp + "/abbey";
    OWFiles::RemoveTree(root);
    WriteTree(root, copy.files);
    OWPacked as_share = OWWorldArchive::PackFolder(root, false, false, false, false);
    t.Ok(as_share.ok, "packed as a share (" + as_share.message + ")");
    t.Ok(OWWorldArchive::Read(as_share.bytes).files == share.files, "the share side's files, byte for byte");
    t.Eq(Join(as_share.hidden_left_out), Join(list("hidden")), "the hidden left out, by path");
    t.Eq(Join(as_share.unread_left_out), Join(list("unread")), "the unread left out, apart from the hidden");
    t.Eq(Join(as_share.media_left_out), Join(list("media")), "the media nothing names, apart from both");
    t.Ok(list("media").size() == 1, "and the set lists one");
    OWPacked as_copy = OWWorldArchive::PackFolder(root);
    t.Ok(OWWorldArchive::Read(as_copy.bytes).files == copy.files, "by default a copy: every file byte for byte");
    t.Ok(as_copy.hidden_left_out.empty() && as_copy.unread_left_out.empty() && as_copy.media_left_out.empty(), "and a copy names nothing left out");
    std::vector<std::string> faults = WriterFaults(as_copy.bytes, *doc.Find("sources")->Find("hidden"));
    t.Ok(faults.empty(), "writer faults, copy: " + Join(faults));
    // The same from a world in memory, and Pack to disk.
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles(copy.files);
    t.Ok(OWWorldArchive::Read(w->Pack("abbey", false, false, false, false).bytes).files == share.files, "a world's pack as a share");
    t.Ok(OWWorldArchive::Read(w->Pack("abbey").bytes).files == copy.files, "a world's pack, a copy by default");
    std::string out = P().tmp + "/abbey-share.owworld";
    t.Ok(OWWorldArchive::Pack(root, out, false, false, false, false).ok, "Pack writes a share to disk");
    OWFiles::Write(P().out + "/share.owworld", as_share.bytes);
    OWFiles::RemoveTree(root);
    OWFiles::RemoveTree(out);
}

// The mark's values: absent, null and false travel in a share; any other value (true, 0, "", {}) is the mark.
OW_TEST(pack_share_reads_the_mark_as_the_spec_does) {
    const std::vector<std::pair<std::string, bool>> marks = {
        {"", false}, {", \"hidden\": null", false}, {", \"hidden\": false", false}, {", \"hidden\": true", true},
        {", \"hidden\": 0", true}, {", \"hidden\": \"\"", true}, {", \"hidden\": {}", true}};
    for (const auto& [mark, hidden] : marks) {
        OWFileMap files;
        files["world.json"] = B("{\"id\": \"019a9200-0000-7000-8000-000000000001\", \"name\": \"W\"}");
        files["elements/character/bo--000000c1.json"] =
            B("{\"id\": \"019a9300-0000-7000-8000-0000000000c1\", \"name\": \"Bo\"" + mark + "}");
        OWPacked p = OWWorldArchive::PackWorld(files, "w", false, false, false, false);
        std::string label = mark.empty() ? std::string("no mark") : mark.substr(2);
        t.Ok(p.ok, label + ": packed");
        t.Eq(OWWorldArchive::Read(p.bytes).files.count("elements/character/bo--000000c1.json"), size_t(hidden ? 0 : 1),
             label + (hidden ? ": left out" : ": travels"));
        t.Eq(p.hidden_left_out.size(), size_t(hidden ? 1 : 0), label + ": counted hidden");
        t.Ok(p.unread_left_out.empty(), label + ": nothing unread");
    }
}

OW_TEST(pack_api_block_stripped_unless_kept) {
    OWArchiveRead r = OWWorldArchive::ReadFile(P().fixtures + "/pass-OW-10-api.owworld");
    std::string root = P().tmp + "/abbey";
    OWFiles::RemoveTree(root);
    OWFiles::Write(root + "/world.json", r.held_world_json);
    OWArchiveRead stripped = OWWorldArchive::Read(OWWorldArchive::PackFolder(root).bytes);
    std::string held(stripped.held_world_json.begin(), stripped.held_world_json.end());
    t.Ok(stripped.ok && held.find("\"api\"") == std::string::npos, "a portable file has no api block");
    OWArchiveRead kept = OWWorldArchive::Read(OWWorldArchive::PackFolder(root, true).bytes);
    t.Ok(kept.held_world_json == r.held_world_json, "keep_api: world.json byte for byte");
    OWFiles::RemoveTree(root);
}

namespace {

void PackReal(owtest::T& t, const std::string& root, const std::string& label, bool from_folder) {
    owtest::LoadedWorld& lw = owtest::Loaded(root);
    if (!lw.missing.empty()) {
        const char* var = label == "Sikelia" ? "OW_SIKELIA" : "OW_MOPPETOPIA";
        t.Skip(lw.missing + " (set " + var + " to a " + label + " world folder)");
        return;
    }
    OWWorld& w = *lw.world;
    std::string top = OWFiles::LastSegment(root);
    auto t0 = std::chrono::steady_clock::now();
    // Moppetopia packs from its folder, re-read (and the two routes must agree); Sikelia from the world already read,
    // so its 20,570 files are read once per run.
    OWPacked packed = from_folder ? OWWorldArchive::PackFolder(root) : w.Pack(top);
    long long ms_pack = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    t.Ok(packed.ok, label + " packs (" + packed.message + ")");
    if (from_folder) t.Ok(packed.bytes == w.Pack(top).bytes, label + ": the folder and the world read pack the same bytes");
    t0 = std::chrono::steady_clock::now();
    OWArchiveRead r = OWWorldArchive::Read(packed.bytes);
    long long ms_read = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    t.Ok(r.ok, label + " reads back (" + r.reason + " " + r.message + ")");
    OWFileMap files = w.ToFiles();
    // Section 4.5 rule 11: a producer the world's records/RECORDS.json marks "private": true is left out of the pack whole
    // (Sikelia marks its build and lab records so since its world commit 1958bdc). The marks are read here from the
    // world's own RECORDS.json, not from the pack's left_out, so a pack that kept a private producer is caught.
    std::set<std::string> marked, left(packed.left_out.begin(), packed.left_out.end());
    auto manifest = files.find("records/RECORDS.json");
    if (manifest != files.end()) {
        OWJsonParseResult m = OWJson::Parse(manifest->second);
        if (m.ok && m.value.IsArray())
            for (const OWJsonValue& entry : m.value.Items()) {
                const OWJsonValue* p = entry.IsObject() ? entry.Find("private") : nullptr;
                const OWJsonValue* producer = entry.IsObject() ? entry.Find("producer") : nullptr;
                if (p && p->IsBool() && p->AsBool() && producer && producer->IsString()) marked.insert(producer->Text());
            }
    }
    // A producer marked private with no files in the world has nothing to leave out (Sikelia marks lab, holds no
    // records/lab/), so the pack names only the marked producers the world holds files for.
    for (auto it = marked.begin(); it != marked.end();) {
        std::string prefix = "records/" + *it + "/";
        auto at = files.lower_bound(prefix);
        bool held = at != files.end() && at->first.compare(0, prefix.size(), prefix) == 0;
        it = held ? std::next(it) : marked.erase(it);
    }
    auto join = [](const std::set<std::string>& s) {
        std::string out;
        for (const std::string& x : s) out += (out.empty() ? "" : " ") + x;
        return "[" + out + "]";
    };
    t.Eq(join(left), join(marked), label + ": the pack leaves out exactly the producers RECORDS.json marks private");
    for (const std::string& producer : packed.left_out) {
        std::string prefix = "records/" + producer + "/";
        for (auto it = files.begin(); it != files.end();)
            it = it->first.compare(0, prefix.size(), prefix) == 0 ? files.erase(it) : std::next(it);
    }
    // By default the author fields are left out (StripAuthorFields): a file the pack lists has lost them and is the same
    // object otherwise, and every other packed file is the world's bytes. Asked, every packed file is the world's bytes.
    size_t stripped = 0, holding = 0;
    std::set<std::string> listed(packed.author_fields_left_out.begin(), packed.author_fields_left_out.end());
    for (const auto& [rel, bytes] : files) {
        auto at = r.files.find(rel);
        if (at == r.files.end() || !listed.count(rel)) {
            if ((rel.compare(0, 9, "elements/") == 0 || rel.compare(0, 8, "spatial/") == 0))
                for (const char* field : OWWorldArchive::AuthorFields)
                    if (std::string(bytes.begin(), bytes.end()).find(std::string("\"") + field + "\"") != std::string::npos) {
                        ++holding;
                        break;
                    }
            continue;
        }
        OWJsonParseResult was = OWJson::Parse(bytes), now = OWJson::Parse(at->second);
        for (const char* field : OWWorldArchive::AuthorFields) was.value.Erase(field);
        // Compared in section 5's spelling: a rewrite writes 2.0 as 2 (258 of Sikelia's files hold such a number).
        if (was.ok && now.ok && OWJson::Stringify(now.value) == OWJson::Stringify(was.value) && at->second != bytes) ++stripped;
    }
    t.Eq(stripped, listed.size(), label + ": every file listed lost the author fields and is the same object otherwise");
    OWFileMap bare = files;
    t.Eq(OWWorldArchive::StripAuthorFields(bare).size(), listed.size(), label + ": the pack lists what StripAuthorFields rewrites");
    t.Ok(r.files == bare, label + ": every other packed file is the world's bytes, private producers left out, and no other");
    std::printf("       %s: %zu files without their author fields, %zu kept with them (a number JavaScript writes otherwise)\n",
                label.c_str(), stripped, holding);
    OWArchiveRead asked = OWWorldArchive::Read((from_folder ? OWWorldArchive::PackFolder(root, false, false, true)
                                                            : w.Pack(top, false, false, true)).bytes);
    t.Ok(asked.ok && asked.files == files, label + ": asked, every packed file is the world's bytes");
    std::unique_ptr<OWWorld> again = OWWorld::FromFiles(r.files);
    t.Eq(again->elements.size(), owtest::CountElementFiles(root), label + ": every element in the archive");
    std::printf("       %s: %zu entries, %.1f MB, packed in %lld ms, read back (every rule, every CRC) in %lld ms; "
                "largest inflate buffer %llu bytes\n", label.c_str(), packed.names.size(), packed.bytes.size() / 1e6,
                ms_pack, ms_read, static_cast<unsigned long long>(r.largest_allocation));
    OWFiles::Write(P().out + "/" + top + ".owworld", packed.bytes);
}

}  // namespace

OW_TEST(pack_moppetopia) { PackReal(t, P().moppetopia, "Moppetopia", true); }
OW_TEST(pack_sikelia) { PackReal(t, P().sikelia, "Sikelia", false); }

OW_TEST(pack_zip64_from_65535_entries) {
    OWFileMap files;
    files["world.json"] = B("{\n  \"id\": \"w\"\n}\n");
    char name[32];
    for (int i = 0; i < 65534; ++i) {
        std::snprintf(name, sizeof name, "media/%05d.txt", i);
        files[name] = OWBytes(1, static_cast<uint8_t>(i & 0xFF));
    }
    OWPacked packed = OWWorldArchive::PackFiles(files, "big");
    OWZipWalk w = OWZip::Walk(packed.bytes.data(), packed.bytes.size());
    t.Ok(w.zip64, "the zip64 end record is written");
    t.Eq(w.entries.size(), size_t(65536), "every entry in the directory (the marker too)");
    OWArchiveRead r = OWWorldArchive::Read(packed.bytes);
    t.Ok(r.ok, "reads (" + r.message + ")");
    t.Eq(r.files.size(), size_t(65535), "every file back");
    OWPacked small = OWWorldArchive::PackFiles({{"world.json", B("{\"id\":\"w\"}")}}, "w");
    t.Ok(!OWZip::Walk(small.bytes.data(), small.bytes.size()).zip64, "a small world is a classic zip");
}

// Folder spec OW-4: a path segment exactly __MACOSX, .DS_Store or Thumbs.db, as written, is the operating system's and
// never the world's: no writer emits one, records/ and media/ included, whatever it is handed, and the folder read holds
// none. Any other name keeps what it had (thumbs.db is a producer's own file).
namespace {

std::vector<std::string> OsJunkIn(const std::vector<std::string>& names) {
    std::vector<std::string> found;
    for (const std::string& name : names) {
        size_t start = 0;
        for (;;) {
            size_t slash = name.find('/', start);
            std::string seg = name.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
            if (seg == "__MACOSX" || seg == ".DS_Store" || seg == "Thumbs.db") {
                found.push_back(name);
                break;
            }
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
    }
    return found;
}

std::vector<std::string> KeysOf(const OWFileMap& files) {
    std::vector<std::string> keys;
    for (const auto& kv : files) keys.push_back(kv.first);
    return keys;
}

bool Holds(const std::vector<std::string>& names, const std::string& name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}

}  // namespace

OW_TEST(pack_the_three_os_names_are_never_written_at_any_depth) {
    OWArchiveRead base = OWWorldArchive::ReadFile(P().fixtures + "/pass-good.owworld");
    t.Ok(base.ok, "the base world reads");
    OWFileMap junk;
    junk["records/test-producer/a.json"] = B("{}");
    junk["records/test-producer/Thumbs.db"] = B("x");
    junk["records/test-producer/.DS_Store"] = B("x");
    junk["records/test-producer/__MACOSX/._a.json"] = B("x");
    junk["records/Thumbs.db"] = B("x");
    junk["media/Thumbs.db"] = B("x");
    junk["media/.DS_Store"] = B("x");
    junk["media/__MACOSX/._a.png"] = B("x");
    junk["elements/Thumbs.db"] = B("x");
    junk["elements/__MACOSX/x.json"] = B("{\"id\":\"mac\"}");
    junk["elements/character/Thumbs.db"] = B("x");
    junk["elements/character/__MACOSX/x.txt"] = B("x");
    junk["__MACOSX/._world.json"] = B("x");
    junk["records/other-producer/thumbs.db"] = B("kept");
    std::string root = P().tmp + "/junk-abbey";
    OWFiles::RemoveTree(root);
    WriteTree(root, base.files);
    WriteTree(root, junk);
    const std::vector<std::string> kept = {"records/test-producer/a.json", "media/a.png", "records/other-producer/thumbs.db"};

    // PackFolder and Pack, from the folder on disk.
    OWPacked packed = OWWorldArchive::PackFolder(root);
    t.Ok(packed.ok, "packed (" + packed.message + ")");
    t.Eq(Join(OsJunkIn(packed.names)), std::string("none"), "PackFolder emits none of the three");
    for (const std::string& k : kept) t.Ok(Holds(packed.names, "junk-abbey/" + k), "PackFolder keeps " + k);
    std::string out = P().tmp + "/junk-abbey.owworld";
    OWPacked written = OWWorldArchive::Pack(root, out);
    t.Eq(Join(OsJunkIn(written.names)), std::string("none"), "Pack emits none of the three");

    // PackFiles, handed them.
    OWFileMap files = base.files;
    for (const auto& kv : junk) files[kv.first] = kv.second;
    OWPacked handed = OWWorldArchive::PackFiles(files, "abbey");
    t.Eq(Join(OsJunkIn(handed.names)), std::string("none"), "PackFiles emits none of the three it is handed");
    for (const std::string& k : kept) t.Ok(Holds(handed.names, "abbey/" + k), "PackFiles keeps " + k);

    // ReadFolder holds none of them, and so WriteFolder and OWWorld::Pack write none.
    auto w = OWWorld::ReadFolder(root);
    t.Ok(w != nullptr, "the folder reads");
    if (!w) return;
    t.Eq(Join(OsJunkIn(KeysOf(w->other_files))), std::string("none"), "ReadFolder's other_files hold none of the three");
    for (const std::string& k : kept) t.Ok(w->other_files.count(k) == 1, "ReadFolder holds " + k);
    t.Eq(Join(OsJunkIn(w->errors)), std::string("none"), "ReadFolder names none of the three in its errors");
    std::string again = P().tmp + "/junk-abbey-written";
    OWFiles::RemoveTree(again);
    std::string error;
    t.Ok(w->WriteFolder(again, false, &error), "written (" + error + ")");
    std::vector<std::string> on_disk;
    owtest::ListTree(again, "", on_disk);
    t.Eq(Join(OsJunkIn(on_disk)), std::string("none"), "WriteFolder writes none of the three");
    for (const std::string& k : kept) t.Ok(Holds(on_disk, k), "WriteFolder keeps " + k);
    OWPacked world_packed = w->Pack("abbey");
    t.Ok(world_packed.ok, "the world packs (" + world_packed.message + ")");
    t.Eq(Join(OsJunkIn(world_packed.names)), std::string("none"), "OWWorld::Pack emits none of the three");

    // A world handed them among its other files writes and packs none of them.
    auto handed_world = OWWorld::FromFiles(files);
    t.Ok(handed_world != nullptr, "the files make a world");
    if (handed_world) {
        t.Eq(Join(OsJunkIn(KeysOf(handed_world->ToFiles()))), std::string("none"), "ToFiles holds none of the three");
        t.Eq(Join(OsJunkIn(handed_world->Pack("abbey").names)), std::string("none"),
             "OWWorld::Pack of a world handed them emits none");
    }
    OWFiles::RemoveTree(root);
    OWFiles::RemoveTree(again);
    OWFiles::RemoveTree(out);
}

// The junk source's two writer cases (OW-4, serial 169): the source (records/lab/ and media/ each holding a Thumbs.db
// and a .DS_Store), every file taken from the reader case's own entries and held to the source's sha256, written to a
// folder and packed. The judge, as the set judges its writer cases (the reader accepts it, every file the writer keeps
// is there byte for byte and nothing else is held, and no entry has one of OW-4's names, which the reader drops, so only
// the entries show one), accepts the -written case and what PackFolder, PackFiles and a world's Pack emit, each with
// the -written case's files byte for byte, and refuses the fail- case, which carries records/lab/Thumbs.db. The
// archive's own MUST rules are WriterFaults' (above), which the set's files, made by its generator, need not meet: this
// package's own output is held to both.
namespace {

std::vector<std::string> Ow4Faults(const OWBytes& bytes, const std::map<std::string, std::string>& kept) {
    OWArchiveRead r = OWWorldArchive::Read(bytes);
    if (!r.ok) return {"the reader refuses it: " + r.message};
    std::vector<std::string> faults;
    for (const auto& kv : kept) {
        auto it = r.files.find(kv.first);
        if (it == r.files.end() || owtest::Sha256Hex(it->second) != kv.second)
            faults.push_back("OW-8/11: " + kv.first + " is not the source's bytes");
    }
    if (r.files.size() != kept.size())
        faults.push_back(std::to_string(r.files.size()) + " files, the writer keeps " + std::to_string(kept.size()));
    OWZipWalk w = OWZip::Walk(bytes.data(), bytes.size());
    std::vector<std::string> names;
    for (const OWZipEntry& e : w.entries) names.push_back(e.name);
    for (const std::string& n : OsJunkIn(names)) faults.push_back("OW-4: " + n + " is the operating system's");
    return faults;
}

}  // namespace

OW_TEST(pack_the_junk_source_packs_as_its_two_writer_cases_say) {
    OWJsonValue doc = VerdictsDoc();
    const OWJsonValue* src = doc.Find("sources") ? doc.Find("sources")->Find("junk") : nullptr;
    t.Ok(src != nullptr, "verdicts.json holds the junk source");
    if (!src) return;
    const std::string top = src->Find("top")->Text() + "/";
    const OWJsonValue& files_want = *src->Find("files");
    std::set<std::string> junk;
    for (const OWJsonValue& x : src->Find("junk")->Items()) junk.insert(x.Text());
    OWBytes raw;
    OWFiles::Read(P().fixtures + "/pass-OW-4-junk-inside-records.owworld", raw);
    OWFileMap files;
    OWZipWalk walk = OWZip::Walk(raw.data(), raw.size());
    for (const OWZipEntry& e : walk.entries) {
        if (e.name.rfind(top, 0) != 0 || e.name.back() == '/') continue;
        std::string reason, message;
        OWBytes out;
        t.Ok(OWZip::Inflate(raw.data(), raw.size(), e, out, reason, message), e.name + " inflates (" + message + ")");
        files[e.name.substr(top.size())] = out;
    }
    t.Eq(files.size(), files_want.Size(), "the source's files, from the reader case's entries");
    std::map<std::string, std::string> kept;
    for (size_t i = 0; i < files_want.Size(); ++i) {
        const std::string& rel = files_want.Keys()[i];
        auto it = files.find(rel);
        t.Ok(it != files.end() && owtest::Sha256Hex(it->second) == files_want.Items()[i].Text(), rel + " is the source's bytes");
        if (!junk.count(rel)) kept[rel] = files_want.Items()[i].Text();
    }
    const std::string written_path = P().fixtures + "/pass-OW-4-junk-inside-records-written.owworld";
    OWBytes written_raw, fail_raw;
    OWFiles::Read(written_path, written_raw);
    OWFiles::Read(P().fixtures + "/fail-OW-4-junk-written.owworld", fail_raw);
    t.Eq(Join(Ow4Faults(written_raw, kept)), std::string("none"), "the judge accepts the -written case");
    t.Eq(Join(Ow4Faults(fail_raw, kept)), std::string("OW-4: abbey/records/lab/Thumbs.db is the operating system's"),
         "the judge refuses the fail- case, for its one name");
    const OWFileMap written = OWWorldArchive::Read(written_raw).files;
    std::string root = P().tmp + "/abbey-junk-source";
    OWFiles::RemoveTree(root);
    WriteTree(root, files);
    OWPacked from_folder = OWWorldArchive::PackFolder(root);
    t.Ok(from_folder.ok, "PackFolder packs the source (" + from_folder.message + ")");
    OWPacked handed = OWWorldArchive::PackFiles(files, "abbey");
    auto world = OWWorld::FromFiles(files);
    t.Ok(world != nullptr, "the source makes a world");
    OWPacked world_packed = world ? world->Pack("abbey") : OWPacked();
    const std::pair<const char*, const OWPacked*> packs[] = {
        {"PackFolder", &from_folder}, {"PackFiles", &handed}, {"OWWorld::Pack", &world_packed}};
    OWJsonValue kept_source = OWJsonValue::Object();
    OWJsonValue kept_files = OWJsonValue::Object();
    for (const auto& kv : kept) kept_files.Set(kv.first, OWJsonValue::String(kv.second));
    kept_source.Set("files", std::move(kept_files));
    for (const auto& p : packs) {
        t.Eq(Join(Ow4Faults(p.second->bytes, kept)), std::string("none"),
             std::string(p.first) + ": the judge accepts it, as the -written case says");
        t.Eq(Join(WriterFaults(p.second->bytes, kept_source)), std::string("none"), std::string(p.first) + ": writer faults");
        t.Ok(OWWorldArchive::Read(p.second->bytes).files == written, std::string(p.first) + ": the -written case's files, byte for byte");
    }
    OWFiles::RemoveTree(root);
}
