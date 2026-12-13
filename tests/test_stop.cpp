// OWClient::Stop through the fake transport, its answers held (fake_transport.h, `deferred`), as Unreal's HTTP holds
// them: every call in flight answers once, kind Stopped, before Stop returns; a multi-step call (ListAll's pages, an
// upload's ticket and bytes, an OWSync walk, an OWFolderExport) ends as it ends on any failure; and once Stop returns
// nothing touches the client or the cache again, so an owner may destroy both and the late answers are dropped.

#include "ow_test.h"
#include "fake_transport.h"

#include "OWAddress.h"
#include "OWClient.h"
#include "OWFiles.h"
#include "OWFolderExport.h"
#include "OWJson.h"
#include "OWMedia.h"
#include "OWSync.h"
#include "OWWorldCache.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;
using owtest::P;

namespace {

const std::string Base = "https://example.test/api/v2";
const char* const EmptyPage = "{\"data\":[],\"has_more\":false,\"next_cursor\":null}";
const std::string Ticket =
    R"({"ticket":"tkt.sig","upload_url":"https://upload.example/v1/upload","prefix":"u/w1/","max_bytes":8,)"
    R"("exp":1900000000,"uses":1,"issued_to":{"account":"a1","membership":null}})";
const std::string Uploaded =
    R"({"url":"https://media.example/u/w1/x.png","key":"u/w1/x.png","bytes":4,"type":"image/png","etag":"e"})";
const OWBytes Png = {0x89, 0x50, 0x4e, 0x47};

std::shared_ptr<FakeTransport> Held() {
    auto f = std::make_shared<FakeTransport>();
    f->deferred = true;
    return f;
}

OWClientConfig Config(const std::shared_ptr<FakeTransport>& fake) {
    OWClientConfig config;
    config.api_key = "ow_w_test";
    config.api_pin = "1234";
    config.base_url = Base;
    config.transport = fake;
    return config;
}

OWClient Client(const std::shared_ptr<FakeTransport>& fake) { return OWClient(Config(fake)); }

std::string Head(int64_t head) {
    std::string h = std::to_string(head);
    return "{\"cursor\":" + h + ",\"head\":" + h + ",\"changes\":[],\"has_more\":false,\"epoch\":null}";
}

std::string OnePage(const std::string& id, bool more, const std::string& next = "") {
    return "{\"data\":[{\"id\":\"" + id + "\",\"name\":\"" + id + "\"}],\"has_more\":" + (more ? "true" : "false") +
           ",\"next_cursor\":" + (next.empty() ? "null" : "\"" + next + "\"") + "}";
}

// A cache holding two elements, its last sync at cursor 5.
void Fill(OWWorldCache& cache) {
    cache.Upsert("character", OWJson::Parse("{\"id\":\"c1\",\"name\":\"Ana\"}").value);
    cache.Upsert("location", OWJson::Parse("{\"id\":\"l1\",\"name\":\"Moor\"}").value);
    cache.SetCursor(5, "tok-5", std::nullopt, "2026-12-01T00:00:00Z");
}

// Answers at once and keeps every handler after, as an engine request keeps its completion delegate until it is
// destroyed.
struct Keeping : OWTransport {
    std::vector<OWResponseHandler> kept;
    size_t sent = 0;
    void Send(OWRequest, OWResponseHandler done) override {
        ++sent;
        OWResponse r;
        r.status = 200;
        r.body = "{\"id\":\"w\",\"name\":\"n\"}";
        done(r);
        kept.push_back(std::move(done));
    }
};

template <typename T>
struct Got {
    OWReply<T> reply;
    int calls = 0;
    OWHandler<T> H() {
        return [this](OWReply<T> r) {
            reply = std::move(r);
            ++calls;
        };
    }
    bool Stopped() const { return reply.error && reply.error->kind == OWApiError::Kind::Stopped; }
};

}  // namespace

