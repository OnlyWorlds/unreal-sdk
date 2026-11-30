// Two elements of one type whose file names are one once case is folded (NFC, then simple case folding, the archive's
// own fold, folder spec section 4.7 OW-18) are refused by WriteFolder and by OWFolderExport, before anything is
// written, in the TypeScript SDK's and the Python package's words (their shared cases: test_case_collide_cases.cpp).
// For ids like these the collision rule's full-id form folds like the short one, so it cannot settle them.
// Before this the names were compared as ASCII: Ab1 and ab1 were refused, but Ä1 and ä1, or Σ1 and σ1, were both
// written, and on NTFS one landed over the other with no word (measured 2026-11-28). Pairs the fold keeps apart (ß and
// ss, İ and i) are both written.

#include "ow_test.h"

#include "OWClient.h"
#include "OWFiles.h"
#include "OWFolderExport.h"
#include "OWJson.h"
#include "OWWorld.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace OnlyWorlds;
using owtest::P;

namespace {

using Ids = std::vector<std::string>;

const std::string WorldJson = R"({"id": "w-1", "name": "W"})";
const std::string EmptyPage = R"({"data":[],"has_more":false,"next_cursor":null})";

// Joined by the fold: ASCII, Latin-1, a titlecase letter, the Kelvin sign, three sigmas.
const std::vector<Ids> Joined = {{"Ab1", "ab1"},
                                 {"\xC3\x84" "1", "\xC3\xA4" "1"},
                                 {"\xC7\x85" "1", "\xC7\x86" "1"},
                                 {"\xE2\x84\xAA" "1", "k1"},
                                 {"\xCE\xA3" "1", "\xCF\x83" "1", "\xCF\x82" "1"}};
// Kept apart: ß is not ss (that is full folding), İ is not i (simple folding has no row for it).
const std::vector<Ids> Apart = {{"\xC3\x9F" "1", "ss1"}, {"\xC4\xB0" "1", "i1"}};

// Sorted, joined by spaces.
std::string Sorted(Ids ids) {
    std::sort(ids.begin(), ids.end());
    std::string out;
    for (const std::string& id : ids) out += (out.empty() ? "" : " ") + id;
    return out;
}

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

OWJsonValue Body(const std::string& id, const std::string& name) {
    OWJsonValue b = OWJsonValue::Object();
    b.Set("id", OWJsonValue::String(id));
    b.Set("type", OWJsonValue::String("character"));
    b.Set("name", OWJsonValue::String(name));
    return b;
}

std::unique_ptr<OWWorld> WorldWith(const Ids& ids, const std::string& name) {
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", Bytes(WorldJson)}});
    for (const std::string& id : ids) w->Add("character", Body(id, name));
    return w;
}

// The character pages, then empty pages for every other route.
struct Routes : OWTransport {
    std::string page;
    void Send(OWRequest request, OWResponseHandler done) override {
        std::string path = request.url.substr(0, request.url.find('?'));
        std::string route = path.substr(path.find("/v2/") + 4);
        while (!route.empty() && route.back() == '/') route.pop_back();
        OWResponse r;
        r.status = 200;
        r.body = EmptyPage;
        if (route == "world") r.body = WorldJson;
        else if (route == "character" && !page.empty()) {
            r.body = page;
            page.clear();
        }
        done(std::move(r));
    }
};

OWFolderExportReport Export(const std::string& folder, const Ids& ids, const std::string& name) {
    auto t = std::make_shared<Routes>();
    t->page = R"({"data":[)";
    for (size_t i = 0; i < ids.size(); ++i) t->page += (i ? "," : "") + OWJson::Stringify(Body(ids[i], name));
    t->page += R"(],"has_more":false,"next_cursor":null})";
    OWClientConfig config;
    config.api_key = "ow_w_s3cr3tkeyvalue";
    config.api_pin = "4242";
    config.base_url = "https://example.test/api/v2";
    config.transport = t;
    OWClient c(std::move(config));
    OWFolderExportReport out;
    out.message = "never answered";
    OWFolderExport::Export(c, folder, {}, [&](OWFolderExportReport r) { out = std::move(r); });
    return out;
}

std::string Fresh() {
    std::string root = OWFiles::Absolute(P().tmp + "/case-fold");
    OWFiles::RemoveTree(root);
    OWFiles::MakeDirs(root);
    return root;
}

// Everything directly in a folder, files and folders.
size_t Entries(const std::string& dir) { return OWFiles::List(dir, false).size() + OWFiles::List(dir, true).size(); }

// The ids the character folder's files hold, sorted, joined by spaces.
std::string IdsOnDisk(const std::string& folder) {
    Ids out;
    const std::string dir = folder + "/elements/character";
    for (const std::string& f : OWFiles::List(dir, false)) {
        OWBytes b;
        OWFiles::Read(dir + "/" + f, b);
        const OWJsonValue body = OWJson::Parse(std::string(b.begin(), b.end())).value;
        const OWJsonValue* id = body.Find("id");
        out.push_back(id ? id->Text() : "?");
    }
    return Sorted(out);
}

std::string Label(const Ids& ids, const std::string& name) {
    std::string out;
    for (const std::string& id : ids) out += (out.empty() ? "" : "/") + OWJson::Quote(id);
    return out + ", " + (name.empty() ? "unnamed" : name);
}

bool StartsWith(const std::string& s, const std::string& head) { return s.rfind(head, 0) == 0; }

// The TypeScript SDK's and the Python package's words after the file names (the dist's fixtures/folder-writer/case-collide.cases.json).
const std::string Tail = ", which are one name once folded (NFC, then simple case folding), so a case-insensitive disk "
                         "(NTFS, APFS) may keep one file for both.";

}  // namespace

