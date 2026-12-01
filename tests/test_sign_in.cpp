// Sign in with OnlyWorlds (OWSignIn.h) through a fake keel (tests/fake_transport.h): no test touches the network. PKCE
// and base64url on RFC 7636's vectors; the games' begin and layer A's, their URLs byte for byte; the return read and
// answered as a listener reads it (ReadReturn, ReturnPage); the exchange's body, its answers and keel's refusals; the
// games' read-only check and the token's own revoke; the account routes a signed-in game sends (ListAccountWorlds,
// RevokeAccountToken) and NeedsSignIn. Ported from the Unity SDK's OWSignInTests and OWAccountRouteTests, with the games'
// sign-in's own cases. The exchange's answers are keel's (accounts/signin_api.py, exchange_signin_code); every token,
// code and id here is made up.

#include "ow_test.h"
#include "fake_transport.h"
#include "sha256.h"

#include "OWClient.h"
#include "OWJson.h"
#include "OWSignIn.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;

namespace {

const std::string Base = "https://example.test/api/v2";
const std::string Site = "https://example.test";
const int Port = 54321;
const std::string Return = "http://127.0.0.1:54321/signin/callback";

// A source that counts: byte i of the n-th draw is (start + i), so the state and the verifier are known and differ.
OWRandomSource Counting() {
    auto next = std::make_shared<uint8_t>(0);
    return [next](uint8_t* out, size_t size) {
        for (size_t i = 0; i < size; ++i) out[i] = (*next)++;
        return true;
    };
}

std::string B64(uint8_t from, size_t size) {
    std::vector<uint8_t> b(size);
    for (size_t i = 0; i < size; ++i) b[i] = static_cast<uint8_t>(from + i);
    return OWSignIn::Base64Url(b.data(), b.size());
}

OWJoinConfig Where(const std::shared_ptr<FakeTransport>& t) {
    OWJoinConfig w;
    w.transport = t;
    w.base_url = Base;
    return w;
}

OWSignInBegun Game() {
    OWSignInStart s = OWSignIn::BeginForGame(Port, Base, Counting());
    return s.value;
}

std::string ReturnOf(const OWSignInBegun& b, const std::string& query = "code=c1") {
    return b.redirect_uri + "?" + query + "&state=" + b.state;
}

std::string Answer(const std::string& expires_at = "2026-12-31T07:03:00.123456+00:00",
                   const std::string& tail = ",\"scope\":\"world:read\"", const std::string& token_id = "\"t1\"") {
    return "{\"token\":\"ow_a_new\",\"token_id\":" + token_id + ",\"token_type\":\"bearer\",\"expires_at\":" +
           (expires_at.empty() ? std::string("null") : "\"" + expires_at + "\"") +
           ",\"account\":{\"id\":\"u1\",\"username\":\"ann\"}" + tail + "}";
}

struct Got {
    int calls = 0;
    OWSignInReply last;
};

OWSignInHandler Keep(Got& g) {
    return [&g](OWSignInReply r) {
        ++g.calls;
        g.last = std::move(r);
    };
}

bool Holds(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

}  // namespace

// -- PKCE and base64url (Unity: Pkce_MatchesRfc7636AppendixB_AndBase64UrlHasNoPadding) --------------------------------

OW_TEST(signin_pkce_matches_rfc7636_appendix_b_and_base64url_has_no_padding) {
    t.Eq(OWSignIn::PkceChallenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"),
         std::string("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"), "RFC 7636 B");
    const uint8_t ff[] = {251, 255};
    t.Eq(OWSignIn::Base64Url(ff, 2), std::string("-_8"), "the url alphabet");
    t.Eq(OWSignIn::Base64Url(nullptr, 0), std::string(""), "nothing");
    const uint8_t abc[] = {1, 2, 3};
    t.Eq(OWSignIn::Base64Url(abc, 3), std::string("AQID"), "no padding");
}

// The core's own SHA-256 against the tests' copy, a second implementation, across the block's edges.
OW_TEST(signin_pkce_hash_agrees_with_the_tests_sha256_at_every_block_edge) {
    for (size_t n : {0u, 1u, 43u, 55u, 56u, 63u, 64u, 65u, 119u, 128u, 1000u}) {
        std::string v(n, 'a');
        for (size_t i = 0; i < n; ++i) v[i] = static_cast<char>('A' + (i * 7) % 26);
        std::string hex = owtest::Sha256Hex(reinterpret_cast<const uint8_t*>(v.data()), v.size());
        std::vector<uint8_t> bytes;
        for (size_t i = 0; i + 1 < hex.size(); i += 2) bytes.push_back(static_cast<uint8_t>(std::stoi(hex.substr(i, 2), nullptr, 16)));
        t.Eq(OWSignIn::PkceChallenge(v), OWSignIn::Base64Url(bytes.data(), bytes.size()), "length " + std::to_string(n));
    }
}

// -- The games' begin ------------------------------------------------------------------------------------------------

OW_TEST(signin_games_entry_is_keels_live_entry) {
    t.Eq(std::string(OWSignIn::GamesClientId), std::string("worlds-only-games"), "the client id");
    t.Eq(std::string(OWSignIn::GamesReturnPath), std::string("/signin/callback"), "the return path");
    t.Eq(std::string(OWSignIn::ReadScope), std::string("world:read"), "the read scope");
    t.Eq(OWSignIn::MaxConnections, 16, "at most 16 connections at once");
}

OW_TEST(signin_games_begin_builds_the_authorize_url_byte_for_byte) {
    OWSignInStart s = OWSignIn::BeginForGame(Port, Base, Counting());
    t.Ok(s.Ok(), "begun");
    const OWSignInBegun& b = s.value;
    t.Eq(b.state, B64(0, 32), "the state: the first 32 bytes drawn");
    t.Eq(b.verifier, B64(32, 32), "the verifier: the next 32, drawn separately");
    t.Eq(b.state.size(), size_t(43), "43 characters");
    t.Eq(b.client_id, std::string("worlds-only-games"), "the games' id");
    t.Eq(b.redirect_uri, Return, "127.0.0.1 with the bound port and the path");
    t.Ok(b.scope && *b.scope == "world:read", "world:read always");
    t.Ok(b.policy == OWSignInPolicy::GamesReadOnly, "the read-only check is on");
    t.Ok(b.pending, "pending");
    t.Eq(b.url,
         Site + "/signin/authorize?client_id=worlds-only-games&redirect_uri=http%3A%2F%2F127.0.0.1%3A54321%2Fsignin%2F"
                "callback&state=" + b.state + "&code_challenge=" + OWSignIn::PkceChallenge(b.verifier) +
             "&code_challenge_method=S256&scope=world%3Aread",
         "the URL");
    t.Ok(!Holds(b.url, b.verifier), "the verifier never in the URL");

    OWSignInStart prod = OWSignIn::BeginForGame(Port);
    t.Ok(prod.Ok() && prod.value.url.rfind("https://www.onlyworlds.com/signin/authorize?client_id=worlds-only-games&", 0) == 0,
         "no base: onlyworlds.com's site");
    OWSignInStart again = OWSignIn::BeginForGame(Port);
    t.Ok(again.value.state != prod.value.state && again.value.verifier != prod.value.verifier &&
             prod.value.state != prod.value.verifier,
         "the platform's source: fresh for every sign-in, state and verifier apart");
    t.Eq(prod.value.verifier.size(), size_t(43), "the platform's verifier: 43 characters");
}

OW_TEST(signin_games_begin_refuses_a_bad_port_and_a_failing_source) {
    for (int p : {0, -1, 65536}) {
        OWSignInStart s = OWSignIn::BeginForGame(p, Base, Counting());
        t.Ok(!s.Ok() && s.error->reason == OWSignInReason::Failed, "port " + std::to_string(p));
    }
    OWSignInStart s = OWSignIn::BeginForGame(Port, Base, [](uint8_t*, size_t) { return false; });
    t.Ok(!s.Ok() && s.error->reason == OWSignInReason::Failed, "a source that fails");
    t.Ok(s.Ok() || Holds(s.error->message, "could not make a secure sign-in"), "its words");
    t.Ok(s.value.url.empty(), "no URL to open");
}

// -- Layer A's begin (Unity: SignInWithOnlyWorlds_*) ------------------------------------------------------------------

OW_TEST(signin_begin_layer_a_builds_the_url_and_asks_scope_only_when_given) {
    OWSignInStart plain = OWSignIn::Begin("maps", "https://maps.example.test/signin/callback", std::nullopt, Base, Counting());
    t.Ok(plain.Ok(), "begun");
    t.Eq(plain.value.url,
         Site + "/signin/authorize?client_id=maps&redirect_uri=https%3A%2F%2Fmaps.example.test%2Fsignin%2Fcallback&state=" +
             plain.value.state + "&code_challenge=" + OWSignIn::PkceChallenge(plain.value.verifier) +
             "&code_challenge_method=S256",
         "no scope asked: none sent");
    t.Ok(!plain.value.scope && plain.value.policy == OWSignInPolicy::Plain, "layer A: no check of its own");
    OWSignInStart read = OWSignIn::Begin("maps", Return, std::string("world:read"), Base, Counting());
    const std::string tail = "&scope=world%3Aread";
    t.Ok(read.Ok() && read.value.url.size() > tail.size() &&
             read.value.url.substr(read.value.url.size() - tail.size()) == tail,
         "world:read at the end");
    OWSignInStart tilde = OWSignIn::Begin("a b~c*", Return, std::nullopt, Base, Counting());
    t.Ok(Holds(tilde.value.url, "client_id=a+b%7Ec*&"), "written as URLSearchParams writes it");
}

OW_TEST(signin_begin_layer_a_refuses_what_keel_cannot_match) {
    struct Case { std::string client, uri; std::optional<std::string> scope; };
    const std::vector<Case> refused = {
        {"", Return, std::nullopt},
        {"maps", Return, std::string("world:write")},
        {"maps", "http://localhost:8080/cb", std::nullopt},
        {"maps", "http://127.0.0.1/cb", std::nullopt},
        {"maps", "http://127.0.0.1:0/cb", std::nullopt},
        {"maps", "http://127.0.0.1:70000/cb", std::nullopt},
        {"maps", "http://example.test:80/cb", std::nullopt},
        {"maps", "http://127.0.0.1:8080", std::nullopt},
        {"maps", "https://maps.example.test/cb?x=1", std::nullopt},
        {"maps", "https://maps.example.test/cb#f", std::nullopt},
        {"maps", "https://Maps.example.test/cb", std::nullopt},
        {"maps", "https://maps.example.test/a/../cb", std::nullopt},
        {"maps", "javascript://x", std::nullopt},
        {"maps", "no-scheme", std::nullopt},
        {"maps", "https://maps.example.test/c b", std::nullopt},
    };
    for (const Case& c : refused) {
        OWSignInStart s = OWSignIn::Begin(c.client, c.uri, c.scope, Base, Counting());
        t.Ok(!s.Ok() && s.error->reason == OWSignInReason::Failed, "refused: " + c.client + " " + c.uri);
    }
    for (const std::string& uri : {std::string("http://127.0.0.1:8080/cb"), std::string("http://[::1]:8080/cb"),
                                   std::string("https://maps.example.test/cb"), std::string("obsidian://onlyworlds-signin")}) {
        t.Ok(OWSignIn::Begin("maps", uri, std::nullopt, Base, Counting()).Ok(), "taken: " + uri);
    }
}

// -- Complete: the exchange (Unity: CompleteSignIn_*) -----------------------------------------------------------------

OW_TEST(signin_complete_trades_the_code_once_with_the_five_keys_and_reads_the_answer) {
    auto f = std::make_shared<FakeTransport>();
    f->Then(200, Answer());
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
    t.Eq(g.calls, 1, "answered once");
    t.Ok(g.last.Ok(), "signed in");
    t.Eq(f->calls.size(), size_t(1), "one request");
    const OWRequest& r = f->Last();
    t.Eq(r.method, std::string("POST"), "a POST");
    t.Eq(r.url, Base + "/auth/token", "to /auth/token");
    t.Eq(r.headers.size(), size_t(1), "one header");
    t.Ok(r.Header("Content-Type") && *r.Header("Content-Type") == "application/json", "Content-Type alone");
    t.Ok(r.body && *r.body == "{\"grant_type\":\"authorization_code\",\"code\":\"c1\",\"code_verifier\":\"" + b.verifier +
                                   "\",\"client_id\":\"worlds-only-games\",\"redirect_uri\":\"" + Return + "\"}",
         "the five keys in order, no scope, no ai_uses");
    t.Ok(!b.pending, "spent");
    const OWSignInResult& v = g.last.value;
    t.Eq(v.token, std::string("ow_a_new"), "the token");
    t.Ok(v.token_id && *v.token_id == "t1", "its id");
    t.Eq(v.token_type, std::string("bearer"), "bearer");
    t.Ok(v.expires_at && *v.expires_at == "2026-12-31T07:03:00.123456+00:00", "expires_at as served");
    t.Ok(v.expires_at_unix && *v.expires_at_unix == 1798700580, "expires_at as Unix seconds");
    t.Eq(v.account.id, std::string("u1"), "the account");
    t.Eq(v.account.username, std::string("ann"), "the person's name, from the answer");
    t.Ok(v.scope && *v.scope == "world:read", "read-only");
}

// keel writes Python's isoformat: microseconds when there are any, and an offset; each form is the same instant.
OW_TEST(signin_complete_reads_expires_at_in_each_form_keel_writes) {
    const std::vector<std::pair<std::string, std::optional<int64_t>>> forms = {
        {"2026-12-31T07:03:00.123456+00:00", 1798700580},
        {"2026-12-31T07:03:00+00:00", 1798700580},
        {"2026-12-31T08:03:00.5+01:00", 1798700580},
        {"2026-12-31T01:33:00-05:30", 1798700580},
        {"2026-12-31T07:03:00Z", 1798700580},
        {"not a time", std::nullopt},
    };
    for (const auto& [form, unix] : forms) {
        auto f = std::make_shared<FakeTransport>();
        f->Then(200, Answer(form));
        OWSignInBegun b = Game();
        Got g;
        OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
        t.Ok(g.last.Ok() && g.last.value.expires_at && *g.last.value.expires_at == form, "as served: " + form);
        t.Ok(g.last.value.expires_at_unix == unix, "as Unix seconds: " + form);
    }
    auto f = std::make_shared<FakeTransport>();
    f->Then(200, Answer(""));
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
    t.Ok(g.last.Ok() && !g.last.value.expires_at && !g.last.value.expires_at_unix, "null: no end");
    t.Ok(!g.last.value.IsExpired(4102444800), "no end is never expired");
}

OW_TEST(signin_result_is_expired_on_either_side_of_its_end) {
    OWSignInResult r;
    r.expires_at_unix = 1000;
    t.Ok(!r.IsExpired(999), "before");
    t.Ok(r.IsExpired(1000), "at");
    t.Ok(r.IsExpired(1001), "after");
}

// Unity: CompleteSignIn_RefusesAWrongState_AndLeavesItPending; AForgedCustomSchemeReturn_LeavesTheSignInPending (here a
// loopback return with another state).
OW_TEST(signin_complete_leaves_the_sign_in_pending_on_another_state) {
    auto f = std::make_shared<FakeTransport>();
    f->Then(200, Answer());
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, Return + "?code=c9&state=forged", Where(f), Keep(g));
    t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::StateMismatch, "state_mismatch");
    t.Ok(b.pending && f->calls.empty(), "still pending, nothing sent");
    OWSignIn::Complete(b, Return + "?code=c9", Where(f), Keep(g));
    t.Ok(!g.last.Ok() && b.pending && f->calls.empty(), "no state: the same");
    OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
    t.Ok(g.last.Ok() && f->calls.size() == 1, "the real return then signs in");
    OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
    t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::StateMismatch && f->calls.size() == 1,
         "spent: a second return sends nothing");
}

