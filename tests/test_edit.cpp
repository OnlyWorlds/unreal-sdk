// OWEdit, the edit session: begin on an element's body as read, change it, and a patch sends only what changed (a
// cleared field as an explicit null, the server's own keys never, the read's left_out_seal riding along), then the session
// starts again from what was sent. Through a fake transport (tests/fake_transport.h): no test touches the network. The
// rules are the Unity SDK's OWEdit, held as its OWEditTests hold them, and the Godot SDK's OWEdit as its test_edit.gd
// ports them (each test names the one it follows); the tests after those hold what the core's shape adds: the body as
// read held by the session, numbers by their text, an answer that comes later.

#include "ow_test.h"
#include "fake_transport.h"
#include "sha256.h"

#include "OWClient.h"
#include "OWEdit.h"
#include "OWFiles.h"
#include "OWJson.h"
#include "OWWorld.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace OnlyWorlds;
using owtest::FakeTransport;

namespace {

const std::string Base = "https://example.test/api/v2";
const std::string Id = "11111111-2222-4333-8444-555555555555";
const std::string Seal = "AAECAwQFBgcICQoLDA0ODw";
const char* const Character =
    "{\"id\":\"11111111-2222-4333-8444-555555555555\",\"name\":\"Ana\",\"type\":\"character\",\"world\":\"w-1\","
    "\"change_seq\":42,\"supertype\":\"Cartographer\",\"height\":180,\"weight\":null,\"charisma\":null,"
    "\"x_atlas_pinned\":true}";

OWJsonValue Parse(std::string_view text) { return OWJson::Parse(text).value; }
OWJsonValue Served() { return Parse(Character); }

std::shared_ptr<FakeTransport> Fake() {
    auto f = std::make_shared<FakeTransport>();
    f->body = Character;
    return f;
}

OWClient Make(const std::shared_ptr<FakeTransport>& fake) {
    OWClientConfig config;
    config.api_key = "ow_w_test";
    config.api_pin = "0000";
    config.base_url = Base;
    config.transport = fake;
    return OWClient(std::move(config));
}

struct Got {
    OWReply<OWJsonValue> reply;
    int calls = 0;
    OWHandler<OWJsonValue> H() {
        return [this](OWReply<OWJsonValue> r) {
            reply = std::move(r);
            ++calls;
        };
    }
    std::string Why() const { return reply.error ? reply.error->ToString() : "no error"; }
};

std::string Names(std::vector<std::string> names) {
    std::sort(names.begin(), names.end());
    std::string out;
    for (const std::string& n : names) out += (out.empty() ? "" : ",") + n;
    return out;
}
std::string KeysOf(const OWJsonValue& v) {
    std::string out;
    for (const std::string& k : v.Keys()) out += (out.empty() ? "" : ",") + k;
    return out;
}
// A member's text ("<absent>", "<null>" or a string's or a number's text).
std::string Member(const OWJsonValue& v, std::string_view key) {
    const OWJsonValue* m = v.Find(key);
    if (!m) return "<absent>";
    if (m->IsNull()) return "<null>";
    return m->Text();
}
std::string BodyOf(const OWRequest& r) { return r.body ? *r.body : "<none>"; }

void Refused(owtest::T& t, const Got& g, const FakeTransport& fake, const std::string& words, const std::string& label) {
    t.Eq(g.calls, 1, label + ": answered once");
    bool refused = g.reply.error && g.reply.error->kind == OWApiError::Kind::Refused &&
                   g.reply.error->message.find(words) != std::string::npos;
    t.Ok(refused, label + ": refused, '" + words + "' (got " + g.Why() + ")");
    if (g.reply.error) {
        const std::string& m = g.reply.error->message;
        t.Ok(m.size() >= 17 && m.compare(m.size() - 17, 17, "Nothing was sent.") == 0, label + ": says so (" + m + ")");
    }
    t.Eq(fake.calls.size(), size_t(0), label + ": nothing sent");
}

}  // namespace

