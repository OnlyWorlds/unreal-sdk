// A share, a world file made for somebody else, through each of the doors that make one: the files in memory
// (PackWorld), a folder on disk (PackFolder), and a world read and packed (OWWorld::Pack), read from memory, from a
// folder and from a world file. Four kinds of file stay home through all of them: the api block of world.json, which can
// hold a key; the records their producer marked private; a tool's dot-folder, which can hold copies of hidden elements;
// and any file beside the world's own parts. From 0.3.0 to 0.35.0 the last two went along from memory and from a world file.
// A copy, for oneself, through the same doors: the files beside the world's own stay home too (an .env holds a key), and
// a tool's dot-folder goes along where the caller hands it over, as the TypeScript SDK's writeWorldFile takes it.

#include "ow_test.h"

#include "OWFiles.h"
#include "OWWorld.h"
#include "OWWorldArchive.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace OnlyWorlds;
using owtest::P;

namespace {

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

const OWFileMap& Files() {
    static const OWFileMap files = {
        {"world.json", Bytes(R"({"id": "w1", "name": "W", "api": {"key": "SECRET"}})")},
        {"elements/character/a.json", Bytes(R"({"id": "a", "name": "Ana"})")},
        {"elements/character/h.json", Bytes(R"({"id": "h", "name": "Veiled", "hidden": true})")},
        {"records/RECORDS.json", Bytes(R"([{"producer": "Lab", "private": true}, {"producer": "open"}])")},
        {"records/lab/ledger.txt", Bytes("private")},
        {"records/open/ledger.txt", Bytes("open")},
        {".atlas/quarantine/h.json", Bytes(R"({"id": "h", "name": "Veiled", "hidden": true})")},
        {".env", Bytes("KEY=1")},
        {"notes.md", Bytes("The priest did it.")},
        {"drafts/one.json", Bytes(R"({"id": "d"})")}};
    return files;
}

OWPacked ShareOf(const std::unique_ptr<OWWorld>& w) { return w->Pack("w", false, false, false, false); }

}  // namespace

OW_TEST(share_four_kinds_of_file_stay_home_through_every_door) {
    const std::string root = P().tmp + "/share-doors/w";
    OWFiles::RemoveTree(root);
    for (const auto& kv : Files()) OWFiles::Write(root + "/" + kv.first, kv.second);
    // A private copy that carries a tool's folder, as another writer may make one.
    const OWPacked whole = OWWorldArchive::PackFiles(Files(), "w");
    const std::vector<std::pair<std::string, std::function<OWPacked()>>> doors = {
        {"PackWorld", [&] { return OWWorldArchive::PackWorld(Files(), "w", false, false, false, false); }},
        {"PackFolder", [&] { return OWWorldArchive::PackFolder(root, false, false, false, false); }},
        {"OWWorld::Pack, read from memory", [&] { return ShareOf(OWWorld::FromFiles(Files())); }},
        {"OWWorld::Pack, read from a folder", [&] { return ShareOf(OWWorld::ReadFolder(root)); }},
        {"OWWorld::Pack, read from a world file", [&] { return ShareOf(OWWorld::FromFiles(OWWorldArchive::Read(whole.bytes).files)); }}};
    for (const auto& [door, pack] : doors) {
        const OWPacked share = pack();
        t.Ok(share.ok, door + ": packed (" + share.message + ")");
        const OWArchiveRead back = OWWorldArchive::Read(share.bytes);
        const std::string world(back.held_world_json.begin(), back.held_world_json.end());
        t.Ok(world.find("SECRET") == std::string::npos && !world.empty(), door + ": no api block");
        t.Eq(back.files.count("records/lab/ledger.txt"), size_t(0), door + ": no private record");
        t.Eq(back.files.count("records/open/ledger.txt"), size_t(1), door + ": an open one travels");
        t.Eq(back.files.count(".atlas/quarantine/h.json"), size_t(0), door + ": nothing of a tool's dot-folder");
        t.Eq(back.files.count(".env") + back.files.count("notes.md") + back.files.count("drafts/one.json"), size_t(0),
             door + ": no file beside the world's own");
        t.Eq(back.files.count("elements/character/h.json"), size_t(0), door + ": no hidden element");
        t.Eq(back.files.size(), size_t(4), door + ": world.json, one element, two of the records, and nothing else");
    }
    OWFiles::RemoveTree(P().tmp + "/share-doors");
}

OW_TEST(copy_takes_the_worlds_own_files_and_no_other_through_every_door) {
    const std::string root = P().tmp + "/copy-doors/w";
    OWFiles::RemoveTree(root);
    OWFileMap files = Files();
    files["media/.x/a.png"] = Bytes("P");
    files["media/a.meta"] = Bytes("M");
    files["records/open/.cursor"] = Bytes("1");
    for (const auto& kv : files) OWFiles::Write(root + "/" + kv.first, kv.second);
    const OWPacked whole = OWWorldArchive::PackFiles(files, "w");
    const auto copy_of = [](const std::unique_ptr<OWWorld>& w) { return w->Pack("w"); };
    struct Door {
        std::string name;
        bool handed;  // the dot-folder is among the files the door is given
        std::function<OWPacked()> pack;
    };
    const std::vector<Door> doors = {
        {"PackWorld", true, [&] { return OWWorldArchive::PackWorld(files, "w"); }},
        {"PackFolder", false, [&] { return OWWorldArchive::PackFolder(root); }},
        {"OWWorld::Pack, read from memory", true, [&] { return copy_of(OWWorld::FromFiles(files)); }},
        {"OWWorld::Pack, read from a folder", false, [&] { return copy_of(OWWorld::ReadFolder(root)); }},
        {"OWWorld::Pack, read from a world file", true, [&] { return copy_of(OWWorld::FromFiles(OWWorldArchive::Read(whole.bytes).files)); }}};
    for (const Door& door : doors) {
        const OWPacked copy = door.pack();
        t.Ok(copy.ok, door.name + ": packed (" + copy.message + ")");
        const OWFileMap got = OWWorldArchive::Read(copy.bytes).files;
        t.Eq(got.count(".env"), size_t(0), door.name + ": no .env");
        t.Eq(got.count("notes.md") + got.count("drafts/one.json"), size_t(0), door.name + ": no other file beside the world's own");
        t.Eq(got.count("media/.x/a.png") + got.count("media/a.meta"), size_t(0), door.name + ": no dot-name and no .meta under media/");
        t.Eq(got.count(".atlas/quarantine/h.json"), size_t(door.handed ? 1 : 0), door.name + ": a tool's dot-folder where it is handed over");
        t.Eq(got.count("elements/character/h.json"), size_t(1), door.name + ": a hidden element travels");
        t.Eq(got.count("records/open/.cursor"), size_t(1), door.name + ": records/ whole, a producer's dot-file too");
        t.Eq(got.size(), size_t(door.handed ? 7 : 6), door.name + ": and nothing else");
    }
    OWFiles::RemoveTree(P().tmp + "/copy-doors");
}
