// The edit session on Blueprints (UOWEdit, OWEditObject.h, and the CommitEdit node), the draught node (ReadDraught) and
// the raw request node (SendRequest), each held to the core's own answer on the same input: the core's OWEdit driven
// by the same steps, and the core's OWClient built from the same config (OWClientShared::CoreConfig) sending through a
// second fake with the same script. What the node sends (method, URL, headers in order, body) must be what the core
// sends, and what it answers must be the core's answer as JSON text. The edit's functions are called as a graph calls
// them (each UFUNCTION found by name, its parameters set by property, ProcessEvent on the edit itself); the async
// nodes are made by their factories, watched by a listener bound as a graph binds one (OWEditNodesProbe.h), given the
// fake (SetTransport) and activated, as the other client nodes' tests do. No test here touches the network.
//
// Every helper of this file is in the namespace OWEditNodesTest (OWE below), never at file scope (C4459: a file-scope
// name hides a template parameter of an engine header, an error here).

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

#include "OWBlueprintCall.h"
#include "OWClient.h"
#include "OWClientNodes.h"
#include "OWClientShared.h"
#include "OWConvert.h"
#include "OWEdit.h"
#include "OWEditNodesProbe.h"
#include "OWEditObject.h"
#include "OWElementJsonLibrary.h"
#include "OWFakeTransport.h"
#include "OWJson.h"
#include "OWTransport.h"

