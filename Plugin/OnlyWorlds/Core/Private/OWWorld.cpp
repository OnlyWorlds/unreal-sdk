#include "OWWorld.h"
#include "OWAddress.h"
#include "OWLinksIn.h"
#include "OWUnicode.h"

#include <algorithm>
#include <set>
#include <unordered_set>

namespace OnlyWorlds {

const char* const OWWorld::ElementFolders[2] = {"elements", "spatial"};
const char* const OWWorld::FixedNames[3] = {"world.json", "elements", "spatial"};

namespace {

const char* const World = "world.json";

std::string AsciiLower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

bool EndsWith(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

// The four types the dated spatial/ layout held, the only type folders read under it (ruled 2026-11-25).
const char* const SpatialTypes[4] = {"map", "pin", "zone", "marker"};

// Names are read as written (ruled 2026-11-23). A type folder is one of the 22 type words in lower case, and under
// spatial/ one of the four it held: any other folder (elements/Character/, elements/vessel/, spatial/character/,
// spatial/Pin/) is not read.
bool IsTypeFolder(const std::string& top, const std::string& name) {
    if (top == "spatial") {
        for (const char* t : SpatialTypes)
            if (name == t) return true;
        return false;
    }
    for (const char* t : OWAddress::TypeWords)
        if (name == t) return true;
    return false;
}

// An element file's extension is .json in lower case: a name that ends so only in another case (X.JSON) is named and
// not read, never left to a file system that folds the name.
bool IsJsonInOtherCase(const std::string& name) { return !EndsWith(name, ".json") && EndsWith(AsciiLower(name), ".json"); }

const char* const NotJsonLower = ": the extension is not .json in lower case; not read, kept as it is";
const char* const NotTypeFolder = "/: not a type folder (one of the 22 type words, in lower case); not read, kept as it is";
const char* const NotSpatialFolder =
    "/: not a type folder under spatial/ (map, pin, zone, marker, in lower case); not read, kept as it is";

const char* const LinkNotRead = ": a link: not followed, so what it leads to was not read";

const char* NotTypeFolderWhy(const std::string& top) { return top == "spatial" ? NotSpatialFolder : NotTypeFolder; }

std::string StringField(const OWJsonValue& body, const char* key) {
    const OWJsonValue* v = body.IsObject() ? body.Find(key) : nullptr;
    return v && v->IsString() ? v->Text() : std::string();
}

// The last n characters of a UTF-8 string, a character being one code point (the Python package's slice; the
// TypeScript SDK's agrees below U+10000): the start of the n-th code point from the end, or 0 when there are n or fewer.
size_t TailStart(const std::string& s, size_t n) {
    size_t i = s.size();
    while (i > 0 && n > 0) {
        --i;
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) --n;
    }
    return n > 0 ? 0 : i;
}

std::string IdTail(const std::string& id) {
    const size_t n = 8;
    const size_t start = TailStart(id, n);
    if (start == 0) return id;
    std::string raw = id.substr(start);
    if (raw.find("--") == std::string::npos && raw[0] != '-') return raw;
    std::string compact;
    for (char c : id)
        if (c != '-') compact.push_back(c);
    return compact.substr(TailStart(compact, n));
}

}  // namespace

// -- the element --------------------------------------------------------------------------------------------------------

std::string OWElement::Id() const { return StringField(body, "id"); }
std::string OWElement::Name() const { return StringField(body, "name"); }

std::string OWElement::Type() const {
    // Folder spec 4.1 (ruled 2026-11-22): a declared type is a string exactly one of the 22 type slugs; anything else
    // ("Location", " location", "widget", 7, a list) declares nothing, and the folder fills it. Under spatial/ too: a
    // body there may declare any of the 22, as the elements/ arm reads it.
    std::string declared = StringField(body, "type");
    return IsTypeFolder("elements", declared) ? declared : folder_type;
}

void OWElement::Set(const std::string& key, OWJsonValue value) {
    body.Set(key, std::move(value));
    edited = true;
}

// -- the fixed names ----------------------------------------------------------------------------------------------------

std::string OWWorld::FixedNameFault(const std::vector<std::string>& names) {
    return FixedNameFault(names, std::vector<std::string>(std::begin(FixedNames), std::end(FixedNames)));
}

std::string OWWorld::FixedNameFault(const std::vector<std::string>& names, const std::vector<std::string>& wanted) {
    for (const std::string& want : wanted) {
        if (std::find(names.begin(), names.end(), want) != names.end()) continue;
        const std::string key = OWUnicode::Fold(want);
        std::vector<std::string> others;
        for (const std::string& n : names)
            if (OWUnicode::Fold(n) == key) others.push_back(n);
        if (others.empty()) continue;
        std::sort(others.begin(), others.end());
        others.erase(std::unique(others.begin(), others.end()), others.end());
        std::string list;
        for (const std::string& o : others) list += (list.empty() ? "'" : ", '") + o + "'";
        return "name_case: it holds " + list + " and no '" + want + "', and the name is read as written, so '" + others[0] +
               "' is not " + want + " and the world would read without it (folder spec section 4.8); rename it '" + want + "'";
    }
    return "";
}

std::string OWWorld::FolderFault(const std::string& path) {
    if (!OWFiles::IsDir(path)) return "";
    const OWFiles::Entries in = OWFiles::Look(path);
    std::vector<std::string> names = in.files;
    names.insert(names.end(), in.dirs.begin(), in.dirs.end());
    names.insert(names.end(), in.links.begin(), in.links.end());
    if (std::string why = FixedNameFault(names); !why.empty()) return why;
    if (std::find(in.links.begin(), in.links.end(), World) != in.links.end())
        return "link: 'world.json' is a link, which is not followed, so the folder has no world.json of its own; put the "
               "file itself there";
    return "";
}

std::string OWWorld::TypeFolderFault(const std::string& path, const std::vector<std::string>& rels) {
    for (const char* top : ElementFolders) {
        std::set<std::string> held;  // the type folders the target lists, as written
        if (!OWFiles::IsLink(path + "/" + top)) {
            const OWFiles::Entries in = OWFiles::Look(path + "/" + top);
            held.insert(in.dirs.begin(), in.dirs.end());
            held.insert(in.links.begin(), in.links.end());  // a link's name is taken, whatever it leads to
        }
        std::set<std::string> written;  // the type folders this write puts files into
        for (const std::string& rel : rels) {
            size_t a = rel.find('/');
            size_t b = a == std::string::npos ? a : rel.find('/', a + 1);
            if (b != std::string::npos && rel.compare(0, a, top) == 0) written.insert(rel.substr(a + 1, b - a - 1));
        }
        std::set<std::string> all = held;
        all.insert(written.begin(), written.end());
        for (const std::string& name : written) {
            const std::string key = OWUnicode::Fold(name);
            for (const std::string& other : all) {
                if (other == name || OWUnicode::Fold(other) != key || (held.count(name) && held.count(other))) continue;
                const std::string& first = name < other ? name : other;
                const std::string& second = name < other ? other : name;
                return std::string(top) + "/" + first + "/ and " + top + "/" + second +
                       "/ are one folder on a disk that ignores case, and a type folder is read as written (folder spec "
                       "section 4.8), so a file written into " + top + "/" + name + "/ would be read by no one; rename the folder";
            }
        }
    }
    return "";
}

// -- reading ------------------------------------------------------------------------------------------------------------

std::unique_ptr<OWWorld> OWWorld::ReadFolder(const std::string& path_in, bool other_parts) {
    std::string path = path_in;
    std::replace(path.begin(), path.end(), '\\', '/');
    while (!path.empty() && path.back() == '/') path.pop_back();
    // Section 4.8: the root is listed and compared, so the lookups below find world.json, elements and spatial only as
    // written, on a disk that folds case too.
    if (!FolderFault(path).empty()) return nullptr;
    OWBytes bytes;
    if (!OWFiles::Read(path + "/" + World, bytes)) return nullptr;
    auto w = std::make_unique<OWWorld>();
    w->root = path;
    w->SetWorldJson(std::move(bytes));
    std::vector<std::string> links;  // each link met where a part of the world would be, never followed
    for (const char* top : ElementFolders) {
        std::string base = path + "/" + top;
        if (OWFiles::IsLink(base)) {
            links.push_back(top);
            continue;
        }
        const OWFiles::Entries in = OWFiles::Look(base);
        OWWorldArchive::LinksCarried(base, top, in.links, links);
        // OW-4: a name the operating system writes (OWWorldArchive::IsJunk) is ignored at any depth, with all under it.
        for (const std::string& name : in.files)  // a file loose in elements/: not an element
            if (name[0] != '.' && !OWWorldArchive::IsJunk(name) && other_parts && !EndsWith(AsciiLower(name), ".meta")) OWFiles::Read(base + "/" + name, w->other_files[std::string(top) + "/" + name]);
        for (const std::string& type : in.dirs) {
            if (type[0] == '.' || OWWorldArchive::IsJunk(type)) continue;
            std::string dir = base + "/" + type;
            if (!IsTypeFolder(top, type)) {
                w->errors.push_back(std::string(top) + "/" + type + NotTypeFolderWhy(top));
                if (other_parts) OWWorldArchive::CollectContent(dir, std::string(top) + "/" + type, w->other_files, &links);
                continue;
            }
            const OWFiles::Entries held = OWFiles::Look(dir);
            OWWorldArchive::LinksCarried(dir, std::string(top) + "/" + type, held.links, links);
            for (const std::string& name : held.files) {
                if (name[0] == '.' || OWWorldArchive::IsJunk(name)) continue;
                std::string rel = std::string(top) + "/" + type + "/" + name;
                OWBytes b;
                OWFiles::Read(dir + "/" + name, b);
                if (EndsWith(name, ".json")) {
                    w->AddParsed(rel, type, std::move(b));
                    continue;
                }
                if (IsJsonInOtherCase(name)) w->errors.push_back(rel + NotJsonLower);
                if (other_parts && !EndsWith(AsciiLower(name), ".meta")) {
                    w->other_files[rel] = std::move(b);
                }
            }
            if (other_parts)
                for (const std::string& sub : held.dirs)
                    if (sub[0] != '.' && !OWWorldArchive::IsJunk(sub)) OWWorldArchive::CollectContent(dir + "/" + sub, std::string(top) + "/" + type + "/" + sub, w->other_files, &links);
        }
    }
    if (other_parts) {
        // The rest of the world's parts as Pack selects them (records/ whole, private producers included: a folder
        // written from this world is the same world, not a share).
        OWWorldArchive::CollectContent(path + "/media", "media", w->other_files, &links);
        OWWorldArchive::CollectRecords(path, w->other_files, &links);
    }
    for (const std::string& rel : links) w->errors.push_back(rel + LinkNotRead);
    return w;
}

std::unique_ptr<OWWorld> OWWorld::FromFiles(const OWFileMap& files) {
    std::vector<std::string> tops;
    for (const auto& kv : files) tops.push_back(kv.first.substr(0, kv.first.find('/')));
    if (!FixedNameFault(tops).empty()) return nullptr;
    auto w = std::make_unique<OWWorld>();
    bool have_world = false;
    std::set<std::string> no_type;  // each folder that is no type, named once
    for (const auto& kv : files) {
        const std::string& rel = kv.first;
        if (rel == World) {
            w->SetWorldJson(kv.second);
            have_world = true;
            continue;
        }
        size_t a = rel.find('/');
        size_t b = a == std::string::npos ? a : rel.find('/', a + 1);
        bool in_folder = b != std::string::npos && (rel.compare(0, a, "elements") == 0 || rel.compare(0, a, "spatial") == 0) &&
                         rel[a + 1] != '.';
        std::string type = in_folder ? rel.substr(a + 1, b - a - 1) : std::string();
        if (in_folder && !IsTypeFolder(rel.substr(0, a), type)) {
            if (no_type.insert(rel.substr(0, b)).second) w->errors.push_back(rel.substr(0, b) + NotTypeFolderWhy(rel.substr(0, a)));
            w->other_files[rel] = kv.second;
            continue;
        }
        bool direct = in_folder && rel.find('/', b + 1) == std::string::npos && rel[b + 1] != '.';
        if (direct && EndsWith(rel, ".json")) {
            w->AddParsed(rel, type, kv.second);
        } else {
            if (direct && IsJsonInOtherCase(rel)) w->errors.push_back(rel + NotJsonLower);
            w->other_files[rel] = kv.second;
        }
    }
    if (!have_world) {
        w->SetWorldJson(OWBytes());
        w->world_unread_.clear();  // no file to write over: a draft takes the caller's id
    }
    return w;
}

void OWWorld::SetWorldJson(OWBytes bytes) {
    world_bytes = std::move(bytes);
    OWJsonParseResult r = OWJson::Parse(world_bytes);
    if (!r.ok || !r.value.IsObject()) {
        world_unread_ = std::string("world.json: ")
                        + (r.ok ? "not a JSON object" : r.too_deep ? r.error : "not JSON (" + r.error + ")");
        errors.push_back(world_unread_);
        info = OWJsonValue::Object();
        return;
    }
    world_unread_.clear();
    info = std::move(r.value);
}

void OWWorld::AddParsed(const std::string& rel, const std::string& type, OWBytes bytes) {
    OWJsonParseResult r = OWJson::Parse(bytes);
    if (!r.ok || !r.value.IsObject()) {
        // A file nested past the depth is skipped by its name (OW-25), as the TypeScript SDK's folder reader skips it.
        errors.push_back(rel + ": " + (r.ok ? "not a JSON object" : r.too_deep ? r.error : "not JSON (" + r.error + ")"));
        other_files[rel] = std::move(bytes);
        return;
    }
    const OWJsonValue* id = r.value.Find("id");
    if (!id || !id->IsString() || id->Text().empty()) {
        // Folder spec 4.1: a file without a non-empty string id is skipped, left untouched, and logged.
        errors.push_back(rel + ": no id that is a non-empty string; skipped, kept as it is");
        other_files[rel] = std::move(bytes);
        return;
    }
    OWElement e;
    e.folder_type = type;
    e.source_path = rel;
    e.source_bytes = std::move(bytes);
    e.body = std::move(r.value);
    std::string eid = id->Text();
    auto found = by_id_.find(eid);
    if (found != by_id_.end()) {
        // One id, one file (section 4): the first read (elements/ before spatial/) is the one served.
        errors.push_back(rel + ": id " + eid + " is also " + elements[found->second].source_path);
    } else {
        by_id_.emplace(eid, elements.size());
    }
    elements.push_back(std::move(e));
}

// -- the world ----------------------------------------------------------------------------------------------------------

std::string OWWorld::Id() const { return StringField(info, "id"); }

OWElement* OWWorld::Get(const std::string& id) {
    auto it = by_id_.find(id);
    return it == by_id_.end() ? nullptr : &elements[it->second];
}

std::vector<OWElement*> OWWorld::OfType(const std::string& type) {
    std::vector<OWElement*> out;
    for (OWElement& e : elements)
        if (e.Type() == type) out.push_back(&e);
    return out;
}

void OWWorld::SetInfo(const std::string& key, OWJsonValue value) {
    info.Set(key, std::move(value));
    info_edited = true;
}

OWElement& OWWorld::Add(const std::string& type, OWJsonValue body) {
    OWElement e;
    e.folder_type = type;
    e.body = std::move(body);
    e.edited = true;
    std::string id = e.Id();
    auto held = id.empty() ? by_id_.end() : by_id_.find(id);
    if (held != by_id_.end() && elements[held->second].Type() == e.Type()) {
        // One id in one type is one element, and the last body is the one kept (section 4): it takes the held one's
        // place, moved to the end, and keeps the file that one was read from (or was written at), as an edit would.
        const size_t at = held->second;
        if (!elements[at].source_path.empty()) {
            e.source_path = elements[at].source_path;
            e.source_bytes = std::move(elements[at].source_bytes);
        }
        elements.erase(elements.begin() + static_cast<std::ptrdiff_t>(at));
        for (auto& [_, i] : by_id_)
            if (i > at) --i;
        held->second = elements.size();
    } else if (!id.empty() && held == by_id_.end()) {
        by_id_.emplace(id, elements.size());
    }
    elements.push_back(std::move(e));
    return elements.back();
}

bool OWWorld::Remove(const std::string& id) {
    if (id.empty()) return false;
    // Every element with the id, under every type (one id under two types is two elements, both read), compared as
    // written; each later index in by_id_ moves down by the elements taken out before it, as Add moves them.
    std::vector<size_t> gone;
    for (size_t i = 0; i < elements.size(); ++i)
        if (elements[i].Id() == id) gone.push_back(i);
    if (gone.empty()) return false;
    for (size_t k = gone.size(); k-- > 0;) elements.erase(elements.begin() + static_cast<std::ptrdiff_t>(gone[k]));
    by_id_.erase(id);
    for (auto& [_, at] : by_id_)
        at -= static_cast<size_t>(std::lower_bound(gone.begin(), gone.end(), at) - gone.begin());
    return true;
}

bool OWWorld::DeleteElement(const std::string& path_in, const std::string& id, std::string* error) {
    if (error) error->clear();
    if (path_in.empty() || id.empty()) {
        if (error) *error = "DeleteElement: the world folder's path and the element's id are each required; nothing removed";
        return false;
    }
    std::string path = path_in;
    std::replace(path.begin(), path.end(), '\\', '/');
    while (!path.empty() && path.back() == '/') path.pop_back();
    if (std::string why = FolderFault(path); !why.empty()) {
        if (error) *error = "nothing removed from the world folder " + path + ", " + why;
        return false;
    }
    // What ReadFolder serves from, and nothing else: a type folder as written under elements/ and spatial/, a file whose
    // name ends in .json in lower case and does not start with a dot, a body that is a JSON object with the id as
    // written. Every match is found before any is removed.
    std::vector<std::string> held;
    for (const char* top : ElementFolders) {
        const std::string base = path + "/" + top;
        if (OWFiles::IsLink(base)) continue;  // no folder and no file is looked in through a link
        const OWFiles::Entries types = OWFiles::Look(base);
        for (const std::string& type : types.dirs) {
            if (type[0] == '.' || !IsTypeFolder(top, type)) continue;
            const OWFiles::Entries in = OWFiles::Look(base + "/" + type);
            for (const std::string& name : in.files) {
                if (name[0] == '.' || !EndsWith(name, ".json")) continue;
                const std::string rel = std::string(top) + "/" + type + "/" + name;
                OWBytes bytes;
                if (!OWFiles::Read(path + "/" + rel, bytes)) continue;
                OWJsonParseResult r = OWJson::Parse(bytes);
                if (r.ok && r.value.IsObject() && StringField(r.value, "id") == id) held.push_back(rel);
            }
        }
    }
    for (const std::string& rel : held) {
        if (!OWFiles::Remove(path + "/" + rel)) {
            if (error) *error = "cannot remove " + path + "/" + rel;
            return false;
        }
    }
    return !held.empty();
}

// -- writing ------------------------------------------------------------------------------------------------------------

std::string OWWorld::Slugify(const std::string& name) {
    std::string slug;
    bool pending = false;
    for (char32_t c : OWUnicode::CompatDecompose(OWUnicode::Decode(name))) {
        // The combining diacritics (U+0300 to U+036F) belong to the letter before them: dropped, not a break.
        // Every other mark is outside a-z and 0-9 like any other character (section 3.2, as the packages do).
        if (c >= 0x300 && c <= 0x36F) continue;
        if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
        bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (alnum) {
            if (pending && !slug.empty()) slug.push_back('-');
            pending = false;
            slug.push_back(static_cast<char>(c));
        } else {
            pending = true;
        }
    }
    if (slug.size() > 40) {
        slug.resize(40);  // cut, then strip a trailing hyphen (section 3.2)
        while (!slug.empty() && slug.back() == '-') slug.pop_back();
    }
    return slug;
}

std::string OWWorld::ElementFilename(const std::string& id, const std::string& name, bool full_id) {
    std::string slug = Slugify(name);
    if (slug.empty()) return id + ".json";
    return slug + "--" + (full_id ? id : IdTail(id)) + ".json";
}

namespace {

// Why a new element's id cannot name its file, or "" (folder spec section 3.2, and the dist's
// fixtures/folder-writer/unsafe-ids.cases.json): the id is checked as <id>.json, whatever the element's name, so whether
// an element is written never hangs on its name or its neighbours. In the TypeScript SDK's order and words: empty, a '/'
// or '\', a colon, a control character U+0000 to U+001F, "." or "..". Then whatever the archive's name check refuses
// for the one segment <id>.json (OWWorldArchive::SegmentFault, section 4.7's OW-22), so a folder that writes always
// packs: U+007F to U+009F, another character Windows refuses, a device name, as in `character element id "con" cannot
// be a file name: as "con.json" it is a Windows device name.` A named file holds no character the id does not, ends in
// .json and has a stem holding "--", so it passes whenever <id>.json does.
std::string IdRefusal(const OWElement& e) {
    const std::string id = e.Id(), type = e.folder_type;
    std::string why;
    if (id.empty()) why = "it is empty";
    else if (id.find_first_of("/\\") != std::string::npos) why = "it holds a path separator, / or \\";
    else if (id.find(':') != std::string::npos) why = "it holds a colon";
    else if (std::any_of(id.begin(), id.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; }))
        why = "it holds a control character";
    else if (id == "." || id == "..") why = "it is . or ..";
    else if (std::string fault = OWWorldArchive::SegmentFault(id + ".json"); !fault.empty())
        why = "as " + OWJson::Quote(id + ".json") + " it " + fault;
    return why.empty() ? why : type + " element id " + OWJson::Quote(id) + " cannot be a file name: " + why + ".";
}

// The refusal for one element id held under two or more types, or "" when there is none: an id given under two types
// is two elements, and a writer cannot pick one, so it writes the id under none of them and names it (folder spec
// section 4). Every element with an id counts, a read one too (its file is in the folder); an id all of whose elements
// were read and left unedited is the reader's report, not this refusal, so a folder written back as read is written as
// before. Of several such ids the lowest in code point order (UTF-8 byte order) is named, with its types in that order,
// in the words of OWFolderExport's refusal: `Element id dup1 was given under both character and location; nothing was
// written.` (three or more: `under character, location and pin`).
std::string TwoTypesFault(const std::vector<OWElement>& elements) {
    std::map<std::string, std::set<std::string>> types;
    std::unordered_set<std::string> fresh;
    for (const OWElement& e : elements) {
        const std::string id = e.Id();
        if (id.empty()) continue;
        types[id].insert(e.Type());
        if (e.edited || e.source_path.empty()) fresh.insert(id);
    }
    for (const auto& [id, under] : types) {
        if (under.size() < 2 || !fresh.count(id)) continue;
        std::string words;
        size_t i = 0;
        for (const std::string& type : under) {
            words += (i == 0 ? "" : i + 1 == under.size() ? " and " : ", ") + type;
            ++i;
        }
        if (under.size() == 2) words = "both " + words;
        return "Element id " + id + " was given under " + words + "; nothing was written.";
    }
    return "";
}

}  // namespace

