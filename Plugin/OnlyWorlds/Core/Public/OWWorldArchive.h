#pragma once
// A world folder as one file: the .owworld archive (folder spec section 4.7, checks OW-1 to OW-22).
//
// Read holds an archive to every reader rule, in the reference checker's order (run_py.py's read_archive), and
// refuses with one cause from the spec's list. Pack writes a folder as a portable .owworld: the marker stored first,
// only the folder's parts, entries in UTF-8 byte order, every one stamped 1980-01-01 00:00, methods 0 and 8.

#include "OWApi.h"
#include "OWFiles.h"
#include "OWJson.h"
#include "OWZip.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace OnlyWorlds {

// Files by their path inside a world ("elements/character/ana--0000ab01.json"). std::map orders std::string keys by
// their unsigned bytes, which is OW-13's UTF-8 byte order.
using OWFileMap = std::map<std::string, OWBytes>;

struct OWArchiveBudget {
    uint64_t max_bytes = 2147483648ull;  // the floor every reader accepts (OW-15): 2 GiB inflated
    uint64_t max_entries = 500000;       // and 500,000 files
};

struct OWArchiveRead {
    bool ok = false;
    std::string reason;   // a refusal's one cause (OWWorldArchive::Reasons)
    std::string message;  // what was found, in words
    // For a not_a_world whose world.json is there but cannot be read, what is wrong with it, in the folder read
    // report's words: "too_deep" (nested past 200) or "not_json". "" on every other refusal (no world.json, one that
    // is JSON but no object, one with no id) and on a world read. A tool reads this, never the message. The
    // TypeScript SDK's OwWorldFileError.worldFault.
    std::string world_fault;
    std::string world_id;
    // "" when world.json sits at the archive's root, else the top folder with its slash ("abbey/").
    std::string prefix;
    // Every file inside the world, by its path inside the world. world.json is the archive's own bytes, or, when it
    // carried an api block, re-written without it (section 5's form).
    OWFileMap files;
    // world.json parsed, without its api block.
    OWJsonValue world;
    // world.json as the archive holds it.
    OWBytes held_world_json;
    std::vector<OWZipEntry> entries;
    // The largest buffer one entry's inflate allocated (lean 3's measure).
    uint64_t largest_allocation = 0;
};

struct OWPacked {
    bool ok = false;
    std::string message;
    std::vector<std::string> names;  // every entry, in the archive's order
    OWBytes bytes;
    // Producer directories under records/ left out as private (section 4.5 rule 11), by name.
    std::vector<std::string> left_out;
    // The files written without their author fields (OWWorldArchive::StripAuthorFields), by path inside the world, in
    // UTF-8 byte order; empty when they were asked to travel, and for PackFiles.
    std::vector<std::string> author_fields_left_out;
    // On a share (include_hidden false, section 4.8), by path inside the world in UTF-8 byte order, for whoever makes it
    // and never written into it: the element files left out for their mark; apart from them every other file under
    // elements/ and spatial/ left out, since the folder reader does not serve it as an element, or another file holds its
    // id; and the files under media/ that nothing which travels names. All empty on a copy, the default.
    std::vector<std::string> hidden_left_out;
    std::vector<std::string> unread_left_out;
    std::vector<std::string> media_left_out;
};

