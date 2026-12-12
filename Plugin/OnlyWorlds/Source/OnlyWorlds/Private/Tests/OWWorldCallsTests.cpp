// The world's own calls on Blueprints, each held to the core's own answer on the same input: the PatchWorld node (the
// world's settings), the CreateAccountWorld node (a new world on an account) and ListAccountWorlds' keys, and the two
// world calls UOWWorld::RemoveElement (in memory) and UOWLibrary::DeleteElementFromFolder (on disk).
//
// The async nodes as the edit session's tests hold theirs (OWEditNodesTests.cpp): each made by its factory, watched by
// a listener bound as a graph binds one, given a fake transport and activated, against the core's OWClient built from
// the same config (OWClientShared::CoreConfig) on a second fake with the same script; what the node sends (method,
// URL, headers in order, body) must be what the core sends, and what it answers the core's answer. The two world calls
// are called as a graph calls them (OWBlueprintCall.h: the UFUNCTION found by name, its parameters set by property,
// ProcessEvent), against the core's OWWorld on a twin of the same folder. Every folder is written under the host's
// Saved/OWTests/ and removed after. No test here touches the network.
//
// Every helper of this file is in the namespace OWWorldCallsTest (OWC below), never at file scope (C4459).

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

#include "OWBlueprintCall.h"
#include "OWClient.h"
#include "OWClientNodes.h"
#include "OWClientShared.h"
#include "OWConvert.h"
#include "OWEditNodesProbe.h"
#include "OWFakeTransport.h"
#include "OWJson.h"
#include "OWLibrary.h"
#include "OWSignInNodes.h"
#include "OWTestPaths.h"
#include "OWTransport.h"
#include "OWWorld.h"
#include "OWWorldCallsProbe.h"
#include "OWWorldObject.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWWorldCallsTest
{
	using OnlyWorlds::OWJsonValue;
	using OWConvert::Str;
	using OWConvert::Utf8;

	constexpr EAutomationTestFlags CallsTestFlags =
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

	FOWClientConfig MakeConfig(const TCHAR* Key, const TCHAR* Pin, const TCHAR* WorldId, bool bAgent)
	{
		FOWClientConfig Out;
		Out.ApiKey = Key;
		Out.ApiPin = Pin;
		Out.World = WorldId;
		Out.BaseUrl = Str(std::string(KeelRoot));
		if (bAgent)
		{
			Out.bAgent = true;
			Out.Client = TEXT("my-game");
		}
		return Out;
	}

	// A request as "METHOD url|Name=Value; Name=Value|body", the headers in the order sent.
	TArray<FString> Lines(const OWClientNodesTest::FFakeTransport& Fake)
	{
		TArray<FString> Out;
		for (const OnlyWorlds::OWRequest& Sent : Fake.Sent)
		{
			std::string Line = Sent.method + " " + Sent.url + "|";
			for (size_t I = 0; I < Sent.headers.size(); ++I) Line += (I ? "; " : "") + Sent.headers[I].first + "=" + Sent.headers[I].second;
			Line += "|" + (Sent.body ? *Sent.body : std::string("<none>"));
			Out.Add(Str(Line));
		}
		return Out;
	}

	// The core's side of one call: a client built from the same config, its own fake with the same answer, its reply kept.
	template <typename T>
	struct FCoreSide
	{
		std::shared_ptr<OWClientNodesTest::FFakeTransport> Fake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		std::unique_ptr<OnlyWorlds::OWClient> Client;
		int32 Answers = 0;
		OnlyWorlds::OWReply<T> Reply;

		explicit FCoreSide(const FOWClientConfig& Config)
		{
			Client = std::make_unique<OnlyWorlds::OWClient>(OWClientShared::CoreConfig(Config, Fake));
		}

		OnlyWorlds::OWHandler<T> Handler()
		{
			return [this](OnlyWorlds::OWReply<T> R)
			{
				++Answers;
				Reply = std::move(R);
			};
		}
	};

	// The node's failure against the core's: the error as ErrorOf gives it.
	void SameError(FAutomationTestBase& Test, const FString& What, const FOWApiError& Got, const OnlyWorlds::OWApiError& CoreError)
	{
		const FOWApiError Want = OWClientShared::ErrorOf(CoreError);
		Test.TestEqual(What + TEXT(": the core's error line"), Got.Line, Want.Line);
		Test.TestTrue(What + TEXT(": the core's error kind"), Got.Kind == Want.Kind);
		Test.TestEqual(What + TEXT(": the core's status"), Got.Status, Want.Status);
		Test.TestEqual(What + TEXT(": the core's code"), Got.Code, Want.Code);
		Test.TestEqual(What + TEXT(": the core's param"), Got.Param, Want.Param);
	}

	// One account world row against the core's, every member.
	void SameRow(FAutomationTestBase& Test, const FString& What, const FOWAccountWorld& Got, const OnlyWorlds::OWAccountWorld& Want)
	{
		Test.TestEqual(What + TEXT(": Id"), Got.Id, Str(Want.id));
		Test.TestEqual(What + TEXT(": Name"), Got.Name, Str(Want.name));
		Test.TestEqual(What + TEXT(": Role"), Got.Role, Str(Want.role));
		Test.TestEqual(What + TEXT(": bPublicRead"), Got.bPublicRead, Want.public_read);
		Test.TestEqual(What + TEXT(": MemberRole"), Got.MemberRole, Want.member_role ? Str(*Want.member_role) : FString());
		Test.TestEqual(What + TEXT(": bKeysServed"), Got.bKeysServed, Want.keys.has_value());
		const int32 KeyCount = Want.keys ? static_cast<int32>(Want.keys->size()) : 0;
		if (!Test.TestEqual(What + TEXT(": the keys"), Got.Keys.Num(), KeyCount)) return;
		for (int32 I = 0; I < KeyCount; ++I)
		{
			const OnlyWorlds::OWAccountWorldKey& K = (*Want.keys)[I];
			const FString At = What + FString::Printf(TEXT(": key %d "), I);
			Test.TestEqual(At + TEXT("Name"), Got.Keys[I].Name, Str(K.name));
			Test.TestEqual(At + TEXT("Last4"), Got.Keys[I].Last4, Str(K.last4));
			Test.TestEqual(At + TEXT("Scope"), Got.Keys[I].Scope, Str(K.scope));
			Test.TestEqual(At + TEXT("bRevoked"), Got.Keys[I].bRevoked, K.revoked);
			Test.TestEqual(At + TEXT("bEnded"), Got.Keys[I].bEnded, K.ended);
		}
	}

	// -- a world folder, twice -------------------------------------------------------------------------------------------

	// The folder's files by their path inside it, read back from disk ("/" between segments), sorted.
	TArray<FString> FilesIn(const FString& Root)
	{
		TArray<FString> Found;
		IFileManager::Get().FindFilesRecursive(Found, *Root, TEXT("*"), /*Files=*/true, /*Directories=*/false);
		TArray<FString> Out;
		for (FString& Full : Found)
		{
			FPaths::NormalizeFilename(Full);
			FString Rel = Full;
			FPaths::MakePathRelativeTo(Rel, *(Root + TEXT("/")));
			Out.Add(Rel);
		}
		Out.Sort();
		return Out;
	}

	void WriteFolder(const FString& Root, const TArray<TPair<FString, FString>>& Files)
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
		IFileManager::Get().MakeDirectory(*Root, true);
		for (const TPair<FString, FString>& F : Files)
		{
			FFileHelper::SaveStringToFile(F.Value, *(Root / F.Key), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	}

	FString Body(const TCHAR* Id, const TCHAR* Name) { return FString::Printf(TEXT("{\"id\": \"%s\", \"name\": \"%s\"}"), Id, Name); }

	// The ids of a world, in its order.
	TArray<FString> IdsOf(const OnlyWorlds::OWWorld& World)
	{
		TArray<FString> Out;
		for (const OnlyWorlds::OWElement& E : World.elements) Out.Add(Str(E.Id()));
		return Out;
	}

	bool CallRemove(FAutomationTestBase& Test, UOWWorld* World, const FString& Id)
	{
		OWBlueprintTest::FCall Call(Test, UOWWorld::StaticClass(), TEXT("RemoveElement"), World, /*bPure=*/false);
		Call.SetString(TEXT("Id"), Id);
		Call.Invoke();
		return Call.ReturnBool();
	}

	bool CallDelete(FAutomationTestBase& Test, const FString& Folder, const FString& Id, FString& Error)
	{
		OWBlueprintTest::FCall Call(Test, UOWLibrary::StaticClass(), TEXT("DeleteElementFromFolder"), nullptr, /*bPure=*/false);
		Call.SetString(TEXT("Folder"), Folder);
		Call.SetString(TEXT("Id"), Id);
		Call.Invoke();
		Error = Call.Out<FStrProperty>(TEXT("Error"));
		return Call.ReturnBool();
	}
}

namespace OWC = OWWorldCallsTest;

// -- PatchWorld against the core's ------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWWorldSettingsNodeTest, "OnlyWorlds.World.Settings", OWC::CallsTestFlags)
bool FOWWorldSettingsNodeTest::RunTest(const FString& Parameters)
{
	const char* const Served = R"({"id": "w1", "name": "Ostvik", "time_range_current": 1204, "x_weather": "rain", "updated_at": "2026-12-12T20:00:00Z"})";
	const char* const OwnerOnly = R"({"error": {"type": "permission_error", "code": "owner_only", "message": "Only the owner may change this."}})";
	const char* const Unprocessable = R"({"error": {"type": "invalid_request", "code": "invalid", "message": "Not a whole number.", "param": "time_range_current"}})";
	const TCHAR* const Now = TEXT(R"({"time_range_current": 1204})");
	const TCHAR* const ReadBack = TEXT(R"({"id": "w1", "name": "Ostvik", "slug": "ostvik", "public_page": true, "public_read": false, )"
		R"("agent_narrator_rule": "named", "agent_writes_proposed": false, "origin": {"source": null}, "counts": {"character": 3}, )"
		R"("created_at": "2026-01-01T00:00:00Z", "updated_at": "2026-01-02T00:00:00Z", "world": "w1", "type": "world", "change_seq": 4, )"
		R"("known_of": false, "time_range_current": 12, "x_weather": "rain", "owner_character": "c1"})");

	struct FCase
	{
		const TCHAR* Label;
		const TCHAR* Key;
		const TCHAR* WorldId;
		bool bAgent;
		const TCHAR* Partial;
		int AnswerStatus;
		const char* AnswerBody;
		bool bNodeRefuses;  // the node's own refusal: the core never sees the call
	};
	const TArray<FCase> Cases = {
		{ TEXT("the world's now moved"), TEXT("ow_w_test"), TEXT(""), false, Now, 200, Served, false },
		{ TEXT("a ReadWorld body sent back whole"), TEXT("ow_w_test"), TEXT(""), false, ReadBack, 200, Served, false },
		{ TEXT("extension keys and a null"), TEXT("ow_w_test"), TEXT(""), false,
			TEXT(R"({"x_a": null, "atlas_b": {"k": [1, 2.50]}, "shadow_c": "s", "description": null})"), 200, Served, false },
		{ TEXT("source and producer"), TEXT("ow_w_test"), TEXT(""), false,
			TEXT(R"({"source": {"server": "https://www.onlyworlds.com", "world": "w0", "at": "2026-10-23T08:00:00Z"}, "producer": null})"), 200, Served, false },
		{ TEXT("a number past 2^53"), TEXT("ow_w_test"), TEXT(""), false, TEXT(R"({"time_range_current": 9007199254740993})"), 200, Served, false },
		{ TEXT("an agent's config"), TEXT("ow_w_test"), TEXT(""), true, Now, 200, Served, false },
		{ TEXT("a legacy key"), TEXT("0000000001"), TEXT(""), false, Now, 200, Served, false },
		{ TEXT("a member's key, owner only"), TEXT("ow_w_test"), TEXT(""), false, TEXT(R"({"owner_character": "c2"})"), 403, OwnerOnly, false },
		{ TEXT("a bad value"), TEXT("ow_w_test"), TEXT(""), false, TEXT(R"({"time_range_current": "soon"})"), 422, Unprocessable, false },
		{ TEXT("an account token with a world"), TEXT("ow_a_test"), TEXT("w1"), false, Now, 200, Served, false },
		{ TEXT("no key, a world"), TEXT(""), TEXT("w1"), false, Now, 200, Served, false },
		{ TEXT("a body that is a list"), TEXT("ow_w_test"), TEXT(""), false, TEXT("[1]"), 200, Served, false },
		{ TEXT("no body"), TEXT("ow_w_test"), TEXT(""), false, TEXT(""), 200, Served, false },
		{ TEXT("text that is not JSON"), TEXT("ow_w_test"), TEXT(""), false, TEXT(R"({"name": )"), 200, Served, true },
	};

	for (const FCase& Case : Cases)
	{
		const FString What(Case.Label);
		const FOWClientConfig Config = OWC::MakeConfig(Case.Key, TEXT("1234"), Case.WorldId, Case.bAgent);
		const OnlyWorlds::OWResponse Answer = OWC::Respond(Case.AnswerStatus, Case.AnswerBody);

		auto NodeFake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		NodeFake->Fallback = Answer;
		TStrongObjectPtr<UOWEditNodesProbe> Probe(NewObject<UOWEditNodesProbe>(GetTransientPackage()));
		UOWClientWrite* Node = UOWClientWrite::PatchWorld(Config, Case.Partial);
		Probe->Watch(Node);
		Node->SetTransport(NodeFake);
		Node->Activate();

		if (Case.bNodeRefuses)
		{
			TestEqual(What + TEXT(": OnFailure once"), Probe->Failures, 1);
			TestTrue(What + TEXT(": a refusal"), Probe->Error.Kind == EOWApiErrorKind::Refused);
			TestTrue(What + TEXT(": the pin named, got ") + Probe->Error.Message, Probe->Error.Message.Contains(TEXT("PartialJson is not JSON text")));
			TestEqual(What + TEXT(": nothing sent"), static_cast<int32>(NodeFake->Sent.size()), 0);
			continue;
		}

		OWC::FCoreSide<OnlyWorlds::OWJsonValue> Core(Config);
		Core.Fake->Fallback = Answer;
		const FString PartialText(Case.Partial);
		const OnlyWorlds::OWJsonValue Partial = PartialText.IsEmpty() ? OnlyWorlds::OWJsonValue() : OWC::Parse(OWC::Utf8(PartialText));
		Core.Client->PatchWorld(Partial, Core.Handler());

		TestEqual(What + TEXT(": the request the core sends"), OWC::Lines(*NodeFake), OWC::Lines(*Core.Fake));
		TestEqual(What + TEXT(": answered once, as the core"), Probe->Answers(), Core.Answers);
		if (Core.Answers != 1) continue;
		if (Core.Reply.Ok())
		{
			TestEqual(What + TEXT(": OnSuccess, as the core succeeded"), Probe->Successes, 1);
			TestEqual(What + TEXT(": the world as the core answers it, as JSON text"), Probe->Json, OWC::Text(Core.Reply.value));
		}
		else
		{
			TestEqual(What + TEXT(": OnFailure, as the core failed"), Probe->Failures, 1);
			OWC::SameError(*this, What, Probe->Error, *Core.Reply.error);
		}
	}
	return true;
}

// -- CreateAccountWorld and ListAccountWorlds against the core's ------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWAccountCreateWorldNodeTest, "OnlyWorlds.Account.CreateWorld", OWC::CallsTestFlags)
bool FOWAccountCreateWorldNodeTest::RunTest(const FString& Parameters)
{
	const char* const Created = R"({"id": "018f0000-0000-7000-8000-0000000000w1", "name": "Ostvik", "role": "owner", "public_read": false, )"
		R"("keys": [{"name": "my-game", "last4": "abcd", "scope": "WRITE", "revoked": false, "ended": true}], "key": "ow_w_test_abcd"})";
	const char* const PinRequired = R"({"error": {"type": "invalid_request", "code": "pin_required", "message": "Set a PIN first.", "param": "pin"}})";
	const char* const BlankName = R"({"error": {"type": "invalid_request", "code": "invalid", "message": "A world needs a name.", "param": "name"}})";
	const char* const WorldsOnly = R"({"error": {"type": "permission_error", "code": "permission_error", "message": "This token reads worlds only."}})";
	const TCHAR* const Source = TEXT(R"({"server": "https://www.onlyworlds.com", "world": "w0", "at": "2026-10-23T08:00:00Z"})");
	const TCHAR* const Producer = TEXT(R"({"tool": "my-game", "version": "1.0.0", "input": "folder"})");

	auto Options = [](const TCHAR* Pin, const TCHAR* KeyName, const TCHAR* SourceJson, const TCHAR* ProducerJson)
	{
		FOWCreateAccountWorldOptions O;
		O.Pin = Pin;
		O.KeyName = KeyName;
		O.SourceJson = SourceJson;
		O.ProducerJson = ProducerJson;
		return O;
	};

	struct FCase
	{
		const TCHAR* Label;
		const TCHAR* Key;
		const TCHAR* WorldId;
		bool bAgent;
		const TCHAR* Name;
		FOWCreateAccountWorldOptions Opts;
		int AnswerStatus;
		const char* AnswerBody;
		bool bNodeRefuses;
	};
	const TArray<FCase> Cases = {
		{ TEXT("the name alone"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT(""), TEXT("")), 201, Created, false },
		{ TEXT("every option"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT("1234"), TEXT("my-game"), Source, Producer), 201, Created, false },
		{ TEXT("the PIN alone"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT("1234"), TEXT(""), TEXT(""), TEXT("")), 201, Created, false },
		{ TEXT("the key's name alone"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT("my-game"), TEXT(""), TEXT("")), 201, Created, false },
		{ TEXT("a source of null"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT("null"), TEXT("")), 201, Created, false },
		{ TEXT("the producer alone"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT(""), Producer), 201, Created, false },
		{ TEXT("an agent's config"), TEXT("ow_a_test"), TEXT(""), true, TEXT("Ostvik"), Options(TEXT("1234"), TEXT(""), TEXT(""), TEXT("")), 201, Created, false },
		{ TEXT("an account token with a world"), TEXT("ow_a_test"), TEXT("w1"), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT(""), TEXT("")), 201, Created, false },
		{ TEXT("a fresh account without its PIN"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT(""), TEXT("")), 422, PinRequired, false },
		{ TEXT("a blank name"), TEXT("ow_a_test"), TEXT(""), false, TEXT("  "), Options(TEXT(""), TEXT(""), TEXT(""), TEXT("")), 422, BlankName, false },
		{ TEXT("a sign-in's token"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT(""), TEXT("")), 403, WorldsOnly, false },
		{ TEXT("an answer that is no object"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT(""), TEXT("")), 201, "[]", false },
		{ TEXT("a source that is a list"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT("[1]"), TEXT("")), 201, Created, false },
		{ TEXT("a producer that is a string"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT(""), TEXT("\"x\"")), 201, Created, false },
		{ TEXT("a world key"), TEXT("ow_w_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT("1234"), TEXT(""), TEXT(""), TEXT("")), 201, Created, false },
		{ TEXT("no key"), TEXT(""), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT(""), TEXT("")), 201, Created, false },
		{ TEXT("a source that is not JSON"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), TEXT("{\"server\": "), TEXT("")), 201, Created, true },
		{ TEXT("a producer that is not JSON"), TEXT("ow_a_test"), TEXT(""), false, TEXT("Ostvik"), Options(TEXT(""), TEXT(""), Source, TEXT("{")), 201, Created, true },
	};

	for (const FCase& Case : Cases)
	{
		const FString What(Case.Label);
		const FOWClientConfig Config = OWC::MakeConfig(Case.Key, TEXT("9999"), Case.WorldId, Case.bAgent);
		const OnlyWorlds::OWResponse Answer = OWC::Respond(Case.AnswerStatus, Case.AnswerBody);

		auto NodeFake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		NodeFake->Fallback = Answer;
		TStrongObjectPtr<UOWWorldCallsProbe> Probe(NewObject<UOWWorldCallsProbe>(GetTransientPackage()));
		UOWClientCreateAccountWorld* Node = UOWClientCreateAccountWorld::CreateAccountWorld(Config, Case.Name, Case.Opts);
		Probe->Watch(Node);
		Node->SetTransport(NodeFake);
		Node->Activate();

		if (Case.bNodeRefuses)
		{
			TestEqual(What + TEXT(": OnFailure once"), Probe->Failures, 1);
			TestTrue(What + TEXT(": a refusal"), Probe->Error.Kind == EOWApiErrorKind::Refused);
			TestTrue(What + TEXT(": the pin named, got ") + Probe->Error.Message, Probe->Error.Message.Contains(TEXT("Json is not JSON text")));
			TestEqual(What + TEXT(": nothing sent"), static_cast<int32>(NodeFake->Sent.size()), 0);
			TestEqual(What + TEXT(": no key"), Probe->Created.Key, FString());
			continue;
		}

		OWC::FCoreSide<OnlyWorlds::OWAccountWorldCreated> Core(Config);
		Core.Fake->Fallback = Answer;
		OnlyWorlds::OWCreateAccountWorldOptions O;
		if (!Case.Opts.Pin.IsEmpty()) O.pin = OWC::Utf8(Case.Opts.Pin);
		if (!Case.Opts.KeyName.IsEmpty()) O.key_name = OWC::Utf8(Case.Opts.KeyName);
		if (!Case.Opts.SourceJson.IsEmpty()) O.source = OWC::Parse(OWC::Utf8(Case.Opts.SourceJson));
		if (!Case.Opts.ProducerJson.IsEmpty()) O.producer = OWC::Parse(OWC::Utf8(Case.Opts.ProducerJson));
		Core.Client->CreateAccountWorld(OWC::Utf8(Case.Name), O, Core.Handler());

		TestEqual(What + TEXT(": the request the core sends"), OWC::Lines(*NodeFake), OWC::Lines(*Core.Fake));
		TestEqual(What + TEXT(": answered once, as the core"), Probe->Answers(), Core.Answers);
		if (Core.Answers != 1) continue;
		if (Core.Reply.Ok())
		{
			TestEqual(What + TEXT(": OnSuccess, as the core succeeded"), Probe->Successes, 1);
			OWC::SameRow(*this, What, Probe->Created, Core.Reply.value);
			TestEqual(What + TEXT(": the write key"), Probe->Created.Key, OWC::Str(Core.Reply.value.key));
		}
		else
		{
			TestEqual(What + TEXT(": OnFailure, as the core failed"), Probe->Failures, 1);
			OWC::SameError(*this, What, Probe->Error, *Core.Reply.error);
			TestEqual(What + TEXT(": no key on a failure"), Probe->Created.Key, FString());
		}
	}

	// The list's rows carry each key's ended mark too, as the create's row does.
	const char* const Listed = R"({"data": [{"id": "w1", "name": "Ostvik", "role": "owner", "public_read": false, "keys": [)"
		R"({"name": "my-game", "last4": "abcd", "scope": "WRITE", "revoked": false, "ended": true}, )"
		R"({"name": "reader", "last4": "wxyz", "scope": "READ", "revoked": true, "ended": false}]}, )"
		R"({"id": "w2", "name": "Moppetopia", "role": "collaborator", "public_read": true, "member_role": "guest"}]})";
	for (const TCHAR* Key : { TEXT("ow_a_test"), TEXT("ow_w_test") })
	{
		const FString What = FString(TEXT("ListAccountWorlds, ")) + Key;
		const FOWClientConfig Config = OWC::MakeConfig(Key, TEXT(""), TEXT(""), false);
		auto NodeFake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		NodeFake->Fallback = OWC::Respond(200, Listed);
		TStrongObjectPtr<UOWWorldCallsProbe> Probe(NewObject<UOWWorldCallsProbe>(GetTransientPackage()));
		UOWClientListAccountWorlds* Node = UOWClientListAccountWorlds::ListAccountWorlds(Config);
		Probe->Watch(Node);
		Node->SetTransport(NodeFake);
		Node->Activate();

		OWC::FCoreSide<std::vector<OnlyWorlds::OWAccountWorld>> Core(Config);
		Core.Fake->Fallback = OWC::Respond(200, Listed);
		Core.Client->ListAccountWorlds(Core.Handler());

		TestEqual(What + TEXT(": the request the core sends"), OWC::Lines(*NodeFake), OWC::Lines(*Core.Fake));
		TestEqual(What + TEXT(": answered once, as the core"), Probe->Answers(), Core.Answers);
		if (Core.Answers != 1) continue;
		if (Core.Reply.Ok())
		{
			TestEqual(What + TEXT(": OnSuccess"), Probe->Successes, 1);
			if (!TestEqual(What + TEXT(": the rows"), Probe->Worlds.Num(), static_cast<int32>(Core.Reply.value.size()))) continue;
			for (int32 I = 0; I < Probe->Worlds.Num(); ++I)
			{
				OWC::SameRow(*this, What + FString::Printf(TEXT(", row %d"), I), Probe->Worlds[I], Core.Reply.value[I]);
			}
		}
		else
		{
			TestEqual(What + TEXT(": OnFailure"), Probe->Failures, 1);
			OWC::SameError(*this, What, Probe->Error, *Core.Reply.error);
		}
	}
	return true;
}

// -- RemoveElement and DeleteElementFromFolder against the core's -------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWWorldRemoveAndDeleteTest, "OnlyWorlds.World.RemoveAndDelete", OWC::CallsTestFlags)
bool FOWWorldRemoveAndDeleteTest::RunTest(const FString& Parameters)
{
	const FString Scratch = OWTestPaths::Scratch(TEXT("RemoveAndDelete"));
	const FString WorldJson = TEXT(R"({"id": "w1", "name": "Twins"})");
	const TArray<TPair<FString, FString>> Files = {
		{ TEXT("world.json"), WorldJson },
		{ TEXT("elements/character/wolf--00000001.json"), OWC::Body(TEXT("wolf-1"), TEXT("Wolf")) },
		{ TEXT("elements/character/wolf--00000002.json"), OWC::Body(TEXT("wolf-2"), TEXT("Wolf")) },
		{ TEXT("elements/location/ana--0000ab01.json"), OWC::Body(TEXT("ab01"), TEXT("Ana")) },
		{ TEXT("spatial/pin/x--000000x1.json"), OWC::Body(TEXT("x1"), TEXT("X")) },
		{ TEXT("elements/widget/x.json"), OWC::Body(TEXT("x1"), TEXT("X")) },
		{ TEXT("media/x.json"), OWC::Body(TEXT("x1"), TEXT("X")) },
		{ TEXT("elements/creature/wolf-upper.json"), OWC::Body(TEXT("Wolf-1"), TEXT("Wolf")) },
	};

	// In memory: the node's world and the core's, read from twin folders, put through the same removes.
	{
		const FString NodeRoot = Scratch / TEXT("memory-node");
		const FString CoreRoot = Scratch / TEXT("memory-core");
		OWC::WriteFolder(NodeRoot, Files);
		OWC::WriteFolder(CoreRoot, Files);
		FString OpenError;
		TStrongObjectPtr<UOWWorld> World(UOWLibrary::OpenWorldFolder(NodeRoot, OpenError));
		std::unique_ptr<OnlyWorlds::OWWorld> Core = OnlyWorlds::OWWorld::ReadFolder(OWConvert::Path(CoreRoot));
		if (!TestTrue(TEXT("both twins open: ") + OpenError, World.IsValid() && Core != nullptr)) return false;
		TestEqual(TEXT("the twins hold the same ids"), World->GetElementIds(TEXT("")), OWC::IdsOf(*Core));

		for (const TCHAR* Id : { TEXT("wolf-1"), TEXT("wolf-1"), TEXT("WOLF-2"), TEXT("ab01"), TEXT(""), TEXT("x1"), TEXT("nobody") })
		{
			const FString What = FString(TEXT("RemoveElement ")) + (*Id ? Id : TEXT("\"\""));
			const bool bNode = OWC::CallRemove(*this, World.Get(), Id);
			const bool bCore = Core->Remove(OWC::Utf8(Id));
			TestEqual(What + TEXT(": the core's answer"), bNode, bCore);
			TestEqual(What + TEXT(": the ids left, as the core's"), World->GetElementIds(TEXT("")), OWC::IdsOf(*Core));
			TestEqual(What + TEXT(": the count, as the core's"), World->GetElementCount(), static_cast<int32>(Core->elements.size()));
			TestFalse(What + TEXT(": no longer served"), World->HasElement(Id) && bNode);
		}
		TestEqual(TEXT("the files on disk stay"), OWC::FilesIn(NodeRoot), OWC::FilesIn(CoreRoot));
		TestTrue(TEXT("wolf-1's file stays on disk"), FPaths::FileExists(NodeRoot / TEXT("elements/character/wolf--00000001.json")));
	}

	// On disk: the node's delete against the core's, on twin folders, the answer, the error and every file left.
	{
		struct FDelete
		{
			const TCHAR* Label;
			const TCHAR* Id;
			bool bFolder;  // false: Folder is ""
		};
		const TArray<FDelete> Deletes = {
			{ TEXT("an element present"), TEXT("wolf-1"), true },
			{ TEXT("a second delete"), TEXT("wolf-1"), true },
			{ TEXT("one in another type's folder"), TEXT("ab01"), true },
			{ TEXT("an id in a file the reader serves and two it does not"), TEXT("x1"), true },
			{ TEXT("an id in another case"), TEXT("WOLF-2"), true },
			{ TEXT("an empty id"), TEXT(""), true },
			{ TEXT("an empty folder path"), TEXT("wolf-2"), false },
		};
		const FString NodeRoot = Scratch / TEXT("disk-node");
		const FString CoreRoot = Scratch / TEXT("disk-core");
		OWC::WriteFolder(NodeRoot, Files);
		OWC::WriteFolder(CoreRoot, Files);
		for (const FDelete& D : Deletes)
		{
			const FString What = FString(TEXT("DeleteElementFromFolder, ")) + D.Label;
			FString NodeError = TEXT("unset");
			const bool bNode = OWC::CallDelete(*this, D.bFolder ? NodeRoot : FString(), D.Id, NodeError);
			std::string CoreError = "unset";
			const bool bCore = OnlyWorlds::OWWorld::DeleteElement(D.bFolder ? OWConvert::Path(CoreRoot) : std::string(), OWC::Utf8(D.Id), &CoreError);
			TestEqual(What + TEXT(": the core's answer"), bNode, bCore);
			// The core's error names the folder it was given: the twin's, so the node's is read with its own root put back.
			TestEqual(What + TEXT(": the core's error"), NodeError.Replace(*NodeRoot, *CoreRoot), OWC::Str(CoreError));
			TestEqual(What + TEXT(": the files left, as the core's"), OWC::FilesIn(NodeRoot), OWC::FilesIn(CoreRoot));
		}
		TestFalse(TEXT("wolf-1's file is gone"), FPaths::FileExists(NodeRoot / TEXT("elements/character/wolf--00000001.json")));
		TestTrue(TEXT("world.json stays"), FPaths::FileExists(NodeRoot / TEXT("world.json")));
		TestTrue(TEXT("media/ stays"), FPaths::FileExists(NodeRoot / TEXT("media/x.json")));

		// A folder not there holds none; a world.json in another case is refused, nothing removed.
		FString MissingError = TEXT("unset");
		TestFalse(TEXT("a missing folder"), OWC::CallDelete(*this, Scratch / TEXT("not-there"), TEXT("wolf-2"), MissingError));
		std::string CoreMissing = "unset";
		OnlyWorlds::OWWorld::DeleteElement(OWConvert::Path(Scratch / TEXT("not-there")), "wolf-2", &CoreMissing);
		TestEqual(TEXT("a missing folder: the core's error"), MissingError, OWC::Str(CoreMissing));

		const FString CaseRoot = Scratch / TEXT("name-case");
		OWC::WriteFolder(CaseRoot, { { TEXT("world.json"), WorldJson }, { TEXT("Elements/character/wolf--0000wolf.json"), OWC::Body(TEXT("wolf"), TEXT("Wolf")) } });
		FString CaseError;
		const bool bCaseNode = OWC::CallDelete(*this, CaseRoot, TEXT("wolf"), CaseError);
		std::string CaseCore;
		const bool bCaseCore = OnlyWorlds::OWWorld::DeleteElement(OWConvert::Path(CaseRoot), "wolf", &CaseCore);
		TestEqual(TEXT("Elements/ in another case: the core's answer"), bCaseNode, bCaseCore);
		TestEqual(TEXT("Elements/ in another case: the core's error"), CaseError, OWC::Str(CaseCore));
		TestTrue(TEXT("Elements/ in another case: the error names name_case, got ") + CaseError, CaseError.Contains(TEXT("name_case")));
		TestTrue(TEXT("Elements/ in another case: the file stays"), FPaths::FileExists(CaseRoot / TEXT("Elements/character/wolf--0000wolf.json")));
	}

	// The two together, as the core's own comment has them: the world and its folder in step.
	{
		const FString Root = Scratch / TEXT("together");
		OWC::WriteFolder(Root, Files);
		FString OpenError;
		TStrongObjectPtr<UOWWorld> World(UOWLibrary::OpenWorldFolder(Root, OpenError));
		if (TestTrue(TEXT("together: opens"), World.IsValid()))
		{
			FString DeleteError;
			TestTrue(TEXT("together: removed from memory"), OWC::CallRemove(*this, World.Get(), TEXT("wolf-2")));
			TestTrue(TEXT("together: deleted from GetRoot's folder"), OWC::CallDelete(*this, World->GetRoot(), TEXT("wolf-2"), DeleteError));
			TStrongObjectPtr<UOWWorld> Back(UOWLibrary::OpenWorldFolder(Root, OpenError));
			TestTrue(TEXT("together: the folder read again holds it no more"), Back.IsValid() && !Back->HasElement(TEXT("wolf-2")));
			TestEqual(TEXT("together: the world and the folder hold the same ids"), Back.IsValid() ? Back->GetElementIds(TEXT("")) : TArray<FString>(),
				World->GetElementIds(TEXT("")));
		}
	}

	IFileManager::Get().DeleteDirectory(*Scratch, false, true);
	return true;
}

// -- the new calls as a graph finds them --------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWWorldCallsShapeTest, "OnlyWorlds.World.CallsShape", OWC::CallsTestFlags)
bool FOWWorldCallsShapeTest::RunTest(const FString& Parameters)
{
	struct FFactory
	{
		UClass* Class;
		const TCHAR* Name;
		TArray<const TCHAR*> Pins;  // the inputs, in order
	};
	const TArray<FFactory> Factories = {
		{ UOWClientWrite::StaticClass(), TEXT("PatchWorld"), { TEXT("Config"), TEXT("PartialJson") } },
		{ UOWClientCreateAccountWorld::StaticClass(), TEXT("CreateAccountWorld"), { TEXT("Config"), TEXT("Name"), TEXT("Options") } },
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
	const UFunction* Create = UOWClientCreateAccountWorld::StaticClass()->FindFunctionByName(TEXT("CreateAccountWorld"));
	const FStructProperty* OptionsPin = Create ? CastField<FStructProperty>(Create->FindPropertyByName(TEXT("Options"))) : nullptr;
	TestTrue(TEXT("CreateAccountWorld: Options is an FOWCreateAccountWorldOptions"), OptionsPin && OptionsPin->Struct == FOWCreateAccountWorldOptions::StaticStruct());
	const FMulticastDelegateProperty* Success = CastField<FMulticastDelegateProperty>(
		UOWClientCreateAccountWorld::StaticClass()->FindPropertyByName(TEXT("OnSuccess")));
	const FStructProperty* WorldPin = Success && Success->SignatureFunction
		? CastField<FStructProperty>(Success->SignatureFunction->FindPropertyByName(TEXT("World"))) : nullptr;
	TestTrue(TEXT("CreateAccountWorld: OnSuccess's World is an FOWAccountWorldCreated"), WorldPin && WorldPin->Struct == FOWAccountWorldCreated::StaticStruct());
	TestTrue(TEXT("FOWAccountWorldCreated is an FOWAccountWorld"), FOWAccountWorldCreated::StaticStruct()->IsChildOf(FOWAccountWorld::StaticStruct()));
	return true;
}

#endif
