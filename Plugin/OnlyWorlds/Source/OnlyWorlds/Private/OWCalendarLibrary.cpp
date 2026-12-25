#include "OWCalendarLibrary.h"

#include "OWCalendar.h"
#include "OWConvert.h"
#include "OWJson.h"
#include "OWWorld.h"
#include "OWWorldObject.h"

#include <cmath>
#include <vector>

using OWConvert::Str;

namespace
{
	// The world's calendars, as the core finds them: only the bodies carrying the field are handed over, since
	// WorldCalendars skips the others anyway.
	std::vector<OnlyWorlds::OWWorldCalendar> CalendarsOf(const UOWWorld* World)
	{
		const OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
		if (!Native) return {};
		std::vector<OnlyWorlds::OWJsonValue> Carrying;
		for (const OnlyWorlds::OWElement& E : Native->elements)
		{
			if (E.body.Has(OnlyWorlds::OWCalendar::Field)) Carrying.push_back(E.body);
		}
		return OnlyWorlds::OWCalendar::WorldCalendars(Carrying);
	}

	// The calendar a CalendarId names: the first with that id, or for "" the only one.
	std::optional<OnlyWorlds::OWCalendarConfig> Pick(const UOWWorld* World, const FString& CalendarId)
	{
		std::vector<OnlyWorlds::OWWorldCalendar> All = CalendarsOf(World);
		if (CalendarId.IsEmpty())
		{
			if (All.size() == 1) return std::move(All[0].calendar);
			return std::nullopt;
		}
		const std::string Id = OWConvert::Utf8(CalendarId);
		for (OnlyWorlds::OWWorldCalendar& C : All)
		{
			if (C.id == Id) return std::move(C.calendar);
		}
		return std::nullopt;
	}
}

TArray<FOWWorldCalendar> UOWCalendars::GetWorldCalendars(const UOWWorld* World)
{
	TArray<FOWWorldCalendar> Out;
	for (const OnlyWorlds::OWWorldCalendar& C : CalendarsOf(World))
	{
		FOWWorldCalendar& Row = Out.AddDefaulted_GetRef();
		Row.Id = Str(C.id);
		Row.Name = Str(C.name);
	}
	return Out;
}

FString UOWCalendars::FormatStep(const UOWWorld* World, const FString& CalendarId, int64 Step)
{
	return Str(OnlyWorlds::OWCalendar::FormatStep(Pick(World, CalendarId), static_cast<int64_t>(Step)));
}

bool UOWCalendars::BreakdownStep(const UOWWorld* World, const FString& CalendarId, int64 Step, FOWStepBreakdown& Breakdown)
{
	Breakdown = FOWStepBreakdown();
	Breakdown.Step = Step;
	const std::optional<OnlyWorlds::OWCalendarConfig> Cal = Pick(World, CalendarId);
	if (!Cal) return false;

	const OnlyWorlds::OWCalendarBreakdown B = OnlyWorlds::OWCalendar::Breakdown(*Cal, static_cast<int64_t>(Step));
	Breakdown.Step = B.step;
	// Absent past the exact range (the core's IsPastExactRange): 0 here, as the other parts a date does not have, and
	// the flag says which 0 it is.
	Breakdown.bPastExactRange = !B.year.has_value();
	Breakdown.AbsYear = B.abs_year.value_or(0);
	Breakdown.Year = B.year.value_or(0);
	Breakdown.EraIndex = B.era;
	if (B.era >= 0)
	{
		const OnlyWorlds::OWCalendarEra& Era = Cal->eras[static_cast<size_t>(B.era)];
		Breakdown.Era = Str(Era.name);
		Breakdown.EraLabel = Str(OnlyWorlds::OWCalendar::EraLabel(Era));
	}
	Breakdown.Month = B.month ? static_cast<int32>(*B.month) : 0;
	Breakdown.MonthName = B.month_name ? Str(*B.month_name) : FString();
	Breakdown.Day = B.day ? *B.day : 0;
	Breakdown.bIntercalary = B.intercalary.has_value();
	Breakdown.Intercalary = B.intercalary ? Str(*B.intercalary) : FString();
	Breakdown.Weekday = B.weekday ? Str(*B.weekday) : FString();
	return true;
}

