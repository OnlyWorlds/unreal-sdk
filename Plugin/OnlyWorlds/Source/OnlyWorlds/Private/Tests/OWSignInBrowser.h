#pragma once
// The browser's half of the sign-in's tests (OWSignInTests.cpp), as OWLinkSender.h is the link listener's: it connects
// to 127.0.0.1:<port> when made, then, stepped once a frame from the game thread, writes the bytes it was given and
// reads what comes back until the listener closes the connection. Unlike the link sender it reads past the first line
// break: an HTTP answer is a status line, headers and a page. Tests only.

#include "CoreMinimal.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "SocketTypes.h"
#include "Sockets.h"

#include <string>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace OWSignInBrowserTest
{
	class FBrowser
	{
	public:
		FBrowser(int32 Port, std::string InBytes) : Bytes(std::move(InBytes))
		{
			Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
			Socket = Subsystem->CreateSocket(NAME_Stream, TEXT("OWSignInBrowser"), FNetworkProtocolTypes::IPv4);
			TSharedRef<FInternetAddr> Addr = Subsystem->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
			bool bValid = false;
			Addr->SetIp(TEXT("127.0.0.1"), bValid);
			Addr->SetPort(Port);
			bConnected = Socket && bValid && Socket->Connect(*Addr) && Socket->SetNonBlocking(true);
			if (!bConnected) Drop();
		}

		~FBrowser() { Drop(); }

		FBrowser(const FBrowser&) = delete;
		FBrowser& operator=(const FBrowser&) = delete;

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
			uint8 Buf[4096];
			for (;;)
			{
				int32 Read = 0;
				// False: the listener closed its side (or reset); true with nothing read: nothing yet.
				if (!Socket->Recv(Buf, static_cast<int32>(sizeof(Buf)), Read))
				{
					bDone = true;
					break;
				}
				if (Read <= 0) break;
				Got.append(reinterpret_cast<const char*>(Buf), static_cast<size_t>(Read));
			}
		}

		// The listener closed the connection (with or without an answer).
		bool Done() const { return bDone; }
		// Every byte that came back, as received.
		const std::string& Answer() const { return Got; }
		bool AllSent() const { return Sent == Bytes.size(); }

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
		ISocketSubsystem* Subsystem = nullptr;
		FSocket* Socket = nullptr;
		size_t Sent = 0;
		bool bDone = false;
		std::string Got;
	};
}

#endif
