// The readers an inventory of the core found with no Blueprint call, and three nodes that answered a core reader with
// code of their own: the report profile's predicates, talks and lines (UOWReports), the room's talks (UOWLens), adding
// an element and a world.json key to an opened world (UOWWorld), the profiles' text order (UOWText), a calendar's
// years and a person's pick (UOWCalendars), a new id (UOWLibrary::NewId), the API error's cases (UOWApiErrors), and
// small readers (IsUuid, KeyKindOf, IsKnownOfJson, IsOwnField, FileKindOf, FileExtensions, MarksOf, Types). Each node
// is called as a graph calls it (OWBlueprintCall.h's FCall: found by name, its flags asserted, its pins set and read
// through reflection), its answer held to the core's own call on the same input and, where a profile has one, to the
// fixture's want.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/DateTime.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#include "OWAddress.h"
#include "OWAddressLibrary.h"
#include "OWApiError.h"
#include "OWCalendar.h"
#include "OWCalendarLibrary.h"
#include "OWClient.h"
#include "OWClientNodes.h"
#include "OWClientShared.h"
#include "OWConvert.h"
#include "OWFields.h"
#include "OWJson.h"
#include "OWLens.h"
#include "OWLensLibrary.h"
#include "OWLibrary.h"
#include "OWMedia.h"
#include "OWOpeners.h"
#include "OWOpenersLibrary.h"
#include "OWPresentation.h"
#include "OWPresentationLibrary.h"
#include "OWReport.h"
#include "OWReportLibrary.h"
#include "OWSignIn.h"
#include "OWSignInNodes.h"
#include "OWText.h"
#include "OWTextLibrary.h"
#include "OWWorld.h"
#include "OWWorldObject.h"
#include "OWBlueprintCall.h"
#include "OWTestPaths.h"

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWInventoryTest
{
	using OnlyWorlds::OWJsonValue;
	using OWBlueprintTest::FCall;
	using OWConvert::Str;
	using OWConvert::Utf8;

	constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	std::string Text(const OWJsonValue* V) { return V && V->IsString() ? V->Text() : std::string(); }
	FString Shown(const OWJsonValue& V) { return Str(OnlyWorlds::OWJson::Stringify(V, true)); }

	bool Fixture(FAutomationTestBase& Test, const TCHAR* Rel, OWJsonValue& Out)
	{
		const FString Path = OWTestPaths::InRepo(Rel);
		if (OWTestPaths::ReadJson(Path, Out)) return true;
		Test.AddError(FString::Printf(TEXT("the fixture %s does not read"), *Path));
		return false;
	}

	// Bodies placed in a UOWWorld in memory, each under its own type; world.json holds an id.
	UOWWorld* Place(const std::vector<OWJsonValue>& Bodies, const char* Folder = nullptr)
	{
		auto Native = std::make_unique<OnlyWorlds::OWWorld>();
		Native->info = OWJsonValue::Object();
		Native->info.Set("id", OWJsonValue::String("019a3b10-0000-7000-8000-00000000e000"));
		for (const OWJsonValue& B : Bodies) Native->Add(Folder ? std::string(Folder) : Text(B.Find("type")), B);
		UOWWorld* World = NewObject<UOWWorld>(GetTransientPackage());
		World->SetNative(std::move(Native));
		return World;
	}

	// Each body an object with its own id and a type, every id once: a folder holds them.
	bool Placeable(const OWJsonValue& List)
	{
		if (!List.IsArray()) return false;
		std::set<std::string> Ids;
		for (const OWJsonValue& B : List.Items())
		{
			const std::string Id = B.IsObject() ? Text(B.Find("id")) : std::string();
			if (Id.empty() || !Ids.insert(Id).second || Text(B.Find("type")).empty()) return false;
		}
		return true;
	}

	std::vector<std::pair<std::string, std::string>> TalkRows(const TArray<FOWTalk>& Talks)
	{
		std::vector<std::pair<std::string, std::string>> Out;
		for (const FOWTalk& T : Talks) Out.emplace_back(Utf8(T.Type), Utf8(T.Id));
		return Out;
	}

	std::vector<std::pair<std::string, std::string>> TalkRows(const std::vector<OnlyWorlds::OWLens::OWTalk>& Talks)
	{
		std::vector<std::pair<std::string, std::string>> Out;
		for (const OnlyWorlds::OWLens::OWTalk& T : Talks) Out.emplace_back(T.type, T.id);
		return Out;
	}

	std::set<std::pair<std::string, std::string>> WantTalks(const OWJsonValue* Want)
	{
		std::set<std::pair<std::string, std::string>> Out;
		if (!Want || !Want->IsArray()) return Out;
		for (const OWJsonValue& T : Want->Items()) Out.emplace(Text(T.Find("type")), Text(T.Find("id")));
		return Out;
	}

	TArray<FOWTalk> CallTalks(FAutomationTestBase& Test, UClass* Library, const TCHAR* Name, const UOWWorld* World, const FString& Id)
	{
		FCall Call(Test, Library, Name);
		Call.SetWorld(World);
		Call.SetString(TEXT("ElementId"), Id);
		Call.Invoke();
		return Call.OutAs<TArray<FOWTalk>>(TEXT("ReturnValue"), TEXT("TArray<FOWTalk>"));
	}

	bool CallBool(FAutomationTestBase& Test, UClass* Library, const TCHAR* Name, const UOWWorld* World, const FString& Id)
	{
		FCall Call(Test, Library, Name);
		Call.SetWorld(World);
		Call.SetString(TEXT("ElementId"), Id);
		Call.Invoke();
		return Call.ReturnBool();
	}

	FOWReportLine CallLine(FAutomationTestBase& Test, const FString& Line, const FString& WorldId)
	{
		FCall Call(Test, UOWReports::StaticClass(), TEXT("ReadReportLine"));
		Call.SetString(TEXT("Line"), Line);
		Call.SetString(TEXT("WorldId"), WorldId);
		Call.Invoke();
		return Call.OutAs<FOWReportLine>(TEXT("ReturnValue"), TEXT("FOWReportLine"));
	}

	// A node's line against the core's: the line, the words, the address, and the address as written at Start..End.
	bool SameLine(const FOWReportLine& Got, const OnlyWorlds::OWReportLine& Core)
	{
		if (Got.Line != Str(Core.line) || Got.Words != Str(Core.words)) return false;
		if (Got.bHasAddress != Core.address.has_value()) return false;
		if (!Core.address) return Got.Address.IsEmpty() && Got.Start == 0 && Got.End == 0;
		if (Got.Address != Str(*Core.address)) return false;
		if (!Core.start || !Core.end) return false;
		const FString Written = Str(Core.line.substr(*Core.start, *Core.end - *Core.start));
		return Got.Line.Mid(Got.Start, Got.End - Got.Start) == Written && Got.Reading.Id == Str(Core.reading ? Core.reading->id.value_or("") : "");
	}

	// The fixture's line want: its address (null for none) and its words.
	bool LineWant(const FOWReportLine& Got, const OWJsonValue& Want)
	{
		const OWJsonValue* Address = Want.Find("address");
		const bool bWant = Address && Address->IsString();
		if (Got.bHasAddress != bWant) return false;
		if (bWant && Got.Address != Str(Address->Text())) return false;
		return Got.Words == Str(Text(Want.Find("words")));
	}
}