#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWEditNodesTest
{
	using OnlyWorlds::OWJsonValue;
	using OWConvert::Str;
	using OWConvert::Utf8;

	constexpr EAutomationTestFlags EditTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	const char* const KeelRoot = "http://keel.test/api/v2";

	OWJsonValue Parse(const std::string& Text)
	{
		OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Text));
		return Parsed.ok ? Parsed.value : OWJsonValue();
	}

	FString Text(const OWJsonValue& Value) { return Str(OnlyWorlds::OWJson::Stringify(Value, /*keep_number_text=*/true)); }

	OnlyWorlds::OWResponse Respond(int Code, const std::string& Body)
	{
		OnlyWorlds::OWResponse Out;
		Out.status = Code;
		Out.body = Body;
		return Out;
	}

	FOWClientConfig MakeConfig(const TCHAR* Key, const TCHAR* Pin = TEXT(""), const TCHAR* WorldId = TEXT(""))
	{
		FOWClientConfig Out;
		Out.ApiKey = Key;
		Out.ApiPin = Pin;
		Out.World = WorldId;
		Out.BaseUrl = Str(std::string(KeelRoot));
		return Out;
	}

	// A request as "METHOD url|Name=Value; Name=Value|body", the headers in the order sent.
	FString Line(const OnlyWorlds::OWRequest& Sent)
	{
		std::string Out = Sent.method + " " + Sent.url + "|";
		for (size_t I = 0; I < Sent.headers.size(); ++I) Out += (I ? "; " : "") + Sent.headers[I].first + "=" + Sent.headers[I].second;
		Out += "|" + (Sent.body ? *Sent.body : std::string("<none>"));
		return Str(Out);
	}

	TArray<FString> Lines(const OWClientNodesTest::FFakeTransport& Fake)
	{
		TArray<FString> Out;
		for (const OnlyWorlds::OWRequest& R : Fake.Sent) Out.Add(Line(R));
		return Out;
	}

	// The core's side: a client built from the same config, its own fake with the same script, and its answers kept.
	struct FCoreSide
	{
		std::shared_ptr<OWClientNodesTest::FFakeTransport> Fake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		std::unique_ptr<OnlyWorlds::OWClient> Client;
		int32 Answers = 0;
		OnlyWorlds::OWReply<OWJsonValue> Reply;

		explicit FCoreSide(const FOWClientConfig& Config)
		{
			Client = std::make_unique<OnlyWorlds::OWClient>(OWClientShared::CoreConfig(Config, Fake));
		}

		OnlyWorlds::OWHandler<OWJsonValue> Handler()
		{
			return [this](OnlyWorlds::OWReply<OWJsonValue> R)
			{
				++Answers;
				Reply = std::move(R);
			};
		}
	};

	// The node's side: its own fake, and a listener.
	struct FNodeSide
	{
		std::shared_ptr<OWClientNodesTest::FFakeTransport> Fake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		TStrongObjectPtr<UOWEditNodesProbe> Probe;

		FNodeSide() : Probe(NewObject<UOWEditNodesProbe>(GetTransientPackage())) {}

		template <typename NodeT>
		void Go(NodeT* Node)
		{
			Probe->Watch(Node);
			Node->SetTransport(Fake);
			Node->Activate();
		}
	};

	void Script(OWClientNodesTest::FFakeTransport& Fake, const std::vector<OnlyWorlds::OWResponse>& Answers)
	{
		for (const OnlyWorlds::OWResponse& A : Answers) Fake.Script.push_back(A);
	}

	// The node's answer against the core's: which delegate, the JSON text, and on a failure the error as the node gives it.
	void SameAnswer(FAutomationTestBase& Test, const FString& What, const FNodeSide& Node, const FCoreSide& Core, bool bNullIsEmpty)
	{
		Test.TestEqual(What + TEXT(": answered once, as the core"), Node.Probe->Answers(), Core.Answers);
		if (Core.Answers != 1) return;
		if (Core.Reply.Ok())
		{
			Test.TestEqual(What + TEXT(": OnSuccess, as the core succeeded"), Node.Probe->Successes, 1);
			const FString Want = bNullIsEmpty && Core.Reply.value.IsNull() ? FString() : Text(Core.Reply.value);
			Test.TestEqual(What + TEXT(": the core's value as JSON text"), Node.Probe->Json, Want);
		}
		else
		{
			Test.TestEqual(What + TEXT(": OnFailure, as the core failed"), Node.Probe->Failures, 1);
			const FOWApiError Want = OWClientShared::ErrorOf(*Core.Reply.error);
			Test.TestEqual(What + TEXT(": the core's error line"), Node.Probe->Error.Line, Want.Line);
			Test.TestTrue(What + TEXT(": the core's error kind"), Node.Probe->Error.Kind == Want.Kind);
			Test.TestEqual(What + TEXT(": the core's status"), Node.Probe->Error.Status, Want.Status);
			Test.TestEqual(What + TEXT(": bIsProposed as the core's"), Node.Probe->Error.bIsProposed, Want.bIsProposed);
			Test.TestEqual(What + TEXT(": the proposal as the core's"), Node.Probe->Error.Proposal, Want.Proposal);
		}
	}

	// -- the edit, called as a graph calls it --------------------------------------------------------------------------

	UOWEdit* CallBeginEdit(FAutomationTestBase& Test, const FString& ElementJson, bool& bBegun, FString& Reason)
	{
		OWBlueprintTest::FCall Call(Test, UOWEdit::StaticClass(), TEXT("BeginEdit"), nullptr, /*bPure=*/false);
		Call.SetString(TEXT("ElementJson"), ElementJson);
		Call.Invoke();
		bBegun = Call.ReturnBool();
		Reason = Call.Out<FStrProperty>(TEXT("Reason"));
		const FObjectProperty* P = CastField<FObjectProperty>(Call.Property(TEXT("Edit")));
		if (!P || P->PropertyClass != UOWEdit::StaticClass() || !OWBlueprintTest::IsOutputPin(P) || !Call.GetFrame())
		{
			Test.AddError(TEXT("BeginEdit has no UOWEdit output Edit"));
			return nullptr;
		}
		return Cast<UOWEdit>(P->GetObjectPropertyValue_InContainer(Call.GetFrame()));
	}

	// One step of an edit, applied to the node (through its UFUNCTION) and to the core's session (directly).
	struct FStep
	{
		enum class EKind : uint8 { String, Int, Number, Bool, Link, Ids, Clear, Json, Merge, Rebase };
		EKind Kind;
		const TCHAR* Key = TEXT("");
		FString Text;
		int64 Int = 0;
		double Number = 0;
		bool bFlag = false;
		TArray<FString> Ids;
	};

	FStep SetString(const TCHAR* Key, const TCHAR* Value) { FStep S{ FStep::EKind::String, Key }; S.Text = Value; return S; }
	FStep SetInt(const TCHAR* Key, int64 Value) { FStep S{ FStep::EKind::Int, Key }; S.Int = Value; return S; }
	FStep SetNumber(const TCHAR* Key, double Value) { FStep S{ FStep::EKind::Number, Key }; S.Number = Value; return S; }
	FStep SetBool(const TCHAR* Key, bool Value) { FStep S{ FStep::EKind::Bool, Key }; S.bFlag = Value; return S; }
	FStep SetLink(const TCHAR* Key, const TCHAR* Id) { FStep S{ FStep::EKind::Link, Key }; S.Text = Id; return S; }
	FStep SetIds(const TCHAR* Key, TArray<FString> Ids) { FStep S{ FStep::EKind::Ids, Key }; S.Ids = MoveTemp(Ids); return S; }
	FStep Clear(const TCHAR* Key) { return FStep{ FStep::EKind::Clear, Key }; }
	FStep SetJson(const TCHAR* Key, const TCHAR* Json) { FStep S{ FStep::EKind::Json, Key }; S.Text = Json; return S; }
	FStep Merge(const TCHAR* StructJson) { FStep S{ FStep::EKind::Merge }; S.Text = StructJson; return S; }
	FStep Rebase() { return FStep{ FStep::EKind::Rebase }; }

	// The node's step; for SetJson and MergeJson, its bool and reason.
	bool NodeStep(FAutomationTestBase& Test, UOWEdit* Edit, const FStep& S, FString& Reason)
	{
		Reason.Reset();
		auto Member = [&](const TCHAR* Name) { return OWBlueprintTest::FCall(Test, UOWEdit::StaticClass(), Name, Edit, /*bPure=*/false); };
		switch (S.Kind)
		{
		case FStep::EKind::String: { auto C = Member(TEXT("SetString")); C.SetString(TEXT("Key"), S.Key); C.SetString(TEXT("Value"), S.Text); C.Invoke(); return true; }
		case FStep::EKind::Int: { auto C = Member(TEXT("SetInt")); C.SetString(TEXT("Key"), S.Key); C.SetInt64(TEXT("Value"), S.Int); C.Invoke(); return true; }
		case FStep::EKind::Number: { auto C = Member(TEXT("SetNumber")); C.SetString(TEXT("Key"), S.Key); C.SetAs<double>(TEXT("Value"), TEXT("double"), S.Number); C.Invoke(); return true; }
		case FStep::EKind::Bool: { auto C = Member(TEXT("SetBool")); C.SetString(TEXT("Key"), S.Key); C.SetBool(TEXT("Value"), S.bFlag); C.Invoke(); return true; }
		case FStep::EKind::Link: { auto C = Member(TEXT("SetLink")); C.SetString(TEXT("Key"), S.Key); C.SetString(TEXT("Id"), S.Text); C.Invoke(); return true; }
		case FStep::EKind::Ids: { auto C = Member(TEXT("SetIds")); C.SetString(TEXT("Key"), S.Key); C.SetAs<TArray<FString>>(TEXT("Ids"), TEXT("TArray<FString>"), S.Ids); C.Invoke(); return true; }
		case FStep::EKind::Clear: { auto C = Member(TEXT("ClearField")); C.SetString(TEXT("Key"), S.Key); C.Invoke(); return true; }
		case FStep::EKind::Json:
		{
			auto C = Member(TEXT("SetJson"));
			C.SetString(TEXT("Key"), S.Key);
			C.SetString(TEXT("ValueJson"), S.Text);
			C.Invoke();
			Reason = C.Out<FStrProperty>(TEXT("Reason"));
			return C.ReturnBool();
		}
		case FStep::EKind::Merge:
		{
			auto C = Member(TEXT("MergeJson"));
			C.SetString(TEXT("StructJson"), S.Text);
			C.Invoke();
			Reason = C.Out<FStrProperty>(TEXT("Reason"));
			return C.ReturnBool();
		}
		case FStep::EKind::Rebase: { auto C = Member(TEXT("Rebase")); C.Invoke(); return true; }
		}
		return false;
	}

	// The core's step on its own session: the value each setter means, built here from the core's own types. A merge is
	// the plugin's MergeElementJson node on the element's text (the merge is the plugin's, not the core's), its answer
	// then held by the core's session. False where the node should refuse: text that is not JSON, a merge refused, a
	// session refused.
	bool CoreStep(FAutomationTestBase& Test, OnlyWorlds::OWEdit& Edit, const FStep& S)
	{
		const bool bRefused = !Edit.Error().empty();
		auto Put = [&](OWJsonValue V) { if (!bRefused) Edit.Element().Set(Utf8(S.Key), std::move(V)); return true; };
		switch (S.Kind)
		{
		case FStep::EKind::String: return Put(OWJsonValue::String(Utf8(S.Text)));
		case FStep::EKind::Int: return Put(OWJsonValue::Number(static_cast<int64_t>(S.Int)));
		case FStep::EKind::Number: return Put(OWJsonValue::Number(S.Number));
		case FStep::EKind::Bool: return Put(OWJsonValue::Bool(S.bFlag));
		case FStep::EKind::Link: return Put(S.Text.IsEmpty() ? OWJsonValue::Null() : OWJsonValue::String(Utf8(S.Text)));
		case FStep::EKind::Ids:
		{
			OWJsonValue List = OWJsonValue::Array();
			for (const FString& Id : S.Ids) List.Push(OWJsonValue::String(Utf8(Id)));
			return Put(std::move(List));
		}
		case FStep::EKind::Clear: return Put(OWJsonValue::Null());
		case FStep::EKind::Json:
		{
			OnlyWorlds::OWJsonParseResult P = OnlyWorlds::OWJson::Parse(std::string_view(Utf8(S.Text)));
			if (!P.ok || bRefused) return false;
			Edit.Element().Set(Utf8(S.Key), std::move(P.value));
			return true;
		}
		case FStep::EKind::Merge:
		{
			if (bRefused) return false;
			FString Merged, Why;
			if (!UOWElementJson::MergeElementJson(Text(Edit.Element()), S.Text, Merged, Why)) return false;
			Edit.Element() = Parse(Utf8(Merged));
			return true;
		}
		case FStep::EKind::Rebase: Edit.Rebase(); return true;
		}
		Test.AddError(TEXT("a step of no kind"));
		return false;
	}

	// What the edit's pure nodes give, against the core's session.
	void SameSession(FAutomationTestBase& Test, const FString& What, UOWEdit* Edit, const OnlyWorlds::OWEdit& Core)
	{
		{
			OWBlueprintTest::FCall C(Test, UOWEdit::StaticClass(), TEXT("BuildPatchJson"), Edit, true);
			C.Invoke();
			Test.TestEqual(What + TEXT(": BuildPatchJson is the core's patch"), C.Out<FStrProperty>(TEXT("ReturnValue")), Text(Core.BuildPatch()));
		}
		{
			OWBlueprintTest::FCall C(Test, UOWEdit::StaticClass(), TEXT("HasChanges"), Edit, true);
			C.Invoke();
			Test.TestEqual(What + TEXT(": HasChanges as the core's"), C.ReturnBool(), Core.HasChanges());
		}
		{
			OWBlueprintTest::FCall C(Test, UOWEdit::StaticClass(), TEXT("GetChangedFields"), Edit, true);
			C.Invoke();
			TArray<FString> Want;
			for (const std::string& N : Core.ChangedFields()) Want.Add(Str(N));
			Test.TestEqual(What + TEXT(": GetChangedFields as the core's"), C.OutAs<TArray<FString>>(TEXT("ReturnValue"), TEXT("TArray<FString>")), Want);
		}
		{
			OWBlueprintTest::FCall C(Test, UOWEdit::StaticClass(), TEXT("GetElementJson"), Edit, true);
			C.Invoke();
			Test.TestEqual(What + TEXT(": GetElementJson is the core's element"), C.Out<FStrProperty>(TEXT("ReturnValue")), Text(Core.Element()));
		}
		{
			OWBlueprintTest::FCall C(Test, UOWEdit::StaticClass(), TEXT("GetId"), Edit, true);
			C.Invoke();
			Test.TestEqual(What + TEXT(": GetId as the core's"), C.Out<FStrProperty>(TEXT("ReturnValue")), Str(Core.Id()));
		}
	}

	// An element as served: a seal, a number spelled 180.0, a text field held as null, a link list, a single link, an
	// extension, and the server's own keys.
	const TCHAR* const Served = TEXT(R"({"id": "c1", "type": "character", "name": "Ana", "description": null, "level": 180.0,
		"friends": ["a1", "a2"], "birthplace": "l1", "x_mood": {"a": 1}, "left_out_seal": "seal-1", "change_seq": 7,
		"updated_at": "2026-01-01T00:00:00Z"})");
}

