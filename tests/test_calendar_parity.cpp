// OWCalendar against the TypeScript SDK's own answers: tests/data/calendar_parity.json, vendored byte for byte from the
// Godot SDK (commit 99b6074, tests/data/calendar_parity.json; the Unity SDK holds the same bytes), which made it with its
// codegen/generate_calendar_parity.mjs from the built code of @onlyworlds/sdk 4.220.1 at commit 7e754d6. It holds, for
// every calendar the profile fixture reads as one (named by case, so its value is read from the vendored
// calendar.fixture.json) and for sixteen calendars written for the traps: year and mid labels, month starts, the year
// length, durations (a fraction carries its IEEE 754 bits), era years and about 20,000 parses; then 162 validations and
// 784 resolutions. Then tests/data/weekday-parse.json (the same commit, both SDKs' bytes): 400 seeded calendars with a
// week, each step's words parsed back and hand-made inputs, 4,000 answers.
//
// Every record is replayed. Where this SDK answers otherwise on purpose, a Known entry names the difference and why,
// selects its records by their input and records how many it selects; the replay asserts each of them still differs.
// The day the SDK is changed to agree, that entry goes red and comes out. A record no call here can take (an options
// object, a number for an id) is a Known entry marked no_call, counted and never silently skipped.

#include "ow_test.h"
#include "sha256.h"

#include "OWCalendar.h"
#include "OWFiles.h"
#include "OWJson.h"

#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace OnlyWorlds;
using owtest::P;

namespace {

// The vectors' sha256 at godot-sdk 99b6074, and the profile fixture they were made from: dist.148's (and dist.147's)
// calendar.fixture.json, whose 91 cases the vendored dist.149 fixture holds unchanged, by name.
const char* const VectorsSha256 = "7a8fa0c8ef6a85946e406e2dd3575fedf9c807651900076f184c71aff8b8e789";
const char* const Dist148FixtureSha256 = "1ae922bc7af243453cac62053a31b2d10180e0ebb4843639dde9479f16e87206";
const char* const WeekdaySha256 = "2687f11807731574e004eb6e609412890e75cb07a3cd1463d134f496fd1148ef";

std::string DataPath(const char* file) { return P().root + "/tests/data/" + file; }

std::shared_ptr<OWJsonValue> Load(const std::string& path) {
    OWBytes bytes;
    OWFiles::Read(path, bytes);
    OWJsonParseResult r = OWJson::Parse(bytes);
    return std::make_shared<OWJsonValue>(r.ok ? std::move(r.value) : OWJsonValue());
}

const OWJsonValue& Vectors() {
    static std::shared_ptr<OWJsonValue> doc = Load(DataPath("calendar_parity.json"));
    return *doc;
}

const OWJsonValue& Weekdays() {
    static std::shared_ptr<OWJsonValue> doc = Load(DataPath("weekday-parse.json"));
    return *doc;
}

// The profile fixture's values, by case name.
const std::map<std::string, OWJsonValue>& FixtureValues() {
    static std::map<std::string, OWJsonValue> values = [] {
        std::map<std::string, OWJsonValue> out;
        auto doc = Load(P().root + "/codegen/schema-dist/profiles/calendar.fixture.json");
        if (const OWJsonValue* cases = doc->Find("cases"))
            for (const OWJsonValue& c : cases->Items())
                if (const OWJsonValue* n = c.Find("name"); n && c.Find("value")) out[n->Text()] = *c.Find("value");
        return out;
    }();
    return values;
}

std::string Str(const OWJsonValue* v) { return v && v->IsString() ? v->Text() : std::string(); }
int64_t Int(const OWJsonValue& v) { return static_cast<int64_t>(v.AsDouble()); }

// The same JSON, a number by its value.
bool Same(const OWJsonValue& a, const OWJsonValue& b) {
    if (a.IsNumber() || b.IsNumber()) return a.IsNumber() && b.IsNumber() && a.AsDouble() == b.AsDouble();
    if (a.kind() != b.kind()) return false;
    switch (a.kind()) {
        case OWJsonValue::Kind::Null: return true;
        case OWJsonValue::Kind::Bool: return a.AsBool() == b.AsBool();
        case OWJsonValue::Kind::String: return a.Text() == b.Text();
        case OWJsonValue::Kind::Array:
            if (a.Size() != b.Size()) return false;
            for (size_t i = 0; i < a.Size(); ++i)
                if (!Same(a.Items()[i], b.Items()[i])) return false;
            return true;
        case OWJsonValue::Kind::Object:
            if (a.Size() != b.Size()) return false;
            for (size_t i = 0; i < a.Size(); ++i) {
                const OWJsonValue* o = b.Find(a.Keys()[i]);
                if (!o || !Same(a.Items()[i], *o)) return false;
            }
            return true;
        default: return false;
    }
}

std::string Show(const OWJsonValue* v) {
    if (!v) return "undefined";
    std::string s = OWJson::Stringify(*v), out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\n') {
            out.push_back(s[i]);
            continue;
        }
        while (i + 1 < s.size() && s[i + 1] == ' ') ++i;
    }
    return out;
}