bool UOWCalendars::GetSpeakingCalendar(const UOWWorld* World, FOWWorldCalendar& Calendar)
{
	Calendar = FOWWorldCalendar();
	const OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
	if (!Native) return false;
	// Only the bodies carrying the field: an element named by x_calendar that carries none speaks for no one, the
	// same answer as when it is not handed over at all.
	std::vector<OnlyWorlds::OWJsonValue> Carrying;
	for (const OnlyWorlds::OWElement& E : Native->elements)
	{
		if (E.body.Has(OnlyWorlds::OWCalendar::Field)) Carrying.push_back(E.body);
	}
	const std::optional<OnlyWorlds::OWWorldCalendar> Speaking = OnlyWorlds::OWCalendar::SpeakingCalendar(Native->info, Carrying);
	if (!Speaking) return false;
	Calendar.Id = Str(Speaking->id);
	Calendar.Name = Str(Speaking->name);
	return true;
}

bool UOWCalendars::GetWorldNow(const UOWWorld* World, int64& Now)
{
	const OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
	const std::optional<int64_t> Core = Native ? OnlyWorlds::OWCalendar::WorldNow(Native->info) : std::nullopt;
	Now = static_cast<int64>(Core.value_or(0));
	return Core.has_value();
}

bool UOWCalendars::ParseDate(const UOWWorld* World, const FString& CalendarId, const FString& Text, bool bHasNow, int64 Now,
	int64& Step, FString& Error)
{
	Step = 0;
	Error.Reset();
	const std::string Input = OWConvert::Utf8(Text);
	const std::optional<int64_t> At = bHasNow ? std::optional<int64_t>(static_cast<int64_t>(Now)) : std::nullopt;
	const OnlyWorlds::OWCalendarParse Parsed = OnlyWorlds::OWCalendar::ParseDate(Pick(World, CalendarId), std::string_view(Input), At);
	if (Parsed.IsError())
	{
		Error = Str(Parsed.error);
		return false;
	}
	Step = *Parsed.step;
	return true;
}

bool UOWCalendars::AbsYearForEraYear(const UOWWorld* World, const FString& CalendarId, int32 EraIndex, int64 Year, int64& AbsYear)
{
	AbsYear = Year;
	const std::optional<OnlyWorlds::OWCalendarConfig> Cal = Pick(World, CalendarId);
	if (!Cal) return false;
	AbsYear = OnlyWorlds::OWCalendar::AbsYearForEraYear(*Cal, EraIndex, static_cast<int64_t>(Year));
	return true;
}

bool UOWCalendars::ValidateCalendar(const FString& CalendarJson, TArray<FString>& Problems, FString& Reason)
{
	Problems.Reset();
	Reason.Reset();
	const std::string Bytes = OWConvert::Utf8(CalendarJson);
	const OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Bytes));
	if (!Parsed.ok)
	{
		Reason = Str("calendar: CalendarJson is not JSON text: " + Parsed.error);
		return false;
	}
	for (const std::string& Problem : OnlyWorlds::OWCalendar::ValidateValue(Parsed.value)) Problems.Add(Str(Problem));
	return true;
}

bool UOWCalendars::ApproxYearLength(const UOWWorld* World, const FString& CalendarId, int64& Steps)
{
	const std::optional<int64_t> Length = OnlyWorlds::OWCalendar::ApproxYearLength(Pick(World, CalendarId));
	Steps = Length.value_or(0);
	return Length.has_value();
}

namespace
{
	// A calendar with a year above the step, and a year whose first step lies within -(2^53 - 1) to 2^53 - 1 (the
	// profile's exact range; the line itself is inside), its first step in Start. The core's sum is a year's base
	// length times the year plus at most one leap day a year for each yearly entry, so a year whose sum could pass
	// int64 is refused before the core is asked.
	bool YearReadable(const std::optional<OnlyWorlds::OWCalendarConfig>& Cal, int64 Year, int64_t& Start)
	{
		Start = 0;
		const std::optional<int64_t> Base = Cal ? OnlyWorlds::OWCalendar::ApproxYearLength(*Cal) : std::nullopt;
		if (!Base || *Base <= 0) return false;
		const double Reach = std::fabs(static_cast<double>(Year))
			* (static_cast<double>(*Base) + static_cast<double>(Cal->intercalary.size()) + 1.0);
		if (Reach > 9.0e18) return false;
		constexpr int64_t MaxSafe = 9007199254740991;  // 2^53 - 1
		const int64_t First = OnlyWorlds::OWCalendar::YearStartStep(*Cal, static_cast<int64_t>(Year));
		if (First < -MaxSafe || First > MaxSafe) return false;
		Start = First;
		return true;
	}
}

namespace
{
	std::vector<OnlyWorlds::OWJsonValue> CarryingOf(const UOWWorld* World)
	{
		std::vector<OnlyWorlds::OWJsonValue> Carrying;
		const OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
		if (!Native) return Carrying;
		for (const OnlyWorlds::OWElement& E : Native->elements)
		{
			if (E.body.Has(OnlyWorlds::OWCalendar::Field)) Carrying.push_back(E.body);
		}
		return Carrying;
	}

