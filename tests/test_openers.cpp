// OWOpeners on the npm SDK's and the Python package's shared fixture (tests/data/openers.fixture.json, the same bytes,
// held by its sha256): every case through OpenersForJson, each expected row compared whole, each row left out by its id,
// its place and the words its reason must hold, each refusal by the address refusal's reason or by the key its message
// names and its kind (an unknown key, worded "unknown key 'k'", or a refused value). Then OWTools::All(), the baked
// tools list, through the typed OpenersFor.

#include "ow_test.h"
#include "sha256.h"

#include "OWAddress.h"
#include "OWFiles.h"
#include "OWGraph.h"
#include "OWJson.h"
#include "OWOpeners.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>

#include <io.h>

using namespace OnlyWorlds;
using owtest::P;

namespace {

// The npm SDK's test/fixtures/openers.fixture.json at 144 cases (4.256.0, c8b22dc; the Python package's copy and the
// Unity SDK's hold the same bytes): its id-case cases, an element held in upper case under a lowercase address (no
// rows: no address can name it) and a lowercase element under an upper-case address (the rows); its worlds cases, a
// row offered only on the worlds its open.worlds lists; its {from} cases, the surface's tool filled into a query
// parameter or the parameter dropped; and its bad-row cases, each row that is not one left out with its skip, the rest
// of the menu answered.
const char* const FixtureSha256 = "097c2aa3535cc283b97b6648d8fe7e0ec2b91f614999da7313c3881495cd740a";
const size_t CaseCount = 144;

const std::string World = "0199c3a1-7b2e-7c3d-8e4f-5a6b7c8d9e0f";
const std::string Element = "0199c3a1-7b2e-7c3d-8e4f-5a6b7c8d9e1a";

std::string FixturePath() { return P().root + "/tests/data/openers.fixture.json"; }

std::shared_ptr<OWJsonValue> Fixture() {
    static std::shared_ptr<OWJsonValue> doc;
    if (!doc) {
        OWBytes bytes;
        OWFiles::Read(FixturePath(), bytes);
        OWJsonParseResult r = OWJson::Parse(bytes);
        doc = std::make_shared<OWJsonValue>(r.ok ? std::move(r.value) : OWJsonValue());
    }
    return doc;
}

std::string Str(const OWJsonValue& v, const char* key) {
    const OWJsonValue* x = v.Find(key);
    return x && x->IsString() ? x->Text() : std::string();
}

std::string Compact(const OWJsonValue& v) {
    std::string s = OWJson::Stringify(v), out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\n') {
            out.push_back(s[i]);
            continue;
        }
        while (i + 1 < s.size() && s[i + 1] == ' ') ++i;
    }
    return out;
}

// A row as the fixture writes one: id, name, href, state (null when none).
OWJsonValue RowJson(const OWOpener& r) {
    OWJsonValue o = OWJsonValue::Object();
    o.Set("id", OWJsonValue::String(r.id));
    o.Set("name", OWJsonValue::String(r.name));
    o.Set("href", OWJsonValue::String(r.href));
    o.Set("state", r.state ? OWJsonValue::String(*r.state) : OWJsonValue::Null());
    return o;
}

OWJsonValue Rows(const std::vector<OWOpener>& rows) {
    OWJsonValue a = OWJsonValue::Array();
    for (const OWOpener& r : rows) a.Push(RowJson(r));
    return a;
}

OWJsonValue One(const char* key, OWJsonValue v) {
    OWJsonValue o = OWJsonValue::Object();
    o.Set(key, std::move(v));
    return o;
}

// What the fixture says: {expect, skips} (no skips: none) or {refuse}.
OWJsonValue Want(const OWJsonValue& c) {
    if (const OWJsonValue* refuse = c.Find("refuse")) return One("refuse", *refuse);
    const OWJsonValue* expect = c.Find("expect");
    OWJsonValue want = One("expect", expect ? *expect : OWJsonValue());
    const OWJsonValue* skips = c.Find("skips");
    want.Set("skips", skips ? *skips : OWJsonValue::Array());
    return want;
}

// A skip in the fixture's shape: its reason as names when it holds the case's words for that row, else as given.
OWJsonValue SkipJson(const OWOpenerSkip& s, const OWJsonValue* want) {
    OWJsonValue o = OWJsonValue::Object();
    o.Set("id", s.id ? OWJsonValue::String(*s.id) : OWJsonValue::Null());
    o.Set("index", OWJsonValue::Number(static_cast<int64_t>(s.index)));
    if (want && want->IsArray())
        for (const OWJsonValue& w : want->Items()) {
            const OWJsonValue* at = w.Find("index");
            const std::string names = Str(w, "names");
            if (at && at->Text() == std::to_string(s.index) && s.reason.find(names) != std::string::npos) {
                o.Set("names", OWJsonValue::String(names));
                return o;
            }
        }
    o.Set("reason", OWJsonValue::String(s.reason));
    return o;
}

// One case's answer in the fixture's own shape.
OWJsonValue Answer(const OWJsonValue& c) {
    const OWJsonValue* lists = Fixture()->Find("lists");
    const OWJsonValue* tools = lists ? lists->Find(Str(c, "tools")) : nullptr;
    const OWJsonValue* address = c.Find("address");
    const OWJsonValue* surface = c.Find("surface");
    if (!tools || !address || !surface) return One("threw", OWJsonValue::String("the case names no list, address or surface"));
    // The fixture's options, when present, are the fifth argument as written ({element}); every skip is collected.
    std::vector<OWOpenerSkip> skips;
    OWOpenersResult r = OWOpeners::OpenersForJson(*tools, Str(c, "kind"), *address, *surface, c.Find("options"),
                                                  [&skips](const OWOpenerSkip& s) { skips.push_back(s); });
    if (r.ok) {
        OWJsonValue got = One("expect", Rows(r.rows));
        OWJsonValue heard = OWJsonValue::Array();
        for (const OWOpenerSkip& s : skips) heard.Push(SkipJson(s, c.Find("skips")));
        got.Set("skips", std::move(heard));
        return got;
    }
    OWJsonValue refusal = OWJsonValue::Object();
    if (!r.reason.empty()) {
        refusal.Set("error", OWJsonValue::String("address"));
        refusal.Set("reason", OWJsonValue::String(r.reason));
        return One("refuse", refusal);
    }
    const OWJsonValue* refuse = c.Find("refuse");
    if (refuse && Str(*refuse, "error") == "type" && r.message.find(Str(*refuse, "names")) != std::string::npos) {
        // This package's own words for a key the object does not take; any other refusal is of a value.
        const std::string names = Str(*refuse, "names");
        const bool unknown = r.message.find("unknown key '" + names + "'") != std::string::npos;
        refusal.Set("error", OWJsonValue::String("type"));
        refusal.Set("names", OWJsonValue::String(names));
        refusal.Set("kind", OWJsonValue::String(unknown ? "unknown_key" : "bad_value"));
        return One("refuse", refusal);
    }
    refusal.Set("error", OWJsonValue::String("type"));
    refusal.Set("message", OWJsonValue::String(r.message));
    return One("refuse", refusal);
}

void Case(owtest::T& t, const OWJsonValue& c) {
    OWJsonValue want = Want(c), got = Answer(c);
    t.Ok(got == want, Str(c, "name") + ": gave " + Compact(got) + ", the fixture says " + Compact(want));
}

OWOpenerSurface Member(std::optional<bool> signed_in) {
    OWOpenerSurface s;
    s.audience = OWOpeners::Member;
    s.signed_in = signed_in;
    return s;
}

// The one row a typed call leaves out, heard through on_skip; the menu holds the site's row alone.
OWOpenerSkip LeftOut(owtest::T& t, const std::vector<OWTool>& tools, std::string_view kind, const OWAddressParts& at,
                     const OWOpenerSurface& surface, const std::string& label) {
    std::vector<OWOpenerSkip> heard;
    OWOpenersOptions options;
    options.on_skip = [&heard](const OWOpenerSkip& s) { heard.push_back(s); };
    OWOpenersResult r = OWOpeners::OpenersFor(tools, kind, at, surface, options);
    t.Ok(r.ok && r.rows.size() == 1 && r.rows[0].id == "onlyworlds", label + ": the site's row alone, no refusal: " + r.message);
    t.Eq(heard.size(), size_t(1), label + ": one row left out");
    return heard.size() == 1 ? heard[0] : OWOpenerSkip{};
}

// The one row a JSON call leaves out, heard through on_skip; the menu holds the site's row alone.
OWOpenerSkip LeftOutJson(owtest::T& t, const OWJsonValue& tools, std::string_view kind, const OWJsonValue& address,
                         const OWJsonValue& surface, const std::string& label, const OWJsonValue* options = nullptr) {
    std::vector<OWOpenerSkip> heard;
    OWOpenersResult r = OWOpeners::OpenersForJson(tools, kind, address, surface, options,
                                                  [&heard](const OWOpenerSkip& s) { heard.push_back(s); });
    t.Ok(r.ok && r.rows.size() == 1 && r.rows[0].id == "onlyworlds", label + ": the site's row alone, no refusal: " + r.message);
    t.Eq(heard.size(), size_t(1), label + ": one row left out");
    return heard.size() == 1 ? heard[0] : OWOpenerSkip{};
}

}  // namespace

