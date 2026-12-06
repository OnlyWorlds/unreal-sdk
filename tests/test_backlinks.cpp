// OWClient::Backlinks: one page of GET /{type}/{id}/backlinks, what links to an element, through a fake transport. Its
// query, its path and the page it reads. The world reads of an account token and of no key are test_client.cpp's sweep;
// the keys held to keel's document are test_client_wire.cpp's. Mirrors the TypeScript SDK's backlinks (4.235.0) and the
// Unity SDK's OWBacklinksTests.

#include "ow_test.h"
#include "fake_transport.h"

#include "OWClient.h"
#include "OWJson.h"

#include <cstddef>
#include <memory>
#include <string>
#include <utility>

using namespace OnlyWorlds;
using owtest::FakeTransport;

namespace {

const std::string Base = "https://example.test/api/v2";

std::shared_ptr<FakeTransport> Fake(const std::string& body) {
    auto f = std::make_shared<FakeTransport>();
    f->body = body;
    return f;
}

OWClient Make(const std::shared_ptr<FakeTransport>& fake, int64_t page_size = 0) {
    OWClientConfig config;
    config.api_key = "ow_r_test";
    config.base_url = Base;
    config.transport = fake;
    if (page_size > 0) config.page_size = page_size;
    return OWClient(std::move(config));
}

struct Got {
    OWReply<OWBacklinks> reply;
    int calls = 0;
    OWHandler<OWBacklinks> H() {
        return [this](OWReply<OWBacklinks> r) {
            reply = std::move(r);
            ++calls;
        };
    }
};

std::string Joined(const std::vector<std::string>& v) {
    std::string out;
    for (const std::string& s : v) out += (out.empty() ? "" : ",") + s;
    return out;
}

}  // namespace

OW_TEST(backlinks_bare_sends_the_clients_page_size_and_nothing_else) {
    auto fake = Fake("{\"data\":[],\"has_more\":false,\"next_cursor\":null}");
    OWClient c = Make(fake, 50);
    Got g;
    c.Backlinks("location", "l1", {}, g.H());
    t.Eq(g.calls, 1, "answered once");
    t.Ok(!g.reply.error, "answered");
    t.Eq(fake->Last().method, "GET", "");
    t.Eq(fake->Last().url, Base + "/location/l1/backlinks?limit=50", "the route, the page size alone");
}

OW_TEST(backlinks_every_option_goes_in_the_typescript_sdks_order_fields_joined_by_commas) {
    auto fake = Fake("{\"data\":[],\"has_more\":false}");
    OWClient c = Make(fake);
    OWBacklinksOptions o;
    o.view_as = "public";
    o.cursor = "c 2";
    o.limit = 7;
    o.fields = {"name", "birthplace"};
    o.field = "location";
    o.source_type = "character";
    Got g;
    c.Backlinks("location", "l1", o, g.H());
    t.Eq(fake->Last().url,
         Base + "/location/l1/backlinks?source_type=character&field=location&fields=name%2Cbirthplace&limit=7"
                "&cursor=c%202&as=public",
         "");
}

OW_TEST(backlinks_the_type_and_the_id_are_each_one_path_segment_nothing_sent) {
    auto fake = Fake("{}");
    OWClient c = Make(fake);
    Got g;
    c.Backlinks("location", "a/b", {}, g.H());
    t.Ok(g.reply.error && g.reply.error->kind == OWApiError::Kind::Refused, "an id with a slash is refused");
    c.Backlinks("", "l1", {}, g.H());
    t.Ok(g.reply.error && g.reply.error->kind == OWApiError::Kind::Refused, "an empty type is refused");
    t.Eq(fake->calls.size(), size_t(0), "nothing sent");
}

OW_TEST(backlinks_the_first_page_reads_its_rows_their_marks_the_counts_and_the_total) {
    auto fake = Fake(
        "{\"data\":[{\"id\":\"c1\",\"type\":\"character\",\"name\":\"Mira\",\"supertype\":\"ferrywoman\",\"subtype\":\"\","
        "\"via\":[\"location\",\"birthplace\"],\"known_of\":true,\"x_record\":\"ledger\",\"birthplace\":\"l1\"},"
        "{\"id\":\"p1\",\"type\":\"pin\",\"name\":\"Ostvik\",\"supertype\":\"\",\"subtype\":\"\",\"via\":[\"element\"],"
        "\"hidden\":true}],\"has_more\":true,\"next_cursor\":\"n1\",\"counts\":{\"character\":{\"elements\":1,"
        "\"fields\":{\"location\":1,\"birthplace\":1}},\"pin\":{\"elements\":1,\"fields\":{\"element\":1}},"
        "\"event\":{\"elements\":0,\"fields\":{}}},\"total\":2}");
    OWClient c = Make(fake);
    Got g;
    c.Backlinks("location", "l1", {}, g.H());
    t.Ok(!g.reply.error, "answered");
    const OWBacklinks& page = g.reply.value;
    t.Eq(page.data.size(), size_t(2), "");
    if (page.data.size() != 2) return;
    const OWBacklinkRow& mira = page.data[0];
    t.Eq(mira.id + "|" + mira.type + "|" + mira.name + "|" + mira.supertype + "|" + mira.subtype,
         std::string("c1|character|Mira|ferrywoman|"), "");
    t.Eq(Joined(mira.via), "location,birthplace", "");
    t.Ok(mira.known_of == std::optional<bool>(true), "known_of");
    t.Ok(!mira.hidden.has_value(), "a row that does not say");
    t.Eq(OWJson::Stringify(mira.extra), OWJson::Stringify(OWJson::Parse("{\"x_record\":\"ledger\",\"birthplace\":\"l1\"}").value),
         "a mark, and a key asked for with fields, kept in the order served");
    t.Ok(page.data[1].hidden == std::optional<bool>(true), "hidden");
    t.Eq(Joined(page.data[1].via), "element", "a Pin's element");
    t.Ok(page.has_more, "");
    t.Eq(page.next_cursor, "n1", "");
    t.Ok(page.total == std::optional<int64_t>(2), "total");
    t.Ok(page.counts.has_value(), "counts on the first page");
    if (!page.counts) return;
    t.Eq(page.counts->size(), size_t(3), "every type, zeros included");
    t.Eq(page.counts->at("character").elements, int64_t(1), "");
    t.Eq(page.counts->at("character").fields.at("birthplace"), int64_t(1), "");
    t.Eq(page.counts->at("event").elements, int64_t(0), "zeros included");
    t.Eq(page.counts->at("event").fields.size(), size_t(0), "");
}

OW_TEST(backlinks_a_later_page_has_no_counts_and_no_total) {
    auto fake = Fake("{\"data\":[],\"has_more\":false,\"next_cursor\":null}");
    OWClient c = Make(fake);
    OWBacklinksOptions o;
    o.cursor = "n1";
    Got g;
    c.Backlinks("location", "l1", o, g.H());
    t.Ok(!g.reply.error, "answered");
    t.Ok(!g.reply.value.counts.has_value(), "no counts");
    t.Ok(!g.reply.value.total.has_value(), "no total");
    t.Eq(g.reply.value.next_cursor, "", "");
    t.Ok(!g.reply.value.has_more, "");
    t.Eq(g.reply.value.data.size(), size_t(0), "");
}
