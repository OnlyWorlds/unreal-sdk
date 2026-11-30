#include "OWLinkListener.h"

#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "Modules/ModuleManager.h"
#include "SocketSubsystem.h"
#include "SocketTypes.h"
#include "Sockets.h"
#include "UObject/Package.h"

#include "OWAddress.h"
#include "OWAddressDoor.h"
#include "OWConvert.h"
#include "OWLink.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace OWLinkListenerImpl
{
	// The most connections served at once (the Godot SDK's number); more wait in the backlog, unread.
	constexpr int32 MaxConnections = 8;
	// What is read past an answer, at most, and for how long, so closing does not reset the connection before the
	// sender has read its answer (a line past the cap is still arriving). The Unity SDK's numbers.
	constexpr int32 DrainBytes = 65536;
	constexpr double DrainSeconds = 0.2;

	FString Word(const char* W) { return FString(UTF8_TO_TCHAR(W)); }

	std::string Refused(const char* Reason) { return std::string(OnlyWorlds::OWLink::RefusedPrefix) + Reason + "\n"; }

	// A TCP socket on IPv4 (the default on Windows is a dual-stack IPv6 one), never reusable: a socket that asks for reuse
	// shares a port with another that asks too, with no error, and two games would both think they listen.
	FSocket* MakeSocket(ISocketSubsystem& Subsystem, const TCHAR* Description)
	{
		FSocket* Made = Subsystem.CreateSocket(NAME_Stream, Description, FNetworkProtocolTypes::IPv4);
		if (Made) Made->SetReuseAddr(false);
		return Made;
	}

	TSharedRef<FInternetAddr> Loopback(ISocketSubsystem& Subsystem, int32 Port)
	{
		TSharedRef<FInternetAddr> Addr = Subsystem.CreateInternetAddr(FNetworkProtocolTypes::IPv4);
		bool bValid = false;
		Addr->SetIp(TEXT("127.0.0.1"), bValid);
		Addr->SetPort(Port);
		return Addr;
	}
}

// One connection: its line as it arrives, then its answer going out, then the drain before it is closed.
struct FOWLinkConnection
{
	enum class EState : uint8
	{
		Reading,
		Dispatching,
		Answering,
		Draining,
	};

	FSocket* Peer = nullptr;
	EState State = EState::Reading;
	OnlyWorlds::OWLinkLineReader Reader;
	std::string Out;
	size_t Sent = 0;
	int32 Drained = 0;
	double Deadline = 0.0;
};

UOWLinkListener* UOWLinkListener::MakeLinkListener(UObject* Owner, int32 Port, int32 TimeoutMs)
{
	UOWLinkListener* Made = NewObject<UOWLinkListener>(Owner ? Owner : GetTransientPackage());
	Made->RequestedPort = Port;
	Made->LineTimeoutMs = TimeoutMs > 0 ? TimeoutMs : OnlyWorlds::OWLink::DefaultTimeoutMs;
	return Made;
}

bool UOWLinkListener::Start(FString& Refusal)
{
	using namespace OWLinkListenerImpl;
	namespace R = OnlyWorlds::OWLinkRefusal;
	Refusal.Reset();
	if (ListenSocket)
	{
		Refusal = Word(R::Running);
		return false;
	}
	if (RequestedPort < 0 || RequestedPort > 65535)
	{
		Refusal = Word(R::BadPort);
		return false;
	}
	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	FSocket* Made = Subsystem ? MakeSocket(*Subsystem, TEXT("OnlyWorlds link listener")) : nullptr;
	if (!Made)
	{
		Refusal = Word(R::Unavailable);
		return false;
	}
	if (!Made->Bind(*Loopback(*Subsystem, RequestedPort)))
	{
		// Read at once, before another socket call: a taken port, and on Windows a reserved one, is the port's word.
		const ESocketErrors Error = Subsystem->GetLastErrorCode();
		Made->Close();
		Subsystem->DestroySocket(Made);
		Refusal = Word(Error == SE_EADDRINUSE || Error == SE_EACCES ? R::PortTaken : R::Unavailable);
		return false;
	}
	if (!Made->Listen(MaxConnections) || !Made->SetNonBlocking(true))
	{
		Made->Close();
		Subsystem->DestroySocket(Made);
		Refusal = Word(R::Unavailable);
		return false;
	}
	Sockets = Subsystem;
	ListenSocket = Made;
	ListeningPort = Made->GetPortNo();
	if (!TickHandle.IsValid())
	{
		TWeakObjectPtr<UOWLinkListener> Weak(this);
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(TEXT("OnlyWorlds link listener"), 0.0f,
			[Weak](float)
			{
				UOWLinkListener* Self = Weak.Get();
				return Self ? Self->Tick() : false;
			});
	}
	return true;
}

