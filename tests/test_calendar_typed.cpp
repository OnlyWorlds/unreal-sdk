// OWCalendar's second half by hand: what the parity vectors (test_calendar_parity.cpp) cannot carry. The answers' shapes,
// a missing calendar, numbers past JavaScript's, the lowercasing, the size bounds a builder is told of, and the
// TypeScript SDK's own weekday tests on its Kirrowmoss and Harptos calendars (test/calendar-kernel.test.mjs, 4.220.1).
// Each is ported from the Godot SDK's tests/test_calendar_labels.gd and tests/test_calendar_weekday.gd, and the Unity
// SDK's Tests/Editor/OWCalendarParityTests.cs, which pin the same answers.

#include "ow_test.h"

#include "OWCalendar.h"
#include "OWJson.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace OnlyWorlds;

namespace {

OWJsonValue J(const std::string& text) {
    OWJsonParseResult r = OWJson::Parse(text);
    return r.ok ? r.value : OWJsonValue();
}

OWCalendarConfig Cal(const std::string& json) {
    std::optional<OWCalendarConfig> c = OWCalendar::ReadValue(J(json));
    return c ? *c : OWCalendarConfig();
}

// Frost and Thaw, ten days each, After Gate from step 0.
OWCalendarConfig Two() {
    return Cal(R"({"version":1,"grain":"day","bundles":{"months":{"names":["Frost","Thaw"],"lengths":[10,10]}},)"
               R"("eras":[{"name":"After Gate","abbrev":"AG","start":0}]})");
}

std::string Answer(const OWCalendarParse& r) {
    return r.IsError() ? "error: " + r.error : "step " + std::to_string(*r.step);
}
std::string Step(int64_t n) { return "step " + std::to_string(n); }
std::string Error(const std::string& e) { return "error: " + e; }

std::vector<std::string> V(std::initializer_list<const char*> items) { return std::vector<std::string>(items.begin(), items.end()); }

std::string Joined(const std::vector<std::string>& v) {
    std::string s;
    for (const std::string& x : v) s += "[" + x + "]";
    return s;
}

const char* const Kirrowmoss = R"({"version":1,"grain":"day","eras":[{"name":"Kingsreckoning","abbrev":"KR","start":-131400,"end":-3600,"restart":true,"closed":true},{"name":"Occupation Count","abbrev":"OC","start":-3600,"restart":true,"closed":true},{"name":"Freehold Tally","abbrev":"FT","start":0,"restart":true}],"bundles":{"months":{"names":["Sowmarch","Thistlewane","Greening","Suncrest","Longhay","Ashfall","Rootdeep","Frostwake","Bellmoot","Hearthtide","Graytide","Coldmark"],"lengths":[30,28,32,30,31,29,30,28,32,30,29,31]},"week":{"length":6,"names":["Ondel","Tresk","Mireth","Aldun","Volk","Hearth"],"mode":"free"}},"format":"{day} {month}, Year {year} {era}"})";
const char* const Harptos = R"({"version":1,"grain":"day","eras":[{"name":"Dalereckoning","abbrev":"DR","start":0,"restart":true,"year_base":0}],"bundles":{"months":{"names":["Hammer","Alturiak","Ches","Tarsakh","Mirtul","Kythorn","Flamerule","Eleasis","Eleint","Marpenoth","Uktar","Nightal"],"lengths":[30,30,30,30,30,30,30,30,30,30,30,30]},"week":{"length":10,"names":["1st","2nd","3rd","4th","5th","6th","7th","8th","9th","10th"],"mode":"nested"}},"intercalary":[{"name":"Midwinter","after_month":1},{"name":"Greengrass","after_month":3},{"name":"Midsummer","after_month":7},{"name":"Shieldmeet","after_month":7,"every_years":4},{"name":"Highharvestide","after_month":9},{"name":"Feast of the Moon","after_month":11}],"format":"{day} {month}, {year} {era}","format_intercalary":"{intercalary}, {year} {era}"})";

std::string WithFormat(const std::string& json, const std::string& format) {
    OWJsonValue v = J(json);
    v.Set("format", OWJsonValue::String(format));
    return OWJson::Stringify(v);
}

}  // namespace

// -- parsing (Godot test_calendar_labels.gd test_parse_answers_shape, test_a_null_calendar_reads_bare_numbers,
// test_numbers_past_javascripts, test_an_abbrev_not_a_string, test_the_lowercasing_godot_does_not_reproduce; Unity
// OWCalendarParityTests KnownDifference_ParseDate_*) ------------------------------------------------------------------

OW_TEST(calendar_parse_answers_shape) {
    OWCalendarConfig cal = Two();
    OWCalendarParse ok = OWCalendar::ParseDate(cal, "3 Thaw 2 AG");
    t.Ok(!ok.IsError(), "a date");
    t.Eq(Answer(ok), Step(32), "3 Thaw of year 2");
    t.Ok(ok.error.empty(), "no error beside a step");
    OWCalendarParse bad = OWCalendar::ParseDate(cal, "3 Thaw zzz");
    t.Eq(Answer(bad), Error("unrecognized: \"zzz\""), "an error: npm's words, the word as normalized");
    t.Ok(bad.IsError() && !bad.step, "an error holds no step");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "Frost 3", 25)), Step(22), "now 25: year 1, Frost 3");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "Frost 3")), Error("add a year (the world clock has no now set)"), "no now");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "   ")), Error("empty date"), "white space alone");
}

