// Which keys of an element body are the world's own fields, as schema-dist publishes the rule's cases
// (codegen/schema-dist/fixtures/folder-reader/own-fields.cases.json, held to the vendored MANIFEST.json): each case's
// body, read in its order through OWFields::IsOwnField, gives exactly the case's own_fields. The lists the predicate
// reads are generated from the vendored server_fields.json and schema.json (codegen/generate_fields.py).

#include "ow_test.h"
#include "sha256.h"

#include "OWFields.h"
#include "../Plugin/OnlyWorlds/Core/Private/OWFieldsIn.h"
#include "OWFiles.h"
#include "OWJson.h"

#include <memory>
#include <string>
#include <vector>

using namespace OnlyWorlds;
using owtest::P;

namespace {

const char* const CasesPath = "fixtures/folder-reader/own-fields.cases.json";
const char* const ServerFieldsPath = "server_fields.json";

OWBytes DistBytes(const std::string& relative) {
    OWBytes bytes;
    OWFiles::Read(P().root + "/codegen/schema-dist/" + relative, bytes);
    return bytes;
}

std::shared_ptr<OWJsonValue> DistJson(const std::string& relative) {
    OWJsonParseResult r = OWJson::Parse(DistBytes(relative));
    return std::make_shared<OWJsonValue>(r.ok ? std::move(r.value) : OWJsonValue());
}

std::shared_ptr<OWJsonValue> Cases() {
    static std::shared_ptr<OWJsonValue> doc = DistJson(CasesPath);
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

// A list's names, in its order: each entry's `name`, or the entry itself when it is a string.
std::string Names(const OWJsonValue& list) {
    std::string out;
    for (const OWJsonValue& e : list.Items()) {
        const std::string n = e.IsString() ? e.Text() : Str(e, "name");
        out += (out.empty() ? "" : " ") + n;
    }
    return out;
}

std::string Joined(const std::vector<std::string>& names) {
    std::string out;
    for (const std::string& n : names) out += (out.empty() ? "" : " ") + n;
    return out;
}

// The sha256 the vendored schema-dist's MANIFEST.json records for one of its files, or "".
std::string ManifestSha256(const std::string& path) {
    std::shared_ptr<OWJsonValue> m = DistJson("MANIFEST.json");
    const OWJsonValue* files = m->Find("files");
    const OWJsonValue* sha = files ? files->Find(path) : nullptr;
    return sha && sha->IsString() ? sha->Text() : std::string();
}

}  // namespace

OW_TEST(fields_the_cases_and_the_list_are_the_dists) {
    for (const char* relative : {CasesPath, ServerFieldsPath}) {
        const std::string want = ManifestSha256(relative);
        t.Ok(!want.empty(), std::string("MANIFEST.json records ") + relative);
        t.Eq(owtest::Sha256Hex(DistBytes(relative)), want, std::string(relative) + "'s sha256 is the dist's");
    }
    t.Eq(Get(*Cases(), "cases").Size(), size_t(15), "the cases' count");
}

OW_TEST(fields_the_generated_lists_are_the_files_in_their_order) {
    std::shared_ptr<OWJsonValue> file = DistJson(ServerFieldsPath);
    t.Eq(Joined(OWFields::ServerFields()), Names(Get(*file, "server_fields")), "server_fields");
    t.Eq(Joined(OWFields::Marks()), Names(Get(*file, "marks")), "marks");
    t.Eq(Joined(OWFields::ExtensionPrefixes()), Names(Get(*file, "extension_prefixes")), "extension_prefixes");
    t.Eq(Joined(OWFields::BaseFields()), Names(Get(*DistJson("schema.json"), "base")), "schema.json's base");
}

OW_TEST(fields_a_type_not_one_of_the_22_has_only_its_prefixed_keys) {
    std::string got;
    for (const char* key : {"id", "name", "x_crew"})
        if (OWFields::IsOwnField("starship", key)) got += (got.empty() ? "" : " ") + std::string(key);
    t.Eq(got, std::string("x_crew"), "a type the schema does not know has only its prefixed keys, as the TypeScript SDK's isOwnField");
    t.Ok(!OWFields::IsOwnField("", "name"), "no type");
    t.Ok(!OWFields::IsOwnField("Character", "physicality"), "the type as written");
    t.Ok(OWFields::IsOwnField("character", "physicality"), "a field of the type");
    t.Ok(!OWFields::IsOwnField("character", ""), "an empty key");
}

OW_CASES(fields_own_fields_cases) {
    owtest::Cases out;
    auto doc = Cases();
    for (const OWJsonValue& c : Get(*doc, "cases").Items()) {
        const std::string name = Str(c, "name");
        out.emplace_back("fields_own_fields_cases: " + name, [c, name](owtest::T& t) {
            const std::string type = Str(c, "type");
            const OWJsonValue& body = Get(c, "body");
            std::string got;
            for (const std::string& key : body.Keys())
                if (OWFields::IsOwnField(type, key)) got += (got.empty() ? "" : " ") + key;
            t.Eq(got, Names(Get(c, "own_fields")), name + ": the body's own fields in its order");
        });
    }
    return out;
}