// -- the report profile: a report, a board entry, a report's talks ------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventoryReportTest, "OnlyWorlds.Readers.ReportElements", OWInventoryTest::Flags)
bool FOWInventoryReportTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/report.fixture.json"), Fx)) return false;

	// Every element of every thread case a folder can hold: IsReport and IsBoardEntry against the core.
	int32 Elements = 0, Reports = 0, Boards = 0, Failed = 0;
	const OWJsonValue* Cases = Fx.Find("thread_cases");
	if (!TestTrue(TEXT("thread cases"), Cases && Cases->IsArray())) return false;
	for (const OWJsonValue& Case : Cases->Items())
	{
		const OWJsonValue* List = Case.Find("narratives");
		if (!List || !Placeable(*List)) continue;
		TStrongObjectPtr<UOWWorld> World(Place(List->Items()));
		for (const OWJsonValue& B : List->Items())
		{
			++Elements;
			const FString Id = Str(Text(B.Find("id")));
			const bool bReport = OnlyWorlds::OWReport::IsReport(B);
			const bool bBoard = OnlyWorlds::OWReport::IsBoardEntry(B);
			Reports += bReport;
			Boards += bBoard;
			const bool bGotReport = CallBool(*this, UOWReports::StaticClass(), TEXT("IsReport"), World.Get(), Id);
			const bool bGotBoard = CallBool(*this, UOWReports::StaticClass(), TEXT("IsBoardEntry"), World.Get(), Id);
			if (bGotReport != bReport || bGotBoard != bBoard)
			{
				++Failed;
				AddError(FString::Printf(TEXT("%s: IsReport %d (core %d), IsBoardEntry %d (core %d)"), *Id, bGotReport, bReport, bGotBoard, bBoard));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("report fixture: %d elements through IsReport and IsBoardEntry (%d reports, %d board entries), %d failed"),
		Elements, Reports, Boards, Failed));
	TestTrue(TEXT("reports and board entries among them"), Reports > 0 && Boards > 0);

	// The talk cases: the report placed alone, ReportTalksOf against the core and the want (a set).
	const OWJsonValue* Talks = Fx.Find("talk_cases");
	if (!TestTrue(TEXT("talk cases"), Talks && Talks->IsArray())) return false;
	int32 Run = 0, TalkFailed = 0;
	for (const OWJsonValue& Case : Talks->Items())
	{
		const OWJsonValue* Report = Case.Find("report");
		if (!Report || !Report->IsObject()) continue;
		++Run;
		TStrongObjectPtr<UOWWorld> World(Place({ *Report }));
		const FString Id = Str(Text(Report->Find("id")));
		const auto Got = TalkRows(CallTalks(*this, UOWReports::StaticClass(), TEXT("ReportTalksOf"), World.Get(), Id));
		const auto Core = TalkRows(OnlyWorlds::OWReport::TalksOf(*Report));
		const std::set<std::pair<std::string, std::string>> GotSet(Got.begin(), Got.end());
		if (Got != Core || GotSet != WantTalks(Case.Find("talks")))
		{
			++TalkFailed;
			AddError(FString::Printf(TEXT("%s: %d talks, the core %d"), *Str(Text(Case.Find("name"))), static_cast<int32>(Got.size()), static_cast<int32>(Core.size())));
		}
	}
	AddInfo(FString::Printf(TEXT("report fixture: %d talk cases through ReportTalksOf, %d failed"), Run, TalkFailed));
	TestEqual(TEXT("every talk case"), Run, static_cast<int32>(Talks->Size()));
	TestFalse(TEXT("an id the world does not hold is no report"),
		CallBool(*this, UOWReports::StaticClass(), TEXT("IsReport"), nullptr, TEXT("019a7120-0000-7000-8000-00000000ffff")));
	return true;
}

// -- the report profile: a report's consequences, line by line ----------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventoryReportLinesTest, "OnlyWorlds.Readers.ReportLines", OWInventoryTest::Flags)
bool FOWInventoryReportLinesTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/report-lines.fixture.json"), Fx)) return false;
	const std::string WorldId = Text(Fx.Find("world"));
	const OWJsonValue* Cases = Fx.Find("cases");
	const OWJsonValue* Texts = Fx.Find("texts");
	if (!TestTrue(TEXT("cases and texts"), Cases && Cases->IsArray() && Texts && Texts->IsArray())) return false;

	int32 Run = 0, Named = 0, Failed = 0;
	for (const OWJsonValue& Case : Cases->Items())
	{
		++Run;
		const std::string Line = Text(Case.Find("line"));
		const FOWReportLine Got = CallLine(*this, Str(Line), Str(WorldId));
		const OnlyWorlds::OWReportLine Core = OnlyWorlds::OWReport::ReadLine(Line, WorldId);
		Named += Got.bHasAddress;
		if (!SameLine(Got, Core) || !LineWant(Got, Case))
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: words '%s' address '%s' [%d,%d], the want %s"), *Str(Text(Case.Find("kind"))),
				*Got.Words, *Got.Address, Got.Start, Got.End, *Shown(Case)));
		}
	}
	AddInfo(FString::Printf(TEXT("report-lines fixture: %d lines through ReadReportLine (%d name an element), %d failed"), Run, Named, Failed));
	TestEqual(TEXT("every line case"), Run, static_cast<int32>(Cases->Size()));
	TestTrue(TEXT("lines that name an element among them"), Named > 0);

	int32 TextsRun = 0, TextsFailed = 0;
	for (const OWJsonValue& Case : Texts->Items())
	{
		++TextsRun;
		const std::string Whole = Text(Case.Find("text"));
		FCall Call(*this, UOWReports::StaticClass(), TEXT("ReadReportLines"));
		Call.SetString(TEXT("Text"), Str(Whole));
		Call.SetString(TEXT("WorldId"), Str(WorldId));
		Call.Invoke();
		const TArray<FOWReportLine> Got = Call.OutAs<TArray<FOWReportLine>>(TEXT("ReturnValue"), TEXT("TArray<FOWReportLine>"));
		const std::vector<OnlyWorlds::OWReportLine> Core = OnlyWorlds::OWReport::ReadLines(Whole, WorldId);
		const OWJsonValue* Want = Case.Find("lines");
		bool bGood = Want && Want->IsArray() && Got.Num() == static_cast<int32>(Core.size()) && Got.Num() == static_cast<int32>(Want->Size());
		for (int32 I = 0; bGood && I < Got.Num(); ++I)
		{
			bGood = SameLine(Got[I], Core[I]) && LineWant(Got[I], Want->Items()[I]);
		}
		if (!bGood)
		{
			++TextsFailed;
			AddError(FString::Printf(TEXT("text %s: %d lines, the core %d"), *Str(Text(Case.Find("kind"))), Got.Num(), static_cast<int32>(Core.size())));
		}
	}
	AddInfo(FString::Printf(TEXT("report-lines fixture: %d texts through ReadReportLines, %d failed"), TextsRun, TextsFailed));

	// A world left out: only an address with no world names an element here.
	const std::string Other = "ow://" + WorldId + "/object/068e2e56-d4b9-7c40-8000-173975bfd994";
	const std::string Line = "Moved: " + Other;
	TestTrue(TEXT("no world given: the core's answer"), SameLine(CallLine(*this, Str(Line), FString()), OnlyWorlds::OWReport::ReadLine(Line)));
	// Offsets in the FString's own characters: a letter past U+FFFF before the address.
	const FString Wide = FString(TEXT("Saw \xD83D\xDC09 at: ow://object/068e2e56-d4b9-7c40-8000-173975bfd994"));
	const FOWReportLine Dragon = CallLine(*this, Wide, FString());
	TestEqual(TEXT("the address as written, by Start and End"), Dragon.Line.Mid(Dragon.Start, Dragon.End - Dragon.Start),
		FString(TEXT("ow://object/068e2e56-d4b9-7c40-8000-173975bfd994")));
	return true;
}

