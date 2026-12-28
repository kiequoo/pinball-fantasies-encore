#include "game/Online.h"

#include <cstdlib>

namespace encore {

std::string siteBase() {
  std::string base = "https://kiequoo.github.io/pinball-mirage-anthology-art";
  if (const char* a = std::getenv("ENCORE_SITE")) base = a;
  while (!base.empty() && base.back() == '/') base.pop_back();
  return base;
}

}  // namespace encore
