/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GUIGlassGL.h"

#include "utils/log.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace
{
constexpr float LINES = 1080.0f; // the shader measures on a screen of this height
constexpr float MARGIN = 2.0f; // room around the box for its soft edge
constexpr float BEND = 38.0f; // how far outside the box the rim shows what is behind
constexpr int LIGHT_LINES = 270; // height of the biggest picture the light is read from
constexpr int GAP = 2; // between the sizes kept in one texture

const char* const VERTEX = R"(#version 150
in vec2 pos;
void main() { gl_Position = vec4(pos, 0.0, 1.0); })";

// The same pixels, moved.
const char* const COPY = R"(#version 150
uniform sampler2D tex;
uniform ivec2 move;
out vec4 color;
void main() { color = texelFetch(tex, ivec2(gl_FragCoord.xy) + move, 0); })";

// Each point is the mean of the ones it stands for. One look falls between four of them, which is enough for
// a half, and is how graphics chips make their own smaller copies; the first size, an eighth of a 4K screen,
// needs four by four.
const char* const SHRINK = R"(#version 150
uniform sampler2D tex;
uniform vec2 size;   // of the texture
uniform vec4 source; // the part of it to read: corner and size
uniform vec4 area;   // where it goes: corner and size
uniform int looks;   // to each side
out vec4 color;
void main() {
  vec2 cell = floor(gl_FragCoord.xy) - area.xy, step = source.zw / area.zw;
  vec4 sum = vec4(0.0);
  for (int y = 0; y < looks; y++)
    for (int x = 0; x < looks; x++) {
      vec2 at = (cell + (vec2(x, y) + 0.5) / float(looks)) * step;
      sum += textureLod(tex, (source.xy + clamp(at, vec2(0.5), source.zw - 0.5)) / size, 0.0);
    }
  color = sum / float(looks * looks);
})";

GLuint Compile(GLenum type, const char* text)
{
  const GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &text, nullptr);
  glCompileShader(shader);
  return shader;
}

GLuint Link(const char* fragment)
{
  const GLuint vs = Compile(GL_VERTEX_SHADER, VERTEX);
  const GLuint fs = Compile(GL_FRAGMENT_SHADER, fragment);
  const GLuint program = glCreateProgram();
  glAttachShader(program, vs);
  glAttachShader(program, fs);
  glBindAttribLocation(program, 0, "pos");
  glLinkProgram(program);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint ok = GL_FALSE;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (ok)
    return program;
  char message[512] = {};
  glGetProgramInfoLog(program, sizeof(message), nullptr, message);
  CLog::Log(LOGERROR, "CGUIGlassGL: program did not link: {}", message);
  glDeleteProgram(program);
  return 0;
}

// The texture the frame is being drawn into; 0 when it goes straight to the window.
GLuint PictureOf(GLint framebuffer)
{
  if (!framebuffer)
    return 0;
  GLint type = GL_NONE;
  GLint name = 0;
  glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                        GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
  if (type == GL_TEXTURE)
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name);
  return static_cast<GLuint>(name);
}

void Bind(int unit, GLuint texture)
{
  glActiveTexture(GL_TEXTURE0 + unit);
  glBindTexture(GL_TEXTURE_2D, texture);
}
} // namespace

CGUIGlassGL::~CGUIGlassGL()
{
  Release();
}

void CGUIGlassGL::Release(Target& target)
{
  if (target.framebuffer)
    glDeleteFramebuffers(1, &target.framebuffer);
  if (target.texture)
    glDeleteTextures(1, &target.texture);
  target = {};
}

void CGUIGlassGL::Release()
{
  Release(m_behind);
  for (Target& light : m_light)
    Release(light);
  if (m_copy)
    glDeleteProgram(m_copy);
  if (m_shrink)
    glDeleteProgram(m_shrink);
  if (m_quad)
    glDeleteBuffers(1, &m_quad);
  m_copy = m_shrink = m_quad = 0;
  m_width = m_height = 0;
}

