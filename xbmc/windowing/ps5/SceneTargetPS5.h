/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */
#pragma once

#include "system_gl.h"

namespace KODI::PLATFORM::PS5
{

/*!
 * \brief A picture of its own for the frame, shown on the window when it is done.
 *
 * What a skin draws as glass (CGUIGlassGL) has to read the frame drawn so far. The PS5's OpenGL reads a
 * texture on the graphics chip, but copies the window with the processor, pixel by pixel: 465 ms a frame
 * in 4K. So while there is glass on the screen the frame is drawn into a texture. Without glass
 * nothing changes: it goes straight to the window.
 */
class CSceneTargetPS5
{
public:
  explicit CSceneTargetPS5(GLuint window = 0);
  CSceneTargetPS5(const CSceneTargetPS5&) = delete;
  CSceneTargetPS5& operator=(const CSceneTargetPS5&) = delete;
  ~CSceneTargetPS5();

  /*!
   * \brief Choose where the frame that begins is drawn, and bind it.
   * \return true if it is the texture
   */
  bool Begin(bool wanted, int width, int height);
  //! Draw the texture on the window, point by point; nothing if the frame went to the window.
  void Show();
  //! Free everything; the OpenGL context must still be there.
  void Release();
  GLuint Framebuffer() const { return m_active ? m_framebuffer : 0; }

private:
  bool Create(int width, int height);

  const GLuint m_window;
  GLuint m_framebuffer{0};
  GLuint m_texture{0};
  GLuint m_depth{0};
  GLuint m_program{0};
  GLuint m_vertexArray{0};
  GLuint m_quad{0};
  int m_width{0};
  int m_height{0};
  bool m_active{false};
  bool m_failed{false};
};

//! The framebuffer of the picture in use; 0 while the frame goes straight to the window.
unsigned int SceneFramebuffer();

} // namespace KODI::PLATFORM::PS5
