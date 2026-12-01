#include "OWSignInListener.h"

#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Modules/ModuleManager.h"
#include "SocketSubsystem.h"
#include "SocketTypes.h"
#include "Sockets.h"

#include <algorithm>
#include <optional>
#include <string_view>

namespace OWSignInListenerImpl
{
	// What is read past an answer, at most, and for how long, so the close does not reset the answer (the link
	// listener's numbers).
	constexpr int32 DrainBytes = 65536;
	constexpr double DrainSeconds = 0.2;
	constexpr double AnswerSeconds = 2.0;

	bool SocketsLoaded() { return FModuleManager::Get().IsModuleLoaded(TEXT("Sockets")); }
}

// One connection: its head as it arrives, then its answer going out, then the drain before it is closed.
struct FOWSignInPeer
{
	enum class EState : uint8
	{
		Reading,
		Answering,
		Draining,
	};

	FSocket* Socket = nullptr;
	EState State = EState::Reading;
	std::string Head;
	std::string Out;
	size_t Sent = 0;
	int32 Drained = 0;
	double Deadline = 0.0;
};

FOWSignInListener::~FOWSignInListener()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	CloseSocketsNow();
}

bool FOWSignInListener::Listen(int32 Port, FString& Why)
{
	Why.Reset();
	if (ListenSocket)
	{
		Why = TEXT("The sign-in is listening already.");
		return false;
	}
	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	// IPv4 (the default on Windows is a dual-stack socket), never reusable: a socket that asks for reuse shares a port
	// with another that asks too.
	FSocket* Made = Subsystem ? Subsystem->CreateSocket(NAME_Stream, TEXT("OnlyWorlds sign-in"), FNetworkProtocolTypes::IPv4) : nullptr;
	if (!Made)
	{
		Why = TEXT("This platform cannot listen for the sign-in's return: it has no sockets. Nothing was opened or sent.");
		return false;
	}
	Made->SetReuseAddr(false);
	TSharedRef<FInternetAddr> Addr = Subsystem->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	bool bValid = false;
	Addr->SetIp(TEXT("127.0.0.1"), bValid);
	Addr->SetPort(Port);
	if (!Made->Bind(*Addr) || !Made->Listen(OnlyWorlds::OWSignIn::MaxConnections) || !Made->SetNonBlocking(true))
	{
		Made->Close();
		Subsystem->DestroySocket(Made);
		Why = FString::Printf(TEXT("The sign-in could not listen on 127.0.0.1:%d (the port is taken or reserved). Nothing was opened or sent."), Port);
		return false;
	}
	Sockets = Subsystem;
	ListenSocket = Made;
	BoundPort = Made->GetPortNo();
	TSharedRef<FOWSignInListener> Self = AsShared();
	// The ticker holds the listener until its last answer has drained: the node may be gone by then.
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(TEXT("OnlyWorlds sign-in listener"), 0.0f,
		[Self](float) { return Self->Tick(); });
	return true;
}

int32 FOWSignInListener::GetPort() const
{
	return ListenSocket ? BoundPort : 0;
}

void FOWSignInListener::Expect(const std::string& State)
{
	ExpectedState = State;
}

void FOWSignInListener::Close()
{
	if (ListenSocket && Sockets && OWSignInListenerImpl::SocketsLoaded())
	{
		ListenSocket->Close();
		Sockets->DestroySocket(ListenSocket);
	}
	ListenSocket = nullptr;
	BoundPort = 0;
	OnClaim = nullptr;
	// A head still arriving gets no answer; an answer on its way is finished and drained by the next steps.
	for (int32 I = Peers.Num() - 1; I >= 0; --I)
	{
		if (Peers[I]->State != FOWSignInPeer::EState::Reading) continue;
		ClosePeer(*Peers[I]);
		Peers.RemoveAt(I);
	}
}

bool FOWSignInListener::Tick()
{
	if (!OWSignInListenerImpl::SocketsLoaded())
	{
		// The engine is shutting down: the process's end closes what is left.
		ListenSocket = nullptr;
		Peers.Reset();
		TickHandle.Reset();
		return false;
	}
	const double Now = FPlatformTime::Seconds();
	if (ListenSocket) Accept(Now);
	const bool bWasClaimed = bClaimed;
	for (int32 I = 0; I < Peers.Num();)
	{
		const TSharedPtr<FOWSignInPeer> P = Peers[I];
		if (Serve(*P, Now))
		{
			ClosePeer(*P);
			Peers.Remove(P);
		}
		else
		{
			++I;
		}
	}
	// At the claim the listening socket closes, every other connection read this step has its answer and the rest are
	// closed; then the exchange starts, once, after the loop, so nothing it does reaches a peer mid-step.
	if (bClaimed && !bWasClaimed)
	{
		const TFunction<void(const OnlyWorlds::OWReturnVerdict&)> Claim = OnClaim;
		const OnlyWorlds::OWReturnVerdict Verdict = Claimed;
		Close();
		if (Claim) Claim(Verdict);
	}
	const bool bMore = ListenSocket != nullptr || Peers.Num() > 0;
	if (!bMore) TickHandle.Reset();
	return bMore;
}