OWJsonValue Text(const std::string& s) { return OWJsonValue::String(s); }
OWJsonValue OptNumber(const std::optional<int64_t>& n) { return n ? OWJsonValue::Number(*n) : OWJsonValue::Null(); }

OWJsonValue ParseAnswer(const OWCalendarParse& r) {
    OWJsonValue o = OWJsonValue::Object();
    if (r.IsError()) o.Set("error", Text(r.error));
    else o.Set("step", OWJsonValue::Number(*r.step));
    return o;
}

// One answer npm gave, and the call here that should give it.
struct Record {
    std::string calendar, call;
    OWJsonValue want;
    std::function<OWJsonValue()> got;
    OWJsonValue input;  // the record's own input, for a Known to select on
};

// A difference kept on purpose, or a record no call here takes.
struct Known {
    std::string name, why;
    size_t count = 0;
    bool no_call = false;
    std::function<bool(const Record&)> selects;
};

void Replay(owtest::T& t, const std::string& what, const std::vector<Record>& records, size_t total,
            const std::vector<Known>& known = {}) {
    std::vector<std::string> problems;
    std::vector<size_t> hits(known.size(), 0);
    for (const Record& r : records) {
        int k = -1;
        for (size_t i = 0; i < known.size(); ++i)
            if (known[i].selects(r)) {
                k = static_cast<int>(i);
                break;
            }
        if (k >= 0) ++hits[static_cast<size_t>(k)];
        if (k >= 0 && known[static_cast<size_t>(k)].no_call) continue;
        OWJsonValue got = r.got();
        bool same = Same(got, r.want);
        std::string where = r.calendar + ": " + r.call;
        if (k < 0 && !same) problems.push_back(where + ": npm " + Show(&r.want) + ", here " + Show(&got));
        else if (k >= 0 && same)
            problems.push_back(where + ": the known difference '" + known[static_cast<size_t>(k)].name +
                               "' no longer differs (both " + Show(&got) + "); drop it");
    }
    for (size_t i = 0; i < known.size(); ++i)
        if (hits[i] != known[i].count)
            problems.push_back("the known difference '" + known[i].name + "' selects " + std::to_string(hits[i]) +
                               " records, recorded " + std::to_string(known[i].count) + " (" + known[i].why + ")");
    t.Eq(records.size(), total, what + ": the records in the vectors");
    for (size_t i = 0; i < problems.size() && i < 40; ++i) t.Fail(what + ": " + problems[i]);
    t.Eq(problems.size(), size_t(0), what + ": problems");
}

std::string NameOf(const OWJsonValue& record) {
    const OWJsonValue* c = record.Find("case");
    return Str(c ? c : record.Find("name"));
}

// A calendar record's value: its own, or the fixture case it names.
const OWJsonValue* ValueOf(const OWJsonValue& record) {
    if (const OWJsonValue* v = record.Find("value")) return v;
    auto it = FixtureValues().find(NameOf(record));
    return it == FixtureValues().end() ? nullptr : &it->second;
}

// Every calendar record, its calendar read here (npm reads one in every record, and so must this reader).
struct Calendar {
    std::string name;
    const OWJsonValue* record;
    OWCalendarConfig cal;
};

const std::vector<Calendar>& Calendars() {
    static std::vector<Calendar> out = [] {
        std::vector<Calendar> v;
        if (const OWJsonValue* cs = Vectors().Find("calendars"))
            for (const OWJsonValue& c : cs->Items()) {
                const OWJsonValue* value = ValueOf(c);
                std::optional<OWCalendarConfig> cal = value ? OWCalendar::ReadValue(*value) : std::nullopt;
                if (cal) v.push_back({NameOf(c), &c, std::move(*cal)});
            }
        return v;
    }();
    return out;
}

