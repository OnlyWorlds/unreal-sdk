#pragma once
// The calendar profile (schema-dist profiles/calendar.md), for Blueprints and C++: the calendars a world holds, and a
// step read aloud in one of them ("3 Frost, 12 AG"). The core (OWCalendar.h) does the work; this is its door. A
// calendar changes no date: every date field stays an integer step, and a step with no calendar to read it, or one
// whose value the profile refuses, prints as the bare step, never an error.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWCalendarLibrary.generated.h"

class UOWWorld;

/** One calendar a world holds: the element carrying its atlas_calendar field. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWWorldCalendar
{
	GENERATED_BODY()

	/** The element's id: the CalendarId to read steps in. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString Id;

	/** The element's name, or "(unnamed calendar)". */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString Name;
};

/**
 * A step taken apart. A part the calendar does not have is 0 or "". A date past the exact range (its step, year index
 * plus a leap rule's offset, or shown year outside -(2^53 - 1) to 2^53 - 1) holds only its step: every other part is
 * 0, "" or -1, and FormatStep prints the plain step.
 */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWStepBreakdown
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int64 Step = 0;

	/**
	 * True for a date past the exact range: the step alone is the date, and AbsYear and Year are 0 because the date has
	 * no year, not because its year is 0 (a calendar whose era counts from year_base 0 has a real year 0).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	bool bPastExactRange = false;

	/** The year index from step 0 (step 0 opens year 0; negative steps count back). */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int64 AbsYear = 0;

	/** The year as the date prints it: the era's year, or AbsYear outside every era. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int64 Year = 0;

	/** The era's position in the calendar's list, or -1 outside every era. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int32 EraIndex = -1;

	/** The era's name ("" outside every era). */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString Era;

	/** What the date prints for the era: its abbrev, else its name. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString EraLabel;

	/** The month, from 1; 0 on a day outside the months, or with no months. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int32 Month = 0;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString MonthName;

	/** The day within the month, from 1; 0 when Month is 0. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int64 Day = 0;

	/** True on a day that belongs to no month (a festival, a leap day); Intercalary is its name. In Python, is_intercalary. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar", meta = (ScriptName = "IsIntercalary"))
	bool bIntercalary = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString Intercalary;

	/** The weekday's name; "" with no week, or fewer names than the week's length. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString Weekday;
};

/** The first step of one month in a year (MonthStartSteps). */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWMonthStart
{
	GENERATED_BODY()

	/** The month, from 1. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int32 Month = 0;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int64 Step = 0;
};

/** One era's range on the number line (EraDomains): Lo inclusive, Hi exclusive, each only when its bHas is true (an open side has none). */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWEraDomain
{
	GENERATED_BODY()

	/** The era's position in the calendar's list. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int32 EraIndex = -1;

	/** The era's name. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	FString Era;

	/** False: the range is open below (it runs from the beginning). */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	bool bHasLo = false;

	/** The range's first step. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int64 Lo = 0;

	/** False: the range is open above (it runs on with no end). */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	bool bHasHi = false;

	/** The first step past the range. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Calendar")
	int64 Hi = 0;
};

/**
 * A world's calendars. A calendar is found by its field, never by type or supertype, and a value the profile refuses
 * is no calendar. CalendarId "" reads the world's only calendar when it holds exactly one (as Atlas does), else none.
 */
UCLASS()
class ONLYWORLDS_API UOWCalendars : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Every calendar the world holds, in the order its elements were read. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static TArray<FOWWorldCalendar> GetWorldCalendars(const UOWWorld* World);

	/** A step in words, by the calendar's own template ("Year 1 BT"); the bare step when there is no such calendar. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static FString FormatStep(const UOWWorld* World, const FString& CalendarId, int64 Step);

	/** A step taken apart. False when there is no such calendar (Breakdown then holds only the step). */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool BreakdownStep(const UOWWorld* World, const FString& CalendarId, int64 Step, FOWStepBreakdown& Breakdown);

	/**
	 * The calendar the world itself names (its world.json's x_calendar, matched as written): when that names no
	 * element whose calendar reads, none; when it names nothing, the world's only calendar, or none when it holds
	 * several. A world held from the API (GetHeldWorld) keeps no world settings, so its x_calendar is never read there.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool GetSpeakingCalendar(const UOWWorld* World, FOWWorldCalendar& Calendar);

	/**
	 * When it is in the world (its world.json's time_current, else time_range_current). False, with Now 0, where the
	 * world does not say: a 0 there is what a world holds that nobody ever set, so it says nothing, and so does a value
	 * that is no whole number. A world held from the API (GetHeldWorld) keeps no world settings, so it never says.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool GetWorldNow(const UOWWorld* World, int64& Now);

	/**
	 * A written date read to a step ("3 Frost 12 AG", "Hearthmoot 454", "-454"). A bare whole number is always the raw
	 * step; otherwise the calendar's own words, matched without regard to case. A date with no year reads in the year
	 * of Now (with bHasNow), else it is an error, never a guess. A partial date is the first step of its period. False
	 * with Error in the TypeScript SDK's words; with no such calendar only a bare step reads.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool ParseDate(const UOWWorld* World, const FString& CalendarId, const FString& Text, bool bHasNow, int64 Now, int64& Step, FString& Error);

	/** The year index of Year as era EraIndex counts it, the inverse of the breakdown's Year (-1, or an index past the list: the year itself). False when there is no such calendar (AbsYear is then Year). */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool AbsYearForEraYear(const UOWWorld* World, const FString& CalendarId, int32 EraIndex, int64 Year, int64& AbsYear);

	/**
	 * What a calendar builder says is wrong with a raw atlas_calendar object, given as JSON text: every message, in the
	 * TypeScript SDK's order and words, Problems empty when nothing is. Loud where the reader is quiet: a calendar the
	 * world reads may still have problems here (eras that overlap, a week short of day names). False with Reason only
	 * when CalendarJson is not JSON text.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool ValidateCalendar(const FString& CalendarJson, TArray<FString>& Problems, FString& Reason);

	/** The base year length in steps, leap days left out. False when the calendar has no year above the step, or there is no such calendar. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool ApproxYearLength(const UOWWorld* World, const FString& CalendarId, int64& Steps);

	/**
	 * The step that opens year index Year (step 0 opens year 0): the years before it, each its months, its yearly days
	 * outside the months and the leap days its index earns. False, Step 0, when the calendar has no year above the
	 * step, there is no such calendar, or the year lies past the exact range (its first step beyond -(2^53 - 1) to 2^53 - 1; the line is inside). The
	 * core's OWCalendar::YearStartStep.
	 */
	/**
	 * The calendar a person chose among the world's elements, by its element's id (ActiveId): the first calendar of
	 * that id; false, no calendar (bare numbers), for "" (an explicit "no calendar"), an id no element with a calendar
	 * has, or an element whose calendar does not read. The core's OWCalendar::ResolveCalendar; the TypeScript SDK's
	 * resolveCalendar with an id.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool ResolveCalendar(const UOWWorld* World, const FString& ActiveId, FOWWorldCalendar& Calendar);

	/** The calendar when the person never chose one: with bFallbackToOnly and exactly one calendar in the world, that one; with several nothing is guessed; without the flag, none (false). GetSpeakingCalendar is what the world itself names; a tool keeps its person's own pick over it. The core's OWCalendar::ResolveCalendarNeverChosen. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool ResolveCalendarNeverChosen(const UOWWorld* World, bool bFallbackToOnly, FOWWorldCalendar& Calendar);

	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool YearStartStep(const UOWWorld* World, const FString& CalendarId, int64 Year, int64& Step);

	/** The exact length of year index Year in steps, its leap days included (ApproxYearLength leaves them out). False, Steps 0, as YearStartStep is false. The core's OWCalendar::YearLength. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static bool YearLength(const UOWWorld* World, const FString& CalendarId, int64 Year, int64& Steps);

	/** A span of Steps in words, its sign dropped: "19 years", "12 days", "3.5 years"; with no such calendar, "N steps". */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static FString FormatDuration(const UOWWorld* World, const FString& CalendarId, double Steps);

	/** The first step of each month of year index Year, in order. Empty with no months, or no such calendar. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static TArray<FOWMonthStart> MonthStartSteps(const UOWWorld* World, const FString& CalendarId, int64 Year);

	/** Each era's range, in order of start (equal starts in list order). Empty with no eras, or no such calendar. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static TArray<FOWEraDomain> EraDomains(const UOWWorld* World, const FString& CalendarId);

	/** The compact year label for an axis tick zoomed wide ("454 AE"); the bare step with no such calendar. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static FString FormatYearLabel(const UOWWorld* World, const FString& CalendarId, int64 Step);

	/** The mid-rung label for dense axis ticks ("11 Greening 454", "Hearthmoot 454"); the bare step with no such calendar. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Calendar")
	static FString FormatMidLabel(const UOWWorld* World, const FString& CalendarId, int64 Step);
};
