// The last readers the core held with no Blueprint call: an element read over the API placed in a held world
// (UOWWorldCache::UpsertElement, RemoveElement), the strand over an opened world (UOWStrand::StrandOf), the lens
// profile's extras (UOWLens::CheckKeys, FieldsOf, PublicFieldsOf), report threads (UOWReports), and the charter's design
// parts and a Domain's sentence (UOWCharter::DesignPartsOf, FirstLine). Each node is called as a graph calls it
// (OWBlueprintCall.h's FCall: found by name, its flags asserted, its pins set and read through reflection), its answer
// held to the core's own call on the same input and to the profile fixture's want.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#include "OWCharter.h"
#include "OWCharterLibrary.h"
#include "OWClientNodes.h"
#include "OWConvert.h"
#include "OWJson.h"
#include "OWLens.h"
#include "OWLensLibrary.h"
#include "OWReport.h"
#include "OWReportLibrary.h"
#include "OWStrand.h"
#include "OWStrandLibrary.h"
#include "OWSyncNodes.h"
#include "OWWorld.h"
#include "OWWorldCache.h"
#include "OWWorldCacheObject.h"
#include "OWWorldObject.h"
#include "OWBlueprintCall.h"
#include "OWFakeTransport.h"
#include "OWTestPaths.h"

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWLastReadersTest
{
	using OnlyWorlds::OWJsonValue;
	using OWBlueprintTest::FCall;
	using OWConvert::Str;
	using OWConvert::Utf8;

	constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	std::string Text(const OWJsonValue* V) { return V && V->IsString() ? V->Text() : std::string(); }

	OWJsonValue Parse(const std::string& S)
	{
		OnlyWorlds::OWJsonParseResult R = OnlyWorlds::OWJson::Parse(std::string_view(S));
		return R.ok ? R.value : OWJsonValue();
	}

	FString JsonText(const OWJsonValue& V) { return Str(OnlyWorlds::OWJson::Stringify(V, /*keep_number_text=*/true)); }
	FString Shown(const OWJsonValue& V) { return Str(OnlyWorlds::OWJson::Stringify(V, true)); }

	// Equal as JSON values: an object's keys in any order, a number by its value.
	bool Same(const OWJsonValue& A, const OWJsonValue& B)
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
				if (!Same(A.Items()[I], B.Items()[I])) return false;
			}
			return true;
		case OWJsonValue::Kind::Object:
			if (A.Size() != B.Size()) return false;
			for (size_t I = 0; I < A.Size(); ++I)
			{
				const OWJsonValue* Other = B.Find(A.Keys()[I]);
				if (!Other || !Same(A.Items()[I], *Other)) return false;
			}
			return true;
		}
		return false;
	}

	bool Fixture(FAutomationTestBase& Test, const TCHAR* Rel, OWJsonValue& Out)
	{
		const FString Path = OWTestPaths::InRepo(Rel);
		if (OWTestPaths::ReadJson(Path, Out)) return true;
		Test.AddError(FString::Printf(TEXT("the fixture %s does not read"), *Path));
		return false;
	}

	// A fixture's world placed in a UOWWorld in memory: its elements, each in its type's folder, the hidden mark on each
	// body its hidden list names (a folder's one mark), and world.json's id, name and x_strand. nullptr and why for a
	// world a folder cannot hold.
	UOWWorld* Place(const OWJsonValue& Fixture, FString& Why)
	{
		std::set<std::string> Hidden;
		if (const OWJsonValue* H = Fixture.Find("hidden"); H && H->IsArray())
		{
			for (const OWJsonValue& Id : H->Items())
			{
				if (Id.IsString()) Hidden.insert(Id.Text());
			}
		}
		const OWJsonValue* Elements = Fixture.Find("elements");
		if (!Elements || !Elements->IsArray())
		{
			Why = TEXT("no elements list");
			return nullptr;
		}
		auto Native = std::make_unique<OnlyWorlds::OWWorld>();
		Native->info = OWJsonValue::Object();
		Native->info.Set("id", OWJsonValue::String(Fixture.Find("id") ? Text(Fixture.Find("id")) : "019a3b10-0000-7000-8000-00000000f000"));
		if (const OWJsonValue* Name = Fixture.Find("name")) Native->info.Set("name", *Name);
		if (const OWJsonValue* Mark = Fixture.Find(OnlyWorlds::OWStrand::Mark)) Native->info.Set(OnlyWorlds::OWStrand::Mark, *Mark);
		for (const OWJsonValue& E : Elements->Items())
		{
			if (!E.IsObject())
			{
				Why = TEXT("an element that is not an object");
				return nullptr;
			}
			OWJsonValue B = E;
			if (Hidden.count(Text(B.Find("id")))) B.Set("hidden", OWJsonValue::Bool(true));
			Native->Add(Text(B.Find("type")), std::move(B));
		}
		UOWWorld* World = NewObject<UOWWorld>(GetTransientPackage());
		World->SetNative(std::move(Native));
		return World;
	}

	// A fixture's reader as the struct: rung, character, whole, known_of; an owner's `as` as bOwnerCounts.
	bool ReaderOf(const OWJsonValue& R, FOWLensReader& Out, FString& Why)
	{
		if (!R.IsObject())
		{
			Why = TEXT("a reader that is not an object");
			return false;
		}
		const std::string Rung = Text(R.Find("rung"));
		if (const OWJsonValue* As = R.Find("as"); As && !As->IsNull())
		{
			if (Rung != "owner" || !As->IsObject() || !ReaderOf(*As, Out, Why)) return false;
			Out.bOwnerCounts = true;
			return true;
		}
		if (Rung == "owner") Out.Rung = EOWLensRung::Owner;
		else if (Rung == "co-builder") Out.Rung = EOWLensRung::CoBuilder;
		else if (Rung == "contributor") Out.Rung = EOWLensRung::Contributor;
		else if (Rung == "guest") Out.Rung = EOWLensRung::Guest;
		else if (Rung == "public") Out.Rung = EOWLensRung::Public;
		else
		{
			Why = TEXT("a rung outside the five");
			return false;
		}
		Out.Character = Str(Text(R.Find("character")));
		for (const char* Key : { "whole", "known_of" })
		{
			const OWJsonValue* L = R.Find(Key);
			if (!L || L->IsNull()) continue;
			if (!L->IsArray())
			{
				Why = TEXT("a list that is not a list");
				return false;
			}
			TArray<FString>& Into = std::string(Key) == "whole" ? Out.Whole : Out.KnownOf;
			for (const OWJsonValue& Id : L->Items()) Into.Add(Str(Text(&Id)));
		}
		return true;
	}

	// The fixture's world as the core takes it: elements, hidden, open and the mark, as given.
	OWJsonValue CoreWorld(const OWJsonValue& Fixture)
	{
		OWJsonValue W = OWJsonValue::Object();
		for (const char* Key : { "elements", "hidden", "open", OnlyWorlds::OWStrand::Mark })
		{
			if (const OWJsonValue* V = Fixture.Find(Key)) W.Set(Key, *V);
		}
		return W;
	}

	bool OpenOf(const OWJsonValue& Fixture)
	{
		const OWJsonValue* O = Fixture.Find("open");
		return O && O->IsBool() && O->AsBool();
	}

	// -- the strand's answer in the profile's shape ----------------------------------------------------------------------

	OWJsonValue SlotJson(bool bHas, const FOWStrandSlot& S)
	{
		if (!bHas) return OWJsonValue::Null();
		OWJsonValue O = OWJsonValue::Object();
		O.Set("id", OWJsonValue::String(Utf8(S.Id)));
		O.Set("type", OWJsonValue::String(Utf8(S.Type)));
		O.Set("name", OWJsonValue::String(Utf8(S.Name)));
		return O;
	}

	OWJsonValue StrandJson(const FOWWorldStrand& S)
	{
		OWJsonValue O = OWJsonValue::Object();
		O.Set("narrative", SlotJson(S.bHasNarrative, S.Narrative));
		O.Set("event", SlotJson(S.bHasEvent, S.Event));
		O.Set("location", SlotJson(S.bHasLocation, S.Location));
		O.Set("character", SlotJson(S.bHasCharacter, S.Character));
		O.Set("now", SlotJson(S.bHasNow, S.Now));
		O.Set("same", S.bHasSame ? OWJsonValue::Bool(S.bSame) : OWJsonValue::Null());
		if (S.bHasTies)
		{
			OWJsonValue List = OWJsonValue::Array();
			for (const FOWStrandTie& Tie : S.Ties)
			{
				OWJsonValue Entry = OWJsonValue::Object();
				Entry.Set("from", OWJsonValue::String(Utf8(Tie.From)));
				Entry.Set("field", OWJsonValue::String(Utf8(Tie.Field)));
				Entry.Set("to", OWJsonValue::String(Utf8(Tie.To)));
				List.Push(std::move(Entry));
			}
			O.Set("ties", std::move(List));
		}
		return O;
	}

	// -- report threads in the fixture's shape ----------------------------------------------------------------------------

	OWJsonValue ThreadsJson(const FOWReportThreads& T)
	{
		OWJsonValue Parents = OWJsonValue::Object();
		for (const FOWReportParent& P : T.Parents) Parents.Set(Utf8(P.Report), OWJsonValue::String(Utf8(P.Kind)));
		OWJsonValue Groups = OWJsonValue::Array();
		for (const FOWReportGroup& G : T.Groups)
		{
			OWJsonValue O = OWJsonValue::Object();
			O.Set("parent", OWJsonValue::String(Utf8(G.Parent)));
			O.Set("kind", OWJsonValue::String(Utf8(G.Kind)));
			OWJsonValue Reports = OWJsonValue::Array();
			for (const FString& R : G.Reports) Reports.Push(OWJsonValue::String(Utf8(R)));
			O.Set("reports", std::move(Reports));
			Groups.Push(std::move(O));
		}
		OWJsonValue Lints = OWJsonValue::Array();
		for (const FOWReportLint& L : T.Lints)
		{
			OWJsonValue O = OWJsonValue::Object();
			O.Set("kind", OWJsonValue::String(Utf8(L.Kind)));
			O.Set("report", OWJsonValue::String(Utf8(L.Report)));
			Lints.Push(std::move(O));
		}
		OWJsonValue Out = OWJsonValue::Object();
		Out.Set("parents", std::move(Parents));
		Out.Set("groups", std::move(Groups));
		Out.Set("lints", std::move(Lints));
		return Out;
	}

	// A list's items as sorted texts: the profile rules no order between groups, nor between lints.
	std::vector<std::string> SortedTexts(const OWJsonValue* List)
	{
		std::vector<std::string> Out;
		if (List && List->IsArray())
		{
			for (const OWJsonValue& V : List->Items()) Out.push_back(OnlyWorlds::OWJson::Stringify(V, true));
		}
		std::sort(Out.begin(), Out.end());
		return Out;
	}

	// The fixture's want against a threads answer: parents by key, groups and lints as sets.
	bool SameThreads(const OWJsonValue& Got, const OWJsonValue& Want)
	{
		const OWJsonValue* GP = Got.Find("parents");
		const OWJsonValue* WP = Want.Find("parents");
		if (!GP || !WP || !Same(*GP, *WP)) return false;
		return SortedTexts(Got.Find("groups")) == SortedTexts(Want.Find("groups"))
			&& SortedTexts(Got.Find("lints")) == SortedTexts(Want.Find("lints"));
	}
}