// -- The core promise (the Unity SDK's OWEditTests) ---------------------------------------------------------------------

// OWEditTests.UntouchedElement_ProducesAnEmptyPatch.
OW_TEST(edit_an_untouched_element_gives_an_empty_patch) {
    OWEdit edit = OWEdit::Begin(Served());
    t.Eq(edit.Error(), "", "a whole element begins");
    t.Ok(!edit.HasChanges(), "nothing changed");
    OWJsonValue patch = edit.BuildPatch();
    t.Ok(patch.IsObject(), "a patch is an object");
    t.Eq(patch.Size(), size_t(0), "nothing changed, so nothing may be sent: a patch that changes nothing still moves updated_at");
}

// OWEditTests.OnlyChangedFields_AreSent.
OW_TEST(edit_only_the_changed_fields_are_sent) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("Ana the Cartographer"));
    OWJsonValue patch = edit.BuildPatch();
    t.Eq(KeysOf(patch), "name", "one field changed, so exactly one field is sent");
    t.Eq(Member(patch, "name"), "Ana the Cartographer", "its new value");
    t.Ok(!patch.Has("height"),
         "an unchanged field never rides along: a patch replaces what it sends, so a stale value would overwrite the server's");
}

// OWEditTests.ClearingAField_SendsExplicitNull_NotOmission.
OW_TEST(edit_clearing_a_field_sends_an_explicit_null) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("height", OWJsonValue());
    OWJsonValue patch = edit.BuildPatch();
    t.Ok(patch.Has("height"), "clearing a field is a change");
    t.Eq(Member(patch, "height"), "<null>", "sent as an explicit null: left out, the clear would be lost");
}

// OWEditTests.SettingAFieldToZero_IsDistinctFromClearingIt.
OW_TEST(edit_setting_a_field_to_zero_is_not_clearing_it) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("height", OWJsonValue::Number(int64_t{0}));
    t.Eq(Member(edit.BuildPatch(), "height"), "0", "a deliberate 0 and an unset field are different claims");
    OWEdit from_null = OWEdit::Begin(Served());
    from_null.Element().Set("weight", OWJsonValue::Number(int64_t{0}));
    t.Eq(Member(from_null.BuildPatch(), "weight"), "0", "0 where the read held null is a change");
}

// OWEditTests.SettingAnAlreadyNullFieldToNull_IsNotAChange.
OW_TEST(edit_setting_a_null_field_to_null_is_no_change) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("weight", OWJsonValue());
    t.Ok(!edit.HasChanges(), "assigning the value a field already had is not an edit");
}

// OWEditTests.AScalarStringMovingBetweenNullAndEmpty_IsNotAChange (schema-dist's string-empty-is-unset), for a key the
// read held, as the Unity SDK reads it. The core edits the body as read, where an absent key and "" are told apart, so a
// text field the read lacked and the game sets to "" is sent (the Godot SDK, whose typed views read an absent key as "",
// counts it unset).
OW_TEST(edit_a_text_field_the_read_held_between_null_and_empty_is_no_change) {
    OWEdit edit = OWEdit::Begin(Parse("{\"id\":\"c1\",\"name\":\"Ana\",\"type\":\"character\",\"description\":null,"
                                      "\"subtype\":\"\",\"background\":null}"));
    edit.Element().Set("description", OWJsonValue::String(""));
    edit.Element().Set("subtype", OWJsonValue());
    edit.Element().Set("background", OWJsonValue());
    t.Ok(!edit.HasChanges(), "null and \"\" are one state for a text field the read held (got " +
                                 KeysOf(edit.BuildPatch()) + ")");
    edit.Element().Set("motivations", OWJsonValue::String(""));
    t.Eq(KeysOf(edit.BuildPatch()), "motivations", "a text field the read lacked, set to \"\": a key added, sent");
    OWEdit other = OWEdit::Begin(Parse("{\"id\":\"c1\",\"type\":\"character\",\"height\":null,\"x_note\":null}"));
    other.Element().Set("x_note", OWJsonValue::String(""));
    t.Eq(KeysOf(other.BuildPatch()), "x_note", "an extension is no text field: null to \"\" is a change");
}

