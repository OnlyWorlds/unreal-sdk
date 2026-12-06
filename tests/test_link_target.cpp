// OWApiError::LinkTarget through a fake transport: a 400 invalid_link names the element the refused link points at in
// the envelope's target_type and target_id. The TypeScript SDK's test (test/v2-client.test.mjs, 4.237.0) ported, with
// a bulk slot's case and the code at another status beside it.

#include "ow_test.h"
#include "fake_transport.h"

#include "OWClient.h"
#include "OWJson.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;

namespace {

const std::string LinkTargetBase = "https://example.test/api/v2";
const std::string LinkTargetId = "b1d0c0de-0000-4000-8000-000000000001";

OWClient LinkTargetClient(const std::shared_ptr<FakeTransport>& fake) {
    OWClientConfig config;
    config.api_key = "ow_w_test";
    config.api_pin = "1234";
    config.base_url = LinkTargetBase;
    config.transport = fake;
    return OWClient(config);
}

// An envelope with `code` and, when given, the two target keys as raw JSON.
std::string LinkRefusal(const char* code, const char* target_type_json, const char* target_id_json) {
    std::string inner = std::string("\"type\":\"invalid_request\",\"code\":\"") + code +
                        "\",\"message\":\"m\",\"param\":\"friends\",\"doc_url\":\"https://example.test/e\"";
    if (target_type_json) inner += std::string(",\"target_type\":") + target_type_json;
    if (target_id_json) inner += std::string(",\"target_id\":") + target_id_json;
    return "{\"error\":{" + inner + "}}";
}

// The error a create of a Character answers when the server says `status` with `body`.
std::optional<OWApiError> LinkRefused(int status, const std::string& body) {
    auto fake = std::make_shared<FakeTransport>();
    fake->Then(status, body);
    std::optional<OWApiError> out;
    LinkTargetClient(fake).Create("character", OWJson::Parse("{\"name\":\"K\"}").value, {},
                                  [&out](OWReply<OWJsonValue> r) { out = r.error; });
    return out;
}

bool NoTarget(const std::optional<OWApiError>& e) { return e.has_value() && !e->LinkTarget(); }

}  // namespace

OW_TEST(link_target_names_the_element_a_400_invalid_link_refused_and_nothing_else) {
    const std::string id_json = "\"" + LinkTargetId + "\"";
    std::optional<OWApiError> e = LinkRefused(400, LinkRefusal("invalid_link", "\"location\"", id_json.c_str()));
    t.Ok(e.has_value(), "an error");
    std::optional<OWLinkTarget> target = e ? e->LinkTarget() : std::nullopt;
    t.Ok(target.has_value(), "a 400 invalid_link with both keys");
    if (target) {
        t.Eq(target->type, "location", "its type");
        t.Eq(target->id, LinkTargetId, "its id");
    }
    // one of the two missing: none
    t.Ok(NoTarget(LinkRefused(400, LinkRefusal("invalid_link", "\"location\"", nullptr))), "target_id missing");
    t.Ok(NoTarget(LinkRefused(400, LinkRefusal("invalid_link", nullptr, id_json.c_str()))), "target_type missing");
    // another code carrying the keys: none
    t.Ok(NoTarget(LinkRefused(400, LinkRefusal("invalid_request", "\"location\"", "\"x\""))), "another code");
    // the code at another status, or a key that is not a string: none
    t.Ok(NoTarget(LinkRefused(422, LinkRefusal("invalid_link", "\"location\"", "\"x\""))), "another status");
    t.Ok(NoTarget(LinkRefused(400, LinkRefusal("invalid_link", "\"location\"", "7"))), "an id that is no string");
    // the client's own refusal, which sends nothing
    t.Ok(!OWApiError::Of(OWApiError::Kind::Refused, "no").LinkTarget(), "the client's own refusal: none");
}

OW_TEST(link_target_is_on_a_bulk_slots_error) {
    auto fake = std::make_shared<FakeTransport>();
    fake->Then(200, "{\"errors\":true,\"items\":[{\"status\":201,\"id\":\"a\"},{\"status\":400,\"error\":" +
                        LinkRefusal("invalid_link", "\"character\"", "\"c1\"").substr(9) + "]}");
    std::optional<OWReply<OWBulkResult>> got;
    LinkTargetClient(fake).Bulk({{"character", OWJson::Parse("{\"name\":\"A\"}").value},
                                 {"character", OWJson::Parse("{\"name\":\"B\",\"friends\":[\"c1\"]}").value}},
                                {}, [&got](OWReply<OWBulkResult> r) { got = std::move(r); });
    t.Ok(got && got->Ok(), "the bulk answered");
    if (!got || !got->Ok() || got->value.items.size() != 2) return t.Fail("two slots");
    t.Ok(!got->value.items[0].error, "the created slot has no error");
    const std::optional<OWApiError>& e = got->value.items[1].error;
    t.Ok(e.has_value(), "the failed slot's error");
    if (!e) return;
    t.Eq(e->code, "invalid_link", "its code");
    std::optional<OWLinkTarget> target = e->LinkTarget();
    t.Ok(target.has_value(), "the failed slot names its target");
    if (target) {
        t.Eq(target->type, "character", "its type");
        t.Eq(target->id, "c1", "its id");
    }
}
