#pragma once
// A listener for the sign-in nodes' tests (OWSignInTests.cpp): a UObject whose UFUNCTIONs a node's pins are bound to with
// AddDynamic, as a graph binds its custom events, each event counted in the order it came. A test's own class: nothing
// else uses it.

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OWSignInNodes.h"

#include "OWSignInProbe.generated.h"

UCLASS(Transient)
class UOWSignInProbe : public UObject
{
	GENERATED_BODY()

public:
	int32 Successes = 0;
	int32 Failures = 0;
	int32 BrowserFailures = 0;
	TArray<FString> Events;  // "listening", "browser_failed", "success", "failure", and a test's own ("launch")
	FString Url;
	FOWSignInResult Result;
	FOWSignInError Error;
	TArray<FOWAccountWorld> Worlds;
	FOWApiError ApiError;

	int32 Answers() const { return Successes + Failures; }

	/** The terminal pins, and OnListening and OnBrowserFailed when bListening. */
	void Watch(UOWClientSignIn* Node, bool bListening = true)
	{
		if (bListening)
		{
			Node->OnListening.AddDynamic(this, &UOWSignInProbe::Listening);
			Node->OnBrowserFailed.AddDynamic(this, &UOWSignInProbe::BrowserFailed);
		}
		Node->OnSuccess.AddDynamic(this, &UOWSignInProbe::Succeeded);
		Node->OnFailure.AddDynamic(this, &UOWSignInProbe::Failed);
	}
	void Watch(UOWClientListAccountWorlds* Node)
	{
		Node->OnSuccess.AddDynamic(this, &UOWSignInProbe::WorldsSucceeded);
		Node->OnFailure.AddDynamic(this, &UOWSignInProbe::WorldsFailed);
	}
	void Watch(UOWClientRevokeAccountToken* Node)
	{
		Node->OnSuccess.AddDynamic(this, &UOWSignInProbe::RevokeSucceeded);
		Node->OnFailure.AddDynamic(this, &UOWSignInProbe::RevokeFailed);
	}

	UFUNCTION()
	void Listening(const FString& InUrl) { Url = InUrl; Events.Add(TEXT("listening")); }
	UFUNCTION()
	void BrowserFailed() { ++BrowserFailures; Events.Add(TEXT("browser_failed")); }
	UFUNCTION()
	void Succeeded(const FOWSignInResult& InResult, const FOWSignInError& InError) { ++Successes; Result = InResult; Error = InError; Events.Add(TEXT("success")); }
	UFUNCTION()
	void Failed(const FOWSignInResult& InResult, const FOWSignInError& InError) { ++Failures; Result = InResult; Error = InError; Events.Add(TEXT("failure")); }

	UFUNCTION()
	void WorldsSucceeded(const TArray<FOWAccountWorld>& InWorlds, const FOWApiError& InError) { ++Successes; Worlds = InWorlds; ApiError = InError; }
	UFUNCTION()
	void WorldsFailed(const TArray<FOWAccountWorld>& InWorlds, const FOWApiError& InError) { ++Failures; Worlds = InWorlds; ApiError = InError; }
	UFUNCTION()
	void RevokeSucceeded(const FOWApiError& InError) { ++Successes; ApiError = InError; }
	UFUNCTION()
	void RevokeFailed(const FOWApiError& InError) { ++Failures; ApiError = InError; }
};
