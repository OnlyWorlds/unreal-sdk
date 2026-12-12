// OWClient::Request, the raw request: any route of the server's, on the client's own rules, through a fake transport
// (tests/fake_transport.h). What it adds (the key, the PIN where the server checks it, world=, the write headers it is
// asked for), what it never adds (a cleaned body), how it answers, and what is refused before anything is sent. Mirrors
// the TypeScript SDK's request (public from 4.0.0; test/api-pin.test.mjs, test/world-reads.test.mjs) and the Unity SDK's
// RequestAsync (OWRequestRouteTests), as the Godot SDK's test_request.gd ports them, each test naming the one it follows.
// Its options are a struct, so the TypeScript SDK's unknown option and a value of the wrong type cannot be written here.

#include "ow_test.h"
#include "fake_transport.h"

#include "OWClient.h"
#include "OWJson.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;

namespace {

const std::string Base = "https://example.test/api/v2";

// An agent client with its own name and a PIN: every header a write could carry, so a request that must leave one out
// is seen leaving it out.
OWClient Make(const std::shared_ptr<FakeTransport>& fake, const std::string& key = "ow_w_test",
              const std::string& pin = "1234", std::optional<std::string> world = std::nullopt) {
    OWClientConfig config;
    config.api_key = key;
    config.api_pin = pin;
    config.world = std::move(world);
    config.base_url = Base;
    config.transport = fake;
    config.agent = true;
    config.client = "atlas";
    return OWClient(std::move(config));
}

OWJsonValue Parse(std::string_view text) { return OWJson::Parse(text).value; }

struct Got {
    OWReply<OWJsonValue> reply;
    int calls = 0;
    OWHandler<OWJsonValue> H() {
        return [this](OWReply<OWJsonValue> r) {
            reply = std::move(r);
            ++calls;
        };
    }
    std::string Why() const { return reply.error ? reply.error->ToString() : "no error"; }
};

Got Send(OWClient& c, const std::string& method, const std::string& path, const OWRequestOptions& options = {}) {
    Got g;
    c.Request(method, path, options, g.H());
    return g;
}

std::string HeaderNames(const OWRequest& r) {
    std::vector<std::string> names;
    for (const auto& [k, v] : r.headers) names.push_back(k);
    std::sort(names.begin(), names.end());
    std::string out;
    for (const std::string& n : names) out += (out.empty() ? "" : ",") + n;
    return out;
}
std::string HeaderOr(const OWRequest& r, const char* name) {
    const std::string* v = r.Header(name);
    return v ? *v : "<absent>";
}
std::string BodyOf(const OWRequest& r) { return r.body ? *r.body : "<none>"; }

void Refused(owtest::T& t, const Got& g, const std::string& words, const std::string& label) {
    t.Eq(g.calls, 1, label + ": answered once");
    t.Ok(g.reply.error && g.reply.error->kind == OWApiError::Kind::Refused &&
             g.reply.error->message.find(words) != std::string::npos,
         label + ": refused, '" + words + "' (got " + g.Why() + ")");
    if (g.reply.error) {
        const std::string& m = g.reply.error->message;
        t.Ok(m.size() >= 17 && m.compare(m.size() - 17, 17, "Nothing was sent.") == 0, label + ": says so (" + m + ")");
    }
}

}  // namespace

// OWRequestRouteTests.Request_AGet_SendsTheKeyWithoutItsPin_TheQueryAsGiven_AndAnswersTheBodyAsServed: the base URL, the
// path, the query as given; a read, so the key without its PIN; the body as served.
OW_TEST(request_a_get_sends_the_key_without_its_pin_the_query_as_given_and_answers_the_body_as_served) {
    const char* const served = "{\"data\":[{\"at\":\"2026-10-31T05:00:00.5+00:00\"}],\"used_bytes\":3}";
    auto fake = std::make_shared<FakeTransport>();
    fake->body = served;
    OWClient c = Make(fake);
    OWRequestOptions o;
    o.query = "a=1&b=x%20y";
    Got g = Send(c, "GET", "/world/files", o);
    t.Ok(g.reply.Ok(), "answered (" + g.Why() + ")");
    t.Eq(fake->calls.size(), size_t(1), "one request");
    const OWRequest& a = fake->Last();
    t.Eq(a.method, "GET", "");
    t.Eq(a.url, Base + "/world/files?a=1&b=x%20y", "the query as given, not escaped again");
    t.Ok(!a.body, "no body");
    t.Eq(HeaderNames(a), "API-Key", "a read: no PIN, no write header");
    t.Ok(g.reply.value == Parse(served), "the body as served");
    const OWJsonValue* data = g.reply.value.Find("data");
    t.Eq(data && data->Size() == 1 ? data->Items()[0].Find("at")->Text() : std::string(), "2026-10-31T05:00:00.5+00:00",
         "a time stays the string it was");
}

