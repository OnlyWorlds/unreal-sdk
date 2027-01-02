// OWClient::PatchWorld, the world's own settings (PATCH /world/), through a fake transport (tests/fake_transport.h): no
// test touches the network. Ported from the TypeScript SDK's patchWorld tests (test/v2-client.test.mjs,
// test/api-pin.test.mjs, test/world-reads.test.mjs, test/proposals.test.mjs), the Unity SDK's PatchWorldAsync tests
// (Tests/Editor/OWClientTests.cs, OWWorldReadTests.cs) and the Godot SDK's tests/test_world_settings.gd: the keys a read
// body carries that PATCH refuses are left out, extension keys and null pass, the PIN goes and the element-write headers
// do not, the server's owner_only is read, and what an account token, a keyless client or a body JSON cannot carry is
// refused with nothing sent.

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
#include <utility>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;

namespace {

const std::string Base = "https://example.test/api/v2";

const char* const Origin =
    "{\"source\":{\"server\":\"https://www.onlyworlds.com\",\"world\":\"0f1e2d3c-4b5a-4968-8776-655443322110\","
    "\"at\":\"2026-10-23T05:00:00Z\"},\"producer\":{\"tool\":\"atlas\",\"version\":\"1.82.0\",\"input\":\"folder\"}}";
const char* const XNames = "{\"version\":1,\"types\":{\"character\":{\"one\":\"Soul\",\"many\":\"Souls\"}}}";

OWJsonValue Json(const std::string& text) { return OWJson::Parse(text).value; }

// A GET /world body as the server serves it: every World key, the origin and an extension key.
OWJsonValue WorldBody() {
    return Json(std::string("{\"id\":\"w\",\"name\":\"V\",\"description\":\"\",\"image_url\":\"\",\"time_format_names\":[],"
                            "\"time_format_equivalents\":[],\"time_basic_unit\":\"Year\",\"time_range_min\":null,"
                            "\"time_range_max\":null,\"time_range_current\":null,\"length_unit\":\"\",\"mass_unit\":\"\","
                            "\"distance_unit\":\"\",\"public_read\":false,\"agent_narrator_rule\":false,"
                            "\"agent_writes_proposed\":false,\"owner_character\":null,\"slug\":null,"
                            "\"public_page\":{\"on\":false,\"palette\":null,\"hero\":\"\",\"sections\":[],\"pin\":null,"
                            "\"index\":false},\"origin\":") +
                Origin + ",\"x_names\":" + XNames +
                ",\"created_at\":\"2026-10-01T00:00:00Z\",\"updated_at\":\"2026-10-23T05:20:00Z\"}");
}

OWClient Make(const std::shared_ptr<FakeTransport>& fake, const std::string& key = "ow_w_test",
              const std::string& pin = "1234", std::optional<std::string> world = std::nullopt, bool agent = false) {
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

OWReply<OWJsonValue> Patch(OWClient& c, const OWJsonValue& partial) {
    OWReply<OWJsonValue> got;
    c.PatchWorld(partial, [&](OWReply<OWJsonValue> r) { got = std::move(r); });
    return got;
}

std::string SentBody(const FakeTransport& f) { return f.calls.size() == 1 ? f.Last().body.value_or("<none>") : "<calls>"; }

bool Holds(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

OWJsonValue Nest(int depth) {
    OWJsonValue v = OWJsonValue::Number(int64_t(0));
    for (int i = 1; i < depth; ++i) {
        OWJsonValue list = OWJsonValue::Array();
        list.Push(std::move(v));
        v = std::move(list);
    }
    return v;
}

}  // namespace

// npm v2-client.test.mjs:1507 (a getWorld() body sent back); Unity OWClientTests.cs:2390; Godot test_world_settings.gd.
OW_TEST(world_settings_a_get_world_body_sent_back_sends_no_origin_and_no_id_and_keeps_x_names) {
    auto f = std::make_shared<FakeTransport>();
    f->body = OWJson::Stringify(WorldBody());
    OWClient c = Make(f);
    OWReply<OWJsonValue> r = Patch(c, WorldBody());
    t.Ok(r.Ok(), "answered: " + (r.error ? r.error->ToString() : std::string()));
    t.Eq(f->calls.size(), size_t(1), "one request");
    if (f->calls.size() != 1) return;
    t.Eq(f->Last().method, std::string("PATCH"), "method");
    t.Eq(f->Last().url, Base + "/world/", "the world's own route, no world=");
    OWJsonValue sent = Json(f->Last().body.value_or(""));
    t.Ok(!sent.Find("origin"), "origin is served, never taken: written as source and producer");
    t.Ok(!sent.Find("id"), "id is read-only: the server answers it as an unknown key");
    t.Ok(sent.Find("x_names") && *sent.Find("x_names") == Json(XNames), "the extension key as given");
    std::vector<std::string> keys = sent.Keys();
    std::sort(keys.begin(), keys.end());
    const std::vector<std::string> want = {"description", "distance_unit", "image_url", "length_unit", "mass_unit",
                                           "name", "owner_character", "time_basic_unit", "time_format_equivalents",
                                           "time_format_names", "time_range_current", "time_range_max", "time_range_min",
                                           "x_names"};
    t.Ok(keys == want, "only what PATCH takes, got " + OWJson::Stringify(sent));
}

// npm world-reads.test.mjs:197 and v2-client.test.mjs:1519 (counts, from a keyless read).
OW_TEST(world_settings_the_counts_a_keyless_read_carries_is_never_sent_back) {
    auto f = std::make_shared<FakeTransport>();
    OWClient c = Make(f);
    OWJsonValue body = WorldBody();
    body.Set("counts", Json("{\"total\":1,\"types\":{\"character\":1}}"));
    Patch(c, body);
    t.Ok(f->calls.size() == 1 && !Json(f->Last().body.value_or("")).Find("counts"),
         "counts left out: PATCH answers it as an unknown key (" + SentBody(*f) + ")");
}

// npm v2-client.test.mjs:1525; Unity OWClientTests.cs:2408 (null clears source or producer, and removes an extension key).
OW_TEST(world_settings_source_producer_and_every_extension_prefix_go_as_given_null_included) {
    auto f = std::make_shared<FakeTransport>();
    OWClient c = Make(f);
    OWJsonValue body = OWJsonValue::Object();
    body.Set("source", *Json(Origin).Find("source"));
    body.Set("producer", OWJsonValue::Null());
    body.Set("x_names", OWJsonValue::Null());
    body.Set("atlas_view", Json("{\"zoom\":2}"));
    body.Set("shadow_note", OWJsonValue::String("kept"));
    body.Set("x_tool_setting", Json("[1,\"a\"]"));
    Patch(c, body);
    t.Eq(SentBody(*f),
         std::string("{\"source\":{\"server\":\"https://www.onlyworlds.com\",\"world\":\"0f1e2d3c-4b5a-4968-8776-655443322110\","
                     "\"at\":\"2026-10-23T05:00:00Z\"},\"producer\":null,\"x_names\":null,\"atlas_view\":{\"zoom\":2},"
                     "\"shadow_note\":\"kept\",\"x_tool_setting\":[1,\"a\"]}"),
         "every key, its value and its place");
}

// Unity OWClientTests.cs:2424 (the Python package's two vectors in one body); npm v2-client.test.mjs:1465 and
// proposals.test.mjs:420 (slug, public_page, public_read, agent_narrator_rule, agent_writes_proposed).
OW_TEST(world_settings_the_read_only_keys_the_server_refuses_are_left_out_and_the_extension_keys_kept) {
    auto f = std::make_shared<FakeTransport>();
    OWClient c = Make(f);
    Patch(c, Json(std::string("{\"id\":\"w\",\"name\":\"W\",\"public_read\":true,\"slug\":\"bells\",\"public_page\":{\"on\":true},"
                              "\"agent_narrator_rule\":false,\"agent_writes_proposed\":false,\"owner_character\":null,"
                              "\"origin\":{\"source\":null,\"producer\":null},\"x_names\":") +
                  XNames +
                  ",\"x_gone\":null,\"atlas_calendar\":{\"months\":12},\"shadow_note\":\"n\","
                  "\"updated_at\":\"2026-10-22T00:00:00Z\"}"));
    t.Eq(SentBody(*f),
         std::string("{\"name\":\"W\",\"owner_character\":null,\"x_names\":{\"version\":1,\"types\":{\"character\":"
                     "{\"one\":\"Soul\",\"many\":\"Souls\"}}},\"x_gone\":null,\"atlas_calendar\":{\"months\":12},"
                     "\"shadow_note\":\"n\"}"),
         "");
    const std::vector<std::string> want = {"id", "slug", "public_page", "public_read", "agent_narrator_rule",
                                           "agent_writes_proposed", "origin", "counts", "came_in"};
    t.Ok(OWClient::WorldReadOnlyFields() == want, "WorldReadOnlyFields is npm's WORLD_READ_ONLY_FIELDS, in its order");
}

// npm v2-client.test.mjs:1442; Unity OWClientTests.cs:2445.
OW_TEST(world_settings_the_units_are_carried_the_server_managed_keys_stripped_and_the_world_answered_as_served) {
    auto f = std::make_shared<FakeTransport>();
    f->body = "{\"id\":\"w\",\"name\":\"W\",\"length_unit\":\"cm\",\"mass_unit\":\"kg\",\"distance_unit\":\"km\"}";
    OWClient c = Make(f);
    OWReply<OWJsonValue> r = Patch(c, Json("{\"length_unit\":\"cm\",\"mass_unit\":\"kg\",\"distance_unit\":\"km\","
                                           "\"world\":\"x\",\"change_seq\":3,\"type\":\"world\",\"created_at\":\"t\","
                                           "\"known_of\":false}"));
    t.Eq(SentBody(*f), std::string("{\"length_unit\":\"cm\",\"mass_unit\":\"kg\",\"distance_unit\":\"km\"}"), "");
    t.Ok(r.Ok() && r.value == Json(f->body), "the world as the server answers it");
    // A null text key is sent as null: the world's body is no element type, and Sanitize's "" is not applied here.
    auto g = std::make_shared<FakeTransport>();
    OWClient c2 = Make(g);
    Patch(c2, Json("{\"description\":null,\"name\":null}"));
    t.Eq(SentBody(*g), std::string("{\"description\":null,\"name\":null}"), "null as given");
}

// Unity OWClientTests.cs:2457.
OW_TEST(world_settings_the_callers_body_is_left_alone) {
    auto f = std::make_shared<FakeTransport>();
    OWClient c = Make(f);
    OWJsonValue body = WorldBody();
    body.Set("x_tool", Json("{\"deep\":{\"list\":[1,2]}}"));
    const OWJsonValue before = body;
    Patch(c, body);
    t.Eq(f->calls.size(), size_t(1), "sent");
    t.Ok(body == before, "the caller's body keeps its origin, its id and its nested values");
}

// Unity OWClientTests.cs:2470; npm api-pin.test.mjs:64 (the PIN on a write).
OW_TEST(world_settings_the_pin_goes_and_no_agent_or_client_header_even_for_an_agent) {
    auto f = std::make_shared<FakeTransport>();
    OWClient c = Make(f, "ow_w_test", "1234", std::nullopt, true);
    Patch(c, Json("{\"name\":\"W\"}"));
    t.Eq(f->calls.size(), size_t(1), "one request");
    if (f->calls.size() != 1) return;
    const OWHeaders want = {{"API-Key", "ow_w_test"}, {"API-Pin", "1234"}, {"Content-Type", "application/json"}};
    t.Ok(f->Last().headers == want,
         "the key, its PIN and the media type alone: the server reads X-OW-Agent and X-OW-Client on element writes only");
}

// The rule as the server holds it (keel core/world_api.py patch_world): a co-builder sends every writable field but
// owner_character, plus source, producer and extension keys; the client sends what it is given and the server answers.
OW_TEST(world_settings_a_member_key_sends_what_it_is_given_and_the_server_rules) {
    auto f = std::make_shared<FakeTransport>();
    OWClient c = Make(f, "ow_w_cobuilder");
    Patch(c, Json("{\"time_range_current\":1203,\"name\":\"Gela\",\"x_sim\":{\"tick\":7}}"));
    t.Eq(SentBody(*f), std::string("{\"time_range_current\":1203,\"name\":\"Gela\",\"x_sim\":{\"tick\":7}}"),
         "the now, a name and the game's own key, sent");
}

// npm v2-client.test.mjs:1073; Unity OWClientTests.cs:2485.
OW_TEST(world_settings_a_members_key_refused_is_owner_only_not_not_author) {
    auto f = std::make_shared<FakeTransport>();
    f->status = 403;
    f->body = "{\"error\":{\"type\":\"permission_error\",\"code\":\"owner_only\",\"message\":\"Only the world's owner can "
              "change the world's own settings.\"}}";
    OWClient c = Make(f);
    OWReply<OWJsonValue> r = Patch(c, Json("{\"owner_character\":\"c1\"}"));
    t.Ok(r.error && r.error->IsOwnerOnly(), "owner_only");
    if (!r.error) return;
    t.Ok(!r.error->IsNotAuthor(), "not not_author");
    t.Ok(!r.error->IsAuthError(), "not an auth error");
    t.Eq(r.error->status, 403, "the status");
}

// npm world-reads.test.mjs:285 (patchWorld refused on an account token and on no key); Unity OWWorldReadTests.cs:288.
// A body that is no JSON object is refused too (npm types it a record; Godot's takes a Dictionary).
OW_TEST(world_settings_an_account_token_a_keyless_client_and_a_body_not_an_object_are_refused_and_nothing_is_sent) {
    struct Case {
        std::string key, pin;
        std::optional<std::string> world;
        OWJsonValue body;
        std::string label, words;
    };
    const std::vector<Case> cases = {
        {"ow_a_acct", "", std::string("w1"), Json("{\"name\":\"W\"}"), "an account token with a world", "needs a world key"},
        {"ow_a_acct", "1234", std::nullopt, Json("{\"name\":\"W\"}"), "an account token without", "needs a world key"},
        {"", "", std::string("w1"), Json("{\"name\":\"W\"}"), "no key", "needs a key"},
        {"ow_w_test", "1234", std::nullopt, Json("[1]"), "a list", "a JSON object"},
        {"ow_w_test", "1234", std::nullopt, OWJsonValue::Null(), "null", "a JSON object"},
    };
    for (const Case& k : cases) {
        auto f = std::make_shared<FakeTransport>();
        OWClient c = Make(f, k.key, k.pin, k.world);
        OWReply<OWJsonValue> r = Patch(c, k.body);
        t.Ok(r.error && r.error->kind == OWApiError::Kind::Refused, k.label + ": refused");
        if (r.error) {
            t.Ok(Holds(r.error->message, "Nothing was sent."), k.label + ": the words say so (" + r.error->message + ")");
            t.Ok(Holds(r.error->message, k.words), k.label + ": why (" + r.error->message + ")");
        }
        t.Eq(f->calls.size(), size_t(0), k.label + ": nothing sent");
    }
}

// npm v2-client.test.mjs:338-381; Unity OWClientTests.cs:2231 (an infinity), :2261-2270 (the depth). A value holds no
// cycle in the core (OWJsonValue is a tree of values), so Unity's :2149 has no case here.
OW_TEST(world_settings_a_body_json_cannot_carry_is_refused_and_nothing_is_sent) {
    auto with = [](const char* key, OWJsonValue v) {
        OWJsonValue body = OWJsonValue::Object();
        body.Set(key, std::move(v));
        return body;
    };
    OWJsonValue inner = OWJsonValue::Array();
    inner.Push(OWJsonValue::Number(int64_t(1)));
    inner.Push(OWJsonValue::Number(int64_t(2)));
    inner.Push(OWJsonValue::Number(std::numeric_limits<double>::infinity()));
    OWJsonValue tool = OWJsonValue::Object();
    tool.Set("scale", std::move(inner));
    OWJsonValue both = with("x_score", OWJsonValue::Number(std::nan("")));
    both.Set("x_tool", Nest(257));
    const std::vector<std::pair<OWJsonValue, std::string>> cases = {
        {with("x_tool", tool), "Infinity at x_tool.scale[2]"},
        {with("x_score", OWJsonValue::Number(std::nan(""))), "NaN at x_score"},
        {with("x_tool", Nest(257)), "nested more than 256 deep"},
        {both, "nested more than 256 deep"},
    };
    for (const auto& [body, words] : cases) {
        auto f = std::make_shared<FakeTransport>();
        OWClient c = Make(f);
        OWReply<OWJsonValue> r = Patch(c, body);
        t.Ok(r.error && r.error->kind == OWApiError::Kind::Refused && Holds(r.error->message, words),
             words + ": refused (" + (r.error ? r.error->message : std::string("no error")) + ")");
        t.Eq(f->calls.size(), size_t(0), words + ": nothing sent");
    }
    auto f = std::make_shared<FakeTransport>();
    OWClient c = Make(f);
    OWReply<OWJsonValue> r = Patch(c, with("x_tool", Nest(256)));
    t.Ok(r.Ok(), "256 deep, counting the body itself, is sent");
    t.Eq(f->calls.size(), size_t(1), "sent");
}
