// Every request OWClient's read and write calls make, held to keel's own document, and every key the client reads held
// to what keel serves. The client tests beside this one assert what the client SENDS, which cannot catch a client that
// sends the wrong thing consistently; this asserts what keel SERVES: the path is one keel has, the method one it takes
// there, every query parameter and header sent one keel declares on that operation, no body on a read or a delete and a
// JSON object on every other write, every body key one keel declares there (or one its body_patterns allow at the top
// level), a bulk item's element as its type's create; the other way round, every key the client's answers read is one
// keel's answer declares, every field of the element bodies the core's readers and the plugin's structs read
// (schema.json's base and the type's own, OWLens::FieldsOf) is one keel serves on a list row and a get, every error
// code an OWApiError helper names is one keel lists, and every key keel's error envelope declares is one OWApiError
// reads, or is named with why it does not. The checks are the Unity SDK's OWWireContractTests, those that
// apply to these calls, as the Godot SDK's test_client_wire.gd ports them.
//
// The fixture is keel's published document as the Unity SDK's tools/refresh_wire.py reduces it, vendored byte for byte
// from unity-sdk (Packages/com.onlyworlds.sdk/Tests/Editor/Fixtures/wire/keel-wire.json at 0be7b6e; fetched
// 2026-12-24T08:06+00:00 from https://www.onlyworlds.com/api/v2/openapi.json): tests/data/keel-wire.json,
// sha256 5b133561d71c5d14ce5cb39d97d9b9643b3e239e7b950d297e14a2b0e06f860c, checked below. A trailing slash is ignored
// when matching (keel serves both spellings). Answer keys go one level down there: data[].name, world.id.

#include "ow_test.h"
#include "fake_transport.h"
#include "sha256.h"

#include "OWCharter.h"
#include "OWClient.h"
#include "OWFiles.h"
#include "OWJoin.h"
#include "OWJson.h"
#include "OWLens.h"

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;
using owtest::P;

namespace {

const char* const WireSha256 = "5b133561d71c5d14ce5cb39d97d9b9643b3e239e7b950d297e14a2b0e06f860c";
const std::string Base = "https://example.test/api/v2";

std::string WirePath() { return P().root + "/tests/data/keel-wire.json"; }

const OWJsonValue& Wire() {
    static const OWJsonValue doc = [] {
        OWBytes bytes;
        OWFiles::Read(WirePath(), bytes);
        return OWJson::Parse(bytes).value;
    }();
    return doc;
}

// Never a declared parameter in OpenAPI: a body's media type.
const std::set<std::string> Undeclarable = {"content-type"};

// Keys the client or the core's readers read that keel does not serve on that answer, on purpose, each with why. Each
// must stay absent from the document: when keel starts serving one, drop it here.
const std::map<std::string, std::string> NotServed = {
    {"world", "schema.json's base field (the folder format carries it); keel names an element's world by the key, and "
              "serves no world key on the body"},
};

// Keys a join model reads that keel does not serve on that answer, on purpose, each with why (the path, then the key).
const std::map<std::string, std::string> JoinNotServed = {
    {"/api/v2/join/preview world.id", "OWJoinWorld is shared with OWJoined, whose world carries the id; a preview's "
                                      "never does (the code is unspent)"},
};

// Codes a helper names that keel's document does not list yet, each with why. Each must stay unlisted.
const std::map<std::string, std::string> Reserved = {
    {"world_gone", "OWApiError::IsAuthError names it as reserved, as the Unity and TypeScript SDKs do (keel has no "
                   "world_gone row yet)"},
};

// The error envelope's keys OWApiError reads, each with what surfaces it. Every one is driven through
// OWApiError::FromResponse below, so a key named here that the code does not read fails. A bulk slot's error is an
// OWApiError made the same way, so it reads them too. (The plugin's FOWApiError copies from the core's; what it
// carries is its own tests'.)
const std::map<std::string, std::string> ErrorKeysRead = {
    {"type", "OWApiError::type"},
    {"code", "OWApiError::code"},
    {"message", "OWApiError::message"},
    {"param", "OWApiError::param"},
    {"doc_url", "OWApiError::doc_url"},
    {"reason", "OWApiError::ResyncReason()"},
    {"limit", "OWApiError::Limit()"},
    {"target_type", "OWApiError::LinkTarget()->type"},
    {"target_id", "OWApiError::LinkTarget()->id"},
    {"unknown_fields", "OWApiError::FieldsRefusal()->unknown_fields"},
    {"types_with_field", "OWApiError::FieldsRefusal()->types_with_field"},
    {"allowed_fields", "OWApiError::FieldsRefusal()->allowed_fields"},
};

// Keys keel's error envelope declares that OWApiError does not read, each with why. Each must stay declared: when keel
// drops one, drop it here; when the client reads one, move it to ErrorKeysRead.
// Why this SDK does not read an AI use's refused answers (the TypeScript and Unity SDKs read them as refusals).
const char* const NoAiCall = "only a 422 answer_not_parsed carries refusals, and only the AI uses (POST /account/ai/lens, "
                             "/account/ai/subs-captain) answer it; this SDK makes no AI call";
const std::map<std::string, std::string> ErrorKeysNotRead = {
    {"refusals", NoAiCall},
    {"refusals[].word", NoAiCall},
    {"refusals[].stop_reason", NoAiCall},
    {"refusals[].output_tokens", NoAiCall},
};

std::string Lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

std::vector<std::string> Strings(const OWJsonValue* list) {
    std::vector<std::string> out;
    if (list && list->IsArray())
        for (const OWJsonValue& v : list->Items()) out.push_back(v.Text());
    return out;
}
bool Has(const std::vector<std::string>& list, const std::string& s) {
    return std::find(list.begin(), list.end(), s) != list.end();
}
std::string Joined(const std::vector<std::string>& list) {
    std::string out;
    for (const std::string& s : list) out += (out.empty() ? "" : ", ") + s;
    return out;
}

std::string Decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            out.push_back(static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16)));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

// The document's spelling of a request's path: /api/v2 and the path under Base, without its query or a trailing slash.
std::string KeelPath(const OWRequest& r) {
    std::string path = r.url.substr(0, r.url.find('?'));
    path = path.substr(std::min(path.size(), Base.size()));
    while (!path.empty() && path.back() == '/') path.pop_back();
    return "/api/v2" + path;
}

bool EndsWith(const std::string& s, const std::string& end) {
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

std::vector<std::string> Segments(const std::string& path) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= path.size()) {
        size_t slash = path.find('/', start);
        out.push_back(path.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return out;
}

// A document path matches when each of its segments does: {name} any one segment, anything else itself.
bool Matches(const std::string& pattern, const std::string& path) {
    std::vector<std::string> a = Segments(pattern), b = Segments(path);
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        bool param = a[i].size() > 2 && a[i].front() == '{' && a[i].back() == '}';
        if (param ? b[i].empty() : a[i] != b[i]) return false;
    }
    return true;
}

// The operation keel serves for this request, or nullptr and why not.
const OWJsonValue* Find(const OWRequest& r, std::string* why) {
    std::string path = KeelPath(r);
    const OWJsonValue* paths = Wire().Find("paths");
    if (!paths) {
        *why = "the fixture has no paths";
        return nullptr;
    }
    for (size_t i = 0; i < paths->Size(); ++i) {
        if (!Matches(paths->Keys()[i], path)) continue;
        const OWJsonValue* op = paths->Items()[i].Find(r.method);
        *why = op ? "" : "keel serves " + paths->Keys()[i] + " but not " + r.method + " there";
        return op;
    }
    *why = "keel serves no path matching " + path;
    return nullptr;
}

const OWJsonValue* Op(const std::string& path, const char* method) {
    const OWJsonValue* p = Wire().Find("paths") ? Wire().Find("paths")->Find(path) : nullptr;
    return p ? p->Find(method) : nullptr;
}
std::vector<std::string> Response(const std::string& path, const char* method) {
    const OWJsonValue* op = Op(path, method);
    return Strings(op ? op->Find("response") : nullptr);
}
// The answer's keys one level down under `prefix` ("data[].", "reading_aids."), not further.
std::vector<std::string> Below(const std::vector<std::string>& keys, const std::string& prefix) {
    std::vector<std::string> out;
    for (const std::string& k : keys) {
        if (k.rfind(prefix, 0) != 0) continue;
        std::string rest = k.substr(prefix.size());
        if (rest.find('.') == std::string::npos && rest.find("[]") == std::string::npos) out.push_back(rest);
    }
    return out;
}
std::vector<std::string> Top(const std::vector<std::string>& keys) { return Below(keys, ""); }

