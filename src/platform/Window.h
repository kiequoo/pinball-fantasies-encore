#pragma once
#include <SDL3/SDL.h>

#include <string>
#include <vector>

#include "game/DisplaySetting.h"

namespace encore {

/// SDL3 window with an OpenGL 4.1 core context.
class Window {
 public:
  Window() = default;
  ~Window();
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;

  bool create(const std::string& title, int width, int height);
  void swap();
  /// Fullscreen on or off (F11): borderless over the desktop, as it was last left unless it was in a window.
  void setFullscreen(bool on);
  /// Windowed (at `size`, centred, if it is given), borderless over the whole desktop, or in the
  /// screen mode nearest `size` (exclusive fullscreen). The mode that is wanted but cannot be had
  /// falls back to borderless; what came of it is `mode()`.
  void setDisplay(DisplayMode mode, Size size = {});
  DisplayMode mode() const { return mode_; }
  bool fullscreen() const { return fullscreen_; }
  /// The screen modes of the window's display, as sizes in pixels, the largest first, and the desktop's own.
  std::vector<Size> fullscreenSizes() const;
  Size desktopSize() const;
  /// The window's size in pixels as it is now.
  Size pixelSize() const;
  /// While a ball is in play the keys go to the game, in a window too (see setFullscreen).
  void setPlaying(bool on);
  /// The pointer out of the way over the game (nothing in it is played with the mouse), or back.
  void hidePointer(bool hide);
  void drawableSize(int& w, int& h) const;
  SDL_Window* handle() const { return window_; }
  SDL_GLContext context() const { return context_; }
  /// This window's context made current again, and its swap interval put back (another window of
  /// the same context may have set its own).
  void makeCurrent();

 private:
  SDL_Window* window_ = nullptr;
  SDL_GLContext context_ = nullptr;
  bool fullscreen_ = false;
  DisplayMode mode_ = DisplayMode::Windowed;
  bool playing_ = false;
  int interval_ = 1;  ///< the swap interval it was given
};

}  // namespace encore
