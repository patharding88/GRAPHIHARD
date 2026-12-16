#include "GHAudioManagerDialog.hpp"
#include "ResourceIds.hpp"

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

// ArchiCAD does not send OpenPalette on a cold start, and quitting hides the
// palette before it asks. The file is written as soon as the palette is shown
// and cleared only when the user closes it while it is still on screen.
static bool paletteLeftOpen = false;
static bool appQuitting = false;

static std::wstring OpenStatePath ()
{
    wchar_t appData[MAX_PATH] = {};
    if (::GetEnvironmentVariableW (L"APPDATA", appData, MAX_PATH) == 0)
        return std::wstring ();
    const std::wstring dir = std::wstring (appData) + L"\\GraphiHard";
    ::CreateDirectoryW (dir.c_str (), nullptr);
    return dir + L"\\GHAudioManager.open";
}

static void SaveOpenState (bool open)
{
    const std::wstring path = OpenStatePath ();
    if (path.empty ())
        return;
    HANDLE file = ::CreateFileW (path.c_str (), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    const char mark = open ? '1' : '0';
    DWORD wrote = 0;
    ::WriteFile (file, &mark, 1, &wrote, nullptr);
    ::CloseHandle (file);
}

static bool LoadOpenState ()
{
    const std::wstring path = OpenStatePath ();
    if (path.empty ())
        return false;
    HANDLE file = ::CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    char mark = 0;
    DWORD got = 0;
    ::ReadFile (file, &mark, 1, &got, nullptr);
    ::CloseHandle (file);
    return got == 1 && mark == '1';
}

// ArchiCAD asks IsPaletteVisible while the palette is being registered.
// The saved open state has to be loaded before that, or OpenPalette is
// never sent and the dock stays empty.
static bool intentLoaded = false;
static bool hiddenTemporarily = false;

static void TraceStartup (const char* msg)
{
    wchar_t appData[MAX_PATH] = {};
    if (::GetEnvironmentVariableW (L"APPDATA", appData, MAX_PATH) == 0)
        return;
    const std::wstring path = std::wstring (appData) + L"\\GraphiHard\\palette-startup.log";
    HANDLE file = ::CreateFileW (path.c_str (), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    SYSTEMTIME st;
    ::GetLocalTime (&st);
    char line[240];
    const int n = ::wsprintfA (line, "%02u:%02u:%02u GHAudioManager %s\r\n",
        st.wHour, st.wMinute, st.wSecond, msg);
    DWORD wrote = 0;
    ::WriteFile (file, line, static_cast<DWORD> (n), &wrote, nullptr);
    ::CloseHandle (file);
}

static void LoadIntent ()
{
    if (intentLoaded)
        return;
    intentLoaded = true;
    paletteLeftOpen = LoadOpenState ();
    TraceStartup (paletteLeftOpen ? "intent-yes" : "intent-no");
}

GSErrCode GHAudioManagerDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
    if (referenceID == PaletteRefId ()) {
        switch (messageID) {
            case APIPalMsg_OpenPalette:
                TraceStartup ("open-palette");
                if (!HasInstance ())
                    CreateInstance ();
                GetInstance ().ShowPalette ();
                break;
            case APIPalMsg_ClosePalette:
                TraceStartup ("close-palette");
                hiddenTemporarily = false;
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().HidePalette ();
                break;
            case APIPalMsg_HidePalette_Begin:
                if (HasInstance () && GetInstance ().IsVisible ()) {
                    hiddenTemporarily = true;
                    GetInstance ().HidePalette ();
                } else {
                    hiddenTemporarily = false;
                }
                break;
            case APIPalMsg_HidePalette_End:
                if (!appQuitting && hiddenTemporarily && HasInstance () && !GetInstance ().IsVisible ())
                    GetInstance ().ShowPalette ();
                hiddenTemporarily = false;
                break;
            case APIPalMsg_DisableItems_Begin:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().DisableItems ();
                break;
            case APIPalMsg_DisableItems_End:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().EnableItems ();
                break;
            case APIPalMsg_IsPaletteVisible: {
                const bool visible = HasInstance () && GetInstance ().IsVisible ();
                TraceStartup (visible ? "query-yes" : "query-no");
                *(reinterpret_cast<bool*> (param)) = visible;
                break;
            }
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

void GHAudioManagerDialog::NoteAppQuit ()
{
    appQuitting = true;
    TraceStartup ("quit");
    LoadIntent ();
    if (paletteLeftOpen)
        SaveOpenState (true);
}

void GHAudioManagerDialog::RestoreIfLeftOpen ()
{
    LoadIntent ();
}

static void SetMenuChecked (bool checked)
{
#ifdef ServerMainVers_2700
    API_MenuItemRef itemRef = {};
    itemRef.menuResID = ID_ADDON_MENU;
    itemRef.itemIndex = 1;
    GSFlags flags = 0;
    if (ACAPI_MenuItem_GetMenuItemFlags (&itemRef, &flags) != NoError)
        return;
    if (checked)
        flags |= API_MenuItemChecked;
    else
        flags &= ~API_MenuItemChecked;
    ACAPI_MenuItem_SetMenuItemFlags (&itemRef, &flags);
#else
    (void) checked;
#endif
}

void GHAudioManagerDialog::ShowPalette ()
{
    paletteLeftOpen = true;
    intentLoaded = true;
    SaveOpenState (true);
    TraceStartup ("Show()");
    Show ();
    SetMenuChecked (true);
}

void GHAudioManagerDialog::HidePalette ()
{
    Hide ();
    SetMenuChecked (false);
}

bool GHAudioManagerDialog::IsShownOnScreen () const
{
    HWND hwnd = reinterpret_cast<HWND> (GetWindow ());
    return hwnd != nullptr && ::IsWindowVisible (hwnd) != FALSE;
}

void GHAudioManagerDialog::CloseByUser ()
{
    // Quit hides the palette before the close box fires, and a palette can
    // also sit "open" in DG while the dock is not drawing it. Neither of
    // those is the user closing it, so only a window that is really on
    // screen is allowed to clear the saved state.
    if (!appQuitting && IsShownOnScreen ()) {
        paletteLeftOpen = false;
        intentLoaded = true;
        SaveOpenState (false);
        TraceStartup ("user-close");
    }
    HidePalette ();
}

void GHAudioManagerDialog::ToggleFromMenu ()
{
    if (!HasInstance ())
        CreateInstance ();
    if (GetInstance ().IsShownOnScreen ())
        GetInstance ().CloseByUser ();
    else
        GetInstance ().ShowPalette ();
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
