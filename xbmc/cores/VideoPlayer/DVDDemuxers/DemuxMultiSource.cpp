/*
 *  Copyright (C) 2005-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "DemuxMultiSource.h"

#include "DVDDemuxUtils.h"
#include "DVDFactoryDemuxer.h"
#include "DVDInputStreams/DVDInputStream.h"
#include "Util.h"
#include "cores/VideoPlayer/Interface/TimingConstants.h"
#include "utils/log.h"

#include <algorithm>


CDemuxMultiSource::CDemuxMultiSource() = default;

CDemuxMultiSource::~CDemuxMultiSource()
{
  Dispose();
}

void CDemuxMultiSource::Abort()
{
  for (auto& iter : m_demuxerMap)
    iter.second->Abort();
}

void CDemuxMultiSource::Dispose()
{
  while (!m_demuxerQueue.empty())
  {
    m_demuxerQueue.pop();
  }

  m_demuxerMap.clear();
  m_DemuxerToInputStreamMap.clear();
  m_pInput = NULL;

}

bool CDemuxMultiSource::EnableStream(int64_t demuxerId, int id, bool enable)
{
  auto iter = m_demuxerMap.find(demuxerId);
  if (iter != m_demuxerMap.end())
  {
    DemuxPtr demuxer = iter->second;
    return demuxer->EnableStream(demuxerId, id, enable);
  }
  return false;
}

void CDemuxMultiSource::Flush()
{
  for (auto& iter : m_demuxerMap)
    iter.second->Flush();
}

int CDemuxMultiSource::GetNrOfStreams() const
{
  int streamsCount = 0;
  for (auto& iter : m_demuxerMap)
    streamsCount += iter.second->GetNrOfStreams();

  return streamsCount;
}

CDemuxStream* CDemuxMultiSource::GetStream(int64_t demuxerId, int iStreamId) const
{
  auto iter = m_demuxerMap.find(demuxerId);
  if (iter != m_demuxerMap.end())
  {
    return iter->second->GetStream(demuxerId, iStreamId);
  }
  else
    return NULL;
}

std::vector<CDemuxStream*> CDemuxMultiSource::GetStreams() const
{
  std::vector<CDemuxStream*> streams;

  for (auto& iter : m_demuxerMap)
  {
    for (auto& stream : iter.second->GetStreams())
    {
      streams.push_back(stream);
    }
  }
  return streams;
}

std::string CDemuxMultiSource::GetStreamCodecName(int64_t demuxerId, int iStreamId)
{
  auto iter = m_demuxerMap.find(demuxerId);
  if (iter != m_demuxerMap.end())
  {
    return iter->second->GetStreamCodecName(demuxerId, iStreamId);
  }
  else
    return "";
};

int CDemuxMultiSource::GetStreamLength()
{
  int length = 0;
  for (auto& iter : m_demuxerMap)
  {
    length = std::max(length, iter.second->GetStreamLength());
  }

  return length;
}

bool CDemuxMultiSource::Open(const std::shared_ptr<CDVDInputStream>& pInput)
{
  if (!pInput)
    return false;

  m_pInput = std::dynamic_pointer_cast<InputStreamMultiStreams>(pInput);

  if (!m_pInput)
    return false;

  auto iter = m_pInput->m_InputStreams.begin();
  while (iter != m_pInput->m_InputStreams.end())
  {
    DemuxPtr demuxer = DemuxPtr(CDVDFactoryDemuxer::CreateDemuxer((*iter)));
    if (!demuxer)
    {
      iter = m_pInput->m_InputStreams.erase(iter);
    }
    else
    {
      SetMissingStreamDetails(demuxer);

      m_demuxerMap[demuxer->GetDemuxerId()] = demuxer;
      m_DemuxerToInputStreamMap[demuxer] = *iter;
      m_demuxerQueue.emplace(-1.0, demuxer);
      ++iter;
    }
  }
  return !m_demuxerMap.empty();
}

bool CDemuxMultiSource::Reset()
{
  bool ret = true;
  for (auto& iter : m_demuxerMap)
  {
    if (!iter.second->Reset())
      ret = false;
  }
  return ret;
}

DemuxPacket* CDemuxMultiSource::Read()
{
  if (m_demuxerQueue.empty())
    return NULL;

  const double lastTime = m_demuxerQueue.top().first;
  DemuxPtr currentDemuxer = m_demuxerQueue.top().second;
  m_demuxerQueue.pop();

  if (!currentDemuxer)
    return NULL;

  const double shift = GetTimeShift(currentDemuxer);
  DemuxPacket* packet = currentDemuxer->Read();
  if (packet && shift != 0.0)
  {
    const auto shifted = [shift](double time)
    { return time == DVD_NOPTS_VALUE ? time : time + shift; };

    // What would play before the video starts is never heard
    while (packet && packet->pts != DVD_NOPTS_VALUE && shifted(packet->pts) < 0.0)
    {
      CDVDDemuxUtils::FreeDemuxPacket(packet);
      packet = currentDemuxer->Read();
    }
    if (packet)
    {
      packet->pts = shifted(packet->pts);
      packet->dts = shifted(packet->dts);
    }
  }

  if (packet)
  {
    double readTime = 0;
    if (packet->dts != DVD_NOPTS_VALUE)
      readTime = packet->dts;
    else
      readTime = packet->pts;
    // An empty packet has no time, which counts as the latest there is: keep the demuxer's turn
    if (readTime == DVD_NOPTS_VALUE)
      readTime = lastTime;
    m_demuxerQueue.emplace(readTime, currentDemuxer);
  }
  else
  {
    auto input = m_DemuxerToInputStreamMap.find(currentDemuxer);
    if (input != m_DemuxerToInputStreamMap.end())
    {
      if (input->second->IsEOF())
      {
        CLog::Log(LOGDEBUG, "{} - Demuxer for file {} is at eof, removed it from the queue",
                  __FUNCTION__, CURL::GetRedacted(currentDemuxer->GetFileName()));
      }
      else    //maybe add an error counter?
        m_demuxerQueue.emplace(-1.0, currentDemuxer);
    }
  }

  return packet;
}

bool CDemuxMultiSource::SeekTime(double time, bool backwards, double* startpts)
{
  DemuxQueue demuxerQueue = DemuxQueue();
  bool ret = false;
  for (auto& iter : m_demuxerMap)
  {
    // Always back to the keyframe before: ahead of it the video would land seconds after the audio,
    // whose packets are all keyframes. The player drops what comes before the time asked for.
    const double shift = GetTimeShift(iter.second);
    double pts = DVD_NOPTS_VALUE;
    if (iter.second->SeekTime(std::max(0.0, time - shift * 1000.0 / DVD_TIME_BASE), true, &pts))
    {
      if (pts != DVD_NOPTS_VALUE)
        pts += shift;
      demuxerQueue.emplace(pts == DVD_NOPTS_VALUE ? -1.0 : pts, iter.second);
      if (startpts && !ret)
        *startpts = pts;
      CLog::Log(LOGDEBUG, "{} - starting demuxer from: {:f}", __FUNCTION__, time);
      ret = true;
    }
    else
    {
      CLog::Log(LOGDEBUG, "{} - failed to start demuxing from: {:f}", __FUNCTION__, time);
    }
  }
  m_demuxerQueue = demuxerQueue;
  return ret;
}

double CDemuxMultiSource::GetTimeShift(const DemuxPtr& demuxer) const
{
  const auto input = m_DemuxerToInputStreamMap.find(demuxer);
  if (!m_pInput || input == m_DemuxerToInputStreamMap.end())
    return 0.0;

  const auto shift = m_pInput->m_timeShifts.find(input->second);
  return shift == m_pInput->m_timeShifts.end() ? 0.0 : shift->second;
}

void CDemuxMultiSource::SetMissingStreamDetails(const DemuxPtr& demuxer)
{
  std::string baseFileName = m_pInput->GetFileName();
  std::string fileName = demuxer->GetFileName();
  for (auto& stream : demuxer->GetStreams())
  {
    ExternalStreamInfo info = CUtil::GetExternalStreamDetailsFromFilename(baseFileName, fileName);

    if (stream->flags == StreamFlags::FLAG_NONE)
    {
      stream->flags = static_cast<StreamFlags>(info.flag);
    }
    if (stream->language.IsEmpty())
    {
      stream->language = info.language;
    }
  }
}