// OWRequestRouteTests.Request_AWrite_SendsTheBodyAsGiven_ThePin_AndTheWriteHeadersAsAsked: the body exactly as given
// (nothing cleaned: no read-only key left out, a null stays null), the PIN on a write, and the write headers as asked:
// write is X-OW-Agent on an agent client, element_write X-OW-Client.
OW_TEST(request_a_write_sends_the_body_as_given_the_pin_and_the_write_headers_as_asked) {
    auto fake = std::make_shared<FakeTransport>();
    OWClient c = Make(fake);
    OWRequestOptions o;
    o.body = Parse("{\"id\":\"c1\",\"name\":null,\"created_at\":\"2026-01-01\",\"x_tool\":1.50}");
    o.write = true;
    o.element_write = true;
    o.if_match = 7;
    o.idempotency_key = "k1";
    Got g = Send(c, "PATCH", "/character/c1/", o);
    t.Ok(g.reply.Ok(), "answered (" + g.Why() + ")");
    const OWRequest& a = fake->Last();
    t.Eq(a.method, "PATCH", "");
    t.Eq(a.url, Base + "/character/c1/", "");
    t.Eq(BodyOf(a), "{\"id\":\"c1\",\"name\":null,\"created_at\":\"2026-01-01\",\"x_tool\":1.5}",
         "as given, nothing cleaned, compact with JavaScript's numbers");
    t.Eq(HeaderNames(a), "API-Key,API-Pin,Content-Type,Idempotency-Key,If-Match,X-OW-Agent,X-OW-Client",
         "every header a write could carry");
    t.Eq(HeaderOr(a, "API-Pin"), "1234", "");
    t.Eq(HeaderOr(a, "If-Match"), "\"7\"", "quoted");
    t.Eq(HeaderOr(a, "Idempotency-Key"), "k1", "");
    t.Eq(HeaderOr(a, "X-OW-Agent"), "1", "");
    t.Eq(HeaderOr(a, "X-OW-Client"), "atlas", "");
    OWRequestOptions agent_only;
    agent_only.body = OWJsonValue::Object();
    agent_only.write = true;
    Send(c, "POST", "/character/c1/files", agent_only);
    t.Eq(HeaderNames(fake->Last()), "API-Key,API-Pin,Content-Type,X-OW-Agent", "write alone");
    OWRequestOptions named;
    named.element_write = true;
    Send(c, "POST", "/character/c1/proposals/p1/accept", named);
    t.Eq(HeaderNames(fake->Last()), "API-Key,API-Pin,X-OW-Client", "element_write alone");
    t.Ok(!fake->Last().body, "no body given, none sent");
    Send(c, "DELETE", "/character/c1/hidden");
    t.Eq(HeaderNames(fake->Last()), "API-Key,API-Pin", "neither: no write header");
    OWRequestOptions list;
    list.body = Parse("[1,2]");
    Send(c, "PUT", "/me/lenses", list);
    t.Eq(BodyOf(fake->Last()), "[1,2]", "any JSON value, a list included");
    OWRequestOptions null_body;
    null_body.body = OWJsonValue();
    Send(c, "POST", "/x", null_body);
    t.Eq(BodyOf(fake->Last()), "null", "a body that is the JSON null is sent as one; absent is no body");
}

