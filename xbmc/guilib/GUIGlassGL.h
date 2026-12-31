/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "system_gl.h"

/*!
 * \brief A drop of glass, lit by what is really on the screen.
 *
 * Copies the picture drawn so far, with its smaller and smaller versions, and draws a box of glass
 * over it with gl_shader_frag_glass.glsl. What a skin draws after the glass does not light it.
 */
class CGUIGlassGL
{
public:
  CGUIGlassGL() = default;
  CGUIGlassGL(const CGUIGlassGL&) = delete;
  CGUIGlassGL& operator=(const CGUIGlassGL&) = delete;
  ~CGUIGlassGL();

  /*!
   * \brief Draw the glass into the framebuffer in use.
   * \param program the glass shader, in use and with its matrices set
   * \param x1,y1,x2,y2 the box, in pixels from the top left of the screen
   * \param width,height size of the screen, in pixels
   * \param alpha how much of the glass is there, 0 to 1
   * \return false if the picture could not be copied; nothing is drawn then
   */
  bool Draw(GLuint program,
            float x1,
            float y1,
            float x2,
            float y2,
            int width,
            int height,
            float alpha);

private:
  bool CopyScreen(int width, int height);
  void Release();

  GLuint m_texture{0};
  GLuint m_framebuffer{0};
  int m_width{0};
  int m_height{0};
  bool m_failed{false};
};
