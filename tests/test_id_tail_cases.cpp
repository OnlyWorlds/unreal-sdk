// The id tail in a new element's file name, as schema-dist publishes its cases (codegen/schema-dist/fixtures/
// folder-writer/id-tail.cases.json, held to the vendored MANIFEST.json): each id, one character named Bob, written alone
// by OWWorld::WriteFolder into an empty folder, lands at exactly the case's path. The tail is the id's last eight code
// points; when that cut begins with "-" or holds "--", it is cut instead from the id with every "-" removed.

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

const char* const CasesPath = "fixtures/folder-writer/id-tail.cases.json";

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

// The sha256 the vendored schema-dist's MANIFEST.json records for one of its files, or "".
std::string ManifestSha256(const std::string& path) {
    OWBytes manifest;
    OWFiles::Read(P().root + "/codegen/schema-dist/MANIFEST.json", manifest);
    OWJsonParseResult m = OWJson::Parse(manifest);
    const OWJsonValue* files = m.ok ? m.value.Find("files") : nullptr;
    const OWJsonValue* sha = files ? files->Find(path) : nullptr;
    return sha && sha->IsString() ? sha->Text() : std::string();
}

void Under(const std::string& root, const std::string& rel, std::string& out) {
    std::string here = rel.empty() ? root : root + "/" + rel;
    for (const std::string& f : OWFiles::List(here, false)) out += (out.empty() ? "" : " ") + (rel.empty() ? f : rel + "/" + f);
    for (const std::string& d : OWFiles::List(here, true)) Under(root, rel.empty() ? d : rel + "/" + d, out);
}

}  // namespace

OW_TEST(id_tail_cases_file_is_the_dists) {
    const std::string want = ManifestSha256(CasesPath);
    t.Ok(!want.empty(), "MANIFEST.json records the cases file");
    t.Eq(owtest::Sha256Hex(CasesBytes()), want, "the cases file's sha256 is the dist's");
    t.Eq(Get(*Doc(), "written").Size(), size_t(9), "the written cases' count");
}

OW_CASES(id_tail_cases) {
    owtest::Cases out;
    auto doc = Doc();
    for (const OWJsonValue& c : Get(*doc, "written").Items()) {
        const std::string label = OWJson::Quote(Str(c, "id")) + ", name '" + Str(c, "name") + "'";
        out.emplace_back("id_tail_cases: " + label + " is written at " + Str(c, "path"), [c, label](owtest::T& t) {
            static const std::string world = "{\"id\": \"0191f3a2-7c4e-7b1a-9d2e-3f4a5b6c7d8e\", \"name\": \"W\"}";
            std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", OWBytes(world.begin(), world.end())}});
            OWJsonValue b = OWJsonValue::Object();
            b.Set("id", OWJsonValue::String(Str(c, "id")));
            b.Set("type", OWJsonValue::String("character"));
            b.Set("name", OWJsonValue::String(Str(c, "name")));
            w->Add("character", b);
            t.Eq(w->WriteRefusal(), std::string(), label + ": no refusal");
            std::string root = P().tmp + "/id-tail-cases";
            OWFiles::RemoveTree(root);
            OWFiles::MakeDirs(root);
            std::string error, files;
            t.Ok(w->WriteFolder(root + "/world", false, &error), label + ": written: " + error);
            Under(root, "", files);
            OWFiles::RemoveTree(root);
            t.Eq(files, "world/world.json world/" + Str(c, "path"), label + ": at the case's path");
        });
    }
    return out;
}