OW_TEST(openers_fixture_is_the_shared_bytes) {
    OWBytes raw;
    t.Ok(OWFiles::Read(FixturePath(), raw), "the openers fixture is vendored: " + FixturePath());
    t.Eq(owtest::Sha256Hex(raw), std::string(FixtureSha256), "the fixture's bytes are the packages'");
}

OW_TEST(openers_every_case_is_answered_and_none_is_dropped) {
    const OWJsonValue* cases = Fixture()->Find("cases");
    t.Ok(cases && cases->IsArray(), "the fixture parses, with its cases");
    if (!cases) return;
    t.Eq(cases->Size(), CaseCount, std::to_string(CaseCount) + " cases");
    std::set<std::string> names;
    size_t answered = 0;
    for (const OWJsonValue& c : cases->Items()) {
        names.insert(Str(c, "name"));
        Case(t, c);
        ++answered;
    }
    t.Eq(names.size(), CaseCount, "every case's name is its own");
    t.Eq(answered, CaseCount, "every case answered");
}

OW_CASES(openers_cases) {
    owtest::Cases out;
    const OWJsonValue* cases = Fixture()->Find("cases");
    if (!cases || !cases->IsArray()) {
        out.emplace_back("openers:fixture-not-found", [](owtest::T& t) { t.Fail("the openers fixture was not found: " + FixturePath()); });
        return out;
    }
    for (const OWJsonValue& c : cases->Items()) {
        OWJsonValue copy = c;
        out.emplace_back("openers:" + Str(c, "name"), [copy](owtest::T& t) { Case(t, copy); });
    }
    return out;
}

OW_TEST(openers_a_reading_and_the_parts_give_the_same_rows_as_json) {
    std::string link = "https://www.onlyworlds.com/w/" + World + "/character/" + Element + "@3?lens=" + Element;
    OWOpenerSurface surface = Member(false);
    OWAddressParts parts;
    parts.form = OWAddress::Text;
    parts.world = World;
    parts.type = "character";
    parts.id = Element;
    OWOpenersResult read = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, OWAddress::Parse(link), surface);
    OWOpenersResult typed = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, parts, surface);
    OWJsonParseResult address = OWJson::Parse("{\"form\": \"text\", \"world\": \"" + World +
                                              "\", \"type\": \"character\", \"id\": \"" + Element + "\"}");
    OWJsonParseResult surf = OWJson::Parse("{\"audience\": \"member\", \"signed_in\": false}");
    OWJsonValue tools = OWJsonValue::Array();
    for (const OWTool& x : OWTools::All()) {
        OWJsonValue row = OWJsonValue::Object(), open = OWJsonValue::Object();
        auto opt = [](const std::optional<std::string>& s) { return s ? OWJsonValue::String(*s) : OWJsonValue::Null(); };
        row.Set("id", OWJsonValue::String(x.id));
        row.Set("name", OWJsonValue::String(x.name));
        row.Set("url", OWJsonValue::String(x.url));
        row.Set("client", opt(x.client));
        row.Set("rung", OWJsonValue::String(x.rung));
        if (x.open) {
            open.Set("world", opt(x.open->world));
            open.Set("element", opt(x.open->element));
            open.Set("needs", opt(x.open->needs));
            OWJsonValue skips = OWJsonValue::Array();
            for (const std::string& w : x.open->element_skips) skips.Push(OWJsonValue::String(w));
            open.Set("element_skips", skips);
            if (x.open->element_types) {
                OWJsonValue types = OWJsonValue::Array();
                for (const std::string& w : *x.open->element_types) types.Push(OWJsonValue::String(w));
                open.Set("element_types", types);
            } else {
                open.Set("element_types", OWJsonValue::Null());
            }
            open.Set("opens_public", OWJsonValue::Bool(x.open->opens_public));
            // The only worlds a row opens (Windrose's since the list at 626e166): without them the copy would offer it
            // on every world.
            if (x.open->worlds) {
                OWJsonValue worlds = OWJsonValue::Array();
                for (const std::string& w : *x.open->worlds) worlds.Push(OWJsonValue::String(w));
                open.Set("worlds", worlds);
            } else {
                open.Set("worlds", OWJsonValue::Null());
            }
            row.Set("open", open);
        } else {
            row.Set("open", OWJsonValue::Null());
        }
        tools.Push(row);
    }
    OWOpenersResult json = OWOpeners::OpenersForJson(tools, OWOpeners::Element, address.value, surf.value);
    t.Ok(read.ok && typed.ok && json.ok, "all three read: " + read.message + typed.message + json.message);
    t.Ok(Rows(read.rows) == Rows(typed.rows), "a reading gives the parts' rows: " + Compact(Rows(read.rows)));
    t.Ok(Rows(json.rows) == Rows(typed.rows), "JSON gives the parts' rows: " + Compact(Rows(json.rows)));
}

OW_TEST(openers_a_reading_by_slug_is_bad_world) {
    OWOpenersResult r = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World,
                                              OWAddress::Parse("https://www.onlyworlds.com/w/old-harbour"), Member(std::nullopt));
    t.Ok(!r.ok, "refused");
    t.Eq(r.reason, std::string("bad_world"), "the reason");
    t.Eq(r.rows.size(), size_t(0), "no rows");
}

OW_TEST(openers_the_baked_list_gives_the_sites_row_then_each_listed_tool_with_a_door) {
    const std::vector<OWTool>& all = OWTools::All();
    t.Ok(!all.empty(), "a row at least");
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    OWOpenersResult member = OWOpeners::OpenersFor(all, OWOpeners::World, world, Member(true));
    t.Ok(member.ok, "read: " + member.message);
    std::vector<std::string> want{"onlyworlds"}, want_public{"onlyworlds"}, got, got_public;
    std::vector<std::string> want_public_state{""}, got_public_state;
    for (const OWTool& x : all) {
        if (x.rung != "listed" || !x.open || !x.open->world) continue;
        // A row whose open.worlds names worlds opens only on those (the list's optional key; Windrose's row since
        // 626e166).
        if (x.open->worlds && std::find(x.open->worlds->begin(), x.open->worlds->end(), World) == x.open->worlds->end())
            continue;
        want.push_back(x.id);
        // The public: a tool that needs the device is not there; one that needs an account says so, unless it opens a
        // public world with none (Atlas at 9452529).
        if (x.open->needs && *x.open->needs == "device") continue;
        want_public.push_back(x.id);
        want_public_state.push_back(x.open->needs && !x.open->opens_public ? OWOpeners::NeedsAnAccount : "");
    }
    for (const OWOpener& r : member.rows) got.push_back(r.id);
    t.Ok(got == want, "the site, then the list's order");
    t.Eq(member.rows.empty() ? std::string() : member.rows[0].href, "https://www.onlyworlds.com/w/" + World, "the site's row");
    for (size_t i = 1; i < member.rows.size(); ++i) {
        const std::string& href = member.rows[i].href;
        t.Ok(href.rfind("https://", 0) == 0 && href.find(World) != std::string::npos && href.find('{') == std::string::npos, href);
    }
    OWOpenerSurface pub;
    pub.audience = OWOpeners::Public;
    for (const OWOpener& r : OWOpeners::OpenersFor(all, OWOpeners::World, world, pub).rows) {
        got_public.push_back(r.id);
        got_public_state.push_back(r.state.value_or(""));
    }
    t.Ok(got_public == want_public, "the public's rows");
    t.Ok(got_public_state == want_public_state, "the public's words: an account tool's says it needs one");
    bool atlas_live = false;
    for (const OWTool& x : all)
        if (x.id == "atlas") atlas_live = x.open && x.open->opens_public;
    t.Ok(atlas_live, "Atlas opens a public world with no account (the list at 9452529)");
    // On one of its own worlds, a row limited by open.worlds is offered.
    for (const OWTool& x : all) {
        if (x.rung != "listed" || !x.open || !x.open->world || !x.open->worlds || x.open->worlds->empty()) continue;
        OWAddressParts own;
        own.form = OWAddress::Human;
        own.world = x.open->worlds->front();
        bool offered = false;
        for (const OWOpener& r : OWOpeners::OpenersFor(all, OWOpeners::World, own, Member(true)).rows)
            offered = offered || r.id == x.id;
        t.Ok(offered, x.id + " is offered on its own world");
    }
    t.Eq(std::string(OWTools::Commit).size(), size_t(40), "the pinned commit");
    t.Eq(std::string(OWTools::Sha256).size(), size_t(64), "the list's sha256");
}

OW_TEST(openers_the_baked_list_has_little_lens_and_the_menu_offers_it_to_anyone) {
    const OWTool* lens = nullptr;
    for (const OWTool& x : OWTools::All())
        if (x.id == "little-lens") lens = &x;
    t.Ok(lens != nullptr, "Little Lens is a row of the baked list");
    if (!lens) return;
    t.Eq(lens->rung, std::string("listed"), "listed");
    t.Ok(lens->open && !lens->open->needs, "it needs no account");
    OWOpenerSurface pub;
    pub.audience = OWOpeners::Public;
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    OWAddressParts element = world;
    element.type = "character";
    element.id = Element;
    auto Href = [&](const char* kind, const OWAddressParts& a) {
        OWOpenersResult r = OWOpeners::OpenersFor(OWTools::All(), kind, a, pub);
        t.Ok(r.ok, "read: " + r.message);
        for (const OWOpener& o : r.rows)
            if (o.id == "little-lens") return o.href;
        return std::string("(not offered)");
    };
    t.Eq(Href(OWOpeners::World, world), "https://little-lens.onlyworlds.com/#/open/" + World, "offered for a world");
    t.Eq(Href(OWOpeners::Element, element), "https://little-lens.onlyworlds.com/#/open/" + World + "/element/" + Element, "offered for an element");
}

