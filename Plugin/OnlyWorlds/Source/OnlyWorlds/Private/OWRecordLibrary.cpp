#include "OWRecordLibrary.h"

#include "OWConvert.h"
#include "OWJson.h"
#include "OWLensDoor.h"
#include "OWOpenersLibrary.h"
#include "OWRecord.h"
#include "OWWorld.h"
#include "OWWorldObject.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace
{
	using OnlyWorlds::OWJsonValue;

	void SetOptional(const std::optional<std::string>& Value, bool& bHas, FString& Out)
	{
		bHas = Value.has_value();
		Out = Value ? OWConvert::Str(*Value) : FString();
	}

	TArray<FOWCharacterRecord> RecordsOfCore(const OnlyWorlds::OWCharacterRecords& Got)
	{
		TArray<FOWCharacterRecord> Out;
		for (const OnlyWorlds::OWCharacterRecord& R : Got.records)
		{
			FOWCharacterRecord& Row = Out.AddDefaulted_GetRef();
			Row.EventId = OWConvert::Str(R.event_id);
			Row.EventName = OWConvert::Str(R.event_name);
			Row.Tool = OWConvert::Str(R.tool);
			Row.PlayedAt = OWConvert::Str(R.played_at);
			SetOptional(R.version, Row.bHasVersion, Row.Version);
			SetOptional(R.seed, Row.bHasSeed, Row.Seed);
			SetOptional(R.outcome, Row.bHasOutcome, Row.Outcome);
			SetOptional(R.seat, Row.bHasSeat, Row.Seat);
			for (const OnlyWorlds::OWRecordStory& S : R.stories)
			{
				FOWRecordStory& Story = Row.Stories.AddDefaulted_GetRef();
				Story.Id = OWConvert::Str(S.id);
				Story.Name = OWConvert::Str(S.name);
				Story.As = OWConvert::Str(S.as);
			}
		}
		return Out;
	}
}

bool UOWRecords::RecordsOf(const UOWWorld* World, const FString& CharacterId, TArray<FOWCharacterRecord>& Records, FString& Reason)
{
	Records.Reset();
	Reason.Reset();
	const OnlyWorlds::OWWorld* Native = OWLensDoor::NativeOf(World);
	if (!Native)
	{
		Reason = TEXT("no world");
		return false;
	}
	OWJsonValue Elements = OWJsonValue::Array();
	for (const OnlyWorlds::OWElement& E : Native->elements) Elements.Push(UOWOpeners::ServedElement(E));
	const OnlyWorlds::OWCharacterRecords Got = OnlyWorlds::OWRecord::RecordsOf(OWConvert::Utf8(CharacterId), Elements);
	if (!Got.error.empty())
	{
		Reason = OWConvert::Str(Got.error);
		return false;
	}
	Records = RecordsOfCore(Got);
	return true;
}

bool UOWRecords::RecordsOfJson(const FString& ElementsJson, const FString& CharacterId, TArray<FOWCharacterRecord>& Records,
	FString& Reason)
{
	Records.Reset();
	Reason.Reset();
	const std::string Text = OWConvert::Utf8(ElementsJson);
	const OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Text));
	if (!Parsed.ok)
	{
		Reason = TEXT("elements: ") + OWConvert::Str(Parsed.error);
		return false;
	}
	const OnlyWorlds::OWCharacterRecords Got = OnlyWorlds::OWRecord::RecordsOf(OWConvert::Utf8(CharacterId), Parsed.value);
	if (!Got.error.empty())
	{
		Reason = OWConvert::Str(Got.error);
		return false;
	}
	Records = RecordsOfCore(Got);
	return true;
}

bool UOWRecords::RecordMarkOf(const UOWWorld* World, const FString& ElementId, FOWRecordMark& Mark)
{
	Mark = FOWRecordMark();
	const std::optional<OnlyWorlds::OWRecordMark> Got = OnlyWorlds::OWRecord::MarkOf(OWLensDoor::ServedById(World, ElementId));
	if (!Got) return false;
	Mark.Tool = OWConvert::Str(Got->tool);
	Mark.PlayedAt = OWConvert::Str(Got->played_at);
	SetOptional(Got->version, Mark.bHasVersion, Mark.Version);
	SetOptional(Got->seed, Mark.bHasSeed, Mark.Seed);
	SetOptional(Got->outcome, Mark.bHasOutcome, Mark.Outcome);
	for (const std::pair<std::string, std::string>& S : Got->seats)
	{
		FOWRecordSeat& Seat = Mark.Seats.AddDefaulted_GetRef();
		Seat.Character = OWConvert::Str(S.first);
		Seat.Seat = OWConvert::Str(S.second);
	}
	return true;
}
