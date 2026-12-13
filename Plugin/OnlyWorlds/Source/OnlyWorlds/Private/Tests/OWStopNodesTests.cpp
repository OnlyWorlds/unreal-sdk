// Stop on the async nodes (UOWClientNode::Stop, UOWSyncWorld::Stop, UOWHasWorldChanges::Stop), through the fake
// transport (OWFakeTransport.h) holding each answer: no test here touches the network. A node stopped in flight
// answers OnFailure once with kind Stopped, inside the call, and is let go; the late answer changes nothing and sends
// nothing more; a Stop before Activate or after the answer does nothing. A client node's Stop stops its own call only
// (one client per node); the sync nodes stop their cache's one client, so a tip read beside a sync on the same cache
// answers Stopped too. The join's keyless nodes answer Stopped themselves. One Stop is called through reflection, as a
// graph calls it.

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/GarbageCollection.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/WeakObjectPtrTemplates.h"

#include "OWClientNodes.h"
#include "OWConvert.h"
#include "OWFileNodes.h"
#include "OWFolderExportNode.h"
#include "OWJoinNodes.h"
#include "OWSignInNodes.h"
#include "OWSyncNodes.h"
#include "OWTransport.h"
#include "OWWorldCacheObject.h"
#include "OWClientNodesProbe.h"
#include "OWFakeTransport.h"
#include "OWFileNodesProbe.h"
#include "OWFolderExportNodeProbe.h"
#include "OWJoinNodesProbe.h"
#include "OWSyncProbe.h"
#include "OWTestPaths.h"

#include <memory>
#include <string>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWStopTest
{
	using OnlyWorlds::OWResponse;
	using OWConvert::Str;

	constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	const char* const KeelBase = "http://keel.test/api/v2";

	OWResponse Answer(int Status, const char* Body)
	{
		OWResponse R;
		R.status = Status;
		R.body = Body;
		return R;
	}

	FOWClientConfig Config(const TCHAR* Key)
	{
		FOWClientConfig C;
		C.ApiKey = Key;
		C.ApiPin = TEXT("1234");
		C.BaseUrl = Str(std::string(KeelBase));
		return C;
	}

	// A fake that holds every answer until Pump, as the HTTP module answers on a later tick.
	std::shared_ptr<OWClientNodesTest::FFakeTransport> Holding(const char* Body)
	{
		auto Fake = std::make_shared<OWClientNodesTest::FFakeTransport>();
		Fake->bLater = true;
		Fake->Fallback = Answer(200, Body);
		return Fake;
	}

	int32 SentOf(const std::shared_ptr<OWClientNodesTest::FFakeTransport>& Fake) { return static_cast<int32>(Fake->Sent.size()); }

	bool IsStopped(const FOWApiError& E) { return E.Kind == EOWApiErrorKind::Stopped; }
}

