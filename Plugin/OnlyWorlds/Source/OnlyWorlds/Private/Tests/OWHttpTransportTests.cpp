// The core client over Unreal's own HTTP (FOWHttpTransport). Each test sends, then waits a frame at a time (a latent
// command) for the one answer, as a game would: FHttpModule completes on the game thread, never inside Send.
//
// OnlyWorlds.Client.Transport.* needs no network (a port nothing listens on). OnlyWorldsLive.Client.* reads production
// (the health pulse, Moppetopia by its public read key 0000000001, the apex address's redirect, and with OW_LIVE_EXPORT_KEY
// set a world exported to a folder under Saved/OWTests/live-export, left there to read). RunTests matches a
// substring, so `RunTests OnlyWorlds` runs it too; `RunTests ^OnlyWorlds.` leaves it out, `RunTests OnlyWorldsLive`
// runs it alone.

#include "CoreMinimal.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#include "OWClient.h"
#include "OWConvert.h"
#include "OWFiles.h"
#include "OWFolderExport.h"
#include "OWHttpTransport.h"
#include "OWJson.h"

#include <memory>
#include <string>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace
{
	using OnlyWorlds::OWJsonValue;

	constexpr EAutomationTestFlags OWTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	constexpr double WaitSeconds = 40.0;

	// What one call answered, and how many times it was answered.
	template <typename T>
	struct FAnswer
	{
		int32 Calls = 0;
		T Value{};
	};

	// Waits a frame at a time until the answer came or the wait ran out, then hands it to Check.
	template <typename T, typename FCheck>
	void AwaitThen(std::shared_ptr<FAnswer<T>> A, FCheck Check)
	{
		const double Start = FPlatformTime::Seconds();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([A, Start, Check]()
		{
			if (A->Calls == 0 && FPlatformTime::Seconds() - Start < WaitSeconds) return false;
			Check(*A);
			return true;
		}));
	}

	std::string Text(const OWJsonValue& Body, const char* Key)
	{
		const OWJsonValue* V = Body.Find(Key);
		return V && V->IsString() ? V->Text() : std::string();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWHttpTransportNoConnectionTest, "OnlyWorlds.Client.Transport.NoConnection", OWTestFlags)