OW_TEST(stop_ends_a_list_all_mid_walk_once_and_sends_no_second_page) {
    auto fake = Held();
    OWClient c = Client(fake);
    fake->Then(200, OnePage("a", true, "n1"));
    fake->Then(200, OnePage("b", false));
    Got<std::vector<OWJsonValue>> g;
    int pages = 0;
    c.ListAll("character", {}, g.H(), [&](int, size_t) { ++pages; });
    t.Eq(fake->Pending(), size_t(1), "the first page in flight");
    c.Stop();
    t.Eq(g.calls, 1, "answered once, before Stop returned");
    t.Ok(g.Stopped(), "kind Stopped");
    t.Ok(g.reply.value.empty(), "no half list");
    t.Ok(!g.reply.response, "no answer came");
    fake->Flush();
    t.Eq(g.calls, 1, "the late page is dropped: no second answer");
    t.Eq(pages, 0, "on_page never ran");
    t.Eq(fake->calls.size(), size_t(1), "no second page sent");
}

OW_TEST(stop_answers_every_call_in_flight_each_once) {
    auto fake = Held();
    OWClient c = Client(fake);
    Got<OWJsonValue> world, one;
    Got<std::vector<OWJsonValue>> all;
    Got<OWChangesPage> tip;
    c.GetWorld(world.H());
    c.Get("character", "c1", {}, one.H());
    c.ListAll("location", {}, all.H());
    c.ChangesHead(tip.H());
    t.Eq(fake->Pending(), size_t(4), "four in flight");
    c.Stop();
    t.Ok(world.calls == 1 && one.calls == 1 && all.calls == 1 && tip.calls == 1, "each answered once");
    t.Ok(world.Stopped() && one.Stopped() && all.Stopped() && tip.Stopped(), "each Stopped");
    fake->Flush();
    t.Ok(world.calls == 1 && one.calls == 1 && all.calls == 1 && tip.calls == 1, "and never again");
    t.Eq(fake->calls.size(), size_t(4), "nothing more sent");
}

OW_TEST(stop_says_what_it_is_in_words) {
    auto fake = Held();
    OWClient c = Client(fake);
    Got<OWJsonValue> g;
    c.Get("character", "c1", {}, g.H());
    c.Stop();
    if (!g.Stopped()) return t.Fail("not Stopped");
    const OWApiError& e = *g.reply.error;
    t.Eq(e.status, 0, "no status");
    t.Eq(e.ToString().rfind("OnlyWorlds stopped: ", 0), size_t(0), "ToString: " + e.ToString());
    t.Ok(e.message.find("GET /character/c1") != std::string::npos, "names the route: " + e.message);
    t.Ok(e.message.find("OWClient::Stop") != std::string::npos, "names the stop: " + e.message);
    t.Ok(e.message.find("landed") == std::string::npos, "a read says nothing of landing: " + e.message);
    t.Ok(!e.retry_after, "no wait to retry after");
    Got<OWJsonValue> w;
    c.Patch("character", "c1", OWJson::Parse("{\"name\":\"Ana\"}").value, {}, w.H());
    c.Stop();
    t.Ok(w.Stopped() && w.reply.error->message.find("PATCH /character/c1") != std::string::npos &&
             w.reply.error->message.find("may still have landed") != std::string::npos,
         "a write says it may have landed: " + (w.reply.error ? w.reply.error->message : std::string("no error")));
}

