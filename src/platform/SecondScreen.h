#pragma once
// A screen of its own for the table's dot display: the display and the score board drawn on a
// second monitor, or the second panel of a dual-screen handheld, while the table fills the first.
#include <SDL3/SDL.h>

#include <memory>

#include "gfx/DotBoard.h"

namespace encore {

class Renderer;
class Window;

/// Where the boards are shown. Behind this, one way of reaching a second screen (an SDL window on
/// another display) can be replaced by another where a system hands one over differently (the
/// AYN Thor's Game Mode, where the second panel is leased or on a session of its own); the
/// boards are plain grids of dots, cheap to send anywhere.
class DotScreen {
 public:
  virtual ~DotScreen() = default;
  /// Draws and shows the two boards: the display flat (flatBoard), the numbers upright.
  virtual void show(const DotBoard& display, const DotBoard& numbers) = 0;
  /// The window's id, if there is one, so that its events are told from the main window's.
  virtual SDL_WindowID windowId() const { return 0; }
  /// The display it is on, if it is on one (a panel leased from the system is on none).
  virtual SDL_DisplayID display() const { return 0; }
  /// False once the system has taken the screen back or it has failed: to be closed.
  virtual bool alive() { return true; }
};

/// A display other than the one `main` is on, or 0 where there is none.
SDL_DisplayID otherDisplay(const Window& main);

/// A panel the system leases out (drm-lease: the AYN Thor's second panel in Game Mode, where the
/// game's window is on the first and SDL sees one display), set up and drawn on directly. Null,
/// and quiet, where there is no such panel or this build has no lease support.
std::unique_ptr<DotScreen> openLeasedDotScreen();
/// Whether it could be worth trying: this build has the lease and the session is a Wayland one.
bool leaseMayBeOffered();

/// A borderless window over that display, drawn with `main`'s context (so with `renderer`'s
/// shaders and textures as they are). Null, with the reason in the log, if it cannot be made.
std::unique_ptr<DotScreen> openDotScreen(Window& main, Renderer& renderer, SDL_DisplayID display);

}  // namespace encore