// The TypeScript SDK's test/api-pin.test.mjs, "API-Pin is derived from the method": a GET to any path but /me carries none,
// any other method does.
OW_TEST(request_the_pin_is_derived_from_the_method_a_get_but_me_carries_none_any_other_method_does) {
    auto fake = std::make_shared<FakeTransport>();
    OWClientConfig config;
    config.api_key = "ow_w_test";
    config.api_pin = "1234";
    config.base_url = Base;
    config.transport = fake;
    OWClient c(std::move(config));
    const std::vector<std::string> reads = {"/world/",       "/members/", "/character/x/", "/account/allowance",
                                            "/me/character", "/mex",      "/x/me/",        "/future/route/"};
    for (const std::string& path : reads) Send(c, "GET", path);
    for (size_t i = 0; i < reads.size() && i < fake->calls.size(); ++i)
        t.Ok(!fake->calls[i].Header("API-Pin"), "GET " + reads[i]);
    Send(c, "GET", "/me");
    Send(c, "GET", "/me/");
    const std::vector<std::pair<std::string, std::string>> writes = {
        {"POST", "/future/route/"}, {"PATCH", "/world/"}, {"PUT", "/x/"}, {"DELETE", "/x/"}};
    for (const auto& [method, path] : writes) Send(c, method, path);
    t.Eq(fake->calls.size(), reads.size() + 2 + writes.size(), "each sent");
    if (fake->calls.size() != reads.size() + 2 + writes.size()) return;
    t.Eq(HeaderOr(fake->calls[reads.size()], "API-Pin"), "1234", "GET /me");
    t.Eq(HeaderOr(fake->calls[reads.size() + 1], "API-Pin"), "1234", "GET /me/");
    for (size_t i = 0; i < writes.size(); ++i)
        t.Eq(HeaderOr(fake->calls[reads.size() + 2 + i], "API-Pin"), "1234", writes[i].first + " " + writes[i].second);
    OWClientConfig legacy;
    legacy.api_key = "0123456789";
    legacy.api_pin = "1234";
    legacy.base_url = Base;
    legacy.transport = fake;
    OWClient l(std::move(legacy));
    Send(l, "GET", "/world/");
    t.Eq(HeaderOr(fake->Last(), "API-Pin"), "1234", "a legacy key's GET carries its PIN");
}

// OWRequestRouteTests.Request_OnAnAccountToken_KeepsTheClientsRules, with the TypeScript SDK's test/world-reads.test.mjs
// "request(), the escape hatch, on an account client": an /account route with its Bearer alone; any other route refused
// unless it is a world read (world_read, world= from the config's world) or a route the server declares the account token
// on (account_token); World without a world refused; auth false with no credential.
OW_TEST(request_an_account_token_keeps_the_clients_rules) {
    auto fake = std::make_shared<FakeTransport>();
    OWClient token = Make(fake, "ow_a_acct", "");
    Got g = Send(token, "GET", "/account/tokens");
    t.Ok(g.reply.Ok(), "an account route (" + g.Why() + ")");
    t.Eq(HeaderNames(fake->Last()), "Authorization", "the Bearer alone");
    t.Eq(HeaderOr(fake->Last(), "Authorization"), "Bearer ow_a_acct", "");
    Refused(t, Send(token, "GET", "/world/"), "needs a world key", "a world route unmarked");
    OWRequestOptions read;
    read.world_read = true;
    Refused(t, Send(token, "GET", "/world/", read), "with a world set", "a world read needs the config's world");
    OWRequestOptions by_world;
    by_world.account_token = OWAccountTokenRoute::World;
    Refused(t, Send(token, "PUT", "/me/lenses", by_world), "names the world", "account_token World needs the config's world");
    OWClient with_world = Make(fake, "ow_a_acct", "", "w9");
    const std::vector<std::tuple<std::string, std::string, bool>> refused = {
        {"GET", "/future/route/", false}, {"POST", "/character/", true}, {"PATCH", "/world/", true},
        {"GET", "/accounts/x", false},    {"GET", "/world/account/", false}};
    for (const auto& [method, path, world_read] : refused) {
        OWRequestOptions o;
        o.world_read = world_read;
        Refused(t, Send(with_world, method, path, o), "needs a world key", method + " " + path);
    }
    t.Eq(fake->calls.size(), size_t(1), "nothing sent by the refusals");
    OWRequestOptions listed;
    listed.world_read = true;
    listed.query = "limit=5";
    Send(with_world, "GET", "/character/", listed);
    t.Eq(fake->Last().url, Base + "/character/?limit=5&world=w9", "world= after the query as given");
    OWRequestOptions lenses;
    lenses.body = Parse("{\"lenses\":null}");
    lenses.account_token = OWAccountTokenRoute::World;
    Send(with_world, "PUT", "/me/lenses", lenses);
    t.Eq(fake->Last().url, Base + "/me/lenses?world=w9", "");
    t.Eq(BodyOf(fake->Last()), "{\"lenses\":null}", "");
    t.Eq(HeaderNames(fake->Last()), "Authorization,Content-Type", "the Bearer, never a PIN");
    OWRequestOptions by_path;
    by_path.account_token = OWAccountTokenRoute::Path;
    Send(with_world, "GET", "/world/w1/lenses", by_path);
    t.Eq(fake->Last().url, Base + "/world/w1/lenses", "the path names the world: no world=");
    Send(token, "GET", "/world/w1/lenses", by_path);
    t.Eq(fake->Last().url, Base + "/world/w1/lenses", "Path needs no world set");
    Send(with_world, "GET", "/account");
    t.Eq(fake->Last().url, Base + "/account", "an account route: no world=");
    OWRequestOptions open;
    open.auth = false;
    Send(with_world, "GET", "/health/", open);
    t.Eq(HeaderNames(fake->Last()), "", "auth false: no credential");
    t.Eq(fake->Last().url, Base + "/health/", "auth false: no world=");
    OWClient world_key = Make(fake);
    Send(world_key, "GET", "/world/w1/lenses", by_path);
    t.Eq(HeaderNames(fake->Last()), "API-Key", "a world key sends as without it");
    Send(world_key, "GET", "/character/", listed);
    t.Eq(fake->Last().url, Base + "/character/?limit=5", "a world key names its own world: no world=");
}