// -- offline (the surface's online, false) ----------------------------------------------------------------------

// The fixture's online-not-a-boolean case names only "online", which a reader that does not know the key also names
// (as an unknown key): the refusal itself, by its words, for each value the Python package's tests try.
OW_TEST(openers_an_online_that_is_not_a_boolean_is_refused_by_name) {
    OWJsonParseResult address = OWJson::Parse("{\"form\": \"human\", \"world\": \"" + World + "\"}");
    for (const char* v : {"\"no\"", "null", "0", "1", "\"false\""}) {
        OWJsonParseResult surface = OWJson::Parse(std::string("{\"audience\": \"member\", \"online\": ") + v + "}");
        OWOpenersResult r = OWOpeners::OpenersForJson(OWJsonValue::Array(), OWOpeners::World, address.value, surface.value);
        t.Ok(!r.ok && r.reason.empty() && r.rows.empty(), std::string("online ") + v + ": refused, not an address's refusal");
        t.Ok(r.message.find("surface online is a boolean") != std::string::npos,
             std::string("online ") + v + ": the message says so: " + r.message);
    }
    OWJsonParseResult yes = OWJson::Parse("{\"audience\": \"member\", \"online\": true}");
    OWJsonParseResult absent = OWJson::Parse("{\"audience\": \"member\"}");
    OWOpenersResult a = OWOpeners::OpenersForJson(OWJsonValue::Array(), OWOpeners::World, address.value, yes.value);
    OWOpenersResult b = OWOpeners::OpenersForJson(OWJsonValue::Array(), OWOpeners::World, address.value, absent.value);
    t.Ok(a.ok && b.ok && Rows(a.rows) == Rows(b.rows), "online true is online absent");
}

OW_TEST(openers_offline_the_baked_list_keeps_every_href) {
    OWAddressParts parts;
    parts.form = OWAddress::Human;
    parts.world = World;
    parts.type = "character";
    parts.id = Element;
    OWOpenerSurface on = Member(true), off = Member(true);
    off.online = false;
    OWOpenersResult a = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, parts, on);
    OWOpenersResult b = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, parts, off);
    t.Ok(a.ok && b.ok && a.rows.size() == b.rows.size() && !b.rows.empty(), "the same rows, online and off");
    for (size_t i = 0; i < b.rows.size() && i < a.rows.size(); ++i) {
        t.Eq(b.rows[i].href, a.rows[i].href, b.rows[i].id + ": the href stays");
        t.Eq(b.rows[i].state.value_or(""), std::string(OWOpeners::NeedsAConnection), b.rows[i].id + ": a web row, offline");
    }
    t.Ok(OWOpenerSurface().online, "online by default");
}

OW_TEST(openers_offline_the_scheme_in_any_case_and_a_link_with_no_scheme) {
    auto tool = [](const char* id, const char* world) {
        OWTool x;
        x.id = id;
        x.name = id;
        x.url = "https://example.org";
        x.client = id;
        x.rung = "listed";
        x.open = OWToolOpen{std::string(world), std::nullopt, std::nullopt};
        return x;
    };
    std::vector<OWTool> tools{tool("upper", "HTTPS://upper.example/{world}"), tool("mixed", "Http://mixed.example/{world}"),
                              tool("app", "app://open?world={world}"), tool("ftp", "ftp://ftp.example/{world}")};
    OWAddressParts parts;
    parts.form = OWAddress::Human;
    parts.world = World;
    OWOpenerSurface off = Member(std::nullopt);
    off.online = false;
    OWOpenersResult r = OWOpeners::OpenersFor(tools, OWOpeners::World, parts, off);
    t.Ok(r.ok && r.rows.size() == 5, "the site and four rows: " + r.message);
    if (r.rows.size() != 5) return;
    const std::string word = OWOpeners::NeedsAConnection;
    t.Eq(r.rows[0].state.value_or(""), word, "the site's row");
    t.Eq(r.rows[1].state.value_or(""), word, "HTTPS: in capitals is a web address");
    t.Eq(r.rows[2].state.value_or(""), word, "Http: in mixed case is one");
    t.Ok(!r.rows[3].state, "an app's link is not one");
    t.Ok(!r.rows[4].state, "ftp: is not one");
    // A link with no scheme (//host, or https// with no colon) is a row that is not one since 4.123.2 (left out since
    // 4.256.0): it begins with its scheme.
    for (const char* bare : {"//relative.example/{world}", "https//bare.example/{world}"}) {
        OWOpenerSkip no = LeftOut(t, {tool("bare", bare)}, OWOpeners::World, parts, off, bare);
        t.Eq(no.reason, std::string("tool bare: open.world begins with its scheme"), std::string(bare) + ": the reason names the row and the key");
    }
    OWOpenerSurface own = off;
    own.tool = "upper";
    OWOpenersResult here = OWOpeners::OpenersFor(tools, OWOpeners::World, parts, own);
    t.Eq(here.rows.size() > 1 ? here.rows[1].state.value_or("") : std::string(), std::string(OWOpeners::YouAreHere),
         "You are here before Needs a connection");
}

OW_TEST(openers_a_game_outside_a_browser_says_opens_in_your_browser) {
    OWTool zephyr;
    zephyr.id = "zephyr";
    zephyr.name = "Zephyr";
    zephyr.url = "https://zephyr.example";
    zephyr.client = "zephyr";
    zephyr.rung = "listed";
    zephyr.open = OWToolOpen{"https://zephyr.example/{world}", std::nullopt, "account"};
    OWAddressParts parts;
    parts.form = OWAddress::Human;
    parts.world = World;
    parts.type = "character";
    parts.id = Element;
    OWOpenerSurface s = Member(false);
    s.browser = false;
    OWOpenersResult r = OWOpeners::OpenersFor({zephyr}, OWOpeners::Element, parts, s);
    t.Ok(r.ok, "read: " + r.message);
    t.Eq(r.rows.size(), size_t(2), "two rows");
    if (r.rows.size() < 2) return;
    t.Eq(r.rows[1].state.value_or(""), std::string(OWOpeners::OpensInYourBrowser), "the word");
    t.Eq(r.rows[1].href, "https://zephyr.example/" + World, "the world door");
}

// -- element_skips beside the fixture ---------------------------------------------------------------------------

OW_TEST(openers_the_baked_list_little_lens_skips_four_marks_atlas_and_lantern_none) {
    std::vector<std::string> lens, atlas, lantern;
    for (const OWTool& x : OWTools::All()) {
        if (!x.open) continue;
        if (x.id == "little-lens") lens = x.open->element_skips;
        if (x.id == "atlas") atlas = x.open->element_skips;
        if (x.id == "lantern") lantern = x.open->element_skips;
    }
    t.Ok(lens == std::vector<std::string>{"room", "hidden", "proposed", "map_space"}, "Little Lens skips four marks");
    t.Ok(atlas.empty() && lantern.empty(), "Atlas and Lantern none");
    OWJsonParseResult pin = OWJson::Parse("{\"id\": \"" + Element + "\", \"type\": \"pin\", \"name\": \"A pin\"}");
    OWAddressParts parts;
    parts.form = OWAddress::Human;
    parts.world = World;
    parts.type = "pin";
    parts.id = Element;
    OWOpenersOptions options;
    options.element = &pin.value;
    OWOpenersResult r = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, parts, Member(std::nullopt), options);
    std::vector<std::string> ids;
    for (const OWOpener& o : r.rows) ids.push_back(o.id);
    // The Parlor (the list at 56f7b5c) skips nothing, so a Pin's menu offers it too.
    t.Ok(r.ok && ids == std::vector<std::string>{"onlyworlds", "atlas", "lantern", "parlor"},
         "a Pin's menu leaves Little Lens out: " + r.message);
}

// Subs (the list at 0a7539c, its world door since 635fa00): a world door, and an element door for a Character only, so a
// world's menu and a Character's offer it and a Pin's does not, world door and all.
OW_TEST(openers_the_baked_list_offers_subs_on_a_world_and_a_character_only) {
    const OWTool* subs = nullptr;
    for (const OWTool& x : OWTools::All())
        if (x.id == "subs") subs = &x;
    t.Ok(subs && subs->rung == "listed" && subs->open && subs->open->world && subs->open->element &&
             subs->open->element_types == std::optional<std::vector<std::string>>(std::vector<std::string>{"character"}),
         "Subs: listed, a world door and an element door for a Character");
    auto menu = [&](const std::string& type, std::string_view kind) {
        OWJsonParseResult body = OWJson::Parse("{\"id\": \"" + Element + "\", \"type\": \"" + type + "\", \"name\": \"A\"}");
        OWAddressParts parts;
        parts.form = OWAddress::Human;
        parts.world = World;
        if (kind == OWOpeners::Element) {
            parts.type = type;
            parts.id = Element;
        }
        OWOpenersOptions options;
        options.element = kind == OWOpeners::Element ? &body.value : nullptr;
        std::vector<std::string> ids;
        for (const OWOpener& o : OWOpeners::OpenersFor(OWTools::All(), kind, parts, Member(true), options).rows)
            ids.push_back(o.id);
        return ids;
    };
    auto has = [](const std::vector<std::string>& ids) { return std::find(ids.begin(), ids.end(), "subs") != ids.end(); };
    t.Ok(has(menu("character", OWOpeners::Element)), "a Character's menu offers Subs");
    t.Ok(!has(menu("pin", OWOpeners::Element)), "a Pin's does not");
    t.Ok(has(menu("", OWOpeners::World)), "a world's does");
}