namespace OWE = OWEditNodesTest;

// -- the session's nodes against the core's session ---------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWEditSessionTest, "OnlyWorlds.Edit.Session", OWE::EditTestFlags)
bool FOWEditSessionTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* Label;
		const TCHAR* Element;
		TArray<OWE::FStep> Steps;
	};
	const TArray<FCase> Cases = {
		{ TEXT("untouched"), OWE::Served, {} },
		{ TEXT("a name changed, a level set to its own value"), OWE::Served,
			{ OWE::SetString(TEXT("name"), TEXT("Ana of the Tides")), OWE::SetInt(TEXT("level"), 180) } },
		{ TEXT("a link cleared, a null text set to \"\""), OWE::Served,
			{ OWE::Clear(TEXT("birthplace")), OWE::SetString(TEXT("description"), TEXT("")) } },
		{ TEXT("link lists the same then changed, a single link to none"), OWE::Served,
			{ OWE::SetIds(TEXT("friends"), { TEXT("a1"), TEXT("a2") }), OWE::SetIds(TEXT("friends"), { TEXT("a1") }), OWE::SetLink(TEXT("birthplace"), TEXT("")) } },
		{ TEXT("a single link moved, a list emptied"), OWE::Served,
			{ OWE::SetLink(TEXT("birthplace"), TEXT("l2")), OWE::SetIds(TEXT("friends"), {}) } },
		{ TEXT("an extension the same, then changed; a bool and a number added"), OWE::Served,
			{ OWE::SetJson(TEXT("x_mood"), TEXT("{\"a\": 1}")), OWE::SetJson(TEXT("x_mood"), TEXT("{\"a\": 2}")),
			  OWE::SetBool(TEXT("x_flag"), true), OWE::SetNumber(TEXT("x_weight"), 2.5) } },
		{ TEXT("a server key changed (never sent)"), OWE::Served, { OWE::SetInt(TEXT("change_seq"), 9) } },
		{ TEXT("SetJson of text that is not JSON"), OWE::Served, { OWE::SetJson(TEXT("x_mood"), TEXT("{a: 1")) } },
		{ TEXT("a struct merged that changes only its birthplace"), OWE::Served,
			{ OWE::Merge(TEXT(R"({"id": "c1", "name": "Ana", "description": "", "level": 180, "friends": ["a1", "a2"], "birthplace": "l2"})")) } },
		{ TEXT("an unchanged struct merged"), OWE::Served,
			{ OWE::Merge(TEXT(R"({"id": "c1", "name": "Ana", "description": "", "level": 180, "friends": ["a1", "a2"], "birthplace": "l1"})")) } },
		{ TEXT("a struct of another id merged"), OWE::Served, { OWE::Merge(TEXT(R"({"id": "c2", "name": "Bo"})")) } },
		{ TEXT("a struct that is not JSON merged"), OWE::Served, { OWE::Merge(TEXT("{")) } },
		{ TEXT("a change, then Rebase, then another"), OWE::Served,
			{ OWE::SetString(TEXT("name"), TEXT("Bo")), OWE::Rebase(), OWE::SetInt(TEXT("level"), 3) } },
		{ TEXT("a known-of stub"), TEXT(R"({"id": "c1", "name": "", "known_of": true})"), { OWE::SetString(TEXT("name"), TEXT("Bo")) } },
		{ TEXT("a list, not an object"), TEXT("[1, 2]"), { OWE::SetString(TEXT("name"), TEXT("Bo")) } },
		{ TEXT("text that is not JSON"), TEXT("{\"id\": "), { OWE::SetString(TEXT("name"), TEXT("Bo")), OWE::Merge(TEXT("{}")) } },
		{ TEXT("an element with no id"), TEXT(R"({"name": "Ana"})"), { OWE::SetString(TEXT("name"), TEXT("Bo")) } },
	};

	int32 Steps = 0;
	for (const FCase& Case : Cases)
	{
		bool bBegun = false;
		FString Reason;
		UOWEdit* Edit = OWE::CallBeginEdit(*this, Case.Element, bBegun, Reason);
		if (!TestNotNull(FString(Case.Label) + TEXT(": BeginEdit makes an edit, refused or not"), Edit)) continue;
		TStrongObjectPtr<UOWEdit> Keep(Edit);

		const std::string Bytes = OWE::Utf8(Case.Element);
		OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Bytes));
		OnlyWorlds::OWEdit Core = OnlyWorlds::OWEdit::Begin(Parsed.ok ? Parsed.value : OWE::OWJsonValue());
		const bool bCoreBegun = Parsed.ok && Core.Error().empty();
		TestEqual(FString(Case.Label) + TEXT(": begun as the core begins"), bBegun, bCoreBegun);
		if (Parsed.ok) TestEqual(FString(Case.Label) + TEXT(": the reason is the core's"), Reason, OWE::Str(Core.Error()));
		else TestTrue(FString(Case.Label) + TEXT(": text that is not JSON is named, got ") + Reason, Reason.Contains(TEXT("not JSON text")));
		{
			OWBlueprintTest::FCall C(*this, UOWEdit::StaticClass(), TEXT("GetError"), Edit, true);
			C.Invoke();
			TestEqual(FString(Case.Label) + TEXT(": GetError is BeginEdit's reason"), C.Out<FStrProperty>(TEXT("ReturnValue")), Reason);
		}
		OWE::SameSession(*this, FString(Case.Label) + TEXT(" at begin"), Edit, Core);

		for (int32 I = 0; I < Case.Steps.Num(); ++I)
		{
			++Steps;
			const FString What = FString::Printf(TEXT("%s, step %d"), Case.Label, I + 1);
			FString StepReason;
			const bool bNode = OWE::NodeStep(*this, Edit, Case.Steps[I], StepReason);
			const bool bCore = OWE::CoreStep(*this, Core, Case.Steps[I]);
			const bool bAnswers = Case.Steps[I].Kind == OWE::FStep::EKind::Json || Case.Steps[I].Kind == OWE::FStep::EKind::Merge;
			if (bAnswers)
			{
				TestEqual(What + TEXT(": taken as the core takes it"), bNode, bCore && bCoreBegun);
				TestEqual(What + TEXT(": a reason exactly when refused, got ") + StepReason, StepReason.IsEmpty(), bNode);
			}
			OWE::SameSession(*this, What, Edit, Core);
		}
	}
	AddInfo(FString::Printf(TEXT("EDIT SESSION %d cases, %d steps, each held to the core's session"), Cases.Num(), Steps));
	return true;
}

