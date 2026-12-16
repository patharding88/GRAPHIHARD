#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

#include "MediaState.hpp"
#include "SmMediaMonitor.hpp"

#include <windows.h>

#define GHAudioManagerPaletteResId 32700

// --- Class declaration: GHAudioManagerDialog -----------------------------------

class GHAudioManagerDialog final : public DG::Palette,
                                   public DG::PanelObserver,
                                   public DG::ButtonItemObserver,
                                   public DG::CompoundItemObserver
{
    enum ItemIds
    {
        TitleId = 1,
        SkipBackId = 2,
        StepBackId = 3,
        PlayId = 4,
        StepFwdId = 5,
        SkipFwdId = 6
    };

    static constexpr UINT_PTR kTimerId = 1;
    static constexpr int32_t kTimerIntervalMs = 500;
    static constexpr int32_t kStepSeconds = 10;

    DG::LeftText titleItem;
    DG::Button btnSkipBack;
    DG::Button btnStepBack;
    DG::Button btnPlay;
    DG::Button btnStepFwd;
    DG::Button btnSkipFwd;

    GS::UniString m_lastTitle;       // title text currently shown
    bool m_playingShown = false;     // play button currently shows "Pause"
    bool m_stepsEnabled = false;     // current enable state of the 10 s step buttons
    HWND m_timerWindow = nullptr;    // hidden window receiving the refresh WM_TIMER

    void RefreshUI (void);
    void UpdatePlayLabel (bool playing);
    HWND CreateTimerWindow (void);

    static GS::Ref<GHAudioManagerDialog> instance;
    GHAudioManagerDialog ();

public:
    // Referenced by the file-scope WNDCLASS in the .cpp - must be public.
    static LRESULT CALLBACK TimerWndProc (HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    ~GHAudioManagerDialog () override;

    // Dockable palette identity (fixed GUID required by ArchiCAD for docking).
    static const GS::Guid& PaletteGuid ();
    static Int32 PaletteRefId ();
    static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

    static bool HasInstance ();
    static void CreateInstance ();
    static GHAudioManagerDialog& GetInstance ();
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
