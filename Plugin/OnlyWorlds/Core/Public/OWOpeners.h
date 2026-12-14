#pragma once
// The Open with menu: the rows that open a world, or one element of it, in a tool, in order, each with the word it says
// when it cannot open now. Pure: a menu draws these rows and decides no word of its own. The rows come from the
// OnlyWorlds tools list (github.com/OnlyWorlds/tools, tools.json format 1, its README's "Open with"), baked into the
// core as OWTools::All() (OWTools.generated.cpp, from codegen/generate_tools.py).
//
// A port of the npm SDK's openersFor and the Python package's openers_for, held to their shared fixture
// (tests/data/openers.fixture.json), so every package gives the same rows.
//
// OpenersFor gives, in order: first the site's own row (id "onlyworlds", name "onlyworlds.com", the world's or the
// element's page on www.onlyworlds.com, for every audience, its one word "You are here" when surface.tool is
// "onlyworlds" (the site itself), else "Needs a connection" when offline), then one
// row per tools row, in the list's order, that is "listed" and has a door for this kind. A row with no open, or with
// no door for this kind, is not there. On an element, a tool with only a world door is a row to its world door that
// says "Opens the world". On an element given as the options' element (the element as served, the mark flat on it), a
// row whose open.element_skips names a mark the element carries (ElementMarks(), each read as OWGraph::WorldGraph
// reads it: MarksOf) is not there: its door cannot open it. A world door alone opens the world, so it stays. On an
// element's menu, a row whose open.element_types is a list that does not hold the address's type word is not there
// either, world door or not: the tool opens other kinds of element, so its world is not offered from this one (the
// type is read from the address, so no element body is needed; a world's menu reads no element types). A row whose
// open.worlds is a list that does not hold the address's world (read in lowercase) is not there, on a world's menu or
// an element's: the tool opens only the worlds it lists. For the
// public audience (the signed-out reader) a row whose needs is "device" is not there, since a visitor's device holds no
// world of this one's, and a row whose needs is "account" is there and says it needs one, unless its open.opens_public
// is true: its links open a public world with nothing signed in, so on a public page it needs nothing and reads as a
// live row. Anywhere else the row reads as its needs says.
// A lens and a moment on the address ride on no href.
//
// Each row's state, the first that holds: "You are here" for the surface's own tool (its client is surface.tool); then,
// when surface.online is false, "Needs a connection" for a row whose href is a web address (it begins http: or https:,
// in any case; a row whose link opens an app on the device keeps its own word, and the href stays in the row either
// way); then, for the public audience, "Needs an account" for a row whose needs is "account", whatever signed_in says
// (the href stays in the row; a menu draws it as a row that opens nothing); then what needs asks of this surface: "account" outside a browser "Opens in your browser", in a browser signed
// out "Sign in to <name> first" (none when signed_in is unknown: a word shows only when the surface knows it is true),
// "device" on a phone "Needs the world on this phone"; then "Opens the world" (a world door on an element: a sign-in
// the row needs is the more urgent word); else none.
//
// Refusals, as OWAddressWritten spells them: reason is the address profile's word for whatever OWAddress::Write refuses
// of the whole address in its own form (the site's when it has none): a form, type, id, pairing, moment or lens
// (bad_moment, bad_lens), a slug or anything else for the world's id (bad_world); and an address without a world
// (no_world), the text form inside a world included;
// reason is empty and message names the rest (the npm SDK's TypeError): a tools that is not an array (OpenersForJson),
// a kind that is neither, an element's openers asked of an address with no element, an unknown key on the address, the
// surface or the options, a missing or unknown audience, a surface value of the wrong type, and an element given for a
// world's menu or naming another element than the address. An element whose own id is held in upper case, the
// address's lowercase id otherwise its own, is no refusal: no address can name it, so the answer is ok with no rows,
// given only after every row has been read (a surface draws its mark with an empty menu).
//
// A tools row that is not one is left out, and the rest of the menu answered as if it were not in the list: through
// OpenersForJson a row that is not an object or has no string id or name, an open that is not an object, a template
// that is not a string, a needs, opens_public, element_skips, element_types or worlds of the wrong JSON type; and
// through either door a template that does not begin with its scheme, uses one that opens no app (javascript, data,
// vbscript, file, blob or about, in any case) or holds {from} in any other form or more than once, a needs, an
// element_skips or an element_types word outside the list's format, an empty or repeating element_types, skips or
// element_types on a row with no element door, an opens_public true beside a needs other than "account", or a worlds
// that is not a non-empty list of distinct world ids in lower case; on any row, listed or not. Each row left out is
// handed to on_skip (OWOpenersOptions::on_skip, or OpenersForJson's last argument) as an OWOpenerSkip, once per row, in
// the list's order, before the call returns. With no on_skip, the call writes one line to the standard error stream
// (stderr: the core has no log of its own), naming every row left out (its id, or #index) and why; the plugin's
// Blueprint nodes pass their own, which writes that line to LogOnlyWorlds as a warning. The site's own row is the
// function's, never read from the list.

