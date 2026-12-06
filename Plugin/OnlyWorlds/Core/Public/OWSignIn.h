#pragma once
// Sign in with OnlyWorlds: OAuth 2.1's authorization code with PKCE (S256) for a public client, in two layers.
//
// The games' sign-in (BeginForGame, and the plugin's UOWClientSignIn on Blueprints, which does the whole flow): every
// game made with this SDK signs in through one entry of onlyworlds.com, GamesClientId, whose return is a listener of
// the game's own on http://127.0.0.1:<port>/signin/callback. The person presses Continue on onlyworlds.com, on a page
// that says it cannot tell which game is asking, and the game gets an account token (ow_a_) that reads the person's
// worlds and nothing else (the list of worlds, their elements, search, metadata, a world, what changed in it, and its
// own revoke), for 30 days, with no refresh: when it ends, the game offers the sign-in again. The answer's scope must be
// world:read, or the sign-in fails not_read_only and the token is not handed out.
//
// Layer A (Begin, Complete), for a tool with an entry of its own (an https return, or a loopback one): the two calls the
// Unity and TypeScript SDKs have, with the tool's own client id. Begin sends nothing; Complete trades the code once.
//
// The SDK keeps no token: the caller does. A game keeps the token, its id and its end together between runs, and
// revokes it on sign-out (OWClient::RevokeAccountToken), or tokens named "A game" pile up on the person's account page.
// No token or verifier is ever in an error, a printed form or a log here.

#include "OWApi.h"
#include "OWJoin.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace OnlyWorlds {

// Why a sign-in ended without a token: OWSignInError::reason's words (the Unity SDK's OWSignInReason, and the games'
// sign-in's own five).
namespace OWSignInReason {
// The person pressed Cancel on onlyworlds.com: nothing was shared.
inline constexpr const char* Cancelled = "cancelled";
// The games' sign-in waited its whole timeout for the return.
inline constexpr const char* TimedOut = "timed_out";
// The game stopped the sign-in.
inline constexpr const char* Stopped = "stopped";
// The game cannot listen for the return here: no sockets, or the port asked for is taken.
inline constexpr const char* NoListener = "no_listener";
// No browser could be opened, and the game gave nobody the address to open by hand.
inline constexpr const char* NoBrowser = "no_browser";
// OnlyWorlds answered a games' sign-in with a token that is not read-only: the game did not take it.
inline constexpr const char* NotReadOnly = "not_read_only";
// The server's 400: the code was used, expired, or made for another tool. Start again.
inline constexpr const char* InvalidGrant = "invalid_grant";
// Too many sign-ins from this address: OWSignInError::retry_after when the server sent it.
inline constexpr const char* RateLimited = "rate_limited";
// OnlyWorlds was not reached.
inline constexpr const char* Offline = "offline";
// No sign-in is pending, or the return reached another page than the one the sign-in began with.
inline constexpr const char* StateMismatch = "state_mismatch";
// Anything else, a caller's mistake included; the message says what.
inline constexpr const char* Failed = "failed";
}  // namespace OWSignInReason

// Fills `size` bytes and answers true, or answers false. The sign-in draws its state and verifier from the platform's
// cryptographic generator; a source given here replaces it, for tests only.
using OWRandomSource = std::function<bool(uint8_t* out, size_t size)>;

// Whether Complete checks that the answer is read-only (the games' sign-in) or takes it as it comes (layer A).
enum class OWSignInPolicy : uint8_t { Plain, GamesReadOnly };

// A sign-in begun and not yet completed: what Complete needs. The verifier is the secret half of PKCE: keep the whole
// record in memory, never in a file or a log; ToString leaves it out.
struct OW_API OWSignInBegun {
    std::string url;           // the authorize URL to open in the person's browser
    std::string state;
    std::string client_id;
    std::string redirect_uri;  // the return address, exactly as sent
    std::string verifier;
    std::optional<std::string> scope;  // the scope asked, or absent
    OWSignInPolicy policy = OWSignInPolicy::Plain;
    // True until a return carrying this sign-in's state reached Complete: one exchange per sign-in.
    bool pending = true;

    // "OWSignInBegun(<client_id>, <redirect_uri>, pending)": no state, no verifier.
    std::string ToString() const;
};

// Who signed in, from the exchange's answer.
struct OWSignInAccount {
    std::string id;
    std::string username;  // the name to greet them by; the profile route is not open to a game's token
};

// A sign-in's token and who it belongs to.
struct OW_API OWSignInResult {
    // The ow_a_ account token, shown once: send it as a Bearer (OWClientConfig::api_key) with a world to read it.
    std::string token;
    // Its id, for its own revoke on sign-out (OWClient::RevokeAccountToken); absent when the server sent none.
    std::optional<std::string> token_id;
    std::string token_type;  // "bearer"
    // When it stops working, ISO 8601 as served (the server writes microseconds and an offset); absent for a token with no
    // end (not one of the games' entry, whose tokens end 720 hours after the exchange).
    std::optional<std::string> expires_at;
    // expires_at as whole seconds since 1970, UTC; absent when there is none or it cannot be read.
    std::optional<int64_t> expires_at_unix;
    OWSignInAccount account;
    // "world:read" when the answer says the token is read-only, else absent.
    std::optional<std::string> scope;

    // True when the token has an end and `now_unix` is at or past it: offer the sign-in, do not send. No margin is
    // built in: pass now plus your own. False for a token with no end.
    bool IsExpired(int64_t now_unix) const;
    // "OWSignInResult(<username>, until <expires_at>)": never the token, nor any part of it.
    std::string ToString() const;
};

