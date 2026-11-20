#ifndef GH_AUDIO_MANAGER_SM_MEDIA_MONITOR_HPP
#define GH_AUDIO_MANAGER_SM_MEDIA_MONITOR_HPP

#include "MediaState.hpp"

// Thin wrapper around the Windows Global System Media Transport Controls (SMTC).
//
// A single worker thread (MSTA apartment) owns all WinRT/COM objects: it polls
// the current system media session every half second and executes transport /
// seek commands posted from the UI thread. The palette reads a thread-safe
// snapshot with GetState(). The monitor lives as long as the palette does
// (Start in the dialog constructor, Stop in the dialog destructor).
class SmMediaMonitor
{
public:
    // Create the singleton and start the worker thread (idempotent).
    static void Start (void);
    // Stop the worker thread and destroy the singleton (idempotent).
    static void Stop (void);
    // Thread-safe snapshot of the current media session.
    static MediaState GetState (void);

    // Post transport / seek commands (executed on the worker thread).
    static void TransportPlay (void);
    static void TransportPause (void);
    static void TransportPrevious (void);
    static void TransportNext (void);
    // Step the playback position by a number of seconds (negative = back).
    static void TransportStepSeconds (int32_t deltaSeconds);

private:
    SmMediaMonitor (void);
    ~SmMediaMonitor (void);

    struct Impl;
    Impl* impl;

    static SmMediaMonitor* s_instance;
};

#endif // GH_AUDIO_MANAGER_SM_MEDIA_MONITOR_HPP