// Every option of the backlinks at once (as npm's wire check drives it), so each query parameter is judged.
OWBacklinksOptions BacklinksEveryOption() {
    OWBacklinksOptions o;
    o.source_type = "character";
    o.field = "location";
    o.fields = {"name"};
    o.limit = 1;
    o.cursor = "c";
    o.view_as = "public";
    return o;
}

// Every key of the draught's policy at once (as npm's wire check drives it), so each query parameter is judged.
OWDraughtPolicy DraughtEveryKey() {
    OWDraughtPolicy o;
    o.components = {"self", "events"};
    o.mode = "act";
    o.as_of = 300;
    o.undated = "exclude";
    o.since = "c";
    o.budget = 5;
    o.depth = 1;
    o.compact = true;
    o.lens = "l1";
    return o;
}

// Each type's backlinks route in keel's document.
std::vector<std::string> BacklinksRoutes() {
    std::vector<std::string> out;
    if (const OWJsonValue* paths = Wire().Find("paths"))
        for (const std::string& k : paths->Keys()) {
            const std::string end = "/{id}/backlinks";
            if (k.size() > end.size() && k.compare(k.size() - end.size(), end.size(), end) == 0) out.push_back(k);
        }
    return out;
}

template <typename T>
OWHandler<T> Ignore() {
    return [](OWReply<T>) {};
}

OWJsonValue Json(std::string_view text) { return OWJson::Parse(text).value; }

// Every write, every option given, with bodies that hold each kind of key a write cleans or keeps: 7 requests.
void Writes(OWClient& c, FakeTransport& fake) {
    fake.body = "{}";
    c.Create("character",
             Json("{\"name\":\"Ana\",\"world\":\"w1\",\"created_at\":\"t\",\"background\":null,\"x_tool\":1}"), {},
             Ignore<OWJsonValue>());
    OWCreateOptions keyed;
    keyed.idempotency_key = "k1";
    c.Create("character", Json("{\"name\":\"Ana\"}"), keyed, Ignore<OWJsonValue>());
    c.Upsert("character", "c1",
             Json("{\"id\":\"c1\",\"name\":\"Ana\",\"type\":\"character\",\"change_seq\":4,\"friends\":[\"c2\"],"
                  "\"birthplace\":null,\"level\":3}"),
             Ignore<OWJsonValue>());
    OWWriteOptions when;
    when.if_match = 4;
    c.Patch("character", "c1", Json("{\"name\":\"Bo\",\"birthplace\":\"l1\"}"), when, Ignore<OWJsonValue>());
    c.Delete("character", "c1", when, Ignore<OWJsonValue>());
    OWLinkEdit edit;
    edit.add = std::vector<std::string>{"c2"};
    edit.remove = std::vector<std::string>{"c3"};
    c.EditLinks("character", "c1", "friends", edit, when, Ignore<OWJsonValue>());
    fake.body = "{\"errors\":false,\"items\":[]}";
    OWBulkOptions bulk;
    bulk.atomic = true;
    bulk.idempotency_key = "k2";
    bulk.create_only = true;
    c.Bulk({{"character", Json("{\"name\":\"A\",\"updated_at\":\"t\"}")},
            {"location", Json("{\"name\":\"Port\",\"parent_location\":null}")}},
           bulk, Ignore<OWBulkResult>());
    fake.body = "{}";
}

// Every proposal call, every option given, the queue's two lists with a tag: 9 requests on a world key, 4 of them with a
// body (a propose, a decline with its reason, two reviews).
void Proposals(OWClient& c, FakeTransport& fake) {
    fake.body = "{}";
    OWProposeOptions keyed;
    keyed.expires = "2026-12-21T00:00:00Z";
    keyed.idempotency_key = "k3";
    c.Propose("character", "c1", Json("{\"name\":\"Bo\",\"world\":\"w1\",\"x_tool\":1}"), "a source", keyed,
              Ignore<OWProposal>());
    OWProposalQuery every;
    every.state = "all";
    every.since = "2026-10-22T00:00:00Z";
    every.limit = 5;
    every.cursor = "c";
    every.if_none_match = "W/\"t:1\"";
    fake.body = "{\"data\":[],\"has_more\":false}";
    c.ListProposals("character", "c1", every, Ignore<OWProposalPage>());
    every.element = "c1";
    c.WorldProposals(every, Ignore<OWProposalPage>());
    fake.body = "{}";
    c.AcceptProposal("character", "c1", "p1", Ignore<OWProposalAccepted>());
    c.DeclineProposal("character", "c1", "p1", std::string("not canon"), Ignore<OWProposal>());
    c.DeclineProposal("character", "c1", "p1", std::nullopt, Ignore<OWProposal>());
    c.WithdrawProposal("character", "c1", "p1", Ignore<OWJsonValue>());
    c.ReviewNewElement("character", "c1", OWReviewed::Accept, std::nullopt, Ignore<OWReviewed>());
    c.ReviewNewElement("character", "c1", OWReviewed::Decline, std::string("not canon"), Ignore<OWReviewed>());
}

// The upload host's address in the recording: its requests are the host's, judged by HostRecord's test, not keel's.
const std::string Host = "https://upload.example.test/v1/";

// Every image and file call, every option given: 10 requests to keel on a world key (the two tickets twice, a ticket
// step of an upload or a removal each), 4 of them with a body (the removal ticket twice, the file ticket twice), and 3
// to the upload host. One body answers every step: a ticket's keys beside a list's.
void Files(OWClient& c, FakeTransport& fake) {
    fake.body = "{\"ticket\":\"t.sig\",\"upload_url\":\"" + Host + "upload\",\"remove_url\":\"" + Host +
                "remove\",\"max_bytes\":100,\"data\":[]}";
    c.CreateMediaTicket(Ignore<OWMediaTicket>());
    OWUploadImageOptions image;
    image.key = "u/w1/x.png";
    c.UploadImage(OWBytes{0x89, 0x50}, image, Ignore<OWUploadedImage>());
    c.CreateRemovalTicket("https://media.example.test/u/w1/x.png", Ignore<OWRemovalTicket>());
    c.RemoveImage("u/w1/x.png", std::nullopt, Ignore<OWRemovedImage>());
    c.ListFiles("character", "c1", Ignore<std::vector<OWFileRow>>());
    c.WorldFiles(Ignore<OWWorldFiles>());
    OWFileTicketRequest ticket;
    ticket.name = "notes.md";
    ticket.kind = "md";
    ticket.size = 3;
    ticket.label = "description";
    c.CreateFileTicket("character", "c1", ticket, Ignore<OWFileTicket>());
    OWUploadFileOptions file;
    file.name = "notes.md";
    file.label = "description";
    c.UploadFile("character", "c1", OWBytes{'a', 'b', 'c'}, file, Ignore<OWUploadedFile>());
    c.FileDownloadLink("character", "c1", "f1", Ignore<OWFileDownload>());
    c.RemoveFile("character", "c1", "f1", Ignore<OWJsonValue>());
    fake.body = "{}";
}

// A GET /world body as keel's document serves it, every top-level key (null), with an id and an extension key: what a
// game hands back to PatchWorld after a read.
OWJsonValue WorldReadBody() {
    OWJsonValue body = OWJsonValue::Object();
    for (const std::string& key : Top(Response("/api/v2/world", "GET"))) body.Set(key, OWJsonValue::Null());
    body.Set("id", OWJsonValue::String("w"));
    body.Set("x_names", OWJsonValue::Null());
    return body;
}

// Every request the recording made, keel's and the upload host's.
const std::vector<OWRequest>& RecordAll();

// Every read call and every write, every option given, on each credential: keel's requests, which the checks below
// judge. An agent seat's client reads too, so a declaration sent on a read would be seen. The upload host's requests
// are left out: keel's document does not describe that host.
const std::vector<OWRequest>& Record() {
    static const std::vector<OWRequest> calls = [] {
        std::vector<OWRequest> keel;
        for (const OWRequest& r : RecordAll())
            if (r.url.rfind(Host, 0) != 0) keel.push_back(r);
        return keel;
    }();
    return calls;
}

// The upload host's requests alone.
const std::vector<OWRequest>& HostRecord() {
    static const std::vector<OWRequest> calls = [] {
        std::vector<OWRequest> host;
        for (const OWRequest& r : RecordAll())
            if (r.url.rfind(Host, 0) == 0) host.push_back(r);
        return host;
    }();
    return calls;
}