// -- row 32: an element read over the API placed in a held world ---------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLastReadersCacheUpsertTest, "OnlyWorlds.Readers.CacheUpsert", OWLastReadersTest::Flags)
bool FOWLastReadersCacheUpsertTest::RunTest(const FString& Parameters)
{
	using namespace OWLastReadersTest;
	FOWClientConfig Config;
	Config.ApiKey = TEXT("ow_w_test");
	Config.ApiPin = TEXT("1234");
	Config.BaseUrl = TEXT("http://keel.test/api/v2");
	TStrongObjectPtr<UOWWorldCache> Cache(UOWWorldCache::MakeWorldCache(Config, TEXT("w-1"), TEXT("Moor"), false));
	OnlyWorlds::OWWorldCache Twin("w-1", "Moor", false);

	auto Upsert = [this, &Cache](const FString& Type, const FString& Json, FString& Reason)
	{
		FCall Call(*this, UOWWorldCache::StaticClass(), TEXT("UpsertElement"), Cache.Get(), /*bPure=*/false);
		Call.SetString(TEXT("Type"), Type);
		Call.SetString(TEXT("ElementJson"), Json);
		Call.Invoke();
		Reason = Call.Out<FStrProperty>(TEXT("Reason"));
		return Call.ReturnBool();
	};
	auto Remove = [this, &Cache](const FString& Id)
	{
		FCall Call(*this, UOWWorldCache::StaticClass(), TEXT("RemoveElement"), Cache.Get(), /*bPure=*/false);
		Call.SetString(TEXT("Id"), Id);
		Call.Invoke();
		return Call.ReturnBool();
	};
	auto HeldInWorld = [&Cache](const char* Id)
	{
		const UOWWorld* World = Cache->GetHeldWorld();
		OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
		return Native && Native->Get(Id) != nullptr;
	};

	// A read's body, held as the core holds it: the body as served, each number as spelled; the held world shows it.
	const char* const Mara = R"({"id": "c1", "type": "character", "name": "Mara", "level": 2.50, "location": "l1"})";
	FString Reason;
	TestTrue(TEXT("UpsertElement: held"), Upsert(TEXT("character"), Str(std::string(Mara)), Reason));
	TestEqual(TEXT("UpsertElement: no reason"), Reason, FString());
	TestTrue(TEXT("the core's twin holds it"), Twin.Upsert("character", Parse(Mara)));
	TestEqual(TEXT("one element"), Cache->GetElementCount(), static_cast<int32>(Twin.Count()));
	TestEqual(TEXT("its body as the core holds it"), Cache->GetElementJson(TEXT("c1")),
		Shown(Twin.Get("c1")->body));
	TestEqual(TEXT("its type"), Cache->GetElementType(TEXT("c1")), FString(TEXT("character")));
	TestTrue(TEXT("the held world shows it"), HeldInWorld("c1"));

	// The same id again as another type: replaced in its place, moved with its type, as the core does.
	const char* const Moved = R"({"id": "c1", "type": "location", "name": "Mara's Rest"})";
	TestTrue(TEXT("UpsertElement again: held"), Upsert(TEXT("location"), Str(std::string(Moved)), Reason));
	Twin.Upsert("location", Parse(Moved));
	TestEqual(TEXT("still one element"), Cache->GetElementCount(), 1);
	TestEqual(TEXT("moved with its type"), Cache->GetElementType(TEXT("c1")), Str(Twin.Get("c1")->type));
	TestEqual(TEXT("the new body"), Cache->GetElementJson(TEXT("c1")), Shown(Twin.Get("c1")->body));
	TestEqual(TEXT("GetElementIds of location"), Cache->GetElementIds(TEXT("location")).Num(), 1);

	// Refusals: nothing held, and why.
	TestFalse(TEXT("text that is not JSON"), Upsert(TEXT("character"), TEXT("{nope"), Reason));
	TestTrue(TEXT("its reason, got ") + Reason, Reason.StartsWith(TEXT("element: ")));
	TestFalse(TEXT("a list"), Upsert(TEXT("character"), TEXT("[1]"), Reason));
	TestFalse(TEXT("no id"), Upsert(TEXT("character"), TEXT(R"({"name": "x"})"), Reason));
	TestFalse(TEXT("an empty id"), Upsert(TEXT("character"), TEXT(R"({"id": ""})"), Reason));
	TestFalse(TEXT("no type"), Upsert(TEXT(""), Str(std::string(Mara)), Reason));
	TestEqual(TEXT("no type: its reason"), Reason, FString(TEXT("no type")));
	TestEqual(TEXT("nothing held by a refusal"), Cache->GetElementCount(), 1);

	// A sync in flight: refused, and held after it answered.
	{
		auto Fake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		Fake->bLater = true;
		Cache->SetTransport(Fake);
		UOWSyncWorld* Sync = UOWSyncWorld::SyncWorld(Cache.Get());
		Sync->Activate();
		TestTrue(TEXT("syncing"), Cache->IsSyncing());
		TestFalse(TEXT("UpsertElement during a sync"), Upsert(TEXT("character"), Str(std::string(Mara)), Reason));
		TestTrue(TEXT("its reason names the sync, got ") + Reason, Reason.Contains(TEXT("sync")));
		TestFalse(TEXT("RemoveElement during a sync"), Remove(TEXT("c1")));
		Sync->Stop();
		TestFalse(TEXT("the sync stopped"), Cache->IsSyncing());
		TestTrue(TEXT("UpsertElement after"), Upsert(TEXT("character"), Str(std::string(Mara)), Reason));
		Twin.Upsert("character", Parse(Mara));
		TestEqual(TEXT("after: as the core holds it"), Cache->GetElementJson(TEXT("c1")), Shown(Twin.Get("c1")->body));
	}

	// RemoveElement: let go, the held world shows it gone; a second time, false.
	TestTrue(TEXT("RemoveElement"), Remove(TEXT("c1")));
	TestEqual(TEXT("none held"), Cache->GetElementCount(), 0);
	TestFalse(TEXT("the held world shows it gone"), HeldInWorld("c1"));
	TestFalse(TEXT("RemoveElement again"), Remove(TEXT("c1")));
	return true;
}

