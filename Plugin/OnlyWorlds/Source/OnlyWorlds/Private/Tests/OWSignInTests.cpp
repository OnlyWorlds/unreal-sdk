// UOWClientSignIn over a real socket on 127.0.0.1 and a fake keel: the test plays the browser (OWSignInBrowser.h) and the
// launcher (a capture, so no browser opens), stepped a frame at a time from latent commands while the core ticker steps
// the listener, as in a game. The core's pure half (ReadReturn, ReturnPage, the exchange's body and answers) is the
// core's suite's (tests/test_sign_in.cpp); this is the socket's half and the node's: the bind, the return claimed once,
// the 404s, the limits, the timer, Stop, the launcher's failure, and a token that arrives after the sign-in ended. No test
// reaches onlyworlds.com: every request goes to the fake keel (OWFakeTransport.h).

#include "CoreMinimal.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Misc/AutomationTest.h"
#include "SocketSubsystem.h"
#include "SocketTypes.h"
#include "Sockets.h"
#include "UObject/StrongObjectPtr.h"

#include "OWSignIn.h"
#include "OWSignInNodes.h"

#include "OWFakeTransport.h"
#include "OWSignInBrowser.h"
#include "OWSignInProbe.h"

#include <memory>
#include <string>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWSignInTest
{
	using OWClientNodesTest::FFakeTransport;
	using OWSignInBrowserTest::FBrowser;

	constexpr EAutomationTestFlags Flags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
	constexpr double WaitSeconds = 10.0;
	const FString Base = TEXT("https://example.test/api/v2");

	std::string Exchange(const std::string& Tail = ",\"scope\":\"world:read\"")
	{
		return "{\"token\":\"ow_a_new\",\"token_id\":\"t1\",\"token_type\":\"bearer\","
			"\"expires_at\":\"2026-12-31T08:03:00.5+01:00\",\"account\":{\"id\":\"u1\",\"username\":\"ann\"}" + Tail + "}";
	}

	OnlyWorlds::OWResponse Ok(const std::string& Body)
	{
		OnlyWorlds::OWResponse R;
		R.status = 200;
		R.body = Body;
		return R;
	}

	// One sign-in under test: its node, its probe, its fake keel, and what the launcher was handed.
	struct FRun
	{
		TStrongObjectPtr<UOWSignInProbe> Probe;
		UOWClientSignIn* Node = nullptr;
		std::shared_ptr<FFakeTransport> Keel;
		FString Launched;
		int32 Launches = 0;
		int32 Port = 0;
		std::string State;

		int32 Posts() const
		{
			int32 N = 0;
			for (const OnlyWorlds::OWRequest& R : Keel->Sent) N += R.method == "POST" ? 1 : 0;
			return N;
		}
		std::string Return(const std::string& Query = "code=c1") const
		{
			return "GET /signin/callback?" + Query + "&state=" + State + " HTTP/1.1\r\nHost: 127.0.0.1:" +
				std::to_string(Port) + "\r\nUser-Agent: a browser\r\n\r\n";
		}
		TSharedPtr<FBrowser> Open(const std::string& Bytes) const { return MakeShared<FBrowser>(Port, Bytes); }
	};

	struct FOptions
	{
		int32 Timeout = 300;
		bool bListening = true;
		bool bLaunches = true;
		bool bHeld = false;  // the fake keel holds its answers until Pump
		double HeadSeconds = 10.0;
		OnlyWorlds::OWRandomSource Random;
		int32 Port = 0;
	};

	std::string StateOf(const FString& Url)
	{
		const std::string U = TCHAR_TO_UTF8(*Url);
		const size_t At = U.find("&state=");
		if (At == std::string::npos) return "";
		const size_t End = U.find('&', At + 7);
		return U.substr(At + 7, End == std::string::npos ? std::string::npos : End - At - 7);
	}

	TSharedRef<FRun> Start(const FOptions& O = FOptions())
	{
		TSharedRef<FRun> Run = MakeShared<FRun>();
		Run->Probe.Reset(NewObject<UOWSignInProbe>());
		Run->Keel = std::make_shared<FFakeTransport>();
		Run->Keel->Fallback = Ok(Exchange());
		Run->Keel->bLater = O.bHeld;
		Run->Node = UOWClientSignIn::SignInWithOnlyWorlds(O.Timeout, O.Port, Base);
		Run->Node->SetTransport(Run->Keel);
		Run->Node->HeadTimeoutSeconds = O.HeadSeconds;
		if (O.Random) Run->Node->RandomSource = O.Random;
		Run->Probe->Watch(Run->Node, O.bListening);
		FRun* Raw = &Run.Get();
		const bool bLaunches = O.bLaunches;
		Run->Node->Launcher = [Raw, bLaunches](const FString& Url)
		{
			Raw->Launched = Url;
			++Raw->Launches;
			Raw->Probe->Events.Add(TEXT("launch"));
			return bLaunches;
		};
		Run->Node->Activate();
		Run->Port = Run->Node->GetPort();
		Run->State = StateOf(Run->Launched);
		return Run;
	}

	// Steps the browsers once a frame until each is done and Ready holds, or WaitSeconds pass, then runs Then.
	void Await(const TArray<TSharedPtr<FBrowser>>& Browsers, TFunction<bool()> Ready, TFunction<void()> Then,
		double Seconds = WaitSeconds)
	{
		const double Begin = FPlatformTime::Seconds();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Browsers, Ready, Then, Begin, Seconds]()
		{
			bool bAll = true;
			for (const TSharedPtr<FBrowser>& B : Browsers)
			{
				B->Step();
				bAll = bAll && B->Done();
			}
			if (!(bAll && Ready()) && FPlatformTime::Seconds() - Begin < Seconds) return false;
			Then();
			return true;
		}));
	}

	// Steps the browsers once a frame for Seconds, whatever comes, then runs Then.
	void StepFor(const TArray<TSharedPtr<FBrowser>>& Browsers, double Seconds, TFunction<void()> Then)
	{
		const double Begin = FPlatformTime::Seconds();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Browsers, Seconds, Then, Begin]()
		{
			for (const TSharedPtr<FBrowser>& B : Browsers) B->Step();
			if (FPlatformTime::Seconds() - Begin < Seconds) return false;
			Then();
			return true;
		}));
	}

	bool Refused(int32 Port)
	{
		FBrowser Probe(Port, "");
		return !Probe.bConnected;
	}

	const std::string Done = OnlyWorlds::OWSignIn::ReturnPage(false);
	const std::string Cancelled = OnlyWorlds::OWSignIn::ReturnPage(true);
	const std::string NotFound = OnlyWorlds::OWSignIn::NotFoundAnswer();
}

