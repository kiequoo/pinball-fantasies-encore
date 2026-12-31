// The protocol's code, made by wayland-scanner from the XML at build time (see CMakeLists.txt): the
// fake compositor's side of the lease, independent of the tables the game writes by hand.
// (the header first, so that the tables get the external linkage it declares, as C code would have)
#include <wayland-server.h>

#include "drm-lease-v1-server-protocol.h"
#pragma GCC diagnostic ignored "-Wattributes"
#include "drm-lease-v1-protocol.c"
