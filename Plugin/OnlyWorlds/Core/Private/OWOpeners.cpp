// The Open with menu's rows (OWOpeners.h): the npm SDK's openersFor, line for line where the language lets it.

#include "OWOpeners.h"

#include "OWGraph.h"
#include "OWLens.h"
#include "OWMessage.h"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace OnlyWorlds {
namespace OWOpeners {

const char* const World = "world";
const char* const Element = "element";
const char* const Member = "member";
const char* const Public = "public";
const char* const YouAreHere = "You are here";
const char* const OpensInYourBrowser = "Opens in your browser";
const char* const NeedsTheWorldOnThisPhone = "Needs the world on this phone";
const char* const OpensTheWorld = "Opens the world";
const char* const NeedsAConnection = "Needs a connection";
const char* const NeedsAnAccount = "Needs an account";

std::string SignInFirst(std::string_view name) { return "Sign in to " + std::string(name) + " first"; }

const std::vector<std::string>& ElementMarks() {
    static const std::vector<std::string> marks = {"room", "hidden", "proposed", "map_space", "reading_aid"};
    return marks;
}

std::vector<std::string> MarksOf(const OWJsonValue& element) {
    std::vector<std::string> out;
    if (OWLens::IsRoomElement(element)) out.push_back("room");
    if (OWLens::IsHidden(element)) out.push_back("hidden");
    if (OWLens::IsProposed(element)) out.push_back("proposed");
    const OWJsonValue* type = element.IsObject() ? element.Find("type") : nullptr;
    if (type && type->IsString()) {
        const std::vector<std::string>& space = OWGraph::MapSpaceTypes();
        if (std::find(space.begin(), space.end(), OWMessage::Fold(type->Text())) != space.end()) out.push_back("map_space");
    }
    if (OWLens::IsReadingAid(element)) out.push_back("reading_aid");
    return out;
}

namespace {

const char* const SiteId = "onlyworlds";
const char* const SiteName = "onlyworlds.com";
const char* const Listed = "listed";
const char* const Account = "account";
const char* const Device = "device";
const char* const AddressKeys[] = {"form", "world", "type", "id", "lens", "moment", "world_is_slug", "canonical"};
const char* const SurfaceKeys[] = {"tool", "audience", "signed_in", "browser", "phone", "online"};

OWOpenersResult Mistake(const std::string& what) {
    OWOpenersResult r;
    r.message = "OpenersFor: " + what;
    return r;
}

template <size_t N>
bool OneOf(const std::string& key, const char* const (&keys)[N]) {
    for (const char* k : keys)
        if (key == k) return true;
    return false;
}

template <size_t N>
std::string Joined(const char* const (&keys)[N]) {
    std::string out;
    for (const char* k : keys) out += (out.empty() ? "" : ", ") + std::string(k);
    return out;
}

std::string Quoted(std::string_view s) { return OWJson::Quote(s); }

// A JSON scalar on one line, for a message (Stringify ends in a newline); an array or an object by its kind.
std::string Show(const OWJsonValue& v) {
    if (v.IsArray()) return "an array";
    if (v.IsObject()) return "an object";
    std::string s = OWJson::Stringify(v);
    while (!s.empty() && s.back() == '\n') s.pop_back();
    return s;
}

std::string AsciiLower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return s;
}

bool IsKind(std::string_view kind) { return kind == World || kind == Element; }

// A web address: http: or https: at the start, in any case (the npm SDK's /^https?:/i). A link with no scheme, or one
// that opens an app (vault://), is not one.
bool IsWeb(std::string_view href) {
    auto starts = [&](std::string_view scheme) {
        if (href.size() < scheme.size()) return false;
        for (size_t i = 0; i < scheme.size(); ++i) {
            char c = href[i];
            if (c >= 'A' && c <= 'Z') c = char(c + 32);
            if (c != scheme[i]) return false;
        }
        return true;
    };
    return starts("http:") || starts("https:");
}

// Each {world}, {type} and {id} in one pass; any other brace is kept as written.
std::string Fill(const std::string& tpl, const std::string& world, const std::string& type, const std::string& id) {
    std::string out;
    for (size_t i = 0; i < tpl.size();) {
        if (tpl[i] == '{') {
            const std::pair<const char*, const std::string*> names[] = {{"{world}", &world}, {"{type}", &type}, {"{id}", &id}};
            bool hit = false;
            for (const auto& [name, value] : names) {
                std::string_view n(name);
                if (tpl.compare(i, n.size(), n) == 0) {
                    out += *value;
                    i += n.size();
                    hit = true;
                    break;
                }
            }
            if (hit) continue;
        }
        out.push_back(tpl[i++]);
    }
    return out;
}

const std::string_view From = "{from}";

// Where tpl's {from} parameter is, the npm SDK's FROM_PARAM, /([?&])[A-Za-z0-9_.-]+=\{from\}(?=[&#]|$)/: the first
// {from} that is a query parameter's whole value, [start, end) from its separator to the end of {from}. None: start is
// npos.
struct FromParam {
    size_t start = std::string::npos;
    size_t end = std::string::npos;
};

FromParam FindFromParam(const std::string& tpl) {
    auto name = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
               c == '-';
    };
    for (size_t at = tpl.find(From); at != std::string::npos; at = tpl.find(From, at + 1)) {
        const size_t end = at + From.size();
        if (end < tpl.size() && tpl[end] != '&' && tpl[end] != '#') continue;
        if (at == 0 || tpl[at - 1] != '=') continue;
        // The name: one or more name characters, back to the separator before them (a separator is no name character,
        // so the leftmost match starts right before the longest run).
        size_t i = at - 1;
        while (i > 0 && name(tpl[i - 1])) --i;
        if (i == at - 1 || i == 0 || (tpl[i - 1] != '?' && tpl[i - 1] != '&')) continue;
        return {i - 1, end};
    }
    return {};
}

