#include "OWSignInNodes.h"

#include "GenericPlatform/GenericPlatformProcess.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "UObject/WeakObjectPtrTemplates.h"

#include "OWClient.h"
#include "OWClientShared.h"
#include "OWConvert.h"
#include "OWJson.h"
#include "OWSignInListener.h"

#include <cstring>
#include <optional>
#include <string>
#include <utility>

using OWClientShared::CoreErrorOf;
using OWClientShared::ErrorOf;
using OWConvert::Str;
using OWConvert::Utf8;

namespace OWSignInNodesImpl
{
	namespace R = OnlyWorlds::OWSignInReason;

	EOWSignInReason ReasonOf(const std::string& Word)
	{
		struct FPair { const char* Word; EOWSignInReason Reason; };
		static const FPair Pairs[] = {
			{R::Cancelled, EOWSignInReason::Cancelled},       {R::TimedOut, EOWSignInReason::TimedOut},
			{R::Stopped, EOWSignInReason::Stopped},           {R::NoListener, EOWSignInReason::NoListener},
			{R::NoBrowser, EOWSignInReason::NoBrowser},       {R::NotReadOnly, EOWSignInReason::NotReadOnly},
			{R::InvalidGrant, EOWSignInReason::InvalidGrant}, {R::RateLimited, EOWSignInReason::RateLimited},
			{R::Offline, EOWSignInReason::Offline},           {R::StateMismatch, EOWSignInReason::StateMismatch},
		};
		for (const FPair& P : Pairs)
		{
			if (Word == P.Word) return P.Reason;
		}
		return EOWSignInReason::Failed;
	}

	FOWSignInError ErrorOfSignIn(const OnlyWorlds::OWSignInError& E)
	{
		FOWSignInError Out;
		Out.Reason = ReasonOf(E.reason);
		Out.Message = Str(E.message);
		Out.Status = E.status;
		Out.Code = Str(E.code);
		Out.RetryAfter = E.retry_after ? *E.retry_after : -1;
		return Out;
	}

	// One world of the account as its Blueprint row: the list's and the create's.
	void RowOf(const OnlyWorlds::OWAccountWorld& W, FOWAccountWorld& Row)
	{
		Row.Id = Str(W.id);
		Row.Name = Str(W.name);
		Row.Role = Str(W.role);
		Row.bPublicRead = W.public_read;
		Row.MemberRole = W.member_role ? Str(*W.member_role) : FString();
		Row.bKeysServed = W.keys.has_value();
		Row.Keys.Reset();
		if (!W.keys) return;
		for (const OnlyWorlds::OWAccountWorldKey& K : *W.keys)
		{
			FOWAccountWorldKey& Key = Row.Keys.AddDefaulted_GetRef();
			Key.Name = Str(K.name);
			Key.Last4 = Str(K.last4);
			Key.Scope = Str(K.scope);
			Key.bRevoked = K.revoked;
			Key.bEnded = K.ended;
		}
	}

	// A provenance line's JSON text as the core's option: "" not sent; text that is not JSON leaves Why saying so, the
	// pin named, for the node to refuse. Anything that parses goes to the core, which refuses all but an object or null.
	std::optional<OnlyWorlds::OWJsonValue> LineOf(const FString& Text, const char* Pin, std::string& Why)
	{
		if (Text.IsEmpty() || !Why.empty()) return std::nullopt;
		const std::string Bytes = Utf8(Text);
		OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Bytes));
		if (Parsed.ok) return std::move(Parsed.value);
		Why = std::string("create account world: Options.") + Pin + " is not JSON text: " + Parsed.error + ". Nothing was sent.";
		return std::nullopt;
	}

	FOWSignInResult ResultOf(const OnlyWorlds::OWSignInResult& V)
	{
		FOWSignInResult Out;
		Out.Token = Str(V.token);
		Out.TokenId = V.token_id ? Str(*V.token_id) : FString();
		Out.ExpiresAt = V.expires_at ? Str(*V.expires_at) : FString();
		Out.ExpiresAtUnix = V.expires_at_unix ? *V.expires_at_unix : 0;
		Out.AccountId = Str(V.account.id);
		Out.Username = Str(V.account.username);
		Out.Scope = V.scope ? Str(*V.scope) : FString();
		return Out;
	}

	std::string RootOf(const FString& BaseUrl)
	{
		return BaseUrl.IsEmpty() ? std::string(OnlyWorlds::OWClient::DefaultBaseUrl) : Utf8(BaseUrl);
	}

	// The platform's launcher: LaunchURL reports a failure only through its Error, and leaves it untouched on success.
	bool LaunchInBrowser(const FString& Url)
	{
		FString Error;
		FPlatformProcess::LaunchURL(*Url, nullptr, &Error);
		return Error.IsEmpty();
	}

	// A token nobody will take (the sign-in ended while its exchange was in flight): its own revoke, sent and never
	// read, so no unheld token waits 30 days on the person's account page.
	void Abandon(const OnlyWorlds::OWSignInResult& V, const std::shared_ptr<OnlyWorlds::OWTransport>& Transport,
		const std::string& Root)
	{
		if (!V.token_id || V.token.empty()) return;
		OnlyWorlds::OWClientConfig Config;
		Config.api_key = V.token;
		Config.base_url = Root;
		Config.transport = Transport;
		OnlyWorlds::OWClient Client(Config);
		Client.RevokeAccountToken(*V.token_id, [](OnlyWorlds::OWReply<OnlyWorlds::OWJsonValue>) {});
	}
}

