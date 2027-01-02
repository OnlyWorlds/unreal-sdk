#pragma once
// One world: world.json and its elements, read from a world folder or an .owworld's files.
//
// Writing follows the Godot SDK's rule: an element nobody edited is written back as the bytes it was read with, so a
// world read and written unedited is byte-equal; an edited one (and world.json, once edited) in the folder spec's section 5 form (OWJson).
//
//   auto w = OnlyWorlds::OWWorld::ReadFolder("worlds/moppetopia");
//   for (OWElement* pin : w->OfType("pin")) pin->Set("x", OWJsonValue::Number(int64_t(12)));
//   w->WriteFolder("worlds/moppetopia", /*only_edited=*/true);

#include "OWApi.h"
#include "OWFiles.h"
#include "OWJson.h"
#include "OWWorldArchive.h"

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace OnlyWorlds {

struct OW_API OWElement {
    // The type folder the element was read from ("character"), or the type it was added as.
    std::string folder_type;
    // Its path inside the world ("elements/character/ana--0000ab01.json"); "" for an element not yet written.
    std::string source_path;
    OWBytes source_bytes;
    OWJsonValue body;
    bool edited = false;

    // The body's id ("" when it has none).
    std::string Id() const;
    std::string Name() const;
    // The declared type when the body declares one, else the folder's (folder spec 4.1: never override a declared one). A
    // declared type is a string exactly one of the 22 type slugs; "Location", "widget" or 7 declares nothing.
    std::string Type() const;
    // Set a field; the element is then written in section 5's form.
    void Set(const std::string& key, OWJsonValue value);
};

// A path inside the world a write would take, and the id of the element that holds it ("" for a file that is no
// element).
struct OWPathHolder {
    std::string rel;
    std::string id;
};

class OW_API OWWorld {
public:
    // The element folders: elements/, and spatial/, the format's dated layout, map, pin, zone and marker only (section 4.8).
    static const char* const ElementFolders[2];

    // Read a world folder: world.json, every elements/<type>/*.json (and the legacy spatial/{map,pin,zone,marker}/), and, with
    // `other_parts`, media/ and records/ as bytes (so a write to a new folder gives the world whole; the same
    // selection Pack makes). nullptr when there is no world.json, and when the folder holds world.json, elements/ or
    // spatial/ in another case and not as written (FolderFault says why). Names are read as written, at both doors: <type> is
    // one of the 22 type words in lower case (elements/Character/ and elements/vessel/ are not read) and the extension
    // is .json in lower case (X.JSON is not read); each is named in `errors` and kept in `other_files`. Ids are
    // compared as written: one UUID in capitals in one file and in lower case in another is two elements. A name the
    // operating system writes (__MACOSX, .DS_Store, Thumbs.db: OWWorldArchive::IsJunk, OW-4) is ignored at any depth, a
    // folder so named with everything under it: neither read, nor named in `errors`, nor kept.
    // A link inside the folder (OWFiles::IsLink: a symbolic link, on Windows a junction too) is not followed, whatever it
    // leads to: each one that stands where a part of the world would be is named in `errors`, as `elements/location: a
    // link: not followed, so what it leads to was not read`, and world.json as a link is no world.json (nullptr;
    // FolderFault says so). `path` itself may be a link or lie under one. A link put in while the folder is being read is
    // not guarded against.
    static std::unique_ptr<OWWorld> ReadFolder(const std::string& path, bool other_parts = true);
    // A world from files keyed by their path inside it (an OWArchiveRead's files). nullptr, as ReadFolder answers, when
    // a first-level name is world.json, elements or spatial in another case and the name itself is absent (FixedNameFault
    // over the first segments says why).
    static std::unique_ptr<OWWorld> FromFiles(const OWFileMap& files);

    // The three fixed names of a world, read as written (folder spec section 4.8, ruled 2026-11-25).
    static const char* const FixedNames[3];
    // Why a level of a world holding `names` (as written) is refused, or "": a name of `wanted` (the three fixed names
    // when not given) absent as written while one or more of `names` is it in another case, compared by OW-18's fold
    // (OWUnicode::Fold: NFC, then simple case folding), so a long s makes "spatial". The reason begins with the cause,
    // "name_case: ", and names both spellings. A level holding both (only a disk that keeps case can) has no fault: the
    // name as written is read, the other left unread. One listing answers it for ReadFolder, FromFiles, the archive
    // reader, PackFolder and WriteFolder, never the file system's lookup, which folds case on Windows and macOS.
    static std::string FixedNameFault(const std::vector<std::string>& names);
    static std::string FixedNameFault(const std::vector<std::string>& names, const std::vector<std::string>& wanted);
    // Why a folder on disk is refused by ReadFolder, PackFolder, WriteFolder and DeleteElement, from its root's listing, or
    // "": FixedNameFault's line, or, beginning with the cause "link: ", that its world.json is a link. "" for a folder not
    // there, and for one with no world.json.
    static std::string FolderFault(const std::string& path);
    // Why writing `rels` (paths inside the world) into the folder `path` would put a file into a type folder (the second
    // level under elements/ and spatial/) that is held in another spelling, by the folder's own listing or by another
    // of `rels`, or "": on a disk that ignores case the two are one folder, and a type folder is read as written
    // (ruled 2026-11-23), so the file would be read by no one. Compared by OW-18's fold; the reason names both
    // folders. A folder holding both spellings already (only a disk that keeps case can) is written as each is spelled.
    static std::string TypeFolderFault(const std::string& path, const std::vector<std::string>& rels);

    // The folder read from ("" for a world from files).
    std::string root;
    // world.json parsed (an empty object when it does not parse), and its bytes as read.
    OWJsonValue info;
    OWBytes world_bytes;
    bool info_edited = false;
    // Every element, in the order read (types and names in UTF-8 byte order).
    std::vector<OWElement> elements;
    // Files of the world that are not elements (media/, records/, a file that does not parse, a body with no id, a file
    // in a folder that is no type, one whose extension is .json in another case), by path inside the world, kept as
    // bytes so they write back whole.
    OWFileMap other_files;
    // What could not be read, one line each.
    std::vector<std::string> errors;

    std::string Id() const;
    OWElement* Get(const std::string& id);
    std::vector<OWElement*> OfType(const std::string& type);

    // Set a world.json key; world.json is then written in section 5's form.
    void SetInfo(const std::string& key, OWJsonValue value);

    // Add a new element of `type`; its path is given by section 3.2 when the world is written. An id the world already
    // holds in the same type is one element, and its last body is the one kept (section 4): the new one takes the
    // held one's place, moved to the end of `elements`, and Get serves it. So a world handed one id twice writes one
    // file for it, from the last body, and its names are made among the bodies left: a body dropped takes no name.
    // When the element held was read from a file (or already written), the new one keeps that file, as an edit would.
    OWElement& Add(const std::string& type, OWJsonValue body);
    // Take the element with this id out of the world held in memory, under every type that holds it: Get and OfType
    // serve it no more, and ToFiles, WriteFolder and Pack write it no more. True when one was taken out; false for an id
    // the world does not hold, and for "". The id is compared as written. A pointer or reference Get, OfType or Add gave
    // before is no longer valid, as after Add. Its file on disk stays: WriteFolder adds and writes, never removes, so a
    // world kept in a folder deletes the file too, with DeleteElement.
    //
    //   world->Remove(wolf_id);                                   // the wolf that died, out of the world in memory
    //   OWWorld::DeleteElement(world->root, wolf_id, &error);     // and out of the folder it was read from
    bool Remove(const std::string& id);
    // Remove the element with this id from the world folder at `path` on disk, wherever in it the element sits: every
    // file holding `id` as its body's id, compared as written, is removed. Every type folder is searched, because an
    // element's type may have changed since it was written, and a delete that looked only where it expects the file
    // would leave one behind that the reader serves as a live element. Only what ReadFolder serves from is searched, so
    // nothing else is ever removed: a type folder named by one of the 22 type words in lower case under elements/, one
    // of map, pin, zone and marker under spatial/, and a file in it whose name ends in .json in lower case and does not
    // start with a dot, whose body is a JSON object. The file name is not consulted for identity. world.json, media/ and
    // every other file stay. The world in memory is Remove's.
    //
    // True when a file was removed. False with `error` "" when no file holds the id (a second delete of the same
    // element), or there is no folder. False with `error` set, and nothing removed: an empty `path` or `id`; a folder
    // holding world.json, elements/ or spatial/ in another case and not as written (FolderFault's line, naming both
    // spellings) or a world.json that is a link. No linked folder or file inside the world is looked in, so nothing
    // outside it is ever removed. False with `error` naming the file when one could not be removed (those before it, in
    // the reader's order, are gone). Mirrors the Unity SDK's OWFolderWriter.DeleteElement and the Godot SDK's
    // OWWorld.delete_element.
    static bool DeleteElement(const std::string& path, const std::string& id, std::string* error = nullptr);

    // Every file of the world by its path inside it: world.json, each element, and other_files. `only_edited` gives
    // just the files an edit changed (to write back into the folder read). A held path never gets other bytes: an
    // edit to a world.json that could not be read is left out (its bytes as read), and so is a new element whose two
    // names are both held, or whose type is not one of the 22 (no folder a reader reads, and a path from it could
    // leave elements/). WriteRefusal names each. A path of other_files that OWWorldArchive::IsJunk answers (OW-4) is
    // left out, so WriteFolder and Pack never write it.
    OWFileMap ToFiles(bool only_edited = false);
    // Why WriteFolder and Pack would refuse to write this world, or "" when they would not: a world.json to be written
    // that could not be read (a writer never writes over such a file, the caller's id or not), or whose id is no
    // non-empty string; a new or edited element with no id; a new element whose short name and full-id name (section
    // 3.2) are both held, by an element or by a file the reader could not read, compared after NFC and simple case
    // folding (two ids that are one once folded, Ab1 and ab1, fold alike in every name: CollisionFault's words, naming
    // the type and both ids); a new element whose type is not one of
    // the 22 type slugs as written ("Character", "widget", "", a path such as "../x": its file would go to a folder no
    // reader reads, or outside elements/); one id held under two or more types when one of its elements is new or edited
    // (folder spec section 4: no file for it under any type, the id named, as `Element id dup1 was given under both
    // character and location; nothing was written.`; within one type an id is one element, Add). A writer mints no id
    // (folder spec 4.1;
    // 3.4, format 0.3.22: a draft world conforms as any other, its id the tool's own until a host gives one), so the
    // caller sets it.
    std::string WriteRefusal(bool only_edited = false) const;
    // False, nothing written and `error` WriteRefusal's line, when it refuses; and when the folder holds world.json,
    // elements/ or spatial/ in another case and not as written (FolderFault's line): on a disk that folds case the
    // files would land inside Elements/, where no reader reads them; and when a file would go into a type folder held
    // in another spelling (TypeFolderFault's line: elements/character/ beside elements/Character/); and when a file, or a
    // folder above it inside `path`, is a link (the cause, `link`, and its path): nothing is written through one.
    bool WriteFolder(const std::string& path, bool only_edited = false, std::string* error = nullptr);
    // The world as a portable .owworld (OWWorldArchive::PackWorld: api stripped, private records and the author fields
    // left out, unless asked; a copy unless include_hidden is false, then a share, section 4.8,
    // which has no api block whatever keep_api says). Files the world was read
    // with that are none of a world's own (an .env, a note beside them) stay out. Not ok, its message
    // WriteRefusal's, when it refuses, and when PackWorld does.
    OWPacked Pack(const std::string& top, bool keep_api = false, bool include_private = false,
                  bool include_author_fields = false, bool include_hidden = true);

    // Section 3.2's filename for an element: <slug>--<id tail>.json, or <full id>.json when the name gives no slug;
    // with `full_id`, the collision fallback <slug>--<full id>.json.
    static std::string ElementFilename(const std::string& id, const std::string& name, bool full_id = false);
    // Lowercase ASCII kebab of a name, at most 40 characters (NFKD, nonspacing marks dropped: the Unity writer's rule).
    static std::string Slugify(const std::string& name);
    // The refusal for two elements of one type whose file names are one once folded (NFC, then simple case folding,
    // OWUnicode::Fold, the archive's own fold), in the TypeScript SDK's and the Python package's words (the dist's
    // fixtures/folder-writer/case-collide.cases.json): the type, both ids in code point order and their file names, each
    // as JSON text, as in `character element ids "Ab1" and "ab1" give the file names "Ab1.json" and "ab1.json", which are one
    // name once folded (NFC, then simple case folding), so a case-insensitive disk (NTFS, APFS) may keep one file for
    // both.` The two pairs may come in either order.
    static std::string CollisionFault(const std::string& type, const std::string& id_a, const std::string& file_a,
                                      const std::string& id_b, const std::string& file_b);

private:
    std::unordered_map<std::string, size_t> by_id_;
    // Why world.json could not be read ("" when it was, or when there was none).
    std::string world_unread_;
    void SetWorldJson(OWBytes bytes);
    void AddParsed(const std::string& rel, const std::string& type, OWBytes bytes);
    // Each new element with an id, by its index, and the path section 3.2 gives it ("" when both its names are held),
    // names compared after NFC and simple case folding. `blockers` gets, for each new element left with no path because
    // another element holds its full-id name once folded, that element's path and id.
    std::vector<std::pair<size_t, std::string>> NewPaths(std::map<size_t, OWPathHolder>* blockers = nullptr) const;
    void AssignPaths();

    // OWWorldExport's reader, which holds each body it reads as read: no file, not edited (OWWorldExport.cpp).
    friend struct OWExportBuilder;
};

}  // namespace OnlyWorlds
