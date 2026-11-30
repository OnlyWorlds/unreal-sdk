// A name that is not well-formed Unicode, one that holds half of a surrogate pair, is refused by the archive's name
// check (folder spec section 4.7): no archive can carry it, and written out as UTF-8 it becomes another name. The folder
// writer's id check follows with no word of its own, since it asks the name check of <id>.json. The core holds such a
// half as the three bytes UTF-8 would give its code point (WTF-8, OWUnicode.h), whether it came from a JSON escape
// ("abc\ud800") or from an FString holding one lone unit (OWConvert::Utf8). The same words and cases as the TypeScript
// SDK's test/lone-surrogate.test.mjs (4.227.1) and the Python package's tests/test_lone_surrogate.py.

#include "ow_test.h"

#include "OWFiles.h"
#include "OWJson.h"
#include "OWWorld.h"
#include "OWWorldArchive.h"

#include <memory>
#include <string>

using namespace OnlyWorlds;
using owtest::P;

namespace {

const std::string High = "\xED\xA0\x80";        // U+D800, alone (WTF-8)
const std::string Low = "\xED\xB0\x80";         // U+DC00, alone (WTF-8)
const std::string Fffd = "\xEF\xBF\xBD";        // U+FFFD, the replacement character
const std::string Pair = "\xF0\x9F\x98\x80";    // U+1F600, a whole pair in UTF-16
const std::string Why = "is not well-formed Unicode: it holds half of a surrogate pair";
const std::string WorldJson = "{\"id\": \"w-1\", \"name\": \"W\"}";

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

// A world holding one new character whose body is the JSON text given, parsed as a body off the wire is.
std::unique_ptr<OWWorld> WorldWithBody(owtest::T& t, const std::string& json) {
    OWJsonParseResult r = OWJson::Parse(json);
    t.Ok(r.ok, "the body parses: " + r.error);
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", Bytes(WorldJson)}});
    w->Add("character", r.value);
    return w;
}

std::string Fresh() {
    std::string root = P().tmp + "/lone-surrogate";
    OWFiles::RemoveTree(root);
    OWFiles::MakeDirs(root);
    return root;
}

}  // namespace

OW_TEST(lone_surrogate_the_name_check_refuses_either_half_anywhere_in_the_name) {
    for (const std::string& name : {"abc" + High + ".json", "abc" + Low + ".json", Low + High + ".json", "a" + High + "b.json"})
        t.Eq(OWWorldArchive::SegmentFault(name), Why, OWJson::Quote(name));
    // NameFault names the segment the archive's way (its bytes, as the reader's other refusals show them), then the words.
    t.Eq(OWWorldArchive::NameFault("elements/character/abc" + High + ".json"),
         std::string("segment 'abc\\xed\\xa0\\x80.json' ") + Why, "NameFault names the segment, then the words");
}

OW_TEST(lone_surrogate_a_whole_pair_is_one_character_and_passes) {
    t.Eq(OWWorldArchive::SegmentFault("abc" + Pair + ".json"), std::string(), "a pair passes the name check");
    std::unique_ptr<OWWorld> w = WorldWithBody(t, "{\"id\": \"abc\\ud83d\\ude00\", \"name\": \"\"}");
    t.Eq(w->elements.size() == 1 ? w->elements[0].Id() : std::string(), "abc" + Pair, "the escaped pair is one code point");
    t.Eq(w->WriteRefusal(), std::string(), "no refusal");
    std::string keys;
    for (const auto& kv : w->ToFiles()) keys += kv.first + "\n";
    t.Eq(keys, "elements/character/abc" + Pair + ".json\nworld.json\n", "written under its id");
}

OW_TEST(lone_surrogate_the_id_check_follows_abc_and_a_lone_high_half_is_refused_and_abc_and_fffd_is_written) {
    // As a JSON body carries it.
    std::unique_ptr<OWWorld> w = WorldWithBody(t, "{\"id\": \"abc\\ud800\", \"name\": \"\"}");
    t.Eq(w->elements.size() == 1 ? w->elements[0].Id() : std::string(), "abc" + High, "the core holds the half as WTF-8");
    const std::string want =
        "character element id \"abc\\ud800\" cannot be a file name: as \"abc\\ud800.json\" it " + Why + ".";
    t.Eq(w->WriteRefusal(), want, "WriteRefusal, in the name check's words");
    std::string root = Fresh();
    std::string error;
    bool wrote = true;
    bool threw = false;
    try {
        wrote = w->WriteFolder(root + "/world", false, &error);
    } catch (...) {
        threw = true;
    }
    t.Ok(!threw, "WriteFolder does not throw");
    t.Ok(!wrote, "WriteFolder refuses");
    t.Eq(error, want, "with WriteRefusal's line");
    t.Ok(!OWFiles::IsFile(root + "/world/world.json"), "nothing written");
    OWPacked packed = w->Pack("world");
    t.Ok(!packed.ok && packed.message == want, "Pack refuses with the same words: " + packed.message);

    // The same id, named: the id is checked as <id>.json whatever the element's name.
    t.Eq(WorldWithBody(t, "{\"id\": \"abc\\ud800\", \"name\": \"Probe Name\"}")->WriteRefusal(), want, "named, the same words");

    // abc and U+FFFD is a plain name, and is written.
    std::unique_ptr<OWWorld> ok = WorldWithBody(t, "{\"id\": \"abc\\ufffd\", \"name\": \"\"}");
    t.Eq(ok->WriteRefusal(), std::string(), "U+FFFD: no refusal");
    error.clear();
    t.Ok(ok->WriteFolder(root + "/world", false, &error), "U+FFFD: written: " + error);
    t.Ok(OWFiles::IsFile(root + "/world/elements/character/abc" + Fffd + ".json"), "U+FFFD: at abc and U+FFFD .json");
    OWFiles::RemoveTree(root);
}

OW_TEST(lone_surrogate_the_packer_refuses_a_path_that_is_not_well_formed) {
    // The two beside each other were packed as two entries of one name (an archive a reader refuses as duplicate).
    OWFileMap files = {
        {"world.json", Bytes(WorldJson + "\n")},
        {"elements/character/abc" + High + ".json", Bytes("{\"id\": \"abc\\ud800\"}\n")},
        {"elements/character/abc" + Fffd + ".json", Bytes("{\"id\": \"abc" + Fffd + "\"}\n")},
    };
    OWPacked packed = OWWorldArchive::PackWorld(files, "w");
    t.Ok(!packed.ok, "refused");
    t.Ok(packed.message.find("refused, name: ") != std::string::npos && packed.message.find(Why) != std::string::npos,
         "for a name, in the name check's words: " + packed.message);
    t.Ok(packed.bytes.empty(), "nothing packed");
}