// OWEditTests.ClearingAScalarString_ReachesTheWireAsEmpty.
OW_TEST(edit_clearing_a_text_field_reaches_the_wire_as_empty) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("supertype", OWJsonValue());  // "Cartographer", cleared
    Got g;
    edit.Commit(client, "character", g.H());
    t.Eq(fake->calls.size(), size_t(1), "a cleared text field is a change");
    t.Eq(Member(Parse(BodyOf(fake->Last())), "supertype"), "", "on the wire it is \"\": the server has no null to store");
}

// OWEditTests.ServerOwnedFields_AreNeverInThePatch, stronger: each read-only key is moved as well, so the diff alone would
// send it.
OW_TEST(edit_the_servers_own_keys_are_never_in_the_patch) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("changed"));
    for (const std::string& f : OWClient::ReadOnlyFields()) edit.Element().Set(f, OWJsonValue::String("moved"));
    OWJsonValue patch = edit.BuildPatch();
    for (const std::string& f : OWClient::ReadOnlyFields()) t.Ok(!patch.Has(f), f + " is the server's and is never written");
    t.Eq(KeysOf(patch), "name", "the edit alone");
}

// OWEditTests.ExtensionFields_AreNotResent_WhenUnchanged.
OW_TEST(edit_an_untouched_extension_field_is_not_resent) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("changed"));
    t.Ok(!edit.BuildPatch().Has("x_atlas_pinned"), "an untouched extension field survives on the server by not being mentioned");
}

// OWEditTests.TheReadsSeal_RidesAPatchThatSendsAnything_AndNothingElse: the API document's left_out_seal, "send it back in
// the PATCH, PUT or /bulk item that sends those values". It never changes between the read and the edit, so a diff alone
// would leave it out, and a link hidden at the read and shown since would be lost.
OW_TEST(edit_the_reads_seal_rides_a_patch_that_sends_anything_and_nothing_else) {
    OWJsonValue sealed = Served();
    sealed.Set("left_out_seal", OWJsonValue::String(Seal));
    OWEdit edit = OWEdit::Begin(sealed);
    t.Eq(edit.BuildPatch().Size(), size_t(0), "nothing changed: nothing is sent, the seal neither");
    edit.Element().Set("name", OWJsonValue::String("changed"));
    OWJsonValue patch = edit.BuildPatch();
    t.Eq(Member(patch, "left_out_seal"), Seal, "the read's seal rides the patch");
    t.Eq(Member(patch, "name"), "changed", "with the edit");
    t.Ok(!patch.Has("x_atlas_pinned"), "the seal is the one unchanged key that goes back");
    t.Eq(Names(edit.ChangedFields()), "name", "the seal rides along but is not an edit");
    OWEdit plain = OWEdit::Begin(Served());
    plain.Element().Set("name", OWJsonValue::String("changed"));
    t.Ok(!plain.BuildPatch().Has("left_out_seal"), "a copy served with no seal sends none");
}

// The Godot SDK's test_edit.gd, "commit sends the read's seal": the seal reaches the wire through Commit, not only the
// built patch.
OW_TEST(edit_commit_sends_the_reads_seal) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWJsonValue sealed = Served();
    sealed.Set("left_out_seal", OWJsonValue::String(Seal));
    OWEdit edit = OWEdit::Begin(sealed);
    edit.Element().Set("name", OWJsonValue::String("changed"));
    Got g;
    edit.Commit(client, "character", g.H());
    t.Eq(fake->calls.size(), size_t(1), "one patch");
    t.Eq(BodyOf(fake->Last()), "{\"name\":\"changed\",\"left_out_seal\":\"" + Seal + "\"}", "the edit and the read's seal");
}

// OWEditTests.ChangedFields_AreNameable.
OW_TEST(edit_the_changed_fields_are_nameable) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("a"));
    edit.Element().Set("height", OWJsonValue::Number(int64_t{190}));
    t.Eq(Names(edit.ChangedFields()), "height,name", "the names of what a commit would send");
}

