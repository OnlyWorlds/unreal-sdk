// What a share carries, by the cases schema-dist publishes (codegen/schema-dist/fixtures/folder-writer/
// share-carries.cases.json, held to the vendored MANIFEST.json; the TypeScript SDK and the Python package run the same
// file): 40 small world folders, each with the files a share of it carries and those it leaves out. Every case goes
// through each door, the files in memory (PackWorld), a folder on disk (PackFolder) and a world read and packed
// (OWWorld::Pack), and is packed as a copy too, which carries every file byte for byte and names nothing. Then the edges
// the cases do not hold, each by the rule's own words in the dist's README, "Handing a world on".

#include "ow_test.h"
#include "sha256.h"

#include "OWFiles.h"
#include "OWJson.h"
#include "OWWorld.h"
#include "OWWorldArchive.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace OnlyWorlds;
using owtest::P;

namespace {

const char* const CasesPath = "fixtures/folder-writer/share-carries.cases.json";

const OWBytes& CasesBytes() {
    static const OWBytes bytes = [] {
        OWBytes b;
        OWFiles::Read(P().root + "/codegen/schema-dist/" + CasesPath, b);
        return b;
    }();
    return bytes;
}

std::shared_ptr<OWJsonValue> Doc() {
    static const std::shared_ptr<OWJsonValue> doc = [] {
        OWJsonParseResult r = OWJson::Parse(CasesBytes());
        return std::make_shared<OWJsonValue>(r.ok ? std::move(r.value) : OWJsonValue());
    }();
    return doc;
}

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

// A case's folder: a file's value is the JSON in it, or its text under `raw`.
OWFileMap FilesOf(const OWJsonValue& c) {
    OWFileMap out;
    const OWJsonValue* files = c.Find("files");
    for (size_t i = 0; files && i < files->Size(); ++i) {
        const OWJsonValue& v = files->Items()[i];
        const OWJsonValue* raw = v.Find("raw");
        out[files->Keys()[i]] = Bytes(raw ? raw->Text() : OWJson::Stringify(v));
    }
    return out;
}

// The paths under a key of the case, in UTF-8 byte order, one line each.
std::string Listed(const OWJsonValue& c, const char* key) {
    std::vector<std::string> paths;
    if (const OWJsonValue* list = c.Find(key))
        for (const OWJsonValue& p : list->Items()) paths.push_back(p.Text());
    std::sort(paths.begin(), paths.end());
    std::string out;
    for (const std::string& p : paths) out += p + "\n";
    return out;
}

std::string Lines(std::vector<std::string> paths) {
    std::sort(paths.begin(), paths.end());
    std::string out;
    for (const std::string& p : paths) out += p + "\n";
    return out;
}

std::string Entries(const OWPacked& packed) {
    std::vector<std::string> paths;
    for (const auto& kv : OWWorldArchive::Read(packed.bytes).files) paths.push_back(kv.first);
    return Lines(std::move(paths));
}

std::vector<std::string> LeftOut(const OWPacked& p) {
    std::vector<std::string> all = p.unread_left_out;
    all.insert(all.end(), p.media_left_out.begin(), p.media_left_out.end());
    return all;
}

void Case(owtest::T& t, const OWJsonValue& c, int n) {
    const OWFileMap files = FilesOf(c);
    const std::string root = P().tmp + "/share-cases/case-" + std::to_string(n);
    OWFiles::RemoveTree(root);
    for (const auto& kv : files) OWFiles::Write(root + "/" + kv.first, kv.second);
    const std::pair<const char*, OWPacked> doors[] = {
        {"PackWorld", OWWorldArchive::PackWorld(files, "w", false, false, false, false)},
        {"PackFolder", OWWorldArchive::PackFolder(root, false, false, false, false)},
        {"OWWorld::Pack", OWWorld::FromFiles(files)->Pack("w", false, false, false, false)}};
    for (const auto& [door, share] : doors) {
        const std::string at = std::string(door) + ": ";
        t.Ok(share.ok, at + "packed (" + share.message + ")");
        t.Eq(Entries(share), Listed(c, "carries"), at + "carries");
        t.Eq(Lines(share.hidden_left_out), Listed(c, "hidden"), at + "the hidden named");
        t.Eq(Lines(LeftOut(share)), Listed(c, "left_out"), at + "the rest left out named");
        // The rules rewrite nothing that travels.
        for (const auto& kv : OWWorldArchive::Read(share.bytes).files)
            t.Ok(files.count(kv.first) && files.at(kv.first) == kv.second, at + kv.first + " byte for byte");
    }
    // A copy, for oneself: every file of the folder but those no world file carries (outside), byte for byte.
    OWFileMap whole = files;
    if (const OWJsonValue* outside = c.Find("outside"))
        for (const OWJsonValue& p : outside->Items()) whole.erase(p.Text());
    const OWPacked copy = OWWorldArchive::PackFolder(root);
    t.Ok(copy.ok && OWWorldArchive::Read(copy.bytes).files == whole, "a copy carries every file, byte for byte");
    t.Ok(copy.bytes == OWWorldArchive::PackWorld(whole, "case-" + std::to_string(n)).bytes, "a copy from memory is the same bytes");
    t.Ok(copy.hidden_left_out.empty() && LeftOut(copy).empty(), "a copy names nothing left out");
    OWFiles::RemoveTree(root);
}

}  // namespace

