#pragma once
// The calendar profile (schema-dist profiles/calendar.md, amended 2026-10-25: version 2's except and offset): the
// names a world gives its time line, read from the `atlas_calendar` field. A calendar changes no date: every date field
// stays an integer step, and the calendar says how to read one aloud ("3 Frost, 12 AG").
//
// ReadValue reads the field as the TypeScript SDK's readCalendarValue does (an object, or the same object as a strict
// JSON string), refusing every value the profile's "Not a calendar" list names: a refused value is std::nullopt, and a
// tool shows the bare step, never an error. Breakdown and FormatStep are the SDK's breakdownStep and formatStep, held to
// the profile's conformance fixture (profiles/calendar.fixture.json).
//
// Numbers are read as JavaScript reads them, since the SDK is the reference: a JSON number is a double, so `1.0` is 1,
// and a whole number is one Number.isSafeInteger takes (to 2^53 - 1; `1e400` is Infinity and refused). The arithmetic
// after the read is on int64: exact, and the same as the SDK's doubles while every step and year sum stays within
// 2^53. Strings are UTF-8.
//
// The size bounds (schema-dist serial 149): a value with more than 256 eras, 64 months, a week longer than 64 steps or
// with more than 64 names, 16 entries in `intercalary`, an `except` longer than 8 (version 2), a template or a name
// longer than 256 code points (as decoded, untrimmed, not normalised), or a longest year (the months' lengths plus
// every entry in `intercalary`) past 2^53 - 1 is not a calendar. A date past the exact range (IsPastExactRange) is the
// plain step, and its breakdown holds the step alone.

#include "OWApi.h"
#include "OWJson.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace OnlyWorlds {

struct OWCalendarEra {
    std::string name;
    // What the {era} token prints in place of the name: the abbrev, read only from a string. Absent for a missing or
    // null abbrev and for one of any other kind (a number, true, a list, an object is ignored); "" prints empty.
    std::optional<std::string> abbrev;
    int64_t start = 0;  // an up era's first step; a down era's pivot (the first step it does not hold)
    std::optional<int64_t> end;  // an up era's first step past it; a down era's lowest step
    bool restart = true;  // false only for a JSON false: the year is then the absolute year
    int year_base = 1;    // 0 or 1
    bool down = false;    // direction "down"; any other direction, or none, counts up
    bool closed = false;  // read for a date-entry tool; it changes no reading
};

struct OWCalendarIntercalary {
    std::string name;
    // 0 (before month 1) to the month count: the reader refuses any other (with no months, anything above 0).
    int64_t after_month = 0;
    std::optional<int64_t> every_years;  // a leap rule: the day is there in the years its rule selects
    std::vector<int64_t> except;         // version 2 only: empty in a version-1 calendar, whatever the value holds
    int64_t offset = 0;                  // version 2 only
    bool in_week = true;                 // false only for a JSON false
};

// A calendar as read. `raw` is the value itself (parsed, when the field held a JSON string): a writer keeps it whole,
// unknown keys included, and changes only what it means to.
struct OWCalendarConfig {
    int version = 1;
    std::string grain;
    std::optional<std::string> step_name;  // a string step_name; no reading here uses it
    bool has_months = false;
    std::vector<std::string> month_names;
    std::vector<int64_t> month_lengths;
    std::optional<int64_t> year_steps;  // bundles.year.steps (months win when both are there)
    bool has_week = false;
    int64_t week_length = 0;
    std::vector<std::string> week_names;  // fewer than week_length: no weekday is printed
    bool week_nested = false;             // mode "nested"; any other mode is free
    std::vector<OWCalendarEra> eras;
    std::vector<OWCalendarIntercalary> intercalary;
    // The templates when they are strings. A template that is neither a string nor null prints the default (the SDK
    // throws there, the Python package raises; "what a reader may ignore" lets a reader print its own way).
    std::optional<std::string> format, format_intercalary;
    OWJsonValue raw;
};

// A step taken apart (the SDK's StepBreakdown). Absent fields are the structure the calendar does not have; for a date
// past the exact range (IsPastExactRange) every field but the step is absent, the years too, and era is -1.
struct OWCalendarBreakdown {
    int64_t step = 0;
    std::optional<int64_t> abs_year;  // the year index from step 0 (zero-based, Euclidean)
    std::optional<int64_t> year;      // the era's year, or abs_year with no era or restart false
    int era = -1;                     // the era's index in OWCalendarConfig::eras, or -1
    std::optional<int64_t> month;  // 1-based; absent on a day outside the months or with no months
    std::optional<std::string> month_name;
    std::optional<int64_t> day;  // 1-based within the month
    std::optional<std::string> intercalary;  // the day's name when the step is a day outside the months
    std::optional<std::string> weekday;
};

