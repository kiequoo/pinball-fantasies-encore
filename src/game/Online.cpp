#include "game/Online.h"

#include <cstdlib>

namespace encore {

std::string onlineApi() {
  if (const char* a = std::getenv("ENCORE_API")) return a;
  return "https://thebestpinball.com";
}

}  // namespace encore
