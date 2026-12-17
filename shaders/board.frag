#version 410 core
// The dot board beside a table (src/gfx/DotBoard.h): a texel a dot, each drawn as the
// display's own are, a square half as wide as the room it has, its edge a screen pixel soft.
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uDots;  // top row first

void main() {
  vec2 f = vec2(vUv.x, 1.0 - vUv.y) * vec2(textureSize(uDots, 0));  // in dots
  vec2 screen = 1.0 / max(fwidth(f), vec2(1e-6));                   // screen pixels to a dot
  vec2 away = (abs(fract(f) - 0.5) - 0.3) * screen;
  float on = clamp(0.5 - max(away.x, away.y), 0.0, 1.0);
  fragColor = vec4(texelFetch(uDots, ivec2(f), 0).rgb * on, 1.0);
}