// Unity: CompleteSignIn_HoldsTheSchemeHostAndPathExactly.
OW_TEST(signin_complete_holds_the_page_exactly) {
    for (const std::string& page : {std::string("http://127.0.0.1:54322/signin/callback"),
                                    std::string("http://127.0.0.1:54321/signin/callback/"),
                                    std::string("http://127.0.0.1:54321/signin"),
                                    std::string("https://127.0.0.1:54321/signin/callback")}) {
        auto f = std::make_shared<FakeTransport>();
        OWSignInBegun b = Game();
        Got g;
        OWSignIn::Complete(b, page + "?code=c1&state=" + b.state, Where(f), Keep(g));
        t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::StateMismatch, "another page: " + page);
        t.Ok(!b.pending && f->calls.empty(), "spent, nothing sent: " + page);
    }
}

// Unity: CompleteSignIn_ReadsKeelsCancelAsCancelled.
OW_TEST(signin_complete_reads_keels_cancel_and_other_errors) {
    auto f = std::make_shared<FakeTransport>();
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, ReturnOf(b, "error=access_denied"), Where(f), Keep(g));
    t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::Cancelled, "cancelled");
    t.Ok(!b.pending && f->calls.empty(), "spent, nothing sent");
    OWSignInBegun b2 = Game();
    OWSignIn::Complete(b2, ReturnOf(b2, "error=server_error"), Where(f), Keep(g));
    t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::Failed && g.last.error->code == "server_error",
         "another error: failed, its code kept");
    OWSignInBegun b3 = Game();
    OWSignIn::Complete(b3, ReturnOf(b3, "error=access_denied&code=c1"), Where(f), Keep(g));
    t.Ok(f->calls.size() == 1, "a code beside an error is traded");
}

