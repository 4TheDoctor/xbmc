/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */
#include "SceneTargetPS5.h"

#include "utils/log.h"

namespace KODI::PLATFORM::PS5
{
namespace
{
const CSceneTargetPS5* g_scene = nullptr;

const char* const VERTEX = R"(#version 150
in vec2 pos;
void main() { gl_Position = vec4(pos, 0.0, 1.0); })";

const char* const FRAGMENT = R"(#version 150
uniform sampler2D tex;
out vec4 color;
void main() { color = texelFetch(tex, ivec2(gl_FragCoord.xy), 0); })";

GLuint Compile(GLenum type, const char* text)
{
  const GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &text, nullptr);
  glCompileShader(shader);
  return shader;
}
} // namespace

unsigned int SceneFramebuffer()
{
  return g_scene ? g_scene->Framebuffer() : 0;
}

CSceneTargetPS5::CSceneTargetPS5(GLuint window) : m_window(window)
{
  g_scene = this;
}

CSceneTargetPS5::~CSceneTargetPS5()
{
  g_scene = nullptr;
}

void CSceneTargetPS5::Release()
{
  if (m_framebuffer)
    glDeleteFramebuffers(1, &m_framebuffer);
  if (m_texture)
    glDeleteTextures(1, &m_texture);
  if (m_depth)
    glDeleteRenderbuffers(1, &m_depth);
  if (m_program)
    glDeleteProgram(m_program);
  if (m_vertexArray)
    glDeleteVertexArrays(1, &m_vertexArray);
  if (m_quad)
    glDeleteBuffers(1, &m_quad);
  m_framebuffer = m_texture = m_depth = m_program = m_vertexArray = m_quad = 0;
  m_width = m_height = 0;
  m_active = false;
}

bool CSceneTargetPS5::Create(int width, int height)
{
  Release();

  const GLuint vs = Compile(GL_VERTEX_SHADER, VERTEX);
  const GLuint fs = Compile(GL_FRAGMENT_SHADER, FRAGMENT);
  m_program = glCreateProgram();
  glAttachShader(m_program, vs);
  glAttachShader(m_program, fs);
  glBindAttribLocation(m_program, 0, "pos");
  glLinkProgram(m_program);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint linked = GL_FALSE;
  glGetProgramiv(m_program, GL_LINK_STATUS, &linked);

  // Kodi binds its one vertex array at start-up and relies on it staying bound
  GLint previousVertexArray = 0;
  glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVertexArray);
  const GLfloat corners[] = {-1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f};
  glGenVertexArrays(1, &m_vertexArray);
  glGenBuffers(1, &m_quad);
  glBindVertexArray(m_vertexArray);
  glBindBuffer(GL_ARRAY_BUFFER, m_quad);
  glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glBindVertexArray(static_cast<GLuint>(previousVertexArray));
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  glActiveTexture(GL_TEXTURE0);
  glGenTextures(1, &m_texture);
  glBindTexture(GL_TEXTURE_2D, m_texture);
  // before the image: Mesa sets room aside for smaller copies otherwise, and the chip cannot read it in place
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glBindTexture(GL_TEXTURE_2D, 0);
  glGenRenderbuffers(1, &m_depth);
  glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
  glBindRenderbuffer(GL_RENDERBUFFER, 0);
  glGenFramebuffers(1, &m_framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depth);
  const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  glBindFramebuffer(GL_FRAMEBUFFER, m_window);
  if (!linked || status != GL_FRAMEBUFFER_COMPLETE)
  {
    CLog::Log(LOGERROR, "CSceneTargetPS5: no picture of {}x{} for the frame (program {}, {:#x})",
              width, height, linked, status);
    Release();
    return false;
  }
  m_width = width;
  m_height = height;
  CLog::Log(LOGINFO, "CSceneTargetPS5: the frame can be drawn into a picture of {}x{}", width,
            height);
  return true;
}

bool CSceneTargetPS5::Begin(bool wanted, int width, int height)
{
  const bool before = m_active;
  m_active = false;
  if (wanted && !m_failed)
  {
    m_failed = (m_width != width || m_height != height) && !Create(width, height);
    m_active = !m_failed;
  }
  if (m_active || before)
    glBindFramebuffer(GL_FRAMEBUFFER, m_active ? m_framebuffer : m_window);
  return m_active;
}

void CSceneTargetPS5::Show()
{
  if (!m_active)
    return;

  GLint vertexArray = 0;
  glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertexArray);
  const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
  const GLboolean blend = glIsEnabled(GL_BLEND);
  const GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_DEPTH_TEST);
  glBindFramebuffer(GL_FRAMEBUFFER, m_window);
  glViewport(0, 0, m_width, m_height);
  glUseProgram(m_program);
  glUniform1i(glGetUniformLocation(m_program, "tex"), 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_texture);
  glBindVertexArray(m_vertexArray);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glBindVertexArray(static_cast<GLuint>(vertexArray));
  glBindTexture(GL_TEXTURE_2D, 0);
  glUseProgram(0);
  if (scissor)
    glEnable(GL_SCISSOR_TEST);
  if (blend)
    glEnable(GL_BLEND);
  if (depth)
    glEnable(GL_DEPTH_TEST);
}

} // namespace KODI::PLATFORM::PS5
