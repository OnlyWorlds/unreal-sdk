// The folder writer's unsafe-id cases, as schema-dist publishes them (codegen/schema-dist/fixtures/folder-writer/
// unsafe-ids.cases.json, held to the vendored MANIFEST.json; the same bytes as the TypeScript SDK's and the Python
// package's), each run through OWWorld::WriteRefusal and WriteFolder: a refused id is refused before any file lands, in
// the TypeScript SDK's words; a written id lands at its path. An id is checked as <id>.json, whatever the element's
// name, so "con" named Bob is refused though its file would be bob--con.json.
//
// One case parts from the packages on purpose. An empty id meets the writer's own no-id refusal first, which tells a
// maker what to do (set an id; a writer mints none): the dist's page binds no writer's words, and the packages' "it is
// empty" is their guard's word for the same refusal.

#include "ow_test.h"
#include "sha256.h"

#include "OWFiles.h"
#include "OWJson.h"
#include "OWWorld.h"

#include <memory>
#include <string>

using namespace OnlyWorlds;
using owtest::P;

namespace {

const char* const CasesPath = "fixtures/folder-writer/unsafe-ids.cases.json";

// The sha256 the vendored schema-dist's MANIFEST.json records for one of its files, or "".
std::string ManifestSha256(const std::string& path) {
    OWBytes manifest;
    OWFiles::Read(P().root + "/codegen/schema-dist/MANIFEST.json", manifest);
    OWJsonParseResult m = OWJson::Parse(manifest);
    const OWJsonValue* files = m.ok ? m.value.Find("files") : nullptr;
    const OWJsonValue* sha = files ? files->Find(path) : nullptr;
    return sha && sha->IsString() ? sha->Text() : std::string();
}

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

void Under(const std::string& root, const std::string& rel, std::string& out) {
    std::string here = rel.empty() ? root : root + "/" + rel;
    for (const std::string& f : OWFiles::List(here, false)) out += (out.empty() ? "" : " ") + (rel.empty() ? f : rel + "/" + f);
    for (const std::string& d : OWFiles::List(here, true)) Under(root, rel.empty() ? d : rel + "/" + d, out);
}

struct Outcome {
    std::string refusal;  // WriteRefusal's line
    bool written = false;  // WriteFolder's answer
    std::string error;     // WriteFolder's line
    std::string files;     // every file under the temporary folder, relative to it, joined by spaces
};

// Writes one case's element into box/world two levels inside a fresh temporary folder.
Outcome Write(const OWJsonValue& c) {
    static const std::string world = "{\"id\": \"0191f3a2-7c4e-7b1a-9d2e-3f4a5b6c7d8e\", \"name\": \"W\"}";
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", OWBytes(world.begin(), world.end())}});
    OWJsonValue b = OWJsonValue::Object();
    b.Set("id", OWJsonValue::String(Str(c, "id")));
    b.Set("type", OWJsonValue::String("character"));
    b.Set("name", OWJsonValue::String(Str(c, "name")));
    w->Add("character", b);
    Outcome o;
    o.refusal = w->WriteRefusal();
    std::string root = P().tmp + "/unsafe-id-cases";
    OWFiles::RemoveTree(root);
    OWFiles::MakeDirs(root + "/box");
    o.written = w->WriteFolder(root + "/box/world", false, &o.error);
    Under(root, "", o.files);
    OWFiles::RemoveTree(root);
    return o;
}

std::string Label(const OWJsonValue& c) { return OWJson::Quote(Str(c, "id")) + ", name '" + Str(c, "name") + "'"; }

}  // namespace

OW_TEST(unsafe_id_cases_file_is_the_dists) {
    const std::string want = ManifestSha256(CasesPath);
    t.Ok(!want.empty(), "MANIFEST.json records the cases file");
    t.Eq(owtest::Sha256Hex(CasesBytes()), want, "the cases file's sha256 is the dist's");
    t.Eq(Get(*Doc(), "refused").Size(), size_t(39), "the refused cases' count");
    t.Eq(Get(*Doc(), "written").Size(), size_t(16), "the written cases' count");
}

OW_CASES(unsafe_id_cases) {
    owtest::Cases out;
    auto doc = Doc();
    for (const OWJsonValue& c : Get(*doc, "refused").Items()) {
        out.emplace_back("unsafe_id_cases: " + Label(c) + " is refused", [c](owtest::T& t) {
            const std::string id = Str(c, "id"), label = Label(c);
            Outcome o = Write(c);
            if (id.empty()) {
                // By design: an empty id keeps the writer's no-id refusal, which runs first and tells a maker what to
                // do (set an id; a writer mints none). The dist's page binds no writer's words; the packages' "it is
                // empty" is their guard's word for the same refusal.
                t.Ok(o.refusal.rfind("a new or edited character has no id", 0) == 0, label + ": the no-id refusal: " + o.refusal);
            } else {
                t.Eq(o.refusal, "character element id " + OWJson::Quote(id) + " cannot be a file name: " + Str(c, "why") + ".",
                     label + ": in the TypeScript SDK's words");
            }
            t.Ok(!o.written, label + ": WriteFolder refuses");
            t.Eq(o.error, o.refusal, label + ": with WriteRefusal's line");
            t.Eq(o.files, std::string(), label + ": nothing written, inside the folder or beside it");
        });
    }
    for (const OWJsonValue& c : Get(*doc, "written").Items()) {
        out.emplace_back("unsafe_id_cases: " + Label(c) + " is written", [c](owtest::T& t) {
            const std::string id = Str(c, "id"), label = Label(c);
            Outcome o = Write(c);
            t.Eq(o.refusal, std::string(), label + ": no refusal");
#ifdef _WIN32
            // An older Windows (Windows 10, Windows Server 2022) itself takes COM¹ to COM³ and LPT¹ to LPT³ for devices,
            // so the path the writer resolves leaves the folder and its guard refuses the whole write; Windows 11 writes
            // them. Such a row asserts that whole refusal and is marked skipped: the system's rule, not the case's.
            const std::string outside = " would not lie inside it";
            if (!o.written && o.error.size() > outside.size() &&
                o.error.compare(o.error.size() - outside.size(), outside.size(), outside) == 0) {
                t.Eq(o.files, std::string(), label + ": refused whole by this system's own name rule, nothing written");
                t.Skip("this Windows takes " + OWJson::Quote(Str(c, "path")) + " for a device: refused whole, not written");
                return;
            }
#endif
            t.Ok(o.written, label + ": written: " + o.error);
            t.Eq(o.files, "box/world/world.json box/world/" + Str(c, "path"), label + ": at the case's path");
        });
    }
    return out;
}
