// OWCalendar's integer answers past 2^53: exact or absent, never wrapped (gaming decision 139). Every expected number
// is exact, worked in Python's big integers. Ported from the Godot SDK's tests/test_calendar.gd and the Unity SDK's
// OWCalendarTests (the Wide_ tests), which pin the same answers; the core has no exceptions, so where those throw or
// push an error it answers the int64 minimum.

#include "ow_test.h"

#include "OWCalendar.h"
#include "OWJson.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using namespace OnlyWorlds;

namespace {

constexpr int64_t Max = std::numeric_limits<int64_t>::max();
constexpr int64_t Min = std::numeric_limits<int64_t>::min();

OWCalendarConfig Read(const std::string& json) {
    OWJsonParseResult r = OWJson::Parse(json);
    std::optional<OWCalendarConfig> c = r.ok ? OWCalendar::ReadValue(r.value) : std::nullopt;
    return c ? *c : OWCalendarConfig();
}

// The fixture's year-length-at-the-safe-integers-line: months of 2^52 and 2^52 - 2 days and Yule between, a year of
// 2^53 - 1 steps.
OWCalendarConfig Wide() {
    return Read(R"({"version":1,"grain":"day","bundles":{"months":{"names":["A","B"],"lengths":[4503599627370496,4503599627370494]}},)"
                R"("intercalary":[{"name":"Yule","after_month":1}]})");
}

// 12 months of 30 days, a week of 7, a leap day after the last month every 4 years except 100 and 400.
OWCalendarConfig Thirties(bool in_week) {
    return Read(std::string(R"({"version":2,"grain":"day","bundles":{"months":{"names":["M1","M2","M3","M4","M5","M6","M7","M8","M9","M10","M11","M12"],)")
                + R"("lengths":[30,30,30,30,30,30,30,30,30,30,30,30]},"week":{"length":7,"names":["d1","d2","d3","d4","d5","d6","d7"]}},)"
                + R"("intercalary":[{"name":"Leap","after_month":12,"every_years":4,"except":[100,400],"in_week":)"
                + (in_week ? "true" : "false") + "}]}");
}

// One day a year and a leap day every 3 years, offset 2^53 - 1.
OWCalendarConfig Threes() {
    return Read(R"({"version":2,"grain":"day","bundles":{"months":{"names":["A"],"lengths":[1]}},)"
                R"("intercalary":[{"name":"Leap","after_month":1,"every_years":3,"offset":9007199254740991}]})");
}

OWCalendarConfig Long() {
    return Read(R"({"version":1,"grain":"year","eras":[{"name":"Long","abbrev":"L","start":-9007199254740991},)"
                R"({"name":"Down","start":0,"direction":"down"}]})");
}

std::string Answer(const OWCalendarParse& r) {
    return r.IsError() ? "error: " + r.error : "step " + std::to_string(*r.step);
}
std::string Step(int64_t n) { return "step " + std::to_string(n); }

// The month starts as text, "[a, b]": the steps alone.
std::string Starts(const std::vector<OWMonthStart>& v) {
    std::string out = "[";
    for (size_t i = 0; i < v.size(); ++i) out += (i ? ", " : "") + std::to_string(v[i].step);
    return out + "]";
}

std::string Weekday(const OWCalendarConfig& cal, int64_t step) {
    std::optional<std::string> w = OWCalendar::WeekdayForStep(cal, step);
    return w ? *w : std::string("(none)");
}

}  // namespace

OW_TEST(calendar_wide_the_year_of_a_step_near_either_end_is_exact) {
    OWCalendarConfig wide = Wide();
    t.Eq(OWCalendar::AbsoluteYear(wide, Max), int64_t(1024), "the top step lies in year 1024 (a wrapped start read 11024)");
    t.Eq(OWCalendar::AbsoluteYear(wide, Min), int64_t(-1025), "the bottom step lies in year -1025");
    OWCalendarConfig thirties = Thirties(true);
    t.Eq(OWCalendar::AbsoluteYear(thirties, Max), int64_t(25603231259095680), "the leap calendar's top year");
    t.Eq(OWCalendar::AbsoluteYear(thirties, Min), int64_t(-25603231259095681), "its bottom year");
    t.Eq(OWCalendar::DisplayYear(thirties, Max, -1), int64_t(25603231259095680), "shown with no era");
    OWCalendarConfig one = Read(R"({"version":1,"grain":"year"})");
    t.Eq(OWCalendar::AbsoluteYear(one, Max), Max, "a year of one step: the top step is its own year");
    t.Eq(OWCalendar::AbsoluteYear(one, Min), Min, "and the bottom one");
    // The core gives no weekday past the exact range (OWCalendar.h), where the Godot and Unity SDKs count one.
    OWCalendarConfig skipping = Thirties(false);
    t.Eq(Weekday(skipping, Max), std::string("(none)"), "past the exact range: no weekday (the core's rule)");
    t.Eq(Weekday(skipping, 9007199254740991), std::string("d5"), "the last step inside it, past every leap day the week skips");
    t.Eq(Answer(OWCalendar::ParseDate(wide, "A 1", Max)), Step(9223372036854774784), "a date in the year of a now at the top");
}