// -- row 25: the strand over an opened world -----------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLastReadersStrandTest, "OnlyWorlds.Readers.Strand", OWLastReadersTest::Flags)
bool FOWLastReadersStrandTest::RunTest(const FString& Parameters)
{
	using namespace OWLastReadersTest;
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/strand.fixture.json"), Fx)) return false;
	const OWJsonValue* Worlds = Fx.Find("worlds");
	const OWJsonValue* Cases = Fx.Find("cases");
	if (!TestTrue(TEXT("worlds and cases"), Worlds && Cases && Cases->IsArray())) return false;

	int32 Run = 0, Failed = 0;
	for (const OWJsonValue& Case : Cases->Items())
	{
		const FString Name = Str(Text(Case.Find("name")));
		const OWJsonValue* W = Worlds->Find(Text(Case.Find("world")));
		const OWJsonValue* Readers = W ? W->Find("readers") : nullptr;
		const OWJsonValue* R = Readers ? Readers->Find(Text(Case.Find("reader"))) : nullptr;
		const OWJsonValue* Want = Case.Find("want");
		FString Why;
		FOWLensReader Reader;
		TStrongObjectPtr<UOWWorld> World(W ? Place(*W, Why) : nullptr);
		if (!World || !R || !Want || !ReaderOf(*R, Reader, Why))
		{
			AddError(Name + TEXT(": the case does not set up: ") + Why);
			++Failed;
			continue;
		}
		++Run;
		FCall Call(*this, UOWStrand::StaticClass(), TEXT("StrandOf"));
		Call.SetWorld(World.Get());
		Call.SetAs<FOWLensReader>(TEXT("Reader"), TEXT("FOWLensReader"), Reader);
		Call.SetBool(TEXT("bOpen"), OpenOf(*W));
		Call.Invoke();
		const bool bOk = Call.ReturnBool();
		const FOWWorldStrand Got = Call.OutAs<FOWWorldStrand>(TEXT("Strand"), TEXT("FOWWorldStrand"));
		const OWJsonValue GotJson = StrandJson(Got);
		const OnlyWorlds::OWWorldStrand Core = OnlyWorlds::OWStrand::StrandOf(CoreWorld(*W), *R);
		const OWJsonValue CoreJson = Core.ToJson();
		if (!bOk || !Same(GotJson, CoreJson) || !Same(GotJson, *Want))
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: the node %s (%s), the core %s, the want %s"), *Name, *Shown(GotJson),
				*Call.Out<FStrProperty>(TEXT("Reason")), *Shown(CoreJson), *Shown(*Want)));
		}
	}
	AddInfo(FString::Printf(TEXT("strand fixture: %d cases through StrandOf, %d failed"), Run, Failed));
	TestTrue(TEXT("every case read"), Run == static_cast<int32>(Cases->Size()));

	// No world: refused by name.
	FCall Call(*this, UOWStrand::StaticClass(), TEXT("StrandOf"));
	Call.SetWorld(nullptr);
	Call.Invoke();
	TestFalse(TEXT("no world: false"), Call.ReturnBool());
	TestEqual(TEXT("no world: its reason"), Call.Out<FStrProperty>(TEXT("Reason")), FString(TEXT("no world")));
	return true;
}