OW_TEST(openers_a_skip_outside_the_words_is_left_out_a_row_built_in_code_too) {
    OWTool thorn;
    thorn.id = "thorn";
    thorn.name = "Thorn";
    thorn.url = "https://thorn.example";
    thorn.rung = "listed";
    thorn.open = OWToolOpen{"https://thorn.example/{world}", "https://thorn.example/{world}/{id}", std::nullopt, {"private"}};
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    OWOpenerSkip r = LeftOut(t, {thorn}, OWOpeners::World, world, Member(std::nullopt), "built in code");
    t.Ok(r.reason.find("tool thorn: open.element_skips") != std::string::npos, "left out: " + r.reason);
    OWJsonParseResult address = OWJson::Parse("{\"form\": \"human\", \"world\": \"" + World + "\"}");
    OWJsonParseResult surface = OWJson::Parse("{\"audience\": \"member\"}");
    for (const char* skips : {"\"hidden\"", "[7]", "{}"}) {
        OWJsonParseResult tools = OWJson::Parse(std::string("[{\"id\": \"thorn\", \"name\": \"Thorn\", \"rung\": \"listed\", \"open\": "
                                                            "{\"world\": \"https://thorn.example/{world}\", \"element\": null, \"needs\": null, "
                                                            "\"element_skips\": ") + skips + "}}]");
        OWOpenerSkip j = LeftOutJson(t, tools.value, OWOpeners::World, address.value, surface.value, skips);
        t.Ok(j.reason.find("tool thorn: open.element_skips") != std::string::npos, std::string(skips) + ": left out: " + j.reason);
    }
    OWJsonParseResult bad = OWJson::Parse("[1]");
    OWOpenersResult o = OWOpeners::OpenersForJson(OWJsonValue::Array(), OWOpeners::World, address.value, surface.value, &bad.value);
    t.Ok(!o.ok && o.message.find("the options are an object") != std::string::npos, "options that are not an object: " + o.message);
}