#include "OWAddress.h"
#include "OWApi.h"
#include "OWJson.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OnlyWorlds {

// A tool's open in the tools list: its link templates and what they need first. world holds {world} (the world's id);
// element holds {id} and, if it needs them, {world} and {type} (the type word); either absent without one. Either may
// hold {from}, filled by OpenersFor with the surface's own tool. needs is
// "account" (signed in to the tool), "device" (the world already in the tool on this device), or absent for nothing. A
// public page offers those rows, and an "account" row only as one that opens nothing ("Needs an account").
// element_skips is what the element door does not open, in the lens profile's graph section's words (ElementMarks():
// room, hidden, proposed, map_space, reading_aid); empty when it opens every element, and on a list older than the key.
// element_types is the element types the element door opens, as type words (OWAddress::TypeWords: "character"), each
// once; absent (the list's null, or a list older than the key) when it opens every type. Only on a row with an element
// door, and never an empty list. opens_public is true when the links open a public world for someone not signed in,
// though needs is "account" for a private one: a public page offers the row live instead of "Needs an account", and
// anywhere else the row reads as needs says. False when absent, and on a list older than the key; only beside "account".
// worlds is the only worlds the links open, as world ids (UUIDs in lower case, each once), for a tool that carries a
// few worlds of its own: a menu offers the row only on those worlds and their elements. Absent (the list's null, or a
// list older than the key) when it opens any world; never an empty list.
struct OWToolOpen {
    std::optional<std::string> world;
    std::optional<std::string> element;
    std::optional<std::string> needs;
    std::vector<std::string> element_skips = {};
    std::optional<std::vector<std::string>> element_types = std::nullopt;
    bool opens_public = false;
    std::optional<std::vector<std::string>> worlds = std::nullopt;
};

// The keys of one tools list row that OpenersFor reads; the list's other keys are not kept.
struct OWTool {
    std::string id;    // the list's id for the tool, the row's id in the menu
    std::string name;
    std::string url;
    std::optional<std::string> client;  // the tool's client name (X-OW-Client), which a surface names itself by
    std::string rung;                   // "listed" rows are offered; "built" and "delisted" rows never are
    std::optional<OWToolOpen> open;     // absent: never offered
};

// What the surface drawing the menu knows of itself and its reader. Nothing is guessed.
struct OWOpenerSurface {
    std::optional<std::string> tool;  // the surface's own tool's client name, when it is a listed tool
    std::string audience;             // "member" (a seat in the world, a guest included) or "public" (signed out); required
    std::optional<bool> signed_in;    // absent when the surface cannot know, and then no row says so
    bool browser = true;              // false in a game or a desktop app, which cannot see the browser's sign-in
    bool phone = false;
    bool online = true;               // false when the device has no connection: every web row says "Needs a connection"
};

// A tools row OpenersFor left out because it cannot be read, as on_skip is handed it.
struct OWOpenerSkip {
    std::optional<std::string> id;  // the row's id, when it has a string one; else absent
    size_t index = 0;               // the row's place in the tools list, from 0
    std::string reason;             // what is wrong with it ("tool skiff: open.world is a javascript: link, which opens no app")
};

// Called once for each tools row left out, in the list's order, before OpenersFor returns.
using OWOpenerSkipHandler = std::function<void(const OWOpenerSkip&)>;

// What OpenersFor takes beside the surface: the element the menu is for, as the surface was served it (the API's body,
// the mark flat on it); a row whose door skips a mark it carries is not there. Null: every row, as before. Only for an
// element's menu, and only the element the address names. Read during the call, never kept. on_skip hears each tools
// row left out; empty: one line on stderr per call that leaves a row out.
struct OWOpenersOptions {
    const OWJsonValue* element = nullptr;
    OWOpenerSkipHandler on_skip = nullptr;
};

// One row of the menu.
struct OWOpener {
    std::string id;    // "onlyworlds" for the site's own row, else the tool's id in the list
    std::string name;  // "onlyworlds.com", or the tool's name
    std::string href;
    std::optional<std::string> state;  // absent when the row opens now and says nothing
};

