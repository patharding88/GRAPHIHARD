#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "DGModule.hpp"
#include "GHCodeDialog.hpp"
#include "GHCodeEdit.hpp"

static const GSResID AddOnInfoID = ID_ADDON_INFO;
static const Int32 AddOnNameID = 1;
static const Int32 AddOnDescriptionID = 2;

static const short AddOnMenuID = ID_ADDON_MENU;
static const Int32 AddOnCommandID = 1;
static const Int32 CmdEdit = 2;

static GSErrCode MenuCommandHandler (const API_MenuParams* menuParams)
{
	switch (menuParams->menuItemRef.menuResID) {
		case AddOnMenuID:
			switch (menuParams->menuItemRef.itemIndex) {
				case AddOnCommandID:
					if (GHCodeDialog::HasInstance ()) {
						if (GHCodeDialog::GetInstance ().IsVisible ())
							GHCodeDialog::GetInstance ().HidePalette ();
						else
							GHCodeDialog::GetInstance ().ShowPalette ();
					} else {
						GHCodeDialog::CreateInstance ();
						GHCodeDialog::GetInstance ().ShowPalette ();
					}
					break;
				case CmdEdit:
					if (GHCodeEdit::HasInstance () && GHCodeEdit::GetInstance ().IsVisible ())
						GHCodeEdit::GetInstance ().HidePalette ();
					else {
						if (!GHCodeEdit::HasInstance ())
							GHCodeEdit::CreateInstance ();
						GHCodeEdit::GetInstance ().ShowPalette ();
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
			GHCodeDialog::DestroyInstance ();
			GHCodeEdit::DestroyInstance ();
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
		err = ACAPI_ProjectOperation_CatchProjectEvent (APINotify_Quit, NotificationHandler);
#else
	GSErrCode err = ACAPI_Install_MenuHandler (AddOnMenuID, MenuCommandHandler);
#endif

	GSErrCode palErr = ACAPI_RegisterModelessWindow (
		GHCodeDialog::PaletteRefId (),
		GHCodeDialog::PaletteControlCallBack,
		API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
			API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
			API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
		GSGuid2APIGuid (GHCodeDialog::PaletteGuid ()));
	if (palErr == NoError)
		palErr = ACAPI_RegisterModelessWindow (
			GHCodeEdit::PaletteRefId (),
			GHCodeEdit::PaletteControlCallBack,
			API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
				API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
				API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
			GSGuid2APIGuid (GHCodeEdit::PaletteGuid ()));
	if (palErr != NoError)
		DBPrintf ("GH Code Book: Initialize() ACAPI_RegisterModelessWindow failed\n");

	return err;
}

GSErrCode FreeData (void)
{
	GHCodeDialog::DestroyInstance ();
	GHCodeEdit::DestroyInstance ();
	return NoError;
}