std::string OWWorld::CollisionFault(const std::string& type, const std::string& id_a, const std::string& file_a,
                                    const std::string& id_b, const std::string& file_b) {
    // The lower id first, by code point (UTF-8 bytes compare in code point order), as the packages name the pair.
    const bool swap = id_b < id_a;
    const std::string& first_id = swap ? id_b : id_a;
    const std::string& first_file = swap ? file_b : file_a;
    const std::string& second_id = swap ? id_a : id_b;
    const std::string& second_file = swap ? file_a : file_b;
    return type + " element ids " + OWJson::Quote(first_id) + " and " + OWJson::Quote(second_id) +
           " give the file names " + OWJson::Quote(first_file) + " and " + OWJson::Quote(second_file) +
           ", which are one name once folded (NFC, then simple case folding), so a case-insensitive disk (NTFS, APFS) "
           "may keep one file for both.";
}

std::vector<std::pair<size_t, std::string>> OWWorld::NewPaths(std::map<size_t, OWPathHolder>* blockers) const {
    std::vector<size_t> fresh;
    // By the archive's own fold (OW-18: NFC, then simple case folding): on NTFS and APFS two spellings are one file.
    std::unordered_map<std::string, OWPathHolder> taken;
    for (size_t i = 0; i < elements.size(); ++i) {
        if (elements[i].source_path.empty()) fresh.push_back(i);
        else taken.emplace(OWUnicode::Fold(elements[i].source_path), OWPathHolder{elements[i].source_path, elements[i].Id()});
    }
    // A file the reader could not read lives here too, so a new element never takes its name.
    for (const auto& kv : other_files) taken.emplace(OWUnicode::Fold(kv.first), OWPathHolder{kv.first, ""});
    // The writer collision rule (section 3.2): a taken short path falls back to the full id, lowest id first.
    std::sort(fresh.begin(), fresh.end(), [this](size_t a, size_t b) { return elements[a].Id() < elements[b].Id(); });
    std::vector<std::pair<size_t, std::string>> out;
    for (size_t i : fresh) {
        const OWElement& e = elements[i];
        std::string id = e.Id();
        if (id.empty()) continue;  // WriteRefusal names it
        // No folder a reader reads, or an id that names no file in it: no path, and no name taken from a sibling.
        if (!IsTypeFolder("elements", e.folder_type) || !IdRefusal(e).empty()) {
            out.emplace_back(i, std::string());
            continue;
        }
        std::string dir = std::string("elements/") + e.folder_type + "/";
        std::string path = dir + ElementFilename(id, e.Name());
        if (taken.count(OWUnicode::Fold(path))) path = dir + ElementFilename(id, e.Name(), true);
        auto [at, placed] = taken.emplace(OWUnicode::Fold(path), OWPathHolder{path, id});
        if (!placed) {  // both names held: never written over
            // Another element's file: two ids that are one once folded (Ab1 and ab1), whose every name folds alike.
            if (blockers && !at->second.id.empty()) (*blockers)[i] = at->second;
            path.clear();
        }
        out.emplace_back(i, path);
    }
    return out;
}