void FOWSignInListener::Accept(double Now)
{
	bool bPending = false;
	while (Peers.Num() < OnlyWorlds::OWSignIn::MaxConnections && ListenSocket->HasPendingConnection(bPending) && bPending)
	{
		FSocket* Socket = ListenSocket->Accept(TEXT("OnlyWorlds sign-in return"));
		if (!Socket) return;
		Socket->SetNonBlocking(true);
		Socket->SetNoDelay(true);
		TSharedPtr<FOWSignInPeer> P = MakeShared<FOWSignInPeer>();
		P->Socket = Socket;
		P->Deadline = Now + HeadSeconds;
		Peers.Add(P);
	}
}

bool FOWSignInListener::Serve(FOWSignInPeer& P, double Now)
{
	using EState = FOWSignInPeer::EState;
	if (P.State == EState::Reading)
	{
		std::optional<size_t> End;
		uint8 Buffer[4096];
		while (true)
		{
			End = OnlyWorlds::OWSignIn::HeadEnd(P.Head);
			if (End || P.Head.size() > OnlyWorlds::OWSignIn::MaxHeadBytes) break;
			const int32 Want = static_cast<int32>(std::min<size_t>(sizeof(Buffer), OnlyWorlds::OWSignIn::MaxHeadBytes + 1 - P.Head.size()));
			int32 Read = 0;
			if (!P.Socket->Recv(Buffer, Want, Read)) return true;  // closed or failed before a whole head: no answer
			if (Read <= 0) break;  // nothing more yet
			P.Head.append(reinterpret_cast<const char*>(Buffer), static_cast<size_t>(Read));
		}
		if (!End)
		{
			// Past 8 KiB, or past its time: dropped with no answer.
			return P.Head.size() > OnlyWorlds::OWSignIn::MaxHeadBytes || Now >= P.Deadline;
		}
		if (*End > OnlyWorlds::OWSignIn::MaxHeadBytes) return true;
		const OnlyWorlds::OWReturnVerdict Verdict = OnlyWorlds::OWSignIn::ReadReturn(
			std::string_view(P.Head).substr(0, *End), BoundPort, OnlyWorlds::OWSignIn::GamesReturnPath, ExpectedState);
		P.Head.clear();
		P.Out = Verdict.right ? OnlyWorlds::OWSignIn::ReturnPage(Verdict.cancelled) : OnlyWorlds::OWSignIn::NotFoundAnswer();
		P.Sent = 0;
		P.State = EState::Answering;
		P.Deadline = Now + OWSignInListenerImpl::AnswerSeconds;
		// The first return claims the sign-in; a second one (a browser's retry) gets the same page and nothing more.
		if (Verdict.right && !bClaimed)
		{
			bClaimed = true;
			Claimed = Verdict;
		}
	}

	if (P.State == EState::Answering)
	{
		while (P.Sent < P.Out.size())
		{
			int32 Wrote = 0;
			const uint8* From = reinterpret_cast<const uint8*>(P.Out.data()) + P.Sent;
			if (!P.Socket->Send(From, static_cast<int32>(P.Out.size() - P.Sent), Wrote))
			{
				if (Sockets->GetLastErrorCode() != SE_EWOULDBLOCK) return true;  // the browser left
				break;
			}
			if (Wrote <= 0) break;
			P.Sent += static_cast<size_t>(Wrote);
		}
		if (P.Sent < P.Out.size()) return Now >= P.Deadline;
		P.Socket->Shutdown(ESocketShutdownMode::Write);
		P.State = EState::Draining;
		P.Deadline = Now + OWSignInListenerImpl::DrainSeconds;
	}

	if (P.State == EState::Draining)
	{
		// What the browser still sends (a body, a pipelined request), read and dropped, so the close does not reset
		// the answer before it is read.
		uint8 Scratch[4096];
		while (P.Drained < OWSignInListenerImpl::DrainBytes)
		{
			int32 Read = 0;
			const int32 Want = FMath::Min<int32>(static_cast<int32>(sizeof(Scratch)), OWSignInListenerImpl::DrainBytes - P.Drained);
			if (!P.Socket->Recv(Scratch, Want, Read)) return true;  // the browser closed: it has its answer
			if (Read <= 0) break;
			P.Drained += Read;
		}
		return P.Drained >= OWSignInListenerImpl::DrainBytes || Now >= P.Deadline;
	}
	return false;
}

void FOWSignInListener::ClosePeer(FOWSignInPeer& P)
{
	if (!P.Socket) return;
	if (Sockets && OWSignInListenerImpl::SocketsLoaded())
	{
		P.Socket->Close();
		Sockets->DestroySocket(P.Socket);
	}
	P.Socket = nullptr;
}

void FOWSignInListener::CloseSocketsNow()
{
	if (!Sockets || !OWSignInListenerImpl::SocketsLoaded())
	{
		ListenSocket = nullptr;
		Peers.Reset();
		return;
	}
	if (ListenSocket)
	{
		ListenSocket->Close();
		Sockets->DestroySocket(ListenSocket);
		ListenSocket = nullptr;
	}
	for (const TSharedPtr<FOWSignInPeer>& P : Peers) ClosePeer(*P);
	Peers.Reset();
}
