#include "OWClient.h"

#include "OWId.h"
#include "OWJoin.h"
#include "OWLens.h"
#include "OWMessage.h"
#include "OWSignInSend.h"
#include "OWUnicode.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <ctime>
#include <iterator>
#include <map>
#include <utility>

namespace OnlyWorlds {

// One request in flight: answered once, by its transport or by Stop, whichever comes first. Its transport's handler
// owns it; the client's state lists it weakly, so a request the transport lets go of is let go of here too.
struct OWFlight {
    uint64_t id = 0;
    // The generation it was sent under (OWClient::State::gen).
    uint64_t gen = 0;
    bool answered = false;
    // Answers it Stopped; dropped once it is answered.
    std::function<void()> stop;
};

// The client's state, shared with every request in flight, so a client may go before its answers come.
struct OWClient::State {
    std::string error;
    std::string api_key;
    std::string api_pin;
    std::string base_url;
    int64_t page_size = 100;
    OWKeyKind kind = OWKeyKind::None;
    std::optional<std::string> world;
    std::shared_ptr<OWTransport> transport;
    // The name sent as X-OW-Client on element writes and the image and file tickets, and whether X-OW-Agent goes with
    // the writes.
    std::string client_name;
    bool agent = false;
    // The last tip read's ETag ("" when it sent none) and the tip its 200 answered, which a 304 hands back.
    std::string head_tag;
    std::optional<OWChangesPage> head_held;
    // Stop's: the generation requests are sent under, which Stop moves on; the generation of the answer being handled
    // now (absent between answers), so what a handler sends belongs to its call's generation; and the requests in
    // flight, in the order sent.
    uint64_t gen = 0;
    std::optional<uint64_t> answering;
    uint64_t next_flight = 0;
    std::map<uint64_t, std::weak_ptr<OWFlight>> flights;
};

const char* const OWClient::DefaultBaseUrl = "https://www.onlyworlds.com/api/v2";

namespace {

using StatePtr = std::shared_ptr<OWClient::State>;
using Query = std::vector<std::pair<std::string, std::string>>;

// The reads that send world=<id>, as the refusals name them.
const char* const WorldReads = "List, ListAll, Get, GetWorld, Draught and Backlinks";
const char* const NothingSent = " Nothing was sent.";

// RFC 3986's percent-encoding, as the Unity SDK's Uri.EscapeDataString: ASCII letters, digits and - _ . ~ kept, every
// other byte of the UTF-8 escaped in capitals (a space is %20, never '+').
std::string Escape(std::string_view s) {
    static const char* const Hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size());
    for (char ch : s) {
        unsigned char c = static_cast<unsigned char>(ch);
        bool keep = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
                    c == '_' || c == '.' || c == '~';
        if (keep) {
            out.push_back(ch);
        } else {
            out.push_back('%');
            out.push_back(Hex[c >> 4]);
            out.push_back(Hex[c & 15]);
        }
    }
    return out;
}

// One caller value as one path segment, escaped; else `why` names it (the first refusal kept) and the caller refuses
// before sending. The server decodes an escaped slash before it routes (/character/<id>%2Fhidden/ reaches another route), so
// the escape alone cannot keep a value in its segment: the TypeScript SDK's seg() since 4.123.3. A type is a lower-case
// word (^[a-z][a-z0-9_]*$); any other value letters, digits and _ . -, not starting with a dot or a dash
// (^[A-Za-z0-9][A-Za-z0-9_.-]*$). Read byte by byte, so a final newline is refused as any other byte is.
std::string Seg(const char* name, const std::string& value, std::string& why) {
    auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    auto letter = [&](char c) { return lower(c) || (c >= 'A' && c <= 'Z'); };
    const bool type = std::string_view(name) == "type";
    bool ok = !value.empty() && (type ? lower(value[0]) : (letter(value[0]) || digit(value[0])));
    for (size_t i = 1; ok && i < value.size(); ++i) {
        char c = value[i];
        ok = lower(c) || digit(c) || c == '_' || (!type && (letter(c) || c == '.' || c == '-'));
    }
    if (!ok && why.empty())
        why = std::string(name) + " " + OWJson::Quote(value) + " is not one path segment." + NothingSent;
    return Escape(value);
}

std::string Joined(const std::vector<std::string>& names) {
    std::string out;
    for (size_t i = 0; i < names.size(); ++i) out += (i ? "," : "") + names[i];
    return out;
}

// A schema field's shape (parent_location): a lowercase letter, then lowercase letters, digits and '_'.
bool IsFieldName(const std::string& s) {
    if (s.empty() || s[0] < 'a' || s[0] > 'z') return false;
    for (char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}

// The account routes, /account and under it, which an account token sends with or without a world.
bool IsAccountRoute(const std::string& path) {
    return path == "/account" || path.rfind("/account/", 0) == 0 || path.rfind("/account?", 0) == 0;
}

// A whole number the server serves (head, epoch, change_seq): an integer literal read whole, past 2^53 too; a number spelled
// otherwise read when it is whole. Absent for anything else.
std::optional<int64_t> IntOf(const OWJsonValue* v) {
    if (!v || !v->IsNumber()) return std::nullopt;
    const std::string& text = v->Text();
    int64_t n = 0;
    auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
    if (ec == std::errc() && end == text.data() + text.size()) return n;
    double d = v->AsDouble();
    if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 9.2e18) return static_cast<int64_t>(d);
    return std::nullopt;
}

// A text the server serves: a string's, or a number's source (a cursor the server sends as a number reads "17", never "17.0").
// Absent for null, an absent member, or anything else.
std::optional<std::string> TextOf(const OWJsonValue* v) {
    if (!v || !(v->IsString() || v->IsNumber())) return std::nullopt;
    return v->Text();
}

template <typename T>
void Refuse(const OWHandler<T>& done, std::string why) {
    OWReply<T> r;
    r.error = OWApiError::Of(OWApiError::Kind::Refused, std::move(why));
    done(std::move(r));
}

// -- Stop: a generation for each run of calls, and the requests in flight --------------------------------------------

// A handler run under its request's generation: what it sends (a walk's next page, a sync's next type) is sent under
// the same, so once Stop has moved the generation on, a stopped call's next step is never sent. Holds the state, so a
// handler may destroy its client.
struct Answering {
    StatePtr s;
    std::optional<uint64_t> was;
    Answering(StatePtr state, uint64_t gen) : s(std::move(state)), was(s->answering) { s->answering = gen; }
    ~Answering() { s->answering = was; }
    Answering(const Answering&) = delete;
    Answering& operator=(const Answering&) = delete;
};

// True when a request made now belongs to a run of calls Stop ended: it is made while an answer of an older generation
// is handled.
bool StoppedNow(const OWClient::State& s) { return s.answering.value_or(s.gen) < s.gen; }

OWReply<OWJsonValue> StoppedReply(std::string message) {
    OWReply<OWJsonValue> r;
    r.error = OWApiError::Of(OWApiError::Kind::Stopped, std::move(message));
    return r;
}

// The answer to a request a stopped call would have sent next.
std::string NotSentWhy(const std::string& route) {
    return route + ": stopped by OWClient::Stop before it was sent (it was started from inside a call Stop ended)." +
           NothingSent;
}

// Lists a request about to be sent, with how Stop answers it: a read with what it is, anything else (a write, an upload)
// with what may have come of it.
std::shared_ptr<OWFlight> Board(const StatePtr& s, const std::string& method, const std::string& route,
                                const OWHandler<OWJsonValue>& done) {
    // A request its transport let go of unanswered (the seam's contract broken) leaves an empty slot: swept here.
    if (s->flights.size() >= 32) {
        for (auto it = s->flights.begin(); it != s->flights.end();)
            it = it->second.expired() ? s->flights.erase(it) : std::next(it);
    }
    auto flight = std::make_shared<OWFlight>();
    flight->id = ++s->next_flight;
    flight->gen = s->gen;
    std::string why = route + ": stopped by OWClient::Stop before the answer came.";
    why += method == "GET" ? std::string(" Nothing more was sent.")
                           : std::string(" The request had been sent, so it may still have landed; nothing more was "
                                         "sent.");
    flight->stop = [why, done]() { done(StoppedReply(why)); };
    s->flights[flight->id] = flight;
    return flight;
}

// Marks a request answered (false when it already was) and takes it off the list.
bool Land(OWClient::State& s, OWFlight& flight) {
    if (flight.answered) return false;
    flight.answered = true;
    flight.stop = nullptr;
    s.flights.erase(flight.id);
    return true;
}

// A reply of one type turned into another's: its error and response kept, its value made by `make` when it succeeded
// (which may answer an error instead).
template <typename T, typename F>
OWReply<T> Then(OWReply<OWJsonValue> r, F make) {
    OWReply<T> out;
    out.error = std::move(r.error);
    out.response = std::move(r.response);
    if (!out.error) make(r.value, out);
    return out;
}

template <typename T>
void Bad(OWReply<T>& r, const std::string& why) {
    int status = r.response ? r.response->status : 0;
    r.error = OWApiError::Of(OWApiError::Kind::Answer, why, status, r.response ? r.response->body : "");
    r.value = T{};
}

// What a request asks of the client's rules beside its method and path.
struct How {
    // False for a route the server serves with no credential (the health pulse): no key, PIN or Bearer, no world=, and no
    // client refused for the key it holds.
    bool auth = true;
    // A GET the server serves an account token, or no key, with world=<id> (an element list and get, the world GET).
    bool world_read = false;
    // A route the server declares the account token on beside the world key, naming the world with world=<id> (the roster,
    // the change feed and its tip read).
    bool token_world = false;
    // A route the server declares the account token on beside the world key whose path names the world: the token is sent,
    // nothing is added (a raw request's OWAccountTokenRoute::Path).
    bool token_path = false;
    // The raw request's query, sent as given, before the pairs and world=.
    std::string raw_query;
    // A tag sent as If-None-Match exactly as given (the tip read).
    std::string if_none_match;
    // A 304 is answered, not an error (the tip read reads the status).
    bool not_modified = false;
    // The JSON body, compact, sent with Content-Type: application/json; absent on a read and a delete.
    std::optional<std::string> body;
    // Sent as Idempotency-Key when not empty (a create, a bulk).
    std::string idempotency_key;
    // A change_seq sent as If-Match, quoted (a patch, a delete, a link edit).
    std::optional<int64_t> if_match;
    // An element write, a propose, an accept or a review: X-OW-Client, and X-OW-Agent on an agent client, the operations
    // the API document declares both on.
    bool write = false;
    // X-OW-Agent on an agent client, without write's X-OW-Client: the file ticket, the one files route the API document
    // declares it on (its upload's added_by.agent then reads true), which sets named beside it.
    bool agent = false;
    // X-OW-Client, without write's X-OW-Agent: a raw request's element_write without its write, and the image and file
    // tickets (the server names the tool in its record of a ticket refused at the world's daily count).
    bool named = false;
    // A write the server may answer 202 with {proposal} (an upsert, a patch, a link edit): a 202 is then a proposal, never
    // the element.
    bool proposable = false;
    // An empty 2xx body (or white space) answers null rather than an error (a delete's 204).
    bool allow_empty = false;
};

bool OnlyWhite(const std::string& s) {
    return std::all_of(s.begin(), s.end(), [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; });
}

// A 202 on a write that may become a proposal: kind Api, status 202, the row in `proposal` (the Unity SDK's
// OWProposedError). A 202 whose body holds no proposal is kind Answer: never the element, never a made-up proposal.
OWApiError Proposed(const OWResponse& response, const std::string& route) {
    OWJsonParseResult parsed = OWJson::Parse(response.body);
    const OWJsonValue* row = parsed.ok && parsed.value.IsObject() ? parsed.value.Find("proposal") : nullptr;
    if (!row || !row->IsObject()) {
        return OWApiError::Of(OWApiError::Kind::Answer,
                              route + " answered 202 without a proposal: the write was not applied, and the answer is "
                                      "not an element",
                              202, response.body);
    }
    OWApiError e = OWApiError::Of(OWApiError::Kind::Api,
                                  route + " became a proposal (202): this world takes an agent seat's writes as "
                                          "proposals, so the element did not change. error.proposal is the row; the "
                                          "owner or a co-builder accepts or declines it.",
                                  202, response.body);
    e.proposal = *row;
    return e;
}

// Every call's request: the credential rules, then the send, then the server's envelope on a non-2xx, else the body parsed.
// The rule is the Unity SDK's RequestWithResponseAsync and the TypeScript SDK's request(): what an account token or no
// key may send is read from the request itself, and anything else, which the server answers such a client with a 401, is
// refused here with nothing sent.
void SendRequest(const StatePtr& s, const std::string& method, const std::string& path, Query query, const How& how,
             OWHandler<OWJsonValue> done) {
    const std::string route = method + " " + path;
    if (!s->error.empty()) return Refuse(done, "OWClient was not built: " + s->error + NothingSent);
    if (StoppedNow(*s)) return done(StoppedReply(NotSentWhy(route)));
    bool keyless = s->kind == OWKeyKind::None;
    bool reads = how.auth && how.world_read && method == "GET";
    bool token_world = how.auth && s->kind == OWKeyKind::Account && how.token_world;
    bool token_path = how.auth && s->kind == OWKeyKind::Account && how.token_path;
    if (how.auth && keyless && !(reads && s->world)) {
        return Refuse(done, route + " needs a key, and this client holds none: without one, only Health works, and " +
                                WorldReads + " with a world set (OWClientConfig::world)." + NothingSent);
    }
    if (how.auth && s->kind == OWKeyKind::Account && !IsAccountRoute(path)) {
        if (!reads && !token_world && !token_path) {
            return Refuse(done, route + " needs a world key: an account token sends Members, Changes and ChangesHead, "
                                        "and with a world set reads a world through " + WorldReads + " only." +
                                        NothingSent);
        }
        if (reads && !s->world) {
            return Refuse(done, route + ": an account token reads a world only with a world set "
                                        "(OWClientConfig::world), through " + WorldReads + "." + NothingSent);
        }
        if (token_world && !s->world) {
            return Refuse(done, route + ": an account token names the world it sends to with a world set "
                                        "(OWClientConfig::world)." + NothingSent);
        }
    }
    if ((reads || token_world) && s->world) query.emplace_back("world", *s->world);

    OWRequest request;
    request.method = method;
    request.url = s->base_url + path;
    if (!how.raw_query.empty()) request.url += "?" + how.raw_query;
    for (size_t i = 0; i < query.size(); ++i)
        request.url += (i || !how.raw_query.empty() ? "&" : "?") + Escape(query[i].first) + "=" + Escape(query[i].second);
    if (!how.auth || keyless) {
        // The health pulse, or a keyless reader's world read: no credential at all.
    } else if (s->kind == OWKeyKind::Account) {
        request.headers.emplace_back("Authorization", "Bearer " + s->api_key);
    } else {
        request.headers.emplace_back("API-Key", s->api_key);
        // The PIN only where the server checks it: the server verifies a PIN wherever it is sent (argon2, 64 MiB each), and reads
        // sent with one exhausted a server's memory on a cold cache. On every write, on GET /me (the connection test),
        // and on every request of a 10-digit legacy key, which needs it on reads of a world with a PIN.
        bool me = path == "/me/" || path == "/me";
        if (!s->api_pin.empty() && (method != "GET" || me || s->kind == OWKeyKind::Legacy))
            request.headers.emplace_back("API-Pin", s->api_pin);
    }
    if (how.body) request.headers.emplace_back("Content-Type", "application/json");
    if (!how.idempotency_key.empty()) request.headers.emplace_back("Idempotency-Key", how.idempotency_key);
    // Presence is the declaration, the value is never stored: opt-in, and only on the writes the API document declares it
    // on (write: the element writes, a propose, an accept and a review; agent: the file ticket). The client's name goes on
    // the writes (and a raw request's named one, and the image and file tickets), and never on a read.
    if (s->agent && (how.write || how.agent)) request.headers.emplace_back("X-OW-Agent", "1");
    if (how.write || how.named) request.headers.emplace_back("X-OW-Client", s->client_name);
    if (!how.if_none_match.empty()) request.headers.emplace_back("If-None-Match", how.if_none_match);
    if (how.if_match) request.headers.emplace_back("If-Match", "\"" + std::to_string(*how.if_match) + "\"");
    request.body = how.body;

    // The seam promises one answer; a second is dropped, so a walk never steps twice. So is an answer that comes after
    // Stop answered the request.
    std::shared_ptr<OWFlight> flight = Board(s, method, route, done);
    bool not_modified = how.not_modified, proposable = how.proposable, allow_empty = how.allow_empty;
    s->transport->Send(std::move(request), [s, route, not_modified, proposable, allow_empty, flight,
                                            done](OWResponse response) {
        if (!Land(*s, *flight)) return;
        OWReply<OWJsonValue> r;
        if (response.status == 0 || !response.failure.empty()) {
            std::string why = response.failure.empty() ? "no answer" : response.failure;
            r.error = OWApiError::Of(OWApiError::Kind::Transport, "OnlyWorlds request failed: " + route + ": " + why);
        } else if (not_modified && response.status == 304) {
            // A 304 has no body: the caller that sent a tag reads the status.
        } else if (!response.IsSuccess()) {
            r.error = OWApiError::FromResponse(response, static_cast<int64_t>(std::time(nullptr)));
        } else if (proposable && response.status == 202) {
            r.error = Proposed(response, route);
        } else if (allow_empty && OnlyWhite(response.body)) {
            // A delete's 204: no value.
        } else {
            OWJsonParseResult parsed = OWJson::Parse(response.body);
            if (parsed.ok) {
                r.value = std::move(parsed.value);
            } else {
                r.error = OWApiError::Of(OWApiError::Kind::Answer,
                                         route + " answered " + std::to_string(response.status) +
                                             " with a body that is not JSON",
                                         response.status, response.body);
            }
        }
        r.response = std::move(response);
        Answering under(s, flight->gen);
        done(std::move(r));
    });
}

// A reply whose value must be a JSON object: any other answer is an error of kind Answer.
OWReply<OWJsonValue> Object(OWReply<OWJsonValue> r, const std::string& route) {
    if (r.Ok() && !r.value.IsObject()) Bad(r, route + " answered a body that is not a JSON object");
    return r;
}

void ObjectRequest(const StatePtr& s, const std::string& path, const How& how, OWHandler<OWJsonValue> done) {
    std::string route = "GET " + path;
    SendRequest(s, "GET", path, {}, how, [route, done](OWReply<OWJsonValue> r) { done(Object(std::move(r), route)); });
}

void ListOn(const StatePtr& s, const std::string& type, const OWListOptions& o, OWHandler<OWPage> done) {
    if (!s->error.empty()) return Refuse(done, "OWClient was not built: " + s->error + NothingSent);
    // Each typed parameter as (name, value), in order; an empty value is not sent.
    const Query typed = {
        {"limit", std::to_string(o.limit.value_or(s->page_size))},
        {"cursor", o.cursor},
        {"expand", Joined(o.expand)},
        {"fields", Joined(o.fields)},
        {"ids", Joined(o.ids)},
        {"created_by", o.created_by},
        {"name", o.name},
        {"name__icontains", o.name_contains},
        {"supertype", o.supertype},
        {"subtype", o.subtype},
    };
    Query query;
    for (const auto& p : typed)
        if (!p.second.empty()) query.push_back(p);
    // world is the client's, set when it is built: in a filter it would go out twice beside the config's world=, or to
    // a world key that 422s it.
    if (o.filter.count("world")) {
        return Refuse(done, "List: world is not a filter; an account token or no key names its world with "
                            "OWClientConfig::world." + std::string(NothingSent));
    }
    for (const auto& [field, value] : o.filter) {  // in field order (std::map's, byte order)
        if (!IsFieldName(field))
            return Refuse(done, "List: '" + field + "' is not a field name to filter on." + NothingSent);
        // A key a typed member sends here would go out twice, and the server reads one of the two.
        bool twice = (field == "as" && !o.view_as.empty()) ||
                     std::any_of(query.begin(), query.end(), [&](const auto& p) { return p.first == field; });
        if (twice) {
            return Refuse(done, "List: '" + field + "' is sent by its own option in this request; give it there or in "
                                "filter, not both." + NothingSent);
        }
        query.emplace_back(field, value);
    }
    if (!o.view_as.empty()) query.emplace_back("as", o.view_as);
    // The type one path segment (the server's {type}), checked and escaped, never a route or a query.
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/";
    if (!why.empty()) return Refuse(done, why);
    std::string route = "GET " + path;
    How how;
    how.world_read = true;
    SendRequest(s, "GET", path, std::move(query), how, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWPage>(Object(std::move(raw), route), [&](OWJsonValue& body, OWReply<OWPage>& r) {
            if (const OWJsonValue* rows = body.Find("data"); rows && !rows->IsNull()) {
                if (!rows->IsArray()) return Bad(r, route + " answered data that is not a list");
                for (OWJsonValue& row : body.Find("data")->Items()) {
                    if (!row.IsObject()) return Bad(r, route + " answered a row that is not an element");
                    r.value.data.push_back(std::move(row));
                }
            }
            const OWJsonValue* more = body.Find("has_more");
            r.value.has_more = more && more->IsBool() && more->AsBool();
            r.value.next_cursor = TextOf(body.Find("next_cursor")).value_or("");
        }));
    });
}

