#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGEditControl.hpp"
#include "DGListBox.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

#include <windows.h>
#include <shlobj.h>
#include <string>
#include <vector>

#include "Location.hpp"

#define GHModManagerPaletteResId 32700

// --- Class declaration: GHModManagerDialog -------------------------------------

/// GH Mod Manager palette (attributes/favourites style):
/// lists the subfolders and .mod files of an absolute folder path, and
/// inserts the selected .mod as an ArchiCAD hotlink module at the 2D
/// cursor in the active plan view (the same operation ArchiCAD performs
/// when a .mod file is dragged into the plan).
class GHModManagerDialog final : public DG::Palette,
                                 public DG::PanelObserver,
                                 public DG::ButtonItemObserver,
                                 public DG::CompoundItemObserver
{
    enum ItemIds
    {
        FolderLabelId = 1,
        FolderEditId  = 2,
        BtnBrowseId   = 3,
        DirsLabelId   = 4,
        DirsListId    = 5,
        ModsLabelId   = 6,
        ModsListId    = 7,
        BtnAddId      = 8,
        BtnRefreshId  = 9,
        StatusId      = 10
    };

    DG::LeftText      folderLabel;
    DG::LeftText      dirsLabel;
    DG::LeftText      modsLabel;
    DG::LeftText      statusText;
    DG::TextEdit      folderEdit;
    DG::Button        btnBrowse;
    DG::Button        btnAdd;
    DG::Button        btnRefresh;
    DG::SingleSelListBox  dirsList;
    DG::SingleSelListBox  modsList;

    std::wstring      m_currentFolder;               // absolute, no trailing backslash
    std::vector<std::wstring>  m_dirs;                // subfolder names (".." first when possible)
    std::vector<std::wstring>  m_mods;                // .mod file names without extension
    bool              m_rebuilding = false;          // guard for list event re-entrancy

    static GS::Ref<GHModManagerDialog> instance;

    GHModManagerDialog ();

    void OpenInitialFolder ();
    void SetStatus (const GS::UniString& text);
    bool BrowseFolderDialog ();
    void NavigateTo (const GS::UniString& folder);
    void ReloadLists ();
    void SetupListTabFields ();
    void OnDirsSelectionChanged ();
    bool CreateHotlinkNodeForMod (const std::wstring& modPath, const std::wstring& displayName, API_Guid& outGuid);
    void AddToPlan ();
    GS::UniString LastFolderPath (void) const;
    void SaveLastFolder (const std::wstring& folder) const;

public:
    ~GHModManagerDialog () override;

    // Dockable palette identity (fixed GUID required by ArchiCAD for docking).
    static const GS::Guid& PaletteGuid ();
    static Int32 PaletteRefId ();
    static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

    static bool HasInstance ();
    static void CreateInstance ();
    static GHModManagerDialog& GetInstance ();
    static void DestroyInstance ();

    void ShowPalette ();
    void HidePalette ();

    virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
    virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted) override;
    virtual void PanelOpened (const DG::PanelOpenEvent&) override;
    virtual void PanelResized (const DG::PanelResizeEvent&) override;
};