// Unity: CompleteSignIn_ReadsKeelsRefusals.
OW_TEST(signin_complete_reads_keels_refusals) {
    struct Case { int status; std::string body; OWHeaders headers; const char* reason; };
    const std::vector<Case> cases = {
        {400, "{\"error\":{\"type\":\"invalid_request\",\"code\":\"invalid_grant\",\"message\":\"used\"}}", {}, OWSignInReason::InvalidGrant},
        {429, "{\"error\":{\"code\":\"rate_limited\",\"message\":\"Too many\"}}", {{"retry-after", "120"}}, OWSignInReason::RateLimited},
        {500, "<html>busy</html>", {}, OWSignInReason::Failed},
        {200, "{\"token_id\":\"t1\"}", {}, OWSignInReason::Failed},
        {200, "not json", {}, OWSignInReason::Failed},
        {422, "{\"error\":{\"code\":\"invalid_request\",\"param\":\"ai_uses\",\"message\":\"no\"}}", {}, OWSignInReason::Failed},
    };
    for (const Case& c : cases) {
        auto f = std::make_shared<FakeTransport>();
        f->Then(c.status, c.body, c.headers);
        OWSignInBegun b = Game();
        Got g;
        OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
        t.Ok(!g.last.Ok() && g.last.error->reason == c.reason, std::to_string(c.status) + " is " + c.reason);
        t.Eq(g.last.error ? g.last.error->status : -1, c.status, "its status");
    }
    auto f = std::make_shared<FakeTransport>();
    f->Then(429, "{}", {{"Retry-After", "120"}});
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
    t.Ok(g.last.error && g.last.error->retry_after == 120, "Retry-After read");
    auto off = std::make_shared<FakeTransport>();
    off->Fail("no connection");
    OWSignInBegun b2 = Game();
    OWSignIn::Complete(b2, ReturnOf(b2), Where(off), Keep(g));
    t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::Offline, "no answer: offline");
}