// -- row 31: the lens profile's extras ------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLastReadersLensExtrasTest, "OnlyWorlds.Readers.LensExtras", OWLastReadersTest::Flags)
bool FOWLastReadersLensExtrasTest::RunTest(const FString& Parameters)
{
	using namespace OWLastReadersTest;
	namespace LensCore = OnlyWorlds::OWLens;
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/lens.fixture.json"), Fx)) return false;
	const OWJsonValue* Cases = Fx.Find("cases");
	if (!TestTrue(TEXT("cases"), Cases && Cases->IsArray())) return false;

	// CheckKeys: each keys case, its recipe as JSON text, against the core and the want.
	int32 Run = 0, Failed = 0;
	for (const OWJsonValue& Case : Cases->Items())
	{
		if (Text(Case.Find("kind")) != "keys") continue;
		++Run;
		const FString Name = Str(Text(Case.Find("name")));
		const OWJsonValue* Recipe = Case.Find("x_lens");
		const OWJsonValue* Bad = Case.Find("bad");
		const FString WantKey = Bad && Bad->IsString() ? Str(Bad->Text()) : FString();
		const std::optional<std::string> Core = LensCore::CheckKeys(Recipe);
		FCall Call(*this, UOWLens::StaticClass(), TEXT("CheckKeys"));
		Call.SetString(TEXT("RecipeJson"), Recipe ? JsonText(*Recipe) : FString());
		Call.Invoke();
		const bool bLegal = Call.ReturnBool();
		const FString Key = Call.Out<FStrProperty>(TEXT("Key"));
		const FString Reason = Call.Out<FStrProperty>(TEXT("Reason"));
		if (bLegal != !Core.has_value() || Key != (Core ? Str(*Core) : FString()) || Key != WantKey || !Reason.IsEmpty())
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: the node %s key '%s' (%s), the core '%s', the want '%s'"), *Name,
				bLegal ? TEXT("legal") : TEXT("refused"), *Key, *Reason, Core ? *Str(*Core) : TEXT("legal"), *WantKey));
		}
	}
	AddInfo(FString::Printf(TEXT("lens fixture: %d keys cases through CheckKeys, %d failed"), Run, Failed));
	TestEqual(TEXT("the 25 keys cases"), Run, 25);
	{
		FCall Call(*this, UOWLens::StaticClass(), TEXT("CheckKeys"));
		Call.SetString(TEXT("RecipeJson"), TEXT("{nope"));
		Call.Invoke();
		TestFalse(TEXT("CheckKeys: text that is not JSON"), Call.ReturnBool());
		TestEqual(TEXT("CheckKeys: no key for it"), Call.Out<FStrProperty>(TEXT("Key")), FString());
		TestTrue(TEXT("CheckKeys: its reason"), Call.Out<FStrProperty>(TEXT("Reason")).StartsWith(TEXT("recipe: ")));
	}

	// FieldsOf and PublicFieldsOf: the 22 types and two words that are none, against the core.
	std::vector<std::string> Words = LensCore::TypeOrder();
	TestEqual(TEXT("the 22 types"), static_cast<int32>(Words.size()), 22);
	Words.push_back("Character");
	Words.push_back("nope");
	int32 Fields = 0;
	for (const std::string& Word : Words)
	{
		const FString Type = Str(Word);
		const std::vector<LensCore::OWLensField> Core = LensCore::FieldsOf(Word);
		FCall Call(*this, UOWLens::StaticClass(), TEXT("FieldsOf"));
		Call.SetString(TEXT("Type"), Type);
		Call.Invoke();
		const FArrayProperty* Ret = CastField<FArrayProperty>(Call.Return());
		const TArray<FOWLensField>* Got = Ret ? Ret->ContainerPtrToValuePtr<TArray<FOWLensField>>(Call.GetFrame()) : nullptr;
		if (!TestNotNull(TEXT("FieldsOf returns a list"), Got)) return false;
		bool bSame = Got->Num() == static_cast<int32>(Core.size());
		for (int32 I = 0; bSame && I < Got->Num(); ++I)
		{
			const FOWLensField& G = (*Got)[I];
			bSame = G.Name == Str(std::string(Core[I].name)) && static_cast<uint8>(G.Kind) == static_cast<uint8>(Core[I].kind)
				&& G.Target == Str(std::string(Core[I].target ? Core[I].target : ""));
		}
		TestTrue(TEXT("FieldsOf ") + Type + TEXT(": as the core lists them"), bSame);
		Fields += Got->Num();

		const std::vector<std::string>& CorePublic = LensCore::PublicFieldsOf(Word);
		FCall Pub(*this, UOWLens::StaticClass(), TEXT("PublicFieldsOf"));
		Pub.SetString(TEXT("Type"), Type);
		Pub.Invoke();
		const FArrayProperty* PRet = CastField<FArrayProperty>(Pub.Return());
		const TArray<FString>* PGot = PRet ? PRet->ContainerPtrToValuePtr<TArray<FString>>(Pub.GetFrame()) : nullptr;
		if (!TestNotNull(TEXT("PublicFieldsOf returns a list"), PGot)) return false;
		TArray<FString> Want;
		for (const std::string& F : CorePublic) Want.Add(Str(F));
		TestTrue(TEXT("PublicFieldsOf ") + Type + TEXT(": as the core lists them"), *PGot == Want);
	}
	TestTrue(TEXT("Character's fields read, a link among them"), UOWLens::FieldsOf(TEXT("character")).ContainsByPredicate(
		[](const FOWLensField& F) { return F.Name == TEXT("birthplace") && F.Kind == EOWLensFieldKind::Single && F.Target == TEXT("location"); }));
	TestEqual(TEXT("a word that is no type: no fields"), UOWLens::FieldsOf(TEXT("nope")).Num(), 0);
	AddInfo(FString::Printf(TEXT("FieldsOf: %d fields over %d words"), Fields, static_cast<int32>(Words.size())));
	return true;
}

