#include "OWCalendar.h"

#include "OWCalendarPastTheBounds.h"
#include "OWLensView.h"
#include "OWMessage.h"
#include "OWUnicode.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <functional>
#include <memory>

// A port of the TypeScript SDK's calendar kernel (@onlyworlds/sdk src/calendar/calendar.ts and index.ts, 4.102.4),
// which the profile names as its reference. Where a line mirrors one of its rules, the comment says which.

namespace OnlyWorlds {
namespace OWCalendar {

const char* const Field = "atlas_calendar";
const char* const Supertype = "calendar";

namespace {

constexpr double MaxSafe = 9007199254740991.0;  // 2^53 - 1, Number.MAX_SAFE_INTEGER
constexpr int64_t MaxSafeInt = 9007199254740991;

// The profile's size bounds (serial 149): past one of them a value is not a calendar.
constexpr size_t MaxEras = 256, MaxMonths = 64, MaxWeek = 64, MaxIntercalary = 16, MaxExcept = 8, MaxText = 256;

bool OutsideSafe(int64_t n) { return n < -MaxSafeInt || n > MaxSafeInt; }

// -- JSON values as JavaScript sees them ----------------------------------------------------------------------------

// Whether a number's magnitude is 1 or more, from its text alone (for a number past a double's range).
bool AtLeastOne(std::string_view text) {
    if (!text.empty() && text[0] == '-') text.remove_prefix(1);
    size_t e = text.find_first_of("eE");
    long long exponent = 0;
    if (e != std::string_view::npos) {
        std::string_view x = text.substr(e + 1);
        bool negative = !x.empty() && x[0] == '-';
        if (!x.empty() && (x[0] == '-' || x[0] == '+')) x.remove_prefix(1);
        for (char c : x) exponent = std::min(exponent * 10 + (c - '0'), 1000000000LL);
        if (negative) exponent = -exponent;
        text = text.substr(0, e);
    }
    size_t point = text.find('.');
    std::string_view whole = text.substr(0, point);
    std::string_view fraction = point == std::string_view::npos ? std::string_view() : text.substr(point + 1);
    long long place;
    if (size_t first = whole.find_first_not_of('0'); first != std::string_view::npos) {
        place = static_cast<long long>(whole.size() - first) - 1;
    } else if (size_t f = fraction.find_first_not_of('0'); f != std::string_view::npos) {
        place = -static_cast<long long>(f) - 1;
    } else {
        return false;
    }
    return place + exponent >= 0;
}

// A JSON number as JSON.parse reads it: the nearest double, Infinity past the range, 0 below it.
double JsNumber(const OWJsonValue& v) {
    const std::string& text = v.Text();
    double d = 0;
    std::from_chars_result r = std::from_chars(text.data(), text.data() + text.size(), d);
    if (r.ec == std::errc::result_out_of_range) {
        bool negative = !text.empty() && text[0] == '-';
        if (AtLeastOne(text)) return negative ? -INFINITY : INFINITY;
        return negative ? -0.0 : 0.0;
    }
    return d;
}

bool Nullish(const OWJsonValue* v) { return v == nullptr || v->IsNull(); }

// A property as JavaScript reads `obj.key`: only an object has keys (nullptr is undefined).
const OWJsonValue* Prop(const OWJsonValue* obj, std::string_view key) {
    return obj && obj->IsObject() ? obj->Find(key) : nullptr;
}

// JavaScript truthiness of a JSON value (undefined is false).
bool Truthy(const OWJsonValue* v) {
    if (!v) return false;
    switch (v->kind()) {
        case OWJsonValue::Kind::Null: return false;
        case OWJsonValue::Kind::Bool: return v->AsBool();
        case OWJsonValue::Kind::Number: return JsNumber(*v) != 0;
        case OWJsonValue::Kind::String: return !v->Text().empty();
        default: return true;
    }
}

bool IsString(const OWJsonValue* v) { return v && v->IsString(); }
bool IsArray(const OWJsonValue* v) { return v && v->IsArray(); }

// Number.isInteger: a finite whole number (no bound).
bool IsInteger(const OWJsonValue* v) {
    if (!v || !v->IsNumber()) return false;
    double d = JsNumber(*v);
    return std::isfinite(d) && std::floor(d) == d;
}

// Number.isSafeInteger: a whole number within 2^53 - 1.
bool IsSafeInteger(const OWJsonValue* v) {
    if (!IsInteger(v)) return false;
    return std::fabs(JsNumber(*v)) <= MaxSafe;
}

bool IsPositiveInt(const OWJsonValue* v) { return IsSafeInteger(v) && JsNumber(*v) >= 1; }

int64_t Int(const OWJsonValue* v) { return static_cast<int64_t>(JsNumber(*v)); }

// A JavaScript number equal (===) to n.
bool NumberIs(const OWJsonValue* v, double n) { return v && v->IsNumber() && JsNumber(*v) == n; }

// String(value), as JavaScript writes one: a number by Number::toString, an array joined by commas (null as ""), an
// object as "[object Object]".
std::string JsString(const OWJsonValue& v) {
    switch (v.kind()) {
        case OWJsonValue::Kind::Null: return "null";
        case OWJsonValue::Kind::Bool: return v.AsBool() ? "true" : "false";
        case OWJsonValue::Kind::Number: {
            double d = JsNumber(v);
            if (std::isinf(d)) return d > 0 ? "Infinity" : "-Infinity";
            return OWJson::NumberToString(d);
        }
        case OWJsonValue::Kind::String: return v.Text();
        case OWJsonValue::Kind::Array: {
            std::string out;
            for (size_t i = 0; i < v.Items().size(); ++i) {
                if (i) out += ',';
                if (!v.Items()[i].IsNull()) out += JsString(v.Items()[i]);
            }
            return out;
        }
        case OWJsonValue::Kind::Object: return "[object Object]";
    }
    return std::string();
}

// The text JSON.parse takes: a byte order mark is not JSON white space there (OWJson::Parse reads past one).
std::optional<OWJsonValue> JsonParse(const std::string& text) {
    if (text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0) return std::nullopt;
    OWJsonParseResult r = OWJson::Parse(std::string_view(text));
    if (!r.ok) return std::nullopt;
    return std::move(r.value);
}

// -- the leap rule -----------------------------------------------------------------------------------------------

struct LeapRule {
    int64_t n = 1;
    std::vector<int64_t> except;
    int64_t offset = 0;
};

// calendar.ts leapRule / leapRules: the entries with every_years, in list order.
std::vector<LeapRule> LeapRules(const OWCalendarConfig& cal, bool only_out_of_week) {
    std::vector<LeapRule> out;
    for (const OWCalendarIntercalary& ic : cal.intercalary) {
        if (only_out_of_week && ic.in_week) continue;
        if (!ic.every_years) continue;
        out.push_back({*ic.every_years, ic.except, ic.offset});
    }
    return out;
}

// floorMod(y + offset, m), each term reduced first (the TypeScript SDK 4.256.3's sumMod): both remainders are below m,
// so the sum stays small where y + offset itself would pass int64.
int64_t SumMod(int64_t y, int64_t offset, int64_t m) { return FloorMod(FloorMod(y, m) + FloorMod(offset, m), m); }

// ruleHolds: floorMod(y + offset, n) === 0, flipped by each except dividing it; exact for every int64 year.
bool RuleHolds(const LeapRule& r, int64_t y) {
    bool on = SumMod(y, r.offset, r.n) == 0;
    for (int64_t d : r.except)
        if (SumMod(y, r.offset, d) == 0) on = !on;
    return on;
}

// floor((x + k) / m) for -1 <= k < m, exact for every int64 x: floor(x / m) + floor((x mod m + k) / m).
int64_t FloorShifted(int64_t x, int64_t k, int64_t m) { return FloorDiv(x, m) + FloorDiv(FloorMod(x, m) + k, m); }

// multiplesIn: how many k in [a, b) have floorMod(k + offset, m) === 0. Only the offset's remainder counts (4.256.3),
// and each floor is split at x's own remainder, so no sum here leaves int64 for any a and b.
int64_t MultiplesIn(int64_t a, int64_t b, int64_t m, int64_t offset) {
    const int64_t o = FloorMod(offset, m);
    return FloorShifted(b, o - 1, m) - FloorShifted(a, o - 1, m);
}

// Checked arithmetic for the year paths: the sum, difference or product, or nothing when it lies past int64. No
// signed overflow is ever evaluated (an integer answer is exact or absent, gaming decision 139).
constexpr int64_t Int64Max = std::numeric_limits<int64_t>::max();
constexpr int64_t Int64Min = std::numeric_limits<int64_t>::min();

std::optional<int64_t> AddChecked(int64_t a, int64_t b) {
    if ((b > 0 && a > Int64Max - b) || (b < 0 && a < Int64Min - b)) return std::nullopt;
    return a + b;
}

std::optional<int64_t> SubChecked(int64_t a, int64_t b) {
    if ((b < 0 && a > Int64Max + b) || (b > 0 && a < Int64Min + b)) return std::nullopt;
    return a - b;
}

// For b >= 1 (a year's length): the bounds are truncated quotients, exact for a positive b.
std::optional<int64_t> MulChecked(int64_t a, int64_t b) {
    if (b <= 0) return b == 0 ? std::optional<int64_t>(0) : std::nullopt;
    if (a > Int64Max / b || a < Int64Min / b) return std::nullopt;
    return a * b;
}

// leapYearsBefore: the signed count of the years the rule selects in [0, y), or minus those in [y, 0).
int64_t LeapYearsBefore(int64_t y, const LeapRule& r) {
    int64_t a = y >= 0 ? 0 : y, b = y >= 0 ? y : 0, sign = y >= 0 ? 1 : -1;
    int64_t count = MultiplesIn(a, b, r.n, r.offset);
    int64_t s = -1;
    for (int64_t d : r.except) {
        count += s * MultiplesIn(a, b, d, r.offset);
        s = -s;
    }
    return sign * count;
}

double MeanLeap(const LeapRule& r) {
    double m = 1.0 / static_cast<double>(r.n);
    double s = -1;
    for (int64_t d : r.except) {
        m += s / static_cast<double>(d);
        s = -s;
    }
    return m;
}

// yearShape's base: the months and every day outside them with no leap rule; without months, bundles.year.steps or 1.
int64_t BaseLength(const OWCalendarConfig& cal) {
    if (!cal.has_months) return cal.year_steps.value_or(1);
    int64_t base = 0;
    for (int64_t len : cal.month_lengths) base += len;
    for (const OWCalendarIntercalary& ic : cal.intercalary)
        if (!ic.every_years) ++base;
    return base;
}

// -- the size bounds and the longest year (serial 149) --------------------------------------------------------------

// Longer than 256 code points, the string as decoded: UTF-8 (WTF-8 for a lone surrogate, one code point) counted by
// its lead bytes, untrimmed and not normalised.
bool TooLong(std::string_view s) {
    if (s.size() <= MaxText) return false;
    size_t points = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++points;
    return points > MaxText;
}
bool TooLongIfThere(const std::optional<std::string>& s) { return s && TooLong(std::string_view(*s)); }

// The profile's last two refusals: the size bounds, and the longest year (the months' lengths plus every entry in
// intercalary, whether or not one year earns them all) at most 2^53 - 1.
bool WithinBounds(const OWCalendarConfig& cal) {
    if (cal.eras.size() > MaxEras || cal.month_names.size() > MaxMonths || cal.intercalary.size() > MaxIntercalary)
        return false;
    if (cal.has_week && (cal.week_length > static_cast<int64_t>(MaxWeek) || cal.week_names.size() > MaxWeek)) return false;
    if (TooLong(cal.grain) || TooLongIfThere(cal.step_name) || TooLongIfThere(cal.format) ||
        TooLongIfThere(cal.format_intercalary))
        return false;
    for (const OWCalendarEra& e : cal.eras)
        if (TooLong(e.name) || TooLongIfThere(e.abbrev)) return false;
    for (const std::string& n : cal.month_names)
        if (TooLong(n)) return false;
    for (const std::string& n : cal.week_names)
        if (TooLong(n)) return false;
    for (const OWCalendarIntercalary& ic : cal.intercalary)
        if (TooLong(ic.name) || ic.except.size() > MaxExcept) return false;
    if (cal.has_months) {
        // At most 64 lengths of at most 2^53 - 1 each: the sum stays inside int64.
        int64_t longest = static_cast<int64_t>(cal.intercalary.size());
        for (int64_t len : cal.month_lengths) longest += len;
        if (longest > MaxSafeInt) return false;
    }
    return true;
}

constexpr int MaxYearCorrection = 10000;

// The first step of year index y, or nothing when it lies past int64: the one checked reading of a year's start every
// path takes. The product and each leap count share y's sign, so a sum that fits never passed through one that did not.
std::optional<int64_t> YearStart(const OWCalendarConfig& cal, int64_t y) {
    std::optional<int64_t> start = MulChecked(y, BaseLength(cal));
    for (const LeapRule& r : LeapRules(cal, false)) {
        if (!start) return std::nullopt;
        start = AddChecked(*start, LeapYearsBefore(y, r));
    }
    return start;
}

// True when year index y opens after `step`; a year that opens past int64 opens after every step when y is above 0,
// and before every step when it is below.
bool OpensAfter(const OWCalendarConfig& cal, int64_t step, int64_t y) {
    const std::optional<int64_t> start = YearStart(cal, y);
    return start ? step < *start : y > 0;
}

// How many steps into year index y `step` lies: exact where the year itself opens past int64 (a step near the bottom
// of the range), since only the difference of the quotients is multiplied back.
int64_t IntoYear(const OWCalendarConfig& cal, int64_t step, int64_t y) {
    const int64_t base = BaseLength(cal);
    if (base <= 0) return 0;  // a hand-built year of no steps: nothing to count into
    int64_t n = (FloorDiv(step, base) - y) * base + FloorMod(step, base);
    for (const LeapRule& r : LeapRules(cal, false)) n -= LeapYearsBefore(y, r);
    return n;
}

// -- the year's days ----------------------------------------------------------------------------------------------

struct Position {
    int64_t abs_year = 0;
    int64_t offset = 0;
    enum class Kind { None, Month, Intercalary } kind = Kind::None;
    int64_t month = 0, day = 0;
    size_t ic = 0;
    int64_t skipped_in_year = 0;  // the days outside the week before this one in its year (in_week false)
};

// positionOf with yearSlots walked by arithmetic: the days before month 1, then each month and the days after it, in
// the list's order. The reader refuses a day after a month the year does not have, so every step of a year has a slot;
// the walk's end returns no slot only as a guard.
Position PositionOf(const OWCalendarConfig& cal, int64_t step) {
    Position p;
    p.abs_year = AbsoluteYear(cal, step);
    p.offset = IntoYear(cal, step, p.abs_year);
    if (!cal.has_months) return p;
    int64_t at = 0;
    auto days_after = [&](int64_t month) -> bool {
        for (size_t i = 0; i < cal.intercalary.size(); ++i) {
            const OWCalendarIntercalary& ic = cal.intercalary[i];
            if (ic.after_month != month || !IntercalaryInYear(cal, ic, p.abs_year)) continue;
            if (at == p.offset) {
                p.kind = Position::Kind::Intercalary;
                p.ic = i;
                return true;
            }
            if (!ic.in_week) ++p.skipped_in_year;
            ++at;
        }
        return false;
    };
    if (days_after(0)) return p;
    for (size_t m = 0; m < cal.month_lengths.size(); ++m) {
        int64_t len = cal.month_lengths[m];
        if (p.offset >= at && p.offset - at < len) {
            p.kind = Position::Kind::Month;
            p.month = static_cast<int64_t>(m) + 1;
            p.day = p.offset - at + 1;
            return p;
        }
        at += len;
        if (days_after(static_cast<int64_t>(m) + 1)) return p;
    }
    return p;
}

std::optional<std::string> Weekday(const OWCalendarConfig& cal, int64_t step, const Position& pos) {
    if (!cal.has_week || cal.week_length < 1 || static_cast<int64_t>(cal.week_names.size()) != cal.week_length)
        return std::nullopt;
    if (cal.week_nested) {
        if (pos.kind != Position::Kind::Month) return std::nullopt;
        return cal.week_names[static_cast<size_t>(FloorMod(pos.day - 1, cal.week_length))];
    }
    // Free: the counted steps leave out the in_week false days; counted 0 is names[0].
    if (pos.kind == Position::Kind::Intercalary && !cal.intercalary[pos.ic].in_week) return std::nullopt;
    int64_t base = 0;
    for (const OWCalendarIntercalary& ic : cal.intercalary)
        if (!ic.in_week && !ic.every_years) ++base;
    int64_t before = pos.abs_year * base;
    for (const LeapRule& r : LeapRules(cal, true)) before += LeapYearsBefore(pos.abs_year, r);
    int64_t counted = step - before - pos.skipped_in_year;
    return cal.week_names[static_cast<size_t>(FloorMod(counted, cal.week_length))];
}

// -- the template -------------------------------------------------------------------------------------------------

constexpr char32_t EmptyKnown = 0xE000;  // the SDK's marker for a known token with no value (never NUL)
constexpr char32_t MiddleDot = 0x00B7;

// JavaScript's \s (and String.prototype.trim's set): WhiteSpace and LineTerminator. Not U+0085, which Unicode's
// White_Space holds; U+FEFF, which it does not.
bool JsSpace(char32_t c) {
    switch (c) {
        case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x20: case 0xA0: case 0x1680: case 0x2028:
        case 0x2029: case 0x202F: case 0x205F: case 0x3000: case 0xFEFF:
            return true;
        default:
            return c >= 0x2000 && c <= 0x200A;
    }
}
bool Sep(char32_t c) { return c == ',' || c == ';' || c == MiddleDot; }

const std::optional<std::string>* TokenValue(const OWCalendarTokens& v, std::string_view token) {
    if (token == "day") return &v.day;
    if (token == "month") return &v.month;
    if (token == "weekday") return &v.weekday;
    if (token == "year") return &v.year;
    if (token == "era") return &v.era;
    if (token == "step") return &v.step;
    if (token == "intercalary") return &v.intercalary;
    return nullptr;
}

}  // namespace

// -- reading the value --------------------------------------------------------------------------------------------

std::optional<OWCalendarConfig> ReadValue(const OWJsonValue& raw) {
    if (raw.IsNull()) return std::nullopt;
    if (raw.IsString()) {
        std::optional<OWJsonValue> parsed = JsonParse(raw.Text());
        if (!parsed) return std::nullopt;
        return ReadConfig(*parsed);
    }
    return ReadConfig(raw);
}

std::optional<OWCalendarConfig> ReadConfig(const OWJsonValue& value) {
    std::optional<OWCalendarConfig> cal = ReadConfigPastTheBounds(value);
    if (cal && !WithinBounds(*cal)) return std::nullopt;
    return cal;
}

std::optional<OWCalendarConfig> ReadConfigPastTheBounds(const OWJsonValue& value) {
    // readCalendarConfig, rule by rule; an array is an object to typeof, and has no version.
    if (!value.IsObject()) return std::nullopt;
    const OWJsonValue* cfg = &value;
    const OWJsonValue* version = cfg->Find("version");
    if (!NumberIs(version, 1) && !NumberIs(version, 2)) return std::nullopt;
    const OWJsonValue* grain = cfg->Find("grain");
    // The profile's grain is a string with something left after trimming the room profile's White_Space set.
    if (!IsString(grain) || OWMessage::Trim(grain->Text()).empty()) return std::nullopt;

    const OWJsonValue* bundles = cfg->Find("bundles");
    // months: absent when falsy (null, false, 0, ""), as `if (months)` reads it.
    const OWJsonValue* months = Prop(bundles, "months");
    const OWJsonValue *names = nullptr, *lengths = nullptr;
    if (Truthy(months)) {
        names = Prop(months, "names");
        lengths = Prop(months, "lengths");
        if (!IsArray(names) || !IsArray(lengths) || names->Size() != lengths->Size() || names->Size() == 0)
            return std::nullopt;
        for (const OWJsonValue& n : names->Items())
            if (!n.IsString()) return std::nullopt;
    }
    // eras and intercalary: absent only for null; anything else that is not a list refuses (false, 0, "" too).
    const OWJsonValue* eras = cfg->Find("eras");
    if (!Nullish(eras) && !eras->IsArray()) return std::nullopt;
    if (!Nullish(eras)) {
        for (const OWJsonValue& e : eras->Items()) {
            const OWJsonValue* end = Prop(&e, "end");
            const OWJsonValue* base = Prop(&e, "year_base");
            if (!IsString(Prop(&e, "name")) || !IsSafeInteger(Prop(&e, "start")) ||
                (!Nullish(end) && !IsSafeInteger(end)) || (!Nullish(base) && !NumberIs(base, 0) && !NumberIs(base, 1)))
                return std::nullopt;
        }
    }
    const OWJsonValue* inter = cfg->Find("intercalary");
    if (!Nullish(inter)) {
        if (!inter->IsArray()) return std::nullopt;
        for (const OWJsonValue& i : inter->Items())
            if (!IsString(Prop(&i, "name")) || !IsInteger(Prop(&i, "after_month"))) return std::nullopt;
    }
    // Every divisor and step size a whole number from 1.
    if (names)
        for (const OWJsonValue& l : lengths->Items())
            if (!IsPositiveInt(&l)) return std::nullopt;
    const OWJsonValue* year = Prop(bundles, "year");
    if (!Nullish(year) && !IsPositiveInt(Prop(year, "steps"))) return std::nullopt;
    const OWJsonValue* week = Prop(bundles, "week");
    const OWJsonValue* week_names = Prop(week, "names");
    if (!Nullish(week)) {
        if (!IsPositiveInt(Prop(week, "length")) || !IsArray(week_names)) return std::nullopt;
        for (const OWJsonValue& n : week_names->Items())
            if (!n.IsString()) return std::nullopt;
    }
    bool v2 = NumberIs(version, 2);
    if (!Nullish(inter)) {
        for (const OWJsonValue& i : inter->Items()) {
            const OWJsonValue* every = Prop(&i, "every_years");
            if (!Nullish(every) && !IsPositiveInt(every)) return std::nullopt;
            if (!v2) continue;  // version 1 reads except and offset as unknown keys
            // leapRuleProblem: neither key without every_years; offset whole; except a strictly ascending chain of
            // multiples, the first above every_years.
            const OWJsonValue* ex = Prop(&i, "except");
            const OWJsonValue* off = Prop(&i, "offset");
            if (Nullish(ex) && Nullish(off)) continue;
            if (Nullish(every)) return std::nullopt;
            if (!Nullish(off) && !IsSafeInteger(off)) return std::nullopt;
            if (!Nullish(ex)) {
                if (!ex->IsArray()) return std::nullopt;
                int64_t prev = Int(every);
                for (const OWJsonValue& d : ex->Items()) {
                    if (!IsPositiveInt(&d)) return std::nullopt;
                    int64_t n = Int(&d);
                    if (n <= prev || n % prev != 0) return std::nullopt;
                    prev = n;
                }
            }
        }
        // A day placed after a month the year does not have has no position, and a reader never invents one: an
        // after_month below the first month or past the last is not a calendar, and with no months no intercalary day
        // has a place between months at all, 0 included.
        double month_count = names ? static_cast<double>(names->Size()) : 0.0;
        for (const OWJsonValue& i : inter->Items()) {
            double am = JsNumber(*Prop(&i, "after_month"));
            if (month_count == 0 || am < 0 || am > month_count) return std::nullopt;
        }
    }

    // Read: every value checked above.
    OWCalendarConfig cal;
    cal.version = v2 ? 2 : 1;
    cal.grain = grain->Text();
    if (const OWJsonValue* sn = cfg->Find("step_name"); IsString(sn)) cal.step_name = sn->Text();
    if (names) {
        cal.has_months = true;
        for (const OWJsonValue& n : names->Items()) cal.month_names.push_back(n.Text());
        for (const OWJsonValue& l : lengths->Items()) cal.month_lengths.push_back(Int(&l));
    }
    if (!Nullish(year)) cal.year_steps = Int(Prop(year, "steps"));
    if (!Nullish(week)) {
        cal.has_week = true;
        cal.week_length = Int(Prop(week, "length"));
        for (const OWJsonValue& n : week_names->Items()) cal.week_names.push_back(n.Text());
        const OWJsonValue* mode = Prop(week, "mode");
        cal.week_nested = IsString(mode) && mode->Text() == "nested";
    }
    if (!Nullish(eras)) {
        for (const OWJsonValue& e : eras->Items()) {
            OWCalendarEra era;
            era.name = Prop(&e, "name")->Text();
            // An abbrev that is not a string is ignored, as if absent (the profile's ruling of 2026-11-27).
            if (const OWJsonValue* a = Prop(&e, "abbrev"); IsString(a)) era.abbrev = a->Text();
            era.start = Int(Prop(&e, "start"));
            if (const OWJsonValue* end = Prop(&e, "end"); !Nullish(end)) era.end = Int(end);
            const OWJsonValue* restart = Prop(&e, "restart");
            era.restart = !(restart && restart->IsBool() && !restart->AsBool());
            if (const OWJsonValue* base = Prop(&e, "year_base"); !Nullish(base)) era.year_base = NumberIs(base, 0) ? 0 : 1;
            const OWJsonValue* dir = Prop(&e, "direction");
            era.down = IsString(dir) && dir->Text() == "down";
            const OWJsonValue* closed = Prop(&e, "closed");
            era.closed = Truthy(closed);
            cal.eras.push_back(std::move(era));
        }
    }
    if (!Nullish(inter)) {
        for (const OWJsonValue& i : inter->Items()) {
            OWCalendarIntercalary ic;
            ic.name = Prop(&i, "name")->Text();
            ic.after_month = Int(Prop(&i, "after_month"));
            if (const OWJsonValue* every = Prop(&i, "every_years"); !Nullish(every)) ic.every_years = Int(every);
            if (v2) {
                if (const OWJsonValue* ex = Prop(&i, "except"); !Nullish(ex))
                    for (const OWJsonValue& d : ex->Items()) ic.except.push_back(Int(&d));
                if (const OWJsonValue* off = Prop(&i, "offset"); !Nullish(off)) ic.offset = Int(off);
            }
            const OWJsonValue* in_week = Prop(&i, "in_week");
            ic.in_week = !(in_week && in_week->IsBool() && !in_week->AsBool());
            cal.intercalary.push_back(std::move(ic));
        }
    }
    if (const OWJsonValue* f = cfg->Find("format"); IsString(f)) cal.format = f->Text();
    if (const OWJsonValue* f = cfg->Find("format_intercalary"); IsString(f)) cal.format_intercalary = f->Text();
    cal.raw = value;
    return cal;
}

std::vector<OWWorldCalendar> WorldCalendars(const std::vector<OWJsonValue>& elements) {
    std::vector<OWWorldCalendar> out;
    for (const OWJsonValue& el : elements) {
        const OWJsonValue* field = Prop(&el, Field);
        if (!field) continue;
        std::optional<OWCalendarConfig> cal = ReadValue(*field);
        if (!cal) continue;
        const OWJsonValue* id = el.Find("id");
        const OWJsonValue* name = el.Find("name");
        // `el.name || '(unnamed calendar)'`: an empty or missing name.
        std::string shown = IsString(name) && !name->Text().empty() ? name->Text()
                            : Truthy(name)                          ? JsString(*name)
                                                                    : "(unnamed calendar)";
        out.push_back({IsString(id) ? id->Text() : std::string(), shown, std::move(*cal)});
    }
    return out;
}

const char* const WorldKey = "x_calendar";

namespace {

// The calendar of the first element whose id is `id` as written and whose calendar reads: only an element whose id is a
// string can match (WorldCalendars gives a non-string id as "").
std::optional<OWWorldCalendar> CalendarOfId(const std::vector<OWJsonValue>& elements, const std::string& id) {
    std::vector<OWJsonValue> holding;
    for (const OWJsonValue& el : elements) {
        const OWJsonValue* own = Prop(&el, "id");
        if (IsString(own) && own->Text() == id) holding.push_back(el);
    }
    std::vector<OWWorldCalendar> found = WorldCalendars(holding);
    if (found.empty()) return std::nullopt;
    return std::move(found[0]);
}

// The world's only calendar, or none when it holds several (or none).
std::optional<OWWorldCalendar> OnlyCalendar(const std::vector<OWJsonValue>& elements) {
    std::vector<OWWorldCalendar> all = WorldCalendars(elements);
    if (all.size() == 1) return std::move(all[0]);
    return std::nullopt;
}

}  // namespace

std::optional<OWWorldCalendar> SpeakingCalendar(const OWJsonValue& world, const std::vector<OWJsonValue>& elements) {
    const OWJsonValue* named = Prop(&world, WorldKey);
    if (Nullish(named)) return OnlyCalendar(elements);
    if (!named->IsString()) return std::nullopt;
    return CalendarOfId(elements, named->Text());
}

std::optional<int64_t> WorldNow(const OWJsonValue& world) {
    if (!world.IsObject()) return std::nullopt;
    for (const char* key : {"time_current", "time_range_current"})
        if (std::optional<int64_t> now = OWLensView::WholeNumber(world.Find(key)); now && *now != 0) return now;
    return std::nullopt;
}

std::optional<OWWorldCalendar> ResolveCalendar(const std::vector<OWJsonValue>& elements,
                                               const std::optional<std::string>& activeId) {
    // `!activeId`: null and "" choose none.
    if (!activeId || activeId->empty()) return std::nullopt;
    return CalendarOfId(elements, *activeId);
}

std::optional<OWWorldCalendar> ResolveCalendarNeverChosen(const std::vector<OWJsonValue>& elements, bool fallbackToOnly) {
    if (!fallbackToOnly) return std::nullopt;
    return OnlyCalendar(elements);
}

// -- arithmetic ---------------------------------------------------------------------------------------------------

int64_t FloorDiv(int64_t a, int64_t b) {
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

// The remainder taken first, so a = -2^63 never multiplies back past int64.
int64_t FloorMod(int64_t a, int64_t b) {
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return r;
}

bool IntercalaryInYear(const OWCalendarConfig& /*cal*/, const OWCalendarIntercalary& ic, int64_t year) {
    if (!ic.every_years) return true;
    return RuleHolds({*ic.every_years, ic.except, ic.offset}, year);
}

int64_t YearStartStep(const OWCalendarConfig& cal, int64_t year) {
    return YearStart(cal, year).value_or(Int64Min);
}

int64_t YearLength(const OWCalendarConfig& cal, int64_t year) {
    int64_t len = BaseLength(cal);
    for (const LeapRule& r : LeapRules(cal, false))
        if (RuleHolds(r, year)) ++len;
    return len;
}

int64_t AbsoluteYear(const OWCalendarConfig& cal, int64_t step) {
    // A seed on the mean year length (leap days included), then bounded laps of correction.
    double mean = static_cast<double>(BaseLength(cal));
    for (const LeapRule& r : LeapRules(cal, false)) mean += MeanLeap(r);
    // From 2^63 on (a year of one step, near the top) the seed is int64's bound, never a cast past it.
    const double seed = std::floor(static_cast<double>(step) / mean);
    if (std::isnan(seed)) return 0;
    int64_t y = seed >= 9223372036854775807.0 ? Int64Max : seed <= -9223372036854775808.0 ? Int64Min : static_cast<int64_t>(seed);
    // Each lap reads the year's start checked: a start past int64 lies beyond every step on its side, so a year near
    // the top of the range is found, never a wrapped start (which read as "not yet" for all 10,000 laps).
    for (int i = 0; i < MaxYearCorrection && y > Int64Min && OpensAfter(cal, step, y); ++i) --y;
    for (int i = 0; i < MaxYearCorrection && y < Int64Max && !OpensAfter(cal, step, y + 1); ++i) ++y;
    return y;
}

std::vector<OWEraDomain> EraDomains(const OWCalendarConfig& cal) {
    const std::vector<OWCalendarEra>& eras = cal.eras;
    // resolveEraDomains: sorted by start (a stable sort, so list order within a start).
    std::vector<int> sorted(eras.size());
    for (size_t i = 0; i < eras.size(); ++i) sorted[i] = static_cast<int>(i);
    std::stable_sort(sorted.begin(), sorted.end(), [&](int a, int b) { return eras[a].start < eras[b].start; });
    std::vector<OWEraDomain> out;
    for (size_t k = 0; k < sorted.size(); ++k) {
        const OWCalendarEra& era = eras[sorted[k]];
        if (era.down) {
            // [end or the beginning, pivot)
            out.push_back({sorted[k], era.end, era.start});
            continue;
        }
        // [start, end or the next up era's start or no end): a down era never ends an up one.
        std::optional<int64_t> hi = era.end;
        if (!hi)
            for (size_t j = k + 1; j < sorted.size(); ++j)
                if (!eras[sorted[j]].down) {
                    hi = eras[sorted[j]].start;
                    break;
                }
        out.push_back({sorted[k], era.start, hi});
    }
    return out;
}

int EraForStep(const OWCalendarConfig& cal, int64_t step) {
    int best = -1;
    for (const OWEraDomain& d : EraDomains(cal)) {
        if ((d.lo && step < *d.lo) || (d.hi && step >= *d.hi)) continue;
        // The latest start, then up over down, then the later in the list.
        const OWCalendarEra& era = cal.eras[static_cast<size_t>(d.era)];
        if (best < 0) {
            best = d.era;
            continue;
        }
        const OWCalendarEra& b = cal.eras[static_cast<size_t>(best)];
        if (era.start != b.start ? era.start > b.start : era.down != b.down ? !era.down : d.era > best) best = d.era;
    }
    return best;
}

int64_t DisplayYear(const OWCalendarConfig& cal, int64_t step, int era) {
    int64_t abs = AbsoluteYear(cal, step);
    if (era < 0 || era >= static_cast<int>(cal.eras.size())) return abs;
    const OWCalendarEra& e = cal.eras[era];
    if (!e.restart) return abs;
    // A down era counts back from the year holding the step before its pivot, which is year_base. A year past int64
    // has none: the int64 minimum.
    const std::optional<int64_t> d = e.down ? SubChecked(AbsoluteYear(cal, e.start - 1), abs) : SubChecked(abs, AbsoluteYear(cal, e.start));
    const std::optional<int64_t> shown = d ? AddChecked(*d, e.year_base) : std::nullopt;
    return shown.value_or(Int64Min);
}

std::optional<std::string> WeekdayForStep(const OWCalendarConfig& cal, int64_t step) {
    if (IsPastExactRange(cal, step)) return std::nullopt;
    return Weekday(cal, step, PositionOf(cal, step));
}

bool IsPastExactRange(const OWCalendarConfig& cal, int64_t step) {
    // The step first: the year arithmetic is exact only from inside the line (and safe in int64 from there).
    if (OutsideSafe(step)) return true;
    int64_t abs = AbsoluteYear(cal, step);
    // Each leap rule's offset (0 on version 1, which reads no offset); a step, a year and an offset each within
    // 2^53 - 1, so every sum here stays inside int64.
    for (const LeapRule& r : LeapRules(cal, false))
        if (OutsideSafe(abs + r.offset)) return true;
    return OutsideSafe(DisplayYear(cal, step, EraForStep(cal, step)));
}

OWCalendarBreakdown Breakdown(const OWCalendarConfig& cal, int64_t step) {
    OWCalendarBreakdown b;
    b.step = step;
    if (IsPastExactRange(cal, step)) return b;  // a plain number: every other field absent
    Position pos = PositionOf(cal, step);
    b.abs_year = pos.abs_year;
    b.era = EraForStep(cal, step);
    b.year = DisplayYear(cal, step, b.era);
    if (pos.kind == Position::Kind::Month) {
        b.month = pos.month;
        b.month_name = cal.month_names[static_cast<size_t>(pos.month - 1)];
        b.day = pos.day;
    } else if (pos.kind == Position::Kind::Intercalary) {
        b.intercalary = cal.intercalary[pos.ic].name;
    }
    b.weekday = Weekday(cal, step, pos);
    return b;
}

std::string EraLabel(const OWCalendarEra& era) { return era.abbrev ? *era.abbrev : era.name; }

std::string FormatStep(const OWCalendarConfig& cal, int64_t step) {
    OWCalendarBreakdown b = Breakdown(cal, step);
    if (!b.year) return std::to_string(step);  // past the exact range: the plain step, never a rounded label
    OWCalendarTokens v;
    if (b.day) v.day = std::to_string(*b.day);
    v.month = b.month_name;
    v.weekday = b.weekday;
    v.year = std::to_string(*b.year);
    if (b.era >= 0) v.era = EraLabel(cal.eras[static_cast<size_t>(b.era)]);
    v.step = std::to_string(step);
    v.intercalary = b.intercalary;
    std::string tmpl = b.intercalary ? cal.format_intercalary.value_or("{intercalary}, {year} {era}")
                                     : cal.format.value_or(cal.has_months ? "{day} {month}, {year} {era}" : "{year} {era}");
    return RenderTemplate(tmpl, v);
}

std::string FormatStep(const std::optional<OWCalendarConfig>& cal, int64_t step) {
    return cal ? FormatStep(*cal, step) : std::to_string(step);
}

std::string RenderTemplate(std::string_view tmpl, const OWCalendarTokens& values) {
    // 1. /\{([a-z_]+)\}/g: a known token takes its value, or the marker when it has none; an unknown one stays.
    std::string filled;
    for (size_t i = 0; i < tmpl.size();) {
        if (tmpl[i] == '{') {
            size_t j = i + 1;
            while (j < tmpl.size() && ((tmpl[j] >= 'a' && tmpl[j] <= 'z') || tmpl[j] == '_')) ++j;
            if (j > i + 1 && j < tmpl.size() && tmpl[j] == '}') {
                std::string_view token = tmpl.substr(i + 1, j - i - 1);
                if (const std::optional<std::string>* v = TokenValue(values, token)) {
                    if (*v && !(*v)->empty()) filled += **v;
                    else OWUnicode::AppendUtf8(filled, EmptyKnown);
                } else {
                    filled.append(tmpl.substr(i, j - i + 1));
                }
                i = j + 1;
                continue;
            }
        }
        filled.push_back(tmpl[i]);
        ++i;
    }
    std::u32string s = OWUnicode::Decode(filled);

    // 2. /\s*[,;·]?\s*\s*[,;·]?\s*/g -> ' ': each marker with the white space and one separator on each side.
    std::u32string a;
    size_t cursor = 0;  // where the regex resumes (the end of the last match)
    for (size_t e = 0; e < s.size(); ++e) {
        if (s[e] != EmptyKnown) continue;
        // The earliest start at or after the cursor from which \s*[,;·]?\s* reaches the marker.
        size_t q = e;
        while (q > cursor && JsSpace(s[q - 1])) --q;
        if (q > cursor && Sep(s[q - 1])) {
            --q;
            while (q > cursor && JsSpace(s[q - 1])) --q;
        }
        size_t r = e + 1;
        while (r < s.size() && JsSpace(s[r])) ++r;
        if (r < s.size() && Sep(s[r])) ++r;
        while (r < s.size() && JsSpace(s[r])) ++r;
        a.append(s, cursor, q - cursor);
        a.push_back(U' ');
        cursor = r;
        e = r - 1;
    }
    a.append(s, cursor, std::u32string::npos);

    // 3. /\s{2,}/g -> ' '.
    std::u32string b;
    for (size_t i = 0; i < a.size();) {
        if (JsSpace(a[i])) {
            size_t j = i;
            while (j < a.size() && JsSpace(a[j])) ++j;
            if (j - i >= 2) b.push_back(U' ');
            else b.push_back(a[i]);
            i = j;
        } else {
            b.push_back(a[i++]);
        }
    }

    // 4. .trim(), then /^[\s,;·]+|[\s,;·]+$/g -> '': the edges' white space and separators.
    size_t lo = 0, hi = b.size();
    while (lo < hi && JsSpace(b[lo])) ++lo;
    while (hi > lo && JsSpace(b[hi - 1])) --hi;
    while (lo < hi && (JsSpace(b[lo]) || Sep(b[lo]))) ++lo;
    while (hi > lo && (JsSpace(b[hi - 1]) || Sep(b[hi - 1]))) --hi;
    return OWUnicode::Encode(std::u32string_view(b).substr(lo, hi - lo));
}

// -- reading a typed date (index.ts parseDate, absYearForEraYear) ---------------------------------------------------

namespace {

// JavaScript's toLowerCase, from the core's case folding (Unicode 15.1): the two agree but on the code points below
// (measured against Node 22's toLowerCase over every code point, which differs further only on letters newer than the
// core's tables). A lowercase letter that folds to another lowercase form, and a Cherokee small letter (which folds to
// its capital), are left as they are; a Cherokee capital lowers to its small letter; U+0130 is i and U+0307. Final
// sigma, the one rule that reads a neighbour, is not reproduced (nor in the Godot and Unity SDKs).
bool LowerKeeps(char32_t c) {
    switch (c) {
        case 0x00B5: case 0x017F: case 0x0345: case 0x03C2: case 0x03D0: case 0x03D1: case 0x03D5: case 0x03D6:
        case 0x03F0: case 0x03F1: case 0x03F5: case 0x1E9B: case 0x1FBE: case 0x1FD3: case 0x1FE3: case 0xFB05:
            return true;
        default:
            return (c >= 0x1C80 && c <= 0x1C88) || (c >= 0x13F8 && c <= 0x13FD) || (c >= 0xAB70 && c <= 0xABBF);
    }
}

void AppendLower(std::u32string& out, char32_t c) {
    if (c == 0x0130) {
        out.push_back(U'i');
        out.push_back(0x0307);
    } else if (c >= 0x13A0 && c <= 0x13EF) {
        out.push_back(0xAB70 + (c - 0x13A0));
    } else if (c >= 0x13F0 && c <= 0x13F5) {
        out.push_back(0x13F8 + (c - 0x13F0));
    } else {
        out.push_back(LowerKeeps(c) ? c : OWUnicode::SimpleFold(c));
    }
}

// String.prototype.trim: JavaScript's white space off both ends.
std::string JsTrim(std::string_view s) {
    std::u32string cps = OWUnicode::Decode(s);
    size_t lo = 0, hi = cps.size();
    while (lo < hi && JsSpace(cps[lo])) ++lo;
    while (hi > lo && JsSpace(cps[hi - 1])) --hi;
    return OWUnicode::Encode(std::u32string_view(cps).substr(lo, hi - lo));
}

// index.ts normalize: lowercased, commas and points to spaces, white space runs to one space, trimmed, then a space on
// each side (so a name is matched only as a whole run of words).
std::string Normalize(std::string_view s) {
    std::u32string lower;
    for (char32_t c : OWUnicode::Decode(s)) AppendLower(lower, c);
    std::u32string out = U" ";
    bool gap = false;
    for (char32_t c : lower) {
        if (c == U',' || c == U'.' || JsSpace(c)) {
            gap = out.size() > 1;
            continue;
        }
        if (gap) out.push_back(U' ');
        gap = false;
        out.push_back(c);
    }
    out.push_back(U' ');
    return OWUnicode::Encode(out);
}

// A string's JavaScript length: UTF-16 code units, a character above U+FFFF two.
size_t Utf16Length(std::string_view s) {
    size_t n = 0;
    for (char32_t c : OWUnicode::Decode(s)) n += c > 0xFFFF ? 2 : 1;
    return n;
}

// /^-?\d+$/ with no u flag: an optional minus and ASCII digits, nothing else.
bool IsBareInt(std::string_view s) {
    size_t i = !s.empty() && s[0] == '-' ? 1 : 0;
    if (i == s.size()) return false;
    for (; i < s.size(); ++i)
        if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

// Such a run as an int64, or none past it (the SDK reads it as a double).
std::optional<int64_t> ParseInt(std::string_view s) {
    bool negative = !s.empty() && s[0] == '-';
    std::string_view digits = negative ? s.substr(1) : s;
    size_t first = digits.find_first_not_of('0');
    if (first == std::string_view::npos) return 0;
    digits = digits.substr(first);
    uint64_t n = 0;
    const uint64_t limit = negative ? 9223372036854775808ULL : 9223372036854775807ULL;
    for (char c : digits) {
        uint64_t d = static_cast<uint64_t>(c - '0');
        if (n > (limit - d) / 10) return std::nullopt;
        n = n * 10 + d;
    }
    if (negative) return n == 9223372036854775808ULL ? INT64_MIN : -static_cast<int64_t>(n);
    return static_cast<int64_t>(n);
}

// `rest` with the first match of `name`'s normalized form put out as one space, or none when it is not there. Both are
// normalized UTF-8 opening and closing on a space, so a byte match falls on whole words.
std::optional<std::string> Eat(const std::string& rest, std::string_view name) {
    std::string needle = Normalize(name);
    size_t at = rest.find(needle);
    if (at == std::string::npos) return std::nullopt;
    return rest.substr(0, at) + " " + rest.substr(at + needle.size());
}

// How many steps into year `y` the intercalary day `target` falls (when given), else day `day` of month `month`; -1
// when that year has no such day. PositionOf's walk, the other way.
int64_t OffsetInYear(const OWCalendarConfig& cal, int64_t y, int64_t month, int64_t day, std::optional<size_t> target) {
    int64_t pos = 0;
    for (size_t after = 0; after <= cal.month_lengths.size(); ++after) {
        if (after > 0) {
            int64_t days = cal.month_lengths[after - 1];
            if (!target && static_cast<int64_t>(after) == month) return day >= 1 && day <= days ? pos + day - 1 : -1;
            pos += days;
        }
        for (size_t i = 0; i < cal.intercalary.size(); ++i) {
            const OWCalendarIntercalary& ic = cal.intercalary[i];
            if (ic.after_month != static_cast<int64_t>(after) || !IntercalaryInYear(cal, ic, y)) continue;
            if (target && *target == i) return pos;
            ++pos;
        }
    }
    return -1;
}

struct DateAt {
    std::optional<int64_t> month;
    int64_t day = 1;
    std::optional<size_t> intercalary;
};

OWCalendarParse Ok(int64_t step) { return {step, std::string()}; }
OWCalendarParse Err(std::string message) { return {std::nullopt, std::move(message)}; }

// The step of `at` in year index `y`, or an error: no month and no intercalary day is the year's first step.
// A step past int64 is no step: `past` is then 1 above the top or -1 below the bottom, for Parse to place or refuse
// (never a wrapped step).
OWCalendarParse ResolveInYear(const OWCalendarConfig& cal, int64_t y, const DateAt& at, int& past) {
    past = 0;
    int64_t offset = 0;
    if (at.month || at.intercalary) {
        offset = OffsetInYear(cal, y, at.month.value_or(0), at.day, at.intercalary);
        if (offset < 0) {
            if (at.intercalary) return Err(cal.intercalary[*at.intercalary].name + " does not occur in that year");
            return Err("that day does not exist in that month");
        }
    }
    const std::optional<int64_t> start = YearStart(cal, y);
    const std::optional<int64_t> step = start ? AddChecked(*start, offset) : std::nullopt;
    if (!step) {
        past = y > 0 ? 1 : -1;
        return Err("");
    }
    return Ok(*step);
}

// The year index of `year` in era `era`, or nothing past int64.
std::optional<int64_t> AbsYearChecked(const OWCalendarConfig& cal, int era, int64_t year) {
    if (era < 0 || era >= static_cast<int>(cal.eras.size())) return year;
    const OWCalendarEra& e = cal.eras[static_cast<size_t>(era)];
    if (!e.restart) return year;
    const std::optional<int64_t> counted = SubChecked(year, e.year_base);
    if (!counted) return std::nullopt;
    return e.down ? SubChecked(AbsoluteYear(cal, e.start - 1), *counted) : AddChecked(AbsoluteYear(cal, e.start), *counted);
}

// Where AbsYearChecked went past int64: 1 above the top, -1 below the bottom (a down era counts back, so a large year
// lies low).
int PastSide(const OWCalendarEra& e, int64_t year) {
    const bool up = year >= e.year_base;
    return e.down ? (up ? -1 : 1) : (up ? 1 : -1);
}

// The era holding every step past int64 on `side` (1 above, -1 below), or -1: EraForStep's choice among the ranges
// open on that side.
int EraPast(const OWCalendarConfig& cal, int side) {
    int best = -1;
    for (const OWEraDomain& d : EraDomains(cal)) {
        if (side > 0 ? d.hi.has_value() : d.lo.has_value()) continue;
        const OWCalendarEra& era = cal.eras[static_cast<size_t>(d.era)];
        if (best < 0) {
            best = d.era;
            continue;
        }
        const OWCalendarEra& b = cal.eras[static_cast<size_t>(best)];
        if (era.start != b.start ? era.start > b.start : era.down != b.down ? !era.down : d.era > best) best = d.era;
    }
    return best;
}

// The era a year with no era named reads in: the era holding `now`, else the latest-started of the eras not closed,
// else of them all; on a tie the first listed (the SDK's sort is stable).
int DefaultEra(const OWCalendarConfig& cal, std::optional<int64_t> now) {
    if (cal.eras.empty()) return -1;
    if (now) {
        int holder = EraForStep(cal, *now);
        if (holder >= 0) return holder;
    }
    bool any_open = false;
    for (const OWCalendarEra& e : cal.eras) any_open = any_open || !e.closed;
    int best = -1;
    for (size_t i = 0; i < cal.eras.size(); ++i) {
        if (any_open && cal.eras[i].closed) continue;
        if (best < 0 || cal.eras[i].start > cal.eras[static_cast<size_t>(best)].start) best = static_cast<int>(i);
    }
    return best;
}

// `r` as it is, unless `weekday` (the name read beside the date) is not its step's own: then the refusal naming both,
// or naming none for a day outside the week. An error stays as it is.
OWCalendarParse Checked(const OWCalendarConfig& cal, OWCalendarParse r, const std::optional<std::string>& weekday) {
    if (!weekday || r.IsError()) return r;
    std::optional<std::string> own = WeekdayForStep(cal, *r.step);
    if (own == weekday) return r;
    if (!own) return Err("that date has no weekday, not " + *weekday);
    return Err("that date falls on " + *own + ", not " + *weekday);
}

struct Candidate {
    std::string name;
    size_t index;  // the era's, the day's or the weekday's
    size_t units;  // its JavaScript length
};

// Longer first by JavaScript's length, then in list order.
void LongestFirst(std::vector<Candidate>& c) {
    std::stable_sort(c.begin(), c.end(), [](const Candidate& a, const Candidate& b) { return a.units > b.units; });
}

OWCalendarParse Parse(const OWCalendarConfig* cal, std::string_view input, std::optional<int64_t> now) {
    std::string raw = JsTrim(input);
    if (raw.empty()) return Err("empty date");
    // A bare number is the raw stored step, always.
    if (IsBareInt(raw)) {
        std::optional<int64_t> bare = ParseInt(raw);
        return bare ? Ok(*bare) : Err("unrecognized: \"" + raw + "\"");
    }
    if (!cal) return Err("no calendar: only a bare step reads");

    // " year " dropped, every non-overlapping run, left to right.
    std::string rest = Normalize(raw);
    for (size_t at = rest.find(" year "); at != std::string::npos; at = rest.find(" year ", at + 1))
        rest.replace(at, 6, " ");

    // Names are eaten before numbers are read: a name may hold digits ("2 Yule").
    int era = -1;
    std::vector<Candidate> eras;
    for (size_t i = 0; i < cal->eras.size(); ++i) {
        const OWCalendarEra& e = cal->eras[i];
        eras.push_back({e.name, i, Utf16Length(e.name)});
        // The abbrev is a word when it is one (read only from a string; any other kind is ignored).
        if (e.abbrev && !e.abbrev->empty()) eras.push_back({*e.abbrev, i, Utf16Length(*e.abbrev)});
    }
    LongestFirst(eras);
    for (const Candidate& c : eras)
        if (std::optional<std::string> eaten = Eat(rest, c.name)) {
            rest = std::move(*eaten);
            era = static_cast<int>(c.index);
            break;
        }
    std::optional<size_t> inter;
    std::vector<Candidate> days;
    for (size_t i = 0; i < cal->intercalary.size(); ++i)
        days.push_back({cal->intercalary[i].name, i, Utf16Length(cal->intercalary[i].name)});
    LongestFirst(days);
    for (const Candidate& c : days)
        if (std::optional<std::string> eaten = Eat(rest, c.name)) {
            rest = std::move(*eaten);
            inter = c.index;
            break;
        }
    std::optional<int64_t> month;
    if (!inter && cal->has_months)
        for (size_t m = 0; m < cal->month_names.size(); ++m)
            if (std::optional<std::string> eaten = Eat(rest, cal->month_names[m])) {
                rest = std::move(*eaten);
                month = static_cast<int64_t>(m) + 1;
                break;
            }
    // A weekday name last, longest first, and only from a calendar that prints one (as many names as the week's
    // length): a word that is a month's and a weekday's reads as the month, and a name that reads as a number is never
    // tried. It names no date alone; the date must be whole without it, and a weekday that is not that date's own is
    // refused (Checked), never guessed past. The SDK's parseDate since 4.220.1.
    std::optional<std::string> weekday;
    if (cal->has_week && cal->week_length >= 1 && static_cast<int64_t>(cal->week_names.size()) == cal->week_length) {
        std::vector<Candidate> names;
        for (size_t i = 0; i < cal->week_names.size(); ++i) {
            std::string bare = JsTrim(Normalize(cal->week_names[i]));
            if (!bare.empty() && !IsBareInt(bare)) names.push_back({cal->week_names[i], i, Utf16Length(cal->week_names[i])});
        }
        LongestFirst(names);
        for (const Candidate& c : names)
            if (std::optional<std::string> eaten = Eat(rest, c.name)) {
                rest = std::move(*eaten);
                weekday = c.name;
                break;
            }
    }

    // What is left must be whole numbers.
    std::vector<int64_t> numbers;
    std::string left = JsTrim(rest);
    for (size_t i = 0; i < left.size();) {
        size_t j = left.find(' ', i);
        if (j == std::string::npos) j = left.size();
        if (j > i) {
            std::string_view p(left.data() + i, j - i);
            std::optional<int64_t> n = IsBareInt(p) ? ParseInt(p) : std::nullopt;
            if (!n) return Err("unrecognized: \"" + std::string(p) + "\"");
            numbers.push_back(*n);
        }
        i = j + 1;
    }

    // With a month, a day and a year (the day the one that fits the month, day first on a tie); with an intercalary day,
    // a year; else a year.
    std::optional<int64_t> day, year;
    if (month) {
        int64_t days_in = cal->month_lengths[static_cast<size_t>(*month - 1)];
        if (numbers.size() == 2) {
            int64_t a = numbers[0], b = numbers[1];
            if (a >= 1 && a <= days_in) {
                day = a;
                year = b;
            } else if (b >= 1 && b <= days_in) {
                day = b;
                year = a;
            } else {
                return Err("no day in " + cal->month_names[static_cast<size_t>(*month - 1)] + " matches " + std::to_string(a) +
                           "/" + std::to_string(b));
            }
        } else if (numbers.size() == 1) {
            if (numbers[0] >= 1 && numbers[0] <= days_in) day = numbers[0];
            else year = numbers[0];
        } else if (!numbers.empty()) {
            return Err("too many numbers");
        }
    } else if (inter) {
        if (numbers.size() > 1) return Err("too many numbers");
        if (numbers.size() == 1) year = numbers[0];
    } else {
        if (numbers.size() != 1) return Err("expected a year");
        year = numbers[0];
    }
    DateAt at{month, day.value_or(1), inter};
    // A date whose step lies past int64: the error a number past it already gets, the whole input quoted.
    const OWCalendarParse past_int64 = Err("unrecognized: \"" + raw + "\"");
    if (!year) {
        if (!now) return Err("add a year (the world clock has no now set)");
        int now_past = 0;
        OWCalendarParse in_now = ResolveInYear(*cal, AbsoluteYear(*cal, *now), at, now_past);
        return now_past != 0 ? past_int64 : Checked(*cal, in_now, weekday);
    }
    int target = era >= 0 ? era : DefaultEra(*cal, now);
    if (target < 0) {
        int plain_past = 0;
        OWCalendarParse plain = ResolveInYear(*cal, *year, at, plain_past);
        return plain_past != 0 ? past_int64 : Checked(*cal, plain, weekday);
    }
    // The era's reading first; a step outside the era's own range (a format may print a year index under a literal
    // era word) falls back to the year index, so FormatStep(ParseDate(FormatStep(n))) holds. A step past int64 lies in
    // the era only when its range is open on that side: then the date is refused, else the year index is read.
    const std::optional<int64_t> in_era = AbsYearChecked(*cal, target, *year);
    int era_past = in_era ? 0 : PastSide(cal->eras[static_cast<size_t>(target)], *year);
    OWCalendarParse via_era = in_era ? ResolveInYear(*cal, *in_era, at, era_past) : Err("");
    if (era_past == 0 && via_era.IsError()) return via_era;
    if (era_past != 0) {
        if (EraPast(*cal, era_past) == target) return past_int64;
    } else if (EraForStep(*cal, *via_era.step) == target) {
        return Checked(*cal, via_era, weekday);
    }
    int abs_past = 0;
    OWCalendarParse via_abs = ResolveInYear(*cal, *year, at, abs_past);
    // A named era names the date's era: a year index that lands in an era is a date the input never named.
    if (era >= 0 && (abs_past != 0 || !via_abs.IsError())
        && (abs_past != 0 ? EraPast(*cal, abs_past) : EraForStep(*cal, *via_abs.step)) >= 0)
        return Err("not a date in " + cal->eras[static_cast<size_t>(era)].name);
    return abs_past != 0 ? past_int64 : Checked(*cal, via_abs, weekday);
}

}  // namespace

int64_t AbsYearForEraYear(const OWCalendarConfig& cal, int era, int64_t year) {
    return AbsYearChecked(cal, era, year).value_or(Int64Min);
}

OWCalendarParse ParseDate(const OWCalendarConfig& cal, std::string_view input, std::optional<int64_t> now) {
    return Parse(&cal, input, now);
}

OWCalendarParse ParseDate(const std::optional<OWCalendarConfig>& cal, std::string_view input, std::optional<int64_t> now) {
    return Parse(cal ? &*cal : nullptr, input, now);
}

// -- checking a value (index.ts validateCalendarConfig) ---------------------------------------------------------------

namespace {

// A JavaScript value read from JSON: undefined, or a JSON value, held by pointer into the value being checked, or owned
// when made here (a length, a string's character).
class JsV {
public:
    JsV() = default;
    JsV(const OWJsonValue* p, std::shared_ptr<OWJsonValue> keep = nullptr) : own_(std::move(keep)), p_(p) {}
    static JsV Made(OWJsonValue v) {
        auto own = std::make_shared<OWJsonValue>(std::move(v));
        const OWJsonValue* p = own.get();
        return JsV(p, std::move(own));
    }
    const OWJsonValue* get() const { return p_; }
    const std::shared_ptr<OWJsonValue>& keep() const { return own_; }

private:
    std::shared_ptr<OWJsonValue> own_;
    const OWJsonValue* p_ = nullptr;
};

bool Nullish(const JsV& v) { return Nullish(v.get()); }
bool Truthy(const JsV& v) { return Truthy(v.get()); }
bool IsNumber(const JsV& v) { return v.get() && v.get()->IsNumber(); }
double Num(const JsV& v) { return JsNumber(*v.get()); }
bool IsFinite(const JsV& v) { return IsNumber(v) && std::isfinite(Num(v)); }
bool IsInteger(const JsV& v) { return IsInteger(v.get()); }
bool IsSafeInteger(const JsV& v) { return IsSafeInteger(v.get()); }
bool IsPositiveInt(const JsV& v) { return IsPositiveInt(v.get()); }
bool IsString(const JsV& v) { return IsString(v.get()); }
bool IsArray(const JsV& v) { return IsArray(v.get()); }

// String(v), undefined included.
std::string Str(const JsV& v) { return v.get() ? JsString(*v.get()) : std::string("undefined"); }

// `o.key`: an object's own key, a string's (in UTF-16 code units) or a list's length; anything else undefined (where
// the SDK reads a key of null it throws).
JsV Get(const JsV& o, std::string_view key) {
    const OWJsonValue* v = o.get();
    if (v && v->IsObject()) return JsV(v->Find(key), o.keep());
    if (key == "length" && v) {
        if (v->IsString()) return JsV::Made(OWJsonValue::Number(static_cast<int64_t>(Utf16Length(v->Text()))));
        if (v->IsArray()) return JsV::Made(OWJsonValue::Number(static_cast<int64_t>(v->Size())));
    }
    return JsV();
}

// What a for-of reads: a list's items, a string's characters (code points), or none where it is not iterable.
std::optional<std::vector<JsV>> Items(const JsV& o) {
    const OWJsonValue* v = o.get();
    if (!v) return std::nullopt;
    std::vector<JsV> out;
    if (v->IsArray()) {
        for (const OWJsonValue& x : v->Items()) out.push_back(JsV(&x, o.keep()));
        return out;
    }
    if (!v->IsString()) return std::nullopt;
    for (char32_t c : OWUnicode::Decode(v->Text())) {
        std::string one;
        OWUnicode::AppendUtf8(one, c);
        out.push_back(JsV::Made(OWJsonValue::String(one)));
    }
    return out;
}

// `Array.isArray(v) ? v : []`.
std::vector<JsV> ListOf(const JsV& v) {
    if (!IsArray(v)) return {};
    return *Items(v);
}

// Longer than 256 code points; anything that is not a string is never too long.
bool TooLong(const JsV& v) { return IsString(v) && TooLong(std::string_view(v.get()->Text())); }

// StringToNumber: trimmed of JavaScript's white space, empty is 0, a decimal (Infinity included), or 0x, 0o, 0b.
double StringToNumber(std::string_view s) {
    std::string t = JsTrim(s);
    if (t.empty()) return 0;
    std::string_view d = t;
    size_t i = 0;
    if (d[0] == '+' || d[0] == '-') ++i;
    if (d.substr(i) == "Infinity") return d[0] == '-' ? -INFINITY : INFINITY;
    // [0-9]+\.?[0-9]* | \.[0-9]+, then [eE][+-]?[0-9]+
    size_t j = i, whole = 0, fraction = 0;
    while (j < d.size() && d[j] >= '0' && d[j] <= '9') ++j, ++whole;
    if (j < d.size() && d[j] == '.') {
        ++j;
        while (j < d.size() && d[j] >= '0' && d[j] <= '9') ++j, ++fraction;
    }
    bool decimal = whole > 0 || fraction > 0;
    if (decimal && j < d.size() && (d[j] == 'e' || d[j] == 'E')) {
        size_t k = j + 1;
        if (k < d.size() && (d[k] == '+' || d[k] == '-')) ++k;
        size_t digits = 0;
        while (k < d.size() && d[k] >= '0' && d[k] <= '9') ++k, ++digits;
        j = digits > 0 ? k : d.size() + 1;  // an exponent with no digit is no number
    }
    if (decimal && j == d.size()) {
        // std::from_chars reads "1.", ".5" and "1.e3" as strtod does; it takes no plus sign.
        return JsNumber(OWJsonValue::NumberText(std::string(d.substr(d[0] == '+' ? 1 : 0))));
    }
    if (d.size() > 2 && d[0] == '0') {
        int base = (d[1] == 'x' || d[1] == 'X') ? 16 : (d[1] == 'o' || d[1] == 'O') ? 8 : (d[1] == 'b' || d[1] == 'B') ? 2 : 0;
        if (base) {
            double n = 0;
            for (size_t k = 2; k < d.size(); ++k) {
                char c = d[k];
                int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99;
                if (v >= base) return NAN;
                n = n * base + v;
            }
            return n;
        }
    }
    return NAN;
}

// A value as JavaScript's < sees it after ToPrimitive: a string (a list or an object through String()), or a number.
struct Prim {
    bool text = false;
    std::string s;
    double n = 0;
};

Prim PrimOf(const JsV& v) {
    const OWJsonValue* p = v.get();
    if (!p) return {false, std::string(), NAN};
    switch (p->kind()) {
        case OWJsonValue::Kind::Null: return {false, std::string(), 0};
        case OWJsonValue::Kind::Bool: return {false, std::string(), p->AsBool() ? 1.0 : 0.0};
        case OWJsonValue::Kind::Number: return {false, std::string(), JsNumber(*p)};
        default: return {true, JsString(*p), 0};
    }
}
Prim PrimOf(double n) { return {false, std::string(), n}; }

double ToNumber(const Prim& p) { return p.text ? StringToNumber(p.s) : p.n; }
double ToNumber(const JsV& v) { return ToNumber(PrimOf(v)); }

// Two strings in UTF-16 code unit order.
bool Utf16Less(std::string_view a, std::string_view b) {
    auto units = [](std::string_view s) {
        std::u16string u;
        for (char32_t c : OWUnicode::Decode(s)) {
            if (c > 0xFFFF) {
                c -= 0x10000;
                u.push_back(static_cast<char16_t>(0xD800 + (c >> 10)));
                u.push_back(static_cast<char16_t>(0xDC00 + (c & 0x3FF)));
            } else {
                u.push_back(static_cast<char16_t>(c));
            }
        }
        return u;
    };
    return units(a) < units(b);
}

// JavaScript's a < b: true, false, or none where it is undefined (a NaN).
std::optional<bool> Less(const Prim& a, const Prim& b) {
    if (a.text && b.text) return Utf16Less(a.s, b.s);
    double x = ToNumber(a), y = ToNumber(b);
    if (std::isnan(x) || std::isnan(y)) return std::nullopt;
    return x < y;
}

// JavaScript's a <= b: not b < a, and false where that is undefined.
bool LessOrEqual(const JsV& a, const JsV& b) {
    std::optional<bool> r = Less(PrimOf(b), PrimOf(a));
    return r && !*r;
}

// `d % prev === 0`: the remainder takes the dividend's sign, -0 is 0, NaN is not.
bool RemainderIsZero(const JsV& d, const JsV& prev) {
    double r = std::fmod(ToNumber(d), ToNumber(prev));
    return !std::isnan(r) && r == 0.0;
}

// `(direction ?? 'up') === word`.
bool DirectionIs(const JsV& direction, std::string_view word) {
    if (Nullish(direction)) return word == "up";
    return IsString(direction) && direction.get()->Text() == word;
}

// V8's Array.prototype.sort for fewer than 64 items (its TimSort is then one run: the leading run found, a strictly
// descending one reversed, then binary insertion), with a comparator that may answer NaN (read as "not less"). Past 63
// items the same insertion, which a consistent comparator sorts as V8 does.
std::vector<JsV> V8Sort(std::vector<JsV> a, const std::function<double(const JsV&, const JsV&)>& compare) {
    size_t n = a.size();
    if (n < 2) return a;
    size_t run = 2;
    bool descending = compare(a[1], a[0]) < 0;
    for (size_t i = 2; i < n; ++i) {
        double order = compare(a[i], a[i - 1]);
        if ((descending && order >= 0) || (!descending && order < 0)) break;
        ++run;
    }
    if (descending) std::reverse(a.begin(), a.begin() + static_cast<std::ptrdiff_t>(run));
    for (size_t start = run; start < n; ++start) {
        JsV pivot = a[start];
        size_t left = 0, right = start;
        while (left < right) {
            size_t mid = left + ((right - left) >> 1);
            if (compare(pivot, a[mid]) < 0) right = mid;
            else left = mid + 1;
        }
        for (size_t p = start; p > left; --p) a[p] = a[p - 1];
        a[left] = pivot;
    }
    return a;
}

struct RawDomain {
    JsV era;
    Prim lo, hi;
};

// resolveEraDomains over the raw eras: sorted by V8's sort with (a, b) => a.start - b.start, an up era's open end the
// start of the next era that is not down (serial 164: down only when exactly "down"), a down era's open end -Infinity;
// the values as given, so the overlap check compares them as JavaScript does.
std::vector<RawDomain> RawEraDomains(const std::vector<JsV>& eras) {
    std::vector<JsV> sorted = V8Sort(eras, [](const JsV& a, const JsV& b) {
        return ToNumber(Get(a, "start")) - ToNumber(Get(b, "start"));
    });
    std::vector<RawDomain> out;
    for (size_t i = 0; i < sorted.size(); ++i) {
        const JsV& era = sorted[i];
        JsV start = Get(era, "start"), end = Get(era, "end");
        if (DirectionIs(Get(era, "direction"), "down")) {
            out.push_back({era, Nullish(end) ? PrimOf(-INFINITY) : PrimOf(end), PrimOf(start)});
            continue;
        }
        Prim hi = PrimOf(end);
        if (Nullish(end)) {
            hi = PrimOf(INFINITY);
            for (size_t j = i + 1; j < sorted.size(); ++j)
                if (!DirectionIs(Get(sorted[j], "direction"), "down")) {  // not down: any other value, absent included
                    JsV next = Get(sorted[j], "start");
                    hi = Nullish(next) ? PrimOf(INFINITY) : PrimOf(next);
                    break;
                }
        }
        out.push_back({era, PrimOf(start), hi});
    }
    return out;
}

// leapRuleProblem on a raw entry: why its version-2 keys cannot be read, or "".
std::string LeapRuleProblem(const JsV& ic) {
    JsV ex = Get(ic, "except"), off = Get(ic, "offset");
    if (Nullish(ex) && Nullish(off)) return std::string();
    JsV every = Get(ic, "every_years");
    if (Nullish(every)) return "except and offset need every_years";
    if (!Nullish(off) && !IsSafeInteger(off)) return "offset must be a whole number";
    if (!Nullish(ex)) {
        if (!IsArray(ex)) return "except must be a list";
        JsV prev = every;
        for (const JsV& d : ListOf(ex)) {
            if (!IsPositiveInt(d) || LessOrEqual(d, prev) || !RemainderIsZero(d, prev))
                return "each except must be a multiple of the number before it, and larger";
            prev = d;
        }
    }
    return std::string();
}

// boundsProblem on a raw value: the first of the profile's size bounds it is past, in the SDK's order and words, or
// "". Only lists count as lists here, only strings as names, only numbers as lengths; except counts on version 2 alone,
// and the longest year is summed as JavaScript sums it, in doubles.
std::string BoundsProblem(const JsV& value) {
    JsV bundles = Get(value, "bundles"), months = Get(bundles, "months"), week = Get(bundles, "week");
    std::vector<JsV> eras = ListOf(Get(value, "eras")), inter = ListOf(Get(value, "intercalary"));
    std::vector<JsV> month_names = ListOf(Get(months, "names")), day_names = ListOf(Get(week, "names"));
    if (eras.size() > MaxEras) return "A calendar holds at most " + std::to_string(MaxEras) + " eras";
    if (month_names.size() > MaxMonths) return "A calendar holds at most " + std::to_string(MaxMonths) + " months";
    JsV week_length = Get(week, "length");
    if ((IsNumber(week_length) && Num(week_length) > static_cast<double>(MaxWeek)) || day_names.size() > MaxWeek)
        return "A week holds at most " + std::to_string(MaxWeek) + " steps and " + std::to_string(MaxWeek) + " names";
    if (inter.size() > MaxIntercalary) return "A calendar holds at most " + std::to_string(MaxIntercalary) + " festival days";
    JsV version = Get(value, "version");
    if (IsNumber(version) && Num(version) == 2)
        for (const JsV& ic : inter) {
            JsV ex = Get(ic, "except");
            if (IsArray(ex) && ex.get()->Size() > MaxExcept)
                return "An except list holds at most " + std::to_string(MaxExcept) + " numbers";
        }
    const std::string text_bound = "A name or template holds at most " + std::to_string(MaxText) + " characters";
    for (const char* key : {"grain", "step_name", "format", "format_intercalary"})
        if (TooLong(Get(value, key))) return text_bound;
    for (const JsV& e : eras)
        if (TooLong(Get(e, "name")) || TooLong(Get(e, "abbrev"))) return text_bound;
    for (const JsV& n : month_names)
        if (TooLong(n)) return text_bound;
    for (const JsV& n : day_names)
        if (TooLong(n)) return text_bound;
    for (const JsV& ic : inter)
        if (TooLong(Get(ic, "name"))) return text_bound;
    JsV lengths = Get(months, "lengths");
    if (Truthy(months) && IsArray(lengths)) {
        double longest = static_cast<double>(inter.size());
        for (const JsV& l : ListOf(lengths))
            if (IsNumber(l)) longest += Num(l);
        if (longest > MaxSafe) return "A year holds at most 2^53 - 1 steps";
    } else if (Truthy(Get(bundles, "year"))) {
        // With no months a year is year.steps, held to the same line (the SDK since 4.212.2).
        JsV steps = Get(Get(bundles, "year"), "steps");
        if (IsNumber(steps) && Num(steps) > MaxSafe) return "A year holds at most 2^53 - 1 steps";
    }
    return std::string();
}

}  // namespace

std::vector<std::string> ValidateValue(const OWJsonValue& raw) {
    std::vector<std::string> errors;
    JsV value(&raw);
    JsV version = Get(value, "version");
    if (!IsNumber(version) || (Num(version) != 1 && Num(version) != 2))
        errors.push_back("Unsupported calendar version: " + Str(version));
    JsV grain = Get(value, "grain");
    if (!IsString(grain) || OWMessage::Trim(grain.get()->Text()).empty()) errors.push_back("Grain is required");
    JsV bundles = Get(value, "bundles"), months = Get(bundles, "months"), year = Get(bundles, "year");
    if (Truthy(months)) {
        JsV names = Get(months, "names"), lengths = Get(months, "lengths");
        if (!IsArray(names) || !IsArray(lengths) || names.get()->Size() == 0 || names.get()->Size() != lengths.get()->Size()) {
            errors.push_back("months.names and months.lengths must be same-length non-empty arrays");
        } else {
            bool bad = false;
            for (const JsV& l : ListOf(lengths)) bad = bad || !IsInteger(l) || Num(l) < 1;
            if (bad) errors.push_back("Every month length must be a whole number, 1 or more");
        }
        if (Truthy(year)) errors.push_back("year.steps is legal only when no months are defined (year length is derived from months)");
    } else if (Truthy(year)) {
        JsV steps = Get(year, "steps");
        if (!IsInteger(steps) || Num(steps) < 1) errors.push_back("year.steps must be a positive integer");
    }
    JsV week = Get(bundles, "week");
    if (Truthy(week)) {
        JsV length = Get(week, "length"), names = Get(week, "names");
        if (!IsInteger(length) || Num(length) < 1) errors.push_back("The week length must be a whole number, 1 or more");
        else if (!IsArray(names) || static_cast<double>(names.get()->Size()) != Num(length))
            errors.push_back("Give the week as many day names as its length");
    }
    JsV inter = Get(value, "intercalary");
    if (Nullish(inter)) inter = JsV::Made(OWJsonValue::Array());
    JsV inter_length = Get(inter, "length");
    if (IsNumber(inter_length) && Num(inter_length) > 0 && !Truthy(months)) errors.push_back("Festival days need months");
    JsV names_of_months = Get(months, "names");
    double month_count = IsArray(names_of_months) ? static_cast<double>(names_of_months.get()->Size()) : 0.0;
    std::optional<std::vector<JsV>> inter_items = Items(inter);
    if (!inter_items) {
        errors.push_back("intercalary must be a list");
        inter_items.emplace();
    }
    for (const JsV& ic : *inter_items) {
        std::string name = Str(Get(ic, "name"));
        JsV after = Get(ic, "after_month");
        if (!IsInteger(after) || Num(after) < 0 || Num(after) > month_count)
            errors.push_back("Festival day \"" + name + "\": pick the month it follows");
        JsV every = Get(ic, "every_years");
        if (!Nullish(every) && (!IsInteger(every) || Num(every) < 1))
            errors.push_back("Festival day \"" + name + "\": every N yrs must be a whole number, 1 or more");
        std::string rule = LeapRuleProblem(ic);
        if (!rule.empty()) errors.push_back("Festival day \"" + name + "\": " + rule);
        if (IsNumber(version) && Num(version) == 1 && (!Nullish(Get(ic, "except")) || !Nullish(Get(ic, "offset"))))
            errors.push_back("Festival day \"" + name + "\": except and offset need calendar version 2");
    }
    JsV eras = Get(value, "eras");
    if (Nullish(eras)) eras = JsV::Made(OWJsonValue::Array());
    std::optional<std::vector<JsV>> era_items = Items(eras);
    if (!era_items) {
        errors.push_back("eras must be a list");
        return errors;
    }
    for (const JsV& era : *era_items) {
        std::string name = Str(Get(era, "name"));
        JsV start = Get(era, "start"), end = Get(era, "end"), direction = Get(era, "direction");
        if (!Truthy(Get(era, "name"))) errors.push_back("Every era needs a name");
        if (!IsFinite(start)) errors.push_back("Era \"" + name + "\": start must be a number");
        if (!Nullish(end) && !IsFinite(end)) errors.push_back("Era \"" + name + "\": end must be a number");
        if (!DirectionIs(direction, "down") && !Nullish(end) && LessOrEqual(end, start))
            errors.push_back("Era \"" + name + "\": end must be after start");
        if (DirectionIs(direction, "down") && !Nullish(end) && LessOrEqual(start, end))
            errors.push_back("Era \"" + name + "\": a counting-down era must end below its start");
    }
    std::string bound = BoundsProblem(value);
    if (!bound.empty()) errors.push_back(bound);
    std::vector<RawDomain> domains = RawEraDomains(*era_items);
    for (size_t i = 0; i < domains.size(); ++i)
        for (size_t j = i + 1; j < domains.size(); ++j) {
            const RawDomain &a = domains[i], &b = domains[j];
            std::optional<bool> ab = Less(a.lo, b.hi), ba = Less(b.lo, a.hi);
            if (ab && *ab && ba && *ba)
                errors.push_back("Eras \"" + Str(Get(a.era, "name")) + "\" and \"" + Str(Get(b.era, "name")) + "\" overlap");
        }
    return errors;
}

// -- spans and an axis's labels (index.ts approxYearLength, formatDuration, monthStartSteps, resolveEraDomains,
// formatYearLabel, formatMidLabel) ----------------------------------------------------------------------------------

namespace {

// A number as JavaScript's String() writes it, NaN and the infinities included.
std::string JsNumberText(double d) {
    if (std::isnan(d)) return "NaN";
    if (std::isinf(d)) return d > 0 ? "Infinity" : "-Infinity";
    return OWJson::NumberToString(d);
}

std::string JsLower(std::string_view s) {
    std::u32string lower;
    for (char32_t c : OWUnicode::Decode(s)) AppendLower(lower, c);
    return OWUnicode::Encode(lower);
}

std::string Duration(const OWCalendarConfig* cal, double steps) {
    double n = std::fabs(steps);
    std::string unit = "step";
    std::optional<double> year_length;
    if (cal) {
        unit = JsTrim(cal->step_name ? *cal->step_name : cal->grain);
        if (unit.empty()) unit = "step";
        if (cal->has_months) year_length = static_cast<double>(BaseLength(*cal));
        else if (cal->year_steps && *cal->year_steps > 0) year_length = static_cast<double>(*cal->year_steps);
        else if (JsLower(unit) == "year") year_length = 1;
    }
    // Math.round, half up: std::round is half away from zero, the same on n >= 0.
    if (year_length && *year_length > 1 && n >= *year_length) {
        double years = n / *year_length;
        double rounded = years >= 10 ? std::round(years) : std::round(years * 10) / 10;
        return JsNumberText(rounded) + (rounded == 1 ? " year" : " years");
    }
    // A whole count as it is: n * 100 is not exact past 2^53 / 100 (the SDK since 4.212.1).
    double shown = std::floor(n) == n ? n : std::round(n * 100) / 100;
    return JsNumberText(shown) + " " + (shown == 1 ? unit : unit + "s");
}

}  // namespace

std::optional<int64_t> ApproxYearLength(const OWCalendarConfig& cal) {
    if (cal.has_months) return BaseLength(cal);
    if (cal.year_steps && *cal.year_steps > 0) return *cal.year_steps;
    return std::nullopt;
}

std::optional<int64_t> ApproxYearLength(const std::optional<OWCalendarConfig>& cal) {
    return cal ? ApproxYearLength(*cal) : std::nullopt;
}

std::string FormatDuration(const OWCalendarConfig& cal, double steps) { return Duration(&cal, steps); }

std::string FormatDuration(const std::optional<OWCalendarConfig>& cal, double steps) {
    return Duration(cal ? &*cal : nullptr, steps);
}

std::vector<OWMonthStart> MonthStartSteps(const OWCalendarConfig& cal, int64_t year) {
    std::vector<OWMonthStart> out;
    if (!cal.has_months) return out;
    auto days_after = [&](int64_t month) {
        int64_t n = 0;
        for (const OWCalendarIntercalary& ic : cal.intercalary)
            if (ic.after_month == month && IntercalaryInYear(cal, ic, year)) ++n;
        return n;
    };
    const std::optional<int64_t> start = YearStart(cal, year);
    if (!start) return {};
    int64_t offset = days_after(0);
    for (size_t m = 0; m < cal.month_names.size(); ++m) {
        const std::optional<int64_t> step = AddChecked(*start, offset);
        if (!step) return {};
        out.push_back({static_cast<int64_t>(m) + 1, cal.month_names[m], *step});
        offset += cal.month_lengths[m] + days_after(static_cast<int64_t>(m) + 1);
    }
    return out;
}

std::vector<OWMonthStart> MonthStartSteps(const std::optional<OWCalendarConfig>& cal, int64_t year) {
    return cal ? MonthStartSteps(*cal, year) : std::vector<OWMonthStart>();
}

namespace {

std::string YearLabel(const OWCalendarConfig* cal, int64_t step) {
    if (!cal || IsPastExactRange(*cal, step)) return std::to_string(step);
    int era = EraForStep(*cal, step);
    std::string year = std::to_string(DisplayYear(*cal, step, era));
    if (era < 0) return year;
    // The word: the abbrev (a string), else the name, left out when empty (an abbrev of "").
    std::string word = EraLabel(cal->eras[static_cast<size_t>(era)]);
    return word.empty() ? year : year + " " + word;
}

std::string MidLabel(const OWCalendarConfig* cal, int64_t step) {
    if (!cal) return std::to_string(step);
    OWCalendarBreakdown b = Breakdown(*cal, step);
    if (!b.year) return std::to_string(step);  // past the exact range: a plain number
    if (b.intercalary) return *b.intercalary + " " + std::to_string(*b.year);
    if (b.month_name && b.day) return std::to_string(*b.day) + " " + *b.month_name + " " + std::to_string(*b.year);
    return YearLabel(cal, step);
}

}  // namespace

std::string FormatYearLabel(const OWCalendarConfig& cal, int64_t step) { return YearLabel(&cal, step); }
std::string FormatYearLabel(const std::optional<OWCalendarConfig>& cal, int64_t step) {
    return YearLabel(cal ? &*cal : nullptr, step);
}

std::string FormatMidLabel(const OWCalendarConfig& cal, int64_t step) { return MidLabel(&cal, step); }
std::string FormatMidLabel(const std::optional<OWCalendarConfig>& cal, int64_t step) {
    return MidLabel(cal ? &*cal : nullptr, step);
}

}  // namespace OWCalendar
}  // namespace OnlyWorlds
