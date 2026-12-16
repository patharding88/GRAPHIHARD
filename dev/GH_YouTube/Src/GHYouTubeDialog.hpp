#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"

#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGBrowser.hpp"
#include "DGUtility.hpp"

// The palette IS the player: one Browser item filling the whole panel.
// No URL field, no buttons, no status line - the YouTube embed player
// provides its own controls (play/pause, seek, related videos). The last
// watched video is persisted to disk and reloaded automatically on start.
class GHYouTubeDialog final :
    public DG::Palette,
    public DG::PanelObserver
{
public:
    enum ItemIds
    {
        BrowserId = 1
    };

private:
    static GS::Ref<GHYouTubeDialog> instance;

    DG::Browser browser;

    GHYouTubeDialog ();

    std::wstring currentVideoId;
    bool restoring = false;
    bool playerShowing = false;
    bool quieting = false;

    void LoadCurrentVideo ();
    void ShowVideo (const std::wstring& videoId);
    void StopPlayback ();

public:
    ~GHYouTubeDialog () override;
    // --- Dockable palette identity (fixed GUID, required by ArchiCAD) ---------
    static const GS::Guid& PaletteGuid ();
    static Int32 PaletteRefId ();
    static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

    // --- Instance management --------------------------------------------------
    static bool HasInstance ();
    static void CreateInstance ();
    static GHYouTubeDialog& GetInstance ();
    static void DestroyInstance ();

    void ShowPalette ();
    void HidePalette ();
    bool IsShownOnScreen () const;
    void CloseByUser ();
    static void ToggleFromMenu ();
    static void NoteAppQuit ();
    static void RestoreIfLeftOpen ();
    // Clears the remembered page and opens the player on the starter video.
    static void ResetPlayer ();

    // --- Panel observers ------------------------------------------------------
    virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
    virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
    virtual void PanelResized (const DG::PanelResizeEvent& ev) override;
};