// The menu reads an element's marks as OWGraph::WorldGraph does: on every element of the lens fixture's worlds, a door
// that skips one word is left out exactly when the graph reader, asked about that element alone, says it carries that
// mark: room, hidden and proposed from a node's marks with every flag on, map space from the cut with that one flag
// off, a reading aid from the one kind no flag brings back. An element under the world's hidden list carries
// hidden: true, as the owner is served it. The npm SDK's openers-marks.test.mjs, ported.
OW_TEST(openers_every_skip_word_leaves_a_door_out_exactly_when_the_graph_reads_that_mark) {
    OWBytes bytes;
    t.Ok(OWFiles::Read(P().root + "/codegen/schema-dist/profiles/lens.fixture.json", bytes), "the lens fixture is vendored");
    OWJsonParseResult doc = OWJson::Parse(bytes);
    const OWJsonValue* worlds = doc.ok ? doc.value.Find("worlds") : nullptr;
    t.Ok(worlds && worlds->IsObject(), "the lens fixture parses, with its worlds");
    if (!worlds) return;
    auto door_id = [](std::string word) {
        std::replace(word.begin(), word.end(), '_', '-');
        return "skip-" + word;
    };
    std::vector<OWTool> tools;
    for (const std::string& word : OWOpeners::ElementMarks()) {
        OWTool x;
        x.id = door_id(word);
        x.name = word;
        x.url = "https://x.example";
        x.rung = "listed";
        x.open = OWToolOpen{"https://x.example/#/w/{world}", "https://x.example/#/w/{world}/e/{id}", std::nullopt, {word}};
        tools.push_back(x);
    }
    OWGraphOptions all;
    all.rooms = all.hidden = all.proposed = all.map_space = true;
    OWGraphOptions no_map = all;
    no_map.map_space = false;
    OWJsonParseResult owner = OWJson::Parse("{\"rung\": \"owner\"}");
    auto count = [](const std::vector<std::pair<std::string, int64_t>>& cut, const char* reason) {
        for (const auto& [k, n] : cut)
            if (k == reason) return n;
        return int64_t(0);
    };
    size_t n = 0;
    std::set<std::string> seen;
    std::vector<std::string> wrong;
    for (const std::string& key : worlds->Keys()) {
        const OWJsonValue& w = *worlds->Find(key);
        std::set<std::string> hidden;
        if (const OWJsonValue* h = w.Find("hidden"); h && h->IsArray())
            for (const OWJsonValue& id : h->Items())
                if (id.IsString()) hidden.insert(id.Text());
        const OWJsonValue* elements = w.Find("elements");
        if (!elements || !elements->IsArray()) continue;
        for (const OWJsonValue& raw : elements->Items()) {
            OWJsonValue el = raw;
            const std::string id = Str(el, "id");
            if (hidden.count(id)) el.Set("hidden", OWJsonValue::Bool(true));
            OWJsonValue world = OWJsonValue::Object(), list = OWJsonValue::Array();
            list.Push(el);
            world.Set("elements", list);
            OWWorldGraph full = OWGraph::WorldGraph(world, owner.value, all);
            OWWorldGraph less_map = OWGraph::WorldGraph(world, owner.value, no_map);
            std::set<std::string> want;
            if (full.nodes.size() == 1)
                for (const std::string& m : full.nodes[0].marks) want.insert(m);
            if (full.nodes.size() == 1 && less_map.nodes.empty() && count(less_map.cut, "map_space") == 1) want.insert("map_space");
            if (full.nodes.empty() && count(full.cut, "reading_aid") == 1) want.insert("reading_aid");
            seen.insert(want.begin(), want.end());
            std::string type = Str(el, "type");
            std::transform(type.begin(), type.end(), type.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
            OWAddressParts parts;
            parts.form = OWAddress::Human;
            parts.world = Str(w, "id");
            parts.type = type;
            parts.id = id;
            OWOpenersOptions options;
            options.element = &el;
            OWOpenersResult r = OWOpeners::OpenersFor(tools, OWOpeners::Element, parts, Member(std::nullopt), options);
            if (!r.ok) {
                wrong.push_back(Str(w, "name") + " " + Str(el, "name") + ": refused, " + r.message);
                continue;
            }
            for (const std::string& word : OWOpeners::ElementMarks()) {
                bool gone = std::none_of(r.rows.begin(), r.rows.end(), [&](const OWOpener& o) { return o.id == door_id(word); });
                if (gone != (want.count(word) > 0))
                    wrong.push_back(Str(w, "name") + " " + type + " " + Str(el, "name") + ": " + word + (gone ? " skipped" : " kept") +
                                    ", the graph " + (want.count(word) ? "marks it" : "does not"));
            }
            ++n;
        }
    }
    std::string lines;
    for (const std::string& line : wrong) lines += "\n  " + line;
    t.Ok(wrong.empty(), "the menu and the graph agree:" + lines);
    t.Ok(n >= 100, "read " + std::to_string(n) + " elements");
    const std::vector<std::string>& marks = OWOpeners::ElementMarks();
    t.Ok(seen == std::set<std::string>(marks.begin(), marks.end()), "every word met at least once");
}

// -- element_types beside the fixture ---------------------------------------------------------------------------

namespace {

OWTool Kite(std::optional<std::vector<std::string>> types, bool element_door = true) {
    OWTool x;
    x.id = "kite";
    x.name = "Kite";
    x.url = "https://kite.example";
    x.client = "kite";
    x.rung = "listed";
    x.open = OWToolOpen{"https://kite.example/{world}",
                        element_door ? std::optional<std::string>("https://kite.example/{world}/{id}") : std::nullopt,
                        std::nullopt, {}, std::move(types)};
    return x;
}

OWAddressParts ElementOf(const char* type) {
    OWAddressParts p;
    p.form = OWAddress::Human;
    p.world = World;
    p.type = type;
    p.id = Element;
    return p;
}

std::vector<std::string> Ids(const OWOpenersResult& r) {
    std::vector<std::string> ids;
    for (const OWOpener& o : r.rows) ids.push_back(o.id);
    return ids;
}

const std::string NotOffered = "(not offered)";

}  // namespace

// A row built in code is left out as the JSON form leaves it out: a repeat (which no fixture case holds; the npm SDK and
// the Python package leave it out by name), a word outside the 22, an uppercase one, an empty list, and types on a row
// with only a world door.
OW_TEST(openers_element_types_that_are_not_a_list_of_distinct_type_words_are_left_out_a_row_built_in_code_too) {
    const std::string types = "tool kite: open.element_types is null or a non-empty list of distinct type words (";
    const std::vector<std::vector<std::string>> bad{
        {"character", "character"}, {"dragon"}, {"Character"}, {}, {"location", "character", "location"}};
    for (const std::vector<std::string>& words : bad) {
        OWOpenerSkip r = LeftOut(t, {Kite(words)}, OWOpeners::Element, ElementOf("character"), Member(true),
                                 std::to_string(words.size()) + " words");
        t.Ok(r.reason.find(types) != std::string::npos, std::to_string(words.size()) + " words: left out: " + r.reason);
    }
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    OWOpenerSkip door = LeftOut(t, {Kite(std::vector<std::string>{"character"}, false)}, OWOpeners::World, world,
                                Member(true), "types with no element door");
    t.Eq(door.reason, std::string("tool kite: open.element_types names what an element door opens, and the row has none"),
         "types on a row with no element door, left out on a world's menu too");
    const std::string head = "[{\"id\": \"kite\", \"name\": \"Kite\", \"rung\": \"listed\", \"open\": "
                             "{\"world\": \"https://kite.example/{world}\", \"element\": \"https://kite.example/{world}/{id}\", "
                             "\"needs\": null";
    OWJsonParseResult address = OWJson::Parse("{\"form\": \"human\", \"world\": \"" + World + "\"}");
    OWJsonParseResult surface = OWJson::Parse("{\"audience\": \"member\"}");
    for (const char* v : {"\"character\"", "[7]", "{}", "[\"character\", \"character\"]", "true", "[]"}) {
        OWJsonParseResult tools = OWJson::Parse(head + ", \"element_types\": " + v + "}}]");
        t.Ok(tools.ok, std::string(v) + ": the list parses");
        OWOpenerSkip j = LeftOutJson(t, tools.value, OWOpeners::World, address.value, surface.value, v);
        t.Ok(j.reason.find(types) != std::string::npos, std::string(v) + ": left out: " + j.reason);
    }
    // Null, or no key at all (a list older than the key), is every type.
    OWJsonParseResult zone =
        OWJson::Parse("{\"form\": \"human\", \"world\": \"" + World + "\", \"type\": \"zone\", \"id\": \"" + Element + "\"}");
    for (const char* v : {", \"element_types\": null", ""}) {
        OWJsonParseResult tools = OWJson::Parse(head + v + "}}]");
        OWOpenersResult j = OWOpeners::OpenersForJson(tools.value, OWOpeners::Element, zone.value, surface.value);
        t.Ok(j.ok && Ids(j) == std::vector<std::string>{"onlyworlds", "kite"},
             std::string("element_types ") + (*v ? "null" : "absent") + ": a Zone's menu offers it: " + j.message);
    }
}

// On an element, a list leaves out every other type, world door and all; a world's menu reads no types.
OW_TEST(openers_element_types_offer_a_tool_on_its_kinds_only) {
    const std::vector<OWTool> tools{Kite(std::vector<std::string>{"character", "creature"})};
    for (const char* type : OWAddress::TypeWords) {
        OWOpenersResult r = OWOpeners::OpenersFor(tools, OWOpeners::Element, ElementOf(type), Member(true));
        const bool kin = std::string(type) == "character" || std::string(type) == "creature";
        const std::vector<std::string> want =
            kin ? std::vector<std::string>{"onlyworlds", "kite"} : std::vector<std::string>{"onlyworlds"};
        t.Ok(r.ok && Ids(r) == want, std::string(type) + (kin ? ": offered" : ": left out") + " " + r.message);
    }
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    OWOpenersResult w = OWOpeners::OpenersFor(tools, OWOpeners::World, world, Member(true));
    t.Ok(w.ok && Ids(w) == std::vector<std::string>{"onlyworlds", "kite"}, "a world's menu reads no types: " + w.message);
}

// Draw and Bring your world (the list at 635fa00): listed with no door, so no menu offers either.
OW_TEST(openers_the_baked_lists_tools_with_no_door_are_on_no_menu) {
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    for (const std::string id : {"draw", "bring"}) {
        const std::vector<OWTool>& all = OWTools::All();
        const auto row = std::find_if(all.begin(), all.end(), [&](const OWTool& x) { return x.id == id; });
        t.Ok(row != all.end() && row->rung == "listed" && !row->open, id + ": listed, with no door");
        for (const OWOpenersResult& r : {OWOpeners::OpenersFor(all, OWOpeners::World, world, Member(true)),
                                         OWOpeners::OpenersFor(all, OWOpeners::Element, ElementOf("character"), Member(true))})
            t.Ok(r.ok && std::none_of(r.rows.begin(), r.rows.end(), [&](const OWOpener& o) { return o.id == id; }), id + ": on no menu");
    }
}

// The baked list at 60a590e: Tactical Tangle opens a world or a Character, needs an account, and skips rooms, hidden
// and proposed elements; on any other type it is not offered. Atlas, Lantern and Little Lens open every type.
OW_TEST(openers_the_baked_list_offers_tactical_tangle_on_a_world_and_a_character_only) {
    const OWTool* tangle = nullptr;
    for (const OWTool& x : OWTools::All()) {
        if (x.id == "tangle") tangle = &x;
        // Subs (the list at 0a7539c) opens Characters only: it has its own test, as the tools with no door have. Windrose
        // (the list at 626e166) opens every type, on its own two worlds.
        else if (x.id != "subs" && x.open)
            t.Ok(!x.open->element_types, x.id + ": opens every type");
    }
    t.Ok(tangle && tangle->rung == "listed" && tangle->open && tangle->open->world && tangle->open->element,
         "Tactical Tangle is listed, with a world door and an element door");
    if (!tangle || !tangle->open) return;
    t.Ok(tangle->open->needs && *tangle->open->needs == "account", "it needs an account");
    t.Ok(tangle->open->element_types == std::vector<std::string>{"character"}, "it opens Characters");
    t.Ok(tangle->open->element_skips == std::vector<std::string>{"room", "hidden", "proposed"},
         "skipping rooms, hidden and proposed elements");
    auto offered = [](const OWOpenersResult& r) {
        for (const OWOpener& o : r.rows)
            if (o.id == "tangle") return o.href;
        return NotOffered;
    };
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    t.Eq(offered(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, world, Member(true))),
         "https://tangle.onlyworlds.com/#/open/" + World, "a world's menu");
    for (const char* type : OWAddress::TypeWords) {
        const std::string want = std::string(type) == "character"
                                     ? "https://tangle.onlyworlds.com/#/open/" + World + "/element/" + Element
                                     : NotOffered;
        t.Eq(offered(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), Member(true))), want, type);
    }
    OWJsonParseResult hidden =
        OWJson::Parse("{\"id\": \"" + Element + "\", \"type\": \"character\", \"name\": \"Ana\", \"hidden\": true}");
    OWOpenersOptions options;
    options.element = &hidden.value;
    t.Eq(offered(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf("character"), Member(true), options)),
         NotOffered, "a hidden Character");
    OWOpenerSurface pub;
    pub.audience = OWOpeners::Public;
    OWOpenersResult visitor = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf("character"), pub);
    // The list's order: Tangle, open to the public since the list at 417b8be, then Subs (the list at 0a7539c), whose
    // Characters of a public world are open since 602fc32, then the mapper (the list at aa00969), which opens a public world with none, so its row is
    // live, then the Parlor (the list at 56f7b5c), which needs an account even for a public world.
    std::vector<std::string> tail;
    for (const OWOpener& o : visitor.rows)
        if (o.id == "tangle" || o.id == "subs" || o.id == "mapper" || o.id == "parlor")
            tail.push_back(o.id + (o.state.value_or("") == OWOpeners::NeedsAnAccount ? ": needs" : ": open"));
    t.Ok(visitor.ok && visitor.rows.size() >= 4 && visitor.rows[visitor.rows.size() - 4].id == "tangle" &&
             tail == std::vector<std::string>{"tangle: open", "subs: open", "mapper: open", "parlor: needs"},
         "the public's Character menu: Tangle open, then Subs open, the mapper, then the Parlor, last");
}