void OWWorld::AssignPaths() {
    for (const OWElement& e : elements)
        if (e.source_path.empty() && e.Id().empty()) errors.push_back("a new " + e.folder_type + " has no id; not written");
    for (const auto& [i, path] : NewPaths())
        if (!path.empty()) elements[i].source_path = path;
}

OWFileMap OWWorld::ToFiles(bool only_edited) {
    AssignPaths();
    OWFileMap out;
    if (!only_edited)  // OW-4: a path the operating system wrote is never the world's, so no writer gets it
        for (const auto& kv : other_files)
            if (!OWWorldArchive::IsJunk(kv.first)) out.insert(kv);
    if (info_edited && world_unread_.empty()) out[World] = OWJson::ToBytes(info);
    else if (!only_edited) out[World] = world_bytes;
    for (const OWElement& e : elements) {
        if (e.source_path.empty() || (only_edited && !e.edited)) continue;
        out[e.source_path] = e.edited ? OWJson::ToBytes(e.body) : e.source_bytes;
    }
    return out;
}

std::string OWWorld::WriteRefusal(bool only_edited) const {
    if (!world_unread_.empty() && (info_edited || !only_edited))
        return world_unread_ + ", so it could not be read, and a writer never writes over a file it could not read: "
               "mend the file and read the world again";
    if (info_edited || !only_edited) {
        const OWJsonValue* id = info.IsObject() ? info.Find("id") : nullptr;
        if (!id || !id->IsString() || OWUnicode::StripWhite(id->Text()).empty())
            return "world.json has no id (a non-empty string), and a writer mints none: set it first (SetInfo(\"id\", ...))";
    }
    for (const OWElement& e : elements) {
        if (only_edited && !e.edited) continue;
        const OWJsonValue* id = e.body.Find("id");
        if ((e.edited || e.source_path.empty()) && !(id && id->IsString() && !id->Text().empty()))
            return "a new or edited " + e.folder_type + " has no id (a non-empty string), and a writer mints none: set it first";
        // A new element's file goes to elements/<folder_type>/, and a reader reads a type folder only when it is one of
        // the 22 as written (section 4.8): any other type ("Character", "widget", "", a path such as "../x", which would
        // put the file outside elements/) is refused. An element read from a file always has one of the 22 here.
        if (!IsTypeFolder("elements", e.folder_type)) {
            if (e.folder_type.empty())
                return "a new element (" + e.Id() + ") has no type, and a writer has no type folder to put it in: Add it "
                       "with one of the 22 type slugs";
            std::string words;
            for (const char* w : OWAddress::TypeWords) words += (words.empty() ? "" : ", ") + std::string(w);
            return "a new element (" + e.Id() + ") has the type '" + e.folder_type + "', which is not one of the 22 type "
                   "slugs as the standard spells them (" + words + "): a reader reads no other type folder, so nothing is "
                   "written";
        }
        // A new element's file name is made from its id: one that cannot be one file name in its type folder is refused,
        // whatever its name (IdRefusal; NewPaths gives it no path, so it stays new after ToFiles).
        if (e.source_path.empty())
            if (std::string why = IdRefusal(e); !why.empty()) return why;
    }
    if (std::string why = TwoTypesFault(elements); !why.empty()) return why;
    std::map<size_t, OWPathHolder> blockers;
    for (const auto& [i, path] : NewPaths(&blockers)) {
        if (!path.empty()) continue;
        const OWElement& e = elements[i];
        std::string dir = std::string("elements/") + e.folder_type + "/";
        const std::string short_name = dir + ElementFilename(e.Id(), e.Name()), full = dir + ElementFilename(e.Id(), e.Name(), true);
        auto blocker = blockers.find(i);
        if (blocker != blockers.end())
            return CollisionFault(e.folder_type, blocker->second.id,
                                  blocker->second.rel.substr(blocker->second.rel.rfind('/') + 1), e.Id(),
                                  ElementFilename(e.Id(), e.Name(), true));
        if (short_name == full)
            return "a new " + e.folder_type + " (" + e.Id() + ") would be written at " + full +
                   ", and the world holds it: a writer never writes over a file it holds; rename it, or move that file";
        return "a new " + e.folder_type + " (" + e.Id() + ") would be written at " + short_name + " or " + full +
               ", and the world holds both: a writer never writes over a file it holds; rename it, or move one of those files";
    }
    return "";
}

