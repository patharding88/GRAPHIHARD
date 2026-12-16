#include "GHCodeEdit.hpp"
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
	return slash == std::wstring::npos ? std::wstring () : path.substr (0, slash);
}

std::wstring UniqueJson (const std::wstring& folder, const std::wstring& stem)
{
	std::wstring path = folder + L"\\" + stem + L".json";
	for (int n = 2; GhFileExists (path) && n < 100; ++n)
		path = folder + L"\\" + stem + L" " + std::to_wstring (n) + L".json";
	return path;
}

} // namespace

static const GS::Guid gPaletteGuid ("5A9C3E80-1F47-4D2B-A6C8-3E91B7042F5A");
GS::Ref<GHCodeEdit> GHCodeEdit::instance;

const GS::Guid& GHCodeEdit::PaletteGuid () { return gPaletteGuid; }

Int32 GHCodeEdit::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHCodeEdit::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
	if (referenceID != PaletteRefId ())
		return NoError;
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
		default:
			break;
	}
	return NoError;
}

GHCodeEdit::GHCodeEdit () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_EDIT_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	pathText (GetReference (), PathId), label1 (GetReference (), Label1Id), label2 (GetReference (), Label2Id),
	label3 (GetReference (), Label3Id), statusText (GetReference (), StatusId),
	edit1 (GetReference (), Edit1Id), edit2 (GetReference (), Edit2Id), edit3 (GetReference (), Edit3Id),
	newButton (GetReference (), NewId), openButton (GetReference (), OpenId), saveButton (GetReference (), SaveId),
	addButton (GetReference (), AddId), underButton (GetReference (), UnderId), deleteButton (GetReference (), DeleteId),
	rows (GetReference (), ListId)
{
	Attach (*this);
	AttachToAllItems (*this);
	BeginEventProcessing ();
	rows.onSelectionChanged += [this] (const DG::ListBox&, const DG::ItemSelectionChangeEventArg&) { OnSelect (); };
	LoadFromDisk ();
}

GHCodeEdit::~GHCodeEdit () { EndEventProcessing (); }
void GHCodeEdit::ShowPalette () { Show (); }
void GHCodeEdit::HidePalette () { Hide (); }
bool GHCodeEdit::HasInstance () { return instance != nullptr; }

void GHCodeEdit::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHCodeEdit ();
		ACAPI_KeepInMemory (true);
	}
}

GHCodeEdit& GHCodeEdit::GetInstance () { DBASSERT (HasInstance ()); return *instance; }
void GHCodeEdit::DestroyInstance () { instance = nullptr; }

void GHCodeEdit::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

