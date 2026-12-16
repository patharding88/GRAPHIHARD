#include "GHFormulaDialog.hpp"
#include "ResourceIds.hpp"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

// --- Formula evaluator ----------------------------------------------------------
// Recursive descent parser. Grammar:
//   expr   := term (('+' | '-') term)*
//   term   := factor (('*' | '/') factor)*
//   factor := ('+' | '-') factor | '(' expr ')' | number
//   number := digits ['.' digits]
// Division by zero and malformed input both report failure ("Error").

namespace
{
struct Parser
{
    const std::string& s;
    size_t pos;

    explicit Parser (const std::string& in) : s (in), pos (0) {}

    void SkipWs ()
    {
        while (pos < s.size () && (s [pos] == ' ' || s [pos] == '\t' || s [pos] == '\r' || s [pos] == '\n'))
            pos++;
    }

    bool ParseNumber (double& v)
    {
        size_t start = pos;
        int digits = 0;
        double val = 0.0;
        double scale = 1.0;
        bool inFrac = false;
        while (pos < s.size ()) {
            char c = s [pos];
            if (std::isdigit (static_cast<unsigned char> (c))) {
                if (!inFrac)
                    val = val * 10.0 + static_cast<double> (c - '0');
                else {
                    scale /= 10.0;
                    val += static_cast<double> (c - '0') * scale;
                }
                digits++;
                pos++;
                if (digits > 15)
                    return false;   // too many digits for a reliable double
            } else if (c == '.' && !inFrac && pos != start) {
                inFrac = true;
                pos++;
            } else
                break;
        }
        if (pos == start)
            return false;
        v = val;
        return true;
    }

    bool ParseFactor (double& v)
    {
        SkipWs ();
        if (pos >= s.size ())
            return false;
        if (s [pos] == '+') {
            pos++;
            return ParseFactor (v);
        }
        if (s [pos] == '-') {
            pos++;
            double r;
            if (!ParseFactor (r))
                return false;
            v = -r;
            return true;
        }
        if (s [pos] == '(') {
            pos++;
            double r;
            if (!ParseExpr (r))
                return false;
            SkipWs ();
            if (pos >= s.size () || s [pos] != ')')
                return false;
            pos++;
            v = r;
            return true;
        }
        return ParseNumber (v);
    }

    bool ParseTerm (double& v)
    {
        double f;
        if (!ParseFactor (f))
            return false;
        v = f;
        for (;;) {
            SkipWs ();
            if (pos < s.size () && s [pos] == '*') {
                pos++;
                double r;
                if (!ParseFactor (r))
                    return false;
                v *= r;
            } else if (pos < s.size () && s [pos] == '/') {
                pos++;
                double r;
                if (!ParseFactor (r))
                    return false;
                if (r == 0.0)
                    return false;   // division by zero -> error
                v /= r;
            } else
                break;
        }
        return true;
    }

    bool ParseExpr (double& v)
    {
        double t;
        if (!ParseTerm (t))
            return false;
        v = t;
        for (;;) {
            SkipWs ();
            if (pos < s.size () && s [pos] == '+') {
                pos++;
                double r;
                if (!ParseTerm (r))
                    return false;
                v += r;
            } else if (pos < s.size () && s [pos] == '-') {
                pos++;
                double r;
                if (!ParseTerm (r))
                    return false;
                v -= r;
            } else
                break;
        }
        return true;
    }
};
}

bool GHFormulaDialog::EvaluateFormula (const std::string& text, double& value)
{
    std::string in = text;
    for (char& c : in)
        if (c == ',')
            c = '.';   // accept a decimal comma as well
    Parser p (in);
    double v;
    if (!p.ParseExpr (v))
        return false;
    p.SkipWs ();
    if (p.pos != in.size ())
        return false;   // trailing garbage
    value = v;
    return true;
}

// Convert a GS::UniString to an ASCII std::string (formulas and results are ASCII-only).
static std::string UniToAscii (const GS::UniString& s)
{
    std::string out;
    GS::USize len = s.GetLength ();
    GS::UniChar::Layout* buf = s.CopyUStr ();
    if (buf != nullptr) {
        for (GS::USize i = 0; i < len; i++)
            out += (buf [i] < 128) ? static_cast<char> (buf [i]) : '?';
        delete[] buf;
    }
    return out;
}

