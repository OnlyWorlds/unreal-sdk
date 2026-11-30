// UOWLinkListener over real sockets on 127.0.0.1: an ow:// link sent by a test's own sender (OWLinkSender.h), stepped
// a frame at a time from latent commands while the core ticker steps the listener, as it does in a game. The Unity SDK's
// OWLinkListenerTests are the reference and the Godot SDK's test_link_listener.gd beside them: a test here that ports
// one names it. The protocol's pure half (the line reader, the words, the answer line) is the core's
// (tests/test_link.cpp); this is the socket's half: the bind, the port, the clock, the close, the game thread.

#include "CoreMinimal.h"
#include "Async/Async.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Misc/AutomationTest.h"
#include "SocketSubsystem.h"
#include "SocketTypes.h"
#include "Sockets.h"
#include "UObject/GarbageCollection.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include "OWAddressLibrary.h"
#include "OWLinkListener.h"

#include "OWLinkProbe.h"
#include "OWLinkSender.h"

#include <memory>
#include <string>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWLinkListenerTest
{
	using OWLinkSenderTest::FLinkSender;

	constexpr EAutomationTestFlags LinkTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	constexpr double WaitSeconds = 10.0;

	const std::string World = "0199c3a1-7b2e-7c3d-8e4f-5a6b7c8d9e0f";
	const std::string Element = "019a1f3c-2b4e-7d10-8c3a-6f2e9b0d4a71";

	std::string LinkTo(const std::string& Id) { return "ow://" + World + "/character/" + Id; }

	FString F(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

	// What a C++ Receiver was handed.
	struct FHeard
	{
		TArray<FOWAddress> Addresses;
		TArray<FString> Lines;
		bool bAllOnGameThread = true;
	};

	// A listener on a port the system picks, started, whose Receiver keeps each address in Heard and answers bTake.
	TStrongObjectPtr<UOWLinkListener> Listening(FAutomationTestBase& Test, int32 TimeoutMs, const TSharedRef<FHeard>& Heard,
		bool bTake = true)
	{
		TStrongObjectPtr<UOWLinkListener> Listener(UOWLinkListener::MakeLinkListener(nullptr, 0, TimeoutMs));
		Listener->Receiver = [Heard, bTake](const FOWAddress& Address, const FString& Line)
		{
			Heard->Addresses.Add(Address);
			Heard->Lines.Add(Line);
			Heard->bAllOnGameThread = Heard->bAllOnGameThread && IsInGameThread();
			return bTake;
		};
		FString Refusal;
		Test.TestTrue(TEXT("the listener starts"), Listener->Start(Refusal));
		Test.TestEqual(TEXT("and gives no refusal"), Refusal, FString());
		return Listener;
	}

	TSharedPtr<FLinkSender> Send(const UOWLinkListener& Listener, const std::string& Bytes, bool bHalfClose = true)
	{
		return MakeShared<FLinkSender>(Listener.GetPort(), Bytes, bHalfClose);
	}

	// Steps the senders once a frame until each is done or WaitSeconds pass, then runs Then.
	void AwaitSenders(const TArray<TSharedPtr<FLinkSender>>& Senders, TFunction<void()> Then)
	{
		const double Start = FPlatformTime::Seconds();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Senders, Then, Start]()
		{
			bool bAll = true;
			for (const TSharedPtr<FLinkSender>& S : Senders)
			{
				S->Step();
				bAll = bAll && S->Done();
			}
			if (!bAll && FPlatformTime::Seconds() - Start < WaitSeconds) return false;
			Then();
			return true;
		}));
	}

	// Steps the senders once a frame for Seconds, whatever comes, then runs Then.
	void StepFor(const TArray<TSharedPtr<FLinkSender>>& Senders, double Seconds, TFunction<void()> Then)
	{
		const double Start = FPlatformTime::Seconds();
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Senders, Seconds, Then, Start]()
		{
			for (const TSharedPtr<FLinkSender>& S : Senders) S->Step();
			if (FPlatformTime::Seconds() - Start < Seconds) return false;
			Then();
			return true;
		}));
	}

	// A socket of the test's own, bound to 127.0.0.1:Port; true when the bind succeeded. Closed before it returns.
	bool CanBind(int32 Port, bool bReuse)
	{
		ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		FSocket* Thief = Subsystem->CreateSocket(NAME_Stream, TEXT("OWLinkThief"), FNetworkProtocolTypes::IPv4);
		if (!Thief) return false;
		Thief->SetReuseAddr(bReuse);
		TSharedRef<FInternetAddr> Addr = Subsystem->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
		bool bValid = false;
		Addr->SetIp(TEXT("127.0.0.1"), bValid);
		Addr->SetPort(Port);
		const bool bBound = Thief->Bind(*Addr);
		Thief->Close();
		Subsystem->DestroySocket(Thief);
		return bBound;
	}
}

