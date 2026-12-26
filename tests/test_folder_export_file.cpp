// OWFolderExport::ExportFile: the onlyworlds.com download (keel's API spec section 8c, schema-dist's
// example/world-export.json) written as a world folder, read back by the core's own folder reader. The Unity SDK's
// OWFolderExport.ExportFileAsync is the sibling; its folder for the published fixture is byte for byte this one's.

#include "ow_test.h"

#include "OWFiles.h"
#include "OWFolderExport.h"
#include "OWJson.h"
#include "OWWorld.h"

#include <map>
#include <memory>
#include <string>

using namespace OnlyWorlds;
using owtest::P;

namespace {

std::string FixturePath() { return P().root + "/codegen/schema-dist/example/world-export.json"; }

// A fresh parent folder for one test (the world folder inside it is not made).
std::string Parent() {
    std::string parent = OWFiles::Absolute(P().tmp + "/folder-export-file");
    OWFiles::RemoveTree(parent);
    OWFiles::MakeDirs(parent);
    return parent;
}

std::string Text(const std::string& path) {
    OWBytes b;
    if (!OWFiles::Read(path, b)) return "";
    return std::string(b.begin(), b.end());
}

// Everything in a folder, dot-names too, files then folders, each in byte order, joined by spaces.
std::string Entries(const std::string& path) {
    std::string out;
    for (bool dirs : {false, true})
        for (const std::string& n : OWFiles::List(path, dirs)) out += (out.empty() ? "" : " ") + n;
    return out;
}

// An envelope written to download.json in the parent, its path.
std::string File(const std::string& parent, const std::string& elements,
                 const std::string& world = R"({"id":"w1","name":"W"})") {
    const std::string path = parent + "/download.json";
    const std::string text = R"({"format":"onlyworlds-world-export","world":)" + world + R"(,"elements":)" + elements + "}";
    OWFiles::Write(path, OWBytes(text.begin(), text.end()));
    return path;
}

OWJsonValue Json(const std::string& text) { return OWJson::Parse(text).value; }

std::string Keys(const OWJsonValue& v) {
    std::string out;
    for (const std::string& k : v.Keys()) out += (out.empty() ? "" : " ") + k;
    return out;
}

// A refusal: not ok, its message, no counts, and the parent holding only the download.
void Refused(owtest::T& t, const OWFolderExportReport& r, const std::string& message, const std::string& parent) {
    t.Ok(!r.ok, "refused");
    t.Eq(r.message, message, "the message");
    t.Eq(r.counts.size(), static_cast<size_t>(0), "no counts on a refusal");
    t.Eq(Entries(parent), std::string("download.json"), "no folder left, and no build beside it");
}

const std::string Whole = ", and a folder is written whole or not at all; nothing was written.";

}  // namespace

// -- The published fixture --------------------------------------------------------------------------------------------

OW_TEST(folder_export_file_the_fixture_written_and_read_back_is_the_file_element_for_element) {
    const std::string folder = Parent() + "/world";
    OWFolderExportReport r = OWFolderExport::ExportFile(FixturePath(), folder);
    t.Ok(r.ok, r.message);
    t.Eq(r.folder, folder, "the folder");
    t.Eq(r.world_id, std::string("01999999-0000-7000-8000-000000000420"), "the world's id");
    t.Eq(r.world_name, std::string("Fixture World"), "the world's name");
    t.Eq(r.Total(), static_cast<size_t>(5), "five written");
    t.Eq(r.counts.size(), static_cast<size_t>(3), "three types");

    OWJsonValue doc = Json(Text(FixturePath()));
    std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(folder);
    t.Ok(w != nullptr, "the folder reads");
    if (!w) return;
    t.Eq(w->errors.size(), static_cast<size_t>(0), "nothing skipped on the way back");
    t.Ok(doc.Find("elements") && doc.Find("world"), "the fixture reads");
    if (!doc.Find("elements") || !doc.Find("world")) return;
    const OWJsonValue& groups = *doc.Find("elements");
    size_t n = 0;
    for (size_t g = 0; g < groups.Size(); ++g) {
        const std::string& type = groups.Keys()[g];
        for (const OWJsonValue& body : groups.Items()[g].Items()) {
            ++n;
            const std::string id = body.Find("id")->Text();
            OWElement* e = w->Get(id);
            t.Ok(e != nullptr, id + " read back");
            if (!e) continue;
            t.Eq(e->Type(), type, id + " in its type");
            t.Eq(OWJson::Stringify(e->body), OWJson::Stringify(body), id + " whole, keys in the file's order");
        }
    }
    t.Eq(w->elements.size(), n, "no element more");

    // world.json is the world block whole, in its order, the now renamed and the folder's version added last.
    const OWJsonValue& block = *doc.Find("world");
    OWJsonValue want = OWJsonValue::Object();
    for (size_t i = 0; i < block.Size(); ++i)
        want.Set(block.Keys()[i] == "time_range_current" ? "time_current" : block.Keys()[i], block.Items()[i]);
    want.Set("format_version", OWJsonValue::String(OWFolderExport::FormatVersion));
    t.Eq(OWJson::Stringify(Json(Text(folder + "/world.json"))), OWJson::Stringify(want),
         "every key the block carries, none added but the version");
}