OW_TEST(signin_complete_without_a_transport_refuses_and_spends_nothing) {
    OWSignInBegun b = Game();
    Got g;
    OWJoinConfig none;
    none.transport = nullptr;
    OWSignIn::Complete(b, ReturnOf(b), none, Keep(g));
    t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::Failed && b.pending, "refused, still pending");
}

OW_TEST(signin_complete_answers_once_when_a_transport_answers_twice) {
    auto f = std::make_shared<FakeTransport>();
    f->answer_twice = true;
    f->Then(200, Answer());
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
    t.Eq(g.calls, 1, "once");
}

// -- The games' read-only check (A12) -----------------------------------------------------------------------------------

OW_TEST(signin_games_answer_not_read_only_sends_the_tokens_own_revoke_and_does_not_wait) {
    auto f = std::make_shared<FakeTransport>();
    f->deferred = true;
    f->Then(200, Answer("2026-12-31T07:03:00+00:00", ""));
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
    t.Eq(g.calls, 0, "nothing until keel answers");
    t.Eq(f->Pending(), size_t(1), "the exchange held");
    // Flush answers what is held and what is sent while answering: the exchange, then the revoke it sent.
    t.Eq(f->Flush(), size_t(2), "the exchange, then the revoke");
    t.Eq(g.calls, 1, "answered once");
    t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::NotReadOnly, "not_read_only");
    t.Ok(g.last.value.token.empty(), "no token handed out");
    t.Eq(f->calls.size(), size_t(2), "two requests");
    const OWRequest& r = f->calls.back();
    t.Eq(r.method, std::string("DELETE"), "a DELETE");
    t.Eq(r.url, Base + "/account/tokens/t1", "the token's own row");
    t.Ok(r.Header("Authorization") && *r.Header("Authorization") == "Bearer ow_a_new", "the token as its own bearer");
    t.Ok(!r.body, "no body");
    t.Ok(Holds(g.last.error->message, "asked OnlyWorlds to end it"), "the words say a revoke was sent");
    t.Ok(!Holds(g.last.error->ToString(), "ow_a_new") && !Holds(g.last.error->message, "_new"), "no token in it");
}

