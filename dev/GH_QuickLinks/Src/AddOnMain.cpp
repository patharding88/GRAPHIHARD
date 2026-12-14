#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "DGModule.hpp"
#include "GHLinkDialog.hpp"
#include "GHLinkEdit.hpp"

static const GSResID AddOnInfoID = ID_ADDON_INFO;
static const Int32 AddOnNameID = 1;
static const Int32 AddOnDescriptionID = 2;

static const short AddOnMenuID = ID_ADDON_MENU;
static const Int32 CmdShowLinks = 1;
static const Int32 CmdSettings = 2;
static const Int32 CmdEdit = 3;

static GSErrCode MenuCommandHandler (const API_MenuParams* menuParams)
{
	if (menuParams->menuItemRef.menuResID != AddOnMenuID)
		return NoError;

	switch (menuParams->menuItemRef.itemIndex) {
		case CmdShowLinks:
			if (GHLinkDialog::HasInstance ()) {
				if (GHLinkDialog::GetInstance ().IsVisible ())
					GHLinkDialog::GetInstance ().HidePalette ();
				else
					GHLinkDialog::GetInstance ().ShowPalette ();
			} else {
				GHLinkDialog::CreateInstance ();
				GHLinkDialog::GetInstance ().ShowPalette ();
			}
			break;
		case CmdSettings:
			if (!GHLinkDialog::HasInstance ())
				GHLinkDialog::CreateInstance ();
			GHLinkDialog::GetInstance ().ShowPalette ();
			GHLinkDialog::GetInstance ().ChooseLinksFile ();
			break;
		case CmdEdit:
			if (GHLinkEdit::HasInstance () && GHLinkEdit::GetInstance ().IsVisible ())
				GHLinkEdit::GetInstance ().HidePalette ();
			else {
				if (!GHLinkEdit::HasInstance ())
					GHLinkEdit::CreateInstance ();
				GHLinkEdit::GetInstance ().ShowPalette ();
			}
			break;
		default:
			break;
	}
	return NoError;
}

static GSErrCode NotificationHandler (API_NotifyEventID notifID, Int32 /*param*/)
{
	switch (notifID) {
		case APINotify_Quit:
			GHLinkDialog::DestroyInstance ();
			GHLinkEdit::DestroyInstance ();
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
	// Unnumbered GRAPHIHARD is the shared menu. The next unnumbered string
	// is the GH Quick Links submenu title, and the numbered strings are its commands.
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
		GHLinkDialog::PaletteRefId (),
		GHLinkDialog::PaletteControlCallBack,
		API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
			API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
			API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
		GSGuid2APIGuid (GHLinkDialog::PaletteGuid ()));
	if (palErr == NoError)
		palErr = ACAPI_RegisterModelessWindow (
			GHLinkEdit::PaletteRefId (),
			GHLinkEdit::PaletteControlCallBack,
			API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
				API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
				API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
			GSGuid2APIGuid (GHLinkEdit::PaletteGuid ()));
	if (palErr != NoError)
		DBPrintf ("GH Quick Links: Initialize() ACAPI_RegisterModelessWindow failed\n");

	return err;
}

GSErrCode FreeData (void)
{
	GHLinkDialog::DestroyInstance ();
	GHLinkEdit::DestroyInstance ();
	return NoError;
}
