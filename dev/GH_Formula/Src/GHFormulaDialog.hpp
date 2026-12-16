#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGStaticItem.hpp"
#include "DGEditControl.hpp"
#include "DGUtility.hpp"

#include <string>

#define GHFormulaPaletteResId 32700

// --- Class declaration: GHFormulaDialog ----------------------------------------

class GHFormulaDialog final : public DG::Palette,
                              public DG::PanelObserver,
                              public DG::ButtonItemObserver,
                              public DG::CompoundItemObserver,
                              public DG::TextEditBaseObserver
{
    enum ItemIds
    {
        FormulaLabelId = 1,
        FormulaEditId = 2,
        ResultLabelId = 3,
        ResultId = 4,
        CopyId = 5,
        EqualsId = 6
    };

    DG::TextEdit formulaEdit;
    DG::RightText resultItem;
    DG::Button btnCopy;
    DG::Button btnEquals;

    GS::UniString resultText;   // text currently shown (with thousands separators)
    std::string rawResult;      // plain numeric text, used for the clipboard

    static bool EvaluateFormula (const std::string& text, double& value);
    static GS::UniString FormatResult (double value);

    void RefreshResult ();
    void Evaluate ();
    void ApplyCopy ();

    static GS::Ref<GHFormulaDialog> instance;
    GHFormulaDialog ();

public:
    ~GHFormulaDialog () override;

    // Dockable palette identity (fixed GUID required by ArchiCAD for docking).
    static const GS::Guid& PaletteGuid ();
    static Int32 PaletteRefId ();
    static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

    static bool HasInstance ();
    static void CreateInstance ();
    static GHFormulaDialog& GetInstance ();
    static void DestroyInstance ();

    void ShowPalette ();
    void HidePalette ();
    bool IsShownOnScreen () const;
    void CloseByUser ();
    static void ToggleFromMenu ();
    static void NoteAppQuit ();
    static void RestoreIfLeftOpen ();

    virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
    virtual void TextEditChanged (const DG::TextEditChangeEvent& ev) override;
    virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
    virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
};