OW_TEST(calendar_parse_with_no_calendar_reads_a_bare_step) {
    std::optional<OWCalendarConfig> none;
    t.Eq(Answer(OWCalendar::ParseDate(none, " -12 ")), Step(-12), "a bare step");
    t.Eq(Answer(OWCalendar::ParseDate(none, "5 AE")), Error("no calendar: only a bare step reads"), "words");
    t.Eq(Answer(OWCalendar::ParseDate(none, "")), Error("empty date"), "nothing");
    t.Eq(Answer(OWCalendar::ParseDate(std::optional<OWCalendarConfig>(Two()), "3 Thaw 2 AG")), Step(32), "a calendar held");
}

OW_TEST(calendar_parse_numbers_past_javascripts) {
    // npm's parseInt reads into a double ("9007199254740993" is step 9007199254740992 there); a step is an int64 here.
    OWCalendarConfig cal = Two();
    t.Eq(Answer(OWCalendar::ParseDate(cal, "9007199254740993")), Step(9007199254740993LL), "past 2^53, exact");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "9223372036854775807")), Step(INT64_MAX), "the largest int64");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "-9223372036854775808")), Step(INT64_MIN), "the smallest int64");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "9223372036854775808")), Error("unrecognized: \"9223372036854775808\""),
         "past an int64 there is no step");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "-000000000000000000000012")), Step(-12), "leading zeros are no size");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "Frost 99999999999999999999")), Error("unrecognized: \"99999999999999999999\""),
         "beside a word");
}

OW_TEST(calendar_parse_an_abbrev_not_a_string) {
    // An abbrev that is not a string is ignored: no word to match (npm threw a TypeError here before 4.256.2).
    OWCalendarConfig five = Cal(R"({"version":1,"grain":"year","eras":[{"name":"Fifth","abbrev":5,"start":0}]})");
    t.Eq(Answer(OWCalendar::ParseDate(five, "3 5")), Error("expected a year"), "two numbers, no era word");
    t.Eq(Answer(OWCalendar::ParseDate(five, "Year 3 Fifth")), Step(2), "the name still reads");
    OWCalendarConfig lists = Cal(R"({"version":1,"grain":"year","eras":[{"name":"More","abbrev":["a","b"],"start":0}]})");
    t.Eq(Answer(OWCalendar::ParseDate(lists, "1 a,b")), Error("unrecognized: \"a\""), "a list's printed words are no era");
}

OW_TEST(calendar_parse_the_lowercasing_this_sdk_does_not_reproduce) {
    // JavaScript lowers a final capital sigma to ς (it reads the next character); here to σ everywhere, as in the Godot
    // and Unity SDKs. npm answers "σασ 5" unrecognized and "5 σας" step 4 (Node 22); here the other way round.
    OWCalendarConfig cal = Cal(R"({"version":1,"grain":"year","eras":[{"name":"ΣΑΣ","start":0}]})");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "σασ 5")), Step(4), "the name lowers to σασ here");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "5 σας")), Error("unrecognized: \"σας\""), "a typed final sigma is not σ");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "ΣΑΣ 5")), Step(4), "the name as written reads in both");
}

OW_TEST(calendar_parse_lowercases_as_javascript_does) {
    // toLowerCase, not case folding: İ is i and a combining dot above, ſ stays ſ, a Cherokee capital lowers to its small
    // letter (folding goes the other way), ẞ is ß.
    OWCalendarConfig cal = Cal(R"({"version":1,"grain":"year","eras":[{"name":"İSTAN","start":0},{"name":"ſun","start":100},)"
                               R"({"name":"Ꭰ","start":200},{"name":"GROẞ","start":300}]})");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "i\xCC\x87stan 1")), Step(0), "İ lowers to i and U+0307");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "istan 1")), Error("unrecognized: \"istan\""), "not to a bare i");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "sun 1")), Error("unrecognized: \"sun\""), "ſ is not s");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "\xEA\xAD\xB0 1")), Step(200), "Ꭰ (U+13A0) and ꭰ (U+AB70) read alike");
    t.Eq(Answer(OWCalendar::ParseDate(Two(), "3 Ꭰ")), Error("unrecognized: \"\xEA\xAD\xB0\""), "Ꭰ lowers to ꭰ, never the other way");
    t.Eq(Answer(OWCalendar::ParseDate(cal, "groß 1")), Step(300), "ẞ lowers to ß");
}

// -- a weekday in a written date (Godot test_calendar_weekday.gd, the TypeScript SDK's own four tests) ----------------