const std::vector<OWRequest>& RecordAll() {
    static const std::vector<OWRequest> calls = [] {
        auto fake = std::make_shared<FakeTransport>();
        auto make = [&](const std::string& key, const std::string& pin, std::optional<std::string> world,
                        bool agent = false) {
            OWClientConfig config;
            config.api_key = key;
            config.api_pin = pin;
            config.world = std::move(world);
            config.base_url = Base;
            config.transport = fake;
            if (agent) {
                config.agent = true;
                config.client = "wire-test";
            }
            return std::make_unique<OWClient>(std::move(config));
        };
        OWListOptions every;
        every.limit = 5;
        every.cursor = "c";
        every.fields = {"name"};
        every.name = "n";
        every.name_contains = "m";
        every.supertype = "s";
        every.subtype = "u";
        every.expand = {"friends"};
        every.ids = {"c1", "c2"};
        every.created_by = "owner";
        every.view_as = "public";
        // Single-link filters: each field must be one keel declares on that list operation.
        OWListOptions filtered;
        filtered.filter = {{"parent_location", "p1"}, {"zone", ""}};
        OWListOptions walk;
        walk.supertype = "s";
        OWGetOptions get;
        get.expand = {"friends"};
        get.fields = {"name"};
        get.view_as = "public";
        OWChangesOptions feed;
        feed.since = "4:069620b9-0794-708d-8000-42b0ea685f38";
        feed.after = "2026-10-22T00:00:00Z";
        OWChangesOptions kept;
        kept.since = OWKept::Place;
        for (auto [key, pin] : std::vector<std::pair<std::string, std::string>>{
                 {"ow_w_test", "0000"}, {"0123456789", "0000"}, {"ow_r_test", ""}, {"ow_w_seat", "ow_s_x"}}) {
            auto c = make(key, pin, std::nullopt, key == "ow_w_seat");
            Writes(*c, *fake);
            c->PatchWorld(WorldReadBody(), Ignore<OWJsonValue>());  // a world read handed back whole
            Proposals(*c, *fake);
            Files(*c, *fake);
            fake->body = "{}";
            c->Health(Ignore<OWJsonValue>());
            c->GetWorld(Ignore<OWJsonValue>());
            c->Me(Ignore<OWJsonValue>());
            c->Members(Ignore<OWJsonValue>());
            fake->body = "{\"data\":[],\"has_more\":false}";
            c->List("character", every, Ignore<OWPage>());
            c->List("location", filtered, Ignore<OWPage>());
            c->ListAll("location", walk, Ignore<std::vector<OWJsonValue>>());
            fake->body = "{}";
            c->Get("character", "c1", {}, Ignore<OWJsonValue>());
            c->Get("character", "c1", get, Ignore<OWJsonValue>());
            // What links to an element, bare and with every option, so each query parameter is checked.
            fake->body = "{\"data\":[],\"has_more\":false}";
            c->Backlinks("location", "l1", {}, Ignore<OWBacklinks>());
            c->Backlinks("location", "l1", BacklinksEveryOption(), Ignore<OWBacklinks>());
            // What one Character knows, bare and with every key of its policy.
            fake->body = "{}";
            c->Draught("c1", {}, Ignore<OWJsonValue>());
            c->Draught("c1", DraughtEveryKey(), Ignore<OWJsonValue>());
            fake->body = "{\"changes\":[],\"has_more\":false,\"head\":0,\"cursor\":\"0\"}";
            c->Changes(feed, Ignore<OWChangesPage>());
            c->Changes(kept, Ignore<OWChangesPage>());  // a walk from the kept place: since=kept
            fake->body = "{\"moved\":true,\"why\":null,\"kept_cursor\":\"c\"}";
            c->KeepMyPlace("c", Ignore<OWKeptMove>());
            fake->body = "{\"changes\":[],\"has_more\":false,\"head\":0,\"cursor\":\"0\"}";
            fake->headers = {{"etag", "W/\"0:-\""}};
            c->ChangesHead(Ignore<OWChangesPage>());
            c->ChangesHead(Ignore<OWChangesPage>());  // sends If-None-Match
            fake->headers = {};
        }
        // The world reads an account token, or no key, sends with a world: world= beside each read's own query.
        for (const std::string& key : {std::string("ow_a_test"), std::string("")}) {
            auto c = make(key, "0000", "w1");
            fake->body = "{}";
            c->Health(Ignore<OWJsonValue>());
            c->GetWorld(Ignore<OWJsonValue>());
            c->Get("character", "c1", get, Ignore<OWJsonValue>());
            c->Members(Ignore<OWJsonValue>());  // the account token's; the keyless client's is refused, nothing sent
            fake->body = "{\"changes\":[],\"has_more\":false,\"head\":0,\"cursor\":\"0\"}";
            c->Changes(feed, Ignore<OWChangesPage>());  // the feed, likewise the account token's alone
            c->ChangesHead(Ignore<OWChangesPage>());
            fake->body = "{\"data\":[],\"has_more\":false}";
            OWListOptions one = every;
            one.ids = {"c1"};
            c->List("character", one, Ignore<OWPage>());
            OWListOptions parent;
            parent.filter = {{"parent_location", "p1"}};
            c->List("location", parent, Ignore<OWPage>());
            c->Backlinks("location", "l1", BacklinksEveryOption(), Ignore<OWBacklinks>());
            fake->body = "{}";
            c->Draught("c1", DraughtEveryKey(), Ignore<OWJsonValue>());
            Writes(*c, *fake);     // refused, nothing sent: neither writes
            Proposals(*c, *fake);  // refused, nothing sent: neither proposes nor reads the queue
            Files(*c, *fake);      // refused, nothing sent: neither asks for a ticket nor reads a file
            c->KeepMyPlace("c", Ignore<OWKeptMove>());  // refused, nothing sent: neither keeps a place
            c->PatchWorld(Json("{\"name\":\"W\"}"), Ignore<OWJsonValue>());  // refused, nothing sent: a world key's call
            // A new world on the account, every option given: the account token's; the keyless client's is refused.
            OWCreateAccountWorldOptions world;
            world.pin = "4821";
            world.key_name = "k";
            world.source = Json("{\"server\":\"s\",\"world\":\"w0\",\"at\":\"t\"}");
            world.producer = Json("{\"tool\":\"my-game\",\"version\":\"1\",\"input\":\"folder\"}");
            c->CreateAccountWorld("W", world, Ignore<OWAccountWorldCreated>());
        }
        // Joining is keyless, so it is not on the client; the same transport records it. The redeem passes every
        // option. A person's join goes on an account token.
        fake->body = "{}";
        OWJoinConfig where;
        where.transport = fake;
        where.base_url = Base;
        OWJoin::Preview("ow_j_x", where, Ignore<OWJoinPreview>());
        OWRedeemOptions all;
        all.name = "N";
        all.agent_name = "A";
        all.character = "c1";
        OWJoin::Redeem("ow_j_x", all, where, Ignore<OWJoined>());
        make("ow_a_test", "0000", std::nullopt)->AcceptJoin("ow_j_x", Ignore<OWJoinedMembership>());
        return fake->calls;
    }();
    return calls;
}

}  // namespace

OW_TEST(client_wire_the_fixture_is_the_vendored_bytes) {
    OWBytes bytes;
    t.Ok(OWFiles::Read(WirePath(), bytes), "tests/data/keel-wire.json is there");
    t.Eq(owtest::Sha256Hex(bytes.data(), bytes.size()), WireSha256, "unity-sdk 0be7b6e's copy, byte for byte");
    const OWJsonValue* fetched = Wire().Find("fetched");
    t.Eq(fetched ? fetched->Text() : "", "2026-12-24T08:06+00:00", "");
    const OWJsonValue* paths = Wire().Find("paths");
    t.Ok(paths && paths->Size() > 300, "the document read whole");
}

OW_TEST(client_wire_every_call_hits_a_path_and_method_keel_serves) {
    for (const OWRequest& call : Record()) {
        std::string why;
        t.Ok(Find(call, &why) != nullptr, call.method + " " + call.url + ": " + why);
    }
}

OW_TEST(client_wire_every_query_parameter_is_one_keel_declares) {
    for (const OWRequest& call : Record()) {
        std::string why;
        const OWJsonValue* op = Find(call, &why);
        size_t q = call.url.find('?');
        if (!op || q == std::string::npos) continue;
        std::vector<std::string> declared = Strings(op->Find("query"));
        std::string query = call.url.substr(q + 1);
        size_t start = 0;
        while (start <= query.size()) {
            size_t amp = query.find('&', start);
            std::string pair = query.substr(start, amp == std::string::npos ? std::string::npos : amp - start);
            std::string name = Decode(pair.substr(0, pair.find('=')));
            t.Ok(Has(declared, name), call.method + " " + call.url + ": '" + name +
                                          "' is not a query parameter keel declares there (" + Joined(declared) + ")");
            if (amp == std::string::npos) break;
            start = amp + 1;
        }
    }
}

