#pragma once
// The sign-in's return listener (UOWClientSignIn, OWSignInNodes.h): HTTP on 127.0.0.1 only, for one request, the
// sign-in's return. UOWLinkListener's shape: an IPv4 socket that never asks for address reuse, non-blocking, stepped
// from the core ticker on the game thread, no thread of its own. Each request head is judged by the core
// (OWSignIn::ReadReturn): the return is answered with the small page and claims the sign-in, once; anything else is
// answered 404 and the wait goes on. A head is at most 8 KiB and 10 s, else the connection is dropped with no answer; at
// most 16 connections are served at once; every answer is followed by a short drain so the close does not reset it.
// It logs nothing: a request's line and head hold the code.

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Templates/SharedPointer.h"

#include "OWSignIn.h"

#include <string>

class FSocket;
class ISocketSubsystem;
struct FOWSignInPeer;

class FOWSignInListener : public TSharedFromThis<FOWSignInListener>
{
public:
	~FOWSignInListener();

	/** Binds 127.0.0.1:Port (0: one the system picks) and starts stepping. False with Why when it cannot. */
	bool Listen(int32 Port, FString& Why);
	/** The port bound; 0 before Listen and after Close. */
	int32 GetPort() const;
	/** The state the return must carry; before it, every request is a 404. */
	void Expect(const std::string& State);
	/** Stops listening: no new connection, a head still arriving is dropped, an answer on its way is finished. */
	void Close();

	/** Called once, at the end of the step that read the first request that is the return, after the listener closed. */
	TFunction<void(const OnlyWorlds::OWReturnVerdict&)> OnClaim;
	/** How long a connection may take to send its head, in seconds. */
	double HeadSeconds = OnlyWorlds::OWSignIn::HeadTimeoutMs / 1000.0;

private:
	bool Tick();
	void Accept(double Now);
	// True when the peer is done with and can be closed.
	bool Serve(FOWSignInPeer& Peer, double Now);
	void ClosePeer(FOWSignInPeer& Peer);
	void CloseSocketsNow();

	ISocketSubsystem* Sockets = nullptr;
	FSocket* ListenSocket = nullptr;
	int32 BoundPort = 0;
	std::string ExpectedState;
	bool bClaimed = false;
	OnlyWorlds::OWReturnVerdict Claimed;
	TArray<TSharedPtr<FOWSignInPeer>> Peers;
	FTSTicker::FDelegateHandle TickHandle;
};