// -- the room's talks ---------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventoryTalksTest, "OnlyWorlds.Readers.Talks", OWInventoryTest::Flags)
bool FOWInventoryTalksTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/room.fixture.json"), Fx)) return false;
	const OWJsonValue* Cases = Fx.Find("talk_cases");
	if (!TestTrue(TEXT("talk cases"), Cases && Cases->IsArray())) return false;
	int32 Run = 0, WithTalks = 0, Failed = 0;
	for (const OWJsonValue& Case : Cases->Items())
	{
		const OWJsonValue* Element = Case.Find("element");
		if (!Element || !Element->IsObject()) continue;
		++Run;
		TStrongObjectPtr<UOWWorld> World(Place({ *Element }));
		const FString Id = Str(Text(Element->Find("id")));
		const auto Got = TalkRows(CallTalks(*this, UOWLens::StaticClass(), TEXT("TalksOf"), World.Get(), Id));
		const auto Core = TalkRows(OnlyWorlds::OWLens::TalksOf(*Element));
		const auto GotElements = TalkRows(CallTalks(*this, UOWLens::StaticClass(), TEXT("TalkElementsOf"), World.Get(), Id));
		const auto CoreElements = TalkRows(OnlyWorlds::OWLens::TalkElementsOf(*Element));
		WithTalks += !Got.empty();
		const std::set<std::pair<std::string, std::string>> GotSet(Got.begin(), Got.end());
		if (Got != Core || GotSet != WantTalks(Case.Find("talks")) || GotElements != CoreElements)
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: %d talks (core %d), %d named (core %d)"), *Str(Text(Case.Find("name"))),
				static_cast<int32>(Got.size()), static_cast<int32>(Core.size()), static_cast<int32>(GotElements.size()), static_cast<int32>(CoreElements.size())));
		}
	}
	AddInfo(FString::Printf(TEXT("room fixture: %d talk cases through TalksOf and TalkElementsOf (%d in a talk), %d failed"), Run, WithTalks, Failed));
	TestEqual(TEXT("every talk case"), Run, static_cast<int32>(Cases->Size()));
	TestTrue(TEXT("cases in a talk among them"), WithTalks > 0);

	// A Report names its objects: TalkElementsOf reads them, TalksOf (a room line's talks) does not.
	OWJsonValue Report = OWJsonValue::Object();
	Report.Set("id", OWJsonValue::String("019a8b00-0000-7000-8000-00000000r001"));
	Report.Set("type", OWJsonValue::String("narrative"));
	Report.Set("supertype", OWJsonValue::String("Report"));
	Report.Set("x_room_of", OWJsonValue::String("019a8b00-0000-7000-8000-000000000000"));
	OWJsonValue Objects = OWJsonValue::Array();
	Objects.Push(OWJsonValue::String("019a8b00-0000-7000-8000-000000000201"));
	Report.Set("objects", Objects);
	TStrongObjectPtr<UOWWorld> World(Place({ Report }));
	TestEqual(TEXT("a report is in no talk"), CallTalks(*this, UOWLens::StaticClass(), TEXT("TalksOf"), World.Get(), TEXT("019a8b00-0000-7000-8000-00000000r001")).Num(), 0);
	TestEqual(TEXT("its objects are named"), CallTalks(*this, UOWLens::StaticClass(), TEXT("TalkElementsOf"), World.Get(), TEXT("019a8b00-0000-7000-8000-00000000r001")).Num(), 1);
	return true;
}

