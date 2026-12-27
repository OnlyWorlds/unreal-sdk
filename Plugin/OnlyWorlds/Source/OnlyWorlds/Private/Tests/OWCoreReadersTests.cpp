// The last public calls of the core with no Blueprint node: a proposal row read from its JSON text
// (UOWApiErrors::ProposalFromJson), a strand as served read into its slots (UOWStrand::ServedStrand), the held
// elements a list of ids or a link field names (UOWWorldCache::ResolveIds, ResolveLink) and a held world let go of
// (UOWWorldCache::ClearCache). Each node is called as a graph calls it (OWBlueprintCall.h's FCall: found by name, its
// flags asserted, its pins set and read through reflection), its answer held to the core's own call on the same input
// and, for the strand, to the profile fixture's want.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#include "OWApiError.h"
#include "OWClientNodes.h"
#include "OWClientShared.h"
#include "OWConvert.h"
#include "OWJson.h"
#include "OWProposal.h"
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

#include <memory>
#include <optional>
#include <string>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWCoreReadersTest
{
	using OnlyWorlds::OWJsonValue;
	using OWBlueprintTest::FCall;
	using OWConvert::Str;
	using OWConvert::Utf8;

	constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	std::string Text(const OWJsonValue* V) { return V && V->IsString() ? V->Text() : std::string(); }
	FString Shown(const OWJsonValue& V) { return Str(OnlyWorlds::OWJson::Stringify(V, /*keep_number_text=*/true)); }

	// The value of a JSON text, or null for text that is not JSON (what the nodes take such text as).
	OWJsonValue Parse(const std::string& S)
	{
		OnlyWorlds::OWJsonParseResult R = OnlyWorlds::OWJson::Parse(std::string_view(S));
		return R.ok ? R.value : OWJsonValue();
	}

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

	// -- the proposal ----------------------------------------------------------------------------------------------------

	struct FProposalCall
	{
		bool bOk = false;
		FOWProposal Proposal;
	};

	FProposalCall CallProposal(FAutomationTestBase& Test, const FString& Json)
	{
		FCall Call(Test, UOWApiErrors::StaticClass(), TEXT("ProposalFromJson"));
		Call.SetString(TEXT("Json"), Json);
		Call.Invoke();
		FProposalCall Out;
		Out.bOk = Call.ReturnBool();
		Out.Proposal = Call.OutAs<FOWProposal>(TEXT("Proposal"), TEXT("FOWProposal"));
		return Out;
	}

	FString TextOr(const std::optional<std::string>& V) { return V ? Str(*V) : FString(); }

	// Each field of the node's row against the core's row read from the same text: what differs, "" for none.
	FString ProposalDiff(const FOWProposal& Got, const OnlyWorlds::OWProposal& Want)
	{
		FString Out;
		auto Check = [&Out](const TCHAR* Field, const FString& A, const FString& B)
		{
			if (!A.Equals(B, ESearchCase::CaseSensitive)) Out += FString::Printf(TEXT(" %s: %s, the core %s;"), Field, *A, *B);
		};
		Check(TEXT("Kind"), Got.Kind, Str(Want.kind));
		Check(TEXT("bIsNewElement"), Got.bIsNewElement ? TEXT("true") : TEXT("false"), Want.IsNewElement() ? TEXT("true") : TEXT("false"));
		Check(TEXT("Id"), Got.Id, Str(Want.id));
		Check(TEXT("ElementType"), Got.ElementType, Str(Want.element_type));
		Check(TEXT("ElementId"), Got.ElementId, Str(Want.element_id));
		Check(TEXT("House"), Got.House, TextOr(Want.house));
		Check(TEXT("State"), Got.State, Str(Want.state));
		Check(TEXT("FieldsJson"), Got.FieldsJson, Want.fields.IsNull() ? FString() : Shown(Want.fields));
		FString Omitted;
		if (Want.omitted)
			for (const std::string& Name : *Want.omitted) Omitted += Str(Name) + TEXT(",");
		Check(TEXT("Omitted"), FString::Join(Got.Omitted, TEXT(",")) + (Got.Omitted.Num() ? TEXT(",") : TEXT("")), Omitted);
		Check(TEXT("BaseJson"), Got.BaseJson, Want.base.IsNull() ? FString() : Shown(Want.base));
		Check(TEXT("BaseSeq"), FString::Printf(TEXT("%lld"), Got.BaseSeq), FString::Printf(TEXT("%lld"), static_cast<long long>(Want.base_seq)));
		Check(TEXT("Evidence"), Got.Evidence, TextOr(Want.EvidenceText()));
		Check(TEXT("Expires"), Got.Expires, TextOr(Want.ExpiresText()));
		Check(TEXT("By"), Got.By, TextOr(Want.by));
		Check(TEXT("Via"), Got.Via, TextOr(Want.via));
		Check(TEXT("Client"), Got.Client, TextOr(Want.client));
		Check(TEXT("DecidedBy"), Got.DecidedBy, TextOr(Want.decided_by));
		Check(TEXT("DecidedAt"), Got.DecidedAt, TextOr(Want.decided_at));
		Check(TEXT("DeclineReason"), Got.DeclineReason, TextOr(Want.decline_reason));
		Check(TEXT("CreatedAt"), Got.CreatedAt, TextOr(Want.created_at));
		Check(TEXT("UpdatedAt"), Got.UpdatedAt, TextOr(Want.updated_at));
		Check(TEXT("Json"), Got.Json, Shown(Want.ToJson()));
		return Out;
	}

	// -- the strand ------------------------------------------------------------------------------------------------------

	OWJsonValue SlotJson(bool bHas, const FOWStrandSlot& S)
	{
		if (!bHas) return OWJsonValue::Null();
		OWJsonValue O = OWJsonValue::Object();
		O.Set("id", OWJsonValue::String(Utf8(S.Id)));
		O.Set("type", OWJsonValue::String(Utf8(S.Type)));
		O.Set("name", OWJsonValue::String(Utf8(S.Name)));
		return O;
	}

	// The node's strand in the profile's shape, as the core's OWWorldStrand::ToJson writes one.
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

	bool CallServed(FAutomationTestBase& Test, const FString& Json, FOWWorldStrand& Strand)
	{
		FCall Call(Test, UOWStrand::StaticClass(), TEXT("ServedStrand"));
		Call.SetString(TEXT("StrandJson"), Json);
		Call.Invoke();
		Strand = Call.OutAs<FOWWorldStrand>(TEXT("Strand"), TEXT("FOWWorldStrand"));
		return Call.ReturnBool();
	}

	// -- the held world --------------------------------------------------------------------------------------------------

	UOWWorldCache* MakeCache()
	{
		FOWClientConfig Config;
		Config.ApiKey = TEXT("ow_w_test");
		Config.ApiPin = TEXT("1234");
		Config.BaseUrl = TEXT("http://keel.test/api/v2");
		return UOWWorldCache::MakeWorldCache(Config, TEXT("w-1"), TEXT("Moor"), false);
	}

	// Bodies held both in the node's cache and in a core twin, in one order.
	const char* const Bodies[] = {
		R"({"id": "c1", "type": "character", "name": "Mara", "location": "l1", "abilities": ["a1", "gone", "a2"], "level": 2.50})",
		R"({"id": "l1", "type": "location", "name": "Harbour"})",
		R"({"id": "a1", "type": "ability", "name": "Sail"})",
		R"({"id": "a2", "type": "ability", "name": "Mend"})",
		R"({"id": "l2", "type": "location", "name": "Lighthouse"})",
	};

	void Fill(OnlyWorlds::OWWorldCache& Cache)
	{
		for (const char* B : Bodies)
		{
			const OWJsonValue Body = Parse(B);
			Cache.Upsert(Text(Body.Find("type")), Body);
		}
	}

	std::vector<std::string> IdsOf(const std::vector<const OnlyWorlds::OWCachedElement*>& Held)
	{
		std::vector<std::string> Out;
		for (const OnlyWorlds::OWCachedElement* E : Held) Out.push_back(E->id);
		return Out;
	}

	std::vector<std::string> IdsOf(const TArray<FString>& Ids)
	{
		std::vector<std::string> Out;
		for (const FString& Id : Ids) Out.push_back(Utf8(Id));
		return Out;
	}

	FString Listed(const std::vector<std::string>& Ids)
	{
		FString Out = TEXT("[");
		for (const std::string& Id : Ids) Out += Str(Id) + TEXT(" ");
		return Out.TrimEnd() + TEXT("]");
	}
}