namespace OWST = OWSignInTest;

// The base case: the address shown before the launch, the return answered with the done page and its six header lines,
// the code traded once, one OnSuccess with the token, the port closed after.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInSuccessTest, "OnlyWorlds.SignIn.Success", OWST::Flags)
bool FOWSignInSuccessTest::RunTest(const FString& Parameters)
{
	TSharedRef<OWST::FRun> Run = OWST::Start();
	TestTrue(TEXT("listening on a port"), Run->Port > 0);
	TestEqual(TEXT("launched once"), Run->Launches, 1);
	TestEqual(TEXT("the address OnListening showed is the one launched"), Run->Probe->Url, Run->Launched);
	TestTrue(TEXT("the address first, then the launch"),
		Run->Probe->Events.Num() >= 2 && Run->Probe->Events[0] == TEXT("listening") && Run->Probe->Events[1] == TEXT("launch"));
	TestTrue(TEXT("the games' entry on the base's site"), Run->Launched.StartsWith(TEXT("https://example.test/signin/authorize?client_id=worlds-only-games&redirect_uri=http%3A%2F%2F127.0.0.1%3A")));
	TestTrue(TEXT("read-only asked"), Run->Launched.EndsWith(TEXT("&scope=world%3Aread")));
	TestEqual(TEXT("a state of 43 characters"), static_cast<int32>(Run->State.size()), 43);
	TSharedPtr<OWST::FBrowser> B = Run->Open(Run->Return());
	OWST::Await({B}, [Run]() { return Run->Probe->Answers() > 0; }, [this, Run, B]()
	{
		TestTrue(TEXT("the done page, exactly"), B->Answer() == OWST::Done);
		TestEqual(TEXT("one success"), Run->Probe->Successes, 1);
		TestEqual(TEXT("no failure"), Run->Probe->Failures, 0);
		TestEqual(TEXT("the token"), Run->Probe->Result.Token, FString(TEXT("ow_a_new")));
		TestEqual(TEXT("its id"), Run->Probe->Result.TokenId, FString(TEXT("t1")));
		TestEqual(TEXT("the person's name"), Run->Probe->Result.Username, FString(TEXT("ann")));
		TestEqual(TEXT("expires_at with a non-UTC offset, read"), Run->Probe->Result.ExpiresAtUnix, int64(1798700580));
		TestEqual(TEXT("one exchange"), Run->Posts(), 1);
		if (Run->Keel->Sent.size() == 1)
		{
			const OnlyWorlds::OWRequest& R = Run->Keel->Sent[0];
			TestTrue(TEXT("to /auth/token"), R.url == "https://example.test/api/v2/auth/token");
			TestTrue(TEXT("the return address with the bound port"), R.body && R.body->find("\"redirect_uri\":\"http://127.0.0.1:" + std::to_string(Run->Port) + "/signin/callback\"") != std::string::npos);
		}
		TestTrue(TEXT("the port closed after"), OWST::Refused(Run->Port));
		TestEqual(TEXT("no port once answered"), Run->Node->GetPort(), 0);
	});
	return true;
}

