#include "OWTextLibrary.h"

#include "OWConvert.h"
#include "OWText.h"

#include <string>

FString UOWText::TrimAndFold(const FString& Text)
{
	return OWConvert::Str(OnlyWorlds::OWText::TrimAndFold(OWConvert::Utf8(Text)));
}

int32 UOWText::CompareByCodePoint(const FString& A, const FString& B)
{
	const int C = OnlyWorlds::OWText::CompareByCodePoint(OWConvert::Utf8(A), OWConvert::Utf8(B));
	return C < 0 ? -1 : (C > 0 ? 1 : 0);
}