// -- an opened world: add an element, set a world.json key, the ids of a type -------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventoryWorldTest, "OnlyWorlds.Readers.WorldAdd", OWInventoryTest::Flags)
bool FOWInventoryWorldTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	OWJsonValue Held = OWJsonValue::Object();
	Held.Set("id", OWJsonValue::String("019a3b10-0000-7000-8000-0000000000a1"));
	Held.Set("type", OWJsonValue::String("character"));
	Held.Set("name", OWJsonValue::String("Ana"));
	// A body that declares location, held in the character folder: its type is the declared one.
	OWJsonValue Moved = OWJsonValue::Object();
	Moved.Set("id", OWJsonValue::String("019a3b10-0000-7000-8000-0000000000a2"));
	Moved.Set("type", OWJsonValue::String("location"));
	Moved.Set("name", OWJsonValue::String("Harbour"));
	TStrongObjectPtr<UOWWorld> World(Place({ Held, Moved }, "character"));
	auto Twin = std::make_unique<OnlyWorlds::OWWorld>();
	Twin->info = World->Native()->info;
	Twin->Add("character", Held);
	Twin->Add("character", Moved);

	const FString New = TEXT("{\"id\":\"019a3b10-0000-7000-8000-0000000000b1\",\"type\":\"object\",\"name\":\"Bell\",\"x_weight\":3}");
	{
		FCall Call(*this, UOWWorld::StaticClass(), TEXT("AddElement"), World.Get(), false);
		Call.SetString(TEXT("Type"), TEXT("object"));
		Call.SetString(TEXT("ElementJson"), New);
		Call.Invoke();
		TestTrue(TEXT("AddElement adds"), Call.ReturnBool());
	}
	OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(Utf8(New));
	Twin->Add("object", Parsed.value);
	const OnlyWorlds::OWElement* Got = World->Native()->Get("019a3b10-0000-7000-8000-0000000000b1");
	const OnlyWorlds::OWElement* Core = Twin->Get("019a3b10-0000-7000-8000-0000000000b1");
	TestTrue(TEXT("the element as the core adds it"), Got && Core && Shown(Got->body) == Shown(Core->body) && Got->folder_type == Core->folder_type);
	TestEqual(TEXT("the files the core writes"), static_cast<int32>(World->Native()->ToFiles().size()), static_cast<int32>(Twin->ToFiles().size()));
	// The same id in the same type again: one element, the last body.
	{
		FCall Call(*this, UOWWorld::StaticClass(), TEXT("AddElement"), World.Get(), false);
		Call.SetString(TEXT("Type"), TEXT("object"));
		Call.SetString(TEXT("ElementJson"), TEXT("{\"id\":\"019a3b10-0000-7000-8000-0000000000b1\",\"type\":\"object\",\"name\":\"Great Bell\"}"));
		Call.Invoke();
		TestTrue(TEXT("a second body for the id"), Call.ReturnBool());
	}
	TestEqual(TEXT("one element for the id"), World->GetElementIds(TEXT("object")).Num(), 1);
	TestEqual(TEXT("its last body"), World->GetElementName(TEXT("019a3b10-0000-7000-8000-0000000000b1")), FString(TEXT("Great Bell")));
	const TCHAR* Refused[][2] = { { TEXT(""), TEXT("{\"id\":\"x1\"}") }, { TEXT("object"), TEXT("{nope") }, { TEXT("object"), TEXT("[1]") },
		{ TEXT("object"), TEXT("{\"name\":\"no id\"}") }, { TEXT("object"), TEXT("{\"id\":\"\"}") } };
	for (const auto& R : Refused)
	{
		const int32 Before = World->GetElementCount();
		FCall Call(*this, UOWWorld::StaticClass(), TEXT("AddElement"), World.Get(), false);
		Call.SetString(TEXT("Type"), R[0]);
		Call.SetString(TEXT("ElementJson"), R[1]);
		Call.Invoke();
		TestFalse(FString::Printf(TEXT("refused: '%s' %s"), R[0], R[1]), Call.ReturnBool());
		TestFalse(TEXT("with a reason"), Call.Out<FStrProperty>(TEXT("Reason")).IsEmpty());
		TestEqual(TEXT("nothing added"), World->GetElementCount(), Before);
	}

	// world.json's key, as the core sets it.
	{
		FCall Call(*this, UOWWorld::StaticClass(), TEXT("SetWorldInfo"), World.Get(), false);
		Call.SetString(TEXT("Key"), TEXT("name"));
		Call.SetString(TEXT("ValueJson"), TEXT("\"Sikelia\""));
		Call.Invoke();
		TestTrue(TEXT("SetWorldInfo sets"), Call.ReturnBool());
	}
	Twin->SetInfo("name", OWJsonValue::String("Sikelia"));
	TestEqual(TEXT("world.json as the core sets it"), Shown(World->Native()->info), Shown(Twin->info));
	TestEqual(TEXT("the world's name"), World->GetWorldName(), FString(TEXT("Sikelia")));
	{
		FCall Call(*this, UOWWorld::StaticClass(), TEXT("SetWorldInfo"), World.Get(), false);
		Call.SetString(TEXT("Key"), TEXT("name"));
		Call.SetString(TEXT("ValueJson"), TEXT("Sikelia"));
		Call.Invoke();
		TestFalse(TEXT("a value that is no JSON is refused"), Call.ReturnBool());
	}

	// GetElementIds held to the core's OfType on the same world, for every type word and none.
	for (const char* Type : { "character", "location", "object", "species", "" })
	{
		TArray<FString> Want;
		if (*Type)
		{
			for (const OnlyWorlds::OWElement* E : World->Native()->OfType(Type)) Want.Add(Str(E->Id()));
		}
		else
		{
			for (const OnlyWorlds::OWElement& E : World->Native()->elements) Want.Add(Str(E.Id()));
		}
		FCall Call(*this, UOWWorld::StaticClass(), TEXT("GetElementIds"), World.Get(), true);
		Call.SetString(TEXT("Type"), Str(Type));
		Call.Invoke();
		TestEqual(FString::Printf(TEXT("GetElementIds('%s') is OfType's"), *Str(Type)),
			Call.OutAs<TArray<FString>>(TEXT("ReturnValue"), TEXT("TArray<FString>")), Want);
	}
	TestEqual(TEXT("a declared location in the character folder is a location"), World->GetElementIds(TEXT("location")).Num(), 1);
	return true;
}

// -- the profiles' text order -------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventoryTextTest, "OnlyWorlds.Readers.TextOrder", OWInventoryTest::Flags)
bool FOWInventoryTextTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	const FString Texts[] = { TEXT("  Ana "), TEXT("ANA"), TEXT("\x3000Kelvin \x212A\x3000"), TEXT("Stra\x00DF" "e"), TEXT("\x017Fun"),
		TEXT("\xFEFFmark"), TEXT("\xFF5A"), TEXT("\xD83D\xDC09 dragon"), TEXT(""), TEXT("\x0085" "edge" "\x0085"), TEXT("Zeta") };
	for (const FString& T : Texts)
	{
		FCall Call(*this, UOWText::StaticClass(), TEXT("TrimAndFold"));
		Call.SetString(TEXT("Text"), T);
		Call.Invoke();
		TestEqual(FString::Printf(TEXT("TrimAndFold '%s'"), *T), Call.Out<FStrProperty>(TEXT("ReturnValue")),
			Str(OnlyWorlds::OWText::TrimAndFold(Utf8(T))));
	}
	int32 Pairs = 0;
	for (const FString& A : Texts)
	{
		for (const FString& B : Texts)
		{
			FCall Call(*this, UOWText::StaticClass(), TEXT("CompareByCodePoint"));
			Call.SetString(TEXT("A"), A);
			Call.SetString(TEXT("B"), B);
			Call.Invoke();
			const int32 Got = Call.Out<FIntProperty>(TEXT("ReturnValue"));
			const int Core = OnlyWorlds::OWText::CompareByCodePoint(Utf8(A), Utf8(B));
			const int32 Sign = Core < 0 ? -1 : (Core > 0 ? 1 : 0);
			if (Got != Sign) AddError(FString::Printf(TEXT("CompareByCodePoint '%s' '%s': %d, the core %d"), *A, *B, Got, Core));
			++Pairs;
		}
	}
	AddInfo(FString::Printf(TEXT("text order: %d pairs through CompareByCodePoint"), Pairs));
	TestTrue(TEXT("a letter beyond U+FFFF after U+FF5A"), UOWText::CompareByCodePoint(TEXT("\xD83D\xDC09"), TEXT("\xFF5A")) > 0);
	TestEqual(TEXT("the Kelvin sign folds to k"), UOWText::TrimAndFold(TEXT("\x212A")), FString(TEXT("k")));
	return true;
}

