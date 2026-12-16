#include "GHAudioManagerDialog.hpp"

#include <windows.h>
#include <string>

#include "UniStringWStringConversion.hpp"

namespace
{
constexpr wchar_t kTimerWindowClass [] = L"GHAudioManagerTimerWindow";

static ATOM RegisterTimerWindowClass ()
{
    WNDCLASSEXW wc {};
    wc.cbSize = sizeof (wc);
    wc.lpfnWndProc = GHAudioManagerDialog::TimerWndProc;
    wc.hInstance = ::GetModuleHandleW (nullptr);
    wc.lpszClassName = kTimerWindowClass;
    return ::RegisterClassExW (&wc);
}
}

GS::Ref<GHAudioManagerDialog> GHAudioManagerDialog::instance;

const GS::Guid& GHAudioManagerDialog::PaletteGuid ()
{
    // Distinct fixed GUID from GH Formula - docking identity is per palette.
    static GS::Guid guid ("7B3E6C14-8D2A-4F5B-9E0C-4A6D2F8B7E31");
    return guid;
}

Int32 GHAudioManagerDialog::PaletteRefId ()
{
    static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
    return refId;
}

// Survives Hide and DestroyInstance. ArchiCAD asks IsPaletteVisible on quit
// after the palette has already been hidden, and only sends OpenPalette next
// launch when this is true. Cleared only when the user closes the palette.
static bool paletteLeftOpen = false;

GSErrCode GHAudioManagerDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
    if (referenceID == PaletteRefId ()) {
        switch (messageID) {
            case APIPalMsg_OpenPalette:
                if (!HasInstance ())
                    CreateInstance ();
                GetInstance ().ShowPalette ();
                break;
            case APIPalMsg_ClosePalette:
            case APIPalMsg_HidePalette_Begin:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().HidePalette ();
                break;
            case APIPalMsg_HidePalette_End:
                if (paletteLeftOpen && HasInstance () && !GetInstance ().IsVisible ())
                    GetInstance ().ShowPalette ();
                break;
            case APIPalMsg_DisableItems_Begin:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().DisableItems ();
                break;
            case APIPalMsg_DisableItems_End:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().EnableItems ();
                break;
            case APIPalMsg_IsPaletteVisible:
                *(reinterpret_cast<bool*> (param)) = paletteLeftOpen;
                break;
            default:
                break;
        }
    }
    return NoError;
}

GHAudioManagerDialog::GHAudioManagerDialog () :
    DG::Palette (ACAPI_GetOwnResModule (), GHAudioManagerPaletteResId, ACAPI_GetOwnResModule (), PaletteGuid ()),
    titleItem (GetReference (), TitleId),
    btnSkipBack (GetReference (), SkipBackId),
    btnStepBack (GetReference (), StepBackId),
    btnPlay (GetReference (), PlayId),
    btnStepFwd (GetReference (), StepFwdId),
    btnSkipFwd (GetReference (), SkipFwdId),
    m_lastTitle (""),
    m_playingShown (false),
    m_stepsEnabled (false),
    m_timerWindow (nullptr)
{
    Attach (*this);
    AttachToAllItems (*this);
    BeginEventProcessing ();

    // DGLib has no built-in timer; a hidden helper window receives the
    // WM_TIMER refresh tick on the UI thread.
    m_timerWindow = CreateTimerWindow ();
    if (m_timerWindow)
        ::SetTimer (m_timerWindow, kTimerId, kTimerIntervalMs, nullptr);

    // The monitor lives as long as the palette does.
    SmMediaMonitor::Start ();
    RefreshUI ();
}

GHAudioManagerDialog::~GHAudioManagerDialog ()
{
    EndEventProcessing ();

    if (m_timerWindow) {
        ::KillTimer (m_timerWindow, kTimerId);
        ::DestroyWindow (m_timerWindow);
        m_timerWindow = nullptr;
    }

    SmMediaMonitor::Stop ();
}

void GHAudioManagerDialog::ShowPalette ()
{
    paletteLeftOpen = true;
    Show ();
}

void GHAudioManagerDialog::HidePalette ()
{
    Hide ();
}

void GHAudioManagerDialog::CloseByUser ()
{
    paletteLeftOpen = false;
    HidePalette ();
}