// What OpenersFor gives: the rows when ok; else reason (an address refusal) or, with reason empty, message.
struct OWOpenersResult {
    bool ok = false;
    std::string reason;
    std::string message;
    std::vector<OWOpener> rows;
};

namespace OWOpeners {

extern OW_API const char* const World;    // "world"
extern OW_API const char* const Element;  // "element"
extern OW_API const char* const Member;   // "member"
extern OW_API const char* const Public;   // "public"

// The words a row says, sentence case, exactly.
extern OW_API const char* const YouAreHere;             // "You are here"
extern OW_API const char* const OpensInYourBrowser;     // "Opens in your browser"
extern OW_API const char* const NeedsTheWorldOnThisPhone;  // "Needs the world on this phone"
extern OW_API const char* const OpensTheWorld;          // "Opens the world"
extern OW_API const char* const NeedsAConnection;       // "Needs a connection"
extern OW_API const char* const NeedsAnAccount;         // "Needs an account"
OW_API std::string SignInFirst(std::string_view name);  // "Sign in to <name> first"

// The marks an element door may skip, the lens profile's graph section's words for what a lore view leaves an element
// out by, in its order: room, hidden, proposed, map_space (a Map, Pin or Marker; a Zone is content), reading_aid.
OW_API const std::vector<std::string>& ElementMarks();

// The marks an element carries, in ElementMarks()' order, each read by the reader OWGraph::WorldGraph uses:
// OWLens::IsRoomElement, OWLens::IsHidden, OWLens::IsProposed, the type folded (OWMessage::Fold) among
// OWGraph::MapSpaceTypes(), OWLens::IsReadingAid. Empty for one a lore view keeps.
OW_API std::vector<std::string> MarksOf(const OWJsonValue& element);

// The rows for a world ("world") or one element of it ("element") at these parts (their form is not read: the site's
// row is always the human form). tools is OWTools::All(), or the list as served through OpenersForJson.
// A template may hold {from} as a query parameter's whole value, once (?NAME={from} or &NAME={from}, then &, # or the
// end, in a fragment's own query too): it is filled with surface.tool percent-encoded (every UTF-8 byte but A-Z a-z
// 0-9 - . _ ~), the surface's own row included; when surface.tool is absent or empty the parameter goes with the
// separator before it (X?from={from}&a=1 is X?a=1, X?from={from}#top is X#top). Then {world}, {type} and {id} are
// filled. A template holding {from} in any other form, or more than once, is a row that is not one (left out).
OW_API OWOpenersResult OpenersFor(const std::vector<OWTool>& tools, std::string_view kind, const OWAddressParts& address,
                           const OWOpenerSurface& surface, const OWOpenersOptions& options = {});

// The rows for a reading from OWAddress::Parse (a reading by slug refuses as bad_world, one with no world as no_world).
OW_API OWOpenersResult OpenersFor(const std::vector<OWTool>& tools, std::string_view kind, const OWAddressReading& address,
                           const OWOpenerSurface& surface, const OWOpenersOptions& options = {});

// The rows with every argument as JSON, the shape the npm and Python packages take and the fixture writes: tools an
// array of rows (straight from tools.json: keys it does not read are ignored), the address an object of the address's
// keys (OWAddress::WriteJson's), the surface an object with snake_case keys (tool, audience, signed_in, browser,
// phone, online), the options an object ({element}: the element as served, or null) or nullptr for none. Checks in the
// npm SDK's order. on_skip hears each tools row left out, a row the JSON cannot be read as included, at its place in
// the array; empty: one line on stderr.
OW_API OWOpenersResult OpenersForJson(const OWJsonValue& tools, std::string_view kind, const OWJsonValue& address,
                               const OWJsonValue& surface, const OWJsonValue* options = nullptr,
                               const OWOpenerSkipHandler& on_skip = nullptr);

}  // namespace OWOpeners

namespace OWTools {

extern OW_API const char* const Repository;  // "https://github.com/OnlyWorlds/tools"
extern OW_API const char* const Commit;      // the list's commit these rows came from
extern OW_API const char* const Sha256;      // tools.json's sha256 at Commit

// The OnlyWorlds tools list's rows (format 1), in the list's order, as of this release: the keys OpenersFor reads. A
// tool listed after a release is offered from the next one.
OW_API const std::vector<OWTool>& All();

}  // namespace OWTools
}  // namespace OnlyWorlds