// Windrose (the list at 626e166), a map of the two worlds it carries: it opens a world and an element of either, needs
// nothing, skips rooms, hidden and proposed elements, and is on no other world's menu, a member's or the public's.
OW_TEST(openers_the_baked_list_offers_windrose_on_its_two_worlds_only) {
    const std::string sikelia = "49501a68-179b-4a3c-8eaf-7f46f73d5fd2";
    const OWTool* windrose = nullptr;
    for (const OWTool& x : OWTools::All())
        if (x.id == "windrose") windrose = &x;
    t.Ok(windrose && windrose->rung == "listed" && windrose->client == std::optional<std::string>("windrose"),
         "Windrose: listed, its client name windrose");
    if (!windrose || !windrose->open) {
        t.Fail("Windrose has an open");
        return;
    }
    t.Ok(!windrose->open->needs, "it needs nothing");
    t.Ok(windrose->open->element_skips == std::vector<std::string>{"room", "hidden", "proposed"}, "its skips");
    t.Ok(windrose->open->worlds == std::optional<std::vector<std::string>>(
                                       std::vector<std::string>{sikelia, "0695db52-5433-7332-8000-db7fe10da375"}),
         "its two worlds");
    OWOpenerSurface pub;
    pub.audience = OWOpeners::Public;
    auto row = [](const OWOpenersResult& r) -> const OWOpener* {
        for (const OWOpener& o : r.rows)
            if (o.id == "windrose") return &o;
        return nullptr;
    };
    OWAddressParts own;
    own.form = OWAddress::Human;
    own.world = sikelia;
    OWAddressParts own_element = own;
    own_element.type = "character";
    own_element.id = Element;
    for (const OWOpenerSurface& s : {Member(true), pub}) {
        const OWOpenersResult w = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, own, s);
        const OWOpener* r = row(w);
        t.Ok(r && r->href == "https://windrose.onlyworlds.com/?world=" + sikelia && !r->state,
             s.audience + ": its world's link, live");
        const OWOpenersResult e = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, own_element, s);
        r = row(e);
        t.Ok(r && r->href == "https://windrose.onlyworlds.com/?world=" + sikelia + "&element=" + Element,
             s.audience + ": its element's link");
    }
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    t.Ok(!row(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, world, Member(true))), "another world: a member's menu");
    t.Ok(!row(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, world, pub)), "another world: the public's menu");
    for (const char* type : OWAddress::TypeWords) {
        t.Ok(!row(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), Member(true))),
             std::string("another world: a member's ") + type + " menu");
        t.Ok(!row(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), pub)),
             std::string("another world: the public's ") + type + " menu");
    }
    OWOpenerSurface here = pub;
    here.tool = "windrose";
    const OWOpenersResult mine = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, own, here);
    const OWOpener* r = row(mine);
    t.Ok(r && r->state == std::optional<std::string>(OWOpeners::YouAreHere), "Windrose's own menu: You are here");
    // Since the list at c49b245 both links end in &from={from}: filled with the surface's own tool, removed without one
    // (the links above).
    OWOpenerSurface atlas = pub;
    atlas.tool = "atlas";
    const OWOpenersResult from_world = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, own, atlas);
    r = row(from_world);
    t.Eq(r ? r->href : std::string("<no row>"), "https://windrose.onlyworlds.com/?world=" + sikelia + "&from=atlas",
         "Atlas's menu: the world's link names Atlas");
    const OWOpenersResult from_element = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, own_element, atlas);
    r = row(from_element);
    t.Eq(r ? r->href : std::string("<no row>"),
         "https://windrose.onlyworlds.com/?world=" + sikelia + "&element=" + Element + "&from=atlas",
         "Atlas's menu: the element's link names Atlas");
}

// The OnlyWorlds mapper (the list at aa00969): a world door and an element door, needs an account but opens a public
// world with none, and its element_types is null, so it is offered on every type, its href naming the type; its door
// skips an element in map space (a Map, a Pin or a Marker held as served), and a Zone is content, so it is offered on
// one. The public's row is live.
OW_TEST(openers_the_baked_list_offers_the_mapper_on_every_element) {
    const OWTool* mapper = nullptr;
    for (const OWTool& x : OWTools::All())
        if (x.id == "mapper") mapper = &x;
    t.Ok(mapper && mapper->rung == "listed" && mapper->client && *mapper->client == "mapper" && mapper->open &&
             mapper->open->world && mapper->open->element,
         "the mapper is listed, client mapper, with a world door and an element door");
    if (!mapper || !mapper->open) return;
    t.Ok(mapper->open->needs && *mapper->open->needs == "account", "it needs an account");
    t.Ok(!mapper->open->element_types, "its element_types is null: every type");
    t.Ok(mapper->open->element_skips == std::vector<std::string>{"map_space"}, "skipping an element in map space");
    t.Ok(mapper->open->opens_public, "it opens a public world with no account");
    auto offered = [](const OWOpenersResult& r) {
        for (const OWOpener& o : r.rows)
            if (o.id == "mapper") return o.href;
        return NotOffered;
    };
    const std::string site = "https://maps.onlyworlds.com/?world=" + World;
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    t.Eq(offered(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, world, Member(true))), site, "a world's menu");
    OWOpenerSurface pub;
    pub.audience = OWOpeners::Public;
    for (const char* type : OWAddress::TypeWords) {
        const std::string want = site + "&type=" + type + "&element=" + Element;
        t.Eq(offered(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), Member(true))), want,
             std::string("a member's ") + type + " menu");
        OWOpenersResult visitor = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), pub);
        const OWOpener* row = nullptr;
        for (const OWOpener& o : visitor.rows)
            if (o.id == "mapper") row = &o;
        t.Ok(row && row->href == want && !row->state, std::string("the public's ") + type + " menu, live");
    }
    for (const char* type : {"map", "pin", "marker", "zone"}) {
        OWJsonParseResult held =
            OWJson::Parse("{\"id\": \"" + Element + "\", \"type\": \"" + type + "\", \"name\": \"Held\"}");
        OWOpenersOptions options;
        options.element = &held.value;
        const std::string want = std::string(type) == "zone" ? site + "&type=zone&element=" + Element : NotOffered;
        t.Eq(offered(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), Member(true), options)),
             want, std::string("a ") + type + " held as served");
    }
}

// OnlyWorlds Parlor (the list at 56f7b5c), a chat room inside a world: a world door and no element door, needs an
// account and opens no public world, so the public's row says it needs one; it skips nothing, so on an element of any
// type its row is the world's link, saying "Opens the world" to a member.
OW_TEST(openers_the_baked_list_offers_the_parlor_on_a_world_and_on_an_element_as_the_world) {
    const OWTool* parlor = nullptr;
    for (const OWTool& x : OWTools::All())
        if (x.id == "parlor") parlor = &x;
    t.Ok(parlor && parlor->name == "OnlyWorlds Parlor" && parlor->url == "https://parlor.onlyworlds.com" &&
             parlor->rung == "listed" && parlor->client && *parlor->client == "parlor" && parlor->open,
         "the Parlor is listed, client parlor, with a door");
    if (!parlor || !parlor->open) return;
    t.Ok(parlor->open->world && *parlor->open->world == "https://parlor.onlyworlds.com/#/w/{world}", "its world door");
    t.Ok(!parlor->open->element, "no element door");
    t.Ok(parlor->open->needs && *parlor->open->needs == "account", "it needs an account");
    t.Ok(parlor->open->element_skips.empty(), "it skips nothing");
    t.Ok(!parlor->open->element_types, "its element_types is null");
    t.Ok(!parlor->open->opens_public, "a public world still needs an account");
    auto row = [](const OWOpenersResult& r) -> std::string {
        for (const OWOpener& o : r.rows)
            if (o.id == "parlor") return o.href + " | " + o.state.value_or("");
        return NotOffered;
    };
    const std::string href = "https://parlor.onlyworlds.com/#/w/" + World;
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    OWOpenerSurface pub;
    pub.audience = OWOpeners::Public;
    t.Eq(row(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, world, Member(true))), href + " | ",
         "a member's world menu, live");
    t.Eq(row(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, world, pub)),
         href + " | " + OWOpeners::NeedsAnAccount, "the public's world menu");
    for (const char* type : OWAddress::TypeWords) {
        t.Eq(row(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), Member(true))),
             href + " | " + OWOpeners::OpensTheWorld, std::string("a member's ") + type + " menu");
        t.Eq(row(OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), pub)),
             href + " | " + OWOpeners::NeedsAnAccount, std::string("the public's ") + type + " menu");
    }
}

OW_TEST(openers_the_elements_own_id_is_read_as_written_the_addresss_in_either_case) {
    // The address profile's rule for the same id at the openers' check: the address's id is read in either case and
    // taken in lowercase, the given element's own id is read as written. An element held in lowercase is the address's
    // element whatever the address's case; one held in upper case is one no address can name, so its menu has no rows,
    // whatever the address's case (the packages' release of serial 123: npm 4.161.0, Python 0.122.0), and that is no
    // refusal.
    auto upper = [](std::string s) {
        for (char& c : s)
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        return s;
    };
    struct Cell {
        bool element_upper, address_upper, same;
    };
    for (const Cell& c : {Cell{false, false, true}, Cell{false, true, true}, Cell{true, false, false}, Cell{true, true, false}}) {
        const std::string label = std::string("element ") + (c.element_upper ? "upper" : "lower") + ", address " +
                                  (c.address_upper ? "upper" : "lower");
        OWJsonParseResult held = OWJson::Parse("{\"id\": \"" + (c.element_upper ? upper(Element) : Element) +
                                               "\", \"type\": \"character\", \"name\": \"The element\"}");
        OWOpenersOptions options;
        options.element = &held.value;
        OWAddressParts address = ElementOf("character");
        if (c.address_upper) address.id = upper(Element);
        OWOpenersResult r = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, address, Member(true), options);
        if (c.same)
            t.Ok(r.ok && !r.rows.empty(), label + ": the address's element, its rows");
        else
            t.Ok(r.ok && r.rows.empty() && r.message.empty(),
                 label + ": no address can name it, no rows and no refusal (got " + std::to_string(r.rows.size()) +
                     " rows, '" + r.message + "')");
    }
}

