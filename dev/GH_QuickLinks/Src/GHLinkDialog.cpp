#include "GHLinkDialog.hpp"
#include "ResourceIds.hpp"
#include "GhFiles.hpp"

#include "UniStringWStringConversion.hpp"

#include <shellapi.h>

static const GS::Guid gPaletteGuid ("7F1D5C28-9E4A-4B63-C2D7-3A8F0E1B6C94");

namespace
{

const short kColumns = 5;
const short kButtonH = 28;
const short kTop = 24;

GS::UniString ToUni (const std::string& utf8)
{
	return GS::ToUniString (GhUtf8ToWide (utf8));
}

} // namespace

GS::Ref<GHLinkDialog> GHLinkDialog::instance;

const GS::Guid& GHLinkDialog::PaletteGuid () { return gPaletteGuid; }

Int32 GHLinkDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHLinkDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHLinkDialog::GHLinkDialog () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	fileButton (GetReference (), FileId),
	statusText (GetReference (), StatusId)
{
	for (short i = 0; i < LinkCount; ++i) {
		auto button = std::make_unique<DG::Button> (GetReference (), static_cast<short> (FirstLinkId + i));
		button->Hide ();
		buttons_.push_back (std::move (button));
	}
	Attach (*this);
	AttachToAllItems (*this);
	for (auto& button : buttons_)
		button->Attach (*this);
	BeginEventProcessing ();
	LoadFromDisk ();
}

GHLinkDialog::~GHLinkDialog ()
{
	for (auto& button : buttons_) {
		if (button)
			button->Detach (*this);
	}
	buttons_.clear ();
	EndEventProcessing ();
}

void GHLinkDialog::ShowPalette () { Show (); }
void GHLinkDialog::HidePalette () { Hide (); }
bool GHLinkDialog::HasInstance () { return instance != nullptr; }

void GHLinkDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHLinkDialog ();
		ACAPI_KeepInMemory (true);
	}
}

GHLinkDialog& GHLinkDialog::GetInstance ()
{
	DBASSERT (HasInstance ());
	return *instance;
}

void GHLinkDialog::DestroyInstance () { instance = nullptr; }

void GHLinkDialog::OpenUrl (const std::string& url)
{
	if (!url.empty ())
		::ShellExecuteW (nullptr, L"open", GhUtf8ToWide (url).c_str (), nullptr, nullptr, SW_SHOWNORMAL);
}

void GHLinkDialog::RebuildButtons ()
{
	const size_t shown = links_.size () < buttons_.size () ? links_.size () : buttons_.size ();
	for (size_t i = 0; i < buttons_.size (); ++i) {
		DG::Button& button = *buttons_[i];
		if (i < shown) {
			const short col = static_cast<short> (i % kColumns);
			const short row = static_cast<short> (i / kColumns);
			const short x = static_cast<short> (col * 64);
			const short y = static_cast<short> (kTop + row * kButtonH);
			const DG::Rect rect = button.GetRect ();
			button.Move (static_cast<short> (x - rect.GetLeft ()), static_cast<short> (y - rect.GetTop ()));
			button.SetText (ToUni (ButtonFace (links_[i])));
			button.Show ();
		} else {
			button.Hide ();
		}
	}
	const short rows = shown == 0 ? 0 : static_cast<short> ((shown + kColumns - 1) / kColumns);
	const short height = shown == 0 ? static_cast<short> (24) : static_cast<short> (kTop + rows * kButtonH + 4);
	SetClientSize (static_cast<short> (kColumns * 64), height);
}

void GHLinkDialog::LoadFromDisk ()
{
	std::wstring note;
	const std::wstring path = GhResolveFile (L"GH Quick Links", L"quick-links.json", DefaultQuickLinksJson (), note);
	std::string error;
	const bool ok = !path.empty () && GhFileExists (path) && LoadQuickLinks (GhReadUtf8 (path), links_, error);
	if (!ok) {
		links_.clear ();
		if (!error.empty ())
			note = GhUtf8ToWide (error);
		else if (note.empty ())
			note = L"The quick links JSON could not be read.";
	} else if (links_.size () > static_cast<size_t> (LinkCount)) {
		note += L" The palette shows the first 50 buttons.";
	}
	statusText.SetText (GS::ToUniString (note));
	RebuildButtons ();
}

void GHLinkDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () == &fileButton) {
		const std::wstring picked = GhPickJsonFile (L"Choose the quick links JSON");
		if (picked.empty ())
			return;
		GhRememberPath (L"GH Quick Links", picked);
		LoadFromDisk ();
		return;
	}
	for (size_t i = 0; i < buttons_.size () && i < links_.size (); ++i) {
		if (ev.GetSource () == buttons_[i].get ()) {
			OpenUrl (links_[i].url);
			return;
		}
	}
}

void GHLinkDialog::ItemToolTipRequested (const DG::ItemHelpEvent& ev, GS::UniString* toolTipText)
{
	if (toolTipText == nullptr)
		return;
	for (size_t i = 0; i < buttons_.size () && i < links_.size (); ++i) {
		if (ev.GetSource () == buttons_[i].get ()) {
			*toolTipText = ToUni (links_[i].name);
			return;
		}
	}
}

void GHLinkDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHLinkDialog::PanelOpened (const DG::PanelOpenEvent&)
{
	RebuildButtons ();
}
