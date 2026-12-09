// The folder writer's one-id-twice cases: one element id handed to a world more than once. Twice in one type, the writer
// writes one file for that id, from the last body handed in, and refuses nothing (folder spec section 4); the file names
// are made after that, among the bodies left (section 3.2). Under two or more types, the writer writes no file for that
// id and names it: the world is refused, nothing written. Each case's elements are added in the order listed, since the order
// decides the answer, then run through OWWorld::WriteRefusal, WriteFolder and Get, and through OWFolderExport::Export
// with the bodies served in that order.
//
// The cases are schema-dist's (codegen/schema-dist/fixtures/folder-writer/one-id-twice.cases.json, serial 156 on, held
// to the vendored MANIFEST.json; the same bytes as the TypeScript SDK's and the Python package's).

#include "ow_test.h"
#include "sha256.h"

#include "OWClient.h"
#include "OWFiles.h"
#include "OWFolderExport.h"
#include "OWJson.h"
#include "OWWorld.h"

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace OnlyWorlds;
using owtest::P;

namespace {

const char* const CasesPath = "fixtures/folder-writer/one-id-twice.cases.json";

const std::string World = R"({"id": "w-1", "name": "W"})";
const std::string Empty = R"({"data":[],"has_more":false,"next_cursor":null})";

const OWBytes& CasesBytes() {
    static OWBytes bytes;
    static bool read = false;
    if (!read) {
        OWFiles::Read(P().root + "/codegen/schema-dist/" + CasesPath, bytes);
        read = true;
    }
    return bytes;
}

std::shared_ptr<OWJsonValue> Doc() {
    static std::shared_ptr<OWJsonValue> doc;
    if (!doc) {
        OWJsonParseResult r = OWJson::Parse(CasesBytes());
        doc = std::make_shared<OWJsonValue>(r.ok ? std::move(r.value) : OWJsonValue());
    }
    return doc;
}

const OWJsonValue& Get(const OWJsonValue& v, const char* key) {
    static const OWJsonValue none = OWJsonValue::Array();
    const OWJsonValue* x = v.Find(key);
    return x ? *x : none;
}

std::string Str(const OWJsonValue& v, const char* key) {
    const OWJsonValue* x = v.Find(key);
    return x && x->IsString() ? x->Text() : std::string();
}

// One page per type route, then empty pages.
struct Routes : OWTransport {
    std::map<std::string, std::string> pages;
    void Send(OWRequest request, OWResponseHandler done) override {
        std::string path = request.url.substr(0, request.url.find('?'));
        std::string route = path.substr(path.find("/v2/") + 4);
        while (!route.empty() && route.back() == '/') route.pop_back();
        OWResponse r;
        r.status = 200;
        r.body = Empty;
        if (route == "world") r.body = World;
        else if (pages.count(route)) {
            r.body = pages[route];
            pages.erase(route);
        }
        done(std::move(r));
    }
};

void Under(const std::string& root, const std::string& rel, std::vector<std::string>& out) {
    std::string here = rel.empty() ? root : root + "/" + rel;
    for (const std::string& f : OWFiles::List(here, false)) out.push_back(rel.empty() ? f : rel + "/" + f);
    for (const std::string& d : OWFiles::List(here, true)) Under(root, rel.empty() ? d : rel + "/" + d, out);
}

// Every file under a folder, relative to it, in code point order (UTF-8 bytes), each element file followed by the id
// and name it holds ("elements/character/bob--dup1.json=dup1 Bob"), joined by spaces.
std::string Files(const std::string& root) {
    std::vector<std::string> files;
    Under(root, "", files);
    std::sort(files.begin(), files.end());
    std::string out;
    for (const std::string& f : files) {
        out += (out.empty() ? "" : " ") + f;
        if (f.rfind("elements/", 0) == 0) {
            OWBytes bytes;
            OWFiles::Read(root + "/" + f, bytes);
            OWJsonParseResult r = OWJson::Parse(bytes);
            if (r.ok) out += "=" + Str(r.value, "id") + " " + Str(r.value, "name");
        }
    }
    return out;
}

struct Outcome {
    std::string refusal;      // WriteRefusal's line
    bool written = false;     // WriteFolder's answer
    std::string error;        // WriteFolder's line
    std::string files;        // every file WriteFolder left in its folder, with what each element file holds
    std::string served;       // for each id in the order first handed, "id name" of what Get serves
    bool exported = false;    // the export's report
    std::string message;      // the export's message
    std::string export_files; // every file the export left in its folder
};

// One case's elements added in order, written to w/world and exported to e/world, each inside a fresh temporary
// folder of its own.
Outcome Run(const OWJsonValue& c) {
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", OWBytes(World.begin(), World.end())}});
    auto routes = std::make_shared<Routes>();
    std::map<std::string, std::string> bodies;
    std::vector<std::string> ids;
    for (const OWJsonValue& e : Get(c, "elements").Items()) {
        const std::string type = Str(e, "type");
        OWJsonValue b = OWJsonValue::Object();
        b.Set("id", OWJsonValue::String(Str(e, "id")));
        b.Set("type", OWJsonValue::String(type));
        b.Set("name", OWJsonValue::String(Str(e, "name")));
        w->Add(type, b);
        bodies[type] += (bodies[type].empty() ? "" : ",") + OWJson::Stringify(b);
        if (std::find(ids.begin(), ids.end(), Str(e, "id")) == ids.end()) ids.push_back(Str(e, "id"));
    }
    for (const auto& [type, page] : bodies) routes->pages[type] = R"({"data":[)" + page + R"(],"has_more":false,"next_cursor":null})";

    Outcome o;
    for (const std::string& id : ids) {
        OWElement* got = w->Get(id);
        o.served += (o.served.empty() ? "" : ", ") + id + " " + (got ? got->Name() : std::string("(none)"));
    }
    o.refusal = w->WriteRefusal();
    const std::string root = OWFiles::Absolute(P().tmp + "/one-id-twice-cases");
    OWFiles::RemoveTree(root);
    OWFiles::MakeDirs(root + "/w");
    OWFiles::MakeDirs(root + "/e");
    o.written = w->WriteFolder(root + "/w/world", false, &o.error);
    o.files = Files(root + "/w/world");

    OWClientConfig config;
    config.api_key = "ow_w_s3cr3tkeyvalue";
    config.api_pin = "4242";
    config.base_url = "https://example.test/api/v2";
    config.transport = routes;
    OWClient client(std::move(config));
    OWFolderExportReport r;
    r.message = "never answered";
    OWFolderExport::Export(client, root + "/e/world", {}, [&](OWFolderExportReport x) { r = std::move(x); });
    o.exported = r.ok;
    o.message = r.message;
    o.export_files = Files(root + "/e/world");
    OWFiles::RemoveTree(root);
    return o;
}

std::string Label(const OWJsonValue& c) {
    std::string out;
    for (const OWJsonValue& e : Get(c, "elements").Items())
        out += (out.empty() ? "" : " / ") + Str(e, "type") + " " + OWJson::Quote(Str(e, "id")) + " name '" + Str(e, "name") + "'";
    return out;
}

// The sha256 the vendored schema-dist's MANIFEST.json records for one of its files, or "".
std::string ManifestSha256(const std::string& path) {
    OWBytes manifest;
    OWFiles::Read(P().root + "/codegen/schema-dist/MANIFEST.json", manifest);
    OWJsonParseResult m = OWJson::Parse(manifest);
    const OWJsonValue* files = m.ok ? m.value.Find("files") : nullptr;
    const OWJsonValue* sha = files ? files->Find(path) : nullptr;
    return sha && sha->IsString() ? sha->Text() : std::string();
}

}  // namespace