// -- a calendar's years, and a person's pick ----------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventoryCalendarTest, "OnlyWorlds.Readers.CalendarYears", OWInventoryTest::Flags)
bool FOWInventoryCalendarTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/calendar.fixture.json"), Fx)) return false;
	const OWJsonValue* Cases = Fx.Find("cases");
	if (!TestTrue(TEXT("calendar cases"), Cases && Cases->IsArray())) return false;
	int32 Calendars = 0, Years = 0, Leaping = 0, Past = 0, Failed = 0;
	for (const OWJsonValue& Case : Cases->Items())
	{
		const OWJsonValue* Value = Case.Find("value");
		if (!Value) continue;
		const std::optional<OnlyWorlds::OWCalendarConfig> Cal = OnlyWorlds::OWCalendar::ReadValue(*Value);
		if (!Cal) continue;
		const std::optional<int64_t> Base = OnlyWorlds::OWCalendar::ApproxYearLength(*Cal);
		OWJsonValue E = OWJsonValue::Object();
		E.Set("id", OWJsonValue::String("cal-1"));
		E.Set("type", OWJsonValue::String("construct"));
		E.Set(OnlyWorlds::OWCalendar::Field, *Value);
		TStrongObjectPtr<UOWWorld> World(Place({ E }));
		++Calendars;
		for (const int64 Year : { int64(-401), int64(-4), int64(-1), int64(0), int64(1), int64(3), int64(4), int64(100), int64(400) })
		{
			++Years;
			FCall Start(*this, UOWCalendars::StaticClass(), TEXT("YearStartStep"));
			Start.SetWorld(World.Get());
			Start.SetString(TEXT("CalendarId"), TEXT("cal-1"));
			Start.SetInt64(TEXT("Year"), Year);
			Start.Invoke();
			FCall Length(*this, UOWCalendars::StaticClass(), TEXT("YearLength"));
			Length.SetWorld(World.Get());
			Length.SetString(TEXT("CalendarId"), TEXT("cal-1"));
			Length.SetInt64(TEXT("Year"), Year);
			Length.Invoke();
			// The node's rule: a year above the step, and the year's first step within -(2^53 - 1) to 2^53 - 1, the line
			// inside. These years and the fixture's lengths stay far inside int64, so the core is asked here directly.
			constexpr int64_t MaxSafe = 9007199254740991;
			const int64_t CoreStart = Base && *Base > 0 ? OnlyWorlds::OWCalendar::YearStartStep(*Cal, Year) : 0;
			const bool bYear = Base && *Base > 0 && CoreStart >= -MaxSafe && CoreStart <= MaxSafe;
			Past += Base && *Base > 0 && !bYear;
			bool bGood = Start.ReturnBool() == bYear && Length.ReturnBool() == bYear;
			if (bYear)
			{
				const int64_t CoreLength = OnlyWorlds::OWCalendar::YearLength(*Cal, Year);
				Leaping += CoreLength != *Base;
				bGood = bGood && Start.Out<FInt64Property>(TEXT("Step")) == CoreStart
					&& Length.Out<FInt64Property>(TEXT("Steps")) == CoreLength;
			}
			else
			{
				bGood = bGood && Start.Out<FInt64Property>(TEXT("Step")) == 0 && Length.Out<FInt64Property>(TEXT("Steps")) == 0;
			}
			if (!bGood)
			{
				++Failed;
				AddError(FString::Printf(TEXT("%s, year %lld: start %lld, length %lld"), *Str(Text(Case.Find("name"))), Year,
					Start.Out<FInt64Property>(TEXT("Step")), Length.Out<FInt64Property>(TEXT("Steps"))));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("calendar fixture: %d calendars, %d years through YearStartStep and YearLength (%d leap years, %d past the exact range), %d failed"),
		Calendars, Years, Leaping, Past, Failed));
	TestTrue(TEXT("leap years among them"), Leaping > 0);
	TestTrue(TEXT("years past the exact range among them"), Past > 0);
	// The fixture's year of 2^53 - 1 steps: years -1, 0 and 1 open at -(2^53 - 1), 0 and 2^53 - 1, the line inside;
	// year 2 opens past it.
	for (const OWJsonValue& Case : Cases->Items())
	{
		if (Text(Case.Find("name")) != "year-length-at-the-safe-integers-line" || !Case.Find("value")) continue;
		OWJsonValue E = OWJsonValue::Object();
		E.Set("id", OWJsonValue::String("cal-1"));
		E.Set("type", OWJsonValue::String("construct"));
		E.Set(OnlyWorlds::OWCalendar::Field, *Case.Find("value"));
		TStrongObjectPtr<UOWWorld> World(Place({ E }));
		int64 Step = 0, Steps = 0;
		TestTrue(TEXT("the line: year 1 opens at 2^53 - 1"), UOWCalendars::YearStartStep(World.Get(), TEXT("cal-1"), 1, Step) && Step == 9007199254740991);
		TestTrue(TEXT("the line: year -1 opens at -(2^53 - 1)"), UOWCalendars::YearStartStep(World.Get(), TEXT("cal-1"), -1, Step) && Step == -9007199254740991);
		TestTrue(TEXT("the line: year 0 is 2^53 - 1 steps long"), UOWCalendars::YearLength(World.Get(), TEXT("cal-1"), 0, Steps) && Steps == 9007199254740991);
		TestFalse(TEXT("the line: year 2 opens past it"), UOWCalendars::YearStartStep(World.Get(), TEXT("cal-1"), 2, Step));
		TestFalse(TEXT("the line: no int64 overflow asked of the core"), UOWCalendars::YearLength(World.Get(), TEXT("cal-1"), 4000000000, Steps));
	}
	{
		int64 Step = 1;
		TestFalse(TEXT("no such calendar"), UOWCalendars::YearStartStep(nullptr, TEXT("cal-1"), 3, Step));
		TestEqual(TEXT("its step 0"), Step, int64(0));
	}

	// A person's pick over worlds of none, one and two calendars, against the core on the same bodies.
	std::vector<OWJsonValue> Bodies;
	for (const OWJsonValue& Case : Cases->Items())
	{
		const OWJsonValue* Value = Case.Find("value");
		if (!Value || !OnlyWorlds::OWCalendar::ReadValue(*Value) || Bodies.size() == 2) continue;
		OWJsonValue E = OWJsonValue::Object();
		E.Set("id", OWJsonValue::String(Bodies.empty() ? "cal-a" : "cal-b"));
		E.Set("type", OWJsonValue::String("construct"));
		E.Set("name", OWJsonValue::String(Bodies.empty() ? "First" : "Second"));
		E.Set(OnlyWorlds::OWCalendar::Field, *Value);
		Bodies.push_back(E);
	}
	if (!TestEqual(TEXT("two calendars"), static_cast<int32>(Bodies.size()), 2)) return false;
	for (size_t N = 0; N <= 2; ++N)
	{
		const std::vector<OWJsonValue> Held(Bodies.begin(), Bodies.begin() + N);
		TStrongObjectPtr<UOWWorld> World(Place(Held));
		for (const char* Id : { "cal-a", "cal-b", "nope", "" })
		{
			FCall Call(*this, UOWCalendars::StaticClass(), TEXT("ResolveCalendar"));
			Call.SetWorld(World.Get());
			Call.SetString(TEXT("ActiveId"), Str(Id));
			Call.Invoke();
			const std::optional<OnlyWorlds::OWWorldCalendar> Core = OnlyWorlds::OWCalendar::ResolveCalendar(Held,
				*Id ? std::optional<std::string>(Id) : std::nullopt);
			const FOWWorldCalendar Got = Call.OutAs<FOWWorldCalendar>(TEXT("Calendar"), TEXT("FOWWorldCalendar"));
			TestTrue(FString::Printf(TEXT("ResolveCalendar '%s' over %d"), *Str(Id), static_cast<int32>(N)),
				Call.ReturnBool() == Core.has_value() && Got.Id == Str(Core ? Core->id : "") && Got.Name == Str(Core ? Core->name : ""));
		}
		for (const bool bFallback : { false, true })
		{
			FCall Call(*this, UOWCalendars::StaticClass(), TEXT("ResolveCalendarNeverChosen"));
			Call.SetWorld(World.Get());
			Call.SetBool(TEXT("bFallbackToOnly"), bFallback);
			Call.Invoke();
			const std::optional<OnlyWorlds::OWWorldCalendar> Core = OnlyWorlds::OWCalendar::ResolveCalendarNeverChosen(Held, bFallback);
			const FOWWorldCalendar Got = Call.OutAs<FOWWorldCalendar>(TEXT("Calendar"), TEXT("FOWWorldCalendar"));
			TestTrue(FString::Printf(TEXT("ResolveCalendarNeverChosen %d over %d"), bFallback, static_cast<int32>(N)),
				Call.ReturnBool() == Core.has_value() && Got.Id == Str(Core ? Core->id : ""));
		}
	}
	FOWWorldCalendar Only;
	TStrongObjectPtr<UOWWorld> One(Place({ Bodies[0] }));
	TestTrue(TEXT("one calendar, the fallback: that one"), UOWCalendars::ResolveCalendarNeverChosen(One.Get(), true, Only) && Only.Id == TEXT("cal-a"));
	return true;
}