// The outcome does not wait for the revoke: it is answered before the revoke is.
OW_TEST(signin_games_not_read_only_is_answered_before_the_revoke_is) {
    struct Stepper : OWTransport {
        std::vector<OWRequest> calls;
        std::vector<OWResponseHandler> held;
        void Send(OWRequest request, OWResponseHandler done) override {
            calls.push_back(std::move(request));
            held.push_back(std::move(done));
        }
    };
    auto s = std::make_shared<Stepper>();
    OWJoinConfig w;
    w.transport = s;
    w.base_url = Base;
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, ReturnOf(b), w, Keep(g));
    OWResponse ok;
    ok.status = 200;
    ok.body = Answer("2026-12-31T07:03:00+00:00", ",\"scope\":\"\"");
    s->held[0](ok);
    t.Eq(s->calls.size(), size_t(2), "the revoke sent");
    t.Eq(g.calls, 1, "answered with the revoke still unanswered");
    t.Ok(g.last.error && g.last.error->reason == OWSignInReason::NotReadOnly, "not_read_only, an empty scope too");
    OWResponse fail;
    fail.status = 500;
    s->held[1](fail);
    t.Eq(g.calls, 1, "the revoke's answer is read by nobody");
}

OW_TEST(signin_games_not_read_only_with_no_token_id_sends_nothing_more) {
    for (const std::string& id : {std::string("null"), std::string("\"\""), std::string("7")}) {
        auto f = std::make_shared<FakeTransport>();
        f->Then(200, Answer("2026-12-31T07:03:00+00:00", ",\"scope\":\"world:write\"", id));
        OWSignInBegun b = Game();
        Got g;
        OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
        t.Ok(!g.last.Ok() && g.last.error->reason == OWSignInReason::NotReadOnly, "not_read_only: token_id " + id);
        t.Eq(f->calls.size(), size_t(1), "no revoke without an id: " + id);
        t.Ok(Holds(g.last.error->message, "could not end it"), "the words say it could not be ended: " + id);
    }
}

OW_TEST(signin_layer_a_takes_an_answer_without_scope_as_it_comes) {
    auto f = std::make_shared<FakeTransport>();
    f->Then(200, Answer("2026-12-31T07:03:00+00:00", ""));
    OWSignInBegun b = OWSignIn::Begin("maps", Return, std::nullopt, Base, Counting()).value;
    Got g;
    OWSignIn::Complete(b, ReturnOf(b), Where(f), Keep(g));
    t.Ok(g.last.Ok() && !g.last.value.scope, "signed in, no scope");
    t.Eq(f->calls.size(), size_t(1), "no revoke");
}

// -- Secrets (Unity: CompleteSignIn_NeitherTheCodeNorTheVerifier_ReachesAnError, every printed form) -----------------------