OW_TEST(calendar_parse_a_weekday_beside_a_whole_date) {
    OWCalendarConfig k = Cal(Kirrowmoss);
    std::optional<std::string> own = OWCalendar::WeekdayForStep(k, 7603);
    t.Eq(own.value_or(""), std::string("Tresk"), "the date's own weekday");
    for (const std::string& s : {std::string("Tresk, 14 Thistlewane, Year 22 FT"), std::string("Tresk 14 Thistlewane Year 22 FT"),
                                 std::string("14 Thistlewane, TRESK. Year 22 FT")})
        t.Eq(Answer(OWCalendar::ParseDate(k, s)), Step(7603), s);
    t.Eq(Answer(OWCalendar::ParseDate(k, "Ondel, 14 Thistlewane, Year 22 FT")), Error("that date falls on Tresk, not Ondel"),
         "another weekday, refused naming both");
    t.Eq(Answer(OWCalendar::ParseDate(k, "Tresk, Thistlewane 14", 7900)), Step(7603), "in the now's year");
    t.Eq(Answer(OWCalendar::ParseDate(k, "Volk, Thistlewane 14", 7900)), Error("that date falls on Tresk, not Volk"),
         "in the now's year, refused");
    t.Eq(Answer(OWCalendar::ParseDate(k, "Tresk, Thistlewane 14")), Error("add a year (the world clock has no now set)"),
         "the date's own refusal first");
}

OW_TEST(calendar_parse_a_weekday_names_no_date_alone) {
    OWCalendarConfig k = Cal(Kirrowmoss);
    t.Ok(OWCalendar::ParseDate(k, "Tresk").IsError(), "a weekday alone");
    t.Ok(OWCalendar::ParseDate(k, "Tresk FT").IsError(), "a weekday and an era");
    // Harptos' week is nested in the months: Shieldmeet, between them, has no weekday.
    OWCalendarConfig h = Cal(Harptos);
    t.Ok(!OWCalendar::ParseDate(h, "Shieldmeet 1372").IsError(), "Shieldmeet reads");
    t.Eq(Answer(OWCalendar::ParseDate(h, "1st, Shieldmeet 1372")), Error("that date has no weekday, not 1st"), "no weekday");
    t.Eq(Answer(OWCalendar::ParseDate(h, "3rd, 3 Hammer 1372")), Answer(OWCalendar::ParseDate(h, "3 Hammer 1372")), "its own");
    t.Eq(Answer(OWCalendar::ParseDate(h, "3rd Hammer 1372")), Error("that date falls on 1st, not 3rd"), "the 1st, not the 3rd");
}

OW_TEST(calendar_parse_weekday_names_are_tried_last_and_never_as_numbers) {
    const std::string months = R"("months":{"names":["Frost","Thaw"],"lengths":[10,10]})";
    OWCalendarConfig shared = Cal(R"({"version":1,"grain":"day","bundles":{)" + months + R"(,"week":{"length":2,"names":["Frost","Sunday"]}}})");
    t.Eq(Answer(OWCalendar::ParseDate(shared, "3 Frost 4")), Step(4 * 20 + 2), "a month's and a weekday's word: the month");
    OWCalendarConfig numeric = Cal(R"({"version":1,"grain":"day","bundles":{)" + months + R"(,"week":{"length":2,"names":["1","2"]}}})");
    t.Eq(Answer(OWCalendar::ParseDate(numeric, "1 Frost 4")), Step(4 * 20), "a name that reads as a number is never tried");
    for (const char* names : {R"(["Moonday"])", R"(["Moonday","Sunday","Starday"])"}) {
        OWCalendarConfig ragged = Cal(R"({"version":1,"grain":"day","bundles":{)" + months + R"(,"week":{"length":2,"names":)" + names + "}}}");
        t.Eq(Answer(OWCalendar::ParseDate(ragged, "Moonday, 1 Frost 4")), Error("unrecognized: \"moonday\""), names);
    }
}

OW_TEST(calendar_parse_a_template_with_the_weekday_parses_back_every_step_of_three_years) {
    size_t bad = 0;
    for (const char* format : {"{weekday}, {day} {month}, Year {year} {era}", "{weekday} {day} {month} {year} {era}",
                               "{day} {month} {year} {era}, {weekday}"}) {
        OWCalendarConfig cal = Cal(WithFormat(Kirrowmoss, format));
        for (int64_t n = 7200; n < 7200 + 3 * 360; ++n) {
            OWCalendarParse p = OWCalendar::ParseDate(cal, OWCalendar::FormatStep(cal, n));
            if (p.IsError() || *p.step != n) {
                if (++bad <= 3) t.Fail(std::string(format) + " at " + std::to_string(n) + ": " + Answer(p));
            }
        }
    }
    t.Eq(bad, size_t(0), "every step parses back");
}

// -- validating (Godot test_validate_*; Unity KnownDifference_Validate_OfNoConfig) ------------------------------------

