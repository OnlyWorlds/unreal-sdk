// The folder writer's case-collide cases, as schema-dist publishes them (codegen/schema-dist/fixtures/folder-writer/
// case-collide.cases.json, held to the vendored MANIFEST.json; the same bytes as the TypeScript SDK's and the Python
// package's), each run through OWWorld::WriteRefusal, WriteFolder and OWFolderExport::Export: a refused pair is refused
// before any file lands, in the TypeScript SDK's words (the export's report adds its own "Nothing was written."); a
// written pair lands at the case's paths.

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

const char* const CasesPath = "fixtures/folder-writer/case-collide.cases.json";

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

// Every file under a folder, relative to it, in code point order (UTF-8 bytes), joined by spaces.
std::string Files(const std::string& root) {
    std::vector<std::string> files;
    Under(root, "", files);
    std::sort(files.begin(), files.end());
    std::string out;
    for (const std::string& f : files) out += (out.empty() ? "" : " ") + f;
    return out;
}

struct Outcome {
    std::string refusal;      // WriteRefusal's line
    bool written = false;     // WriteFolder's answer
    std::string error;        // WriteFolder's line
    std::string files;        // every file WriteFolder left under its temporary folder, relative to it
    bool exported = false;    // the export's report
    std::string message;      // the export's message
    std::string export_files; // every file the export left under its temporary folder
};

// One case's elements written to w/ and exported to e/, each inside a fresh temporary folder of its own.
Outcome Run(const OWJsonValue& c) {
    std::unique_ptr<OWWorld> w = OWWorld::FromFiles({{"world.json", OWBytes(World.begin(), World.end())}});
    auto routes = std::make_shared<Routes>();
    std::map<std::string, std::string> bodies;
    for (const OWJsonValue& e : Get(c, "elements").Items()) {
        const std::string type = Str(e, "type");
        OWJsonValue b = OWJsonValue::Object();
        b.Set("id", OWJsonValue::String(Str(e, "id")));
        b.Set("type", OWJsonValue::String(type));
        b.Set("name", OWJsonValue::String(Str(e, "name")));
        w->Add(type, b);
        bodies[type] += (bodies[type].empty() ? "" : ",") + OWJson::Stringify(b);
    }
    for (const auto& [type, page] : bodies) routes->pages[type] = R"({"data":[)" + page + R"(],"has_more":false,"next_cursor":null})";

    Outcome o;
    o.refusal = w->WriteRefusal();
    const std::string root = OWFiles::Absolute(P().tmp + "/case-collide-cases");
    OWFiles::RemoveTree(root);
    OWFiles::MakeDirs(root + "/w");
    OWFiles::MakeDirs(root + "/e");
    o.written = w->WriteFolder(root + "/w/world", false, &o.error);
    o.files = Files(root + "/w");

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
    o.export_files = Files(root + "/e");
    OWFiles::RemoveTree(root);
    return o;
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

std::string Label(const OWJsonValue& c) {
    std::string out;
    for (const OWJsonValue& e : Get(c, "elements").Items())
        out += (out.empty() ? "" : " / ") + Str(e, "type") + " " + OWJson::Quote(Str(e, "id")) + " name '" + Str(e, "name") + "'";
    return out;
}

}  // namespace

OW_TEST(case_collide_cases_file_is_the_dists) {
    const std::string want = ManifestSha256(CasesPath);
    t.Ok(!want.empty(), "MANIFEST.json records the cases file");
    t.Eq(owtest::Sha256Hex(CasesBytes()), want, "the cases file's sha256 is the dist's");
    t.Eq(Get(*Doc(), "refused").Size(), size_t(16), "the refused cases' count");
    t.Eq(Get(*Doc(), "written").Size(), size_t(10), "the written cases' count");
}

OW_CASES(case_collide_cases) {
    owtest::Cases out;
    auto doc = Doc();
    for (const OWJsonValue& c : Get(*doc, "refused").Items()) {
        out.emplace_back("case_collide_cases: " + Label(c) + " is refused", [c](owtest::T& t) {
            const std::string label = Label(c), want = Str(c, "message");
            Outcome o = Run(c);
            t.Eq(o.refusal, want, label + ": in the packages' words");
            t.Ok(!o.written, label + ": WriteFolder refuses");
            t.Eq(o.error, want, label + ": WriteFolder, in the packages' words");
            t.Eq(o.files, std::string(), label + ": WriteFolder wrote nothing, inside the folder or beside it");
            t.Ok(!o.exported, label + ": the export refuses");
            t.Eq(o.message, want + " Nothing was written.", label + ": the export, in the packages' words");
            t.Eq(o.export_files, std::string(), label + ": the export wrote nothing, nor left a build folder");
        });
    }
    for (const OWJsonValue& c : Get(*doc, "written").Items()) {
        out.emplace_back("case_collide_cases: " + Label(c) + " is written", [c](owtest::T& t) {
            const std::string label = Label(c);
            // The paths are in code point order, and world/elements/ comes before world/world.json.
            std::string want;
            for (const OWJsonValue& p : Get(c, "paths").Items()) want += "world/" + p.Text() + " ";
            want += "world/world.json";
            Outcome o = Run(c);
            t.Eq(o.refusal, std::string(), label + ": no refusal");
            t.Ok(o.written, label + ": WriteFolder writes: " + o.error);
            t.Eq(o.files, want, label + ": WriteFolder, at the packages' paths");
            t.Ok(o.exported, label + ": the export writes: " + o.message);
            t.Eq(o.export_files, want, label + ": the export, at the packages' paths");
        });
    }
    return out;
}