OW_TEST(signin_no_token_code_or_verifier_in_any_printed_form) {
    auto f = std::make_shared<FakeTransport>();
    f->Then(400, "{\"error\":{\"code\":\"invalid_grant\",\"message\":\"code csecret-1 and ow_a_leak\"}}");
    OWSignInBegun b = Game();
    Got g;
    OWSignIn::Complete(b, ReturnOf(b, "code=csecret-1"), Where(f), Keep(g));
    t.Ok(g.last.error && !Holds(g.last.error->message, "csecret-1") && !Holds(g.last.error->ToString(), "csecret-1"),
         "keel's words that echo the code are replaced");
    t.Ok(!Holds(b.ToString(), b.verifier) && !Holds(b.ToString(), b.state), "the begun record prints no secret");

    auto ok = std::make_shared<FakeTransport>();
    ok->Then(200, Answer());
    OWSignInBegun b2 = Game();
    OWSignIn::Complete(b2, ReturnOf(b2), Where(ok), Keep(g));
    const std::string shown = g.last.value.ToString();
    t.Ok(!Holds(shown, "ow_a_new") && !Holds(shown, "_new") && !Holds(shown, "new)"), "no token, no tail: " + shown);
    t.Ok(Holds(shown, "ann") && Holds(shown, "2026-12-31T07:03:00.123456+00:00"), "who, and until when");

    auto leak = std::make_shared<FakeTransport>();
    leak->Then(500, "{\"error\":{\"message\":\"failed for ow_a_new\"},\"token\":\"ow_a_new\"}");
    OWSignInBegun b3 = Game();
    OWSignIn::Complete(b3, ReturnOf(b3), Where(leak), Keep(g));
    t.Ok(g.last.error && !Holds(g.last.error->ToString(), b3.verifier), "the verifier never");
}

// -- The listener's pure half ------------------------------------------------------------------------------------------

namespace {

std::string Head(const std::string& line, const std::string& host = "127.0.0.1:54321", const std::string& more = "") {
    return line + "\r\nHost: " + host + "\r\nUser-Agent: test\r\n" + more + "\r\n";
}

}  // namespace

OW_TEST(signin_read_return_takes_only_the_sign_ins_return) {
    const std::string s = "S1-_state";
    const std::string path = "/signin/callback";
    OWReturnVerdict right = OWSignIn::ReadReturn(Head("GET /signin/callback?code=c1&state=S1-_state HTTP/1.1"), Port, path, s);
    t.Ok(right.right && !right.cancelled, "the return");
    t.Eq(right.url, std::string("http://127.0.0.1:54321/signin/callback?code=c1&state=S1-_state"), "its address");
    OWReturnVerdict cancel = OWSignIn::ReadReturn(Head("GET /signin/callback?error=access_denied&state=S1-_state HTTP/1.1"),
                                                  Port, path, s);
    t.Ok(cancel.right && cancel.cancelled, "keel's Cancel");
    t.Ok(OWSignIn::ReadReturn(Head("GET /signin/callback?state=S1-_state&code=c1 HTTP/1.1", "127.0.0.1:54321",
                                   "Accept: */*\r\n"), Port, path, s).right,
         "any order, other headers");
    t.Ok(OWSignIn::ReadReturn("GET /signin/callback?code=c1&state=S1-_state HTTP/1.1\r\nhost:127.0.0.1:54321\r\n\r\n",
                              Port, path, s).right,
         "a header name in any case, no space");

    const std::vector<std::pair<std::string, std::string>> wrong = {
        {Head("GET /signin/callback?code=c1&state=S1-_state HTTP/1.1", "localhost:54321"), "Host localhost"},
        {Head("GET /signin/callback?code=c1&state=S1-_state HTTP/1.1", "127.0.0.1:54322"), "another port in Host"},
        {Head("GET /signin/callback?code=c1&state=S1-_state HTTP/1.1", "127.0.0.1"), "Host without the port"},
        {"GET /signin/callback?code=c1&state=S1-_state HTTP/1.1\r\n\r\n", "no Host"},
        {Head("GET /signin/callback?code=c1&state=S1-_state HTTP/1.1", "127.0.0.1:54321", "Host: 127.0.0.1:54321\r\n"), "two Hosts"},
        {Head("GET /signin/other?code=c1&state=S1-_state HTTP/1.1"), "another path"},
        {Head("GET /signin/callback/?code=c1&state=S1-_state HTTP/1.1"), "a trailing slash"},
        {Head("GET /favicon.ico HTTP/1.1"), "/favicon.ico"},
        {Head("GET /signin/callback?code=c1&state=forged HTTP/1.1"), "another state"},
        {Head("GET /signin/callback?code=c1 HTTP/1.1"), "no state"},
        {Head("GET /signin/callback?state=S1-_state HTTP/1.1"), "no code and no error"},
        {Head("POST /signin/callback?code=c1&state=S1-_state HTTP/1.1"), "a POST"},
        {Head("get /signin/callback?code=c1&state=S1-_state HTTP/1.1"), "a lower-case method"},
        {"ow://world/character/x\n", "a link line, no HTTP"},
        {"\r\n\r\n", "nothing"},
        {Head("GET http://127.0.0.1:54321/signin/callback?code=c1&state=S1-_state HTTP/1.1"), "an absolute target"},
    };
    for (const auto& [head, why] : wrong) t.Ok(!OWSignIn::ReadReturn(head, Port, path, s).right, "404: " + why);
    t.Ok(!OWSignIn::ReadReturn(Head("GET /signin/callback?code=c1&state= HTTP/1.1"), Port, path, "").right,
         "no state expected yet: nothing is the return");
    t.Ok(OWSignIn::ReadReturn(Head("GET /signin/callback?code=c%2B1&state=S1-_state HTTP/1.1"), Port, path, s).right,
         "the query form-decoded");
}

