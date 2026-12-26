#pragma once
// The strand profile (schema-dist profiles/strand.md): what a world is about, in miniature: a story or something that
// happened, a Character and a Location. The World's mark x_strand names them, and its member `character` tells which of
// two forms it is. With it, null included, a strand of three: each slot is what a person chose, and how the three belong
// together is read off the links as ties. Without it the older strand of five: a story, one of its events and one of
// that Event's locations, the story's protagonist, and where that Character is now.
//
// StrandOf answers the slots as one reader sees the world: the server's elements/strand.py (strand_of) is the reading this
// follows, the npm SDK's strandOf and the Python package's strand_of the same. The world and the reader are
// OWLens::Resolve's, read through the lens reader's own view, so a reader means one thing in both. Held to the
// profile's conformance fixture (profiles/strand.fixture.json).

#include "OWApi.h"
#include "OWJson.h"

#include <optional>
#include <string>
#include <vector>

namespace OnlyWorlds {

// A filled strand slot: the element's id, its type, and its name as the reader is served it ("" when it has none).
struct OWStrandSlot {
    std::string id;
    // The kind the slot holds, in the standard's lowercase word (serial 133): narrative, event, location, character,
    // and location for now. A reader handed the strand alone fetches the id by its type.
    std::string type;
    std::string name;
};

// One way two things of a strand of three belong together: the element `from` names the element `to` in its link `field`.
struct OWStrandTie {
    std::string from;   // the id of the element that holds the link
    std::string field;  // the link field, in the standard's spelling: protagonist, birthplace, founders
    std::string to;     // the id of the element it names
};

// What StrandOf answers: five slots, each absent when empty, whether then and now are one Location, and for a strand of
// three how its elements belong together. An empty slot is what there is to make next, never an error.
struct OW_API OWWorldStrand {
    std::optional<OWStrandSlot> narrative;  // the story: the Narrative the mark names
    std::optional<OWStrandSlot> event;      // the happening: the Event the mark names; in a strand of five, when in the story's events
    std::optional<OWStrandSlot> location;   // the Location the mark names; in a strand of five, when in the Event's locations
    std::optional<OWStrandSlot> character;  // the Character the mark names; in a strand of five, the story's protagonist
    std::optional<OWStrandSlot> now;        // where that Character is now: their location
    // True when now and location are both filled with one id, false when with two, absent otherwise. Ids, never names:
    // two Locations may share a name.
    std::optional<bool> same;
    // How the filled slots of a strand of three belong together, one for each link from one to another, in the profile's
    // order, an empty list when there is none. Absent on a strand of five and on an empty strand: that tells the two
    // forms apart in the answer alone.
    std::optional<std::vector<OWStrandTie>> ties;
    // Empty unless the call was a mistake (a world with no elements list, a rung outside the five): it names the
    // mistake and nothing is read.
    std::string error;

    // The strand in the profile's shape: {narrative, event, location, character, now, same}, each slot {id, type, name}
    // and an empty one null, and ties after them on a strand of three.
    OWJsonValue ToJson() const;
};

namespace OWStrand {

// The World's field that carries the mark; the members of the older form, a strand of five, in the profile's order (only
// the first required); and those of a strand of three, at least one of them set.
extern OW_API const char* const Mark;  // "x_strand"
OW_API const std::vector<std::string>& Members();  // narrative, event, location
OW_API const std::vector<std::string>& MembersOfThree();  // narrative, event, character, location

// The world's strand as `reader` sees it (the profile's strandOf). Pure: nothing is stored or written.
//
// `world` is what OWLens::Resolve takes, with the World's x_strand beside it: `elements` (the bodies as the owner is
// served them), `hidden` (the ids the hidden mark keeps), `open`: true for a world open to anyone, and the mark.
// `reader` is a lens reader (`rung` owner, co-builder, contributor with its `whole`, guest with its `whole` and
// `known_of`, or public; on an owner, `as`). A public reader of a world not open to anyone reads nothing.
//
// A mark with the member `character`, null included, is a strand of three: the story, the Event, the Character and the
// Location are the elements it names, each when it is of its kind and in the reader's view. No link is asked for, so a
// Character a person chose stands there whoever the story's protagonist is. With a story and an Event both named, the
// story is read and the Event's slot is empty. `ties` says how the filled slots belong together; an answer with no slot
// filled has none.
//
// Any other mark is a strand of five, the older form, and hangs off its story: with none in the reader's view every slot
// is empty. The Event is filled when it is in the story's events as the reader is served them, the Location when it is in
// that Event's locations, empty when the Event is, and the Character is the story's protagonist.
//
// In both, now is the Character's location when it is a Location in the reader's view, empty when the Character is. A
// slot holds only its own kind, a list is read for membership and never its order, and no slot is filled from another.
// Each slot's links are read from the body the reader is served, so an element known only as a stub fills its own slot
// and is the `from` of no tie.
//
// A member of the mark is a non-empty string id, null or absent, and null or absent reads as unset. A strand of three
// names at least one; a strand of five names its story. Any other shape is no mark, and the strand is empty: a bare
// string, an empty string, a number or an object for a member. An id that names no element in the reader's view is an
// empty slot: there is no id-format test here (a malformed id is the doctor's to name). A multi-link that is not a list
// lists nothing, and a slot whose element has no name reads "", never null.
OW_API OWWorldStrand StrandOf(const OWJsonValue& world, const OWJsonValue& reader);

// The strand as a server serves it (reading_aids.strand on GET /me and an agent's join reply, read by
// OWCharter::Served): read as served, never recomputed. A slot is {id, type, name} or empty (one that is not an object
// with a string id reads empty, a name that is not a string "", a type that is not a string, as a server from before
// serial 133 serves it, the kind the slot holds), same a bool or empty, and ties the served list, absent when there is
// none (a strand of five, an empty one, a server from before serial 175), an entry without its three strings left out.
// Absent when `slots` is null or not an object (the key absent).
OW_API std::optional<OWWorldStrand> Served(const OWJsonValue* slots);

}  // namespace OWStrand
}  // namespace OnlyWorlds
