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
uniform vec4 m_unicol;     // a: how much of the glass is there, r: how clear it is, 0 (tinted) to 1 (clear); at 0.5 it is neither
uniform vec2 m_screen;     // size of the screen
uniform vec4 m_box;        // middle and half size of the glass
in vec2 m_cord0;           // where this point is on the screen, from the top
out vec4 fragColor;

const float ROUND = 3.0;  // the corner: the same soft curve everywhere
const float TALL = 60.0, CORNER = 40.0;  // a box more than twice TALL high is a pane, with the corner of the drops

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

// What is behind as sharp or as soft as asked, without a step between the two pictures it is read from.
vec3 soft(vec2 p, float blur) { return blur >= 2.0 ? look(p, blur) : blur <= 0.0 ? see(p) : mix(see(p), look(p, 2.0), blur * 0.5); }

// Clear glass is thick, and its edge is round: a quarter of a circle, wide. Light that comes out where the edge leans is turned by
// Snell's law towards the middle, the more the steeper it is there. So the last stretch before the rim shows what lies further in, the
// other way round, and it changes with whatever is behind. Each colour is turned a little differently, as in real glass (1.47 to 1.55).
vec3 through_edge(vec2 at, vec2 n, float d, float wide, float deep, float blur)
{
  float lean = clamp(1.0 - d / wide, 0.0, 0.985);
  if (lean <= 0.0) return soft(at, blur);
  float a = asin(lean), thick = deep * (0.35 + 0.65 * sqrt(1.0 - lean * lean));
  vec3 sum = vec3(0.0), all = vec3(0.0);
  for (int i = 0; i < 6; i++) {
    float hue = (float(i) + 0.5) / 6.0, turn = tan(a - asin(lean / mix(1.47, 1.55, hue)));
    vec3 part = max(vec3(0.0), 1.0 - abs(vec3(hue) - vec3(0.12, 0.5, 0.88)) * 2.4) + 0.02;
    sum += part * soft(at - n * thick * turn, blur); all += part;
  }
  return sum / all;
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

// The flash: one line of light laid along the rim. It is born half way up the right end, climbs, is at its fullest as it turns
// the top corner, and dies away to the left. Where it lies never changes; how bright it is and of what colour is what the
// posters on that side send, so it lives with them. Nothing spreads inwards from the end: that opened like a fan.
const float PRISM = 1.0, OPEN = 24.0, LONG = 2.7, FLASH = 1.0;
// Inside, the rounded edge of the glass is a mirror, worked out as in the real thing. Its section is a quarter of a circle, OPEN wide:
// at each point it leans by some angle, and a mirror that leans by an angle turns what it sees by twice that. So from the flat inside
// to the edge it runs through the whole room: first what is above the box, then the posters beside it, then the far wall. The more it
// has to squeeze, the softer it is. The box is tipped up a little (TIP), and so the posters' light sits on the corner above. The colours part a hair, as in any thick glass.
const float HIGH = 230.0, SPLIT = 0.05, SOFT = 1.6, TIP = 0.75;
vec3 prism(vec2 p, vec2 h, float d, vec2 n) {
  float t = 1.0 - d / OPEN; if (t <= 0.02 || t >= 0.70 || n.x <= 0.0) return vec3(0.0);
  float lean = asin(t), c = cos(2.0 * lean), far = HIGH * tan(2.0 * lean);
  float squeeze = HIGH * 2.0 / (c * c) / (OPEN * cos(lean)), blur = min(8.0, log2(1.0 + squeeze) + SOFT);
  vec2 from = m_box.xy + p + vec2(0.0, TIP * far); vec3 sum = vec3(0.0);
  for (int i = 0; i < 3; i++) {
    vec3 one = vec3(i == 0, i == 1, i == 2); sum += one * look(from + n * far * (1.0 + SPLIT * float(i - 1)), blur);
  }
  float up = 1.0 - 0.95 * smoothstep(-0.45, 0.50, p.y / h.y);   // the light of the room comes from above
  return sum * up * smoothstep(0.02, 0.22, t) * (1.0 - smoothstep(0.52, 0.70, t)) * smoothstep(1.5, 3.0, h.x / h.y) * smoothstep(-(h.x - h.y), -(h.x - h.y) * 0.35, p.x);   // it comes in softly from the left
}

vec3 glint(vec2 p, vec2 h, float d, vec2 n) {
  float r = h.y, x = p.x - (h.x - r), turn = 1.76 * r;   // the corner's length, from the middle of the end to the top
  float s = x > 0.0 ? atan(-p.y, x) / 1.5708 * turn : (p.y < 0.0 ? turn - x : -r);
  float born = smoothstep(-0.12 * r, 1.05 * r, s), gone = 1.0 - smoothstep(0.75 * turn, turn + 1.15 * h.x, s), there = born * gone * gone;
  if (there <= 0.0) return vec3(0.0);
  // Seen from each point outwards, far and very soft: the light of the posters, never their drawing.
  vec3 c = look(m_box.xy + vec2(h.x + 250.0, p.y + n.y * 60.0), 6.6) * 0.6 + look(m_box.xy + vec2(h.x + 480.0, p.y + n.y * 150.0), 7.6) * 0.4;
  float lum = dot(c, vec3(0.30, 0.59, 0.11)); c = max(vec3(0.0), mix(vec3(lum), c, 1.35)) / (lum + 0.015) * (1.0 - exp(-11.0 * lum));
  float wide = mix(0.8, 2.1, there);
  vec3 line = exp(-pow((d - vec3(1.9, 2.4, 2.9)) / wide, vec3(2.0)));   // each colour a hair further in: just the edge of a prism
  return c * (line * 3.4 + exp(-d / 5.0) * 0.13) * there * FLASH;
}

// A pane, for menus to be written on: the same glass, frosted. The picture behind is only its light here, very soft and held down so
// that white words are read over anything; the rim is the drop's. Its middle asks for little: the rim's work is done at the rim only.
vec3 pane(vec2 at, vec2 p, vec2 h, float r, float d, vec2 n)
{
  float clear = clamp((m_unicol.r - 0.504) / 0.496, 0.0, 1.0), tint = clamp((0.496 - m_unicol.r) / 0.496, 0.0, 1.0);
  float turn = pow(clamp(1.0 - d / 22.0, 0.0, 1.0), 2.0), blur = 5.0 * (1.0 - clear);
  vec2 from = at + n * turn * 46.0; vec3 c = vec3(0.0);
  // As it clears, the edge bends inwards more and more, and all of it, edge and middle alike, gets sharp together.
  float bent = min(clear * 1.6, 1.0), lean = clamp(1.0 - d / 34.0, 0.0, 0.985);
  if (bent > 0.0 && lean > 0.0) from = mix(from, at - n * 120.0 * (0.35 + 0.65 * sqrt(1.0 - lean * lean)) * tan(asin(lean) - asin(lean / 1.51)), bent);
  if (clear < 1.0) {
    float each = blur + 4.0 * clear * (1.0 - clear);   // the nine looks melt into one
    for (int y = -1; y <= 1; y++)
      for (int x = -1; x <= 1; x++) c += soft(from + vec2(x, y) * 4.4 * blur, each) * float((2 - abs(x)) * (2 - abs(y))) / 16.0;
  }
  float sharp = smoothstep(0.55, 1.0, clear);
  if (sharp > 0.0) c = mix(c, through_edge(at, n, d, 34.0, 120.0, 0.0), sharp);
  float lum = dot(c, vec3(0.30, 0.59, 0.11));
  vec3 frost = max(vec3(0.0), mix(vec3(lum), c, 1.5)) * 0.15 / (0.30 + lum) + vec3(0.0085, 0.0080, 0.0090);
  vec3 open = max(vec3(0.0), mix(vec3(lum), c, 1.12)) * 0.46 / (1.0 + 1.10 * lum) + 0.004;   // never so bright that white words are lost
  c = mix(mix(frost, vec3(0.0135, 0.0130, 0.0145) + frost * 0.10, tint) * (1.0 + 0.9 * turn), open, clear);
  if (d < 16.0) {
    float rim = exp(-pow((d - 1.5) / 1.15, 2.0)), up = clamp(0.55 - 0.45 * n.y, 0.0, 1.0);
    c += (light(at + n * d, n) * 2.6 + 0.055) * rim * up * (1.0 - 0.35 * tint) + glint(vec2(p.x, p.y + h.y - r), vec2(h.x, r), d, n) * 0.75;
  }
  return 1.0 - exp(-c * 1.12);
}

void main()
{
  vec2 at = m_cord0;
  vec2 p = at - m_box.xy, h = m_box.zw;
  bool tall = h.y > TALL;
  float r = tall ? CORNER : h.y;
  vec2 e = vec2(max(abs(p.x) - (h.x - r), 0.0), max(abs(p.y) - (h.y - r), 0.0)) / r;
  float f = pow(pow(e.x, ROUND) + pow(e.y, ROUND), 1.0 / ROUND) + 1e-5;
  float d = (1.0 - f) * r, edge = clamp(d * 1.2 + 0.5, 0.0, 1.0);
  if (edge <= 0.0) discard;
  vec2 n = normalize(vec2(sign(p.x) * pow(e.x / f, ROUND - 1.0), sign(p.y) * pow(e.y / f, ROUND - 1.0)) + vec2(1e-5, 0.0));

  if (tall) {
    vec3 c = pow(pane(at, p, h, r, d, n), vec3(1.0 / 2.2)) + (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;
#if defined(KODI_LIMITED_RANGE)
    c = c * 219.0 / 255.0 + 16.0 / 255.0;
#endif
    fragColor = vec4(c, 1.0) * edge * m_unicol.a;
    return;
  }

  // What is behind, bent by the rim: each colour a little more than the one before.
  float bend = pow(clamp(1.0 - d / 17.0, 0.0, 1.0), 2.0) * 30.0;
  vec3 behind = vec3(see(at + n * bend * 0.84).r, see(at + n * bend).g, see(at + n * bend * 1.16).b);

  float clear = clamp((m_unicol.r - 0.504) / 0.496, 0.0, 1.0), tint = clamp((0.496 - m_unicol.r) / 0.496, 0.0, 1.0);
  vec3 under = vec3(0.0);
  if (clear > 0.0) { under = through_edge(at, n, d, min(r * 0.72, 30.0), 105.0, 0.0); behind = mix(behind, under, min(clear * 2.5, 1.0)); }
  if (tint > 0.0) {
    vec3 c = vec3(0.0);
    for (int y = -1; y <= 1; y += 2) for (int x = -1; x <= 1; x += 2) c += look(at + vec2(x, y) * 9.0, 4.2) * 0.25;
    behind = mix(behind, c * 0.35 + 0.030, tint);
  }

  // The light that falls on this side, and the one that comes through from the other and gathers here, split in its colours.
  // Inside it follows the curve: how deep a point is says how much, and the sides only say of what colour.
  vec2 side = n * n, s = vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
  vec3 glow = side.x * 0.45 * exp(-d / 7.0) * fill(vec2(m_box.x + s.x * h.x, at.y), vec2(s.x, 0.0)) + side.y * fill(vec2(at.x, m_box.y + s.y * h.y), vec2(0.0, s.y));
  vec3 front = light(at + n * d, n), through = light(at - n * (2.0 * r - d), -n);
  float rim = exp(-pow((d - 1.6) / 1.25, 2.0)), inside = exp(-d / 13.0) * smoothstep(r, r * 0.35, d);
  // Low on the right the rim stays quiet: the flash is above.
  float low = 1.0 - 0.80 * smoothstep(-0.25, 0.45, p.y / h.y) * smoothstep(0.0, 0.75, p.x / h.x);
  vec3 gather = exp(-pow((d - vec3(3.0, 4.6, 6.2)) / 2.3, vec3(2.0)));
  vec3 all = behind * 0.92 + (front * rim * 4.2 * low + glow * inside * 0.62 + through * gather * 1.1 * low * pow(clamp(p.x / h.x * 0.5 + 0.5, 0.0, 1.0), 3.0)) + (glint(p, h, d, n) + prism(p, h, d, n) * PRISM) + 0.02 * rim;
  if (clear > 0.0) {
    // Clear, the glass itself is not seen, only what it does to the light: what is behind goes through as it is and turned at the
    // edge, and what shines on it is added on top. The light that filled it, like mist, goes.
    vec3 on = (front * rim * 3.6 * low + glow * inside * 0.14 + through * gather * 0.75 * low * pow(clamp(p.x / h.x * 0.5 + 0.5, 0.0, 1.0), 3.0)) + glint(p, h, d, n) + prism(p, h, d, n) * PRISM * 0.12 + 0.03 * rim;
    on = 1.0 - exp(-on * 1.25);
    all = mix(1.0 - exp(-all * 1.25), under * 0.94 * (1.0 - on) + on, clear);
  } else all = 1.0 - exp(-all * 1.25);
  float grain = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) / 255.0;
  vec3 colour = pow(all, vec3(1.0 / 2.2)) + grain;
#if defined(KODI_LIMITED_RANGE)
  colour = colour * 219.0 / 255.0 + 16.0 / 255.0;
#endif
  fragColor = vec4(colour, 1.0) * edge * m_unicol.a; // already multiplied by its alpha
}
