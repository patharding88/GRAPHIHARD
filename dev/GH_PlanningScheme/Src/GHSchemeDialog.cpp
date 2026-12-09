#include "GHSchemeDialog.hpp"
#include "ResourceIds.hpp"
#include "GhFiles.hpp"

#include "UniStringWStringConversion.hpp"

#include <shellapi.h>
#include <string>

static const GS::Guid gPaletteGuid ("3C8A1E74-6B2F-4D91-A5E0-9F7C2B4D6A18");

namespace
{

GS::UniString ToUni (const std::wstring& text)
{
	return GS::ToUniString (text);
}

GS::UniString ToUni (const std::string& utf8)
{
	return ToUni (GhUtf8ToWide (utf8));
}

} // namespace

GS::Ref<GHSchemeDialog> GHSchemeDialog::instance;

const GS::Guid& GHSchemeDialog::PaletteGuid ()
{
	return gPaletteGuid;
}

Int32 GHSchemeDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHSchemeDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
	if (referenceID == PaletteRefId ()) {
		switch (messageID) {
			case APIPalMsg_OpenPalette:
				if (!HasInstance ())
					CreateInstance ();
				GetInstance ().ShowPalette ();
				break;
			case APIPalMsg_ClosePalette:
			case APIPalMsg_HidePalette_Begin:
				if (HasInstance () && GetInstance ().IsVisible ())
					GetInstance ().HidePalette ();
				break;
			case APIPalMsg_HidePalette_End:
				if (HasInstance () && !GetInstance ().IsVisible ())
					GetInstance ().ShowPalette ();
				break;
			case APIPalMsg_DisableItems_Begin:
				if (HasInstance () && GetInstance ().IsVisible ())
					GetInstance ().DisableItems ();
				break;
			case APIPalMsg_DisableItems_End:
				if (HasInstance () && GetInstance ().IsVisible ())
					GetInstance ().EnableItems ();
				break;
			case APIPalMsg_IsPaletteVisible:
				*(reinterpret_cast<bool*> (param)) = HasInstance () && GetInstance ().IsVisible ();
				break;
			default:
				break;
		}
	}
	return NoError;
}

GHSchemeDialog::GHSchemeDialog () :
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

GHSchemeDialog::~GHSchemeDialog ()
{
	EndEventProcessing ();
}

void GHSchemeDialog::ShowPalette () { Show (); }
void GHSchemeDialog::HidePalette () { Hide (); }

bool GHSchemeDialog::HasInstance () { return instance != nullptr; }

void GHSchemeDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHSchemeDialog ();
		ACAPI_KeepInMemory (true);
	}
}

GHSchemeDialog& GHSchemeDialog::GetInstance ()
{
	DBASSERT (HasInstance ());
	return *instance;
}

void GHSchemeDialog::DestroyInstance () { instance = nullptr; }

void GHSchemeDialog::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

void GHSchemeDialog::OpenUrl (const std::string& url)
{
	if (url.empty ())
		return;
	::ShellExecuteW (nullptr, L"open", GhUtf8ToWide (url).c_str (), nullptr, nullptr, SW_SHOWNORMAL);
}

