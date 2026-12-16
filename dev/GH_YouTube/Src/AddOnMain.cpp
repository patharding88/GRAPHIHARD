#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "DGModule.hpp"
#include "GHYouTubeDialog.hpp"

static const GSResID AddOnInfoID = ID_ADDON_INFO;
static const Int32 AddOnNameID = 1;
static const Int32 AddOnDescriptionID = 2;

static const short AddOnMenuID = ID_ADDON_MENU;
static const Int32 CmdPlayer = 1;
static const Int32 CmdReset = 2;

static GSErrCode MenuCommandHandler (const API_MenuParams* menuParams)
{
    switch (menuParams->menuItemRef.menuResID) {
        case AddOnMenuID:
            switch (menuParams->menuItemRef.itemIndex) {
                case CmdPlayer:
                    if (GHYouTubeDialog::HasInstance ()) {
                        if (GHYouTubeDialog::GetInstance ().IsVisible ())
                            GHYouTubeDialog::GetInstance ().CloseByUser ();
                        else
                            GHYouTubeDialog::GetInstance ().ShowPalette ();
                    } else {
                        GHYouTubeDialog::CreateInstance ();
                        GHYouTubeDialog::GetInstance ().ShowPalette ();
                    }
                    break;
                case CmdReset:
                    GHYouTubeDialog::ResetPlayer ();
                    break;
            }
            break;
    }
    return NoError;
}

static GSErrCode NotificationHandler (API_NotifyEventID notifID, Int32 /*param*/)
{
    switch (notifID) {
        case APINotify_Quit:
            GHYouTubeDialog::DestroyInstance ();
            break;
    }
    return NoError;
}

API_AddonType CheckEnvironment (API_EnvirParams* envir)
{
    RSGetIndString (&envir->addOnInfo.name, AddOnInfoID, AddOnNameID, ACAPI_GetOwnResModule ());
    RSGetIndString (&envir->addOnInfo.description, AddOnInfoID, AddOnDescriptionID, ACAPI_GetOwnResModule ());
    return APIAddon_Normal;
}

GSErrCode RegisterInterface (void)
{
#ifdef ServerMainVers_2700
    // MenuCode_Tools places the command in the Options menu (official DevKit
    // pattern for add-on commands). MenuCode_UserDef instead creates its own
    // main menu-bar menu, which is what left GH Formula stranded as a
    // greyed-out menu-bar title with no entry in the Options menu.
    return ACAPI_MenuItem_RegisterMenu (AddOnMenuID, 0, MenuCode_UserDef, MenuFlag_InsertIntoSame);
#else
    return ACAPI_Register_Menu (AddOnMenuID, 0, MenuCode_Tools, MenuFlag_Default);
#endif
}

GSErrCode Initialize (void)
{
#ifdef ServerMainVers_2700
    GSErrCode err = ACAPI_MenuItem_InstallMenuHandler (AddOnMenuID, MenuCommandHandler);
    if (err == NoError)
    {
        err = ACAPI_ProjectOperation_CatchProjectEvent (APINotify_Quit, NotificationHandler);
    }
#else
    GSErrCode err = ACAPI_Install_MenuHandler (AddOnMenuID, MenuCommandHandler);
#endif

    // Register the palette as a dockable modeless window (fixed GUID). This
    // makes it appear in ArchiCAD's palette list and snap-able to the palette
    // bar, like Quick Options. If it was still open at quit, ArchiCAD sends
    // APIPalMsg_OpenPalette on the next launch and the callback builds it.
    GSErrCode palErr = ACAPI_RegisterModelessWindow (
        GHYouTubeDialog::PaletteRefId (),
        GHYouTubeDialog::PaletteControlCallBack,
        API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
            API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
            API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
        GSGuid2APIGuid (GHYouTubeDialog::PaletteGuid ()));
    if (palErr != NoError)
        DBPrintf ("GHYouTube: Initialize() ACAPI_RegisterModelessWindow failed\n");

    return err;
}

GSErrCode FreeData (void)
{
    GHYouTubeDialog::DestroyInstance ();
    return NoError;
}
