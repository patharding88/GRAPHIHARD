#include "GHLinkEdit.hpp"
#include "ResourceIds.hpp"
#include "GhFiles.hpp"

#include "UniStringWStringConversion.hpp"

namespace
{

GS::UniString ToUni (const std::wstring& text) { return GS::ToUniString (text); }
GS::UniString ToUni (const std::string& utf8) { return ToUni (GhUtf8ToWide (utf8)); }
std::string FromUni (const GS::UniString& text) { return GhWideToUtf8 (GS::ToWString (text)); }

std::wstring FolderOf (const std::wstring& path)
{
	const size_t slash = path.find_last_of (L"\\/");
	if (slash == std::wstring::npos)
		return std::wstring ();
	return path.substr (0, slash);
}

std::wstring UniqueJson (const std::wstring& folder, const std::wstring& stem)
{
	std::wstring path = folder + L"\\" + stem + L".json";
	for (int n = 2; GhFileExists (path) && n < 100; ++n)
		path = folder + L"\\" + stem + L" " + std::to_wstring (n) + L".json";
	return path;
}

} // namespace

static const GS::Guid gPaletteGuid ("6F2C8A41-9D3E-4B70-8C15-2A7E4F91B0D3");
GS::Ref<GHLinkEdit> GHLinkEdit::instance;

const GS::Guid& GHLinkEdit::PaletteGuid () { return gPaletteGuid; }

Int32 GHLinkEdit::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHLinkEdit::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHLinkEdit::GHLinkEdit () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_EDIT_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	pathText (GetReference (), PathId),
	label1 (GetReference (), Label1Id),
	label2 (GetReference (), Label2Id),
	label3 (GetReference (), Label3Id),
	statusText (GetReference (), StatusId),
	edit1 (GetReference (), Edit1Id),
	edit2 (GetReference (), Edit2Id),
	edit3 (GetReference (), Edit3Id),
	newButton (GetReference (), NewId),
	openButton (GetReference (), OpenId),
	saveButton (GetReference (), SaveId),
	addButton (GetReference (), AddId),
	underButton (GetReference (), UnderId),
	deleteButton (GetReference (), DeleteId),
	rows (GetReference (), ListId)
{
	Attach (*this);
	AttachToAllItems (*this);
	BeginEventProcessing ();
	rows.onSelectionChanged += [this] (const DG::ListBox&, const DG::ItemSelectionChangeEventArg&) { OnSelect (); };
	LoadFromDisk ();
}

GHLinkEdit::~GHLinkEdit () { EndEventProcessing (); }
void GHLinkEdit::ShowPalette () { Show (); }
void GHLinkEdit::HidePalette () { Hide (); }
bool GHLinkEdit::HasInstance () { return instance != nullptr; }

void GHLinkEdit::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHLinkEdit ();
		ACAPI_KeepInMemory (true);
	}
}

GHLinkEdit& GHLinkEdit::GetInstance ()
{
	DBASSERT (HasInstance ());
	return *instance;
}

void GHLinkEdit::DestroyInstance () { instance = nullptr; }

void GHLinkEdit::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

