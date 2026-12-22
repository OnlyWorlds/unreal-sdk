// Four readers of the core on Blueprints (OnlyWorlds.Readers.*): the landing and the most linked (UOWLanding), names
// found in prose (UOWNameFinder), a Character's records (UOWRecords) and a type's group and icon (UOWPresentation).
// Each node is called as a graph calls it (OWBlueprintCall.h: the UFUNCTION found by name, ProcessEvent, the answer
// read back by property), and its answer held to the core's own call on the same input and to the shared fixture's
// want: codegen/schema-dist/profiles/landing.fixture.json, tests/data/most-linked.fixture.json,
// tests/data/name-finder.cases.json and codegen/schema-dist/profiles/record.fixture.json. Sikelia's graph and prose
// through the same nodes when OW_SIKELIA names it.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

#include "OWConvert.h"
#include "OWGraph.h"
#include "OWGraphLibrary.h"
#include "OWJson.h"
#include "OWLanding.h"
#include "OWLandingLibrary.h"
#include "OWLensLibrary.h"
#include "OWNameFinder.h"
#include "OWNameFinderObject.h"
#include "OWOpenersLibrary.h"
#include "OWPresentation.h"
#include "OWPresentationLibrary.h"
#include "OWRecord.h"
#include "OWRecordLibrary.h"
#include "OWWorld.h"
#include "OWWorldObject.h"
#include "OWBlueprintCall.h"
#include "OWTestPaths.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace
{
	using OnlyWorlds::OWJsonValue;
	using OWBlueprintTest::FCall;
	using OWConvert::Str;
	using OWConvert::Utf8;

	constexpr EAutomationTestFlags OWTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	// -- JSON ---------------------------------------------------------------------------------------------------------

	OWJsonValue RdParse(const std::string& Text)
	{
		OnlyWorlds::OWJsonParseResult R = OnlyWorlds::OWJson::Parse(std::string_view(Text));
		return R.ok ? R.value : OWJsonValue();
	}

	const OWJsonValue& RdGet(const OWJsonValue& V, const char* Key)
	{
		static const OWJsonValue None;
		const OWJsonValue* Found = V.IsObject() ? V.Find(Key) : nullptr;
		return Found ? *Found : None;
	}

	std::string RdText(const OWJsonValue& V) { return V.IsString() ? V.Text() : std::string(); }

	FString RdShow(const OWJsonValue& V)
	{
		const std::string Full = OnlyWorlds::OWJson::Stringify(V);
		std::string Out;
		for (size_t I = 0; I < Full.size(); ++I)
		{
			if (Full[I] != '\n')
			{
				Out.push_back(Full[I]);
				continue;
			}
			while (I + 1 < Full.size() && Full[I + 1] == ' ') ++I;
		}
		return Str(Out);
	}

	// Equal as JSON values: an object's keys in any order, a number by its value.
	bool RdEqual(const OWJsonValue& A, const OWJsonValue& B)
	{
		if (A.kind() != B.kind()) return false;
		switch (A.kind())
		{
		case OWJsonValue::Kind::Null: return true;
		case OWJsonValue::Kind::Bool: return A.AsBool() == B.AsBool();
		case OWJsonValue::Kind::Number:
			return OnlyWorlds::OWJson::CanonicalNumber(A.Text()) == OnlyWorlds::OWJson::CanonicalNumber(B.Text());
		case OWJsonValue::Kind::String: return A.Text() == B.Text();
		case OWJsonValue::Kind::Array:
			if (A.Size() != B.Size()) return false;
			for (size_t I = 0; I < A.Size(); ++I)
			{
				if (!RdEqual(A.Items()[I], B.Items()[I])) return false;
			}
			return true;
		case OWJsonValue::Kind::Object:
			if (A.Size() != B.Size()) return false;
			for (size_t I = 0; I < A.Size(); ++I)
			{
				const OWJsonValue* Other = B.Find(A.Keys()[I]);
				if (!Other || !RdEqual(A.Items()[I], *Other)) return false;
			}
			return true;
		}
		return false;
	}

	OWJsonValue RdStr(const FString& S) { return OWJsonValue::String(Utf8(S)); }
	OWJsonValue RdInt(int64 N) { return OWJsonValue::Number(static_cast<int64_t>(N)); }
	OWJsonValue RdOpt(bool bHas, const FString& S) { return bHas ? RdStr(S) : OWJsonValue::Null(); }

	bool RdFixture(FAutomationTestBase& Test, const TCHAR* Rel, OWJsonValue& Out)
	{
		const FString Path = OWTestPaths::InRepo(Rel);
		if (OWTestPaths::ReadJson(Path, Out)) return true;
		Test.AddError(FString::Printf(TEXT("the fixture %s does not read"), *Path));
		return false;
	}

	// -- graphs ------------------------------------------------------------------------------------------------------

	// A fixture's graph twice: as a Blueprint graph (a node's name only when it is a text, known_of from its flag) for
	// the node, and in the core's shape (the name as written) for the core.
	void RdGraphs(const OWJsonValue& G, FOWWorldGraph& Bp, OnlyWorlds::OWWorldGraph& Core)
	{
		for (const OWJsonValue& N : RdGet(G, "nodes").Items())
		{
			const OWJsonValue& Name = RdGet(N, "name");
			const OWJsonValue& Known = RdGet(N, "known_of");
			const bool bKnown = Known.kind() == OWJsonValue::Kind::Bool && Known.AsBool();
			FOWGraphNode& Node = Bp.Nodes.AddDefaulted_GetRef();
			Node.Id = Str(RdText(RdGet(N, "id")));
			Node.Type = Str(RdText(RdGet(N, "type")));
			Node.bHasName = Name.IsString();
			Node.Name = Node.bHasName ? Str(Name.Text()) : FString();
			Node.bKnownOf = bKnown;
			OnlyWorlds::OWGraphNode C;
			C.id = RdText(RdGet(N, "id"));
			C.type = RdText(RdGet(N, "type"));
			C.name = Name;
			C.known_of = bKnown;
			Core.nodes.push_back(std::move(C));
		}
		for (const OWJsonValue& E : RdGet(G, "edges").Items())
		{
			const int64 Index = RdGet(E, "index").IsNumber() ? static_cast<int64>(RdGet(E, "index").AsDouble()) : 0;
			FOWGraphEdge& Edge = Bp.Edges.AddDefaulted_GetRef();
			Edge.Source = Str(RdText(RdGet(E, "source")));
			Edge.Field = Str(RdText(RdGet(E, "field")));
			Edge.Target = Str(RdText(RdGet(E, "target")));
			Edge.Index = Index;
			Core.edges.push_back({ RdText(RdGet(E, "source")), RdText(RdGet(E, "field")), RdText(RdGet(E, "target")), Index });
		}
	}

	// A JSON option as a typed pin holds it: absent or null is not given; a whole number is given (past int64, the
	// nearest end, as the core reads one past its range); anything else (a fraction, a string, a boolean) no pin can
	// hold, and false is answered.
	bool RdTyped(const OWJsonValue* V, bool& bHas, int64& Value)
	{
		bHas = false;
		Value = 0;
		if (!V || V->kind() == OWJsonValue::Kind::Null) return true;
		if (!V->IsNumber()) return false;
		const double D = V->AsDouble();
		if (!std::isfinite(D) || D != std::floor(D)) return false;
		bHas = true;
		if (D >= 9.2e18) Value = TNumericLimits<int64>::Max();
		else if (D <= -9.2e18) Value = TNumericLimits<int64>::Min();
		else Value = static_cast<int64>(D);
		return true;
	}

	OWJsonValue RdLandingJson(bool bOk, const FString& Reason, const FOWWorldLanding& L)
	{
		OWJsonValue Out = OWJsonValue::Object();
		if (!bOk)
		{
			Out.Set("refused", RdStr(Reason));
			return Out;
		}
		Out.Set("mode", RdStr(L.Mode));
		Out.Set("size", RdInt(L.Size));
		OWJsonValue Clusters = OWJsonValue::Array();
		for (const FOWLandingCluster& C : L.Clusters)
		{
			OWJsonValue Cluster = OWJsonValue::Object();
			Cluster.Set("head", RdStr(C.Head));
			OWJsonValue Members = OWJsonValue::Array();
			for (const FOWLandingMember& M : C.Members)
			{
				OWJsonValue Member = OWJsonValue::Object();
				Member.Set("id", RdStr(M.Id));
				Member.Set("hops", RdInt(M.Hops));
				Member.Set("degree", RdInt(M.Degree));
				Members.Push(std::move(Member));
			}
			Cluster.Set("members", std::move(Members));
			Clusters.Push(std::move(Cluster));
		}
		Out.Set("clusters", std::move(Clusters));
		OWJsonValue Unclustered = OWJsonValue::Array();
		for (const FOWGraphDegree& N : L.Unclustered)
		{
			OWJsonValue Node = OWJsonValue::Object();
			Node.Set("id", RdStr(N.Id));
			Node.Set("degree", RdInt(N.Degree));
			Unclustered.Push(std::move(Node));
		}
		Out.Set("unclustered", std::move(Unclustered));
		OWJsonValue Gaps = OWJsonValue::Array();
		for (const FOWLandingGap& G : L.Gaps)
		{
			OWJsonValue Gap = OWJsonValue::Object();
			Gap.Set("kind", RdStr(G.Kind));
			Gap.Set("id", RdStr(G.Id));
			Gaps.Push(std::move(Gap));
		}
		Out.Set("gaps", std::move(Gaps));
		return Out;
	}

	OWJsonValue RdMostLinkedJson(bool bOk, const FString& Reason, const FOWMostLinked& M)
	{
		OWJsonValue Out = OWJsonValue::Object();
		if (!bOk)
		{
			Out.Set("refused", RdStr(Reason));
			return Out;
		}
		Out.Set("per_type", RdInt(M.PerType));
		OWJsonValue ByType = OWJsonValue::Object();
		for (const FOWMostLinkedType& T : M.ByType)
		{
			OWJsonValue Rows = OWJsonValue::Array();
			for (const FOWLinked& L : T.Elements)
			{
				OWJsonValue Row = OWJsonValue::Object();
				Row.Set("id", RdStr(L.Id));
				Row.Set("name", RdOpt(L.bHasName, L.Name));
				Row.Set("degree", RdInt(L.Degree));
				Rows.Push(std::move(Row));
			}
			ByType.Set(Utf8(T.Type), std::move(Rows));
		}
		Out.Set("by_type", std::move(ByType));
		return Out;
	}

	bool RdCallLanding(FAutomationTestBase& Test, const FOWWorldGraph& Graph, const FOWLandingOptions& Options, FOWWorldLanding& Landing,
		FString& Reason)
	{
		FCall Call(Test, UOWLanding::StaticClass(), TEXT("LandingOf"));
		Call.SetAs<FOWWorldGraph>(TEXT("Graph"), TEXT("FOWWorldGraph"), Graph);
		Call.SetAs<FOWLandingOptions>(TEXT("Options"), TEXT("FOWLandingOptions"), Options);
		Call.Invoke();
		Landing = Call.OutAs<FOWWorldLanding>(TEXT("Landing"), TEXT("FOWWorldLanding"));
		Reason = Call.Out<FStrProperty>(TEXT("Reason"));
		return Call.ReturnBool();
	}

	bool RdCallMostLinked(FAutomationTestBase& Test, const FOWWorldGraph& Graph, bool bHas, int64 PerType, FOWMostLinked& Most, FString& Reason)
	{
		FCall Call(Test, UOWLanding::StaticClass(), TEXT("MostLinkedOf"));
		Call.SetAs<FOWWorldGraph>(TEXT("Graph"), TEXT("FOWWorldGraph"), Graph);
		Call.SetBool(TEXT("bHasPerType"), bHas);
		Call.SetInt64(TEXT("PerType"), PerType);
		Call.Invoke();
		Most = Call.OutAs<FOWMostLinked>(TEXT("MostLinked"), TEXT("FOWMostLinked"));
		Reason = Call.Out<FStrProperty>(TEXT("Reason"));
		return Call.ReturnBool();
	}

	// The keys the want holds, each equal; or the whole answer where the case says whole or the want is a refusal.
	bool RdMatchesWant(const OWJsonValue& Got, const OWJsonValue& Want, bool bWhole)
	{
		if (bWhole || Want.Find("refused")) return RdEqual(Got, Want);
		for (size_t I = 0; I < Want.Size(); ++I)
		{
			const OWJsonValue* Mine = Got.Find(Want.Keys()[I]);
			if (!Mine || !RdEqual(*Mine, Want.Items()[I])) return false;
		}
		return true;
	}

	// -- names -------------------------------------------------------------------------------------------------------

	// UTF-16 units of the UTF-8 (or WTF-8) bytes [From, To): one per code point, two for one above U+FFFF (a four-byte
	// sequence), counted here on the bytes and never through the plugin's conversion.
	int32 RdUnits(const std::string& S, size_t From, size_t To)
	{
		int32 N = 0;
		for (size_t I = From; I < To && I < S.size(); ++I)
		{
			const uint8_t B = static_cast<uint8_t>(S[I]);
			if ((B & 0xC0) == 0x80) continue;
			N += B >= 0xF0 ? 2 : 1;
		}
		return N;
	}

	// The byte at which the Points-th code point of S starts (S's size past its end).
	size_t RdByteOfPoint(const std::string& S, int64 Points)
	{
		int64 Seen = 0;
		for (size_t I = 0; I < S.size(); ++I)
		{
			if ((static_cast<uint8_t>(S[I]) & 0xC0) == 0x80) continue;
			if (Seen == Points) return I;
			++Seen;
		}
		return S.size();
	}

	EOWNameCase RdCase(const std::string& Word)
	{
		return Word == "folded" ? EOWNameCase::Folded : Word == "exact" ? EOWNameCase::Exact : EOWNameCase::None;
	}

	// The shared cases' names option, as the core's own test reads it: a names list when there is one, else the name.
	std::vector<OWJsonValue> RdCasesNames(const OWJsonValue& Element)
	{
		const OWJsonValue* Names = Element.Find("names");
		if (Names && Names->IsArray()) return Names->Items();
		const OWJsonValue* Name = Element.Find("name");
		return { Name ? *Name : OWJsonValue() };
	}

	void RdSetEnum(FAutomationTestBase& Test, FCall& Call, const TCHAR* Param, const UEnum* Enum, int64 Value)
	{
		const FEnumProperty* P = CastField<FEnumProperty>(Call.Property(Param));
		if (!P || P->GetEnum() != Enum || !Call.GetFrame())
		{
			Test.AddError(FString::Printf(TEXT("%s has no %s parameter %s"), Call.GetName(), *Enum->GetName(), Param));
			return;
		}
		P->GetUnderlyingProperty()->SetIntPropertyValue(P->ContainerPtrToValuePtr<void>(Call.GetFrame()), Value);
	}

	UOWNameFinder* RdFinderOut(FAutomationTestBase& Test, FCall& Call)
	{
		const FObjectProperty* P = CastField<FObjectProperty>(Call.Property(TEXT("Finder")));
		if (!P || P->PropertyClass != UOWNameFinder::StaticClass() || !OWBlueprintTest::IsOutputPin(P) || !Call.GetFrame())
		{
			Test.AddError(FString::Printf(TEXT("%s has no UOWNameFinder output Finder"), Call.GetName()));
			return nullptr;
		}
		return Cast<UOWNameFinder>(P->GetObjectPropertyValue_InContainer(Call.GetFrame()));
	}

	UOWNameFinder* RdMakeFromJson(FAutomationTestBase& Test, const FString& ElementsJson, EOWNameCase Case, const TArray<FString>& Fields,
		bool& bMade)
	{
		FCall Call(Test, UOWNameFinder::StaticClass(), TEXT("MakeNameFinderFromJson"), nullptr, /*bPure=*/false);
		Call.SetString(TEXT("ElementsJson"), ElementsJson);
		RdSetEnum(Test, Call, TEXT("NameCase"), StaticEnum<EOWNameCase>(), static_cast<int64>(Case));
		Call.SetAs<TArray<FString>>(TEXT("NameFields"), TEXT("TArray<FString>"), Fields);
		Call.Invoke();
		bMade = Call.ReturnBool();
		return RdFinderOut(Test, Call);
	}

	UOWNameFinder* RdMakeFromWorld(FAutomationTestBase& Test, const UOWWorld* World, const TArray<FString>& Types, EOWNameCase Case,
		const TArray<FString>& Fields, bool& bMade)
	{
		FCall Call(Test, UOWNameFinder::StaticClass(), TEXT("MakeNameFinder"), nullptr, /*bPure=*/false);
		Call.SetWorld(World);
		Call.SetAs<TArray<FString>>(TEXT("Types"), TEXT("TArray<FString>"), Types);
		RdSetEnum(Test, Call, TEXT("NameCase"), StaticEnum<EOWNameCase>(), static_cast<int64>(Case));
		Call.SetAs<TArray<FString>>(TEXT("NameFields"), TEXT("TArray<FString>"), Fields);
		Call.Invoke();
		bMade = Call.ReturnBool();
		return RdFinderOut(Test, Call);
	}

	TArray<FOWNameFound> RdFind(FAutomationTestBase& Test, UOWNameFinder* Finder, const FString& Text, bool bMarkdown)
	{
		FCall Call(Test, UOWNameFinder::StaticClass(), TEXT("Find"), Finder, /*bPure=*/true);
		Call.SetString(TEXT("Text"), Text);
		Call.SetBool(TEXT("bMarkdown"), bMarkdown);
		Call.Invoke();
		return Call.OutAs<TArray<FOWNameFound>>(TEXT("ReturnValue"), TEXT("TArray<FOWNameFound>"));
	}

	TArray<FOWNameShared> RdShared(FAutomationTestBase& Test, UOWNameFinder* Finder)
	{
		FCall Call(Test, UOWNameFinder::StaticClass(), TEXT("GetShared"), Finder, /*bPure=*/true);
		Call.Invoke();
		return Call.OutAs<TArray<FOWNameShared>>(TEXT("ReturnValue"), TEXT("TArray<FOWNameShared>"));
	}

	FString RdError(FAutomationTestBase& Test, UOWNameFinder* Finder)
	{
		FCall Call(Test, UOWNameFinder::StaticClass(), TEXT("GetError"), Finder, /*bPure=*/true);
		Call.Invoke();
		return Call.Out<FStrProperty>(TEXT("ReturnValue"));
	}

	// A found list as one line: start-end:id, the node's in its units.
	FString RdFoundLine(const TArray<FOWNameFound>& Found)
	{
		TArray<FString> Parts;
		for (const FOWNameFound& F : Found) Parts.Add(FString::Printf(TEXT("%d-%d:%s#%d"), F.Start, F.End, *F.ElementId, F.Element));
		return FString::Join(Parts, TEXT(" "));
	}

	// The core's found list in the node's units, counted here from the bytes, with the ids of the list given.
	FString RdCoreFoundLine(const std::string& Text, const std::vector<OnlyWorlds::OWNameFound>& Found, const OWJsonValue& Elements)
	{
		TArray<FString> Parts;
		for (const OnlyWorlds::OWNameFound& F : Found)
		{
			const std::string Id = F.element < Elements.Size() ? RdText(RdGet(Elements.Items()[F.element], "id")) : std::string();
			Parts.Add(FString::Printf(TEXT("%d-%d:%s#%d"), RdUnits(Text, 0, F.start), RdUnits(Text, 0, F.end), *Str(Id),
				static_cast<int32>(F.element)));
		}
		return FString::Join(Parts, TEXT(" "));
	}

	FString RdSharedLine(const TArray<FOWNameShared>& Shared)
	{
		TArray<FString> Parts;
		for (const FOWNameShared& S : Shared) Parts.Add(S.Name + TEXT("=") + FString::Join(S.ElementIds, TEXT(",")));
		return FString::Join(Parts, TEXT(" "));
	}

	FString RdCoreSharedLine(const std::vector<OnlyWorlds::OWNameShared>& Shared, const OWJsonValue& Elements)
	{
		TArray<FString> Parts;
		for (const OnlyWorlds::OWNameShared& S : Shared)
		{
			TArray<FString> Ids;
			for (size_t E : S.elements) Ids.Add(E < Elements.Size() ? Str(RdText(RdGet(Elements.Items()[E], "id"))) : FString());
			Parts.Add(Str(S.name) + TEXT("=") + FString::Join(Ids, TEXT(",")));
		}
		return FString::Join(Parts, TEXT(" "));
	}

	// -- worlds ------------------------------------------------------------------------------------------------------

	UOWWorld* RdWorld(const OWJsonValue& Elements)
	{
		auto Native = std::make_unique<OnlyWorlds::OWWorld>();
		Native->info = OWJsonValue::Object();
		Native->info.Set("id", OWJsonValue::String("019a3b10-0000-7000-8000-00000000f0a1"));
		for (const OWJsonValue& E : Elements.Items()) Native->Add(RdText(RdGet(E, "type")), E);
		UOWWorld* World = NewObject<UOWWorld>(GetTransientPackage());
		World->SetNative(std::move(Native));
		return World;
	}

	OWJsonValue RdServed(const UOWWorld* World)
	{
		OWJsonValue Out = OWJsonValue::Array();
		for (const OnlyWorlds::OWElement& E : World->Native()->elements) Out.Push(UOWOpeners::ServedElement(E));
		return Out;
	}

	// -- records -----------------------------------------------------------------------------------------------------

	OWJsonValue RdRecordsJson(const TArray<FOWCharacterRecord>& Records)
	{
		OWJsonValue Out = OWJsonValue::Array();
		for (const FOWCharacterRecord& R : Records)
		{
			OWJsonValue Row = OWJsonValue::Object();
			OWJsonValue Event = OWJsonValue::Object();
			Event.Set("id", RdStr(R.EventId));
			Event.Set("name", RdStr(R.EventName));
			Row.Set("event", std::move(Event));
			Row.Set("tool", RdStr(R.Tool));
			Row.Set("played_at", RdStr(R.PlayedAt));
			Row.Set("version", RdOpt(R.bHasVersion, R.Version));
			Row.Set("seed", RdOpt(R.bHasSeed, R.Seed));
			Row.Set("outcome", RdOpt(R.bHasOutcome, R.Outcome));
			Row.Set("seat", RdOpt(R.bHasSeat, R.Seat));
			OWJsonValue Stories = OWJsonValue::Array();
			for (const FOWRecordStory& S : R.Stories)
			{
				OWJsonValue Story = OWJsonValue::Object();
				Story.Set("id", RdStr(S.Id));
				Story.Set("name", RdStr(S.Name));
				Story.Set("as", RdStr(S.As));
				Stories.Push(std::move(Story));
			}
			Row.Set("stories", std::move(Stories));
			Out.Push(std::move(Row));
		}
		return Out;
	}

	OWJsonValue RdMarkJson(bool bMark, const FOWRecordMark& M)
	{
		if (!bMark) return OWJsonValue::Null();
		OWJsonValue Out = OWJsonValue::Object();
		Out.Set("tool", RdStr(M.Tool));
		Out.Set("played_at", RdStr(M.PlayedAt));
		Out.Set("version", RdOpt(M.bHasVersion, M.Version));
		Out.Set("seed", RdOpt(M.bHasSeed, M.Seed));
		Out.Set("outcome", RdOpt(M.bHasOutcome, M.Outcome));
		OWJsonValue Seats = OWJsonValue::Object();
		for (const FOWRecordSeat& S : M.Seats) Seats.Set(Utf8(S.Character), RdStr(S.Seat));
		Out.Set("seats", std::move(Seats));
		return Out;
	}

	bool RdCallRecords(FAutomationTestBase& Test, const UOWWorld* World, const FString& Character, TArray<FOWCharacterRecord>& Records,
		FString& Reason)
	{
		FCall Call(Test, UOWRecords::StaticClass(), TEXT("RecordsOf"));
		Call.SetWorld(World);
		Call.SetString(TEXT("CharacterId"), Character);
		Call.Invoke();
		Records = Call.OutAs<TArray<FOWCharacterRecord>>(TEXT("Records"), TEXT("TArray<FOWCharacterRecord>"));
		Reason = Call.Out<FStrProperty>(TEXT("Reason"));
		return Call.ReturnBool();
	}

	bool RdCallRecordsJson(FAutomationTestBase& Test, const FString& ElementsJson, const FString& Character,
		TArray<FOWCharacterRecord>& Records, FString& Reason)
	{
		FCall Call(Test, UOWRecords::StaticClass(), TEXT("RecordsOfJson"));
		Call.SetString(TEXT("ElementsJson"), ElementsJson);
		Call.SetString(TEXT("CharacterId"), Character);
		Call.Invoke();
		Records = Call.OutAs<TArray<FOWCharacterRecord>>(TEXT("Records"), TEXT("TArray<FOWCharacterRecord>"));
		Reason = Call.Out<FStrProperty>(TEXT("Reason"));
		return Call.ReturnBool();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWReadersLandingTest, "OnlyWorlds.Readers.Landing", OWTestFlags)

bool FOWReadersLandingTest::RunTest(const FString& Parameters)
{
	OWJsonValue Fixture;
	if (!RdFixture(*this, TEXT("codegen/schema-dist/profiles/landing.fixture.json"), Fixture)) return false;
	int32 Cases = 0, Run = 0, NoPin = 0, Failed = 0, Refusals = 0, KnownOf = 0;
	for (const OWJsonValue& Case : RdGet(Fixture, "cases").Items())
	{
		++Cases;
		const FString Name = Str(RdText(RdGet(Case, "name")));
		const OWJsonValue& Options = RdGet(Case, "options");
		// The typed options, or none when a value is one no pin can hold (an unknown key, a fraction, a string).
		FOWLandingOptions Typed;
		bool bPinnable = Options.kind() == OWJsonValue::Kind::Null || Options.IsObject();
		for (size_t I = 0; bPinnable && I < Options.Size(); ++I)
		{
			const std::string& Key = Options.Keys()[I];
			const OWJsonValue* V = &Options.Items()[I];
			if (Key == "heads") bPinnable = RdTyped(V, Typed.bHasHeads, Typed.Heads);
			else if (Key == "hops") bPinnable = RdTyped(V, Typed.bHasHops, Typed.Hops);
			else if (Key == "size") bPinnable = RdTyped(V, Typed.bHasSize, Typed.Size);
			else bPinnable = false;
		}
		if (!bPinnable)
		{
			++NoPin;
			continue;
		}
		++Run;
		FOWWorldGraph Bp;
		OnlyWorlds::OWWorldGraph Core;
		RdGraphs(RdGet(Case, "graph"), Bp, Core);
		for (const FOWGraphNode& N : Bp.Nodes) KnownOf += N.bKnownOf ? 1 : 0;
		FOWWorldLanding Landing;
		FString Reason;
		const bool bOk = RdCallLanding(*this, Bp, Typed, Landing, Reason);
		Refusals += bOk ? 0 : 1;
		const OWJsonValue Got = RdLandingJson(bOk, Reason, Landing);
		const OWJsonValue Want = OnlyWorlds::OWLanding::LandingOf(Core, Options).ToJson();
		const OWJsonValue& FixtureWant = RdGet(Case, "want");
		const OWJsonValue& Whole = RdGet(Case, "whole");
		const bool bWhole = Whole.kind() == OWJsonValue::Kind::Bool && Whole.AsBool();
		const bool bCore = RdEqual(Got, Want);
		const bool bFixture = RdMatchesWant(Got, FixtureWant, bWhole);
		if (!bCore || !bFixture)
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: the node %s, the core %s, the fixture %s"), *Name, *RdShow(Got), *RdShow(Want), *RdShow(FixtureWant)));
		}
	}
	TestEqual(TEXT("cases failed"), Failed, 0);
	TestEqual(TEXT("the fixture's 33 cases"), Cases, 33);
	TestEqual(TEXT("4 cases whose options no pin can hold (an unknown key, a fraction, a string)"), NoPin, 4);
	TestEqual(TEXT("3 typed refusals (heads, hops, size below 1)"), Refusals, 3);
	TestTrue(TEXT("known-of nodes in the cases run"), KnownOf >= 1);

	// The defaults: options left unwired are the core's defaults.
	FOWWorldGraph Empty;
	FOWWorldLanding Landing;
	FString Reason;
	TestTrue(TEXT("an empty graph, no options"), RdCallLanding(*this, Empty, FOWLandingOptions(), Landing, Reason));
	TestEqual(TEXT("its mode"), Landing.Mode, FString(TEXT("gaps")));
	TestEqual(TEXT("its size, the default"), Landing.Size, static_cast<int64>(OnlyWorlds::OWLanding::DefaultSize));
	AddInfo(FString::Printf(TEXT("landing fixture: %d of %d cases through LandingOf (%d hold options no pin can), %d failed"), Run, Cases, NoPin, Failed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWReadersMostLinkedTest, "OnlyWorlds.Readers.MostLinked", OWTestFlags)

bool FOWReadersMostLinkedTest::RunTest(const FString& Parameters)
{
	OWJsonValue Fixture;
	if (!RdFixture(*this, TEXT("tests/data/most-linked.fixture.json"), Fixture)) return false;
	int32 Cases = 0, Run = 0, NoPin = 0, Failed = 0, Refusals = 0;
	for (const OWJsonValue& Case : RdGet(Fixture, "cases").Items())
	{
		++Cases;
		const FString Name = Str(RdText(RdGet(Case, "name")));
		const OWJsonValue& Options = RdGet(Case, "options");
		bool bHas = false;
		int64 PerType = 0;
		bool bPinnable = Options.kind() == OWJsonValue::Kind::Null || Options.IsObject();
		for (size_t I = 0; bPinnable && I < Options.Size(); ++I)
		{
			bPinnable = Options.Keys()[I] == "per_type" && RdTyped(&Options.Items()[I], bHas, PerType);
		}
		if (!bPinnable)
		{
			++NoPin;
			continue;
		}
		++Run;
		FOWWorldGraph Bp;
		OnlyWorlds::OWWorldGraph Core;
		RdGraphs(RdGet(Case, "graph"), Bp, Core);
		FOWMostLinked Most;
		FString Reason;
		const bool bOk = RdCallMostLinked(*this, Bp, bHas, PerType, Most, Reason);
		Refusals += bOk ? 0 : 1;
		const OWJsonValue Got = RdMostLinkedJson(bOk, Reason, Most);
		const OWJsonValue Want = OnlyWorlds::OWLanding::MostLinkedOf(Core, Options).ToJson();
		const OWJsonValue& FixtureWant = RdGet(Case, "want");
		if (!RdEqual(Got, Want) || !RdEqual(Got, FixtureWant))
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: the node %s, the core %s, the fixture %s"), *Name, *RdShow(Got), *RdShow(Want), *RdShow(FixtureWant)));
		}
	}
	TestEqual(TEXT("cases failed"), Failed, 0);
	TestEqual(TEXT("the fixture's 18 cases"), Cases, 18);
	TestEqual(TEXT("4 cases whose options no pin can hold (an unknown key, a fraction, a string, a boolean)"), NoPin, 4);
	TestEqual(TEXT("3 typed refusals (0, -1, 2^53)"), Refusals, 3);
	AddInfo(FString::Printf(TEXT("most-linked fixture: %d of %d cases through MostLinkedOf (%d hold options no pin can), %d failed"), Run, Cases, NoPin, Failed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWReadersNameFinderTest, "OnlyWorlds.Readers.NameFinder", OWTestFlags)

bool FOWReadersNameFinderTest::RunTest(const FString& Parameters)
{
	OWJsonValue Fixture;
	if (!RdFixture(*this, TEXT("tests/data/name-finder.cases.json"), Fixture)) return false;
	const TArray<FString> CaseFields = { TEXT("name"), TEXT("names") };
	int32 Cases = 0, Failed = 0, Found = 0, PastAscii = 0, AboveBmp = 0;
	for (const OWJsonValue& Case : RdGet(Fixture, "cases").Items())
	{
		++Cases;
		const FString Name = Str(RdText(RdGet(Case, "name")));
		const OWJsonValue& Elements = RdGet(Case, "elements");
		const std::string Text = RdText(RdGet(Case, "text"));
		const OWJsonValue& Md = RdGet(Case, "markdown");
		const bool bMarkdown = Md.kind() == OWJsonValue::Kind::Bool && Md.AsBool();
		const EOWNameCase NodeCase = RdCase(RdText(RdGet(Case, "case")));
		bool bMade = false;
		UOWNameFinder* Finder = RdMakeFromJson(*this, Str(OnlyWorlds::OWJson::Stringify(Elements)), NodeCase, CaseFields, bMade);
		if (!TestNotNull(Name + TEXT(": a finder"), Finder)) continue;
		const OnlyWorlds::OWNameFinder Core = OnlyWorlds::OWNameFinder::Of(Elements, static_cast<OnlyWorlds::OWNameCase>(static_cast<uint8>(NodeCase)), RdCasesNames);
		const std::vector<OnlyWorlds::OWNameFound> CoreFound = Core.Find(Text, bMarkdown);
		const FString FText = Str(Text);
		const TArray<FOWNameFound> Got = RdFind(*this, Finder, FText, bMarkdown);
		Found += Got.Num();
		for (unsigned char C : Text) PastAscii += C >= 0x80 ? 1 : 0;
		for (unsigned char C : Text) AboveBmp += C >= 0xF0 ? 1 : 0;

		// The fixture's want, its code points made UTF-16 units here.
		TArray<FString> WantParts;
		for (const OWJsonValue& W : RdGet(Case, "want").Items())
		{
			const int64 At = static_cast<int64>(RdGet(W, "at").AsDouble());
			const int64 Length = static_cast<int64>(RdGet(W, "length").AsDouble());
			const size_t From = RdByteOfPoint(Text, At);
			const size_t To = RdByteOfPoint(Text, At + Length);
			WantParts.Add(FString::Printf(TEXT("%d-%d:%s"), RdUnits(Text, 0, From), RdUnits(Text, 0, To), *Str(RdText(RdGet(W, "id")))));
		}
		TArray<FString> GotParts;
		bool bSlices = true;
		for (const FOWNameFound& F : Got)
		{
			GotParts.Add(FString::Printf(TEXT("%d-%d:%s"), F.Start, F.End, *F.ElementId));
			bSlices = bSlices && F.Name == FText.Mid(F.Start, F.End - F.Start);
		}
		TArray<FString> WantShared;
		for (const OWJsonValue& S : RdGet(Case, "shared").Items())
		{
			TArray<FString> Ids;
			for (const OWJsonValue& Id : RdGet(S, "ids").Items()) Ids.Add(Str(RdText(Id)));
			WantShared.Add(Str(RdText(RdGet(S, "name"))) + TEXT("=") + FString::Join(Ids, TEXT(",")));
		}
		const FString GotLine = RdFoundLine(Got);
		const FString CoreLine = RdCoreFoundLine(Text, CoreFound, Elements);
		const FString SharedLine = RdSharedLine(RdShared(*this, Finder));
		const bool bOk = bMade && RdError(*this, Finder).IsEmpty() && Core.Error().empty() && GotLine == CoreLine
			&& FString::Join(GotParts, TEXT(" ")) == FString::Join(WantParts, TEXT(" ")) && bSlices
			&& SharedLine == RdCoreSharedLine(Core.Shared(), Elements) && SharedLine == FString::Join(WantShared, TEXT(" "));
		if (!bOk)
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: the node [%s] shared [%s], the core [%s], the cases [%s] shared [%s]%s"), *Name, *GotLine, *SharedLine,
				*CoreLine, *FString::Join(WantParts, TEXT(" ")), *FString::Join(WantShared, TEXT(" ")), bSlices ? TEXT("") : TEXT(", a Name is not its slice")));
		}
	}
	TestEqual(TEXT("cases failed"), Failed, 0);
	TestEqual(TEXT("the file's 84 cases"), Cases, 84);
	TestTrue(TEXT("cases with text past ASCII and above the BMP"), PastAscii > 0 && AboveBmp > 0);

	// npm's dragon: its answers are 3-7 and 17-21 in UTF-16 units; the core's are bytes 5 and 23.
	{
		bool bMade = false;
		UOWNameFinder* Finder = RdMakeFromJson(*this, TEXT("[{\"id\": \"k\", \"name\": \"Kira\"}]"), EOWNameCase::Folded, {}, bMade);
		const FString Dragon = Str("\xF0\x9F\x90\x89");
		const FString Text = Dragon + TEXT(" Kira met ") + Dragon + Dragon + TEXT(" KIRA.");
		const TArray<FOWNameFound> Got = Finder ? RdFind(*this, Finder, Text, false) : TArray<FOWNameFound>();
		TestEqual(TEXT("the dragon: npm's units"), RdFoundLine(Got), FString(TEXT("3-7:k#0 17-21:k#0")));
		if (Got.Num() == 2) TestEqual(TEXT("the dragon: KIRA as written"), Got[1].Name, FString(TEXT("KIRA")));
	}
	// A name with letters past ASCII after an accented word: the slice is the name, whole.
	{
		bool bMade = false;
		UOWNameFinder* Finder = RdMakeFromJson(*this, Str("[{\"id\": \"z\", \"name\": \"Zo\xC3\xAB Ny\xC3\xA5rd\"}]"), EOWNameCase::Exact, {}, bMade);
		const FString Text = Str("Caf\xC3\xA9 au lait for Zo\xC3\xAB Ny\xC3\xA5rd.");
		const TArray<FOWNameFound> Got = Finder ? RdFind(*this, Finder, Text, false) : TArray<FOWNameFound>();
		TestEqual(TEXT("an accented name: one found"), Got.Num(), 1);
		if (Got.Num() == 1)
		{
			TestEqual(TEXT("an accented name: at its character, not its byte"), Got[0].Start, 17);
			TestEqual(TEXT("an accented name: whole"), Got[0].Name, Str("Zo\xC3\xAB Ny\xC3\xA5rd"));
		}
	}
	// The caller's mistakes: a case left at None (the core's own words), text that is not JSON, a list that is not one.
	{
		bool bMade = true;
		UOWNameFinder* Finder = RdMakeFromJson(*this, TEXT("[{\"id\": \"k\", \"name\": \"Kira\"}]"), EOWNameCase::None, {}, bMade);
		const OnlyWorlds::OWNameFinder Core = OnlyWorlds::OWNameFinder::Of(RdParse("[{\"id\": \"k\", \"name\": \"Kira\"}]"), static_cast<OnlyWorlds::OWNameCase>(0));
		TestFalse(TEXT("None: refused"), bMade);
		if (Finder)
		{
			TestEqual(TEXT("None: the core's words"), RdError(*this, Finder), Str(Core.Error()));
			TestEqual(TEXT("None: finds nothing"), RdFind(*this, Finder, TEXT("Kira."), false).Num(), 0);
		}
		Finder = RdMakeFromJson(*this, TEXT("[{\"id\": "), EOWNameCase::Exact, {}, bMade);
		TestFalse(TEXT("not JSON: refused"), bMade);
		if (Finder) TestTrue(TEXT("not JSON: named, got ") + RdError(*this, Finder), RdError(*this, Finder).StartsWith(TEXT("elements: ")));
		Finder = RdMakeFromJson(*this, TEXT("{\"id\": \"k\"}"), EOWNameCase::Exact, {}, bMade);
		const OnlyWorlds::OWNameFinder NotList = OnlyWorlds::OWNameFinder::Of(RdParse("{\"id\": \"k\"}"), OnlyWorlds::OWNameCase::Exact);
		TestFalse(TEXT("not a list: refused"), bMade);
		if (Finder) TestEqual(TEXT("not a list: the core's words"), RdError(*this, Finder), Str(NotList.Error()));
	}
	// An opened world: the types asked, the name fields asked, against the JSON finder and the core on the same list.
	{
		const OWJsonValue Elements = RdParse(
			"[{\"id\": \"c1\", \"type\": \"character\", \"name\": \"Kira Vale\", \"x_aliases\": [\"the Warden\", 7]},"
			" {\"id\": \"c2\", \"type\": \"character\", \"name\": \"Ond\xC5\x99" "ej\"},"
			" {\"id\": \"l1\", \"type\": \"location\", \"name\": \"Iron Gate\"},"
			" {\"id\": \"c3\", \"type\": \"character\", \"name\": \"Iron Gate\"}]");
		UOWWorld* World = RdWorld(Elements);
		const FString Text = Str("At the Iron Gate, the Warden met Ond\xC5\x99" "ej and Kira Vale.");
		const TArray<FString> Fields = { TEXT("name"), TEXT("x_aliases") };
		bool bMade = false;
		UOWNameFinder* Characters = RdMakeFromWorld(*this, World, { TEXT("character") }, EOWNameCase::Exact, Fields, bMade);
		TestTrue(TEXT("a world's Characters: made"), bMade);
		// The world's list kept in a variable: a range-for over a temporary's Items() would read a list already gone.
		const OWJsonValue All = RdServed(World);
		OWJsonValue Served = OWJsonValue::Array();
		for (const OWJsonValue& E : All.Items())
		{
			if (RdText(RdGet(E, "type")) == "character") Served.Push(E);
		}
		auto NamesOf = [](const OWJsonValue& E)
		{
			std::vector<OWJsonValue> Names = { RdGet(E, "name") };
			for (const OWJsonValue& A : RdGet(E, "x_aliases").Items()) Names.push_back(A);
			return Names;
		};
		const OnlyWorlds::OWNameFinder Core = OnlyWorlds::OWNameFinder::Of(Served, OnlyWorlds::OWNameCase::Exact, NamesOf);
		const std::string Bytes = Utf8(Text);
		if (Characters)
		{
			const FString Line = RdFoundLine(RdFind(*this, Characters, Text, false));
			TestEqual(TEXT("a world's Characters: the core's"), Line, RdCoreFoundLine(Bytes, Core.Find(Bytes), Served));
			TestEqual(TEXT("a world's Characters: Iron Gate is a Character's here, an alias found, a name past ASCII"), Line,
				FString(TEXT("7-16:c3#2 18-28:c1#0 33-39:c2#1 44-53:c1#0")));
		}
		bool bJson = false;
		UOWNameFinder* FromJson = RdMakeFromJson(*this, Str(OnlyWorlds::OWJson::Stringify(Served)), EOWNameCase::Exact, Fields, bJson);
		if (Characters && FromJson)
		{
			TestEqual(TEXT("a world's finder and the JSON one agree"), RdFoundLine(RdFind(*this, FromJson, Text, false)),
				RdFoundLine(RdFind(*this, Characters, Text, false)));
		}
		UOWNameFinder* Every = RdMakeFromWorld(*this, World, {}, EOWNameCase::Exact, {}, bMade);
		if (Every)
		{
			TestEqual(TEXT("every type: Iron Gate shared by two, so plain"), RdSharedLine(RdShared(*this, Every)), FString(TEXT("Iron Gate=l1,c3")));
			TestEqual(TEXT("every type, by name alone: the alias is not a name"), RdFoundLine(RdFind(*this, Every, Text, false)),
				FString(TEXT("33-39:c2#1 44-53:c1#0")));
		}
		UOWNameFinder* NoWorld = RdMakeFromWorld(*this, nullptr, {}, EOWNameCase::Exact, {}, bMade);
		TestFalse(TEXT("no world: refused"), bMade);
		if (NoWorld) TestEqual(TEXT("no world: named"), RdError(*this, NoWorld), FString(TEXT("no world")));
	}
	AddInfo(FString::Printf(TEXT("name-finder cases: %d through the node, %d names found, %d failed"), Cases, Found, Failed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWReadersRecordsTest, "OnlyWorlds.Readers.Records", OWTestFlags)

bool FOWReadersRecordsTest::RunTest(const FString& Parameters)
{
	OWJsonValue Fixture;
	if (!RdFixture(*this, TEXT("codegen/schema-dist/profiles/record.fixture.json"), Fixture)) return false;
	const OWJsonValue& Harbour = RdGet(RdGet(Fixture, "worlds"), "harbour");
	const OWJsonValue& Elements = RdGet(Harbour, "elements");
	UOWWorld* World = RdWorld(Elements);
	const OWJsonValue Served = RdServed(World);
	const FString ElementsJson = Str(OnlyWorlds::OWJson::Stringify(Elements));
	TestEqual(TEXT("the harbour placed whole"), static_cast<int32>(Served.Size()), static_cast<int32>(Elements.Size()));
	int32 Marks = 0, MarksRead = 0, RecordCases = 0, Rows = 0, Failed = 0;
	for (const OWJsonValue& Case : RdGet(Fixture, "cases").Items())
	{
		const FString Name = Str(RdText(RdGet(Case, "name")));
		const OWJsonValue& Want = RdGet(Case, "want");
		if (RdText(RdGet(Case, "kind")) == "mark")
		{
			++Marks;
			const std::string Id = RdText(RdGet(Case, "element"));
			FCall Call(*this, UOWRecords::StaticClass(), TEXT("RecordMarkOf"));
			Call.SetWorld(World);
			Call.SetString(TEXT("ElementId"), Str(Id));
			Call.Invoke();
			const bool bMark = Call.ReturnBool();
			MarksRead += bMark ? 1 : 0;
			const OWJsonValue Got = RdMarkJson(bMark, Call.OutAs<FOWRecordMark>(TEXT("Mark"), TEXT("FOWRecordMark")));
			OWJsonValue Core = OWJsonValue::Null();
			for (const OWJsonValue& E : Served.Items())
			{
				if (RdText(RdGet(E, "id")) != Id) continue;
				if (const std::optional<OnlyWorlds::OWRecordMark> M = OnlyWorlds::OWRecord::MarkOf(E)) Core = M->ToJson();
			}
			if (!RdEqual(Got, Core) || !RdEqual(Got, Want))
			{
				++Failed;
				AddError(FString::Printf(TEXT("%s: the node %s, the core %s, the fixture %s"), *Name, *RdShow(Got), *RdShow(Core), *RdShow(Want)));
			}
			continue;
		}
		++RecordCases;
		const FString Character = Str(RdText(RdGet(Case, "character")));
		TArray<FOWCharacterRecord> FromWorld, FromJson;
		FString Reason, JsonReason;
		const bool bWorld = RdCallRecords(*this, World, Character, FromWorld, Reason);
		const bool bJson = RdCallRecordsJson(*this, ElementsJson, Character, FromJson, JsonReason);
		Rows += FromWorld.Num();
		const OWJsonValue GotWorld = RdRecordsJson(FromWorld);
		const OWJsonValue GotJson = RdRecordsJson(FromJson);
		const OWJsonValue CoreWorld = OnlyWorlds::OWRecord::RecordsOf(Utf8(Character), Served).ToJson();
		const OWJsonValue CoreJson = OnlyWorlds::OWRecord::RecordsOf(Utf8(Character), Elements).ToJson();
		if (!bWorld || !bJson || !RdEqual(GotWorld, CoreWorld) || !RdEqual(GotJson, CoreJson) || !RdEqual(GotWorld, Want) || !RdEqual(GotJson, Want))
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: RecordsOf %s (%s), RecordsOfJson %s (%s), the core %s, the fixture %s"), *Name, *RdShow(GotWorld), *Reason,
				*RdShow(GotJson), *JsonReason, *RdShow(CoreWorld), *RdShow(Want)));
		}
	}
	TestEqual(TEXT("cases failed"), Failed, 0);
	TestEqual(TEXT("34 mark cases"), Marks, 34);
	TestEqual(TEXT("10 marks read"), MarksRead, 10);
	TestEqual(TEXT("13 records cases"), RecordCases, 13);
	TestTrue(TEXT("records read"), Rows > 0);

	// The caller's mistakes.
	TArray<FOWCharacterRecord> Nothing;
	FString Reason;
	TestFalse(TEXT("no world: refused"), RdCallRecords(*this, nullptr, TEXT("c"), Nothing, Reason));
	TestEqual(TEXT("no world: named"), Reason, FString(TEXT("no world")));
	TestFalse(TEXT("not JSON: refused"), RdCallRecordsJson(*this, TEXT("[{"), TEXT("c"), Nothing, Reason));
	TestTrue(TEXT("not JSON: named, got ") + Reason, Reason.StartsWith(TEXT("elements: ")));
	TestFalse(TEXT("not a list: refused"), RdCallRecordsJson(*this, TEXT("{}"), TEXT("c"), Nothing, Reason));
	TestEqual(TEXT("not a list: the core's words"), Reason, Str(OnlyWorlds::OWRecord::RecordsOf("c", OWJsonValue::Object()).error));
	FCall NoMark(*this, UOWRecords::StaticClass(), TEXT("RecordMarkOf"));
	NoMark.SetWorld(World);
	NoMark.SetString(TEXT("ElementId"), TEXT("no-such-id"));
	NoMark.Invoke();
	TestFalse(TEXT("an id the world does not hold: no mark"), NoMark.ReturnBool());
	AddInfo(FString::Printf(TEXT("record fixture: %d mark cases (%d read), %d records cases (%d rows), %d failed"), Marks, MarksRead, RecordCases, Rows, Failed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWReadersPresentationTest, "OnlyWorlds.Readers.Presentation", OWTestFlags)

bool FOWReadersPresentationTest::RunTest(const FString& Parameters)
{
	std::vector<std::string> Words = OnlyWorlds::OWPresentation::Types();
	Words.push_back("Character");
	Words.push_back("widget");
	Words.push_back("");
	int32 Same = 0;
	for (const std::string& W : Words)
	{
		FCall Group(*this, UOWPresentation::StaticClass(), TEXT("GroupOf"));
		Group.SetString(TEXT("Type"), Str(W));
		Group.Invoke();
		FCall Icon(*this, UOWPresentation::StaticClass(), TEXT("IconOf"));
		Icon.SetString(TEXT("Type"), Str(W));
		Icon.Invoke();
		const FString G = Group.Out<FStrProperty>(TEXT("ReturnValue"));
		const FString I = Icon.Out<FStrProperty>(TEXT("ReturnValue"));
		if (G == Str(OnlyWorlds::OWPresentation::GroupOf(W)) && I == Str(OnlyWorlds::OWPresentation::IconOf(W))) ++Same;
		else AddError(FString::Printf(TEXT("%s: the node %s and %s, the core %s and %s"), *Str(W), *G, *I,
			*Str(OnlyWorlds::OWPresentation::GroupOf(W)), *Str(OnlyWorlds::OWPresentation::IconOf(W))));
	}
	TestEqual(TEXT("every word, the core's"), Same, static_cast<int32>(Words.size()));
	TestEqual(TEXT("the 22 types"), static_cast<int32>(OnlyWorlds::OWPresentation::Types().size()), 22);
	FCall Order(*this, UOWPresentation::StaticClass(), TEXT("GroupOrder"));
	Order.Invoke();
	TArray<FString> Want;
	for (const std::string& W : OnlyWorlds::OWPresentation::Order()) Want.Add(Str(W));
	TestEqual(TEXT("GroupOrder, the core's"), FString::Join(Order.OutAs<TArray<FString>>(TEXT("ReturnValue"), TEXT("TArray<FString>")), TEXT(" ")),
		FString::Join(Want, TEXT(" ")));
	TestEqual(TEXT("GroupOrder, the sidecar's four"), Want.Num(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWReadersSikeliaTest, "OnlyWorlds.Readers.Sikelia", OWTestFlags)

bool FOWReadersSikeliaTest::RunTest(const FString& Parameters)
{
	if (!OWTestPaths::WorldGiven(*this, TEXT("OW_SIKELIA"))) return true;
	UOWWorld* World = OWTestPaths::OpenWorld(*this, OWTestPaths::Sikelia(), TEXT("OW_SIKELIA"));
	if (!World) return false;
	// The graph through UOWGraph for the owner, then the two nodes on it, against the core on the core's own graph.
	FOWLensReader Owner;
	Owner.Rung = EOWLensRung::Owner;
	FOWWorldGraph Graph;
	FString Reason;
	if (!TestTrue(TEXT("Sikelia's graph: ") + Reason, UOWGraph::Read(World, Owner, FOWGraphOptions(), Graph, Reason))) return false;
	OWJsonValue Snapshot = OWJsonValue::Object();
	Snapshot.Set("elements", RdServed(World));
	if (const OWJsonValue* Now = World->Native()->info.Find("time_current")) Snapshot.Set("time_current", *Now);
	const OnlyWorlds::OWWorldGraph CoreGraph = OnlyWorlds::OWGraph::WorldGraph(Snapshot, RdParse(R"({"rung": "owner"})"));
	FOWWorldLanding Landing;
	TestTrue(TEXT("LandingOf"), RdCallLanding(*this, Graph, FOWLandingOptions(), Landing, Reason));
	TestTrue(TEXT("Sikelia's landing, the core's"), RdEqual(RdLandingJson(true, Reason, Landing), OnlyWorlds::OWLanding::LandingOf(CoreGraph).ToJson()));
	FOWMostLinked Most;
	TestTrue(TEXT("MostLinkedOf"), RdCallMostLinked(*this, Graph, true, 5, Most, Reason));
	OnlyWorlds::OWMostLinkedOptions Five;
	Five.per_type = 5;
	TestTrue(TEXT("Sikelia's most linked, the core's"), RdEqual(RdMostLinkedJson(true, Reason, Most), OnlyWorlds::OWLanding::MostLinkedOf(CoreGraph, Five).ToJson()));

	// Every Character's and Location's name, found in every element's description, against the core.
	bool bMade = false;
	UOWNameFinder* Finder = RdMakeFromWorld(*this, World, { TEXT("character"), TEXT("location") }, EOWNameCase::Folded, {}, bMade);
	if (!TestTrue(TEXT("a finder of Sikelia's Characters and Locations"), bMade && Finder != nullptr)) return false;
	const OWJsonValue All = RdServed(World);
	OWJsonValue Named = OWJsonValue::Array();
	for (const OWJsonValue& E : All.Items())
	{
		const std::string T = RdText(RdGet(E, "type"));
		if (T == "character" || T == "location") Named.Push(E);
	}
	const OnlyWorlds::OWNameFinder Core = OnlyWorlds::OWNameFinder::Of(Named, OnlyWorlds::OWNameCase::Folded);
	int32 Texts = 0, Found = 0, Differ = 0;
	for (const OWJsonValue& E : All.Items())
	{
		const std::string Text = RdText(RdGet(E, "description"));
		if (Text.empty()) continue;
		++Texts;
		const TArray<FOWNameFound> Got = RdFind(*this, Finder, Str(Text), false);
		Found += Got.Num();
		if (RdFoundLine(Got) != RdCoreFoundLine(Text, Core.Find(Text), Named))
		{
			if (++Differ <= 3) AddError(FString::Printf(TEXT("%s: the node [%s], the core [%s]"), *Str(RdText(RdGet(E, "id"))), *RdFoundLine(Got),
				*RdCoreFoundLine(Text, Core.Find(Text), Named)));
		}
	}
	TestEqual(TEXT("descriptions where the node and the core differ"), Differ, 0);
	TestTrue(TEXT("names found in Sikelia's prose"), Found > 0);
	AddInfo(FString::Printf(TEXT("Sikelia: %d nodes, %d clusters; %d types most linked; %d descriptions read, %d names found"), Graph.Nodes.Num(),
		Landing.Clusters.Num(), Most.ByType.Num(), Texts, Found));
	return true;
}

#endif  // WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS
