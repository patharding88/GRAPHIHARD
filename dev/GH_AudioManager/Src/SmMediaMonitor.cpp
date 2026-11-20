#include "SmMediaMonitor.hpp"

#include <winrt/base.h>
#include <winrt/windows.foundation.h>
#include <winrt/windows.media.control.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace
{
constexpr int32_t kPollIntervalMs = 500;
}

SmMediaMonitor* SmMediaMonitor::s_instance = nullptr;
static std::mutex s_instanceMutex;

struct SmMediaMonitor::Impl
{
    std::thread worker;
    std::atomic<bool> running { false };

    std::mutex stateMutex;
    MediaState state;

    std::mutex actionMutex;
    std::condition_variable wake;
    std::deque<std::function<void ()>> actions;

    // SMTC objects - owned by (and only touched on) the worker thread.
    // The 24H2 C++/WinRT projection classes have no default constructor,
    // only nullptr_t / void* ones - hence the explicit { nullptr }.
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager manager { nullptr };
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession session { nullptr };
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionMediaProperties mediaProperties { nullptr };

    // Event subscriptions (worker-thread-only). Some players (notably
    // Chromium-based ones like Edge) only push position updates on seek /
    // track change, so the poll alone is too slow to react - subscribing to
    // the session events makes the palette refresh instantly the moment the
    // source reports anything.
    winrt::event_token timelineChangedToken;
    winrt::event_token mediaPropertiesChangedToken;
    winrt::event_token playbackInfoChangedToken;
    winrt::event_token currentSessionChangedToken;
    bool sessionEventsSubscribed = false;
    bool currentSessionChangedSubscribed = false;

    void UnsubscribeSessionEvents ()
    {
        if (session && sessionEventsSubscribed)
        {
            // The projection shares one method name for add/remove:
            // passing the token selects the remove overload.
            session.TimelinePropertiesChanged (timelineChangedToken);
            session.MediaPropertiesChanged (mediaPropertiesChangedToken);
            session.PlaybackInfoChanged (playbackInfoChangedToken);
            sessionEventsSubscribed = false;
        }
    }

    void SubscribeSessionEvents ()
    {
        // Caller guarantees: session is non-null and no events are
        // currently subscribed. The handlers run on a thread-pool thread,
        // so they only Post() (thread-safe) - no SMTC calls in-handler.
        auto self = this;
        timelineChangedToken = session.TimelinePropertiesChanged ([self] (auto &&, auto &&) {
            self->Post ([self] { self->Refresh (); });
        });
        mediaPropertiesChangedToken = session.MediaPropertiesChanged ([self] (auto &&, auto &&) {
            self->Post ([self] { self->Refresh (); });
        });
        playbackInfoChangedToken = session.PlaybackInfoChanged ([self] (auto &&, auto &&) {
            self->Post ([self] { self->Refresh (); });
        });
        sessionEventsSubscribed = true;
    }

    void UnsubscribeCurrentSessionChanged ()
    {
        if (manager && currentSessionChangedSubscribed)
        {
            manager.CurrentSessionChanged (currentSessionChangedToken);
            currentSessionChangedSubscribed = false;
        }
    }

    void Post (std::function<void ()> action)
    {
        {
            std::lock_guard<std::mutex> lock (actionMutex);
            actions.push_back (std::move (action));
        }
        wake.notify_one ();
    }

    void Worker ()
    {
        winrt::init_apartment (winrt::apartment_type::multi_threaded);

        for (;;)
        {
            bool hasAction = false;
            std::function<void ()> action;
            {
                std::unique_lock<std::mutex> lock (actionMutex);
                if (actions.empty ())
                    wake.wait_for (lock, std::chrono::milliseconds (kPollIntervalMs));
                if (!actions.empty ())
                {
                    action = std::move (actions.front ());
                    actions.pop_front ();
                    hasAction = true;
                }
            }

            if (!running.load ())
                break;

            if (hasAction)
            {
                try
                {
                    action ();
                }
                catch (...)
                {
                    // The transport command is not supported by the current
                    // session (or the session vanished mid-call); the next
                    // poll tick recovers the state.
                }
            }
            else
            {
                try
                {
                    Refresh ();
                }
                catch (...)
                {
                    // SMTC can be transiently unavailable (session being
                    // torn down, no media running); retry on the next tick.
                }
            }
        }

        UnsubscribeSessionEvents ();
        UnsubscribeCurrentSessionChanged ();
        winrt::uninit_apartment ();
    }