// -- Commit ---------------------------------------------------------------------------------------------------------------

// OWEditTests.Commit_SendsAPatchWithOnlyTheChangedFields.
OW_TEST(edit_commit_sends_a_patch_of_only_the_changed_fields) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("Renamed"));
    Got g;
    edit.Commit(client, "character", g.H());
    t.Ok(g.reply.Ok(), "the answer (" + g.Why() + ")");
    t.Eq(g.calls, 1, "answered once");
    t.Eq(fake->calls.size(), size_t(1), "one request");
    t.Eq(fake->Last().method, "PATCH", "a patch");
    t.Eq(fake->Last().url, Base + "/character/" + Id + "/", "of the element");
    t.Eq(BodyOf(fake->Last()), "{\"name\":\"Renamed\"}", "the changed field and nothing else");
    t.Ok(!fake->Last().Header("If-Match"), "no If-Match: the Unity SDK's CommitAsync sends none");
    t.Eq(Member(g.reply.value, "name"), "Ana", "the server's answer, as served");
}

// OWEditTests.Commit_WithNothingChanged_SendsNothingAtAll.
OW_TEST(edit_commit_with_nothing_changed_sends_nothing) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Served());
    Got g;
    edit.Commit(client, "character", g.H());
    t.Eq(fake->calls.size(), size_t(0), "the request never sent is the one that cannot make a false edit");
    t.Eq(g.calls, 1, "answered once");
    t.Ok(g.reply.Ok() && g.reply.value == edit.Element(), "answers the element as it is (" + g.Why() + ")");
    t.Ok(!g.reply.response, "with no response: nothing was sent");
}

// OWEditTests.Commit_RebaselinesSoASecondCommitIsClean.
OW_TEST(edit_commit_starts_the_session_again) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("First"));
    Got g;
    edit.Commit(client, "character", g.H());
    t.Ok(!edit.HasChanges(), "after a commit, the session starts from what was sent");
    edit.Element().Set("name", OWJsonValue::String("Second"));
    t.Ok(edit.HasChanges(), "a later edit is seen");
    t.Eq(Names(edit.ChangedFields()), "name", "and only it");
}

// OWEditTests.Commit_WithoutAnId_Refuses.
OW_TEST(edit_commit_without_an_id_is_refused) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Parse("{\"name\":\"No id\",\"type\":\"character\"}"));
    edit.Element().Set("name", OWJsonValue::String("still no id"));
    Got g;
    edit.Commit(client, "character", g.H());
    Refused(t, g, *fake, "no id", "no id");
    OWEdit numbered = OWEdit::Begin(Parse("{\"id\":7,\"name\":\"Ana\"}"));
    numbered.Element().Set("name", OWJsonValue::String("changed"));
    Got n;
    numbered.Commit(client, "character", n.H());
    Refused(t, n, *fake, "no id", "an id that is not a string");
}

// OWEditTests.Rebase_DiscardsPendingChanges.
OW_TEST(edit_rebase_discards_pending_changes) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("changed"));
    edit.Rebase();
    t.Ok(!edit.HasChanges(), "the element as it is now is the new start");
}

// OWKnownOfTests.OWEdit_RefusesAStub_AtBegin: no patch is made from a known-of stub (folder format section 4.4, rule 3),
// even one that would send only what changed: its empty fields are not the element's.
OW_TEST(edit_a_known_of_stub_is_refused_at_begin) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Parse("{\"id\":\"c1\",\"name\":\"Ana\",\"known_of\":true}"));
    t.Ok(edit.Error().find("known-of stub") != std::string::npos, "refused at begin (got '" + edit.Error() + "')");
    edit.Element().Set("name", OWJsonValue::String("changed"));
    t.Eq(edit.BuildPatch().Size(), size_t(0), "a refused session builds nothing");
    t.Ok(!edit.HasChanges(), "and has nothing to send");
    Got g;
    edit.Commit(client, "character", g.H());
    Refused(t, g, *fake, "known-of stub", "commit");
    t.Eq(OWEdit::Begin(Parse("{\"id\":\"c1\",\"known_of\":false}")).Error(), "", "known_of false is a whole copy");
    t.Eq(OWEdit::Begin(Served()).Error(), "", "a whole copy begins");
}