// -- row 28: report threads -----------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLastReadersReportThreadsTest, "OnlyWorlds.Readers.ReportThreads", OWLastReadersTest::Flags)
bool FOWLastReadersReportThreadsTest::RunTest(const FString& Parameters)
{
	using namespace OWLastReadersTest;
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/report.fixture.json"), Fx)) return false;
	const OWJsonValue* Cases = Fx.Find("thread_cases");
	if (!TestTrue(TEXT("thread cases"), Cases && Cases->IsArray())) return false;

	int32 Run = 0, Failed = 0, Worlds = 0;
	for (const OWJsonValue& Case : Cases->Items())
	{
		const FString Name = Str(Text(Case.Find("name")));
		const OWJsonValue* List = Case.Find("narratives");
		const OWJsonValue* Want = Case.Find("want");
		if (!List || !Want)
		{
			AddError(Name + TEXT(": no narratives or no want"));
			continue;
		}
		++Run;
		std::vector<const OWJsonValue*> Given;
		if (List->IsArray())
		{
			for (const OWJsonValue& B : List->Items()) Given.push_back(&B);
		}
		const OWJsonValue Core = OnlyWorlds::OWReport::ThreadsOf(Given).ToJson();

		FCall Call(*this, UOWReports::StaticClass(), TEXT("ReportThreadsOfJson"));
		Call.SetString(TEXT("NarrativesJson"), JsonText(*List));
		Call.Invoke();
		const bool bOk = Call.ReturnBool();
		const OWJsonValue Got = ThreadsJson(Call.OutAs<FOWReportThreads>(TEXT("Threads"), TEXT("FOWReportThreads")));
		bool bGood = bOk && Same(Got, Core) && SameThreads(Got, *Want);

		// The same list as a world's elements, when a folder can hold it (each an object with its own id, once): the
		// world node over every element, as served.
		bool bWorld = List->IsArray();
		std::set<std::string> Ids;
		for (size_t I = 0; bWorld && I < List->Size(); ++I)
		{
			const OWJsonValue& B = List->Items()[I];
			const std::string Id = B.IsObject() ? Text(B.Find("id")) : std::string();
			bWorld = !Id.empty() && Ids.insert(Id).second && !Text(B.Find("type")).empty();
		}
		if (bWorld)
		{
			++Worlds;
			OWJsonValue Holder = OWJsonValue::Object();
			Holder.Set("elements", *List);
			FString Why;
			TStrongObjectPtr<UOWWorld> World(Place(Holder, Why));
			FCall Over(*this, UOWReports::StaticClass(), TEXT("ReportThreadsOf"));
			Over.SetWorld(World.Get());
			Over.Invoke();
			const OWJsonValue FromWorld = ThreadsJson(Over.OutAs<FOWReportThreads>(TEXT("Threads"), TEXT("FOWReportThreads")));
			if (!Over.ReturnBool() || !SameThreads(FromWorld, *Want))
			{
				bGood = false;
				AddError(FString::Printf(TEXT("%s: over a world %s"), *Name, *Shown(FromWorld)));
			}
		}
		if (!bGood)
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: the node %s, the core %s, the want %s"), *Name, *Shown(Got), *Shown(Core), *Shown(*Want)));
		}
	}
	AddInfo(FString::Printf(TEXT("report fixture: %d thread cases through ReportThreadsOfJson (%d also as a world), %d failed"),
		Run, Worlds, Failed));
	TestEqual(TEXT("every thread case"), Run, static_cast<int32>(Cases->Size()));
	{
		FCall Call(*this, UOWReports::StaticClass(), TEXT("ReportThreadsOfJson"));
		Call.SetString(TEXT("NarrativesJson"), TEXT("[nope"));
		Call.Invoke();
		TestFalse(TEXT("text that is not JSON"), Call.ReturnBool());
		TestTrue(TEXT("its reason"), Call.Out<FStrProperty>(TEXT("Reason")).StartsWith(TEXT("narratives: ")));
	}
	{
		FCall Call(*this, UOWReports::StaticClass(), TEXT("ReportThreadsOf"));
		Call.SetWorld(nullptr);
		Call.Invoke();
		TestFalse(TEXT("no world"), Call.ReturnBool());
	}
	return true;
}