OW_TEST(client_wire_every_header_is_one_keel_declares) {
    std::set<std::string> auth;
    for (const std::string& h : Strings(Wire().Find("auth_headers"))) auth.insert(Lower(h));
    t.Ok(auth.count("api-key") && auth.count("api-pin") && auth.count("authorization"), "the auth headers read");
    for (const OWRequest& call : Record()) {
        std::string why;
        const OWJsonValue* op = Find(call, &why);
        if (!op) continue;
        std::set<std::string> declared;
        for (const std::string& h : Strings(op->Find("header"))) declared.insert(Lower(h));
        for (auto& [name, value] : call.headers) {
            std::string n = Lower(name);
            t.Ok(auth.count(n) || declared.count(n) || Undeclarable.count(n),
                 call.method + " " + call.url + ": header '" + name + "' is not one keel declares there");
        }
    }
}

// The other way from the check above (the TypeScript SDK's wire check, 058a95a): every request the agent seat's client
// sends to an operation keel's document declares X-OW-Agent on carries it, read per operation from the document, so a
// hand list of the writes cannot miss one. Propose, accept and review went without it after keel declared it there
// (2026-12-05). An operation that declares none must not gain it: the check above holds that. The agent client is the
// recording's one with the key ow_w_seat.
OW_TEST(client_wire_an_agent_client_sends_x_ow_agent_wherever_keel_declares_it) {
    const OWJsonValue* paths = Wire().Find("paths");
    t.Ok(paths != nullptr, "the document's paths");
    if (!paths) return;
    std::set<std::string> held, missed;
    for (const OWRequest& call : Record()) {
        const std::string* key = call.Header("API-Key");
        if (!key || *key != "ow_w_seat") continue;
        const std::string path = KeelPath(call);
        for (size_t i = 0; i < paths->Size(); ++i) {
            if (!Matches(paths->Keys()[i], path)) continue;
            const OWJsonValue* op = paths->Items()[i].Find(call.method);
            bool declared = false;
            for (const std::string& h : Strings(op ? op->Find("header") : nullptr))
                if (Lower(h) == "x-ow-agent") declared = true;
            if (declared) (call.Header("X-OW-Agent") ? held : missed).insert(call.method + " " + paths->Keys()[i]);
            break;
        }
    }
    for (const std::string& operation : missed)
        t.Fail(operation + ": keel declares X-OW-Agent there, and an agent client did not send it");
    // The check must have held something: the agent client reached operations keel declares the header on, the three of
    // them this client has (it has no hide or unhide) among them.
    for (const char* operation : {"POST /api/v2/character/{id}/proposals", "POST /api/v2/character/{id}/proposals/{pid}/accept",
                                  "POST /api/v2/character/{id}/review"})
        t.Ok(held.count(operation) == 1, std::string(operation) + " on the agent client is judged");
    std::string names;
    for (const std::string& operation : held) names += (names.empty() ? "" : ", ") + operation;
    t.Eq(held.size(), size_t(10), "the operations keel declares X-OW-Agent on that the agent client reaches: " + names);
}

OW_TEST(client_wire_no_read_sends_a_body_and_every_write_body_is_a_json_object) {
    size_t bodiless = 0;
    for (const OWRequest& call : Record()) {
        std::string label = call.method + " " + call.url;
        std::string why;
        const OWJsonValue* op = Find(call, &why);
        // A write may go with no body where keel declares none (an accept), or where keel's page makes it optional (a
        // decline's reason: proposals.md, "Accept, decline, withdraw"); a body it does send is still a JSON object.
        bool may_go_bare = op && (!op->Find("body") || EndsWith(KeelPath(call), "/decline"));
        if (call.method == "GET" || call.method == "DELETE" || (may_go_bare && !call.body)) {
            t.Ok(!call.body.has_value(), label);
            t.Ok(call.Header("Content-Type") == nullptr, label + ": no body, no media type");
            if (call.method != "GET" && call.method != "DELETE") ++bodiless;
            continue;
        }
        t.Ok(op == nullptr || op->Find("body") != nullptr, label + ": a body where keel declares none");
        OWJsonParseResult parsed = OWJson::Parse(call.body.value_or(""));
        t.Ok(parsed.ok && parsed.value.IsObject(), label + ": a JSON object");
        t.Eq(call.Header("Content-Type") ? *call.Header("Content-Type") : std::string(), "application/json", label);
    }
    t.Eq(bodiless, size_t(4 * (2 + 2)),
         "an accept, a decline without a reason and the two image tickets on each world key go bare, nothing else");
}

namespace {

// The body keys keel declares on an operation: the top-level ones, or those under `prefix` ("items[].").
std::vector<std::string> DeclaredBody(const OWJsonValue& op, const std::string& prefix = "") {
    return Below(Strings(op.Find("body")), prefix);
}
// A top-level key keel's request schema allows by pattern (body_patterns: its extension keys), never a nested one.
bool MatchesAPattern(const std::string& key, const OWJsonValue& op) {
    for (const std::string& p : Strings(op.Find("body_patterns")))
        if (std::regex_search(key, std::regex(p))) return true;
    return false;
}
// The keys of `body` that are neither declared nor allowed by the operation's patterns (none for a nested object).
std::string Undeclared(const OWJsonValue& body, const std::vector<std::string>& declared, const OWJsonValue* op) {
    std::string out;
    for (const std::string& k : body.Keys())
        if (!Has(declared, k) && !(op && MatchesAPattern(k, *op))) out += (out.empty() ? "" : ", ") + k;
    return out;
}

}  // namespace

OW_TEST(client_wire_every_body_key_is_one_keel_declares) {
    const OWJsonValue* paths = Wire().Find("paths");
    size_t checked = 0;
    for (const OWRequest& call : Record()) {
        if (!call.body) continue;
        std::string why;
        const OWJsonValue* op = Find(call, &why);
        if (!op) continue;
        std::string label = call.method + " " + KeelPath(call);
        t.Ok(op->Find("body") && op->Find("body")->IsArray(), label + ": keel declares a JSON body there");
        OWJsonValue body = OWJson::Parse(*call.body).value;
        t.Eq(Undeclared(body, DeclaredBody(*op), op), "", label + ": every key one keel declares on the body");
        ++checked;
        const OWJsonValue* items = body.Find("items");
        if (!items) continue;
        for (const OWJsonValue& item : items->Items()) {
            t.Eq(Undeclared(item, DeclaredBody(*op, "items[]."), nullptr), "", label + ": an item's keys");
            std::string type = item.Find("type") ? item.Find("type")->Text() : "";
            const OWJsonValue* path = paths ? paths->Find("/api/v2/" + type) : nullptr;
            const OWJsonValue* create = path ? path->Find("POST") : nullptr;
            t.Ok(create != nullptr, label + ": keel creates a " + type);
            const OWJsonValue* element = item.Find("element");
            if (!create || !element) continue;
            t.Eq(Undeclared(*element, DeclaredBody(*create), create), "",
                 label + ": a " + type + " item's element, every key one POST /" + type + "/ declares");
            ++checked;
        }
    }
    t.Eq(checked, size_t(4 * (8 + 2 + 4 + 4) + 4),
         "eight bodies (the kept place's and the world's settings among them), two bulk items, four proposal bodies and "
         "four ticket bodies on each world key, the three joins and a new world on the account token");
}