// -- The Godot SDK's added cases, in the core's shape -------------------------------------------------------------------

// The Godot SDK's test_edit.gd, "a number read as a float is the same number set as an int": here a number keeps its text,
// so 180.0 read and 180 set back are one value, at any depth; another number is a change; a bool is no number.
OW_TEST(edit_a_number_compares_by_value_however_it_is_spelled) {
    OWJsonValue served = Served();
    served.Set("height", OWJsonValue::NumberText("180.0"));
    served.Set("x_tool", Parse("{\"b\":2.0,\"list\":[1e0,2.5],\"big\":12345678901234567890}"));
    OWEdit edit = OWEdit::Begin(served);
    edit.Element().Set("height", OWJsonValue::Number(int64_t{180}));
    edit.Element().Set("x_tool", Parse("{\"b\":2,\"list\":[1,2.50],\"big\":12345678901234567890}"));
    t.Ok(!edit.HasChanges(), "180 against 180.0 is no change (got " + KeysOf(edit.BuildPatch()) + ")");
    edit.Element().Set("x_tool", Parse("{\"b\":2,\"list\":[1,2.5],\"big\":12345678901234567891}"));
    t.Eq(KeysOf(edit.BuildPatch()), "x_tool", "an integer past 2^53 by its digits: one more is a change");
    edit.Element().Set("x_tool", Parse("{\"b\":2.5,\"list\":[1,2.5],\"big\":12345678901234567890}"));
    t.Eq(KeysOf(edit.BuildPatch()), "x_tool", "another number is");
    edit.Element().Set("x_tool", Parse("{\"b\":2,\"list\":[1,2.5],\"big\":12345678901234567890}"));
    edit.Element().Set("x_atlas_pinned", OWJsonValue::Number(int64_t{1}));
    t.Eq(KeysOf(edit.BuildPatch()), "x_atlas_pinned", "a bool is no number: true against 1 is a change");
}

// The Godot SDK's test_edit.gd, "a key added is sent, a key taken out is not" (OWEdit.cs's comment: a key gone from the
// current form is a change to its shape, and a null for it would be a clear the caller never asked for).
OW_TEST(edit_a_key_added_is_sent_and_a_key_taken_out_is_not) {
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("x_mood", OWJsonValue::String("calm"));
    edit.Element().Set("birthplace", OWJsonValue::String("l1"));
    edit.Element().Erase("charisma");
    edit.Element().Erase("height");
    t.Eq(Names(edit.ChangedFields()), "birthplace,x_mood", "the added keys, and no null for the removed ones");
}