OW_TEST(calendar_validate_reads_a_calendar_the_reader_takes) {
    // The builder is loud where the reader is quiet: a value ReadConfig takes can still have problems.
    const std::string raw = R"({"version":1,"grain":"day","bundles":{"months":{"names":["A"],"lengths":[5]},"week":{"length":3,"names":["x"]}},)"
                            R"("eras":[{"name":"Old","start":0,"end":10},{"name":"New","start":5}]})";
    std::optional<OWCalendarConfig> cal = OWCalendar::ReadConfig(J(raw));
    t.Ok(cal.has_value(), "a calendar");
    t.Eq(Joined(OWCalendar::ValidateValue(J(raw))),
         Joined(V({"Give the week as many day names as its length", "Eras \"Old\" and \"New\" overlap"})), "two problems");
    if (cal) t.Eq(Joined(OWCalendar::ValidateValue(cal->raw)), Joined(OWCalendar::ValidateValue(J(raw))), "the read calendar's raw value");
    t.Eq(Joined(OWCalendar::ValidateValue(OWJsonValue::Null())), Joined(V({"Unsupported calendar version: undefined", "Grain is required"})),
         "null (npm throws): a value with no keys");
    t.Eq(Joined(OWCalendar::ValidateValue(J(R"({"version":1,"grain":"   "})"))), Joined(V({"Grain is required"})), "a grain of white space");
    t.Eq(Joined(OWCalendar::ValidateValue(J(R"({"version":1,"grain":"year","eras":[{"name":"S","start":10,"end":5,"direction":"Up"}]})"))),
         Joined(V({"Era \"S\": end must be after start"})), "a direction neither up nor down is checked as up (npm 4.256.4)");
    t.Eq(Joined(OWCalendar::ValidateValue(OWJsonValue::String(raw))),
         Joined(V({"Unsupported calendar version: undefined", "Grain is required"})), "a JSON string is a string here");
}

OW_TEST(calendar_validate_an_open_era_ends_at_the_next_era_that_is_not_down) {
    // Serial 164 (calendar.md): a direction is down only when it is the string "down"; any other value reads as absent,
    // so the era counts up and ends an open era before it (the fixture's
    // era-direction-{sideways,a-number,an-object}-ends-an-open-era-before-it), in the overlap check as in the reading.
    const std::string head = R"({"version":1,"grain":"day","bundles":{"months":{"names":["Frost","Thaw"],"lengths":[10,10]}},"eras":[)";
    for (const char* dir : {R"("sideways")", "1", "{}"}) {
        const std::string raw = head + R"({"name":"Old","start":0},{"name":"New","start":100,"end":200,"direction":)" + dir + "}]}";
        t.Eq(Joined(OWCalendar::ValidateValue(J(raw))), std::string(), std::string("direction ") + dir + ": no overlap");
    }
    // Down eras are still passed over: Old runs past Ebb and Undertow to New, so it overlaps both down eras. An open
    // end at the next era of any direction would stop at Ebb and miss Undertow; the next exactly-"up" era would miss
    // New and add Old with New.
    const std::string skip = head + R"({"name":"Old","start":0},{"name":"Ebb","start":60,"end":50,"direction":"down"},)"
                             R"({"name":"Undertow","start":80,"end":70,"direction":"down"},)"
                             R"({"name":"New","start":100,"end":200,"direction":"sideways"}]})";
    t.Eq(Joined(OWCalendar::ValidateValue(J(skip))),
         Joined(V({"Eras \"Old\" and \"Ebb\" overlap", "Eras \"Old\" and \"Undertow\" overlap"})), "down eras between");
}

OW_TEST(calendar_validate_checks_an_era_whose_direction_is_not_down_as_up) {
    // npm 4.256.4: the end-after-start check is for every era whose direction is not the string "down" (absent, "up",
    // or a value of any other kind), as the reading counts such an era up. The down check stays for "down" alone.
    for (const char* dir : {"1", "{}"}) {
        const std::string raw = std::string(R"({"version":1,"grain":"year","eras":[{"name":"S","start":10,"end":5,"direction":)") + dir + "}]}";
        t.Eq(Joined(OWCalendar::ValidateValue(J(raw))), Joined(V({"Era \"S\": end must be after start"})),
             std::string("direction ") + dir + ": refused");
    }
}

OW_TEST(calendar_validate_names_the_size_bound_past_its_line_and_not_at_it) {
    auto eras_of = [](int n) {
        std::string eras;
        for (int i = 0; i < n; ++i)
            eras += std::string(i ? "," : "") + R"({"name":"E)" + std::to_string(i) + R"(","start":)" + std::to_string(i * 10) +
                    R"(,"end":)" + std::to_string(i * 10 + 5) + "}";
        return J(R"({"version":1,"grain":"year","eras":[)" + eras + "]}");
    };
    auto year_of = [](const std::string& lengths, const std::string& names) {
        return J(R"({"version":1,"grain":"day","bundles":{"months":{"names":)" + names + R"(,"lengths":)" + lengths + "}}}");
    };
    t.Eq(Joined(OWCalendar::ValidateValue(eras_of(256))), std::string(), "256 eras: at the line");
    t.Eq(Joined(OWCalendar::ValidateValue(eras_of(257))), Joined(V({"A calendar holds at most 256 eras"})), "257 eras: past it");
    t.Eq(Joined(OWCalendar::ValidateValue(year_of("[9007199254740991]", R"(["M0"])"))), std::string(), "a year of 2^53 - 1 steps");
    t.Eq(Joined(OWCalendar::ValidateValue(year_of("[9007199254740991,1]", R"(["M0","M1"])"))),
         Joined(V({"A year holds at most 2^53 - 1 steps"})), "a year one step longer");
    // With no months a year is year.steps, held to the same line (npm 4.212.2).
    t.Eq(Joined(OWCalendar::ValidateValue(J(R"({"version":2,"grain":"day","bundles":{"year":{"steps":9007199254740992}}})"))),
         Joined(V({"A year holds at most 2^53 - 1 steps"})), "year.steps of 2^53: past the line");
    t.Eq(Joined(OWCalendar::ValidateValue(J(R"({"version":2,"grain":"day","bundles":{"year":{"steps":9007199254740991}}})"))),
         std::string(), "year.steps of 2^53 - 1: at it");
}

