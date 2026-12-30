#pragma once
// The letters the screens before the game are drawn with (the import screen, the menu): the
// intro's own font as a picture, drawn at twice its height, and a few marks. Pure drawing into a
// Framebuffer, so that it can be tested.
#include <string_view>
#include <vector>

#include "core/Types.h"
#include "gfx/Framebuffer.h"
#include "gfx/Palette.h"

namespace encore {

/// The font picture, read from font.png. They are the intro's own,
/// kept as a picture beside the application (font.png, from assets/hd, 20 cells of 32 x 14 per
/// row) so that they can be read before any file of the original game is, or even found, and
/// before any HD picture is fetched. The fetched set carries them too, and its copy is preferred.
struct AskFont {
  int width = 0, height = 0;
  Bytes index;              ///< one colour slot per pixel
  std::vector<Rgb> colors;  ///< what each slot looks like; slot 0 fills a letter's cell
};

constexpr int kLetterW = 18, kLetterH = 28;

void putChar(Framebuffer& fb, const AskFont& font, u8 chr, int x, int y, u8 bank);
void putText(Framebuffer& fb, const AskFont& font, std::string_view text, int x, int y, u8 bank = 0x10);
/// Middled in the frame, so a line reads the same whatever the window is doing.
void putTextCentred(Framebuffer& fb, const AskFont& font, std::string_view text, int y, u8 bank = 0x10);
/// A small triangle, up or down: there is more of a list that way.
void putMore(Framebuffer& fb, int x, int y, bool up, u8 index);
/// A solid arrow pointing at what is chosen.
void putArrow(Framebuffer& fb, int x, int y, u8 index);

}  // namespace encore