namespace OWLT = OWLinkListenerTest;

// Unity: StartTwice_IsRefused_AndABadPortIsRefused.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkStartTest, "OnlyWorlds.Link.Listener.Start", OWLT::LinkTestFlags)
bool FOWLinkStartTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UOWLinkListener> Listener(UOWLinkListener::MakeLinkListener(nullptr, 0, 0));
	TestFalse(TEXT("made, not yet listening"), Listener->IsRunning());
	TestEqual(TEXT("no port before a start"), Listener->GetPort(), 0);
	FString Refusal;
	TestTrue(TEXT("a start on port 0 listens"), Listener->Start(Refusal));
	TestEqual(TEXT("with no refusal"), Refusal, FString());
	TestTrue(TEXT("running"), Listener->IsRunning());
	TestTrue(TEXT("on a port the system picked"), Listener->GetPort() > 0);
	TestFalse(TEXT("a second start is refused"), Listener->Start(Refusal));
	TestEqual(TEXT("as running"), Refusal, FString(TEXT("running")));
	TestTrue(TEXT("and it still listens"), Listener->IsRunning());
	const int32 Port = Listener->GetPort();
	Listener->Stop();
	TestFalse(TEXT("stopped"), Listener->IsRunning());
	TestEqual(TEXT("no port once stopped"), Listener->GetPort(), 0);
	Listener->Stop();
	TestFalse(TEXT("a second stop is safe"), Listener->IsRunning());

	TStrongObjectPtr<UOWLinkListener> Again(UOWLinkListener::MakeLinkListener(nullptr, Port, 0));
	TestTrue(TEXT("the port is free again at once"), Again->Start(Refusal));
	Again->Stop();
	TestTrue(TEXT("a stopped listener starts again"), Listener->Start(Refusal));
	Listener->Stop();

	for (const int32 Bad : {-1, 65536})
	{
		TStrongObjectPtr<UOWLinkListener> Out(UOWLinkListener::MakeLinkListener(nullptr, Bad, 0));
		TestFalse(FString::Printf(TEXT("port %d is refused"), Bad), Out->Start(Refusal));
		TestEqual(FString::Printf(TEXT("port %d: bad_port"), Bad), Refusal, FString(TEXT("bad_port")));
		TestFalse(FString::Printf(TEXT("port %d: not running"), Bad), Out->IsRunning());
	}
	return true;
}

// Unity: SentLink_IsAccepted_AndYieldsItsReading, TheLineAsReceived_ArrivesBesideItsReading,
// DefaultDispatch_IsTheMainThreadQueue (here: the game thread, with no queue). Godot: a listener in a running tree polls
// itself (here: nothing steps it but the core ticker).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkAcceptedTest, "OnlyWorlds.Link.Listener.Accepted", OWLT::LinkTestFlags)
bool FOWLinkAcceptedTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 2000, Heard);
	if (!Listener->IsRunning()) return true;
	const std::string Link = OWLT::LinkTo(OWLT::Element);
	TSharedPtr<OWLinkSenderTest::FLinkSender> Sender = OWLT::Send(*Listener, Link + "\n");
	TestTrue(TEXT("the sender connects"), Sender->bConnected);
	OWLT::AwaitSenders({Sender}, [this, Listener, Heard, Sender, Link]()
	{
		TestEqual(TEXT("the answer"), Sender->Answer(), FString(TEXT("ok")));
		TestEqual(TEXT("delivered once"), Heard->Addresses.Num(), 1);
		if (Heard->Addresses.Num() == 1)
		{
			const FOWAddress& A = Heard->Addresses[0];
			TestEqual(TEXT("the text form"), A.Form, FString(TEXT("text")));
			TestEqual(TEXT("its world"), A.World, OWLT::F(OWLT::World));
			TestEqual(TEXT("its type"), A.Type, FString(TEXT("character")));
			TestEqual(TEXT("its id"), A.Id, OWLT::F(OWLT::Element));
			TestEqual(TEXT("the line as received, its ending stripped"), Heard->Lines[0], OWLT::F(Link));
		}
		TestTrue(TEXT("on the game thread"), Heard->bAllOnGameThread);
		Listener->Stop();
	});
	return true;
}