// The Godot SDK's test_edit.gd, "link arrays and objects compare deep": rebuilt the same it is no change, an object's keys
// in another order included; changed in place at any depth it is, and goes whole (a patch replaces the array it sends).
// The read is held as a copy, so a change made in place is seen, and a built patch is a copy too.
OW_TEST(edit_link_arrays_and_objects_compare_deep) {
    OWJsonValue served = Served();
    served.Set("friends", Parse("[\"f1\",\"f2\"]"));
    served.Set("x_tool", Parse("{\"a\":{\"b\":1},\"tags\":[\"t\"]}"));
    OWEdit edit = OWEdit::Begin(served);
    edit.Element().Set("friends", Parse("[\"f1\",\"f2\"]"));
    edit.Element().Set("x_tool", Parse("{\"tags\":[\"t\"],\"a\":{\"b\":1.0}}"));
    t.Ok(!edit.HasChanges(), "rebuilt the same, its keys in another order, is no change (got " +
                                 KeysOf(edit.BuildPatch()) + ")");
    edit.Element().Find("friends")->Push(OWJsonValue::String("f3"));
    edit.Element().Find("x_tool")->Find("a")->Set("b", OWJsonValue::Number(int64_t{2}));
    OWJsonValue patch = edit.BuildPatch();
    const OWJsonValue* friends = patch.Find("friends");
    t.Eq(friends ? friends->Size() : size_t(0), size_t(3), "an id added in place: the array whole");
    const OWJsonValue* tool = patch.Find("x_tool");
    const OWJsonValue* a = tool ? tool->Find("a") : nullptr;
    t.Eq(a ? Member(*a, "b") : std::string("<absent>"), "2", "a value changed two deep: the object whole");
    t.Ok(tool && tool->Has("tags"), "the object whole, its untouched key with it");
    edit.Element().Find("friends")->Push(OWJsonValue::String("f4"));
    t.Eq(friends ? friends->Size() : size_t(0), size_t(3), "a built patch is a copy: a later change does not reach it");
    edit.Element().Set("friends", Parse("[\"f2\",\"f1\"]"));
    const OWJsonValue again = edit.BuildPatch();
    const OWJsonValue* reordered = again.Find("friends");
    t.Ok(reordered && reordered->Size() == 2 && reordered->Items()[0].Text() == "f2",
         "the same ids in another order are a change");
    OWJsonValue given = Served();
    OWEdit copy = OWEdit::Begin(given);
    given.Set("name", OWJsonValue::String("changed outside"));
    t.Ok(!copy.HasChanges(), "the session holds its own copy: a change to the value given to Begin is not the element's");
}

// The Godot SDK's test_edit.gd, "a failed commit keeps the edits": the session starts again only after a patch that lands.
OW_TEST(edit_a_failed_commit_keeps_the_edits) {
    auto fake = Fake();
    fake->status = 500;
    fake->body = "{}";
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("changed"));
    Got g;
    edit.Commit(client, "character", g.H());
    t.Ok(!g.reply.Ok(), "the server's failure is the answer");
    t.Eq(Names(edit.ChangedFields()), "name", "the edit is still pending");
    fake->status = 202;
    fake->body = "{\"proposal\":{\"id\":\"p1\"}}";
    Got p;
    edit.Commit(client, "character", p.H());
    t.Ok(p.reply.error && p.reply.error->proposal, "a 202 is a proposal (" + p.Why() + ")");
    t.Eq(Names(edit.ChangedFields()), "name", "a proposal changed nothing: the edit is still pending");
}

// The Godot SDK's test_edit.gd, "commit takes the element's own type": "" takes the body's "type"; a body naming none is
// refused.
OW_TEST(edit_commit_takes_the_elements_own_type) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("changed"));
    Got g;
    edit.Commit(client, "", g.H());
    t.Eq(fake->Last().url, Base + "/character/" + Id + "/", "the element's own type");
    auto none = Fake();
    OWClient other = Make(none);
    OWEdit bare = OWEdit::Begin(Parse("{\"id\":\"c1\",\"name\":\"Ana\"}"));
    bare.Element().Set("name", OWJsonValue::String("changed"));
    Got b;
    bare.Commit(other, "", b.H());
    Refused(t, b, *none, "needs the element's type", "no type");
    Got typed;
    bare.Commit(other, "location", typed.H());
    t.Eq(none->Last().url, Base + "/location/c1/", "a type given wins");
}

// The Godot SDK's test_edit.gd, "begin refuses what is not an element": Begin takes the body as read, a JSON object.
OW_TEST(edit_begin_refuses_what_is_not_an_object) {
    auto fake = Fake();
    OWClient client = Make(fake);
    for (const char* text : {"\"Ana\"", "null", "3", "[1]"}) {
        OWEdit edit = OWEdit::Begin(Parse(text));
        t.Ok(edit.Error().find("the element is a JSON object") != std::string::npos,
             std::string(text) + ": refused (got '" + edit.Error() + "')");
        t.Eq(edit.BuildPatch().Size(), size_t(0), std::string(text) + ": nothing to send");
        Got g;
        edit.Commit(client, "character", g.H());
        Refused(t, g, *fake, "the element is a JSON object", std::string(text) + ": commit");
    }
}