// -- a proposal row read from its JSON text --------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWCoreReadersProposalTest, "OnlyWorlds.Readers.ProposalFromJson", OWCoreReadersTest::Flags)
bool FOWCoreReadersProposalTest::RunTest(const FString& Parameters)
{
	using namespace OWCoreReadersTest;

	// Rows as the API serves them: a proposed change (a 64-bit number kept to the digit, nulls), a new element's row
	// (evidence a list, expires a number), a row with nothing in it, and keys this reader does not know.
	const std::vector<std::string> Rows = {
		R"({"kind": "proposal", "id": "p1", "element_type": "location", "element_id": "e1", "house": "skill", "state": "open",)"
		R"( "fields": {"description": "A harbour town.", "x_count": 9007199254740993}, "omitted": ["supertype", "tags"],)"
		R"( "base": {"description": ""}, "base_seq": 41, "evidence": "Chapter 3 names the harbour.", "expires": "2026-11-21T16:00:00Z",)"
		R"( "by": "m1", "via": "api", "client": "my-game", "decided_by": null, "decided_at": null, "decline_reason": null,)"
		R"( "created_at": "2026-10-22T16:00:00Z", "updated_at": "2026-10-22T16:05:00Z"})",
		R"({"kind": "new_element", "id": "e2", "element_type": "character", "element_id": "e2", "state": "lapsed", "by": "m2",)"
		R"( "evidence": ["e7", "e8"], "expires": 20991121, "created_at": "2026-10-23T07:00:00Z", "updated_at": "2026-10-23T07:00:00Z"})",
		R"({"kind": "proposal", "id": "p3", "state": "declined", "decided_by": "owner", "decided_at": "2026-10-24T09:00:00Z",)"
		R"( "decline_reason": "Not canon.", "fields": null, "base": null, "evidence": {"page": 12}, "x_extra": true})",
		R"({})",
	};
	int32 Read = 0;
	for (const std::string& Row : Rows)
	{
		const FProposalCall Got = CallProposal(*this, Str(Row));
		const std::optional<OnlyWorlds::OWProposal> Want = OnlyWorlds::OWProposal::Of(Parse(Row));
		if (!TestTrue(TEXT("the core reads a row"), Want.has_value())) continue;
		TestTrue(TEXT("a row: true, ") + Str(Row), Got.bOk);
		const FString Diff = ProposalDiff(Got.Proposal, *Want);
		TestTrue(TEXT("each field as the core reads it:") + Diff, Diff.IsEmpty());
		++Read;
	}
	AddInfo(FString::Printf(TEXT("proposal rows: %d read, each field held to the core's"), Read));

	// The route a graph takes: a write's 202, its row on FOWApiError.Proposal, read back into the row.
	{
		OnlyWorlds::OWApiError Core = OnlyWorlds::OWApiError::Of(OnlyWorlds::OWApiError::Kind::Api, "proposed");
		Core.status = 202;
		Core.proposal = Parse(Rows[0]);
		const FOWApiError Proposed = OWClientShared::ErrorOf(Core);
		TestTrue(TEXT("the 202 carries its row"), !Proposed.Proposal.IsEmpty());
		const FProposalCall Got = CallProposal(*this, Proposed.Proposal);
		TestTrue(TEXT("the 202's row: true"), Got.bOk);
		TestEqual(TEXT("the 202's row: its id"), Got.Proposal.Id, FString(TEXT("p1")));
		TestTrue(TEXT("the 202's row: x_count to the digit, got ") + Got.Proposal.FieldsJson,
			Got.Proposal.FieldsJson.Contains(TEXT("9007199254740993")));
		const FString Diff = ProposalDiff(Got.Proposal, *OnlyWorlds::OWProposal::Of(*Core.proposal));
		TestTrue(TEXT("the 202's row as the core reads it:") + Diff, Diff.IsEmpty());
	}

	// No row: false, and the proposal empty.
	for (const TCHAR* NotARow : { TEXT(""), TEXT("{nope"), TEXT("null"), TEXT("[]"), TEXT("\"p1\""), TEXT("7"), TEXT("true") })
	{
		TestFalse(FString(TEXT("the core: no row for ")) + NotARow, OnlyWorlds::OWProposal::Of(Parse(Utf8(NotARow))).has_value());
		const FProposalCall Got = CallProposal(*this, NotARow);
		TestFalse(FString(TEXT("no row: false for ")) + NotARow, Got.bOk);
		TestTrue(FString(TEXT("no row: empty for ")) + NotARow, Got.Proposal.Id.IsEmpty() && Got.Proposal.Json.IsEmpty());
	}
	return true;
}