// The cursor walk: one page after another, each on the last page's cursor, by has_more. A transport that answers
// before Send returns would make each page a deeper call; the walk notices (`sending`) and loops instead, so a long
// world never deepens the stack.
struct Walk : std::enable_shared_from_this<Walk> {
    StatePtr state;
    std::string type;
    OWListOptions options;
    OWHandler<std::vector<OWJsonValue>> done;
    std::function<void(int, size_t)> on_page;
    std::vector<OWJsonValue> all;
    std::string cursor;
    int pages = 0;
    bool sending = false;
    bool again = false;

    void Run() {
        do {
            again = false;
            sending = true;
            options.cursor = cursor;
            auto self = shared_from_this();
            ListOn(state, type, options, [self](OWReply<OWPage> r) { self->Page(std::move(r)); });
            sending = false;
        } while (again);
    }

    void Page(OWReply<OWPage> r) {
        OWReply<std::vector<OWJsonValue>> out;
        out.response = r.response;
        if (!r.Ok()) {
            out.error = std::move(r.error);
            return done(std::move(out));
        }
        for (OWJsonValue& e : r.value.data) all.push_back(std::move(e));
        ++pages;
        if (on_page) on_page(pages, all.size());
        // has_more with no cursor is an end, rather than a loop.
        if (!r.value.has_more || r.value.next_cursor.empty()) {
            out.value = std::move(all);
            return done(std::move(out));
        }
        // A page that hands back the cursor it was sent (the caller's starting cursor included) would be read again
        // forever.
        if (r.value.next_cursor == cursor) {
            out.error = OWApiError::Of(OWApiError::Kind::Transport,
                                       "ListAll: GET /" + Escape(type) +
                                           "/ answered the cursor it was sent, with more to come; the walk stopped "
                                           "rather than read the same page again",
                                       r.response ? r.response->status : 0, r.response ? r.response->body : "");
            return done(std::move(out));
        }
        cursor = r.value.next_cursor;
        if (sending) again = true;
        else Run();
    }
};

void FeedPage(const OWJsonValue& body, OWReply<OWChangesPage>& r) {
    OWChangesPage& page = r.value;
    page.cursor = TextOf(body.Find("cursor")).value_or("");
    const OWJsonValue* more = body.Find("has_more");
    page.has_more = more && more->IsBool() && more->AsBool();
    page.head = IntOf(body.Find("head")).value_or(0);
    page.epoch = IntOf(body.Find("epoch"));
    if (const OWJsonValue* why = body.Find("epoch_reason"); why && why->IsString()) page.epoch_reason = why->Text();
    // A walk's page: where it started. Absent, or anything but an object, on any other read.
    if (const OWJsonValue* kept = body.Find("kept"); kept && kept->IsObject()) {
        OWKept k;
        k.from = TextOf(kept->Find("from")).value_or("");
        k.why = TextOf(kept->Find("why"));
        const OWJsonValue* token = kept->Find("token");
        k.token = token && token->IsBool() && token->AsBool();
        page.kept = std::move(k);
    }
    const OWJsonValue* rows = body.Find("changes");
    if (!rows || rows->IsNull()) return;
    if (!rows->IsArray()) return Bad(r, "GET /changes/ answered changes that are not a list");
    for (const OWJsonValue& row : rows->Items()) {
        if (!row.IsObject()) return Bad(r, "GET /changes/ answered a row that is not a change");
        OWChange c;
        c.op = TextOf(row.Find("op")).value_or("");
        c.type = TextOf(row.Find("type")).value_or("");
        c.id = TextOf(row.Find("id")).value_or("");
        c.change_seq = IntOf(row.Find("change_seq")).value_or(0);
        c.updated_at = TextOf(row.Find("updated_at"));
        c.changed_at = TextOf(row.Find("changed_at"));
        c.changed_by = TextOf(row.Find("changed_by"));
        c.changed_via = TextOf(row.Find("changed_via"));
        if (const OWJsonValue* e = row.Find("element"); e && e->IsObject()) c.element = *e;
        c.deleted_at = TextOf(row.Find("deleted_at"));
        c.deleted_by = TextOf(row.Find("deleted_by"));
        c.deleted_via = TextOf(row.Find("deleted_via"));
        c.deleted_client = TextOf(row.Find("deleted_client"));
        c.reason = TextOf(row.Find("reason"));
        page.changes.push_back(std::move(c));
    }
}