void UOWLinkListener::Stop()
{
	if (!ListenSocket) return;
	ListenSocket->Close();
	Sockets->DestroySocket(ListenSocket);
	ListenSocket = nullptr;
	ListeningPort = 0;
	// The game takes no more links: a line still on its way is answered so, and the ticker goes on until each
	// connection has its answer and its drain.
	const double Now = FPlatformTime::Seconds();
	for (const TSharedPtr<FOWLinkConnection>& C : Connections)
	{
		if (C->State != FOWLinkConnection::EState::Reading) continue;
		C->Out = OWLinkListenerImpl::Refused(OnlyWorlds::OWLinkRefusal::NoReceiver);
		C->Sent = 0;
		C->State = FOWLinkConnection::EState::Answering;
		C->Deadline = Now + LineTimeoutMs / 1000.0;
	}
}

int32 UOWLinkListener::GetPort() const
{
	return ListenSocket ? ListeningPort : 0;
}

bool UOWLinkListener::IsRunning() const
{
	return ListenSocket != nullptr;
}

bool UOWLinkListener::Tick()
{
	Step();
	const bool bMore = ListenSocket != nullptr || Connections.Num() > 0;
	if (!bMore) TickHandle.Reset();
	return bMore;
}

void UOWLinkListener::Step()
{
	const double Now = FPlatformTime::Seconds();
	if (ListenSocket) Accept(Now);
	// By index, and holding each connection: a handler may stop or start this listener while it runs (neither removes
	// a connection), and only this loop removes one.
	for (int32 I = 0; I < Connections.Num();)
	{
		const TSharedPtr<FOWLinkConnection> C = Connections[I];
		if (Serve(*C, Now))
		{
			CloseConnection(*C);
			Connections.RemoveAt(I);
		}
		else
		{
			++I;
		}
	}
}

void UOWLinkListener::Accept(double Now)
{
	bool bPending = false;
	while (Connections.Num() < OWLinkListenerImpl::MaxConnections && ListenSocket->HasPendingConnection(bPending) && bPending)
	{
		FSocket* Peer = ListenSocket->Accept(TEXT("OnlyWorlds link"));
		if (!Peer) return;
		Peer->SetNonBlocking(true);
		Peer->SetNoDelay(true);
		TSharedPtr<FOWLinkConnection> C = MakeShared<FOWLinkConnection>();
		C->Peer = Peer;
		C->Deadline = Now + LineTimeoutMs / 1000.0;
		Connections.Add(C);
	}
}

