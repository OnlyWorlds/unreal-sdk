#include "OWPresentationLibrary.h"

#include "OWConvert.h"
#include "OWPresentation.h"

#include <string>

FString UOWPresentation::GroupOf(const FString& Type)
{
	return OWConvert::Str(OnlyWorlds::OWPresentation::GroupOf(OWConvert::Utf8(Type)));
}

FString UOWPresentation::IconOf(const FString& Type)
{
	return OWConvert::Str(OnlyWorlds::OWPresentation::IconOf(OWConvert::Utf8(Type)));
}

TArray<FString> UOWPresentation::GroupOrder()
{
	TArray<FString> Out;
	for (const std::string& Word : OnlyWorlds::OWPresentation::Order()) Out.Add(OWConvert::Str(Word));
	return Out;
}

TArray<FString> UOWPresentation::Types()
{
	TArray<FString> Out;
	for (const std::string& Type : OnlyWorlds::OWPresentation::Types()) Out.Add(OWConvert::Str(Type));
	return Out;
}
