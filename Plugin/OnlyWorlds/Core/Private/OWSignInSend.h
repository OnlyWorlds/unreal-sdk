#pragma once
// The sign-in's one request of its own, kept private: OWClient.cpp makes it through the client's one request builder,
// OWSignIn.cpp reads its answer. No public name.

#include "OWJoin.h"
#include "OWTransport.h"

#include <functional>
#include <string>

namespace OnlyWorlds {

// POST /auth/token with `body` (the five keys), no credential, through `where`'s transport and API root. `done` gets the
// transport's answer as it came: a failure is status 0 or a `failure` set.
void SignInExchange(const OWJoinConfig& where, std::string body, std::function<void(OWResponse)> done);

}  // namespace OnlyWorlds