OW_TEST(stop_mid_baseline_puts_the_cache_back_with_its_cursor_and_lets_go) {
    auto fake = Held();
    OWClient c = Client(fake);
    OWWorldCache cache("w-1", "Test World");
    Fill(cache);
    fake->Then(200, Head(9));
    for (int i = 0; i < 22; ++i) fake->Then(200, OnePage("e" + std::to_string(i), false));
    Got<OWSyncResult> g;
    std::vector<std::string> types;
    OWSync::Baseline(c, cache, g.H(), [&](const std::string& type, size_t) { types.push_back(type); });
    fake->Next();  // the tip: the cache is cleared and the walk begins
    fake->Next();  // the first type
    fake->Next();  // the second
    t.Eq(types.size(), size_t(2), "two types walked");
    t.Ok(cache.Syncing(), "mid-walk");
    c.Stop();
    t.Eq(g.calls, 1, "answered once, before Stop returned");
    t.Ok(g.Stopped(), "kind Stopped");
    t.Ok(!cache.Syncing(), "Syncing cleared");
    t.Eq(cache.Count(), size_t(2), "the cache put back");
    t.Ok(cache.Has("c1") && cache.Has("l1") && !cache.Has("e0"), "as it was, nothing of the walk");
    t.Eq(cache.Cursor(), int64_t(5), "its cursor");
    t.Eq(cache.CursorToken(), std::string("tok-5"), "its token");
    t.Eq(cache.SyncedAt(), std::string("2026-12-01T00:00:00Z"), "its time");
    size_t sent = fake->calls.size();
    fake->Flush();
    t.Eq(g.calls, 1, "no second answer");
    t.Eq(fake->calls.size(), sent, "no next type sent");
    t.Eq(types.size(), size_t(2), "on_type never ran again");
    Got<OWSyncResult> again;
    fake->Then(200, Head(5));
    OWSync::Incremental(c, cache, again.H());
    fake->Flush();
    t.Ok(again.reply.Ok(), "the next sync runs on the same client and cache");
}

OW_TEST(stop_mid_incremental_leaves_the_cursor_and_lets_go) {
    auto fake = Held();
    OWClient c = Client(fake);
    OWWorldCache cache("w-1", "Test World");
    Fill(cache);
    fake->Then(200, Head(9));
    fake->Then(200, "{\"cursor\":\"7:x\",\"has_more\":true,\"head\":9,\"changes\":[{\"op\":\"delete\",\"type\":"
                    "\"character\",\"id\":\"c1\",\"change_seq\":7}]}");
    Got<OWSyncResult> g;
    OWSync::Incremental(c, cache, g.H());
    fake->Next();  // the tip
    fake->Next();  // the first feed page; the next is sent
    t.Eq(fake->Pending(), size_t(1), "the second page in flight");
    c.Stop();
    t.Eq(g.calls, 1, "answered once");
    t.Ok(g.Stopped(), "kind Stopped");
    t.Ok(!cache.Syncing(), "Syncing cleared");
    t.Eq(cache.Cursor(), int64_t(5), "the cursor unmoved, so the next sync replays from where this one began");
    t.Eq(cache.CursorToken(), std::string("tok-5"), "");
    fake->Flush();
    t.Eq(g.calls, 1, "no second answer");
    t.Eq(fake->calls.size(), size_t(3), "nothing more sent");
}

OW_TEST(stop_then_destroying_the_client_and_the_cache_drops_the_late_answers) {
    // The owner's EndPlay: Stop, then destroy both, then the transport answers what it held.
    auto fake = Held();
    auto client = std::make_unique<OWClient>(Config(fake));
    auto cache = std::make_unique<OWWorldCache>("w-1", "Test World");
    Fill(*cache);
    fake->Then(200, Head(9));
    for (int i = 0; i < 22; ++i) fake->Then(200, OnePage("e" + std::to_string(i), false));
    Got<OWSyncResult> sync;
    Got<OWFolderExportReport> export_got;
    int exports = 0;
    std::string folder = OWFiles::Absolute(P().tmp + "/stop-destroy");
    OWFiles::RemoveTree(folder);
    OWSync::Baseline(*client, *cache, sync.H());
    fake->Next();  // the tip: the walk now holds both by reference
    OWFolderExport::Export(*client, folder, {}, [&](OWFolderExportReport) { ++exports; });
    client->Stop();
    if (sync.calls != 1 || exports != 1) {
        // Red: Stop did not end them, so destroying either would leave the walk reading freed memory.
        t.Fail("Stop did not answer the sync and the export before it returned");
        fake->Flush();
        return;
    }
    client.reset();
    cache.reset();
    t.Ok(fake->Pending() > 0, "the transport still holds answers");
    fake->Flush();
    t.Eq(sync.calls, 1, "no second answer from the sync");
    t.Eq(exports, 1, "nor from the export");
    t.Ok(!OWFiles::IsDir(folder), "nothing written");
}

