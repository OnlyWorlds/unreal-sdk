// An element taken out of a world: OWWorld::Remove in memory, OWWorld::DeleteElement on disk. The delete is the Unity
// SDK's OWFolderWriter.DeleteElement (Tests/Editor/OWFolderWriterTests.cs, OWFolderNamesTests.cs) and the Godot SDK's
// OWWorld.delete_element (tests/test_world_delete.gd), searching what this core's reader serves from (ReadFolder:
// elements/ and spatial/'s four); Remove is the Godot SDK's remove_element, the in-memory half Unity has no model for.
// Each folder is made in the build's scratch folder and removed after.

#include "ow_test.h"

#include "OWFiles.h"
#include "OWJson.h"
#include "OWWorld.h"

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace OnlyWorlds;
using owtest::P;

namespace {

const char* const WorldJson = "{\"id\": \"w1\", \"name\": \"Delete\"}";

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

std::string Body(const std::string& id, const std::string& name) {
    return "{\"id\": \"" + id + "\", \"name\": \"" + name + "\"}";
}

// A world folder in the scratch folder: world.json and each file given, by its path inside the world.
std::string Folder(const std::string& label, const std::map<std::string, std::string>& files, bool world = true) {
    std::string root = P().tmp + "/delete-" + label;
    OWFiles::RemoveTree(root);
    OWFiles::MakeDirs(root);
    if (world) OWFiles::Write(root + "/world.json", Bytes(WorldJson));
    for (const auto& [rel, text] : files) OWFiles::Write(root + "/" + rel, Bytes(text));
    return root;
}

bool There(const std::string& root, const std::string& rel) { return OWFiles::IsFile(root + "/" + rel); }

bool Holds(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::unique_ptr<OWWorld> InMemory(const std::map<std::string, std::string>& files) {
    OWFileMap map;
    map["world.json"] = Bytes(WorldJson);
    for (const auto& [rel, text] : files) map[rel] = Bytes(text);
    return OWWorld::FromFiles(map);
}

}  // namespace

// Unity OWFolderWriterTests.cs:736; Godot test_world_delete.gd.
OW_TEST(world_delete_removes_by_id_not_by_name_and_a_second_delete_finds_none) {
    std::string root = Folder("by-id", {{"elements/character/wolf--00000001.json", Body("wolf-1", "Wolf")},
                                        {"elements/character/wolf--00000002.json", Body("wolf-2", "Wolf")}});
    std::string error = "unset";
    t.Ok(OWWorld::DeleteElement(root, "wolf-1", &error), "removed");
    t.Eq(error, std::string(), "no error");
    t.Ok(!There(root, "elements/character/wolf--00000001.json"), "its file is gone");
    t.Ok(There(root, "elements/character/wolf--00000002.json"), "the other Wolf, same name, stays");
    t.Ok(There(root, "world.json"), "world.json stays");
    error = "unset";
    t.Ok(!OWWorld::DeleteElement(root, "wolf-1", &error), "a second delete finds none");
    t.Eq(error, std::string(), "and that is no error");
    std::unique_ptr<OWWorld> back = OWWorld::ReadFolder(root);
    t.Ok(back && !back->Get("wolf-1") && back->Get("wolf-2"), "the reader serves the one left");
    OWFiles::RemoveTree(root);
}

// Unity OWFolderWriterTests.cs:749: an element whose type changed since it was written sits in another type folder.
OW_TEST(world_delete_finds_the_element_in_whichever_type_folder_holds_it) {
    std::string root = Folder("any-type", {{"elements/location/ana--0000ab01.json", Body("ab01", "Ana")},
                                           {"elements/character/bo--0000ab02.json", Body("ab02", "Bo")}});
    t.Ok(OWWorld::DeleteElement(root, "ab01"), "removed");
    t.Ok(!There(root, "elements/location/ana--0000ab01.json"), "from the location folder");
    t.Ok(There(root, "elements/character/bo--0000ab02.json"), "the character stays");
    OWFiles::RemoveTree(root);
}

// Unity OWFolderNamesTests.cs:365 (only a type folder as written), with this core's reader's spatial/ four: only what
// ReadFolder serves is searched, so nothing else is ever removed.
OW_TEST(world_delete_removes_only_files_the_reader_serves) {
    const std::string body = Body("x1", "X");
    const std::vector<std::string> stay = {
        "elements/character/b.JSON",        // the extension in another case: named by the reader, not read
        "elements/character/.hidden.json",  // a dot file
        "elements/widget/x.json",           // no type
        "elements/Location/x.json",         // a type word in another case
        "elements/.atlas/x.json",           // a tool's own folder
        "elements/x.json",                  // loose in elements/
        "spatial/character/x.json",         // not one of spatial/'s four
        "media/x.json",
        "records/x.json",
        "x.json",
    };
    const std::vector<std::string> go = {"elements/character/x--000000x1.json", "spatial/pin/x--000000x1.json"};
    std::map<std::string, std::string> files;
    for (const std::string& rel : stay) files[rel] = body;
    for (const std::string& rel : go) files[rel] = body;
    std::string root = Folder("served", files);
    std::string error;
    t.Ok(OWWorld::DeleteElement(root, "x1", &error), "removed: " + error);
    for (const std::string& rel : stay) t.Ok(There(root, rel), rel + " stays");
    for (const std::string& rel : go) t.Ok(!There(root, rel), rel + " goes");
    OWFiles::RemoveTree(root);
}

// Unity's loop over every type folder (OWFolderWriter.cs:487-496): every file holding the id goes; the id is compared as
// written, and a file whose body is no object, or whose id is no string, holds no id.
OW_TEST(world_delete_removes_every_file_holding_the_id_as_written_and_nothing_else) {
    std::string root = Folder("every", {
        {"elements/character/wolf--0000wolf.json", Body("wolf", "Wolf")},
        {"elements/creature/wolf--0000wolf.json", Body("wolf", "Wolf")},
        {"elements/creature/wolf-upper.json", Body("Wolf", "Wolf")},
        {"elements/creature/wolf-other.json", Body("wolf2", "Wolf")},
        {"elements/creature/broken.json", "{\"id\": \"wolf\""},
        {"elements/creature/list.json", "[{\"id\": \"wolf\"}]"},
        {"elements/creature/number.json", "{\"id\": 7}"},
        {"elements/creature/nested.json", "{\"x\": {\"id\": \"wolf\"}}"},
    });
    t.Ok(OWWorld::DeleteElement(root, "wolf"), "removed");
    t.Ok(!There(root, "elements/character/wolf--0000wolf.json") && !There(root, "elements/creature/wolf--0000wolf.json"),
         "both files holding the id");
    for (const char* rel : {"elements/creature/wolf-upper.json", "elements/creature/wolf-other.json",
                            "elements/creature/broken.json", "elements/creature/list.json",
                            "elements/creature/number.json", "elements/creature/nested.json"})
        t.Ok(There(root, rel), std::string(rel) + " stays");
    t.Ok(!OWWorld::DeleteElement(root, "7"), "a number id is no id \"7\"");
    t.Ok(There(root, "elements/creature/number.json"), "so it stays");
    OWFiles::RemoveTree(root);
}

// OWFolderWriter.cs:470-472 (the refusal's doc); decision 24: a fixed name alone in another case is refused at every
// folder door.
OW_TEST(world_delete_refuses_a_fixed_name_in_another_case_and_removes_nothing) {
    std::string root = Folder("name-case", {{"Elements/character/wolf--0000wolf.json", Body("wolf", "Wolf")}});
    std::string error;
    t.Ok(!OWWorld::DeleteElement(root, "wolf", &error), "refused");
    t.Ok(Holds(error, "name_case: ") && Holds(error, "'Elements'") && Holds(error, "nothing removed"),
         "the cause, both spellings, and that nothing was removed (" + error + ")");
    t.Ok(There(root, "Elements/character/wolf--0000wolf.json"), "the file stays");
    OWFiles::RemoveTree(root);
}

// OWFolderWriter.cs:480-485: an empty path or id is refused; a folder not there, or one without elements/, holds none.
OW_TEST(world_delete_an_empty_argument_is_refused_and_a_missing_folder_holds_none) {
    std::string error;
    t.Ok(!OWWorld::DeleteElement("", "wolf", &error) && !error.empty(), "an empty path: refused (" + error + ")");
    error.clear();
    std::string root = Folder("empty-args", {{"elements/character/x.json", Body("x", "X")}});
    t.Ok(!OWWorld::DeleteElement(root, "", &error) && !error.empty(), "an empty id: refused (" + error + ")");
    t.Ok(There(root, "elements/character/x.json"), "nothing removed");
    error = "unset";
    t.Ok(!OWWorld::DeleteElement(P().tmp + "/delete-not-there", "x", &error), "no folder");
    t.Eq(error, std::string(), "holds none, no error");
    std::string bare = Folder("no-elements", {});
    error = "unset";
    t.Ok(!OWWorld::DeleteElement(bare, "x", &error), "no elements/");
    t.Eq(error, std::string(), "holds none, no error");
    t.Ok(!OWWorld::DeleteElement(bare, "x") && !OWWorld::DeleteElement("", "x"), "with no error asked for: false alone");
    OWFiles::RemoveTree(root);
    OWFiles::RemoveTree(bare);
}

// ReadFolder's path forms: backslashes, a trailing separator.
OW_TEST(world_delete_takes_the_path_in_the_readers_forms) {
    std::string root = Folder("forms", {{"elements/character/a.json", Body("a", "A")}, {"elements/character/b.json", Body("b", "B")}});
    std::string windows = root;
    std::replace(windows.begin(), windows.end(), '/', '\\');
    t.Ok(OWWorld::DeleteElement(windows + "\\", "a"), "backslashes and a trailing one");
    t.Ok(OWWorld::DeleteElement(root + "/", "b"), "a trailing slash");
    t.Ok(!There(root, "elements/character/a.json") && !There(root, "elements/character/b.json"), "both gone");
    OWFiles::RemoveTree(root);
}

// Godot's remove_element: the world in memory serves it no more and writes it no more.
OW_TEST(world_remove_takes_the_element_out_of_the_world_in_memory) {
    std::unique_ptr<OWWorld> w = InMemory({{"elements/character/ana--0000ab01.json", Body("ab01", "Ana")},
                                           {"elements/character/bo--0000ab02.json", Body("ab02", "Bo")},
                                           {"elements/location/port--0000ab03.json", Body("ab03", "Port")}});
    t.Ok(w->Get("ab01") && w->Get("ab02") && w->Get("ab03"), "three held");
    t.Ok(w->Remove("ab01"), "removed");
    t.Ok(!w->Get("ab01"), "Get serves it no more");
    t.Eq(w->OfType("character").size(), size_t(1), "OfType neither");
    t.Ok(w->Get("ab02") && w->Get("ab02")->Name() == "Bo", "the next one still found by its id, at its new place");
    t.Ok(w->Get("ab03") && w->Get("ab03")->Name() == "Port", "and the one after");
    OWFileMap files = w->ToFiles();
    t.Ok(!files.count("elements/character/ana--0000ab01.json"), "ToFiles writes it no more");
    t.Ok(files.count("elements/character/bo--0000ab02.json") && files.count("elements/location/port--0000ab03.json"),
         "the others written");
    t.Ok(!w->Remove("ab01"), "a second remove: false");
    t.Ok(!w->Remove("nobody"), "an unknown id: false");
    t.Ok(!w->Remove(""), "\"\": false");
    t.Ok(!w->Remove("AB02") && w->Get("ab02"), "the id compared as written");
    t.Eq(w->elements.size(), size_t(2), "two left");
}

// Godot's remove_element: every type that holds the id gives it up, and a body added again under it is served.
OW_TEST(world_remove_takes_the_id_from_every_type_and_a_re_add_is_served) {
    std::unique_ptr<OWWorld> w = InMemory({{"elements/character/dup--00000dup.json", Body("dup", "Dup")},
                                           {"elements/location/dup--00000dup.json", Body("dup", "Dup place")},
                                           {"elements/character/z--0000000z.json", Body("z", "Z")}});
    t.Eq(w->elements.size(), size_t(3), "three bodies, one id under two types");
    t.Ok(w->Remove("dup"), "removed");
    t.Eq(w->elements.size(), size_t(1), "both bodies of the id gone");
    t.Ok(!w->Get("dup") && w->OfType("location").empty(), "under every type");
    t.Ok(w->Get("z") && w->Get("z")->Name() == "Z", "the last one still found");
    t.Eq(w->WriteRefusal(), std::string(), "nothing left for the two-types refusal to name");
    OWJsonValue again = OWJson::Parse(Body("dup", "Dup again")).value;
    w->Add("creature", again);
    t.Ok(w->Get("dup") && w->Get("dup")->Name() == "Dup again", "a re-add is served");
    t.Ok(w->Get("dup") && w->Get("dup")->source_path.empty(), "as a new element, with no file of its own yet");
}

// The two together, as a game keeping its world in a folder uses them: remove, delete, write back, read again.
OW_TEST(world_remove_and_delete_together_keep_the_folder_and_the_world_in_step) {
    std::string root = Folder("together", {{"elements/creature/wolf--0000wolf.json", Body("wolf", "Wolf")},
                                           {"elements/creature/bear--0000bear.json", Body("bear", "Bear")}});
    std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(root);
    t.Ok(w && w->Get("wolf"), "read");
    if (!w) return;
    t.Ok(w->Remove("wolf"), "out of memory");
    std::string error;
    t.Ok(OWWorld::DeleteElement(w->root, "wolf", &error), "out of the folder: " + error);
    w->Get("bear")->Set("name", OWJsonValue::String("Old Bear"));
    t.Ok(w->WriteFolder(root, false, &error), "written back: " + error);
    std::unique_ptr<OWWorld> back = OWWorld::ReadFolder(root);
    t.Ok(back && !back->Get("wolf"), "the wolf stays gone");
    t.Ok(back && back->Get("bear") && back->Get("bear")->Name() == "Old Bear", "the bear's edit kept");
    t.Ok(back && back->errors.empty(), "read clean");
    OWFiles::RemoveTree(root);
}