// A 409 resync_required from a feed read drops the tip read's tag, so the next tip read is a full 200.
void DropOnResync(const StatePtr& s, const OWReply<OWJsonValue>& r) {
    if (r.error && r.error->IsResyncRequired()) {
        s->head_tag.clear();
        s->head_held.reset();
    }
}

// -- The writes' helpers ---------------------------------------------------------------------------------------------------

// The server's rule for X-OW-Client, exact: lower case letters, digits and hyphens, 1 to 32 characters. Read byte by byte, as
// the Unity SDK reads it, so nothing past the name (a final newline) gets through.
bool IsClientName(const std::string& s) {
    if (s.empty() || s.size() > 32) return false;
    return std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

// A JSON value as JavaScript's JSON.stringify writes it, compact: keys in order, no white space, a number in section 5's
// spelling (OWJson::CanonicalNumber: an integer literal as written, any other the shortest digits that read back the
// same), a string escaped as OWJson::Quote escapes it. OWJson::Stringify is the folder spec's indented form.
void Compact(const OWJsonValue& v, std::string& out) {
    switch (v.kind()) {
        case OWJsonValue::Kind::Null: out += "null"; break;
        case OWJsonValue::Kind::Bool: out += v.AsBool() ? "true" : "false"; break;
        case OWJsonValue::Kind::Number: out += OWJson::CanonicalNumber(v.Text()); break;
        case OWJsonValue::Kind::String: out += OWJson::Quote(v.Text()); break;
        case OWJsonValue::Kind::Array:
            out.push_back('[');
            for (size_t i = 0; i < v.Size(); ++i) {
                if (i) out.push_back(',');
                Compact(v.Items()[i], out);
            }
            out.push_back(']');
            break;
        case OWJsonValue::Kind::Object:
            out.push_back('{');
            for (size_t i = 0; i < v.Size(); ++i) {
                if (i) out.push_back(',');
                out += OWJson::Quote(v.Keys()[i]);
                out.push_back(':');
                Compact(v.Items()[i], out);
            }
            out.push_back('}');
            break;
    }
}
std::string Compact(const OWJsonValue& v) {
    std::string out;
    Compact(v, out);
    return out;
}

// The deepest request body the server's reader takes, its top counted as 1 (it answers 422 past it).
constexpr int BodyMaxDepth = 256;

// A request body as the compact text sent, or "" with `why` set, in the TypeScript SDK's words (4.219.2 and 4.219.3),
// for the two bodies the server cannot read as written: one nested more than BodyMaxDepth deep, an object or array at the top
// at 1, the envelope of a bulk included (what the server stores is held to 16 levels counted from the element a value
// sits in, and the server refuses past that by name, so no value the server would store is refused here); and one holding a NaN or an
// infinity (OWJsonValue::NonFinite), named with its place (items[1].element.x_weight), which would be written null and
// clear the field without a word. A body with both is refused for its depth. Walked with a stack of its own, in the
// order Compact writes it, so Compact's own recursion is held to the line.
std::string BodyText(const OWJsonValue& body, std::string& why) {
    struct At {
        const OWJsonValue* value;
        int parent;
        std::string place;
    };
    std::string non_finite;
    std::vector<At> stack{{&body, 0, ""}};
    while (!stack.empty()) {
        At at = std::move(stack.back());
        stack.pop_back();
        const OWJsonValue& v = *at.value;
        if (v.IsObject() || v.IsArray()) {
            int depth = at.parent + 1;
            if (depth > BodyMaxDepth) {
                why = "a request body is nested more than " + std::to_string(BodyMaxDepth) +
                      " deep (an object or list at the top is depth 1), past what onlyworlds.com reads." + NothingSent;
                return "";
            }
            for (size_t i = v.Size(); i-- > 0;) {
                std::string place = v.IsArray() ? at.place + "[" + std::to_string(i) + "]"
                                    : at.place.empty() ? v.Keys()[i]
                                                       : at.place + "." + v.Keys()[i];
                stack.push_back({&v.Items()[i], depth, std::move(place)});
            }
        } else if (non_finite.empty() && v.NonFinite()) {
            non_finite = std::string(v.NonFinite()) + " at " + (at.place.empty() ? "the top" : at.place);
        }
    }
    if (!non_finite.empty()) {
        why = "a request body holds " + non_finite +
              ", which JSON cannot carry: send a finite number, or null to clear the field." + NothingSent;
        return "";
    }
    return Compact(body);
}

const char* KindName(const OWJsonValue& v) {
    switch (v.kind()) {
        case OWJsonValue::Kind::Null: return "null";
        case OWJsonValue::Kind::Bool: return "a boolean";
        case OWJsonValue::Kind::Number: return "a number";
        case OWJsonValue::Kind::String: return "a string";
        case OWJsonValue::Kind::Array: return "an array";
        case OWJsonValue::Kind::Object: return "an object";
    }
    return "";
}

// A whole finite number: an integer literal, or a number whose text reads as a double with no fraction (2.0, 1e3).
bool IsWholeNumber(const OWJsonValue& v) {
    if (!v.IsNumber()) return false;
    const std::string& text = v.Text();
    if (text.find_first_of(".eE") == std::string::npos) return true;
    double d = 0;
    auto res = std::from_chars(text.data(), text.data() + text.size(), d);
    return res.ec == std::errc() && std::isfinite(d) && std::floor(d) == d;
}

// A value as a refusal names it, the TypeScript SDK's shownValue (4.220.2): as Compact writes it, but a number that is
// not finite by its own name (NaN, Infinity, -Infinity: OWJsonValue::NonFinite), never the null JSON writes in its place.
std::string ShownValue(const OWJsonValue& v) {
    if (const char* own = v.NonFinite()) return own;
    return Compact(v);
}

// "" when every standard field of `element` holds its kind, else the refusal, in the TypeScript SDK's words (4.220.0's
// checkKinds, the Python package's check_kinds): the server takes a value of another kind with a 200 and changes it (2.5, "7"
// or true in an integer field stored as 2, 7 or 1, a list or a number in a text field as its text). An integer field
// (OWLens::FieldsOf, kind Int) takes a whole number, never a boolean; a text field (the base strings, kind Text, and the
// generic link's type key, kind GenericType, which the wire carries as text) a string; each or null. A null that was a
// NaN or an infinity (OWJsonValue::NonFinite) is no null here: the kind is checked first, as the TypeScript SDK checks
// it, and the value is named by ShownValue. The body's own keys only; an extension, a link field and a type outside the
// standard are not checked.
std::string KindsWhy(const std::string& where, const OWJsonValue& element, std::string_view type) {
    const std::vector<OWLens::OWLensField> fields = OWLens::FieldsOf(type);
    if (fields.empty()) return "";
    static const std::vector<std::string> base = {"name", "description", "supertype", "subtype", "image_url"};
    for (size_t i = 0; i < element.Size(); ++i) {
        const std::string& key = element.Keys()[i];
        const OWJsonValue& v = element.Items()[i];
        if (v.IsNull() && !v.NonFinite()) continue;
        bool integer = false, text = std::find(base.begin(), base.end(), key) != base.end();
        for (const OWLens::OWLensField& f : fields) {
            if (key != f.name) continue;
            integer = f.kind == OWLens::OWFieldKind::Int;
            text = f.kind == OWLens::OWFieldKind::Text || f.kind == OWLens::OWFieldKind::GenericType;
        }
        const std::string field = std::string(type) + "." + key;
        if (integer && !IsWholeNumber(v))
            return where + ": " + field + " is an integer field; " + ShownValue(v) + " would be stored as another value." +
                   NothingSent;
        if (text && !v.IsString())
            return where + ": " + field + " is a text field; " + ShownValue(v) + " is not a string." + NothingSent;
    }
    return "";
}

// The body of an element write: Sanitize's copy of `element`; else `why` says what is refused (a body that is not an
// object; a known-of stub, with the words of the Unity SDK's RefuseKnownOf and the TypeScript SDK's refuseKnownOf; a
// value of another kind, KindsWhy). `create` keeps hidden, the one mark a create takes (create, upsert, a bulk item).
OWJsonValue WriteBody(const std::string& where, const OWJsonValue& element, std::string_view type, std::string& why,
                      bool create = false) {
    if (!element.IsObject()) {
        why = where + ": the element is a JSON object; got " + KindName(element) + "." + NothingSent;
        return {};
    }
    if (OWClient::IsKnownOf(element)) {
        why = where + ": this body is a known-of stub (known_of: true), not the element: its empty fields are not its "
                      "values, and writing it would blank them. Write from a whole copy, or send only the fields you "
                      "mean to change." + NothingSent;
        return {};
    }
    why = KindsWhy(where, element, type);
    if (!why.empty()) return {};
    return OWClient::Sanitize(element, type, create);
}

// True when a body carries no id to keep: absent, null or "" (the TypeScript SDK's create).
bool NoId(const OWJsonValue& body) {
    const OWJsonValue* id = body.Find("id");
    return !id || id->IsNull() || (id->IsString() && id->Text().empty());
}

// An If-Match is an element's change_seq, a whole number; a negative one is refused before sending (the Unity SDK's
// RefuseNegative). "" when there is none to refuse.
std::string IfMatchWhy(const char* call, const OWWriteOptions& o) {
    if (!o.if_match || *o.if_match >= 0) return "";
    return std::string(call) + ": if_match must be a whole number, an element's change_seq; got " +
           std::to_string(*o.if_match) + "." + NothingSent;
}

std::string NotBuilt(const OWClient::State& s) { return "OWClient was not built: " + s.error + NothingSent; }

// An element write answering the element: the body as served, a JSON object.
void ElementWrite(const StatePtr& s, const std::string& method, const std::string& path, const How& how,
                  OWHandler<OWJsonValue> done) {
    std::string route = method + " " + path;
    SendRequest(s, method, path, {}, how, [route, done](OWReply<OWJsonValue> r) { done(Object(std::move(r), route)); });
}

// The server's answer to POST /bulk/, read into its slots.
void BulkOf(const OWJsonValue& body, OWReply<OWBulkResult>& r) {
    const char* const route = "POST /bulk/";
    OWBulkResult& out = r.value;
    const OWJsonValue* errors = body.Find("errors");
    out.errors = errors && errors->IsBool() && errors->AsBool();
    const OWJsonValue* rows = body.Find("items");
    if (rows && !rows->IsNull()) {
        if (!rows->IsArray()) return Bad(r, std::string(route) + " answered items that are not a list");
        for (const OWJsonValue& row : rows->Items()) {
            if (!row.IsObject()) return Bad(r, std::string(route) + " answered a slot that is not an object");
            OWBulkSlot slot;
            slot.status = static_cast<int>(IntOf(row.Find("status")).value_or(0));
            slot.id = TextOf(row.Find("id"));
            slot.created_at = TextOf(row.Find("created_at"));
            slot.updated_at = TextOf(row.Find("updated_at"));
            if (const OWJsonValue* e = row.Find("error"); e && e->IsObject()) {
                OWResponse as_answer;
                as_answer.status = slot.status;
                as_answer.body = "{\"error\":" + Compact(*e) + "}";
                slot.error = OWApiError::FromResponse(as_answer, static_cast<int64_t>(std::time(nullptr)));
            }
            if (const OWJsonValue* p = row.Find("proposal"); p && p->IsObject()) slot.proposal = *p;
            out.items.push_back(std::move(slot));
        }
    }
    const std::string* replay = r.response ? r.response->Header("Idempotent-Replay") : nullptr;
    std::string word = replay ? *replay : "";
    for (char& c : word)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    out.was_replay = word == "true";
}

}  // namespace

const std::vector<std::string>& OWPage::Keys() {
    static const std::vector<std::string> keys = {"data", "has_more", "next_cursor"};
    return keys;
}
const std::vector<std::string>& OWChange::Keys() {
    static const std::vector<std::string> keys = {"op",         "type",        "id",          "change_seq",
                                                  "updated_at", "changed_at",  "changed_by",  "changed_via",
                                                  "element",    "deleted_at",  "deleted_by",  "deleted_via",
                                                  "deleted_client", "reason"};
    return keys;
}
const std::vector<std::string>& OWBacklinks::Keys() {
    static const std::vector<std::string> keys = {"data", "has_more", "next_cursor", "counts", "total"};
    return keys;
}
const std::vector<std::string>& OWBacklinkRow::Keys() {
    static const std::vector<std::string> keys = {"id", "type", "name", "supertype", "subtype", "via", "known_of", "hidden"};
    return keys;
}
const std::vector<std::string>& OWBacklinkCount::Keys() {
    static const std::vector<std::string> keys = {"elements", "fields"};
    return keys;
}
const std::vector<std::string>& OWChangesPage::Keys() {
    static const std::vector<std::string> keys = {"cursor", "changes", "has_more", "head", "epoch", "epoch_reason", "kept"};
    return keys;
}
const char* const OWKept::Place = "kept";
const std::vector<std::string>& OWKept::Keys() {
    static const std::vector<std::string> keys = {"from", "why", "token"};
    return keys;
}
const std::vector<std::string>& OWKeptMove::Keys() {
    static const std::vector<std::string> keys = {"moved", "why", "kept_cursor"};
    return keys;
}