OW_TEST(signin_head_end_finds_the_blank_line) {
    t.Ok(!OWSignIn::HeadEnd("GET / HTTP/1.1\r\nHost: x\r\n"), "not yet");
    auto end = OWSignIn::HeadEnd("GET / HTTP/1.1\r\n\r\nbody");
    t.Ok(end && *end == 18, "after the blank line");
    t.Ok(!OWSignIn::HeadEnd(""), "nothing");
}

OW_TEST(signin_return_page_and_404_are_exact) {
    const std::string done_body =
        "<!doctype html><html><head><meta charset=\"utf-8\"><title>OnlyWorlds</title></head><body><p>Back to the "
        "game: you can close this tab.</p></body></html>";
    t.Eq(OWSignIn::ReturnPage(false),
         "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " +
             std::to_string(done_body.size()) +
             "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n" + done_body,
         "the done page");
    const std::string cancelled_body =
        "<!doctype html><html><head><meta charset=\"utf-8\"><title>OnlyWorlds</title></head><body><p>Sign-in "
        "cancelled. Nothing was shared. You can close this tab.</p></body></html>";
    t.Eq(OWSignIn::ReturnPage(true),
         "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " +
             std::to_string(cancelled_body.size()) +
             "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n" + cancelled_body,
         "the cancelled page");
    t.Eq(OWSignIn::NotFoundAnswer(),
         std::string("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"),
         "the 404");
}

// -- After the sign-in --------------------------------------------------------------------------------------------------

OW_TEST(signin_needs_sign_in_is_401_key_revoked_or_invalid_credentials_alone) {
    auto e = [](int status, const std::string& code) {
        OWResponse r;
        r.status = status;
        r.body = code.empty() ? "{}" : "{\"error\":{\"code\":\"" + code + "\"}}";
        return OWApiError::FromResponse(r, 0);
    };
    t.Ok(e(401, "key_revoked").NeedsSignIn(), "key_revoked");
    t.Ok(e(401, "invalid_credentials").NeedsSignIn(), "invalid_credentials");
    t.Ok(!e(401, "world_gone").NeedsSignIn(), "a world gone");
    t.Ok(!e(403, "permission_error").NeedsSignIn(), "a 403");
    t.Ok(!e(403, "key_revoked").NeedsSignIn(), "a 403 with the code");
    t.Ok(!e(401, "").NeedsSignIn(), "a 401 with no code");
}

namespace {

OWClient AccountClient(const std::shared_ptr<FakeTransport>& f, const std::string& key = "ow_a_new") {
    OWClientConfig c;
    c.api_key = key;
    c.api_pin = "1234";
    c.base_url = Base;
    c.transport = f;
    return OWClient(c);
}

}  // namespace

OW_TEST(signin_list_account_worlds_sends_the_bearer_alone_and_reads_rows_without_keys) {
    auto f = std::make_shared<FakeTransport>();
    f->Then(200,
            "{\"data\":[{\"id\":\"w1\",\"name\":\"Sikelia\",\"role\":\"owner\",\"public_read\":false},"
            "{\"id\":\"w2\",\"name\":\"Moppetopia\",\"role\":\"collaborator\",\"public_read\":true,\"member_role\":\"guest\"},"
            "7,"
            "{\"id\":\"w3\",\"name\":\"Old\",\"role\":\"owner\",\"public_read\":false,\"keys\":[{\"name\":\"main\",\"last4\":\"a1b2\","
            "\"scope\":\"WRITE\",\"revoked\":false},3]}]}");
    OWClient c = AccountClient(f);
    OWReply<std::vector<OWAccountWorld>> got;
    c.ListAccountWorlds([&](OWReply<std::vector<OWAccountWorld>> r) { got = std::move(r); });
    t.Ok(got.Ok(), "read");
    const OWRequest& r = f->Last();
    t.Eq(r.method, std::string("GET"), "a GET");
    t.Eq(r.url, Base + "/account/worlds", "no world=");
    t.Ok(r.Header("Authorization") && *r.Header("Authorization") == "Bearer ow_a_new", "the Bearer");
    t.Ok(!r.Header("API-Pin") && !r.Header("API-Key"), "nothing else");
    t.Eq(got.value.size(), size_t(3), "three rows, the number left out");
    if (got.value.size() == 3) {
        t.Ok(got.value[0].id == "w1" && got.value[0].name == "Sikelia" && got.value[0].role == "owner" &&
                 !got.value[0].public_read && !got.value[0].member_role && !got.value[0].keys,
             "an owned world, no keys field: absent");
        t.Ok(got.value[1].role == "collaborator" && got.value[1].public_read && got.value[1].member_role &&
                 *got.value[1].member_role == "guest",
             "a shared world");
        t.Ok(got.value[2].keys && got.value[2].keys->size() == 1 && (*got.value[2].keys)[0].last4 == "a1b2" &&
                 (*got.value[2].keys)[0].scope == "WRITE",
             "keys read when served");
    }
    auto empty = std::make_shared<FakeTransport>();
    empty->Then(200, "{\"data\":[]}");
    OWClient c2 = AccountClient(empty);
    c2.ListAccountWorlds([&](OWReply<std::vector<OWAccountWorld>> r) { got = std::move(r); });
    t.Ok(got.Ok() && got.value.empty(), "none");
}

