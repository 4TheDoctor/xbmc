/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#version 150

// The drop of glass. Nothing here knows what is on the screen: it looks at the picture that is already drawn (as it is right
// behind the glass, and whole but smaller and smaller) and works out what light reaches each point of the glass, and from which side.
// Everything is measured on a screen 1080 lines high, whatever the real one has.
uniform sampler2D m_samp0; // what is behind the glass, bottom line first
uniform sampler2D m_samp1; // the whole picture 270 lines high, and every other half of it: 67, 16, 4
uniform sampler2D m_samp2; // the halves in between: 135, 33, 8, 2
uniform vec4 m_behind;     // which part of the screen m_samp0 is, in its own points: corner and size
uniform vec4 m_areas[8];   // where each size is in its texture: corner and size
uniform float m_scale;     // points of the real screen in each of ours
uniform vec4 m_unicol;     // a: how much of the glass is there
uniform vec2 m_screen;     // size of the screen
uniform vec4 m_box;        // middle and half size of the glass
in vec2 m_cord0;           // where this point is on the screen, from the top
out vec4 fragColor;

const float ROUND = 3.0;  // the corner: the same soft curve everywhere

vec3 linear(vec3 c)
{
#if defined(KODI_LIMITED_RANGE)
  c = clamp((c - 16.0 / 255.0) * 255.0 / 219.0, 0.0, 1.0);
#endif
  return pow(c, vec3(2.2));
}

vec2 inside_of(vec4 area, vec2 part) { return area.xy + clamp(part * area.zw, vec2(0.5), area.zw - 0.5); }

// Light, softer the bigger blur is. The two nearest sizes are never in the same texture.
vec3 look(vec2 p, float blur)
{
  float level = clamp(blur - 2.0, 0.0, 7.0);   // the biggest one is our screen halved twice
  int even = 2 * int(floor(level * 0.5 + 0.5)), odd = 2 * int(floor(level * 0.5)) + 1;
  even = min(even, 6);
  vec2 part = vec2(p.x, m_screen.y - p.y) / m_screen;
  vec3 a = textureLod(m_samp1, inside_of(m_areas[even], part) / vec2(textureSize(m_samp1, 0)), 0.0).rgb;
  vec3 b = textureLod(m_samp2, inside_of(m_areas[odd], part) / vec2(textureSize(m_samp2, 0)), 0.0).rgb;
  return linear(mix(a, b, clamp(abs(level - float(even)), 0.0, 1.0)));
}

// What is right behind the glass, as sharp as the screen has it.
vec3 see(vec2 p)
{
  vec2 at = vec2(p.x, m_screen.y - p.y) * m_scale - m_behind.xy;
  return linear(textureLod(m_samp0, clamp(at, vec2(0.5), m_behind.zw - 0.5) / vec2(textureSize(m_samp0, 0)), 0.0).rgb);
}

// All the light that comes to p from the side n looks at: five ways out, each one looking wider the further it goes.
vec3 light(vec2 p, vec2 n) {
  vec3 sum = vec3(0.0);
  for (int k = -2; k <= 2; k++) {
    float a = float(k) * 0.62, c = cos(a), s = sin(a), t = 16.0;
    vec2 d = vec2(n.x * c - n.y * s, n.x * s + n.y * c);
    for (int i = 0; i < 9; i++) {
      vec2 q = p + d * t;
      if (q.x > 0.0 && q.y > 0.0 && q.x < m_screen.x && q.y < m_screen.y) sum += c * look(q, log2(t * 0.30)) * (t * 0.5) / (90.0 + t * t / 340.0);
      t *= 1.55;
    }
  }
  sum *= 0.46;
  return max(vec3(0.0), mix(vec3(dot(sum, vec3(0.30, 0.59, 0.11))), sum, 2.3));   // glass gathers colour: a little stronger than it comes
}

// The light that fills the glass from one of its four sides. It is looked for straight out of that side and very soft, never along
// the way the rim points: at the ends all those ways meet in one spot, and the light would open there like a fan.
vec3 fill(vec2 p, vec2 n) {
  vec3 sum = vec3(0.0); float t = 14.0;
  for (int i = 0; i < 7; i++) {
    for (int k = -1; k <= 1; k++) {
      vec2 q = p + (n + vec2(-n.y, n.x) * float(k) * 0.75) * t;
      if (q.x > 0.0 && q.y > 0.0 && q.x < m_screen.x && q.y < m_screen.y) sum += look(q, log2(t * 0.75) + 0.5) * (t * 0.8) / (90.0 + t * t / 340.0);
    }
    t *= 1.75;
  }
  sum *= 0.56;
  return max(vec3(0.0), mix(vec3(dot(sum, vec3(0.30, 0.59, 0.11))), sum, 3.3));
}

