#include "GHCalculatorDialog.hpp"
#include "ResourceIds.hpp"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

static double Calc (double a, char op, double b)
{
    switch (op) {
        case '+': return a + b;
        case '-': return a - b;
        case '*': return a * b;
        case '/': return (b != 0.0) ? a / b : 0.0;
    }
    return a;
}

// Convert a GS::UniString to a UTF-8 std::string (calculator values are ASCII-only).
static std::string ToAscii (const GS::UniString& s)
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

GS::Ref<GHCalculatorDialog> GHCalculatorDialog::instance;

const GS::Guid& GHCalculatorDialog::PaletteGuid ()
{
    static GS::Guid guid ("7B3E5A1C-8D4F-4A6E-B9C2-6E0F1A2B3C4D");
    return guid;
}

Int32 GHCalculatorDialog::PaletteRefId ()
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
    return dir + L"\\GHCalculator.open";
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
    const int n = ::wsprintfA (line, "%02u:%02u:%02u GHCalculator %s\r\n",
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

GSErrCode GHCalculatorDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHCalculatorDialog::GHCalculatorDialog () :
    DG::Palette (ACAPI_GetOwnResModule (), GHPaletteResId, ACAPI_GetOwnResModule (), PaletteGuid ()),
    expr (GetReference (), ExprId),
    display (GetReference (), DisplayId),
    btnClear (GetReference (), ClearId),
    btnBackspace (GetReference (), BackspaceId),
    btnPercent (GetReference (), PercentId),
    btnDivide (GetReference (), DivideId),
    btnD7 (GetReference (), D7Id),
    btnD8 (GetReference (), D8Id),
    btnD9 (GetReference (), D9Id),
    btnMultiply (GetReference (), MultiplyId),
    btnD4 (GetReference (), D4Id),
    btnD5 (GetReference (), D5Id),
    btnD6 (GetReference (), D6Id),
    btnMinus (GetReference (), MinusId),
    btnD1 (GetReference (), D1Id),
    btnD2 (GetReference (), D2Id),
    btnD3 (GetReference (), D3Id),
    btnPlus (GetReference (), PlusId),
    btnCopy (GetReference (), CopyId),
    btnD0 (GetReference (), D0Id),
    btnDot (GetReference (), DotId),
    btnEquals (GetReference (), EqualsId),
    raw (0),
    digitCount (0),
    dotPos (0),
    hasDot (false),
    sign (1),
    acc (0.0),
    op (0),
    pct (0.0),
    hasPct (false),
    entering (false),
    justCalculated (false),
    exprText (),
    exprBase ()
{
    Attach (*this);
    AttachToAllItems (*this);
    BeginEventProcessing ();
    entering = true;
    RefreshDisplay ();
    RefreshExpr (exprText);
}

GHCalculatorDialog::~GHCalculatorDialog ()
{
    EndEventProcessing ();
}

void GHCalculatorDialog::ResetEntry ()
{
    raw = 0;
    digitCount = 0;
    dotPos = 0;
    hasDot = false;
    sign = 1;
    hasPct = false;
    pct = 0.0;
}

void GHCalculatorDialog::NoteAppQuit ()
{
    appQuitting = true;
    TraceStartup ("quit");
    LoadIntent ();
    if (paletteLeftOpen)
        SaveOpenState (true);
}

void GHCalculatorDialog::RestoreIfLeftOpen ()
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

void GHCalculatorDialog::ShowPalette ()
{
    paletteLeftOpen = true;
    intentLoaded = true;
    SaveOpenState (true);
    TraceStartup ("Show()");
    Show ();
    SetMenuChecked (true);
}

void GHCalculatorDialog::HidePalette ()
{
    Hide ();
    SetMenuChecked (false);
}

bool GHCalculatorDialog::IsShownOnScreen () const
{
    HWND hwnd = reinterpret_cast<HWND> (GetWindow ());
    return hwnd != nullptr && ::IsWindowVisible (hwnd) != FALSE;
}

void GHCalculatorDialog::CloseByUser ()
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

void GHCalculatorDialog::ToggleFromMenu ()
{
    if (!HasInstance ())
        CreateInstance ();
    if (GetInstance ().IsShownOnScreen ())
        GetInstance ().CloseByUser ();
    else
        GetInstance ().ShowPalette ();
}

bool GHCalculatorDialog::HasInstance ()
{
    return instance != nullptr;
}

void GHCalculatorDialog::CreateInstance ()
{
    if (!HasInstance ()) {
        instance = new GHCalculatorDialog ();
        ACAPI_KeepInMemory (true);
    }
}

GHCalculatorDialog& GHCalculatorDialog::GetInstance ()
{
    DBASSERT (HasInstance ());
    return *instance;
}

void GHCalculatorDialog::DestroyInstance ()
{
    instance = nullptr;
}

void GHCalculatorDialog::RefreshDisplay ()
{
    RefreshDisplay (FormatEntry ());
}

void GHCalculatorDialog::RefreshDisplay (const GS::UniString& text)
{
    display.SetText (text);
    display.Invalidate ();   // force repaint so GRC static text updates reliably
}

void GHCalculatorDialog::RefreshExpr (const GS::UniString& text)
{
    expr.SetText (text);
    expr.Invalidate ();
}

void GHCalculatorDialog::RefreshExprLive ()
{
    if (op == 0 || !entering)
        return;
    exprText = GS::UniString ((exprBase + " " + std::string (1, op) + " " + ToAscii (FormatEntry ())).c_str ());
    RefreshExpr (exprText);
}

double GHCalculatorDialog::EntryValue () const
{
    double v = (double) raw;
    if (hasDot) {
        int fracLen = digitCount - dotPos;   // digits after the dot
        for (int i = 0; i < fracLen; i++)
            v /= 10.0;
    }
    return (double) sign * v;
}

GS::UniString GHCalculatorDialog::FormatEntry () const
{
    std::string digits;
    long long v = raw;
    if (v == 0)
        digits = "0";
    else
        while (v > 0) {
            digits.insert (digits.begin (), static_cast<char> ('0' + static_cast<int> (v % 10)));
            v /= 10;
        }
    if (static_cast<int> (digits.size ()) < digitCount)
        digits.insert (digits.begin (), digitCount - static_cast<int> (digits.size ()), '0');

    std::string out;
    if (sign < 0)
        out = "-";
    if (hasDot) {
        out += digits.substr (0, dotPos);
        out += '.';
        out += digits.substr (dotPos);
    } else
        out += digits;

    return GS::UniString (out.c_str ());
}

// Plain numeric text (no separators) - used for the clipboard.
static GS::UniString FormatPlain (double v)
{
    char buf [64];
    if (v >= -1.0e15 && v <= 1.0e15 && v == (double) (long long) v)
        snprintf (buf, sizeof (buf), "%lld", static_cast<long long> (v));
    else
        snprintf (buf, sizeof (buf), "%.10g", v);
    return GS::UniString (buf);
}

// Reference style: thousands separators, at least two decimals when fractional
// (e.g. "1,712.50", "1,000", "3.50").
GS::UniString GHCalculatorDialog::FormatDouble (double v) const
{
    std::string s = ToAscii (FormatPlain (v));
    bool exponential = s.find ('e') != std::string::npos || s.find ('E') != std::string::npos;
    if (!exponential) {
        size_t dot = s.find ('.');
        if (dot != std::string::npos) {
            size_t frac = s.size () - dot - 1;
            if (frac < 2)
                s += std::string (2 - frac, '0');
        }
        std::string intPart = (dot == std::string::npos) ? s : s.substr (0, dot);
        bool neg = !intPart.empty () && intPart [0] == '-';
        std::string digits = neg ? intPart.substr (1) : intPart;
        bool allDigits = !digits.empty ();
        for (size_t i = 0; i < digits.size (); i++)
            if (digits [i] < '0' || digits [i] > '9') {
                allDigits = false;
                break;
            }
        if (allDigits && digits.size () > 3) {
            std::string grouped;
            for (size_t i = 0; i < digits.size (); i++) {
                if (i > 0 && (digits.size () - i) % 3 == 0)
                    grouped += ',';
                grouped += digits [i];
            }
            std::string out = (neg ? "-" : "") + grouped;
            if (dot != std::string::npos)
                out += s.substr (dot);
            s = out;
        }
    }
    return GS::UniString (s.c_str ());
}

void GHCalculatorDialog::ApplyDigit (int d)
{
    if (justCalculated) {      // start fresh after '='
        ResetEntry ();
        acc = 0.0;
        op = 0;
        justCalculated = false;
        exprBase = "";
        exprText = GS::UniString ("");
        RefreshExpr (exprText);
    } else if (!entering) {    // first digit of the second operand: keep pending operator
        ResetEntry ();
        justCalculated = false;
    }
    if (digitCount >= 15)
        return;
    raw = raw * 10 + d;
    digitCount++;
    if (!hasDot)
        dotPos = digitCount;
    entering = true;
    RefreshDisplay ();
    RefreshExprLive ();
}

void GHCalculatorDialog::ApplyDot ()
{
    if (justCalculated) {      // start fresh after '='
        ResetEntry ();
        acc = 0.0;
        op = 0;
        justCalculated = false;
        exprBase = "";
        exprText = GS::UniString ("");
        RefreshExpr (exprText);
    } else if (!entering) {    // '.' starting the second operand: keep pending operator
        ResetEntry ();
        justCalculated = false;
    }
    if (hasDot)
        return;
    hasDot = true;
    dotPos = digitCount;
    entering = true;
    RefreshDisplay ();
    RefreshExprLive ();
}

void GHCalculatorDialog::ApplyOperator (char newOp)
{
    std::string operandText;
    if (entering) {
        double operand = EntryValue ();
        if (op != 0)
            acc = Calc (acc, op, operand);
        else
            acc = operand;
        operandText = ToAscii (FormatDouble (operand));
        if (exprBase.empty ())
            exprBase = operandText;
        else
            exprBase += std::string (" ") + op + std::string (" ") + operandText;
    } else if (hasPct && op != 0) {
        double operand = pct;
        acc = Calc (acc, op, pct);
        operandText = ToAscii (FormatDouble (operand));
        if (exprBase.empty ())
            exprBase = operandText;
        else
            exprBase += std::string (" ") + op + std::string (" ") + operandText;
    }
    hasPct = false;
    op = newOp;
    ResetEntry ();
    entering = false;
    justCalculated = false;
    exprText = GS::UniString ((exprBase + " " + std::string (1, newOp) + " ").c_str ());
    RefreshExpr (exprText);
    RefreshDisplay (FormatDouble (acc));
}

void GHCalculatorDialog::ApplyEquals ()
{
    if (op == 0)
        return;
    char sym = op;
    double cur = hasPct ? pct : (entering ? EntryValue () : acc);
    acc = Calc (acc, op, cur);
    op = 0;
    hasPct = false;
    ResetEntry ();
    entering = false;
    justCalculated = true;
    exprText = GS::UniString ((exprBase + " " + std::string (1, sym) + " " + ToAscii (FormatDouble (cur))).c_str ());
    exprBase = "";
    RefreshExpr (exprText);
    RefreshDisplay (FormatDouble (acc));
}

void GHCalculatorDialog::ApplyClear ()
{
    ResetEntry ();
    acc = 0.0;
    op = 0;
    entering = true;
    justCalculated = false;
    exprBase = "";
    exprText.Clear ();
    RefreshExpr (exprText);
    RefreshDisplay ();
}

void GHCalculatorDialog::ApplyBackspace ()
{
    if (!entering || justCalculated)
        return;
    if (hasDot && digitCount == dotPos) {   // trailing dot: remove the dot itself
        hasDot = false;
        RefreshDisplay ();
        RefreshExprLive ();
        return;
    }
    if (digitCount == 0)
        return;
    raw /= 10;
    digitCount--;
    RefreshDisplay ();
    RefreshExprLive ();
}

void GHCalculatorDialog::ApplyCopy ()
{
    double v;
    if (entering)
        v = EntryValue ();
    else if (hasPct)
        v = pct;
    else
        v = acc;
    CopyToClipboard (FormatPlain (v));
    exprText = "Copied to clipboard";
    RefreshExpr (exprText);
}

void GHCalculatorDialog::ApplyPercent ()
{
    double cur = EntryValue ();
    if (op == '+' || op == '-' || op == '*')
        cur = acc * cur / 100.0;
    else if (op == '/' && cur != 0.0)
        cur = acc / (cur / 100.0);
    else
        cur = cur / 100.0;
    pct = cur;
    hasPct = true;
    entering = false;
    justCalculated = false;
    RefreshDisplay (FormatDouble (pct));
}

void GHCalculatorDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
    // Canonical DGLib pattern (see DG_Test/OwnerDrawnListBoxPalette, UserItemDialog):
    // identify the button by pointer, not by GetId().
    const DG::ButtonItem* src = ev.GetSource ();
    if (src == &btnClear)          ApplyClear ();
    else if (src == &btnBackspace) ApplyBackspace ();
    else if (src == &btnPercent)   ApplyPercent ();
    else if (src == &btnCopy)      ApplyCopy ();
    else if (src == &btnDot)       ApplyDot ();
    else if (src == &btnEquals)    ApplyEquals ();
    else if (src == &btnDivide)    ApplyOperator ('/');
    else if (src == &btnMultiply)  ApplyOperator ('*');
    else if (src == &btnMinus)     ApplyOperator ('-');
    else if (src == &btnPlus)      ApplyOperator ('+');
    else if (src == &btnD0)        ApplyDigit (0);
    else if (src == &btnD1)        ApplyDigit (1);
    else if (src == &btnD2)        ApplyDigit (2);
    else if (src == &btnD3)        ApplyDigit (3);
    else if (src == &btnD4)        ApplyDigit (4);
    else if (src == &btnD5)        ApplyDigit (5);
    else if (src == &btnD6)        ApplyDigit (6);
    else if (src == &btnD7)        ApplyDigit (7);
    else if (src == &btnD8)        ApplyDigit (8);
    else if (src == &btnD9)        ApplyDigit (9);
}

void GHCalculatorDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
    CloseByUser ();
    *accepted = true;
}

void GHCalculatorDialog::PanelOpened (const DG::PanelOpenEvent&)
{
    SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
    RefreshDisplay ();
    RefreshExpr (exprText);
}
