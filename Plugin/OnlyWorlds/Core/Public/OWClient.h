#pragma once
// A thin client for the OnlyWorlds v2 API (onlyworlds.com): reads a world over the network as the core's JSON
// values, the element bodies every reader here takes (OWLens, OWCharter, OWMessage) and the plugin's structs are made
// from (OWFromJson), and writes its elements back. Deliberately thin: no cache, no sync state, no retry. What it holds
// is the wire's contract: which header carries which credential, where the PIN goes and where it never goes, what a key
// may send at all (refused here, nothing sent, rather than a 401 from the server), opaque cursors, the cursor walk driven by
// has_more, a write's body cleaned of what the server refuses (Sanitize), client-minted ids (OWId), and the server's error envelope
// as an OWApiError.
//
//   OWClientConfig config;
//   config.api_key = "ow_r_...";
//   config.transport = my_transport;                    // the plugin's, on Unreal's HTTP; a test's fake
//   OWClient client(config);                            // client.Error(): "" when built
//   client.ListAll("character", {}, [](OWReply<std::vector<OWJsonValue>> r) {
//       if (!r.Ok()) { Log(r.error->ToString()); return; }   // OnlyWorlds API 401 [invalid_credentials]: ...
//       for (const OWJsonValue& c : r.value) Show(c.Find("name"));
//   });
//
// Every call answers through its handler, called exactly once: before the call returns when nothing is sent (a
// refusal), else when the transport answers. A call's state lives as long as its request, so a client may be destroyed
// while a request is in flight: the handler is still called. An owner that goes first (an actor's EndPlay) calls Stop,
// then destroys the client and any cache a call of it was given (OWSync, OWFolderExport): once Stop returns, nothing
// touches either again. Not thread-safe: use a client from one thread, the one the transport answers on.
//
// The credential rules are the Unity SDK's OWClient (RequestWithResponseAsync), one rule with the TypeScript SDK's
// OwV2Client: a world key (ow_w_, ow_r_, a 10-digit legacy key, or a key of no known shape) is sent as API-Key, its PIN
// as API-Pin only on GET /me among the reads (the server verifies a PIN wherever it is sent, at a cost) and on every request
// of a legacy key; an account token (ow_a_) as a Bearer, never with the PIN, and only on the reads that name a world
// with world= (set `world`), the roster and the change feed; no key at all reads a public world the same way, and with
// no world is the bare client, which sends the health pulse alone. The health pulse carries no credential. The writes (Create, Upsert,
// Patch, Delete, EditLinks, Bulk) go with the PIN, X-OW-Client (the config's `client`) and, on a client the config
// declares an agent, X-OW-Agent; an account token and a keyless client write nothing (refused, nothing sent). Mirrors
// the TypeScript SDK's `OwV2Client`. The proposal calls (Propose ... ReviewNewElement) go with the PIN too, and Propose,
// AcceptProposal and ReviewNewElement with X-OW-Client and, on an agent client, X-OW-Agent, which the API document
// declares on those three; DeclineProposal and WithdrawProposal with neither.
//
//   OWClientConfig config;
//   config.api_key = "ow_w_...";
//   config.api_pin = "your-pin";
//   config.client = "my-game";
//   config.transport = my_transport;
//   OWClient writer(config);
//   writer.Create("character", ana, {}, [](OWReply<OWJsonValue> r) { /* r.value: Ana as the server wrote her */ });
//   OWWriteOptions when;
//   when.if_match = seq;                                  // the change_seq as read
//   writer.Patch("character", id, level4, when, [](OWReply<OWJsonValue> r) {
//       if (r.error && r.error->IsPreconditionFailed()) Show(*r.error->Current());   // someone wrote first
//   });

#include "OWApi.h"
#include "OWApiError.h"
#include "OWJson.h"
#include "OWMedia.h"
#include "OWProposal.h"
#include "OWTransport.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OnlyWorlds {

// AcceptJoin's answer, in OWJoin.h (include it to call AcceptJoin).
struct OWJoinedMembership;

// What kind of credential a key is, by its prefix: None for no key; Unknown for a key of no known shape, sent as a
// world key is.
enum class OWKeyKind : uint8_t { None, Unknown, Write, Read, Account, Legacy };

// What a call answers: `value` when it succeeded, else `error` says why. `response` is the transport's answer when one
// came (an error's status and headers beside it), absent when nothing was sent.
template <typename T>
struct OWReply {
    T value{};
    std::optional<OWApiError> error;
    std::optional<OWResponse> response;

    bool Ok() const { return !error.has_value(); }
};

template <typename T>
using OWHandler = std::function<void(OWReply<T>)>;

// How a client is built. Mirrors the TypeScript SDK's `OwV2ClientConfig`.
struct OWClientConfig {
    // The key: an ow_w_ (write) or ow_r_ (read) world key, an ow_a_ account token (a Bearer, with `world` for that
    // world's reads), or a 10-digit legacy key. Empty with `world`: a keyless reader of a public world. Empty without:
    // the bare client, which sends Health and refuses every other call.
    std::string api_key;
    // The PIN (or an agent seat's ow_s_ secret): sent only where the server checks it, GET /me among the reads, and on every
    // request of a legacy key. An account token never sends it. Empty for none.
    std::string api_pin;
    // A world's id, for an account token or no key: List, ListAll, Get, GetWorld, Draught and Backlinks then read that world, sending
    // world=<id>, and an account token's Members, Changes and ChangesHead its roster and its feed. Given with a world
    // key, or empty or white space, it is refused when the client is built. Absent by default.
    std::optional<std::string> world;
    // The server's API root; trailing slashes are trimmed.
    std::string base_url = "https://www.onlyworlds.com/api/v2";
    // Elements a page (the server clamps a list at 1000 silently; the change feed takes at most 1000). 0 or less: 100.
    int64_t page_size = 100;
    // What the requests go through. Required: the core has no HTTP of its own.
    std::shared_ptr<OWTransport> transport;
    // Declare this client an AI agent: every element write, the file ticket, and a propose, an accept or a review carry
    // X-OW-Agent, the operations the API document declares it on, and the server records them as agent-made (it
    // stores that the header was there, never its value). It describes the caller, so only the caller sets it: off in
    // a tool people use. An agent seat's key is recorded as an agent without it. Off by default.
    bool agent = false;
    // This client's own name, sent as X-OW-Client on every element write and on the image and file tickets, and on no
    // read: the server stores it on the element (changed_client) and on a feed's delete row (deleted_client), so a
    // reader can tell which tool made a change, and names it in its record of a ticket refused at the world's daily
    // count. Absent: OWClient::DefaultClientName. The server's rule, exact: lower case letters, digits and hyphens, 1
    // to 32 characters ([a-z0-9-]{1,32}), no version ("atlas", not "atlas-1.76"); anything else, "" included, is
    // refused when the client is built, nothing trimmed.
    std::optional<std::string> client;
};

// A create's options. Mirrors the TypeScript SDK's `create` options.
struct OWCreateOptions {
    // Sent as Idempotency-Key when not empty; an element without an id then gets the id derived from it
    // (OWId::Keyed, index 0), so a retry with the same key sends the same body and the server replays its first answer.
    std::string idempotency_key;
};

// A conditional write's options (Patch, Delete, EditLinks). Mirrors the TypeScript SDK's `patch` options.
struct OWWriteOptions {
    // The element's change_seq as read, sent as If-Match (quoted): the write lands only if nobody changed the element
    // since, else a 412 (OWApiError::IsPreconditionFailed). A whole number: a negative one is refused before sending.
    // Absent: an unconditional write.
    std::optional<int64_t> if_match;
};

// One link array's change: the ids to add and to remove, each sent only when given (an empty list is sent as one).
// Mirrors the TypeScript SDK's `OwLinkEdit`.
struct OWLinkEdit {
    std::optional<std::vector<std::string>> add;
    std::optional<std::vector<std::string>> remove;
};

// One element of a bulk write: its type's slug and the element (a JSON object; null is an empty one). Mirrors the
// TypeScript SDK's `OwBulkItem`.
struct OWBulkItem {
    std::string type;
    OWJsonValue element;
};