// The order of the held-upper answer: an id that differs by more than case is still the caller's mistake, and the empty
// answer comes after every row has been read, so a tools row that is not one is left out and heard for a held-upper
// element too, through either door (the typed one and the JSON one). Kills an early return of no rows at the element's
// check.
OW_TEST(openers_a_held_upper_element_answers_no_rows_only_after_every_other_check) {
    auto upper = [](std::string s) {
        for (char& c : s)
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        return s;
    };
    auto held = [](const std::string& id) {
        return OWJson::Parse("{\"id\": \"" + id + "\", \"type\": \"character\", \"name\": \"The element\"}").value;
    };
    const OWJsonValue upper_element = held(upper(Element));
    OWOpenersOptions options;
    options.element = &upper_element;
    // Past case: still refused.
    std::string other = Element;
    other.back() = other.back() == 'a' ? 'b' : 'a';
    const OWJsonValue other_element = held(other);
    OWOpenersOptions past;
    past.element = &other_element;
    OWOpenersResult p = OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf("character"), Member(true), past);
    t.Ok(!p.ok && p.message.find("its id differs") != std::string::npos, "an id that differs past case: refused (" + p.message + ")");
    // A tools row that is not one: heard before the empty answer.
    OWTool bad;
    bad.id = "kite";
    bad.name = "Kite";
    bad.url = "https://kite.example";
    bad.rung = "listed";
    bad.open = OWToolOpen{std::string("https://kite.example/{world}"), std::nullopt, std::string("nope")};
    std::vector<OWOpenerSkip> heard;
    options.on_skip = [&heard](const OWOpenerSkip& s) { heard.push_back(s); };
    OWOpenersResult r = OWOpeners::OpenersFor({bad}, OWOpeners::Element, ElementOf("character"), Member(true), options);
    t.Ok(r.ok && r.rows.empty(), "a bad tools row, a held-upper element: no rows, no refusal ('" + r.message + "')");
    t.Ok(heard.size() == 1 && heard[0].id == std::optional<std::string>("kite") && heard[0].index == 0 &&
             heard[0].reason.find("open.needs") != std::string::npos,
         "a bad tools row, a held-upper element: the row heard");
    // The JSON door: the same two answers.
    OWJsonParseResult address = OWJson::Parse("{\"form\": \"human\", \"world\": \"" + World +
                                              "\", \"type\": \"character\", \"id\": \"" + Element + "\"}");
    OWJsonParseResult surface = OWJson::Parse("{\"audience\": \"member\", \"signed_in\": true}");
    OWJsonValue opts = OWJsonValue::Object();
    opts.Set("element", upper_element);
    OWJsonParseResult good = OWJson::Parse(
        "[{\"id\": \"kite\", \"name\": \"Kite\", \"rung\": \"listed\", \"open\": {\"world\": \"https://kite.example/{world}\", "
        "\"element\": \"https://kite.example/{world}/{id}\", \"needs\": null}}]");
    OWOpenersResult j = OWOpeners::OpenersForJson(good.value, OWOpeners::Element, address.value, surface.value, &opts);
    t.Ok(j.ok && j.rows.empty() && j.message.empty(), "the JSON door, a held-upper element: no rows, no refusal ('" + j.message + "')");
    OWJsonParseResult nope = OWJson::Parse(
        "[{\"id\": \"kite\", \"name\": \"Kite\", \"rung\": \"listed\", \"open\": {\"world\": \"https://kite.example/{world}\", "
        "\"needs\": \"nope\"}}]");
    std::vector<OWOpenerSkip> jheard;
    OWOpenersResult jn = OWOpeners::OpenersForJson(nope.value, OWOpeners::Element, address.value, surface.value, &opts,
                                                   [&jheard](const OWOpenerSkip& s) { jheard.push_back(s); });
    t.Ok(jn.ok && jn.rows.empty(), "the JSON door, a bad tools row, a held-upper element: no rows, no refusal ('" + jn.message + "')");
    t.Ok(jheard.size() == 1 && jheard[0].index == 0 && jheard[0].reason.find("open.needs") != std::string::npos,
         "the JSON door, a bad tools row, a held-upper element: the row heard");
}

// The same order with a good tools row first and a bad one behind it: the good row gives a row, then the bad one is
// still heard, at its place, for a held-upper element, through either door. Kills an answer of no rows given between
// one tools row and the next (a single bad row is heard before any row is made, so it cannot).
OW_TEST(openers_a_held_upper_element_hears_a_bad_tools_row_behind_a_good_one) {
    std::string upper = Element;
    for (char& c : upper)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    const OWJsonValue element =
        OWJson::Parse("{\"id\": \"" + upper + "\", \"type\": \"character\", \"name\": \"The element\"}").value;
    OWOpenersOptions options;
    options.element = &element;
    OWTool bad;
    bad.id = "bad";
    bad.name = "Bad";
    bad.url = "https://bad.example";
    bad.rung = "listed";
    bad.open = OWToolOpen{std::string("https://bad.example/{world}"), std::nullopt, std::string("nope")};
    OWOpenersResult good_alone =
        OWOpeners::OpenersFor({Kite(std::nullopt)}, OWOpeners::Element, ElementOf("character"), Member(true), options);
    t.Ok(good_alone.ok && good_alone.rows.empty(), "the good row alone, a held-upper element: no rows ('" + good_alone.message + "')");
    std::vector<OWOpenerSkip> heard;
    options.on_skip = [&heard](const OWOpenerSkip& s) { heard.push_back(s); };
    OWOpenersResult r =
        OWOpeners::OpenersFor({Kite(std::nullopt), bad}, OWOpeners::Element, ElementOf("character"), Member(true), options);
    t.Ok(r.ok && r.rows.empty(), "a good row, then a bad one, a held-upper element: no rows ('" + r.message + "')");
    t.Ok(heard.size() == 1 && heard[0].id == std::optional<std::string>("bad") && heard[0].index == 1 &&
             heard[0].reason.find("open.needs") != std::string::npos,
         "a good row, then a bad one, a held-upper element: the bad row heard at its place");
    OWJsonParseResult address = OWJson::Parse("{\"form\": \"human\", \"world\": \"" + World +
                                              "\", \"type\": \"character\", \"id\": \"" + Element + "\"}");
    OWJsonParseResult surface = OWJson::Parse("{\"audience\": \"member\", \"signed_in\": true}");
    OWJsonValue opts = OWJsonValue::Object();
    opts.Set("element", element);
    OWJsonParseResult tools = OWJson::Parse(
        "[{\"id\": \"kite\", \"name\": \"Kite\", \"rung\": \"listed\", \"open\": {\"world\": \"https://kite.example/{world}\", "
        "\"element\": \"https://kite.example/{world}/{id}\", \"needs\": null}}, "
        "{\"id\": \"bad\", \"name\": \"Bad\", \"rung\": \"listed\", \"open\": {\"world\": \"https://bad.example/{world}\", "
        "\"needs\": \"nope\"}}]");
    std::vector<OWOpenerSkip> jheard;
    OWOpenersResult j = OWOpeners::OpenersForJson(tools.value, OWOpeners::Element, address.value, surface.value, &opts,
                                                  [&jheard](const OWOpenerSkip& s) { jheard.push_back(s); });
    t.Ok(j.ok && j.rows.empty(), "the JSON door, a good row then a bad one, a held-upper element: no rows ('" + j.message + "')");
    t.Ok(jheard.size() == 1 && jheard[0].id == std::optional<std::string>("bad") && jheard[0].index == 1 &&
             jheard[0].reason.find("open.needs") != std::string::npos,
         "the JSON door, a good row then a bad one, a held-upper element: the bad row heard at its place");
}

// -- worlds beside the fixture ------------------------------------------------------------------------------------------

// A row built in code with worlds gives the rows the JSON door gives for the same row, on a listed world and on
// another; an id that is not one is left out through either door, a world id with a final newline included (a pattern
// whose end matches before a final newline would let it through), and an upper-case id the address would match.
OW_TEST(openers_worlds_a_row_built_in_code_gives_the_json_doors_rows_and_an_id_with_a_final_newline_is_left_out) {
    const std::string other = "0199c3a1-7b2e-7c3d-8e4f-5a6b7c8d9e3c";
    auto kite = [](std::optional<std::vector<std::string>> worlds) {
        OWTool x = Kite(std::nullopt);
        x.open->worlds = std::move(worlds);
        return x;
    };
    auto at = [](const std::string& w) {
        OWAddressParts p;
        p.form = OWAddress::Human;
        p.world = w;
        return p;
    };
    auto json = [&](const std::string& worlds, const std::string& w, const OWOpenerSkipHandler& on_skip = nullptr) {
        OWJsonParseResult tools = OWJson::Parse(
            "[{\"id\": \"kite\", \"name\": \"Kite\", \"url\": \"https://kite.example\", \"client\": \"kite\", \"rung\": "
            "\"listed\", \"open\": {\"world\": \"https://kite.example/{world}\", \"element\": "
            "\"https://kite.example/{world}/{id}\", \"needs\": null, \"worlds\": " + worlds + "}}]");
        OWJsonParseResult address = OWJson::Parse("{\"form\": \"human\", \"world\": \"" + w + "\"}");
        OWJsonParseResult surface = OWJson::Parse("{\"audience\": \"member\", \"signed_in\": true}");
        return OWOpeners::OpenersForJson(tools.value, OWOpeners::World, address.value, surface.value, nullptr, on_skip);
    };
    const std::vector<std::string> listed{World};
    for (const std::string& w : {World, other}) {
        OWOpenersResult typed = OWOpeners::OpenersFor({kite(listed)}, OWOpeners::World, at(w), Member(true));
        OWOpenersResult j = json("[\"" + World + "\"]", w);
        t.Ok(typed.ok && j.ok, w + ": both read (" + typed.message + j.message + ")");
        t.Eq(Ids(typed).size(), size_t(w == World ? 2 : 1), w + ": Kite only on the world it lists");
        t.Ok(Ids(typed) == Ids(j), w + ": the same rows through either door");
    }
    OWOpenersResult any = OWOpeners::OpenersFor({kite(std::nullopt)}, OWOpeners::World, at(other), Member(true));
    t.Eq(Ids(any).size(), size_t(2), "no worlds: Kite on any world");
    std::string upper = World;
    for (char& c : upper)
        if (c >= 'a' && c <= 'f') c = char(c - 'a' + 'A');
    for (const std::string& bad : {World + "\n", upper, World + " ", std::string(World, 0, 35)}) {
        OWOpenerSkip typed = LeftOut(t, {kite(std::vector<std::string>{bad})}, OWOpeners::World, at(World), Member(true),
                                     OWJson::Quote(bad) + ", built in code");
        t.Ok(typed.reason.find("tool kite: open.worlds") != std::string::npos,
             OWJson::Quote(bad) + ", built in code: left out (" + typed.reason + ")");
        std::vector<OWOpenerSkip> heard;
        OWOpenersResult j = json("[" + OWJson::Quote(bad) + "]", World, [&heard](const OWOpenerSkip& s) { heard.push_back(s); });
        t.Ok(j.ok && Ids(j) == std::vector<std::string>{"onlyworlds"} && heard.size() == 1 &&
                 heard[0].reason.find("tool kite: open.worlds") != std::string::npos,
             OWJson::Quote(bad) + ", through JSON: left out (" + j.message + ")");
    }
    OWOpenerSkip empty = LeftOut(t, {kite(std::vector<std::string>{})}, OWOpeners::World, at(World), Member(true), "an empty list");
    t.Ok(empty.reason.find("tool kite: open.worlds") != std::string::npos, "an empty list: left out");
}

