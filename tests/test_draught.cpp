// OWClient::Draught: what one Character knows, GET /character/{id}/context, through a fake transport
// (tests/fake_transport.h). What it sends with and without its policy, that the packet comes back as served (the full
// shape and the compact one), and what is refused before anything is sent. The world reads of an account token and of no
// key are test_client.cpp's sweep; the query keys held to the server's document are test_client_wire.cpp's. Mirrors the
// TypeScript SDK's draught (test/v2-client.test.mjs) and the Unity SDK's DraughtAsync (OWDraughtRouteTests), as the Godot
// SDK's test_draught.gd ports them, each test naming the one it follows. The policy is a struct, as the Unity SDK's is:
// an unknown key and a value of the wrong type cannot be written here, and its numbers are whole.

#include "ow_test.h"
#include "fake_transport.h"

#include "OWClient.h"
#include "OWJson.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;

namespace {

const std::string Base = "https://example.test/api/v2";

// A packet: the frame, one section, a null kept (style), and a time that must stay the string it was.
const char* const Packet =
    "{\"world\":{\"id\":\"w1\",\"name\":\"Ostvik\",\"description\":null},\"calendar\":null,\"as_of\":300,"
    "\"now\":\"2026-10-31T05:00:00.123456+00:00\",\"mode\":\"voice\",\"reader\":\"owner\","
    "\"policy\":{\"components\":[\"self\",\"events\"]},\"style\":null,"
    "\"events\":[{\"via\":[\"characters\"],\"her_links\":2,\"grade\":\"whole\",\"dated\":true,"
    "\"element\":{\"id\":\"e1\",\"type\":\"event\",\"name\":\"The flood\"}}]}";

// An agent client with its own name and a PIN: a read must leave the PIN and both write headers out.
OWClient Make(const std::shared_ptr<FakeTransport>& fake, const std::string& key = "ow_w_test",
              const std::string& pin = "1234") {
    OWClientConfig config;
    config.api_key = key;
    config.api_pin = pin;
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

Got Draught(OWClient& c, const std::string& id, const OWDraughtPolicy& policy = {}) {
    Got g;
    c.Draught(id, policy, g.H());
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

// OWDraughtRouteTests.Draught_NoPolicy_GetsTheContext_CompactFalseAlone_TheKeyAlone_AndAnswersThePacketAsServed, and the
// TypeScript SDK's "draught sends the seven policy keys" (its bare call, compact=false alone).
OW_TEST(draught_no_policy_gets_the_context_compact_false_alone_the_key_alone_and_answers_the_packet_as_served) {
    auto fake = std::make_shared<FakeTransport>();
    fake->body = Packet;
    OWClient c = Make(fake);
    Got g = Draught(c, "c1");
    t.Ok(g.reply.Ok(), "answered (" + g.Why() + ")");
    t.Eq(fake->calls.size(), size_t(1), "one request");
    const OWRequest& a = fake->Last();
    t.Eq(a.method, "GET", "");
    t.Eq(a.url, Base + "/character/c1/context?compact=false", "compact=false alone");
    t.Ok(!a.body, "no body");
    t.Eq(HeaderNames(a), "API-Key", "a read: no PIN, no write header");
    t.Ok(g.reply.value == Parse(Packet), "the packet as served");
    const OWJsonValue* now = g.reply.value.Find("now");
    t.Eq(now ? now->Text() : std::string(), "2026-10-31T05:00:00.123456+00:00", "a time stays the string it was");
    const OWJsonValue* style = g.reply.value.Find("style");
    t.Ok(style && style->IsNull(), "a null is an answer");
    t.Ok(!g.reply.value.Has("knowledge"), "an absent section stays absent");
    fake->body = "[]";
    g = Draught(c, "c1");
    t.Ok(g.reply.error && g.reply.error->kind == OWApiError::Kind::Answer, "a packet that is not an object is an error (" +
                                                                                 g.Why() + ")");
}

// OWDraughtRouteTests.Draught_EveryPolicyKey_IsSentInTheTypeScriptSDKsOrder_UnderKeelsNames, and the TypeScript SDK's
// "draught sends the seven policy keys to /character/{id}/context" and "lens is sent as lens=<id>".
OW_TEST(draught_every_policy_key_is_sent_in_the_typescript_sdks_order_under_the_servers_names) {
    auto fake = std::make_shared<FakeTransport>();
    OWClient c = Make(fake);
    OWDraughtPolicy every;
    every.lens = "l/1";
    every.compact = false;
    every.depth = 0;
    every.budget = 20;
    every.since = "4:0196 x";
    every.undated = "exclude";
    every.as_of = -300;
    every.mode = "act";
    every.components = {"self", "events", "messages"};
    Draught(c, "c1", every);
    t.Eq(fake->Last().url, Base + "/character/c1/context?components=self%2Cevents%2Cmessages&mode=act&as_of=-300"
                                  "&undated=exclude&since=4%3A0196%20x&budget=20&depth=0&compact=false&lens=l%2F1",
         "in the TypeScript SDK's order, each value escaped, depth 0 and compact false kept");
    OWDraughtPolicy seven;
    seven.components = {"self", "events"};
    seven.mode = "act";
    seven.as_of = 453;
    seven.undated = "exclude";
    seven.since = "cur";
    seven.budget = 5;
    seven.depth = 0;
    Draught(c, "c1", seven);
    t.Eq(fake->Last().url, Base + "/character/c1/context?components=self%2Cevents&mode=act&as_of=453&undated=exclude"
                                  "&since=cur&budget=5&depth=0&compact=false",
         "the TypeScript SDK's seven keys, compact false after them");
    OWDraughtPolicy lens;
    lens.lens = "l1";
    lens.compact = true;
    Draught(c, "c1", lens);
    t.Eq(fake->Last().url, Base + "/character/c1/context?compact=true&lens=l1", "lens after compact");
    OWDraughtPolicy room;
    room.components = {"room", "proposed"};
    Draught(c, "c1", room);
    t.Eq(fake->Last().url, Base + "/character/c1/context?components=room%2Cproposed&compact=false", "");
    Draught(c, "c1", OWDraughtPolicy{});
    t.Eq(fake->Last().url, Base + "/character/c1/context?compact=false", "empty sends nothing, compact false");
    t.Eq(fake->calls.size(), size_t(5), "each sent");
}

// OWDraughtRouteTests.Draught_Compact_IsSentAsTrueOrFalse_AndLeftOut_FalseIsSent, and the TypeScript SDK's "draught: compact
// is sent as true or false and nothing else; absent, false is sent". Both shapes answer as served.
OW_TEST(draught_compact_is_sent_as_true_or_false_and_left_out_false_is_sent) {
    auto fake = std::make_shared<FakeTransport>();
    fake->body = "{\"world\":{\"id\":\"w\"},\"character\":null}";
    OWClient c = Make(fake);
    OWDraughtPolicy compact;
    compact.compact = true;
    Got g = Draught(c, "c1", compact);
    t.Eq(fake->Last().url, Base + "/character/c1/context?compact=true", "");
    t.Ok(g.reply.value == Parse("{\"world\":{\"id\":\"w\"},\"character\":null}"), "the compact packet as served");
    compact.compact = false;
    Draught(c, "c1", compact);
    t.Eq(fake->Last().url, Base + "/character/c1/context?compact=false", "");
    Draught(c, "c1");
    t.Eq(fake->Last().url, Base + "/character/c1/context?compact=false", "left out, false is sent");
    OWDraughtPolicy beside;
    beside.components = {"room", "proposed"};
    Draught(c, "c1", beside);
    t.Eq(fake->Last().url, Base + "/character/c1/context?components=room%2Cproposed&compact=false",
         "beside other keys, in its place");
    t.Eq(fake->calls.size(), size_t(4), "");
}

// OWDraughtRouteTests.Draught_NoCharacter_OrAComponentThatIsEmptyOrHoldsAComma_IsRefused_NothingSent, with the id held
// to one path segment as every id the client puts in a path is.
OW_TEST(draught_no_character_or_a_bad_component_is_refused_nothing_sent) {
    auto fake = std::make_shared<FakeTransport>();
    OWClient c = Make(fake);
    Refused(t, Draught(c, ""), "not one path segment", "no Character");
    Refused(t, Draught(c, "c/1"), "not one path segment", "an id that is not one segment");
    for (const std::string& bad : {std::string(""), std::string("self,events")}) {
        OWDraughtPolicy p;
        p.components = {"role", bad};
        Refused(t, Draught(c, "c1", p), "each component is one section's name", "component '" + bad + "'");
    }
    t.Eq(fake->calls.size(), size_t(0), "nothing sent");
    OWClientConfig unbuilt;
    unbuilt.api_key = "ow_w_test";
    unbuilt.client = "Not A Name";
    unbuilt.transport = fake;
    OWClient u(std::move(unbuilt));
    Refused(t, Draught(u, "c1"), "OWClient was not built", "a client not built");
    t.Eq(fake->calls.size(), size_t(0), "nothing sent");
}

// OWDraughtRouteTests.Draught_ALegacyKeySendsItsPin_AReadKeyNone: a read, so a legacy key sends its PIN on every request
// (v1 parity), a read key none.
OW_TEST(draught_a_legacy_key_sends_its_pin_a_read_key_none) {
    auto fake = std::make_shared<FakeTransport>();
    OWClient legacy = Make(fake, "0123456789");
    Draught(legacy, "c1");
    t.Eq(fake->Last().url, Base + "/character/c1/context?compact=false", "the draught's route");
    const std::string* pin = fake->Last().Header("API-Pin");
    t.Eq(pin ? *pin : std::string("<absent>"), "1234", "a legacy key's PIN");
    OWClient read = Make(fake, "ow_r_test", "");
    Draught(read, "c1");
    t.Eq(HeaderNames(fake->Last()), "API-Key", "a read key: the key alone");
}
