#pragma once
// The line protocol of an address link handed to a running game: a link clicked outside it (in a browser, in a note)
// reaches it through a small forwarder the operating system runs, which connects to a listener on 127.0.0.1 and sends
// the link as one line. The Unity SDK's OWLinkListener is the reference; the Godot SDK's OWLinkListener speaks the same.
//
//   sender    the link as UTF-8, then "\n" (at most MaxLineBytes before it)
//   listener  "ok\n" when it read an address and handed it on, else "refused <reason>\n"; then it closes
//
// The reason is one of the address profile's refusals (OWAddress::Refusals: a line that is no address, such as the
// "GET / HTTP/1.1" a web page sends, goes no further) or one of OWLinkRefusal's. A link can only deliver an address: no
// other verb, no file, no process. A game treats it as untrusted input, as it treats a typed one.
//
// This is the protocol alone, with no socket: a connection's bytes in, its line or its refusal out, and the answer
// line. The listener that binds the port, keeps the time and hands the address to the game is the plugin's.

#include "OWAddress.h"
#include "OWApi.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace OnlyWorlds {

// The listener's own refusals, beside the address profile's. A line is answered with one of the first three or one of
// the profile's; a start of a listener is refused with one of the last four.
namespace OWLinkRefusal {
extern OW_API const char* const TooLong;     // "too_long": the line ran past OWLink::MaxLineBytes
extern OW_API const char* const NoLine;      // "no_line": no line before the timeout, or the sender closed with none
extern OW_API const char* const NoReceiver;  // "no_receiver": the address was read, but nothing could take it now
extern OW_API const char* const PortTaken;   // "port_taken": another listener or process holds the port, or it is reserved
extern OW_API const char* const BadPort;     // "bad_port": the port is not 0 to 65535
extern OW_API const char* const Running;     // "running": this listener is already running
extern OW_API const char* const Unavailable;  // "unavailable": no sockets here, or the socket failed otherwise
}  // namespace OWLinkRefusal

// One connection's line, read from its bytes as they arrive, in pieces of any size. Feed it what came, at most Wants()
// bytes; tell it when the sender closed (Close) or the time ran out (Expire). Once Done, it holds the line, its ending
// stripped, or a refusal: too_long (more than MaxLineBytes before the ending) or no_line.
//
// A line ends at its "\n", one "\r" before it stripped, and the bytes after it are not taken. A sender that closes
// without a "\n" has sent its line in what came, as with the Unity SDK (Godot's listener cannot see a close and answers
// no_line). The reader never takes more than MaxLineBytes + 2 bytes (the line, then "\r\n"): with that many and no
// "\n", it is done with too_long.
class OW_API OWLinkLineReader {
public:
    // Takes the bytes that arrived, up to Wants() of them, and stops after a "\n". Returns how many it took: the rest
    // is not the line. Nothing is taken once Done.
    size_t Feed(std::string_view bytes);
    // The sender closed its side: what came is the line, when anything came; no_line when nothing did.
    void Close();
    // The time is up: no_line, unless the reader is already done.
    void Expire();

    // How many more bytes it may take: read no more than this from the connection. 0 once Done.
    size_t Wants() const;
    bool Done() const { return done_; }
    // Done with a whole line (Line), not with a refusal (Refusal).
    bool HasLine() const { return done_ && refusal_.empty(); }
    // The line as received, its ending stripped, as UTF-8 bytes (never decoded); "" until HasLine.
    const std::string& Line() const { return line_; }
    // too_long or no_line once Done without a line; "" otherwise.
    const std::string& Refusal() const { return refusal_; }

private:
    void End();

    std::string got_;
    std::string line_;
    std::string refusal_;
    bool done_ = false;
};

// What a connection's line comes to before anything is handed on: the address read from it by the profile's own reader
// (OWAddress::Parse), or the word that refuses it.
struct OWLinkHeard {
    bool ok = false;          // an address to hand on: answer AnswerLine(heard, taken) once the game took it or not
    std::string refusal;      // when not ok: too_long, no_line or a profile word; "" while the reader is not done
    OWAddressReading reading;  // when ok
    // When ok: the line as received, its ending stripped. Keep it beside the reading when the reading cannot be written
    // back (a site address that names its world by slug): it is what a paste of the link would carry.
    std::string line;
};

namespace OWLink {

// The longest line a listener reads, in bytes, without its line ending.
constexpr size_t MaxLineBytes = 4096;
// How long one connection may take to deliver its line, and a sender to hear its answer, in milliseconds.
constexpr int DefaultTimeoutMs = 2000;
// The most bytes a sender reads for its answer line.
constexpr size_t MaxAnswerBytes = 256;

extern OW_API const char* const Accepted;       // "ok": the answer to a line whose address was handed on
extern OW_API const char* const RefusedPrefix;  // "refused ": any other answer, then its reason

// What a sender writes: the link and "\n". Nothing for a link that holds a "\n" or a "\r", which is never sent (it
// would end the line early, or carry a second one).
OW_API std::optional<std::string> RequestLine(std::string_view link);

// The reader's line read by the address profile, or its refusal. A reader not yet done is heard as not ok with no
// refusal: nothing to answer yet.
OW_API OWLinkHeard Hear(const OWLinkLineReader& reader);

// The line a listener answers, its "\n" included: for a heard address, "ok\n" when the game took it (`taken`) and
// "refused no_receiver\n" when not, so the sender can try another port; for a refused line, "refused <reason>\n" (and
// `taken` is not read); "" while there is nothing to answer.
OW_API std::string AnswerLine(const OWLinkHeard& heard, bool taken);

// What a sender reads back from the bytes it got: the text before the first "\n" within MaxAnswerBytes, every "\r"
// at its end stripped ("ok", "refused unknown_type"); nothing when no "\n" came in them.
OW_API std::optional<std::string> ReadAnswer(std::string_view bytes);

}  // namespace OWLink
}  // namespace OnlyWorlds
