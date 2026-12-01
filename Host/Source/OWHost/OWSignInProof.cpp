#include "OWSignInProof.h"

#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "OWConvert.h"
#include "OWSignIn.h"

DEFINE_LOG_CATEGORY_STATIC(LogOWSignInProof, Log, All);

namespace
{
	// "" for -OWSignIn alone, its value for -OWSignIn=<value>; false when absent.
	bool SignInArg(FString& Value)
	{
		const TCHAR* Cmd = FCommandLine::Get();
		if (FParse::Value(Cmd, TEXT("-OWSignIn="), Value)) return true;
		Value.Reset();
		return FParse::Param(Cmd, TEXT("OWSignIn"));
	}

	FString BaseArg()
	{
		FString Base;
		FParse::Value(FCommandLine::Get(), TEXT("-OWSignInBase="), Base, /*bShouldStopOnSeparator*/ false);
		return Base;
	}

	// The authorize URL with its state and challenge masked: the shape, no value of this sign-in.
	FString Masked(const FString& Url)
	{
		FString Out;
		TArray<FString> Parts;
		FString Head, Query;
		if (!Url.Split(TEXT("?"), &Head, &Query)) return Url;
		Query.ParseIntoArray(Parts, TEXT("&"));
		for (FString& P : Parts)
		{
			if (P.StartsWith(TEXT("state=")) || P.StartsWith(TEXT("code_challenge="))) P = P.Left(P.Find(TEXT("=")) + 1) + TEXT("<masked>");
		}
		return Head + TEXT("?") + FString::Join(Parts, TEXT("&"));
	}

	void Quit(bool bHeld)
	{
		FPlatformMisc::RequestExitWithStatus(!bHeld, bHeld ? 0 : 3, TEXT("OWSignInProof"));
	}
}

bool UOWSignInProofSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	FString Value;
	return SignInArg(Value);
}

void UOWSignInProofSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Tick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOWSignInProofSubsystem::Run));
}

void UOWSignInProofSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(Tick);
	Super::Deinitialize();
}

bool UOWSignInProofSubsystem::Run(float)
{
	FString Mode;
	SignInArg(Mode);
	const FString Base = BaseArg();
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: client id %s, return http://127.0.0.1:<port>%s, API %s"),
		UTF8_TO_TCHAR(OnlyWorlds::OWSignIn::GamesClientId), UTF8_TO_TCHAR(OnlyWorlds::OWSignIn::GamesReturnPath),
		Base.IsEmpty() ? UTF8_TO_TCHAR(OnlyWorlds::OWClient::DefaultBaseUrl) : *Base);
	if (!Mode.Equals(TEXT("live"), ESearchCase::CaseSensitive))
	{
		const OnlyWorlds::OWSignInStart Dry = OnlyWorlds::OWSignIn::BeginForGame(54321, OWConvert::Utf8(Base));
		if (!Dry.Ok())
		{
			UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: begin refused: %s"), *OWConvert::Str(Dry.error->message));
			Quit(false);
			return false;
		}
		UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: dry, for port 54321: %s"), *Masked(OWConvert::Str(Dry.value.url)));
		UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: dry: nothing opened, nothing sent. -OWSignIn=live signs in."));
		Quit(true);
		return false;
	}

	UOWClientSignIn* Node = UOWClientSignIn::SignInWithOnlyWorlds(300, 0, Base);
	Node->OnListening.AddDynamic(this, &UOWSignInProofSubsystem::Listening);
	Node->OnBrowserFailed.AddDynamic(this, &UOWSignInProofSubsystem::BrowserFailed);
	Node->OnSuccess.AddDynamic(this, &UOWSignInProofSubsystem::SignedIn);
	Node->OnFailure.AddDynamic(this, &UOWSignInProofSubsystem::NotSignedIn);
	Account.BaseUrl = Base.IsEmpty() ? Account.BaseUrl : Base;
	Node->Activate();
	return false;
}

void UOWSignInProofSubsystem::Listening(const FString& Url)
{
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: opening the browser; if none opens, open: %s"), *Url);
}

void UOWSignInProofSubsystem::BrowserFailed()
{
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: no browser opened: open the address above by hand"));
}

void UOWSignInProofSubsystem::SignedIn(const FOWSignInResult& Result, const FOWSignInError& Error)
{
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: signed in as %s; scope %s; expires_at %s (%lld)"),
		*Result.Username, *Result.Scope, *Result.ExpiresAt, Result.ExpiresAtUnix);
	bAllHeld = bAllHeld && Result.Scope == TEXT("world:read") && Result.ExpiresAtUnix > 0 && !Result.TokenId.IsEmpty();
	Account.ApiKey = Result.Token;
	TokenId = Result.TokenId;
	UOWClientListAccountWorlds* List = UOWClientListAccountWorlds::ListAccountWorlds(Account);
	List->OnSuccess.AddDynamic(this, &UOWSignInProofSubsystem::Listed);
	List->OnFailure.AddDynamic(this, &UOWSignInProofSubsystem::ListFailed);
	List->Activate();
}

void UOWSignInProofSubsystem::NotSignedIn(const FOWSignInResult& Result, const FOWSignInError& Error)
{
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: not signed in (%s): %s"),
		*StaticEnum<EOWSignInReason>()->GetNameStringByValue(static_cast<int64>(Error.Reason)), *Error.Message);
	Quit(false);
}

void UOWSignInProofSubsystem::Listed(const TArray<FOWAccountWorld>& Worlds, const FOWApiError& Error)
{
	int32 WithKeys = 0;
	for (const FOWAccountWorld& W : Worlds) WithKeys += W.bKeysServed ? 1 : 0;
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: the account's worlds: %d, %d with keys served"), Worlds.Num(), WithKeys);
	SignOut();
}

void UOWSignInProofSubsystem::ListFailed(const TArray<FOWAccountWorld>& Worlds, const FOWApiError& Error)
{
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: the worlds' list refused: %d %s"), Error.Status, *Error.Code);
	bAllHeld = false;
	SignOut();
}

void UOWSignInProofSubsystem::SignOut()
{
	UOWClientRevokeAccountToken* Revoke = UOWClientRevokeAccountToken::RevokeAccountToken(Account, TokenId);
	Revoke->OnSuccess.AddDynamic(this, &UOWSignInProofSubsystem::SignedOut);
	Revoke->OnFailure.AddDynamic(this, &UOWSignInProofSubsystem::SignOutFailed);
	Revoke->Activate();
}

void UOWSignInProofSubsystem::SignedOut(const FOWApiError& Error)
{
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: signed out: the token is revoked"));
	Account.ApiKey.Reset();
	Quit(bAllHeld);
}

void UOWSignInProofSubsystem::SignOutFailed(const FOWApiError& Error)
{
	UE_LOG(LogOWSignInProof, Display, TEXT("OWSignInProof: the sign-out was refused: %d %s; end the token on the account page"),
		Error.Status, *Error.Code);
	Account.ApiKey.Reset();
	Quit(false);
}