OW_TEST(client_wire_the_recording_covers_every_read_and_write) {
    // An empty recording would pass the checks above with nothing checked.
    const std::vector<OWRequest>& calls = Record();
    t.Eq(calls.size(), size_t(4 * (17 + 9 + 9 + 10) + 11 + 7 + 3),
         "17 reads (two backlinks, two draughts, a walk from the kept place), 9 writes (the kept place moved, the world's "
         "settings), 9 proposal calls and 10 image and file calls on each world key (ListAll one page), 10 reads on an "
         "account token and its new world, 7 on no key (its roster and feed refused); neither writes, keeps a place, "
         "proposes, asks for a ticket nor changes the world's settings; the keyless preview and redeem, and a person's "
         "join on an account token");
    std::set<std::string> paths;
    size_t world = 0, agent_pin_reads = 0;
    bool tag = false, pin = false, bearer = false, head = false, after = false, kept = false;
    for (const OWRequest& c : calls) {
        paths.insert(c.method + " " + KeelPath(c));
        if (c.url.find("world=") != std::string::npos) ++world;
        tag = tag || c.Header("If-None-Match");
        pin = pin || c.Header("API-Pin");
        bearer = bearer || c.Header("Authorization");
        head = head || c.url.find("head=true") != std::string::npos;
        after = after || c.url.find("after=") != std::string::npos;
        kept = kept || c.url.find("since=kept") != std::string::npos;
        if (c.method == "GET" && c.Header("API-Pin") && c.Header("API-Key") && *c.Header("API-Key") == "ow_w_seat")
            ++agent_pin_reads;
    }
    for (const char* p : {"GET /api/v2/health", "GET /api/v2/world", "GET /api/v2/me", "GET /api/v2/members",
                          "GET /api/v2/character", "GET /api/v2/location", "GET /api/v2/character/c1",
                          "GET /api/v2/changes", "POST /api/v2/character", "PUT /api/v2/character/c1",
                          "PATCH /api/v2/character/c1", "DELETE /api/v2/character/c1",
                          "POST /api/v2/character/c1/links/friends", "POST /api/v2/bulk", "POST /api/v2/join/preview",
                          "POST /api/v2/join", "POST /api/v2/account/join", "POST /api/v2/character/c1/proposals",
                          "GET /api/v2/character/c1/proposals", "GET /api/v2/world/proposals",
                          "POST /api/v2/character/c1/proposals/p1/accept", "POST /api/v2/character/c1/proposals/p1/decline",
                          "DELETE /api/v2/character/c1/proposals/p1", "POST /api/v2/character/c1/review",
                          "POST /api/v2/media/ticket", "POST /api/v2/media/remove-ticket",
                          "GET /api/v2/character/c1/files", "GET /api/v2/world/files",
                          "POST /api/v2/character/c1/files",
                          "GET /api/v2/character/c1/files/f1/download", "DELETE /api/v2/character/c1/files/f1",
                          "GET /api/v2/location/l1/backlinks", "POST /api/v2/me/kept",
                          "GET /api/v2/character/c1/context", "PATCH /api/v2/world", "POST /api/v2/account/worlds"})
        t.Ok(paths.count(p) == 1, std::string(p) + " is recorded");
    for (const char* h : {"If-Match", "Idempotency-Key", "X-OW-Client", "X-OW-Agent", "Content-Type"})
        t.Ok(std::any_of(calls.begin(), calls.end(), [&](const OWRequest& c) { return c.Header(h) != nullptr; }),
             std::string(h) + " is recorded");
    t.Eq(agent_pin_reads, size_t(1), "the agent seat reads too (its /me alone with the PIN)");
    t.Eq(world, size_t(15), "the world reads of an account token (its roster and feed among them) and of no key");
    t.Ok(tag, "a tip read with a tag is recorded");
    t.Ok(pin, "a PIN is recorded");
    t.Ok(bearer, "a Bearer is recorded");
    t.Ok(head, "a tip read is recorded");
    t.Ok(after, "a feed page's after is recorded");
    t.Ok(kept, "a walk from the kept place is recorded");
    size_t create_only = 0;
    for (const OWRequest& c : calls) {
        if (c.method != "POST" || KeelPath(c) != "/api/v2/bulk" || !c.body) continue;
        const OWJsonValue* v = Json(*c.body).Find("create_only");
        if (v && v->IsBool() && v->AsBool()) ++create_only;
    }
    t.Eq(create_only, size_t(4), "a bulk write with create_only on each world key");
}

// The Unity SDK's wire vector (OWWireContractTests: a GET /world body handed back), the Python package's before it, as the
// Godot SDK ports it: a body holding every key keel serves on GET /world, handed to PatchWorld, sends only keys PATCH
// /world declares or its extension pattern takes, so the next read-only key keel adds to the World fails here, not as a
// game's 422.
OW_TEST(client_wire_a_world_read_handed_back_sends_only_what_patch_world_takes) {
    const OWJsonValue* patch = Op("/api/v2/world", "PATCH");
    t.Ok(patch && !Strings(patch->Find("body_patterns")).empty(), "keel's WorldPatch declares its extension keys by pattern");
    if (!patch) return;
    auto fake = std::make_shared<FakeTransport>();
    OWClientConfig config;
    config.api_key = "ow_w_test";
    config.api_pin = "0000";
    config.base_url = Base;
    config.transport = fake;
    OWClient(std::move(config)).PatchWorld(WorldReadBody(), Ignore<OWJsonValue>());
    t.Eq(fake->calls.size(), size_t(1), "sent");
    if (fake->calls.size() != 1) return;
    OWJsonValue sent = Json(fake->Last().body.value_or(""));
    t.Eq(Undeclared(sent, DeclaredBody(*patch), patch), "", "PatchWorld sends only what PATCH /world takes");
    t.Ok(sent.Find("name") && sent.Find("x_names"), "a settings key and an extension key are sent");
}

// The keys keel serves on a new world's answer, held to the members OWAccountWorldCreated reads them into (its
// OWAccountWorld row, member_role aside, which a world just made never has; `key`; each key's OWAccountWorldKey), so a key
// keel adds to the answer fails here and is read or named.
OW_TEST(client_wire_the_new_worlds_answer_is_the_keys_create_account_world_reads) {
    std::vector<std::string> served = Response("/api/v2/account/worlds", "POST");
    t.Ok(!served.empty(), "keel documents the answer");
    std::vector<std::string> top = Top(served), key_row = Below(served, "keys[].");
    std::sort(top.begin(), top.end());
    std::sort(key_row.begin(), key_row.end());
    t.Eq(Joined(top), std::string("id, key, keys, name, public_read, role"), "the row and the key");
    t.Eq(Joined(key_row), std::string("ended, last4, name, revoked, scope"), "each key's row");
}

// -- What the client and the readers read ----------------------------------------------------------------------------------

OW_TEST(client_wire_every_field_an_element_reader_reads_is_one_keel_serves) {
    OWBytes bytes;
    OWFiles::Read(P().root + "/codegen/schema-dist/schema.json", bytes);
    OWJsonValue schema = OWJson::Parse(bytes).value;
    std::vector<std::string> base;
    if (const OWJsonValue* b = schema.Find("base"); b && b->IsArray())
        for (const OWJsonValue& f : b->Items())
            if (const OWJsonValue* n = f.Find("name")) base.push_back(n->Text());
    t.Ok(Has(base, "id") && Has(base, "name"), "schema.json's base fields read");
    // What the core's readers read beside the schema's fields: the type (OWElement::Type), the server's stamps
    // (OWCharter's newest by created_at, OWLens's stub base).
    for (const char* k : {"type", "created_at", "updated_at", "change_seq"}) base.push_back(k);
    t.Eq(OWLens::TypeOrder().size(), size_t(22), "the 22 types");
    for (const std::string& type : OWLens::TypeOrder()) {
        std::vector<std::string> listed = Below(Response("/api/v2/" + type, "GET"), "data[].");
        std::vector<std::string> got = Top(Response("/api/v2/" + type + "/{id}", "GET"));
        t.Ok(!listed.empty() && !got.empty(), type + ": keel documents its list and its get");
        std::vector<std::string> keys = base;
        for (const auto& f : OWLens::FieldsOf(type)) keys.push_back(f.name);
        t.Ok(keys.size() > base.size(), type + ": its own fields read");
        for (const std::string& key : keys) {
            if (NotServed.count(key)) {
                t.Ok(!Has(listed, key) && !Has(got, key), type + "." + key + ": keel serves it now; drop it from NotServed");
                continue;
            }
            t.Ok(Has(listed, key), type + "." + key + " is not a key GET /" + type + "/ serves on a row");
            t.Ok(Has(got, key), type + "." + key + " is not a key GET /" + type + "/{id} serves");
        }
        std::vector<std::string> page = Response("/api/v2/" + type, "GET");
        for (const std::string& k : OWPage::Keys())
            t.Ok(Has(page, k), "OWPage reads " + k + ", which GET /" + type + "/ serves");
    }
}

