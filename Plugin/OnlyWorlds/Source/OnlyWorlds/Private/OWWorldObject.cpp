#include "OWWorldObject.h"

#include "OWConvert.h"
#include "OWFiles.h"
#include "OWJson.h"
#include "OWShareReportOf.h"

using OWConvert::Str;
using OWConvert::Utf8;

void UOWWorld::SetNative(std::unique_ptr<OnlyWorlds::OWWorld> InWorld)
{
	World = std::move(InWorld);
}

FString UOWWorld::GetId() const
{
	return World ? Str(World->Id()) : FString();
}

FString UOWWorld::GetWorldName() const
{
	if (!World) return FString();
	const OnlyWorlds::OWJsonValue* Name = World->info.Find("name");
	return Name && Name->IsString() ? Str(Name->Text()) : FString();
}

FString UOWWorld::GetRoot() const
{
	return World ? Str(World->root) : FString();
}

int32 UOWWorld::GetElementCount() const
{
	return World ? static_cast<int32>(World->elements.size()) : 0;
}

TArray<FString> UOWWorld::GetElementIds(const FString& Type) const
{
	TArray<FString> Out;
	if (!World) return Out;
	const std::string T = Utf8(Type);
	if (T.empty())
	{
		for (const OnlyWorlds::OWElement& E : World->elements) Out.Add(Str(E.Id()));
		return Out;
	}
	for (const OnlyWorlds::OWElement* E : World->OfType(T)) Out.Add(Str(E->Id()));
	return Out;
}

bool UOWWorld::HasElement(const FString& Id) const
{
	return World && World->Get(Utf8(Id)) != nullptr;
}

FString UOWWorld::GetElementType(const FString& Id) const
{
	const OnlyWorlds::OWElement* E = World ? World->Get(Utf8(Id)) : nullptr;
	return E ? Str(E->Type()) : FString();
}

FString UOWWorld::GetElementName(const FString& Id) const
{
	const OnlyWorlds::OWElement* E = World ? World->Get(Utf8(Id)) : nullptr;
	return E ? Str(E->Name()) : FString();
}

FString UOWWorld::GetElementJson(const FString& Id) const
{
	const OnlyWorlds::OWElement* E = World ? World->Get(Utf8(Id)) : nullptr;
	return E ? Str(OnlyWorlds::OWJson::Stringify(E->body, /*keep_number_text=*/true)) : FString();
}

bool UOWWorld::RemoveElement(const FString& Id)
{
	return World && World->Remove(Utf8(Id));
}

namespace
{
	bool ParseText(const FString& Text, const TCHAR* Prefix, OnlyWorlds::OWJsonValue& Out, FString& Reason)
	{
		const std::string Utf8Text = Utf8(Text);
		OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Utf8Text));
		if (!Parsed.ok)
		{
			Reason = FString(Prefix) + Str(Parsed.error);
			return false;
		}
		Out = std::move(Parsed.value);
		return true;
	}
}

bool UOWWorld::AddElement(const FString& Type, const FString& ElementJson, FString& Reason)
{
	Reason.Reset();
	if (!World)
	{
		Reason = TEXT("no world");
		return false;
	}
	if (Type.IsEmpty())
	{
		Reason = TEXT("no type");
		return false;
	}
	OnlyWorlds::OWJsonValue Body;
	if (!ParseText(ElementJson, TEXT("element: "), Body, Reason)) return false;
	if (!Body.IsObject())
	{
		Reason = TEXT("the element is not an object");
		return false;
	}
	const OnlyWorlds::OWJsonValue* Id = Body.Find("id");
	if (!Id || !Id->IsString() || Id->Text().empty())
	{
		Reason = TEXT("the element has no id: give it one (NewId mints one)");
		return false;
	}
	World->Add(Utf8(Type), std::move(Body));
	return true;
}

bool UOWWorld::SetWorldInfo(const FString& Key, const FString& ValueJson, FString& Reason)
{
	Reason.Reset();
	if (!World)
	{
		Reason = TEXT("no world");
		return false;
	}
	if (Key.IsEmpty())
	{
		Reason = TEXT("no key");
		return false;
	}
	OnlyWorlds::OWJsonValue Value;
	if (!ParseText(ValueJson, TEXT("value: "), Value, Reason)) return false;
	World->SetInfo(Utf8(Key), std::move(Value));
	return true;
}

bool UOWWorld::SetStringField(const FString& Id, const FString& Key, const FString& Value)
{
	OnlyWorlds::OWElement* E = World ? World->Get(Utf8(Id)) : nullptr;
	if (!E) return false;
	E->Set(Utf8(Key), OnlyWorlds::OWJsonValue::String(Utf8(Value)));
	return true;
}

bool UOWWorld::SetIntField(const FString& Id, const FString& Key, int64 Value)
{
	OnlyWorlds::OWElement* E = World ? World->Get(Utf8(Id)) : nullptr;
	if (!E) return false;
	E->Set(Utf8(Key), OnlyWorlds::OWJsonValue::Number(static_cast<int64_t>(Value)));
	return true;
}

TArray<FString> UOWWorld::GetErrors() const
{
	TArray<FString> Out;
	if (World)
	{
		for (const std::string& Line : World->errors) Out.Add(Str(Line));
	}
	return Out;
}

bool UOWWorld::WriteFolder(const FString& Path, bool bOnlyEdited, FString& Error)
{
	if (!World)
	{
		Error = TEXT("no world");
		return false;
	}
	std::string Why;
	const bool bOk = World->WriteFolder(OWConvert::Path(Path), bOnlyEdited, &Why);
	Error = Str(Why);
	return bOk;
}

namespace
{
	// The world packed and written to ArchivePath; not ok, its message why, when either fails.
	OnlyWorlds::OWPacked PackAndWrite(OnlyWorlds::OWWorld* World, const FString& ArchivePath, bool bIncludeAuthorFields, bool bAsShare)
	{
		OnlyWorlds::OWPacked Packed;
		if (!World)
		{
			Packed.message = "no world";
			return Packed;
		}
		Packed = World->Pack(Utf8(FPaths::GetBaseFilename(ArchivePath)), false, false, bIncludeAuthorFields, !bAsShare);
		if (Packed.ok && !OnlyWorlds::OWFiles::Write(OWConvert::Path(ArchivePath), Packed.bytes))
		{
			Packed.ok = false;
			Packed.message = "could not write " + Utf8(ArchivePath);
		}
		return Packed;
	}
}

bool UOWWorld::PackToFile(const FString& ArchivePath, FString& Error, bool bIncludeAuthorFields, bool bAsShare)
{
	const OnlyWorlds::OWPacked Packed = PackAndWrite(World.get(), ArchivePath, bIncludeAuthorFields, bAsShare);
	Error = Packed.ok ? FString() : Str(Packed.message);
	if (Packed.ok && bAsShare) LogShare(Packed, ArchivePath);
	return Packed.ok;
}

bool UOWWorld::ShareToFile(const FString& ArchivePath, FOWShareReport& Report, FString& Error)
{
	const OnlyWorlds::OWPacked Packed = PackAndWrite(World.get(), ArchivePath, false, true);
	Error = Packed.ok ? FString() : Str(Packed.message);
	Report = Packed.ok ? ShareReportOf(Packed) : FOWShareReport();
	return Packed.ok;
}