namespace {

// Why writing `rels` into the folder `path` would write through a link inside it (a folder above a file, or the file
// itself), or "". Each folder is looked at once.
std::string LinkFault(const std::string& path, const std::vector<std::string>& rels) {
    std::unordered_set<std::string> seen;
    for (const std::string& rel : rels) {
        for (size_t slash = rel.find('/');; slash = rel.find('/', slash + 1)) {
            const std::string at = rel.substr(0, slash);
            if (seen.insert(at).second && OWFiles::IsLink(path + "/" + at))
                return "link: '" + at + "' is a link, and nothing is written through one; put the file or folder itself there";
            if (slash == std::string::npos) break;
        }
    }
    return "";
}

}  // namespace

bool OWWorld::WriteFolder(const std::string& path, bool only_edited, std::string* error) {
    if (std::string why = WriteRefusal(only_edited); !why.empty()) {
        if (error) *error = why;
        return false;
    }
    if (std::string why = FolderFault(path); !why.empty()) {
        if (error) *error = "nothing written to the world folder " + path + ", " + why;
        return false;
    }
    const OWFileMap files = ToFiles(only_edited);
    std::vector<std::string> rels;
    for (const auto& kv : files) rels.push_back(kv.first);
    if (std::string why = LinkFault(path, rels); !why.empty()) {
        if (error) *error = "nothing written to the world folder " + path + ", " + why;
        return false;
    }
    if (std::string why = TypeFolderFault(path, rels); !why.empty()) {
        if (error) *error = "nothing written to the world folder " + path + ": " + why;
        return false;
    }
    // The second guard, whatever made a name: every file's resolved path lies inside the folder written.
    const std::string inside = OWFiles::Absolute(path) + "/";
    for (const auto& kv : files) {
        if (OWFiles::Absolute(path + "/" + kv.first).rfind(inside, 0) != 0) {
            if (error)
                *error = "nothing written to the world folder " + path + ": the file " + OWJson::Quote(kv.first) +
                         " would not lie inside it";
            return false;
        }
    }
    std::unordered_set<std::string> made;  // each folder made once, not once per file
    for (const auto& kv : files) {
        std::string full = path + "/" + kv.first;
        std::string dir = full.substr(0, full.rfind('/'));
        if (made.insert(dir).second && !OWFiles::MakeDirs(dir)) {
            if (error) *error = "cannot make " + dir;
            return false;
        }
        if (!OWFiles::Write(full, kv.second, false)) {
            if (error) *error = "cannot write " + path + "/" + kv.first;
            return false;
        }
    }
    return true;
}

OWPacked OWWorld::Pack(const std::string& top, bool keep_api, bool include_private, bool include_author_fields,
                       bool include_hidden) {
    if (std::string why = WriteRefusal(); !why.empty()) {
        OWPacked refused;
        refused.message = why;
        return refused;
    }
    return OWWorldArchive::PackWorld(ToFiles(), top, keep_api, include_private, include_author_fields, include_hidden);
}

}  // namespace OnlyWorlds