bool GHAudioManagerDialog::HasInstance ()
{
    return instance != nullptr;
}

void GHAudioManagerDialog::CreateInstance ()
{
    if (!HasInstance ()) {
        instance = new GHAudioManagerDialog ();
        ACAPI_KeepInMemory (true);
    }
}

GHAudioManagerDialog& GHAudioManagerDialog::GetInstance ()
{
    DBASSERT (HasInstance ());
    return *instance;
}

void GHAudioManagerDialog::DestroyInstance ()
{
    instance = nullptr;
}

HWND GHAudioManagerDialog::CreateTimerWindow ()
{
    RegisterTimerWindowClass ();
    HWND hwnd = ::CreateWindowExW (
        0, kTimerWindowClass, L"GH Audio Manager refresh timer",
        WS_POPUP, 0, 0, 0, 0,
        nullptr, nullptr,
        ::GetModuleHandleW (nullptr), this);
    if (hwnd)
        ::SetWindowLongPtrW (hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR> (this));
    return hwnd;
}

LRESULT CALLBACK GHAudioManagerDialog::TimerWndProc (HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_TIMER && wParam == kTimerId) {
        GHAudioManagerDialog* self = reinterpret_cast<GHAudioManagerDialog*> (
            ::GetWindowLongPtrW (hwnd, GWLP_USERDATA));
        if (self)
            self->RefreshUI ();
        return 0;
    }
    if (msg == WM_DESTROY)
        return 0;
    return ::DefWindowProcW (hwnd, msg, wParam, lParam);
}

void GHAudioManagerDialog::RefreshUI ()
{
    MediaState state = SmMediaMonitor::GetState ();

    // Row 1: current track title.
    GS::UniString title (GS::UniString ("No media playing"));
    if (state.hasSession && !state.title.empty ())
        title = GS::ToUniString (state.title);
    if (title != m_lastTitle) {
        titleItem.SetText (title);
        titleItem.Invalidate ();
        m_lastTitle = title;
    }

    // Transport row: the 10 s step buttons are enabled only while the
    // current session supports seeking (some sources, e.g. live streams,
    // do not).
    bool stepsEnabled = state.hasSession && state.canSeek;
    if (stepsEnabled != m_stepsEnabled) {
        btnStepBack.SetStatus (stepsEnabled);
        btnStepFwd.SetStatus (stepsEnabled);
        m_stepsEnabled = stepsEnabled;
    }

    // Play/pause button label follows the playback state.
    if (state.playing != m_playingShown)
        UpdatePlayLabel (state.playing);
}

void GHAudioManagerDialog::UpdatePlayLabel (bool playing)
{
    btnPlay.SetText (playing ? GS::UniString ("||") : GS::UniString (">"));
    btnPlay.Invalidate ();
    m_playingShown = playing;
}

void GHAudioManagerDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
    // Canonical DGLib pattern (see GHCalculatorDialog / GHFormulaDialog):
    // identify the button by pointer, not by GetId().
    const DG::ButtonItem* src = ev.GetSource ();
    MediaState state = SmMediaMonitor::GetState ();

    if (src == &btnSkipBack) {
        if (state.hasSession && state.canBack)
            SmMediaMonitor::TransportPrevious ();
    } else if (src == &btnStepBack) {
        if (state.hasSession && state.canSeek)
            SmMediaMonitor::TransportStepSeconds (-kStepSeconds);
    } else if (src == &btnPlay) {
        if (state.hasSession && state.playing && state.canPause)
            SmMediaMonitor::TransportPause ();
        else if (state.hasSession && state.canPlay)
            SmMediaMonitor::TransportPlay ();
    } else if (src == &btnStepFwd) {
        if (state.hasSession && state.canSeek)
            SmMediaMonitor::TransportStepSeconds (kStepSeconds);
    } else if (src == &btnSkipFwd) {
        if (state.hasSession && state.canSkip)
            SmMediaMonitor::TransportNext ();
    }
}

void GHAudioManagerDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
    CloseByUser ();
    *accepted = true;
}

void GHAudioManagerDialog::PanelOpened (const DG::PanelOpenEvent&)
{
    SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
    RefreshUI ();
}
