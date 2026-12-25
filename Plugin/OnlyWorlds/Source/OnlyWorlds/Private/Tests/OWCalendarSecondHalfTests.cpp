// The calendar's second half on Blueprints (UOWCalendars: ParseDate, AbsYearForEraYear, ValidateCalendar,
// ApproxYearLength, FormatDuration, MonthStartSteps, EraDomains, FormatYearLabel, FormatMidLabel, GetSpeakingCalendar, GetWorldNow),
// each called as a graph calls it (OWBlueprintCall.h) and held to the core's own answer on the same input. The inputs
// are every one the core's parity vectors hold (tests/data/calendar_parity.json, npm's, beside the plugin): each of its
// 64 calendars placed on one element of a world made in memory (no world folder needed), then every step, year, span,
// era year and written date the vectors put to it; every validate row's value; every element set, with and without a
// world.json x_calendar. The vectors' own answers are not read here: the core's suite holds the core to them.
//
// Every helper is in the namespace OWCalendarSecondHalfTest (OWC below), never at file scope (C4459).

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

#include "OWBlueprintCall.h"
#include "OWCalendar.h"
#include "OWCalendarLibrary.h"
#include "OWConvert.h"
#include "OWFiles.h"
#include "OWJson.h"
#include "OWTestPaths.h"
#include "OWWorld.h"
#include "OWWorldObject.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWCalendarSecondHalfTest
{
	using OnlyWorlds::OWJsonValue;
	using OWConvert::Str;
	using OWConvert::Utf8;
	namespace Cal = OnlyWorlds::OWCalendar;

	constexpr EAutomationTestFlags CalendarTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	const char* const CalendarId = "cal-1";

	FString Text(const OWJsonValue& Value) { return Str(OnlyWorlds::OWJson::Stringify(Value, /*keep_number_text=*/true)); }

	std::optional<OWJsonValue> ReadJson(FAutomationTestBase& Test, const TCHAR* RelativeToPlugin)
	{
		FString Path = FPaths::Combine(OWTestPaths::PluginDir(), RelativeToPlugin);
		FPaths::CollapseRelativeDirectories(Path);
		OnlyWorlds::OWBytes Bytes;
		if (!OnlyWorlds::OWFiles::Read(OWConvert::Path(Path), Bytes))
		{
			Test.AddError(TEXT("no file at ") + Path);
			return std::nullopt;
		}
		OnlyWorlds::OWJsonParseResult Doc = OnlyWorlds::OWJson::Parse(Bytes);
		if (!Doc.ok)
		{
			Test.AddError(TEXT("not JSON: ") + Path);
			return std::nullopt;
		}
		return std::move(Doc.value);
	}

	// The calendar a vectors record names: its own value, or the fixture case its "case" names.
	const OWJsonValue* ValueOf(const OWJsonValue& Record, const std::map<std::string, OWJsonValue>& FixtureValues)
	{
		if (const OWJsonValue* V = Record.Find("value")) return V;
		const OWJsonValue* Case = Record.Find("case");
		if (!Case || !Case->IsString()) return nullptr;
		auto It = FixtureValues.find(Case->Text());
		return It == FixtureValues.end() ? nullptr : &It->second;
	}

	// A world made in memory: world.json's id (and x_calendar when given), and the elements given, each a construct.
	UOWWorld* WorldOf(const std::vector<OWJsonValue>& Elements, const std::optional<OWJsonValue>& XCalendar = std::nullopt)
	{
		auto Native = std::make_unique<OnlyWorlds::OWWorld>();
		Native->info = OWJsonValue::Object();
		Native->info.Set("id", OWJsonValue::String("019a3b10-0000-7000-8000-00000000c000"));
		if (XCalendar) Native->info.Set(Cal::WorldKey, *XCalendar);
		for (const OWJsonValue& E : Elements) Native->Add("construct", E);
		UOWWorld* World = NewObject<UOWWorld>(GetTransientPackage());
		World->SetNative(std::move(Native));
		return World;
	}

	UOWWorld* CalendarWorld(const OWJsonValue& Value)
	{
		OWJsonValue E = OWJsonValue::Object();
		E.Set("id", OWJsonValue::String(CalendarId));
		E.Set("name", OWJsonValue::String("The Reckoning"));
		E.Set(Cal::Field, Value);
		return WorldOf({ E });
	}

	int64 IntOf(const OWJsonValue& V) { return static_cast<int64>(std::stoll(V.Text())); }

	using OWBlueprintTest::FCall;
	FCall Pure(FAutomationTestBase& Test, const TCHAR* Name) { return FCall(Test, UOWCalendars::StaticClass(), Name); }

	FString Label(FAutomationTestBase& Test, const TCHAR* Name, const UOWWorld* World, int64 Step)
	{
		FCall C = Pure(Test, Name);
		C.SetWorld(World);
		C.SetString(TEXT("CalendarId"), Str(CalendarId));
		C.SetInt64(TEXT("Step"), Step);
		C.Invoke();
		return C.Out<FStrProperty>(TEXT("ReturnValue"));
	}
}