// -- The core's shape ---------------------------------------------------------------------------------------------------

// Unreal's HTTP answers later, on the game thread, so a game can change the element while its patch is in flight: the
// session starts again from the element as it was sent, and a change made since stays pending. The session may go before
// the answer: the handler is still called once.
OW_TEST(edit_a_change_made_while_the_patch_is_in_flight_stays_pending) {
    auto fake = Fake();
    fake->deferred = true;
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("name", OWJsonValue::String("First"));
    Got g;
    edit.Commit(client, "character", g.H());
    t.Eq(g.calls, 0, "not answered yet");
    t.Eq(Names(edit.ChangedFields()), "name", "pending until the patch lands");
    edit.Element().Set("height", OWJsonValue::Number(int64_t{190}));
    t.Eq(fake->Flush(), size_t(1), "the patch answered");
    t.Eq(g.calls, 1, "answered once");
    t.Eq(Names(edit.ChangedFields()), "height", "the name landed; the height, set while it was in flight, is still to send");
    Got gone;
    {
        OWEdit brief = OWEdit::Begin(Served());
        brief.Element().Set("name", OWJsonValue::String("Gone"));
        brief.Commit(client, "character", gone.H());
    }
    t.Eq(fake->Flush(), size_t(1), "the second patch answered after its session went");
    t.Eq(gone.calls, 1, "its handler called once");
}

// A number with no JSON form set where the read held null is no null: it reaches the patch, and the client's own check
// refuses it by name rather than send null in its place.
OW_TEST(edit_a_non_finite_number_reaches_the_patch_and_is_refused_by_name) {
    auto fake = Fake();
    OWClient client = Make(fake);
    OWEdit edit = OWEdit::Begin(Served());
    edit.Element().Set("weight", OWJsonValue::Number(std::numeric_limits<double>::quiet_NaN()));
    t.Eq(Names(edit.ChangedFields()), "weight", "a NaN is not the null the read held");
    Got g;
    edit.Commit(client, "character", g.H());
    Refused(t, g, *fake, "NaN", "the patch's refusal");
    t.Eq(Names(edit.ChangedFields()), "weight", "and the edit is still pending");
}

// schema-dist's multi-link order cases (serial 161, rulings.yaml multi-link-order-is-value): a list that holds the same
// ids in another order is another value, and a tool that decides whether a list has changed compares it place by place.
namespace {

std::string OrderFixtures() { return owtest::P().root + "/codegen/schema-dist/fixtures/folder-reader/"; }

OWJsonValue OrderCases() {
    OWBytes bytes;
    OWFiles::Read(OrderFixtures() + "multi-link-order.cases.json", bytes);
    return OWJson::Parse(bytes).value;
}

// Begins a session on body `a`, gives it body `b`'s traits, and answers what it would send; the two bodies differ in
// their traits alone, and a patch carries b's list in b's order.
OWJsonValue OrderPatchFor(owtest::T& t, const OWJsonValue& a, const OWJsonValue& b) {
    const OWJsonValue* traits = b.Find("traits");
    const OWJsonValue given = traits ? *traits : OWJsonValue::Null();
    OWJsonValue with_traits_of_b = a;
    with_traits_of_b.Set("traits", given);
    t.Ok(with_traits_of_b == b, "the case's two bodies differ in their traits alone");
    OWEdit edit = OWEdit::Begin(a);
    edit.Element().Set("traits", given);
    OWJsonValue patch = edit.BuildPatch();
    const OWJsonValue* sent = patch.Find("traits");
    if (patch.Size() > 0) t.Ok(sent && *sent == given, "the list is sent in b's order");
    return patch;
}

}  // namespace

