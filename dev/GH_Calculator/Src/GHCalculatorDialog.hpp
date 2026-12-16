#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

#include <string>

#define GHPaletteResId 32700

// --- Class declaration: GHCalculatorDialog --------------------------------------

class GHCalculatorDialog final : public DG::Palette,
                                 public DG::PanelObserver,
                                 public DG::ButtonItemObserver,
                                 public DG::CompoundItemObserver
{
    enum ItemIds
    {
        ExprId = 1,
        DisplayId = 2,
        ClearId = 3, BackspaceId = 4, PercentId = 5, DivideId = 6,
        D7Id = 7, D8Id = 8, D9Id = 9, MultiplyId = 10,
        D4Id = 11, D5Id = 12, D6Id = 13, MinusId = 14,
        D1Id = 15, D2Id = 16, D3Id = 17, PlusId = 18,
        CopyId = 19, D0Id = 20, DotId = 21, EqualsId = 22
    };

    DG::RightText expr;
    DG::RightText display;
    DG::Button btnClear, btnBackspace, btnPercent, btnDivide;
    DG::Button btnD7, btnD8, btnD9, btnMultiply;
    DG::Button btnD4, btnD5, btnD6, btnMinus;
    DG::Button btnD1, btnD2, btnD3, btnPlus;
    DG::Button btnCopy, btnD0, btnDot, btnEquals;

    long long raw;         // digits of the number currently being typed
    int digitCount;        // number of digits typed
    int dotPos;            // number of integer-part digits when hasDot
    bool hasDot;
    int sign;
    double acc;            // accumulator
    char op;               // 0 = none, otherwise '+', '-', '*', '/'
    double pct;            // pending percent result (Windows-calc semantics)
    bool hasPct;
    bool entering;         // display shows a number being typed
    bool justCalculated;   // display shows a result
    GS::UniString exprText;    // small line above the display, e.g. "1,000 + 3.50 + 250"
    std::string exprBase;      // committed part of the expression, e.g. "1,000 + 3.50"

    void ApplyDigit (int d);
    void ApplyDot ();
    void ApplyOperator (char newOp);
    void ApplyEquals ();
    void ApplyClear ();
    void ApplyBackspace ();
    void ApplyCopy ();
    void ApplyPercent ();
    void ResetEntry ();
    GS::UniString FormatEntry () const;
    GS::UniString FormatDouble (double v) const;
    double EntryValue () const;

    void RefreshDisplay ();
    void RefreshDisplay (const GS::UniString& text);
    void RefreshExpr (const GS::UniString& text);
    void RefreshExprLive ();

    static GS::Ref<GHCalculatorDialog> instance;
    GHCalculatorDialog ();

public:
    ~GHCalculatorDialog () override;

    // Dockable palette identity (fixed GUID required by ArchiCAD for docking).
    static const GS::Guid& PaletteGuid ();
    static Int32 PaletteRefId ();
    static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

    static bool HasInstance ();
    static void CreateInstance ();
    static GHCalculatorDialog& GetInstance ();
    static void DestroyInstance ();

    void ShowPalette ();
    void HidePalette ();
    bool IsShownOnScreen () const;
    void CloseByUser ();
    static void ToggleFromMenu ();
    static void NoteAppQuit ();
    static void RestoreIfLeftOpen ();

    virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
    virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
    virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
};