OW_TEST(one_id_twice_cases_file_is_the_dists) {
    const std::string want = ManifestSha256(CasesPath);
    t.Ok(!want.empty(), "MANIFEST.json records the cases file");
    t.Eq(owtest::Sha256Hex(CasesBytes()), want, "the cases file's sha256 is the dist's");
    t.Eq(Get(*Doc(), "refused").Size(), size_t(3), "the refused cases' count");
    t.Eq(Get(*Doc(), "written").Size(), size_t(5), "the written cases' count");
}

OW_CASES(one_id_twice_cases) {
    owtest::Cases out;
    auto doc = Doc();
    for (const OWJsonValue& c : Get(*doc, "refused").Items()) {
        out.emplace_back("one_id_twice_cases: " + Label(c) + " is refused", [c](owtest::T& t) {
            const std::string label = Label(c);
            t.Eq(Get(c, "ids").Size(), size_t(1), label + ": one id named");
            const std::string id = Get(c, "ids").Items().empty() ? std::string() : Get(c, "ids").Items()[0].Text();
            // The writer's words: the id, then its types in code point order.
            std::vector<std::string> types;
            for (const OWJsonValue& e : Get(c, "elements").Items())
                if (Str(e, "id") == id && std::find(types.begin(), types.end(), Str(e, "type")) == types.end())
                    types.push_back(Str(e, "type"));
            std::sort(types.begin(), types.end());
            std::string under;
            for (size_t i = 0; i < types.size(); ++i)
                under += (i == 0 ? "" : i + 1 == types.size() ? " and " : ", ") + types[i];
            if (types.size() == 2) under = "both " + under;
            const std::string want = "Element id " + id + " was given under " + under + "; nothing was written.";
            Outcome o = Run(c);
            t.Eq(o.refusal, want, label + ": WriteRefusal names the id");
            t.Ok(!o.written, label + ": WriteFolder refuses");
            t.Eq(o.error, want, label + ": WriteFolder, in the same words");
            t.Eq(o.files, std::string(), label + ": WriteFolder wrote nothing");
            t.Ok(!o.exported, label + ": the export refuses");
            t.Ok(o.message.rfind("Element id " + id + " came back under both ", 0) == 0, label + ": the export names the id: " + o.message);
            t.Eq(o.export_files, std::string(), label + ": the export wrote nothing");
        });
    }
    for (const OWJsonValue& c : Get(*doc, "written").Items()) {
        out.emplace_back("one_id_twice_cases: " + Label(c) + " is written", [c](owtest::T& t) {
            const std::string label = Label(c);
            // The last body handed in for each id, in the order each id was first handed.
            std::vector<std::pair<std::string, std::string>> last;
            for (const OWJsonValue& e : Get(c, "elements").Items()) {
                auto at = std::find_if(last.begin(), last.end(), [&](const auto& p) { return p.first == Str(e, "id"); });
                if (at == last.end()) last.emplace_back(Str(e, "id"), Str(e, "name"));
                else at->second = Str(e, "name");
            }
            std::string served;
            for (const auto& [id, name] : last) served += (served.empty() ? "" : ", ") + id + " " + name;
            // Each path wanted holds the last body of the one id whose last name gives its slug and whose id (or its
            // tail) ends its stem. The paths are in code point order, and elements/ comes before world.json.
            std::string want;
            for (const OWJsonValue& p : Get(c, "paths").Items()) {
                const std::string path = p.Text();
                const std::string stem = path.substr(path.rfind('/') + 1, path.size() - path.rfind('/') - 1 - 5);
                std::string holds;
                for (const auto& [id, name] : last) {
                    const std::string tail = id.size() > 8 ? id.substr(id.size() - 8) : id;
                    if (stem == OWWorld::Slugify(name) + "--" + id || stem == OWWorld::Slugify(name) + "--" + tail)
                        holds = id + " " + name;
                }
                want += path + "=" + holds + " ";
            }
            want += "world.json";
            Outcome o = Run(c);
            t.Eq(o.served, served, label + ": Get serves the last body of each id");
            t.Eq(o.refusal, std::string(), label + ": no refusal");
            t.Ok(o.written, label + ": WriteFolder writes: " + o.error);
            t.Eq(o.files, want, label + ": WriteFolder, at the cases' paths, each file the last body of its id");
            t.Ok(o.exported, label + ": the export writes: " + o.message);
            t.Eq(o.export_files, want, label + ": the export, at the cases' paths, each file the last body of its id");
        });
    }
    return out;
}