OW_TEST(edit_the_multi_link_order_cases_are_the_dists) {
    OWBytes manifest_bytes;
    OWFiles::Read(owtest::P().root + "/codegen/schema-dist/MANIFEST.json", manifest_bytes);
    const OWJsonValue manifest = OWJson::Parse(manifest_bytes).value;
    const OWJsonValue* files = manifest.Find("files");
    const OWJsonValue cases = OrderCases();
    t.Eq(Member(cases, "version"), "1", "the cases' version");
    std::vector<std::string> rels = {"multi-link-order.cases.json"};
    if (const OWJsonValue* folders = cases.Find("folders"))
        for (const OWJsonValue& row : folders->Items())
            for (const char* side : {"a", "b"}) {
                const std::string folder = Member(row, side);
                rels.push_back(folder + "/world.json");
                for (const char* type : {"character", "trait"})
                    for (const std::string& name : OWFiles::List(OrderFixtures() + folder + "/elements/" + type, false))
                        rels.push_back(folder + "/elements/" + type + "/" + name);
            }
    t.Eq(rels.size(), size_t(11), "the cases and the ten files of their two folders");
    for (const std::string& rel : rels) {
        OWBytes bytes;
        t.Ok(OWFiles::Read(OrderFixtures() + rel, bytes), rel + " is vendored");
        const OWJsonValue* want = files ? files->Find("fixtures/folder-reader/" + rel) : nullptr;
        t.Eq(owtest::Sha256Hex(bytes), want && want->IsString() ? want->Text() : std::string(),
             rel + "'s bytes are the dist's");
    }
}

// Each pair: a session begun on a and given b's traits sends the list, in b's order. The folder pair through the folder
// reader (an element whose two bodies are the same sends nothing, and the folders are equal only when no element sends),
// each body pair as given.
OW_TEST(edit_a_multi_link_holding_the_same_ids_in_another_order_is_sent) {
    const OWJsonValue cases = OrderCases();
    int rows = 0;
    if (const OWJsonValue* folders = cases.Find("folders"))
        for (const OWJsonValue& row : folders->Items()) {
            ++rows;
            const std::string name = Member(row, "name");
            std::unique_ptr<OWWorld> a = OWWorld::ReadFolder(OrderFixtures() + Member(row, "a"));
            std::unique_ptr<OWWorld> b = OWWorld::ReadFolder(OrderFixtures() + Member(row, "b"));
            t.Ok(a && b, name + ": both folders read");
            if (!a || !b) continue;
            t.Eq(a->elements.size(), b->elements.size(), name + ": the same elements");
            std::vector<std::string> sent;
            for (const OWElement& ea : a->elements) {
                const OWElement* eb = b->Get(ea.Id());
                if (!eb || eb->Type() != ea.Type()) {
                    sent.push_back(ea.Id() + ": not in b");
                    continue;
                }
                if (ea.body == eb->body) continue;
                const OWJsonValue patch = OrderPatchFor(t, ea.body, eb->body);
                for (const std::string& key : patch.Keys()) sent.push_back(ea.Name() + "'s " + key);
            }
            const OWJsonValue* equal = row.Find("equal");
            t.Ok(equal && equal->IsBool() && sent.empty() == equal->AsBool(), "folders: " + name + ": sent " + Names(sent));
            t.Ok(sent == std::vector<std::string>{"Kassad's traits"}, "folders: " + name + ": what differs is " + Names(sent));
        }
    if (const OWJsonValue* bodies = cases.Find("bodies"))
        for (const OWJsonValue& row : bodies->Items()) {
            ++rows;
            const OWJsonValue* a = row.Find("a");
            const OWJsonValue* b = row.Find("b");
            const OWJsonValue* equal = row.Find("equal");
            if (!a || !b) {
                t.Fail("bodies: " + Member(row, "name") + ": a pair");
                continue;
            }
            const OWJsonValue patch = OrderPatchFor(t, *a, *b);
            t.Ok(equal && equal->IsBool() && (patch.Size() == 0) == equal->AsBool(),
                 "bodies: " + Member(row, "name") + ": sent " + KeysOf(patch));
        }
    t.Eq(rows, 3, "one pair of folders and two pairs of bodies");
}
