#include "GHCodeDialog.hpp"
#include "ResourceIds.hpp"
#include "GhFiles.hpp"

#include "UniStringWStringConversion.hpp"

#include <shellapi.h>

static const GS::Guid gPaletteGuid ("5D2F8B31-7A4E-4C16-B9D3-1E6A8C0F2B47");

namespace
{

GS::UniString ToUni (const std::wstring& text) { return GS::ToUniString (text); }
GS::UniString ToUni (const std::string& utf8) { return ToUni (GhUtf8ToWide (utf8)); }

} // namespace

GS::Ref<GHCodeDialog> GHCodeDialog::instance;

const GS::Guid& GHCodeDialog::PaletteGuid () { return gPaletteGuid; }

Int32 GHCodeDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHCodeDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHCodeDialog::GHCodeDialog () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	statusText (GetReference (), StatusId),
	locationButton (GetReference (), LocationId),
	linkList (GetReference (), ListId)
{
	Attach (*this);
	AttachToAllItems (*this);
	BeginEventProcessing ();
	LoadFromDisk ();
}

GHCodeDialog::~GHCodeDialog () { EndEventProcessing (); }
void GHCodeDialog::ShowPalette () { Show (); }
void GHCodeDialog::HidePalette () { Hide (); }
bool GHCodeDialog::HasInstance () { return instance != nullptr; }

void GHCodeDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHCodeDialog ();
		ACAPI_KeepInMemory (true);
	}
}

GHCodeDialog& GHCodeDialog::GetInstance ()
{
	DBASSERT (HasInstance ());
	return *instance;
}

void GHCodeDialog::DestroyInstance () { instance = nullptr; }

void GHCodeDialog::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

void GHCodeDialog::OpenUrl (const std::string& url)
{
	if (!url.empty ())
		::ShellExecuteW (nullptr, L"open", GhUtf8ToWide (url).c_str (), nullptr, nullptr, SW_SHOWNORMAL);
}

void GHCodeDialog::SetupTabs ()
{
	const int w = GetClientWidth () > 40 ? (GetClientWidth () - 36) : 360;
	linkList.SetTabFieldCount (1);
	linkList.SetTabFieldProperties (1, 0, static_cast<short> (w), DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
}

void GHCodeDialog::LoadFromDisk ()
{
	std::wstring note;
	const std::wstring path = GhResolveFile (L"GH Code Book", L"code-book.json", DefaultCodeBookJson (), note);
	std::string error;
	const bool ok = !path.empty () && GhFileExists (path) && LoadCodeBook (GhReadUtf8 (path), volumes_, error);
	if (!ok) {
		volumes_.clear ();
		if (!error.empty ())
			note = GhUtf8ToWide (error);
		else if (note.empty ())
			note = L"The code book JSON could not be read.";
	}
	if (volumeOpen_.size () != volumes_.size ())
		volumeOpen_.assign (volumes_.size (), true);
	SetStatus (note, !ok);
	RebuildRows ();
}

void GHCodeDialog::RebuildRows ()
{
	rows_.clear ();
	for (size_t v = 0; v < volumes_.size (); ++v) {
		const CodeVolume& volume = volumes_[v];
		const bool open = v < volumeOpen_.size () && volumeOpen_[v];
		Row header;
		header.header = true;
		header.volume = static_cast<int> (v);
		header.url = volume.url;
		std::wstring label = (open ? L"\u25BC " : L"\u25B6 ") + GhUtf8ToWide (volume.name);
		label += L"  (" + std::to_wstring (volume.parts.size ()) + L")";
		header.text = ToUni (label);
		rows_.push_back (header);
		if (!open)
			continue;
		for (const CodePart& part : volume.parts) {
			Row item;
			item.volume = static_cast<int> (v);
			item.url = part.url;
			std::wstring text = L"    " + GhUtf8ToWide (part.code);
			if (!part.title.empty ())
				text += L"    " + GhUtf8ToWide (part.title);
			item.text = ToUni (text);
			rows_.push_back (item);
		}
	}
	RefreshList ();
}

void GHCodeDialog::RefreshList ()
{
	SetupTabs ();
	while (linkList.GetItemCount () > 0)
		linkList.DeleteItem (static_cast<short> (linkList.GetItemCount ()));
	for (const Row& row : rows_) {
		linkList.AppendItem ();
		const short idx = static_cast<short> (linkList.GetItemCount ());
		linkList.SetTabItemText (idx, 1, row.text);
		linkList.SetItemColor (idx, row.header
			? Gfx::Color (static_cast<UChar> (105), static_cast<UChar> (105), static_cast<UChar> (105))
			: Gfx::Color (static_cast<UChar> (0), static_cast<UChar> (90), static_cast<UChar> (180)));
	}
}

void GHCodeDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () != &locationButton)
		return;
	const std::wstring picked = GhPickJsonFile (L"Choose the code book JSON");
	if (picked.empty ())
		return;
	GhRememberPath (L"GH Code Book", picked);
	volumeOpen_.clear ();
	LoadFromDisk ();
}

void GHCodeDialog::ListBoxClicked (const DG::ListBoxClickEvent& ev)
{
	const short index = ev.GetListItem ();
	if (index < 1 || static_cast<size_t> (index) > rows_.size ())
		return;
	const Row& row = rows_[static_cast<size_t> (index - 1)];
	if (row.header) {
		if (row.volume >= 0 && row.volume < static_cast<int> (volumeOpen_.size ()))
			volumeOpen_[static_cast<size_t> (row.volume)] = !volumeOpen_[static_cast<size_t> (row.volume)];
		RebuildRows ();
		return;
	}
	if (row.volume >= 0 && row.volume < static_cast<int> (volumes_.size ())) {
		std::wstring crumb = GhUtf8ToWide (volumes_[static_cast<size_t> (row.volume)].name);
		const std::wstring name = GS::ToWString (row.text);
		const size_t start = name.find_first_not_of (L' ');
		std::wstring title = start == std::wstring::npos ? name : name.substr (start);
		const size_t gap = title.find (L"    ");
		if (gap != std::wstring::npos)
			title = title.substr (0, gap);
		crumb += L" > ";
		crumb += title;
		SetStatus (crumb, false);
	}
	OpenUrl (row.url);
}

void GHCodeDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHCodeDialog::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	RefreshList ();
}

void GHCodeDialog::PanelResized (const DG::PanelResizeEvent& ev)
{
	BeginMoveResizeItems ();
	statusText.Resize (ev.GetHorizontalChange (), 0);
	locationButton.Move (ev.GetHorizontalChange (), 0);
	linkList.Resize (ev.GetHorizontalChange (), ev.GetVerticalChange ());
	EndMoveResizeItems ();
	RefreshList ();
}
