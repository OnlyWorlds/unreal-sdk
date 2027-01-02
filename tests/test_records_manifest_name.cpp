// records/RECORDS.json says which producers under records/ are private, and it is read as written. Held in another letter
// case (records/records.json) no reader finds it, so a world packed with it would carry the private records. Every door
// that packs a world asks the name first and refuses with the cause name_case, nothing written, unless the private records
// are asked for. A reader reads such a world as it did, and so does WriteFolder write it: a folder written back is the same
// world, its private records always with it.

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

const std::string Secret = "records/lab/secret.txt";

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

bool Holds(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

// A world whose producer `lab` is private, its list at each of `lists`.
OWFileMap Files(const std::vector<std::string>& lists) {
    OWFileMap files = {{"world.json", Bytes(R"({"id": "w1", "name": "W"})")},
                       {"elements/character/a.json", Bytes(R"({"id": "a", "name": "Ana"})")},
                       {Secret, Bytes("private")},
                       {"records/open/ledger.txt", Bytes("open")}};
    for (const std::string& at : lists) files[at] = Bytes(R"([{"producer": "lab", "private": true}, {"producer": "open"}])");
    return files;
}

std::string Sentence(const std::string& name) {
    return "name_case: records/" + name + " has to be called RECORDS.json: under its own name nothing says which records are "
           "private. Rename it, or ask for the private records too";
}

// Each test's own folder, on disk and gone with it: the world at `root`, and what Pack writes at `archive`.
struct Scratch {
    std::string base, root, archive;
    OWFileMap files;
    OWPacked whole;  // the same files as a world file another writer made
    Scratch(const std::string& name, const std::vector<std::string>& lists)
        : base(P().tmp + "/records-name/" + name), root(base + "/w"), archive(base + "/out.owworld"), files(Files(lists)) {
        OWFiles::RemoveTree(base);
        for (const auto& kv : files) OWFiles::Write(root + "/" + kv.first, kv.second);
        whole = OWWorldArchive::PackFiles(files, "w");
    }
    ~Scratch() { OWFiles::RemoveTree(P().tmp + "/records-name"); }
};

struct Door {
    std::string name;
    std::function<OWPacked(bool include_private, bool include_hidden)> pack;
};

std::vector<Door> Doors(const Scratch& s) {
    const auto of = [](const std::unique_ptr<OWWorld>& w, bool priv, bool hidden) {
        if (w) return w->Pack("w", false, priv, false, hidden);
        OWPacked none;
        none.message = "the world did not read";
        return none;
    };
    return {
        {"PackWorld", [&s](bool p, bool h) { return OWWorldArchive::PackWorld(s.files, "w", false, p, false, h); }},
        {"PackFolder", [&s](bool p, bool h) { return OWWorldArchive::PackFolder(s.root, false, p, false, h); }},
        {"Pack, to a file", [&s](bool p, bool h) { return OWWorldArchive::Pack(s.root, s.archive, false, p, false, h); }},
        {"OWWorld::Pack, read from memory", [&s, of](bool p, bool h) { return of(OWWorld::FromFiles(s.files), p, h); }},
        {"OWWorld::Pack, read from a folder", [&s, of](bool p, bool h) { return of(OWWorld::ReadFolder(s.root), p, h); }},
        {"OWWorld::Pack, read from a world file",
         [&s, of](bool p, bool h) { return of(OWWorld::FromFiles(OWWorldArchive::Read(s.whole.bytes).files), p, h); }}};
}

std::string Side(bool include_hidden) { return include_hidden ? " (copy)" : " (share)"; }

}  // namespace

OW_TEST(records_manifest_in_another_case_refuses_every_pack) {
    // The last is a long s (U+017F), one letter with s by OW-18's fold.
    for (const std::string& name : {std::string("records.json"), std::string("Records.json"), std::string("RECORDS.JSON"),
                                    std::string("record\xC5\xBF.json")}) {
        const Scratch s("refused", {"records/" + name});
        for (const Door& door : Doors(s)) {
            for (const bool hidden : {true, false}) {
                const std::string at = name + ", " + door.name + Side(hidden);
                const OWPacked packed = door.pack(false, hidden);
                t.Eq(OWWorldArchive::Read(packed.bytes).files.count(Secret), size_t(0), at + ": secret.txt stays home");
                t.Ok(!packed.ok && Holds(packed.message, Sentence(name)), at + ": refused, and why: " + packed.message);
                t.Ok(packed.bytes.empty() && packed.names.empty(), at + ": nothing packed");
                t.Ok(!OWFiles::IsFile(s.archive), at + ": no file left");
                OWFiles::RemoveTree(s.archive);
            }
        }
    }
}