void GHLinkEdit::SetupTabs ()
{
	const int w = GetClientWidth () > 40 ? (GetClientWidth () - 36) : 440;
	rows.SetTabFieldCount (1);
	rows.SetTabFieldProperties (1, 0, static_cast<short> (w), DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
}

void GHLinkEdit::Rebuild ()
{
	filling_ = true;
	SetupTabs ();
	while (rows.GetItemCount () > 0)
		rows.DeleteItem (static_cast<short> (rows.GetItemCount ()));
	for (const QuickButton& button : buttons_) {
		rows.AppendItem ();
		std::wstring line = GhUtf8ToWide (button.mark);
		line += L"    ";
		line += GhUtf8ToWide (button.name);
		rows.SetTabItemText (static_cast<short> (rows.GetItemCount ()), 1, ToUni (line));
	}
	filling_ = false;
}

void GHLinkEdit::ShowFields (short index)
{
	filling_ = true;
	label1.SetText (ToUni (L"Mark"));
	label2.SetText (ToUni (L"Name"));
	label3.SetText (ToUni (L"Address"));
	if (index < 1 || static_cast<size_t> (index) > buttons_.size ()) {
		edit1.SetText (GS::UniString ());
		edit2.SetText (GS::UniString ());
		edit3.SetText (GS::UniString ());
	} else {
		const QuickButton& button = buttons_[static_cast<size_t> (index - 1)];
		edit1.SetText (ToUni (button.mark));
		edit2.SetText (ToUni (button.name));
		edit3.SetText (ToUni (button.url));
	}
	filling_ = false;
}

void GHLinkEdit::Commit (short index)
{
	if (index < 1 || static_cast<size_t> (index) > buttons_.size ())
		return;
	QuickButton& button = buttons_[static_cast<size_t> (index - 1)];
	button.mark = FromUni (edit1.GetText ());
	button.name = FromUni (edit2.GetText ());
	button.url = FromUni (edit3.GetText ());
}

void GHLinkEdit::SelectRow (short index)
{
	filling_ = true;
	selected_ = index;
	if (index > 0 && index <= rows.GetItemCount ())
		rows.SelectItem (index);
	filling_ = false;
	ShowFields (index);
}

void GHLinkEdit::OnSelect ()
{
	if (filling_)
		return;
	const short sel = rows.GetSelectedItem ();
	if (sel == selected_)
		return;
	Commit (selected_);
	selected_ = sel;
	ShowFields (sel);
}

void GHLinkEdit::LoadPath (const std::wstring& path, bool remember)
{
	const std::string body = GhReadUtf8 (path);
	std::string error;
	std::vector<QuickButton> loaded;
	if (!LoadQuickLinks (body, loaded, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return;
	}
	path_ = path;
	buttons_ = std::move (loaded);
	pathText.SetText (ToUni (path));
	Rebuild ();
	SelectRow (buttons_.empty () ? 0 : 1);
	if (remember)
		GhRememberPath (L"GH Quick Links", path);
	SetStatus (L"Loaded " + std::to_wstring (buttons_.size ()) + L" links.", false);
}

void GHLinkEdit::LoadFromDisk ()
{
	std::wstring note;
	const std::wstring path = GhResolveFile (L"GH Quick Links", L"quick-links.json", DefaultQuickLinksJson (), note);
	LoadPath (path, false);
	if (!note.empty ())
		SetStatus (note, false);
}

bool GHLinkEdit::ReadyToSave (std::wstring& problem) const
{
	if (buttons_.empty ()) {
		problem = L"Add a link before saving.";
		return false;
	}
	for (size_t i = 0; i < buttons_.size (); ++i) {
		if (buttons_[i].name.empty () || buttons_[i].url.empty ()) {
			problem = L"Line " + std::to_wstring (i + 1) + L" needs a name and an address.";
			return false;
		}
	}
	return true;
}

void GHLinkEdit::SaveFile ()
{
	Commit (selected_);
	std::wstring problem;
	if (!ReadyToSave (problem)) {
		SetStatus (problem, true);
		return;
	}
	for (QuickButton& button : buttons_) {
		if (button.mark.empty ())
			button.mark = ButtonFace (button);
	}
	if (path_.empty () || !GhWriteUtf8 (path_, SaveQuickLinks (buttons_))) {
		SetStatus (L"Could not write the file.", true);
		return;
	}
	GhRememberPath (L"GH Quick Links", path_);
	Rebuild ();
	SelectRow (selected_);
	SetStatus (L"Saved. Reopen the quick links palette to see it.", false);
}

void GHLinkEdit::NewFile ()
{
	Commit (selected_);
	const std::wstring folder = FolderOf (path_);
	if (folder.empty ()) {
		SetStatus (L"Open a file first so the new one has a folder.", true);
		return;
	}
	path_ = UniqueJson (folder, L"new-links");
	buttons_.clear ();
	buttons_.push_back (QuickButton { "N", "New link", "https://" });
	pathText.SetText (ToUni (path_));
	Rebuild ();
	SelectRow (1);
	SetStatus (L"New file. Press Save to write it.", false);
}

void GHLinkEdit::OpenFile ()
{
	Commit (selected_);
	const std::wstring picked = GhPickJsonFile (L"Open a quick links JSON file");
	if (!picked.empty ())
		LoadPath (picked, true);
}

void GHLinkEdit::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	const DG::ButtonItem* src = ev.GetSource ();
	if (src == &newButton)
		NewFile ();
	else if (src == &openButton)
		OpenFile ();
	else if (src == &saveButton)
		SaveFile ();
	else if (src == &addButton) {
		Commit (selected_);
		const size_t at = (selected_ > 0 && static_cast<size_t> (selected_) <= buttons_.size ())
			? static_cast<size_t> (selected_) : buttons_.size ();
		buttons_.insert (buttons_.begin () + static_cast<std::ptrdiff_t> (at), QuickButton { "N", "New link", "https://" });
		Rebuild ();
		SelectRow (static_cast<short> (at + 1));
	} else if (src == &underButton) {
		SetStatus (L"Quick links are one list. Add puts another link on the next line.", false);
	} else if (src == &deleteButton) {
		if (selected_ < 1 || static_cast<size_t> (selected_) > buttons_.size ())
			return;
		const size_t at = static_cast<size_t> (selected_ - 1);
		buttons_.erase (buttons_.begin () + static_cast<std::ptrdiff_t> (at));
		Rebuild ();
		SelectRow (buttons_.empty () ? 0 : static_cast<short> (at == 0 ? 1 : at));
	}
}

void GHLinkEdit::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHLinkEdit::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	SetupTabs ();
}

void GHLinkEdit::PanelResized (const DG::PanelResizeEvent& ev)
{
	BeginMoveResizeItems ();
	pathText.Resize (ev.GetHorizontalChange (), 0);
	newButton.Move (ev.GetHorizontalChange (), 0);
	openButton.Move (ev.GetHorizontalChange (), 0);
	saveButton.Move (ev.GetHorizontalChange (), 0);
	rows.Resize (ev.GetHorizontalChange (), ev.GetVerticalChange ());
	label1.Move (0, ev.GetVerticalChange ());
	edit1.Move (0, ev.GetVerticalChange ());
	edit1.Resize (ev.GetHorizontalChange (), 0);
	label2.Move (0, ev.GetVerticalChange ());
	edit2.Move (0, ev.GetVerticalChange ());
	edit2.Resize (ev.GetHorizontalChange (), 0);
	label3.Move (0, ev.GetVerticalChange ());
	edit3.Move (0, ev.GetVerticalChange ());
	edit3.Resize (ev.GetHorizontalChange (), 0);
	addButton.Move (0, ev.GetVerticalChange ());
	underButton.Move (0, ev.GetVerticalChange ());
	deleteButton.Move (0, ev.GetVerticalChange ());
	statusText.Move (0, ev.GetVerticalChange ());
	statusText.Resize (ev.GetHorizontalChange (), 0);
	EndMoveResizeItems ();
	SetupTabs ();
}
