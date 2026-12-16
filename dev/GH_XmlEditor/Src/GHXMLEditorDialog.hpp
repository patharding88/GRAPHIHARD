#pragma once

#include "GHXmlEditorPrecompiledHeader.hpp"
#include "APIEnvir.h"
#include "ACAPinc.h"
#include "ACAPI_Goodies.h"
#include "APIdefs_Goodies.h"
#include "API_Guid.hpp"

#include "DGModule.hpp"
#include "DGDialog.hpp"
#include "PiXml.hpp"

#include <string>
#include <vector>
#include <map>

// GRC item numbers (must match RINT/AddOn.grc)
namespace GhXmlRes {
    // Palette (ID_PALETTE)
    constexpr short StatusId     = 1;
    constexpr short SaveId       = 2;
    constexpr short ExportId     = 3;
    constexpr short ImportId     = 4;
    constexpr short AddFieldId   = 5;
    constexpr short RemoveId     = 6;
    constexpr short FieldsId     = 7;
    // Edit value dialog (ID_EDIT_DIALOG)
    constexpr short EditValueLabelId = 1;
    constexpr short EditValueId      = 2;
    constexpr short EditOkId         = 3;
    constexpr short EditCancelId     = 4;
    // Add field dialog (ID_ADD_DIALOG)
    constexpr short AddNameLabelId  = 1;
    constexpr short AddNameId       = 2;
    constexpr short AddValueLabelId = 3;
    constexpr short AddValueId      = 4;
    constexpr short AddOkId         = 5;
    constexpr short AddCancelId     = 6;
}

class GHXMLEditorDialog final : public DG::Palette,
                                public DG::PanelObserver,
                                public DG::ButtonItemObserver,
                                public DG::CompoundItemObserver
{
public:
    GHXMLEditorDialog ();
    ~GHXMLEditorDialog () override;

    static const GS::Guid&  PaletteGuid (void);
    static Int32            PaletteRefId (void);
    static GSErrCode        PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

    static bool HasInstance (void);
    static void CreateInstance (void);
    static GHXMLEditorDialog& GetInstance (void);
    static void DestroyInstance (void);

    void ShowPalette (void);
    void HidePalette (void);
    bool IsShownOnScreen (void) const;
    void CloseByUser (void);
    static void ToggleFromMenu (void);
    static void NoteAppQuit (void);
    static void RestoreIfLeftOpen (void);

    // DG::PanelObserver
    void PanelOpened (const DG::PanelOpenEvent&) override;
    void PanelResized (const DG::PanelResizeEvent&) override;
    void PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted) override;
    void PanelIdle (const DG::PanelIdleEvent&) override;
    // DG::ButtonItemObserver
    void ButtonClicked (const DG::ButtonClickEvent&) override;

private:
    struct Entry {
        GS::UniString uiKey;
        GS::UniString dbKey;
        GS::UniString value;
        bool isCustom = false;
        bool dirty = false;
    };
    struct Row {
        bool isHeader = false;
        GS::UniString category;
        GS::UniString text;
        int entryIdx = -1;
    };

    // Modal: edit the value of an existing field
    class EditValueDialog final : public DG::ModalDialog,
                                  public DG::ButtonItemObserver {
    public:
        DG::LeftText  valueLabel;
        DG::TextEdit  valueEdit;
        DG::Button    okBtn;
        DG::Button    cancelBtn;

        explicit EditValueDialog (short resId);

    private:
        void ButtonClicked (const DG::ButtonClickEvent& ev) override;
    };

    // Modal: add a new custom field
    class AddFieldDialog final : public DG::ModalDialog,
                                 public DG::ButtonItemObserver {
    public:
        DG::LeftText  nameLabel;
        DG::TextEdit  nameEdit;
        DG::LeftText  valueLabel;
        DG::TextEdit  valueEdit;
        DG::Button    okBtn;
        DG::Button    cancelBtn;

        explicit AddFieldDialog (short resId);

    private:
        void ButtonClicked (const DG::ButtonClickEvent& ev) override;
    };

    void SetupListTabFields (void);
    void ReloadFromProject (void);
    void RebuildRows (void);
    void RefreshList (void);
    void UpdateStatus (void);
    GS::UniString CategoryOf (const Entry& e) const;
    static bool IsLink (const GS::UniString& v);
    void OpenLink (const GS::UniString& v);
    void ToggleCollapse (const Row& headerRow);
    void DoSave (void);
    void DoExport (void);
    void DoImport (void);
    void DoAddField (void);
    void DoRemoveField (void);
    void DoEditEntry (int entryIdx);
    int  FindByDbKey (const GS::UniString& k) const;
    PiFile BuildPiFile (void) const;

    DG::LeftText         statusText;
    DG::Button           btnSave;
    DG::Button           btnExport;
    DG::Button           btnImport;
    DG::Button           btnAddField;
    DG::Button           btnRemove;
    DG::SingleSelListBox fieldsList;

    std::vector<Entry> entries_;
    std::vector<Row>   rows_;
    std::map<std::wstring, bool> collapsed_;
    bool   hasDirty_ = false;
    bool   m_modalOpen = false;

    static GS::Ref<GHXMLEditorDialog> instance;
};