// The right end, the one that faces the posters, is a lens: each point of the curve looks its own way, the upper ones up and the
// lower ones down, and the nearer the rim the further. So where it shines, and with what shape, is where the poster has its light.
// Only what stands out from its surroundings is kept: an even poster leaves the glass quiet, a busy one breaks into glints.
const float PRISM = 1.7, REACH = 520.0, SPLIT = 0.30, DEEP = 34.0;
vec3 lens(vec2 p, vec2 h, float d, vec2 n) {
  float u = clamp(1.0 - d / DEEP, 0.0, 1.0), right = smoothstep(0.10, 0.75, n.x) * smoothstep(1.5, 3.0, h.x / h.y);   // only in a long box: in a square one the ways meet, like a fan
  if (u <= 0.0 || right <= 0.0) return vec3(0.0);
  // It begins to look past the near border of a poster at rest: that border is the same in all of them, and only shows as they pass.
  float far = 150.0 + REACH * pow(u, 1.4), blur = log2(far / 20.0) + 0.9;
  vec3 sum = vec3(0.0), all = vec3(0.0);
  for (int i = 0; i < 9; i++) {
    float w = float(i) / 8.0, f = far * (1.0 + SPLIT * (w - 0.5) * 2.0);
    vec3 c = max(vec3(0.0), 1.0 - abs(w - vec3(0.12, 0.50, 0.88)) * vec3(2.7));
    vec2 q = m_box.xy + vec2(h.x + f, p.y + n.y * f * 0.85);
    // Smeared along the curve: light, never a small picture of the poster.
    for (int k = -2; k <= 2; k++) { float g = 1.0 - abs(float(k)) * 0.3; sum += c * g * look(q + vec2(0.0, float(k) * (14.0 + far * 0.11)), blur); all += c * g; }
  }
  vec3 around = look(m_box.xy + vec2(h.x + far, p.y + n.y * far * 0.85), blur + 2.0);
  return max(vec3(0.0), sum / all - 0.7 * around) * right * u * u * (3.0 - 2.0 * u);   // born at the rim, gone before the middle
}

void main()
{
  vec2 at = m_cord0;
  vec2 p = at - m_box.xy, h = m_box.zw;
  float r = h.y;
  vec2 e = vec2(max(abs(p.x) - (h.x - r), 0.0), abs(p.y)) / r;
  float f = pow(pow(e.x, ROUND) + pow(e.y, ROUND), 1.0 / ROUND) + 1e-5;
  float d = (1.0 - f) * r, edge = clamp(d * 1.2 + 0.5, 0.0, 1.0);
  if (edge <= 0.0) discard;
  vec2 n = normalize(vec2(sign(p.x) * pow(e.x / f, ROUND - 1.0), sign(p.y) * pow(e.y / f, ROUND - 1.0)) + vec2(1e-5, 0.0));

  // What is behind, bent by the rim: each colour a little more than the one before.
  float bend = pow(clamp(1.0 - d / 17.0, 0.0, 1.0), 2.0) * 30.0;
  vec3 behind = vec3(see(at + n * bend * 0.84).r, see(at + n * bend).g, see(at + n * bend * 1.16).b);

  // The light that falls on this side, and the one that comes through from the other and gathers here, split in its colours.
  // Inside it follows the curve: how deep a point is says how much, and the sides only say of what colour.
  vec2 side = n * n, s = vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
  vec3 glow = side.x * fill(vec2(m_box.x + s.x * h.x, at.y), vec2(s.x, 0.0)) + side.y * fill(vec2(at.x, m_box.y + s.y * h.y), vec2(0.0, s.y));
  vec3 front = light(at + n * d, n), through = light(at - n * (2.0 * r - d), -n);
  float rim = exp(-pow((d - 1.6) / 1.25, 2.0)), inside = exp(-d / 13.0) * smoothstep(r, r * 0.35, d);
  // Along the right end the rim shines where the poster does, not all the same.
  vec2 there = m_box.xy + vec2(h.x + 260.0, p.y + n.y * 270.0);
  float lum = dot(look(there, 6.0), vec3(0.30, 0.59, 0.11)), mean = dot(look(m_box.xy + vec2(h.x + 260.0, 0.0), 8.6), vec3(0.30, 0.59, 0.11));
  front *= mix(1.0, 2.0 * (1.0 - exp(-0.7 * pow((lum + 0.004) / (mean + 0.004), 1.35))) + 0.08, smoothstep(0.1, 0.8, n.x));
  vec3 gather = exp(-pow((d - vec3(3.0, 4.6, 6.2)) / 2.3, vec3(2.0)));
  vec3 all = behind * 0.92 + (front * rim * 6.0 + glow * inside * 0.62 + through * gather * 1.7 * pow(clamp(p.x / h.x * 0.5 + 0.5, 0.0, 1.0), 3.0)) + lens(p, h, d, n) * PRISM + 0.02 * rim;
  all = 1.0 - exp(-all * 1.25);
  float grain = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) / 255.0;
  vec3 colour = pow(all, vec3(1.0 / 2.2)) + grain;
#if defined(KODI_LIMITED_RANGE)
  colour = colour * 219.0 / 255.0 + 16.0 / 255.0;
#endif
  fragColor = vec4(colour, 1.0) * edge * m_unicol.a; // already multiplied by its alpha
}
