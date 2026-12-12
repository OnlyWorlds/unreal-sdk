#include "OWEdit.h"

#include "OWLens.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace OnlyWorlds {

// The session's state, shared with a commit in flight, so a session may go before its patch is answered.
struct OWEdit::State {
    std::string error;
    std::string id;
    OWJsonValue element;
    OWJsonValue baseline;  // the element as it was at Begin, the last landed Commit or Rebase
};

namespace {

// The key the server serves with a copy that left links out for this reader, sent back with any write made from it.
const char* const SealKey = "left_out_seal";
const char* const NothingSent = " Nothing was sent.";

// One value, compared deep: the same kind, a number by its value however it is spelled (OWJson::CanonicalNumber: 180 and
// 180.0 alike, an integer past 2^53 by its digits), text by its bytes, an object key by key in any order, a list item by
// item. A null made from a NaN or an infinity (OWJsonValue::NonFinite) is not the null it stands for, so setting one
// reaches the patch, whose own check names it.
bool Same(const OWJsonValue& a, const OWJsonValue& b) {
    if (a.kind() != b.kind()) return false;
    switch (a.kind()) {
        case OWJsonValue::Kind::Null: {
            const char* x = a.NonFinite();
            const char* y = b.NonFinite();
            return x == y || (x && y && std::strcmp(x, y) == 0);
        }
        case OWJsonValue::Kind::Bool: return a.AsBool() == b.AsBool();
        case OWJsonValue::Kind::Number: return OWJson::CanonicalNumber(a.Text()) == OWJson::CanonicalNumber(b.Text());
        case OWJsonValue::Kind::String: return a.Text() == b.Text();
        case OWJsonValue::Kind::Array:
            if (a.Size() != b.Size()) return false;
            for (size_t i = 0; i < a.Size(); ++i)
                if (!Same(a.Items()[i], b.Items()[i])) return false;
            return true;
        case OWJsonValue::Kind::Object:
            if (a.Size() != b.Size()) return false;
            for (size_t i = 0; i < a.Size(); ++i) {
                const OWJsonValue* other = b.Find(a.Keys()[i]);
                if (!other || !Same(a.Items()[i], *other)) return false;
            }
            return true;
    }
    return false;
}

// A text field's unset: null (a plain one) or "".
bool UnsetText(const OWJsonValue& v) {
    return (v.IsNull() && !v.NonFinite()) || (v.IsString() && v.Text().empty());
}

// The element's scalar strings, as OWClient::Sanitize reads them: the base's (name, description, supertype, subtype,
// image_url) and its type's own (OWLens::FieldsOf, kind Text), the type read from the element's own "type".
std::vector<std::string> TextFields(const OWJsonValue& element) {
    std::vector<std::string> out = {"name", "description", "supertype", "subtype", "image_url"};
    const OWJsonValue* type = element.Find("type");
    if (type && type->IsString())
        for (const OWLens::OWLensField& f : OWLens::FieldsOf(type->Text()))
            if (f.kind == OWLens::OWFieldKind::Text) out.push_back(f.name);
    return out;
}

std::string IdOf(const OWJsonValue& body) {
    const OWJsonValue* id = body.Find("id");
    return id && id->IsString() ? id->Text() : "";
}

void Refused(const OWHandler<OWJsonValue>& done, const std::string& why) {
    OWReply<OWJsonValue> r;
    r.error = OWApiError::Of(OWApiError::Kind::Refused, why + NothingSent);
    done(std::move(r));
}

}  // namespace

OWEdit::OWEdit() : state_(std::make_shared<State>()) {}
OWEdit::OWEdit(OWEdit&&) noexcept = default;
OWEdit& OWEdit::operator=(OWEdit&&) noexcept = default;
OWEdit::~OWEdit() = default;