OW_TEST(records_manifest_refusal_leaves_the_file_already_there) {
    const Scratch s("kept", {"records/records.json"});
    OWFiles::Write(s.archive, Bytes("yesterday's"));
    t.Ok(!OWWorldArchive::Pack(s.root, s.archive).ok, "refused");
    OWBytes held;
    t.Ok(OWFiles::Read(s.archive, held) && held == Bytes("yesterday's"), "the file that was there is untouched");
}

OW_TEST(records_manifest_as_written_keeps_the_private_records_home) {
    const Scratch s("as-written", {"records/RECORDS.json"});
    for (const Door& door : Doors(s)) {
        for (const bool hidden : {true, false}) {
            const std::string at = door.name + Side(hidden);
            const OWPacked packed = door.pack(false, hidden);
            t.Ok(packed.ok, at + ": packed: " + packed.message);
            const OWFileMap got = OWWorldArchive::Read(packed.bytes).files;
            t.Eq(got.count(Secret), size_t(0), at + ": secret.txt stays home");
            t.Eq(got.count("records/open/ledger.txt") + got.count("records/RECORDS.json"), size_t(2), at + ": the rest travels");
            t.Ok(packed.left_out == std::vector<std::string>{"lab"}, at + ": and is named");
        }
    }
}

OW_TEST(records_manifest_in_another_case_goes_through_with_the_private_records_asked_for) {
    const Scratch s("asked", {"records/records.json"});
    for (const Door& door : Doors(s)) {
        for (const bool hidden : {true, false}) {
            const std::string at = door.name + Side(hidden);
            const OWPacked packed = door.pack(true, hidden);
            t.Ok(packed.ok, at + ": packed: " + packed.message);
            t.Ok(OWWorldArchive::Read(packed.bytes).files == s.files, at + ": every file, byte for byte");
        }
    }
}

OW_TEST(records_manifest_name_deeper_down_is_nobodys_list) {
    // A producer's own file, and a folder of that name: neither is the list, with one and without.
    for (const bool listed : {false, true}) {
        std::vector<std::string> lists = {"records/open/records.json", "records/open/RECORDS.json.d/Records.json"};
        if (listed) lists.push_back("records/RECORDS.json");
        const Scratch s("deeper", lists);
        for (const Door& door : Doors(s)) {
            for (const bool hidden : {true, false}) {
                const std::string at = door.name + Side(hidden) + (listed ? ", beside a list" : ", with no list");
                const OWPacked packed = door.pack(false, hidden);
                t.Ok(packed.ok, at + ": packed: " + packed.message);
                const OWFileMap got = OWWorldArchive::Read(packed.bytes).files;
                t.Eq(got.count("records/open/records.json"), size_t(1), at + ": it travels with its producer");
                t.Eq(got.count(Secret), size_t(listed ? 0 : 1), at + ": and says nothing of another's");
            }
        }
    }
    OWFileMap folder = Files({});
    folder["records/records.json/note.txt"] = Bytes("a producer named so");
    t.Ok(OWWorldArchive::PackWorld(folder, "w").ok, "a folder named records.json is a producer, no list");
}

OW_TEST(records_manifest_in_both_cases_is_the_collision_it_was) {
    // In memory alone: a disk that ignores case holds one of the two.
    const OWFileMap files = Files({"records/RECORDS.json", "records/records.json"});
    const OWPacked packed = OWWorldArchive::PackWorld(files, "w");
    t.Ok(!packed.ok && Holds(packed.message, "collision") && !Holds(packed.message, "name_case"), "as before: " + packed.message);
    t.Ok(packed.bytes.empty(), "nothing packed");
}

OW_TEST(records_manifest_in_another_case_is_read_and_written_back_as_before) {
    const Scratch s("read", {"records/records.json"});
    const OWArchiveRead file = OWWorldArchive::Read(s.whole.bytes);
    t.Ok(file.ok && file.files == s.files, "a world file reads, every file held: " + file.message);
    const std::vector<std::pair<std::string, std::unique_ptr<OWWorld>>> worlds = [&] {
        std::vector<std::pair<std::string, std::unique_ptr<OWWorld>>> out;
        out.emplace_back("from a folder", OWWorld::ReadFolder(s.root));
        out.emplace_back("from memory", OWWorld::FromFiles(s.files));
        return out;
    }();
    for (const auto& [from, w] : worlds) {
        if (!w) {
            t.Fail(from + ": the world does not read");
            continue;
        }
        t.Ok(w->elements.size() == 1 && w->errors.empty(), from + ": read, and nothing said");
        t.Eq(w->other_files.count("records/records.json") + w->other_files.count(Secret), size_t(2), from + ": its records held");
        const std::string back = s.base + "/back";
        std::string error;
        t.Ok(w->WriteFolder(back, false, &error), from + ": written to a folder: " + error);
        OWFileMap got;
        OWWorldArchive::CollectRecords(back, got);
        t.Eq(got.count("records/records.json") + got.count(Secret), size_t(2), from + ": the same world");
        OWFiles::RemoveTree(back);
    }
}
