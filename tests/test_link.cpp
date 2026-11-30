// OWLink, the line protocol of an address link handed to a running game, with no socket: a connection's bytes through
// OWLinkLineReader, the line heard by the address profile, the answer line, and the sender's side (the request line it
// writes, the answer it reads back). The Unity SDK's OWLinkListenerTests are the reference, and the Godot SDK's
// test_link_listener.gd beside them: each test here that ports one names it. Their socket half (a port taken, a stop,
// loopback only, the dispatch on the game thread) is the plugin listener's.

#include "ow_test.h"

#include "OWAddress.h"
#include "OWLink.h"

#include <string>

using namespace OnlyWorlds;

namespace {

const std::string World = "0199c3a1-7b2e-7c3d-8e4f-5a6b7c8d9e0f";
const std::string Element = "019a1f3c-2b4e-7d10-8c3a-6f2e9b0d4a71";
const std::string Link = "ow://" + World + "/character/" + Element;

// The bytes of one connection through a fresh reader; then the sender's close, when `close`.
OWLinkLineReader Read(const std::string& bytes, bool close = false) {
    OWLinkLineReader reader;
    reader.Feed(bytes);
    if (close) reader.Close();
    return reader;
}

// What a listener answers a connection's bytes, the game taking every address it is offered.
std::string AnswerTo(const std::string& bytes, bool close = false) {
    return OWLink::AnswerLine(OWLink::Hear(Read(bytes, close)), true);
}

// A sender's link through the whole protocol in memory: its request line, the listener's reader and answer, and what
// the sender reads back. "" when the sender sends nothing or hears no answer.
std::string RoundTrip(const std::string& link, bool taken = true, OWLinkHeard* heard_out = nullptr) {
    std::optional<std::string> request = OWLink::RequestLine(link);
    if (!request) return "";
    OWLinkHeard heard = OWLink::Hear(Read(*request));
    if (heard_out) *heard_out = heard;
    std::optional<std::string> answer = OWLink::ReadAnswer(OWLink::AnswerLine(heard, taken));
    return answer ? *answer : "";
}

}  // namespace

// Unity: SentLink_IsAccepted_AndYieldsItsReading; Godot: test_a_sent_link_is_accepted_and_yields_its_reading.
OW_TEST(link_a_sent_link_is_accepted_and_yields_its_reading) {
    OWLinkHeard heard;
    t.Eq(RoundTrip(Link, true, &heard), std::string("ok"), "answer");
    t.Ok(heard.ok, "an address to hand on");
    t.Eq(heard.reading.form, std::string("text"), "form");
    t.Eq(heard.reading.world.value_or(""), World, "world");
    t.Eq(heard.reading.type.value_or(""), std::string("character"), "type");
    t.Eq(heard.reading.id.value_or(""), Element, "id");
    t.Eq(heard.refusal, std::string(""), "no refusal");
}

// Unity: EveryFormTheProfileReads_IsAccepted; Godot: test_every_form_the_profile_reads_is_accepted.
OW_TEST(link_every_form_the_profile_reads_is_accepted) {
    OWLinkHeard human, moment, world;
    t.Eq(RoundTrip(std::string(OWAddress::HumanPrefix) + World + "/location/" + Element, true, &human),
         std::string("ok"), "the site's form");
    t.Eq(RoundTrip("ow://event/" + Element + "@12", true, &moment), std::string("ok"), "the in-world form, a moment");
    t.Eq(RoundTrip("ow://" + World, true, &world), std::string("ok"), "a world's own address");
    t.Eq(human.reading.form, std::string("human"), "human form");
    t.Eq(moment.reading.moment.value_or(-1), 12, "moment");
    t.Ok(world.reading.IsWorld(), "a world's own address reads as one");
}

// Unity: RefusedLink_AnswersTheProfilesRefusal_AndYieldsNothing; Godot: test_a_refused_link_answers_the_profiles_refusal_and_yields_nothing.
OW_TEST(link_a_refused_link_answers_the_profiles_refusal_and_yields_nothing) {
    const std::pair<std::string, std::string> cases[] = {
        {"ow://" + World + "/Character/" + Element, "uppercase"},
        {"ow://" + World + "/dragon/" + Element, "unknown_type"},
        {"onlyworlds://" + World, "not_an_address"},
        {"GET / HTTP/1.1", "not_an_address"},
    };
    for (const auto& c : cases) {
        OWLinkHeard heard;
        t.Eq(RoundTrip(c.first, true, &heard), "refused " + c.second, c.first);
        t.Ok(!heard.ok, c.first + ": nothing to hand on");
        t.Eq(heard.refusal, c.second, c.first + ": the profile's word");
    }
}