// Every row of one kind, beside its calendar.
template <typename F>
void EachRow(const char* key, F f) {
    for (const Calendar& c : Calendars())
        if (const OWJsonValue* rows = c.record->Find(key))
            for (const OWJsonValue& row : rows->Items()) f(c, row);
}

}  // namespace

// -- the files ---------------------------------------------------------------------------------------------------------

OW_TEST(calendar_parity_the_vectors_are_the_godot_sdks_bytes) {
    OWBytes raw;
    t.Ok(OWFiles::Read(DataPath("calendar_parity.json"), raw), "the vectors are vendored");
    t.Eq(owtest::Sha256Hex(raw), std::string(VectorsSha256),
         "the vendored vectors are godot-sdk 99b6074's (re-vendor byte for byte: a checkout's line endings change them)");
    const OWJsonValue& doc = Vectors();
    const OWJsonValue* npm = doc.Find("npm");
    t.Eq(Str(npm ? npm->Find("package") : nullptr), std::string("@onlyworlds/sdk"), "the package");
    t.Eq(Str(npm ? npm->Find("version") : nullptr), std::string("4.220.1"), "its version");
    t.Eq(Str(npm ? npm->Find("commit") : nullptr), std::string("7e754d6"), "its commit");
    // Made from dist.148's fixture, not the vendored dist.149 one: serial 149's hundred new cases are bounds and dates
    // past the exact range, which npm did not read yet. The 91 cases they cover are unchanged in dist.149.
    t.Eq(Str(doc.Find("fixture_sha256")), std::string(Dist148FixtureSha256), "made from dist.148's fixture");
    const OWJsonValue* cs = doc.Find("calendars");
    size_t named = 0;
    if (cs)
        for (const OWJsonValue& c : cs->Items()) {
            if (!c.Has("case")) continue;
            ++named;
            t.Ok(ValueOf(c) != nullptr, NameOf(c) + ": the vendored fixture holds the case");
        }
    t.Eq(named, size_t(48), "every calendar of the fixture");
    t.Eq(cs ? cs->Size() : 0, size_t(64), "64 calendars");
    t.Eq(Calendars().size(), size_t(64), "each reads as a calendar here, as in npm");
    OWBytes week;
    t.Ok(OWFiles::Read(DataPath("weekday-parse.json"), week), "the weekday vectors are vendored");
    t.Eq(owtest::Sha256Hex(week), std::string(WeekdaySha256), "the weekday vectors are godot-sdk 99b6074's");
}

// -- era years and parsing -------------------------------------------------------------------------------------------

OW_TEST(calendar_parity_abs_year_for_era_year) {
    std::vector<Record> records;
    EachRow("era_years", [&](const Calendar& c, const OWJsonValue& row) {
        int era = static_cast<int>(Int(row.Items()[0]));
        int64_t year = Int(row.Items()[1]);
        const OWCalendarConfig* cal = &c.cal;
        records.push_back({c.name, "AbsYearForEraYear(" + std::to_string(era) + ", " + std::to_string(year) + ")",
                           row.Items()[2], [cal, era, year] { return OWJsonValue::Number(OWCalendar::AbsYearForEraYear(*cal, era, year)); },
                           row});
    });
    Replay(t, "absYearForEraYear", records, 250);
}

OW_TEST(calendar_parity_parse_date) {
    std::vector<Record> records;
    EachRow("parse", [&](const Calendar& c, const OWJsonValue& row) {
        std::string input = row.Items()[0].Text();
        std::optional<int64_t> now;
        if (row.Items()[1].IsNumber()) now = Int(row.Items()[1]);
        const OWCalendarConfig* cal = &c.cal;
        records.push_back({c.name, "ParseDate(" + OWJson::Quote(input) + ", now " + Show(&row.Items()[1]) + ")",
                           row.Items()[2], [cal, input, now] { return ParseAnswer(OWCalendar::ParseDate(*cal, input, now)); },
                           row});
    });
    Replay(t, "parseDate", records, 19857,
           {{"npm-throws-on-a-non-string-abbrev",
             "the vectors' npm 4.220.1 lowercased every era abbrev in parseDate and threw a TypeError on one that is not a "
             "string; here such an abbrev is no word to match, so the date parses without it (as npm 4.256.2 does)",
             159, false, [](const Record& r) { return r.want.Has("throws"); }}});
}

