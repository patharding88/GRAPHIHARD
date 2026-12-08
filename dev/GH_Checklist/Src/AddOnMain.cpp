#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "DGModule.hpp"
#include "GHCheckDialog.hpp"

static const GSResID AddOnInfoID = ID_ADDON_INFO;
static const Int32 AddOnNameID = 1;
static const Int32 AddOnDescriptionID = 2;

static const short AddOnMenuID = ID_ADDON_MENU;
static const short AddOnSettingsMenuID = ID_ADDON_MENU_SETTINGS;
static const Int32 AddOnCommandID = 1;

static GSErrCode MenuCommandHandler (const API_MenuParams* menuParams)
{
	const short menuResID = menuParams->menuItemRef.menuResID;
	const Int32 itemIndex = menuParams->menuItemRef.itemIndex;

	if (itemIndex != AddOnCommandID)
		return NoError;

	if (menuResID == AddOnMenuID) {
		if (GHCheckDialog::HasInstance ()) {
			if (GHCheckDialog::GetInstance ().IsVisible ())
				GHCheckDialog::GetInstance ().HidePalette ();
			else
				GHCheckDialog::GetInstance ().ShowPalette ();
		} else {
			GHCheckDialog::CreateInstance ();
			GHCheckDialog::GetInstance ().ShowPalette ();
		}
	} else if (menuResID == AddOnSettingsMenuID) {
		if (!GHCheckDialog::HasInstance ())
			GHCheckDialog::CreateInstance ();
		GHCheckDialog::GetInstance ().ChooseTemplateFolder ();
	}
	return NoError;
}

static GSErrCode NotificationHandler (API_NotifyEventID notifID, Int32 /*param*/)
{
	switch (notifID) {
		case APINotify_Quit:
			GHCheckDialog::DestroyInstance ();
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
	// One numbered command per STR#. A second command string would make
	// ArchiCAD treat the first as a submenu title and show the ^E flags.
#ifdef ServerMainVers_2700
	GSErrCode err = ACAPI_MenuItem_RegisterMenu (AddOnMenuID, 0, MenuCode_UserDef, MenuFlag_InsertIntoSame);
	if (err != NoError)
		return err;
	return ACAPI_MenuItem_RegisterMenu (AddOnSettingsMenuID, 0, MenuCode_UserDef, MenuFlag_InsertIntoSame);
#else
	GSErrCode err = ACAPI_Register_Menu (AddOnMenuID, 0, MenuCode_Tools, MenuFlag_Default);
	if (err != NoError)
		return err;
	return ACAPI_Register_Menu (AddOnSettingsMenuID, 0, MenuCode_Tools, MenuFlag_Default);
#endif
}

GSErrCode Initialize (void)
{
#ifdef ServerMainVers_2700
	GSErrCode err = ACAPI_MenuItem_InstallMenuHandler (AddOnMenuID, MenuCommandHandler);
	if (err == NoError)
		err = ACAPI_MenuItem_InstallMenuHandler (AddOnSettingsMenuID, MenuCommandHandler);
	if (err == NoError)
		err = ACAPI_ProjectOperation_CatchProjectEvent (APINotify_Quit, NotificationHandler);
#else
	GSErrCode err = ACAPI_Install_MenuHandler (AddOnMenuID, MenuCommandHandler);
	if (err == NoError)
		err = ACAPI_Install_MenuHandler (AddOnSettingsMenuID, MenuCommandHandler);
#endif

	GSErrCode palErr = ACAPI_RegisterModelessWindow (
		GHCheckDialog::PaletteRefId (),
		GHCheckDialog::PaletteControlCallBack,
		API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
			API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
			API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
		GSGuid2APIGuid (GHCheckDialog::PaletteGuid ()));
	if (palErr != NoError)
		DBPrintf ("GH Checklist: Initialize() ACAPI_RegisterModelessWindow failed\n");

	return err;
}

GSErrCode FreeData (void)
{
	GHCheckDialog::DestroyInstance ();
	return NoError;
}
