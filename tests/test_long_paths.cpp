// A world whose files lie at Windows' path limit or past it (260 characters) opens, saves, deletes and packs as any other.
// A program without the long-path mark, or on a machine whose LongPathsEnabled is off (Windows' default), is served nothing
// there by the plain path. This test program carries no mark, so it stands for both. Other systems have no such limit and
// pass as well.

#include "ow_test.h"

#include "OWFiles.h"
#include "OWJson.h"
#include "OWWorld.h"
#include "OWWorldArchive.h"

#include <string>

using namespace OnlyWorlds;
using owtest::P;

namespace {

const std::string IdA = "019a9200-0000-7000-8000-00000000000a";
const std::string InWorld = "/elements/character/a.json";

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

// A folder under the scratch one whose absolute path is exactly this long.
std::string FolderOf(const std::string& tag, size_t length) {
    std::string base = OWFiles::Absolute(P().tmp + "/long-" + tag);
    OWFiles::RemoveTree(base);
    std::string dir = base;
    while (dir.size() < length) {
        size_t left = length - dir.size() - 1;
        dir += "/" + std::string(left > 101 ? 100 : left, 'd');
    }
    return dir;
}

void Clear(const std::string& tag) { OWFiles::RemoveTree(OWFiles::Absolute(P().tmp + "/long-" + tag)); }

bool PutWorld(const std::string& root) {
    return OWFiles::Write(root + "/world.json", Bytes("{\"id\": \"019a9200-0000-7000-8000-000000000001\", \"name\": \"W\"}")) &&
           OWFiles::Write(root + InWorld, Bytes("{\"id\": \"" + IdA + "\", \"name\": \"Ann\"}"));
}

}  // namespace

OW_TEST(long_paths_a_world_opens_at_any_depth) {
    for (size_t length : {259, 260, 261, 420}) {
        std::string at = std::to_string(length);
        std::string root = FolderOf("open", length - InWorld.size());
        t.Eq((root + InWorld).size(), length, "the element's path");
        t.Ok(PutWorld(root), at + ": written");
        t.Ok(OWFiles::IsFile(root + InWorld) && !OWFiles::IsLink(root + InWorld), at + ": a file, and no link");
        t.Eq(OWFiles::Look(root + "/elements/character").files.size(), size_t(1), at + ": listed");
        auto world = OWWorld::ReadFolder(root);
        t.Ok(world != nullptr, at + ": read");
        if (world) t.Ok(world->Get(IdA) != nullptr && world->errors.empty(), at + ": its element served, nothing skipped");
    }
    Clear("open");
}

OW_TEST(long_paths_an_element_is_saved_and_deleted) {
    std::string root = FolderOf("save", 300);
    t.Ok(PutWorld(root), "written");
    auto world = OWWorld::ReadFolder(root);
    if (!world) return t.Fail("not read");
    OWJsonValue body = OWJsonValue::Object();
    body.Set("id", OWJsonValue::String("019a9200-0000-7000-8000-00000000000b"));
    body.Set("name", OWJsonValue::String("Bea"));
    world->Add("character", body);
    std::string error;
    t.Ok(world->WriteFolder(root, true, &error), "saved: " + error);
    t.Eq(OWFiles::List(root + "/elements/character", false).size(), size_t(2), "beside the first");
    t.Ok(OWWorld::DeleteElement(root, IdA, &error), "deleted: " + error);
    t.Eq(OWFiles::List(root + "/elements/character", false).size(), size_t(1), "one left");
    Clear("save");
}

OW_TEST(long_paths_a_world_is_packed_and_its_archive_opened) {
    std::string folder = FolderOf("pack", 300);
    t.Ok(PutWorld(folder + "/world"), "written");
    OWPacked packed = OWWorldArchive::Pack(folder + "/world", folder + "/w.owworld");
    t.Ok(packed.ok, "packed: " + packed.message);
    OWBytes raw;
    t.Ok(OWFiles::Read(folder + "/w.owworld", raw), "the archive is there");
    OWArchiveRead read = OWWorldArchive::Read(raw);
    t.Ok(read.ok, "and opens");
    t.Ok(OWFiles::Move(folder + "/w.owworld", folder + "/moved.owworld") && OWFiles::Remove(folder + "/moved.owworld"),
         "moved and removed");
    Clear("pack");
}

OW_TEST(long_paths_a_path_with_a_way_back_in_it_reaches_as_far) {
    // The form without a limit is taken as it is written, so ".." and "/" are settled before it.
    std::string side = P().tmp + "/long-near/" + std::string(100, 'n');
    std::string root = side + "/../" + std::string(100, 'm') + "/" + std::string(100, 'o');
    t.Ok(OWFiles::MakeDirs(side) && OWFiles::Write(root + "/a.txt", Bytes("a")), "written");
    OWBytes raw;
    t.Ok(OWFiles::Read(root + "/a.txt", raw), "read by the same path");
    t.Ok(OWFiles::Read(OWFiles::Absolute(root) + "/a.txt", raw), "and by the settled one");
    t.Eq(raw.size(), size_t(1), "its one byte");
    Clear("near");
}

OW_TEST(long_paths_a_tree_is_removed_from_above_the_limit_and_no_path_is_no_folder) {
    std::string root = FolderOf("tree", 300);
    t.Ok(PutWorld(root), "written");
    std::string top = P().tmp + "/long-tree";
    t.Ok(OWFiles::IsDir(top) && OWFiles::RemoveTree(top) && !OWFiles::IsDir(top), "removed by its short top");
    t.Ok(OWFiles::List("", false).empty() && OWFiles::Look("").files.empty() && !OWFiles::IsDir(""), "\"\" lists nothing");
}