// -- the year length and durations (Godot test_a_null_calendar_reads_bare_numbers,
// test_a_step_name_not_a_string_reads_as_absent_and_a_whole_count_is_exact; Unity
// FormatDuration_ManyYears_PrintsTheNumberAsJavaScriptDoes) ---------------------------------------------------------

OW_TEST(calendar_duration_with_no_calendar_counts_steps) {
    std::optional<OWCalendarConfig> none;
    t.Eq(OWCalendar::FormatDuration(none, -3), std::string("3 steps"), "steps, the sign dropped");
    t.Eq(OWCalendar::FormatDuration(none, 1), std::string("1 step"), "one step");
    t.Ok(!OWCalendar::ApproxYearLength(none).has_value(), "no year");
    t.Eq(OWCalendar::ApproxYearLength(std::optional<OWCalendarConfig>(Two())).value_or(-1), int64_t(20), "a calendar held");
}

OW_TEST(calendar_duration_a_step_name_not_a_string_reads_as_absent_and_a_whole_count_is_exact) {
    // The TypeScript SDK 4.212.1's vectors: a step_name of the wrong kind reads as absent, the span worded in the grain,
    // and a whole count is shown as it is (n * 100 is not exact past 2^53 / 100).
    auto day = [](const std::string& extra) { return Cal(R"({"version":2,"grain":"day")" + extra + "}"); };
    t.Eq(OWCalendar::FormatDuration(day(R"(,"step_name":5)"), 3), std::string("3 days"), "a number");
    t.Eq(OWCalendar::FormatDuration(day(R"(,"step_name":null)"), 1), std::string("1 day"), "null");
    t.Eq(OWCalendar::FormatDuration(day(R"(,"step_name":["sol"])"), 2), std::string("2 days"), "a list");
    t.Eq(OWCalendar::FormatDuration(day(""), 9007199254740990.0), std::string("9007199254740990 days"), "a whole count, exact");
    t.Eq(OWCalendar::FormatDuration(day(""), 9007199254740991.0), std::string("9007199254740991 days"), "2^53 - 1, exact");
    t.Eq(OWCalendar::FormatDuration(day(""), 0.333), std::string("0.33 days"), "a fraction, to two decimals");
    t.Eq(OWCalendar::FormatDuration(day(R"(,"step_name":5)"), 2.5), std::string("2.5 days"), "a fraction of a step");
    t.Eq(OWCalendar::FormatDuration(day(R"(,"step_name":"  sol  ")"), 2), std::string("2 sols"), "a step name, trimmed");
    t.Eq(OWCalendar::FormatDuration(day(R"(,"step_name":" ")"), 2), std::string("2 steps"), "a step name of white space: step");
}

OW_TEST(calendar_duration_many_years_prints_the_number_as_javascript_does) {
    // 4.5e15 years: JavaScript writes whole numbers below 1e21 in full.
    OWCalendarConfig cal = Cal(R"({"version":1,"grain":"season","bundles":{"year":{"steps":2}}})");
    t.Eq(OWCalendar::FormatDuration(cal, 9000000000000000.0), std::string("4500000000000000 years"), "in full");
    t.Eq(OWCalendar::FormatDuration(cal, 2e21), std::string("1e+21 years"), "from 1e21, an exponent");
    t.Eq(OWCalendar::FormatDuration(cal, 3), std::string("1.5 years"), "one decimal under 10 years");
    t.Eq(OWCalendar::FormatDuration(cal, 1), std::string("1 season"), "under a year, the step word");
    OWCalendarConfig years = Cal(R"({"version":1,"grain":"Year"})");
    t.Eq(OWCalendar::FormatDuration(years, 19), std::string("19 Years"), "a grain of year with no year structure: each step a year");
}

// -- month starts and era domains (Godot test_month_starts_shape; the domains as the profile's step 4 reads them) ----

namespace {

std::string Starts(const std::vector<OWMonthStart>& v) {
    std::string s;
    for (const OWMonthStart& m : v) s += "[" + std::to_string(m.month) + " " + m.name + " " + std::to_string(m.step) + "]";
    return s;
}

std::string Domains(const OWCalendarConfig& cal) {
    std::string s;
    for (const OWEraDomain& d : OWCalendar::EraDomains(cal))
        s += "[" + (d.era >= 0 ? cal.eras[static_cast<size_t>(d.era)].name : std::string("?")) + " " +
             (d.lo ? std::to_string(*d.lo) : std::string("open")) + " " + (d.hi ? std::to_string(*d.hi) : std::string("open")) + "]";
    return s;
}

}  // namespace

