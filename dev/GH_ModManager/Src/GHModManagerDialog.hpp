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

/// Folder browser for pick and place. MOD, CAD, 3D, IMG and PDF
/// stay down to choose which files are listed. A selection or a
/// marquee is saved as a .mod through a save prompt.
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
        BtnModId      = 11,
        BtnSaveSelId  = 12,
        BtnSaveMarqueeId = 13,
        BtnCadId      = 14,
        BtnModelId    = 15,
        BtnImgId      = 16,
        BtnPdfId      = 17
    };

public:
    enum TypeBits : unsigned
    {
        TypeMod   = 1u,
        TypeCad   = 2u,
        TypeModel = 4u,
        TypeImg   = 8u,
        TypePdf   = 16u
    };

private:
    DG::LeftText      folderLabel;
    DG::LeftText      dirsLabel;
    DG::LeftText      modsLabel;
    DG::LeftText      statusText;
    DG::TextEdit      folderEdit;
    DG::Button        btnBrowse;
    DG::Button        btnAdd;
    DG::Button        btnRefresh;
    DG::Button        btnSaveSel;
    DG::Button        btnSaveMarquee;
    DG::PushCheck     btnMod;
    DG::PushCheck     btnCad;
    DG::PushCheck     btnModel;
    DG::PushCheck     btnImg;
    DG::PushCheck     btnPdf;
    DG::SingleSelListBox  dirsList;
    DG::SingleSelListBox  modsList;

    std::wstring      m_currentFolder;               // absolute, no trailing backslash
    std::vector<std::wstring>  m_dirs;                // subfolder names (".." first when possible)
    std::vector<std::wstring>  m_files;               // file names, with the extension
    unsigned          m_types = TypeMod;             // which file buttons are held down
    bool              m_rebuilding = false;          // guard for list event re-entrancy
    bool              m_placing = false;             // a place prompt is up, ignore further clicks

    static GS::Ref<GHModManagerDialog> instance;

    GHModManagerDialog ();

    void OpenInitialFolder ();
    void SetStatus (const GS::UniString& text);
    bool BrowseFolderDialog ();
    void NavigateTo (const GS::UniString& folder);
    void ReloadLists ();
    void SetupListTabFields ();
    void OnDirsSelectionChanged ();
    void PlaceCurrent ();
    void PlaceHotlink (const std::wstring& filePath, const std::wstring& displayName, API_HotlinkTypeID kind);
    bool PlacePicture (const std::wstring& filePath, const std::wstring& fileName, bool png, double modelWidth = 0.0, double modelHeight = 0.0, const API_Coord3D* at = nullptr);
    void PlacePdf (const std::wstring& filePath, const std::wstring& fileName);
    void SaveModuleFile (bool marquee);
    unsigned LoadTypes () const;
    void SaveTypes (unsigned types) const;
    void ApplyTypeButtons ();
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
    bool IsShownOnScreen () const;
    void CloseByUser ();
    static void ToggleFromMenu ();
    static void NoteAppQuit ();
    static void RestoreIfLeftOpen ();

    virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
    virtual void CheckItemChanged (const DG::CheckItemChangeEvent& ev) override;
    virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted) override;
    virtual void PanelOpened (const DG::PanelOpenEvent&) override;
    virtual void PanelResized (const DG::PanelResizeEvent&) override;
};