// -- a strand as served, read into its slots ---------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWCoreReadersServedStrandTest, "OnlyWorlds.Readers.ServedStrand", OWCoreReadersTest::Flags)
bool FOWCoreReadersServedStrandTest::RunTest(const FString& Parameters)
{
	using namespace OWCoreReadersTest;

	// Every want of the profile's fixture as a server would serve it: read back slot for slot.
	OWJsonValue Fx;
	if (!Fixture(*this, TEXT("codegen/schema-dist/profiles/strand.fixture.json"), Fx)) return false;
	const OWJsonValue* Cases = Fx.Find("cases");
	if (!TestTrue(TEXT("cases"), Cases && Cases->IsArray())) return false;
	int32 Run = 0, Failed = 0, Filled = 0;
	for (const OWJsonValue& Case : Cases->Items())
	{
		const OWJsonValue* Want = Case.Find("want");
		if (!Want || !Want->IsObject()) continue;
		++Run;
		FOWWorldStrand Got;
		const bool bOk = CallServed(*this, Shown(*Want), Got);
		const std::optional<OnlyWorlds::OWWorldStrand> Core = OnlyWorlds::OWStrand::Served(Want);
		const OWJsonValue GotJson = StrandJson(Got);
		if (!bOk || !Core || !Same(GotJson, Core->ToJson()) || !Same(GotJson, *Want))
		{
			++Failed;
			AddError(FString::Printf(TEXT("%s: the node %s (%s), the core %s, the want %s"), *Str(Text(Case.Find("name"))),
				*Shown(GotJson), bOk ? TEXT("true") : TEXT("false"), Core ? *Shown(Core->ToJson()) : TEXT("none"), *Shown(*Want)));
		}
		if (Got.bHasNarrative) ++Filled;
	}
	AddInfo(FString::Printf(TEXT("strand fixture: %d wants served and read back (%d with a story), %d failed"), Run, Filled, Failed));
	TestTrue(TEXT("every case read"), Run == static_cast<int32>(Cases->Size()));
	TestTrue(TEXT("some wants hold a story"), Filled > 0);

	// Served as a server serves it, each read the core's way: a slot with no type (a server from before slots carried
	// one) takes the kind the slot holds; a name that is not a string reads ""; a slot that is not an object with a
	// string id, empty; same a bool or empty; unknown keys ignored.
	const std::vector<std::string> Shapes = {
		R"({"narrative": {"id": "n1", "name": "The Crossing"}, "event": null, "location": {"id": "l1", "name": "River"},)"
		R"( "character": {"id": "c1", "name": "Judge"}, "now": {"id": "l1", "name": "River"}, "same": true})",
		R"({"narrative": {"id": "n1", "type": "narrative", "name": 7}, "event": {"id": 9, "name": "x"}, "location": "l1",)"
		R"( "character": {"name": "no id"}, "now": {"id": "l2", "type": "location"}, "same": "yes", "x_more": 1})",
		R"({})",
		R"({"same": false})",
	};
	for (const std::string& Shape : Shapes)
	{
		FOWWorldStrand Got;
		const bool bOk = CallServed(*this, Str(Shape), Got);
		const OWJsonValue Value = Parse(Shape);
		const std::optional<OnlyWorlds::OWWorldStrand> Core = OnlyWorlds::OWStrand::Served(&Value);
		TestTrue(TEXT("an object: true, ") + Str(Shape), bOk);
		TestTrue(FString::Printf(TEXT("%s: the node %s, the core %s"), *Str(Shape), *Shown(StrandJson(Got)),
			Core ? *Shown(Core->ToJson()) : TEXT("none")), Core && Same(StrandJson(Got), Core->ToJson()));
	}
	{
		FOWWorldStrand Got;
		CallServed(*this, Str(Shapes[0]), Got);
		TestEqual(TEXT("a slot with no type: the kind it holds"), Got.Narrative.Type, FString(TEXT("narrative")));
		TestEqual(TEXT("now with no type: location"), Got.Now.Type, FString(TEXT("location")));
		TestTrue(TEXT("same served true"), Got.bHasSame && Got.bSame);
		TestFalse(TEXT("event served null: empty"), Got.bHasEvent);
	}

	// No strand served: false, and every slot empty. "" is FOWReadingAids' StrandJson when bHasStrand is false.
	for (const TCHAR* NoStrand : { TEXT(""), TEXT("{nope"), TEXT("null"), TEXT("[]"), TEXT("\"n1\""), TEXT("3") })
	{
		const OWJsonValue Value = Parse(Utf8(NoStrand));
		TestFalse(FString(TEXT("the core: none for ")) + NoStrand, OnlyWorlds::OWStrand::Served(&Value).has_value());
		FOWWorldStrand Got;
		const bool bOk = CallServed(*this, NoStrand, Got);
		TestFalse(FString(TEXT("none served: false for ")) + NoStrand, bOk);
		TestTrue(FString(TEXT("none served: empty for ")) + NoStrand, !Got.bHasNarrative && !Got.bHasNow && !Got.bHasSame);
	}
	return true;
}

