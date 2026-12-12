// OWClient::CreateAccountWorld (POST /account/worlds), a new world on an account, through a fake transport
// (tests/fake_transport.h): no test touches the network. Ported from the TypeScript SDK's test/account-worlds.test.mjs and
// test/api-pin.test.mjs, the Unity SDK's Tests/Editor/OWAccountWorldTests.cs and the Godot SDK's
// tests/test_account_world_create.gd: the Bearer alone, a body of the name and only the options given, in the server's
// spelling and order; the PIN dance an account with no PIN goes through; the 201 read as the account's world row plus
// its key; and what any other key, or a source or producer that is no object, gets: a refusal, nothing sent. Every
// token and key here is made up.

#include "ow_test.h"
#include "fake_transport.h"

#include "OWClient.h"
#include "OWJson.h"

#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;

namespace {

const std::string Base = "https://keel.test/api/v2";
const std::string Token = "ow_a_test";

// The 201 as the server builds it: the world's row as the account's list shows it, plus the full key once.
const char* const Created =
    "{\"id\":\"018f0000-0000-7000-8000-0000000000w1\",\"name\":\"Ostvik\",\"role\":\"owner\",\"public_read\":false,"
    "\"keys\":[{\"name\":\"my-game\",\"last4\":\"abcd\",\"scope\":\"WRITE\",\"revoked\":false,\"ended\":false}],"
    "\"key\":\"ow_w_fake_abcd\"}";
const char* const SourceJson = "{\"server\":\"https://www.onlyworlds.com\",\"world\":\"w0\",\"at\":\"2026-10-23T08:00:00Z\"}";
const char* const ProducerJson = "{\"tool\":\"my-game\",\"version\":\"1.0.0\",\"input\":\"folder\"}";

OWJsonValue Json(const std::string& text) { return OWJson::Parse(text).value; }

std::shared_ptr<FakeTransport> Made(int status = 201) {
    auto f = std::make_shared<FakeTransport>();
    f->status = status;
    f->body = Created;
    return f;
}

OWClient Make(const std::shared_ptr<FakeTransport>& fake, const std::string& key = Token, const std::string& pin = "",
              std::optional<std::string> world = std::nullopt, bool agent = false) {
    OWClientConfig c;
    c.api_key = key;
    c.api_pin = pin;
    c.world = std::move(world);
    c.base_url = Base;
    c.transport = fake;
    if (agent) {
        c.agent = true;
        c.client = "my-game";
    }
    return OWClient(std::move(c));
}

OWReply<OWAccountWorldCreated> Create(OWClient& c, const std::string& name, const OWCreateAccountWorldOptions& options = {}) {
    OWReply<OWAccountWorldCreated> got;
    c.CreateAccountWorld(name, options, [&](OWReply<OWAccountWorldCreated> r) { got = std::move(r); });
    return got;
}

std::string SentBody(const FakeTransport& f) { return f.calls.size() == 1 ? f.Last().body.value_or("<none>") : "<calls>"; }

bool Holds(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

}  // namespace

// npm account-worlds.test.mjs:46; Unity OWAccountWorldTests.cs:49; Godot test_account_world_create.gd.
OW_TEST(account_world_create_sends_post_account_worlds_with_the_bearer_and_the_name_alone_and_reads_the_201) {
    auto f = Made();
    OWClient c = Make(f, Token, "", std::string("w9"));
    OWReply<OWAccountWorldCreated> r = Create(c, "Ostvik");
    t.Ok(r.Ok(), "made: " + (r.error ? r.error->ToString() : std::string()));
    t.Eq(f->calls.size(), size_t(1), "one request");
    if (f->calls.size() == 1) {
        const OWRequest& q = f->Last();
        t.Eq(q.method, std::string("POST"), "method");
        t.Eq(q.url, Base + "/account/worlds", "no world=, even on a client that names one");
        const OWHeaders want = {{"Authorization", "Bearer " + Token}, {"Content-Type", "application/json"}};
        t.Ok(q.headers == want, "the Bearer and the media type alone");
        t.Eq(q.body.value_or(""), std::string("{\"name\":\"Ostvik\"}"), "the name alone");
    }
    if (!r.Ok()) return;
    t.Eq(r.value.id, std::string("018f0000-0000-7000-8000-0000000000w1"), "the id");
    t.Eq(r.value.name, std::string("Ostvik"), "the name");
    t.Eq(r.value.role, std::string("owner"), "the role");
    t.Ok(!r.value.public_read, "a new world starts private");
    t.Ok(!r.value.member_role, "no member role on an owned world");
    t.Ok(r.value.keys && r.value.keys->size() == 1 && (*r.value.keys)[0].name == "my-game" &&
             (*r.value.keys)[0].last4 == "abcd" && (*r.value.keys)[0].scope == "WRITE" && !(*r.value.keys)[0].revoked &&
             !(*r.value.keys)[0].ended,
         "its one write key, by name and last four");
    t.Eq(r.value.key, std::string("ow_w_fake_abcd"), "the full write key, this once");
}

// npm account-worlds.test.mjs:58; Unity OWAccountWorldTests.cs:86 and :94.
OW_TEST(account_world_create_sends_each_option_alone_in_the_servers_spelling_and_all_four_in_its_order) {
    struct Case {
        OWCreateAccountWorldOptions options;
        std::string sent;
    };
    std::vector<Case> cases(6);
    cases[0].options.pin = "4821";
    cases[0].sent = "\"pin\":\"4821\"";
    cases[1].options.key_name = "my-game \xC2\xB7 windows";
    cases[1].sent = "\"key_name\":\"my-game \xC2\xB7 windows\"";
    cases[2].options.source = Json(SourceJson);
    cases[2].sent = std::string("\"source\":") + SourceJson;
    cases[3].options.source = OWJsonValue::Null();
    cases[3].sent = "\"source\":null";
    cases[4].options.producer = Json(ProducerJson);
    cases[4].sent = std::string("\"producer\":") + ProducerJson;
    cases[5].options.producer = OWJsonValue::Null();
    cases[5].sent = "\"producer\":null";
    for (const Case& k : cases) {
        auto f = Made();
        OWClient c = Make(f);
        Create(c, "Ostvik", k.options);
        t.Eq(SentBody(*f), "{\"name\":\"Ostvik\"," + k.sent + "}", k.sent);
    }
    auto f = Made();
    OWClient c = Make(f);
    OWCreateAccountWorldOptions all;
    all.producer = Json(ProducerJson);
    all.source = Json(SourceJson);
    all.key_name = "k";
    all.pin = "4821";
    Create(c, "Ostvik", all);
    t.Eq(SentBody(*f),
         std::string("{\"name\":\"Ostvik\",\"pin\":\"4821\",\"key_name\":\"k\",\"source\":") + SourceJson +
             ",\"producer\":" + ProducerJson + "}",
         "all four, in the server's order");
}

// npm account-worlds.test.mjs:85 and api-pin.test.mjs:68 (an account token: never the PIN); Unity
// OWAccountWorldTests.cs:175.
OW_TEST(account_world_create_on_an_agent_client_with_a_name_and_a_pin_sends_no_pin_agent_client_or_idempotency_key) {
    auto f = Made();
    OWClient c = Make(f, Token, "1234", std::nullopt, true);
    Create(c, "Ostvik");
    const OWHeaders want = {{"Authorization", "Bearer " + Token}, {"Content-Type", "application/json"}};
    t.Ok(f->calls.size() == 1 && f->Last().headers == want, "the Bearer and the media type alone");
}

// npm account-worlds.test.mjs:91; Unity OWAccountWorldTests.cs:198-204.
OW_TEST(account_world_create_the_pin_dance_a_fresh_accounts_422_names_the_pin_and_the_retry_with_it_makes_the_world) {
    auto f = std::make_shared<FakeTransport>();
    f->Then(422, "{\"error\":{\"type\":\"invalid_request_error\",\"code\":\"invalid_request\",\"param\":\"pin\",\"message\":"
                 "\"Your account has no PIN yet. Provide 'pin' (4 digits, 1000-9999) with your first world; it becomes "
                 "your account PIN and the write wall on all your worlds.\"}}");
    f->Then(201, Created);
    OWClient c = Make(f);
    OWCreateAccountWorldOptions named;
    named.key_name = "k";
    OWReply<OWAccountWorldCreated> first = Create(c, "Ostvik", named);
    t.Ok(first.error && first.error->kind == OWApiError::Kind::Api, "an API error");
    if (first.error) {
        t.Eq(first.error->status, 422, "the status");
        t.Eq(first.error->code, std::string("invalid_request"), "the code");
        t.Eq(first.error->param, std::string("pin"), "the PIN is what it asks for");
        t.Ok(first.error->IsValidationError(), "a validation error");
    }
    named.pin = "4821";
    OWReply<OWAccountWorldCreated> made = Create(c, "Ostvik", named);
    t.Ok(made.Ok() && made.value.key == "ow_w_fake_abcd", "made, its key read");
    t.Eq(f->calls.size(), size_t(2), "two requests");
    if (f->calls.size() == 2) {
        t.Eq(f->calls[0].body.value_or(""), std::string("{\"name\":\"Ostvik\",\"key_name\":\"k\"}"), "the first body");
        t.Eq(f->calls[1].body.value_or(""), std::string("{\"name\":\"Ostvik\",\"pin\":\"4821\",\"key_name\":\"k\"}"),
             "the second body");
    }
}

// npm types source and producer an object or null; Unity takes a JObject; Godot refuses any other kind. A value JSON
// cannot carry is refused as every body's is.
OW_TEST(account_world_create_a_source_or_producer_that_is_no_object_is_refused_and_nothing_is_sent) {
    struct Case {
        OWCreateAccountWorldOptions options;
        std::string words;
    };
    std::vector<Case> cases(5);
    cases[0].options.source = OWJsonValue::String("https://x");
    cases[0].words = "source is a JSON object";
    cases[1].options.producer = Json("[\"atlas\"]");
    cases[1].words = "producer is a JSON object";
    cases[2].options.source = OWJsonValue::Number(int64_t(7));
    cases[2].words = "source is a JSON object";
    cases[3].options.producer = OWJsonValue::Bool(true);
    cases[3].words = "producer is a JSON object";
    OWJsonValue bad = OWJsonValue::Object();
    bad.Set("version", OWJsonValue::Number(std::nan("")));
    cases[4].options.producer = bad;
    cases[4].words = "NaN at producer.version";
    for (const Case& k : cases) {
        auto f = Made();
        OWClient c = Make(f);
        OWReply<OWAccountWorldCreated> r = Create(c, "Ostvik", k.options);
        t.Ok(r.error && r.error->kind == OWApiError::Kind::Refused && Holds(r.error->message, k.words),
             k.words + ": refused (" + (r.error ? r.error->message : std::string("no error")) + ")");
        if (r.error) t.Ok(Holds(r.error->message, "Nothing was sent."), k.words + ": the words say so");
        t.Eq(f->calls.size(), size_t(0), k.words + ": nothing sent");
    }
}

// npm account-worlds.test.mjs:121 and world-reads.test.mjs:341 ('account'); Unity OWAccountWorldTests.cs:220-224 and
// OWWorldReadTests.cs:329.
OW_TEST(account_world_create_on_any_key_but_an_account_token_is_refused_and_nothing_is_sent) {
    for (const std::string& key : {std::string("ow_r_read"), std::string("ow_w_write"), std::string("0000000001"),
                                   std::string("")}) {
        auto f = Made();
        OWClient c = key.empty() ? Make(f, key, "", std::string("w1")) : Make(f, key, "1234");
        OWReply<OWAccountWorldCreated> r = Create(c, "Ostvik");
        t.Ok(r.error && r.error->kind == OWApiError::Kind::Refused, "'" + key + "': refused");
        if (r.error) {
            t.Ok(Holds(r.error->message, "account token"), "'" + key + "': names what it needs (" + r.error->message + ")");
            t.Ok(Holds(r.error->message, "Nothing was sent."), "'" + key + "': the words say so");
        }
        t.Eq(f->calls.size(), size_t(0), "'" + key + "': nothing sent");
    }
}

// The name and the key's name are the server's to judge, as in the TypeScript SDK (createAccountWorld checks only that
// a name is a string): a blank name and an empty key name go as given, and the server's 422 names the one it refuses.
OW_TEST(account_world_create_a_blank_name_is_sent_as_given_and_the_servers_422_names_it) {
    auto f = std::make_shared<FakeTransport>();
    f->status = 422;
    f->body = "{\"error\":{\"type\":\"invalid_request_error\",\"code\":\"invalid_request\",\"message\":\"name is "
              "required.\",\"param\":\"name\"}}";
    OWClient c = Make(f);
    OWCreateAccountWorldOptions empty;
    empty.key_name = "";
    OWReply<OWAccountWorldCreated> r = Create(c, "  ", empty);
    t.Eq(SentBody(*f), std::string("{\"name\":\"  \",\"key_name\":\"\"}"), "sent as given");
    t.Eq(r.error ? r.error->param : std::string(), std::string("name"), "the server's answer, its param read");
}

// The answer is read as ListAccountWorlds reads a row: a 201 that is no object is an error of kind Answer, never a
// made-up world; a key that is no string is read as "".
OW_TEST(account_world_create_reads_an_answer_that_is_no_object_as_an_error_and_leaves_the_options_alone) {
    auto f = std::make_shared<FakeTransport>();
    f->status = 201;
    f->body = "[1]";
    OWClient c = Make(f);
    OWCreateAccountWorldOptions options;
    options.source = Json(SourceJson);
    options.pin = "4821";
    const OWJsonValue source_before = *options.source;
    OWReply<OWAccountWorldCreated> r = Create(c, "Ostvik", options);
    t.Ok(r.error && r.error->kind == OWApiError::Kind::Answer, "a list is no world");
    t.Ok(r.value.id.empty() && r.value.key.empty(), "no value made up");
    t.Ok(*options.source == source_before && options.pin == std::string("4821"), "the options as given");
    auto g = std::make_shared<FakeTransport>();
    g->status = 201;
    g->body = "{\"id\":\"w1\",\"name\":\"N\",\"role\":\"owner\",\"public_read\":false,\"key\":7,"
              "\"keys\":[3,{\"name\":\"\",\"last4\":\"wxyz\",\"scope\":\"WRITE\",\"revoked\":false,\"ended\":true}]}";
    OWClient c2 = Make(g);
    OWReply<OWAccountWorldCreated> odd = Create(c2, "N");
    t.Ok(odd.Ok() && odd.value.id == "w1" && odd.value.key.empty(), "a key that is no string: \"\"");
    t.Ok(odd.value.keys && odd.value.keys->size() == 1 && (*odd.value.keys)[0].last4 == "wxyz" &&
             (*odd.value.keys)[0].ended,
         "a key row that is no object left out; ended read");
}