	bool CalendarRow(const std::optional<OnlyWorlds::OWWorldCalendar>& Got, FOWWorldCalendar& Calendar)
	{
		Calendar = FOWWorldCalendar();
		if (!Got) return false;
		Calendar.Id = Str(Got->id);
		Calendar.Name = Str(Got->name);
		return true;
	}
}

bool UOWCalendars::ResolveCalendar(const UOWWorld* World, const FString& ActiveId, FOWWorldCalendar& Calendar)
{
	const std::optional<std::string> Id = ActiveId.IsEmpty() ? std::nullopt : std::optional<std::string>(OWConvert::Utf8(ActiveId));
	return CalendarRow(OnlyWorlds::OWCalendar::ResolveCalendar(CarryingOf(World), Id), Calendar);
}

bool UOWCalendars::ResolveCalendarNeverChosen(const UOWWorld* World, bool bFallbackToOnly, FOWWorldCalendar& Calendar)
{
	return CalendarRow(OnlyWorlds::OWCalendar::ResolveCalendarNeverChosen(CarryingOf(World), bFallbackToOnly), Calendar);
}

bool UOWCalendars::YearStartStep(const UOWWorld* World, const FString& CalendarId, int64 Year, int64& Step)
{
	Step = 0;
	const std::optional<OnlyWorlds::OWCalendarConfig> Cal = Pick(World, CalendarId);
	int64_t Start = 0;
	if (!YearReadable(Cal, Year, Start)) return false;
	Step = Start;
	return true;
}

bool UOWCalendars::YearLength(const UOWWorld* World, const FString& CalendarId, int64 Year, int64& Steps)
{
	Steps = 0;
	const std::optional<OnlyWorlds::OWCalendarConfig> Cal = Pick(World, CalendarId);
	int64_t Start = 0;
	if (!YearReadable(Cal, Year, Start)) return false;
	Steps = OnlyWorlds::OWCalendar::YearLength(*Cal, static_cast<int64_t>(Year));
	return true;
}

FString UOWCalendars::FormatDuration(const UOWWorld* World, const FString& CalendarId, double Steps)
{
	return Str(OnlyWorlds::OWCalendar::FormatDuration(Pick(World, CalendarId), Steps));
}

TArray<FOWMonthStart> UOWCalendars::MonthStartSteps(const UOWWorld* World, const FString& CalendarId, int64 Year)
{
	TArray<FOWMonthStart> Out;
	for (const OnlyWorlds::OWMonthStart& M : OnlyWorlds::OWCalendar::MonthStartSteps(Pick(World, CalendarId), static_cast<int64_t>(Year)))
	{
		FOWMonthStart& Row = Out.AddDefaulted_GetRef();
		Row.Month = static_cast<int32>(M.month);
		Row.Name = Str(M.name);
		Row.Step = M.step;
	}
	return Out;
}

TArray<FOWEraDomain> UOWCalendars::EraDomains(const UOWWorld* World, const FString& CalendarId)
{
	TArray<FOWEraDomain> Out;
	const std::optional<OnlyWorlds::OWCalendarConfig> Cal = Pick(World, CalendarId);
	if (!Cal) return Out;
	for (const OnlyWorlds::OWEraDomain& D : OnlyWorlds::OWCalendar::EraDomains(*Cal))
	{
		FOWEraDomain& Row = Out.AddDefaulted_GetRef();
		Row.EraIndex = D.era;
		if (D.era >= 0 && static_cast<size_t>(D.era) < Cal->eras.size()) Row.Era = Str(Cal->eras[static_cast<size_t>(D.era)].name);
		Row.bHasLo = D.lo.has_value();
		Row.Lo = D.lo.value_or(0);
		Row.bHasHi = D.hi.has_value();
		Row.Hi = D.hi.value_or(0);
	}
	return Out;
}

FString UOWCalendars::FormatYearLabel(const UOWWorld* World, const FString& CalendarId, int64 Step)
{
	return Str(OnlyWorlds::OWCalendar::FormatYearLabel(Pick(World, CalendarId), static_cast<int64_t>(Step)));
}

FString UOWCalendars::FormatMidLabel(const UOWWorld* World, const FString& CalendarId, int64 Step)
{
	return Str(OnlyWorlds::OWCalendar::FormatMidLabel(Pick(World, CalendarId), static_cast<int64_t>(Step)));
}
