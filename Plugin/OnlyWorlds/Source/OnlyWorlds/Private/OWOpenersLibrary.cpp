#include "OWOpenersLibrary.h"

#include "OWAddressDoor.h"
#include "OWConvert.h"
#include "OWLog.h"
#include "OWOpeners.h"
#include "OWWorld.h"
#include "OWWorldObject.h"

using OWConvert::Str;
using OWConvert::Utf8;

namespace
{
	OnlyWorlds::OWOpenerSurface AsSurface(const FOWOpenerSurface& Surface)
	{
		OnlyWorlds::OWOpenerSurface Out;
		if (!Surface.Tool.IsEmpty()) Out.tool = Utf8(Surface.Tool);
		Out.audience = Surface.Audience == EOWAudience::Member ? OnlyWorlds::OWOpeners::Member : OnlyWorlds::OWOpeners::Public;
		if (Surface.SignIn != EOWSignIn::Unknown) Out.signed_in = Surface.SignIn == EOWSignIn::SignedIn;
		Out.browser = Surface.bBrowser;
		Out.phone = Surface.bPhone;
		Out.online = Surface.bOnline;
		return Out;
	}

	// The tools rows a call left out (the core's on_skip), said once per call as a warning on LogOnlyWorlds. The nodes
	// read the baked list, which leaves out no row (the core's own test); a list that did would still say so here.
	struct FSkipLog
	{
		std::vector<OnlyWorlds::OWOpenerSkip> Heard;

		OnlyWorlds::OWOpenerSkipHandler Handler()
		{
			return [this](const OnlyWorlds::OWOpenerSkip& Skip) { Heard.push_back(Skip); };
		}

		void Say() const
		{
			if (Heard.empty()) return;
			FString Line;
			for (const OnlyWorlds::OWOpenerSkip& Skip : Heard)
			{
				if (!Line.IsEmpty()) Line += TEXT("; ");
				Line += Skip.id ? Str(*Skip.id) : FString::Printf(TEXT("#%d"), static_cast<int32>(Skip.index));
				Line += TEXT(" (") + Str(Skip.reason) + TEXT(")");
			}
			UE_LOG(LogOnlyWorlds, Warning, TEXT("OpenersFor: left out tools rows: %s"), *Line);
		}
	};

	bool Answer(const OnlyWorlds::OWOpenersResult& Result, TArray<FOWOpener>& Rows, FString& Reason)
	{
		if (!Result.ok)
		{
			Reason = Str(Result.reason.empty() ? Result.message : Result.reason);
			return false;
		}
		for (const OnlyWorlds::OWOpener& R : Result.rows)
		{
			FOWOpener& Row = Rows.AddDefaulted_GetRef();
			Row.Id = Str(R.id);
			Row.Name = Str(R.name);
			Row.Href = Str(R.href);
			Row.State = R.state ? Str(*R.state) : FString();
		}
		return true;
	}
}

bool UOWOpeners::OpenersFor(const UOWWorld* World, const FString& ElementId, const FOWOpenerSurface& Surface,
	TArray<FOWOpener>& Rows, FString& Reason)
{
	Rows.Reset();
	Reason.Reset();
	OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
	if (!Native)
	{
		Reason = TEXT("no world");
		return false;
	}
	OnlyWorlds::OWAddressParts Address;
	Address.form = OnlyWorlds::OWAddress::Human;
	Address.world = Native->Id();
	const char* Kind = OnlyWorlds::OWOpeners::World;
	OnlyWorlds::OWJsonValue Served;
	OnlyWorlds::OWOpenersOptions Options;
	if (!ElementId.IsEmpty())
	{
		const OnlyWorlds::OWElement* E = Native->Get(Utf8(ElementId));
		if (!E)
		{
			Reason = FString::Printf(TEXT("no element %s in this world"), *ElementId);
			return false;
		}
		Address.type = E->Type();
		Address.id = E->Id();
		Kind = OnlyWorlds::OWOpeners::Element;
		// The element as the API serves it, so a tool whose door skips a mark it carries is not in the menu: its body,
		// with the type a folder keeps in the folder's name (the map space mark reads it).
		if (E->body.IsObject())
		{
			Served = UOWOpeners::ServedElement(*E);
			Options.element = &Served;
		}
	}
	FSkipLog Skips;
	Options.on_skip = Skips.Handler();
	const OnlyWorlds::OWOpenersResult Result = OnlyWorlds::OWOpeners::OpenersFor(OnlyWorlds::OWTools::All(), Kind, Address, AsSurface(Surface), Options);
	Skips.Say();
	return Answer(Result, Rows, Reason);
}

OnlyWorlds::OWJsonValue UOWOpeners::ServedElement(const OnlyWorlds::OWElement& Element)
{
	OnlyWorlds::OWJsonValue Served = Element.body;
	if (Served.IsObject() && !Served.Find("type")) Served.Set("type", OnlyWorlds::OWJsonValue::String(Element.Type()));
	return Served;
}

bool UOWOpeners::OpenersForAddress(const FOWAddress& Address, const FOWOpenerSurface& Surface, TArray<FOWOpener>& Rows,
	FString& Reason)
{
	Rows.Reset();
	Reason.Reset();
	if (Address.bHasMoment && !OWAddressDoor::MomentFits(Address.Moment))
	{
		// The typed parts hold 32 bits: the whole address goes to the writer, which names the first refusal, a part
		// before the moment's or bad_moment, as the core's OpenersFor checks the whole first.
		OnlyWorlds::OWJsonValue Whole = OWAddressDoor::AsJson(Address);
		if (Address.Form.IsEmpty()) Whole.Set("form", OnlyWorlds::OWJsonValue::String(std::string(OnlyWorlds::OWAddress::Human)));
		const OnlyWorlds::OWAddressWritten Written = OnlyWorlds::OWAddress::WriteJson(Whole);
		Reason = Str(Written.ok || Written.reason.empty() ? std::string("bad_moment") : Written.reason);
		return false;
	}
	const char* Kind = OWAddressDoor::Given(Address.Id, Address.bHasId) ? OnlyWorlds::OWOpeners::Element : OnlyWorlds::OWOpeners::World;
	FSkipLog Skips;
	OnlyWorlds::OWOpenersOptions Options;
	Options.on_skip = Skips.Handler();
	const OnlyWorlds::OWOpenersResult Result = OnlyWorlds::OWOpeners::OpenersFor(OnlyWorlds::OWTools::All(), Kind,
		OWAddressDoor::AsParts(Address), AsSurface(Surface), Options);
	Skips.Say();
	return Answer(Result, Rows, Reason);
}

TArray<FString> UOWOpeners::MarksOf(const UOWWorld* World, const FString& ElementId)
{
	TArray<FString> Out;
	OnlyWorlds::OWWorld* Native = World ? World->Native() : nullptr;
	const OnlyWorlds::OWElement* E = Native && !ElementId.IsEmpty() ? Native->Get(OWConvert::Utf8(ElementId)) : nullptr;
	if (!E) return Out;
	for (const std::string& Mark : OnlyWorlds::OWOpeners::MarksOf(ServedElement(*E))) Out.Add(OWConvert::Str(Mark));
	return Out;
}