OW_TEST(calendar_parity_weekday_parse) {
    // npm 4.220.1's own formatStep and parseDate over 400 seeded calendars with a week: each step's words, then each
    // of them parsed back, then the hand-made inputs parsed.
    const OWJsonValue& doc = Weekdays();
    const OWJsonValue* npm = doc.Find("npm");
    t.Eq(Str(npm ? npm->Find("commit") : nullptr), std::string("7e754d6"), "npm's commit");
    const OWJsonValue* cases = doc.Find("cases");
    t.Ok(cases && cases->IsArray(), "its cases");
    if (!cases) return;
    size_t slots = 0, refusals = 0, differences = 0;
    for (const OWJsonValue& c : cases->Items()) {
        std::optional<OWCalendarConfig> cal = OWCalendar::ReadConfig(*c.Find("cfg"));
        t.Ok(cal.has_value(), "the calendar reads: " + Show(c.Find("cfg")));
        if (!cal) continue;
        std::vector<OWJsonValue> got;
        for (const OWJsonValue& s : c.Find("steps")->Items()) {
            std::string text = OWCalendar::FormatStep(*cal, Int(s));
            got.push_back(Text(text));
            got.push_back(ParseAnswer(OWCalendar::ParseDate(*cal, text)));
        }
        for (const OWJsonValue& input : c.Find("inputs")->Items())
            got.push_back(ParseAnswer(OWCalendar::ParseDate(*cal, input.Text())));
        const OWJsonValue& want = *c.Find("npm");
        t.Eq(got.size(), want.Size(), "as many answers");
        for (size_t i = 0; i < got.size() && i < want.Size(); ++i) {
            ++slots;
            const OWJsonValue& w = want.Items()[i];
            if (w.IsObject() && Str(w.Find("error")).rfind("that date ", 0) == 0) ++refusals;
            if (!Same(w, got[i])) {
                ++differences;
                if (differences <= 3)
                    t.Fail(Show(c.Find("cfg")) + " [" + std::to_string(i) + "]: npm " + Show(&w) + ", here " + Show(&got[i]));
            }
        }
    }
    t.Eq(slots, size_t(4000), "every answer compared");
    t.Ok(refusals > 0, "the sample holds weekday refusals (" + std::to_string(refusals) + ")");
    t.Eq(differences, size_t(0), "no answer differs");
}

// -- validating --------------------------------------------------------------------------------------------------------

OW_TEST(calendar_parity_validate_value) {
    // The answer here where npm's validateCalendarConfig throws (a TypeError: a list it loops over is not iterable, or a
    // key read on null). The Godot and Unity SDKs answer the same.
    static const std::map<std::string, std::vector<std::string>> where_npm_throws = {
        {"refuse-eras-not-list", {"eras must be a list"}},
        {"refuse-eras-falsy", {"eras must be a list"}},
        {"refuse-eras-false", {"eras must be a list"}},
        {"refuse-intercalary-not-list", {"intercalary must be a list"}},
        {"null", {"Unsupported calendar version: undefined", "Grain is required"}},
        {"eras-an-object", {"eras must be a list"}},
        {"eras-a-number", {"eras must be a list"}},
        {"eras-true", {"eras must be a list"}},
        {"eras-entry-null", {"Every era needs a name", "Era \"undefined\": start must be a number"}},
        {"festival-an-object", {"intercalary must be a list"}},
        {"festival-entry-null", {"Festival day \"undefined\": pick the month it follows"}},
        {"festival-a-number", {"intercalary must be a list"}},
    };
    const OWJsonValue* rows = Vectors().Find("validate");
    t.Ok(rows && rows->IsArray(), "the validate rows");
    if (!rows) return;
    std::vector<Record> records;
    size_t thrown = 0;
    for (const OWJsonValue& row : rows->Items()) {
        std::string name = NameOf(row);
        OWJsonValue want = *row.Find("answer");
        if (want.IsObject()) {
            ++thrown;
            auto it = where_npm_throws.find(name);
            t.Ok(it != where_npm_throws.end(), name + ": npm throws (" + Show(want.Find("throws")) + "); the answer here is listed");
            want = OWJsonValue::Array();
            if (it != where_npm_throws.end())
                for (const std::string& m : it->second) want.Push(Text(m));
        }
        // A fixture case's string value JSON-parsed first, as the generator did.
        OWJsonValue value;
        if (row.Has("name")) {
            value = *row.Find("value");
        } else if (const OWJsonValue* v = ValueOf(row)) {
            value = *v;
            if (value.IsString()) {
                OWJsonParseResult p = OWJson::Parse(value.Text());
                value = p.ok ? p.value : OWJsonValue();
            }
        }
        records.push_back({name, "ValidateValue", want, [value] {
                               OWJsonValue out = OWJsonValue::Array();
                               for (const std::string& m : OWCalendar::ValidateValue(value)) out.Push(Text(m));
                               return out;
                           },
                           value});
    }
    t.Eq(thrown, where_npm_throws.size(), "every listed answer is a row where npm throws");
    Replay(t, "validateCalendarConfig", records, 162);
}