namespace OWSN = OWSignInNodesImpl;

// -- UOWClientSignIn ---------------------------------------------------------------------------------------------------

UOWClientSignIn* UOWClientSignIn::SignInWithOnlyWorlds(int32 TimeoutSeconds, int32 Port, const FString& BaseUrl)
{
	UOWClientSignIn* Node = NewObject<UOWClientSignIn>();
	Node->Settings.BaseUrl = BaseUrl;
	Node->TimeoutSecondsAsked = TimeoutSeconds;
	Node->PortAsked = Port;
	return Node;
}

void UOWClientSignIn::Activate()
{
	Sending = BeginKeyless();
	if (!Sending) return;
	Stage = EStage::Waiting;
	namespace S = OnlyWorlds::OWSignIn;
	if (TimeoutSecondsAsked < S::MinTimeoutSeconds || TimeoutSecondsAsked > S::MaxTimeoutSeconds)
	{
		return FinishWith(OnlyWorlds::OWSignInReason::Failed, FString::Printf(
			TEXT("TimeoutSeconds is 1 to 1800; got %d. Nothing was opened or sent."), TimeoutSecondsAsked));
	}
	if (PortAsked < 0 || PortAsked > 65535)
	{
		return FinishWith(OnlyWorlds::OWSignInReason::Failed, FString::Printf(
			TEXT("Port is 0 (one the system picks) to 65535; got %d. Nothing was opened or sent."), PortAsked));
	}

	Listener = MakeShared<FOWSignInListener>();
	Listener->HeadSeconds = HeadTimeoutSeconds;
	FString Why;
	if (!Listener->Listen(PortAsked, Why))
	{
		return FinishWith(OnlyWorlds::OWSignInReason::NoListener, Why);
	}
	const OnlyWorlds::OWSignInStart Started =
		S::BeginForGame(Listener->GetPort(), Settings.BaseUrl.IsEmpty() ? std::string() : Utf8(Settings.BaseUrl), RandomSource);
	if (!Started.Ok())
	{
		OnlyWorlds::OWSignInReply Reply;
		Reply.error = Started.error;
		return Finish(Reply);
	}
	Pending = Started.value;
	Listener->Expect(Pending.state);
	TWeakObjectPtr<UOWClientSignIn> Self(this);
	Listener->OnClaim = [Self](const OnlyWorlds::OWReturnVerdict& Verdict)
	{
		if (UOWClientSignIn* Node = Self.Get()) Node->Claim(Verdict);
	};
	Deadline = FPlatformTime::Seconds() + TimeoutSecondsAsked;
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(TEXT("OnlyWorlds sign-in"), 0.0f,
		[Self](float Delta)
		{
			UOWClientSignIn* Node = Self.Get();
			return Node ? Node->Tick(Delta) : false;
		});

	// The address first, so the game can show it; then the browser.
	const FString Url = Str(Pending.url);
	OnListening.Broadcast(Url);
	if (Stage != EStage::Waiting) return;  // a handler stopped it
	const bool bOpened = Launcher ? Launcher(Url) : OWSN::LaunchInBrowser(Url);
	if (bOpened || Stage != EStage::Waiting) return;
	if (OnListening.IsBound())
	{
		OnBrowserFailed.Broadcast();
		return;
	}
	FinishWith(OnlyWorlds::OWSignInReason::NoBrowser,
		TEXT("No browser could be opened, and the game shows no address to open by hand."));
}