// OWRequestRouteTests.Request_OnAKeylessClient_ReadsTheWorldItNames_AndIsRefusedAnythingElse.
OW_TEST(request_a_keyless_client_reads_the_world_it_names_and_is_refused_anything_else) {
    auto fake = std::make_shared<FakeTransport>();
    OWClient keyless = Make(fake, "", "", "w1");
    OWRequestOptions read;
    read.world_read = true;
    Got g = Send(keyless, "GET", "/world/", read);
    t.Ok(g.reply.Ok(), "a world read (" + g.Why() + ")");
    t.Eq(fake->Last().url, Base + "/world/?world=w1", "");
    t.Eq(HeaderNames(fake->Last()), "", "no credential");
    Refused(t, Send(keyless, "GET", "/me/"), "holds none", "a route that needs a key");
    OWRequestOptions post = read;
    post.body = OWJsonValue::Object();
    Refused(t, Send(keyless, "POST", "/character/", post), "holds none", "a world read is a GET");
    OWRequestOptions by_path;
    by_path.account_token = OWAccountTokenRoute::Path;
    Refused(t, Send(keyless, "GET", "/world/w1/lenses", by_path), "holds none", "account_token is the account token's");
    t.Eq(fake->calls.size(), size_t(1), "nothing sent by the refusals");
}

// OWRequestRouteTests.Request_Answers_A202ProposalWhenProposable_NullForNoBody_AndKeelsRefusalAsAnError.
OW_TEST(request_it_answers_a_202_proposal_when_proposable_null_for_no_body_and_the_servers_refusal_as_an_error) {
    auto fake = std::make_shared<FakeTransport>();
    fake->status = 202;
    fake->body = "{\"proposal\":{\"id\":\"p1\",\"state\":\"open\"}}";
    OWClient c = Make(fake);
    OWRequestOptions proposable;
    proposable.body = Parse("{\"name\":\"x\"}");
    proposable.proposable = true;
    Got g = Send(c, "PATCH", "/character/c1/", proposable);
    t.Ok(g.reply.error && g.reply.error->status == 202 && g.reply.error->proposal && g.reply.error->IsProposed(),
         "a proposal, not the element (" + g.Why() + ")");
    if (g.reply.error && g.reply.error->proposal)
        t.Eq(g.reply.error->proposal->Find("id") ? g.reply.error->proposal->Find("id")->Text() : "", "p1", "");
    OWRequestOptions plain;
    plain.body = OWJsonValue::Object();
    g = Send(c, "PATCH", "/character/c1/", plain);
    t.Ok(g.reply.Ok(), "not proposable: answered (" + g.Why() + ")");
    t.Ok(g.reply.value == Parse("{\"proposal\":{\"id\":\"p1\",\"state\":\"open\"}}"), "not proposable: the 202's body as served");
    fake->status = 204;
    fake->body = "";
    g = Send(c, "DELETE", "/character/c1/");
    t.Ok(g.reply.Ok() && g.reply.value.IsNull(), "a 204: null (" + g.Why() + ")");
    t.Eq(g.reply.response ? g.reply.response->status : 0, 204, "the status on the response");
    fake->status = 200;
    g = Send(c, "POST", "/x");
    t.Ok(g.reply.Ok() && g.reply.value.IsNull(), "an empty 200: null (" + g.Why() + ")");
    fake->body = "[1,2]";
    g = Send(c, "GET", "/x");
    t.Ok(g.reply.value == Parse("[1,2]"), "any JSON value, as served");
    fake->body = "not json";
    g = Send(c, "GET", "/x");
    t.Ok(g.reply.error && g.reply.error->kind == OWApiError::Kind::Answer, "a body that is not JSON is an error (" + g.Why() + ")");
    fake->status = 404;
    fake->body = "{\"error\":{\"type\":\"not_found\",\"code\":\"not_found\",\"message\":\"No.\"}}";
    g = Send(c, "GET", "/character/c9/");
    t.Ok(g.reply.error && g.reply.error->IsNotFound(), "the server's refusal (" + g.Why() + ")");
}