bool CGUIGlassGL::Resize(Target& target, int width, int height, GLint filter)
{
  if (target.texture && target.width >= width && target.height >= height)
    return true;
  width = std::max(width, target.width);
  height = std::max(height, target.height);
  Release(target);
  glGenTextures(1, &target.texture);
  Bind(0, target.texture);
  // before the image: a driver may set room aside for smaller copies otherwise
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glGenFramebuffers(1, &target.framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
  const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  target.width = width;
  target.height = height;
  if (status == GL_FRAMEBUFFER_COMPLETE)
    return true;
  CLog::Log(LOGERROR, "CGUIGlassGL: no picture of {}x{} ({:#x})", width, height, status);
  return false;
}

bool CGUIGlassGL::Prepare(int width, int height)
{
  if (m_width == width && m_height == height)
    return true;
  Release();
  m_copy = Link(COPY);
  m_shrink = Link(SHRINK);
  if (!m_copy || !m_shrink)
    return false;

  const GLfloat corners[] = {-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
  glGenBuffers(1, &m_quad);
  glBindBuffer(GL_ARRAY_BUFFER, m_quad);
  glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  // The first size of each texture on its own, the others in a line above it.
  const int base =
      std::max(1, static_cast<int>(std::lround(static_cast<double>(width) * LIGHT_LINES / height)));
  std::array<int, 2> next{};
  for (int i = 0; i < LEVELS; ++i)
  {
    const int w = std::max(1, base >> i);
    const int h = std::max(1, LIGHT_LINES >> i);
    const bool first = i < 2;
    m_areas[i] = {first ? 0 : next[i % 2], first ? 0 : m_areas[i % 2].height + GAP, w, h};
    if (!first)
      next[i % 2] += w + GAP;
  }
  for (int i = 0; i < 2; ++i)
    if (!Resize(m_light[i], m_areas[i].width, m_areas[i].height + GAP + m_areas[i + 2].height,
                GL_LINEAR))
      return false;

  m_width = width;
  m_height = height;
  CLog::Log(LOGINFO, "CGUIGlassGL: ready for a screen of {}x{}, light from {}x{}", width, height,
            base, LIGHT_LINES);
  return true;
}

void CGUIGlassGL::Quad()
{
  glBindBuffer(GL_ARRAY_BUFFER, m_quad);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glEnableVertexAttribArray(0);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void CGUIGlassGL::Shrink(GLuint from,
                         int fromWidth,
                         int fromHeight,
                         const Area& source,
                         const Target& to,
                         const Area& area)
{
  Bind(0, from);
  glBindFramebuffer(GL_FRAMEBUFFER, to.framebuffer);
  glViewport(area.x, area.y, area.width, area.height);
  glUniform2f(glGetUniformLocation(m_shrink, "size"), fromWidth, fromHeight);
  glUniform4f(glGetUniformLocation(m_shrink, "source"), source.x, source.y, source.width,
              source.height);
  glUniform4f(glGetUniformLocation(m_shrink, "area"), area.x, area.y, area.width, area.height);
  Quad();
}

void CGUIGlassGL::Take(GLuint picture, const Area& behind, int width, int height)
{
  GLint viewport[4];
  glGetIntegerv(GL_VIEWPORT, viewport);
  const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
  const GLboolean blend = glIsEnabled(GL_BLEND);
  const GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_DEPTH_TEST);

  Bind(0, picture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

  glUseProgram(m_copy);
  glUniform1i(glGetUniformLocation(m_copy, "tex"), 0);
  glUniform2i(glGetUniformLocation(m_copy, "move"), behind.x, behind.y);
  glBindFramebuffer(GL_FRAMEBUFFER, m_behind.framebuffer);
  glViewport(0, 0, behind.width, behind.height);
  Quad();

  glUseProgram(m_shrink);
  glUniform1i(glGetUniformLocation(m_shrink, "tex"), 0);
  glUniform1i(glGetUniformLocation(m_shrink, "looks"), 4);
  Shrink(picture, width, height, {0, 0, width, height}, m_light[0], m_areas[0]);
  glUniform1i(glGetUniformLocation(m_shrink, "looks"), 1);
  for (int i = 1; i < LEVELS; ++i)
  {
    const Target& from = m_light[(i - 1) % 2];
    Shrink(from.texture, from.width, from.height, m_areas[i - 1], m_light[i % 2], m_areas[i]);
  }

  glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
  if (scissor)
    glEnable(GL_SCISSOR_TEST);
  if (blend)
    glEnable(GL_BLEND);
  if (depth)
    glEnable(GL_DEPTH_TEST);
}

bool CGUIGlassGL::Draw(GLuint program,
                       float x1,
                       float y1,
                       float x2,
                       float y2,
                       int width,
                       int height,
                       float alpha,
                       float clear)
{
  if (!program || m_failed || width <= 0 || height <= 0)
    return false;

  GLint readFramebuffer{0};
  GLint drawFramebuffer{0};
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFramebuffer);
  const GLuint picture = PictureOf(drawFramebuffer);
  if (!picture)
    return false;

  // What is behind, in whole pixels from the bottom left, as OpenGL counts them.
  const float scale = static_cast<float>(height) / LINES;
  const int left = std::clamp(static_cast<int>(std::floor(x1 - BEND * scale)), 0, width);
  const int right = std::clamp(static_cast<int>(std::ceil(x2 + BEND * scale)), 0, width);
  const int bottom = std::clamp(height - static_cast<int>(std::ceil(y2 + BEND * scale)), 0, height);
  const int top = std::clamp(height - static_cast<int>(std::floor(y1 - BEND * scale)), 0, height);
  const Area behind{left, bottom, right - left, top - bottom};
  if (behind.width <= 0 || behind.height <= 0)
    return true; // out of the screen

  // In steps, so that a box that grows does not ask for a new texture in each frame.
  const auto step = [](int size) { return (size + 255) / 256 * 256; };
  m_failed = !Prepare(width, height) ||
             !Resize(m_behind, step(behind.width), step(behind.height), GL_LINEAR);
  if (!m_failed)
    Take(picture, behind, width, height);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFramebuffer));
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFramebuffer));
  glUseProgram(program);
  if (m_failed)
  {
    Bind(0, 0);
    return false;
  }

  Bind(2, m_light[1].texture);
  Bind(1, m_light[0].texture);
  Bind(0, m_behind.texture);
  glUniform1i(glGetUniformLocation(program, "m_samp0"), 0);
  glUniform1i(glGetUniformLocation(program, "m_samp1"), 1);
  glUniform1i(glGetUniformLocation(program, "m_samp2"), 2);
  glUniform4f(glGetUniformLocation(program, "m_behind"), behind.x, behind.y, behind.width,
              behind.height);
  GLfloat areas[LEVELS * 4];
  for (int i = 0; i < LEVELS; ++i)
  {
    areas[i * 4] = m_areas[i].x;
    areas[i * 4 + 1] = m_areas[i].y;
    areas[i * 4 + 2] = m_areas[i].width;
    areas[i * 4 + 3] = m_areas[i].height;
  }
  glUniform4fv(glGetUniformLocation(program, "m_areas"), LEVELS, areas);
  glUniform2f(glGetUniformLocation(program, "m_screen"), width / scale, LINES);
  glUniform1f(glGetUniformLocation(program, "m_scale"), scale);
  glUniform4f(glGetUniformLocation(program, "m_box"), (x1 + x2) / 2 / scale, (y1 + y2) / 2 / scale,
              (x2 - x1) / 2 / scale, (y2 - y1) / 2 / scale);
  glUniform4f(glGetUniformLocation(program, "m_unicol"), clear, 1.0f, 1.0f, alpha);

  struct Vertex
  {
    float x, y, z; // on the screen
    float u, v; // the same place, as the shader measures it
  } vertices[4];
  const float margin = MARGIN * scale;
  for (int i = 0; i < 4; ++i)
  {
    const float x = i & 1 ? x2 + margin : x1 - margin;
    const float y = i & 2 ? y2 + margin : y1 - margin;
    vertices[i] = {x, y, 0.0f, x / scale, y / scale};
  }

  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_ONE);

  GLuint buffer{0};
  glGenBuffers(1, &buffer);
  glBindBuffer(GL_ARRAY_BUFFER, buffer);
  glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STREAM_DRAW);
  const auto position = static_cast<GLuint>(glGetAttribLocation(program, "m_attrpos"));
  const auto place = static_cast<GLuint>(glGetAttribLocation(program, "m_attrcord0"));
  glVertexAttribPointer(position, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                        reinterpret_cast<const GLvoid*>(offsetof(Vertex, x)));
  glEnableVertexAttribArray(position);
  glVertexAttribPointer(place, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                        reinterpret_cast<const GLvoid*>(offsetof(Vertex, u)));
  glEnableVertexAttribArray(place);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray(position);
  glDisableVertexAttribArray(place);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glDeleteBuffers(1, &buffer);

  // what the rest of the skin is drawn with
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_ONE);
  Bind(2, 0);
  Bind(1, 0);
  Bind(0, 0);
  return true;
}