// -- the held elements a list of ids or a link field names -------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWCoreReadersCacheResolveTest, "OnlyWorlds.Readers.CacheResolve", OWCoreReadersTest::Flags)
bool FOWCoreReadersCacheResolveTest::RunTest(const FString& Parameters)
{
	using namespace OWCoreReadersTest;
	TStrongObjectPtr<UOWWorldCache> Cache(MakeCache());
	Fill(Cache->Native());
	Cache->RefreshWorld();
	OnlyWorlds::OWWorldCache Twin("w-1", "Moor", false);
	Fill(Twin);

	auto ResolveIds = [this, &Cache](const TArray<FString>& Ids)
	{
		FCall Call(*this, UOWWorldCache::StaticClass(), TEXT("ResolveIds"), Cache.Get(), /*bPure=*/true);
		Call.SetAs<TArray<FString>>(TEXT("Ids"), TEXT("TArray<FString>"), Ids);
		Call.Invoke();
		return Call.OutAs<TArray<FString>>(TEXT("ReturnValue"), TEXT("TArray<FString>"));
	};
	auto ResolveLink = [this, &Cache](const FString& LinkJson)
	{
		FCall Call(*this, UOWWorldCache::StaticClass(), TEXT("ResolveLink"), Cache.Get(), /*bPure=*/true);
		Call.SetString(TEXT("LinkJson"), LinkJson);
		Call.Invoke();
		return Call.OutAs<TArray<FString>>(TEXT("ReturnValue"), TEXT("TArray<FString>"));
	};

	// Lists of ids: the held ones in the list's order, a repeat repeated, the dangling skipped; an id is compared
	// exactly ("L1" is not "l1").
	const std::vector<std::vector<std::string>> Lists = {
		{ "l2", "gone", "c1", "l2" },
		{ "a2", "a1" },
		{ "L1", "C1", " l1", "l1 " },
		{ "" },
		{},
	};
	int32 Cases = 0;
	for (const std::vector<std::string>& List : Lists)
	{
		TArray<FString> Ids;
		for (const std::string& Id : List) Ids.Add(Str(Id));
		const std::vector<std::string> Got = IdsOf(ResolveIds(Ids));
		const std::vector<std::string> Want = IdsOf(Twin.Resolve(List));
		TestTrue(FString::Printf(TEXT("ResolveIds %s: %s, the core %s"), *Listed(List), *Listed(Got), *Listed(Want)), Got == Want);
		++Cases;
	}
	TArray<FString> Ordered;
	Ordered.Add(TEXT("l2"));
	Ordered.Add(TEXT("gone"));
	Ordered.Add(TEXT("c1"));
	Ordered.Add(TEXT("l2"));
	TestEqual(TEXT("ResolveIds keeps the list's order"), Listed(IdsOf(ResolveIds(Ordered))), FString(TEXT("[l2 c1 l2]")));

	// A link field's value as JSON text: an array's strings, one id, anything else none, text that is not JSON none.
	const std::vector<std::string> Links = {
		R"(["a1", "gone", 7, null, "a2", {"id": "l1"}])",
		R"("l1")",
		R"("gone")",
		R"("L1")",
		R"([])",
		R"(7)",
		R"({"id": "l1"})",
		R"(null)",
		R"(true)",
		"",
		"l1",
		"[\"l1\"",
	};
	for (const std::string& Link : Links)
	{
		const std::vector<std::string> Got = IdsOf(ResolveLink(Str(Link)));
		const std::vector<std::string> Want = IdsOf(Twin.Resolve(Parse(Link)));
		TestTrue(FString::Printf(TEXT("ResolveLink %s: %s, the core %s"), *Str(Link), *Listed(Got), *Listed(Want)), Got == Want);
		++Cases;
	}

	// The way a graph reads a link: a held body's field, as GetElementJson gives it, resolved.
	const OWJsonValue Mara = Parse(Utf8(Cache->GetElementJson(TEXT("c1"))));
	const OWJsonValue* Abilities = Mara.Find("abilities");
	const OWJsonValue* Whereabouts = Mara.Find("location");
	if (TestTrue(TEXT("c1 is held with its links"), Abilities && Whereabouts))
	{
		TestEqual(TEXT("its abilities, the dangling skipped"), Listed(IdsOf(ResolveLink(Shown(*Abilities)))), FString(TEXT("[a1 a2]")));
		TestEqual(TEXT("its location"), Listed(IdsOf(ResolveLink(Shown(*Whereabouts)))), FString(TEXT("[l1]")));
		TestEqual(TEXT("the abilities as the core resolves them"), Listed(IdsOf(ResolveLink(Shown(*Abilities)))),
			Listed(IdsOf(Twin.Resolve(*Abilities))));
	}
	AddInfo(FString::Printf(TEXT("cache resolve: %d lists and links held to the core's"), Cases));
	return true;
}