// Unity: CrLfEnding_IsTheSameLine.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkCrLfTest, "OnlyWorlds.Link.Listener.CrLf", OWLT::LinkTestFlags)
bool FOWLinkCrLfTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 2000, Heard);
	if (!Listener->IsRunning()) return true;
	const std::string Link = OWLT::LinkTo(OWLT::Element);
	TSharedPtr<OWLinkSenderTest::FLinkSender> Sender = OWLT::Send(*Listener, Link + "\r\n");
	OWLT::AwaitSenders({Sender}, [this, Listener, Heard, Sender, Link]()
	{
		TestEqual(TEXT("the answer"), Sender->Answer(), FString(TEXT("ok")));
		TestEqual(TEXT("delivered once"), Heard->Lines.Num(), 1);
		if (Heard->Lines.Num() == 1) TestEqual(TEXT("the line without its \\r"), Heard->Lines[0], OWLT::F(Link));
		Listener->Stop();
	});
	return true;
}

// Unity: RefusedLink_AnswersTheProfilesRefusal_AndYieldsNothing; an HTTP request is no address.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkRefusedTest, "OnlyWorlds.Link.Listener.Refused", OWLT::LinkTestFlags)
bool FOWLinkRefusedTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 2000, Heard);
	if (!Listener->IsRunning()) return true;
	TSharedPtr<OWLinkSenderTest::FLinkSender> Dragon =
		OWLT::Send(*Listener, "ow://" + OWLT::World + "/dragon/" + OWLT::Element + "\n");
	TSharedPtr<OWLinkSenderTest::FLinkSender> Http =
		OWLT::Send(*Listener, "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", false);
	OWLT::AwaitSenders({Dragon, Http}, [this, Listener, Heard, Dragon, Http]()
	{
		TestEqual(TEXT("a type the standard lacks"), Dragon->Answer(), FString(TEXT("refused unknown_type")));
		TestEqual(TEXT("a web page's request"), Http->Answer(), FString(TEXT("refused not_an_address")));
		TestEqual(TEXT("nothing delivered"), Heard->Addresses.Num(), 0);
		Listener->Stop();
	});
	return true;
}

// Unity: LinePastTheCap_IsRefused, LineAtTheCap_IsRead_NotRefusedForItsLength. Godot: a line past the cap followed by
// more still hears its answer (the drain reads what is still in flight, so the close does not reset the answer).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkCapTest, "OnlyWorlds.Link.Listener.Cap", OWLT::LinkTestFlags)
bool FOWLinkCapTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 2000, Heard);
	if (!Listener->IsRunning()) return true;
	TSharedPtr<OWLinkSenderTest::FLinkSender> Past = OWLT::Send(*Listener, std::string(4097, 'a') + "\n");
	TSharedPtr<OWLinkSenderTest::FLinkSender> At = OWLT::Send(*Listener, std::string(4096, 'a') + "\n");
	TSharedPtr<OWLinkSenderTest::FLinkSender> More = OWLT::Send(*Listener, std::string(4098 + 60000, 'a'), false);
	OWLT::AwaitSenders({Past, At, More}, [this, Listener, Heard, Past, At, More]()
	{
		TestEqual(TEXT("4097 bytes and a newline"), Past->Answer(), FString(TEXT("refused too_long")));
		TestEqual(TEXT("4096 bytes: read, and refused as no address, not for its length"), At->Answer(),
			FString(TEXT("refused not_an_address")));
		TestEqual(TEXT("60 KB past the cap: the answer still arrives"), More->Answer(), FString(TEXT("refused too_long")));
		TestEqual(TEXT("nothing delivered"), Heard->Addresses.Num(), 0);
		Listener->Stop();
	});
	return true;
}