// Copy text to the Windows clipboard as UTF-16.
static void CopyToClipboard (const GS::UniString& text)
{
    GS::USize len = text.GetLength ();
    GS::UniChar::Layout* src = text.CopyUStr ();
    if (src == nullptr)
        return;
    HGLOBAL hMem = GlobalAlloc (GMEM_MOVEABLE, (static_cast<DWORD> (len) + 1) * sizeof (wchar_t));
    if (hMem == nullptr) {
        delete[] src;
        return;
    }
    wchar_t* pMem = static_cast<wchar_t*> (GlobalLock (hMem));
    if (pMem == nullptr) {
        delete[] src;
        GlobalFree (hMem);
        return;
    }
    for (GS::USize i = 0; i < len; i++)
        pMem [i] = static_cast<wchar_t> (src [i]);
    pMem [len] = L'\0';
    delete[] src;
    GlobalUnlock (hMem);
    if (!OpenClipboard (nullptr)) {
        GlobalFree (hMem);
        return;
    }
    EmptyClipboard ();
    if (!SetClipboardData (CF_UNICODETEXT, hMem))
        GlobalFree (hMem);
    CloseClipboard ();
}

// Plain numeric text (no separators) - used for the clipboard.
static GS::UniString FormatPlainDouble (double v)
{
    char buf [64];
    if (v >= -1.0e15 && v <= 1.0e15 && v == static_cast<double> (static_cast<long long> (v)))
        snprintf (buf, sizeof (buf), "%lld", static_cast<long long> (v));
    else
        snprintf (buf, sizeof (buf), "%.10g", v);
    return GS::UniString (buf);
}

// Group the digits of an (optionally negative) integer part with thousands
// separators: "1712" -> "1,712", "-2256" -> "-2,256".
static std::string GroupThousands (std::string digits)
{
    bool neg = !digits.empty () && digits [0] == '-';
    if (neg)
        digits.erase (0, 1);
    std::string out;
    int count = 0;
    for (auto it = digits.rbegin (); it != digits.rend (); ++it) {
        if (count > 0 && count % 3 == 0)
            out += ',';
        out += *it;
        count++;
    }
    if (neg)
        out += '-';
    std::reverse (out.begin (), out.end ());
    return out;
}

// Reference style: thousands separators, at least two decimals when fractional
// (e.g. "1,712.50", "1,000", "3.50").
GS::UniString GHFormulaDialog::FormatResult (double v)
{
    if (!std::isfinite (v))
        return GS::UniString ("Error");
    if (v == 0.0)
        return GS::UniString ("0");

    if (std::fabs (v) >= 1.0e15 || std::fabs (v) < 1.0e-9) {
        char buf [64];
        snprintf (buf, sizeof (buf), "%.6g", v);
        return GS::UniString (buf);
    }

    // Integral values: no decimal part.
    double rounded = std::round (v);
    if (std::fabs (v - rounded) < 1.0e-9) {
        std::string d = GroupThousands (std::to_string (static_cast<long long> (rounded)));
        return GS::UniString (d.c_str ());
    }

    // Fractional: trim trailing zeros, pad to two decimals, group the integer part.
    char buf [64];
    snprintf (buf, sizeof (buf), "%.10f", v);
    std::string s (buf);
    if (s.find ('.') != std::string::npos) {
        while (!s.empty () && s.back () == '0')
            s.pop_back ();
        if (!s.empty () && s.back () == '.')
            s.pop_back ();
        size_t dot = s.find ('.');
        size_t frac = s.size () - dot - 1;
        if (frac < 2)
            s += std::string (2 - frac, '0');
    }
    size_t dot = s.find ('.');
    std::string intPart = (dot == std::string::npos) ? s : s.substr (0, dot);
    intPart = GroupThousands (intPart);
    std::string out = intPart;
    if (dot != std::string::npos)
        out += s.substr (dot);
    return GS::UniString (out.c_str ());
}

GS::Ref<GHFormulaDialog> GHFormulaDialog::instance;

const GS::Guid& GHFormulaDialog::PaletteGuid ()
{
    static GS::Guid guid ("C4A7D2E9-3F5B-4C81-A0D6-9E2B7F4A1C58");
    return guid;
}