// Every request that is not the return is a 404 with its four header lines, closed, and the wait goes on.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInNotFoundTest, "OnlyWorlds.SignIn.NotFound", OWST::Flags)
bool FOWSignInNotFoundTest::RunTest(const FString& Parameters)
{
	TSharedRef<OWST::FRun> Run = OWST::Start();
	const std::string P = std::to_string(Run->Port);
	const std::string S = Run->State;
	const TArray<std::string> Wrong = {
		"GET /signin/callback?code=c1&state=" + S + " HTTP/1.1\r\nHost: localhost:" + P + "\r\n\r\n",
		"GET /signin/other?code=c1&state=" + S + " HTTP/1.1\r\nHost: 127.0.0.1:" + P + "\r\n\r\n",
		"GET /signin/callback?code=c1&state=forged HTTP/1.1\r\nHost: 127.0.0.1:" + P + "\r\n\r\n",
		"GET /signin/callback?code=c1 HTTP/1.1\r\nHost: 127.0.0.1:" + P + "\r\n\r\n",
		"GET /favicon.ico HTTP/1.1\r\nHost: 127.0.0.1:" + P + "\r\n\r\n",
		"POST /signin/callback?code=c1&state=" + S + " HTTP/1.1\r\nHost: 127.0.0.1:" + P + "\r\nContent-Length: 0\r\n\r\n",
		"ow://not/http\r\n\r\n",
	};
	TArray<TSharedPtr<OWST::FBrowser>> Browsers;
	for (const std::string& W : Wrong) Browsers.Add(Run->Open(W));
	OWST::Await(Browsers, []() { return true; }, [this, Run, Browsers]()
	{
		for (int32 I = 0; I < Browsers.Num(); ++I)
		{
			TestTrue(FString::Printf(TEXT("request %d: the 404, exactly"), I), Browsers[I]->Answer() == OWST::NotFound);
		}
		TestEqual(TEXT("no answer yet"), Run->Probe->Answers(), 0);
		TestEqual(TEXT("nothing sent"), static_cast<int32>(Run->Keel->Sent.size()), 0);
		TSharedPtr<OWST::FBrowser> Right = Run->Open(Run->Return());
		OWST::Await({Right}, [Run]() { return Run->Probe->Answers() > 0; }, [this, Run, Right]()
		{
			TestTrue(TEXT("the return after them still signs in"), Right->Answer() == OWST::Done && Run->Probe->Successes == 1);
		});
	});
	return true;
}