OWClient::OWClient(OWClientConfig config) : state_(std::make_shared<State>()) {
    State& s = *state_;
    s.kind = KindOf(config.api_key);
    bool keyless = s.kind == OWKeyKind::None;
    if (config.world) {
        if (OWUnicode::StripWhite(*config.world).empty()) {
            s.error = "world is a world's id, not empty or white space; got \"" + *config.world + "\". With it, an "
                      "account token or no key reads that world through " + WorldReads + ".";
        } else if (!keyless && s.kind != OWKeyKind::Account) {
            s.error = std::string("A world key reads its own world; world is for an account token (ow_a_) or no key, "
                                  "which read the world it names through ") + WorldReads + ".";
        }
    }
    if (s.error.empty() && !config.transport)
        s.error = "A transport is required: the core has no HTTP of its own (the plugin's sends through Unreal's).";
    s.api_key = std::move(config.api_key);
    s.api_pin = std::move(config.api_pin);
    s.world = std::move(config.world);
    s.base_url = std::move(config.base_url);
    while (!s.base_url.empty() && s.base_url.back() == '/') s.base_url.pop_back();
    s.page_size = config.page_size > 0 ? config.page_size : 100;
    s.transport = std::move(config.transport);
    s.agent = config.agent;
    s.client_name = config.client.value_or(DefaultClientName);
    if (s.error.empty() && config.client && !IsClientName(*config.client)) {
        s.error = "client must be lower case letters, digits and hyphens, 1 to 32 characters ([a-z0-9-]{1,32}), such "
                  "as 'atlas'; got " + OWJson::Quote(*config.client) + ". It is sent as X-OW-Client on element "
                  "writes; leave it absent for '" + std::string(DefaultClientName) + "'.";
    }
}

OWClient::OWClient(OWClient&&) noexcept = default;
OWClient& OWClient::operator=(OWClient&&) noexcept = default;
OWClient::~OWClient() = default;

void OWClient::Stop() {
    if (!state_) return;  // moved from: nothing in flight here
    // Held for the loop: a handler below may destroy this client, and nothing after the loop reads `this`.
    StatePtr s = state_;
    ++s->gen;
    std::vector<std::shared_ptr<OWFlight>> live;
    for (auto& entry : s->flights)
        if (std::shared_ptr<OWFlight> f = entry.second.lock()) live.push_back(std::move(f));
    s->flights.clear();
    // In the order sent. A handler run here sends nothing: it runs under its request's generation, now behind.
    for (const std::shared_ptr<OWFlight>& f : live) {
        if (f->answered) continue;
        f->answered = true;
        std::function<void()> stop = std::move(f->stop);
        f->stop = nullptr;
        Answering under(s, f->gen);
        if (stop) stop();
    }
}

const std::string& OWClient::Error() const { return state_->error; }
const std::string& OWClient::BaseUrl() const { return state_->base_url; }
int64_t OWClient::PageSize() const { return state_->page_size; }
OWKeyKind OWClient::KeyKind() const { return state_->kind; }
const std::optional<std::string>& OWClient::World() const { return state_->world; }

OWKeyKind OWClient::KindOf(std::string_view key) {
    if (key.empty()) return OWKeyKind::None;
    if (key.rfind("ow_w_", 0) == 0) return OWKeyKind::Write;
    if (key.rfind("ow_r_", 0) == 0) return OWKeyKind::Read;
    if (key.rfind("ow_a_", 0) == 0) return OWKeyKind::Account;
    if (key.size() == 10 && std::all_of(key.begin(), key.end(), [](char c) { return c >= '0' && c <= '9'; }))
        return OWKeyKind::Legacy;
    return OWKeyKind::Unknown;
}

void OWClient::Health(OWHandler<OWJsonValue> done) {
    How how;
    how.auth = false;
    ObjectRequest(state_, "/health/", how, std::move(done));
}

void OWClient::GetWorld(OWHandler<OWJsonValue> done) {
    How how;
    how.world_read = true;
    ObjectRequest(state_, "/world/", how, std::move(done));
}

void OWClient::PatchWorld(const OWJsonValue& partial, OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    if (!partial.IsObject()) {
        return Refuse(done, std::string("PatchWorld: the world's settings are a JSON object; got ") + KindName(partial) +
                                "." + NothingSent);
    }
    // A copy, the caller's left alone: the server-managed keys and the world's own read-only ones out, everything else as
    // given, null included (the world's body is no element type, so Sanitize's "" for a null text is not applied).
    OWJsonValue body = partial;
    for (const std::string& f : ReadOnlyFields()) body.Erase(f);
    for (const std::string& f : WorldReadOnlyFields()) body.Erase(f);
    // A world key's write: its PIN, no X-OW-* (the server reads them on element writes only); an account token and a
    // keyless client are refused by the request's own rule, nothing sent.
    std::string why;
    How how;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    const std::string route = "PATCH /world/";
    SendRequest(state_, "PATCH", "/world/", {}, how,
                [route, done](OWReply<OWJsonValue> r) { done(Object(std::move(r), route)); });
}

void OWClient::Me(OWHandler<OWJsonValue> done) { ObjectRequest(state_, "/me/", How{}, std::move(done)); }

void OWClient::Members(OWHandler<OWJsonValue> done) {
    How how;
    how.token_world = true;
    ObjectRequest(state_, "/members/", how, [done](OWReply<OWJsonValue> r) {
        if (r.Ok()) {
            const OWJsonValue* rows = r.value.Find("data");
            r.value = rows && rows->IsArray() ? *rows : OWJsonValue::Array();
        }
        done(std::move(r));
    });
}

void OWClient::List(const std::string& type, const OWListOptions& options, OWHandler<OWPage> done) {
    ListOn(state_, type, options, std::move(done));
}

void OWClient::ListAll(const std::string& type, const OWListOptions& options, OWHandler<std::vector<OWJsonValue>> done,
                       std::function<void(int, size_t)> on_page) {
    auto walk = std::make_shared<Walk>();
    walk->state = state_;
    walk->type = type;
    walk->options = options;
    walk->done = std::move(done);
    walk->on_page = std::move(on_page);
    walk->cursor = options.cursor;
    walk->Run();
}

void OWClient::Get(const std::string& type, const std::string& id, const OWGetOptions& options,
                   OWHandler<OWJsonValue> done) {
    Query query;
    if (!options.expand.empty()) query.emplace_back("expand", Joined(options.expand));
    if (!options.fields.empty()) query.emplace_back("fields", Joined(options.fields));
    if (!options.view_as.empty()) query.emplace_back("as", options.view_as);
    // The type and the id each one path segment (the server's {type} and {id}), checked and escaped: never a route or a
    // query.
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/";
    if (!why.empty()) return Refuse(done, why);
    std::string route = "GET " + path;
    How how;
    how.world_read = true;
    SendRequest(state_, "GET", path, std::move(query), how,
            [route, done](OWReply<OWJsonValue> r) { done(Object(std::move(r), route)); });
}

void OWClient::Backlinks(const std::string& type, const std::string& id, const OWBacklinksOptions& options,
                         OWHandler<OWBacklinks> done) {
    if (!state_->error.empty()) return Refuse(done, "OWClient was not built: " + state_->error + NothingSent);
    // Each option as (name, value), in the TypeScript SDK's order; an empty value is not sent.
    const Query typed = {
        {"source_type", options.source_type},
        {"field", options.field},
        {"fields", Joined(options.fields)},
        {"limit", std::to_string(options.limit.value_or(state_->page_size))},
        {"cursor", options.cursor},
        {"as", options.view_as},
    };
    Query query;
    for (const auto& p : typed)
        if (!p.second.empty()) query.push_back(p);
    // The type and the id each one path segment (the server's {type} and {id}), checked and escaped: never a route or a
    // query.
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/backlinks";
    if (!why.empty()) return Refuse(done, why);
    std::string route = "GET " + path;
    How how;
    how.world_read = true;
    SendRequest(state_, "GET", path, std::move(query), how, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWBacklinks>(Object(std::move(raw), route), [&](OWJsonValue& body, OWReply<OWBacklinks>& r) {
            OWBacklinks& page = r.value;
            if (const OWJsonValue* rows = body.Find("data"); rows && !rows->IsNull()) {
                if (!rows->IsArray()) return Bad(r, route + " answered data that is not a list");
                for (const OWJsonValue& row : rows->Items()) {
                    if (!row.IsObject()) return Bad(r, route + " answered a row that is not an object");
                    OWBacklinkRow b;
                    b.id = TextOf(row.Find("id")).value_or("");
                    b.type = TextOf(row.Find("type")).value_or("");
                    b.name = TextOf(row.Find("name")).value_or("");
                    b.supertype = TextOf(row.Find("supertype")).value_or("");
                    b.subtype = TextOf(row.Find("subtype")).value_or("");
                    if (const OWJsonValue* via = row.Find("via"); via && via->IsArray())
                        for (const OWJsonValue& v : via->Items())
                            if (v.IsString()) b.via.push_back(v.Text());
                    if (const OWJsonValue* k = row.Find("known_of"); k && k->IsBool()) b.known_of = k->AsBool();
                    if (const OWJsonValue* h = row.Find("hidden"); h && h->IsBool()) b.hidden = h->AsBool();
                    const std::vector<std::string>& read = OWBacklinkRow::Keys();
                    for (size_t i = 0; i < row.Keys().size(); ++i)
                        if (std::find(read.begin(), read.end(), row.Keys()[i]) == read.end())
                            b.extra.Set(row.Keys()[i], row.Items()[i]);
                    page.data.push_back(std::move(b));
                }
            }
            const OWJsonValue* more = body.Find("has_more");
            page.has_more = more && more->IsBool() && more->AsBool();
            page.next_cursor = TextOf(body.Find("next_cursor")).value_or("");
            if (const OWJsonValue* counts = body.Find("counts"); counts && counts->IsObject()) {
                page.counts.emplace();
                for (size_t i = 0; i < counts->Keys().size(); ++i) {
                    OWBacklinkCount c;
                    const OWJsonValue& one = counts->Items()[i];
                    if (one.IsObject()) {
                        c.elements = IntOf(one.Find("elements")).value_or(0);
                        if (const OWJsonValue* fields = one.Find("fields"); fields && fields->IsObject())
                            for (size_t j = 0; j < fields->Keys().size(); ++j)
                                if (auto n = IntOf(&fields->Items()[j])) c.fields[fields->Keys()[j]] = *n;
                    }
                    (*page.counts)[counts->Keys()[i]] = std::move(c);
                }
            }
            page.total = IntOf(body.Find("total"));
        }));
    });
}

void OWClient::Draught(const std::string& character_id, const OWDraughtPolicy& policy, OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    for (const std::string& component : policy.components) {
        if (component.empty() || component.find(',') != std::string::npos) {
            return Refuse(done, "draught: each component is one section's name, not empty and without a comma; got " +
                                    OWJson::Quote(component) + "." + NothingSent);
        }
    }
    auto whole = [](const std::optional<int64_t>& n) { return n ? std::to_string(*n) : std::string(); };
    // Each key as (name, value), in the TypeScript SDK's order; an empty value is not sent.
    const Query typed = {
        {"components", Joined(policy.components)},
        {"mode", policy.mode},
        {"as_of", whole(policy.as_of)},
        {"undated", policy.undated},
        {"since", policy.since},
        {"budget", whole(policy.budget)},
        {"depth", whole(policy.depth)},
        // Left out, false is sent: the full packet whatever the server's own default, which turns true on 2027-05-02.
        {"compact", policy.compact ? "true" : "false"},
        {"lens", policy.lens},
    };
    Query query;
    for (const auto& p : typed)
        if (!p.second.empty()) query.push_back(p);
    // The id one path segment (the server's {id}), checked and escaped: never a route or a query.
    std::string why;
    std::string path = "/character/" + Seg("character_id", character_id, why) + "/context";
    if (!why.empty()) return Refuse(done, why);
    std::string route = "GET " + path;
    How how;
    how.world_read = true;
    SendRequest(state_, "GET", path, std::move(query), how,
                [route, done](OWReply<OWJsonValue> r) { done(Object(std::move(r), route)); });
}

void OWClient::Changes(const OWChangesOptions& options, OWHandler<OWChangesPage> done) {
    Query query;
    if (!options.since.empty()) query.emplace_back("since", options.since);
    query.emplace_back("limit", std::to_string(std::min(state_->page_size, MaxChangesLimit)));
    if (!options.after.empty()) query.emplace_back("after", options.after);
    StatePtr s = state_;
    How how;
    how.token_world = true;
    SendRequest(s, "GET", "/changes/", std::move(query), how, [s, done](OWReply<OWJsonValue> raw) {
        DropOnResync(s, raw);
        done(Then<OWChangesPage>(Object(std::move(raw), "GET /changes/"),
                                 [](OWJsonValue& body, OWReply<OWChangesPage>& r) { FeedPage(body, r); }));
    });
}