OW_TEST(case_fold_two_ids_one_once_folded_are_refused_written_and_exported_and_nothing_is_written) {
    for (const char* name : {"", "Bob"})
        for (const Ids& ids : Joined) {
            const std::string label = Label(ids, name);
            std::unique_ptr<OWWorld> w = WorldWith(ids, name);
            const std::string why = w->WriteRefusal();
            t.Ok(StartsWith(why, "character element ids "), label + ": refused as a collision: " + why);
            std::string root = Fresh(), error;
            t.Ok(!w->WriteFolder(root + "/w", false, &error), label + ": WriteFolder refuses");
            t.Eq(error, why, label + ": with WriteRefusal's line");
            OWFolderExportReport r = Export(root + "/e", ids, name);
            t.Ok(!r.ok, label + ": the export refuses");
            t.Eq(r.message, why + " Nothing was written.", label + ": in the same words");
            t.Eq(Entries(root), size_t(0), label + ": nothing written, nor a build folder left");
            OWFiles::RemoveTree(root);
        }
}

OW_TEST(case_fold_two_ids_apart_once_folded_are_both_written_and_exported) {
    for (const char* name : {"", "Bob"})
        for (const Ids& ids : Apart) {
            const std::string label = Label(ids, name);
            const std::string want = Sorted(ids);
            std::string root = Fresh(), error;
            t.Ok(WorldWith(ids, name)->WriteFolder(root + "/w", false, &error), label + ": written: " + error);
            t.Eq(IdsOnDisk(root + "/w"), want, label + ": both on disk, written");
            OWFolderExportReport r = Export(root + "/e", ids, name);
            t.Ok(r.ok, label + ": exported: " + r.message);
            t.Eq(IdsOnDisk(root + "/e"), want, label + ": both on disk, exported");
            OWFiles::RemoveTree(root);
        }
}

OW_TEST(case_fold_the_refusal_names_the_type_both_ids_and_both_file_names_once_each) {
    t.Eq(WorldWith({"ab1", "Ab1"}, "Bob")->WriteRefusal(),
         "character element ids \"Ab1\" and \"ab1\" give the file names \"bob--Ab1.json\" and \"bob--ab1.json\"" + Tail,
         "named");
    t.Eq(WorldWith({"\xCF\x83" "1", "\xCE\xA3" "1"}, "")->WriteRefusal(),
         "character element ids \"\xCE\xA3" "1\" and \"\xCF\x83" "1\" give the file names \"\xCE\xA3" "1.json\" and "
         "\"\xCF\x83" "1.json\"" + Tail,
         "unnamed, the lower id first");
}

// A new element that folds like a file the world read is refused too, the two ids in code point order whichever was
// read.
OW_TEST(case_fold_a_new_element_folding_like_a_read_one_is_refused) {
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles(
        {{"world.json", Bytes(WorldJson)}, {"elements/character/Ab1.json", Bytes(R"({"id": "Ab1", "type": "character"})")}});
    w->Add("character", Body("ab1", ""));
    t.Eq(w->WriteRefusal(), "character element ids \"Ab1\" and \"ab1\" give the file names \"Ab1.json\" and \"ab1.json\"" + Tail,
         "the read element the lower id");
    w = OWWorld::FromFiles(
        {{"world.json", Bytes(WorldJson)}, {"elements/character/ab1.json", Bytes(R"({"id": "ab1", "type": "character"})")}});
    w->Add("character", Body("Ab1", ""));
    t.Eq(w->WriteRefusal(), "character element ids \"Ab1\" and \"ab1\" give the file names \"Ab1.json\" and \"ab1.json\"" + Tail,
         "the new element the lower id");
}

// Both names held by files that are no element, and the two names one: the path is named once.
OW_TEST(case_fold_a_held_name_that_is_both_forms_is_named_once) {
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles(
        {{"world.json", Bytes(WorldJson)}, {"elements/character/AB1.json", Bytes("not json")}});
    w->Add("character", Body("ab1", ""));
    t.Eq(w->WriteRefusal(),
         std::string("a new character (ab1) would be written at elements/character/ab1.json, and the world holds it: a "
                     "writer never writes over a file it holds; rename it, or move that file"),
         "one path, once");
}

// The ordinary collision rule is unchanged: two ids that differ beyond case keep both files.
OW_TEST(case_fold_two_uuids_sharing_a_tail_still_take_the_full_id_form) {
    const std::string a = "0191f3a2-7c4e-7b1a-9d2e-aaaa00000001", b = "0191f3a2-7c4e-7b1a-9d2e-bbbb00000001";
    OWFileMap files = WorldWith({b, a}, "Bob")->ToFiles();
    std::string rels;
    for (const auto& kv : files) rels += kv.first + " ";
    t.Eq(rels, "elements/character/bob--00000001.json elements/character/bob--" + b + ".json world.json ", "the names");
}