// A bulk write's options. Mirrors the TypeScript SDK's `bulk` options.
struct OWBulkOptions {
    // All or nothing: false by default, as the server's.
    bool atomic = false;
    // Sent as Idempotency-Key when not empty; an element without an id then gets the id derived from the key and its
    // position (OWId::Keyed), so a retry sends the same body and the server replays (OWBulkResult::was_replay).
    std::string idempotency_key;
    // True (sent as create_only): every item with an id is created as Create creates it, never replaced. An id the world
    // already holds answers that item's slot 409 id_conflict (its error's IsIdConflict), and the element stays as it
    // was; the rest of the batch goes on. False (the default) sends no create_only, the body earlier versions sent: an
    // item with an id held replaces it whole. A bool, so a value that is not true or false cannot be given.
    bool create_only = false;
};

// One item's outcome in an OWBulkResult. Mirrors the TypeScript SDK's `OwBulkItemResult`.
struct OW_API OWBulkSlot {
    int status = 0;  // the item's own HTTP status: 201 created, 200 updated, 202 a proposal, else its failure
    // The element's id as served; nullopt when the slot answers none (a failure before the item was identified), as
    // the API document types it (a string or null).
    std::optional<std::string> id;
    // On a success: the server's timestamps, from which a sync baseline is set.
    std::optional<std::string> created_at;
    std::optional<std::string> updated_at;
    // On a failure: the slot's error, kind Api, its status the slot's.
    std::optional<OWApiError> error;
    // On a 202: the proposal row the item became (the element did not change), as served.
    std::optional<OWJsonValue> proposal;

    // Any 2xx. After an atomic request whose `errors` is true nothing was written, yet the items that would have
    // succeeded still say 201 with the ids they would have had: there this means "would have succeeded". Mirrors the
    // Unity SDK's `OWBulkSlot.Succeeded` (the TypeScript SDK reads the status).
    bool Succeeded() const { return status >= 200 && status < 300; }
    // The item became a proposal (202): it counts as Succeeded, but nothing was written until a keeper accepts it.
    // Mirrors the Unity SDK's `OWBulkSlot.IsProposed`.
    bool IsProposed() const { return status == 202; }

    // The keys this reads from a slot of the server's answer (held to the API document by the wire tests).
    static const std::vector<std::string>& Keys();
};

// What Bulk answers. The server answers 200 even when slots failed: each slot's status is where the truth lives, so check
// Failed (or AllSucceeded) before trusting the write. Slots come back in the order of the items sent. Mirrors the
// TypeScript SDK's `OwBulkResponse`.
struct OW_API OWBulkResult {
    bool errors = false;  // the server's own flag: some slot failed
    std::vector<OWBulkSlot> items;
    // The server replayed the first answer for this Idempotency-Key and wrote nothing (its Idempotent-Replay header, by any
    // case). Never on the wire's body.
    bool was_replay = false;

    // The indices of the slots that did not succeed, in order. Mirrors the Unity SDK's `OWBulkResult.Failed`.
    std::vector<size_t> Failed() const;
    // The 2xx slots. Mirrors the Unity SDK's `OWBulkResult.SucceededCount`.
    size_t SucceededCount() const;
    // True when no slot failed and the server said none did. The Unity SDK's `ThrowIfAnyFailed` test, without the throw.
    bool AllSucceeded() const;

    static const std::vector<std::string>& Keys();
};

// One page's options, each sent only when given, in this order: limit, cursor, expand, fields, ids, created_by, name,
// name__icontains, supertype, subtype, the filter by field name, as last. A list is joined by commas. Mirrors the
// TypeScript SDK's `ListParams`.
struct OWListOptions {
    std::optional<int64_t> limit;     // the page size by default; sent as given
    std::string cursor;               // a page's next_cursor, passed back as is
    std::vector<std::string> expand;  // link fields to expand one level into stubs
    std::vector<std::string> fields;  // a sparse body
    std::vector<std::string> ids;     // only these (1 to 200), in the list's own order
    std::string created_by;           // a membership id, or "owner"
    std::string name;                 // exact match on name
    std::string name_contains;        // a case-insensitive substring of name, sent as name__icontains
    std::string supertype;
    std::string subtype;
    // Single-link filters by field name ({"parent_location": id}); an empty value lists the rows with none. Sent in
    // field order (byte order). Refused before sending: `world` (the config names it), a key that is no field name, and
    // a key an option above sends in the same request (limit always).
    std::map<std::string, std::string> filter;
    // View as, sent as `as`: the owner's key reads as another reader would (a membership id, a Character id for a
    // guest of it, "public"). A member key gets 403 view_as_owner_only.
    std::string view_as;
};

// A get's options, sent in this order when given. Mirrors the TypeScript SDK's `get` options.
struct OWGetOptions {
    std::vector<std::string> expand;
    std::vector<std::string> fields;
    std::string view_as;
};

// The backlinks' options, each sent only when given, in this order: source_type, field, fields (joined by commas),
// limit, cursor, as. Mirrors the TypeScript SDK's `OwBacklinksQuery` (4.235.0).
struct OWBacklinksOptions {
    // Only the elements of this type; a type that holds no link to the element's type is a 422 (param source_type).
    std::string source_type;
    // With source_type only: one of that type's link fields (a Pin's `element` included).
    std::string field;
    // With source_type only: keys of that type's body to add to each row (into OWBacklinkRow::extra).
    std::vector<std::string> fields;
    std::optional<int64_t> limit;  // the page size by default; the server clamps it to 1 to 1000
    std::string cursor;            // the previous page's next_cursor, passed back as is
    std::string view_as;           // view as, sent as `as`, as OWListOptions::view_as
};

// The draught's policy (OWClient::Draught), each key sent only when given, in the TypeScript SDK's order: components,
// mode, as_of, undated, since, budget, depth, compact, lens. Mirrors the TypeScript SDK's `OwDraughtPolicy` and the Unity
// SDK's OWDraughtPolicy.
struct OWDraughtPolicy {
    // The sections to serve, joined by commas: self, role, work, style, events, knowledge, names, sheet, recent, messages,
    // room, proposed, roster. Empty: every one but messages, room and proposed, which are served only when named. Each is
    // one section's name: an empty one, or one holding a comma, is refused before sending.
    std::vector<std::string> components;
    // voice (her slice as she would read it, the server's default) or act (through this reader's own view).
    std::string mode;
    // A horizon in the world's time unit: a filter on the elements' own dates, not time travel.
    std::optional<int64_t> as_of;
    // include or exclude the undated Events.
    std::string undated;
    // For recent: a change feed cursor or an ISO 8601 time.
    std::string since;
    // Items per section, 1 to 1000 (the server's default 50).
    std::optional<int64_t> budget;
    // The sheet's reach, 1 or 0.
    std::optional<int64_t> depth;
    // True leaves out every empty section and an empty cut (the frame and every null kept) and each element body's empty
    // fields (id, type and name always stay). Sent as true or false, false when left false, so the packet keeps its full
    // shape whatever the server's own default (false until 2027-05-02, when it becomes true).
    bool compact = false;
    // A lens id: the packet adds lenses, one frame with that lens read for this reader's own view (beside depth or budget
    // the server answers 422).
    std::string lens;
};

// One element that links to the element asked about: a short head, never a whole body. Mirrors the TypeScript SDK's
// `OwBacklinkRow` (4.235.0).
struct OW_API OWBacklinkRow {
    std::string id;
    std::string type;  // the linking element's type slug
    std::string name;
    std::string supertype;
    std::string subtype;
    // The fields of this element, as this reader is served it, that carry the id: a link field's name, or `element`
    // for a Pin's.
    std::vector<std::string> via;
    std::optional<bool> known_of;  // true for a known-of stub; absent where the row does not say
    std::optional<bool> hidden;    // true when it carries the hidden mark; absent where the row does not say
    // Every other key of the row, as served, an object: the marks that say what it is (x_review_proposed, x_record,
    // x_room_of, x_charter_of) where it has them, and with OWBacklinksOptions::fields those keys of its body.
    OWJsonValue extra = OWJsonValue::Object();

    // The keys this reads from a row of the server's answer (held to the API document both ways by the wire tests).
    static const std::vector<std::string>& Keys();
};

// How many elements of one type link here, and how many through each of its link fields.
struct OW_API OWBacklinkCount {
    int64_t elements = 0;  // an element linking through two fields counts once here and once under each field
    std::map<std::string, int64_t> fields;  // by link field name (a Pin's `element` included)

    static const std::vector<std::string>& Keys();
};

