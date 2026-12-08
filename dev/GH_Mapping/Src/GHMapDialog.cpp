#include "GHMapDialog.hpp"
#include "ResourceIds.hpp"
#include "GHMaps.hpp"

#include "UniStringWStringConversion.hpp"

#include <windows.h>

static const GS::Guid gPaletteGuid ("6E9C4A12-8D3B-4F57-A1C6-2B7E9D0A5F83");

namespace
{

std::string UniToUtf8 (const GS::UniString& text)
{
	const GS::USize len = text.GetLength ();
	std::wstring wide (len, L'\0');
	for (GS::USize i = 0; i < len; ++i)
		wide[i] = static_cast<wchar_t> (static_cast<GS::UniChar::Layout> (text.GetChar (static_cast<UIndex> (i))));
	std::string out;
	if (wide.empty ())
		return out;
	const int n = ::WideCharToMultiByte (CP_UTF8, 0, wide.data (), static_cast<int> (wide.size ()), nullptr, 0, nullptr, nullptr);
	if (n <= 0)
		return out;
	out.resize (static_cast<size_t> (n));
	::WideCharToMultiByte (CP_UTF8, 0, wide.data (), static_cast<int> (wide.size ()), &out[0], n, nullptr, nullptr);
	return out;
}

} // namespace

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
	searchEdit (GetReference (), SearchId),
	searchButton (GetReference (), SearchButtonId),
	googleLabel (GetReference (), GoogleLabelId),
	nearmapLabel (GetReference (), NearmapLabelId),
	qldLabel (GetReference (), QldLabelId),
	google (GetReference (), GoogleId),
	nearmap (GetReference (), NearmapId),
	qld (GetReference (), QldId)
{
	Attach (*this);
	AttachToAllItems (*this);
	searchButton.SetAsDefault ();
	BeginEventProcessing ();
	RunSearch ();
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

void GHMapDialog::RunSearch ()
{
	const MapSet maps = MapsFor (UniToUtf8 (searchEdit.GetText ()));
	google.LoadURL (GS::UniString (maps.google.c_str ()));
	nearmap.LoadURL (GS::UniString (maps.nearmap.c_str ()));
	qld.LoadURL (GS::UniString (maps.qld.c_str ()));
	statusText.SetText (GS::UniString ("Google Maps, Nearmap and Queensland Globe. Nearmap asks you to sign in."));
}

void GHMapDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () == &searchButton)
		RunSearch ();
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
	const short col = static_cast<short> (dx / 3);
	BeginMoveResizeItems ();
	statusText.Resize (dx, 0);
	searchEdit.Resize (dx, 0);
	searchButton.Move (dx, 0);
	googleLabel.Resize (col, 0);
	nearmapLabel.Move (col, 0);
	nearmapLabel.Resize (col, 0);
	qldLabel.Move (static_cast<short> (col * 2), 0);
	qldLabel.Resize (static_cast<short> (dx - col * 2), 0);
	google.Resize (col, dy);
	nearmap.Move (col, 0);
	nearmap.Resize (col, dy);
	qld.Move (static_cast<short> (col * 2), 0);
	qld.Resize (static_cast<short> (dx - col * 2), dy);
	EndMoveResizeItems ();
}