OW_TEST(folder_export_file_the_fixtures_provenance_is_written_as_given_and_no_producer_is_invented) {
    const std::string folder = Parent() + "/world";
    OWFolderExportReport r = OWFolderExport::ExportFile(FixturePath(), folder);
    t.Ok(r.ok, r.message);
    OWJsonValue doc = Json(Text(FixturePath()));
    t.Ok(doc.Find("world") != nullptr, "the fixture reads");
    if (!doc.Find("world")) return;
    OWJsonValue block = *doc.Find("world");
    OWJsonValue disk = Json(Text(folder + "/world.json"));
    for (const char* key : {"source", "exported_as", "origin"}) {
        t.Ok(disk.Find(key) != nullptr, std::string(key) + " written");
        if (disk.Find(key)) t.Eq(OWJson::Stringify(*disk.Find(key)), OWJson::Stringify(*block.Find(key)), std::string(key) + " verbatim");
    }
    t.Ok(!block.Has("producer"), "the fixture carries no producer");
    t.Ok(!disk.Has("producer"), "so the folder carries none: the file's maker is the folder's maker");
}

OW_TEST(folder_export_file_a_files_producer_source_and_origin_are_written_verbatim) {
    const std::string parent = Parent();
    const std::string world =
        R"({"id":"w1","name":"W","origin":{"source":{"server":"https://a.test","world":"w0","at":"2026-01-01T00:00:00Z"},)"
        R"("producer":{"tool":"atlas","version":"1.0.0","input":"server"}},)"
        R"("source":{"server":"https://www.onlyworlds.com","world":"w1","at":"2026-02-02T00:00:00Z"},)"
        R"("producer":{"version":"9.9.9","tool":"someone-else","input":"server","x_note":1}})";
    OWFolderExportReport r = OWFolderExport::ExportFile(File(parent, "{}", world), parent + "/world");
    t.Ok(r.ok, r.message);
    OWJsonValue disk = Json(Text(parent + "/world/world.json"));
    OWJsonValue given = Json(world);
    for (const char* key : {"origin", "source", "producer"}) {
        t.Ok(disk.Find(key) != nullptr, std::string(key) + " written");
        if (disk.Find(key)) t.Eq(OWJson::Stringify(*disk.Find(key)), OWJson::Stringify(*given.Find(key)), std::string(key) + " as given, keys in its order");
    }
    t.Ok(!disk.Has("exported_as"), "none given, none written");
}

OW_TEST(folder_export_file_a_file_with_no_provenance_gives_a_folder_with_none) {
    const std::string parent = Parent();
    OWFolderExportReport r = OWFolderExport::ExportFile(File(parent, R"({"character":[{"id":"c1","name":"Ann"}]})"), parent + "/world");
    t.Ok(r.ok, r.message);
    t.Eq(Keys(Json(Text(parent + "/world/world.json"))), std::string("id name format_version"),
         "no producer, source, origin or exported_as");
}

// -- One id, one element ----------------------------------------------------------------------------------------------

OW_TEST(folder_export_file_one_id_twice_in_one_type_writes_the_last_body_once) {
    const std::string parent = Parent();
    OWFolderExportReport r = OWFolderExport::ExportFile(
        File(parent, R"({"character":[{"id":"a-1","name":"Old"},{"id":"b-2","name":"Bea"},{"id":"a-1","name":"New"}]})"),
        parent + "/world");
    t.Ok(r.ok, r.message);
    t.Eq(Entries(parent + "/world/elements/character"), std::string("bea--b-2.json new--a-1.json"), "the last body, once");
    t.Eq(r.Total(), static_cast<size_t>(2), "two written");
}

