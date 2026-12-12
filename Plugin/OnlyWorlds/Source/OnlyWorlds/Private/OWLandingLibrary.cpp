#include "OWLandingLibrary.h"

#include "OWConvert.h"
#include "OWGraphDoor.h"
#include "OWLanding.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
	std::optional<int64_t> Given(bool bHas, int64 Value)
	{
		return bHas ? std::optional<int64_t>(Value) : std::nullopt;
	}

	FOWWorldLanding LandingOfCore(const OnlyWorlds::OWWorldLanding& Got)
	{
		FOWWorldLanding Out;
		Out.Mode = OWConvert::Str(Got.mode);
		Out.Size = Got.size;
		for (const OnlyWorlds::OWLandingCluster& C : Got.clusters)
		{
			FOWLandingCluster& Cluster = Out.Clusters.AddDefaulted_GetRef();
			Cluster.Head = OWConvert::Str(C.head);
			for (const OnlyWorlds::OWLandingMember& M : C.members)
			{
				FOWLandingMember& Member = Cluster.Members.AddDefaulted_GetRef();
				Member.Id = OWConvert::Str(M.id);
				Member.Hops = M.hops;
				Member.Degree = M.degree;
			}
		}
		for (const OnlyWorlds::OWLandingNode& N : Got.unclustered)
		{
			FOWGraphDegree& Row = Out.Unclustered.AddDefaulted_GetRef();
			Row.Id = OWConvert::Str(N.id);
			Row.Degree = N.degree;
		}
		for (const OnlyWorlds::OWLandingGap& G : Got.gaps)
		{
			FOWLandingGap& Gap = Out.Gaps.AddDefaulted_GetRef();
			Gap.Kind = OWConvert::Str(G.kind);
			Gap.Id = OWConvert::Str(G.id);
		}
		return Out;
	}
}

bool UOWLanding::LandingOf(const FOWWorldGraph& Graph, const FOWLandingOptions& Options, FOWWorldLanding& Landing, FString& Reason)
{
	Landing = FOWWorldLanding();
	Reason.Reset();
	OnlyWorlds::OWLandingOptions CoreOptions;
	CoreOptions.heads = Given(Options.bHasHeads, Options.Heads);
	CoreOptions.hops = Given(Options.bHasHops, Options.Hops);
	CoreOptions.size = Given(Options.bHasSize, Options.Size);
	const OnlyWorlds::OWWorldLanding Got = OnlyWorlds::OWLanding::LandingOf(OWGraphDoor::CoreOf(Graph), CoreOptions);
	if (!Got.refused.empty())
	{
		Reason = OWConvert::Str(Got.refused);
		return false;
	}
	if (!Got.error.empty())
	{
		Reason = OWConvert::Str(Got.error);
		return false;
	}
	Landing = LandingOfCore(Got);
	return true;
}

bool UOWLanding::MostLinkedOf(const FOWWorldGraph& Graph, bool bHasPerType, int64 PerType, FOWMostLinked& MostLinked, FString& Reason)
{
	MostLinked = FOWMostLinked();
	Reason.Reset();
	OnlyWorlds::OWMostLinkedOptions CoreOptions;
	CoreOptions.per_type = Given(bHasPerType, PerType);
	const OnlyWorlds::OWMostLinked Got = OnlyWorlds::OWLanding::MostLinkedOf(OWGraphDoor::CoreOf(Graph), CoreOptions);
	if (!Got.refused.empty())
	{
		Reason = OWConvert::Str(Got.refused);
		return false;
	}
	if (!Got.error.empty())
	{
		Reason = OWConvert::Str(Got.error);
		return false;
	}
	MostLinked.PerType = Got.per_type;
	for (const std::pair<std::string, std::vector<OnlyWorlds::OWLinked>>& T : Got.by_type)
	{
		FOWMostLinkedType& Row = MostLinked.ByType.AddDefaulted_GetRef();
		Row.Type = OWConvert::Str(T.first);
		for (const OnlyWorlds::OWLinked& L : T.second)
		{
			FOWLinked& Linked = Row.Elements.AddDefaulted_GetRef();
			Linked.Id = OWConvert::Str(L.id);
			Linked.bHasName = L.name.has_value();
			Linked.Name = L.name ? OWConvert::Str(*L.name) : FString();
			Linked.Degree = L.degree;
		}
	}
	return true;
}
