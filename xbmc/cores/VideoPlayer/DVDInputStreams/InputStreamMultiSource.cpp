/*
 *  Copyright (C) 2005-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "InputStreamMultiSource.h"

#include "DVDFactoryInputStream.h"
#include "DVDInputStreamFile.h"
#include "cores/VideoPlayer/Interface/TimingConstants.h"
#include "filesystem/IFileTypes.h"
#include "network/NetworkFileItemClassify.h"
#include "utils/StringUtils.h"
#include "utils/log.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>

using namespace KODI;
using namespace XFILE;

namespace
{
/*! \brief How much later than the video an audio file plays, in DVD_TIME_BASE. The item says it in
 *  whole milliseconds, next to the file's name: CVariant reads neither a sign nor decimals from text.
 */
double GetTimeShift(const CFileItem& item, const std::string& filename)
{
  std::string key{"externalaudio:1"};
  for (unsigned int i = 1; item.HasProperty(key); key = StringUtils::Format("externalaudio:{}", ++i))
  {
    if (item.GetProperty(key).asString() == filename)
      return DVD_MSEC_TO_TIME(std::atoi(item.GetProperty(key + ":shift").asString().c_str()));
  }
  return 0.0;
}
} // namespace

CInputStreamMultiSource::CInputStreamMultiSource(IVideoPlayer* pPlayer, const CFileItem& fileitem, const std::vector<std::string>& filenames) : InputStreamMultiStreams(DVDSTREAM_TYPE_MULTIFILES, fileitem),
  m_pPlayer(pPlayer),
  m_filenames(filenames)
{
}

CInputStreamMultiSource::~CInputStreamMultiSource()
{
  Close();
}

void CInputStreamMultiSource::Abort()
{
  for (const auto& iter : m_InputStreams)
    iter->Abort();
}

void CInputStreamMultiSource::Close()
{
  m_InputStreams.clear();
  m_timeShifts.clear();
  CDVDInputStream::Close();
}

BitstreamStats CInputStreamMultiSource::GetBitstreamStats() const
{
  return m_stats;
}

int CInputStreamMultiSource::GetBlockSize()
{
  return 0;
}

bool CInputStreamMultiSource::GetCacheStatus(XFILE::SCacheStatus *status)
{
  return false;
}

int64_t CInputStreamMultiSource::GetLength()
{
  int64_t length = 0;
  for (const auto& iter : m_InputStreams)
  {
    length = std::max(length, iter->GetLength());
  }

  return length;
}

bool CInputStreamMultiSource::IsEOF()
{
  if (m_InputStreams.empty())
    return true;

  for (const auto& iter : m_InputStreams)
  {
    if (!(iter->IsEOF()))
      return false;
  }

  return true;
}

CDVDInputStream::ENextStream CInputStreamMultiSource::NextStream()
{
  bool eOF = IsEOF();
  if (m_InputStreams.empty() || eOF)
    return NEXTSTREAM_NONE;


  CDVDInputStream::ENextStream next;
  for (const auto& iter : m_InputStreams)
  {
    next = iter->NextStream();
    if (next != NEXTSTREAM_NONE)
      return next;
  }

  return NEXTSTREAM_RETRY;
}

bool CInputStreamMultiSource::Open()
{
  if (!m_pPlayer || m_filenames.empty())
    return false;

  for (unsigned int i = 0; i < m_filenames.size(); i++)
  {
    CFileItem fileitem = CFileItem(m_filenames[i], false);
    fileitem.SetMimeTypeForInternetFile();
    InputStreamPtr inputstream;
    // Each file with a cache takes the whole cache size again, more than a console has to spare
    if (i > 0 && NETWORK::IsInternetStream(fileitem))
      inputstream = std::make_shared<CDVDInputStreamFile>(
          fileitem, READ_TRUNCATED | READ_BITRATE | READ_NO_CACHE);
    else
      inputstream = CDVDFactoryInputStream::CreateInputStream(m_pPlayer, fileitem);
    if (!inputstream)
    {
      CLog::Log(LOGERROR,
                "CDVDPlayer::OpenInputStream - unable to create input stream for file [{}]",
                m_filenames[i]);
      continue;
    }

    if (!inputstream->Open())
    {
      CLog::Log(LOGERROR, "CDVDPlayer::OpenInputStream - error opening file [{}]", m_filenames[i]);
      continue;
    }
    m_InputStreams.push_back(inputstream);
    if (i > 0)
      m_timeShifts[inputstream] = GetTimeShift(m_item, m_filenames[i]);
  }
  return !m_InputStreams.empty();
}

int CInputStreamMultiSource::Read(uint8_t* buf, int buf_size)
{
  return -1;
}

int64_t CInputStreamMultiSource::Seek(int64_t offset, int whence)
{
  return -1;
}

void CInputStreamMultiSource::SetReadRate(uint32_t rate)
{
  for (const auto& iter : m_InputStreams)
    iter->SetReadRate(rate);
}

bool CInputStreamMultiSource::IsStreaming() const
{
  return std::ranges::any_of(m_InputStreams,
                             [](const auto& ptr) { return ptr != nullptr && ptr->IsStreaming(); });
}