// One page of what links to an element (OWClient::Backlinks): the elements this reader can read, of every type, that
// name it in a link field or as a Pin's `element`. Types come in the registry's order, each type's elements by
// change_seq, then id. Mirrors the TypeScript SDK's `OwBacklinks` (4.235.0).
struct OW_API OWBacklinks {
    std::vector<OWBacklinkRow> data;
    bool has_more = false;
    // Pass it back as OWBacklinksOptions::cursor, with the same source_type and field, for the next page; "" on the last.
    std::string next_cursor;
    // First page only, else absent: every type that can link here (or the one source_type names), zeros included.
    std::optional<std::map<std::string, OWBacklinkCount>> counts;
    std::optional<int64_t> total;  // first page only, else absent: how many elements link here, all pages

    static const std::vector<std::string>& Keys();
};

// A change feed page's options. Mirrors the TypeScript SDK's `changes` options.
struct OWChangesOptions {
    // The previous page's cursor, passed back as is; "" starts from the beginning. Persist the cursor, not a number:
    // a guest key's feed answers a bare change_seq with 409 resync_required. OWKept::Place ("kept") reads from the place
    // the server keeps for this key, for a session that keeps nothing itself: each such page carries kept, and
    // OWClient::KeepMyPlace moves the place once a walk is taken in (the server's of 2026-12-12).
    std::string since;
    // Only the changes made at or after this time, an ISO 8601 date and time sent as given ("2026-10-22T00:00:00Z"):
    // a filter, not a position, so walk the window by passing each page's cursor back with the same `after`.
    std::string after;
};

// One cursor page of a type: {data, has_more, next_cursor}. A page shorter than asked is no end: the server clamps the limit
// at 1000 silently, so walk by has_more (as ListAll does).
struct OW_API OWPage {
    std::vector<OWJsonValue> data;  // the rows, each the element's body as served
    bool has_more = false;
    std::string next_cursor;        // opaque; "" when there is none

    // The keys this reads from the server's answer (held to the API document by the wire tests).
    static const std::vector<std::string>& Keys();
};

// One row of the change feed: an upsert carries the element whole, a delete its type and id. A text the server serves as
// null, or leaves out, is absent.
struct OW_API OWChange {
    std::string op;    // upsert or delete
    std::string type;
    std::string id;
    int64_t change_seq = 0;                    // the change's place in the world's feed
    std::optional<std::string> updated_at;     // on an upsert: when the element changed
    // On a hide's or an unhide's upsert row only: when, by whom (a membership id; absent for the owner), by which door.
    std::optional<std::string> changed_at;
    std::optional<std::string> changed_by;
    std::optional<std::string> changed_via;
    std::optional<OWJsonValue> element;        // on an upsert: the element as GET /{type}/{id} serves it
    // On a delete: when, by which membership (absent for the owner), through which door, the deleting client's name.
    std::optional<std::string> deleted_at;
    std::optional<std::string> deleted_by;
    std::optional<std::string> deleted_via;
    std::optional<std::string> deleted_client;
    std::optional<std::string> reason;         // on a delete: why (hidden for an element that left this key's view)

    static const std::vector<std::string>& Keys();
};

// Where a walk from the kept place started (OWChangesPage::kept). The server keeps a key's place in the change feed for
// a session that keeps nothing itself: Changes with since OWKept::Place reads from it, each page's cursor goes back as
// the next since as usual, and once a walk is taken in, OWClient::KeepMyPlace moves the place to its last page's
// cursor. A reader that keeps its own copy of a world keeps a plain cursor of its own instead. Mirrors the TypeScript
// SDK's OwKept (4.251.0).
struct OW_API OWKept {
    // The since that reads from the kept place: "kept", sent as since=kept.
    static const char* const Place;

    // "kept": after the kept place. "walk": where the token sent as since left off, or where its walk started if the
    // view changed since. "newest": from the world's newest change, with why saying why.
    std::string from;
    // Said on each page that started at the newest change or found the view changed, absent (null) on the others:
    // "nothing_kept" (the key kept no place), "past_head" (the place or the token was beyond the newest change), "role"
    // or "view" (the key's role or view changed since the place was kept or the token was made: rows may have come into
    // the view that these pages do not show, and what left it has no row, so beside these pages read the world as it
    // stands).
    std::optional<std::string> why;
    // True when the page's cursor is a token, false on a read with after, whose cursor is ordinary and cannot move the
    // place.
    bool token = false;

    static const std::vector<std::string>& Keys();
};

// POST /me/kept's answer (OWClient::KeepMyPlace). moved false is an answer, not an error: why says which fact held.
// Mirrors the TypeScript SDK's OwKeptMove (4.251.0).
struct OW_API OWKeptMove {
    bool moved = false;  // whether the kept place moved to the cursor sent
    // Absent (null) when the place moved; else "nothing_past_kept", "overtaken" (since the walk began the place moved past
    // where it reached), "walk_not_from_kept", "view_moved" (walk again), "key_revoked" or "past_head" (walk again).
    std::optional<std::string> why;
    // The kept place now, as an ordinary cursor; absent (null) when none is kept or the view changed since it was.
    std::optional<std::string> kept_cursor;

    static const std::vector<std::string>& Keys();
};

// A page of the change feed, or its tip (ChangesHead). World-settings edits are not in the feed: poll GetWorld's
// updated_at for them.
struct OW_API OWChangesPage {
    // Where the next page starts: pass it back as `since`. Opaque: never parse or build one. The server sends a bare number
    // on a tip read; it is its text here ("17").
    std::string cursor;
    std::vector<OWChange> changes;
    bool has_more = false;
    int64_t head = 0;                        // the world's current change_seq; a position past it means a rewind
    std::optional<int64_t> epoch;            // a guest's or a contributor's view epoch; absent for other keys
    std::optional<std::string> epoch_reason; // why the epoch last moved (role or view), or absent
    // Only on a walk (a read from OWKept::Place, or from a token one of its pages gave): where this page started.
    // Absent on any other read. The server's of 2026-12-12.
    std::optional<OWKept> kept;
    // On a tip read: the server answered 304 to the tag this client held, so head, cursor and epoch are the last 200's. False
    // on every 200. Never on the wire.
    bool unchanged = false;

    static const std::vector<std::string>& Keys();
};

// One key of a world, as GET /account/worlds lists it: never the key itself.
struct OWAccountWorldKey {
    std::string name;
    std::string last4;  // its last four characters, to tell keys apart
    std::string scope;  // READ or WRITE
    bool revoked = false;
    // True for a key that is not kept and whose sign-in token has reached its end (it answers 401 key_revoked); revoked
    // keeps its own meaning. Mirrors the Unity SDK's OWAccountWorldKey.Ended.
    bool ended = false;
};

// One world of the account (OWClient::ListAccountWorlds): one it owns, or one it is a member of. Mirrors the Unity SDK's
// OWAccountWorld.
struct OWAccountWorld {
    std::string id;
    std::string name;
    std::string role;  // "owner", or "collaborator" on a world shared with the account
    bool public_read = false;
    std::optional<std::string> member_role;  // on a shared world: co_builder, contributor or guest
    // The keys the account may see on it, last four characters only. Absent, as the server leaves it out, for a token that
    // reads worlds only (a game's sign-in): absent never means the world has none.
    std::optional<std::vector<OWAccountWorldKey>> keys;
};

// A new world on the account's options (OWClient::CreateAccountWorld), each sent only when given, in the server's
// spelling. Mirrors the TypeScript SDK's `OwCreateAccountWorldInput` and the Unity SDK's OWAccountWorldCreate.
struct OWCreateAccountWorldOptions {
    // The account PIN, 4 digits. An account with no PIN yet must send one (1000 to 9999): it becomes the account PIN and
    // the write wall on every world of the account; left out, a 422 whose param is pin, and nothing made. An account with
    // a PIN may send it to have it checked first (a wrong one is a 401 whose param is pin, nothing made, counted toward
    // the PIN's lockout), or leave it out. So a game that holds the player's PIN can always send it.
    std::optional<std::string> pin;
    // The world's write key's name, as the key list on onlyworlds.com shows it: 1 to 80 characters once the server trims
    // it, sent as given (a blank or longer one is the server's 422, naming key_name). Absent: no name.
    std::optional<std::string> key_name;
    // The folder format's provenance lines (section 4.2: source {server, world, at}, producer {tool, version, input}), from
    // a tool that makes the world from a folder: each a JSON object, or null, sent as given; the server keeps them on
    // the world and GetWorld serves them back under origin. Anything else is refused, nothing sent.
    std::optional<OWJsonValue> source;
    std::optional<OWJsonValue> producer;
};

