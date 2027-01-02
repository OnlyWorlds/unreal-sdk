// A Map's picture by its image_media_id, the one rule the share and the map frame both ask (OWMapPictures.h, private to
// the core). The share's side of it is in the standard's cases (test_share_cases.cpp, 12, 13 and 22 to 29); here the
// helper alone, on a world as the frame hands it over: its files may hold what no world file does, a dot-folder's notes.

#include "ow_test.h"

#include "../Plugin/OnlyWorlds/Core/Private/OWMapPictures.h"
#include "OWWorld.h"

#include <memory>
#include <string>

using namespace OnlyWorlds;

namespace {

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

// The picture of the Map m1, whose image_media_id is "p", among these media files; "" for none.
std::string PictureOf(OWFileMap files, const std::string& map = R"({"id": "m1", "name": "M", "image_media_id": "p"})") {
    files["world.json"] = Bytes(R"({"id": "w1", "name": "W"})");
    files["elements/map/m.json"] = Bytes(map);
    const std::unique_ptr<OWWorld> world = OWWorld::FromFiles(files);
    const OWMapPicture p = OWMapPictures(world->other_files).Of(*world->Get("m1"));
    return p.file.empty() && p.note.empty() ? "" : p.file + " by " + p.note;
}

OWBytes Note(const std::string& filename) { return Bytes("{\"id\": \"p\", \"filename\": \"" + filename + "\"}"); }

}  // namespace

OW_TEST(map_pictures_one_note_and_the_file_beside_it) {
    const OWBytes png = Bytes("P");
    t.Eq(PictureOf({{"media/m1/p.meta.json", Note("new.png")}, {"media/m1/new.png", png}, {"media/m1/a-old.png", png}}),
         std::string("media/m1/new.png by media/m1/p.meta.json"), "the one the note names, not the first in order");
    t.Eq(PictureOf({{"media/other/p.meta.json", Note("new.webp")}, {"media/other/new.webp", png}}),
         std::string("media/other/new.webp by media/other/p.meta.json"), "anywhere under media/, of any kind");
    t.Eq(PictureOf({{"media/m1/p.meta.json", Note("new.png")}, {"media/new.png", png}}), std::string(), "no such file beside it");
    t.Eq(PictureOf({{"media/a/p.meta.json", Note("x.png")}, {"media/a/x.png", png}, {"media/b/p.meta.json", Note("x.png")}}),
         std::string(), "two notes of one name");
    t.Eq(PictureOf({{"media/a/p.meta.json", Note("x.png")}, {"media/a/x.png", png}, {"media/.old/p.meta.json", Note("x.png")}}),
         std::string("media/a/x.png by media/a/p.meta.json"), "one in a dot-folder does not count");
    t.Eq(PictureOf({{"media/.old/p.meta.json", Note("x.png")}, {"media/.old/x.png", png}}), std::string(), "nor name");
    t.Eq(PictureOf({{"media/a/p.meta.json", Note(".x.png")}, {"media/a/.x.png", png}}), std::string(), "a dot-file is no picture");
    t.Eq(PictureOf({{"media/a/p.meta.json", Note("../x.png")}, {"media/x.png", png}}), std::string(), "a filename that leads out");
    t.Eq(PictureOf({{"media/a/p.meta.json", Note("")}}), std::string(), "an empty filename");
    t.Eq(PictureOf({{"media/a/p.meta.json", Note("x.png")}, {"media/a/x.png", png}}, R"({"id": "m1", "type": "object", "image_media_id": "p"})"),
         std::string(), "an element that says it is no Map");
}
