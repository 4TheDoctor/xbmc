/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GUIGlassGL.h"

#include "utils/log.h"

#include <cmath>
#include <cstddef>

namespace
{
constexpr float LINES = 1080.0f; // the shader measures on a screen of this height
constexpr float MARGIN = 2.0f; // room around the box for its soft edge
} // namespace

CGUIGlassGL::~CGUIGlassGL()
{
  Release();
}

void CGUIGlassGL::Release()
{
  if (m_framebuffer)
    glDeleteFramebuffers(1, &m_framebuffer);
  if (m_texture)
    glDeleteTextures(1, &m_texture);
  m_framebuffer = 0;
  m_texture = 0;
  m_width = 0;
  m_height = 0;
}

bool CGUIGlassGL::CopyScreen(int width, int height)
{
  if (m_failed || width <= 0 || height <= 0)
    return false;

  GLint readFramebuffer{0};
  GLint drawFramebuffer{0};
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFramebuffer);

  glActiveTexture(GL_TEXTURE0);
  const bool first = !m_texture || width != m_width || height != m_height;
  if (first)
  {
    while (glGetError() != GL_NO_ERROR)
      ;
    Release();
    glGenTextures(1, &m_texture);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffers(1, &m_framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_framebuffer);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
    const GLenum status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    m_failed = status != GL_FRAMEBUFFER_COMPLETE;
    m_width = width;
    m_height = height;
    if (m_failed)
      CLog::Log(LOGERROR, "CGUIGlassGL: no place to copy the screen to ({:#x})", status);
  }

  if (!m_failed)
  {
    // the copy would be cut by the region the skin is drawing in
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor)
      glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(drawFramebuffer));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_framebuffer);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (scissor)
      glEnable(GL_SCISSOR_TEST);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glGenerateMipmap(GL_TEXTURE_2D);
    if (first)
    {
      const GLenum error = glGetError();
      m_failed = error != GL_NO_ERROR;
      CLog::Log(m_failed ? LOGERROR : LOGINFO, "CGUIGlassGL: copy of a screen of {}x{}: {:#x}",
                width, height, error);
    }
  }

  glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFramebuffer));
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFramebuffer));
  return !m_failed;
}

bool CGUIGlassGL::Draw(GLuint program,
                       float x1,
                       float y1,
                       float x2,
                       float y2,
                       int width,
                       int height,
                       float alpha)
{
  if (!program || !CopyScreen(width, height))
    return false;

  const float scale = static_cast<float>(height) / LINES;
  glUniform2f(glGetUniformLocation(program, "m_screen"), width / scale, LINES);
  glUniform4f(glGetUniformLocation(program, "m_box"), (x1 + x2) / 2 / scale, (y1 + y2) / 2 / scale,
              (x2 - x1) / 2 / scale, (y2 - y1) / 2 / scale);
  glUniform1f(glGetUniformLocation(program, "m_fine"), std::log2(scale));
  glUniform4f(glGetUniformLocation(program, "m_unicol"), 1.0f, 1.0f, 1.0f, alpha);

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
  return true;
}