void OWClient::ChangesHead(OWHandler<OWChangesPage> done) {
    StatePtr s = state_;
    // What was held when the read was sent: a 304 answers that tag's tip.
    std::optional<OWChangesPage> held = s->head_held;
    How how;
    how.token_world = true;
    how.if_none_match = s->head_tag;
    how.not_modified = true;
    SendRequest(s, "GET", "/changes/", {{"head", "true"}}, how, [s, held, done](OWReply<OWJsonValue> raw) {
        if (raw.Ok() && raw.response && raw.response->status == 304) {
            OWReply<OWChangesPage> r;
            r.response = std::move(raw.response);
            if (!held) {
                r.error = OWApiError::Of(OWApiError::Kind::Api,
                                         "GET /changes?head=true answered 304 Not Modified while nothing is held: no tip "
                                         "read has answered 200 on this client, so there is no head to return",
                                         304, r.response->body);
                return done(std::move(r));
            }
            r.value.cursor = held->cursor;
            r.value.head = held->head;
            r.value.epoch = held->epoch;
            r.value.unchanged = true;
            return done(std::move(r));
        }
        DropOnResync(s, raw);
        const OWResponse* response = raw.response ? &*raw.response : nullptr;
        std::string tag = response && response->Header("ETag") ? *response->Header("ETag") : "";
        OWReply<OWChangesPage> r = Then<OWChangesPage>(Object(std::move(raw), "GET /changes/?head=true"),
                                                       [](OWJsonValue& body, OWReply<OWChangesPage>& out) {
                                                           FeedPage(body, out);
                                                       });
        if (r.Ok()) {
            s->head_tag = tag;
            OWChangesPage keep;
            keep.cursor = r.value.cursor;
            keep.head = r.value.head;
            keep.epoch = r.value.epoch;
            s->head_held = std::move(keep);
        }
        done(std::move(r));
    });
}

void OWClient::KeepMyPlace(const std::string& cursor, OWHandler<OWKeptMove> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    if (cursor.empty()) {
        return Refuse(done, std::string("KeepMyPlace: cursor is the cursor of the last page of a walk, a non-empty "
                                        "string.") + NothingSent);
    }
    // A world key's write: its PIN, no X-OW-* (no element is written); an account token and a keyless client are
    // refused by the request's own rule, nothing sent.
    How how;
    how.body = "{\"cursor\":" + OWJson::Quote(cursor) + "}";
    const std::string route = "POST /me/kept";
    SendRequest(state_, "POST", "/me/kept", {}, how, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWKeptMove>(Object(std::move(raw), route), [](OWJsonValue& body, OWReply<OWKeptMove>& r) {
            const OWJsonValue* moved = body.Find("moved");
            r.value.moved = moved && moved->IsBool() && moved->AsBool();
            r.value.why = TextOf(body.Find("why"));
            r.value.kept_cursor = TextOf(body.Find("kept_cursor"));
        }));
    });
}

// -- Joining by link -------------------------------------------------------------------------------------------------

void OWClient::AcceptJoin(const std::string& code, OWHandler<OWJoinedMembership> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    if (state_->kind != OWKeyKind::Account) {
        const char* held = "none";
        switch (state_->kind) {
            case OWKeyKind::Write: held = "a write key"; break;
            case OWKeyKind::Read: held = "a read key"; break;
            case OWKeyKind::Legacy: held = "a legacy key"; break;
            case OWKeyKind::Unknown: held = "a key of no known shape"; break;
            default: break;
        }
        return Refuse(done, std::string("AcceptJoin needs an account token (ow_a_); this client holds ") + held +
                                ". A world key cannot join a world; a player's or an agent's code is redeemed with no "
                                "key, OWJoin::Redeem." + NothingSent);
    }
    if (OWMessage::Trim(code).empty()) {
        return Refuse(done, std::string("AcceptJoin: a join code is required (OWJoin::ParseLink reads it out of a pasted "
                                        "link).") + NothingSent);
    }
    // An account route: the Bearer and the media type, never the PIN, no X-OW-* (no element is written), no world=.
    How how;
    how.body = "{\"code\":" + OWJson::Quote(code) + "}";
    const std::string route = "POST /account/join/";
    SendRequest(state_, "POST", "/account/join/", {}, how, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWJoinedMembership>(Object(std::move(raw), route), [](OWJsonValue& body, OWReply<OWJoinedMembership>& r) {
            r.value = OWJoin::MembershipOf(body);
        }));
    });
}

// -- The account -----------------------------------------------------------------------------------------------------

namespace {

// "" when this client may send an account route; else the refusal, naming the token `which` describes.
std::string AccountWhy(const OWClient::State& s, const char* call, const char* which = "such as a sign-in's") {
    if (!s.error.empty()) return NotBuilt(s);
    if (s.kind == OWKeyKind::Account) return "";
    const char* held = "none";
    switch (s.kind) {
        case OWKeyKind::Write: held = "a write key"; break;
        case OWKeyKind::Read: held = "a read key"; break;
        case OWKeyKind::Legacy: held = "a legacy key"; break;
        case OWKeyKind::Unknown: held = "a key of no known shape"; break;
        default: break;
    }
    return std::string(call) + " needs an account token (ow_a_), " + which + "; this client holds " + held + "." +
           NothingSent;
}

std::optional<std::string> RowText(const OWJsonValue& row, std::string_view key) {
    const OWJsonValue* v = row.Find(key);
    if (!v || !v->IsString()) return std::nullopt;
    return v->Text();
}

bool RowBool(const OWJsonValue& row, std::string_view key) {
    const OWJsonValue* v = row.Find(key);
    return v && v->IsBool() && v->AsBool();
}

// One world row as GET /account/worlds lists it and POST /account/worlds answers it: a key that is not a string reads
// as "", a flag that is not a boolean as false, a key row that is not an object is left out; keys absent stays absent.
void ReadAccountWorld(const OWJsonValue& row, OWAccountWorld& w) {
    w.id = RowText(row, "id").value_or("");
    w.name = RowText(row, "name").value_or("");
    w.role = RowText(row, "role").value_or("");
    w.public_read = RowBool(row, "public_read");
    w.member_role = RowText(row, "member_role");
    const OWJsonValue* keys = row.Find("keys");
    if (!keys || !keys->IsArray()) return;
    w.keys.emplace();
    for (const OWJsonValue& k : keys->Items()) {
        if (!k.IsObject()) continue;
        OWAccountWorldKey key;
        key.name = RowText(k, "name").value_or("");
        key.last4 = RowText(k, "last4").value_or("");
        key.scope = RowText(k, "scope").value_or("");
        key.revoked = RowBool(k, "revoked");
        key.ended = RowBool(k, "ended");
        w.keys->push_back(std::move(key));
    }
}

}  // namespace

void OWClient::ListAccountWorlds(OWHandler<std::vector<OWAccountWorld>> done) {
    std::string why = AccountWhy(*state_, "ListAccountWorlds");
    if (!why.empty()) return Refuse(done, why);
    // An account route: the Bearer alone, no world=, no PIN, no X-OW-*.
    const std::string route = "GET /account/worlds";
    SendRequest(state_, "GET", "/account/worlds", {}, How{}, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<std::vector<OWAccountWorld>>(Object(std::move(raw), route),
                                               [](OWJsonValue& body, OWReply<std::vector<OWAccountWorld>>& r) {
            const OWJsonValue* rows = body.Find("data");
            if (!rows || !rows->IsArray()) return;
            for (const OWJsonValue& row : rows->Items()) {
                if (!row.IsObject()) continue;
                OWAccountWorld w;
                ReadAccountWorld(row, w);
                r.value.push_back(std::move(w));
            }
        }));
    });
}

void OWClient::CreateAccountWorld(const std::string& name, const OWCreateAccountWorldOptions& options,
                                  OWHandler<OWAccountWorldCreated> done) {
    std::string why = AccountWhy(*state_, "CreateAccountWorld",
                                 "one that reaches the whole account (a sign-in's reads worlds only, and the server "
                                 "refuses it here)");
    if (!why.empty()) return Refuse(done, why);
    // The body: the name and each option given, in the server's order, each as given (the name and the key's name are
    // the server's to judge, as the TypeScript SDK leaves them).
    OWJsonValue body = OWJsonValue::Object();
    body.Set("name", OWJsonValue::String(name));
    if (options.pin) body.Set("pin", OWJsonValue::String(*options.pin));
    if (options.key_name) body.Set("key_name", OWJsonValue::String(*options.key_name));
    for (const auto& [key, line] : {std::pair<const char*, const std::optional<OWJsonValue>*>{"source", &options.source},
                                    {"producer", &options.producer}}) {
        if (!*line) continue;
        if (!(*line)->IsObject() && !(*line)->IsNull()) {
            return Refuse(done, std::string("CreateAccountWorld: ") + key + " is a JSON object, or null; got " +
                                    KindName(**line) + "." + NothingSent);
        }
        body.Set(key, **line);
    }
    // An account route: the Bearer and the media type alone, never the PIN or world=, no X-OW-* (no element is
    // written), no Idempotency-Key (a replay answers the world without its key).
    How how;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    const std::string route = "POST /account/worlds";
    SendRequest(state_, "POST", "/account/worlds", {}, how, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWAccountWorldCreated>(Object(std::move(raw), route),
                                         [](OWJsonValue& answer, OWReply<OWAccountWorldCreated>& r) {
            ReadAccountWorld(answer, r.value);
            r.value.key = RowText(answer, "key").value_or("");
        }));
    });
}

void OWClient::RevokeAccountToken(const std::string& token_id, OWHandler<OWJsonValue> done) {
    std::string why = AccountWhy(*state_, "RevokeAccountToken");
    if (!why.empty()) return Refuse(done, why);
    if (token_id.empty()) {
        return Refuse(done, std::string("RevokeAccountToken: the token's id is required (a sign-in's token_id).") +
                                NothingSent);
    }
    std::string path = "/account/tokens/" + Seg("token_id", token_id, why);
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.allow_empty = true;
    SendRequest(state_, "DELETE", path, {}, how, std::move(done));
}

// -- The raw request -------------------------------------------------------------------------------------------------------

void OWClient::Request(const std::string& method, const std::string& path, const OWRequestOptions& options,
                       OWHandler<OWJsonValue> done) {
    static const char* const methods[] = {"GET", "POST", "PUT", "PATCH", "DELETE"};
    if (std::find(std::begin(methods), std::end(methods), method) == std::end(methods))
        return Refuse(done, std::string("request: the method is one of GET, POST, PUT, PATCH, DELETE, in capitals.") +
                                NothingSent);
    if (path.empty() || path[0] != '/' || path.find_first_of("?#") != std::string::npos) {
        return Refuse(done, std::string("request: the path is the route under base_url, starting with '/'; its query "
                                        "goes in OWRequestOptions::query.") + NothingSent);
    }
    if (options.body && method == "GET") return Refuse(done, std::string("request: a GET carries no body.") + NothingSent);
    OWWriteOptions conditional;
    conditional.if_match = options.if_match;
    std::string why = IfMatchWhy("request", conditional);
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.auth = options.auth;
    how.world_read = options.world_read;
    how.token_world = options.account_token == OWAccountTokenRoute::World;
    how.token_path = options.account_token == OWAccountTokenRoute::Path;
    how.raw_query = options.query;
    if (options.body) {
        how.body = BodyText(*options.body, why);
        if (!why.empty()) return Refuse(done, why);
    }
    how.idempotency_key = options.idempotency_key;
    how.if_match = options.if_match;
    how.if_none_match = options.if_none_match;
    how.not_modified = !options.if_none_match.empty();
    // write and element_write as the TypeScript SDK reads them: both, every write header; write alone, X-OW-Agent alone;
    // element_write alone, X-OW-Client alone.
    how.write = options.write && options.element_write;
    how.agent = options.write && !options.element_write;
    how.named = options.element_write && !options.write;
    how.proposable = options.proposable;
    how.allow_empty = true;
    // The caller's own path, checked above and sent as given, as the TypeScript SDK's request sends it: the one request
    // whose path the source scan (tests/test_path_segments.cpp) reads apart.
    SendRequest(state_, method, path, {}, how, std::move(done));
}