// -- a new id -----------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventoryNewIdTest, "OnlyWorlds.Readers.NewId", OWInventoryTest::Flags)
bool FOWInventoryNewIdTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	const int64 Before = static_cast<int64>((FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTotalMilliseconds());
	std::set<FString> Seen;
	for (int32 I = 0; I < 50; ++I)
	{
		FCall Call(*this, UOWLibrary::StaticClass(), TEXT("NewId"), nullptr, false);
		Call.Invoke();
		const FString Id = Call.Out<FStrProperty>(TEXT("ReturnValue"));
		Seen.insert(Id);
		// The standard's form, as the core's IsUuid reads it; version 7, variant 10, lowercase.
		const bool bForm = OnlyWorlds::OWAddress::IsUuid(Utf8(Id)) && Id.Len() == 36 && Id[14] == TEXT('7')
			&& FString(TEXT("89ab")).Contains(FString::Chr(Id[19])) && Id == Id.ToLower();
		if (!bForm)
		{
			AddError(FString::Printf(TEXT("NewId '%s' is not a lowercase UUIDv7"), *Id));
			break;
		}
		if (I == 0)
		{
			// Its first 48 bits: the clock's Unix milliseconds.
			const FString Hex = Id.Left(8) + Id.Mid(9, 4);
			const int64 Ms = FCString::Strtoi64(*Hex, nullptr, 16);
			const int64 After = static_cast<int64>((FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTotalMilliseconds());
			TestTrue(TEXT("its time is the clock's"), Ms >= Before - 1000 && Ms <= After + 1000);
		}
	}
	TestEqual(TEXT("each call a new id"), static_cast<int32>(Seen.size()), 50);
	return true;
}

// -- the API error's cases, and the sign-in readers onto the core -------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventoryErrorCasesTest, "OnlyWorlds.Client.ErrorCases", OWInventoryTest::Flags)
bool FOWInventoryErrorCasesTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	using OnlyWorlds::OWApiError;
	struct FCase
	{
		EOWApiErrorCase Case;
		bool (OWApiError::*Core)() const;
		int Status;
		const char* Code;
		const char* Param;
		const char* Limit;
	};
	const FCase All[] = {
		{ EOWApiErrorCase::ValidationError, &OWApiError::IsValidationError, 400, "invalid_request", "", "" },
		{ EOWApiErrorCase::AuthError, &OWApiError::IsAuthError, 401, "invalid_credentials", "", "" },
		{ EOWApiErrorCase::NotFound, &OWApiError::IsNotFound, 404, "not_found", "", "" },
		{ EOWApiErrorCase::OwnerOnly, &OWApiError::IsOwnerOnly, 403, "owner_only", "", "" },
		{ EOWApiErrorCase::ViewAsOwnerOnly, &OWApiError::IsViewAsOwnerOnly, 403, "view_as_owner_only", "", "" },
		{ EOWApiErrorCase::ResyncRequired, &OWApiError::IsResyncRequired, 409, "resync_required", "", "" },
		{ EOWApiErrorCase::ElementTooLarge, &OWApiError::IsElementTooLarge, 422, "invalid_request", "", "element_bytes" },
		{ EOWApiErrorCase::ElementTooManyLinks, &OWApiError::IsElementTooManyLinks, 422, "invalid_request", "", "element_link_ids" },
		{ EOWApiErrorCase::ExtensionsTooLarge, &OWApiError::IsExtensionsTooLarge, 422, "invalid_request", "", "extensions_bytes" },
		{ EOWApiErrorCase::PreconditionFailed, &OWApiError::IsPreconditionFailed, 412, "precondition_failed", "", "" },
		{ EOWApiErrorCase::IdConflict, &OWApiError::IsIdConflict, 409, "id_conflict", "", "" },
		{ EOWApiErrorCase::IdempotencyConflict, &OWApiError::IsIdempotencyConflict, 409, "idempotency_error", "", "" },
		{ EOWApiErrorCase::KnownOfNotWritable, &OWApiError::IsKnownOfNotWritable, 422, "known_of_not_writable", "", "" },
		{ EOWApiErrorCase::CharacterTaken, &OWApiError::IsCharacterTaken, 422, "character_taken", "character", "" },
		{ EOWApiErrorCase::CharacterInvalid, &OWApiError::IsCharacterInvalid, 422, "invalid_request", "character", "" },
		{ EOWApiErrorCase::WorldFull, &OWApiError::IsWorldFull, 422, "world_full", "", "" },
		{ EOWApiErrorCase::AlreadyMember, &OWApiError::IsAlreadyMember, 409, "already_member", "", "" },
		{ EOWApiErrorCase::PinRequired, &OWApiError::IsPinRequired, 409, "pin_required", "", "" },
		{ EOWApiErrorCase::FieldNotVisible, &OWApiError::IsFieldNotVisible, 422, "field_not_visible", "", "" },
		{ EOWApiErrorCase::TooManyOpen, &OWApiError::IsTooManyOpen, 422, "too_many_open", "", "" },
		{ EOWApiErrorCase::StaleProposal, &OWApiError::IsStaleProposal, 409, "stale_proposal", "", "" },
		{ EOWApiErrorCase::ProposedOnly, &OWApiError::IsProposedOnly, 403, "proposed_only", "", "" },
		{ EOWApiErrorCase::OwnProposal, &OWApiError::IsOwnProposal, 403, "own_proposal", "", "" },
		{ EOWApiErrorCase::NotProposed, &OWApiError::IsNotProposed, 422, "not_proposed", "", "" },
		{ EOWApiErrorCase::ReviewByAnother, &OWApiError::IsReviewByAnother, 403, "review_by_another", "", "" },
		{ EOWApiErrorCase::ReviewMarkEmpty, &OWApiError::IsReviewMarkEmpty, 422, "review_mark_empty", "", "" },
		{ EOWApiErrorCase::QuotaExceeded, &OWApiError::IsQuotaExceeded, 429, "quota_exceeded", "", "" },
		{ EOWApiErrorCase::FileTooLarge, &OWApiError::IsFileTooLarge, 413, "file_too_large", "size", "" },
		{ EOWApiErrorCase::FilesFull, &OWApiError::IsFilesFull, 403, "files_full", "", "" },
		{ EOWApiErrorCase::NotAuthor, &OWApiError::IsNotAuthor, 403, "not_author", "", "" },
		{ EOWApiErrorCase::ServedTrimmedNotWritable, &OWApiError::IsServedTrimmedNotWritable, 422, "served_trimmed_not_writable", "", "" },
		{ EOWApiErrorCase::IdDeleted, &OWApiError::IsIdDeleted, 409, "id_deleted", "", "" },
	};
	const UEnum* Enum = StaticEnum<EOWApiErrorCase>();
	TestEqual(TEXT("thirty-two cases, each in the table once"), static_cast<int32>(Enum->NumEnums() - 1), static_cast<int32>(UE_ARRAY_COUNT(All)));

	// The inputs: each case's positive as the server sends it, and negatives (the right code under another status, a
	// proxy's bare 404, another param, a 401 key_revoked, an empty error).
	auto Make = [](int Status, const char* Code, const char* Param, const char* Limit)
	{
		OWApiError E;
		E.status = Status;
		E.code = Code;
		E.param = Param;
		E.type = Status >= 400 && Status < 500 ? "invalid_request" : "";
		OnlyWorlds::OWJsonValue Inner = OnlyWorlds::OWJsonValue::Object();
		Inner.Set("code", OnlyWorlds::OWJsonValue::String(Code));
		if (*Param) Inner.Set("param", OnlyWorlds::OWJsonValue::String(Param));
		if (*Limit) Inner.Set("limit", OnlyWorlds::OWJsonValue::String(Limit));
		OnlyWorlds::OWJsonValue Body = OnlyWorlds::OWJsonValue::Object();
		Body.Set("error", Inner);
		E.raw_body = OnlyWorlds::OWJson::Stringify(Body, true);
		return E;
	};
	std::vector<OWApiError> Inputs;
	for (const FCase& C : All) Inputs.push_back(Make(C.Status, C.Code, C.Param, C.Limit));
	Inputs.push_back(Make(500, "not_found", "", ""));
	Inputs.push_back(Make(404, "", "", ""));
	Inputs.push_back(Make(422, "invalid_request", "name", ""));
	Inputs.push_back(Make(401, "key_revoked", "", ""));
	Inputs.push_back(Make(403, "world_gone", "", ""));
	Inputs.push_back(Make(422, "invalid_request", "", "a_later_limit"));
	Inputs.push_back(OWApiError());

	int32 Checked = 0, Positives = 0, Failed = 0;
	for (const OWApiError& In : Inputs)
	{
		const FOWApiError Struct = OWClientShared::ErrorOf(In);
		for (const FCase& C : All)
		{
			FCall Call(*this, UOWApiErrors::StaticClass(), TEXT("IsApiError"));
			if (void* Slot = Call.StructSlot(TEXT("Error"), FOWApiError::StaticStruct())) *static_cast<FOWApiError*>(Slot) = Struct;
			Call.SetAs<EOWApiErrorCase>(TEXT("Case"), TEXT("EOWApiErrorCase"), C.Case);
			Call.Invoke();
			const bool bGot = Call.ReturnBool();
			const bool bCore = (In.*C.Core)();
			++Checked;
			Positives += bCore;
			if (bGot != bCore)
			{
				++Failed;
				AddError(FString::Printf(TEXT("%s on %d %s: %d, the core %d"), *Enum->GetNameStringByValue(static_cast<int64>(C.Case)),
					In.status, *Str(In.code), bGot, bCore));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("error cases: %d case-input pairs through IsApiError (%d true), %d failed"), Checked, Positives, Failed));
	// Each case's own positive is true for it.
	for (int32 I = 0; I < static_cast<int32>(UE_ARRAY_COUNT(All)); ++I)
	{
		TestTrue(FString::Printf(TEXT("%s on its own positive"), *Enum->GetNameStringByValue(static_cast<int64>(All[I].Case))),
			UOWApiErrors::IsApiError(OWClientShared::ErrorOf(Inputs[I]), All[I].Case));
	}

	// NeedsSignIn and IsSignInExpired: the core's answer on the same input.
	for (const OWApiError& In : Inputs)
	{
		FCall Call(*this, UOWSignInLibrary::StaticClass(), TEXT("NeedsSignIn"));
		if (void* Slot = Call.StructSlot(TEXT("Error"), FOWApiError::StaticStruct())) *static_cast<FOWApiError*>(Slot) = OWClientShared::ErrorOf(In);
		Call.Invoke();
		TestEqual(FString::Printf(TEXT("NeedsSignIn on %d %s"), In.status, *Str(In.code)), Call.ReturnBool(), In.NeedsSignIn());
	}
	TestTrue(TEXT("NeedsSignIn on 401 key_revoked"), UOWSignInLibrary::NeedsSignIn(OWClientShared::ErrorOf(Make(401, "key_revoked", "", ""))));
	for (const int64 Expires : { int64(0), int64(1000), int64(5000) })
	{
		for (const int64 Now : { int64(0), int64(999), int64(1000), int64(4999), int64(5000), int64(9000) })
		{
			FOWSignInResult Result;
			Result.ExpiresAtUnix = Expires;
			OnlyWorlds::OWSignInResult Core;
			if (Expires != 0) Core.expires_at_unix = Expires;
			FCall Call(*this, UOWSignInLibrary::StaticClass(), TEXT("IsSignInExpired"));
			if (void* Slot = Call.StructSlot(TEXT("Result"), FOWSignInResult::StaticStruct())) *static_cast<FOWSignInResult*>(Slot) = Result;
			Call.SetInt64(TEXT("NowUnix"), Now);
			Call.Invoke();
			TestEqual(FString::Printf(TEXT("IsSignInExpired until %lld at %lld"), Expires, Now), Call.ReturnBool(), Core.IsExpired(Now));
		}
	}
	TestTrue(TEXT("a token past its end is expired"), UOWSignInLibrary::IsSignInExpired([] { FOWSignInResult R; R.ExpiresAtUnix = 10; return R; }(), 10));
	return true;
}

// -- small readers ------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWInventorySmallTest, "OnlyWorlds.Readers.SmallParity", OWInventoryTest::Flags)
bool FOWInventorySmallTest::RunTest(const FString& Parameters)
{
	using namespace OWInventoryTest;
	for (const TCHAR* T : { TEXT("019a3b10-0000-7000-8000-0000000000a1"), TEXT("019A3B10-0000-4000-8000-0000000000A1"),
		TEXT("019a3b10000070008000000000000a1"), TEXT("not an id"), TEXT("") })
	{
		FCall Call(*this, UOWAddresses::StaticClass(), TEXT("IsUuid"));
		Call.SetString(TEXT("Text"), T);
		Call.Invoke();
		TestEqual(FString::Printf(TEXT("IsUuid '%s'"), T), Call.ReturnBool(), OnlyWorlds::OWAddress::IsUuid(Utf8(FString(T))));
	}
	TestTrue(TEXT("IsUuid on a v7"), UOWAddresses::IsUuid(TEXT("019a3b10-0000-7000-8000-0000000000a1")));

	const TCHAR* Keys[] = { TEXT("ow_w_abc"), TEXT("ow_r_abc"), TEXT("ow_a_abc"), TEXT("0123456789"), TEXT(""), TEXT("other") };
	for (const TCHAR* K : Keys)
	{
		FCall Call(*this, UOWLibrary::StaticClass(), TEXT("KeyKindOf"));
		Call.SetString(TEXT("Key"), K);
		Call.Invoke();
		const EOWKeyKind Got = Call.OutAs<EOWKeyKind>(TEXT("ReturnValue"), TEXT("EOWKeyKind"));
		TestEqual(FString::Printf(TEXT("KeyKindOf '%s'"), K), static_cast<int32>(Got), static_cast<int32>(OnlyWorlds::OWClient::KindOf(Utf8(FString(K)))));
	}
	TestEqual(TEXT("a write key"), UOWLibrary::KeyKindOf(TEXT("ow_w_abc")), EOWKeyKind::Write);

	for (const TCHAR* J : { TEXT("{\"id\":\"a\",\"known_of\":true}"), TEXT("{\"id\":\"a\",\"known_of\":false}"), TEXT("{\"id\":\"a\"}"),
		TEXT("{\"known_of\":\"true\"}"), TEXT("[true]"), TEXT("{nope") })
	{
		FCall Call(*this, UOWLibrary::StaticClass(), TEXT("IsKnownOfJson"));
		Call.SetString(TEXT("ElementJson"), J);
		Call.Invoke();
		OnlyWorlds::OWJsonParseResult P = OnlyWorlds::OWJson::Parse(Utf8(FString(J)));
		TestEqual(FString::Printf(TEXT("IsKnownOfJson %s"), J), Call.ReturnBool(), P.ok && P.value.IsObject() && OnlyWorlds::OWClient::IsKnownOf(P.value));
	}
	TestTrue(TEXT("a stub"), UOWLibrary::IsKnownOfJson(TEXT("{\"id\":\"a\",\"known_of\":true}")));

	int32 Fields = 0, Own = 0;
	for (const char* Type : { "character", "pin", "location", "widget" })
	{
		for (const char* Key : { "name", "birthplace", "STR", "str", "element_type", "element", "world", "x_mine", "created_at", "id" })
		{
			FCall Call(*this, UOWLens::StaticClass(), TEXT("IsOwnField"));
			Call.SetString(TEXT("Type"), Str(Type));
			Call.SetString(TEXT("Key"), Str(Key));
			Call.Invoke();
			const bool bCore = OnlyWorlds::OWFields::IsOwnField(Type, Key);
			++Fields;
			Own += bCore;
			TestEqual(FString::Printf(TEXT("IsOwnField %s.%s"), *Str(Type), *Str(Key)), Call.ReturnBool(), bCore);
		}
	}
	TestTrue(TEXT("own fields among them"), Own > 0 && Own < Fields);

	for (const TCHAR* N : { TEXT("notes.MD"), TEXT("a/b\\map.jpeg"), TEXT(".yml"), TEXT("plan.yml"), TEXT("logo.svg"), TEXT("noext") })
	{
		FCall Call(*this, UOWLibrary::StaticClass(), TEXT("FileKindOf"));
		Call.SetString(TEXT("Name"), N);
		Call.Invoke();
		TestEqual(FString::Printf(TEXT("FileKindOf '%s'"), N), Call.Out<FStrProperty>(TEXT("ReturnValue")), Str(OnlyWorlds::OWMedia::FileKindOf(Utf8(FString(N)))));
	}
	TestEqual(TEXT("a jpeg is jpg"), UOWLibrary::FileKindOf(TEXT("map.jpeg")), FString(TEXT("jpg")));
	{
		FCall Call(*this, UOWLibrary::StaticClass(), TEXT("FileExtensions"));
		Call.Invoke();
		const TArray<FOWFileExtension> Got = Call.OutAs<TArray<FOWFileExtension>>(TEXT("ReturnValue"), TEXT("TArray<FOWFileExtension>"));
		const auto& Core = OnlyWorlds::OWMedia::FileExtensions();
		bool bSame = Got.Num() == static_cast<int32>(Core.size()) && !Core.empty();
		for (int32 I = 0; bSame && I < Got.Num(); ++I) bSame = Got[I].Extension == Str(Core[I].first) && Got[I].Kind == Str(Core[I].second);
		TestTrue(TEXT("FileExtensions, the core's in its order"), bSame);
	}
	{
		FCall Call(*this, UOWPresentation::StaticClass(), TEXT("Types"));
		Call.Invoke();
		const TArray<FString> Got = Call.OutAs<TArray<FString>>(TEXT("ReturnValue"), TEXT("TArray<FString>"));
		TArray<FString> Want;
		for (const std::string& T : OnlyWorlds::OWPresentation::Types()) Want.Add(Str(T));
		TestEqual(TEXT("Types, the core's"), Got, Want);
		TestEqual(TEXT("the 22"), Got.Num(), 22);
	}

	// MarksOf over elements carrying each mark, and one carrying none.
	std::vector<OWJsonValue> Bodies;
	auto Body = [&](const char* Id, const char* Type, const char* Super, const char* Key, OWJsonValue Value)
	{
		OWJsonValue B = OWJsonValue::Object();
		B.Set("id", OWJsonValue::String(Id));
		B.Set("type", OWJsonValue::String(Type));
		if (*Super) B.Set("supertype", OWJsonValue::String(Super));
		if (*Key) B.Set(Key, std::move(Value));
		Bodies.push_back(B);
	};
	Body("m-room", "narrative", "Message", "x_room_of", OWJsonValue::String("019a8b00-0000-7000-8000-000000000000"));
	Body("m-hidden", "character", "", "hidden", OWJsonValue::Bool(true));
	Body("m-proposed", "character", "", "x_review_proposed", OWJsonValue::String("019a8b00-0000-7000-8000-000000000001"));
	Body("m-pin", "pin", "", "", OWJsonValue());
	Body("m-aid", "law", "Charter", "x_charter_of", OWJsonValue::String("019a8b00-0000-7000-8000-000000000000"));
	Body("m-none", "location", "", "", OWJsonValue());
	TStrongObjectPtr<UOWWorld> World(Place(Bodies));
	int32 Marked = 0;
	for (const OWJsonValue& B : Bodies)
	{
		const FString Id = Str(Text(B.Find("id")));
		FCall Call(*this, UOWOpeners::StaticClass(), TEXT("MarksOf"));
		Call.SetWorld(World.Get());
		Call.SetString(TEXT("ElementId"), Id);
		Call.Invoke();
		const TArray<FString> Got = Call.OutAs<TArray<FString>>(TEXT("ReturnValue"), TEXT("TArray<FString>"));
		TArray<FString> Want;
		for (const std::string& M : OnlyWorlds::OWOpeners::MarksOf(UOWOpeners::ServedElement(*World->Native()->Get(Utf8(Id))))) Want.Add(Str(M));
		Marked += !Want.IsEmpty();
		TestEqual(TEXT("MarksOf ") + Id, Got, Want);
	}
	TestEqual(TEXT("five of six carry a mark"), Marked, 5);
	return true;
}

#endif