OWEdit OWEdit::Begin(OWJsonValue element) {
    OWEdit edit;
    State& s = *edit.state_;
    s.element = std::move(element);
    if (!s.element.IsObject()) {
        static const char* const kinds[] = {"null", "a boolean", "a number", "a string", "an array", "an object"};
        s.error = std::string("OWEdit::Begin: the element is a JSON object, its body as read; got ") +
                  kinds[static_cast<int>(s.element.kind())] + ".";
        return edit;
    }
    if (OWClient::IsKnownOf(s.element)) {
        s.error = "OWEdit::Begin: element " + OWJson::Quote(IdOf(s.element)) +
                  " is a known-of stub (known_of: true), not the element: its empty fields are not its values, so it "
                  "is never edited or written back. Edit a whole copy.";
        return edit;
    }
    s.baseline = s.element;
    s.id = IdOf(s.baseline);
    return edit;
}

const std::string& OWEdit::Error() const { return state_->error; }
const std::string& OWEdit::Id() const { return state_->id; }
OWJsonValue& OWEdit::Element() { return state_->element; }
const OWJsonValue& OWEdit::Element() const { return state_->element; }

OWJsonValue OWEdit::BuildPatch() const {
    const State& s = *state_;
    OWJsonValue patch = OWJsonValue::Object();
    if (!s.error.empty() || !s.element.IsObject()) return patch;
    const std::vector<std::string>& read_only = OWClient::ReadOnlyFields();
    const std::vector<std::string> texts = TextFields(s.element);
    for (size_t i = 0; i < s.element.Size(); ++i) {
        const std::string& key = s.element.Keys()[i];
        const OWJsonValue& now = s.element.Items()[i];
        if (std::find(read_only.begin(), read_only.end(), key) != read_only.end()) continue;
        const OWJsonValue* before = s.baseline.Find(key);
        if (before && Same(*before, now)) continue;
        // A scalar string the read held, moving between null and "": one unset state on the wire, and sending it would
        // move updated_at for nothing (a false edit in the change feed).
        if (before && UnsetText(*before) && UnsetText(now) && std::find(texts.begin(), texts.end(), key) != texts.end())
            continue;
        patch.Set(key, now);
    }
    // The read's seal goes back with any write made from that read (the API document's left_out_seal), so a link hidden
    // from this reader at the read and shown since is not removed by the save. It never changes between the read and the
    // edit, so the diff above leaves it out.
    const OWJsonValue* seal = s.element.Find(SealKey);
    if (patch.Size() > 0 && seal && seal->IsString()) patch.Set(SealKey, *seal);
    return patch;
}

bool OWEdit::HasChanges() const { return BuildPatch().Size() > 0; }

std::vector<std::string> OWEdit::ChangedFields() const {
    std::vector<std::string> out;
    const OWJsonValue patch = BuildPatch();
    for (const std::string& key : patch.Keys())
        if (key != SealKey) out.push_back(key);
    return out;
}

void OWEdit::Commit(OWClient& client, const std::string& type, OWHandler<OWJsonValue> done) {
    State& s = *state_;
    if (!s.error.empty()) return Refused(done, s.error);
    std::string slug = type;
    if (slug.empty()) {
        const OWJsonValue* own = s.element.Find("type");
        if (own && own->IsString()) slug = own->Text();
    }
    if (slug.empty()) return Refused(done, "OWEdit::Commit: needs the element's type: the element names none, so pass it.");
    if (s.id.empty())
        return Refused(done, "OWEdit::Commit: the element has no id, so there is nothing to patch. Create it first.");
    OWJsonValue patch = BuildPatch();
    if (patch.Size() == 0) {
        OWReply<OWJsonValue> r;
        r.value = s.element;
        return done(std::move(r));
    }
    // The element as sent: the new start once the patch lands. A change made while it is in flight stays pending.
    std::shared_ptr<State> held = state_;
    OWJsonValue sent = s.element;
    client.Patch(slug, s.id, patch, {}, [held, sent, done](OWReply<OWJsonValue> r) {
        if (r.Ok()) {
            held->baseline = sent;
            held->id = IdOf(sent);
        }
        done(std::move(r));
    });
}

void OWEdit::Rebase() {
    State& s = *state_;
    if (!s.error.empty()) return;
    s.baseline = s.element;
    s.id = IdOf(s.baseline);
}

}  // namespace OnlyWorlds