// -- the year length and durations -----------------------------------------------------------------------------------

namespace {

// The span a duration row was read at: its exact bits for a fraction (the third column, big-endian hex).
double SpanOf(const OWJsonValue& row) {
    if (row.Size() < 3) return row.Items()[0].AsDouble();
    uint64_t bits = std::stoull(row.Items()[2].Text(), nullptr, 16);
    double d;
    std::memcpy(&d, &bits, sizeof d);
    return d;
}

}  // namespace

OW_TEST(calendar_parity_approx_year_length) {
    std::vector<Record> records;
    for (const Calendar& c : Calendars()) {
        const OWCalendarConfig* cal = &c.cal;
        records.push_back({c.name, "ApproxYearLength()", *c.record->Find("approx_year_length"),
                           [cal] { return OptNumber(OWCalendar::ApproxYearLength(*cal)); }, OWJsonValue()});
    }
    Replay(t, "approxYearLength", records, 64);
}

OW_TEST(calendar_parity_format_duration) {
    std::vector<Record> records;
    size_t fractions = 0;
    EachRow("durations", [&](const Calendar& c, const OWJsonValue& row) {
        double n = SpanOf(row);
        if (row.Size() > 2) ++fractions;
        const OWCalendarConfig* cal = &c.cal;
        records.push_back({c.name, "FormatDuration(" + OWJson::NumberToString(n) + ")", row.Items()[1],
                           [cal, n] { return Text(OWCalendar::FormatDuration(*cal, n)); }, row});
    });
    Replay(t, "formatDuration", records, 2955);
    t.Eq(fractions, size_t(946), "the fractions, each read at its exact bits");
}

// -- month starts ------------------------------------------------------------------------------------------------------

OW_TEST(calendar_parity_month_start_steps) {
    std::vector<Record> records;
    EachRow("month_starts", [&](const Calendar& c, const OWJsonValue& row) {
        int64_t year = Int(row.Items()[0]);
        const OWCalendarConfig* cal = &c.cal;
        records.push_back({c.name, "MonthStartSteps(" + std::to_string(year) + ")", row.Items()[1],
                           [cal, year] {
                               OWJsonValue out = OWJsonValue::Array();
                               for (const OWMonthStart& m : OWCalendar::MonthStartSteps(*cal, year)) {
                                   OWJsonValue one = OWJsonValue::Array();
                                   one.Push(OWJsonValue::Number(m.month));
                                   one.Push(Text(m.name));
                                   one.Push(OWJsonValue::Number(m.step));
                                   out.Push(std::move(one));
                               }
                               return out;
                           },
                           row});
    });
    Replay(t, "monthStartSteps", records, 1280);
}

// -- an axis's labels --------------------------------------------------------------------------------------------------