// Unity: SilentSender_IsAnsweredNoLine_AfterTheTimeout. Godot: a line with no newline is answered no_line after the
// timeout (a partial line, its sender still open).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkTimeoutTest, "OnlyWorlds.Link.Listener.Timeout", OWLT::LinkTestFlags)
bool FOWLinkTimeoutTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 300, Heard);
	if (!Listener->IsRunning()) return true;
	const double Start = FPlatformTime::Seconds();
	TSharedPtr<OWLinkSenderTest::FLinkSender> Silent = OWLT::Send(*Listener, "", false);
	TSharedPtr<OWLinkSenderTest::FLinkSender> Partial = OWLT::Send(*Listener, OWLT::LinkTo(OWLT::Element), false);
	OWLT::AwaitSenders({Silent, Partial}, [this, Listener, Heard, Silent, Partial, Start]()
	{
		TestEqual(TEXT("a silent sender"), Silent->Answer(), FString(TEXT("refused no_line")));
		TestEqual(TEXT("a partial line"), Partial->Answer(), FString(TEXT("refused no_line")));
		TestTrue(TEXT("not before the timeout"), Silent->DoneAt - Start >= 0.25 && Partial->DoneAt - Start >= 0.25);
		TestEqual(TEXT("nothing delivered"), Heard->Addresses.Num(), 0);
		Listener->Stop();
	});
	return true;
}

// Unity: SenderThatClosesWithoutANewline_StillDeliversTheLine, SenderThatClosesAtOnce_IsAnsweredNoLine. A sender that
// closes the whole connection at once is let go, and the next is served.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkCloseTest, "OnlyWorlds.Link.Listener.Close", OWLT::LinkTestFlags)
bool FOWLinkCloseTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 5000, Heard);
	if (!Listener->IsRunning()) return true;
	const double Start = FPlatformTime::Seconds();
	const std::string Link = OWLT::LinkTo(OWLT::Element);
	TSharedPtr<OWLinkSenderTest::FLinkSender> NoNewline = OWLT::Send(*Listener, Link, true);
	TSharedPtr<OWLinkSenderTest::FLinkSender> AtOnce = OWLT::Send(*Listener, "", true);
	TSharedPtr<OWLinkSenderTest::FLinkSender> Gone = OWLT::Send(*Listener, "", false);
	Gone->Drop();
	OWLT::AwaitSenders({NoNewline, AtOnce}, [this, Listener, Heard, NoNewline, AtOnce, Start, Link]()
	{
		TestEqual(TEXT("a line ended by the close"), NoNewline->Answer(), FString(TEXT("ok")));
		TestEqual(TEXT("a close with nothing sent"), AtOnce->Answer(), FString(TEXT("refused no_line")));
		TestTrue(TEXT("answered at the close, not at the timeout"), AtOnce->DoneAt - Start < 4.0);
		TestEqual(TEXT("the closed line delivered, once"), Heard->Lines.Num(), 1);
		if (Heard->Lines.Num() == 1) TestEqual(TEXT("as sent"), Heard->Lines[0], OWLT::F(Link));
		TSharedPtr<OWLinkSenderTest::FLinkSender> Next = OWLT::Send(*Listener, OWLT::LinkTo(OWLT::Element) + "\n");
		OWLT::AwaitSenders({Next}, [this, Listener, Heard, Next]()
		{
			TestEqual(TEXT("the next sender is served"), Next->Answer(), FString(TEXT("ok")));
			TestEqual(TEXT("and delivered"), Heard->Lines.Num(), 2);
			Listener->Stop();
		});
	});
	return true;
}