bool UOWLinkListener::Serve(FOWLinkConnection& C, double Now)
{
	using EState = FOWLinkConnection::EState;
	if (C.State == EState::Reading)
	{
		uint8 Buffer[OnlyWorlds::OWLink::MaxLineBytes + 2];
		while (!C.Reader.Done())
		{
			const int32 Want = static_cast<int32>(std::min(C.Reader.Wants(), sizeof(Buffer)));
			int32 Read = 0;
			if (!C.Peer->Recv(Buffer, Want, Read))
			{
				// The sender closed its side (what came is the line), or the connection failed, which a stream socket
				// here answers the same way: either ends the line.
				C.Reader.Close();
				break;
			}
			if (Read <= 0) break;  // nothing more has arrived yet
			C.Reader.Feed(std::string_view(reinterpret_cast<const char*>(Buffer), static_cast<size_t>(Read)));
		}
		if (!C.Reader.Done() && Now >= C.Deadline) C.Reader.Expire();
		if (!C.Reader.Done()) return false;

		const OnlyWorlds::OWLinkHeard Heard = OnlyWorlds::OWLink::Hear(C.Reader);
		bool bTaken = false;
		if (Heard.ok)
		{
			C.State = EState::Dispatching;
			bTaken = Dispatch(OWAddressDoor::FromReading(Heard.reading), OWConvert::Str(Heard.line));
		}
		C.Out = OnlyWorlds::OWLink::AnswerLine(Heard, bTaken);
		C.Sent = 0;
		C.State = EState::Answering;
		C.Deadline = Now + LineTimeoutMs / 1000.0;
	}

	if (C.State == EState::Answering)
	{
		while (C.Sent < C.Out.size())
		{
			int32 Wrote = 0;
			const uint8* From = reinterpret_cast<const uint8*>(C.Out.data()) + C.Sent;
			if (!C.Peer->Send(From, static_cast<int32>(C.Out.size() - C.Sent), Wrote))
			{
				if (Sockets->GetLastErrorCode() != SE_EWOULDBLOCK) return true;  // the sender left
				break;
			}
			if (Wrote <= 0) break;
			C.Sent += static_cast<size_t>(Wrote);
		}
		if (C.Sent < C.Out.size()) return Now >= C.Deadline;
		C.Peer->Shutdown(ESocketShutdownMode::Write);
		C.State = EState::Draining;
		C.Deadline = Now + OWLinkListenerImpl::DrainSeconds;
	}

	if (C.State == EState::Draining)
	{
		// All that has arrived, up to what the drain may still take: one piece a frame could leave a fast sender's
		// bytes unread when the time runs out, and closing on unread bytes resets the connection.
		uint8 Scratch[4096];
		while (C.Drained < OWLinkListenerImpl::DrainBytes)
		{
			int32 Read = 0;
			const int32 Want = FMath::Min<int32>(static_cast<int32>(sizeof(Scratch)), OWLinkListenerImpl::DrainBytes - C.Drained);
			if (!C.Peer->Recv(Scratch, Want, Read)) return true;  // the sender closed: it has its answer
			if (Read <= 0) break;
			C.Drained += Read;
		}
		return C.Drained >= OWLinkListenerImpl::DrainBytes || Now >= C.Deadline;
	}
	return false;
}

bool UOWLinkListener::Dispatch(const FOWAddress& Address, const FString& Line)
{
	if (!bTakesLinks) return false;
	if (Receiver)
	{
		// A copy: the receiver may replace itself while it runs.
		const FOWLinkReceiver Taker = Receiver;
		return Taker(Address, Line);
	}
	if (!OnLink.IsBound()) return false;
	OnLink.Broadcast(Address, Line);
	return true;
}

void UOWLinkListener::CloseConnection(FOWLinkConnection& C)
{
	if (!C.Peer) return;
	C.Peer->Close();
	Sockets->DestroySocket(C.Peer);
	C.Peer = nullptr;
}

void UOWLinkListener::CloseNow()
{
	if (!Sockets) return;
	// At the engine's exit the socket module may be gone before the last garbage collection: the process's end closes
	// what is left.
	if (!FModuleManager::Get().IsModuleLoaded(TEXT("Sockets")))
	{
		ListenSocket = nullptr;
		ListeningPort = 0;
		Connections.Reset();
		return;
	}
	Stop();
	for (const TSharedPtr<FOWLinkConnection>& C : Connections)
	{
		if (!C->Peer) continue;
		if (C->State == FOWLinkConnection::EState::Answering && C->Sent < C->Out.size())
		{
			int32 Wrote = 0;
			C->Peer->Send(reinterpret_cast<const uint8*>(C->Out.data()) + C->Sent, static_cast<int32>(C->Out.size() - C->Sent), Wrote);
		}
		C->Peer->Shutdown(ESocketShutdownMode::Write);
		// What has already arrived, so the close does not reset an answer still on its way.
		uint8 Scratch[4096];
		int32 Read = 0;
		int32 Drained = 0;
		while (Drained < OWLinkListenerImpl::DrainBytes && C->Peer->Recv(Scratch, static_cast<int32>(sizeof(Scratch)), Read) && Read > 0) Drained += Read;
		CloseConnection(*C);
	}
	Connections.Reset();
}