// Unity: LinePastTheCap_IsRefused; Godot: test_a_line_past_the_cap_is_refused.
OW_TEST(link_a_line_past_the_cap_is_refused) {
    OWLinkHeard heard;
    t.Eq(RoundTrip(Link + "?lens=" + std::string(OWLink::MaxLineBytes, 'a'), true, &heard),
         std::string("refused too_long"), "answer");
    t.Ok(!heard.ok, "nothing to hand on");
}

// Unity: LineAtTheCap_IsRead_NotRefusedForItsLength; Godot: test_a_line_at_the_cap_is_read_not_refused_for_its_length.
OW_TEST(link_a_line_at_the_cap_is_read_not_refused_for_its_length) {
    t.Eq(RoundTrip(std::string(4096, 'a')), std::string("refused not_an_address"),
         "a line of exactly the cap is read and refused by the profile, not for its length");
    t.Eq(RoundTrip(std::string(4097, 'a')), std::string("refused too_long"), "one byte past the cap");
    t.Eq(AnswerTo(std::string(4096, 'a') + "\r\n"), std::string("refused not_an_address\n"),
         "the cap, then \\r\\n: the ending is not counted");
    t.Eq(AnswerTo(std::string(4097, 'a') + "\r\n"), std::string("refused too_long\n"), "one past the cap, then \\r\\n");
}

// Unity: CrLfEnding_IsTheSameLine; Godot: test_a_crlf_ending_is_the_same_line.
OW_TEST(link_a_crlf_ending_is_the_same_line) {
    OWLinkLineReader reader = Read(Link + "\r\n");
    t.Ok(reader.HasLine(), "a line");
    t.Eq(reader.Line(), Link, "its ending stripped");
    t.Eq(AnswerTo(Link + "\r\n"), std::string("ok\n"), "answer");
}

// Unity: SilentSender_IsAnsweredNoLine_AfterTheTimeout; Godot: test_a_silent_sender_is_answered_no_line_after_the_timeout.
// The clock is the plugin's: here, the time running out on a reader that has nothing.
OW_TEST(link_a_silent_sender_is_answered_no_line_at_the_timeout) {
    OWLinkLineReader reader;
    t.Ok(!reader.Done(), "nothing yet is not done");
    reader.Expire();
    t.Ok(reader.Done(), "done at the timeout");
    t.Eq(reader.Refusal(), std::string("no_line"), "refusal");
    t.Eq(OWLink::AnswerLine(OWLink::Hear(reader), true), std::string("refused no_line\n"), "answer");
}

// Godot: test_a_line_with_no_newline_is_answered_no_line_after_the_timeout, under Unity's rule: a part of a line when
// the time runs out is no line (OWLinkListener.cs ReadLine, the timeout before any close).
OW_TEST(link_a_partial_line_at_the_timeout_is_no_line) {
    OWLinkLineReader reader = Read(Link);
    t.Ok(!reader.Done(), "a line with no ending waits");
    reader.Expire();
    t.Eq(reader.Refusal(), std::string("no_line"), "refusal");
    t.Eq(reader.Line(), std::string(""), "no line");
}

// Unity: SenderThatClosesAtOnce_IsAnsweredNoLine.
OW_TEST(link_a_sender_that_closes_at_once_is_answered_no_line) {
    t.Eq(AnswerTo("", true), std::string("refused no_line\n"), "answer");
}

// Unity: SenderThatClosesWithoutANewline_StillDeliversTheLine. (Godot's listener cannot see a close and parts here.)
OW_TEST(link_a_sender_that_closes_without_a_newline_still_delivers_the_line) {
    OWLinkLineReader reader = Read(Link, true);
    t.Ok(reader.HasLine(), "what came is the line");
    t.Eq(reader.Line(), Link, "line");
    t.Eq(AnswerTo(Link, true), std::string("ok\n"), "answer");
}

// Unity strips a "\r" before a close as before a "\n" (ReadLine strips the last "\r" of every ended line), and counts
// the cap after it.
OW_TEST(link_a_cr_before_a_close_is_stripped_too) {
    t.Eq(Read(Link + "\r", true).Line(), Link, "the \\r before the close");
    t.Eq(Read(std::string(4096, 'a') + "\r", true).Line(), std::string(4096, 'a'), "the cap, then \\r, then the close");
    t.Eq(Read(std::string(4097, 'a'), true).Refusal(), std::string("too_long"), "one past the cap, then the close");
}