// OWJoin's two keyless calls are made here, through SendRequest, so the core keeps one request builder and one path scan
// (tests/test_path_segments.cpp). Each goes on a bare state of its own: no key, no world, the config's transport and
// API root; `auth` off, so no API-Key, API-Pin or Bearer and no client refused for its key (the server declares no security
// on either route), and no element write, so no X-OW-*.
namespace {

// "" when the call may be sent; else the refusal.
std::string JoinWhy(const char* call, const std::string& code, const OWJoinConfig& where) {
    if (OWMessage::Trim(code).empty()) {
        return std::string(call) + ": a join code is required (the part of the link after #: OWJoin::ParseLink reads it "
                                   "out of a pasted link)." + NothingSent;
    }
    if (!where.transport) {
        return std::string(call) + ": a transport is required: the core has no HTTP of its own (the plugin's sends "
                                   "through Unreal's)." + NothingSent;
    }
    return "";
}

StatePtr Keyless(const OWJoinConfig& where) {
    auto s = std::make_shared<OWClient::State>();
    s->base_url = where.base_url;
    while (!s->base_url.empty() && s->base_url.back() == '/') s->base_url.pop_back();
    if (s->base_url.empty()) s->base_url = OWClient::DefaultBaseUrl;
    s->transport = where.transport;
    return s;
}

}  // namespace

void OWJoin::Preview(const std::string& code, const OWJoinConfig& where, OWHandler<OWJoinPreview> done) {
    std::string why = JoinWhy("OWJoin::Preview", code, where);
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.auth = false;
    how.body = "{\"code\":" + OWJson::Quote(code) + "}";
    const std::string route = "POST /join/preview/";
    SendRequest(Keyless(where), "POST", "/join/preview/", {}, how, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWJoinPreview>(Object(std::move(raw), route), [](OWJsonValue& body, OWReply<OWJoinPreview>& r) {
            r.value = OWJoin::PreviewOf(body);
        }));
    });
}

void OWJoin::Redeem(const std::string& code, const OWRedeemOptions& options, const OWJoinConfig& where,
                    OWHandler<OWJoined> done) {
    std::string why = JoinWhy("OWJoin::Redeem", code, where);
    if (!why.empty()) return Refuse(done, why);
    // In the order keel's tests and the TypeScript SDK send them; each only when set.
    OWJsonValue body = OWJsonValue::Object();
    body.Set("code", OWJsonValue::String(code));
    if (options.name) body.Set("name", OWJsonValue::String(*options.name));
    if (options.agent_name) body.Set("agent_name", OWJsonValue::String(*options.agent_name));
    if (options.character) body.Set("character", OWJsonValue::String(*options.character));
    How how;
    how.auth = false;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    const std::string route = "POST /join/";
    SendRequest(Keyless(where), "POST", "/join/", {}, how, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWJoined>(Object(std::move(raw), route), [](OWJsonValue& answer, OWReply<OWJoined>& r) {
            r.value = OWJoin::JoinedOf(answer);
        }));
    });
}

// The sign-in's code exchange (OWSignIn::Complete), made here through SendRequest so the core keeps one request builder
// and one path scan: no credential, the JSON body with Content-Type alone, no X-OW-*. The answer is handed on as the
// transport gave it (a failure too), for the sign-in's own reader, which keeps the token out of every error.
void SignInExchange(const OWJoinConfig& where, std::string body, std::function<void(OWResponse)> done) {
    How how;
    how.auth = false;
    how.body = std::move(body);
    SendRequest(Keyless(where), "POST", "/auth/token", {}, how, [done](OWReply<OWJsonValue> raw) {
        OWResponse res;
        if (raw.response) res = std::move(*raw.response);
        else res.failure = "no answer";
        done(std::move(res));
    });
}

// -- Element writes ---------------------------------------------------------------------------------------------------

const char* const OWClient::DefaultClientName = "unreal-sdk";
const std::string& OWClient::ClientName() const { return state_->client_name; }
bool OWClient::Agent() const { return state_->agent; }

const std::vector<std::string>& OWClient::ReadOnlyFields() {
    static const std::vector<std::string> fields = {"world",    "type",     "created_at", "updated_at",
                                                    "change_seq", "known_of", "hidden",     "x_served_trimmed"};
    return fields;
}

const std::vector<std::string>& OWClient::WorldReadOnlyFields() {
    static const std::vector<std::string> fields = {"id", "slug", "public_page", "public_read", "agent_narrator_rule",
                                                    "agent_writes_proposed", "origin", "counts", "came_in"};
    return fields;
}

bool OWClient::IsKnownOf(const OWJsonValue& body) {
    const OWJsonValue* marker = body.IsObject() ? body.Find("known_of") : nullptr;
    return marker && marker->IsBool() && marker->AsBool();
}

OWJsonValue OWClient::Sanitize(const OWJsonValue& payload, std::string_view type, bool create) {
    if (!payload.IsObject()) return payload;
    // The base's scalar strings (schema.json's base, id and world aside: an id's null is kept, world is left out) and
    // the type's own (OWLens::FieldsOf, kind Text: schema.json's scalar_str), the Unity SDK's IsStringField.
    static const std::vector<std::string> base = {"name", "description", "supertype", "subtype", "image_url"};
    std::vector<std::string> strings = base;
    for (const OWLens::OWLensField& f : OWLens::FieldsOf(type))
        if (f.kind == OWLens::OWFieldKind::Text) strings.emplace_back(f.name);
    OWJsonValue body = payload;
    // hidden is the one mark a create takes (the TypeScript SDK's CREATE_FIELDS): hidden: true on a create makes the
    // element hidden from its first moment, and an update ignores it, so a patch and a proposal leave it out.
    for (const std::string& f : ReadOnlyFields())
        if (!(create && f == "hidden")) body.Erase(f);
    for (size_t i = 0; i < body.Size(); ++i) {
        // string-empty-is-unset: "" is the wire's unset, and the server has no null to store. A null that was a NaN or an
        // infinity is kept, for the body's own refusal (BodyText) to name.
        if (body.Items()[i].IsNull() && !body.Items()[i].NonFinite() && std::find(strings.begin(), strings.end(), body.Keys()[i]) != strings.end())
            body.Items()[i] = OWJsonValue::String("");
    }
    return body;
}

const std::vector<std::string>& OWBulkSlot::Keys() {
    static const std::vector<std::string> keys = {"status", "id", "created_at", "updated_at", "error", "proposal"};
    return keys;
}
const std::vector<std::string>& OWBulkResult::Keys() {
    static const std::vector<std::string> keys = {"errors", "items"};
    return keys;
}
std::vector<size_t> OWBulkResult::Failed() const {
    std::vector<size_t> out;
    for (size_t i = 0; i < items.size(); ++i)
        if (!items[i].Succeeded()) out.push_back(i);
    return out;
}
size_t OWBulkResult::SucceededCount() const { return items.size() - Failed().size(); }
bool OWBulkResult::AllSucceeded() const { return !errors && Failed().empty(); }

void OWClient::Create(const std::string& type, const OWJsonValue& element, const OWCreateOptions& options,
                      OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why;
    OWJsonValue body = WriteBody("create", element, type, why, true);
    if (!why.empty()) return Refuse(done, why);
    // An id minted here, so a retry can name the element: keyed under a key, so the retry sends the same body.
    if (NoId(body)) body.Set("id", OWJsonValue::String(OWId::Mint(options.idempotency_key, 0)));
    std::string path = "/" + Seg("type", type, why) + "/";
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.write = true;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    how.idempotency_key = options.idempotency_key;
    ElementWrite(state_, "POST", path, how, std::move(done));
}

void OWClient::Upsert(const std::string& type, const std::string& id, const OWJsonValue& element,
                      OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why;
    OWJsonValue body = WriteBody("upsert", element, type, why, true);
    if (!why.empty()) return Refuse(done, why);
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/";
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.write = true;
    how.proposable = true;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    ElementWrite(state_, "PUT", path, how, std::move(done));
}

void OWClient::Patch(const std::string& type, const std::string& id, const OWJsonValue& partial,
                     const OWWriteOptions& options, OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why = IfMatchWhy("patch", options);
    if (!why.empty()) return Refuse(done, why);
    OWJsonValue body = WriteBody("patch", partial, type, why);
    if (!why.empty()) return Refuse(done, why);
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/";
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.write = true;
    how.proposable = true;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    how.if_match = options.if_match;
    ElementWrite(state_, "PATCH", path, how, std::move(done));
}

void OWClient::Delete(const std::string& type, const std::string& id, const OWWriteOptions& options,
                      OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why = IfMatchWhy("delete", options);
    if (!why.empty()) return Refuse(done, why);
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/";
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.write = true;
    how.allow_empty = true;
    how.if_match = options.if_match;
    SendRequest(state_, "DELETE", path, {}, how, [done](OWReply<OWJsonValue> r) {
        if (r.Ok()) r.value = OWJsonValue();
        done(std::move(r));
    });
}

void OWClient::EditLinks(const std::string& type, const std::string& id, const std::string& field,
                         const OWLinkEdit& edit, const OWWriteOptions& options, OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why = IfMatchWhy("edit links", options);
    if (!why.empty()) return Refuse(done, why);
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/links/" + Seg("field", field, why);
    if (!why.empty()) return Refuse(done, why);
    OWJsonValue body = OWJsonValue::Object();
    for (auto [name, ids] : {std::make_pair("add", &edit.add), std::make_pair("remove", &edit.remove)}) {
        if (!*ids) continue;
        OWJsonValue list = OWJsonValue::Array();
        for (const std::string& one : **ids) list.Push(OWJsonValue::String(one));
        body.Set(name, std::move(list));
    }
    How how;
    how.write = true;
    how.proposable = true;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    how.if_match = options.if_match;
    ElementWrite(state_, "POST", path, how, std::move(done));
}

void OWClient::Bulk(const std::vector<OWBulkItem>& items, const OWBulkOptions& options, OWHandler<OWBulkResult> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    if (items.empty()) return Refuse(done, std::string("bulk: needs at least one item.") + NothingSent);
    OWJsonValue list = OWJsonValue::Array();
    for (size_t i = 0; i < items.size(); ++i) {
        std::string where = "bulk: items[" + std::to_string(i) + "]";
        if (items[i].type.empty()) return Refuse(done, where + " needs a type." + NothingSent);
        std::string why;
        // A null element is an empty one, as the Unity SDK's BulkAsync reads it.
        OWJsonValue element = WriteBody(where, items[i].element.IsNull() ? OWJsonValue::Object() : items[i].element,
                                        items[i].type, why, true);
        if (!why.empty()) return Refuse(done, why);
        if (NoId(element))
            element.Set("id", OWJsonValue::String(OWId::Mint(options.idempotency_key, static_cast<int64_t>(i))));
        OWJsonValue slot = OWJsonValue::Object();
        slot.Set("type", OWJsonValue::String(items[i].type));
        slot.Set("element", std::move(element));
        list.Push(std::move(slot));
    }
    OWJsonValue body = OWJsonValue::Object();
    body.Set("items", std::move(list));
    body.Set("atomic", OWJsonValue::Bool(options.atomic));
    if (options.create_only) body.Set("create_only", OWJsonValue::Bool(true));
    std::string why;
    How how;
    how.write = true;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    how.idempotency_key = options.idempotency_key;
    SendRequest(state_, "POST", "/bulk/", {}, how, [done](OWReply<OWJsonValue> raw) {
        done(Then<OWBulkResult>(Object(std::move(raw), "POST /bulk/"),
                                [](OWJsonValue& answer, OWReply<OWBulkResult>& r) { BulkOf(answer, r); }));
    });
}


// -- Proposed changes ------------------------------------------------------------------------------------------------