void GHCodeEdit::SetupTabs ()
{
	const int w = GetClientWidth () > 40 ? (GetClientWidth () - 36) : 440;
	rows.SetTabFieldCount (1);
	rows.SetTabFieldProperties (1, 0, static_cast<short> (w), DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
}

CodePart GHCodeEdit::MakePart () { return CodePart { "New", "New part", "https://" }; }

CodeVolume GHCodeEdit::MakeVolume ()
{
	CodeVolume volume;
	volume.name = "New volume";
	volume.url = "https://";
	volume.parts.push_back (MakePart ());
	return volume;
}

void GHCodeEdit::Rebuild ()
{
	filling_ = true;
	SetupTabs ();
	flat_.clear ();
	while (rows.GetItemCount () > 0)
		rows.DeleteItem (static_cast<short> (rows.GetItemCount ()));
	for (int v = 0; v < static_cast<int> (volumes_.size ()); ++v) {
		flat_.push_back (Row { v, -1 });
		rows.AppendItem ();
		rows.SetTabItemText (static_cast<short> (rows.GetItemCount ()), 1, ToUni (volumes_[static_cast<size_t> (v)].name));
		for (int p = 0; p < static_cast<int> (volumes_[static_cast<size_t> (v)].parts.size ()); ++p) {
			flat_.push_back (Row { v, p });
			rows.AppendItem ();
			const std::string line = "    " + volumes_[static_cast<size_t> (v)].parts[static_cast<size_t> (p)].code
				+ "  " + volumes_[static_cast<size_t> (v)].parts[static_cast<size_t> (p)].title;
			rows.SetTabItemText (static_cast<short> (rows.GetItemCount ()), 1, ToUni (line));
		}
	}
	filling_ = false;
}

void GHCodeEdit::ShowFields (short index)
{
	filling_ = true;
	edit1.SetText (GS::UniString ());
	edit2.SetText (GS::UniString ());
	edit3.SetText (GS::UniString ());
	if (index < 1 || static_cast<size_t> (index) > flat_.size ()) {
		label1.SetText (ToUni (L"Name"));
		label2.SetText (GS::UniString ());
		label3.SetText (ToUni (L"Address"));
	} else if (flat_[static_cast<size_t> (index - 1)].part < 0) {
		const CodeVolume& volume = volumes_[static_cast<size_t> (flat_[static_cast<size_t> (index - 1)].volume)];
		label1.SetText (ToUni (L"Name"));
		label2.SetText (GS::UniString ());
		label3.SetText (ToUni (L"Address"));
		edit1.SetText (ToUni (volume.name));
		edit3.SetText (ToUni (volume.url));
	} else {
		const Row& row = flat_[static_cast<size_t> (index - 1)];
		const CodePart& part = volumes_[static_cast<size_t> (row.volume)].parts[static_cast<size_t> (row.part)];
		label1.SetText (ToUni (L"Code"));
		label2.SetText (ToUni (L"Title"));
		label3.SetText (ToUni (L"Address"));
		edit1.SetText (ToUni (part.code));
		edit2.SetText (ToUni (part.title));
		edit3.SetText (ToUni (part.url));
	}
	filling_ = false;
}

void GHCodeEdit::Commit (short index)
{
	if (index < 1 || static_cast<size_t> (index) > flat_.size ())
		return;
	const Row& row = flat_[static_cast<size_t> (index - 1)];
	if (row.part < 0) {
		CodeVolume& volume = volumes_[static_cast<size_t> (row.volume)];
		volume.name = FromUni (edit1.GetText ());
		volume.url = FromUni (edit3.GetText ());
	} else {
		CodePart& part = volumes_[static_cast<size_t> (row.volume)].parts[static_cast<size_t> (row.part)];
		part.code = FromUni (edit1.GetText ());
		part.title = FromUni (edit2.GetText ());
		part.url = FromUni (edit3.GetText ());
	}
}

void GHCodeEdit::SelectRow (short index)
{
	filling_ = true;
	selected_ = index;
	if (index > 0 && index <= rows.GetItemCount ())
		rows.SelectItem (index);
	filling_ = false;
	ShowFields (index);
}

void GHCodeEdit::SelectMatch (int volume, int part)
{
	for (size_t i = 0; i < flat_.size (); ++i) {
		if (flat_[i].volume == volume && flat_[i].part == part) {
			SelectRow (static_cast<short> (i + 1));
			return;
		}
	}
	SelectRow (flat_.empty () ? 0 : 1);
}

void GHCodeEdit::OnSelect ()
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

void GHCodeEdit::LoadPath (const std::wstring& path, bool remember)
{
	std::string error;
	std::vector<CodeVolume> loaded;
	if (!LoadCodeBook (GhReadUtf8 (path), loaded, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return;
	}
	path_ = path;
	volumes_ = std::move (loaded);
	pathText.SetText (ToUni (path));
	Rebuild ();
	SelectRow (flat_.empty () ? 0 : 1);
	if (remember)
		GhRememberPath (L"GH Code Book", path);
	SetStatus (L"Loaded " + std::to_wstring (volumes_.size ()) + L" volumes.", false);
}

void GHCodeEdit::LoadFromDisk ()
{
	std::wstring note;
	const std::wstring path = GhResolveFile (L"GH Code Book", L"code-book.json", DefaultCodeBookJson (), note);
	LoadPath (path, false);
	if (!note.empty ())
		SetStatus (note, false);
}

bool GHCodeEdit::ReadyToSave (std::wstring& problem) const
{
	if (volumes_.empty ()) {
		problem = L"Add a volume before saving.";
		return false;
	}
	for (const CodeVolume& volume : volumes_) {
		if (volume.name.empty ()) {
			problem = L"Every volume needs a name.";
			return false;
		}
		for (const CodePart& part : volume.parts) {
			if (part.code.empty () || part.url.empty ()) {
				problem = L"Each part needs a code and an address.";
				return false;
			}
		}
	}
	return true;
}

void GHCodeEdit::SaveFile ()
{
	Commit (selected_);
	std::wstring problem;
	if (!ReadyToSave (problem)) {
		SetStatus (problem, true);
		return;
	}
	if (path_.empty () || !GhWriteUtf8 (path_, SaveCodeBook (volumes_))) {
		SetStatus (L"Could not write the file.", true);
		return;
	}
	GhRememberPath (L"GH Code Book", path_);
	const short keep = selected_;
	Rebuild ();
	SelectRow (keep);
	SetStatus (L"Saved. Reopen the code book palette to see it.", false);
}

void GHCodeEdit::NewFile ()
{
	Commit (selected_);
	const std::wstring folder = FolderOf (path_);
	if (folder.empty ()) {
		SetStatus (L"Open a file first so the new one has a folder.", true);
		return;
	}
	path_ = UniqueJson (folder, L"new-code-book");
	volumes_.clear ();
	volumes_.push_back (MakeVolume ());
	pathText.SetText (ToUni (path_));
	Rebuild ();
	SelectRow (1);
	SetStatus (L"New file. Press Save to write it.", false);
}

void GHCodeEdit::OpenFile ()
{
	Commit (selected_);
	const std::wstring picked = GhPickJsonFile (L"Open a code book JSON file");
	if (!picked.empty ())
		LoadPath (picked, true);
}

void GHCodeEdit::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	const DG::ButtonItem* src = ev.GetSource ();
	if (src == &newButton) {
		NewFile ();
		return;
	}
	if (src == &openButton) {
		OpenFile ();
		return;
	}
	if (src == &saveButton) {
		SaveFile ();
		return;
	}
	if (src == &addButton) {
		Commit (selected_);
		if (flat_.empty () || selected_ < 1) {
			volumes_.push_back (MakeVolume ());
			Rebuild ();
			SelectMatch (static_cast<int> (volumes_.size ()) - 1, -1);
			return;
		}
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		if (row.part < 0) {
			volumes_.insert (volumes_.begin () + row.volume + 1, MakeVolume ());
			Rebuild ();
			SelectMatch (row.volume + 1, -1);
		} else {
			auto& parts = volumes_[static_cast<size_t> (row.volume)].parts;
			parts.insert (parts.begin () + row.part + 1, MakePart ());
			Rebuild ();
			SelectMatch (row.volume, row.part + 1);
		}
		return;
	}
	if (src == &underButton) {
		Commit (selected_);
		if (selected_ < 1 || static_cast<size_t> (selected_) > flat_.size ()) {
			SetStatus (L"Pick a volume, then Add under puts a part inside it.", false);
			return;
		}
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		auto& parts = volumes_[static_cast<size_t> (row.volume)].parts;
		parts.push_back (MakePart ());
		Rebuild ();
		SelectMatch (row.volume, static_cast<int> (parts.size ()) - 1);
		return;
	}
	if (src == &deleteButton) {
		if (selected_ < 1 || static_cast<size_t> (selected_) > flat_.size ())
			return;
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		const short keep = selected_;
		if (row.part < 0)
			volumes_.erase (volumes_.begin () + row.volume);
		else
			volumes_[static_cast<size_t> (row.volume)].parts.erase (
				volumes_[static_cast<size_t> (row.volume)].parts.begin () + row.part);
		Rebuild ();
		SelectRow (flat_.empty () ? 0 : (keep > static_cast<short> (flat_.size ()) ? static_cast<short> (flat_.size ()) : keep));
	}
}

void GHCodeEdit::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHCodeEdit::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	SetupTabs ();
}

void GHCodeEdit::PanelResized (const DG::PanelResizeEvent& ev)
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