// Two returns written on two connections before the listener's next step: one exchange, one answer, both pages.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInDuplicateTest, "OnlyWorlds.SignIn.Duplicate", OWST::Flags)
bool FOWSignInDuplicateTest::RunTest(const FString& Parameters)
{
	OWST::FOptions O;
	O.bHeld = true;
	TSharedRef<OWST::FRun> Run = OWST::Start(O);
	TSharedPtr<OWST::FBrowser> A = Run->Open(Run->Return());
	TSharedPtr<OWST::FBrowser> B = Run->Open(Run->Return());
	A->Step();
	B->Step();  // both written before the ticker steps the listener
	OWST::Await({A, B}, []() { return true; }, [this, Run, A, B]()
	{
		TestTrue(TEXT("the first: the done page"), A->Answer() == OWST::Done);
		TestTrue(TEXT("the second: the same page"), B->Answer() == OWST::Done);
		TestEqual(TEXT("one exchange"), Run->Posts(), 1);
		// A duplicate while the exchange is in flight: refused at the door, never a second exchange.
		TestTrue(TEXT("a third connect is refused"), OWST::Refused(Run->Port));
		Run->Keel->Pump();
		TestEqual(TEXT("one answer"), Run->Probe->Answers(), 1);
		TestEqual(TEXT("a success"), Run->Probe->Successes, 1);
		TestEqual(TEXT("still one exchange"), Run->Posts(), 1);
	});
	return true;
}

// keel's Cancel and a code in one step: the first read wins, one outcome; no exchange when Cancel won.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInCancelRaceTest, "OnlyWorlds.SignIn.CancelRace", OWST::Flags)
bool FOWSignInCancelRaceTest::RunTest(const FString& Parameters)
{
	TSharedRef<OWST::FRun> Run = OWST::Start();
	TSharedPtr<OWST::FBrowser> Cancel = Run->Open(Run->Return("error=access_denied"));
	TSharedPtr<OWST::FBrowser> Code = Run->Open(Run->Return());
	Cancel->Step();
	Code->Step();
	OWST::Await({Cancel, Code}, [Run]() { return Run->Probe->Answers() > 0; }, [this, Run]()
	{
		TestEqual(TEXT("one outcome"), Run->Probe->Answers(), 1);
		const bool bCancelWon = Run->Probe->Failures == 1;
		if (bCancelWon)
		{
			TestTrue(TEXT("cancelled"), Run->Probe->Error.Reason == EOWSignInReason::Cancelled);
			TestEqual(TEXT("no exchange"), Run->Posts(), 0);
		}
		else
		{
			TestEqual(TEXT("the code won: one exchange"), Run->Posts(), 1);
		}
	});
	return true;
}

// keel's Cancel alone: the cancelled page, Cancelled, no exchange.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInCancelTest, "OnlyWorlds.SignIn.Cancel", OWST::Flags)
bool FOWSignInCancelTest::RunTest(const FString& Parameters)
{
	TSharedRef<OWST::FRun> Run = OWST::Start();
	TSharedPtr<OWST::FBrowser> B = Run->Open(Run->Return("error=access_denied"));
	OWST::Await({B}, [Run]() { return Run->Probe->Answers() > 0; }, [this, Run, B]()
	{
		TestTrue(TEXT("the cancelled page"), B->Answer() == OWST::Cancelled);
		TestEqual(TEXT("one failure"), Run->Probe->Failures, 1);
		TestTrue(TEXT("cancelled"), Run->Probe->Error.Reason == EOWSignInReason::Cancelled);
		TestEqual(TEXT("no exchange"), static_cast<int32>(Run->Keel->Sent.size()), 0);
	});
	return true;
}