// Unity: DispatchThatRefuses_IsAnsweredNoReceiver_AndNothingRuns, TextFormsDefaultDispatch_..._RefusedWithoutAPump (here:
// nothing bound), and OnLink, the Blueprint form, bound with AddDynamic as a graph binds it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkDeclineTest, "OnlyWorlds.Link.Listener.Decline", OWLT::LinkTestFlags)
bool FOWLinkDeclineTest::RunTest(const FString& Parameters)
{
	const std::string Line = OWLT::LinkTo(OWLT::Element) + "\n";
	FString Refusal;

	TStrongObjectPtr<UOWLinkListener> Nobody(UOWLinkListener::MakeLinkListener(nullptr, 0, 2000));
	TestTrue(TEXT("nothing bound: starts"), Nobody->Start(Refusal));
	auto Declines = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Declining = OWLT::Listening(*this, 2000, Declines, false);

	TStrongObjectPtr<UOWLinkProbe> Probe(NewObject<UOWLinkProbe>(GetTransientPackage()));
	TStrongObjectPtr<UOWLinkListener> Bound(UOWLinkListener::MakeLinkListener(nullptr, 0, 2000));
	Probe->Watch(Bound.Get());
	TestTrue(TEXT("OnLink bound: starts"), Bound->Start(Refusal));

	TStrongObjectPtr<UOWLinkProbe> Shut(NewObject<UOWLinkProbe>(GetTransientPackage()));
	TStrongObjectPtr<UOWLinkListener> Closed(UOWLinkListener::MakeLinkListener(nullptr, 0, 2000));
	Shut->Watch(Closed.Get());
	Closed->bTakesLinks = false;
	TestTrue(TEXT("taking no links: starts"), Closed->Start(Refusal));
	if (!Nobody->IsRunning() || !Declining->IsRunning() || !Bound->IsRunning() || !Closed->IsRunning()) return true;

	TArray<TSharedPtr<OWLinkSenderTest::FLinkSender>> Senders = {
		OWLT::Send(*Nobody, Line), OWLT::Send(*Declining, Line), OWLT::Send(*Bound, Line), OWLT::Send(*Closed, Line)};
	OWLT::AwaitSenders(Senders, [this, Senders, Nobody, Declining, Declines, Bound, Probe, Closed, Shut]()
	{
		TestEqual(TEXT("nothing bound"), Senders[0]->Answer(), FString(TEXT("refused no_receiver")));
		TestEqual(TEXT("a receiver that answers false"), Senders[1]->Answer(), FString(TEXT("refused no_receiver")));
		TestEqual(TEXT("which was asked once"), Declines->Addresses.Num(), 1);
		TestEqual(TEXT("OnLink bound"), Senders[2]->Answer(), FString(TEXT("ok")));
		TestEqual(TEXT("OnLink called once"), Probe->Addresses.Num(), 1);
		if (Probe->Addresses.Num() == 1)
		{
			TestEqual(TEXT("OnLink: the id"), Probe->Addresses[0].Id, OWLT::F(OWLT::Element));
			TestEqual(TEXT("OnLink: the line"), Probe->Lines[0], OWLT::F(OWLT::LinkTo(OWLT::Element)));
		}
		TestTrue(TEXT("OnLink on the game thread"), Probe->bAllOnGameThread);
		TestEqual(TEXT("bTakesLinks false"), Senders[3]->Answer(), FString(TEXT("refused no_receiver")));
		TestEqual(TEXT("and OnLink not called"), Shut->Addresses.Num(), 0);
		Nobody->Stop();
		Declining->Stop();
		Bound->Stop();
		Closed->Stop();
	});
	return true;
}

// Unity: ConnectionsInTurn_EachYieldTheirOwn (here: at once, each its own).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkManyTest, "OnlyWorlds.Link.Listener.Many", OWLT::LinkTestFlags)
bool FOWLinkManyTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 2000, Heard);
	if (!Listener->IsRunning()) return true;
	const TArray<std::string> Ids = {"019a1f3c-2b4e-7d10-8c3a-6f2e9b0d4a71", "019a1f3c-2b4e-7d10-8c3a-6f2e9b0d4a72",
		"019a1f3c-2b4e-7d10-8c3a-6f2e9b0d4a73"};
	TArray<TSharedPtr<OWLinkSenderTest::FLinkSender>> Senders;
	for (const std::string& Id : Ids) Senders.Add(OWLT::Send(*Listener, OWLT::LinkTo(Id) + "\n"));
	OWLT::AwaitSenders(Senders, [this, Listener, Heard, Senders, Ids]()
	{
		for (const TSharedPtr<OWLinkSenderTest::FLinkSender>& S : Senders) TestEqual(TEXT("each answered"), S->Answer(), FString(TEXT("ok")));
		TestEqual(TEXT("each delivered"), Heard->Addresses.Num(), Ids.Num());
		for (const std::string& Id : Ids)
		{
			int32 Found = 0;
			for (int32 I = 0; I < Heard->Addresses.Num(); ++I)
			{
				if (Heard->Addresses[I].Id.Equals(OWLT::F(Id), ESearchCase::CaseSensitive)
					&& Heard->Lines[I].Equals(OWLT::F(OWLT::LinkTo(Id)), ESearchCase::CaseSensitive))
				{
					++Found;
				}
			}
			TestEqual(TEXT("each its own address and line, once"), Found, 1);
		}
		Listener->Stop();
	});
	return true;
}

