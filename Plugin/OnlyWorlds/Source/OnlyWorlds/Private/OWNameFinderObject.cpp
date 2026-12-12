#include "OWNameFinderObject.h"

#include "OWConvert.h"
#include "OWJson.h"
#include "OWOpenersLibrary.h"
#include "OWWorld.h"
#include "OWWorldObject.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

using OnlyWorlds::OWJsonValue;
using OWConvert::Str;
using OWConvert::Utf8;

UOWNameFinder* UOWNameFinder::Make(const OWJsonValue& Elements, EOWNameCase NameCase, const TArray<FString>& NameFields)
{
	UOWNameFinder* Finder = NewObject<UOWNameFinder>();
	// The case goes to the core as its number, None as 0, which the core refuses by name.
	const OnlyWorlds::OWNameCase Case = static_cast<OnlyWorlds::OWNameCase>(static_cast<uint8>(NameCase));
	if (NameFields.Num() == 0)
	{
		Finder->Core = std::make_unique<OnlyWorlds::OWNameFinder>(OnlyWorlds::OWNameFinder::Of(Elements, Case));
	}
	else
	{
		std::vector<std::string> Fields;
		for (const FString& F : NameFields) Fields.push_back(Utf8(F));
		// The core's names callback in a graph's form: each field's value, a list's items one by one; the core takes
		// each that is a JSON string as a name and passes over the rest.
		auto NamesOf = [Fields](const OWJsonValue& Element)
		{
			std::vector<OWJsonValue> Names;
			for (const std::string& F : Fields)
			{
				const OWJsonValue* V = Element.IsObject() ? Element.Find(F) : nullptr;
				if (!V) continue;
				if (V->IsArray())
				{
					for (const OWJsonValue& Item : V->Items()) Names.push_back(Item);
				}
				else
				{
					Names.push_back(*V);
				}
			}
			return Names;
		};
		Finder->Core = std::make_unique<OnlyWorlds::OWNameFinder>(OnlyWorlds::OWNameFinder::Of(Elements, Case, NamesOf));
	}
	if (Elements.IsArray())
	{
		for (const OWJsonValue& E : Elements.Items())
		{
			const OWJsonValue* Id = E.IsObject() ? E.Find("id") : nullptr;
			Finder->Ids.Add(Id && Id->IsString() ? Str(Id->Text()) : FString());
		}
	}
	return Finder;
}

bool UOWNameFinder::MakeNameFinder(const UOWWorld* World, const TArray<FString>& Types, EOWNameCase NameCase,
	const TArray<FString>& NameFields, UOWNameFinder*& Finder)
{
	const OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
	OWJsonValue Elements = OWJsonValue::Array();
	if (Native)
	{
		std::vector<std::string> Wanted;
		for (const FString& T : Types) Wanted.push_back(Utf8(T));
		for (const OnlyWorlds::OWElement& E : Native->elements)
		{
			bool bWanted = Wanted.empty();
			for (const std::string& T : Wanted) bWanted = bWanted || E.Type() == T;
			if (bWanted) Elements.Push(UOWOpeners::ServedElement(E));
		}
	}
	Finder = Make(Elements, NameCase, NameFields);
	if (!Native) Finder->Mistake = TEXT("no world");
	return Finder->GetError().IsEmpty();
}

bool UOWNameFinder::MakeNameFinderFromJson(const FString& ElementsJson, EOWNameCase NameCase, const TArray<FString>& NameFields,
	UOWNameFinder*& Finder)
{
	const std::string Text = Utf8(ElementsJson);
	OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Text));
	if (!Parsed.ok)
	{
		Finder = Make(OWJsonValue::Array(), NameCase, NameFields);
		Finder->Mistake = TEXT("elements: ") + Str(Parsed.error);
		return false;
	}
	Finder = Make(Parsed.value, NameCase, NameFields);
	return Finder->GetError().IsEmpty();
}

TArray<FOWNameFound> UOWNameFinder::Find(const FString& Text, bool bMarkdown) const
{
	TArray<FOWNameFound> Out;
	if (!Core || !Mistake.IsEmpty()) return Out;
	// The core counts UTF-8 bytes, the FString UTF-16 units: each offset is the unit count of the bytes before it,
	// counted on from the last one (the names come in order, none overlapping), as UOWAddresses::FindAddresses counts.
	const std::string Whole = Utf8(Text);
	size_t Byte = 0;
	int32 Units = 0;
	auto UnitsAt = [&](size_t To)
	{
		Units += Str(Whole.substr(Byte, To - Byte)).Len();
		Byte = To;
		return Units;
	};
	for (const OnlyWorlds::OWNameFound& F : Core->Find(Whole, bMarkdown))
	{
		FOWNameFound& Row = Out.AddDefaulted_GetRef();
		Row.Start = UnitsAt(F.start);
		Row.End = UnitsAt(F.end);
		Row.Name = Text.Mid(Row.Start, Row.End - Row.Start);
		Row.Element = static_cast<int32>(F.element);
		Row.ElementId = Ids.IsValidIndex(Row.Element) ? Ids[Row.Element] : FString();
	}
	return Out;
}

TArray<FOWNameShared> UOWNameFinder::GetShared() const
{
	TArray<FOWNameShared> Out;
	if (!Core || !Mistake.IsEmpty()) return Out;
	for (const OnlyWorlds::OWNameShared& S : Core->Shared())
	{
		FOWNameShared& Row = Out.AddDefaulted_GetRef();
		Row.Name = Str(S.name);
		for (size_t E : S.elements)
		{
			const int32 I = static_cast<int32>(E);
			Row.ElementIds.Add(Ids.IsValidIndex(I) ? Ids[I] : FString());
		}
	}
	return Out;
}

FString UOWNameFinder::GetError() const
{
	if (!Mistake.IsEmpty()) return Mistake;
	return Core ? Str(Core->Error()) : FString(TEXT("no finder: make one with MakeNameFinder"));
}
