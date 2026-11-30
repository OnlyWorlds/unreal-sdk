#pragma once
// A receiver for the link listener's tests (OWLinkListenerTests.cpp): a UObject whose UFUNCTION a listener's OnLink is
// bound to with AddDynamic, as a graph binds a custom event, each address kept with its line and the thread it came
// on. A test's own class, as OWSyncProbe.h is: nothing else uses it.

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OWAddressLibrary.h"
#include "OWLinkListener.h"

#include "OWLinkProbe.generated.h"

UCLASS(Transient)
class UOWLinkProbe : public UObject
{
	GENERATED_BODY()

public:
	TArray<FOWAddress> Addresses;
	TArray<FString> Lines;
	bool bAllOnGameThread = true;

	void Watch(UOWLinkListener* Listener) { Listener->OnLink.AddDynamic(this, &UOWLinkProbe::Heard); }

	UFUNCTION()
	void Heard(const FOWAddress& InAddress, const FString& InLine)
	{
		Addresses.Add(InAddress);
		Lines.Add(InLine);
		bAllOnGameThread = bAllOnGameThread && IsInGameThread();
	}
};
