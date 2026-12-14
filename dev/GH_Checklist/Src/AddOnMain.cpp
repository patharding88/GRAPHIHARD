#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "DGModule.hpp"
#include "GHCheckDialog.hpp"
#include "GHCheckEdit.hpp"
#include "GHCheckSheets.hpp"

static const GSResID AddOnInfoID = ID_ADDON_INFO;
static const Int32 AddOnNameID = 1;
static const Int32 AddOnDescriptionID = 2;

static const short AddOnMenuID = ID_ADDON_MENU;
static const Int32 CmdShowChecklist = 1;
static const Int32 CmdCreate = 2;
static const Int32 CmdOverwrite = 3;
static const Int32 CmdTemplateFolder = 4;
static const Int32 CmdEdit = 5;

static GSErrCode MenuCommandHandler (const API_MenuParams* menuParams)
{
	if (menuParams->menuItemRef.menuResID != AddOnMenuID)
		return NoError;

	switch (menuParams->menuItemRef.itemIndex) {
		case CmdShowChecklist:
			if (GHCheckDialog::HasInstance () && GHCheckDialog::GetInstance ().IsVisible ())
				GHCheckDialog::GetInstance ().HidePalette ();
			else {
				if (!GHCheckDialog::HasInstance ())
					GHCheckDialog::CreateInstance ();
				GHCheckDialog::GetInstance ().ShowPalette ();
			}
			break;
		case CmdCreate:
			if (!GHCreateDialog::HasInstance ())
				GHCreateDialog::CreateInstance ();
			GHCreateDialog::GetInstance ().ShowPalette ();
			break;
		case CmdOverwrite:
			if (!GHOverwriteDialog::HasInstance ())
				GHOverwriteDialog::CreateInstance ();
			GHOverwriteDialog::GetInstance ().ShowPalette ();
			break;
		case CmdTemplateFolder:
			GhChooseTemplateFolder ();
			break;
		case CmdEdit:
			if (GHCheckEdit::HasInstance () && GHCheckEdit::GetInstance ().IsVisible ())
				GHCheckEdit::GetInstance ().HidePalette ();
			else {
				if (!GHCheckEdit::HasInstance ())
					GHCheckEdit::CreateInstance ();
				GHCheckEdit::GetInstance ().ShowPalette ();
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
			GHCheckDialog::DestroyInstance ();
			GHCreateDialog::DestroyInstance ();
			GHOverwriteDialog::DestroyInstance ();
			GHCheckEdit::DestroyInstance ();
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
	// is the GH Checklist submenu title, and the numbered strings are its commands.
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
		GHCheckDialog::PaletteRefId (),
		GHCheckDialog::PaletteControlCallBack,
		API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
			API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
			API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
		GSGuid2APIGuid (GHCheckDialog::PaletteGuid ()));
	if (palErr == NoError)
		palErr = ACAPI_RegisterModelessWindow (
			GHCreateDialog::PaletteRefId (),
			GHCreateDialog::PaletteControlCallBack,
			API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
				API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
				API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
			GSGuid2APIGuid (GHCreateDialog::PaletteGuid ()));
	if (palErr == NoError)
		palErr = ACAPI_RegisterModelessWindow (
			GHOverwriteDialog::PaletteRefId (),
			GHOverwriteDialog::PaletteControlCallBack,
			API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
				API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
				API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
			GSGuid2APIGuid (GHOverwriteDialog::PaletteGuid ()));
	if (palErr == NoError)
		palErr = ACAPI_RegisterModelessWindow (
			GHCheckEdit::PaletteRefId (),
			GHCheckEdit::PaletteControlCallBack,
			API_PalEnabled_FloorPlan + API_PalEnabled_Section + API_PalEnabled_Elevation +
				API_PalEnabled_InteriorElevation + API_PalEnabled_3D + API_PalEnabled_Detail +
				API_PalEnabled_Worksheet + API_PalEnabled_Layout + API_PalEnabled_DocumentFrom3D,
			GSGuid2APIGuid (GHCheckEdit::PaletteGuid ()));
	if (palErr != NoError)
		DBPrintf ("GH Checklist: Initialize() ACAPI_RegisterModelessWindow failed\n");

	return err;
}

GSErrCode FreeData (void)
{
	GHCheckDialog::DestroyInstance ();
	GHCreateDialog::DestroyInstance ();
	GHOverwriteDialog::DestroyInstance ();
	GHCheckEdit::DestroyInstance ();
	return NoError;
}