OW_TEST(share_cases_file_is_the_dists) {
    OWBytes manifest;
    OWFiles::Read(P().root + "/codegen/schema-dist/MANIFEST.json", manifest);
    OWJsonParseResult m = OWJson::Parse(manifest);
    const OWJsonValue* listed = m.ok ? m.value.Find("files") : nullptr;
    const OWJsonValue* sha = listed ? listed->Find(CasesPath) : nullptr;
    t.Ok(sha && sha->IsString(), "MANIFEST.json records the cases file");
    if (sha) t.Eq(owtest::Sha256Hex(CasesBytes()), sha->Text(), "the cases file's sha256 is the dist's");
    const OWJsonValue* cases = Doc()->Find("cases");
    t.Eq(cases ? cases->Size() : size_t(0), size_t(40), "40 cases");
}

OW_CASES(share_cases) {
    owtest::Cases out;
    const std::shared_ptr<OWJsonValue> doc = Doc();
    const OWJsonValue* cases = doc->Find("cases");
    int n = 0;
    for (size_t i = 0; cases && i < cases->Size(); ++i) {
        const OWJsonValue* c = &cases->Items()[i];
        const int at = ++n;
        out.push_back({"share " + std::to_string(at) + ": " + c->Find("name")->Text(),
                       [doc, c, at](owtest::T& t) { Case(t, *c, at); }});
    }
    return out;
}

namespace {

const char* const WorldText = R"({"id": "w1", "name": "W"})";

OWPacked Share(const OWFileMap& files, bool keep_api = false) {
    return OWWorldArchive::PackWorld(files, "w", keep_api, false, false, false);
}

// What of media/ travels when one Character's description is `text` (JSON, its quotes left out), the paths given there.
std::string Named(const std::string& text, const std::vector<std::string>& paths) {
    OWFileMap files{{"world.json", Bytes(WorldText)},
                    {"elements/character/a.json", Bytes(R"({"id": "a", "name": "A", "description": ")" + text + "\"}")}};
    for (const std::string& p : paths) files[p] = Bytes("PNG");
    std::string out;
    for (const auto& kv : OWWorldArchive::Read(Share(files).bytes).files)
        if (kv.first.compare(0, 6, "media/") == 0) out += (out.empty() ? "" : " | ") + kv.first;
    return out;
}

}  // namespace

OW_TEST(share_a_text_names_the_longest_path_at_each_place) {
    const std::vector<std::string> paths = {"media/a", "media/ab", "media/abc", "media/abd", "media/b"};
    t.Eq(Named("media/abz", paths), std::string("media/ab"), "shorter than its neighbours in order");
    t.Eq(Named("media/abcd", paths), std::string("media/abc"), "the longest that fits");
    t.Eq(Named("media/az media/b", paths), std::string("media/a | media/b"), "each place its own");
    t.Eq(Named("media/media/b", paths), std::string("media/b"), "a place inside another");
    t.Eq(Named("media/", paths), std::string(), "no path");
    t.Eq(Named("Media/a MEDIA/b", paths), std::string(), "as written, never folded");
}

OW_TEST(share_a_text_is_read_percent_decoded_as_utf8) {
    t.Eq(Named("media/caf%C3%A9.png", {"media/caf\xC3\xA9.png"}), std::string("media/caf\xC3\xA9.png"), "two bytes, one letter");
    t.Eq(Named("media/caf%c3%a9.png", {"media/caf\xC3\xA9.png"}), std::string("media/caf\xC3\xA9.png"), "in small letters");
    t.Eq(Named("m%65dia%2Fa.png", {"media/a.png"}), std::string("media/a.png"), "the folder's name too");
    t.Eq(Named("media/a%2520b.png", {"media/a b.png", "media/a%20b.png"}), std::string("media/a%20b.png"), "decoded once");
    t.Eq(Named("media/5%.png 5%2 %", {"media/5%.png"}), std::string("media/5%.png"), "a percent sign that begins no escape stays");
    t.Eq(Named("media/%FFa.png media/%E2%82b.png", {"media/\xEF\xBF\xBD" "a.png", "media/\xEF\xBF\xBD" "b.png"}),
         std::string("media/\xEF\xBF\xBD" "a.png | media/\xEF\xBF\xBD" "b.png"), "bytes that are no UTF-8 read as U+FFFD, a cut sequence as one");
}