// An id the world read, handed in again in its type, is that element: the last body is written once, in the file it was
// read from, and the reader's own copy is gone.
OW_TEST(one_id_twice_an_id_read_and_handed_again_keeps_its_file) {
    const std::string ann = R"({"id": "dup1", "name": "Ann"})";
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", OWBytes(World.begin(), World.end())},
                                                     {"elements/character/ann--dup1.json", OWBytes(ann.begin(), ann.end())}});
    OWJsonValue b = OWJsonValue::Object();
    b.Set("id", OWJsonValue::String("dup1"));
    b.Set("name", OWJsonValue::String("Bob"));
    w->Add("character", b);
    t.Eq(w->elements.size(), size_t(1), "one element for the id");
    OWElement* got = w->Get("dup1");
    t.Eq(got ? got->Name() : std::string("(none)"), std::string("Bob"), "Get serves the last body");
    t.Eq(w->WriteRefusal(), std::string(), "no refusal");
    const std::string root = OWFiles::Absolute(P().tmp + "/one-id-twice-read");
    OWFiles::RemoveTree(root);
    std::string error;
    t.Ok(w->WriteFolder(root, false, &error), "WriteFolder writes: " + error);
    t.Eq(Files(root), std::string("elements/character/ann--dup1.json=dup1 Bob world.json"),
         "one file, the read one, holding the last body");
    OWFiles::RemoveTree(root);
}