    void Refresh ()
    {
        if (!manager)
        {
            auto managerOp = winrt::Windows::Media::Control::
                GlobalSystemMediaTransportControlsSessionManager::RequestAsync ();
            manager = managerOp.get ();
        }

        auto current = manager.GetCurrentSession ();
        if (!current)
        {
            UnsubscribeSessionEvents ();
            session = nullptr;
            mediaProperties = nullptr;
            MediaState emptyState;
            std::lock_guard<std::mutex> lock (stateMutex);
            state = emptyState;
            return;
        }

        // Fires when the active session changes (the user picks another
        // app or track in the system media flyout) - nothing else would
        // notice that.
        if (!currentSessionChangedSubscribed)
        {
            auto self = this;
            currentSessionChangedToken = manager.CurrentSessionChanged ([self] (auto &&, auto &&) {
                self->Post ([self] { self->Refresh (); });
            });
            currentSessionChangedSubscribed = true;
        }

        // Re-subscribe the session events on every poll (a few cheap
        // local COM calls). That way we never hold tokens for a
        // superseded session object and need no identity comparison.
        UnsubscribeSessionEvents ();
        session = current;
        SubscribeSessionEvents ();

        // Always re-fetch the media properties: players (e.g. Spotify)
        // keep the SAME session object alive when the track changes, so a
        // cached properties object would keep reporting the previous
        // track's title. TryGetMediaPropertiesAsync is a cheap local call
        // - re-querying it every 500 ms poll (plus the
        // MediaPropertiesChanged event) keeps the title fresh without a
        // separate metadata refresh timer.
        auto propsOp = session.TryGetMediaPropertiesAsync ();
        mediaProperties = propsOp.get ();

        MediaState next;
        next.hasSession = true;

        if (mediaProperties)
        {
            auto title = mediaProperties.Title ();
            if (title.size () > 0)
                next.title.assign (title.c_str ());
        }

        auto playbackInfo = session.GetPlaybackInfo ();
        next.playing = playbackInfo.PlaybackStatus () ==
            winrt::Windows::Media::Control::
            GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;

        auto controls = playbackInfo.Controls ();
        next.canPlay = controls.IsPlayEnabled ();
        next.canPause = controls.IsPauseEnabled ();
        next.canBack = controls.IsPreviousEnabled ();
        next.canSkip = controls.IsNextEnabled ();
        next.canSeek = controls.IsPlaybackPositionEnabled ();

        // Playback position is no longer displayed (the seek slider was
        // replaced by 10 s step buttons), so MediaState.percent is left
        // at its -1 default.
        std::lock_guard<std::mutex> lock (stateMutex);
        state = next;
    }

    void TryPlay ()
    {
        if (session)
            session.TryPlayAsync ().get ();
    }

    void TryPause ()
    {
        if (session)
            session.TryPauseAsync ().get ();
    }

    void TryPrevious ()
    {
        if (session)
            session.TrySkipPreviousAsync ().get ();
    }

    void TryNext ()
    {
        if (session)
            session.TrySkipNextAsync ().get ();
    }

    void TryStepSeconds (int32_t deltaSeconds)
    {
        if (!session)
            return;

        auto timeline = session.GetTimelineProperties ();
        int64_t startTicks = timeline.StartTime ().count ();
        int64_t endTicks = timeline.EndTime ().count ();
        int64_t positionTicks = timeline.Position ().count ();

        // TimeSpan is in 100 ns units: 100 000 000 ticks per second.
        constexpr int64_t kTicksPerSecond = 100000000;
        int64_t targetTicks = positionTicks + deltaSeconds * kTicksPerSecond;
        if (targetTicks < startTicks)
            targetTicks = startTicks;
        if (targetTicks > endTicks)
            targetTicks = endTicks;

        session.TryChangePlaybackPositionAsync (targetTicks).get ();
    }
};

SmMediaMonitor::SmMediaMonitor ()
    : impl (new Impl)
{
    impl->running = true;
    impl->worker = std::thread ([this] { impl->Worker (); });
}

SmMediaMonitor::~SmMediaMonitor ()
{
    impl->running = false;
    impl->wake.notify_all ();
    if (impl->worker.joinable ())
        impl->worker.join ();
    delete impl;
    impl = nullptr;
}

void SmMediaMonitor::Start ()
{
    std::lock_guard<std::mutex> lock (s_instanceMutex);
    if (!s_instance)
        s_instance = new SmMediaMonitor ();
}

void SmMediaMonitor::Stop ()
{
    SmMediaMonitor* inst = nullptr;
    {
        std::lock_guard<std::mutex> lock (s_instanceMutex);
        inst = s_instance;
        s_instance = nullptr;
    }
    if (inst)
        delete inst;
}

MediaState SmMediaMonitor::GetState ()
{
    SmMediaMonitor* inst = nullptr;
    {
        std::lock_guard<std::mutex> lock (s_instanceMutex);
        inst = s_instance;
    }
    if (!inst)
        return MediaState ();
    std::lock_guard<std::mutex> lock (inst->impl->stateMutex);
    return inst->impl->state;
}

void SmMediaMonitor::TransportPlay ()
{
    std::lock_guard<std::mutex> lock (s_instanceMutex);
    if (s_instance)
        s_instance->impl->Post ([inst = s_instance] {
            if (inst->impl)
                inst->impl->TryPlay ();
        });
}

void SmMediaMonitor::TransportPause ()
{
    std::lock_guard<std::mutex> lock (s_instanceMutex);
    if (s_instance)
        s_instance->impl->Post ([inst = s_instance] {
            if (inst->impl)
                inst->impl->TryPause ();
        });
}

void SmMediaMonitor::TransportPrevious ()
{
    std::lock_guard<std::mutex> lock (s_instanceMutex);
    if (s_instance)
        s_instance->impl->Post ([inst = s_instance] {
            if (inst->impl)
                inst->impl->TryPrevious ();
        });
}

void SmMediaMonitor::TransportNext ()
{
    std::lock_guard<std::mutex> lock (s_instanceMutex);
    if (s_instance)
        s_instance->impl->Post ([inst = s_instance] {
            if (inst->impl)
                inst->impl->TryNext ();
        });
}

void SmMediaMonitor::TransportStepSeconds (int32_t deltaSeconds)
{
    std::lock_guard<std::mutex> lock (s_instanceMutex);
    if (s_instance)
        s_instance->impl->Post ([inst = s_instance, deltaSeconds] {
            if (inst->impl)
                inst->impl->TryStepSeconds (deltaSeconds);
        });
}
