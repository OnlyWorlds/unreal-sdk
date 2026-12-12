#include "OWEditObject.h"

#include "OWConvert.h"
#include "OWJson.h"
#include "OWModelWrite.h"

#include <string>
#include <utility>

using OnlyWorlds::OWJsonValue;
using OWConvert::Str;
using OWConvert::Utf8;

namespace
{
	// A value as JSON text, each number as it was read, as the client nodes answer one.
	FString JsonText(const OWJsonValue& Value)
	{
		return Str(OnlyWorlds::OWJson::Stringify(Value, /*keep_number_text=*/true));
	}
}

bool UOWEdit::BeginEdit(const FString& ElementJson, UOWEdit*& Edit, FString& Reason)
{
	Edit = NewObject<UOWEdit>();
	Reason.Reset();
	const std::string Bytes = Utf8(ElementJson);
	OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Bytes));
	if (!Parsed.ok)
	{
		// The core never sees text that is not JSON: its session holds null, refused as not an object, and this
		// reason stands in front of the core's.
		Edit->Session = std::make_unique<OnlyWorlds::OWEdit>(OnlyWorlds::OWEdit::Begin(OWJsonValue()));
		Edit->NotJson = Str("begin: ElementJson is not JSON text: " + Parsed.error);
		Reason = Edit->NotJson;
		return false;
	}
	Edit->Session = std::make_unique<OnlyWorlds::OWEdit>(OnlyWorlds::OWEdit::Begin(std::move(Parsed.value)));
	Reason = Str(Edit->Session->Error());
	return Reason.IsEmpty();
}

void UOWEdit::Put(const FString& Key, OWJsonValue Value)
{
	if (!Session || !GetError().IsEmpty()) return;
	Session->Element().Set(Utf8(Key), std::move(Value));
}

void UOWEdit::SetString(const FString& Key, const FString& Value) { Put(Key, OWJsonValue::String(Utf8(Value))); }

void UOWEdit::SetInt(const FString& Key, int64 Value) { Put(Key, OWJsonValue::Number(static_cast<int64_t>(Value))); }

void UOWEdit::SetNumber(const FString& Key, double Value) { Put(Key, OWJsonValue::Number(Value)); }

void UOWEdit::SetBool(const FString& Key, bool Value) { Put(Key, OWJsonValue::Bool(Value)); }

void UOWEdit::SetLink(const FString& Key, const FString& Id)
{
	Put(Key, Id.IsEmpty() ? OWJsonValue::Null() : OWJsonValue::String(Utf8(Id)));
}

void UOWEdit::SetIds(const FString& Key, const TArray<FString>& Ids) { Put(Key, OWModelWrite::Ids(Ids)); }

void UOWEdit::ClearField(const FString& Key) { Put(Key, OWJsonValue::Null()); }

bool UOWEdit::SetJson(const FString& Key, const FString& ValueJson, FString& Reason)
{
	Reason.Reset();
	const std::string Bytes = Utf8(ValueJson);
	OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Bytes));
	if (!Parsed.ok)
	{
		Reason = Str("value: ValueJson is not JSON text: " + Parsed.error);
		return false;
	}
	if (!Session || !GetError().IsEmpty())
	{
		Reason = GetError();
		return false;
	}
	Session->Element().Set(Utf8(Key), std::move(Parsed.value));
	return true;
}

bool UOWEdit::MergeJson(const FString& StructJson, FString& Reason)
{
	Reason.Reset();
	if (!Session || !GetError().IsEmpty())
	{
		Reason = GetError();
		return false;
	}
	const std::string Bytes = Utf8(StructJson);
	OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Bytes));
	if (!Parsed.ok)
	{
		Reason = Str("struct: StructJson is not JSON text: " + Parsed.error);
		return false;
	}
	OWJsonValue Merged;
	if (!OWModelWrite::Merge(Session->Element(), Parsed.value, Merged, Reason)) return false;
	Session->Element() = std::move(Merged);
	return true;
}

FString UOWEdit::GetElementJson() const
{
	return Session ? JsonText(Session->Element()) : FString(TEXT("null"));
}

FString UOWEdit::BuildPatchJson() const
{
	return Session ? JsonText(Session->BuildPatch()) : FString(TEXT("{}"));
}

bool UOWEdit::HasChanges() const
{
	return Session && Session->HasChanges();
}

TArray<FString> UOWEdit::GetChangedFields() const
{
	TArray<FString> Out;
	if (!Session) return Out;
	for (const std::string& Name : Session->ChangedFields()) Out.Add(Str(Name));
	return Out;
}

FString UOWEdit::GetId() const
{
	return Session ? Str(Session->Id()) : FString();
}

FString UOWEdit::GetError() const
{
	if (!NotJson.IsEmpty()) return NotJson;
	return Session ? Str(Session->Error()) : FString(TEXT("no session: make one with BeginEdit"));
}

void UOWEdit::Rebase()
{
	if (Session) Session->Rebase();
}