// Unity: SecondListener_OnATakenPort_SaysSo_AndTheFirstKeepsListening. And finding 6 of the recon: a socket that asks for
// reuse cannot share the port (two reusable sockets would both bind, and neither game would hear port_taken).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkPortTakenTest, "OnlyWorlds.Link.Listener.PortTaken", OWLT::LinkTestFlags)
bool FOWLinkPortTakenTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> First = OWLT::Listening(*this, 2000, Heard);
	if (!First->IsRunning()) return true;
	TStrongObjectPtr<UOWLinkListener> Second(UOWLinkListener::MakeLinkListener(nullptr, First->GetPort(), 2000));
	FString Refusal;
	TestFalse(TEXT("a second listener on the port"), Second->Start(Refusal));
	TestEqual(TEXT("hears port_taken"), Refusal, FString(TEXT("port_taken")));
	TestFalse(TEXT("and is not running"), Second->IsRunning());
	TestFalse(TEXT("a plain socket cannot bind the port"), OWLT::CanBind(First->GetPort(), false));
	TestFalse(TEXT("a socket that asks for reuse cannot share it"), OWLT::CanBind(First->GetPort(), true));
	TestTrue(TEXT("the first keeps listening"), First->IsRunning());
	TSharedPtr<OWLinkSenderTest::FLinkSender> Sender = OWLT::Send(*First, OWLT::LinkTo(OWLT::Element) + "\n");
	OWLT::AwaitSenders({Sender}, [this, First, Heard, Sender]()
	{
		TestEqual(TEXT("the first still answers"), Sender->Answer(), FString(TEXT("ok")));
		TestEqual(TEXT("and delivers"), Heard->Addresses.Num(), 1);
		First->Stop();
	});
	return true;
}

// Unity: Endpoint_IsLoopbackOnly: through every other IPv4 address of the machine, nothing answers.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkLoopbackTest, "OnlyWorlds.Link.Listener.LoopbackOnly", OWLT::LinkTestFlags)
bool FOWLinkLoopbackTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 2000, Heard);
	if (!Listener->IsRunning()) return true;
	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	TArray<TSharedPtr<FInternetAddr>> Adapters;
	Subsystem->GetLocalAdapterAddresses(Adapters);
	auto Reaches = [Subsystem](const FInternetAddr& Through, int32 Port)
	{
		FSocket* Probe = Subsystem->CreateSocket(NAME_Stream, TEXT("OWLinkLoopbackProbe"), FNetworkProtocolTypes::IPv4);
		if (!Probe) return false;
		TSharedRef<FInternetAddr> To = Through.Clone();
		To->SetPort(Port);
		const bool bReached = Probe->SetNonBlocking(true) && Probe->Connect(*To)
			&& Probe->Wait(ESocketWaitConditions::WaitForWrite, FTimespan::FromMilliseconds(500));
		Probe->Close();
		Subsystem->DestroySocket(Probe);
		return bReached;
	};
	TSharedRef<FInternetAddr> Loop = Subsystem->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	bool bValid = false;
	Loop->SetIp(TEXT("127.0.0.1"), bValid);
	TestTrue(TEXT("127.0.0.1 answers"), Reaches(*Loop, Listener->GetPort()));
	int32 Tried = 0;
	const FName IPv4 = FNetworkProtocolTypes::IPv4;
	for (const TSharedPtr<FInternetAddr>& A : Adapters)
	{
		if (!A.IsValid() || A->GetProtocolType() != IPv4) continue;
		const FString Ip = A->ToString(false);
		if (Ip.StartsWith(TEXT("127."))) continue;
		++Tried;
		TestFalse(FString::Printf(TEXT("nothing answers through %s"), *Ip), Reaches(*A, Listener->GetPort()));
	}
	AddInfo(FString::Printf(TEXT("tried %d other IPv4 addresses"), Tried));
	Listener->Stop();
	return true;
}