OW_TEST(calendar_month_starts) {
    t.Eq(Starts(OWCalendar::MonthStartSteps(Two(), -1)), std::string("[1 Frost -20][2 Thaw -10]"), "year -1");
    t.Eq(Starts(OWCalendar::MonthStartSteps(Two(), 3)), std::string("[1 Frost 60][2 Thaw 70]"), "year 3");
    OWCalendarConfig harptos = Cal(Harptos);
    std::vector<OWMonthStart> y1372 = OWCalendar::MonthStartSteps(harptos, 1372);
    t.Eq(y1372.size(), size_t(12), "twelve months");
    if (y1372.size() == 12) {
        // Midwinter after Hammer; Midsummer and Shieldmeet (1372 is a leap year) after Flamerule.
        t.Eq(y1372[1].step - y1372[0].step, int64_t(31), "Hammer and Midwinter");
        t.Eq(y1372[7].step - y1372[6].step, int64_t(32), "Flamerule, Midsummer and Shieldmeet");
        t.Eq(OWCalendar::FormatStep(harptos, y1372[7].step), std::string("1 Eleasis, 1372 DR"), "the first of Eleasis");
    }
    std::vector<OWMonthStart> y1373 = OWCalendar::MonthStartSteps(harptos, 1373);
    t.Eq(y1373.size() == 12 ? y1373[7].step - y1373[6].step : 0, int64_t(31), "no Shieldmeet in 1373");
    t.Ok(OWCalendar::MonthStartSteps(Cal(R"({"version":1,"grain":"year"})"), 0).empty(), "no months");
    t.Ok(OWCalendar::MonthStartSteps(std::optional<OWCalendarConfig>(), 0).empty(), "no calendar");
    t.Eq(Starts(OWCalendar::MonthStartSteps(std::optional<OWCalendarConfig>(Two()), 0)), std::string("[1 Frost 0][2 Thaw 10]"),
         "a calendar held");
}

OW_TEST(calendar_era_domains) {
    t.Eq(Domains(Cal(R"({"version":1,"grain":"year","eras":[{"name":"Second","start":100},{"name":"Late","start":50,"end":80},)"
                     R"({"name":"New","start":0},{"name":"Old","start":-100,"direction":"down"}]})")),
         std::string("[Old open -100][New 0 50][Late 50 80][Second 100 open]"),
         "in order of start; an open up era ends at the next up era's start; a down era runs from the beginning to its pivot");
    t.Eq(Domains(Cal(R"({"version":1,"grain":"year","eras":[{"name":"A","start":0},{"name":"B","start":10,"end":5,"direction":"down"},)"
                     R"({"name":"C","start":20}]})")),
         std::string("[A 0 20][B 5 10][C 20 open]"), "a down era between two up eras ends neither");
    t.Eq(Domains(Cal(R"({"version":1,"grain":"year","eras":[{"name":"X","start":0,"end":5},{"name":"Y","start":0}]})")),
         std::string("[X 0 5][Y 0 open]"), "equal starts in list order");
    t.Eq(Domains(Cal(R"({"version":1,"grain":"year"})")), std::string(), "no eras");
    // EraForStep picks among them: the latest start, then up over down, then the later in the list.
    OWCalendarConfig overlap = Cal(R"({"version":1,"grain":"year","eras":[{"name":"X","start":0,"end":5},{"name":"Y","start":0}]})");
    t.Eq(OWCalendar::EraForStep(overlap, 3), 1, "two eras from one start: the later listed");
    t.Eq(OWCalendar::EraForStep(overlap, 7), 1, "past X's end: Y");
    t.Eq(OWCalendar::EraForStep(overlap, -1), -1, "before both: none");
}

// -- an axis's labels (Godot test_a_null_calendar_reads_bare_numbers,
// test_a_date_past_the_exact_range_is_a_plain_number_in_every_label, test_an_abbrev_not_a_string; Unity
// YearBase_IsZeroOrOne_AsNpmReadsIt) ------------------------------------------------------------------------------------

OW_TEST(calendar_labels_with_no_calendar_are_the_bare_step) {
    std::optional<OWCalendarConfig> none;
    t.Eq(OWCalendar::FormatYearLabel(none, -5), std::string("-5"), "year label");
    t.Eq(OWCalendar::FormatMidLabel(none, 7), std::string("7"), "mid label");
    std::optional<OWCalendarConfig> two = Two();
    t.Eq(OWCalendar::FormatYearLabel(two, 25), std::string("2 AG"), "a calendar held: year label");
    t.Eq(OWCalendar::FormatMidLabel(two, 25), std::string("6 Frost 2"), "a calendar held: mid label, no era word");
}