// OWClient::CreateAccountWorld's 201: the world's row as ListAccountWorlds lists it (role "owner", public_read false,
// its one write key by name and last four in `keys`), and the full ow_w_ write key once, in `key`: keep it, it is never
// shown again. Mirrors the Unity SDK's OWAccountWorldCreated.
struct OWAccountWorldCreated : OWAccountWorld {
    std::string key;
};

// How an account token sends a route the server declares it on beside the world key (a raw request's,
// OWRequestOptions::account_token). Mirrors the Unity SDK's OWAccountTokenRoute and the TypeScript SDK's `accountToken`.
enum class OWAccountTokenRoute : uint8_t {
    None,   // not such a route: an account token sends only the /account routes and, with a world set, the world reads
    Path,   // the path names the world: the token is sent, nothing is added
    World,  // the world is named with world=<id>, from OWClientConfig::world, which must be set
};

// What OWClient::Request sends beside its method and path, and which of the client's rules the route asks for. Every
// member left at its default sends nothing. Mirrors the TypeScript SDK's `request` options and the Unity SDK's
// OWRequestOptions.
struct OWRequestOptions {
    // The query, without its '?', sent as given: escape its values yourself. Empty: none.
    std::string query;
    // The JSON body, sent as given, compact, with Content-Type: application/json: nothing is cleaned, so no read-only key
    // is left out and a null stays null. Absent: no body. Never on a GET.
    std::optional<OWJsonValue> body;
    // Sent as Idempotency-Key when not empty.
    std::string idempotency_key;
    // A change_seq sent as If-Match, quoted; a whole number, a negative one refused before sending.
    std::optional<int64_t> if_match;
    // A tag sent as If-None-Match exactly as given; a 304 then answers null, with the status and the headers on the
    // reply's response. Empty: none (a 304 is then an error with status 304).
    std::string if_none_match;
    // A write the API document lists X-OW-Agent on (the element writes, the links route, bulk, the file ticket, hide,
    // unhide, propose, accept, review): an agent client (OWClientConfig::agent) sends it.
    bool write = false;
    // One of the writes the server reads X-OW-Client on (create, put, patch, delete, links, bulk, propose, accept,
    // review, the image and file tickets): the client's name (OWClient::ClientName) goes.
    bool element_write = false;
    // A write the server may answer 202 with {proposal} (put, patch, links): a 202 is then an error with IsProposed and
    // its `proposal`, never a body that is not the element.
    bool proposable = false;
    // A GET the server serves an account token, or no key, with world=<id> (an element list and get, the world GET): on a
    // client with a world set, world=<id> goes after the query.
    bool world_read = false;
    // A route the server declares the account token on beside the world key (the lens routes, the roster): how an
    // account token sends it. None on any other route; a world key sends as without it, and a keyless client is refused.
    OWAccountTokenRoute account_token = OWAccountTokenRoute::None;
    // False for a route the server serves with no credential (the health pulse): no key, PIN or Bearer, no world=, and
    // no client refused for the key it holds.
    bool auth = true;
};

class OW_API OWClient {
public:
    // Production's API root, the config's default.
    static const char* const DefaultBaseUrl;  // "https://www.onlyworlds.com/api/v2"
    // The server's cap on one page of the change feed; past it the server answers 422, where the element lists clamp.
    static constexpr int64_t MaxChangesLimit = 1000;

    explicit OWClient(OWClientConfig config);
    OWClient(const OWClient&) = delete;
    OWClient& operator=(const OWClient&) = delete;
    OWClient(OWClient&&) noexcept;
    OWClient& operator=(OWClient&&) noexcept;
    ~OWClient();

    // Why the client was not built ("" when it was): a config it refuses. Every call then answers that refusal, kind
    // Refused, and sends nothing.
    const std::string& Error() const;
    const std::string& BaseUrl() const;
    int64_t PageSize() const;
    OWKeyKind KeyKind() const;
    // The world an account token or a keyless client reads, or absent.
    const std::optional<std::string>& World() const;

    // Ends every call of this client in flight, its multi-step calls too (ListAll's pages, an upload's ticket and its
    // bytes, an OWSync walk, an OWFolderExport), and answers each of them once, before Stop returns, kind Stopped. Each
    // then ends as it ends on any failure: a sync puts its cache back as it was and is no longer Syncing, an export
    // writes nothing, an upload never sends its bytes. Once Stop returns, nothing touches this client or any cache a
    // call of it was given again, and no handler of those calls runs again: a late answer from the transport is dropped.
    // So an owner going away (an actor's EndPlay) calls Stop and may then destroy the client and the cache. A request
    // already sent is not called back: the transport keeps it until it answers or times out, and a write in it may still
    // land. Nothing is undone. A call made after Stop returns is sent as usual. A call started from inside a handler that
    // runs for a stopped call (its Stopped answer, or the handler Stop was called from) is not sent: it answers Stopped
    // at once. A Stop with nothing in flight does nothing. The Unity SDK ends one call with its CancellationToken
    // instead; this ends them all.
    void Stop();

    // A key's kind by its prefix: ow_w_ Write, ow_r_ Read, ow_a_ Account, ten ASCII digits Legacy, "" None, anything
    // else Unknown. Mirrors the TypeScript SDK's `detectKeyKind`.
    static OWKeyKind KindOf(std::string_view key);

    // GET /health/: is the server up. The server's liveness answer, the body as served ({"status": "ok", ...}). Sent with no
    // credential at all on every client, and no world=. Mirrors the TypeScript SDK's `health`.
    void Health(OWHandler<OWJsonValue> done);
    // GET /world/: the world's settings, the body as served (its name, its time fields, counts as this reader may read
    // them). On a client with a world set it reads that world (world=<id>). World-settings edits are not in the change
    // feed: compare updated_at. Mirrors the TypeScript SDK's `getWorld`.
    void GetWorld(OWHandler<OWJsonValue> done);
    // PATCH /world/: change the world's own settings, only the keys sent, answering the world as the server holds it
    // after (the body as served). A simulation moves the world's now (time_range_current, in time_basic_unit) or keeps
    // its own settings on the world as extension keys (x_*, atlas_*, shadow_*: kept as given at the top level of the
    // world's body, at most 64 KB in all; null removes one). The world's origin is written as the plain keys source and
    // producer (each an object, or null to clear it; the folder format's provenance lines) and served back under origin.
    //
    // `partial` is a JSON object, never changed here, and a GetWorld body can be sent back whole: the server-managed keys
    // (ReadOnlyFields) and the world's own read-only ones (WorldReadOnlyFields) are left out, and everything else is
    // sent as given, null included. Sent with the key and its PIN, as every write is, and without X-OW-Agent or
    // X-OW-Client, which the server reads on element writes only. A world-settings edit is not in the change feed:
    // compare GetWorld's updated_at.
    //
    // Who may change what is the server's rule, and the client sends what it is given: the owner's key any key PATCH
    // takes; a co-builder's every one of them but owner_character, plus source, producer and extension keys; any other
    // member's key nothing. A key sent beyond that is a 403 (OWApiError::IsOwnerOnly); a key PATCH does not take, or a
    // bad value, a 422 naming it in param. Refused, nothing sent: a body that is not a JSON object, an account token and
    // a keyless client (a world key's call), a body JSON cannot carry (a NaN, an infinity, nested past 256). Mirrors the
    // TypeScript SDK's `patchWorld` and the Unity SDK's PatchWorldAsync.
    //
    //   OWJsonValue now = OWJsonValue::Object();
    //   now.Set("time_range_current", OWJsonValue::Number(int64_t(1204)));
    //   client.PatchWorld(now, [](OWReply<OWJsonValue> r) {
    //       if (r.Ok()) Show(r.value.Find("time_range_current"));   // the world's now, as kept
    //   });
    void PatchWorld(const OWJsonValue& partial, OWHandler<OWJsonValue> done);
    // GET /me/: who this world key is, the body as served: {world, scope, kind, role, membership, character, lenses,
    // name?, kept_cursor, front_door, reading_aids}; OWCharter::Served(reply.value) reads its reading aids (the Charter,
    // the Guide, the Domains, the strand). kept_cursor is this key's kept place as an ordinary cursor (KeepMyPlace), null
    // when it keeps none or its view changed since the place was kept (a classic ten-digit key keeps none; the server's
    // of 2026-12-12). The one read sent with the PIN, so a wrong PIN shows on this call first, which makes it
    // the connection test for a key that can write; beside a key that cannot (a read key, a player's), onlyworlds.com
    // never reads a PIN. A world key's call: an account token and a keyless client are refused, nothing sent. Mirrors
    // the TypeScript SDK's `me`.
    void Me(OWHandler<OWJsonValue> done);
    // GET /members/: the world's roster, the rows of the server's {data} (no paging) as a JSON array, each row as served: id
    // (the membership id created_by holds, null for the owner), kind, role, character, status (removed rows stay),
    // lenses, lenses_from, and name where this key is served it, and on an AI's seat key_issued_at (since the server's of
    // 2026-12-10: when the seat's newest key was issued, ISO 8601, UTC, spelled here with +00:00, or null when not
    // known; a new key replaces the seat's old key and secret), key_issued_by (who asked for that key, as it was then:
    // `owner`, the world's owner, also when the owner answers for the seat; `join`, a join code redeemed; or the asking
    // member's id; null when not known: a key from before 2026-12-10, until the next, or a removed seat) and
    // keys_issued (how many keys the seat has been issued, its first included; for keys issued before this was recorded,
    // the keys it still held then; 0 for a removed seat); an answer without rows is an empty array. The list
    // OWMessage takes as `members`. A world key reads its own world's; an account token the one `world` names (refused
    // without it); a keyless client is refused: the roster has no public reader. A game's signed-in token (OWSignIn.h)
    // reads worlds only, and the server refuses it here. Mirrors the TypeScript SDK's `members`.
    void Members(OWHandler<OWJsonValue> done);