// -- a client node: its own call, once ------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWStopClientNodeTest, "OnlyWorlds.Client.Nodes.Stop", OWStopTest::Flags)
bool FOWStopClientNodeTest::RunTest(const FString& Parameters)
{
	using namespace OWStopTest;
	TStrongObjectPtr<UOWClientNodesProbe> Probe(NewObject<UOWClientNodesProbe>(GetTransientPackage()));

	// A walk stopped on its first page: OnFailure once, Stopped, inside the call; let go; the late page sends no second.
	{
		auto Fake = Holding(R"({"data": [{"id": "c1"}], "has_more": true, "next_cursor": "p2"})");
		UOWClientListAll* Node = UOWClientListAll::ListAllElements(Config(TEXT("ow_r_test")), TEXT("character"), FOWListOptions());
		TWeakObjectPtr<UOWClientListAll> Weak(Node);
		Probe->Watch(Node);
		Node->SetTransport(Fake);
		Node->Activate();
		TestEqual(TEXT("ListAll: in flight, unanswered"), Probe->Answers(), 0);
		TestTrue(TEXT("ListAll: kept while in flight"), Node->IsRooted());
		Node->Stop();
		TestEqual(TEXT("ListAll: OnFailure once, inside Stop"), Probe->Failures, 1);
		TestEqual(TEXT("ListAll: no OnSuccess"), Probe->Successes, 0);
		TestTrue(TEXT("ListAll: kind Stopped, got ") + Probe->Error.Message, IsStopped(Probe->Error));
		TestTrue(TEXT("ListAll: the words name the stop"), Probe->Error.Message.Contains(TEXT("stopped by OWClient::Stop")));
		TestTrue(TEXT("ListAll: no rows"), Probe->Elements.Num() == 0);
		TestFalse(TEXT("ListAll: let go"), Node->IsRooted());
		Fake->Pump();
		Fake->Pump();
		TestEqual(TEXT("ListAll: the late page answers nothing more"), Probe->Answers(), 1);
		TestEqual(TEXT("ListAll: and sends no second page"), SentOf(Fake), 1);
		Node->Stop();
		TestEqual(TEXT("ListAll: a second Stop, nothing"), Probe->Answers(), 1);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		TestFalse(TEXT("ListAll: collected after"), Weak.IsValid());
	}

	// Stop after the answer: nothing. Stop before Activate: nothing, and the node still runs when activated.
	{
		Probe->Successes = Probe->Failures = 0;
		auto Fake = Holding(R"({"id": "w-1", "name": "Moor"})");
		UOWClientRead* Node = UOWClientRead::ReadWorld(Config(TEXT("ow_r_test")));
		Probe->Watch(Node);
		Node->SetTransport(Fake);
		Node->Stop();
		TestEqual(TEXT("ReadWorld: Stop before Activate answers nothing"), Probe->Answers(), 0);
		Node->Activate();
		TestEqual(TEXT("ReadWorld: activated after, sent"), SentOf(Fake), 1);
		Fake->Pump();
		TestEqual(TEXT("ReadWorld: OnSuccess"), Probe->Successes, 1);
		Node->Stop();
		TestEqual(TEXT("ReadWorld: Stop after the answer, nothing"), Probe->Answers(), 1);
		TestEqual(TEXT("ReadWorld: still no failure"), Probe->Failures, 0);
	}

	// Two nodes in flight: one Stop stops its own call only (each node has a client of its own).
	{
		Probe->Successes = Probe->Failures = 0;
		auto Fake = Holding(R"({"id": "w-1", "name": "Moor"})");
		UOWClientRead* A = UOWClientRead::ReadWorld(Config(TEXT("ow_r_test")));
		UOWClientRead* B = UOWClientRead::ReadWorld(Config(TEXT("ow_r_test")));
		TStrongObjectPtr<UOWClientNodesProbe> Other(NewObject<UOWClientNodesProbe>(GetTransientPackage()));
		Probe->Watch(A);
		Other->Watch(B);
		A->SetTransport(Fake);
		B->SetTransport(Fake);
		A->Activate();
		B->Activate();
		A->Stop();
		TestTrue(TEXT("two nodes: the stopped one answers Stopped"), Probe->Failures == 1 && IsStopped(Probe->Error));
		TestEqual(TEXT("two nodes: the other is still in flight"), Other->Answers(), 0);
		Fake->Pump();
		TestEqual(TEXT("two nodes: the other answers its own success"), Other->Successes, 1);
		TestEqual(TEXT("two nodes: the stopped one, nothing more"), Probe->Answers(), 1);
	}

	// A write stopped in flight: its words say it may have landed.
	{
		Probe->Successes = Probe->Failures = 0;
		auto Fake = Holding(R"({"id": "c1", "type": "character", "name": "Mara"})");
		UOWClientWrite* Node = UOWClientWrite::UpsertElement(Config(TEXT("ow_w_test")), TEXT("character"), TEXT("c1"),
			TEXT(R"({"name": "Mara"})"));
		Node->OnSuccess.AddDynamic(Probe.Get(), &UOWClientNodesProbe::ReadSucceeded);
		Node->OnFailure.AddDynamic(Probe.Get(), &UOWClientNodesProbe::ReadFailed);
		Node->SetTransport(Fake);
		Node->Activate();
		Node->Stop();
		TestTrue(TEXT("UpsertElement: Stopped"), Probe->Failures == 1 && IsStopped(Probe->Error));
		TestTrue(TEXT("UpsertElement: may have landed, got ") + Probe->Error.Message, Probe->Error.Message.Contains(TEXT("may still have landed")));
	}
	return true;
}