OW_TEST(calendar_labels_read_the_era_word_as_the_typescript_sdk_does) {
    t.Eq(OWCalendar::FormatYearLabel(Two(), -1), std::string("-1"), "outside every era, the year alone");
    OWCalendarConfig named = Cal(R"({"version":1,"grain":"year","eras":[{"name":"Long Peace","start":0}]})");
    t.Eq(OWCalendar::FormatYearLabel(named, 4), std::string("5 Long Peace"), "no abbrev: the name");
    OWCalendarConfig five = Cal(R"({"version":1,"grain":"year","eras":[{"name":"Fifth","abbrev":5,"start":0}]})");
    t.Eq(OWCalendar::FormatYearLabel(five, 2), std::string("3 Fifth"), "an abbrev that is a number is ignored: the name");
    OWCalendarConfig quiet = Cal(R"({"version":1,"grain":"year","eras":[{"name":"Quiet","abbrev":"","start":0}]})");
    t.Eq(OWCalendar::FormatYearLabel(quiet, 2), std::string("3"), "an empty abbrev, the year alone");
    for (const char* falsy : {"0", "false"}) {
        OWCalendarConfig cal = Cal(std::string(R"({"version":1,"grain":"year","eras":[{"name":"Quiet","abbrev":)") + falsy + R"(,"start":0}]})");
        t.Eq(OWCalendar::FormatYearLabel(cal, 2), std::string("3 Quiet"), std::string("an abbrev that is not a string, the name: ") + falsy);
    }
    OWCalendarConfig down = Cal(R"({"version":1,"grain":"year","eras":[{"name":"Before","abbrev":"BG","start":0,"direction":"down"},{"name":"After","abbrev":"AG","start":0}]})");
    t.Eq(OWCalendar::FormatYearLabel(down, -1), std::string("1 BG"), "a down era counts back");
    t.Eq(OWCalendar::FormatYearLabel(down, 0), std::string("1 AG"), "its pivot opens the up era");
    // year_base is 0 or 1 (the profile, with its fixture case refuse-year-base-five).
    auto era = [](const char* yb) {
        return std::string(R"({"version":1,"grain":"year","eras":[{"name":"Age","start":0,"year_base":)") + yb + "}]}";
    };
    t.Eq(OWCalendar::FormatYearLabel(Cal(era("0")), 0), std::string("0 Age"), "year_base 0");
    t.Eq(OWCalendar::FormatYearLabel(Cal(era("1")), 0), std::string("1 Age"), "year_base 1");
}

OW_TEST(calendar_labels_past_the_exact_range_are_the_plain_step) {
    // An era starting at -(2^53 - 1): step 0 shows year 2^53 there.
    OWCalendarConfig longer = Cal(R"({"version":1,"grain":"year","eras":[{"name":"Long","abbrev":"L","start":-9007199254740991}]})");
    t.Ok(OWCalendar::IsPastExactRange(longer, 0), "step 0 is past the range");
    t.Eq(OWCalendar::FormatYearLabel(longer, 0), std::string("0"), "the year label is the plain step, never a rounded year");
    t.Eq(OWCalendar::FormatMidLabel(longer, 0), std::string("0"), "the mid label too");
    t.Eq(OWCalendar::FormatYearLabel(longer, -9007199254740991LL), std::string("1 L"), "the era's first year is worded");
    // A leap rule's offset at the line: year 0 plus it is inside, year 1 plus it past.
    OWCalendarConfig leap = Cal(R"({"version":2,"grain":"day","bundles":{"months":{"names":["A"],"lengths":[1]}},)"
                                R"("intercalary":[{"name":"Leap","after_month":1,"every_years":1,"offset":9007199254740991}]})");
    t.Eq(OWCalendar::FormatMidLabel(leap, 0), std::string("1 A 0"), "a day of year 0");
    t.Eq(OWCalendar::FormatMidLabel(leap, 1), std::string("Leap 0"), "the leap day of year 0");
    t.Eq(OWCalendar::FormatMidLabel(leap, 2), std::string("2"), "a day of year 1: the plain step");
    t.Eq(OWCalendar::FormatYearLabel(leap, 3), std::string("3"), "its leap day's year label too");
    t.Eq(OWCalendar::FormatYearLabel(Two(), INT64_MAX), std::to_string(INT64_MAX), "a step past 2^53 - 1");
}

// -- choosing a calendar (Godot test_resolve_never_chosen_is_its_own_value; Unity OWCalendarLens.ResolveCalendar) --

OW_TEST(calendar_resolve_never_chosen_is_apart_from_a_choice_of_none) {
    std::vector<OWJsonValue> one = J(R"([{"id":"c1","name":"Imperial","atlas_calendar":{"version":1,"grain":"day"}}])").Items();
    std::vector<OWJsonValue> two = J(R"([{"id":"c1","name":"Imperial","atlas_calendar":{"version":1,"grain":"day"}},)"
                                     R"({"id":"c2","name":"","atlas_calendar":"{\"version\":1,\"grain\":\"year\"}"},)"
                                     R"({"id":"c3","name":"Broken","atlas_calendar":{"version":9,"grain":"day"}},)"
                                     R"({"id":5,"name":"Numbered","atlas_calendar":{"version":1,"grain":"day"}},)"
                                     R"({"id":"","name":"Blank","atlas_calendar":{"version":1,"grain":"day"}}])").Items();
    t.Ok(!OWCalendar::ResolveCalendarNeverChosen(one).has_value(), "never chosen, no fallback");
    std::optional<OWWorldCalendar> only = OWCalendar::ResolveCalendarNeverChosen(one, true);
    t.Eq(only ? only->id : std::string("none"), std::string("c1"), "never chosen: the only one");
    t.Ok(!OWCalendar::ResolveCalendarNeverChosen(two, true).has_value(), "never chosen among several: none guessed");
    t.Ok(!OWCalendar::ResolveCalendar(one, std::nullopt).has_value(), "a choice of none stays none");
    t.Ok(!OWCalendar::ResolveCalendar(two, std::string()).has_value(), "an empty id is none, even beside an element whose id is empty");
    std::optional<OWWorldCalendar> c1 = OWCalendar::ResolveCalendar(one, std::string("c1"));
    t.Eq(c1 ? c1->calendar.grain : std::string("none"), std::string("day"), "the calendar read");
    std::optional<OWWorldCalendar> c2 = OWCalendar::ResolveCalendar(two, std::string("c2"));
    t.Eq(c2 ? c2->name + " " + c2->calendar.grain : std::string("none"), std::string("(unnamed calendar) year"),
         "a calendar held as a JSON string, its element unnamed");
    t.Ok(!OWCalendar::ResolveCalendar(two, std::string("C1")).has_value(), "the id in another letter case: none");
    t.Ok(!OWCalendar::ResolveCalendar(two, std::string("c3")).has_value(), "a calendar that does not read: none");
    t.Ok(!OWCalendar::ResolveCalendar(two, std::string("5")).has_value(), "a number id is not its text");
    t.Ok(!OWCalendar::ResolveCalendar(two, std::string("c9")).has_value(), "an id no element has: none");
}