// Why a sign-in has no token. No token, code or verifier is ever in it.
struct OW_API OWSignInError {
    std::string reason;   // one of OWSignInReason's words
    std::string message;  // what to tell the person, the server's words when they hold no secret
    int status = 0;       // the server's HTTP status, 0 when none came
    std::string code;     // the server's code, or ""
    std::string param;    // the field the server named, or ""
    std::optional<int32_t> retry_after;  // seconds, on rate_limited when the server sent Retry-After

    // "OnlyWorlds sign-in <reason>: <message>".
    std::string ToString() const;
};

// A sign-in's answer: `value` when `error` is absent. It carries no raw answer, since the exchange's body is the token.
struct OWSignInReply {
    OWSignInResult value;
    std::optional<OWSignInError> error;

    bool Ok() const { return !error.has_value(); }
};

using OWSignInHandler = std::function<void(OWSignInReply)>;

// A begin's answer: the pending sign-in, or why none (nothing was sent either way).
struct OWSignInStart {
    OWSignInBegun value;
    std::optional<OWSignInError> error;

    bool Ok() const { return !error.has_value(); }
};

// What a listener does with one request head (OWSignIn::ReadReturn).
struct OWReturnVerdict {
    // True for the sign-in's return: a GET of the return path, Host 127.0.0.1:<port>, this sign-in's state, and a code
    // or an error. Anything else is answered 404 and the wait goes on.
    bool right = false;
    // With `right`: no code came (the server's Cancel), so the cancelled page is served.
    bool cancelled = false;
    // With `right`: the address the return reached, http://127.0.0.1:<port><path>?<query>, for Complete.
    std::string url;
};

namespace OWSignIn {

// The games' entry on onlyworlds.com, and its return path on the game's own listener.
inline constexpr const char* GamesClientId = "worlds-only-games";
inline constexpr const char* GamesReturnPath = "/signin/callback";
// The scope of a read-only sign-in.
inline constexpr const char* ReadScope = "world:read";
// The listener's limits: a request head at most this many bytes and milliseconds, this many connections served at once.
inline constexpr size_t MaxHeadBytes = 8192;
inline constexpr int HeadTimeoutMs = 10000;
inline constexpr int MaxConnections = 16;
// How long the games' sign-in waits for the return by default, and the bounds it accepts, in seconds.
inline constexpr int DefaultTimeoutSeconds = 300;
inline constexpr int MinTimeoutSeconds = 1;
inline constexpr int MaxTimeoutSeconds = 1800;

// Layer A: the authorize URL on base_url's site (its scheme and host; "" for onlyworlds.com) and the pending sign-in,
// sending nothing. A fresh state and verifier, 32 random bytes each as base64url, the challenge the verifier's S256;
// the URL carries client_id, redirect_uri, state, code_challenge and code_challenge_method=S256 in that order, then
// scope when one is asked, written as a browser's URLSearchParams writes them. Refused (reason failed): an empty client
// id, a scope other than world:read, a return address the server cannot match (an https page, a loopback 127.0.0.1 or [::1]
// with its port, or a custom scheme; never localhost), a random source that fails. Mirrors the Unity SDK's
// SignInWithOnlyWorlds.
OW_API OWSignInStart Begin(const std::string& client_id, const std::string& redirect_uri,
                           const std::optional<std::string>& scope = std::nullopt, const std::string& base_url = "",
                           const OWRandomSource& random = {});

// The games' sign-in's begin, for a listener bound on 127.0.0.1:`port`: GamesClientId, the return
// http://127.0.0.1:<port>/signin/callback, scope world:read always, and the policy that makes Complete refuse an answer
// that is not read-only. Refused: a port outside 1 to 65535, a random source that fails.
OW_API OWSignInStart BeginForGame(int port, const std::string& base_url = "", const OWRandomSource& random = {});

// Layer A's second half: the return `url` checked against the pending sign-in (its state, then its page exactly), the server's
// Cancel read as cancelled, then one POST <base>/auth/token with Content-Type alone and the body {grant_type, code,
// code_verifier, client_id, redirect_uri}. A return with another state leaves the sign-in pending; once the state
// matches it is spent whatever follows. On a games' sign-in, an answer whose scope is not world:read sends the token's
// own revoke (when the server named its id) without waiting for it, and answers not_read_only. `done` is called once, before
// Complete returns when nothing is sent. Mirrors the Unity SDK's CompleteSignInAsync.
OW_API void Complete(OWSignInBegun& pending, const std::string& url, const OWJoinConfig& where, OWSignInHandler done);

// The end of a request head ("\r\n\r\n") in the bytes read so far, counting its four bytes, or absent.
OW_API std::optional<size_t> HeadEnd(std::string_view bytes);

// A listener's judgement of one request head (the bytes up to and with its blank line): the sign-in's return, or not
// (OWReturnVerdict). With an empty `expected_state` nothing is the return.
OW_API OWReturnVerdict ReadReturn(std::string_view head, int port, std::string_view path,
                                  std::string_view expected_state);

// The whole answer a listener sends to the return, headers and page: 200, text/html, no-store, no-referrer, close. The
// page says the browser tab may close (cancelled: that nothing was shared); it says nothing of success, which the game
// says.
OW_API std::string ReturnPage(bool cancelled);
// The whole answer to every other request: 404, no body, no-store, close.
OW_API std::string NotFoundAnswer();

// PKCE's S256 challenge of a verifier: base64url of its SHA-256, no padding.
OW_API std::string PkceChallenge(std::string_view verifier);
// base64url with no padding.
OW_API std::string Base64Url(const uint8_t* data, size_t size);

}  // namespace OWSignIn
}  // namespace OnlyWorlds
