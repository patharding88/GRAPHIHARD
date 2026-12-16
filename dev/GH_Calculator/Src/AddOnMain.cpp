#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "DGModule.hpp"
#include "GHCalculatorDialog.hpp"

static const GSResID AddOnInfoID = ID_ADDON_INFO;
static const Int32 AddOnNameID = 1;
static const Int32 AddOnDescriptionID = 2;

static const short AddOnMenuID = ID_ADDON_MENU;
static const Int32 AddOnCommandID = 1;

static GSErrCode MenuCommandHandler (const API_MenuParams* menuParams)
{
    switch (menuParams->menuItemRef.menuResID) {
        case AddOnMenuID:
            switch (menuParams->menuItemRef.itemIndex) {
                case AddOnCommandID:
                    if (GHCalculatorDialog::HasInstance ()) {
                        if (GHCalculatorDialog::GetInstance ().IsVisible ())
                            GHCalculatorDialog::GetInstance ().CloseByUser ();
                        else
                            GHCalculatorDialog::GetInstance ().ShowPalette ();
                    } else {
                        GHCalculatorDialog::CreateInstance ();
                        GHCalculatorDialog::GetInstance ().ShowPalette ();
                    }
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
            GHCalculatorDialog::DestroyInstance ();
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
        GHCalculatorDialog::PaletteRefId (),
        GHCalculatorDialog::PaletteControlCallBack,
        API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
            API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
            API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
        GSGuid2APIGuid (GHCalculatorDialog::PaletteGuid ()));
    if (palErr != NoError)
        DBPrintf ("GHCalculator: Initialize() ACAPI_RegisterModelessWindow failed\n");

    return err;
}

GSErrCode FreeData (void)
{
    GHCalculatorDialog::DestroyInstance ();
    return NoError;
}
