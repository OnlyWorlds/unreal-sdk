#include "OWStrandLibrary.h"

#include "OWConvert.h"
#include "OWJson.h"
#include "OWLensDoor.h"
#include "OWStrand.h"
#include "OWWorld.h"
#include "OWWorldObject.h"

#include <optional>
#include <utility>

namespace
{
	void SlotOf(const std::optional<OnlyWorlds::OWStrandSlot>& Got, bool& bHas, FOWStrandSlot& Out)
	{
		bHas = Got.has_value();
		Out = FOWStrandSlot();
		if (!Got) return;
		Out.Id = OWConvert::Str(Got->id);
		Out.Type = OWConvert::Str(Got->type);
		Out.Name = OWConvert::Str(Got->name);
	}

	void StrandOfCore(const OnlyWorlds::OWWorldStrand& Got, FOWWorldStrand& Strand)
	{
		SlotOf(Got.narrative, Strand.bHasNarrative, Strand.Narrative);
		SlotOf(Got.event, Strand.bHasEvent, Strand.Event);
		SlotOf(Got.location, Strand.bHasLocation, Strand.Location);
		SlotOf(Got.character, Strand.bHasCharacter, Strand.Character);
		SlotOf(Got.now, Strand.bHasNow, Strand.Now);
		Strand.bHasSame = Got.same.has_value();
		Strand.bSame = Got.same.value_or(false);
		Strand.bHasTies = Got.ties.has_value();
		Strand.Ties.Reset();
		if (!Got.ties) return;
		for (const OnlyWorlds::OWStrandTie& Tie : *Got.ties)
		{
			FOWStrandTie& Out = Strand.Ties.AddDefaulted_GetRef();
			Out.From = OWConvert::Str(Tie.from);
			Out.Field = OWConvert::Str(Tie.field);
			Out.To = OWConvert::Str(Tie.to);
		}
	}
}

bool UOWStrand::StrandOf(const UOWWorld* World, const FOWLensReader& Reader, bool bOpen, FOWWorldStrand& Strand, FString& Reason)
{
	Strand = FOWWorldStrand();
	Reason.Reset();
	const OnlyWorlds::OWWorld* Native = OWLensDoor::NativeOf(World);
	if (!Native)
	{
		Reason = TEXT("no world");
		return false;
	}
	// The lens readers' snapshot, and the mark beside it as world.json stores it.
	OnlyWorlds::OWJsonValue Snapshot = OWLensDoor::SnapshotOf(*Native, nullptr, bOpen);
	if (Native->info.IsObject())
	{
		if (const OnlyWorlds::OWJsonValue* Mark = Native->info.Find(OnlyWorlds::OWStrand::Mark))
			Snapshot.Set(OnlyWorlds::OWStrand::Mark, *Mark);
	}
	const OnlyWorlds::OWWorldStrand Got = OnlyWorlds::OWStrand::StrandOf(Snapshot, OWLensDoor::ReaderObjectOf(Reader));
	if (!Got.error.empty())
	{
		Reason = OWConvert::Str(Got.error);
		return false;
	}
	StrandOfCore(Got, Strand);
	return true;
}

bool UOWStrand::ServedStrand(const FString& StrandJson, FOWWorldStrand& Strand)
{
	Strand = FOWWorldStrand();
	const std::string Text = OWConvert::Utf8(StrandJson);
	const OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Text));
	// Text that is not JSON serves no strand, as the key's absence does (the core takes no value there).
	const std::optional<OnlyWorlds::OWWorldStrand> Got = OnlyWorlds::OWStrand::Served(Parsed.ok ? &Parsed.value : nullptr);
	if (!Got) return false;
	StrandOfCore(*Got, Strand);
	return true;
}
