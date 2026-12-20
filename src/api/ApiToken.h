#pragma once

// The API's access token (docs/API.md, "Security"): eight characters a person types on a keyboard, so no look-alikes (no 0 O 1 I L), random from
// /dev/urandom, new at every switch-on. Compared in constant time, ignoring case, spaces and hyphens.

#include <string>

namespace api {

constexpr int kTokenLength = 8;
constexpr const char *kTokenAlphabet = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";   // 31 characters

// A new random token; empty when the system has no randomness (the caller then does not switch the API on).
std::string makeToken();
// Upper case, without spaces and hyphens: the form that is stored and compared.
std::string normalizeToken(const std::string &text);
// Eight characters of the alphabet, after normalising.
bool validToken(const std::string &text);
// `given` is what a client sent. Constant time in the length of the stored token.
bool tokenMatches(const std::string &stored, const std::string &given);
// "K7M29QXA" -> "K7M2 9QXA", as the Settings row shows it.
std::string groupedToken(const std::string &token);

}  // namespace api
