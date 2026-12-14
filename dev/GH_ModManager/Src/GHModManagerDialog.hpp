#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGCheckItem.hpp"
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

/// Folder browser for pick and place. .mod files are always listed.
/// Other files (DWG, DXF, PDF, FBX, OBJ, JPG, PNG) appear while the
/// Other files button is held down. A selection or a marquee can be
/// written out as a .mod into the current folder.
class GHModManagerDialog final : public DG::Palette,
                                 public DG::PanelObserver,
                                 public DG::ButtonItemObserver,
                                 public DG::CheckItemObserver,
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
        StatusId      = 10,
        BtnOtherId    = 11,
        BtnSaveSelId  = 12,
        BtnSaveMarqueeId = 13,
        SaveNameEditId = 14,
        SaveAsLabelId = 15
    };

    DG::LeftText      folderLabel;
    DG::LeftText      dirsLabel;
    DG::LeftText      modsLabel;
    DG::LeftText      saveAsLabel;
    DG::LeftText      statusText;
    DG::TextEdit      folderEdit;
    DG::TextEdit      saveNameEdit;
    DG::Button        btnBrowse;
    DG::Button        btnAdd;
    DG::Button        btnRefresh;
    DG::Button        btnSaveSel;
    DG::Button        btnSaveMarquee;
    DG::PushCheck     btnOther;
    DG::SingleSelListBox  dirsList;
    DG::SingleSelListBox  modsList;

    std::wstring      m_currentFolder;               // absolute, no trailing backslash
    std::vector<std::wstring>  m_dirs;                // subfolder names (".." first when possible)
    std::vector<std::wstring>  m_files;               // file names, with the extension
    bool              m_showOther = false;           // Other files button held down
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
    bool CreateHotlinkNode (const std::wstring& filePath, const std::wstring& displayName, API_HotlinkTypeID kind, API_Guid& outGuid);
    void PlaceCurrent ();
    void PlaceHotlink (const std::wstring& filePath, const std::wstring& displayName, API_HotlinkTypeID kind);
    void PlacePicture (const std::wstring& filePath, const std::wstring& fileName, bool png);
    void SaveModuleFile (bool marquee);
    bool LoadShowOther () const;
    void SaveShowOther (bool on) const;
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
    virtual void CheckItemChanged (const DG::CheckItemChangeEvent& ev) override;
    virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted) override;
    virtual void PanelOpened (const DG::PanelOpenEvent&) override;
    virtual void PanelResized (const DG::PanelResizeEvent&) override;
};