// npm 4.256.3 (test/calendar-v2.test.mjs, "a leap rule with an offset near the safe line counts each year exactly, as
// BigInt does"): y + offset in a double rounds past 2^53, so an offset of 2^53 - 1 put year 3's start at step 5, not 6.
// The core counts in int64_t and every k + offset here lies within 2^53 + 40 of zero, so the count below is exact.
// Each year's length is checked too, beyond npm's test: a year start is counted in closed form, so only the length
// reaches the leap check.
OW_TEST(calendar_a_leap_offset_near_the_safe_line_counts_each_year_exactly) {
    const int64_t SAFE = 9007199254740991LL;  // 2^53 - 1
    auto mod = [](int64_t a, int64_t m) { return ((a % m) + m) % m; };
    auto config = [](int64_t n, const std::vector<int64_t>& except, int64_t offset) {
        std::string leap = R"({"name":"Leap","after_month":1,"every_years":)" + std::to_string(n) +
                           R"(,"offset":)" + std::to_string(offset);
        if (!except.empty()) {
            leap += R"(,"except":[)";
            for (size_t i = 0; i < except.size(); ++i) leap += (i ? "," : "") + std::to_string(except[i]);
            leap += "]";
        }
        return OWCalendar::ReadValue(
            J(R"({"version":2,"grain":"day","bundles":{"months":{"names":["A"],"lengths":[1]}},"intercalary":[)" + leap +
              "}]}"));
    };
    struct Rule {
        int64_t n;
        std::vector<int64_t> except;
    };
    const std::vector<Rule> rules = {{1, {}}, {3, {}}, {4, {100, 400}}, {7, {49}}};
    const int64_t offsets[] = {0, 12345, int64_t(1) << 52, SAFE - 2, SAFE - 1, SAFE, -SAFE + 1, -SAFE};
    std::vector<std::string> wrong;
    for (const Rule& r : rules) {
        std::string except_text;
        for (size_t i = 0; i < r.except.size(); ++i) except_text += (i ? "," : "") + std::to_string(r.except[i]);
        for (int64_t offset : offsets) {
            std::optional<OWCalendarConfig> cal = config(r.n, r.except, offset);
            std::string name = "every " + std::to_string(r.n) + " except " + except_text + " offset " + std::to_string(offset);
            if (!cal) {
                wrong.push_back(name + ": not read");
                continue;
            }
            auto leap = [&](int64_t k) {
                int64_t y = k + offset;
                bool on = mod(y, r.n) == 0;
                for (int64_t d : r.except)
                    if (mod(y, d) == 0) on = !on;
                return on;
            };
            for (int64_t y = -40; y <= 40; ++y) {
                int64_t start = 0;
                if (y >= 0)
                    for (int64_t k = 0; k < y; ++k) start += leap(k) ? 2 : 1;
                else
                    for (int64_t k = y; k < 0; ++k) start -= leap(k) ? 2 : 1;
                if (OWCalendar::YearStartStep(*cal, y) != start) wrong.push_back(name + " year " + std::to_string(y));
                if (OWCalendar::YearLength(*cal, y) != (leap(y) ? 2 : 1))
                    wrong.push_back(name + " year " + std::to_string(y) + " length");
            }
        }
    }
    std::string first;
    for (size_t i = 0; i < wrong.size() && i < 10; ++i) first += (i ? "; " : "") + wrong[i];
    t.Eq(wrong.size(), size_t(0), "every year start and length exact (first: " + first + ")");
    std::optional<OWCalendarConfig> one = config(1, {}, SAFE);
    std::vector<OWMonthStart> starts = one ? OWCalendar::MonthStartSteps(*one, 3) : std::vector<OWMonthStart>();
    t.Eq(starts.size(), size_t(1), "year 3: one month start");
    if (!starts.empty()) {
        t.Eq(starts[0].month, int64_t(1), "month 1");
        t.Eq(starts[0].name, std::string("A"), "named A");
        t.Eq(starts[0].step, int64_t(6), "year 3's month starts at step 6");
    }
}