// Stop listens no more at once and answers a connection still sending its line no_receiver (the forwarder's "try the next
// port"), reading what came before it closes; nothing is delivered.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkStopTest, "OnlyWorlds.Link.Listener.Stop", OWLT::LinkTestFlags)
bool FOWLinkStopTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 5000, Heard);
	if (!Listener->IsRunning()) return true;
	TSharedPtr<OWLinkSenderTest::FLinkSender> MidLine = OWLT::Send(*Listener, OWLT::LinkTo(OWLT::Element), false);
	// Long enough for the ticker to take the connection and read what came; short of the listener's timeout.
	OWLT::StepFor({MidLine}, 0.5, [this, Listener, Heard, MidLine]()
	{
		TestFalse(TEXT("not yet answered"), MidLine->Done());
		const int32 Port = Listener->GetPort();
		Listener->Stop();
		TestFalse(TEXT("stopped at once"), Listener->IsRunning());
		FString Answer = TEXT("unset");
		TestFalse(TEXT("a new connection finds nothing listening"),
			UOWLinkListener::SendLink(Port, OWLT::F(OWLT::LinkTo(OWLT::Element)), 300, Answer));
		TestEqual(TEXT("and no answer"), Answer, FString());
		OWLT::AwaitSenders({MidLine}, [this, Heard, MidLine]()
		{
			TestEqual(TEXT("the line in flight is answered"), MidLine->Answer(), FString(TEXT("refused no_receiver")));
			TestEqual(TEXT("and nothing delivered"), Heard->Addresses.Num(), 0);
		});
	});
	return true;
}

// Unity: Stop_FreesThePort_AndASendThenFails. Godot: a dropped listener frees its port (here: collected).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkFreedTest, "OnlyWorlds.Link.Listener.Freed", OWLT::LinkTestFlags)
bool FOWLinkFreedTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 2000, Heard);
	if (!Listener->IsRunning()) return true;
	const int32 Port = Listener->GetPort();
	Listener->Stop();
	FString Answer = TEXT("unset");
	TestFalse(TEXT("a send to a stopped listener fails"),
		UOWLinkListener::SendLink(Port, OWLT::F(OWLT::LinkTo(OWLT::Element)), 300, Answer));
	TestEqual(TEXT("with no answer"), Answer, FString());
	TestEqual(TEXT("nothing delivered"), Heard->Addresses.Num(), 0);

	FString Refusal;
	TestTrue(TEXT("started again"), Listener->Start(Refusal));
	const int32 Held = Listener->GetPort();
	Listener.Reset();
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
	TStrongObjectPtr<UOWLinkListener> After(UOWLinkListener::MakeLinkListener(nullptr, Held, 2000));
	TestTrue(TEXT("a collected listener frees its port"), After->Start(Refusal));
	After->Stop();
	return true;
}

