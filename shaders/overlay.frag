#version 410 core
// What floats over the table behind a panel (src/gfx/Renderer.cpp): the table dimmed, and under
// the panel a soft shadow, down and to the right of it, so that it looks lifted off the screen.
in vec2 vUv;
out vec4 fragColor;
uniform vec4 uPanel;   // the panel's rectangle in window pixels: x, y (from the bottom), width, height
uniform vec2 uShadow;  // how far the shadow is offset (right and down), and how far it spreads
uniform float uDim;    // how much of the table's light is taken, 0 to 1

void main() {
  vec2 half_ = uPanel.zw * 0.5;
  vec2 from = gl_FragCoord.xy - (uPanel.xy + half_) - vec2(uShadow.x, -uShadow.x);
  vec2 d = abs(from) - half_;
  float outside = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
  float shade = 1.0 - smoothstep(-uShadow.y * 0.25, uShadow.y, outside);
  float alpha = 1.0 - (1.0 - uDim) * (1.0 - 0.6 * shade);
  fragColor = vec4(0.0, 0.0, 0.0, alpha);
}