OW_TEST(folder_export_file_a_bodys_own_type_beats_its_group) {
    const std::string parent = Parent();
    OWFolderExportReport r = OWFolderExport::ExportFile(
        File(parent, R"({"character":[{"id":"l-1","type":"location","name":"Keep"}]})"), parent + "/world");
    t.Ok(r.ok, r.message);
    t.Eq(Entries(parent + "/world/elements"), std::string("location"), "the folder the reader would read it from");
}

// -- Refused, nothing left --------------------------------------------------------------------------------------------

OW_TEST(folder_export_file_an_element_with_no_id_is_refused) {
    const std::string parent = Parent();
    const std::string path = File(parent, R"({"character":[{"id":"c1","name":"Ann"},{"name":"Nobody"}]})");
    Refused(t, OWFolderExport::ExportFile(path, parent + "/world"),
            path + "#elements/character/1: no id (a non-empty string)" + Whole, parent);
}

// These two held a refusal of the whole file until 2026-12-26. The day the standard gains a type, that refusal would shut
// everyone on an older package out of their whole world for one new kind, so the group is left out and the report names
// it: what the folder does not hold is told, never lost in silence.
OW_TEST(folder_export_file_a_group_outside_the_22_is_left_out_and_named_and_the_rest_is_written) {
    const std::string parent = Parent();
    OWFolderExportReport r = OWFolderExport::ExportFile(
        File(parent, R"({"character":[{"id":"c1","name":"Ann"}],"widget":[{"id":"x1","name":"Cog"},{"id":"x2","name":"Cam"}],"vessel":[]})"),
        parent + "/world");
    t.Ok(r.ok, r.message);
    t.Eq(r.message, std::string(), "no message on a folder written");
    t.Eq(r.Total(), static_cast<size_t>(1), "one written");
    t.Ok(r.groups_left_out == std::map<std::string, size_t>{{"vessel", 0}, {"widget", 2}},
         "each group by its key, with how many bodies it held");
    t.Eq(Entries(parent + "/world/elements"), std::string("character"), "no folder for either");
    std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(parent + "/world");
    t.Ok(w && w->elements.size() == 1 && w->errors.empty(), "the folder reads, with nothing in it passed over");
}

OW_TEST(folder_export_file_a_group_outside_the_22_writes_no_body_even_one_that_declares_one_of_them) {
    // A body in such a group is of a kind this package does not know, whatever it declares, and what the group holds is
    // not looked at: an entry with no id, or a group that is no list, refuses nothing there.
    const std::string parent = Parent();
    OWFolderExportReport r = OWFolderExport::ExportFile(
        File(parent, R"({"widget":[{"id":"c1","type":"character","name":"Ann"},{"name":"No id"},7],"gadget":{"id":"g1"}})"),
        parent + "/world");
    t.Ok(r.ok, r.message);
    t.Eq(r.Total(), static_cast<size_t>(0), "none written");
    t.Ok(r.groups_left_out == std::map<std::string, size_t>{{"gadget", 0}, {"widget", 3}}, "both named; no list counts 0");
    t.Eq(Entries(parent + "/world"), std::string("world.json"), "no element folder");
}

OW_TEST(folder_export_file_the_groups_left_out_are_named_only_of_a_folder_that_was_written) {
    const std::string parent = Parent();
    OWFolderExportReport whole = OWFolderExport::ExportFile(FixturePath(), parent + "/world");
    t.Ok(whole.ok && whole.groups_left_out.empty(), "a file of the 22 leaves nothing out: " + whole.message);
    OWFiles::RemoveTree(parent + "/world");
    const std::string path = File(parent, R"({"widget":[{"id":"x1"}],"character":[{"name":"Nobody"}]})");
    OWFolderExportReport r = OWFolderExport::ExportFile(path, parent + "/world");
    Refused(t, r, path + "#elements/character/0: no id (a non-empty string)" + Whole, parent);
    t.Ok(r.groups_left_out.empty(), "nothing was written, so nothing was left out of it");
}