// An idle connection first (a browser's preconnect) blocks nothing, and is closed at the finish; a head past 8 KiB and
// one that stalls past its time are dropped with no answer.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInLimitsTest, "OnlyWorlds.SignIn.Limits", OWST::Flags)
bool FOWSignInLimitsTest::RunTest(const FString& Parameters)
{
	OWST::FOptions O;
	O.HeadSeconds = 0.5;
	TSharedRef<OWST::FRun> Run = OWST::Start(O);
	TSharedPtr<OWST::FBrowser> Idle = Run->Open("");
	TSharedPtr<OWST::FBrowser> Big = Run->Open("GET /signin/callback?x=" + std::string(9000, 'a') + " HTTP/1.1\r\n");
	TSharedPtr<OWST::FBrowser> Stall = Run->Open("GET /signin/callback?code=c1");
	OWST::Await({Big, Stall}, []() { return true; }, [this, Run, Idle, Big, Stall]()
	{
		TestTrue(TEXT("past 8 KiB: dropped, no answer"), Big->Answer().empty());
		TestTrue(TEXT("stalled past its time: dropped, no answer"), Stall->Answer().empty());
		TestEqual(TEXT("the wait goes on"), Run->Probe->Answers(), 0);
		TSharedPtr<OWST::FBrowser> Right = Run->Open(Run->Return());
		OWST::Await({Right}, [Run]() { return Run->Probe->Answers() > 0; }, [this, Run, Right]()
		{
			TestEqual(TEXT("signed in past the idle one"), Run->Probe->Successes, 1);
		});
	});
	// The idle connection, on its own clock: dropped too, never answered.
	OWST::Await({Idle}, []() { return true; }, [this, Idle]()
	{
		TestTrue(TEXT("the idle connection closed with no answer"), Idle->Done() && Idle->Answer().empty());
	});
	return true;
}

// The timeout with an idle peer accepted: TimedOut once, the peer and the port closed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInTimeoutTest, "OnlyWorlds.SignIn.Timeout", OWST::Flags)
bool FOWSignInTimeoutTest::RunTest(const FString& Parameters)
{
	OWST::FOptions O;
	O.Timeout = 1;
	TSharedRef<OWST::FRun> Run = OWST::Start(O);
	TSharedPtr<OWST::FBrowser> Idle = Run->Open("");
	const int32 Port = Run->Port;
	OWST::Await({Idle}, [Run]() { return Run->Probe->Answers() > 0; }, [this, Run, Idle, Port]()
	{
		TestEqual(TEXT("one failure"), Run->Probe->Failures, 1);
		TestTrue(TEXT("timed out"), Run->Probe->Error.Reason == EOWSignInReason::TimedOut);
		TestTrue(TEXT("the idle peer closed"), Idle->Done());
		TestTrue(TEXT("the port closed"), OWST::Refused(Port));
		TestEqual(TEXT("nothing sent"), static_cast<int32>(Run->Keel->Sent.size()), 0);
	});
	return true;
}

// Stop twice: Stopped once. Stop after a success: nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInStopTest, "OnlyWorlds.SignIn.Stop", OWST::Flags)
bool FOWSignInStopTest::RunTest(const FString& Parameters)
{
	TSharedRef<OWST::FRun> Run = OWST::Start();
	const int32 Port = Run->Port;
	Run->Node->Stop();
	Run->Node->Stop();
	TestEqual(TEXT("one answer"), Run->Probe->Answers(), 1);
	TestTrue(TEXT("stopped"), Run->Probe->Error.Reason == EOWSignInReason::Stopped);
	TestTrue(TEXT("the port closed at once"), OWST::Refused(Port));

	TSharedRef<OWST::FRun> Later = OWST::Start();
	TSharedPtr<OWST::FBrowser> B = Later->Open(Later->Return());
	OWST::Await({B}, [Later]() { return Later->Probe->Answers() > 0; }, [this, Later]()
	{
		Later->Node->Stop();
		TestEqual(TEXT("a stop after success: nothing more"), Later->Probe->Answers(), 1);
		TestEqual(TEXT("still the success"), Later->Probe->Successes, 1);
	});
	return true;
}

