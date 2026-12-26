#include "OWStrand.h"

#include "OWLens.h"
#include "OWLensView.h"

#include <string_view>
#include <utility>

// keel's strand_of (elements/strand.py) over a world snapshot, read through the lens reader's own view
// (OWLensView::See): who sees what, and the body each reader is served. The Godot SDK's ow_strand.gd is the closest
// port in shape.

namespace OnlyWorlds {

namespace OWStrand {
const char* const Mark = "x_strand";

const std::vector<std::string>& Members() {
    static const std::vector<std::string> members = {"narrative", "event", "location"};
    return members;
}

const std::vector<std::string>& MembersOfThree() {
    static const std::vector<std::string> members = {"narrative", "event", "character", "location"};
    return members;
}
}  // namespace OWStrand

namespace {

const OWJsonValue* Get(const OWJsonValue& body, std::string_view key) {
    return body.IsObject() ? body.Find(key) : nullptr;
}

// A strand of three's rows: every link field the standard has between its kinds, in the profile's order; many: a list.
struct TieRow {
    const char* from;
    const char* field;
    const char* to;
    bool many;
};
const TieRow TieRows[] = {
    {"narrative", "protagonist", "character", false},
    {"narrative", "antagonist", "character", false},
    {"narrative", "narrator", "character", false},
    {"narrative", "characters", "character", true},
    {"event", "characters", "character", true},
    {"character", "location", "location", false},
    {"character", "birthplace", "location", false},
    {"location", "founders", "character", true},
    {"narrative", "locations", "location", true},
    {"event", "locations", "location", true},
};

OWJsonValue SlotJson(const std::optional<OWStrandSlot>& slot) {
    if (!slot) return OWJsonValue::Null();
    OWJsonValue out = OWJsonValue::Object();
    out.Set("id", OWJsonValue::String(slot->id));
    out.Set("type", OWJsonValue::String(slot->type));
    out.Set("name", OWJsonValue::String(slot->name));
    return out;
}

}  // namespace

OWJsonValue OWWorldStrand::ToJson() const {
    OWJsonValue out = OWJsonValue::Object();
    out.Set("narrative", SlotJson(narrative));
    out.Set("event", SlotJson(event));
    out.Set("location", SlotJson(location));
    out.Set("character", SlotJson(character));
    out.Set("now", SlotJson(now));
    out.Set("same", same ? OWJsonValue::Bool(*same) : OWJsonValue::Null());
    if (ties) {
        OWJsonValue list = OWJsonValue::Array();
        for (const OWStrandTie& tie : *ties) {
            OWJsonValue entry = OWJsonValue::Object();
            entry.Set("from", OWJsonValue::String(tie.from));
            entry.Set("field", OWJsonValue::String(tie.field));
            entry.Set("to", OWJsonValue::String(tie.to));
            list.Push(std::move(entry));
        }
        out.Set("ties", std::move(list));
    }
    return out;
}

namespace OWStrand {

OWWorldStrand StrandOf(const OWJsonValue& world, const OWJsonValue& reader) {
    OWWorldStrand out;
    OWLensView::Sight s;
    if (std::string bad = OWLensView::See(world, reader, nullptr, OWLensOptions(), "strand_of", s); !bad.empty()) {
        out.error = bad;
        return out;
    }
    const OWJsonValue* mark = world.Find(Mark);
    if (!mark || !mark->IsObject()) return out;
    // Each member a non-empty string, or null or absent (unset); anything else there (an empty string, a number, an
    // object) is no mark. The member `character`, null included, makes it a strand of three; without it the story is
    // required.
    const OWJsonValue* chosen = mark->Find("character");
    const bool three = chosen != nullptr;
    const OWJsonValue* named[4] = {mark->Find("narrative"), mark->Find("event"), mark->Find("location"), chosen};
    for (const OWJsonValue*& member : named) {
        if (member && member->IsNull()) member = nullptr;
        if (member && (!member->IsString() || member->Text().empty())) return out;
    }
    if (!three && !named[0]) return out;
    const OWJsonValue* open = world.Find("open");
    if (s.seen_rung == "public" && !(open && open->IsBool() && open->AsBool())) return out;

    // A slot holds only its own kind: the element of that id is of that type, in the reader's view.
    auto seen = [&](const OWJsonValue* id, const char* kind) -> std::optional<size_t> {
        if (!id || !id->IsString()) return std::nullopt;
        std::optional<size_t> i = s.Find(kind, id->Text());
        return i && s.view[*i] ? i : std::nullopt;
    };
    // The slot's type is its kind word, never the stored spelling (serial 133): seen matched the type folded.
    auto slot = [&](size_t i, const char* kind) {
        const OWJsonValue* name = Get(s.served(i), "name");
        return OWStrandSlot{s.ids[i], kind, name && name->IsString() ? name->Text() : std::string()};
    };
    // Membership in the list the holder is served, never its position.
    auto listed = [&](size_t holder, const char* field, const std::string& id) {
        const OWJsonValue* list = Get(s.served(holder), field);
        if (!list || !list->IsArray()) return false;
        for (const OWJsonValue& entry : list->Items())
            if (entry.IsString() && entry.Text() == id) return true;
        return false;
    };

    auto now_of = [&](size_t character) {
        if (std::optional<size_t> where = seen(Get(s.served(character), "location"), "location"))
            out.now = slot(*where, "location");
        if (out.now && out.location) out.same = out.now->id == out.location->id;
    };

    if (three) {
        // One opener: with both named the story is read and the Event is not, whether the story is in view or not.
        const std::pair<const char*, std::optional<size_t>> found[] = {
            {"narrative", seen(named[0], "narrative")},
            {"event", named[0] ? std::nullopt : seen(named[1], "event")},
            {"character", seen(named[3], "character")},
            {"location", seen(named[2], "location")},
        };
        auto at = [&](std::string_view kind) -> std::optional<size_t> {
            for (const auto& [k, i] : found)
                if (kind == k) return i;
            return std::nullopt;
        };
        if (auto i = at("narrative")) out.narrative = slot(*i, "narrative");
        if (auto i = at("event")) out.event = slot(*i, "event");
        if (auto i = at("character")) out.character = slot(*i, "character");
        if (auto i = at("location")) out.location = slot(*i, "location");
        // One answer for every reader who sees nothing of it: no ties either.
        if (!out.narrative && !out.event && !out.character && !out.location) return out;
        if (auto i = at("character")) now_of(*i);
        out.ties.emplace();
        for (const TieRow& row : TieRows) {
            std::optional<size_t> from = at(row.from), to = at(row.to);
            if (!from || !to) continue;
            const OWJsonValue* link = row.many ? nullptr : Get(s.served(*from), row.field);
            if (row.many ? listed(*from, row.field, s.ids[*to]) : link && link->IsString() && link->Text() == s.ids[*to])
                out.ties->push_back({s.ids[*from], row.field, s.ids[*to]});
        }
        return out;
    }

    std::optional<size_t> story = seen(named[0], "narrative");
    if (!story) return out;  // a strand hangs off its story
    out.narrative = slot(*story, "narrative");
    if (std::optional<size_t> happening = seen(named[1], "event");
        happening && listed(*story, "events", named[1]->Text())) {
        out.event = slot(*happening, "event");
        if (std::optional<size_t> then = seen(named[2], "location");
            then && listed(*happening, "locations", named[2]->Text()))
            out.location = slot(*then, "location");
    }
    if (std::optional<size_t> hero = seen(Get(s.served(*story), "protagonist"), "character")) {
        out.character = slot(*hero, "character");
        now_of(*hero);
    }
    return out;
}

std::optional<OWWorldStrand> Served(const OWJsonValue* slots) {
    if (!slots || !slots->IsObject()) return std::nullopt;
    // A slot served with no string type (a server from before serial 133) reads the kind the slot holds.
    auto slot = [&](const char* key, const char* kind) -> std::optional<OWStrandSlot> {
        const OWJsonValue* body = Get(*slots, key);
        const OWJsonValue* id = body ? Get(*body, "id") : nullptr;
        if (!id || !id->IsString()) return std::nullopt;
        const OWJsonValue* type = Get(*body, "type");
        const OWJsonValue* name = Get(*body, "name");
        return OWStrandSlot{id->Text(), type && type->IsString() ? type->Text() : std::string(kind),
            name && name->IsString() ? name->Text() : std::string()};
    };
    OWWorldStrand out;
    out.narrative = slot("narrative", "narrative");
    out.event = slot("event", "event");
    out.location = slot("location", "location");
    out.character = slot("character", "character");
    out.now = slot("now", "location");
    if (const OWJsonValue* same = Get(*slots, "same"); same && same->IsBool()) out.same = same->AsBool();
    if (const OWJsonValue* ties = Get(*slots, "ties"); ties && ties->IsArray()) {
        out.ties.emplace();
        for (const OWJsonValue& tie : ties->Items()) {
            const OWJsonValue *from = Get(tie, "from"), *field = Get(tie, "field"), *to = Get(tie, "to");
            if (from && from->IsString() && field && field->IsString() && to && to->IsString())
                out.ties->push_back({from->Text(), field->Text(), to->Text()});
        }
    }
    return out;
}

}  // namespace OWStrand
}  // namespace OnlyWorlds