    // GET /{type}/: one cursor page of a type (OWListOptions says what is sent). On a client with a world set it reads
    // that world, world=<id> after the page's own parameters. Mirrors the TypeScript SDK's `list`.
    void List(const std::string& type, const OWListOptions& options, OWHandler<OWPage> done);
    // Every element of a type, every page, as one list: List page by page, each with the same options and the last
    // page's cursor, until a page says has_more false (never by its size: a short page is no end). Starts at
    // options.cursor when given, else the first page. Stops, answering no half list: at a page's error; at has_more true
    // with no cursor (an end, rather than a loop); at a page that hands back the cursor it was sent (an error of kind
    // Transport, rather than reading it forever). `on_page`, when set, is called after each page with the page's number
    // and the count so far. Mirrors the TypeScript SDK's `listAll`.
    void ListAll(const std::string& type, const OWListOptions& options, OWHandler<std::vector<OWJsonValue>> done,
                 std::function<void(int, size_t)> on_page = {});
    // GET /{type}/{id}/: one element's body as served (OWGetOptions says what is sent). On a client with a world set it
    // reads that world. Mirrors the TypeScript SDK's `get`.
    void Get(const std::string& type, const std::string& id, const OWGetOptions& options, OWHandler<OWJsonValue> done);
    // GET /{type}/{id}/backlinks: one page of what links to an element (OWBacklinksOptions says what is sent): the
    // elements this reader can read, of every type, that name it in a link field or as a Pin's `element`, each a short
    // row with `via`, the fields that carry the id; the first page adds counts and total. The type and the id are each
    // one path segment, else refused, nothing sent. On a client with a world set it reads that world, world=<id> after
    // the options, as List does. An id kept in an extension key or in text is not found. Mirrors the TypeScript SDK's
    // `backlinks` (4.235.0).
    void Backlinks(const std::string& type, const std::string& id, const OWBacklinksOptions& options,
                   OWHandler<OWBacklinks> done);

    // GET /character/{id}/context, the draught: what one Character knows, as the recorded world holds it, in one read,
    // for an NPC that speaks only from that. The packet as served, a JSON object: her element, what she holds and sits in,
    // her open work, how she works, the Events she was in, the Narratives she knows, everything else that names her, her
    // sheet, what changed around her (since) and who plays whom, with the world's name and calendar beside; each row
    // carries the element as this reader is served it in a list, beside via, her_links and grade. Nothing is inferred. A
    // cut that is not empty means the serving is partial. OWDraughtPolicy says what is sent; with no key but compact, a
    // read of this reader's own Character adds one frame per lens it starts with. A read: a world key goes without its
    // PIN (a legacy key's goes with it). The owner's keys, co-builders and contributors read any Character they can see;
    // a player seat or a guest its own Character only (another id is a 404). On a client with a world set, an account
    // token reads the draught as the account's own access there, and no key reads it as the public reads the world
    // (world=<id> after the policy). Refused, nothing sent: an id that is not one path segment, a component that is empty
    // or holds a comma. Served Cache-Control: private, no-store. Mirrors the TypeScript SDK's `draught` and the Unity
    // SDK's DraughtAsync.
    //
    //   OWDraughtPolicy policy;
    //   policy.components = {"self", "knowledge", "events"};
    //   policy.compact = true;
    //   client.Draught(npc_id, policy, [](OWReply<OWJsonValue> r) {
    //       if (const OWJsonValue* known = r.Ok() ? r.value.Find("knowledge") : nullptr)
    //           for (const OWJsonValue& row : known->Items()) Say(row.Find("element")->Find("name")->Text());
    //   });
    void Draught(const std::string& character_id, const OWDraughtPolicy& policy, OWHandler<OWJsonValue> done);

    // GET /changes/: one page of the world's change feed: since, limit (the page size, at most 1000), after. A 409
    // resync_required (IsResyncRequired) drops the tip read's tag, so the next ChangesHead is a full one. A world key
    // reads its own world's feed; an account token the feed of the one `world` names (world=<id>, the server's of
    // 2026-12-01), as the person's own access there: a guest's or a contributor's slice as for their key, a world they
    // cannot read a 404; refused without a world; a keyless client is refused. Keep a cursor and a tag per world and
    // per signed-in person, never shared. since OWKept::Place reads from the place the server keeps for this key (each
    // such page carries kept; KeepMyPlace moves the place). Mirrors the TypeScript SDK's `changes` (4.229.0, the kept
    // place 4.251.0).
    void Changes(const OWChangesOptions& options, OWHandler<OWChangesPage> done);
    // GET /changes/?head=true: where the feed is now, with no page: head (the world's change_seq), cursor (a position to
    // pass as `since` that re-sends nothing at the head), epoch (a guest's or a contributor's view epoch). Conditional:
    // the client keeps the last 200's ETag and sends it as If-None-Match, exactly as received; when nothing moved the server
    // answers 304 (refunded against the request budget) and this answers the last 200's head, cursor and epoch with
    // unchanged true. Compare head and epoch with what you applied, never with the last poll's; the interval is yours,
    // the client never polls on its own. The tag is per client; a 409 resync_required from this or Changes drops it. A
    // 304 while nothing is held is an error of kind Api with status 304: the client never makes up a head. On an
    // account token it names its world as Changes does. Mirrors the TypeScript SDK's `changesHead`.
    void ChangesHead(OWHandler<OWChangesPage> done);
    // POST /me/kept: move this key's kept place to the cursor of a walk's last page, once its changes are taken in: the
    // next walk from OWKept::Place starts after it. The cursor as it was served (OWChangesPage::cursor). Answers whether
    // the place moved and where it stands (OWKeptMove); moved false is an answer with its why, never an error. A read key
    // is enough; a write key sends its PIN, as on every write. Sent without X-OW-Agent or X-OW-Client, which the API
    // document declares on neither. Refused, nothing sent: an empty cursor, an account token (it keeps no place) and a
    // keyless client. The server answers 422 (invalid_request) for a cursor it cannot read or one made for another key or
    // world, a classic ten-digit key, or the practice world's key: those keep no place. A reader that keeps its own copy
    // of a world keeps a plain cursor of its own instead. Mirrors the TypeScript SDK's `keepMyPlace` (4.251.0).
    void KeepMyPlace(const std::string& cursor, OWHandler<OWKeptMove> done);

    // -- Joining by link --------------------------------------------------------------------------------------------

    // POST /account/join: accept a person's invite link as the account this client's token belongs to, 201 with the
    // new membership (OWJoinedMembership, in OWJoin.h). `code` is the link's ow_j_ code (OWJoin::ParseLink reads it
    // out of a pasted link), sent as given in {"code"} alone, with the Bearer and never a PIN: accepting needs none, for
    // any role. The server's refusals leave the code unspent: every bad code (unknown, used, revoked or expired), and a code
    // made for an AI agent, is the one 404 not_found (OWApiError::IsNotFound); an account already in the world is 409
    // already_member (IsAlreadyMember). Refused, nothing sent: any key but an account token (ow_a_; a player's or an
    // agent's code is redeemed with no key, OWJoin::Redeem) and an empty code. Mirrors the TypeScript SDK's
    // `acceptJoin` (4.12.0) and the Unity SDK's `AcceptJoinAsync`.
    void AcceptJoin(const std::string& code, OWHandler<OWJoinedMembership> done);