// -- a held world let go of ------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWCoreReadersCacheClearTest, "OnlyWorlds.Readers.CacheClear", OWCoreReadersTest::Flags)
bool FOWCoreReadersCacheClearTest::RunTest(const FString& Parameters)
{
	using namespace OWCoreReadersTest;
	TStrongObjectPtr<UOWWorldCache> Cache(MakeCache());
	Fill(Cache->Native());
	Cache->Native().SetCursor(41, "tok-41", 3, "2026-12-13T12:00:00Z");
	Cache->RefreshWorld();
	OnlyWorlds::OWWorldCache Twin("w-1", "Moor", false);
	Fill(Twin);
	Twin.SetCursor(41, "tok-41", 3, "2026-12-13T12:00:00Z");

	auto CallClear = [this, &Cache]()
	{
		FCall Call(*this, UOWWorldCache::StaticClass(), TEXT("ClearCache"), Cache.Get(), /*bPure=*/false);
		Call.Invoke();
		return Call.ReturnBool();
	};
	auto HeldInWorld = [&Cache]()
	{
		const UOWWorld* World = Cache->GetHeldWorld();
		const OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
		return Native ? static_cast<int32>(Native->elements.size()) : -1;
	};
	const int32 HeldCount = static_cast<int32>(Twin.Count());
	TestEqual(TEXT("before: every element held"), Cache->GetElementCount(), HeldCount);
	TestEqual(TEXT("before: the held world shows them"), HeldInWorld(), HeldCount);
	const UOWWorld* View = Cache->GetHeldWorld();

	// A sync in flight: refused, nothing cleared, the held world unchanged; cleared after it answered.
	{
		auto Fake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		Fake->bLater = true;
		Cache->SetTransport(Fake);
		UOWSyncWorld* Sync = UOWSyncWorld::SyncWorld(Cache.Get());
		Sync->Activate();
		TestTrue(TEXT("syncing"), Cache->IsSyncing());
		TestFalse(TEXT("ClearCache during a sync: false"), CallClear());
		TestEqual(TEXT("during a sync: every element still held"), Cache->GetElementCount(), HeldCount);
		TestEqual(TEXT("during a sync: the cursor stays"), Cache->GetCursor(), static_cast<int64>(41));
		TestEqual(TEXT("during a sync: the token stays"), Cache->GetCursorToken(), FString(TEXT("tok-41")));
		TestEqual(TEXT("during a sync: the held world unchanged"), HeldInWorld(), HeldCount);
		Sync->Stop();
		TestFalse(TEXT("the sync stopped"), Cache->IsSyncing());
		TestEqual(TEXT("the stopped sync kept every element"), Cache->GetElementCount(), HeldCount);
	}

	// Cleared: as the core's Clear leaves its twin. The elements and where the last sync stopped go; the world's id,
	// name, read-only mark and SyncedAt stay.
	TestTrue(TEXT("ClearCache: true"), CallClear());
	Twin.Clear();
	TestEqual(TEXT("none held"), Cache->GetElementCount(), static_cast<int32>(Twin.Count()));
	TestEqual(TEXT("no ids"), Cache->GetElementIds(TEXT("")).Num(), 0);
	TestFalse(TEXT("c1 not held"), Cache->HasElement(TEXT("c1")));
	TestEqual(TEXT("the cursor as the core's"), Cache->GetCursor(), static_cast<int64>(Twin.Cursor()));
	TestEqual(TEXT("the token as the core's"), Cache->GetCursorToken(), Str(Twin.CursorToken()));
	bool bHasEpoch = true;
	Cache->GetEpoch(bHasEpoch);
	TestEqual(TEXT("the epoch as the core's"), bHasEpoch, Twin.Epoch().has_value());
	TestEqual(TEXT("SyncedAt as the core's"), Cache->GetSyncedAt(), Str(Twin.SyncedAt()));
	TestEqual(TEXT("SyncedAt stays"), Cache->GetSyncedAt(), FString(TEXT("2026-12-13T12:00:00Z")));
	TestEqual(TEXT("the world's id stays"), Cache->GetWorldId(), FString(TEXT("w-1")));
	TestEqual(TEXT("the world's name stays"), Cache->GetWorldName(), FString(TEXT("Moor")));
	TestTrue(TEXT("the file's form as the core's"), Same(Cache->Native().ToJson(), Twin.ToJson()));

	// The held world read after: the same object, showing none of the old elements.
	TestTrue(TEXT("GetHeldWorld: the same object"), Cache->GetHeldWorld() == View);
	TestEqual(TEXT("the held world shows none"), HeldInWorld(), 0);
	{
		const UOWWorld* World = Cache->GetHeldWorld();
		OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
		TestTrue(TEXT("the held world: no c1"), Native && Native->Get("c1") == nullptr);
		TestEqual(TEXT("the held world keeps the id"), World ? World->GetId() : FString(), FString(TEXT("w-1")));
	}

	// Cleared again: nothing to let go of, still true (the core's Clear has no refusal). And the cache holds again.
	TestTrue(TEXT("ClearCache on an empty cache: true"), CallClear());
	FString Reason;
	TestTrue(TEXT("UpsertElement after"), Cache->UpsertElement(TEXT("location"), TEXT(R"({"id": "l9", "name": "New"})"), Reason));
	TestEqual(TEXT("after: one held"), HeldInWorld(), 1);
	return true;
}

#endif
