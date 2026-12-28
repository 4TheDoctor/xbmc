/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include <sys/param.h>
#include <sys/mount.h>

// The console does not tell a title what is mounted. libbluray walks that list to turn a device into its
// folder; with nothing in it, it keeps the path it was given.
extern "C" int getfsstat(struct statfs* buf, long bufsize, int mode)
{
  (void)buf;
  (void)bufsize;
  (void)mode;
  return 0;
}