    // -- The account (an account token) -----------------------------------------------------------------------------

    // GET /account/worlds: every world the account owns, then those it is a member of, each by name (the server's order), as
    // the rows of the server's {data}. With the Bearer alone, never a PIN or world=; a game's signed-in token reads it too,
    // and its rows carry no keys. A row that is not an object is left out. Refused, nothing sent: any key but an account
    // token (ow_a_). Mirrors the Unity SDK's ListAccountWorldsAsync.
    void ListAccountWorlds(OWHandler<std::vector<OWAccountWorld>> done);
    // POST /account/worlds: make a new world on the account, with its one write key: a "new campaign" on a player's own
    // account. Answers the 201 as OWAccountWorldCreated: the world's row as ListAccountWorlds lists it, and the full
    // ow_w_ write key in `key`, shown in this answer only. Write to the world with a client whose api_key is that key and
    // whose api_pin is the account PIN.
    //
    // `name` is the world's name, 1 to 255 characters, not blank (the server trims it, and answers a bad one with a 422
    // naming it), sent as given. The body is {name} and each option given, in the server's order (pin, key_name, source,
    // producer); OWCreateAccountWorldOptions says what each is.
    //
    // An account token only (ow_a_) that reaches the whole account: one the player made on their account page on
    // onlyworlds.com. A token from Sign in with OnlyWorlds (OWSignIn.h) reads worlds only, and the server answers it 403
    // permission_error, nothing made. Sent as its Bearer, never with the PIN header or world=, and without X-OW-Agent,
    // X-OW-Client or an Idempotency-Key: if the answer is lost, the world is on ListAccountWorlds without its key.
    // Refused, nothing sent: any other key, a source or producer that is neither a JSON object nor null, one JSON cannot
    // carry. Mirrors the TypeScript SDK's `createAccountWorld` and the Unity SDK's CreateAccountWorldAsync.
    //
    //   OWCreateAccountWorldOptions options;
    //   options.pin = player_pin;
    //   account.CreateAccountWorld("The Long Winter", options, [](OWReply<OWAccountWorldCreated> r) {
    //       if (r.Ok()) Keep(r.value.id, r.value.key);   // the write key, shown this once
    //   });
    void CreateAccountWorld(const std::string& name, const OWCreateAccountWorldOptions& options,
                            OWHandler<OWAccountWorldCreated> done);
    // DELETE /account/tokens/{token_id}: end an account token, with the token itself as the Bearer, as a game signs out
    // (a sign-in's OWSignInResult::token_id). Answers null on the server's 204; the token then reads nothing. Refused, nothing
    // sent: any key but an account token, an empty id, an id that is not one path segment. Mirrors the Unity SDK's
    // RevokeAccountTokenAsync.
    void RevokeAccountToken(const std::string& token_id, OWHandler<OWJsonValue> done);

    // -- Element writes ---------------------------------------------------------------------------------------------
    //
    // Each takes the element as a JSON object, never changed here: the body is a copy cleaned by Sanitize, written
    // compact (numbers as JSON.stringify writes them). A known-of stub (IsKnownOf) is refused before sending: its empty
    // fields are not the element's values, and writing it would blank them. Every write goes with the PIN, X-OW-Client,
    // and X-OW-Agent on an agent client; an account token and a keyless client are refused, nothing sent. The type, the
    // id and a link field are each one path segment, checked and escaped as the reads' are.

    // POST /{type}/: create one element, answering it as the server wrote it (the body as served). An element with no id
    // (absent, null or "") gets one minted here: a UUIDv7, or with options.idempotency_key the id derived from the key
    // (OWId::Keyed, index 0), so a retry with the same key sends the same body and the server replays its first answer (24
    // hours), writing nothing; the same key with another body is a 409 (IsIdempotencyConflict). The key goes as
    // Idempotency-Key only when given. An unkeyed retry of an element without an id creates a second one; one that
    // carries its id answers 409 id_conflict when it already landed (IsIdConflict). Never reuse a key for a new write:
    // an undo that re-creates under the first key gets the old answer back. Mirrors the TypeScript SDK's `create`.
    void Create(const std::string& type, const OWJsonValue& element, const OWCreateOptions& options,
                OWHandler<OWJsonValue> done);
    // PUT /{type}/{id}/: upsert by the caller's own id, creating the element under `id` or writing it whole: the
    // local-first write. The API document declares no Idempotency-Key or If-Match here, so none is sent. An agent seat's
    // PUT on an existing element, in a world that takes its writes as proposals, answers 202: an error with IsProposed,
    // and the element did not change. Mirrors the TypeScript SDK's `upsert`.
    void Upsert(const std::string& type, const std::string& id, const OWJsonValue& element,
                OWHandler<OWJsonValue> done);
    // PATCH /{type}/{id}/: a partial update, answering the element whole. Destructive on the keys sent: whatever is in
    // `partial` replaces what the server holds, so send only what changed; a key left out is left alone. Never PATCH a link
    // array to add one id: it replaces the array whole, so a writer adding one erases what another added since; change
    // it with EditLinks. options.if_match as OWWriteOptions says. A 202 is a proposal, as on Upsert; a stale If-Match is
    // still a 412 first. Mirrors the TypeScript SDK's `patch`.
    void Patch(const std::string& type, const std::string& id, const OWJsonValue& partial,
               const OWWriteOptions& options, OWHandler<OWJsonValue> done);
    // DELETE /{type}/{id}/: delete an element. The server writes a tombstone and takes the id out of every other element's
    // links in the same write. Answers null (an element already gone is the same 204). options.if_match as on Patch: a
    // stale one is a 412 and nothing is deleted. Never a proposal. Mirrors the TypeScript SDK's `delete`.
    void Delete(const std::string& type, const std::string& id, const OWWriteOptions& options,
                OWHandler<OWJsonValue> done);
    // POST /{type}/{id}/links/{field} with {add, remove}: change one link array, merged by the server (ids already there or
    // already gone are fine), answering the element whole. The one correct way to change a link array. options.if_match
    // as on Patch: a link write moves the element too. A 202 is a proposal, as on Upsert. Mirrors the TypeScript SDK's
    // `editLinks`.
    void EditLinks(const std::string& type, const std::string& id, const std::string& field, const OWLinkEdit& edit,
                   const OWWriteOptions& options, OWHandler<OWJsonValue> done);
    // POST /bulk/: write many elements of mixed types in one request, {items: [{type, element}], atomic}, and
    // create_only: true when options.create_only is (each item with an id created, never replaced). Each element
    // is cleaned as a single write's is, and one without an id gets one by its position: under
    // options.idempotency_key the id derived from the key and the position, so a retry sends the same body and replays
    // (was_replay), else a fresh UUIDv7. The server answers 200 even when slots failed: read the slots. Refused, nothing
    // sent: no items, an item without a type, an element that is not an object, a known-of stub (each named by its
    // index). Mirrors the TypeScript SDK's `bulk`.
    void Bulk(const std::vector<OWBulkItem>& items, const OWBulkOptions& options, OWHandler<OWBulkResult> done);

    // -- Proposed changes (OWProposal.h) -----------------------------------------------------------------------------
    //
    // A proposal is a record kept beside an element, never in its body: the element does not change until the world's
    // owner or a co-builder accepts it. No proposal act writes to the change feed; an accept's write does, as one row by
    // the keeper: poll the queue (WorldProposals, conditional on its ETag), not the feed, to learn of new proposals.
    // Propose, AcceptProposal and ReviewNewElement carry X-OW-Client (the server keeps it as the row's `client`) and, on an
    // agent client, X-OW-Agent (kept as the row's door, `via`): the API document declares both there. DeclineProposal and
    // WithdrawProposal carry neither, which it declares on neither. Each goes with the PIN as every write does
    // (the lists are reads: no PIN); an account token and a keyless client are refused, nothing sent. The type, the id
    // and the proposal's id are each one path segment, checked and escaped. Mirrors the TypeScript SDK's propose ...
    // reviewNewElement and the Unity SDK's ProposeAsync ... ReviewNewElementAsync.

