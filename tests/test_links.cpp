// A world folder is read, packed, written and deleted from through no link inside it (a symbolic link; on Windows a
// junction too), as the Python package (0.188.0, folder.py) and the TypeScript SDK (4.276.0, test/folder-links.test.mjs)
// read one. The reader passes over a link and names it, the archive's writer refuses with `link`, and nothing is removed
// or written through one; the path the caller gives may itself be a link. Each test makes a world beside a folder that is
// none of its business, with links from the one into the other. A junction needs no rights; a link to a file does on
// some Windows accounts, and a case that needs one is skipped there and says so.

#include "ow_test.h"

#include "OWFiles.h"
#include "OWFolderExport.h"
#include "OWWorld.h"
#include "OWWorldArchive.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>
#endif

using namespace OnlyWorlds;
using owtest::P;
namespace fs = std::filesystem;

namespace {

const std::string Outside = "text from outside the world";
const std::string NotRead = ": a link: not followed, so what it leads to was not read";

OWBytes Bytes(const std::string& s) { return OWBytes(s.begin(), s.end()); }

std::string Text(const std::string& path) {
    OWBytes b;
    return OWFiles::Read(path, b) ? std::string(b.begin(), b.end()) : std::string("<no file>");
}

std::string Body(const std::string& id, const std::string& name) {
    return "{\"id\": \"" + id + "\", \"name\": \"" + name + "\"}";
}

bool Holds(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::string Joined(const std::vector<std::string>& v) {
    std::string out;
    for (const std::string& s : v) out += (out.empty() ? "" : " | ") + s;
    return out;
}

#ifdef _WIN32
// Put a reparse point with this tag and data on a file or folder that is there.
bool SetReparse(const std::string& path, DWORD tag, const std::vector<unsigned char>& data) {
    HANDLE h = CreateFileW(fs::u8path(path).c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::vector<unsigned char> buffer(8 + data.size());
    const WORD length = static_cast<WORD>(data.size());
    std::memcpy(buffer.data(), &tag, 4);
    std::memcpy(buffer.data() + 4, &length, 2);
    std::memcpy(buffer.data() + 8, data.data(), data.size());
    DWORD got = 0;
    const BOOL ok = DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, buffer.data(), static_cast<DWORD>(buffer.size()), nullptr, 0,
                                    &got, nullptr);
    CloseHandle(h);
    return ok != 0;
}

bool Junction(const std::string& at, const std::string& to) {
    std::string native = OWFiles::Absolute(to);
    std::replace(native.begin(), native.end(), '/', '\\');
    const std::wstring shown = fs::u8path(native).wstring(), real = L"\\??\\" + shown;
    const WORD real_size = static_cast<WORD>(real.size() * 2), shown_size = static_cast<WORD>(shown.size() * 2);
    const WORD head[4] = {0, real_size, static_cast<WORD>(real_size + 2), shown_size};
    std::vector<unsigned char> data(sizeof head + real_size + 2 + shown_size + 2);
    std::memcpy(data.data(), head, sizeof head);
    std::memcpy(data.data() + sizeof head, real.data(), real_size);
    std::memcpy(data.data() + sizeof head + real_size + 2, shown.data(), shown_size);
    return OWFiles::MakeDirs(at) && SetReparse(at, IO_REPARSE_TAG_MOUNT_POINT, data);
}
#endif

// A world of a Character, an Event, a Pin, a picture and a record, beside a folder outside it. The links made are taken
// away first, each by itself, and only then the scratch folder.
struct Scratch {
    std::string base, world, outside;
    std::vector<std::string> links;

    explicit Scratch(const std::string& label) {
        base = OWFiles::Absolute(P().tmp + "/links-" + label);
        world = base + "/world";
        outside = base + "/outside";
        OWFiles::RemoveTree(base);  // std::filesystem removes a link in it, never what it leads to
        Put(world + "/world.json", Body("w1", "Harbour"));
        Put(world + "/elements/character/ana.json", Body("in-1", "Ana"));
        Put(world + "/elements/event/fair.json", Body("in-2", "Fair"));
        Put(world + "/spatial/pin/gate.json", Body("in-3", "Gate"));
        Put(world + "/media/gate.txt", "gate");
        Put(world + "/records/tool/log.md", "log");
        Put(outside + "/world.json", Body("w2", Outside));
        Put(outside + "/folder/out.json", Body("out-1", Outside));
        Put(outside + "/types/location/out.json", Body("out-1", Outside));
        Put(outside + "/types/map/out.json", Body("out-1", Outside));
    }
    ~Scratch() {
        for (const std::string& at : links) {
            std::error_code ec;
            fs::remove(fs::u8path(at), ec);
        }
        OWFiles::RemoveTree(base);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;

    static void Put(const std::string& path, const std::string& text) { OWFiles::Write(path, Bytes(text)); }

    // A link at `at` to `to`, taking the place of what stands there; false when this account may not make it.
    bool Link(const std::string& at, const std::string& to, bool file = false) {
        std::error_code ec;
        OWFiles::RemoveTree(at);
        OWFiles::MakeDirs(at.substr(0, at.rfind('/')));
        bool made = false;
#ifdef _WIN32
        if (!file) made = Junction(at, to);
#else
        if (!file) fs::create_directory_symlink(fs::u8path(to), fs::u8path(at), ec), made = !ec;
#endif
        if (file) fs::create_symlink(fs::u8path(to), fs::u8path(at), ec), made = !ec;
        if (made) links.push_back(at);
        return made;
    }

    // Whether everything outside stands as it was made, and nothing was added.
    bool OutsideAsItWas() const {
        for (const char* rel : {"/folder/out.json", "/types/location/out.json", "/types/map/out.json"})
            if (Text(outside + rel) != Body("out-1", Outside)) return false;
        return Text(outside + "/world.json") == Body("w2", Outside) && OWFiles::List(outside + "/folder", false).size() == 1 &&
               OWFiles::List(outside + "/folder", true).empty() && OWFiles::List(outside + "/types", true).size() == 2 &&
               OWFiles::List(outside + "/types/location", false).size() == 1;
    }
};

const char* const NoFileLinks = "a link to a file needs rights this Windows account does not have";

bool AnyOutside(const OWFileMap& files) {
    for (const auto& kv : files)
        if (Holds(std::string(kv.second.begin(), kv.second.end()), Outside)) return true;
    return false;
}

bool AnyOutside(OWWorld& w) {
    if (w.Get("out-1") || Holds(std::string(w.world_bytes.begin(), w.world_bytes.end()), Outside)) return true;
    return AnyOutside(w.other_files);
}

struct Place {
    const char* at;       // where in the world the link stands
    const char* to;       // what outside it leads to
    bool file;            // a link to a file
    size_t elements;      // how many of the world's three elements are left to read
    const char* written;  // a file of the world a writer would put behind the link
};

// The reader, the archive's writer, the delete and the folder writer on a world with one link at `p.at`.
void OnePlace(owtest::T& t, const Place& p, const std::string& label) {
    Scratch s(label);
    const std::string at = p.at;
    if (!s.Link(s.world + "/" + at, s.outside + "/" + p.to, p.file)) {
        if (p.file) return t.Skip(NoFileLinks);
        return t.Fail("the link could not be made");
    }

    std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(s.world);
    if (!w) return t.Fail("the world does not read");
    t.Eq(w->elements.size(), p.elements, "the world's own elements, and no other");
    t.Ok(!AnyOutside(*w), "nothing of what the link leads to is in the world");
    t.Eq(Joined(w->errors), at + NotRead, "the link is named, once");
    const bool other_part = at.rfind("media", 0) == 0 || at.rfind("records", 0) == 0;
    std::unique_ptr<OWWorld> bare = OWWorld::ReadFolder(s.world, false);
    if (!bare) return t.Fail("the world does not read without its other parts");
    t.Ok(!AnyOutside(*bare), "nothing of it without the other parts");
    t.Eq(Joined(bare->errors), other_part ? std::string() : at + NotRead, "named where the part is read");

    for (bool copy : {true, false}) {
        OWPacked packed = OWWorldArchive::Pack(s.world, s.base + "/w.owworld", false, false, false, copy);
        t.Ok(!packed.ok, copy ? "a copy is refused" : "a share is refused");
        t.Ok(Holds(packed.message, "is refused, link: '" + at + "' is a link"), "the cause and the path: " + packed.message);
        t.Ok(!OWFiles::IsFile(s.base + "/w.owworld"), "no archive is written");
    }

    std::string error = "unset";
    t.Ok(!OWWorld::DeleteElement(s.world, "out-1", &error), "no element to delete behind the link");
    t.Eq(error, std::string(), "and that is no error");
    t.Ok(s.OutsideAsItWas(), "the delete left the outside as it was");

    OWFileMap files;
    files["world.json"] = Bytes(Body("w1", "Harbour"));
    files[p.written] = Bytes(Body("new-1", "New"));
    std::unique_ptr<OWWorld> into = OWWorld::FromFiles(files);
    into->SetInfo("name", OWJsonValue::String("Changed"));
    const std::string before = Text(s.world + "/world.json");
    t.Ok(!into->WriteFolder(s.world, false, &error), "a write behind the link is refused");
    t.Ok(Holds(error, "nothing written to the world folder " + s.world + ", link: '" + at + "' is a link"),
         "the cause and the path: " + error);
    t.Eq(Text(s.world + "/world.json"), before, "and nothing was written before it");
    t.Ok(s.OutsideAsItWas(), "the write left the outside as it was");
}

}  // namespace

OW_CASES(links_in_a_world) {
    static const Place places[] = {
        {"elements", "types", false, 1, "elements/location/new.json"},
        {"spatial", "types", false, 2, "spatial/map/new.json"},
        {"elements/location", "types/location", false, 3, "elements/location/new.json"},
        {"spatial/map", "types/map", false, 3, "spatial/map/new.json"},
        {"elements/character/deeper", "folder", false, 3, "elements/character/deeper/new.json"},
        {"elements/vessel", "folder", false, 3, "elements/vessel/new.json"},
        {"media", "folder", false, 3, "media/new.txt"},
        {"media/pictures", "folder", false, 3, "media/pictures/new.txt"},
        {"records", "folder", false, 3, "records/new.md"},
        {"records/notes", "folder", false, 3, "records/notes/new.md"},
        {"records/tool/deeper", "folder", false, 3, "records/tool/deeper/new.md"},
        {"elements/object/out.json", "folder/out.json", true, 3, "elements/object/out.json"},
        {"elements/loose.txt", "folder/out.json", true, 3, "elements/loose.txt"},
        {"media/out.txt", "folder/out.json", true, 3, "media/out.txt"},
        {"records/tool/out.md", "folder/out.json", true, 3, "records/tool/out.md"},
    };
    owtest::Cases out;
    size_t n = 0;
    for (const Place& p : places) {
        const std::string label = "place-" + std::to_string(n++);
        out.emplace_back(std::string("links_passed_over_named_and_refused: ") + p.at,
                         [&p, label](owtest::T& t) { OnePlace(t, p, label); });
    }
    return out;
}

OW_TEST(links_world_json_as_a_link_is_no_world_and_says_so) {
    Scratch s("world-json");
    if (!s.Link(s.world + "/world.json", s.outside + "/world.json", true)) return t.Skip(NoFileLinks);
    t.Ok(OWWorld::ReadFolder(s.world) == nullptr, "no world is read");
    const std::string why = OWWorld::FolderFault(s.world);
    t.Ok(Holds(why, "link: 'world.json' is a link"), "FolderFault says why: " + why);
    OWPacked packed = OWWorldArchive::PackFolder(s.world);
    t.Ok(!packed.ok && Holds(packed.message, "is refused, link: 'world.json' is a link"), "not packed: " + packed.message);
    std::string error;
    t.Ok(!OWWorld::DeleteElement(s.world, "in-1", &error) && Holds(error, "link: 'world.json'"), "nothing deleted: " + error);
    t.Ok(OWFiles::IsFile(s.world + "/elements/character/ana.json"), "the element's file stays");
    OWFileMap files;
    files["world.json"] = Bytes(Body("w1", "Changed"));
    t.Ok(!OWWorld::FromFiles(files)->WriteFolder(s.world, false, &error) && Holds(error, "link: 'world.json'"),
         "not written: " + error);
    t.Ok(s.OutsideAsItWas(), "the world.json outside is as it was");
}

OW_TEST(links_the_path_given_may_be_a_link_or_lie_under_one) {
    Scratch s("given");
    if (!s.Link(s.base + "/short", s.world) || !s.Link(s.base + "/round", s.base)) return t.Fail("a link could not be made");
    for (const std::string& given : {s.base + "/short", s.base + "/round/world"}) {
        std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(given);
        if (!w) return t.Fail(given + " does not read");
        t.Eq(w->elements.size(), size_t(3), given + ": the whole world");
        t.Eq(w->other_files.size(), size_t(2), given + ": its picture and its record");
        t.Eq(Joined(w->errors), std::string(), given + ": nothing passed over");
        OWPacked packed = OWWorldArchive::PackFolder(given);
        t.Ok(packed.ok && packed.names.size() == 7, given + ": packed whole: " + packed.message);
        std::string error;
        w->Add("character", OWJson::Parse(Body("new-1", "Bo")).value);
        t.Ok(w->WriteFolder(given, true, &error), given + ": written: " + error);
        t.Ok(OWFiles::IsFile(s.world + "/elements/character/bo--new-1.json"), given + ": into the world it leads to");
        t.Ok(OWWorld::DeleteElement(given, "new-1", &error), given + ": deleted: " + error);
        t.Ok(!OWFiles::IsFile(s.world + "/elements/character/bo--new-1.json"), given + ": from it");
    }
}

OW_TEST(links_with_a_name_the_pack_leaves_out_refuse_nothing) {
    Scratch s("left-out");
    // Dot-names and .meta in a content folder, the operating system's names anywhere, and a private producer: its own
    // folder a link, and a link inside another.
    Scratch::Put(s.world + "/records/RECORDS.json",
                 "[{\"producer\": \"diary\", \"private\": true}, {\"producer\": \"ledger\", \"private\": true}]");
    Scratch::Put(s.world + "/records/ledger/own.md", "own");
    const std::vector<std::string> quiet = {"elements/.git", "elements/character/.tool", "elements/__MACOSX", "media/.cache",
                                            "records/tool/__MACOSX", "scratch"};
    for (const std::string& at : quiet)
        if (!s.Link(s.world + "/" + at, s.outside + "/folder")) return t.Fail("the link could not be made: " + at);
    std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(s.world);
    if (!w) return t.Fail("the world does not read");
    t.Eq(Joined(w->errors), std::string(), "a name the reader ignores is not named for being a link");
    t.Ok(!AnyOutside(*w), "and not followed");

    for (const char* at : {"/records/diary", "/records/ledger/deeper"})
        if (!s.Link(s.world + at, s.outside + "/folder")) return t.Fail("the link could not be made");
    OWPacked packed = OWWorldArchive::PackFolder(s.world);
    t.Ok(packed.ok, "packed: " + packed.message);
    t.Ok(!AnyOutside(OWWorldArchive::Read(packed.bytes).files), "with nothing from outside");
    OWPacked asked = OWWorldArchive::PackFolder(s.world, false, true);
    t.Ok(!asked.ok && Holds(asked.message, "link: 'records/diary' is a link"),
         "with every producer asked for, the link refuses: " + asked.message);
}

OW_TEST(links_a_manifest_that_cannot_be_read_is_the_cause_before_a_link_in_records) {
    Scratch s("manifest");
    Scratch::Put(s.world + "/records/RECORDS.json", "not json");
    if (!s.Link(s.world + "/records/diary", s.outside + "/folder")) return t.Fail("the link could not be made");
    OWPacked packed = OWWorldArchive::PackFolder(s.world);
    t.Ok(!packed.ok && Holds(packed.message, "RECORDS.json does not parse"),
         "whether the link's producer is private cannot be told: " + packed.message);
}

OW_TEST(links_a_manifest_in_another_case_is_the_cause_before_a_link_in_records) {
    Scratch s("manifest-case");
    Scratch::Put(s.world + "/records/records.json", "[{\"producer\": \"diary\", \"private\": true}]");
    if (!s.Link(s.world + "/records/diary", s.outside + "/folder")) return t.Fail("the link could not be made");
    OWPacked packed = OWWorldArchive::PackFolder(s.world);
    t.Ok(!packed.ok && Holds(packed.message, "name_case: records/records.json"),
         "whether the link's producer is private cannot be told: " + packed.message);
}

OW_TEST(links_that_lead_nowhere_are_named_too) {
    Scratch s("nowhere");
    if (!s.Link(s.world + "/elements/location", s.outside + "/gone") || !s.Link(s.world + "/media", s.outside + "/gone"))
        return t.Fail("a link could not be made");
    OWFiles::RemoveTree(s.outside + "/gone");
    std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(s.world);
    if (!w) return t.Fail("the world does not read");
    t.Eq(Joined(w->errors), "elements/location" + NotRead + " | media" + NotRead, "both named");
    t.Ok(!OWWorldArchive::PackFolder(s.world).ok, "and not packed");
}

OW_TEST(links_a_world_with_one_is_written_back_beside_it) {
    Scratch s("beside");
    if (!s.Link(s.world + "/elements/location", s.outside + "/types/location")) return t.Fail("the link could not be made");
    std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(s.world);
    if (!w) return t.Fail("the world does not read");
    w->Get("in-1")->Set("name", OWJsonValue::String("Anna"));
    std::string error;
    t.Ok(w->WriteFolder(s.world, false, &error), "what the world holds is written: " + error);
    t.Ok(Holds(Text(s.world + "/elements/character/ana.json"), "Anna"), "the edit is on disk");
    t.Ok(OWFiles::IsLink(s.world + "/elements/location"), "the link stands");
    w->Add("location", OWJson::Parse(Body("new-1", "Quay")).value);
    t.Ok(!w->WriteFolder(s.world, true, &error) && Holds(error, "link: 'elements/location' is a link"),
         "a new Location would land outside: " + error);
    t.Ok(s.OutsideAsItWas(), "the outside is as it was");
    t.Eq(OWWorld::TypeFolderFault(s.world, {"elements/location/new.json"}), std::string(), "no name fault by a link's name");
}

OW_TEST(links_an_export_into_a_folder_holding_only_a_link_is_refused) {
    Scratch s("export");
    OWFiles::MakeDirs(s.base + "/target");
    if (!s.Link(s.base + "/target/kept", s.outside + "/gone")) return t.Fail("the link could not be made");
    OWFiles::RemoveTree(s.outside + "/gone");  // it leads nowhere now, and is still something the folder holds
    OWFolderExportReport r =
        OWFolderExport::ExportFile(P().root + "/codegen/schema-dist/example/world-export.json", s.base + "/target");
    t.Ok(!r.ok && Holds(r.message, "is not an empty directory"), "refused: " + r.message);
    t.Ok(OWFiles::IsLink(s.base + "/target/kept"), "the link stands");
}

// -- What is a link, and what is none ---------------------------------------------------------------------------------

OW_TEST(links_the_helper_tells_a_link_from_a_file_a_folder_and_a_second_name) {
    Scratch s("helper");
    if (!s.Link(s.base + "/look/link", s.outside + "/folder")) return t.Fail("the link could not be made");
    Scratch::Put(s.base + "/look/file", "file");
    OWFiles::MakeDirs(s.base + "/look/folder");
    std::error_code ec;
    fs::create_hard_link(fs::u8path(s.outside + "/folder/out.json"), fs::u8path(s.base + "/look/second"), ec);
    t.Ok(!ec, "a hard link is made");
    t.Ok(OWFiles::IsLink(s.base + "/look/link"), "a link");
    for (const char* name : {"file", "folder", "second", "not-there"})
        t.Ok(!OWFiles::IsLink(s.base + "/look/" + name), std::string(name) + " is no link");
    const OWFiles::Entries in = OWFiles::Look(s.base + "/look");
    t.Eq(Joined(in.files), std::string("file | second"), "the files");
    t.Eq(Joined(in.dirs), std::string("folder"), "the folders");
    t.Eq(Joined(in.links), std::string("link"), "the links");
    const OWFiles::Entries none = OWFiles::Look(s.base + "/not-there");
    t.Ok(none.files.empty() && none.dirs.empty() && none.links.empty(), "a folder not there holds nothing");
}

#ifdef _WIN32
// OneDrive's files, compressed files and app aliases are reparse points as a link is, with another tag. A world kept in
// OneDrive reads and packs whole, so the attribute alone must never make a link.
OW_TEST(links_the_reparse_attribute_with_another_tag_is_no_link) {
    Scratch s("attribute");
    const std::string rel = "elements/character/alias.json", at = s.world + "/" + rel;
    Scratch::Put(at, "");
    if (!SetReparse(at, 0x8000001B /* an app alias */, std::vector<unsigned char>(8, 0)))
        return t.Skip("this disk sets no reparse point");
    const DWORD attributes = GetFileAttributesW(fs::u8path(at).c_str());
    t.Ok(attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT), "it carries the attribute");
    t.Ok(!OWFiles::IsLink(at), "and is no link");
    t.Eq(OWFiles::Look(s.world + "/elements/character").links.size(), size_t(0), "nor one to a listing");
    std::unique_ptr<OWWorld> w = OWWorld::ReadFolder(s.world);
    if (!w) return t.Fail("the world does not read");
    t.Eq(w->elements.size(), size_t(3), "the world's elements");
    for (const std::string& e : w->errors) t.Ok(!Holds(e, "a link:"), "not named as one: " + e);
    OWPacked packed = OWWorldArchive::PackFolder(s.world);
    t.Ok(packed.ok, "the world packs: " + packed.message);

    // The app aliases Windows keeps for this account, where it has any.
    std::string apps = [] {
        wchar_t local[MAX_PATH] = {};
        const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        return n > 0 && n < MAX_PATH ? fs::path(local).u8string() + "/Microsoft/WindowsApps" : std::string();
    }();
    for (const std::string& name : OWFiles::Look(apps).links)
        t.Ok(name.size() < 4 || name.compare(name.size() - 4, 4, ".exe") != 0, "an app alias is no link: " + name);
}
#endif