OW_TEST(calendar_wide_the_leap_check_is_exact_for_every_year) {
    OWCalendarConfig threes = Threes();
    const OWCalendarIntercalary& leap = threes.intercalary[0];
    const std::vector<std::pair<int64_t, bool>> rows = {{Max, false}, {Max - 1, false}, {Max - 2, true}, {Min, false}, {Min + 1, true}};
    for (const auto& row : rows) {
        t.Eq(OWCalendar::IntercalaryInYear(threes, leap, row.first), row.second,
             "year " + std::to_string(row.first) + ": (year + offset) mod 3 is 0");
        t.Eq(OWCalendar::YearLength(threes, row.first), int64_t(row.second ? 2 : 1), "year " + std::to_string(row.first) + "'s length");
    }
    t.Eq(OWCalendar::YearStartStep(threes, 6917529027641081855), int64_t(9223372036854775806), "the last year that opens inside int64");
    t.Eq(OWCalendar::YearStartStep(threes, -6917529027641081856LL), Min, "the first, opening on -2^63 itself");
    t.Eq(OWCalendar::FloorMod(Min, 3), int64_t(1), "FloorMod at -2^63");
    t.Eq(OWCalendar::FloorDiv(Min, 3), int64_t(-3074457345618258603), "FloorDiv at -2^63");
}

OW_TEST(calendar_wide_a_date_past_int64_has_no_month_start_and_no_parse) {
    OWCalendarConfig wide = Wide();
    t.Eq(Starts(OWCalendar::MonthStartSteps(wide, 1023)), std::string("[9214364837600033793, 9218868437227404290]"), "year 1023, inside");
    t.Eq(Starts(OWCalendar::MonthStartSteps(wide, -1024)), std::string("[-9223372036854774784, -9218868437227404287]"), "year -1024, inside");
    for (int64_t y : {int64_t(1024), int64_t(1372), int64_t(2000), int64_t(-1025), Max, Min})
        t.Eq(Starts(OWCalendar::MonthStartSteps(wide, y)), std::string("[]"),
             "year " + std::to_string(y) + ": a month opens past int64 (the TypeScript SDK: rounded)");
    t.Eq(Answer(OWCalendar::ParseDate(wide, "Year 1024")), Step(9223372036854774784), "year 1024 opens inside");
    t.Eq(Answer(OWCalendar::ParseDate(wide, "A 1 1024")), Step(9223372036854774784), "its first day");
    for (const char* s : {"Year 1025", "Year 1372", "B 1 1024", "Yule 1024", "Year 9223372036854775807", "Year -1025"})
        t.Eq(Answer(OWCalendar::ParseDate(wide, s)), "error: unrecognized: \"" + std::string(s) + "\"", std::string(s) + ": past int64, refused");
    t.Eq(Answer(OWCalendar::ParseDate(wide, "B 1", Max)), std::string("error: unrecognized: \"B 1\""), "month B in the year of a now at the top");
    OWCalendarConfig lng = Long();
    t.Eq(Answer(OWCalendar::ParseDate(lng, "9223372036854775807 L")), Step(9214364837600034815), "Long's year 2^63 - 1, inside");
    t.Eq(Answer(OWCalendar::ParseDate(lng, "-9223372036854775807 L")), std::string("error: not a date in Long"),
         "Long's year -(2^63 - 1) lies below int64, outside Long; its year index lands in Down (a wrapped one landed in Long)");
    OWCalendarConfig open = Read(R"({"version":1,"grain":"year","eras":[{"name":"Age","start":10}]})");
    t.Eq(Answer(OWCalendar::ParseDate(open, "9223372036854775807 Age")), std::string("error: unrecognized: \"9223372036854775807 Age\""),
         "an open era holds the date past the top: refused");
    OWCalendarConfig closed = Read(R"({"version":1,"grain":"year","eras":[{"name":"Age","start":10,"end":100}]})");
    t.Eq(Answer(OWCalendar::ParseDate(closed, "9223372036854775807 Age")), Step(Max), "a closed era does not: the year index is read, in no era");
}

OW_TEST(calendar_wide_an_integer_past_int64_is_the_minimum) {
    OWCalendarConfig wide = Wide();
    t.Eq(OWCalendar::YearStartStep(wide, 1024), int64_t(9223372036854774784), "year 1024 opens inside");
    t.Eq(OWCalendar::YearStartStep(wide, -1024), int64_t(-9223372036854774784LL), "year -1024 opens inside");
    for (int64_t y : {int64_t(1025), int64_t(1372), int64_t(-1025), Max, Min})
        t.Eq(OWCalendar::YearStartStep(wide, y), Min, "year " + std::to_string(y) + " opens past int64: the minimum, never a wrapped step");
    OWCalendarConfig lng = Long();
    t.Eq(OWCalendar::AbsYearForEraYear(lng, 0, Max), int64_t(9214364837600034815), "Long's year 2^63 - 1, inside");
    t.Eq(OWCalendar::AbsYearForEraYear(lng, 1, Max), -Max, "Down's year 2^63 - 1, inside");
    t.Eq(OWCalendar::AbsYearForEraYear(lng, 0, Min), Min, "Long's year -2^63 lies below int64 (it wrapped to a positive)");
    t.Eq(OWCalendar::AbsYearForEraYear(lng, 1, Min), Min, "Down's year -2^63 is 2^63, past the top");
    OWCalendarConfig down = Read(R"({"version":1,"grain":"year","eras":[{"name":"Down","start":0,"direction":"down"}]})");
    t.Eq(OWCalendar::DisplayYear(down, -5, 0), int64_t(5), "Down shows step -5 as year 5");
    t.Eq(OWCalendar::DisplayYear(down, Min, 0), Min, "and the bottom step as 2^63: past int64");
    OWCalendarConfig up = Read(R"({"version":1,"grain":"year","eras":[{"name":"Up","start":9007199254740991}]})");
    t.Eq(OWCalendar::DisplayYear(up, Max, 0), int64_t(9214364837600034817), "Up's year of the top step, inside");
    t.Eq(OWCalendar::DisplayYear(up, Min, 0), Min, "Up's year of the bottom step lies below int64");
}