    // POST /{type}/{id}/proposals with {fields, evidence, expires?}: propose a change to an element without making it,
    // answering the row (201). `fields` are the fields to change and their new values, as in a Patch body (a JSON
    // object), cleaned as Patch cleans one (Sanitize) and refused as one is (a known-of stub; a value of another kind);
    // it names only fields this key's view of the element holds. `evidence` is what the change rests on, text or an
    // element id, 1 to 2,000 characters. options.expires and options.idempotency_key as OWProposeOptions says. Any
    // member who reads the element proposes: the owner with its write key and PIN; a co-builder, a contributor, a
    // guest, an agent seat or a player seat, whose read key is enough. The server's refusals: 422 IsFieldNotVisible, 422
    // IsTooManyOpen, 403 IsReviewByAnother, 400 invalid_link, 403 for a read key with no member, 404 for an element this
    // key cannot see, 422 invalid_request (param fields) for a proposal that changes nothing. Mirrors the TypeScript
    // SDK's `propose`.
    void Propose(const std::string& type, const std::string& id, const OWJsonValue& fields, const std::string& evidence,
                 const OWProposeOptions& options, OWHandler<OWProposal> done);
    // GET /{type}/{id}/proposals: one element's proposals, newest first: every row for the owner's and a co-builder's
    // keys, a member's own for any other; any member key that reads the element, a read key included. The query as
    // OWProposalQuery says; its `element` is the queue's alone and is refused here, nothing sent. Conditional with
    // query.if_none_match. Mirrors the TypeScript SDK's `listProposals`.
    void ListProposals(const std::string& type, const std::string& id, const OWProposalQuery& query,
                       OWHandler<OWProposalPage> done);
    // GET /world/proposals: the world's queue, newest first, both kinds of row in one order (OWProposal::IsNewElement):
    // every row for the owner's and a co-builder's keys (the owner's read key, or its write key with no PIN, included), a
    // member's own for any other; a demo key gets a 404. A marked new element is listed under open, lapsed and all,
    // never accepted or declined; the server reads at most the 500 newest. Conditional with query.if_none_match. Mirrors the
    // TypeScript SDK's `worldProposals`.
    void WorldProposals(const OWProposalQuery& query, OWHandler<OWProposalPage> done);
    // POST /{type}/{id}/proposals/{pid}/accept, no body: write the proposal's fields to the element as one ordinary
    // write by this key (changed_by the keeper, a new change_seq, a change feed row); the row turns accepted. The
    // world's owner key or a co-builder's, with its PIN; never the proposer's own (403 IsOwnProposal), never an agent
    // seat's while the world holds them (403 IsProposedOnly). Refused with nothing written when a proposed field moved
    // since (409 IsStaleProposal, with Conflicts() and Current(); the row stays open) or a proposed link names an element
    // deleted since (400 invalid_link). A lapsed proposal may still be accepted; a decided one is a 422. Mirrors the
    // TypeScript SDK's `acceptProposal`.
    void AcceptProposal(const std::string& type, const std::string& id, const std::string& pid,
                        OWHandler<OWProposalAccepted> done);
    // POST /{type}/{id}/proposals/{pid}/decline: the row turns declined, with {reason} when `reason` is given (at most
    // 2,000 characters; "" is sent as given), no body without; the element does not change. The same keys and refusals
    // as AcceptProposal, but no stale check. Answers the row. Mirrors the TypeScript SDK's `declineProposal`.
    void DeclineProposal(const std::string& type, const std::string& id, const std::string& pid,
                         const std::optional<std::string>& reason, OWHandler<OWProposal> done);
    // DELETE /{type}/{id}/proposals/{pid}: the proposer takes back its own undecided proposal, with any of its keys: the
    // row goes (204), answering null. A keeper's key on another member's row is a 403; any other key a 404; a decided row
    // a 422. Mirrors the TypeScript SDK's `withdrawProposal`.
    void WithdrawProposal(const std::string& type, const std::string& id, const std::string& pid,
                          OWHandler<OWJsonValue> done);
    // POST /{type}/{id}/review with {decision, reason?}: settle a new element written as proposed, one carrying
    // x_review_proposed (the queue's IsNewElement row). OWReviewed::Accept clears the mark (a write by this key) and
    // answers the element; OWReviewed::Decline deletes it (a tombstone, the links to it scrubbed, its open proposals
    // dropped) and answers `deleted`, its id. `reason` goes with a decline only (at most 2,000 characters, answered back
    // and kept nowhere). The owner's key or a co-builder's, with its PIN. The server's refusals: 422 IsNotProposed, 403
    // IsProposedOnly, 403 for any key but a keeper's. Refused, nothing sent: a decision other than the two, and a reason
    // with an accept (the server answers it 422). A 200 without the key its decision settles is an error of kind Answer, never
    // read as settled. Mirrors the TypeScript SDK's `reviewNewElement`.
    void ReviewNewElement(const std::string& type, const std::string& id, const std::string& decision,
                          const std::optional<std::string>& reason, OWHandler<OWReviewed> done);

    // -- Images (OWMedia.h) ------------------------------------------------------------------------------------------
    //
    // An image is two steps: a ticket from the server (a write: the key and its PIN, X-OW-Client and no X-OW-Agent),
    // then the bytes straight to the upload host the ticket names, as a POST with Authorization: Bearer <ticket> and
    // nothing else of this client's: no key, PIN, account token or X-OW-*. The host's refusals arrive as kind Api with
    // its code (its {"error": "<code>"} read as one); no answer from it is kind Transport naming its URL, never the
    // ticket. An account token and a keyless client are refused at the ticket, nothing sent. Mirrors the TypeScript
    // SDK's createMediaTicket ... removeImage and the Unity SDK's CreateMediaTicketAsync ... RemoveImageAsync.

    // POST /media/ticket, no body: permission to upload one image into this world, short-lived (exp) and single-use,
    // counted toward the world's daily limit. UploadImage asks for one itself; ask here to send the bytes yourself.
    // Sent with X-OW-Client, the client's name, which the server names in its record of a ticket refused at the world's
    // daily count. The server's refusals: 403 storage_full (the account's image storage is used up), 429 quota_exceeded
    // (IsQuotaExceeded, with retry_after) or rate_limited (wrong PINs), 503 media_unavailable. Mirrors the TypeScript
    // SDK's `createMediaTicket` (X-OW-Client from 4.256.7).
    void CreateMediaTicket(OWHandler<OWMediaTicket> done);
    // Upload one image and get its permanent public URL: a ticket (CreateMediaTicket, unless options.ticket is given),
    // then the bytes to its upload_url, with X-Key when options.key is not empty. webp, png, jpeg or avif, read from the
    // bytes (never SVG or gif). Answers the host's 201; set its url as an element's image_url yourself (Patch). Bytes
    // past the ticket's max_bytes answer kind Api 413 too_large before any byte is sent. The host's refusals: 401
    // ticket_expired / ticket_used / ticket_invalid, 400 bad_key, 409 exists, 413 too_large, 415 unsupported_type, 502
    // write_failed (nothing stored; the ticket is still unspent). A ticket is spent once the upload succeeds. Mirrors
    // the TypeScript SDK's `uploadImage`.
    void UploadImage(const OWBytes& image, const OWUploadImageOptions& options, OWHandler<OWUploadedImage> done);
    // POST /media/remove-ticket with {key}: permission to remove one image. `key_or_url` is the object key, or the whole
    // image_url (OWMedia::ObjectKey takes its path). The image's uploader may remove it, and so may the world's owner
    // key. The server's refusals: 403 permission_error, 404 not_found, 409 removal_in_flight and upload_pending (both with
    // retry_after). Mirrors the TypeScript SDK's `createRemovalTicket`.
    void CreateRemovalTicket(const std::string& key_or_url, OWHandler<OWRemovalTicket> done);
    // Remove one uploaded image: a removal ticket (CreateRemovalTicket, unless `ticket` is given), then a POST with no
    // body to its remove_url. The bytes go back to the uploading account's storage; elements still showing the image
    // keep their image_url (the ticket's `referenced` counts them), and a cached copy can linger (cache may_linger).
    // The host's refusals: 401 ticket_expired / ticket_used / ticket_invalid, 403 not_removable, 502 remove_failed.
    // Mirrors the TypeScript SDK's `removeImage`.
    void RemoveImage(const std::string& key_or_url, const std::optional<OWRemovalTicket>& ticket,
                     OWHandler<OWRemovedImage> done);

