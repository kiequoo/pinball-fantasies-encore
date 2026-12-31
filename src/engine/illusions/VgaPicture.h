#pragma once
// The monitor's picture from the video card's state, for the machine of the referee and for the engine alike.
#include <algorithm>
#include <vector>

#include "../../../tools/oracle/Vga.h"

namespace encore::illusions {

/// The picture as the monitor shows it: width, height and RGB bytes. The game uses 16-colour planar mode for its chooser and an unchained
/// 256-colour mode (rows doubled, 448 lines, a split screen for the dot matrix) for the tables.
struct VgaPicture { int width = 320, height = 200; std::vector<unsigned char> rgb; };

/// The same as indices into the card's palette (`dac`, six bits a colour): what the app's frame holds.
struct VgaIndexed { int width = 320, height = 200; std::vector<unsigned char> index; };

inline VgaIndexed vgaIndexed(const oracle::Vga& vga) {
  using u8 = unsigned char;
  VgaIndexed out;
    const int scan = (vga.crtc[9] & 0x1f) + 1;
    const int lines = (((vga.crtc[7] >> 1) & 1) << 8 | ((vga.crtc[7] >> 6) & 1) << 9 | vga.crtc[0x12]) + 1;
    std::vector<u8> index;
    if ((vga.seq[4] & 4) == 0 || (vga.gc[5] & 0x40) == 0) {  // planar 16 colours (not the 256-colour shift mode), the attribute registers choosing the DAC colour
      out.height = 200;
      out.width = (vga.crtc[1] + 1) * 8;  // the characters across, of eight pixels (the credits: 38, 304 pixels; the border is not drawn)
      if (out.width < 160 || out.width > 400) out.width = 320;
      const std::size_t start = vga.startAddress(), pitch = vga.crtc[0x13] ? vga.crtc[0x13] * 2u : 40u;
      for (int y = 0; y < out.height; y++)
        for (int x = 0; x < out.width; x++) {
          int colour = 0;
          for (int pl = 0; pl < 4; pl++) colour |= ((vga.planes[static_cast<std::size_t>(pl)][(start + static_cast<std::size_t>(y) * pitch + static_cast<std::size_t>(x / 8)) & 0xffff] >> (7 - (x & 7))) & 1) << pl;
          index.push_back(vga.attr[colour]);
        }
    } else {
      out.width = (vga.crtc[1] + 1) * 4;  // the characters across, of four pixels each in the unchained mode (the tables: 84, 336 pixels)
      if (out.width < 160 || out.width > 400) out.width = 320;
      const auto full = vga.picture(lines, out.width);
      out.height = std::max(1, lines / scan);
      for (int y = 0; y < out.height; y++)
        index.insert(index.end(), full.begin() + static_cast<std::ptrdiff_t>(y * scan * out.width), full.begin() + static_cast<std::ptrdiff_t>((y * scan + 1) * out.width));
    }
  out.index = std::move(index);
  return out;
}

inline VgaPicture vgaPicture(const oracle::Vga& vga) {
  using u8 = unsigned char;
  const VgaIndexed in = vgaIndexed(vga);
  VgaPicture out;
  out.width = in.width;
  out.height = in.height;
  out.rgb.resize(in.index.size() * 3);
  for (std::size_t p = 0; p < in.index.size(); p++)
    for (std::size_t c = 0; c < 3; c++) out.rgb[p * 3 + c] = static_cast<u8>(vga.dac[in.index[p] * 3 + c] * 255 / 63);
  return out;
}

}  // namespace encore::illusions