// Unity: DispatchThatRefuses_IsAnsweredNoReceiver_AndNothingRuns, DispatchThatThrows_IsAnsweredNoReceiver and
// DispatchThatThrows_IsStillAnsweredNoReceiver_InTheTextForm; Godot's three dispatch tests. Whether the game took it
// (a dispatch that declines, throws or answers anything but true) is the plugin's; the answer to "not taken" is here.
OW_TEST(link_an_address_the_game_did_not_take_is_answered_no_receiver) {
    OWLinkHeard heard;
    t.Eq(RoundTrip(Link, false, &heard), std::string("refused no_receiver"), "answer");
    t.Ok(heard.ok, "the address was read");
    t.Eq(OWLink::AnswerLine(heard, true), std::string("ok\n"), "the same line, taken");
}

// Unity: TheLineAsReceived_ArrivesBesideItsReading; Godot: test_the_line_as_received_arrives_beside_its_reading.
OW_TEST(link_the_line_as_received_arrives_beside_its_reading) {
    // A site address by slug: its reading cannot be written back as an address, so the line is the only copy.
    const std::string site = "https://www.onlyworlds.com/w/old-harbour/character/" + Element;
    OWLinkHeard by_slug = OWLink::Hear(Read(site + "\r\n"));
    t.Ok(by_slug.ok, "read");
    t.Eq(by_slug.line, site, "the line as sent, its ending stripped");
    t.Ok(by_slug.reading.world_is_slug, "a world by slug");
    OWLinkHeard by_id = OWLink::Hear(Read(Link + "\n"));
    t.Eq(by_id.line, Link, "the line as sent");
    t.Eq(by_id.reading.world.value_or(""), World, "world");
}

// Unity: TrySend_NeverSendsALineBreak_OrToNoPort (the port is the plugin's); Godot: test_try_send_never_sends_a_line_break_or_to_no_port.
OW_TEST(link_a_link_with_a_line_break_is_never_sent) {
    t.Ok(!OWLink::RequestLine(Link + "\nGET / HTTP/1.1"), "a \\n");
    t.Ok(!OWLink::RequestLine(Link + "\r"), "a \\r");
    t.Ok(!OWLink::RequestLine("\r\n"), "only a line break");
    t.Eq(OWLink::RequestLine(Link).value_or(""), Link + "\n", "the link and its \\n");
    t.Eq(OWLink::RequestLine("").value_or("none"), std::string("\n"), "an empty link is a line, which the profile refuses");
}

// Godot: test_a_line_past_the_cap_followed_by_more_still_hears_its_answer. The listener's drain of what is still in
// flight is the plugin's; the reader is done at the cap and takes nothing past it.
OW_TEST(link_a_line_past_the_cap_followed_by_more_is_done_at_the_cap) {
    OWLinkLineReader reader;
    const std::string bytes = std::string(5000, 'a') + "\n" + std::string(60000, 'b');
    t.Eq(reader.Feed(bytes), size_t(4098), "the reader takes the cap and \\r\\n, no more");
    t.Ok(reader.Done(), "done");
    t.Eq(reader.Refusal(), std::string("too_long"), "refusal");
    t.Eq(reader.Feed("more"), size_t(0), "nothing taken once done");
    t.Eq(reader.Wants(), size_t(0), "wants nothing once done");
}

// The plugin's reads come in pieces: one byte at a time is the same line.
OW_TEST(link_a_line_fed_a_byte_at_a_time_is_the_same_line) {
    OWLinkLineReader reader;
    const std::string bytes = Link + "\r\n";
    size_t taken = 0;
    for (char c : bytes) taken += reader.Feed(std::string(1, c));
    t.Eq(taken, bytes.size(), "every byte taken");
    t.Ok(reader.HasLine(), "a line");
    t.Eq(reader.Line(), Link, "line");
}

// One connection carries one line (Unity: ConnectionsInTurn_EachYieldTheirOwn is the listener's; this is its reader's
// half): the bytes after the "\n" are not taken, and the reader is done.
OW_TEST(link_bytes_after_the_newline_are_not_taken) {
    OWLinkLineReader reader;
    const std::string bytes = Link + "\n" + "ow://" + World + "\n";
    t.Eq(reader.Feed(bytes), Link.size() + 1, "taken up to the \\n");
    t.Eq(reader.Line(), Link, "the first line only");
    reader.Close();
    reader.Expire();
    t.Ok(reader.HasLine(), "a close or a timeout after the line changes nothing");
    t.Eq(OWLink::AnswerLine(OWLink::Hear(reader), true), std::string("ok\n"), "answer");
}