// -- the commit against the core's commit -------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWEditCommitTest, "OnlyWorlds.Edit.Commit", OWE::EditTestFlags)
bool FOWEditCommitTest::RunTest(const FString& Parameters)
{
	const char* const Landed = R"({"id": "c1", "type": "character", "name": "Ana of the Tides", "level": 180.0, "change_seq": 8})";
	const char* const Proposal = R"({"proposal": {"id": "p1", "status": "pending"}})";
	const char* const Broken = R"({"error": {"type": "api_error", "code": "server_error", "message": "boom"}})";

	struct FCase
	{
		const TCHAR* Label;
		const TCHAR* Element;
		const TCHAR* Type;
		const TCHAR* Key;
		TArray<OWE::FStep> Steps;
		std::vector<OnlyWorlds::OWResponse> Answers;
		bool bAgain;  // a second commit after one more step (SetInt level 4)
	};
	const TArray<FCase> Cases = {
		{ TEXT("a name changed, landed, then a level"), OWE::Served, TEXT("character"), TEXT("ow_w_test"),
			{ OWE::SetString(TEXT("name"), TEXT("Ana of the Tides")) }, { OWE::Respond(200, Landed), OWE::Respond(200, Landed) }, true },
		{ TEXT("nothing changed"), OWE::Served, TEXT("character"), TEXT("ow_w_test"), {}, {}, false },
		{ TEXT("a write that became a proposal, then again"), OWE::Served, TEXT("character"), TEXT("ow_w_test"),
			{ OWE::SetString(TEXT("name"), TEXT("Bo")) }, { OWE::Respond(202, Proposal), OWE::Respond(202, Proposal) }, true },
		{ TEXT("a server error, then again"), OWE::Served, TEXT("character"), TEXT("ow_w_test"),
			{ OWE::SetString(TEXT("name"), TEXT("Bo")) }, { OWE::Respond(500, Broken), OWE::Respond(200, Landed) }, true },
		{ TEXT("the element's own type"), OWE::Served, TEXT(""), TEXT("ow_w_test"),
			{ OWE::Clear(TEXT("birthplace")) }, { OWE::Respond(200, Landed) }, false },
		{ TEXT("no type at all"), TEXT(R"({"id": "c1", "name": "Ana"})"), TEXT(""), TEXT("ow_w_test"),
			{ OWE::SetString(TEXT("name"), TEXT("Bo")) }, {}, false },
		{ TEXT("no id"), TEXT(R"({"type": "character", "name": "Ana"})"), TEXT("character"), TEXT("ow_w_test"),
			{ OWE::SetString(TEXT("name"), TEXT("Bo")) }, {}, false },
		{ TEXT("a known-of stub"), TEXT(R"({"id": "c1", "known_of": true})"), TEXT("character"), TEXT("ow_w_test"), {}, {}, false },
		{ TEXT("an account token"), OWE::Served, TEXT("character"), TEXT("ow_a_test"),
			{ OWE::SetString(TEXT("name"), TEXT("Bo")) }, {}, false },
		{ TEXT("a number that is not finite"), OWE::Served, TEXT("character"), TEXT("ow_w_test"),
			{ OWE::SetNumber(TEXT("x_weight"), std::numeric_limits<double>::infinity()) }, {}, false },
	};

	for (const FCase& Case : Cases)
	{
		const FString What(Case.Label);
		const FOWClientConfig Config = OWE::MakeConfig(Case.Key, TEXT("1234"));

		bool bBegun = false;
		FString Reason;
		UOWEdit* Edit = OWE::CallBeginEdit(*this, Case.Element, bBegun, Reason);
		if (!TestNotNull(What + TEXT(": an edit"), Edit)) continue;
		TStrongObjectPtr<UOWEdit> Keep(Edit);
		OnlyWorlds::OWEdit Core = OnlyWorlds::OWEdit::Begin(OWE::Parse(OWE::Utf8(Case.Element)));
		for (const OWE::FStep& S : Case.Steps)
		{
			FString Ignored;
			OWE::NodeStep(*this, Edit, S, Ignored);
			OWE::CoreStep(*this, Core, S);
		}

		const int32 Rounds = Case.bAgain ? 2 : 1;
		OWE::FNodeSide Node;
		OWE::FCoreSide CoreSide(Config);
		OWE::Script(*Node.Fake, Case.Answers);
		OWE::Script(*CoreSide.Fake, Case.Answers);
		for (int32 Round = 1; Round <= Rounds; ++Round)
		{
			const FString At = What + FString::Printf(TEXT(", commit %d"), Round);
			if (Round == 2)
			{
				FString Ignored;
				OWE::NodeStep(*this, Edit, OWE::SetInt(TEXT("level"), 4), Ignored);
				OWE::CoreStep(*this, Core, OWE::SetInt(TEXT("level"), 4));
				Node.Probe->Successes = Node.Probe->Failures = 0;
				CoreSide.Answers = 0;
			}
			UOWClientWrite* Made = UOWClientWrite::CommitEdit(Config, Edit, Case.Type);
			Node.Go(Made);
			Core.Commit(*CoreSide.Client, OWE::Utf8(Case.Type), CoreSide.Handler());
			TestEqual(At + TEXT(": the requests the core sends"), OWE::Lines(*Node.Fake), OWE::Lines(*CoreSide.Fake));
			OWE::SameAnswer(*this, At, Node, CoreSide, /*bNullIsEmpty=*/true);
			OWE::SameSession(*this, At + TEXT(", after"), Edit, Core);
		}
	}

	// A change made while the patch is in flight stays pending, on both.
	{
		const FOWClientConfig Config = OWE::MakeConfig(TEXT("ow_w_test"), TEXT("1234"));
		bool bBegun = false;
		FString Reason;
		UOWEdit* Edit = OWE::CallBeginEdit(*this, OWE::Served, bBegun, Reason);
		if (TestNotNull(TEXT("in flight: an edit"), Edit))
		{
			TStrongObjectPtr<UOWEdit> Keep(Edit);
			OnlyWorlds::OWEdit Core = OnlyWorlds::OWEdit::Begin(OWE::Parse(OWE::Utf8(OWE::Served)));
			FString Ignored;
			OWE::NodeStep(*this, Edit, OWE::SetString(TEXT("name"), TEXT("Bo")), Ignored);
			OWE::CoreStep(*this, Core, OWE::SetString(TEXT("name"), TEXT("Bo")));
			OWE::FNodeSide Node;
			OWE::FCoreSide CoreSide(Config);
			Node.Fake->bLater = CoreSide.Fake->bLater = true;
			Node.Fake->Fallback = CoreSide.Fake->Fallback = OWE::Respond(200, Landed);
			Node.Go(UOWClientWrite::CommitEdit(Config, Edit, TEXT("character")));
			Core.Commit(*CoreSide.Client, "character", CoreSide.Handler());
			OWE::NodeStep(*this, Edit, OWE::SetInt(TEXT("level"), 5), Ignored);
			OWE::CoreStep(*this, Core, OWE::SetInt(TEXT("level"), 5));
			TestEqual(TEXT("in flight: nothing answered before the pump"), Node.Probe->Answers(), 0);
			Node.Fake->Pump();
			CoreSide.Fake->Pump();
			OWE::SameAnswer(*this, TEXT("in flight"), Node, CoreSide, true);
			OWE::SameSession(*this, TEXT("in flight, after"), Edit, Core);
		}
	}

	// The node's own refusals, the two the core cannot see: no edit, and text BeginEdit could not parse.
	{
		OWE::FNodeSide Node;
		Node.Go(UOWClientWrite::CommitEdit(OWE::MakeConfig(TEXT("ow_w_test")), nullptr, TEXT("character")));
		TestEqual(TEXT("no edit: OnFailure once"), Node.Probe->Failures, 1);
		TestTrue(TEXT("no edit: a refusal"), Node.Probe->Error.Kind == EOWApiErrorKind::Refused);
		TestTrue(TEXT("no edit: nothing was sent, it says"), Node.Probe->Error.Message.EndsWith(TEXT("Nothing was sent.")));
		TestEqual(TEXT("no edit: nothing sent"), static_cast<int32>(Node.Fake->Sent.size()), 0);
	}
	{
		bool bBegun = true;
		FString Reason;
		UOWEdit* Edit = OWE::CallBeginEdit(*this, TEXT("{\"id\": "), bBegun, Reason);
		TStrongObjectPtr<UOWEdit> Keep(Edit);
		OWE::FNodeSide Node;
		Node.Go(UOWClientWrite::CommitEdit(OWE::MakeConfig(TEXT("ow_w_test")), Edit, TEXT("character")));
		TestEqual(TEXT("not JSON: OnFailure once"), Node.Probe->Failures, 1);
		TestTrue(TEXT("not JSON: a refusal"), Node.Probe->Error.Kind == EOWApiErrorKind::Refused);
		TestTrue(TEXT("not JSON: BeginEdit's reason, got ") + Node.Probe->Error.Message, Node.Probe->Error.Message.StartsWith(Reason));
		TestEqual(TEXT("not JSON: nothing sent"), static_cast<int32>(Node.Fake->Sent.size()), 0);
	}
	return true;
}

