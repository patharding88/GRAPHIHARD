#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "DGModule.hpp"
#include "GHXMLEditorDialog.hpp"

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
                    GHXMLEditorDialog::ToggleFromMenu ();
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
            GHXMLEditorDialog::NoteAppQuit ();
            GHXMLEditorDialog::DestroyInstance ();
            break;
    }
    return NoError;
}

API_AddonType CheckEnvironment (API_EnvirParams* envir)
{
    RSGetIndString (&envir->addOnInfo.name, AddOnInfoID, AddOnNameID, ACAPI_GetOwnResModule ());
    RSGetIndString (&envir->addOnInfo.description, AddOnInfoID, AddOnDescriptionID, ACAPI_GetOwnResModule ());
    // Preload, same as Speckle. A normal add-on is only initialised when its
    // menu is used, which is after the work environment has already opened
    // the palettes it remembered.
    return APIAddon_Preload;
}

GSErrCode RegisterInterface (void)
{
#ifdef ServerMainVers_2700
    // MenuCode_Tools places the command in the Options menu (official DevKit
    // pattern for add-on commands).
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
    // bar.
    GSErrCode palErr = ACAPI_RegisterModelessWindow (
        GHXMLEditorDialog::PaletteRefId (),
        GHXMLEditorDialog::PaletteControlCallBack,
        API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
            API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
            API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
        GSGuid2APIGuid (GHXMLEditorDialog::PaletteGuid ()));
    if (palErr != NoError)
        DBPrintf ("GHXmlEditor: Initialize() ACAPI_RegisterModelessWindow failed\n");
    else
        GHXMLEditorDialog::CreateInstance ();

    return err;
}

GSErrCode FreeData (void)
{
    GHXMLEditorDialog::DestroyInstance ();
    return NoError;
}