// The id is one path segment, as the Unity SDK's Seg("tokenId", ...): keel decodes an escaped slash before it routes, so
// "t/1" escaped would reach another route; it is refused instead.
OW_TEST(signin_revoke_account_token_sends_delete_with_the_bearer_alone_and_refuses_an_id_that_is_no_segment) {
    auto f = std::make_shared<FakeTransport>();
    f->Then(204, "");
    OWClient c = AccountClient(f);
    OWReply<OWJsonValue> got;
    c.RevokeAccountToken("t1", [&](OWReply<OWJsonValue> r) { got = std::move(r); });
    t.Ok(got.Ok(), "204 is done");
    const OWRequest& r = f->Last();
    t.Eq(r.method, std::string("DELETE"), "a DELETE");
    t.Eq(r.url, Base + "/account/tokens/t1", "the token's own row");
    t.Ok(r.Header("Authorization") && *r.Header("Authorization") == "Bearer ow_a_new" && !r.Header("API-Pin") && !r.body,
         "the Bearer alone");
    auto f2 = std::make_shared<FakeTransport>();
    OWClient c2 = AccountClient(f2);
    OWReply<OWJsonValue> slash;
    c2.RevokeAccountToken("t/1", [&](OWReply<OWJsonValue> r2) { slash = std::move(r2); });
    t.Ok(slash.error && slash.error->kind == OWApiError::Kind::Refused && f2->calls.empty() &&
             Holds(slash.error->message, "is not one path segment"),
         "an id that is no path segment: refused, nothing sent");
}

OW_TEST(signin_account_calls_are_refused_on_any_other_key_and_send_nothing) {
    for (const std::string& key : {std::string("ow_w_key"), std::string("ow_r_key"), std::string("")}) {
        auto f = std::make_shared<FakeTransport>();
        OWClient c = AccountClient(f, key);
        bool listed = false, revoked = false;
        c.ListAccountWorlds([&](OWReply<std::vector<OWAccountWorld>> r) {
            listed = r.error && r.error->kind == OWApiError::Kind::Refused;
        });
        c.RevokeAccountToken("t1", [&](OWReply<OWJsonValue> r) {
            revoked = r.error && r.error->kind == OWApiError::Kind::Refused;
        });
        t.Ok(listed && revoked && f->calls.empty(), "refused, nothing sent: '" + key + "'");
    }
    auto f = std::make_shared<FakeTransport>();
    OWClient c = AccountClient(f);
    bool refused = false;
    c.RevokeAccountToken("", [&](OWReply<OWJsonValue> r) { refused = r.error && r.error->kind == OWApiError::Kind::Refused; });
    t.Ok(refused && f->calls.empty(), "an empty id refused");
}

// A signed-in game reads a world as any account token does: the Bearer, world=, and a 401 key_revoked is NeedsSignIn.
OW_TEST(signin_a_signed_in_token_reads_a_world_and_hears_its_end) {
    auto f = std::make_shared<FakeTransport>();
    f->Then(200, "{\"data\":[{\"id\":\"c1\"}],\"has_more\":true,\"next_cursor\":\"n2\"}");
    f->Then(401, "{\"error\":{\"code\":\"key_revoked\",\"message\":\"This token has been revoked.\"}}");
    OWClientConfig cfg;
    cfg.api_key = "ow_a_new";
    cfg.world = "w1";
    cfg.base_url = Base;
    cfg.transport = f;
    OWClient c(cfg);
    OWReply<std::vector<OWJsonValue>> got;
    c.ListAll("character", {}, [&](OWReply<std::vector<OWJsonValue>> r) { got = std::move(r); });
    t.Ok(!got.Ok() && got.error->NeedsSignIn(), "the end heard");
    t.Ok(got.value.empty(), "no half list");
    t.Ok(f->calls.size() == 2 && Holds(f->calls[0].url, "world=w1") &&
             *f->calls[0].Header("Authorization") == "Bearer ow_a_new",
         "read as an account token");
}