OW_TEST(share_only_the_values_of_what_travels_name_a_file) {
    OWFileMap files{{"world.json", Bytes(R"({"id": "w1", "name": "W", "api": {"note": "media/api.png"}, "media/key.png": 1})")},
                    {"elements/character/a.json", Bytes(R"({"id": "a", "name": "A", "x_t": {"media/key.png": 1}})")},
                    {"records/lab/note.json", Bytes(R"({"picture": "media/record.png"})")},
                    {"media/api.png", Bytes("P")}, {"media/key.png", Bytes("P")}, {"media/record.png", Bytes("P")}};
    const OWPacked share = Share(files);
    t.Eq(Lines(share.media_left_out), std::string("media/api.png\nmedia/key.png\nmedia/record.png\n"),
         "the api block that is left out, a key and a record name nothing");
    t.Eq(OWWorldArchive::Read(share.bytes).files.count("records/lab/note.json"), size_t(1), "the record itself travels");
    // Asked to keep the api block, a share leaves it out all the same: it can hold a key, and the file is somebody else's.
    const OWPacked asked = Share(files, true);
    t.Ok(asked.ok && asked.bytes == share.bytes, "keep_api changes nothing in a share");
    const std::string root = P().tmp + "/share-keep-api/w";
    OWFiles::RemoveTree(root);
    for (const auto& kv : files) OWFiles::Write(root + "/" + kv.first, kv.second);
    for (const OWPacked& p : {asked, OWWorldArchive::PackFolder(root, true, false, false, false),
                              OWWorld::FromFiles(files)->Pack("w", true, false, false, false)}) {
        const OWBytes held = OWWorldArchive::Read(p.bytes).held_world_json;
        t.Ok(!held.empty() && std::string(held.begin(), held.end()).find("\"api\"") == std::string::npos, "no api block in a share, keep_api or not");
    }
    OWFiles::RemoveTree(P().tmp + "/share-keep-api");
}

OW_TEST(share_a_picture_by_its_id_is_a_maps_alone) {
    const OWBytes note = Bytes(R"({"id": "7", "filename": "p.png"})");
    auto travels = [&](const std::string& rel, const std::string& body) {
        OWFileMap files{{"world.json", Bytes(WorldText)}, {rel, Bytes(body)}, {"media/m/7.meta.json", note}, {"media/m/p.png", Bytes("P")}};
        const OWPacked p = Share(files);
        return p.ok && p.media_left_out.empty();
    };
    t.Ok(travels("elements/map/m.json", R"({"id": "m", "image_media_id": "7"})"), "a Map");
    t.Ok(travels("spatial/map/m.json", R"({"id": "m", "image_media_id": "7"})"), "a Map in the older folder");
    t.Ok(travels("elements/object/m.json", R"({"id": "m", "type": "map", "image_media_id": "7"})"), "a body that says it is a Map, as the reader types it");
    t.Ok(!travels("elements/map/m.json", R"({"id": "m", "type": "object", "image_media_id": "7"})"), "and one that says it is none");
    t.Ok(!travels("elements/map/m.json", R"({"id": "m", "image_media_id": 7})"), "a number is no id");
    t.Ok(!travels("elements/map/m.json", R"({"id": "m", "image_media_id": "8"})"), "another id");
}

OW_TEST(share_leaves_out_what_no_world_file_holds_also_from_memory) {
    OWFileMap files{{"world.json", Bytes(WorldText)}, {"elements/character/a.json", Bytes(R"({"id": "a"})")},
                    {"elements/character/.old/h.json", Bytes(R"({"id": "h", "hidden": true})")},
                    {"records/lab/.cursor", Bytes("1")}, {"records/lab/x.meta", Bytes("m")}, {"media", Bytes("no folder")}};
    const OWPacked share = Share(files);
    t.Eq(Entries(share), std::string("elements/character/a.json\nrecords/lab/.cursor\nrecords/lab/x.meta\nworld.json\n"),
         "a producer's own dot-files and .meta travel under records/; a dot-folder elsewhere does not");
}
