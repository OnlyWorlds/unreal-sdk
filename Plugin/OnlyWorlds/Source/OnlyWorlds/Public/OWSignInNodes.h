#pragma once
// Sign in with OnlyWorlds from a game, on Blueprints and in C++, over the core's sign-in (OWSignIn.h): one async node,
// SignInWithOnlyWorlds, does the whole flow. It listens on 127.0.0.1 (a port the system picks), opens the person's
// browser at onlyworlds.com, where they press Continue on a page that says it cannot tell which game is asking, takes
// the return on its listener, and trades the code for a token that reads the person's worlds and nothing else, for 30
// days. Beside it: the account's worlds (ListAccountWorlds), the token's own revoke for sign-out (RevokeAccountToken),
// and two pure calls for later (NeedsSignIn, IsSignInExpired). A new world on the account (CreateAccountWorld) is here
// too, though it wants a token the player made on their account page: the sign-in's own token is refused there.
//
// Open the sign-in only on the person's own press of a button in your game: never on a timer, at the game's start, or
// when a read answers 401. The page's one defence against a program that is no game is that the person knows they just
// started a sign-in.
//
// The token is in OnSuccess's Result and nowhere else: the nodes log nothing of it, and no error carries it. Keep
// Result's Token, TokenId and ExpiresAt together between runs (the operating system's secret store is the right home),
// and on sign-out call RevokeAccountToken with them, or tokens named "A game" pile up on the person's account page.

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWClientNodes.h"
#include "OWSignIn.h"

#include <functional>
#include <memory>

#include "OWSignInNodes.generated.h"

class FOWSignInListener;

/** Why a sign-in ended without a token. None on OnSuccess. The core's OWSignInReason words. */
UENUM(BlueprintType)
enum class EOWSignInReason : uint8
{
	None,
	/** The person pressed Cancel on onlyworlds.com: nothing was shared. */
	Cancelled,
	/** The sign-in waited its whole timeout for the return. */
	TimedOut,
	/** The game stopped it (Stop). */
	Stopped,
	/** The game cannot listen for the return here: no sockets, or the port asked for is taken. */
	NoListener,
	/** No browser could be opened, and nothing was bound to OnListening to show the address. */
	NoBrowser,
	/** OnlyWorlds answered with a token that is not read-only: the game did not take it. */
	NotReadOnly,
	/** The code was used, expired, or another tool's: start again. */
	InvalidGrant,
	/** Too many sign-ins from this network: RetryAfter seconds when known. */
	RateLimited,
	/** OnlyWorlds was not reached. */
	Offline,
	/** The return was not this sign-in's. */
	StateMismatch,
	/** Anything else; Message says what. */
	Failed,
};

/** A sign-in's token and who signed in. Kept by you, never by the SDK. The core's OWSignInResult. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWSignInResult
{
	GENERATED_BODY()

	/** The ow_a_ account token: a client's ApiKey, with World set to read that world. Shown once: keep it. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Token;

	/** Its id, for RevokeAccountToken on sign-out. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString TokenId;

	/** When it stops working, ISO 8601 as served; "" for none. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString ExpiresAt;

	/** ExpiresAt as whole seconds since 1970, UTC; 0 for none. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	int64 ExpiresAtUnix = 0;

	/** The account's id. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString AccountId;

	/** The person's username, to greet them by. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Username;

	/** world:read: the token reads worlds and writes nothing (a sign-in that is not read-only fails NotReadOnly). */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Scope;
};

