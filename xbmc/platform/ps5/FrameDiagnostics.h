/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>

/*
 * kodi-video-debug: where the GUI thread's time goes besides drawing. Shared
 * code records here, CWinSystemPS5GLContext reports and clears it.
 */
namespace KODI::PLATFORM::PS5::FRAME_DIAGNOSTICS
{
using Clock = std::chrono::steady_clock;

inline bool IsEnabled()
{
  static const bool enabled = std::getenv("KODI_PS5_VIDEO_DEBUG") != nullptr;
  return enabled;
}

class CCounter
{
public:
  struct Values
  {
    unsigned count;
    double totalMs;
    double maxMs;
  };

  void Add(Clock::duration elapsed)
  {
    const auto us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
    m_count.fetch_add(1, std::memory_order_relaxed);
    m_totalUs.fetch_add(us, std::memory_order_relaxed);
    uint64_t max = m_maxUs.load(std::memory_order_relaxed);
    while (us > max && !m_maxUs.compare_exchange_weak(max, us, std::memory_order_relaxed))
    {
    }
  }

  Values Take()
  {
    return {m_count.exchange(0, std::memory_order_relaxed),
            static_cast<double>(m_totalUs.exchange(0, std::memory_order_relaxed)) / 1000.0,
            static_cast<double>(m_maxUs.exchange(0, std::memory_order_relaxed)) / 1000.0};
  }

private:
  std::atomic<unsigned> m_count{0};
  std::atomic<uint64_t> m_totalUs{0};
  std::atomic<uint64_t> m_maxUs{0};
};

inline CCounter outsideRender; // GUI thread, from one present to the next frame's start
inline CCounter externalCalls; // GUI thread, waiting while add-ons call into Kodi
inline CCounter guiUploads; // textures uploaded by the GUI thread
inline CCounter backgroundUploads; // textures uploaded by the image loaders

class CScopedTimer
{
public:
  explicit CScopedTimer(CCounter& counter)
    : m_counter(counter), m_start(IsEnabled() ? Clock::now() : Clock::time_point{})
  {
  }
  ~CScopedTimer()
  {
    if (m_start != Clock::time_point{})
      m_counter.Add(Clock::now() - m_start);
  }
  CScopedTimer(const CScopedTimer&) = delete;
  CScopedTimer& operator=(const CScopedTimer&) = delete;

private:
  CCounter& m_counter;
  const Clock::time_point m_start;
};
} // namespace KODI::PLATFORM::PS5::FRAME_DIAGNOSTICS