namespace {

// A JSON value the server serves, as itself; absent for null or no key.
std::optional<OWJsonValue> ValueOf(const OWJsonValue* v) {
    if (!v || v->IsNull()) return std::nullopt;
    return *v;
}

OWJsonValue TextOrNull(const std::optional<std::string>& s) { return s ? OWJsonValue::String(*s) : OWJsonValue(); }
OWJsonValue ValueOrNull(const std::optional<OWJsonValue>& v) { return v ? *v : OWJsonValue(); }

// A JSON value as text: a string as itself, any other value its compact JSON.
std::optional<std::string> AsText(const std::optional<OWJsonValue>& v) {
    if (!v) return std::nullopt;
    return v->IsString() ? v->Text() : Compact(*v);
}

// A proposal list's query, in the Unity SDK's order: state, since, element, limit (the page size when absent), cursor.
Query ProposalQueryOf(const OWProposalQuery& q, int64_t page_size) {
    Query out;
    if (!q.state.empty()) out.emplace_back("state", q.state);
    if (!q.since.empty()) out.emplace_back("since", q.since);
    if (!q.element.empty()) out.emplace_back("element", q.element);
    out.emplace_back("limit", std::to_string(q.limit.value_or(page_size)));
    if (!q.cursor.empty()) out.emplace_back("cursor", q.cursor);
    return out;
}

// A list's request: the query's tag sent as If-None-Match exactly as given, and a 304 read by the answer (PageAnswer).
How ListHow(const OWProposalQuery& q) {
    How how;
    how.if_none_match = q.if_none_match.value_or("");
    how.not_modified = true;
    return how;
}

// "" when the query's tag may be sent; else the refusal, in the TypeScript SDK's words (4.221.0): a tag given is the
// etag of an earlier read, never empty.
std::string TagWhy(const char* call, const OWProposalQuery& q) {
    if (!q.if_none_match || !q.if_none_match->empty()) return "";
    return std::string(call) + ": if_none_match is the etag of an earlier read, a non-empty string; got \"\"." +
           NothingSent;
}

// A list's answer, as the TypeScript SDK's taggedList (4.221.0) reads it: {data, has_more, next_cursor} read into rows,
// the ETag beside it (absent when none came); a 304 to a call that sent `tag` is unchanged, with no rows, its etag the
// 304's own or else the tag sent; a 304 to a call that sent none is an error, never a page.
OWHandler<OWJsonValue> PageAnswer(std::string route, std::string tag, OWHandler<OWProposalPage> done) {
    return [route, tag, done](OWReply<OWJsonValue> raw) {
        std::optional<std::string> etag;
        if (raw.response)
            if (const std::string* sent = raw.response->Header("ETag")) etag = *sent;
        if (raw.Ok() && raw.response && raw.response->status == 304) {
            OWReply<OWProposalPage> r;
            r.response = std::move(raw.response);
            if (tag.empty()) {
                r.error = OWApiError::Of(OWApiError::Kind::Api,
                                         route + " answered 304 Not Modified to a read that sent no If-None-Match: there "
                                                 "is no list to return",
                                         304, r.response->body);
                return done(std::move(r));
            }
            r.value.unchanged = true;
            r.value.etag = etag ? *etag : tag;
            return done(std::move(r));
        }
        OWReply<OWProposalPage> r =
            Then<OWProposalPage>(Object(std::move(raw), route), [&](OWJsonValue& body, OWReply<OWProposalPage>& out) {
                if (const OWJsonValue* rows = body.Find("data"); rows && !rows->IsNull()) {
                    if (!rows->IsArray()) return Bad(out, route + " answered data that is not a list");
                    for (const OWJsonValue& row : rows->Items()) {
                        std::optional<OWProposal> p = OWProposal::Of(row);
                        if (!p) return Bad(out, route + " answered a row that is not a proposal");
                        out.value.data.push_back(std::move(*p));
                    }
                }
                const OWJsonValue* more = body.Find("has_more");
                out.value.has_more = more && more->IsBool() && more->AsBool();
                out.value.next_cursor = TextOf(body.Find("next_cursor")).value_or("");
            });
        if (r.Ok()) r.value.etag = etag;
        done(std::move(r));
    };
}

// An answer whose `proposal` is the row (a propose, a decline): the row, else an error of kind Answer.
OWHandler<OWJsonValue> RowAnswer(std::string route, OWHandler<OWProposal> done) {
    return [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWProposal>(Object(std::move(raw), route), [&](OWJsonValue& body, OWReply<OWProposal>& r) {
            std::optional<OWProposal> row = OWProposal::Of(body.Find("proposal") ? *body.Find("proposal") : OWJsonValue());
            if (!row) return Bad(r, route + " answered no proposal");
            r.value = std::move(*row);
        }));
    };
}

}  // namespace

bool OWProposal::IsNewElement() const { return kind == KindNewElement; }
std::optional<std::string> OWProposal::EvidenceText() const { return AsText(evidence); }
std::optional<std::string> OWProposal::ExpiresText() const { return AsText(expires); }

const std::vector<std::string>& OWProposal::Keys() {
    static const std::vector<std::string> keys = {
        "kind",     "id",       "element_type", "element_id", "house",      "state",          "fields",
        "omitted",  "base",     "base_seq",     "evidence",   "expires",    "by",             "via",
        "client",   "decided_by", "decided_at", "decline_reason", "created_at", "updated_at"};
    return keys;
}

std::optional<OWProposal> OWProposal::Of(const OWJsonValue& row) {
    if (!row.IsObject()) return std::nullopt;
    OWProposal p;
    p.kind = TextOf(row.Find("kind")).value_or("");
    p.id = TextOf(row.Find("id")).value_or("");
    p.element_type = TextOf(row.Find("element_type")).value_or("");
    p.element_id = TextOf(row.Find("element_id")).value_or("");
    p.house = TextOf(row.Find("house"));
    p.state = TextOf(row.Find("state")).value_or("");
    if (const OWJsonValue* f = row.Find("fields"); f && f->IsObject()) p.fields = *f;
    if (const OWJsonValue* o = row.Find("omitted"); o && o->IsArray()) {
        p.omitted.emplace();
        for (const OWJsonValue& name : o->Items())
            if (name.IsString()) p.omitted->push_back(name.Text());
    }
    if (const OWJsonValue* b = row.Find("base"); b && b->IsObject()) p.base = *b;
    p.base_seq = IntOf(row.Find("base_seq")).value_or(0);
    p.evidence = ValueOf(row.Find("evidence"));
    p.expires = ValueOf(row.Find("expires"));
    p.by = TextOf(row.Find("by"));
    p.via = TextOf(row.Find("via"));
    p.client = TextOf(row.Find("client"));
    p.decided_by = TextOf(row.Find("decided_by"));
    p.decided_at = TextOf(row.Find("decided_at"));
    p.decline_reason = TextOf(row.Find("decline_reason"));
    p.created_at = TextOf(row.Find("created_at"));
    p.updated_at = TextOf(row.Find("updated_at"));
    return p;
}

OWJsonValue OWProposal::ToJson() const {
    OWJsonValue out = OWJsonValue::Object();
    out.Set("kind", kind.empty() ? OWJsonValue() : OWJsonValue::String(kind));
    out.Set("id", OWJsonValue::String(id));
    out.Set("element_type", OWJsonValue::String(element_type));
    out.Set("element_id", OWJsonValue::String(element_id));
    out.Set("house", TextOrNull(house));
    out.Set("state", OWJsonValue::String(state));
    out.Set("fields", fields);
    OWJsonValue names;
    if (omitted) {
        names = OWJsonValue::Array();
        for (const std::string& name : *omitted) names.Push(OWJsonValue::String(name));
    }
    out.Set("omitted", std::move(names));
    out.Set("base", base);
    out.Set("base_seq", OWJsonValue::Number(base_seq));
    out.Set("evidence", ValueOrNull(evidence));
    out.Set("expires", ValueOrNull(expires));
    out.Set("by", TextOrNull(by));
    out.Set("via", TextOrNull(via));
    out.Set("client", TextOrNull(client));
    out.Set("decided_by", TextOrNull(decided_by));
    out.Set("decided_at", TextOrNull(decided_at));
    out.Set("decline_reason", TextOrNull(decline_reason));
    out.Set("created_at", TextOrNull(created_at));
    out.Set("updated_at", TextOrNull(updated_at));
    return out;
}

const std::vector<std::string>& OWProposalPage::Keys() {
    static const std::vector<std::string> keys = {"data", "has_more", "next_cursor"};
    return keys;
}
const std::vector<std::string>& OWProposalAccepted::Keys() {
    static const std::vector<std::string> keys = {"proposal", "element"};
    return keys;
}
const std::vector<std::string>& OWReviewed::Keys() {
    static const std::vector<std::string> keys = {"element", "deleted"};
    return keys;
}

void OWClient::Propose(const std::string& type, const std::string& id, const OWJsonValue& fields,
                       const std::string& evidence, const OWProposeOptions& options, OWHandler<OWProposal> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    if (!fields.IsObject()) {
        return Refuse(done, std::string("propose: fields must be an object of the fields to change and their new "
                                        "values, as in a PATCH body.") + NothingSent);
    }
    std::string why;
    OWJsonValue cleaned = WriteBody("propose", fields, type, why);
    if (!why.empty()) return Refuse(done, why);
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/proposals";
    if (!why.empty()) return Refuse(done, why);
    OWJsonValue body = OWJsonValue::Object();
    body.Set("fields", std::move(cleaned));
    body.Set("evidence", OWJsonValue::String(evidence));
    if (!options.expires.empty()) body.Set("expires", OWJsonValue::String(options.expires));
    How how;
    how.write = true;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    how.idempotency_key = options.idempotency_key;
    SendRequest(state_, "POST", path, {}, how, RowAnswer("POST " + path, std::move(done)));
}

void OWClient::ListProposals(const std::string& type, const std::string& id, const OWProposalQuery& query,
                             OWHandler<OWProposalPage> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    if (!query.element.empty()) {
        return Refuse(done, std::string("ListProposals: element filters the world's queue (WorldProposals); one "
                                        "element's list is already one element's.") + NothingSent);
    }
    std::string why = TagWhy("ListProposals", query);
    if (!why.empty()) return Refuse(done, why);
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/proposals";
    if (!why.empty()) return Refuse(done, why);
    SendRequest(state_, "GET", path, ProposalQueryOf(query, state_->page_size), ListHow(query),
            PageAnswer("GET " + path, query.if_none_match.value_or(""), std::move(done)));
}

void OWClient::WorldProposals(const OWProposalQuery& query, OWHandler<OWProposalPage> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    const std::string why = TagWhy("WorldProposals", query);
    if (!why.empty()) return Refuse(done, why);
    std::string path = "/world/proposals";
    SendRequest(state_, "GET", path, ProposalQueryOf(query, state_->page_size), ListHow(query),
            PageAnswer("GET " + path, query.if_none_match.value_or(""), std::move(done)));
}

void OWClient::AcceptProposal(const std::string& type, const std::string& id, const std::string& pid,
                              OWHandler<OWProposalAccepted> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/proposals/" + Seg("pid", pid, why) + "/accept";
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.write = true;
    const std::string route = "POST " + path;
    SendRequest(state_, "POST", path, {}, how, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<OWProposalAccepted>(Object(std::move(raw), route), [&](OWJsonValue& body, OWReply<OWProposalAccepted>& r) {
            std::optional<OWProposal> row = OWProposal::Of(body.Find("proposal") ? *body.Find("proposal") : OWJsonValue());
            const OWJsonValue* element = body.Find("element");
            if (!row) return Bad(r, route + " answered no proposal");
            if (!element || !element->IsObject()) return Bad(r, route + " answered no element");
            r.value.proposal = std::move(*row);
            r.value.element = *element;
        }));
    });
}

void OWClient::DeclineProposal(const std::string& type, const std::string& id, const std::string& pid,
                               const std::optional<std::string>& reason, OWHandler<OWProposal> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/proposals/" + Seg("pid", pid, why) + "/decline";
    if (!why.empty()) return Refuse(done, why);
    How how;
    if (reason) {
        OWJsonValue body = OWJsonValue::Object();
        body.Set("reason", OWJsonValue::String(*reason));
        how.body = BodyText(body, why);
    }
    SendRequest(state_, "POST", path, {}, how, RowAnswer("POST " + path, std::move(done)));
}

void OWClient::WithdrawProposal(const std::string& type, const std::string& id, const std::string& pid,
                                OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/proposals/" + Seg("pid", pid, why);
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.allow_empty = true;
    SendRequest(state_, "DELETE", path, {}, how, [done](OWReply<OWJsonValue> r) {
        if (r.Ok()) r.value = OWJsonValue();
        done(std::move(r));
    });
}

void OWClient::ReviewNewElement(const std::string& type, const std::string& id, const std::string& decision,
                                const std::optional<std::string>& reason, OWHandler<OWReviewed> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    const bool accept = decision == OWReviewed::Accept;
    if (!accept && decision != OWReviewed::Decline) {
        return Refuse(done, "ReviewNewElement: decision must be 'accept' or 'decline', got " + OWJson::Quote(decision) +
                                "." + NothingSent);
    }
    // The server takes {decision: accept} or {decision: decline, reason?}: a reason with an accept is its 422.
    if (reason && accept)
        return Refuse(done, std::string("ReviewNewElement: a reason goes with a decline only.") + NothingSent);
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/review";
    if (!why.empty()) return Refuse(done, why);
    OWJsonValue body = OWJsonValue::Object();
    body.Set("decision", OWJsonValue::String(decision));
    if (reason) body.Set("reason", OWJsonValue::String(*reason));
    How how;
    how.write = true;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    const std::string route = "POST " + path;
    SendRequest(state_, "POST", path, {}, how, [route, accept, done](OWReply<OWJsonValue> raw) {
        done(Then<OWReviewed>(Object(std::move(raw), route), [&](OWJsonValue& answer, OWReply<OWReviewed>& r) {
            if (const OWJsonValue* e = answer.Find("element"); e && e->IsObject()) r.value.element = *e;
            if (const OWJsonValue* d = answer.Find("deleted"); d && d->IsString()) r.value.deleted = d->Text();
            // The server answers exactly one of the two; a 200 without the one this decision settles is never read as settled.
            if (accept ? !r.value.element : !r.value.deleted) {
                int status = r.response ? r.response->status : 0;
                Bad(r, route + " answered " + std::to_string(status) + " without its " + (accept ? "element" : "deleted") +
                           ": the review's outcome is unknown");
            }
        }));
    });
}