OW_TEST(folder_export_file_a_group_that_is_not_a_list_and_an_entry_that_is_not_an_object_are_refused) {
    const std::string parent = Parent();
    std::string path = File(parent, R"({"character":{"id":"c1"}})");
    Refused(t, OWFolderExport::ExportFile(path, parent + "/world"), path + "#elements/character: not a list" + Whole, parent);
    path = File(parent, R"({"character":[{"id":"c1","name":"Ann"},"c2"]})");
    Refused(t, OWFolderExport::ExportFile(path, parent + "/world"), path + "#elements/character/1: not an object" + Whole,
            parent);
}

OW_TEST(folder_export_file_elements_missing_or_not_an_object_is_refused) {
    const std::string parent = Parent();
    std::string path = File(parent, R"([{"id":"c1","type":"character"}])");
    Refused(t, OWFolderExport::ExportFile(path, parent + "/world"),
            path + " is not an OnlyWorlds world export (its elements is not an object); nothing was written.", parent);
    const std::string none = R"({"format":"onlyworlds-world-export","world":{"id":"w1","name":"W"}})";
    OWFiles::Write(path, OWBytes(none.begin(), none.end()));
    Refused(t, OWFolderExport::ExportFile(path, parent + "/world"),
            path + " is not an OnlyWorlds world export (it has no elements); nothing was written.", parent);
}

OW_TEST(folder_export_file_one_id_under_two_types_is_refused) {
    const std::string parent = Parent();
    const std::string path = File(parent, R"({"location":[{"id":"same","name":"B"}],"character":[{"id":"same","name":"A"}]})");
    Refused(t, OWFolderExport::ExportFile(path, parent + "/world"),
            "Element id same came back under both character and location; nothing was written.", parent);
}

OW_TEST(folder_export_file_an_occupied_folder_is_refused_and_left_as_it_was) {
    const std::string parent = Parent();
    const std::string folder = parent + "/world";
    OWFiles::Write(folder + "/notes.txt", OWBytes{'m', 'i', 'n', 'e'});
    const std::string path = File(parent, R"({"character":[{"id":"c1","name":"Ann"}]})");
    OWFolderExportReport r = OWFolderExport::ExportFile(path, folder);
    t.Ok(!r.ok, "refused");
    t.Eq(r.message, "'" + folder + "' exists and is not an empty directory; a world folder is written whole, once. Nothing was read.",
         "the message");
    t.Eq(Entries(folder), std::string("notes.txt"), "the folder as it was");
    t.Eq(Entries(parent), std::string("download.json world"), "no build beside it");
}

OW_TEST(folder_export_file_an_id_that_cannot_be_a_file_name_is_refused) {
    const std::string parent = Parent();
    const std::string path = File(parent, R"({"character":[{"id":"c-1","name":"Fine"},{"id":"../x","name":""}]})");
    OWFolderExportReport r = OWFolderExport::ExportFile(path, parent + "/world");
    t.Ok(!r.ok, "refused");
    t.Ok(r.message.find("../x") != std::string::npos, "names the id: " + r.message);
    t.Eq(Entries(parent), std::string("download.json"), "nothing left");
}

OW_TEST(folder_export_file_a_file_the_reader_refuses_is_refused_in_the_readers_words) {
    const std::string parent = Parent();
    const std::string path = parent + "/download.json";
    const std::string text = R"({"format":"something-else","world":{"id":"w1","name":"W"}})";
    OWFiles::Write(path, OWBytes(text.begin(), text.end()));
    Refused(t, OWFolderExport::ExportFile(path, parent + "/world"),
            path + " is not an OnlyWorlds world export (format is 'something-else', not 'onlyworlds-world-export'); "
                   "nothing was written.",
            parent);
    OWFolderExportReport none = OWFolderExport::ExportFile(parent + "/absent.json", parent + "/world");
    t.Ok(!none.ok, "no file");
    t.Eq(Entries(parent), std::string("download.json"), "nothing left");
}

OW_TEST(folder_export_file_a_world_block_with_no_name_is_refused) {
    const std::string parent = Parent();
    Refused(t, OWFolderExport::ExportFile(File(parent, "{}", R"({"id":"w1"})"), parent + "/world"),
            "world.json requires a string name, which may be empty (folder spec section 4.1); nothing was written.", parent);
}
