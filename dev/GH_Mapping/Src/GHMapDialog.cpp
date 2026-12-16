#include "GHMapDialog.hpp"
#include "ResourceIds.hpp"
#include "GHMaps.hpp"

static const GS::Guid gPaletteGuid ("6E9C4A12-8D3B-4F57-A1C6-2B7E9D0A5F83");

GS::Ref<GHMapDialog> GHMapDialog::instance;

const GS::Guid& GHMapDialog::PaletteGuid () { return gPaletteGuid; }

Int32 GHMapDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHMapDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
	if (referenceID == PaletteRefId ()) {
		switch (messageID) {
			case APIPalMsg_OpenPalette:
				if (!HasInstance ()) CreateInstance ();
				GetInstance ().ShowPalette ();
				break;
			case APIPalMsg_ClosePalette:
			case APIPalMsg_HidePalette_Begin:
				if (HasInstance () && GetInstance ().IsVisible ()) GetInstance ().HidePalette ();
				break;
			case APIPalMsg_HidePalette_End:
				if (HasInstance () && !GetInstance ().IsVisible ()) GetInstance ().ShowPalette ();
				break;
			case APIPalMsg_DisableItems_Begin:
				if (HasInstance () && GetInstance ().IsVisible ()) GetInstance ().DisableItems ();
				break;
			case APIPalMsg_DisableItems_End:
				if (HasInstance () && GetInstance ().IsVisible ()) GetInstance ().EnableItems ();
				break;
			case APIPalMsg_IsPaletteVisible:
				*(reinterpret_cast<bool*> (param)) = HasInstance () && GetInstance ().IsVisible ();
				break;
			default: break;
		}
	}
	return NoError;
}

GHMapDialog::GHMapDialog () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	statusText (GetReference (), StatusId),
	googleButton (GetReference (), GoogleId),
	nearmapButton (GetReference (), NearmapId),
	qldButton (GetReference (), QldId),
	browser (GetReference (), BrowserId),
	selectedMap_ (1)
{
	Attach (*this);
	AttachToAllItems (*this);
	BeginEventProcessing ();
	ShowMap ();
}

GHMapDialog::~GHMapDialog () { EndEventProcessing (); }
void GHMapDialog::ShowPalette () { Show (); }
void GHMapDialog::HidePalette () { Hide (); }
bool GHMapDialog::HasInstance () { return instance != nullptr; }

void GHMapDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHMapDialog ();
		ACAPI_KeepInMemory (true);
	}
}

GHMapDialog& GHMapDialog::GetInstance ()
{
	DBASSERT (HasInstance ());
	return *instance;
}

void GHMapDialog::DestroyInstance () { instance = nullptr; }

void GHMapDialog::ShowMap ()
{
	const MapSet maps = MapsFor ("");
	std::string url = maps.google;
	const char* note = "Google Maps.";
	if (selectedMap_ == 2) {
		url = maps.nearmap;
		note = "Nearmap. Nearmap asks you to sign in.";
	} else if (selectedMap_ == 3) {
		url = maps.qld;
		note = "Queensland Globe.";
	}
	browser.LoadURL (GS::UniString (url.c_str ()));
	statusText.SetText (GS::UniString (note));
}

void GHMapDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () == &googleButton)
		selectedMap_ = 1;
	else if (ev.GetSource () == &nearmapButton)
		selectedMap_ = 2;
	else if (ev.GetSource () == &qldButton)
		selectedMap_ = 3;
	else
		return;
	ShowMap ();
}

void GHMapDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHMapDialog::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
}

void GHMapDialog::PanelResized (const DG::PanelResizeEvent& ev)
{
	const short dx = ev.GetHorizontalChange ();
	const short dy = ev.GetVerticalChange ();
	BeginMoveResizeItems ();
	statusText.Resize (dx, 0);
	browser.Resize (dx, dy);
	EndMoveResizeItems ();
}
