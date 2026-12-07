// The folder writer's lone-surrogate id cases, as schema-dist publishes them (codegen/schema-dist/fixtures/folder-writer/
// lone-surrogate-ids.cases.json, held to the vendored MANIFEST.json; the same bytes as the TypeScript SDK's and the
// Python package's), each run through OWWorld::WriteRefusal and WriteFolder as the unsafe-id cases are. Each id holds
// half of a surrogate pair, written in the file as a JSON escape ("abc\ud800", "abc\udc00"). The file is kept apart
// from unsafe-ids.cases.json because not every JSON reader can hold such a string; OWJson can: it keeps a lone escape
// as the code point it names (WTF-8, OWUnicode.h), so each id reaches the writer as the file spells it, and is refused
// in the file's words with nothing written (folder spec section 3.2, the name check of <id>.json).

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

const char* const LoneCasesPath = "fixtures/folder-writer/lone-surrogate-ids.cases.json";

// The sha256 the vendored schema-dist's MANIFEST.json records for one of its files, or "".
std::string LoneManifestSha256(const std::string& path) {
    OWBytes manifest;
    OWFiles::Read(P().root + "/codegen/schema-dist/MANIFEST.json", manifest);
    OWJsonParseResult m = OWJson::Parse(manifest);
    const OWJsonValue* files = m.ok ? m.value.Find("files") : nullptr;
    const OWJsonValue* sha = files ? files->Find(path) : nullptr;
    return sha && sha->IsString() ? sha->Text() : std::string();
}

const OWBytes& LoneCasesBytes() {
    static OWBytes bytes;
    static bool read = false;
    if (!read) {
        OWFiles::Read(P().root + "/codegen/schema-dist/" + LoneCasesPath, bytes);
        read = true;
    }
    return bytes;
}

// The file as OWJson reads it: ok is false when it does not parse.
const OWJsonParseResult& LoneParsed() {
    static OWJsonParseResult r = OWJson::Parse(LoneCasesBytes());
    return r;
}

const OWJsonValue& LoneGet(const char* key) {
    static const OWJsonValue none = OWJsonValue::Array();
    const OWJsonValue* x = LoneParsed().ok ? LoneParsed().value.Find(key) : nullptr;
    return x ? *x : none;
}

std::string LoneStr(const OWJsonValue& v, const char* key) {
    const OWJsonValue* x = v.Find(key);
    return x && x->IsString() ? x->Text() : std::string();
}

void LoneUnder(const std::string& root, const std::string& rel, std::string& out) {
    std::string here = rel.empty() ? root : root + "/" + rel;
    for (const std::string& f : OWFiles::List(here, false)) out += (out.empty() ? "" : " ") + (rel.empty() ? f : rel + "/" + f);
    for (const std::string& d : OWFiles::List(here, true)) LoneUnder(root, rel.empty() ? d : rel + "/" + d, out);
}

}  // namespace

OW_TEST(lone_surrogate_id_cases_file_is_the_dists) {
    const std::string want = LoneManifestSha256(LoneCasesPath);
    t.Ok(!want.empty(), "MANIFEST.json records the cases file");
    t.Eq(owtest::Sha256Hex(LoneCasesBytes()), want, "the cases file's sha256 is the dist's");
    t.Ok(LoneParsed().ok, "OWJson reads the file whole: " + LoneParsed().error);
    t.Eq(LoneGet("refused").Size(), size_t(2), "the refused cases' count");
    t.Eq(LoneGet("written").Size(), size_t(0), "the written cases' count");
}

OW_CASES(lone_surrogate_id_cases) {
    owtest::Cases out;
    for (const OWJsonValue& c : LoneGet("refused").Items()) {
        out.emplace_back("lone_surrogate_id_cases: " + OWJson::Quote(LoneStr(c, "id")) + ", name '" + LoneStr(c, "name") +
                             "' is refused",
                         [c](owtest::T& t) {
                             const std::string id = LoneStr(c, "id");
                             const std::string label = OWJson::Quote(id) + ", name '" + LoneStr(c, "name") + "'";
                             static const std::string world =
                                 "{\"id\": \"0191f3a2-7c4e-7b1a-9d2e-3f4a5b6c7d8e\", \"name\": \"W\"}";
                             std::unique_ptr<OWWorld> w =
                                 OWWorld::FromFiles({{"world.json", OWBytes(world.begin(), world.end())}});
                             OWJsonValue b = OWJsonValue::Object();
                             b.Set("id", OWJsonValue::String(id));
                             b.Set("type", OWJsonValue::String("character"));
                             b.Set("name", OWJsonValue::String(LoneStr(c, "name")));
                             w->Add("character", b);
                             const std::string refusal = w->WriteRefusal();
                             const std::string root = P().tmp + "/lone-surrogate-id-cases";
                             OWFiles::RemoveTree(root);
                             OWFiles::MakeDirs(root + "/box");
                             std::string error;
                             const bool written = w->WriteFolder(root + "/box/world", false, &error);
                             std::string files;
                             LoneUnder(root, "", files);
                             OWFiles::RemoveTree(root);
                             t.Eq(refusal,
                                  "character element id " + OWJson::Quote(id) + " cannot be a file name: " +
                                      LoneStr(c, "why") + ".",
                                  label + ": in the file's words");
                             t.Ok(!written, label + ": WriteFolder refuses");
                             t.Eq(error, refusal, label + ": with WriteRefusal's line");
                             t.Eq(files, std::string(), label + ": nothing written, inside the folder or beside it");
                         });
    }
    return out;
}
