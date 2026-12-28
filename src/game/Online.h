#pragma once
// The site the game fetches from: the remastered pictures and the newest release. A static
// site; nothing is ever sent to it.
#include <string>

namespace encore {

/// The site's address, without a trailing slash; ENCORE_SITE points the game at another, to
/// try one locally.
std::string siteBase();

}  // namespace encore