// -- a row left out, beside the fixture ---------------------------------------------------------------------------------

namespace {

// What the standard error stream receives while f runs: the core's line when no on_skip is given.
template <typename F>
std::string Stderr(F f) {
    const std::string path = P().tmp + "/openers-stderr.txt";
    std::filesystem::create_directories(P().tmp);
    std::fflush(stderr);
    const int saved = _dup(_fileno(stderr));
    FILE* file = nullptr;
    if (fopen_s(&file, path.c_str(), "wb") != 0) file = nullptr;
    if (!file || saved < 0) return "(stderr could not be captured)";
    _dup2(_fileno(file), _fileno(stderr));
    f();
    std::fflush(stderr);
    _dup2(saved, _fileno(stderr));
    _close(saved);
    std::fclose(file);
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    std::filesystem::remove(path);
    return text;
}

OWJsonValue Parsed(const std::string& text) { return OWJson::Parse(text).value; }

}  // namespace

// With no on_skip, a call that leaves rows out writes one line on stderr naming each (its id, or #index) and why; a
// call that leaves nothing out writes nothing; with on_skip stderr hears nothing and the handler hears each row once,
// in the list's order, before the call returns. Kills: a line per row; a line on a clean call; a line beside a handler.
OW_TEST(openers_a_bad_row_with_no_handler_is_one_stderr_line_per_call_naming_every_row_left_out) {
    const OWJsonValue tools = Parsed(
        "[null, {\"id\": \"heron\", \"name\": \"Heron\", \"rung\": \"listed\", \"open\": {\"world\": "
        "\"https://heron.example/{world}\", \"element\": null, \"needs\": null}}, {\"id\": \"skiff\", \"name\": \"Skiff\", "
        "\"rung\": \"listed\", \"open\": {\"world\": \"javascript:x//{world}\", \"element\": null, \"needs\": null}}]");
    const OWJsonValue address = Parsed("{\"form\": \"human\", \"world\": \"" + World + "\"}");
    const OWJsonValue surface = Parsed("{\"audience\": \"member\"}");
    OWOpenersResult r;
    const std::string once = Stderr([&] { r = OWOpeners::OpenersForJson(tools, OWOpeners::World, address, surface); });
    t.Ok(Ids(r) == std::vector<std::string>{"onlyworlds", "heron"}, "the rest of the menu");
    t.Eq(once, std::string("OpenersFor: left out tools rows (on_skip takes them): #0 (each tools row is an object with an id "
                           "and a name); skiff (tool skiff: open.world is a javascript: link, which opens no app)\n"),
         "one line naming both");
    const std::string twice = Stderr([&] {
        OWOpeners::OpenersForJson(tools, OWOpeners::World, address, surface);
        OWOpeners::OpenersForJson(tools, OWOpeners::World, address, surface);
    });
    t.Eq(size_t(std::count(twice.begin(), twice.end(), '\n')), size_t(2), "one line per call");
    const std::string clean = Stderr([&] { OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, OWAddressParts{OWAddress::Human, World}, Member(true)); });
    t.Eq(clean, std::string(), "no line for a call that leaves nothing out");
    std::vector<OWOpenerSkip> heard;
    OWOpenersResult handled;
    const std::string beside = Stderr([&] {
        handled = OWOpeners::OpenersForJson(tools, OWOpeners::World, address, surface, nullptr,
                                            [&heard](const OWOpenerSkip& s) { heard.push_back(s); });
    });
    t.Eq(beside, std::string(), "no line beside a handler");
    t.Ok(Ids(handled) == std::vector<std::string>{"onlyworlds", "heron"}, "the rest of the menu, with a handler");
    t.Ok(heard.size() == 2 && !heard[0].id && heard[0].index == 0 && heard[1].id == std::optional<std::string>("skiff") &&
             heard[1].index == 2,
         "each row once, in order, at its place");
}

// Through the JSON door a row the JSON cannot be read as keeps its place, its string id kept: a later row is heard at its
// own index, never one moved up. Kills a reader that drops the row before the menu reads the rest.
OW_TEST(openers_a_row_the_json_cannot_be_read_as_keeps_its_place) {
    const OWJsonValue tools = Parsed(
        "[7, {\"id\": \"flint\", \"name\": \"Flint\", \"rung\": \"listed\", \"open\": {\"world\": 7}}, "
        "{\"id\": \"heron\", \"name\": \"Heron\", \"rung\": \"listed\", \"open\": {\"world\": \"https://heron.example/{world}\"}}, "
        "{\"id\": \"gap\", \"name\": \"Gap\", \"rung\": \"listed\", \"open\": {\"world\": \" https://gap.example/{world}\"}}]");
    std::vector<OWOpenerSkip> heard;
    OWOpenersResult r = OWOpeners::OpenersForJson(tools, OWOpeners::World, Parsed("{\"form\": \"human\", \"world\": \"" + World + "\"}"),
                                                  Parsed("{\"audience\": \"member\"}"), nullptr,
                                                  [&heard](const OWOpenerSkip& s) { heard.push_back(s); });
    t.Ok(Ids(r) == std::vector<std::string>{"onlyworlds", "heron"}, "the rest of the menu: " + r.message);
    t.Eq(heard.size(), size_t(3), "three rows left out");
    if (heard.size() != 3) return;
    t.Ok(!heard[0].id && heard[0].index == 0, "a number: no id, place 0");
    t.Eq(heard[0].reason, std::string("each tools row is an object with an id and a name"), "a number: why");
    t.Ok(heard[1].id == std::optional<std::string>("flint") && heard[1].index == 1, "flint: its id, place 1");
    t.Eq(heard[1].reason, std::string("tool flint: open.world is a link template or null"), "flint: why");
    t.Ok(heard[2].id == std::optional<std::string>("gap") && heard[2].index == 3, "gap: its id, place 3");
    t.Eq(heard[2].reason, std::string("tool gap: open.world begins with its scheme"), "gap: why");
}

// A tools that is not an array is still the caller's mistake, refused by name: no menu, no skip.
OW_TEST(openers_a_tools_that_is_not_an_array_is_still_refused) {
    std::vector<OWOpenerSkip> heard;
    for (const char* v : {"{\"tools\": []}", "null", "\"tools\""}) {
        OWOpenersResult r = OWOpeners::OpenersForJson(Parsed(v), OWOpeners::World, Parsed("{\"form\": \"human\", \"world\": \"" + World + "\"}"),
                                                      Parsed("{\"audience\": \"member\"}"), nullptr,
                                                      [&heard](const OWOpenerSkip& s) { heard.push_back(s); });
        t.Ok(!r.ok && r.rows.empty() && r.message.find("tools is the tools list's rows") != std::string::npos,
             std::string(v) + ": refused (" + r.message + ")");
    }
    t.Eq(heard.size(), size_t(0), "no skip");
}

// The baked list leaves out no row: on a world, its public page and an element of three kinds.
OW_TEST(openers_the_baked_list_leaves_out_no_row) {
    std::vector<OWOpenerSkip> heard;
    OWOpenersOptions options;
    options.on_skip = [&heard](const OWOpenerSkip& s) { heard.push_back(s); };
    OWAddressParts world;
    world.form = OWAddress::Human;
    world.world = World;
    OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, world, Member(true), options);
    OWOpenerSurface visitor;
    visitor.audience = OWOpeners::Public;
    OWOpeners::OpenersFor(OWTools::All(), OWOpeners::World, world, visitor, options);
    for (const char* type : {"character", "location", "map"})
        OWOpeners::OpenersFor(OWTools::All(), OWOpeners::Element, ElementOf(type), Member(true), options);
    t.Eq(heard.size(), size_t(0), "no row left out");
}