namespace {

std::vector<Record> LabelRecords(size_t column, const std::string& call, std::string (*label)(const OWCalendarConfig&, int64_t)) {
    std::vector<Record> records;
    EachRow("labels", [&](const Calendar& c, const OWJsonValue& row) {
        int64_t step = Int(row.Items()[0]);
        const OWCalendarConfig* cal = &c.cal;
        records.push_back({c.name, call + "(" + std::to_string(step) + ")", row.Items()[column],
                           [cal, step, label] { return Text(label(*cal, step)); }, row});
    });
    return records;
}

// The vectors' three calendars with an era abbrev that is not a string (0, a list, a number), on the steps their eras
// hold: npm 4.220.1 printed the value as String() does, or left it out when falsy; the profile's ruling of 2026-11-27
// ignores it, so the era prints its name (npm 4.256.2 answers so too).
Known AbbrevNotAString() {
    return {"npm-4.220.1-printed-an-abbrev-that-is-not-a-string",
            "the vectors' npm 4.220.1 printed an era abbrev that is not a string as String() does (\"1 5\", \"1 a,b\", \"1 \"), "
            "or left a falsy one out; since the ruling of 2026-11-27 (npm 4.256.2) it is ignored and the era prints its name",
            60, false, [](const Record& r) {
                return (r.calendar == "era-label-falsy-abbrev" || r.calendar == "era-label-array-abbrev" ||
                        r.calendar == "era-label-number-abbrev") &&
                       Int(r.input.Items()[0]) >= 0;
            }};
}

}  // namespace

OW_TEST(calendar_parity_format_year_label) {
    Replay(t, "formatYearLabel", LabelRecords(1, "FormatYearLabel", &OWCalendar::FormatYearLabel), 4773,
           {AbbrevNotAString()});
}

OW_TEST(calendar_parity_format_mid_label) {
    Replay(t, "formatMidLabel", LabelRecords(2, "FormatMidLabel", &OWCalendar::FormatMidLabel), 4773,
           {AbbrevNotAString()});
}

// -- choosing a calendar -----------------------------------------------------------------------------------------------

OW_TEST(calendar_parity_resolve_calendar) {
    const OWJsonValue* sets = Vectors().Find("element_sets");
    const OWJsonValue* rows = Vectors().Find("resolve");
    t.Ok(sets && rows && rows->IsArray(), "the element sets and the resolve rows");
    if (!sets || !rows) return;
    std::vector<Record> records;
    for (const OWJsonValue& row : rows->Items()) {
        std::string set = Str(row.Find("set"));
        const OWJsonValue* list = sets->Find(set);
        std::vector<OWJsonValue> elements = list ? list->Items() : std::vector<OWJsonValue>();
        const OWJsonValue* active = row.Find("active");
        const OWJsonValue* options = row.Find("options");
        const OWJsonValue* flag = options ? options->Find("fallbackToOnly") : nullptr;
        // JavaScript's truthiness of the option's value.
        bool fallback = flag && !flag->IsNull() &&
                        (flag->IsBool() ? flag->AsBool() : flag->IsNumber() ? flag->AsDouble() != 0 : flag->IsString() ? !flag->Text().empty() : true);
        std::optional<OWJsonValue> chosen = active ? std::optional<OWJsonValue>(*active) : std::nullopt;
        records.push_back({set, "resolve(active " + Show(active) + ", options " + Show(options) + ")", *row.Find("answer"),
                           [elements, chosen, fallback] {
                               std::optional<OWWorldCalendar> c;
                               if (!chosen) c = OWCalendar::ResolveCalendarNeverChosen(elements, fallback);
                               else if (chosen->IsString()) c = OWCalendar::ResolveCalendar(elements, chosen->Text());
                               else c = OWCalendar::ResolveCalendar(elements, std::nullopt);
                               if (!c) return OWJsonValue::Null();
                               OWJsonValue o = OWJsonValue::Object();
                               o.Set("id", Text(c->id));
                               o.Set("name", Text(c->name));
                               return o;
                           },
                           row});
    }
    Replay(t, "resolveCalendar", records, 784,
           {{"no-options-object",
             "ResolveCalendarNeverChosen takes fallbackToOnly as a bool, so a misspelt option is a compile error, never a "
             "run-time refusal; npm's TypeError on an unknown key has no call here to replay",
             196, true,
             [](const Record& r) {
                 const OWJsonValue* o = r.input.Find("options");
                 if (!o) return false;
                 for (const std::string& k : o->Keys())
                     if (k != "fallbackToOnly") return true;
                 return false;
             }},
            {"a-number-for-an-id", "ResolveCalendar takes the chosen id as a string; npm's number id (5, 0) has no call here",
             84, true, [](const Record& r) { const OWJsonValue* a = r.input.Find("active"); return a && a->IsNumber(); }},
            {"an-id-is-text",
             "OWWorldCalendar::id is a string, and WorldCalendars gives an element whose id is the number 5 the id \"\" "
             "where npm hands the number back",
             2, false, [](const Record& r) { const OWJsonValue* id = r.want.Find("id"); return id && id->IsNumber(); }}});
}