// -- Images and files -------------------------------------------------------------------------------------------------
//
// Each upload and removal is two steps: a ticket from the server through SendRequest (its credential rules, the PIN as on every
// write), then HostSend to the URL the ticket names, with the ticket alone. Mirrors the TypeScript SDK's
// createMediaTicket ... removeFile.

namespace {

// A reply carried into another type's: its error and response, no value (a ticket's refusal is the upload's).
template <typename T, typename U>
OWReply<T> Carried(OWReply<U> r) {
    OWReply<T> out;
    out.error = std::move(r.error);
    out.response = std::move(r.response);
    return out;
}

// An answer read by T::Of: the server's or the host's object; anything else is kind Answer.
template <typename T>
OWHandler<OWJsonValue> TypedAnswer(std::string route, OWHandler<T> done) {
    return [route, done](OWReply<OWJsonValue> raw) {
        done(Then<T>(Object(std::move(raw), route), [&](OWJsonValue& body, OWReply<T>& r) {
            std::optional<T> v = T::Of(body);
            if (!v) return Bad(r, route + " answered a body that is not a JSON object");
            r.value = std::move(*v);
        }));
    };
}

// Bytes past a ticket's max_bytes: a 413 too_large before any byte is sent, as the host would answer, with the
// TypeScript SDK's words and body.
OWApiError TooLarge(const char* what, size_t size, int64_t max) {
    OWApiError e = OWApiError::Of(OWApiError::Kind::Api,
                                  std::string(what) + " is " + std::to_string(size) +
                                      " bytes; this ticket accepts at most " + std::to_string(max) + "." + NothingSent,
                                  413,
                                  "{\"error\":\"too_large\",\"max_bytes\":" + std::to_string(max) +
                                      ",\"got\":" + std::to_string(size) + "}");
    e.code = "too_large";
    return e;
}

// The second step of a ticketed call: one POST to the upload host's URL the ticket names, whole, with the ticket as its
// Bearer and X-Key when given, the bytes when there are any, and nothing of this client's (no key, PIN, account token
// or X-OW-*). Not a server request, so none of SendRequest's rules apply. The host's refusal is FromResponse's, which reads
// its {"error": "<code>"} as the code; no answer is kind Transport in the TypeScript SDK's words, naming the URL and
// never the ticket.
void HostSend(const StatePtr& s, const std::string& what, const std::string& host_url, const std::string& ticket,
              const std::string& key, std::optional<std::string> bytes, OWHandler<OWJsonValue> done) {
    OWRequest request;
    request.method = "POST";
    request.url = host_url;
    request.headers.emplace_back("Authorization", "Bearer " + ticket);
    if (!key.empty()) request.headers.emplace_back("X-Key", key);
    request.body = std::move(bytes);
    const std::string route = "POST " + host_url;
    if (StoppedNow(*s)) return done(StoppedReply(NotSentWhy(route)));
    std::shared_ptr<OWFlight> flight = Board(s, "POST", route, done);
    s->transport->Send(std::move(request), [s, what, route, flight, done](OWResponse response) {
        if (!Land(*s, *flight)) return;
        OWReply<OWJsonValue> r;
        if (response.status == 0 || !response.failure.empty()) {
            std::string why = response.failure.empty() ? "no answer" : response.failure;
            r.error =
                OWApiError::Of(OWApiError::Kind::Transport, "OnlyWorlds " + what + " failed: " + route + ": " + why);
        } else if (!response.IsSuccess()) {
            r.error = OWApiError::FromResponse(response, static_cast<int64_t>(std::time(nullptr)));
        } else {
            OWJsonParseResult parsed = OWJson::Parse(response.body);
            if (parsed.ok) {
                r.value = std::move(parsed.value);
            } else {
                r.error = OWApiError::Of(OWApiError::Kind::Answer,
                                         route + " answered " + std::to_string(response.status) +
                                             " with a body that is not JSON",
                                         response.status, response.body);
            }
        }
        r.response = std::move(response);
        Answering under(s, flight->gen);
        done(std::move(r));
    });
}

void MediaTicketOn(const StatePtr& s, OWHandler<OWMediaTicket> done) {
    std::string path = "/media/ticket";
    How how;
    how.named = true;
    SendRequest(s, "POST", path, {}, how, TypedAnswer<OWMediaTicket>("POST " + path, std::move(done)));
}

void RemovalTicketOn(const StatePtr& s, const std::string& key_or_url, OWHandler<OWRemovalTicket> done) {
    OWJsonValue body = OWJsonValue::Object();
    body.Set("key", OWJsonValue::String(OWMedia::ObjectKey(key_or_url)));
    std::string why;
    How how;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    std::string path = "/media/remove-ticket";
    SendRequest(s, "POST", path, {}, how, TypedAnswer<OWRemovalTicket>("POST " + path, std::move(done)));
}

// The refusal of a name whose kind the server cannot tell, in the TypeScript SDK's words.
std::string KindWhy(const std::string& name) {
    size_t cut = name.find_last_of("/\\");
    std::string base = cut == std::string::npos ? name : name.substr(cut + 1);
    std::string allowed;
    for (const auto& [ext, kind] : OWMedia::FileExtensions()) allowed += (allowed.empty() ? "." : " .") + ext;
    return "Cannot tell the kind of " + OWJson::Quote(base) +
           " from its name: a file on an element must end in one of " + allowed + " (or pass kind)." + NothingSent;
}

void FileTicketOn(const StatePtr& s, const std::string& type, const std::string& id, const OWFileTicketRequest& req,
                  OWHandler<OWFileTicket> done) {
    if (!s->error.empty()) return Refuse(done, NotBuilt(*s));
    if (OWUnicode::StripWhite(req.name).empty())
        return Refuse(done, std::string("CreateFileTicket needs the file's name, with its extension.") + NothingSent);
    const std::string kind = req.kind ? *req.kind : OWMedia::FileKindOf(req.name);
    if (!req.kind && kind.empty()) return Refuse(done, KindWhy(req.name));
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/files";
    if (!why.empty()) return Refuse(done, why);
    OWJsonValue body = OWJsonValue::Object();
    body.Set("name", OWJsonValue::String(req.name));
    body.Set("kind", OWJsonValue::String(kind));
    body.Set("size", OWJsonValue::Number(req.size));
    if (req.label) body.Set("label", OWJsonValue::String(*req.label));
    How how;
    how.agent = true;
    how.named = true;
    how.body = BodyText(body, why);
    if (!why.empty()) return Refuse(done, why);
    SendRequest(s, "POST", path, {}, how, TypedAnswer<OWFileTicket>("POST " + path, std::move(done)));
}

}  // namespace

void OWClient::CreateMediaTicket(OWHandler<OWMediaTicket> done) { MediaTicketOn(state_, std::move(done)); }

void OWClient::UploadImage(const OWBytes& image, const OWUploadImageOptions& options, OWHandler<OWUploadedImage> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    StatePtr s = state_;
    auto bytes = std::make_shared<std::string>(image.begin(), image.end());
    const std::string key = options.key;
    auto send = [s, bytes, key, done](const OWMediaTicket& ticket) {
        if (static_cast<int64_t>(bytes->size()) > ticket.max_bytes) {
            OWReply<OWUploadedImage> r;
            r.error = TooLarge("Image", bytes->size(), ticket.max_bytes);
            return done(std::move(r));
        }
        HostSend(s, "image upload", ticket.upload_url, ticket.ticket, key, *bytes,
                 TypedAnswer<OWUploadedImage>("POST " + ticket.upload_url, done));
    };
    if (options.ticket) return send(*options.ticket);
    MediaTicketOn(s, [send, done](OWReply<OWMediaTicket> t) {
        if (!t.Ok()) return done(Carried<OWUploadedImage>(std::move(t)));
        send(t.value);
    });
}

void OWClient::CreateRemovalTicket(const std::string& key_or_url, OWHandler<OWRemovalTicket> done) {
    RemovalTicketOn(state_, key_or_url, std::move(done));
}

void OWClient::RemoveImage(const std::string& key_or_url, const std::optional<OWRemovalTicket>& ticket,
                           OWHandler<OWRemovedImage> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    StatePtr s = state_;
    auto send = [s, done](const OWRemovalTicket& t) {
        HostSend(s, "image removal", t.remove_url, t.ticket, "", std::nullopt,
                 TypedAnswer<OWRemovedImage>("POST " + t.remove_url, done));
    };
    if (ticket) return send(*ticket);
    RemovalTicketOn(s, key_or_url, [send, done](OWReply<OWRemovalTicket> t) {
        if (!t.Ok()) return done(Carried<OWRemovedImage>(std::move(t)));
        send(t.value);
    });
}

void OWClient::ListFiles(const std::string& type, const std::string& id, OWHandler<std::vector<OWFileRow>> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/files";
    if (!why.empty()) return Refuse(done, why);
    const std::string route = "GET " + path;
    SendRequest(state_, "GET", path, {}, How{}, [route, done](OWReply<OWJsonValue> raw) {
        done(Then<std::vector<OWFileRow>>(Object(std::move(raw), route),
                                          [](OWJsonValue& body, OWReply<std::vector<OWFileRow>>& r) {
                                              const OWJsonValue* data = body.Find("data");
                                              if (!data || !data->IsArray()) return;
                                              for (const OWJsonValue& row : data->Items())
                                                  if (std::optional<OWFileRow> f = OWFileRow::Of(row))
                                                      r.value.push_back(std::move(*f));
                                          }));
    });
}

void OWClient::WorldFiles(OWHandler<OWWorldFiles> done) {
    std::string path = "/world/files";
    SendRequest(state_, "GET", path, {}, How{}, TypedAnswer<OWWorldFiles>("GET " + path, std::move(done)));
}

void OWClient::CreateFileTicket(const std::string& type, const std::string& id, const OWFileTicketRequest& request,
                                OWHandler<OWFileTicket> done) {
    FileTicketOn(state_, type, id, request, std::move(done));
}

void OWClient::UploadFile(const std::string& type, const std::string& id, const OWBytes& file,
                          const OWUploadFileOptions& options, OWHandler<OWUploadedFile> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    StatePtr s = state_;
    auto bytes = std::make_shared<std::string>(file.begin(), file.end());
    const int64_t size = static_cast<int64_t>(bytes->size());
    auto progress = options.on_progress;
    auto send = [s, bytes, size, progress, done](const OWFileTicket& ticket) {
        if (size > ticket.max_bytes) {
            OWReply<OWUploadedFile> r;
            r.error = TooLarge("File", bytes->size(), ticket.max_bytes);
            return done(std::move(r));
        }
        auto stored = [size, progress, done](OWReply<OWUploadedFile> r) {
            if (r.Ok() && progress) progress(size, size);
            done(std::move(r));
        };
        HostSend(s, "file upload", ticket.upload_url, ticket.ticket, "", *bytes,
                 TypedAnswer<OWUploadedFile>("POST " + ticket.upload_url, stored));
    };
    if (options.ticket) return send(*options.ticket);
    if (OWUnicode::StripWhite(options.name).empty()) {
        return Refuse(done, std::string("UploadFile needs the file's name, with its extension (options.name), or a "
                                        "ticket from CreateFileTicket.") + NothingSent);
    }
    OWFileTicketRequest req;
    req.name = options.name;
    req.kind = options.kind;
    req.size = size;
    req.label = options.label;
    FileTicketOn(s, type, id, req, [send, done](OWReply<OWFileTicket> t) {
        if (!t.Ok()) return done(Carried<OWUploadedFile>(std::move(t)));
        send(t.value);
    });
}

// The file's id is `fileId` here, the TypeScript SDK's name for it, which a refusal names.
void OWClient::FileDownloadLink(const std::string& type, const std::string& id, const std::string& fileId,
                                OWHandler<OWFileDownload> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/files/" + Seg("fileId", fileId, why) + "/download";
    if (!why.empty()) return Refuse(done, why);
    SendRequest(state_, "GET", path, {}, How{}, TypedAnswer<OWFileDownload>("GET " + path, std::move(done)));
}

void OWClient::RemoveFile(const std::string& type, const std::string& id, const std::string& fileId,
                          OWHandler<OWJsonValue> done) {
    if (!state_->error.empty()) return Refuse(done, NotBuilt(*state_));
    std::string why;
    std::string path = "/" + Seg("type", type, why) + "/" + Seg("id", id, why) + "/files/" + Seg("fileId", fileId, why);
    if (!why.empty()) return Refuse(done, why);
    How how;
    how.allow_empty = true;
    SendRequest(state_, "DELETE", path, {}, how, [done](OWReply<OWJsonValue> r) {
        if (r.Ok()) r.value = OWJsonValue();
        done(std::move(r));
    });
}

}  // namespace OnlyWorlds