// -- the draught against the core's ----------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWClientDraughtNodeTest, "OnlyWorlds.Client.Draught", OWE::EditTestFlags)
bool FOWClientDraughtNodeTest::RunTest(const FString& Parameters)
{
	const char* const Packet = R"({"self": {"element": {"id": "c1", "name": "Ana"}}, "knowledge": [], "cut": [], "world": {"name": "W"}})";

	FOWDraughtPolicy PolicyNone;
	FOWDraughtPolicy PolicyEvery;
	PolicyEvery.Components = { TEXT("self"), TEXT("knowledge"), TEXT("events") };
	PolicyEvery.Mode = TEXT("act");
	PolicyEvery.bHasAsOf = true;
	PolicyEvery.AsOf = -12;
	PolicyEvery.Undated = TEXT("exclude");
	PolicyEvery.Since = TEXT("2026-01-01T00:00:00Z");
	PolicyEvery.bHasBudget = true;
	PolicyEvery.Budget = 20;
	PolicyEvery.bHasDepth = true;
	PolicyEvery.Depth = 0;
	PolicyEvery.bCompact = true;
	PolicyEvery.Lens = TEXT("l1");
	FOWDraughtPolicy PolicyUnflagged = PolicyEvery;  // each number given, none flagged: none sent
	PolicyUnflagged.bHasAsOf = PolicyUnflagged.bHasBudget = PolicyUnflagged.bHasDepth = false;
	FOWDraughtPolicy PolicyEmptyComponent;
	PolicyEmptyComponent.Components = { TEXT("self"), TEXT("") };
	FOWDraughtPolicy PolicyComma;
	PolicyComma.Components = { TEXT("self,knowledge") };

	struct FCase
	{
		const TCHAR* Label;
		const TCHAR* Key;
		const TCHAR* WorldId;
		const TCHAR* CharacterId;
		FOWDraughtPolicy Policy;
		int AnswerStatus;
	};
	const TArray<FCase> Cases = {
		{ TEXT("no policy"), TEXT("ow_w_test"), TEXT(""), TEXT("c1"), PolicyNone, 200 },
		{ TEXT("every key"), TEXT("ow_w_test"), TEXT(""), TEXT("c1"), PolicyEvery, 200 },
		{ TEXT("numbers given, none flagged"), TEXT("ow_w_test"), TEXT(""), TEXT("c1"), PolicyUnflagged, 200 },
		{ TEXT("a legacy key"), TEXT("0000000001"), TEXT(""), TEXT("c1"), PolicyNone, 200 },
		{ TEXT("a read key"), TEXT("ow_r_test"), TEXT(""), TEXT("c1"), PolicyEvery, 200 },
		{ TEXT("an account token with a world"), TEXT("ow_a_test"), TEXT("w1"), TEXT("c1"), PolicyEvery, 200 },
		{ TEXT("no key, a world"), TEXT(""), TEXT("w1"), TEXT("c1"), PolicyNone, 200 },
		{ TEXT("another's Character"), TEXT("ow_w_test"), TEXT(""), TEXT("c2"), PolicyNone, 404 },
		{ TEXT("an empty component"), TEXT("ow_w_test"), TEXT(""), TEXT("c1"), PolicyEmptyComponent, 200 },
		{ TEXT("a component with a comma"), TEXT("ow_w_test"), TEXT(""), TEXT("c1"), PolicyComma, 200 },
		{ TEXT("no Character"), TEXT("ow_w_test"), TEXT(""), TEXT(""), PolicyNone, 200 },
		{ TEXT("an id that is two segments"), TEXT("ow_w_test"), TEXT(""), TEXT("c1/x"), PolicyNone, 200 },
	};
	const std::string NotFound = R"({"error": {"type": "invalid_request", "code": "not_found", "message": "No such character."}})";

	for (const FCase& Case : Cases)
	{
		const FString What(Case.Label);
		const FOWClientConfig Config = OWE::MakeConfig(Case.Key, TEXT("1234"), Case.WorldId);
		const OnlyWorlds::OWResponse Answer = OWE::Respond(Case.AnswerStatus, Case.AnswerStatus == 200 ? std::string(Packet) : NotFound);
		OWE::FNodeSide Node;
		OWE::FCoreSide Core(Config);
		Node.Fake->Fallback = Core.Fake->Fallback = Answer;
		Node.Go(UOWClientRead::ReadDraught(Config, Case.CharacterId, Case.Policy));

		OnlyWorlds::OWDraughtPolicy P;
		for (const FString& C : Case.Policy.Components) P.components.push_back(OWE::Utf8(C));
		P.mode = OWE::Utf8(Case.Policy.Mode);
		if (Case.Policy.bHasAsOf) P.as_of = Case.Policy.AsOf;
		P.undated = OWE::Utf8(Case.Policy.Undated);
		P.since = OWE::Utf8(Case.Policy.Since);
		if (Case.Policy.bHasBudget) P.budget = Case.Policy.Budget;
		if (Case.Policy.bHasDepth) P.depth = Case.Policy.Depth;
		P.compact = Case.Policy.bCompact;
		P.lens = OWE::Utf8(Case.Policy.Lens);
		Core.Client->Draught(OWE::Utf8(Case.CharacterId), P, Core.Handler());

		TestEqual(What + TEXT(": the request the core sends"), OWE::Lines(*Node.Fake), OWE::Lines(*Core.Fake));
		OWE::SameAnswer(*this, What, Node, Core, /*bNullIsEmpty=*/false);
	}
	return true;
}