void UOWLinkListener::BeginDestroy()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	CloseNow();
	Super::BeginDestroy();
}

bool UOWLinkListener::ReadLinkArgument(const FString& CommandLine, FOWAddress& Address, FString& Line, FString& Reason)
{
	Address = FOWAddress();
	Line.Reset();
	Reason.Reset();
	FString Value;
	if (!FParse::Value(*CommandLine, TEXT("-OWLink="), Value, /*bShouldStopOnSeparator*/ false)) return false;
	Line = Value;
	const OnlyWorlds::OWAddressReading Reading = OnlyWorlds::OWAddress::Parse(OWConvert::Utf8(Value));
	if (!Reading.ok)
	{
		Reason = OWConvert::Str(Reading.reason);
		return false;
	}
	Address = OWAddressDoor::FromReading(Reading);
	return true;
}

bool UOWLinkListener::ReadCommandLineLink(FOWAddress& Address, FString& Line, FString& Reason)
{
	return ReadLinkArgument(FCommandLine::Get(), Address, Line, Reason);
}

bool UOWLinkListener::SendLink(int32 Port, const FString& Link, int32 TimeoutMs, FString& Answer)
{
	using namespace OWLinkListenerImpl;
	Answer.Reset();
	if (Port <= 0 || Port > 65535 || TimeoutMs <= 0) return false;
	const std::optional<std::string> Request = OnlyWorlds::OWLink::RequestLine(OWConvert::Utf8(Link));
	if (!Request) return false;
	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	FSocket* Sender = Subsystem ? MakeSocket(*Subsystem, TEXT("OnlyWorlds link sender")) : nullptr;
	if (!Sender) return false;
	ON_SCOPE_EXIT
	{
		Sender->Close();
		Subsystem->DestroySocket(Sender);
	};

	const double End = FPlatformTime::Seconds() + TimeoutMs / 1000.0;
	auto Left = [End]() { return FTimespan::FromSeconds(FMath::Max(0.001, End - FPlatformTime::Seconds())); };
	auto Late = [End]() { return FPlatformTime::Seconds() >= End; };

	if (!Sender->SetNonBlocking(true) || !Sender->Connect(*Loopback(*Subsystem, Port))) return false;
	if (!Sender->Wait(ESocketWaitConditions::WaitForWrite, Left())) return false;

	size_t Sent = 0;
	while (Sent < Request->size())
	{
		int32 Wrote = 0;
		if (Sender->Send(reinterpret_cast<const uint8*>(Request->data()) + Sent, static_cast<int32>(Request->size() - Sent), Wrote) && Wrote > 0)
		{
			Sent += static_cast<size_t>(Wrote);
			continue;
		}
		if (Subsystem->GetLastErrorCode() != SE_EWOULDBLOCK || Late()) return false;
		Sender->Wait(ESocketWaitConditions::WaitForWrite, Left());
	}
	Sender->Shutdown(ESocketShutdownMode::Write);

	std::string Got;
	while (Got.size() < OnlyWorlds::OWLink::MaxAnswerBytes && Got.find('\n') == std::string::npos && !Late())
	{
		if (!Sender->Wait(ESocketWaitConditions::WaitForRead, Left())) break;
		uint8 Buffer[OnlyWorlds::OWLink::MaxAnswerBytes];
		int32 Read = 0;
		if (!Sender->Recv(Buffer, static_cast<int32>(OnlyWorlds::OWLink::MaxAnswerBytes - Got.size()), Read)) break;  // closed
		Got.append(reinterpret_cast<const char*>(Buffer), static_cast<size_t>(Read));
	}
	const std::optional<std::string> Said = OnlyWorlds::OWLink::ReadAnswer(Got);
	if (!Said) return false;
	Answer = OWConvert::Str(*Said);
	return *Said == OnlyWorlds::OWLink::Accepted;
}