    // -- Files on elements (OWMedia.h) -------------------------------------------------------------------------------
    //
    // A file is seen by whoever may see its element, and never rides on the element: not in its body, its change_seq
    // or the change feed. An upload is the image's two steps. The reads (ListFiles, WorldFiles, FileDownloadLink) go
    // with the key alone; the ticket and the removal with its PIN. The type, the id and the file's id are each one path
    // segment, checked and escaped. Mirrors the TypeScript SDK's listFiles ... removeFile.

    // GET /{type}/{id}/files: the element's files, newest first, the rows of the server's {data} (no paging; none: empty).
    // An element this key cannot see is a 404 not_found. Mirrors the TypeScript SDK's `listFiles`.
    void ListFiles(const std::string& type, const std::string& id, OWHandler<std::vector<OWFileRow>> done);
    // GET /world/files: every file in the world this key may see, newest first, each with its element's type and id, and
    // the world's used_bytes of cap_bytes. Mirrors the TypeScript SDK's `worldFiles`.
    void WorldFiles(OWHandler<OWWorldFiles> done);
    // POST /{type}/{id}/files with {name, kind, size, label?}: permission to upload one file onto this element, 10
    // minutes and single-use. The kind is read from the name when request.kind is absent; a name that is empty, or
    // whose extension the server takes no file with, is refused, nothing sent, naming the extensions it takes. X-OW-Agent on
    // an agent client (the one files route the API document lists it on), X-OW-Client with the client's name (which the
    // server names in its record of a ticket refused at the world's daily count), no Idempotency-Key (the single-use
    // ticket is the idempotency). The server's refusals: 413 file_too_large (IsFileTooLarge), 403 files_full
    // (IsFilesFull) or not_author (IsNotAuthor), 422 invalid_request (param kind, name, size or label), 429
    // quota_exceeded (IsQuotaExceeded) or rate_limited, 503 media_unavailable. Mirrors the TypeScript SDK's
    // `createFileTicket` (X-OW-Client from 4.256.7).
    void CreateFileTicket(const std::string& type, const std::string& id, const OWFileTicketRequest& request,
                          OWHandler<OWFileTicket> done);
    // Attach one file to an element: a ticket (CreateFileTicket with the bytes' length as its size, unless
    // options.ticket is given), then the bytes, raw, to its upload_url with the ticket alone. Answers the host's 201
    // (key, fid, bytes, type, etag); the file is listed once the host has reported it, which can be a moment after.
    // Without a ticket, a name is needed (refused, nothing sent). Bytes past the ticket's max_bytes answer kind Api 413
    // too_large before any byte is sent. The host's refusals: 401 ticket_expired / ticket_invalid / ticket_used, 409
    // exists, 413 too_large, 415 unsupported_type (the bytes are not the kind), 502 write_failed. options.on_progress
    // is called once, after success. Mirrors the TypeScript SDK's `uploadFile`.
    void UploadFile(const std::string& type, const std::string& id, const OWBytes& file,
                    const OWUploadFileOptions& options, OWHandler<OWUploadedFile> done);
    // GET /{type}/{id}/files/{fileId}/download: a link to the file (url, from the download host, as an attachment), exp
    // (5 minutes after issue), and its name, kind and size. The link is the credential: use it at once, never store or
    // share it. Mirrors the TypeScript SDK's `fileDownloadLink`.
    void FileDownloadLink(const std::string& type, const std::string& id, const std::string& file_id,
                          OWHandler<OWFileDownload> done);
    // DELETE /{type}/{id}/files/{fileId}: remove a file for real, out of the lists and the world's total at once.
    // Answers null on the 204. The world's owner key may, and so may the key of whoever added it; any other is 403
    // permission_error, a file not there 404 not_found. Mirrors the TypeScript SDK's `removeFile`.
    void RemoveFile(const std::string& type, const std::string& id, const std::string& file_id,
                    OWHandler<OWJsonValue> done);

    // -- The raw request ---------------------------------------------------------------------------------------------

    // Any route of the server's, on this client's own rules: the way to a route no typed call here makes yet. Answers the
    // body as served, any JSON value (a time stays the string it was), or null for an empty body (a 204). `method` is
    // GET, POST, PUT, PATCH or DELETE, in capitals; `path` the route under the API root, starting with '/'
    // ("/world/files"), its query in OWRequestOptions::query. What it adds is what every typed call adds: the key as
    // API-Key, or an account token as its Bearer; the PIN only where the server checks it (any method but GET, GET /me,
    // and every request of a legacy key); world= on a world_read GET or an OWAccountTokenRoute::World route of a client
    // with a world set; Content-Type with a body; the write headers asked for. An account token and a keyless client are
    // refused exactly where the typed calls refuse them. What it never does: clean the body. The typed writes leave the
    // server's own keys out, send a null text field as "" and refuse a known-of stub; this sends the body as given, so
    // the caller owns its shape: prefer the typed calls for elements. Refused, nothing sent: another method; a path that
    // is empty, does not start with '/' or carries a '?' or a '#'; a body on a GET; a negative if_match; a body JSON
    // cannot carry (a NaN, an infinity, nested past 256). Mirrors the TypeScript SDK's `request` and the Unity SDK's
    // RequestAsync.
    //
    //   client.Request("GET", "/world/hidden", {}, [](OWReply<OWJsonValue> r) { if (r.Ok()) Show(r.value); });
    void Request(const std::string& method, const std::string& path, const OWRequestOptions& options,
                 OWHandler<OWJsonValue> done);

    // The name sent as X-OW-Client when the config gives none.
    static const char* const DefaultClientName;  // "unreal-sdk"
    // The name this client sends as X-OW-Client on element writes and on the image and file tickets.
    const std::string& ClientName() const;
    // True when the config declared this client an AI agent (X-OW-Agent wherever the API document declares it).
    bool Agent() const;

    // The keys an element write leaves out: the server's own (it refuses them, a 422, or names them itself: world, from
    // the key): world, type, created_at, updated_at, change_seq; and the platform's three marks (schema-dist's
    // server_fields.json, list marks): known_of, hidden, x_served_trimmed. A mark is the platform's word about a copy it
    // served, never a person's value, and the server answers a write that carries x_served_trimmed 422, naming the key.
    // hidden is the one a create takes (Create, Upsert and a Bulk item keep it). A blacklist that must never become a
    // whitelist: extension keys (x_*) pass through every write untouched, and a mark is not an extension whatever its
    // prefix; the fields a mark names (characters, narrator) stay, and left_out_seal goes back as served. Mirrors the
    // TypeScript SDK's `READ_ONLY_FIELDS` (4.255.0).
    static const std::vector<std::string>& ReadOnlyFields();
    // The keys a world read carries that PatchWorld leaves out on top of ReadOnlyFields, so a GetWorld body can be sent
    // back: id, the public page's two (slug, public_page) and the owner's switches (public_read, agent_narrator_rule,
    // agent_writes_proposed), each set on the world's page on onlyworlds.com, never by this route; origin (served, and
    // written as source and producer); counts (on a world read only). Each would be a 422 or a 403. And came_in, how many
    // elements came in by which way, served to the public of a world whose owner shows it: a count, never a value to set.
    // owner_character is taken and stays in. Mirrors the TypeScript SDK's `WORLD_READ_ONLY_FIELDS` and the Unity SDK's
    // OWPayload.WorldReadOnlyFields.
    static const std::vector<std::string>& WorldReadOnlyFields();
    // True for a known-of stub (known_of is the JSON true), never a whole element: absent, false or any other value is
    // a whole element. Mirrors the TypeScript SDK's `isKnownOf`.
    static bool IsKnownOf(const OWJsonValue& body);
    // A write's body: a copy of `payload` with ReadOnlyFields left out (with `create`, a write that may create, hidden
    // stays: the TypeScript SDK's CREATE_FIELDS) and each key `type`'s schema declares a scalar
    // string (the base name, description, supertype, subtype, image_url, and the type's own) sent as "" where it is
    // null: "" is the wire's unset, and the server has no null to store (string-empty-is-unset). A single link's null, an
    // x_* value and an absent key are left as they are (on a PATCH an absent key means "leave it alone"). Anything but
    // an object is answered as given. Mirrors the TypeScript SDK's `sanitizePayload`, with the Unity SDK's null-string
    // rule (`Sanitize`), which the TypeScript SDK has not.
    static OWJsonValue Sanitize(const OWJsonValue& payload, std::string_view type, bool create = false);

    struct State;

private:
    std::shared_ptr<State> state_;
};

}  // namespace OnlyWorlds