// How many times {from} stands in tpl.
size_t FromCount(const std::string& tpl) {
    size_t n = 0;
    for (size_t at = tpl.find(From); at != std::string::npos; at = tpl.find(From, at + From.size())) ++n;
    return n;
}

// The tool's client name percent-encoded: A-Z a-z 0-9 - . _ ~ stay, every other byte (UTF-8) is %XX.
std::string EncodeFrom(const std::string& tool) {
    static const char* const hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : tool) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
            c == '_' || c == '~') {
            out.push_back(char(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

// A template's {from} parameter filled with tool, or, when tool is absent or empty, removed with the separator before
// it, a & it leaves first or a ? it leaves dangling mended: the npm SDK's fillFrom. A template without one as is.
std::string FillFrom(const std::string& tpl, const std::optional<std::string>& tool) {
    const FromParam m = FindFromParam(tpl);
    if (m.start == std::string::npos) return tpl;
    const std::string before = tpl.substr(0, m.start);
    const std::string after = tpl.substr(m.end);
    if (tool && !tool->empty())
        return before + tpl.substr(m.start, m.end - m.start - From.size()) + EncodeFrom(*tool) + after;
    if (tpl[m.start] == '?') return !after.empty() && after[0] == '&' ? before + "?" + after.substr(1) : before + after;
    const bool dangling = !before.empty() && before.back() == '?';
    if (dangling && (after.empty() || after[0] == '#')) return before.substr(0, before.size() - 1) + after;
    if (dangling && after[0] == '&') return before + after.substr(1);
    return before + after;
}

// Schemes that open no app: a row whose link used one would run what it carries when pressed.
const char* const NoApp[] = {"javascript", "data", "vbscript", "file", "blob", "about"};

// A link template begins with its scheme (the npm SDK's /^([A-Za-z][A-Za-z0-9+.-]*):/; a browser drops leading spaces
// before reading one), and a scheme that opens no app is a row that is not one, in any case: the npm SDK's templateOf.
// What is wrong with it, or "" (none is none).
std::string TemplateFault(const std::string& row, const char* key, const std::optional<std::string>& tpl) {
    if (!tpl) return std::string();
    const std::string& s = *tpl;
    auto letter = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
    auto more = [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '+' || c == '.' || c == '-'; };
    size_t n = 0;
    if (!s.empty() && letter(s[0]))
        for (n = 1; n < s.size() && more(s[n]);) ++n;
    if (n == 0 || n >= s.size() || s[n] != ':') return "tool " + row + ": open." + key + " begins with its scheme";
    const std::string scheme = AsciiLower(s.substr(0, n));
    if (OneOf(scheme, NoApp)) return "tool " + row + ": open." + key + " is a " + scheme + ": link, which opens no app";
    // {from} only as a query parameter's whole value, once: the npm SDK's templateOf.
    const size_t froms = FromCount(s);
    if (froms > 1 || (froms == 1 && FindFromParam(s).start == std::string::npos))
        return "tool " + row + ": open." + key +
               " holds {from} only as a query parameter's whole value, once: ?NAME={from} or &NAME={from}, "
               "then &, # or the end";
    return std::string();
}

// What is wrong with an element_types that is not one: got is what the row holds, as written.
std::string TypesFault(const std::string& row, const std::string& got) {
    std::string words;
    for (const char* t : OWAddress::TypeWords) words += (words.empty() ? "" : ", ") + std::string(t);
    return "tool " + row + ": open.element_types is null or a non-empty list of distinct type words (" + words +
           "); got " + got;
}

// A list of words as JSON writes it, on one line.
std::string Words(const std::vector<std::string>& words) {
    std::string out;
    for (const std::string& w : words) out += (out.empty() ? "" : ", ") + Quoted(w);
    return "[" + out + "]";
}

// A world's id as keel serves it, in open.worlds: a UUID in lower case, 36 characters exactly (the npm SDK's
// /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/, whose end is the string's end: no final newline).
bool IsWorldId(const std::string& s) {
    if (s.size() != 36) return false;
    for (size_t k = 0; k < s.size(); ++k) {
        const char c = s[k];
        if (k == 8 || k == 13 || k == 18 || k == 23) {
            if (c != '-') return false;
        } else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

// What is wrong with a worlds that is not one: got is what the row holds, as written.
std::string WorldsFault(const std::string& row, const std::string& got) {
    return "tool " + row + ": open.worlds is null or a non-empty list of distinct world ids (UUIDs in lower case); got " +
           got;
}

bool IsTypeWord(const std::string& word) {
    for (const char* t : OWAddress::TypeWords)
        if (word == t) return true;
    return false;
}

// What is wrong with a tools row read whole, or "": the npm SDK's checks, in its order. Every row is read, a row that is
// not listed included, before the menu decides whether it offers it.
std::string RowFault(const OWTool& r) {
    if (!r.open) return std::string();
    const OWToolOpen& o = *r.open;
    if (std::string bad = TemplateFault(r.id, "world", o.world); !bad.empty()) return bad;
    if (std::string bad = TemplateFault(r.id, "element", o.element); !bad.empty()) return bad;
    if (o.needs && *o.needs != Account && *o.needs != Device)
        return "tool " + r.id + ": open.needs is 'account', 'device' or null; got " + Quoted(*o.needs);
    if (o.opens_public && !(o.needs && *o.needs == Account))
        return "tool " + r.id + ": open.opens_public is true only beside needs 'account'; got needs " +
               (o.needs ? Quoted(*o.needs) : std::string("null"));
    const std::vector<std::string>& words = ElementMarks();
    for (const std::string& s : o.element_skips)
        if (std::find(words.begin(), words.end(), s) == words.end()) {
            std::string list;
            for (const std::string& word : words) list += (list.empty() ? "" : ", ") + word;
            return "tool " + r.id + ": open.element_skips is a list of " + list + "; got " + Quoted(s);
        }
    if (!o.element && !o.element_skips.empty())
        return "tool " + r.id + ": open.element_skips names what an element door leaves out, and the row has none";
    // A list of the 22 type words, each once, or absent for every type; never an empty list.
    if (o.element_types) {
        const std::vector<std::string>& types = *o.element_types;
        bool fits = !types.empty();
        for (size_t k = 0; fits && k < types.size(); ++k)
            fits = IsTypeWord(types[k]) && std::find(types.begin(), types.begin() + k, types[k]) == types.begin() + k;
        if (!fits) return TypesFault(r.id, Words(types));
    }
    if (!o.element && o.element_types)
        return "tool " + r.id + ": open.element_types names what an element door opens, and the row has none";
    // A list of world ids, each once, or absent for any world; never an empty list.
    if (o.worlds) {
        const std::vector<std::string>& ids = *o.worlds;
        bool fits = !ids.empty();
        for (size_t k = 0; fits && k < ids.size(); ++k)
            fits = IsWorldId(ids[k]) && std::find(ids.begin(), ids.begin() + k, ids[k]) == ids.begin() + k;
        if (!fits) return WorldsFault(r.id, Words(ids));
    }
    return std::string();
}

// One tools row as the menu reads it, at its place in the list: the row, or (tool null) what the JSON reader found
// wrong with it and its string id, if it had one.
struct ReadRow {
    const OWTool* tool = nullptr;
    std::optional<std::string> id;
    std::string fault;
};

// Never silent: each row left out goes to the caller's handler, or, with none, one line on stderr.
void Report(const std::vector<OWOpenerSkip>& skipped, const OWOpenerSkipHandler& on_skip) {
    if (on_skip) {
        for (const OWOpenerSkip& s : skipped) on_skip(s);
        return;
    }
    if (skipped.empty()) return;
    std::string line = "OpenersFor: left out tools rows (on_skip takes them): ";
    for (size_t k = 0; k < skipped.size(); ++k) {
        const OWOpenerSkip& s = skipped[k];
        line += (k ? "; " : "") + (s.id ? *s.id : "#" + std::to_string(s.index)) + " (" + s.reason + ")";
    }
    line += "\n";
    std::fputs(line.c_str(), stderr);
    std::fflush(stderr);
}

// The rows, with the address, kind and audience already checked; a tools row that is not one is left out here, at its
// place in the list, as the npm SDK leaves it out, and handed to on_skip.
OWOpenersResult Rows(const std::vector<ReadRow>& tools, bool element, const std::string& page, const std::string& world,
                     const std::string& type, const std::string& id, const OWOpenerSurface& surface,
                     const std::vector<std::string>& marks, const OWOpenerSkipHandler& on_skip) {
    OWOpenersResult out;
    OWAddressParts site;
    site.form = OWAddress::Human;
    site.world = world;
    // With no connection a web link opens nothing, the site's own row included, whatever else it needs.
    auto offline = [&surface](const std::string& href) { return !surface.online && IsWeb(href); };
    const std::string site_href = element ? page : OWAddress::Write(site).address;
    std::optional<std::string> site_state;
    // The site itself as the surface (its tool `onlyworlds`): its own row is where the reader is.
    if (surface.tool && *surface.tool == SiteId) site_state = YouAreHere;
    else if (offline(site_href)) site_state = NeedsAConnection;
    out.rows.push_back({SiteId, SiteName, site_href, site_state});
    std::vector<OWOpenerSkip> skipped;
    for (size_t index = 0; index < tools.size(); ++index) {
        // A row's own fault leaves out that row only; the rest of the menu is answered.
        if (!tools[index].tool) {
            skipped.push_back({tools[index].id, index, tools[index].fault});
            continue;
        }
        const OWTool& r = *tools[index].tool;
        if (std::string fault = RowFault(r); !fault.empty()) {
            skipped.push_back({r.id, index, fault});
            continue;
        }
        if (!r.open) continue;
        const OWToolOpen& o = *r.open;
        if (r.rung != Listed) continue;
        // A tool that opens only the worlds it lists is no door on another world, nor on an element of one (the
        // address's world is already in lowercase).
        if (o.worlds && std::find(o.worlds->begin(), o.worlds->end(), world) == o.worlds->end()) continue;
        // The public is the signed-out reader: a visitor's device holds no world of this one's, so a row that needs the
        // device is not there; a row that needs an account is, and says so.
        const bool visitor = surface.audience == Public;
        if (visitor && o.needs && *o.needs == Device) continue;
        const std::optional<std::string>& tpl = element ? (o.element ? o.element : o.world) : o.world;
        if (!tpl) continue;
        // An element door that cannot open this element is no door (a row with skips has one: left out above).
        if (element && std::any_of(marks.begin(), marks.end(), [&](const std::string& m) {
                return std::find(o.element_skips.begin(), o.element_skips.end(), m) != o.element_skips.end();
            }))
            continue;
        // A tool that opens other kinds of element is no door for this one, and offers no world fallback either.
        if (element && o.element_types &&
            std::find(o.element_types->begin(), o.element_types->end(), type) == o.element_types->end())
            continue;
        // The first that holds. A word the row needs (it cannot open now) comes before "Opens the world" (it opens,
        // somewhere else), so a world door alone that needs a sign-in says the sign-in.
        std::optional<std::string> state;
        // What the row needs on this surface: a public page shows a public world, which a row that opens one opens with
        // nothing signed in.
        const bool account = o.needs && *o.needs == Account && !(visitor && o.opens_public);
        // {from} first, then {world}, {type} and {id}.
        const std::string href = Fill(FillFrom(*tpl, surface.tool), world, type, id);
        if (surface.tool && r.client && *r.client == *surface.tool) state = YouAreHere;
        else if (offline(href)) state = NeedsAConnection;
        else if (visitor && account) state = NeedsAnAccount;
        else if (account && !surface.browser) state = OpensInYourBrowser;
        else if (account && surface.signed_in == false) state = SignInFirst(r.name);
        else if (o.needs && *o.needs == Device && surface.phone) state = NeedsTheWorldOnThisPhone;
        else if (element && !o.element) state = OpensTheWorld;
        out.rows.push_back({r.id, r.name, href, state});
    }
    Report(skipped, on_skip);
    out.ok = true;
    return out;
}

// The address's checks are the writer's: the whole address in its own form (the site's when it has none), so a bad
// form, a slug, a bad type, id, moment or lens refuse as there. CheckAddress then writes the site's page.
std::optional<OWOpenersResult> CheckWhole(const OWAddressWritten& written) {
    if (written.ok) return std::nullopt;
    OWOpenersResult r;
    r.reason = written.reason;
    r.message = written.message;
    return r;
}

std::optional<OWOpenersResult> CheckWhole(OWAddressParts whole) {
    if (whole.form.empty()) whole.form = OWAddress::Human;
    return CheckWhole(OWAddress::Write(whole));
}

// The site's page, where a missing world refuses. Then an element's openers need an element. On success fills page
// and the lowercase parts; else returns the refusal.
std::optional<OWOpenersResult> CheckAddress(std::string_view kind, const std::optional<std::string>& world,
                                            const std::optional<std::string>& type, const std::optional<std::string>& id,
                                            std::string& page, std::string& w, std::string& t, std::string& i) {
    OWAddressParts p;
    p.form = OWAddress::Human;
    p.world = world;
    p.type = type;
    p.id = id;
    OWAddressWritten written = OWAddress::Write(p);
    if (!written.ok) {
        OWOpenersResult r;
        r.reason = written.reason;
        r.message = written.message;
        return r;
    }
    if (kind == Element && !type) return Mistake("an element's openers need an address with its type and id");
    page = written.address;
    w = AsciiLower(*world);
    t = type ? *type : std::string();
    i = id ? AsciiLower(*id) : std::string();
    return std::nullopt;
}

std::optional<OWOpenersResult> CheckKind(std::string_view kind) {
    if (!IsKind(kind)) return Mistake("kind is 'world' or 'element'; got " + Quoted(kind));
    return std::nullopt;
}

std::optional<OWOpenersResult> CheckAudience(const std::string& audience) {
    if (audience != Member && audience != Public)
        return Mistake("surface audience is 'member' or 'public'; got " + Quoted(audience));
    return std::nullopt;
}

// The element given for the menu: only an element's, and only the one the address names (the address profile's rule for
// the same id: the address's id taken in lowercase, the element's own id read as written); on success fills its marks
// (MarksOf). Null is no element. An element whose own id differs from the address's only by case is held in upper case:
// no address can name it, so its menu is no rows (`unnamed`, answered by the caller after every other check), which is
// no refusal; an id that differs past case is the caller's mistake.
std::optional<OWOpenersResult> CheckElement(std::string_view kind, const OWJsonValue* element, const std::string& id,
                                            std::vector<std::string>& marks, bool& unnamed) {
    unnamed = false;
    if (!element || element->IsNull()) return std::nullopt;
    if (!element->IsObject()) return Mistake("options element is the element as served, an object, or null");
    if (kind != Element) return Mistake("options element is for an element's menu; a world's menu takes none");
    const OWJsonValue* eid = element->Find("id");
    if (!eid || !eid->IsString() || AsciiLower(eid->Text()) != id)
        return Mistake("options element is the element the address names: its id differs");
    unnamed = eid->Text() != id;
    marks = MarksOf(*element);
    return std::nullopt;
}

// The rows, or none for an element no address can name; a refusal is kept whatever the element.
OWOpenersResult Unnamed(OWOpenersResult r, bool unnamed) {
    if (r.ok && unnamed) r.rows.clear();
    return r;
}

OWOpenersResult Typed(const std::vector<OWTool>& tools, std::string_view kind, const std::optional<std::string>& world,
                      const std::optional<std::string>& type, const std::optional<std::string>& id,
                      const OWOpenerSurface& surface, const OWOpenersOptions& options) {
    if (auto bad = CheckKind(kind)) return *bad;
    std::string page, w, t, i;
    if (auto bad = CheckAddress(kind, world, type, id, page, w, t, i)) return *bad;
    if (auto bad = CheckAudience(surface.audience)) return *bad;
    std::vector<std::string> marks;
    bool unnamed = false;
    if (auto bad = CheckElement(kind, options.element, i, marks, unnamed)) return *bad;
    std::vector<ReadRow> read;
    read.reserve(tools.size());
    for (const OWTool& r : tools) read.push_back({&r, r.id, std::string()});
    return Unnamed(Rows(read, kind == Element, page, w, t, i, surface, marks, options.on_skip), unnamed);
}

}  // namespace

OWOpenersResult OpenersFor(const std::vector<OWTool>& tools, std::string_view kind, const OWAddressParts& address,
                           const OWOpenerSurface& surface, const OWOpenersOptions& options) {
    if (auto bad = CheckKind(kind)) return *bad;
    if (auto bad = CheckWhole(address)) return *bad;
    return Typed(tools, kind, address.world, address.type, address.id, surface, options);
}

OWOpenersResult OpenersFor(const std::vector<OWTool>& tools, std::string_view kind, const OWAddressReading& address,
                           const OWOpenerSurface& surface, const OWOpenersOptions& options) {
    if (auto bad = CheckKind(kind)) return *bad;
    if (!address.ok) {
        OWOpenersResult r;
        r.reason = address.reason;
        return r;
    }
    OWAddressParts whole;
    whole.form = address.form;
    whole.world = address.world;
    whole.type = address.type;
    whole.id = address.id;
    whole.lens = address.lens;
    whole.moment = address.moment;
    if (auto bad = CheckWhole(whole)) return *bad;
    return Typed(tools, kind, address.world, address.type, address.id, surface, options);
}

OWOpenersResult OpenersForJson(const OWJsonValue& tools, std::string_view kind, const OWJsonValue& address,
                               const OWJsonValue& surface, const OWJsonValue* options,
                               const OWOpenerSkipHandler& on_skip) {
    if (!tools.IsArray()) return Mistake("tools is the tools list's rows, an array");
    if (auto bad = CheckKind(kind)) return *bad;
    if (!address.IsObject()) return Mistake("the address is an object ({ form, world, type, id }), as Parse reads it");
    for (const std::string& key : address.Keys())
        if (!OneOf(key, AddressKeys))
            return Mistake("unknown key '" + key + "' in the address. The keys are " + Joined(AddressKeys) + ".");
    OWJsonValue whole = address;
    if (const OWJsonValue* f = address.Find("form"); !f || f->IsNull()) whole.Set("form", OWJsonValue::String(std::string(OWAddress::Human)));
    if (auto bad = CheckWhole(OWAddress::WriteJson(whole))) return *bad;
    // A part as OWAddress::WriteJson reads one: absent for a missing key or JSON null; a string's text; anything else
    // present as its JSON text, which refuses as that part would.
    auto part = [&](const char* key) -> std::optional<std::string> {
        const OWJsonValue* v = address.Find(key);
        if (!v || v->IsNull()) return std::nullopt;
        if (v->IsString()) return v->Text();
        return OWJson::Stringify(*v);
    };
    std::optional<std::string> world = part("world"), type = part("type"), id = part("id");
    std::string page, w, t, i;
    if (auto bad = CheckAddress(kind, world, type, id, page, w, t, i)) return *bad;

    if (!surface.IsObject()) return Mistake("the surface is an object ({ audience, ... })");
    for (const std::string& key : surface.Keys())
        if (!OneOf(key, SurfaceKeys))
            return Mistake("unknown key '" + key + "' in the surface. The keys are " + Joined(SurfaceKeys) + ".");
    OWOpenerSurface s;
    const OWJsonValue* audience = surface.Find("audience");
    if (!audience || !audience->IsString() || (audience->Text() != Member && audience->Text() != Public))
        return Mistake("surface audience is 'member' or 'public'; got " +
                       (audience ? Show(*audience) : std::string("nothing")));
    s.audience = audience->Text();
    if (const OWJsonValue* v = surface.Find("tool"); v && !v->IsNull()) {
        if (!v->IsString()) return Mistake("surface tool is a client name or null");
        s.tool = v->Text();
    }
    if (const OWJsonValue* v = surface.Find("signed_in"); v && !v->IsNull()) {
        if (!v->IsBool()) return Mistake("surface signed_in is true, false or null");
        s.signed_in = v->AsBool();
    }
    if (const OWJsonValue* v = surface.Find("browser")) {
        if (!v->IsBool()) return Mistake("surface browser is a boolean");
        s.browser = v->AsBool();
    }
    if (const OWJsonValue* v = surface.Find("phone")) {
        if (!v->IsBool()) return Mistake("surface phone is a boolean");
        s.phone = v->AsBool();
    }
    if (const OWJsonValue* v = surface.Find("online")) {
        if (!v->IsBool()) return Mistake("surface online is a boolean");
        s.online = v->AsBool();
    }

    std::vector<std::string> marks;
    bool unnamed = false;
    if (options) {
        if (!options->IsObject()) return Mistake("the options are an object ({ element })");
        for (const std::string& key : options->Keys())
            if (key != "element") return Mistake("unknown key '" + key + "' in the options. The keys are element.");
        if (auto bad = CheckElement(kind, options->Find("element"), i, marks, unnamed)) return *bad;
    }

    // Each row read from its JSON, or what is wrong with it, at its place in the array (a row that is not one is left
    // out there, never the whole menu refused).
    auto read_row = [&](const OWJsonValue& r, OWTool& tool) -> std::string {
        const OWJsonValue* rid = r.IsObject() ? r.Find("id") : nullptr;
        const OWJsonValue* name = r.IsObject() ? r.Find("name") : nullptr;
        if (!rid || !rid->IsString() || !name || !name->IsString())
            return "each tools row is an object with an id and a name";
        tool.id = rid->Text();
        tool.name = name->Text();
        auto text = [&](const OWJsonValue* v) -> std::optional<std::string> {
            return v && v->IsString() ? std::optional<std::string>(v->Text()) : std::nullopt;
        };
        tool.url = text(r.Find("url")).value_or(std::string());
        tool.client = text(r.Find("client"));        // a client that is not a string is no surface's
        tool.rung = text(r.Find("rung")).value_or(std::string());  // a rung that is not a string is not listed
        const OWJsonValue* o = r.Find("open");
        if (o && !o->IsNull()) {
            if (!o->IsObject()) return "tool " + tool.id + ": open is an object or null";
            OWToolOpen door;
            for (const char* key : {"world", "element"}) {
                const OWJsonValue* v = o->Find(key);
                if (v && !v->IsNull() && !v->IsString())
                    return "tool " + tool.id + ": open." + key + " is a link template or null";
            }
            door.world = text(o->Find("world"));
            door.element = text(o->Find("element"));
            if (const OWJsonValue* v = o->Find("needs"); v && !v->IsNull()) {
                if (!v->IsString() || (v->Text() != Account && v->Text() != Device))
                    return "tool " + tool.id + ": open.needs is 'account', 'device' or null; got " + Show(*v);
                door.needs = v->Text();
            }
            // True or false, absent for false; null, like any other value, is a fault (the TypeScript reader's rule).
            if (const OWJsonValue* v = o->Find("opens_public")) {
                if (!v->IsBool())
                    return "tool " + tool.id + ": open.opens_public is true or false; got " + Show(*v);
                door.opens_public = v->AsBool();
            }
            // A list of words, absent or null for none; which words is Rows' check, as for a row built in code.
            if (const OWJsonValue* v = o->Find("element_skips"); v && !v->IsNull()) {
                bool words = v->IsArray();
                if (words)
                    for (const OWJsonValue& word : v->Items()) {
                        if (!word.IsString()) {
                            words = false;
                            break;
                        }
                        door.element_skips.push_back(word.Text());
                    }
                if (!words)
                    return "tool " + tool.id +
                           ": open.element_skips is a list of room, hidden, proposed, map_space, reading_aid; got " + Show(*v);
            }
            // A list of strings, absent or null for every type; which words, and each once, is Rows' check.
            if (const OWJsonValue* v = o->Find("element_types"); v && !v->IsNull()) {
                std::vector<std::string> types;
                bool words = v->IsArray();
                if (words)
                    for (const OWJsonValue& word : v->Items()) {
                        if (!word.IsString()) {
                            words = false;
                            break;
                        }
                        types.push_back(word.Text());
                    }
                if (!words) return TypesFault(tool.id, Show(*v));
                door.element_types = std::move(types);
            }
            // A list of strings, absent or null for any world; which ids, and each once, is Rows' check.
            if (const OWJsonValue* v = o->Find("worlds"); v && !v->IsNull()) {
                std::vector<std::string> ids;
                bool words = v->IsArray();
                if (words)
                    for (const OWJsonValue& listed : v->Items()) {
                        if (!listed.IsString()) {
                            words = false;
                            break;
                        }
                        ids.push_back(listed.Text());
                    }
                if (!words) return WorldsFault(tool.id, Show(*v));
                door.worlds = std::move(ids);
            }
            tool.open = door;
        }
        return std::string();
    };
    std::vector<OWTool> rows(tools.Size());
    std::vector<ReadRow> read(tools.Size());
    size_t at = 0;
    for (const OWJsonValue& r : tools.Items()) {
        std::string fault = read_row(r, rows[at]);
        if (fault.empty()) {
            read[at].tool = &rows[at];
        } else {
            const OWJsonValue* rid = r.IsObject() ? r.Find("id") : nullptr;
            if (rid && rid->IsString()) read[at].id = rid->Text();
            read[at].fault = std::move(fault);
        }
        ++at;
    }
    return Unnamed(Rows(read, kind == Element, page, w, t, i, s, marks, on_skip), unnamed);
}

}  // namespace OWOpeners
}  // namespace OnlyWorlds
