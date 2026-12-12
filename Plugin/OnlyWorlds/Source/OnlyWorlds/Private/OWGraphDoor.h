#pragma once
// A Blueprint graph (FOWWorldGraph) back in the core's shape, for the core's readers that take one: the two degree
// counts (UOWGraph), the three layouts (UOWLayout), the landing and the most linked (UOWLanding). Shared, so a graph
// means one thing to all.

#include "CoreMinimal.h"

#include "OWGraph.h"

struct FOWWorldGraph;

namespace OWGraphDoor
{
	// Each node's id, type, name (a name only when bHasName, else null, which every reader of the core takes as no
	// name) and known_of (the landing and most-linked readers never pick a known-of stub), each edge whole. Family,
	// icon, marks and the cuts are not carried: no reader that takes a graph reads them.
	OnlyWorlds::OWWorldGraph CoreOf(const FOWWorldGraph& Graph);
}