OW_TEST(client_wire_the_backlinks_options_send_every_query_parameter_keel_declares_world_from_an_account_token_or_no_key) {
    // The six options are every key keel's document declares on the backlinks of each of the 22 types, but world: an
    // account token's or a keyless reader's world, sent beside them from those clients with a world, as the TypeScript
    // SDK's backlinks() sends it (4.235.0); a world key reads its own world and sends none. A key keel adds there fails
    // here: add it to OWBacklinksOptions.
    std::vector<std::string> routes = BacklinksRoutes();
    t.Eq(routes.size(), size_t(22), "keel serves the backlinks of each of the 22 types");
    const OWJsonValue* op = Op("/api/v2/location/{id}/backlinks", "GET");
    std::vector<std::string> declared = Strings(op ? op->Find("query") : nullptr);
    std::sort(declared.begin(), declared.end());
    for (const std::string& r : routes) {
        const OWJsonValue* o = Op(r, "GET");
        std::vector<std::string> q = Strings(o ? o->Find("query") : nullptr);
        std::sort(q.begin(), q.end());
        t.Eq(Joined(q), Joined(declared), r);
    }
    t.Ok(Has(declared, "world"), "keel declares world= on the backlinks");
    auto fake = std::make_shared<FakeTransport>();
    fake->body = "{\"data\":[],\"has_more\":false}";
    for (auto [key, world] : std::vector<std::pair<std::string, std::optional<std::string>>>{
             {"ow_w_test", std::nullopt}, {"ow_a_test", "w1"}, {"", "w1"}}) {
        OWClientConfig config;
        config.api_key = key;
        config.world = world;
        config.base_url = Base;
        config.transport = fake;
        OWClient(std::move(config)).Backlinks("location", "l1", BacklinksEveryOption(), Ignore<OWBacklinks>());
    }
    std::vector<std::vector<std::string>> sent;
    for (const OWRequest& r : fake->calls) {
        std::vector<std::string> names;
        std::string q = r.url.substr(r.url.find('?') + 1);
        size_t at = 0;
        while (true) {
            size_t amp = q.find('&', at);
            std::string pair = q.substr(at, amp == std::string::npos ? std::string::npos : amp - at);
            names.push_back(pair.substr(0, pair.find('=')));
            if (amp == std::string::npos) break;
            at = amp + 1;
        }
        sent.push_back(names);
    }
    t.Eq(sent.size(), size_t(3), "three requests");
    if (sent.size() != 3) return;
    t.Eq(Joined(sent[0]), std::string("source_type, field, fields, limit, cursor, as"),
         "a world key, in the TypeScript SDK's order");
    for (size_t i : {size_t(1), size_t(2)}) {
        std::sort(sent[i].begin(), sent[i].end());
        t.Eq(Joined(sent[i]), Joined(declared), "with a world (" + std::to_string(i) + ")");
    }
}

OW_TEST(client_wire_the_draught_policy_sends_every_query_parameter_keel_declares_world_from_an_account_token_or_no_key) {
    // The nine keys are every key keel's document declares on the draught, but world: an account token's or a keyless
    // reader's world, sent after them from those clients with a world, as the TypeScript SDK's draught() sends it; a
    // world key reads its own world and sends none. A key keel adds there fails here: add it to OWDraughtPolicy.
    const OWJsonValue* op = Op("/api/v2/character/{id}/context", "GET");
    t.Ok(op != nullptr, "keel serves the draught");
    std::vector<std::string> declared = Strings(op ? op->Find("query") : nullptr);
    std::sort(declared.begin(), declared.end());
    t.Ok(Has(declared, "world"), "keel declares world= on the draught");
    auto fake = std::make_shared<FakeTransport>();
    fake->body = "{}";
    for (auto [key, world] : std::vector<std::pair<std::string, std::optional<std::string>>>{
             {"ow_w_test", std::nullopt}, {"ow_a_test", "w1"}, {"", "w1"}}) {
        OWClientConfig config;
        config.api_key = key;
        config.world = world;
        config.base_url = Base;
        config.transport = fake;
        OWClient(std::move(config)).Draught("c1", DraughtEveryKey(), Ignore<OWJsonValue>());
    }
    std::vector<std::vector<std::string>> sent;
    for (const OWRequest& r : fake->calls) {
        std::vector<std::string> names;
        std::string q = r.url.substr(r.url.find('?') + 1);
        size_t at = 0;
        while (true) {
            size_t amp = q.find('&', at);
            std::string pair = q.substr(at, amp == std::string::npos ? std::string::npos : amp - at);
            names.push_back(pair.substr(0, pair.find('=')));
            if (amp == std::string::npos) break;
            at = amp + 1;
        }
        sent.push_back(names);
    }
    t.Eq(sent.size(), size_t(3), "three requests");
    if (sent.size() != 3) return;
    t.Eq(Joined(sent[0]), std::string("components, mode, as_of, undated, since, budget, depth, compact, lens"),
         "a world key, in the TypeScript SDK's order");
    for (size_t i : {size_t(1), size_t(2)}) {
        t.Eq(sent[i].empty() ? std::string() : sent[i].back(), std::string("world"), "world= last (" + std::to_string(i) + ")");
        std::sort(sent[i].begin(), sent[i].end());
        t.Eq(Joined(sent[i]), Joined(declared), "with a world, every key keel declares (" + std::to_string(i) + ")");
    }
}

OW_TEST(client_wire_the_backlinks_page_reads_every_key_keel_serves_and_no_other) {
    // A page's keys and a row's, held to each type's route both ways, as npm's wire check holds OwBacklinks and
    // OwBacklinkRow (4.235.0): a key keel adds, or one the client renames, fails here.
    std::vector<std::string> page = OWBacklinks::Keys();
    std::vector<std::string> row = OWBacklinkRow::Keys();
    std::sort(page.begin(), page.end());
    std::sort(row.begin(), row.end());
    for (const std::string& r : BacklinksRoutes()) {
        std::vector<std::string> served = Response(r, "GET");
        std::vector<std::string> top = Top(served);
        std::vector<std::string> rows = Below(served, "data[].");
        std::sort(top.begin(), top.end());
        std::sort(rows.begin(), rows.end());
        t.Eq(Joined(page), Joined(top), r + ": OWBacklinks reads every key of the page, and only those");
        t.Eq(Joined(row), Joined(rows), r + ": OWBacklinkRow reads every key of a row, and only those");
    }
    t.Eq(Joined(OWBacklinkCount::Keys()), std::string("elements, fields"), "a count, as npm's OwBacklinkCount types it");
}

OW_TEST(client_wire_the_changes_page_reads_what_keel_serves_and_every_key_of_a_row) {
    std::vector<std::string> served = Response("/api/v2/changes", "GET");
    for (const std::string& k : OWChangesPage::Keys())
        t.Ok(Has(served, k), "OWChangesPage reads " + k + ", which keel serves");
    std::vector<std::string> rows = Below(served, "changes[].");
    std::vector<std::string> read = OWChange::Keys();
    std::sort(rows.begin(), rows.end());
    std::sort(read.begin(), read.end());
    t.Eq(Joined(read), Joined(rows), "OWChange reads every key of a row, and only those");
}

// The kept place, both ways (the TypeScript SDK 4.251.0's wire gate holds OwKept and OwKeptMove to the document): a
// walk's kept block and POST /me/kept's answer, every key keel serves read and none other.
OW_TEST(client_wire_the_kept_place_is_read_whole_both_ways) {
    struct Model {
        const std::vector<std::string>* read;
        std::vector<std::string> served;
        const char* name;
    };
    for (const Model& m :
         std::vector<Model>{{&OWKept::Keys(), Below(Response("/api/v2/changes", "GET"), "kept."), "OWKept"},
                            {&OWKeptMove::Keys(), Top(Response("/api/v2/me/kept", "POST")), "OWKeptMove"}}) {
        std::vector<std::string> read = *m.read, served = m.served;
        std::sort(read.begin(), read.end());
        std::sort(served.begin(), served.end());
        t.Ok(!served.empty(), std::string(m.name) + ": keel serves its keys");
        t.Eq(Joined(read), Joined(served), std::string(m.name) + " reads every key keel serves, and only those");
    }
}

OW_TEST(client_wire_the_bulk_result_reads_what_keel_serves_and_every_key_of_a_slot) {
    std::vector<std::string> served = Response("/api/v2/bulk", "POST");
    t.Ok(!served.empty(), "keel documents the bulk answer");
    t.Ok(!OWBulkResult::Keys().empty(), "OWBulkResult reads keys");
    for (const std::string& k : OWBulkResult::Keys()) t.Ok(Has(served, k), "OWBulkResult reads " + k + ", which keel serves");
    std::vector<std::string> slots = Below(served, "items[].");
    std::vector<std::string> read = OWBulkSlot::Keys();
    std::sort(slots.begin(), slots.end());
    std::sort(read.begin(), read.end());
    t.Eq(Joined(read), Joined(slots), "OWBulkSlot reads every key of a slot, and only those");
}

