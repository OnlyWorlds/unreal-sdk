#pragma once
// A test's own sender of link lines, for the link listener's tests (OWLinkListenerTests.cpp), as OWOneAnswer.h is a test's
// own server: it connects to 127.0.0.1:<port> when made (the system completes a connection from the listener's backlog,
// before the listener takes it), then, stepped once a frame from the game thread, writes the bytes it was given, shuts
// its side for writing when asked (what the forwarder and the SDKs' senders do after the line), and reads what comes
// back until a "\n" or the listener's close. Tests only.

#include "CoreMinimal.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "SocketTypes.h"
#include "Sockets.h"

#include <string>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWLinkSenderTest
{
	class FLinkSender
	{
	public:
		FLinkSender(int32 Port, std::string InBytes, bool bInHalfClose)
			: Bytes(std::move(InBytes)), bHalfClose(bInHalfClose)
		{
			Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
			Socket = Subsystem->CreateSocket(NAME_Stream, TEXT("OWLinkSender"), FNetworkProtocolTypes::IPv4);
			TSharedRef<FInternetAddr> Addr = Subsystem->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
			bool bValid = false;
			Addr->SetIp(TEXT("127.0.0.1"), bValid);
			Addr->SetPort(Port);
			bConnected = Socket && bValid && Socket->Connect(*Addr) && Socket->SetNonBlocking(true);
		}

		~FLinkSender() { Drop(); }

		FLinkSender(const FLinkSender&) = delete;
		FLinkSender& operator=(const FLinkSender&) = delete;

		bool bConnected = false;

		// Writes what is left of its bytes, then reads what has come back; once a frame.
		void Step()
		{
			if (!Socket || bDone) return;
			while (Sent < Bytes.size())
			{
				int32 Wrote = 0;
				if (!Socket->Send(reinterpret_cast<const uint8*>(Bytes.data()) + Sent, static_cast<int32>(Bytes.size() - Sent), Wrote) || Wrote <= 0) break;
				Sent += static_cast<size_t>(Wrote);
			}
			if (Sent == Bytes.size() && bHalfClose && !bShut)
			{
				Socket->Shutdown(ESocketShutdownMode::Write);
				bShut = true;
			}
			uint8 Buf[512];
			for (;;)
			{
				int32 Read = 0;
				if (!Socket->Recv(Buf, static_cast<int32>(sizeof(Buf)), Read))
				{
					bClosed = true;
					break;
				}
				if (Read <= 0) break;
				Got.append(reinterpret_cast<const char*>(Buf), static_cast<size_t>(Read));
			}
			if (Got.find('\n') != std::string::npos || bClosed)
			{
				bDone = true;
				DoneAt = FPlatformTime::Seconds();
			}
		}

		// The answer has come, or the listener closed.
		bool Done() const { return bDone; }
		// The answer line without its "\n"; "" when none came.
		FString Answer() const
		{
			const size_t At = Got.find('\n');
			return At == std::string::npos ? FString() : FString(UTF8_TO_TCHAR(Got.substr(0, At).c_str()));
		}
		// Every byte of what it sent went out.
		bool AllSent() const { return Sent == Bytes.size(); }
		double DoneAt = 0.0;

		// Closes the whole connection at once, before anything is answered.
		void Drop()
		{
			if (!Socket) return;
			Socket->Close();
			Subsystem->DestroySocket(Socket);
			Socket = nullptr;
			bDone = true;
		}

	private:
		std::string Bytes;
		bool bHalfClose = false;
		ISocketSubsystem* Subsystem = nullptr;
		FSocket* Socket = nullptr;
		size_t Sent = 0;
		bool bShut = false;
		bool bClosed = false;
		bool bDone = false;
		std::string Got;
	};
}

#endif