// -- the file, export and join nodes ----------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWStopOtherNodesTest, "OnlyWorlds.Client.Nodes.StopOthers", OWStopTest::Flags)
bool FOWStopOtherNodesTest::RunTest(const FString& Parameters)
{
	using namespace OWStopTest;

	// An upload stopped during its ticket: Stopped, and the bytes never sent.
	{
		TStrongObjectPtr<UOWFileNodesProbe> Probe(NewObject<UOWFileNodesProbe>(GetTransientPackage()));
		auto Fake = Holding(R"({"ticket":"t.sig","upload_url":"https://upload.test/v1/upload","prefix":"u/w1/","max_bytes":100,"exp":1900000000,"uses":1})");
		Fake->Fallback.status = 201;
		UOWClientImage* Node = UOWClientImage::UploadImage(Config(TEXT("ow_w_test")), TArray<uint8>{0x89, 0x50, 0x4E, 0x47}, TEXT(""));
		Probe->Watch(Node);
		Node->SetTransport(Fake);
		Node->Activate();
		TestEqual(TEXT("UploadImage: the ticket asked"), SentOf(Fake), 1);
		Node->Stop();
		TestTrue(TEXT("UploadImage: OnFailure once, Stopped"), Probe->Failures == 1 && Probe->Successes == 0 && IsStopped(Probe->Error));
		TestFalse(TEXT("UploadImage: let go"), Node->IsRooted());
		Fake->Pump();
		Fake->Pump();
		TestEqual(TEXT("UploadImage: the bytes never sent"), SentOf(Fake), 1);
		TestEqual(TEXT("UploadImage: nothing more answered"), Probe->Answers(), 1);
	}

	// A folder export stopped on its world read: Stopped, nothing written.
	{
		const FString Folder = OWTestPaths::Scratch(TEXT("stop-nodes")) / TEXT("world");
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
		TStrongObjectPtr<UOWFolderExportNodeProbe> Probe(NewObject<UOWFolderExportNodeProbe>(GetTransientPackage()));
		auto Fake = Holding(R"({"id":"w-1","name":"Moor","time_range_current":3})");
		UOWClientFolderExport* Node = UOWClientFolderExport::ExportWorldToFolder(Config(TEXT("ow_r_test")), Folder);
		Probe->Watch(Node);
		Node->SetTransport(Fake);
		Node->Activate();
		Node->Stop();
		TestTrue(TEXT("ExportWorldToFolder: OnFailure once, Stopped"), Probe->Failures == 1 && Probe->Successes == 0 && IsStopped(Probe->Error));
		Fake->Pump();
		Fake->Pump();
		TestEqual(TEXT("ExportWorldToFolder: nothing more sent"), SentOf(Fake), 1);
		TestFalse(TEXT("ExportWorldToFolder: no folder written"), FPaths::DirectoryExists(Folder));
	}

	// The join: Accept stops its client; Preview and Redeem, sent with no client, answer Stopped themselves and drop
	// the late answer.
	{
		TStrongObjectPtr<UOWJoinNodesProbe> Probe(NewObject<UOWJoinNodesProbe>(GetTransientPackage()));
		auto Fake = Holding(R"({"world": {"id": "w-1", "name": "Moor"}})");
		UOWClientJoinPreview* Preview = UOWClientJoinPreview::PreviewJoin(TEXT("ow_j_abc"), Str(std::string(KeelBase)));
		Probe->Watch(Preview);
		Preview->SetTransport(Fake);
		Preview->Activate();
		TestEqual(TEXT("PreviewJoin: sent"), SentOf(Fake), 1);
		Preview->Stop();
		TestTrue(TEXT("PreviewJoin: OnFailure once, Stopped, got ") + Probe->Error.Message,
			Probe->Failures == 1 && Probe->Successes == 0 && IsStopped(Probe->Error));
		TestTrue(TEXT("PreviewJoin: the words"), Probe->Error.Message.Contains(TEXT("stopped by Stop before the answer came")));
		TestFalse(TEXT("PreviewJoin: let go"), Preview->IsRooted());
		Fake->Pump();
		TestEqual(TEXT("PreviewJoin: the late answer, nothing"), Probe->Answers(), 1);
		Preview->Stop();
		TestEqual(TEXT("PreviewJoin: a second Stop, nothing"), Probe->Answers(), 1);
	}
	{
		TStrongObjectPtr<UOWJoinNodesProbe> Probe(NewObject<UOWJoinNodesProbe>(GetTransientPackage()));
		auto Fake = Holding(R"({"key": "ow_a_test"})");
		Fake->Fallback.status = 201;
		UOWClientJoinRedeem* Redeem = UOWClientJoinRedeem::RedeemJoin(TEXT("ow_j_abc"), TEXT("Mara"), TEXT(""), TEXT(""),
			Str(std::string(KeelBase)));
		Probe->Watch(Redeem);
		Redeem->SetTransport(Fake);
		Redeem->Stop();
		TestEqual(TEXT("RedeemJoin: Stop before Activate, nothing"), Probe->Answers(), 0);
		Redeem->Activate();
		Redeem->Stop();
		TestTrue(TEXT("RedeemJoin: OnFailure once, Stopped"), Probe->Failures == 1 && IsStopped(Probe->Error));
		TestTrue(TEXT("RedeemJoin: the code may be spent, got ") + Probe->Error.Message, Probe->Error.Message.Contains(TEXT("may be spent")));
		Fake->Pump();
		TestEqual(TEXT("RedeemJoin: the late key is handed to nobody"), Probe->Successes, 0);
	}
	{
		TStrongObjectPtr<UOWJoinNodesProbe> Probe(NewObject<UOWJoinNodesProbe>(GetTransientPackage()));
		auto Fake = Holding(R"({"world": {"id": "w-1"}})");
		UOWClientJoinAccept* Accept = UOWClientJoinAccept::AcceptJoin(Config(TEXT("ow_a_test")), TEXT("ow_j_abc"));
		Probe->Watch(Accept);
		Accept->SetTransport(Fake);
		Accept->Activate();
		Accept->Stop();
		TestTrue(TEXT("AcceptJoin: OnFailure once, Stopped, got ") + Probe->Error.Message, Probe->Failures == 1 && IsStopped(Probe->Error));
		Fake->Pump();
		TestEqual(TEXT("AcceptJoin: nothing more"), Probe->Answers(), 1);
	}
	return true;
}

// -- the sync nodes: the cache's one client ------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWStopSyncNodesTest, "OnlyWorlds.Sync.Stop", OWStopTest::Flags)
bool FOWStopSyncNodesTest::RunTest(const FString& Parameters)
{
	using namespace OWStopTest;

	// A baseline stopped on its tip read, a tip read in flight beside it on the same cache: both answer Stopped (one
	// client), the cache holds what it held and is no longer syncing; the late answers change nothing.
	auto Fake = Holding(R"({"head": 5, "cursor": "t5"})");
	TStrongObjectPtr<UOWWorldCache> Cache(UOWWorldCache::MakeWorldCache(Config(TEXT("ow_w_test")), TEXT("w-1"), TEXT("Moor"), false));
	Cache->SetTransport(Fake);
	TStrongObjectPtr<UOWSyncProbe> SyncProbe(NewObject<UOWSyncProbe>(GetTransientPackage()));
	TStrongObjectPtr<UOWSyncProbe> TipProbe(NewObject<UOWSyncProbe>(GetTransientPackage()));
	UOWSyncWorld* Sync = UOWSyncWorld::BaselineWorld(Cache.Get());
	SyncProbe->Watch(Sync);
	Sync->Stop();
	TestEqual(TEXT("BaselineWorld: Stop before Activate, nothing"), SyncProbe->Answers(), 0);
	Sync->Activate();
	UOWHasWorldChanges* Tip = UOWHasWorldChanges::HasWorldChanges(Cache.Get());
	TipProbe->Watch(Tip);
	Tip->Activate();
	TestTrue(TEXT("the cache is syncing"), Cache->IsSyncing());
	const int32 Sent = SentOf(Fake);
	Sync->Stop();
	TestTrue(TEXT("BaselineWorld: OnFailure once, Stopped, got ") + SyncProbe->Error.Message,
		SyncProbe->Failures == 1 && SyncProbe->Successes == 0 && IsStopped(SyncProbe->Error));
	TestTrue(TEXT("HasWorldChanges on the same cache: Stopped too"), TipProbe->Failures == 1 && IsStopped(TipProbe->Error));
	TestFalse(TEXT("the cache is no longer syncing"), Cache->IsSyncing());
	TestEqual(TEXT("the cache holds what it held"), Cache->GetElementCount(), 0);
	TestEqual(TEXT("its cursor too"), Cache->GetCursor(), int64(0));
	TestFalse(TEXT("BaselineWorld: let go"), Sync->IsRooted());
	TestFalse(TEXT("HasWorldChanges: let go"), Tip->IsRooted());
	Fake->Pump();
	Fake->Pump();
	TestEqual(TEXT("the late answers send nothing more"), SentOf(Fake), Sent);
	TestEqual(TEXT("BaselineWorld: answered once"), SyncProbe->Answers(), 1);
	TestEqual(TEXT("HasWorldChanges: answered once"), TipProbe->Answers(), 1);
	Sync->Stop();
	Tip->Stop();
	TestEqual(TEXT("a Stop after the answer, nothing"), SyncProbe->Answers() + TipProbe->Answers(), 2);

	// The cache's client is not spent: the next tip read is sent and answers.
	TStrongObjectPtr<UOWSyncProbe> Next(NewObject<UOWSyncProbe>(GetTransientPackage()));
	UOWHasWorldChanges* Again = UOWHasWorldChanges::HasWorldChanges(Cache.Get());
	Next->Watch(Again);
	Again->Activate();
	TestEqual(TEXT("the next tip read is sent"), SentOf(Fake), Sent + 1);
	Again->Stop();
	TestTrue(TEXT("HasWorldChanges: its own Stop, Stopped"), Next->Failures == 1 && IsStopped(Next->Error));
	TestFalse(TEXT("and the cache is not syncing"), Cache->IsSyncing());
	return true;
}

// -- as a graph calls it: Stop found by name on the node's class, called by ProcessEvent -------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWStopReflectionTest, "OnlyWorlds.Client.Nodes.StopReflection", OWStopTest::Flags)
bool FOWStopReflectionTest::RunTest(const FString& Parameters)
{
	using namespace OWStopTest;
	// Reflection-only checks: the UFUNCTION's flags, and that the sign-in's Stop is the base's (its override).
	for (UClass* Class : { UOWClientNode::StaticClass(), UOWClientSignIn::StaticClass(), UOWClientJoinRedeem::StaticClass(),
		UOWSyncWorld::StaticClass(), UOWHasWorldChanges::StaticClass() })
	{
		UFunction* F = Class->FindFunctionByName(TEXT("Stop"));
		if (!TestNotNull(*FString::Printf(TEXT("%s: UFUNCTION Stop"), *Class->GetName()), F)) continue;
		TestTrue(*FString::Printf(TEXT("%s: Stop, a callable member"), *Class->GetName()),
			F->HasAllFunctionFlags(FUNC_Native | FUNC_Public | FUNC_BlueprintCallable) && !F->HasAnyFunctionFlags(FUNC_Static | FUNC_BlueprintPure));
		TestEqual(*FString::Printf(TEXT("%s: no pins"), *Class->GetName()), static_cast<int32>(F->NumParms), 0);
	}
	TestTrue(TEXT("the sign-in's Stop is the node's"),
		UOWClientSignIn::StaticClass()->FindFunctionByName(TEXT("Stop")) == UOWClientNode::StaticClass()->FindFunctionByName(TEXT("Stop")));

	// Called as a graph calls it, on a node in flight.
	TStrongObjectPtr<UOWClientNodesProbe> Probe(NewObject<UOWClientNodesProbe>(GetTransientPackage()));
	auto Fake = Holding(R"({"data": []})");
	UOWClientRead* Node = UOWClientRead::ReadMembers(Config(TEXT("ow_r_test")));
	Probe->Watch(Node);
	Node->SetTransport(Fake);
	Node->Activate();
	UFunction* Stop = Node->FindFunction(TEXT("Stop"));
	if (!TestNotNull(TEXT("Stop found on the node"), Stop)) return false;
	Node->ProcessEvent(Stop, nullptr);
	TestTrue(TEXT("ProcessEvent Stop: OnFailure once, Stopped"), Probe->Failures == 1 && Probe->Successes == 0 && IsStopped(Probe->Error));
	TestFalse(TEXT("ProcessEvent Stop: let go"), Node->IsRooted());
	return true;
}

#endif