// A Stop while the exchange is held: Stopped at once; the late token is revoked with itself as its bearer, and nobody is
// answered twice.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInStopInFlightTest, "OnlyWorlds.SignIn.StopInFlight", OWST::Flags)
bool FOWSignInStopInFlightTest::RunTest(const FString& Parameters)
{
	OWST::FOptions O;
	O.bHeld = true;
	TSharedRef<OWST::FRun> Run = OWST::Start(O);
	TSharedPtr<OWST::FBrowser> B = Run->Open(Run->Return());
	OWST::Await({B}, [Run]() { return Run->Posts() == 1; }, [this, Run]()
	{
		TestEqual(TEXT("the exchange held"), Run->Probe->Answers(), 0);
		Run->Node->Stop();
		TestEqual(TEXT("stopped at once"), Run->Probe->Failures, 1);
		TestTrue(TEXT("as Stopped"), Run->Probe->Error.Reason == EOWSignInReason::Stopped);
		Run->Keel->Pump();  // keel's late 200, with a token
		TestEqual(TEXT("no second answer"), Run->Probe->Answers(), 1);
		TestEqual(TEXT("two requests: the exchange, then the revoke"), static_cast<int32>(Run->Keel->Sent.size()), 2);
		if (Run->Keel->Sent.size() == 2)
		{
			const OnlyWorlds::OWRequest& R = Run->Keel->Sent[1];
			TestTrue(TEXT("a DELETE of the token's own row"), R.method == "DELETE" && R.url == "https://example.test/api/v2/account/tokens/t1");
			const std::string* Auth = R.Header("Authorization");
			TestTrue(TEXT("the token as its own bearer"), Auth && *Auth == "Bearer ow_a_new");
		}
		TestTrue(TEXT("the token in no pin"), Run->Probe->Result.Token.IsEmpty() && !Run->Probe->Error.Message.Contains(TEXT("ow_a_")));
	});
	return true;
}

// The timer is cleared at the claim: a timeout that lands while the exchange is held ends nothing, and the answer, when it
// comes, signs in.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInTimeoutInFlightTest, "OnlyWorlds.SignIn.TimeoutInFlight", OWST::Flags)
bool FOWSignInTimeoutInFlightTest::RunTest(const FString& Parameters)
{
	OWST::FOptions O;
	O.bHeld = true;
	O.Timeout = 1;
	TSharedRef<OWST::FRun> Run = OWST::Start(O);
	TSharedPtr<OWST::FBrowser> B = Run->Open(Run->Return());
	OWST::Await({B}, [Run]() { return Run->Posts() == 1; }, [this, Run]()
	{
		OWST::StepFor({}, 1.5, [this, Run]()
		{
			TestEqual(TEXT("past the timeout, held: no answer"), Run->Probe->Answers(), 0);
			Run->Keel->Pump();
			TestEqual(TEXT("then the success"), Run->Probe->Successes, 1);
			TestEqual(TEXT("once"), Run->Probe->Answers(), 1);
			TestEqual(TEXT("no revoke"), static_cast<int32>(Run->Keel->Sent.size()), 1);
		});
	});
	return true;
}