OW_TEST(stop_during_an_uploads_ticket_never_sends_the_bytes) {
    auto fake = Held();
    OWClient c = Client(fake);
    fake->Then(201, Ticket);
    fake->Then(201, Uploaded);
    Got<OWUploadedImage> g;
    OWUploadImageOptions o;
    o.key = "u/w1/x.png";
    c.UploadImage(Png, o, g.H());
    t.Eq(fake->Pending(), size_t(1), "the ticket in flight");
    c.Stop();
    t.Eq(g.calls, 1, "answered once");
    t.Ok(g.Stopped(), "kind Stopped");
    fake->Flush();
    t.Eq(g.calls, 1, "no second answer");
    t.Eq(fake->calls.size(), size_t(1), "the ticket alone: the bytes never sent");
}

OW_TEST(stop_during_an_uploads_bytes_answers_once) {
    auto fake = Held();
    OWClient c = Client(fake);
    fake->Then(201, Ticket);
    fake->Then(201, Uploaded);
    Got<OWUploadedImage> g;
    c.UploadImage(Png, {}, g.H());
    fake->Next();  // the ticket: the bytes are sent
    t.Eq(fake->calls.size(), size_t(2), "the bytes in flight");
    c.Stop();
    t.Eq(g.calls, 1, "answered once");
    t.Ok(g.Stopped(), "kind Stopped");
    t.Ok(g.reply.error && g.reply.error->message.find("upload.example") != std::string::npos &&
             g.reply.error->message.find("tkt.sig") == std::string::npos,
         "names the host, never the ticket");
    fake->Flush();
    t.Eq(g.calls, 1, "the host's late answer dropped");
}

OW_TEST(stop_while_idle_does_nothing_and_the_client_still_sends) {
    auto fake = Held();
    OWClient c = Client(fake);
    c.Stop();
    c.Stop();
    Got<OWJsonValue> g;
    fake->Then(200, "{\"id\":\"w\",\"name\":\"n\"}");
    c.GetWorld(g.H());
    t.Eq(fake->calls.size(), size_t(1), "sent");
    fake->Flush();
    t.Eq(g.calls, 1, "");
    t.Ok(g.reply.Ok(), "answered as usual");
}

OW_TEST(stop_after_an_answer_does_nothing) {
    auto keeping = std::make_shared<Keeping>();
    OWClientConfig config;
    config.api_key = "ow_w_test";
    config.base_url = Base;
    config.transport = keeping;
    OWClient c(std::move(config));
    Got<OWJsonValue> g;
    c.GetWorld(g.H());
    t.Eq(g.calls, 1, "answered");
    c.Stop();
    t.Eq(g.calls, 1, "once: the transport still holds its handler, and Stop does not answer it again");
    t.Ok(g.reply.Ok(), "its value kept");
    t.Eq(keeping->sent, size_t(1), "");
}

OW_TEST(stop_leaves_the_client_usable_for_the_next_call) {
    auto fake = Held();
    OWClient c = Client(fake);
    Got<OWJsonValue> first, second;
    c.GetWorld(first.H());
    c.Stop();
    fake->Then(200, "{\"id\":\"w\",\"name\":\"n\"}");  // the stopped call's answer, held
    fake->Then(200, "{\"id\":\"w\",\"name\":\"n2\"}");
    c.GetWorld(second.H());
    t.Eq(fake->calls.size(), size_t(2), "the call after Stop is sent");
    fake->Flush();
    t.Eq(first.calls, 1, "the stopped call answered once");
    t.Eq(second.calls, 1, "the new one answers");
    t.Ok(second.reply.Ok(), "with its value");
}

OW_TEST(stop_from_inside_on_page_ends_the_walk_with_no_next_page) {
    auto fake = Held();
    OWClient c = Client(fake);
    fake->Then(200, OnePage("a", true, "n1"));
    fake->Then(200, OnePage("b", false));
    Got<std::vector<OWJsonValue>> g;
    c.ListAll("character", {}, g.H(), [&](int, size_t) { c.Stop(); });
    fake->Next();
    t.Eq(g.calls, 1, "answered once, as its handler returned");
    t.Ok(g.Stopped(), "kind Stopped");
    t.Eq(fake->calls.size(), size_t(1), "no next page sent");
    fake->Flush();
    t.Eq(g.calls, 1, "");
}

