#pragma once
// The server the game fetches from: the HD pictures, the game's files, and the newest release.
// Nothing is ever sent to it.
#include <string>

namespace encore {

/// The server; ENCORE_API points the game at another, to try one locally.
std::string onlineApi();

}  // namespace encore