// An answer that is not read-only: NotReadOnly, the token's own revoke sent, the token in no pin.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInNotReadOnlyTest, "OnlyWorlds.SignIn.NotReadOnly", OWST::Flags)
bool FOWSignInNotReadOnlyTest::RunTest(const FString& Parameters)
{
	TSharedRef<OWST::FRun> Run = OWST::Start();
	Run->Keel->Fallback = OWST::Ok(OWST::Exchange(""));
	TSharedPtr<OWST::FBrowser> B = Run->Open(Run->Return());
	OWST::Await({B}, [Run]() { return Run->Probe->Answers() > 0; }, [this, Run]()
	{
		TestTrue(TEXT("not read-only"), Run->Probe->Error.Reason == EOWSignInReason::NotReadOnly);
		TestTrue(TEXT("no token handed out"), Run->Probe->Result.Token.IsEmpty());
		TestTrue(TEXT("its revoke sent"), Run->Keel->Sent.size() == 2 && Run->Keel->Sent[1].method == "DELETE");
		TestFalse(TEXT("no token in the words"), Run->Probe->Error.Message.Contains(TEXT("ow_a_")));
	});
	return true;
}

// The launcher fails with OnListening bound: OnBrowserFailed once, the wait goes on, the address opened by hand signs in
// on the same port and state.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInBrowserFailedTest, "OnlyWorlds.SignIn.BrowserFailed", OWST::Flags)
bool FOWSignInBrowserFailedTest::RunTest(const FString& Parameters)
{
	OWST::FOptions O;
	O.bLaunches = false;
	TSharedRef<OWST::FRun> Run = OWST::Start(O);
	TestEqual(TEXT("told once"), Run->Probe->BrowserFailures, 1);
	TestEqual(TEXT("no end"), Run->Probe->Answers(), 0);
	TestTrue(TEXT("still listening"), Run->Node->GetPort() == Run->Port && Run->Port > 0);
	TSharedPtr<OWST::FBrowser> B = Run->Open(Run->Return());
	OWST::Await({B}, [Run]() { return Run->Probe->Answers() > 0; }, [this, Run]()
	{
		TestEqual(TEXT("signed in by hand"), Run->Probe->Successes, 1);
	});
	return true;
}

// The launcher fails with nothing bound to OnListening: NoBrowser, the port closed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInNoBrowserTest, "OnlyWorlds.SignIn.NoBrowser", OWST::Flags)
bool FOWSignInNoBrowserTest::RunTest(const FString& Parameters)
{
	OWST::FOptions O;
	O.bLaunches = false;
	O.bListening = false;
	TSharedRef<OWST::FRun> Run = OWST::Start(O);
	TestEqual(TEXT("one failure"), Run->Probe->Failures, 1);
	TestTrue(TEXT("no browser"), Run->Probe->Error.Reason == EOWSignInReason::NoBrowser);
	TestEqual(TEXT("not listening"), Run->Node->GetPort(), 0);
	return true;
}

// A random source that fails: Failed before the launcher is called, nothing left bound. A port taken: NoListener, the
// launcher never called. A bad timeout or port: refused before anything.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInRefusalsTest, "OnlyWorlds.SignIn.Refusals", OWST::Flags)
bool FOWSignInRefusalsTest::RunTest(const FString& Parameters)
{
	OWST::FOptions Weak;
	Weak.Random = [](uint8*, size_t) { return false; };
	TSharedRef<OWST::FRun> A = OWST::Start(Weak);
	TestTrue(TEXT("a failing source: failed"), A->Probe->Error.Reason == EOWSignInReason::Failed);
	TestEqual(TEXT("before the launch"), A->Launches, 0);
	TestEqual(TEXT("nothing bound"), A->Node->GetPort(), 0);

	TSharedRef<OWST::FRun> Holder = OWST::Start();
	OWST::FOptions Taken;
	Taken.Port = Holder->Port;
	TSharedRef<OWST::FRun> B = OWST::Start(Taken);
	TestTrue(TEXT("a taken port: no listener"), B->Probe->Error.Reason == EOWSignInReason::NoListener);
	TestEqual(TEXT("never launched"), B->Launches, 0);
	Holder->Node->Stop();

	for (const int32 Bad : {0, 1801})
	{
		OWST::FOptions O;
		O.Timeout = Bad;
		TSharedRef<OWST::FRun> C = OWST::Start(O);
		TestTrue(FString::Printf(TEXT("timeout %d refused"), Bad), C->Probe->Error.Reason == EOWSignInReason::Failed);
		TestEqual(FString::Printf(TEXT("timeout %d: never launched"), Bad), C->Launches, 0);
	}
	return true;
}

