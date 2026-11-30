#pragma once
// A listener on 127.0.0.1, never another interface, for address links (an ow:// link, or the site's address for an
// element) clicked outside the game: in a browser, in a note. A small forwarder the operating system runs (the plugin's
// Extras/ow-link, for Windows, registered by you) offers the link to the running game over the loopback interface, and
// starts the game with -OWLink=<link> when no game takes it. The Unity SDK's OWLinkListener is the reference, and the
// Godot SDK's speaks the same protocol.
//
// The protocol is the core's (OWLink.h): one line each way. A sender connects to 127.0.0.1:<port> and writes one
// address as UTF-8, ended by "\n" (at most 4096 bytes before it). The listener answers "ok\n" when it read an address
// and handed it on, or "refused <reason>\n", then closes. A line the address profile refuses (an HTTP request a web page
// sends is one) is answered with the profile's own word and goes no further. A link can only deliver an address: no
// other verb, no file, no process. Treat it as untrusted input, as you treat a typed one.
//
// It runs on the game thread with no thread of its own: the core ticker steps its non-blocking sockets every frame, and
// OnLink (or the C++ Receiver) is called from that step. Keep the listener in a variable (a UPROPERTY): when garbage
// collection takes it, it stops.

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "UObject/Object.h"

#include "OWAddressLibrary.h"

#include "OWLinkListener.generated.h"

class FSocket;
class ISocketSubsystem;
struct FOWLinkConnection;

/** An address a link delivered, and the line as received, its ending stripped (what a paste of the link would carry). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOWLinkReceived, const FOWAddress&, Address, const FString&, Line);

/** C++: what receives an address a link delivered, and answers whether it took it (UOWLinkListener::Receiver). */
using FOWLinkReceiver = TFunction<bool(const FOWAddress& Address, const FString& Line)>;

/**
 * Hears ow:// links on 127.0.0.1:<port> while running and hands each address it reads to the game, on the game thread.
 * Start answers false and a refusal when it cannot listen: "port_taken" (another game or editor has the port, or
 * Windows reserves it), "bad_port", "running" or "unavailable".
 */
UCLASS(BlueprintType)
class ONLYWORLDS_API UOWLinkListener : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * A listener for Port on 127.0.0.1 (0: a free port the system picks; read GetPort after Start), not yet listening.
	 * TimeoutMs is how long one connection may take to deliver its line (0 or less: the default, 2000).
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Link", meta = (DefaultToSelf = "Owner", AdvancedDisplay = "TimeoutMs"))
	static UOWLinkListener* MakeLinkListener(UObject* Owner, int32 Port, int32 TimeoutMs = 2000);

	/**
	 * Binds 127.0.0.1 and starts listening. False with the Refusal when it cannot: "running" (already listening),
	 * "bad_port" (not 0 to 65535), "port_taken" (held by another listener or process, or reserved), "unavailable".
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Link")
	bool Start(FString& Refusal);

	/**
	 * Stops listening and frees the port at once. A connection still sending its line is answered "refused no_receiver",
	 * so the forwarder tries its next port or starts the game. Safe to call when stopped.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Link")
	void Stop();

	/** The port it listens on while running; 0 when stopped. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Link")
	int32 GetPort() const;

	/** True between a Start that answered true and Stop. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Link")
	bool IsRunning() const;

	/**
	 * Each address a link delivered, with the line as received. A link is taken (answered "ok") when anything is bound
	 * here; with nothing bound it is answered "refused no_receiver". Not called when a C++ Receiver is set.
	 */
	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Link")
	FOWLinkReceived OnLink;

	/** False: every link is answered "refused no_receiver" and nothing is called, for while nothing of yours can take one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Link")
	bool bTakesLinks = true;

	/**
	 * C++: receives each address in OnLink's place, and answers whether it took it; false is answered
	 * "refused no_receiver", so the sender can try its next port.
	 */
	FOWLinkReceiver Receiver;

	/**
	 * The link a command line carries as -OWLink=<link> (the forwarder starts a game so when no listener took the link),
	 * read by the address profile. True with the Address and the Line as written; false with Reason "" when there is
	 * none, or with the profile's reason ("unknown_type", ...) when it is no address.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Link")
	static bool ReadLinkArgument(const FString& CommandLine, FOWAddress& Address, FString& Line, FString& Reason);

	/** ReadLinkArgument on this process's own command line. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Link")
	static bool ReadCommandLineLink(FOWAddress& Address, FString& Line, FString& Reason);

	/**
	 * Sends Link to a listener on 127.0.0.1:Port. True when it answered "ok". Answer is the line it said back ("ok",
	 * "refused unknown_type"), "" when nothing answered, or when the link holds a line break, the port is not 1 to 65535
	 * or the timeout is not above 0, and nothing was sent. It blocks the calling thread for up to TimeoutMs: never call
	 * it on the game thread against a listener in the same process, which is stepped there.
	 */
	static bool SendLink(int32 Port, const FString& Link, int32 TimeoutMs, FString& Answer);

	virtual void BeginDestroy() override;

private:
	bool Tick();
	void Step();
	void Accept(double Now);
	// True when the connection is done with and can be closed.
	bool Serve(FOWLinkConnection& Connection, double Now);
	bool Dispatch(const FOWAddress& Address, const FString& Line);
	void CloseConnection(FOWLinkConnection& Connection);
	void CloseNow();

	int32 RequestedPort = 0;
	int32 LineTimeoutMs = 2000;
	int32 ListeningPort = 0;
	ISocketSubsystem* Sockets = nullptr;
	FSocket* ListenSocket = nullptr;
	TArray<TSharedPtr<FOWLinkConnection>> Connections;
	FTSTicker::FDelegateHandle TickHandle;
};