// The values a template's known tokens take; absent or "" prints empty and closes up.
struct OWCalendarTokens {
    std::optional<std::string> day, month, weekday, year, era, step, intercalary;
};

// One calendar a world holds: the element carrying the field, and the calendar it reads as.
struct OWWorldCalendar {
    std::string id;
    std::string name;  // the element's name, or "(unnamed calendar)"
    OWCalendarConfig calendar;
};

// The first step of one month in a year (OWCalendar::MonthStartSteps).
struct OWMonthStart {
    int64_t month = 0;  // 1-based
    std::string name;
    int64_t step = 0;
};

// One era's range on the number line (OWCalendar::EraDomains): lo inclusive, hi exclusive, either absent where the
// range is open on that side.
struct OWEraDomain {
    int era = -1;  // the era's index in OWCalendarConfig::eras
    std::optional<int64_t> lo;
    std::optional<int64_t> hi;
};

// What OWCalendar::ParseDate answers: a step, or an error in the TypeScript SDK's words.
struct OWCalendarParse {
    std::optional<int64_t> step;
    std::string error;  // empty when a step was read
    bool IsError() const { return !step.has_value(); }
};

namespace OWCalendar {

extern OW_API const char* const Field;      // "atlas_calendar": the field a reader finds a calendar by
extern OW_API const char* const Supertype;  // "calendar": the supertype Atlas gives a calendar Construct (convention only)

// The field's value: an object, or the same object as a JSON string (strict JSON: JSON.parse's grammar, no byte order
// mark). std::nullopt for a JSON null, any other kind, or a value the profile refuses.
OW_API std::optional<OWCalendarConfig> ReadValue(const OWJsonValue& raw);

// The object half: every "Not a calendar" rule (the SDK's readCalendarConfig), the size bounds and the longest year
// included.
OW_API std::optional<OWCalendarConfig> ReadConfig(const OWJsonValue& value);

// Every element (each a JSON object) with a valid `atlas_calendar`, in order: found by the field, never by type or
// supertype. A value that does not read is skipped.
OW_API std::vector<OWWorldCalendar> WorldCalendars(const std::vector<OWJsonValue>& elements);

extern OW_API const char* const WorldKey;  // "x_calendar": the World's key that names its calendar

// Which calendar speaks for a world (the calendar profile's "Which calendar speaks"). `world` is the World's own keys
// (world.json, or the body GET /world returns). Its `x_calendar` names the element whose calendar speaks, by an id
// matched as written: when an element of `elements` with that id carries a calendar that reads, the first such one
// speaks; anything else named (an id no element has, the id in another letter case, an element with no calendar or one
// that does not read, a value that is no string) leaves none, never another in its place. Named none (the key absent
// or null): the world's only calendar, or none when it holds several. A tool may keep its person's own pick over this.
OW_API std::optional<OWWorldCalendar> SpeakingCalendar(const OWJsonValue& world, const std::vector<OWJsonValue>& elements);

// When it is in a world: its now, a whole number of steps, or none where the world does not say (the calendar profile's
// "The world's now"). `world` is the World's own keys: world.json in a folder says `time_current`, the body GET /world
// returns says `time_range_current`, and either is taken, `time_current` first. A 0 says nothing, since it is what a
// world holds that nobody ever set, and neither does a key left out, null or anything that is no whole number: the other
// key is read then. So a world whose years run through 0 has no now at that one step, and a game that steps a world
// keeps its position somewhere besides `time_current`. A date somebody asks for (OWLensOptions::as_of) is another
// matter: 0 is a date there.
OW_API std::optional<int64_t> WorldNow(const OWJsonValue& world);

// The calendar a person chose among a world's elements (the TypeScript SDK's resolveCalendar with a string or null
// id): WorldCalendars' entry whose element id is `activeId`, the first of that id; none (bare numbers) for no id
// (std::nullopt, an explicit "no calendar") or an empty one, an id no element with a calendar has (only an element
// whose id is a string can match, as JavaScript's === compares), or an element whose calendar does not read.
OW_API std::optional<OWWorldCalendar> ResolveCalendar(const std::vector<OWJsonValue>& elements,
                                                      const std::optional<std::string>& activeId);

// When no calendar was ever chosen (resolveCalendar with no id): with `fallbackToOnly` and exactly one calendar in the
// world, that one; with several nothing is guessed; without the flag, none. SpeakingCalendar is what the world itself
// names; a tool keeps its person's own pick over it, and this is that pick's reading.
OW_API std::optional<OWWorldCalendar> ResolveCalendarNeverChosen(const std::vector<OWJsonValue>& elements,
                                                                 bool fallbackToOnly = false);

// Euclidean floor division and its modulo (b > 0).
OW_API int64_t FloorDiv(int64_t a, int64_t b);
OW_API int64_t FloorMod(int64_t a, int64_t b);

// The year arithmetic (steps 1 and 3): step 0 opens year 0; a year is the months' lengths, each yearly day outside the
// months, and one step for each leap day its year index earns. Every answer is exact for every int64 year. A year that
// opens past int64 (on a year of 2^53 - 1 steps, year 1025 and -1025 on) has no first step: YearStartStep answers the
// int64 minimum, -9223372036854775808 (a year that opens exactly there answers it too).
OW_API bool IntercalaryInYear(const OWCalendarConfig& cal, const OWCalendarIntercalary& ic, int64_t year);
OW_API int64_t YearStartStep(const OWCalendarConfig& cal, int64_t year);
OW_API int64_t YearLength(const OWCalendarConfig& cal, int64_t year);
OW_API int64_t AbsoluteYear(const OWCalendarConfig& cal, int64_t step);

// The era holding a step (step 4): its index, or -1. The latest start wins, then an up era over a down one, then the
// later in the list; an open up era ends at the next up era's start.
OW_API int EraForStep(const OWCalendarConfig& cal, int64_t step);
// The year a step reads in an era (or the absolute year for era -1 or a restart false). An era's year past int64 (a
// step near either end of the range, in an era that starts far from it) has none: the int64 minimum.
OW_API int64_t DisplayYear(const OWCalendarConfig& cal, int64_t step, int era);

// The weekday's name, or absent: no week, fewer names than its length, a nested week outside the months, a day
// outside the week, a date past the exact range.
OW_API std::optional<std::string> WeekdayForStep(const OWCalendarConfig& cal, int64_t step);

// A date past the exact range (the profile, serial 149): its step, its year index plus each leap rule's offset, or the
// year it shows in its era lies outside -(2^53 - 1) to 2^53 - 1. Such a date reads as the plain step; the calendar stays
// a calendar and its other dates are worded.
OW_API bool IsPastExactRange(const OWCalendarConfig& cal, int64_t step);

OW_API OWCalendarBreakdown Breakdown(const OWCalendarConfig& cal, int64_t step);

// The step in words (step 5, with the default templates). With no calendar, or past the exact range, the bare step.
OW_API std::string FormatStep(const OWCalendarConfig& cal, int64_t step);
OW_API std::string FormatStep(const std::optional<OWCalendarConfig>& cal, int64_t step);

// A template filled: {day} {month} {weekday} {year} {era} {step} {intercalary}; a known token with no value prints
// empty and one , ; U+00B7 or white space on each side of it closes up (a dash never does); an unknown token prints
// as written. White space is JavaScript's \s.
OW_API std::string RenderTemplate(std::string_view tmpl, const OWCalendarTokens& values);

// The name an era prints as ({era}): its abbrev, else its name.
OW_API std::string EraLabel(const OWCalendarEra& era);

// -- reading a typed date (the TypeScript SDK's parseDate, absYearForEraYear and validateCalendarConfig) ------------

// The year index of `year` as era `era` (its index in OWCalendarConfig::eras) counts it, the inverse of DisplayYear: a
// restart false era's year is the year index; an up era counts from the year its start falls in, from its year_base;
// a down era counts back from the year holding the step before its pivot. Era -1 (or an index past the list): the
// year itself. A year index past int64 (an era's year near either end of the range) has none: the int64 minimum.
OW_API int64_t AbsYearForEraYear(const OWCalendarConfig& cal, int era, int64_t year);

// A written date read to a step. A bare whole number ("-454") is always the raw step. Otherwise the words are the
// calendar's, matched without regard to case (JavaScript's toLowerCase), commas and points read as spaces, the word
// "year" dropped: an era (its name or a string abbrev, the longest first), then an intercalary day (the longest
// first), else a month (in the calendar's order), then a weekday name (only on a calendar that prints one); what is
// left must be whole numbers: a day and a year beside a month (the one that fits the month is the day, day first on a
// tie), a year beside an intercalary day, else a year. A date with no year reads in the year of `now`, and with no now
// is an error, never a guess. A year with no era named reads in the era holding `now`, else the latest-started era
// not closed, else the latest-started; a date that falls outside that era reads as a year index, unless an era was
// named and the year index lands in another era ("not a date in ..."). A weekday beside a whole date must be that
// date's own. A partial date is the first step of its period. FormatStep(ParseDate(FormatStep(n))) is FormatStep(n);
// the step itself is not promised back under a lossy format.
//
// Where this differs from the TypeScript SDK: a number past a 64-bit integer is "unrecognized" (the SDK reads it as a
// rounded double), and one between 2^53 and 2^63 is exact; a date whose step lies past int64 is "unrecognized" too,
// the whole input quoted (the SDK answers a rounded step); a final capital sigma lowers to σ, not ς. An abbrev that is
// not a string is no word to match, as in the SDK since 4.256.2.
OW_API OWCalendarParse ParseDate(const OWCalendarConfig& cal, std::string_view input,
                                 std::optional<int64_t> now = std::nullopt);
// With no calendar only a bare step reads.
OW_API OWCalendarParse ParseDate(const std::optional<OWCalendarConfig>& cal, std::string_view input,
                                 std::optional<int64_t> now = std::nullopt);

// What a calendar builder says is wrong with a raw `atlas_calendar` object: every message, in the TypeScript SDK's
// order and words (validateCalendarConfig), empty when nothing is. Loud where ReadConfig is quiet: a value the reader
// takes may still have problems here (eras that overlap, a week with too few day names, version-2 keys on version 1),
// and the messages are for a person. The value is read as JavaScript reads it: an absent key prints "undefined" and a
// null one "null", a value prints as String() does, a string's or a list's length is read as one, a string in place of
// a list is its characters, mixed values compare as JavaScript's < does, and the eras are ordered for the overlap check
// as V8's sort orders them. A JSON string is a string here, not a calendar: parse it first. A calendar as read is
// checked through its value: ValidateValue(cal.raw). Where the SDK throws (a null value, eras or intercalary an
// object, a number or true, a null entry), this answers: a null value or entry reads as one with no keys, and "eras
// must be a list" or "intercalary must be a list" stands where the loop over it would start.
OW_API std::vector<std::string> ValidateValue(const OWJsonValue& value);

// -- spans and an axis's labels (the TypeScript SDK's approxYearLength, formatDuration, monthStartSteps,
// resolveEraDomains, formatYearLabel and formatMidLabel) ---------------------------------------------------------------

// The base year length in steps, leap days left out: the months' days and every intercalary day that falls every year,
// or bundles.year.steps, or none when the calendar has no year above the step (and with no calendar). A zoom
// threshold: ticks closer than this read full dates.
OW_API std::optional<int64_t> ApproxYearLength(const OWCalendarConfig& cal);
OW_API std::optional<int64_t> ApproxYearLength(const std::optional<OWCalendarConfig>& cal);

// A span of `steps` in words, its sign dropped: "19 years" when the calendar has a year longer than one step and the
// span reaches it (the base year, leap days left out; one decimal under 10 years, whole from 10, half rounded up), else
// the step word ("12 days", to two decimals; a whole count as it is). The step word is step_name, else the grain,
// trimmed as JavaScript trims, and "step" when nothing is left (a step_name of "" reads "step", never the grain); a
// grain or step word that lowercases to "year" with no year structure makes each step a year. The plural adds "s" to
// anything but exactly 1. Numbers are written as JavaScript writes them. With no calendar, steps.
OW_API std::string FormatDuration(const OWCalendarConfig& cal, double steps);
OW_API std::string FormatDuration(const std::optional<OWCalendarConfig>& cal, double steps);

// The first step of each month of year index `year`, in order, past the intercalary days that fall before it that year.
// Found by arithmetic, never by listing the days. Empty with no months (or no calendar), and for a year any of whose
// months opens past int64 (the TypeScript SDK answers rounded numbers there).
OW_API std::vector<OWMonthStart> MonthStartSteps(const OWCalendarConfig& cal, int64_t year);
OW_API std::vector<OWMonthStart> MonthStartSteps(const std::optional<OWCalendarConfig>& cal, int64_t year);

// Each era's range, in order of start, equal starts in list order. An up era with no end runs to the start of the next
// up era (a down era never holds a step at or above its pivot, so it never ends one) or on with no end; a down era runs
// from its end, or from the beginning, to its pivot. EraForStep picks among the ranges that hold a step.
OW_API std::vector<OWEraDomain> EraDomains(const OWCalendarConfig& cal);

// The compact year label for an axis tick zoomed wide: the era's year and its abbrev, or its name when it has no
// abbrev ("454 AE"; an abbrev that is not a string is none); outside every era, or when that word is empty (an abbrev
// of ""), the year alone. With no calendar, or a date past the exact range, the bare step.
OW_API std::string FormatYearLabel(const OWCalendarConfig& cal, int64_t step);
OW_API std::string FormatYearLabel(const std::optional<OWCalendarConfig>& cal, int64_t step);

// The mid-rung label for dense axis ticks: day, month and the era's year with no era word ("11 Greening 454"), an
// intercalary day's name and year ("Hearthmoot 454"), and on a calendar with no months FormatYearLabel. With no
// calendar, or a date past the exact range, the bare step.
OW_API std::string FormatMidLabel(const OWCalendarConfig& cal, int64_t step);
OW_API std::string FormatMidLabel(const std::optional<OWCalendarConfig>& cal, int64_t step);

}  // namespace OWCalendar
}  // namespace OnlyWorlds