// One id in two types is two elements in the world (only a repeat within a type is one element), and the writer writes
// neither: WriteFolder and Pack refuse, naming the id; three types are named in code point order.
OW_TEST(one_id_twice_one_id_in_two_types_is_two_elements_and_refused) {
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", OWBytes(World.begin(), World.end())}});
    auto body = [](const char* name) {
        OWJsonValue b = OWJsonValue::Object();
        b.Set("id", OWJsonValue::String("dup1"));
        b.Set("name", OWJsonValue::String(name));
        return b;
    };
    w->Add("pin", body("Ann"));
    w->Add("character", body("Bob"));
    t.Eq(w->elements.size(), size_t(2), "two elements");
    t.Eq(w->WriteRefusal(), std::string("Element id dup1 was given under both character and pin; nothing was written."), "named");
    t.Eq(w->Pack("w").message, w->WriteRefusal(), "Pack refuses in the same words");
    w->Add("location", body("Cid"));
    t.Eq(w->WriteRefusal(), std::string("Element id dup1 was given under character, location and pin; nothing was written."),
         "three types");
}

// A new element whose id the world read under another type is refused too: the read file is in the folder.
OW_TEST(one_id_twice_a_new_element_on_an_id_read_under_another_type_is_refused) {
    const std::string ann = R"({"id": "dup1", "name": "Ann"})";
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", OWBytes(World.begin(), World.end())},
                                                     {"elements/character/ann--dup1.json", OWBytes(ann.begin(), ann.end())}});
    OWJsonValue b = OWJsonValue::Object();
    b.Set("id", OWJsonValue::String("dup1"));
    b.Set("name", OWJsonValue::String("Bob"));
    w->Add("location", b);
    t.Eq(w->WriteRefusal(), std::string("Element id dup1 was given under both character and location; nothing was written."), "named");
    t.Eq(w->WriteRefusal(true), w->WriteRefusal(), "and on a write of the edited files only");
}

// A folder read holding one id under two types, written back unedited, is written as read: that fork is the reader's
// report (its errors line), not this refusal.
OW_TEST(one_id_twice_a_folder_read_with_one_id_under_two_types_writes_back_as_read) {
    const std::string ann = R"({"id": "dup1", "name": "Ann"})", bob = R"({"id": "dup1", "name": "Bob"})";
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", OWBytes(World.begin(), World.end())},
                                                     {"elements/character/ann--dup1.json", OWBytes(ann.begin(), ann.end())},
                                                     {"elements/location/bob--dup1.json", OWBytes(bob.begin(), bob.end())}});
    t.Eq(w->errors.size(), size_t(1), "the reader reports the second file");
    t.Eq(w->WriteRefusal(), std::string(), "no refusal");
}