namespace OWC = OWCalendarSecondHalfTest;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWCalendarSecondHalfTest, "OnlyWorlds.Calendar.SecondHalf", OWC::CalendarTestFlags)
bool FOWCalendarSecondHalfTest::RunTest(const FString& Parameters)
{
	const std::optional<OWC::OWJsonValue> Vectors = OWC::ReadJson(*this, TEXT("../../tests/data/calendar_parity.json"));
	const std::optional<OWC::OWJsonValue> Fixture = OWC::ReadJson(*this, TEXT("../../codegen/schema-dist/profiles/calendar.fixture.json"));
	if (!Vectors || !Fixture) return false;
	std::map<std::string, OWC::OWJsonValue> FixtureValues;
	if (const OWC::OWJsonValue* Cases = Fixture->Find("cases"))
	{
		for (const OWC::OWJsonValue& C : Cases->Items())
		{
			const OWC::OWJsonValue* N = C.Find("name");
			const OWC::OWJsonValue* V = C.Find("value");
			if (N && V) FixtureValues[N->Text()] = *V;
		}
	}
	const OWC::OWJsonValue* Calendars = Vectors->Find("calendars");
	if (!TestTrue(TEXT("the vectors hold calendars"), Calendars && Calendars->IsArray())) return false;

	int32 NCalendars = 0, NLabels = 0, NMonths = 0, NDurations = 0, NEraYears = 0, NParses = 0, NDomains = 0;
	for (const OWC::OWJsonValue& Record : Calendars->Items())
	{
		const OWC::OWJsonValue* Value = OWC::ValueOf(Record, FixtureValues);
		const OWC::OWJsonValue* NameV = Record.Find("case") ? Record.Find("case") : Record.Find("name");
		const FString CalName = NameV ? OWC::Str(NameV->Text()) : FString(TEXT("?"));
		if (!TestNotNull(CalName + TEXT(": its calendar value"), Value)) continue;
		++NCalendars;
		TStrongObjectPtr<UOWWorld> World(OWC::CalendarWorld(*Value));
		const std::optional<OnlyWorlds::OWCalendarConfig> Core = OWC::Cal::ReadValue(*Value);

		// ApproxYearLength and EraDomains, once per calendar.
		{
			OWC::FCall C = OWC::Pure(*this, TEXT("ApproxYearLength"));
			C.SetWorld(World.Get());
			C.SetString(TEXT("CalendarId"), OWC::Str(OWC::CalendarId));
			C.Invoke();
			const std::optional<int64_t> Want = OWC::Cal::ApproxYearLength(Core);
			TestEqual(CalName + TEXT(": ApproxYearLength found as the core's"), C.ReturnBool(), Want.has_value());
			TestEqual(CalName + TEXT(": ApproxYearLength"), C.Out<FInt64Property>(TEXT("Steps")), static_cast<int64>(Want.value_or(0)));
		}
		{
			OWC::FCall C = OWC::Pure(*this, TEXT("EraDomains"));
			C.SetWorld(World.Get());
			C.SetString(TEXT("CalendarId"), OWC::Str(OWC::CalendarId));
			C.Invoke();
			const TArray<FOWEraDomain> Got = C.OutAs<TArray<FOWEraDomain>>(TEXT("ReturnValue"), TEXT("TArray<FOWEraDomain>"));
			const std::vector<OnlyWorlds::OWEraDomain> Want = Core ? OWC::Cal::EraDomains(*Core) : std::vector<OnlyWorlds::OWEraDomain>();
			if (TestEqual(CalName + TEXT(": EraDomains, as many as the core's"), Got.Num(), static_cast<int32>(Want.size())))
			{
				for (int32 I = 0; I < Got.Num(); ++I)
				{
					++NDomains;
					const OnlyWorlds::OWEraDomain& W = Want[static_cast<size_t>(I)];
					const FString At = CalName + FString::Printf(TEXT(": era domain %d"), I);
					TestEqual(At + TEXT(" EraIndex"), Got[I].EraIndex, W.era);
					TestEqual(At + TEXT(" Era"), Got[I].Era, OWC::Str(Core->eras[static_cast<size_t>(W.era)].name));
					TestEqual(At + TEXT(" bHasLo"), Got[I].bHasLo, W.lo.has_value());
					TestEqual(At + TEXT(" Lo"), Got[I].Lo, static_cast<int64>(W.lo.value_or(0)));
					TestEqual(At + TEXT(" bHasHi"), Got[I].bHasHi, W.hi.has_value());
					TestEqual(At + TEXT(" Hi"), Got[I].Hi, static_cast<int64>(W.hi.value_or(0)));
				}
			}
		}

		if (const OWC::OWJsonValue* Rows = Record.Find("labels"))
		{
			for (const OWC::OWJsonValue& Row : Rows->Items())
			{
				++NLabels;
				const int64 Step = OWC::IntOf(Row.Items()[0]);
				const FString At = CalName + FString::Printf(TEXT(" step %lld"), Step);
				TestEqual(At + TEXT(": FormatYearLabel"), OWC::Label(*this, TEXT("FormatYearLabel"), World.Get(), Step), OWC::Str(OWC::Cal::FormatYearLabel(Core, Step)));
				TestEqual(At + TEXT(": FormatMidLabel"), OWC::Label(*this, TEXT("FormatMidLabel"), World.Get(), Step), OWC::Str(OWC::Cal::FormatMidLabel(Core, Step)));
			}
		}

		if (const OWC::OWJsonValue* Rows = Record.Find("month_starts"))
		{
			for (const OWC::OWJsonValue& Row : Rows->Items())
			{
				++NMonths;
				const int64 Year = OWC::IntOf(Row.Items()[0]);
				const FString At = CalName + FString::Printf(TEXT(" year %lld: MonthStartSteps"), Year);
				OWC::FCall C = OWC::Pure(*this, TEXT("MonthStartSteps"));
				C.SetWorld(World.Get());
				C.SetString(TEXT("CalendarId"), OWC::Str(OWC::CalendarId));
				C.SetInt64(TEXT("Year"), Year);
				C.Invoke();
				const TArray<FOWMonthStart> Got = C.OutAs<TArray<FOWMonthStart>>(TEXT("ReturnValue"), TEXT("TArray<FOWMonthStart>"));
				const std::vector<OnlyWorlds::OWMonthStart> Want = OWC::Cal::MonthStartSteps(Core, Year);
				if (!TestEqual(At + TEXT(", as many as the core's"), Got.Num(), static_cast<int32>(Want.size()))) continue;
				for (int32 I = 0; I < Got.Num(); ++I)
				{
					const OnlyWorlds::OWMonthStart& W = Want[static_cast<size_t>(I)];
					TestEqual(At + TEXT(" Month"), Got[I].Month, static_cast<int32>(W.month));
					TestEqual(At + TEXT(" Name"), Got[I].Name, OWC::Str(W.name));
					TestEqual(At + TEXT(" Step"), Got[I].Step, static_cast<int64>(W.step));
				}
			}
		}

		if (const OWC::OWJsonValue* Rows = Record.Find("durations"))
		{
			for (const OWC::OWJsonValue& Row : Rows->Items())
			{
				++NDurations;
				const double Steps = Row.Items()[0].AsDouble();
				OWC::FCall C = OWC::Pure(*this, TEXT("FormatDuration"));
				C.SetWorld(World.Get());
				C.SetString(TEXT("CalendarId"), OWC::Str(OWC::CalendarId));
				C.SetAs<double>(TEXT("Steps"), TEXT("double"), Steps);
				C.Invoke();
				TestEqual(CalName + TEXT(" span ") + OWC::Str(Row.Items()[0].Text()) + TEXT(": FormatDuration"), C.Out<FStrProperty>(TEXT("ReturnValue")),
					OWC::Str(OWC::Cal::FormatDuration(Core, Steps)));
			}
		}

		if (const OWC::OWJsonValue* Rows = Record.Find("era_years"))
		{
			for (const OWC::OWJsonValue& Row : Rows->Items())
			{
				++NEraYears;
				const int32 Era = static_cast<int32>(OWC::IntOf(Row.Items()[0]));
				const int64 Year = OWC::IntOf(Row.Items()[1]);
				OWC::FCall C = OWC::Pure(*this, TEXT("AbsYearForEraYear"));
				C.SetWorld(World.Get());
				C.SetString(TEXT("CalendarId"), OWC::Str(OWC::CalendarId));
				C.SetAs<int32>(TEXT("EraIndex"), TEXT("int32"), Era);
				C.SetInt64(TEXT("Year"), Year);
				C.Invoke();
				const FString At = CalName + FString::Printf(TEXT(" era %d year %lld: AbsYearForEraYear"), Era, Year);
				TestEqual(At + TEXT(" found as the core's"), C.ReturnBool(), Core.has_value());
				TestEqual(At, C.Out<FInt64Property>(TEXT("AbsYear")), Core ? static_cast<int64>(OWC::Cal::AbsYearForEraYear(*Core, Era, Year)) : Year);
			}
		}

		if (const OWC::OWJsonValue* Rows = Record.Find("parse"))
		{
			for (const OWC::OWJsonValue& Row : Rows->Items())
			{
				++NParses;
				const std::string Input = Row.Items()[0].Text();
				const OWC::OWJsonValue& NowV = Row.Items()[1];
				const bool bHasNow = NowV.IsNumber();
				const int64 Now = bHasNow ? OWC::IntOf(NowV) : 0;
				OWC::FCall C = OWC::Pure(*this, TEXT("ParseDate"));
				C.SetWorld(World.Get());
				C.SetString(TEXT("CalendarId"), OWC::Str(OWC::CalendarId));
				C.SetString(TEXT("Text"), OWC::Str(Input));
				C.SetBool(TEXT("bHasNow"), bHasNow);
				C.SetInt64(TEXT("Now"), Now);
				C.Invoke();
				const OnlyWorlds::OWCalendarParse Want = OWC::Cal::ParseDate(Core, Input, bHasNow ? std::optional<int64_t>(Now) : std::nullopt);
				const FString At = CalName + TEXT(" \"") + OWC::Str(Input) + (bHasNow ? FString::Printf(TEXT("\" now %lld"), Now) : FString(TEXT("\""))) + TEXT(": ParseDate");
				TestEqual(At + TEXT(" read as the core reads it"), C.ReturnBool(), !Want.IsError());
				TestEqual(At + TEXT(" Step"), C.Out<FInt64Property>(TEXT("Step")), static_cast<int64>(Want.step.value_or(0)));
				TestEqual(At + TEXT(" Error"), C.Out<FStrProperty>(TEXT("Error")), OWC::Str(Want.error));
			}
		}
	}

	// ValidateCalendar over every validate row's value, as JSON text; and text that is not JSON.
	int32 NValidate = 0;
	if (const OWC::OWJsonValue* Rows = Vectors->Find("validate"))
	{
		for (const OWC::OWJsonValue& Row : Rows->Items())
		{
			const OWC::OWJsonValue* Value = OWC::ValueOf(Row, FixtureValues);
			if (!Value) continue;
			++NValidate;
			OWC::FCall C = OWC::Pure(*this, TEXT("ValidateCalendar"));
			C.SetString(TEXT("CalendarJson"), OWC::Text(*Value));
			C.Invoke();
			TArray<FString> Want;
			for (const std::string& P : OWC::Cal::ValidateValue(*Value)) Want.Add(OWC::Str(P));
			const FString At = TEXT("validate ") + OWC::Text(*Value).Left(60);
			TestTrue(At + TEXT(": JSON text taken"), C.ReturnBool());
			TestEqual(At + TEXT(": the core's problems, in order"), C.OutAs<TArray<FString>>(TEXT("Problems"), TEXT("TArray<FString>")), Want);
			TestEqual(At + TEXT(": no reason"), C.Out<FStrProperty>(TEXT("Reason")), FString());
		}
	}
	{
		OWC::FCall C = OWC::Pure(*this, TEXT("ValidateCalendar"));
		C.SetString(TEXT("CalendarJson"), TEXT("{\"version\": "));
		C.Invoke();
		TestFalse(TEXT("validate, not JSON: false"), C.ReturnBool());
		TestTrue(TEXT("validate, not JSON: the pin named"), C.Out<FStrProperty>(TEXT("Reason")).Contains(TEXT("CalendarJson is not JSON text")));
		TestEqual(TEXT("validate, not JSON: no problems"), C.OutAs<TArray<FString>>(TEXT("Problems"), TEXT("TArray<FString>")).Num(), 0);
	}

	// GetSpeakingCalendar over every element set, with no x_calendar, with one naming each element's id as written, with
	// the first id in capitals, and with a value that is no string.
	int32 NSpeaking = 0;
	if (const OWC::OWJsonValue* Sets = Vectors->Find("element_sets"))
	{
		for (size_t S = 0; S < Sets->Size(); ++S)
		{
			const std::string SetName = Sets->Keys()[S];
			const std::vector<OWC::OWJsonValue>& Elements = Sets->Items()[S].Items();
			std::vector<std::optional<OWC::OWJsonValue>> Picks = { std::nullopt, OWC::OWJsonValue::Null(), OWC::OWJsonValue::Number(int64_t{ 7 }) };
			for (const OWC::OWJsonValue& E : Elements)
			{
				if (const OWC::OWJsonValue* Id = E.Find("id"); Id && Id->IsString())
				{
					Picks.push_back(OWC::OWJsonValue::String(Id->Text()));
					Picks.push_back(OWC::OWJsonValue::String(OWC::Utf8(OWC::Str(Id->Text()).ToUpper())));
				}
			}
			for (const std::optional<OWC::OWJsonValue>& Pick : Picks)
			{
				++NSpeaking;
				TStrongObjectPtr<UOWWorld> World(OWC::WorldOf(Elements, Pick));
				std::vector<OWC::OWJsonValue> Held;
				for (const OnlyWorlds::OWElement& E : World->Native()->elements) Held.push_back(E.body);
				const std::optional<OnlyWorlds::OWWorldCalendar> Want = OWC::Cal::SpeakingCalendar(World->Native()->info, Held);
				OWC::FCall C = OWC::Pure(*this, TEXT("GetSpeakingCalendar"));
				C.SetWorld(World.Get());
				C.Invoke();
				const FString At = FString::Printf(TEXT("speaking, set %s, x_calendar %s"), *OWC::Str(SetName),
					Pick ? *OWC::Text(*Pick) : TEXT("absent"));
				TestEqual(At + TEXT(": found as the core's"), C.ReturnBool(), Want.has_value());
				const void* Row = C.OutStruct(TEXT("Calendar"), FOWWorldCalendar::StaticStruct());
				TestEqual(At + TEXT(": Id"), OWBlueprintTest::Member<FStrProperty>(*this, FOWWorldCalendar::StaticStruct(), Row, TEXT("Id")),
					Want ? OWC::Str(Want->id) : FString());
				TestEqual(At + TEXT(": Name"), OWBlueprintTest::Member<FStrProperty>(*this, FOWWorldCalendar::StaticStruct(), Row, TEXT("Name")),
					Want ? OWC::Str(Want->name) : FString());
			}
		}
	}
	{
		OWC::FCall C = OWC::Pure(*this, TEXT("GetSpeakingCalendar"));
		C.SetWorld(nullptr);
		C.Invoke();
		TestFalse(TEXT("speaking, no world: none"), C.ReturnBool());
	}

	// GetWorldNow over the profile fixture's world_now_cases, each case's keys as a world.json's.
	if (const OWC::OWJsonValue* NowCases = Fixture->Find("world_now_cases"))
	{
		TestEqual(TEXT("the fixture's cases of a world's now"), static_cast<int32>(NowCases->Size()), 16);
		for (const OWC::OWJsonValue& Row : NowCases->Items())
		{
			TStrongObjectPtr<UOWWorld> World(OWC::WorldOf({}));
			const OWC::OWJsonValue& Keys = *Row.Find("world");
			for (size_t I = 0; I < Keys.Size(); ++I) World->Native()->info.Set(Keys.Keys()[I], Keys.Items()[I]);
			const OWC::OWJsonValue& Want = *Row.Find("now");
			OWC::FCall C = OWC::Pure(*this, TEXT("GetWorldNow"));
			C.SetWorld(World.Get());
			C.Invoke();
			const FString At = TEXT("now, ") + OWC::Str(Row.Find("name")->Text());
			TestEqual(At + TEXT(": said"), C.ReturnBool(), !Want.IsNull());
			TestEqual(At, C.Out<FInt64Property>(TEXT("Now")), Want.IsNull() ? int64{ 0 } : static_cast<int64>(Want.AsDouble()));
		}
	}
	else AddError(TEXT("the calendar fixture holds no world_now_cases"));
	{
		OWC::FCall C = OWC::Pure(*this, TEXT("GetWorldNow"));
		C.SetWorld(nullptr);
		C.Invoke();
		TestFalse(TEXT("now, no world: not said"), C.ReturnBool());
	}

	// Every node with no such calendar (an id no element has) answers as the core does with none.
	{
		TStrongObjectPtr<UOWWorld> World(OWC::WorldOf({}));
		const std::optional<OnlyWorlds::OWCalendarConfig> None;
		OWC::FCall Year = OWC::Pure(*this, TEXT("FormatYearLabel"));
		Year.SetWorld(World.Get());
		Year.SetString(TEXT("CalendarId"), TEXT("nobody"));
		Year.SetInt64(TEXT("Step"), -454);
		Year.Invoke();
		TestEqual(TEXT("no calendar: FormatYearLabel"), Year.Out<FStrProperty>(TEXT("ReturnValue")), OWC::Str(OWC::Cal::FormatYearLabel(None, -454)));
		OWC::FCall Span = OWC::Pure(*this, TEXT("FormatDuration"));
		Span.SetWorld(World.Get());
		Span.SetString(TEXT("CalendarId"), TEXT("nobody"));
		Span.SetAs<double>(TEXT("Steps"), TEXT("double"), 12.0);
		Span.Invoke();
		TestEqual(TEXT("no calendar: FormatDuration"), Span.Out<FStrProperty>(TEXT("ReturnValue")), OWC::Str(OWC::Cal::FormatDuration(None, 12.0)));
		OWC::FCall Read = OWC::Pure(*this, TEXT("ParseDate"));
		Read.SetWorld(World.Get());
		Read.SetString(TEXT("CalendarId"), TEXT("nobody"));
		Read.SetString(TEXT("Text"), TEXT("3 Frost"));
		Read.SetBool(TEXT("bHasNow"), false);
		Read.Invoke();
		TestEqual(TEXT("no calendar: ParseDate's error"), Read.Out<FStrProperty>(TEXT("Error")), OWC::Str(OWC::Cal::ParseDate(None, "3 Frost").error));
	}

	AddInfo(FString::Printf(TEXT("CALENDAR SECOND HALF %d calendars: %d label steps, %d month-start years, %d spans, %d era years, %d parses, %d era domains; %d validate rows; %d speaking worlds"),
		NCalendars, NLabels, NMonths, NDurations, NEraYears, NParses, NDomains, NValidate, NSpeaking));
	TestEqual(TEXT("every calendar of the vectors"), NCalendars, static_cast<int32>(Calendars->Size()));
	TestTrue(TEXT("each group ran"), NLabels > 0 && NMonths > 0 && NDurations > 0 && NEraYears > 0 && NParses > 0 && NDomains > 0 && NValidate > 0 && NSpeaking > 0);
	return true;
}

#endif