OW_TEST(client_wire_a_proposal_row_reads_every_key_keel_serves_on_one_and_only_those) {
    // The row is the same on every route that answers one and on all 22 types: the queue's and an element's list
    // (data[].), and the proposal a propose, an accept and a decline answer (proposal.). Both ways, as OWChange's.
    std::vector<std::string> read = OWProposal::Keys();
    std::sort(read.begin(), read.end());
    t.Ok(read.size() == 20, "OWProposal reads the twenty keys");
    size_t rows = 0;
    auto same = [&](const std::vector<std::string>& keys, const std::string& prefix, const std::string& label) {
        std::vector<std::string> served = Below(keys, prefix);
        std::sort(served.begin(), served.end());
        t.Eq(Joined(read), Joined(served), "OWProposal and " + label);
        ++rows;
    };
    same(Response("/api/v2/world/proposals", "GET"), "data[].", "GET /world/proposals");
    for (const std::string& type : OWLens::TypeOrder()) {
        const std::string at = "/api/v2/" + type + "/{id}/proposals";
        same(Response(at, "GET"), "data[].", "GET " + at);
        same(Response(at, "POST"), "proposal.", "POST " + at);
        same(Response(at + "/{pid}/accept", "POST"), "proposal.", "the accept on " + type);
        same(Response(at + "/{pid}/decline", "POST"), "proposal.", "the decline on " + type);
    }
    t.Eq(rows, size_t(1 + 22 * 4), "the queue, and four answers on each type");
    // The answers around the row, each to the top level keel serves.
    struct Around {
        const std::vector<std::string>* read;
        std::string path;
        const char* method;
    };
    for (const Around& a : std::vector<Around>{{&OWProposalPage::Keys(), "/api/v2/world/proposals", "GET"},
                                               {&OWProposalPage::Keys(), "/api/v2/location/{id}/proposals", "GET"},
                                               {&OWProposalAccepted::Keys(), "/api/v2/location/{id}/proposals/{pid}/accept", "POST"},
                                               {&OWReviewed::Keys(), "/api/v2/location/{id}/review", "POST"}}) {
        std::vector<std::string> mine = *a.read, served = Top(Response(a.path, a.method));
        std::sort(mine.begin(), mine.end());
        std::sort(served.begin(), served.end());
        t.Ok(!mine.empty(), a.path + ": keys read");
        t.Eq(Joined(mine), Joined(served), std::string(a.method) + " " + a.path + ", its top level");
    }
}

OW_TEST(client_wire_the_reading_aids_are_the_packet_owcharter_served_reads) {
    // reading_aids beside front_door on /me (and an agent's join answer): OWCharter::Served reads {charter, guide,
    // domains, strand}, the packet ToJson writes. keel always serves the strand (serial 100).
    OWJsonValue empty = OWJson::Parse(
                            "{\"reading_aids\":{\"charter\":null,\"guide\":null,\"domains\":[],\"strand\":{\"narrative\":"
                            "null,\"event\":null,\"location\":null,\"character\":null,\"now\":null,\"same\":null}}}")
                            .value;
    std::optional<OWReadingAids> aids = OWCharter::Served(empty);
    t.Ok(aids.has_value(), "");
    if (!aids) return;
    std::vector<std::string> read = aids->ToJson().Keys();
    std::sort(read.begin(), read.end());
    for (auto [path, method] : std::vector<std::pair<std::string, const char*>>{{"/api/v2/me", "GET"}, {"/api/v2/join", "POST"}}) {
        std::vector<std::string> served = Below(Response(path, method), "reading_aids.");
        std::sort(served.begin(), served.end());
        t.Eq(Joined(read), Joined(served), std::string(method) + " " + path);
    }
}

OW_TEST(client_wire_every_key_a_join_model_reads_is_one_keel_serves) {
    // The join answers, one level down as the fixture lists them: a glimpse's things and links are not listed below
    // that, so their keys are held by the glimpse vector in test_join.cpp instead.
    std::vector<std::string> preview = Response("/api/v2/join/preview", "POST");
    std::vector<std::string> joined = Response("/api/v2/join", "POST");
    std::vector<std::string> membership = Response("/api/v2/account/join", "POST");
    t.Ok(!preview.empty() && !joined.empty() && !membership.empty(), "keel documents the three answers");
    struct Case {
        const std::vector<std::string>* read;
        std::vector<std::string> served;
        const char* label;
        const char* not_served_prefix;
    };
    for (const Case& c : std::vector<Case>{
             {&OWJoinPreview::Keys(), Top(preview), "OWJoinPreview", ""},
             {&OWJoinWorld::Keys(), Below(preview, "world."), "a preview's OWJoinWorld", "/api/v2/join/preview world."},
             {&OWJoinPick::Keys(), Below(preview, "characters[]."), "OWJoinPick", ""},
             {&OWJoinGlimpse::Keys(), Below(preview, "glimpse."), "OWJoinGlimpse", ""},
             {&OWJoined::Keys(), Top(joined), "OWJoined", ""},
             {&OWJoinWorld::Keys(), Below(joined, "world."), "a join's OWJoinWorld", ""},
             {&OWJoinCharacter::Keys(), Below(joined, "character."), "OWJoinCharacter", ""},
             {&OWJoinSeat::Keys(), Below(joined, "seat."), "OWJoinSeat", ""},
             {&OWJoinedMembership::Keys(), Top(membership), "OWJoinedMembership", ""},
         }) {
        std::string unserved;
        for (const std::string& k : *c.read)
            if (!Has(c.served, k) && !JoinNotServed.count(c.not_served_prefix + k))
                unserved += (unserved.empty() ? "" : ", ") + k;
        t.Eq(unserved, std::string(), std::string(c.label) + " reads only keys keel serves (" + Joined(c.served) + ")");
    }
    const std::string on_preview = "/api/v2/join/preview ";
    for (const auto& [key, why] : JoinNotServed) {
        t.Ok(key.rfind(on_preview, 0) == 0, key + ": a preview's key (" + why + ")");
        t.Ok(!Has(preview, key.substr(on_preview.size())), "keel serves " + key + " now; drop it from JoinNotServed");
    }
}

OW_TEST(client_wire_the_preview_reads_every_key_keel_serves_on_it) {
    // The other way round, for the preview alone (the Unity SDK's ThePreview_ReadsEveryKeyKeelServesOnIt; npm's wire
    // check holds OwJoinPreview and its glimpse both ways since 4.189.0): a screen reads a preview whole before anyone
    // joins, so a key keel adds there fails here until it is read.
    std::vector<std::string> served = Response("/api/v2/join/preview", "POST");
    t.Ok(!served.empty(), "keel documents the preview");
    const std::vector<std::pair<std::string, const std::vector<std::string>*>> below = {
        {"world.", &OWJoinWorld::Keys()}, {"characters[].", &OWJoinPick::Keys()}, {"glimpse.", &OWJoinGlimpse::Keys()}};
    std::string unread;
    for (const std::string& k : served) {
        const std::vector<std::string>* read = &OWJoinPreview::Keys();
        std::string key = k;
        for (const auto& [prefix, keys] : below) {
            if (k.rfind(prefix, 0) != 0) continue;
            read = keys;
            key = k.substr(prefix.size());
        }
        if (!Has(*read, key)) unread += (unread.empty() ? "" : ", ") + k;
    }
    t.Eq(unread, std::string(), "OWJoinPreview reads every key keel serves on a preview");
    for (const char* k : {"glimpse.things", "glimpse.links", "glimpse.picked_by", "note", "characters[].taken"})
        t.Ok(Has(served, k), std::string("keel serves ") + k + " on a preview");
}

OW_TEST(client_wire_the_agent_joins_seat_reads_every_key_keel_serves_on_it_and_only_those) {
    // Both ways for the agent's seat (the TypeScript SDK's OwAgentJoined.seat, typed key for key since 4.230.0): a key
    // keel adds there fails here until OWJoinSeat reads it.
    std::vector<std::string> served = Below(Response("/api/v2/join", "POST"), "seat.");
    std::vector<std::string> read = OWJoinSeat::Keys();
    t.Ok(!served.empty(), "keel documents the agent's seat");
    std::sort(served.begin(), served.end());
    std::sort(read.begin(), read.end());
    t.Eq(Joined(read), Joined(served), "OWJoinSeat and POST /api/v2/join seat.");
}

OW_TEST(client_wire_the_members_and_me_answers_serve_what_their_docs_name) {
    // Members and Me answer the bodies as served; their doc comments name these keys, and Members reads data.
    std::vector<std::string> members = Response("/api/v2/members", "GET");
    t.Ok(Has(members, "data"), "GET /members serves data");
    std::vector<std::string> rows = Below(members, "data[].");
    for (const char* k : {"id", "kind", "role", "character", "status", "lenses", "lenses_from", "name"})
        t.Ok(Has(rows, k), std::string("GET /members serves data[].") + k);
    std::vector<std::string> me = Top(Response("/api/v2/me", "GET"));
    for (const char* k : {"world", "scope", "kind", "role", "membership", "character", "lenses", "kept_cursor",
                          "reading_aids", "front_door"})
        t.Ok(Has(me, k), std::string("GET /me serves ") + k);
}

// -- Errors ------------------------------------------------------------------------------------------------------------------