OW_TEST(stop_refuses_a_call_started_inside_a_stopped_answer) {
    auto fake = Held();
    OWClient c = Client(fake);
    Got<OWJsonValue> inner;
    int outer = 0;
    c.GetWorld([&](OWReply<OWJsonValue>) {
        ++outer;
        c.Me(inner.H());
    });
    c.Stop();
    t.Eq(outer, 1, "the stopped call answered");
    t.Eq(inner.calls, 1, "the call it started answered at once");
    t.Ok(inner.Stopped(), "Stopped");
    t.Eq(fake->calls.size(), size_t(1), "not sent");
    Got<OWJsonValue> after;
    c.Me(after.H());
    t.Eq(fake->calls.size(), size_t(2), "after Stop returned, a call is sent");
}

OW_TEST(stop_ends_a_folder_export_whose_me_was_in_flight_writing_nothing) {
    // The export goes on past a failed /me (it only loses exported_as), so its next reads must be refused, not sent.
    auto fake = Held();
    OWClient c = Client(fake);
    fake->Then(200, "{\"id\":\"w\",\"name\":\"n\"}");
    std::string folder = OWFiles::Absolute(P().tmp + "/stop-export");
    OWFiles::RemoveTree(folder);
    OWFolderExportReport report;
    int calls = 0, progress = 0;
    OWFolderExportOptions o;
    o.on_progress = [&](const std::string&, int, int) { ++progress; };
    OWFolderExport::Export(c, folder, o, [&](OWFolderExportReport r) {
        report = std::move(r);
        ++calls;
    });
    fake->Next();  // the world: /me is sent
    t.Eq(fake->calls.size(), size_t(2), "/me in flight");
    c.Stop();
    t.Eq(calls, 1, "answered once");
    t.Ok(!report.ok, "not ok");
    t.Ok(report.error && report.error->kind == OWApiError::Kind::Stopped, "kind Stopped");
    t.Eq(progress, 0, "no type read");
    t.Eq(fake->calls.size(), size_t(2), "nothing sent after /me");
    fake->Flush();
    t.Eq(calls, 1, "");
    t.Ok(!OWFiles::IsDir(folder), "no folder");
}

OW_TEST(stop_answers_has_changes_without_reading_the_cache) {
    auto fake = Held();
    auto client = std::make_unique<OWClient>(Config(fake));
    auto cache = std::make_unique<OWWorldCache>("w-1", "Test World");
    Got<bool> g;
    OWSync::HasChanges(*client, *cache, g.H());
    client->Stop();
    cache.reset();
    client.reset();
    t.Eq(g.calls, 1, "once");
    t.Ok(g.Stopped(), "kind Stopped");
    fake->Flush();
    t.Eq(g.calls, 1, "");
}

OW_TEST(stop_lets_a_handler_destroy_the_client_while_it_answers) {
    auto fake = Held();
    auto client = std::make_unique<OWClient>(Config(fake));
    Got<OWJsonValue> second;
    int first = 0;
    client->GetWorld([&](OWReply<OWJsonValue>) {
        ++first;
        client.reset();  // the owner goes inside the first answer
    });
    client->Me(second.H());
    OWClient* raw = client.get();
    raw->Stop();
    t.Eq(first, 1, "the first answered");
    t.Eq(second.calls, 1, "the second still answered, after the client was gone");
    t.Ok(second.Stopped(), "Stopped");
    fake->Flush();
    t.Eq(second.calls, 1, "");
}

OW_TEST(stop_on_a_moved_from_client_does_nothing) {
    auto fake = Held();
    OWClient a = Client(fake);
    OWClient b = std::move(a);
    a.Stop();  // NOLINT: a moved-from client holds nothing to stop
    Got<OWJsonValue> g;
    b.GetWorld(g.H());
    t.Eq(fake->calls.size(), size_t(1), "the moved-to client sends");
}