/** Why a sign-in has no token. It never carries a token, a code or a verifier. The core's OWSignInError. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWSignInError
{
	GENERATED_BODY()

	/** Switch on it: one branch per case your game words differently. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	EOWSignInReason Reason = EOWSignInReason::None;

	/** What to tell the person. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Message;

	/** OnlyWorlds' HTTP status; 0 when none came. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	int32 Status = 0;

	/** OnlyWorlds' code, or "". */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Code;

	/** On RateLimited: seconds to wait; -1 when unknown. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	int32 RetryAfter = -1;
};

/** One key of a world, never the key itself. The core's OWAccountWorldKey. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWAccountWorldKey
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Name;

	/** Its last four characters. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Last4;

	/** READ or WRITE. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Scope;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	bool bRevoked = false;

	/** A key that is not kept and whose sign-in token has reached its end (it answers 401 key_revoked); bRevoked keeps its own meaning. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	bool bEnded = false;
};

/** One world of the signed-in account. The core's OWAccountWorld. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWAccountWorld
{
	GENERATED_BODY()

	/** The world's id: a client's World, to read it. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Name;

	/** owner, or collaborator on a world shared with the account. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Role;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	bool bPublicRead = false;

	/** On a shared world: co_builder, contributor or guest; "" otherwise. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString MemberRole;

	/** False when OnlyWorlds sent no keys (a game's sign-in is never sent them): Keys empty then says nothing. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	bool bKeysServed = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	TArray<FOWAccountWorldKey> Keys;
};

/**
 * A new world's options (CreateAccountWorld), each sent only when given, in the server's spelling. The core's
 * OWCreateAccountWorldOptions: a graph has no absent string, so "" is "not sent".
 */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWCreateAccountWorldOptions
{
	GENERATED_BODY()

	/** The account PIN, 4 digits. An account with no PIN yet must send one (1000 to 9999): it becomes the account PIN and the write wall on every world of the account; left out, a 422 whose Param is pin, and nothing made. An account with a PIN may send it to have it checked first (a wrong one is a 401 whose Param is pin, counted toward the PIN's lockout). "" sends none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Sign In")
	FString Pin;

	/** The world's write key's name, as the key list on onlyworlds.com shows it: 1 to 80 characters once the server trims it. "" sends none: the key has no name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Sign In")
	FString KeyName;

	/** The folder format's provenance line source ({server, world, at}) as JSON text: an object, or null; ReadWorld serves it back under origin. "" sends none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Sign In")
	FString SourceJson;

	/** The provenance line producer ({tool, version, input}) as JSON text: an object, or null. "" sends none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Sign In")
	FString ProducerJson;
};

/** CreateAccountWorld's answer: the new world's row as ListAccountWorlds lists it (Role owner, its one write key by name and last four in Keys), and the full ow_w_ write key in Key. The core's OWAccountWorldCreated. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWAccountWorldCreated : public FOWAccountWorld
{
	GENERATED_BODY()

	/** The world's write key, shown in this answer only: keep it (never in an asset). Write to the world with a config whose ApiKey is this key and whose ApiPin is the account PIN. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Sign In")
	FString Key;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOWSignInListening, const FString&, Url);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOWSignInBrowserFailed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOWSignInAnswer, const FOWSignInResult&, Result, const FOWSignInError&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOWAccountWorldsAnswer, const TArray<FOWAccountWorld>&, Worlds, const FOWApiError&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOWAccountWorldCreatedAnswer, const FOWAccountWorldCreated&, World, const FOWApiError&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOWRevokeAnswer, const FOWApiError&, Error);

/** C++: opens Url in the person's browser and answers false when it could not (the default asks the platform). */
using FOWSignInLauncher = TFunction<bool(const FString& Url)>;

/**
 * Sign in with OnlyWorlds: the whole flow, from the person's press of your Sign in button to a token. OnListening fires
 * first with the address, so you can show it ("If no browser opened, open this address"); then the browser opens. If it
 * cannot, and OnListening is bound, OnBrowserFailed fires and the sign-in keeps waiting for the address to be opened by
 * hand; with nothing bound to OnListening it fails NoBrowser. Exactly one of OnSuccess and OnFailure fires, once.
 */
UCLASS()
class ONLYWORLDS_API UOWClientSignIn : public UOWClientNode
{
	GENERATED_BODY()

public:
	/** The address the browser is sent to, before it is opened. Not an end: the wait goes on. */
	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWSignInListening OnListening;

	/** No browser could be opened: make the address prominent. Not an end: the wait goes on. */
	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWSignInBrowserFailed OnBrowserFailed;

	/** Signed in: Result holds the token. */
	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWSignInAnswer OnSuccess;

	/** Not signed in: Error.Reason says why. */
	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWSignInAnswer OnFailure;

	/**
	 * Sign in with OnlyWorlds through the games' entry: a token that reads the person's worlds, for 30 days. Call it
	 * only from the person's own press of a button. TimeoutSeconds: how long to wait for the return, 1 to 1800 (300).
	 * Port: 0 for one the system picks. BaseUrl: OnlyWorlds' API root, "" for onlyworlds.com's.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Sign In",
		meta = (BlueprintInternalUseOnly = "true", AdvancedDisplay = "Port,BaseUrl"))
	static UOWClientSignIn* SignInWithOnlyWorlds(int32 TimeoutSeconds = 300, int32 Port = 0, const FString& BaseUrl = TEXT(""));

	/** Ends the sign-in at once with Stopped (a Cancel button). Nothing after an answer. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Sign In")
	void Stop();

	/** The port the sign-in listens on while it waits; 0 otherwise. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Sign In")
	int32 GetPort() const;

	virtual void Activate() override;
	virtual void BeginDestroy() override;

	/** C++ only, before Activate: opens the browser in the platform's place (a test's capture). */
	FOWSignInLauncher Launcher;
	/** C++ only, for tests: the random source in the system's place. */
	OnlyWorlds::OWRandomSource RandomSource;
	/** C++ only, for tests: how long a connection may take to send its request head, in seconds (10). */
	double HeadTimeoutSeconds = OnlyWorlds::OWSignIn::HeadTimeoutMs / 1000.0;

private:
	enum class EStage : uint8 { Idle, Waiting, Claimed, Finished };

	bool Tick(float);
	void Claim(const OnlyWorlds::OWReturnVerdict& Verdict);
	void Finish(const OnlyWorlds::OWSignInReply& Reply);
	void FinishWith(const char* Reason, const FString& Message);
	void Shut();

	int32 TimeoutSecondsAsked = 300;
	int32 PortAsked = 0;
	EStage Stage = EStage::Idle;
	double Deadline = 0.0;
	TSharedPtr<FOWSignInListener> Listener;
	FTSTicker::FDelegateHandle TickHandle;
	std::shared_ptr<OnlyWorlds::OWTransport> Sending;
	OnlyWorlds::OWSignInBegun Pending;
	// Shared with the exchange's callback, which may outlive this node: set once the node has answered.
	std::shared_ptr<bool> Over = std::make_shared<bool>(false);
};

/** The account's worlds, on a signed-in token: GET /account/worlds. */
UCLASS()
class ONLYWORLDS_API UOWClientListAccountWorlds : public UOWClientNode
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWAccountWorldsAnswer OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWAccountWorldsAnswer OnFailure;

	/**
	 * Every world the account owns, then those it is a member of. Config.ApiKey is the sign-in's Token; World is not
	 * needed. Refused, nothing sent: any key but an account token. The core's OWClient::ListAccountWorlds.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Sign In", meta = (BlueprintInternalUseOnly = "true"))
	static UOWClientListAccountWorlds* ListAccountWorlds(const FOWClientConfig& Config);

	virtual void Activate() override;
};

/** A new world on the account: POST /account/worlds, with its one write key. */
UCLASS()
class ONLYWORLDS_API UOWClientCreateAccountWorld : public UOWClientNode
{
	GENERATED_BODY()

public:
	/** The new world's row and its write key (World.Key, shown this once), or an empty World and why (Error). */
	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWAccountWorldCreatedAnswer OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWAccountWorldCreatedAnswer OnFailure;

	/**
	 * Make a new world on the account, a "new campaign" on a player's own account. Name: 1 to 255 characters, not blank
	 * (sent as given; a bad one is the server's 422 naming it). Config.ApiKey is an account token that reaches the whole
	 * account, one the player made on their account page on onlyworlds.com: a token from SignInWithOnlyWorlds reads
	 * worlds only, and the server answers it 403 permission_error, nothing made. Sent as its Bearer alone, never with a
	 * PIN header, World, X-OW-Agent, X-OW-Client or an Idempotency-Key: if the answer is lost, the world is on
	 * ListAccountWorlds without its key. Refused, nothing sent: any other key, a SourceJson or ProducerJson that is
	 * neither a JSON object nor null (text that is not JSON is the node's own word). The core's
	 * OWClient::CreateAccountWorld.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Sign In", meta = (BlueprintInternalUseOnly = "true", AutoCreateRefTerm = "Options"))
	static UOWClientCreateAccountWorld* CreateAccountWorld(const FOWClientConfig& Config, const FString& Name,
		const FOWCreateAccountWorldOptions& Options);

	virtual void Activate() override;

private:
	FString WorldName;
	FOWCreateAccountWorldOptions WorldOptions;
};

/** Sign out: the token's own revoke, DELETE /account/tokens/{TokenId}. */
UCLASS()
class ONLYWORLDS_API UOWClientRevokeAccountToken : public UOWClientNode
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWRevokeAnswer OnSuccess;

	UPROPERTY(BlueprintAssignable, Category = "OnlyWorlds|Sign In")
	FOWRevokeAnswer OnFailure;

	/**
	 * Ends the token: Config.ApiKey is the token itself, TokenId the sign-in's. Forget the token either way. Refused,
	 * nothing sent: any key but an account token, an empty TokenId. The core's OWClient::RevokeAccountToken.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Sign In", meta = (BlueprintInternalUseOnly = "true"))
	static UOWClientRevokeAccountToken* RevokeAccountToken(const FOWClientConfig& Config, const FString& TokenId);

	virtual void Activate() override;

private:
	FString TokenIdText;
};

/** The sign-in's pure calls. */
UCLASS()
class ONLYWORLDS_API UOWSignInLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * A read answered that the signed-in token is over (401 key_revoked or invalid_credentials): it ended, was revoked,
	 * or its account is gone. Show a quiet "Sign in again" button; never open the browser on this alone.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Sign In")
	static bool NeedsSignIn(const FOWApiError& Error);

	/** The token has an end and NowUnix (seconds since 1970, UTC) is at or past it: offer the sign-in, do not send. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Sign In")
	static bool IsSignInExpired(const FOWSignInResult& Result, int64 NowUnix);
};
