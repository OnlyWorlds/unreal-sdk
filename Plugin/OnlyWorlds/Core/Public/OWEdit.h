#pragma once
// An edit session over one element: begin on an element's body as read, change it, and Commit patches only the fields
// that changed.
//
// A patch replaces every key it sends (OWClient::Patch), so sending only what changed is not an optimisation: a whole
// element patched an hour after it was read silently undoes whatever anyone else wrote in that hour. The session holds
// the element (the body as read, a JSON object, which a game changes through Element()) and a copy of it as it was at
// Begin, and compares the two.
//
// What goes: a key whose value changed, a key added, and a key cleared to null (sent as an explicit null: left out, the
// clear would be lost; a text field's null reaches the wire as "", as Patch sends it). What never goes: the server's own
// keys and the platform's marks (OWClient::ReadOnlyFields); a key taken out of the element (a change to its shape,
// never a clear the caller asked for); a text field the read held moving between null and "" (one unset state, schema-dist's string-empty-is-unset).
// Values compare by value, deep: a number by its value however it is spelled (180 against 180.0), an object key by key
// in any order, a list item by item. A patch that sends anything also carries the read's left_out_seal, unchanged, as the
// API document asks of a write made from a read, so a link hidden from this reader at the read is not removed by the save;
// the seal is never counted as a change. Mirrors the Unity SDK's OWEdit and the Godot SDK's.
//
//   client.Get("character", id, {}, [&](OWReply<OWJsonValue> r) {
//       OWEdit edit = OWEdit::Begin(r.value);                      // right after the read
//       edit.Element().Set("name", OWJsonValue::String("Ana of the Tides"));
//       edit.Element().Set("level", OWJsonValue::Number(int64_t{3}));
//       edit.Commit(client, "character", [](OWReply<OWJsonValue> c) { /* patched name and level, nothing else */ });
//   });
//
// A plugin struct (FOWCharacter) carries no seal and no extension: merge its JSON into the held body first
// (MergeElementJson in the plugin, or Set each changed key on Element()), so the read's seal and extensions stay.

#include "OWApi.h"
#include "OWClient.h"
#include "OWJson.h"

#include <memory>
#include <string>
#include <vector>

namespace OnlyWorlds {

class OW_API OWEdit {
public:
    // Start a session on `element`, the body as read, right after reading it: what it holds now is what a commit compares
    // against, so a change made before this call is never sent. Refused, in Error(): a body that is not a JSON object;
    // a known-of stub (known_of: true), whose empty fields are not the element's, so a patch built on them edits an
    // element nobody read (folder format section 4.4, rule 3; read the element whole first). A refused session builds an
    // empty patch, and its Commit answers the refusal, nothing sent.
    static OWEdit Begin(OWJsonValue element);

    OWEdit(const OWEdit&) = delete;
    OWEdit& operator=(const OWEdit&) = delete;
    OWEdit(OWEdit&&) noexcept;
    OWEdit& operator=(OWEdit&&) noexcept;
    ~OWEdit();

    // Why Begin refused the element, else "".
    const std::string& Error() const;
    // The element's id as read at Begin (a string), else "".
    const std::string& Id() const;
    // The element being edited, as given to Begin: change it here.
    OWJsonValue& Element();
    const OWJsonValue& Element() const;

    // The fields that changed since Begin (or the last landed Commit, or Rebase), as a patch body: an empty object when
    // nothing changed or the session was refused, and a copy, so a later change to the element does not reach it. The
    // element's left_out_seal (a string) rides along when anything else is sent.
    OWJsonValue BuildPatch() const;
    // True when at least one field would be sent.
    bool HasChanges() const;
    // The names of the fields a commit would send, in the element's order, the seal left out (it rides along; it is no
    // edit). For logging and confirmations.
    std::vector<std::string> ChangedFields() const;

    // Patch the changed fields through `client` (OWClient::Patch, with no If-Match), and when the patch lands, start the
    // session again from the element as it was sent, so a second commit sends only what changed after this one (a change
    // made while the patch is in flight stays pending). Sends nothing when nothing changed (a patch that changes nothing
    // still moves updated_at, a false edit in everyone's change feed) and answers a copy of the element as it is, with no
    // response. `type` is the element's type slug; "" takes the element's own "type". Answers the client's reply: the
    // server's element on success; on a failure, or a 202 proposal, the edits stay pending. Refused, nothing sent: a
    // session Begin refused, no type, an element with no id (create it first). The handler is called once, as every
    // client call's is; the session may be destroyed while the patch is in flight.
    void Commit(OWClient& client, const std::string& type, OWHandler<OWJsonValue> done);

    // Take the element as it is now as the new start, dropping what was pending.
    void Rebase();

    struct State;

private:
    OWEdit();
    std::shared_ptr<State> state_;
};

}  // namespace OnlyWorlds