Int32 GHFormulaDialog::PaletteRefId ()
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
    return dir + L"\\GHFormula.open";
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
    const int n = ::wsprintfA (line, "%02u:%02u:%02u GHFormula %s\r\n",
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

GSErrCode GHFormulaDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHFormulaDialog::GHFormulaDialog () :
    DG::Palette (ACAPI_GetOwnResModule (), GHFormulaPaletteResId, ACAPI_GetOwnResModule (), PaletteGuid ()),
    formulaEdit (GetReference (), FormulaEditId),
    resultItem (GetReference (), ResultId),
    btnCopy (GetReference (), CopyId),
    btnEquals (GetReference (), EqualsId),
    resultText (""),
    rawResult ()
{
    Attach (*this);
    AttachToAllItems (*this);
    BeginEventProcessing ();
    resultItem.SetText (GS::UniString (""));
    resultItem.Invalidate ();
}

GHFormulaDialog::~GHFormulaDialog ()
{
    EndEventProcessing ();
}

void GHFormulaDialog::NoteAppQuit ()
{
    appQuitting = true;
    TraceStartup ("quit");
    LoadIntent ();
    if (paletteLeftOpen)
        SaveOpenState (true);
}

void GHFormulaDialog::RestoreIfLeftOpen ()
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

void GHFormulaDialog::ShowPalette ()
{
    paletteLeftOpen = true;
    intentLoaded = true;
    SaveOpenState (true);
    TraceStartup ("Show()");
    Show ();
    SetMenuChecked (true);
}

void GHFormulaDialog::HidePalette ()
{
    Hide ();
    SetMenuChecked (false);
}

bool GHFormulaDialog::IsShownOnScreen () const
{
    HWND hwnd = reinterpret_cast<HWND> (GetWindow ());
    return hwnd != nullptr && ::IsWindowVisible (hwnd) != FALSE;
}

void GHFormulaDialog::CloseByUser ()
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

void GHFormulaDialog::ToggleFromMenu ()
{
    if (!HasInstance ())
        CreateInstance ();
    if (GetInstance ().IsShownOnScreen ())
        GetInstance ().CloseByUser ();
    else
        GetInstance ().ShowPalette ();
}

bool GHFormulaDialog::HasInstance ()
{
    return instance != nullptr;
}

void GHFormulaDialog::CreateInstance ()
{
    if (!HasInstance ()) {
        instance = new GHFormulaDialog ();
        ACAPI_KeepInMemory (true);
    }
}

GHFormulaDialog& GHFormulaDialog::GetInstance ()
{
    DBASSERT (HasInstance ());
    return *instance;
}

void GHFormulaDialog::DestroyInstance ()
{
    instance = nullptr;
}

void GHFormulaDialog::RefreshResult ()
{
    resultItem.SetText (resultText);
    resultItem.Invalidate ();   // force repaint so GRC static text updates reliably
}

void GHFormulaDialog::Evaluate ()
{
    std::string text = UniToAscii (formulaEdit.GetText ());
    double v;
    if (text.empty ()) {
        resultText = GS::UniString ("");
        rawResult.clear ();
    } else if (EvaluateFormula (text, v)) {
        resultText = FormatResult (v);
        rawResult = UniToAscii (FormatPlainDouble (v));
    } else {
        resultText = GS::UniString ("Error");
        rawResult.clear ();
    }
    RefreshResult ();
}

void GHFormulaDialog::ApplyCopy ()
{
    if (rawResult.empty ())
        return;
    CopyToClipboard (GS::UniString (rawResult.c_str ()));
}

void GHFormulaDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
    // Canonical DGLib pattern (see GHCalculatorDialog):
    // identify the button by pointer, not by GetId().
    const DG::ButtonItem* src = ev.GetSource ();
    if (src == &btnEquals)
        Evaluate ();
    else if (src == &btnCopy)
        ApplyCopy ();
}

void GHFormulaDialog::TextEditChanged (const DG::TextEditChangeEvent&)
{
    Evaluate ();
}

void GHFormulaDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
    CloseByUser ();
    *accepted = true;
}

void GHFormulaDialog::PanelOpened (const DG::PanelOpenEvent&)
{
    SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
    formulaEdit.SetFocus ();
}