// An empty line is a line, and the profile refuses it.
OW_TEST(link_an_empty_line_is_read_and_refused_by_the_profile) {
    OWLinkHeard heard = OWLink::Hear(Read("\n"));
    t.Ok(!heard.ok, "refused");
    t.Eq(heard.refusal, OWAddress::Parse("").reason, "the profile's word for an empty string");
    t.Ok(heard.refusal != "no_line" && !heard.refusal.empty(), "a line, not no_line");
}

// A UTF-8 byte order mark before the link: the Unity SDK decodes it as U+FEFF, which is no white space, so the profile
// refuses the line; the core reads the same bytes the same way. (Godot's decoder drops it and takes the link.)
OW_TEST(link_a_byte_order_mark_before_the_link_is_refused) {
    t.Eq(AnswerTo("\xEF\xBB\xBF" + Link + "\n"), std::string("refused not_an_address\n"), "answer");
    t.Eq(AnswerTo("\xFF" + Link + "\n"), std::string("refused not_an_address\n"), "a byte no UTF-8 holds");
}

OW_TEST(link_wants_counts_down_to_the_cap_and_is_zero_once_done) {
    OWLinkLineReader reader;
    t.Eq(reader.Wants(), size_t(4098), "the cap and \\r\\n");
    reader.Feed("abc");
    t.Eq(reader.Wants(), size_t(4095), "less what came");
    t.Eq(reader.Feed(std::string(5000, 'a')), size_t(4095), "no more than it wants");
    t.Eq(reader.Wants(), size_t(0), "done at the cap");
    t.Eq(reader.Refusal(), std::string("too_long"), "refusal");
}

OW_TEST(link_a_reader_not_done_has_nothing_to_answer) {
    OWLinkHeard heard = OWLink::Hear(Read(Link));
    t.Ok(!heard.ok, "not an address yet");
    t.Eq(heard.refusal, std::string(""), "no refusal yet");
    t.Eq(OWLink::AnswerLine(heard, true), std::string(""), "nothing to send");
}

// Unity's TrySend and Godot's try_send read the answer the same way, up to its first "\n" in 256 bytes. Unity strips
// every "\r" at its end (TrimEnd), Godot one; the core follows Unity.
OW_TEST(link_the_answer_reader_reads_one_line_within_256_bytes) {
    t.Eq(OWLink::ReadAnswer("ok\n").value_or("none"), std::string("ok"), "ok");
    t.Eq(OWLink::ReadAnswer("refused unknown_type\r\n").value_or("none"), std::string("refused unknown_type"), "\\r\\n");
    t.Eq(OWLink::ReadAnswer("ok\r\r\n").value_or("none"), std::string("ok"), "every \\r at its end");
    t.Eq(OWLink::ReadAnswer("ok\nrefused no_line\n").value_or("none"), std::string("ok"), "the first line");
    t.Ok(!OWLink::ReadAnswer("ok"), "no \\n is no answer");
    t.Ok(!OWLink::ReadAnswer(""), "nothing is no answer");
    t.Eq(OWLink::ReadAnswer(std::string(255, 'a') + "\n").value_or("none"), std::string(255, 'a'), "a \\n at byte 256");
    t.Ok(!OWLink::ReadAnswer(std::string(256, 'a') + "\n"), "a \\n past 256 bytes is not read");
}

// The words and numbers are the Unity SDK's (OWLinkRefusal, OWLinkListener) and the Godot SDK's, letter for letter: a
// sender reads them across engines.
OW_TEST(link_the_words_are_the_other_sdks) {
    t.Eq(std::string(OWLink::Accepted), std::string("ok"), "Accepted");
    t.Eq(std::string(OWLink::RefusedPrefix), std::string("refused "), "RefusedPrefix");
    t.Eq(std::string(OWLinkRefusal::TooLong), std::string("too_long"), "TooLong");
    t.Eq(std::string(OWLinkRefusal::NoLine), std::string("no_line"), "NoLine");
    t.Eq(std::string(OWLinkRefusal::NoReceiver), std::string("no_receiver"), "NoReceiver");
    t.Eq(std::string(OWLinkRefusal::PortTaken), std::string("port_taken"), "PortTaken");
    t.Eq(std::string(OWLinkRefusal::BadPort), std::string("bad_port"), "BadPort");
    t.Eq(std::string(OWLinkRefusal::Running), std::string("running"), "Running");
    t.Eq(std::string(OWLinkRefusal::Unavailable), std::string("unavailable"), "Unavailable");
    t.Eq(OWLink::MaxLineBytes, size_t(4096), "MaxLineBytes");
    t.Eq(OWLink::DefaultTimeoutMs, 2000, "DefaultTimeoutMs");
    t.Eq(OWLink::MaxAnswerBytes, size_t(256), "MaxAnswerBytes");
}