void GHSchemeDialog::SetupTabs ()
{
	const int w = GetClientWidth () > 40 ? (GetClientWidth () - 36) : 360;
	linkList.SetTabFieldCount (1);
	linkList.SetTabFieldProperties (1, 0, static_cast<short> (w), DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
}

void GHSchemeDialog::LoadFromDisk ()
{
	std::wstring note;
	const std::wstring path = GhResolveFile (L"GH Planning Scheme", L"planning-scheme.json", DefaultSchemeJson (), note);
	std::string error;
	std::string body = path.empty () ? std::string () : GhReadUtf8 (path);
	const bool starter = path.find (L"GraphiHard\\planning-scheme.json") != std::wstring::npos
		|| path.find (L"GH Planning Scheme\\planning-scheme.json") != std::wstring::npos;
	if (starter && body.find ("smarterwx.1100.com.au") == std::string::npos && GhWriteUtf8 (path, DefaultSchemeJson ())) {
		body = DefaultSchemeJson ();
		note = L"The council links are in " + path;
	}
	const bool ok = !path.empty () && GhFileExists (path) && LoadScheme (body, categories_, error);
	if (!ok) {
		categories_.clear ();
		if (!error.empty ())
			note = GhUtf8ToWide (error);
		else if (note.empty ())
			note = L"The planning scheme JSON could not be read.";
	}
	if (categoryOpen_.size () != categories_.size ())
		categoryOpen_.assign (categories_.size (), false);
	groupOpen_.resize (categories_.size ());
	for (size_t c = 0; c < categories_.size (); ++c) {
		if (groupOpen_[c].size () != categories_[c].groups.size ())
			groupOpen_[c].assign (categories_[c].groups.size (), false);
	}
	SetStatus (note, !ok);
	RebuildRows ();
}

void GHSchemeDialog::RebuildRows ()
{
	rows_.clear ();
	for (size_t c = 0; c < categories_.size (); ++c) {
		const SchemeCategory& cat = categories_[c];
		int count = 0;
		for (const SchemeGroup& group : cat.groups)
			count += static_cast<int> (group.items.size ());
		const bool open = c < categoryOpen_.size () && categoryOpen_[c];
		Row header;
		header.header = true;
		header.cat = static_cast<int> (c);
		std::wstring label = (open ? L"\u25BC " : L"\u25B6 ");
		label += GhUtf8ToWide (cat.name);
		label += L"  (" + std::to_wstring (count) + L")";
		header.text = ToUni (label);
		rows_.push_back (header);
		if (!open)
			continue;
		for (size_t g = 0; g < cat.groups.size (); ++g) {
			const SchemeGroup& group = cat.groups[g];
			const bool groupOpen = c < groupOpen_.size () && g < groupOpen_[c].size () && groupOpen_[c][g];
			Row groupRow;
			groupRow.header = true;
			groupRow.cat = static_cast<int> (c);
			groupRow.group = static_cast<int> (g);
			std::wstring gLabel = L"    ";
			gLabel += groupOpen ? L"\u25BC " : L"\u25B6 ";
			gLabel += GhUtf8ToWide (group.name);
			gLabel += L"  (" + std::to_wstring (group.items.size ()) + L")";
			groupRow.text = ToUni (gLabel);
			rows_.push_back (groupRow);
			if (!groupOpen)
				continue;
			for (const SchemeLink& link : group.items) {
				Row item;
				item.cat = static_cast<int> (c);
				item.group = static_cast<int> (g);
				item.url = link.url;
				std::wstring text = L"        " + GhUtf8ToWide (link.name);
				if (!link.title.empty ())
					text += L"    " + GhUtf8ToWide (link.title);
				item.text = ToUni (text);
				rows_.push_back (item);
			}
		}
	}
	RefreshList ();
}

void GHSchemeDialog::RefreshList ()
{
	SetupTabs ();
	while (linkList.GetItemCount () > 0)
		linkList.DeleteItem (static_cast<short> (linkList.GetItemCount ()));
	for (size_t i = 0; i < rows_.size (); ++i) {
		linkList.AppendItem ();
		const short idx = static_cast<short> (linkList.GetItemCount ());
		linkList.SetTabItemText (idx, 1, rows_[i].text);
		if (rows_[i].header)
			linkList.SetItemColor (idx, Gfx::Color (static_cast<UChar> (105), static_cast<UChar> (105), static_cast<UChar> (105)));
		else
			linkList.SetItemColor (idx, Gfx::Color (static_cast<UChar> (0), static_cast<UChar> (90), static_cast<UChar> (180)));
	}
}

void GHSchemeDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () != &locationButton)
		return;
	const std::wstring picked = GhPickJsonFile (L"Choose the planning scheme JSON");
	if (picked.empty ())
		return;
	GhRememberPath (L"GH Planning Scheme", picked);
	categoryOpen_.clear ();
	groupOpen_.clear ();
	LoadFromDisk ();
}

void GHSchemeDialog::ListBoxClicked (const DG::ListBoxClickEvent& ev)
{
	const short index = ev.GetListItem ();
	if (index < 1 || static_cast<size_t> (index) > rows_.size ())
		return;
	const Row& row = rows_[static_cast<size_t> (index - 1)];
	if (!row.header) {
		std::wstring crumb;
		if (row.cat >= 0 && row.cat < static_cast<int> (categories_.size ())) {
			crumb = GhUtf8ToWide (categories_[static_cast<size_t> (row.cat)].name);
			const SchemeCategory& cat = categories_[static_cast<size_t> (row.cat)];
			if (row.group >= 0 && row.group < static_cast<int> (cat.groups.size ())) {
				crumb += L" > ";
				crumb += GhUtf8ToWide (cat.groups[static_cast<size_t> (row.group)].name);
			}
		}
		const std::wstring name = GS::ToWString (row.text);
		const size_t start = name.find_first_not_of (L' ');
		std::wstring title = start == std::wstring::npos ? name : name.substr (start);
		const size_t gap = title.find (L"    ");
		if (gap != std::wstring::npos)
			title = title.substr (0, gap);
		if (!crumb.empty ())
			crumb += L" > ";
		crumb += title;
		SetStatus (crumb, false);
		OpenUrl (row.url);
		return;
	}
	if (row.cat < 0 || row.cat >= static_cast<int> (categoryOpen_.size ()))
		return;
	if (row.group >= 0 && row.group < static_cast<int> (groupOpen_[static_cast<size_t> (row.cat)].size ()))
		groupOpen_[static_cast<size_t> (row.cat)][static_cast<size_t> (row.group)] = !groupOpen_[static_cast<size_t> (row.cat)][static_cast<size_t> (row.group)];
	else
		categoryOpen_[static_cast<size_t> (row.cat)] = !categoryOpen_[static_cast<size_t> (row.cat)];
	RebuildRows ();
}

void GHSchemeDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHSchemeDialog::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	SetupTabs ();
	RefreshList ();
}

void GHSchemeDialog::PanelResized (const DG::PanelResizeEvent& ev)
{
	BeginMoveResizeItems ();
	statusText.Resize (ev.GetHorizontalChange (), 0);
	locationButton.Move (ev.GetHorizontalChange (), 0);
	linkList.Resize (ev.GetHorizontalChange (), ev.GetVerticalChange ());
	EndMoveResizeItems ();
	SetupTabs ();
	RefreshList ();
}
