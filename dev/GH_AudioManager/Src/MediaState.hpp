#ifndef GH_AUDIO_MANAGER_MEDIA_STATE_HPP
#define GH_AUDIO_MANAGER_MEDIA_STATE_HPP

#include <cstdint>
#include <string>

// Snapshot of the current system media session, published by SmMediaMonitor
// (worker thread) and consumed by the palette UI thread.
struct MediaState
{
    bool hasSession = false;   // a media session is currently present
    bool playing = false;      // playback status is "Playing"
    bool canPlay = false;      // SMTC reports the Play command as enabled
    bool canPause = false;     // SMTC reports the Pause command as enabled
    bool canBack = false;      // SMTC reports the Previous command as enabled
    bool canSkip = false;      // SMTC reports the Next command as enabled
    bool canSeek = false;      // SMTC reports the position as seekable
    int32_t percent = -1;      // playback position as % of the track; -1 = unknown
    std::wstring title;        // current track title (empty when none reported)
};

#endif // GH_AUDIO_MANAGER_MEDIA_STATE_HPP
