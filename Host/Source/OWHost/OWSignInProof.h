#pragma once
// The sign-in's live proof, for the SDK's maintainer: a whole Sign in with OnlyWorlds on a real account, which no suite
// can run (it needs a person's browser and their press of Continue). Started with -OWSignIn, it is dry: it begins a
// games' sign-in, prints the client id, the return address and the authorize URL with its state and challenge masked,
// and quits, having opened and sent nothing. With -OWSignIn=live it does the whole flow through UOWClientSignIn on
// onlyworlds.com (or -OWSignInBase=<an API root>): it opens the browser, waits for the return, then prints the token's
// end, the person's username and the scope, lists the account's worlds (a count), and signs out with the token's own
// revoke, so no token is left on the account page. It never prints the token, nor any part of it. Exit 0 when every step
// held, 3 when one did not. Without -OWSignIn the subsystem is never made.
//
//   UnrealEditor.exe Host/OWHost.uproject -game -OWSignIn            (dry)
//   UnrealEditor.exe Host/OWHost.uproject -game -OWSignIn=live       (a person signs in in the browser that opens)

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "OWClientNodes.h"
#include "OWSignInNodes.h"

#include "OWSignInProof.generated.h"

UCLASS()
class UOWSignInProofSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Run(float DeltaTime);

	UFUNCTION()
	void Listening(const FString& Url);
	UFUNCTION()
	void BrowserFailed();
	UFUNCTION()
	void SignedIn(const FOWSignInResult& Result, const FOWSignInError& Error);
	UFUNCTION()
	void NotSignedIn(const FOWSignInResult& Result, const FOWSignInError& Error);
	UFUNCTION()
	void Listed(const TArray<FOWAccountWorld>& Worlds, const FOWApiError& Error);
	UFUNCTION()
	void ListFailed(const TArray<FOWAccountWorld>& Worlds, const FOWApiError& Error);
	UFUNCTION()
	void SignedOut(const FOWApiError& Error);
	UFUNCTION()
	void SignOutFailed(const FOWApiError& Error);

	void SignOut();

	FTSTicker::FDelegateHandle Tick;
	FOWClientConfig Account;
	FString TokenId;
	bool bAllHeld = true;
};
