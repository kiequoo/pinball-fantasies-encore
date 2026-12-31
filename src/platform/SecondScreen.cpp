#include "platform/SecondScreen.h"

#include <string>

#include "core/Log.h"
#include "gfx/Gl.h"
#include "gfx/Renderer.h"
#include "platform/Window.h"

namespace encore {

namespace {

class SdlDotScreen final : public DotScreen {
 public:
  SdlDotScreen(Window& main, Renderer& renderer, SDL_Window* window, SDL_DisplayID display)
      : main_(main), renderer_(renderer), window_(window), display_(display) {}
  ~SdlDotScreen() override {
    // (the context is the main window's, which is current again by the time the window is gone)
    main_.makeCurrent();
    SDL_DestroyWindow(window_);
  }
  SdlDotScreen(const SdlDotScreen&) = delete;
  SdlDotScreen& operator=(const SdlDotScreen&) = delete;

  void show(const DotBoard& display, const DotBoard& numbers) override {
    if (!SDL_GL_MakeCurrent(window_, main_.context())) return;
    // (this window must not wait for the screen's refresh as well as the main one: two waits a frame would halve the game)
    SDL_GL_SetSwapInterval(0);
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    renderer_.drawBoardsOnly(display, numbers, w, h);
    SDL_GL_SwapWindow(window_);
    main_.makeCurrent();
  }

  SDL_WindowID windowId() const override { return SDL_GetWindowID(window_); }
  SDL_DisplayID display() const override { return display_; }

 private:
  Window& main_;
  Renderer& renderer_;
  SDL_Window* window_;
  SDL_DisplayID display_;
};

}  // namespace

SDL_DisplayID otherDisplay(const Window& main) {
  const SDL_DisplayID mine = SDL_GetDisplayForWindow(main.handle());
  int count = 0;
  SDL_DisplayID* displays = SDL_GetDisplays(&count);
  SDL_DisplayID found = 0;
  for (int i = 0; displays && i < count && !found; ++i)
    if (displays[i] != mine) found = displays[i];
  SDL_free(displays);
  return found;
}

#ifndef ENCORE_DRM_LEASE
std::unique_ptr<DotScreen> openLeasedDotScreen() { return nullptr; }
bool leaseMayBeOffered() { return false; }
#endif

std::unique_ptr<DotScreen> openDotScreen(Window& main, Renderer& renderer, SDL_DisplayID display) {
  SDL_Rect bounds{};
  if (!display || !SDL_GetDisplayBounds(display, &bounds)) {
    log::error(std::string("the second screen's size is not known: ") + SDL_GetError());
    return nullptr;
  }
  // Over the whole of that display, with no title bar, and not asking for the keys: they stay with the table.
  const SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Pinball Mirage Anthology: dot display");
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, bounds.x);
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, bounds.y);
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, bounds.w);
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, bounds.h);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_OPENGL_BOOLEAN, true);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_BORDERLESS_BOOLEAN, true);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FOCUSABLE_BOOLEAN, false);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, true);
  SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
  SDL_Window* window = SDL_CreateWindowWithProperties(props);
  SDL_DestroyProperties(props);
  if (!window) {
    log::error(std::string("the second screen's window: ") + SDL_GetError());
    return nullptr;
  }
  SDL_HideCursor();
  log::info("the dot display on the second screen (" + std::to_string(bounds.w) + " by " + std::to_string(bounds.h) + ")");
  return std::make_unique<SdlDotScreen>(main, renderer, window, display);
}

}  // namespace encore