bool UOWClientSignIn::Tick(float)
{
	if (Stage == EStage::Waiting && FPlatformTime::Seconds() >= Deadline)
	{
		FinishWith(OnlyWorlds::OWSignInReason::TimedOut,
			FString::Printf(TEXT("The sign-in was not finished within %d seconds."), TimeoutSecondsAsked));
	}
	const bool bMore = Stage == EStage::Waiting || Stage == EStage::Claimed;
	if (!bMore) TickHandle.Reset();
	return bMore;
}

void UOWClientSignIn::Claim(const OnlyWorlds::OWReturnVerdict& Verdict)
{
	if (Stage != EStage::Waiting) return;
	// The claim ends the wait's timer: from here the exchange is bounded by the transport's own timeout, and only Stop
	// ends the sign-in before it answers.
	Stage = EStage::Claimed;
	OnlyWorlds::OWJoinConfig Where;
	Where.transport = Sending;
	Where.base_url = OWSN::RootOf(Settings.BaseUrl);
	TWeakObjectPtr<UOWClientSignIn> Self(this);
	std::shared_ptr<bool> Ended = Over;
	std::shared_ptr<OnlyWorlds::OWTransport> Sender = Sending;
	const std::string Root = Where.base_url;
	OnlyWorlds::OWSignIn::Complete(Pending, Verdict.url, Where,
		[Self, Ended, Sender, Root](OnlyWorlds::OWSignInReply Reply)
		{
			UOWClientSignIn* Node = Self.Get();
			if (*Ended || !Node)
			{
				if (Reply.Ok()) OWSN::Abandon(Reply.value, Sender, Root);
				return;
			}
			Node->Finish(Reply);
		});
}

void UOWClientSignIn::Stop()
{
	if (Stage != EStage::Waiting && Stage != EStage::Claimed) return;
	FinishWith(OnlyWorlds::OWSignInReason::Stopped, TEXT("The sign-in was stopped."));
}

int32 UOWClientSignIn::GetPort() const
{
	return Stage == EStage::Waiting && Listener ? Listener->GetPort() : 0;
}

void UOWClientSignIn::FinishWith(const char* Reason, const FString& Message)
{
	OnlyWorlds::OWSignInReply Reply;
	OnlyWorlds::OWSignInError E;
	E.reason = Reason;
	E.message = Utf8(Message);
	Reply.error = E;
	Finish(Reply);
}

void UOWClientSignIn::Finish(const OnlyWorlds::OWSignInReply& Reply)
{
	if (Stage == EStage::Finished) return;
	Stage = EStage::Finished;
	*Over = true;
	Shut();
	if (!Answering()) return;
	if (Reply.Ok()) OnSuccess.Broadcast(OWSN::ResultOf(Reply.value), FOWSignInError());
	else OnFailure.Broadcast(FOWSignInResult(), OWSN::ErrorOfSignIn(*Reply.error));
	Release();
}

void UOWClientSignIn::Shut()
{
	if (Listener)
	{
		Listener->Close();
		Listener.Reset();
	}
	// The pending record's verifier is no longer needed.
	Pending = OnlyWorlds::OWSignInBegun();
}

void UOWClientSignIn::BeginDestroy()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	// Collected before it answered: a late exchange's token is revoked, never handed to nobody.
	*Over = true;
	if (Listener)
	{
		Listener->Close();
		Listener.Reset();
	}
	Super::BeginDestroy();
}

// -- UOWClientListAccountWorlds ----------------------------------------------------------------------------------------

UOWClientListAccountWorlds* UOWClientListAccountWorlds::ListAccountWorlds(const FOWClientConfig& Config)
{
	UOWClientListAccountWorlds* Node = NewObject<UOWClientListAccountWorlds>();
	Node->Settings = Config;
	return Node;
}

void UOWClientListAccountWorlds::Activate()
{
	OnlyWorlds::OWClient* C = Begin();
	if (!C) return;
	TWeakObjectPtr<UOWClientListAccountWorlds> Self(this);
	C->ListAccountWorlds([Self](OnlyWorlds::OWReply<std::vector<OnlyWorlds::OWAccountWorld>> Reply)
	{
		UOWClientListAccountWorlds* Node = Self.Get();
		if (!Node || !Node->Answering()) return;
		if (!Reply.Ok())
		{
			Node->OnFailure.Broadcast(TArray<FOWAccountWorld>(), ErrorOf(*Reply.error));
			Node->Release();
			return;
		}
		TArray<FOWAccountWorld> Worlds;
		for (const OnlyWorlds::OWAccountWorld& W : Reply.value) OWSignInNodesImpl::RowOf(W, Worlds.AddDefaulted_GetRef());
		Node->OnSuccess.Broadcast(Worlds, FOWApiError());
		Node->Release();
	});
}

