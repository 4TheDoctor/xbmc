/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <array>

#include "system_gl.h"

/*!
 * \brief A drop of glass, lit by what is really on the screen.
 *
 * Draws a box of glass with gl_shader_frag_glass.glsl over the picture drawn so far. What a skin draws
 * after the glass does not light it.
 *
 * The picture must be a texture of the framebuffer in use, not the window itself: the graphics chip can
 * read a texture where it is, while some drivers copy a window with the processor, pixel by pixel. Only
 * two small things are taken from it, by drawing: what is right behind the glass, as it is, and the whole
 * picture 270 lines high and smaller, which is all the light needs.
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
   * \param clear how much is seen through it, 0 (tinted) to 1 (clear)
   * \return false if the picture is not a texture; nothing is drawn then
   */
  bool Draw(GLuint program,
            float x1,
            float y1,
            float x2,
            float y2,
            int width,
            int height,
            float alpha,
            float clear);

private:
  struct Target
  {
    GLuint texture{0};
    GLuint framebuffer{0};
    int width{0};
    int height{0};
  };
  struct Area
  {
    int x, y, width, height;
  };
  static constexpr int LEVELS = 8; // the picture 270 lines high, and seven halves of it

  bool Prepare(int width, int height);
  bool Resize(Target& target, int width, int height, GLint filter);
  void Take(GLuint picture, const Area& behind, int width, int height);
  void Shrink(GLuint from,
              int fromWidth,
              int fromHeight,
              const Area& source,
              const Target& to,
              const Area& area);
  void Quad();
  void Release();
  static void Release(Target& target);

  Target m_behind;
  std::array<Target, 2> m_light; // every other size in each: one is read while the next is drawn
  std::array<Area, LEVELS> m_areas{};
  GLuint m_copy{0};
  GLuint m_shrink{0};
  GLuint m_quad{0};
  int m_width{0};
  int m_height{0};
  bool m_failed{false};
};