// -- row 30: design parts, and a Domain's sentence -------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLastReadersDesignPartsTest, "OnlyWorlds.Readers.DesignParts", OWLastReadersTest::Flags)
bool FOWLastReadersDesignPartsTest::RunTest(const FString& Parameters)
{
	using namespace OWLastReadersTest;
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/charter.fixture.json"), Fx)) return false;
	const OWJsonValue* Cases = Fx.Find("design_cases");
	if (!TestTrue(TEXT("design cases"), Cases && Cases->IsArray())) return false;

	auto Sorted = [](const OWJsonValue& List)
	{
		std::vector<std::string> Out;
		if (List.IsArray())
		{
			for (const OWJsonValue& P : List.Items())
				Out.push_back(Text(P.Find("type")) + "|" + Text(P.Find("id")) + "|" + Text(P.Find("state")));
		}
		std::sort(Out.begin(), Out.end());
		return Out;
	};

	int32 Run = 0, Failed = 0, Parts = 0;
	for (const OWJsonValue& Case : Cases->Items())
	{
		const FString Name = Str(Text(Case.Find("name")));
		const OWJsonValue* W = Case.Find("world");
		const OWJsonValue* Readers = W ? W->Find("readers") : nullptr;
		const OWJsonValue* R = Readers ? Readers->Find(Text(Case.Find("reader"))) : nullptr;
		const OWJsonValue* Want = Case.Find("want");
		FString Why;
		FOWLensReader Reader;
		TStrongObjectPtr<UOWWorld> World(W ? Place(*W, Why) : nullptr);
		if (!World || !R || !Want || !ReaderOf(*R, Reader, Why))
		{
			AddError(Name + TEXT(": the case does not set up: ") + Why);
			++Failed;
			continue;
		}
		++Run;
		FCall Call(*this, UOWCharter::StaticClass(), TEXT("DesignPartsOf"));
		Call.SetWorld(World.Get());
		Call.SetAs<FOWLensReader>(TEXT("Reader"), TEXT("FOWLensReader"), Reader);
		Call.SetBool(TEXT("bOpen"), OpenOf(*W));
		Call.Invoke();
		const bool bOk = Call.ReturnBool();
		const TArray<FOWDesignPart> Got = Call.OutAs<TArray<FOWDesignPart>>(TEXT("Parts"), TEXT("TArray<FOWDesignPart>"));
		OWJsonValue GotJson = OWJsonValue::Array();
		for (const FOWDesignPart& P : Got)
		{
			OWJsonValue O = OWJsonValue::Object();
			O.Set("type", OWJsonValue::String(Utf8(P.Type)));
			O.Set("id", OWJsonValue::String(Utf8(P.Id)));
			O.Set("state", OWJsonValue::String(Utf8(P.State)));
			GotJson.Push(std::move(O));
		}
		OWJsonValue CoreJson = OWJsonValue::Array();
		for (const OnlyWorlds::OWDesignPart& P : OnlyWorlds::OWCharter::DesignPartsOf(CoreWorld(*W), *R))
		{
			OWJsonValue O = OWJsonValue::Object();
			O.Set("type", OWJsonValue::String(P.type));
			O.Set("id", OWJsonValue::String(P.id));
			O.Set("state", OWJsonValue::String(P.state));
			CoreJson.Push(std::move(O));
		}
		Parts += Got.Num();
		if (!bOk || !Same(GotJson, CoreJson) || Sorted(GotJson) != Sorted(*Want))
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: the node %s (%s), the core %s, the want %s"), *Name, *Shown(GotJson),
				*Call.Out<FStrProperty>(TEXT("Reason")), *Shown(CoreJson), *Shown(*Want)));
		}
	}
	AddInfo(FString::Printf(TEXT("charter fixture: %d design cases through DesignPartsOf (%d parts), %d failed"), Run, Parts, Failed));
	TestEqual(TEXT("every design case"), Run, static_cast<int32>(Cases->Size()));

	// FirstLine against the core, and two wants written here.
	const TCHAR* const Texts[] = { TEXT(""), TEXT("  The harbour's law.\nSecond line."), TEXT("\r\n  Lamps first.  \r\nThen ships."),
		TEXT("\x3000Wide space\x3000"), TEXT("One\rTwo"), TEXT("   "), TEXT("No break at all") };
	for (const TCHAR* T : Texts)
	{
		FCall Call(*this, UOWCharter::StaticClass(), TEXT("FirstLine"));
		Call.SetString(TEXT("Text"), FString(T));
		Call.Invoke();
		const FStrProperty* Ret = CastField<FStrProperty>(Call.Return());
		const FString Got = Ret ? *Ret->ContainerPtrToValuePtr<FString>(Call.GetFrame()) : FString(TEXT("<no return>"));
		TestEqual(FString::Printf(TEXT("FirstLine '%s'"), T), Got, Str(OnlyWorlds::OWCharter::FirstLine(Utf8(FString(T)))));
	}
	TestEqual(TEXT("FirstLine: the first line, trimmed"), UOWCharter::FirstLine(TEXT("  The harbour's law.\nSecond line.")),
		FString(TEXT("The harbour's law.")));
	TestEqual(TEXT("FirstLine: white space alone is nothing"), UOWCharter::FirstLine(TEXT("\x3000 \t")), FString());
	return true;
}

#endif