// -- the raw request against the core's -------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWClientRequestNodeTest, "OnlyWorlds.Client.Request", OWE::EditTestFlags)
bool FOWClientRequestNodeTest::RunTest(const FString& Parameters)
{
	FOWRequestOptions OptNone;
	FOWRequestOptions OptQuery;
	OptQuery.Query = TEXT("limit=2&type=character");
	FOWRequestOptions OptWrite;
	OptWrite.BodyJson = TEXT(R"({"name": null, "change_seq": 4, "x_a": [1, 2.50]})");
	OptWrite.IdempotencyKey = TEXT("k1");
	OptWrite.bHasIfMatch = true;
	OptWrite.IfMatch = 4;
	OptWrite.bWrite = OptWrite.bElementWrite = OptWrite.bProposable = true;
	FOWRequestOptions OptTag;
	OptTag.IfNoneMatch = TEXT("W/\"7\"");
	FOWRequestOptions OptWorldRead;
	OptWorldRead.bWorldRead = true;
	FOWRequestOptions OptTokenWorld;
	OptTokenWorld.AccountToken = EOWAccountTokenRoute::World;
	FOWRequestOptions OptTokenPath;
	OptTokenPath.AccountToken = EOWAccountTokenRoute::Path;
	FOWRequestOptions OptNoAuth;
	OptNoAuth.bAuth = false;
	FOWRequestOptions OptNotJson;
	OptNotJson.BodyJson = TEXT("{\"name\": ");
	FOWRequestOptions OptNegativeMatch;
	OptNegativeMatch.bHasIfMatch = true;
	OptNegativeMatch.IfMatch = -1;

	struct FCase
	{
		const TCHAR* Label;
		const TCHAR* Key;
		const TCHAR* WorldId;
		const TCHAR* Method;
		const TCHAR* Path;
		FOWRequestOptions Options;
		int AnswerStatus;
		const char* AnswerBody;
		bool bNodeRefuses;  // the node's own refusal: the core never sees the call
	};
	const TArray<FCase> Cases = {
		{ TEXT("a GET"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/world/hidden"), OptNone, 200, R"({"data": [1, 2.0]})", false },
		{ TEXT("a GET with a query"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/character/"), OptQuery, 200, R"({"data": []})", false },
		{ TEXT("GET /me"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/me/"), OptNone, 200, R"({"kind": "owner"})", false },
		{ TEXT("a write, every header"), TEXT("ow_w_test"), TEXT(""), TEXT("PATCH"), TEXT("/character/c1/"), OptWrite, 200, R"({"id": "c1"})", false },
		{ TEXT("a write that became a proposal"), TEXT("ow_w_test"), TEXT(""), TEXT("PATCH"), TEXT("/character/c1/"), OptWrite, 202,
			R"({"proposal": {"id": "p1"}})", false },
		{ TEXT("a 204"), TEXT("ow_w_test"), TEXT(""), TEXT("DELETE"), TEXT("/character/c1/"), OptNone, 204, "", false },
		{ TEXT("a 304 under If-None-Match"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/changes/"), OptTag, 304, "", false },
		{ TEXT("a 304 with no tag"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/changes/"), OptNone, 304, "", false },
		{ TEXT("a 404"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/character/c9/"), OptNone, 404,
			R"({"error": {"type": "invalid_request", "code": "not_found", "message": "No such character."}})", false },
		{ TEXT("a keyless world read"), TEXT(""), TEXT("w1"), TEXT("GET"), TEXT("/character/"), OptWorldRead, 200, R"({"data": []})", false },
		{ TEXT("a keyless read of no world route"), TEXT(""), TEXT("w1"), TEXT("GET"), TEXT("/members/"), OptNone, 200, "{}", false },
		{ TEXT("an account token, a world route"), TEXT("ow_a_test"), TEXT("w1"), TEXT("GET"), TEXT("/lenses/"), OptTokenWorld, 200, "{}", false },
		{ TEXT("an account token, a path route"), TEXT("ow_a_test"), TEXT(""), TEXT("GET"), TEXT("/worlds/w1/lenses/"), OptTokenPath, 200, "{}", false },
		{ TEXT("an account token, no such route"), TEXT("ow_a_test"), TEXT("w1"), TEXT("GET"), TEXT("/world/hidden"), OptNone, 200, "{}", false },
		{ TEXT("no credential"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/health/"), OptNoAuth, 200, R"({"status": "ok"})", false },
		{ TEXT("a legacy key's GET"), TEXT("0000000001"), TEXT(""), TEXT("GET"), TEXT("/world/"), OptNone, 200, "{}", false },
		{ TEXT("another method"), TEXT("ow_w_test"), TEXT(""), TEXT("get"), TEXT("/world/"), OptNone, 200, "{}", false },
		{ TEXT("a path with no slash"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("world/"), OptNone, 200, "{}", false },
		{ TEXT("a path with a query"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/world/?a=1"), OptNone, 200, "{}", false },
		{ TEXT("a body on a GET"), TEXT("ow_w_test"), TEXT(""), TEXT("GET"), TEXT("/world/"), OptWrite, 200, "{}", false },
		{ TEXT("a negative If-Match"), TEXT("ow_w_test"), TEXT(""), TEXT("PATCH"), TEXT("/character/c1/"), OptNegativeMatch, 200, "{}", false },
		{ TEXT("a body that is not JSON"), TEXT("ow_w_test"), TEXT(""), TEXT("POST"), TEXT("/character/"), OptNotJson, 200, "{}", true },
	};

	for (const FCase& Case : Cases)
	{
		const FString What(Case.Label);
		FOWClientConfig Config = OWE::MakeConfig(Case.Key, TEXT("1234"), Case.WorldId);
		Config.bAgent = true;
		Config.Client = TEXT("my-game");
		OWE::FNodeSide Node;
		OWE::FCoreSide Core(Config);
		OnlyWorlds::OWResponse Answer = OWE::Respond(Case.AnswerStatus, Case.AnswerBody);
		if (Case.AnswerStatus == 304) Answer.headers.emplace_back("ETag", "W/\"7\"");
		Node.Fake->Fallback = Core.Fake->Fallback = Answer;
		Node.Go(UOWClientRequest::SendRequest(Config, Case.Method, Case.Path, Case.Options));

		if (Case.bNodeRefuses)
		{
			TestEqual(What + TEXT(": OnFailure once"), Node.Probe->Failures, 1);
			TestTrue(What + TEXT(": a refusal"), Node.Probe->Error.Kind == EOWApiErrorKind::Refused);
			TestTrue(What + TEXT(": the pin named, got ") + Node.Probe->Error.Message, Node.Probe->Error.Message.Contains(TEXT("BodyJson is not JSON text")));
			TestEqual(What + TEXT(": status 0"), Node.Probe->Status, 0);
			TestEqual(What + TEXT(": nothing sent"), static_cast<int32>(Node.Fake->Sent.size()), 0);
			continue;
		}

		OnlyWorlds::OWRequestOptions O;
		O.query = OWE::Utf8(Case.Options.Query);
		if (!Case.Options.BodyJson.IsEmpty()) O.body = OWE::Parse(OWE::Utf8(Case.Options.BodyJson));
		O.idempotency_key = OWE::Utf8(Case.Options.IdempotencyKey);
		if (Case.Options.bHasIfMatch) O.if_match = Case.Options.IfMatch;
		O.if_none_match = OWE::Utf8(Case.Options.IfNoneMatch);
		O.write = Case.Options.bWrite;
		O.element_write = Case.Options.bElementWrite;
		O.proposable = Case.Options.bProposable;
		O.world_read = Case.Options.bWorldRead;
		O.account_token = Case.Options.AccountToken == EOWAccountTokenRoute::World ? OnlyWorlds::OWAccountTokenRoute::World
			: Case.Options.AccountToken == EOWAccountTokenRoute::Path ? OnlyWorlds::OWAccountTokenRoute::Path
			: OnlyWorlds::OWAccountTokenRoute::None;
		O.auth = Case.Options.bAuth;
		Core.Client->Request(OWE::Utf8(Case.Method), OWE::Utf8(Case.Path), O, Core.Handler());

		TestEqual(What + TEXT(": the request the core sends"), OWE::Lines(*Node.Fake), OWE::Lines(*Core.Fake));
		OWE::SameAnswer(*this, What, Node, Core, /*bNullIsEmpty=*/false);
		const int32 Want = Core.Reply.response ? Core.Reply.response->status : 0;
		TestEqual(What + TEXT(": the status is the core's response's"), Node.Probe->Status, Want);
	}
	return true;
}

// -- the three factories as a graph's async node finds them ---------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWEditNodesFactoriesTest, "OnlyWorlds.Edit.Factories", OWE::EditTestFlags)
bool FOWEditNodesFactoriesTest::RunTest(const FString& Parameters)
{
	struct FFactory
	{
		UClass* Class;
		const TCHAR* Name;
		TArray<const TCHAR*> Pins;  // the inputs, in order
	};
	const TArray<FFactory> Factories = {
		{ UOWClientWrite::StaticClass(), TEXT("CommitEdit"), { TEXT("Config"), TEXT("Edit"), TEXT("Type") } },
		{ UOWClientRead::StaticClass(), TEXT("ReadDraught"), { TEXT("Config"), TEXT("CharacterId"), TEXT("Policy") } },
		{ UOWClientRequest::StaticClass(), TEXT("SendRequest"), { TEXT("Config"), TEXT("Method"), TEXT("Path"), TEXT("Options") } },
	};
	for (const FFactory& F : Factories)
	{
		const FString What(F.Name);
		UFunction* Func = F.Class->FindFunctionByName(F.Name);
		if (!TestNotNull(What + TEXT(": a UFUNCTION"), Func)) continue;
		TestTrue(What + TEXT(": static and BlueprintCallable"), Func->HasAllFunctionFlags(FUNC_Static | FUNC_BlueprintCallable | FUNC_Public));
#if WITH_EDITOR
		TestTrue(What + TEXT(": BlueprintInternalUseOnly, so the async node stands for it"), Func->HasMetaData(TEXT("BlueprintInternalUseOnly")));
#endif
		const FObjectProperty* Ret = CastField<FObjectProperty>(Func->GetReturnProperty());
		TestTrue(What + TEXT(": returns its own node class"), Ret && Ret->PropertyClass == F.Class);
		int32 I = 0;
		for (TFieldIterator<FProperty> It(Func); It && !It->HasAnyPropertyFlags(CPF_ReturnParm); ++It, ++I)
		{
			if (I < F.Pins.Num()) TestEqual(What + FString::Printf(TEXT(": pin %d"), I), It->GetName(), FString(F.Pins[I]));
		}
		TestEqual(What + TEXT(": its pins"), I, F.Pins.Num());
	}
	const UFunction* Commit = UOWClientWrite::StaticClass()->FindFunctionByName(TEXT("CommitEdit"));
	const FObjectProperty* EditPin = Commit ? CastField<FObjectProperty>(Commit->FindPropertyByName(TEXT("Edit"))) : nullptr;
	TestTrue(TEXT("CommitEdit: Edit is a UOWEdit"), EditPin && EditPin->PropertyClass == UOWEdit::StaticClass());
	return true;
}

#endif