// -- UOWClientCreateAccountWorld ---------------------------------------------------------------------------------------

UOWClientCreateAccountWorld* UOWClientCreateAccountWorld::CreateAccountWorld(const FOWClientConfig& Config, const FString& Name,
	const FOWCreateAccountWorldOptions& Options)
{
	UOWClientCreateAccountWorld* Node = NewObject<UOWClientCreateAccountWorld>();
	Node->Settings = Config;
	Node->WorldName = Name;
	Node->WorldOptions = Options;
	return Node;
}

void UOWClientCreateAccountWorld::Activate()
{
	OnlyWorlds::OWClient* C = Begin();
	if (!C) return;
	TWeakObjectPtr<UOWClientCreateAccountWorld> Self(this);
	auto Done = [Self](OnlyWorlds::OWReply<OnlyWorlds::OWAccountWorldCreated> Reply)
	{
		UOWClientCreateAccountWorld* Node = Self.Get();
		if (!Node || !Node->Answering()) return;
		if (!Reply.Ok())
		{
			Node->OnFailure.Broadcast(FOWAccountWorldCreated(), ErrorOf(*Reply.error));
			Node->Release();
			return;
		}
		FOWAccountWorldCreated World;
		OWSignInNodesImpl::RowOf(Reply.value, World);
		World.Key = Str(Reply.value.key);
		Node->OnSuccess.Broadcast(World, FOWApiError());
		Node->Release();
	};
	// "" is "not sent" for each option. The two provenance lines are read here, unless the core refuses the client
	// first (a config it would not build): its refusal then comes first, as it would in C++.
	OnlyWorlds::OWCreateAccountWorldOptions O;
	if (!WorldOptions.Pin.IsEmpty()) O.pin = Utf8(WorldOptions.Pin);
	if (!WorldOptions.KeyName.IsEmpty()) O.key_name = Utf8(WorldOptions.KeyName);
	std::string Why;
	if (C->Error().empty())
	{
		O.source = OWSignInNodesImpl::LineOf(WorldOptions.SourceJson, "SourceJson", Why);
		O.producer = OWSignInNodesImpl::LineOf(WorldOptions.ProducerJson, "ProducerJson", Why);
	}
	if (!Why.empty())
	{
		OnlyWorlds::OWReply<OnlyWorlds::OWAccountWorldCreated> Refusal;
		Refusal.error = OnlyWorlds::OWApiError::Of(OnlyWorlds::OWApiError::Kind::Refused, Why);
		return Done(std::move(Refusal));
	}
	C->CreateAccountWorld(Utf8(WorldName), O, Done);
}

// -- UOWClientRevokeAccountToken ---------------------------------------------------------------------------------------

UOWClientRevokeAccountToken* UOWClientRevokeAccountToken::RevokeAccountToken(const FOWClientConfig& Config, const FString& TokenId)
{
	UOWClientRevokeAccountToken* Node = NewObject<UOWClientRevokeAccountToken>();
	Node->Settings = Config;
	Node->TokenIdText = TokenId;
	return Node;
}

void UOWClientRevokeAccountToken::Activate()
{
	OnlyWorlds::OWClient* C = Begin();
	if (!C) return;
	TWeakObjectPtr<UOWClientRevokeAccountToken> Self(this);
	C->RevokeAccountToken(Utf8(TokenIdText), [Self](OnlyWorlds::OWReply<OnlyWorlds::OWJsonValue> Reply)
	{
		UOWClientRevokeAccountToken* Node = Self.Get();
		if (!Node || !Node->Answering()) return;
		if (Reply.Ok()) Node->OnSuccess.Broadcast(FOWApiError());
		else Node->OnFailure.Broadcast(ErrorOf(*Reply.error));
		Node->Release();
	});
}

// -- UOWSignInLibrary --------------------------------------------------------------------------------------------------

bool UOWSignInLibrary::NeedsSignIn(const FOWApiError& Error)
{
	return CoreErrorOf(Error).NeedsSignIn();
}

bool UOWSignInLibrary::IsSignInExpired(const FOWSignInResult& Result, int64 NowUnix)
{
	// The struct writes a token with no end as ExpiresAtUnix 0.
	OnlyWorlds::OWSignInResult Core;
	if (Result.ExpiresAtUnix != 0) Core.expires_at_unix = static_cast<int64_t>(Result.ExpiresAtUnix);
	return Core.IsExpired(static_cast<int64_t>(NowUnix));
}