// The account's nodes and the pure calls, over the fake keel.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSignInAccountNodesTest, "OnlyWorlds.SignIn.AccountNodes", OWST::Flags)
bool FOWSignInAccountNodesTest::RunTest(const FString& Parameters)
{
	FOWClientConfig Config;
	Config.ApiKey = TEXT("ow_a_new");
	Config.BaseUrl = OWST::Base;

	TStrongObjectPtr<UOWSignInProbe> Probe(NewObject<UOWSignInProbe>());
	auto Keel = std::make_shared<OWST::FFakeTransport>();
	Keel->Fallback = OWST::Ok("{\"data\":[{\"id\":\"w1\",\"name\":\"Sikelia\",\"role\":\"owner\",\"public_read\":false},"
		"{\"id\":\"w2\",\"name\":\"Moppetopia\",\"role\":\"collaborator\",\"public_read\":true,\"member_role\":\"guest\"}]}");
	UOWClientListAccountWorlds* List = UOWClientListAccountWorlds::ListAccountWorlds(Config);
	List->SetTransport(Keel);
	Probe->Watch(List);
	List->Activate();
	TestEqual(TEXT("listed"), Probe->Successes, 1);
	TestEqual(TEXT("two worlds"), Probe->Worlds.Num(), 2);
	if (Probe->Worlds.Num() == 2)
	{
		TestFalse(TEXT("no keys served"), Probe->Worlds[0].bKeysServed);
		TestEqual(TEXT("a shared world's role"), Probe->Worlds[1].MemberRole, FString(TEXT("guest")));
	}
	TestTrue(TEXT("GET /account/worlds, the Bearer"), Keel->Sent.size() == 1 && Keel->Sent[0].url == "https://example.test/api/v2/account/worlds");

	TStrongObjectPtr<UOWSignInProbe> Out(NewObject<UOWSignInProbe>());
	auto Revoke = std::make_shared<OWST::FFakeTransport>();
	Revoke->Fallback.status = 204;
	UOWClientRevokeAccountToken* Node = UOWClientRevokeAccountToken::RevokeAccountToken(Config, TEXT("t1"));
	Node->SetTransport(Revoke);
	Out->Watch(Node);
	Node->Activate();
	TestEqual(TEXT("signed out"), Out->Successes, 1);
	TestTrue(TEXT("DELETE the token's row"), Revoke->Sent.size() == 1 && Revoke->Sent[0].method == "DELETE");

	FOWApiError E;
	E.Status = 401;
	E.Code = TEXT("key_revoked");
	TestTrue(TEXT("key_revoked needs a sign-in"), UOWSignInLibrary::NeedsSignIn(E));
	E.Code = TEXT("KEY_REVOKED");
	TestFalse(TEXT("a code compared exactly"), UOWSignInLibrary::NeedsSignIn(E));
	E.Code = TEXT("world_gone");
	TestFalse(TEXT("a world gone does not"), UOWSignInLibrary::NeedsSignIn(E));
	FOWSignInResult R;
	R.ExpiresAtUnix = 1000;
	TestTrue(TEXT("expired at its end"), UOWSignInLibrary::IsSignInExpired(R, 1000));
	TestFalse(TEXT("not before"), UOWSignInLibrary::IsSignInExpired(R, 999));
	R.ExpiresAtUnix = 0;
	TestFalse(TEXT("no end: never"), UOWSignInLibrary::IsSignInExpired(R, 4102444800));
	return true;
}

#endif