// Unity: TrySend_NeverSendsALineBreak_OrToNoPort, and a send answered: SendLink blocks its thread, so it runs on one of
// its own while the game thread steps the listener.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkSendTest, "OnlyWorlds.Link.Listener.SendLink", OWLT::LinkTestFlags)
bool FOWLinkSendTest::RunTest(const FString& Parameters)
{
	auto Heard = MakeShared<OWLT::FHeard>();
	TStrongObjectPtr<UOWLinkListener> Listener = OWLT::Listening(*this, 2000, Heard);
	if (!Listener->IsRunning()) return true;
	const int32 Port = Listener->GetPort();
	const FString Link = OWLT::F(OWLT::LinkTo(OWLT::Element));
	FString Answer = TEXT("unset");
	TestFalse(TEXT("a link holding \\n is never sent"), UOWLinkListener::SendLink(Port, Link + TEXT("\n"), 300, Answer));
	TestEqual(TEXT("\\n: no answer"), Answer, FString());
	TestFalse(TEXT("a link holding \\r is never sent"), UOWLinkListener::SendLink(Port, Link + TEXT("\r"), 300, Answer));
	TestFalse(TEXT("port 0"), UOWLinkListener::SendLink(0, Link, 300, Answer));
	TestFalse(TEXT("port 65536"), UOWLinkListener::SendLink(65536, Link, 300, Answer));
	TestFalse(TEXT("a timeout of 0"), UOWLinkListener::SendLink(Port, Link, 0, Answer));

	struct FSent
	{
		bool bOk = false;
		FString Answer;
	};
	const FString Dragon = OWLT::F("ow://" + OWLT::World + "/dragon/" + OWLT::Element);
	auto Good = MakeShared<TFuture<FSent>>(Async(EAsyncExecution::Thread, [Port, Link]()
	{
		FSent S;
		S.bOk = UOWLinkListener::SendLink(Port, Link, 5000, S.Answer);
		return S;
	}));
	auto Bad = MakeShared<TFuture<FSent>>(Async(EAsyncExecution::Thread, [Port, Dragon]()
	{
		FSent S;
		S.bOk = UOWLinkListener::SendLink(Port, Dragon, 5000, S.Answer);
		return S;
	}));
	const double Start = FPlatformTime::Seconds();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Listener, Heard, Good, Bad, Start, Link]()
	{
		if (!(Good->IsReady() && Bad->IsReady()) && FPlatformTime::Seconds() - Start < OWLT::WaitSeconds) return false;
		if (!TestTrue(TEXT("both sends came back"), Good->IsReady() && Bad->IsReady())) return true;
		const FSent G = Good->Get();
		const FSent B = Bad->Get();
		TestTrue(TEXT("a good link is taken"), G.bOk);
		TestEqual(TEXT("answered ok"), G.Answer, FString(TEXT("ok")));
		TestFalse(TEXT("a refused link is not"), B.bOk);
		TestEqual(TEXT("with the refusal"), B.Answer, FString(TEXT("refused unknown_type")));
		TestEqual(TEXT("one delivered, nothing of the refused sends"), Heard->Addresses.Num(), 1);
		if (Heard->Lines.Num() == 1) TestEqual(TEXT("the line sent"), Heard->Lines[0], Link);
		TestTrue(TEXT("on the game thread"), Heard->bAllOnGameThread);
		Listener->Stop();
		return true;
	}));
	return true;
}

// The forwarder starts a game with -OWLink=<link> when no listener takes it (finding 7: one token, or a Development build
// opens a bare ow://... as a map).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWLinkCommandLineTest, "OnlyWorlds.Link.CommandLine", OWLT::LinkTestFlags)
bool FOWLinkCommandLineTest::RunTest(const FString& Parameters)
{
	const FString Link = OWLT::F(OWLT::LinkTo(OWLT::Element));
	FOWAddress Address;
	FString Line;
	FString Reason;
	TestTrue(TEXT("among other arguments"),
		UOWLinkListener::ReadLinkArgument(TEXT("MyGame -game -OWLink=") + Link + TEXT(" -log"), Address, Line, Reason));
	TestEqual(TEXT("its id"), Address.Id, OWLT::F(OWLT::Element));
	TestEqual(TEXT("its type"), Address.Type, FString(TEXT("character")));
	TestEqual(TEXT("the line as written"), Line, Link);
	TestEqual(TEXT("no reason"), Reason, FString());

	TestTrue(TEXT("quoted"), UOWLinkListener::ReadLinkArgument(TEXT("-OWLink=\"") + Link + TEXT("\""), Address, Line, Reason));
	TestEqual(TEXT("quoted: the line"), Line, Link);

	TestFalse(TEXT("none"), UOWLinkListener::ReadLinkArgument(TEXT("MyGame -game -log"), Address, Line, Reason));
	TestEqual(TEXT("none: no reason"), Reason, FString());
	TestEqual(TEXT("none: no line"), Line, FString());

	TestFalse(TEXT("a link that is no address"), UOWLinkListener::ReadLinkArgument(
		TEXT("-OWLink=") + OWLT::F("ow://" + OWLT::World + "/dragon/" + OWLT::Element), Address, Line, Reason));
	TestEqual(TEXT("refused by the profile's word"), Reason, FString(TEXT("unknown_type")));
	TestEqual(TEXT("and an empty address"), Address.Id, FString());

	TestFalse(TEXT("this run's own command line holds none"), UOWLinkListener::ReadCommandLineLink(Address, Line, Reason));
	TestEqual(TEXT("this run's: no reason"), Reason, FString());
	return true;
}

#endif