OW_TEST(client_wire_every_error_code_a_helper_names_is_one_keel_lists) {
    const OWJsonValue* listed = Wire().Find("error_codes");
    t.Ok(listed && listed->IsObject() && listed->Size() > 50, "keel's error codes read");
    if (!listed) return;
    OWBytes bytes;
    OWFiles::Read(P().root + "/Plugin/OnlyWorlds/Core/Private/OWApiError.cpp", bytes);
    std::string source(bytes.begin(), bytes.end());
    std::set<std::string> named;
    std::regex compare("code == \"([a-z_]+)\"");
    for (auto it = std::sregex_iterator(source.begin(), source.end(), compare); it != std::sregex_iterator(); ++it)
        named.insert((*it)[1].str());
    t.Ok(named.size() > 5, "the helpers' codes were read");
    t.Ok(named.count("not_found") && named.count("media_unavailable"), "both a helper's code and IsRetryable's");
    for (const std::string& code : named)
        t.Ok(listed->Has(code) || Reserved.count(code),
             "'" + code + "' is named by an OWApiError helper but keel's document does not list it");
    std::regex pair("status == (\\d+) && code == \"([a-z_]+)\"");
    int pairs = 0;
    for (auto it = std::sregex_iterator(source.begin(), source.end(), pair); it != std::sregex_iterator(); ++it) {
        ++pairs;
        std::string status = (*it)[1].str(), code = (*it)[2].str();
        const OWJsonValue* want = listed->Find(code);
        if (!want) continue;
        bool ok = false;
        if (want->IsNumber()) ok = want->Text() == status;
        else
            for (const OWJsonValue& s : want->Items()) ok = ok || s.Text() == status;
        t.Ok(ok, "'" + code + "': a helper checks status " + status + ", keel lists " + OWJson::Stringify(*want));
    }
    t.Ok(pairs >= 4, "the status-and-code helpers were read");
    for (auto& [code, why] : Reserved) t.Ok(!listed->Has(code), "'" + code + "' is listed by keel now; drop it from Reserved");
}

OW_TEST(client_wire_every_key_of_the_error_envelope_is_one_owapierror_reads_and_only_those) {
    const OWJsonValue* keys = Wire().Find("error_keys");
    t.Ok(keys && keys->IsArray(), "the fixture has no error_keys: refresh it with the Unity SDK's tools/refresh_wire.py");
    if (!keys || !keys->IsArray()) return;
    std::set<std::string> declared;
    for (const OWJsonValue& k : keys->Items()) declared.insert(k.Text());
    for (const std::string& k : declared)
        t.Ok(ErrorKeysRead.count(k) || ErrorKeysNotRead.count(k),
             "keel's error envelope declares '" + k + "', which OWApiError does not read: read it, or name it in "
             "ErrorKeysNotRead with why");
    for (auto& [k, by] : ErrorKeysRead)
        t.Ok(declared.count(k) > 0, "'" + k + "' is not in keel's error envelope: drop it from ErrorKeysRead");
    for (auto& [k, why] : ErrorKeysNotRead)
        t.Ok(declared.count(k) > 0, "'" + k + "' is not in keel's error envelope: drop it from ErrorKeysNotRead");

    // Each key named as read is driven through the client's own parser, on the answer that carries it.
    auto parse = [](int status, const std::string& error) {
        OWResponse r;
        r.status = status;
        r.body = "{\"error\":{" + error + "}}";
        return OWApiError::FromResponse(r, 0);
    };
    const std::string tail = R"("message":"probe message","doc_url":"https://example.invalid/e")";
    const OWApiError plain =
        parse(422, R"("type":"api_error","code":"probe_code","param":"probe_param",)" + tail);
    const OWApiError resync =
        parse(409, R"("type":"invalid_request","code":"resync_required","param":"since","reason":"role",)" + tail);
    const OWApiError sized =
        parse(422, R"("type":"invalid_request","code":"invalid_request","param":null,"limit":"element_bytes",)" + tail);
    const OWApiError link = parse(400, R"("type":"invalid_request","code":"invalid_link","param":"friends",)"
                                       R"("target_type":"probe-type","target_id":"probe-id",)" + tail);
    const OWApiError fields = parse(422, R"("type":"invalid_request","code":"invalid_request","param":"fields",)"
                                         R"("unknown_fields":["probe-name"],"types_with_field":{"probe-name":["probe-type"]},)"
                                         R"("allowed_fields":["probe-allowed"],)" + tail);
    const std::optional<OWLinkTarget> target = link.LinkTarget();
    const std::optional<OWFieldsRefusal> refusal = fields.FieldsRefusal();
    const std::vector<std::string> one_type = {"probe-type"};
    const std::map<std::string, bool> surfaced = {
        {"type", plain.type == "api_error"},
        {"code", plain.code == "probe_code"},
        {"message", plain.message == "probe message"},
        {"param", plain.param == "probe_param"},
        {"doc_url", plain.doc_url == "https://example.invalid/e"},
        {"reason", resync.ResyncReason() == std::optional<std::string>("role")},
        {"limit", sized.Limit() == std::optional<std::string>("element_bytes")},
        {"target_type", target && target->type == "probe-type"},
        {"target_id", target && target->id == "probe-id"},
        {"unknown_fields", refusal && refusal->unknown_fields == std::vector<std::string>{"probe-name"}},
        {"types_with_field", refusal && refusal->TypesWith("probe-name") && *refusal->TypesWith("probe-name") == one_type},
        {"allowed_fields", refusal && refusal->allowed_fields == std::vector<std::string>{"probe-allowed"}},
    };
    for (auto& [k, by] : ErrorKeysRead) {
        auto it = surfaced.find(k);
        t.Ok(it != surfaced.end() && it->second,
             "'" + k + "' is named as read, but " + by + " does not surface it from an envelope that carries it");
    }
}

// -- Images and files ------------------------------------------------------------------------------------------------

OW_TEST(client_wire_the_upload_hosts_requests_carry_the_ticket_alone) {
    // Left out of keel's checks above; held here: three on each world key (an image upload, an image removal, a file
    // upload), each a POST to the URL the ticket named, with the ticket as its Bearer, X-Key on the image upload, and
    // nothing of the client's.
    const std::vector<OWRequest>& host = HostRecord();
    t.Eq(host.size(), size_t(4 * 3), "three on each world key");
    for (const OWRequest& r : host) {
        std::string label = r.method + " " + r.url;
        t.Eq(r.method, std::string("POST"), label);
        t.Ok(r.url == Host + "upload" || r.url == Host + "remove", label + ": the ticket's own URL");
        const std::string* bearer = r.Header("Authorization");
        t.Eq(bearer ? *bearer : std::string(), std::string("Bearer t.sig"), label);
        for (const char* h : {"API-Key", "API-Pin", "X-OW-Agent", "X-OW-Client", "Content-Type", "Idempotency-Key"})
            t.Ok(r.Header(h) == nullptr, label + ": no " + h);
        size_t own = r.Header("X-Key") ? 2 : 1;
        t.Eq(r.headers.size(), own, label + ": the Bearer, and X-Key when given, alone");
    }
}

OW_TEST(client_wire_the_image_and_file_answers_read_every_key_keel_serves_and_only_those) {
    struct Case {
        const std::vector<std::string>* read;
        std::string path;
        const char* method;
        std::string prefix;
    };
    size_t cases = 0;
    for (const Case& c : std::vector<Case>{
             {&OWMediaTicket::Keys(), "/api/v2/media/ticket", "POST", ""},
             {&OWIssuedTo::Keys(), "/api/v2/media/ticket", "POST", "issued_to."},
             {&OWRemovalTicket::Keys(), "/api/v2/media/remove-ticket", "POST", ""},
             {&OWFileRow::Keys(), "/api/v2/location/{id}/files", "GET", "data[]."},
             {&OWWorldFiles::Keys(), "/api/v2/world/files", "GET", ""},
             {&OWWorldFileRow::Keys(), "/api/v2/world/files", "GET", "data[]."},
             {&OWFileTicket::Keys(), "/api/v2/location/{id}/files", "POST", ""},
             {&OWIssuedTo::Keys(), "/api/v2/location/{id}/files", "POST", "issued_to."},
             {&OWFileDownload::Keys(), "/api/v2/location/{id}/files/{file_id}/download", "GET", ""},
         }) {
        std::vector<std::string> mine = *c.read, served = Below(Response(c.path, c.method), c.prefix);
        std::sort(mine.begin(), mine.end());
        std::sort(served.begin(), served.end());
        t.Ok(!served.empty(), c.path + ": keel documents the answer");
        t.Eq(Joined(mine), Joined(served), std::string(c.method) + " " + c.path + " " + c.prefix);
        ++cases;
    }
    t.Eq(cases, size_t(9), "the nine answers");
}