bool FOWHttpTransportNoConnectionTest::RunTest(const FString& Parameters)
{
	// Port 1 on loopback: nothing listens, so the request fails, and the failure still comes back once, as status 0.
	auto A = std::make_shared<FAnswer<OnlyWorlds::OWResponse>>();
	OnlyWorlds::OWRequest Request;
	Request.url = "http://127.0.0.1:1/api/v2/health/";
	FOWHttpTransport(5.f).Send(std::move(Request), [A](OnlyWorlds::OWResponse R)
	{
		++A->Calls;
		A->Value = std::move(R);
	});
	TestEqual(TEXT("not answered inside Send"), A->Calls, 0);

	AwaitThen(A, [this](const FAnswer<OnlyWorlds::OWResponse>& Got)
	{
		TestEqual(TEXT("answered once"), Got.Calls, 1);
		TestEqual(TEXT("status 0: no answer"), Got.Value.status, 0);
		TestFalse(TEXT("the failure says why"), Got.Value.failure.empty());
		TestTrue(TEXT("no status was read: no answer, not a lost one"), Got.Value.failure.rfind("no answer: ", 0) == 0);
		AddInfo(FString(TEXT("failure: ")) + UTF8_TO_TCHAR(Got.Value.failure.c_str()));
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLiveHealthTest, "OnlyWorldsLive.Client.Health", OWTestFlags)
bool FOWLiveHealthTest::RunTest(const FString& Parameters)
{
	OnlyWorlds::OWClientConfig Config;
	Config.transport = FOWHttpTransport::Make();
	auto Client = std::make_shared<OnlyWorlds::OWClient>(std::move(Config));
	TestEqual(TEXT("a bare client is built"), FString(UTF8_TO_TCHAR(Client->Error().c_str())), FString());

	auto A = std::make_shared<FAnswer<OnlyWorlds::OWReply<OWJsonValue>>>();
	Client->Health([A](OnlyWorlds::OWReply<OWJsonValue> R)
	{
		++A->Calls;
		A->Value = std::move(R);
	});

	AwaitThen(A, [this, Client](const FAnswer<OnlyWorlds::OWReply<OWJsonValue>>& Got)
	{
		TestEqual(TEXT("answered once"), Got.Calls, 1);
		if (!TestTrue(TEXT("ok"), Got.Value.Ok())) AddError(UTF8_TO_TCHAR(Got.Value.error->ToString().c_str()));
		TestEqual(TEXT("status"), FString(UTF8_TO_TCHAR(Text(Got.Value.value, "status").c_str())), FString(TEXT("ok")));
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLiveMoppetopiaTest, "OnlyWorldsLive.Client.Moppetopia", OWTestFlags)
bool FOWLiveMoppetopiaTest::RunTest(const FString& Parameters)
{
	OnlyWorlds::OWClientConfig Config;
	Config.api_key = "0000000001";
	Config.transport = FOWHttpTransport::Make();
	auto Client = std::make_shared<OnlyWorlds::OWClient>(std::move(Config));

	auto A = std::make_shared<FAnswer<OnlyWorlds::OWReply<OWJsonValue>>>();
	Client->GetWorld([A](OnlyWorlds::OWReply<OWJsonValue> R)
	{
		++A->Calls;
		A->Value = std::move(R);
	});

	AwaitThen(A, [this, Client](const FAnswer<OnlyWorlds::OWReply<OWJsonValue>>& Got)
	{
		TestEqual(TEXT("answered once"), Got.Calls, 1);
		if (!TestTrue(TEXT("ok"), Got.Value.Ok())) AddError(UTF8_TO_TCHAR(Got.Value.error->ToString().c_str()));
		TestEqual(TEXT("the world's name"), FString(UTF8_TO_TCHAR(Text(Got.Value.value, "name").c_str())), FString(TEXT("Moppetopia")));
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLiveFolderExportTest, "OnlyWorldsLive.Client.FolderExport", OWTestFlags)
bool FOWLiveFolderExportTest::RunTest(const FString& Parameters)
{
	// A world the caller names by its key (OW_LIVE_EXPORT_KEY, and OW_LIVE_EXPORT_PIN when it needs one), read by GETs
	// only and written to Saved/OWTests/live-export, which the test leaves for a person to read. Without the key the
	// test says so and runs nothing.
	const FString Key = FPlatformMisc::GetEnvironmentVariable(TEXT("OW_LIVE_EXPORT_KEY"));
	if (Key.IsEmpty())
	{
		AddWarning(TEXT("not run: set OW_LIVE_EXPORT_KEY to a world's key to export it"));
		return true;
	}
	OnlyWorlds::OWClientConfig Config;
	Config.api_key = OWConvert::Utf8(Key);
	Config.api_pin = OWConvert::Utf8(FPlatformMisc::GetEnvironmentVariable(TEXT("OW_LIVE_EXPORT_PIN")));
	Config.transport = FOWHttpTransport::Make();
	auto Client = std::make_shared<OnlyWorlds::OWClient>(std::move(Config));
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("OWTests"), TEXT("live-export")));
	OnlyWorlds::OWFiles::RemoveTree(OWConvert::Path(Folder));

	auto A = std::make_shared<FAnswer<OnlyWorlds::OWFolderExportReport>>();
	OnlyWorlds::OWFolderExport::Export(*Client, OWConvert::Path(Folder), {}, [A](OnlyWorlds::OWFolderExportReport R)
	{
		++A->Calls;
		A->Value = std::move(R);
	});

	AwaitThen(A, [this, Client, Folder](const FAnswer<OnlyWorlds::OWFolderExportReport>& Got)
	{
		TestEqual(TEXT("answered once"), Got.Calls, 1);
		if (!TestTrue(TEXT("ok"), Got.Value.ok)) AddError(UTF8_TO_TCHAR(Got.Value.message.c_str()));
		TestTrue(TEXT("elements written"), Got.Value.Total() > 0);
		AddInfo(FString::Printf(TEXT("exported %d elements in %d types of %s to %s"), static_cast<int32>(Got.Value.Total()),
			static_cast<int32>(Got.Value.counts.size()), UTF8_TO_TCHAR(Got.Value.world_name.c_str()), *Folder));
		OnlyWorlds::OWBytes Bytes;
		OnlyWorlds::OWFiles::Read(OWConvert::Path(Folder / TEXT("world.json")), Bytes);
		OnlyWorlds::OWJsonValue World = OnlyWorlds::OWJson::Parse(Bytes).value;
		const OnlyWorlds::OWJsonValue* Producer = World.Find("producer");
		TestTrue(TEXT("world.json's producer is this plugin's line"), Producer && *Producer == OnlyWorlds::OWFolderExport::Producer());
		TestTrue(TEXT("world.json says where it came from"), World.Has("source"));
		const OnlyWorlds::OWJsonValue* Source = World.Find("source");
		AddInfo(TEXT("source: ") + FString(UTF8_TO_TCHAR(Source ? OnlyWorlds::OWJson::Stringify(*Source).c_str() : "absent")));
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLiveRedirectTest, "OnlyWorldsLive.Client.Redirect", OWTestFlags)
bool FOWLiveRedirectTest::RunTest(const FString& Parameters)
{
	// The apex address answers 301 to www. The engine follows it (curl, CURLOPT_FOLLOWLOCATION); the transport refuses
	// the followed answer, so the client never reads it as keel's.
	auto A = std::make_shared<FAnswer<OnlyWorlds::OWResponse>>();
	OnlyWorlds::OWRequest Request;
	Request.url = "https://onlyworlds.com/api/v2/health/";
	FOWHttpTransport().Send(std::move(Request), [A](OnlyWorlds::OWResponse R)
	{
		++A->Calls;
		A->Value = std::move(R);
	});

	AwaitThen(A, [this](const FAnswer<OnlyWorlds::OWResponse>& Got)
	{
		TestEqual(TEXT("answered once"), Got.Calls, 1);
		TestEqual(TEXT("status 0: the followed answer refused"), Got.Value.status, 0);
		const FString Failure = UTF8_TO_TCHAR(Got.Value.failure.c_str());
		TestTrue(TEXT("the failure names where it went"), Failure.Contains(TEXT("redirected to https://www.onlyworlds.com/")));
		AddInfo(TEXT("failure: ") + Failure);
	});
	return true;
}

#endif