// The TypeScript SDK's ifNoneMatch: the tag sent exactly as given. A 304 answers null with the response beside it (its
// status and headers), as the TypeScript SDK's request answers one to a caller that reads the tag (onEtag); a reply
// always carries the response, so the tag is read there.
OW_TEST(request_if_none_match_is_sent_as_given_and_a_304_answers_null_with_the_response) {
    auto fake = std::make_shared<FakeTransport>();
    fake->Then(304, "", {{"etag", "W/\"9\""}});
    OWClient c = Make(fake);
    OWRequestOptions tagged;
    tagged.if_none_match = "W/\"8\"";
    Got g = Send(c, "GET", "/world/files", tagged);
    t.Eq(HeaderOr(fake->Last(), "If-None-Match"), "W/\"8\"", "as given, nothing quoted");
    t.Ok(g.reply.Ok() && g.reply.value.IsNull(), "a 304: null (" + g.Why() + ")");
    t.Eq(g.reply.response ? g.reply.response->status : 0, 304, "the status beside it");
    const std::string* etag = g.reply.response ? g.reply.response->Header("etag") : nullptr;
    t.Eq(etag ? *etag : std::string("<absent>"), "W/\"9\"", "the tag beside it");
    fake->Then(304, "");
    g = Send(c, "GET", "/world/files");
    t.Ok(g.reply.error && g.reply.error->status == 304, "a 304 without a tag sent is an error (" + g.Why() + ")");
}

// OWRequestRouteTests.Request_AMethodOrPathItCannotSend_IsRefused_NothingSent, with the client's own refusals beside it: a
// negative If-Match, a body JSON cannot carry, a client not built.
OW_TEST(request_a_method_path_or_body_it_cannot_send_is_refused_nothing_sent) {
    auto fake = std::make_shared<FakeTransport>();
    OWClient c = Make(fake);
    for (const std::string& method : {"", "get", "Post", "HEAD", "OPTIONS"})
        Refused(t, Send(c, method, "/world/"), "the method is one of GET, POST, PUT, PATCH, DELETE", "method '" + method + "'");
    for (const std::string& path : {"", "world/", "/world/?a=1", "/world/#x", "https://evil.example/x"})
        Refused(t, Send(c, "GET", path), "the path is the route under base_url", "path '" + path + "'");
    OWRequestOptions body;
    body.body = OWJsonValue::Object();
    Refused(t, Send(c, "GET", "/world/", body), "a GET carries no body", "a body on a GET");
    OWRequestOptions negative;
    negative.if_match = -1;
    Refused(t, Send(c, "DELETE", "/character/c1/", negative), "if_match must be a whole number", "If-Match -1");
    OWRequestOptions infinite;
    infinite.body = OWJsonValue::Object();
    infinite.body->Set("w", OWJsonValue::Number(std::numeric_limits<double>::infinity()));
    Refused(t, Send(c, "POST", "/x", infinite), "Infinity at w", "a body JSON cannot carry");
    OWRequestOptions deep;
    OWJsonValue v = OWJsonValue::Array();
    for (int i = 0; i < 256; ++i) {
        OWJsonValue outer = OWJsonValue::Array();
        outer.Push(std::move(v));
        v = std::move(outer);
    }
    deep.body = std::move(v);
    Refused(t, Send(c, "POST", "/x", deep), "nested more than 256 deep", "a body past 256 deep");
    t.Eq(fake->calls.size(), size_t(0), "nothing sent");
    OWClientConfig unbuilt;
    unbuilt.api_key = "ow_w_test";
    unbuilt.client = "Not A Name";
    unbuilt.transport = fake;
    OWClient u(std::move(unbuilt));
    Refused(t, Send(u, "GET", "/world/"), "OWClient was not built", "a client not built");
    t.Eq(fake->calls.size(), size_t(0), "nothing sent");
}