namespace OWWorldArchive {

extern OW_API const char* const MediaType;  // application/vnd.onlyworlds.world+zip
extern OW_API const char* const Marker;     // mimetype
extern OW_API const char* const Extension;  // owworld

// The one list of refusal causes (section 4.7; name_case, a fixed name in another case, section 4.8).
extern OW_API const char* const Reasons[13];

// Read an archive's bytes as a conforming reader does. Nothing is extracted; an entry is never inflated more than one
// byte past what it declares.
OW_API OWArchiveRead Read(const OWBytes& raw, const OWArchiveBudget& budget = OWArchiveBudget());
OW_API OWArchiveRead ReadFile(const std::string& path, const OWArchiveBudget& budget = OWArchiveBudget());

// OW-4: whether a '/'-separated path (or one name) has a segment that is exactly __MACOSX, .DS_Store or Thumbs.db, as
// written, with no folding. In the folder format's words: such a path "is written by an operating system into any
// folder a person opens or zips, never by a producer and never by a person. A READER ignores it at any depth, records/
// and media/ included, and accepts the file; a WRITER never emits it, in a world file or a folder. Every other file
// keeps what it had." Read, ReadFolder and every pack and folder write here ask it.
OW_API bool IsJunk(const std::string& path);
// OW-16, strict: a plain relative path, '/'-separated, no empty, '.' or '..' segment, no drive, no backslash. "" when
// the name is one, else what is wrong with it.
OW_API std::string PathFault(const std::string& name);
// OW-22: every segment lands on any disk. "" when it does, else the segment and SegmentFault's reason.
OW_API std::string NameFault(const std::string& name);
// OW-22 for one segment: why it would not land on every disk, or "". Half of a surrogate pair, alone (a name that is not
// well-formed Unicode, held as WTF-8, which no archive name can carry); a control character (general category Cc, U+0000
// to U+001F and U+007F to U+009F) or one of <>:"|?*; a trailing dot or space; a Windows device name before its first
// dot, in any letter case. In the TypeScript SDK's words (its segmentFault), naming no segment, so the folder writer's
// id check on <id>.json gives the same reason as the archive.
OW_API std::string SegmentFault(const std::string& segment);

// Why a world file holding `names` (each as a writer writes it: the marker, then every file under its top folder) would
// be refused for a name by Read, in words, or "" (`reason` then cleared): the reader's own checks, in its order (folder
// spec section 4.7, whose fixture marks every such file writer: refuse): PathFault (unsafe_path, OW-16), NameFault
// (name, OW-22), a name given twice (unsafe_path, the TypeScript SDK's writeWorldFile's cause, where a reader answers
// duplicate), two names or folders one after the fold (collision, OW-18) and a path that is a file and a folder
// (unsafe_path, OW-19). A top folder named mimetype is a file and a folder beside the marker, and MimeType one name
// with it. PackWorld, and PackFolder through it, ask it before they write.
OW_API std::string EntryNamesFault(const std::vector<std::string>& names, std::string& reason);

// What PackFolder selects from a folder, part by part. CollectContent: every file of a content folder (elements/,
// spatial/, media/) but dot-names and .meta files, recursively, keyed `rel/...`. CollectRecords: records/ whole but for
// Unity's own .meta files (private producers included: PackWorld decides what travels). Neither collects a name IsJunk
// answers (OW-4), nor anything in a folder so named. Neither follows a link (OWFiles::IsLink), the folder itself among
// them: each one that stands where a file or folder would be collected is added to `links`, when given, by its path
// inside the world.
OW_API void CollectContent(const std::string& dir, const std::string& rel, OWFileMap& into,
                           std::vector<std::string>* links = nullptr);
OW_API void CollectRecords(const std::string& folder, OWFileMap& into, std::vector<std::string>* links = nullptr);

// Pack exactly the files given under the top folder `top`: the marker first, then every file in UTF-8 byte order,
// deflated (an empty one stored). Nothing else is filtered: what a caller hands in is what it asked for, but for a path
// IsJunk answers (OW-4), which a writer never emits.
OW_API OWPacked PackFiles(const OWFileMap& files, const std::string& top);

// Which member and which tool wrote an element (a membership id, a door), and by which way it came into the world it was
// read from: nothing to someone the world is handed to, so a pack leaves them out unless asked. The keys the standard's
// server_fields.json gives the kind author, in its order (the TypeScript SDK's AUTHOR_FIELDS), held to it by a test.
extern OW_API const char* const AuthorFields[6];

// A file without its author fields, in section 5's form (OWJson::ToBytes), into `out`; false, `out` untouched, when its
// bytes travel as they are: it holds none of the six at its top level, or it is not one JSON object as the TypeScript
// SDK reads a file it did not write (strict UTF-8, a byte order mark read past, one value and only white space after
// it, at most 200 deep, every number one a double holds), or a number in it would be written back other than as
// JSON.stringify writes it (an integer past 2^53 that JavaScript reads rounded, which this core keeps as written).
// Only top-level keys go: an x_ value that holds one of the names stays.
OW_API bool WithoutAuthorFields(const OWBytes& bytes, OWBytes& out);

// Leave the author fields out of every file under elements/ or spatial/ in `files` that WithoutAuthorFields rewrites,
// in place. Returns their paths, in UTF-8 byte order. What PackWorld does unless asked; PackFiles never does. A World's
// own came_in, in world.json, is PackWorld's to leave out, not this call's.
OW_API std::vector<std::string> StripAuthorFields(OWFileMap& files);

// Pack a world's files as a portable .owworld under `top`. Of `files` only the world's own go in: world.json, records/
// whole, and elements/, spatial/ and media/ without dot-names and .meta files; and a tool's dot-folder at the top
// (.atlas/), which makes the file a private copy, so leave it out of `files` for a portable one. Any other file, an
// .env or a note beside them, is left out (PackFiles is the call that filters nothing). world.json's api block stripped
// unless keep_api (then the file is a private copy, OW-10); unless include_private, every producer directory
// records/RECORDS.json marks private left out whole (section 4.5 rule 11; named in left_out); and unless
// include_author_fields, the author fields left out of every element-folder file (StripAuthorFields; named in
// author_fields_left_out): a .owworld is a file handed on (folder spec 4.2). world.json loses its came_in with them,
// two numbers a server tells a visitor of the world that was read, and keeps every other key; one WithoutAuthorFields
// would not rewrite keeps it. Refused, nothing written, when the files hold world.json, elements/ or spatial/ only in
// another case (by OW-18's fold, so a long s too: the message begins with the cause, name_case, as the readers refuse
// such a world, as the TypeScript SDK's writeWorldFile does since 4.212.3), when world.json is nested past 200
// ("world.json is nested more than 200 deep") or is not an object with an id, or when the manifest cannot say which
// producers are private. And, unless include_private, when records/ holds no RECORDS.json but a file that is the same name
// by OW-18's fold (records/records.json): no reader finds it, so nothing would say which records are private. The cause is
// name_case and the message names the file, to be renamed. Read, and OWWorld's readers, read such a world as any other.
//
// include_hidden true (the default) packs a copy: every file under elements/ and spatial/ travels byte for byte, as
// the server's own download keeps an owner's hidden elements, and a file is also how a person moves or backs up their own
// world. False packs a share, a file made to hand to someone else (folder spec section 4.8; the rules are schema-dist's
// README, "Handing a world on", its cases fixtures/folder-writer/share-carries.cases.json):
//   1. A hidden element stays out, whole, named in hidden_left_out. Hidden is any `hidden` but absent, null and false.
//   2. Under elements/ and spatial/ nothing else travels but what the folder reader (OWWorld::FromFiles) serves as an
//      element. Every other file there is named in unread_left_out: one that is not UTF-8, not JSON, not an object or
//      has no id; one no reader serves (a notes.txt, a file in a deeper folder, a folder that is no type, a name spelled
//      .JSON).
//   3. Of several files with one id, the one the reader serves travels and the others are named in unread_left_out; when
//      any of them is hidden none travels, and all are named there.
//   4. A file under media/ travels when world.json or an element that travels names it: by its path in a string value
//      (percent-encoded or not), or as the picture of a Map, by image_media_id and the note beside the picture. Every
//      other is named in media_left_out. What a file under records/ names is not looked for.
// A share also carries no api block, which can hold a key: keep_api changes nothing in one. And no tool's dot-folder,
// which can keep whole copies of hidden elements. Nothing is rewritten for a share: a visible element's
// link to a hidden one keeps its id, and a text that names it keeps the name.
OW_API OWPacked PackWorld(const OWFileMap& files, const std::string& top, bool keep_api = false, bool include_private = false,
                          bool include_author_fields = false, bool include_hidden = true);

// Pack a world folder as a portable .owworld: world.json (its api block stripped unless keep_api: a private copy),
// elements/, spatial/ and media/ without dot-names and .meta files, and records/ whole but for Unity's own .meta
// files and, unless include_private, the producers records/RECORDS.json marks private (refused, name_case, when that
// file's name is in another letter case, as PackWorld); the author fields left out
// unless include_author_fields; a copy unless include_hidden is false, then a share (PackWorld). The archive holds the
// folder, not what a link points at: a link inside it (OWFiles::IsLink) where a carried file or folder would be is
// refused, nothing written, the message giving the cause, `link`, and its path. One with a name left out anyway, or in a
// private producer's directory that is left out, refuses nothing, and `folder` itself may be a link.
OW_API OWPacked PackFolder(const std::string& folder, bool keep_api = false, bool include_private = false,
                           bool include_author_fields = false, bool include_hidden = true);

// PackFolder, written to `archive_path` (refused when that lies inside the folder).
OW_API OWPacked Pack(const std::string& folder, const std::string& archive_path, bool keep_api = false,
              bool include_private = false, bool include_author_fields = false, bool include_hidden = true);

}  // namespace OWWorldArchive
}  // namespace OnlyWorlds
