#include "GHSchemeEdit.hpp"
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

static const GS::Guid gPaletteGuid ("2D7F9A15-4C8B-4E26-9A31-7B5C0E84D162");
GS::Ref<GHSchemeEdit> GHSchemeEdit::instance;

const GS::Guid& GHSchemeEdit::PaletteGuid () { return gPaletteGuid; }

Int32 GHSchemeEdit::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHSchemeEdit::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHSchemeEdit::GHSchemeEdit () :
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

GHSchemeEdit::~GHSchemeEdit () { EndEventProcessing (); }
void GHSchemeEdit::ShowPalette () { Show (); }
void GHSchemeEdit::HidePalette () { Hide (); }
bool GHSchemeEdit::HasInstance () { return instance != nullptr; }

void GHSchemeEdit::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHSchemeEdit ();
		ACAPI_KeepInMemory (true);
	}
}

GHSchemeEdit& GHSchemeEdit::GetInstance () { DBASSERT (HasInstance ()); return *instance; }
void GHSchemeEdit::DestroyInstance () { instance = nullptr; }

void GHSchemeEdit::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

void GHSchemeEdit::SetupTabs ()
{
	const int w = GetClientWidth () > 40 ? (GetClientWidth () - 36) : 440;
	rows.SetTabFieldCount (1);
	rows.SetTabFieldProperties (1, 0, static_cast<short> (w), DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
}

SchemeLink GHSchemeEdit::MakeLink () { return SchemeLink { "New link", "", "https://" }; }

SchemeGroup GHSchemeEdit::MakeGroup ()
{
	SchemeGroup group;
	group.name = "New group";
	group.items.push_back (MakeLink ());
	return group;
}

SchemeCategory GHSchemeEdit::MakeCategory ()
{
	SchemeCategory category;
	category.name = "New category";
	category.groups.push_back (MakeGroup ());
	return category;
}

void GHSchemeEdit::Rebuild ()
{
	filling_ = true;
	SetupTabs ();
	flat_.clear ();
	while (rows.GetItemCount () > 0)
		rows.DeleteItem (static_cast<short> (rows.GetItemCount ()));
	for (int c = 0; c < static_cast<int> (categories_.size ()); ++c) {
		flat_.push_back (Row { c, -1, -1 });
		rows.AppendItem ();
		rows.SetTabItemText (static_cast<short> (rows.GetItemCount ()), 1, ToUni (categories_[static_cast<size_t> (c)].name));
		const SchemeCategory& category = categories_[static_cast<size_t> (c)];
		for (int g = 0; g < static_cast<int> (category.groups.size ()); ++g) {
			flat_.push_back (Row { c, g, -1 });
			rows.AppendItem ();
			rows.SetTabItemText (static_cast<short> (rows.GetItemCount ()), 1, ToUni ("    " + category.groups[static_cast<size_t> (g)].name));
			const SchemeGroup& group = category.groups[static_cast<size_t> (g)];
			for (int i = 0; i < static_cast<int> (group.items.size ()); ++i) {
				flat_.push_back (Row { c, g, i });
				rows.AppendItem ();
				rows.SetTabItemText (static_cast<short> (rows.GetItemCount ()), 1, ToUni ("        " + group.items[static_cast<size_t> (i)].name));
			}
		}
	}
	filling_ = false;
}

void GHSchemeEdit::ShowFields (short index)
{
	filling_ = true;
	edit1.SetText (GS::UniString ());
	edit2.SetText (GS::UniString ());
	edit3.SetText (GS::UniString ());
	if (index < 1 || static_cast<size_t> (index) > flat_.size ()) {
		label1.SetText (ToUni (L"Name"));
		label2.SetText (GS::UniString ());
		label3.SetText (GS::UniString ());
		filling_ = false;
		return;
	}
	const Row& row = flat_[static_cast<size_t> (index - 1)];
	if (row.item >= 0) {
		const SchemeLink& link = categories_[static_cast<size_t> (row.cat)].groups[static_cast<size_t> (row.group)].items[static_cast<size_t> (row.item)];
		label1.SetText (ToUni (L"Name"));
		label2.SetText (ToUni (L"Title"));
		label3.SetText (ToUni (L"Address"));
		edit1.SetText (ToUni (link.name));
		edit2.SetText (ToUni (link.title));
		edit3.SetText (ToUni (link.url));
	} else if (row.group >= 0) {
		label1.SetText (ToUni (L"Group"));
		label2.SetText (GS::UniString ());
		label3.SetText (GS::UniString ());
		edit1.SetText (ToUni (categories_[static_cast<size_t> (row.cat)].groups[static_cast<size_t> (row.group)].name));
	} else {
		label1.SetText (ToUni (L"Category"));
		label2.SetText (GS::UniString ());
		label3.SetText (GS::UniString ());
		edit1.SetText (ToUni (categories_[static_cast<size_t> (row.cat)].name));
	}
	filling_ = false;
}

void GHSchemeEdit::Commit (short index)
{
	if (index < 1 || static_cast<size_t> (index) > flat_.size ())
		return;
	const Row& row = flat_[static_cast<size_t> (index - 1)];
	if (row.item >= 0) {
		SchemeLink& link = categories_[static_cast<size_t> (row.cat)].groups[static_cast<size_t> (row.group)].items[static_cast<size_t> (row.item)];
		link.name = FromUni (edit1.GetText ());
		link.title = FromUni (edit2.GetText ());
		link.url = FromUni (edit3.GetText ());
	} else if (row.group >= 0) {
		categories_[static_cast<size_t> (row.cat)].groups[static_cast<size_t> (row.group)].name = FromUni (edit1.GetText ());
	} else {
		categories_[static_cast<size_t> (row.cat)].name = FromUni (edit1.GetText ());
	}
}

void GHSchemeEdit::SelectRow (short index)
{
	filling_ = true;
	selected_ = index;
	if (index > 0 && index <= rows.GetItemCount ())
		rows.SelectItem (index);
	filling_ = false;
	ShowFields (index);
}

void GHSchemeEdit::SelectMatch (int cat, int group, int item)
{
	for (size_t i = 0; i < flat_.size (); ++i) {
		if (flat_[i].cat == cat && flat_[i].group == group && flat_[i].item == item) {
			SelectRow (static_cast<short> (i + 1));
			return;
		}
	}
	SelectRow (flat_.empty () ? 0 : 1);
}

void GHSchemeEdit::OnSelect ()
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

void GHSchemeEdit::LoadPath (const std::wstring& path, bool remember)
{
	std::string error;
	std::vector<SchemeCategory> loaded;
	if (!LoadScheme (GhReadUtf8 (path), loaded, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return;
	}
	path_ = path;
	categories_ = std::move (loaded);
	pathText.SetText (ToUni (path));
	Rebuild ();
	SelectRow (flat_.empty () ? 0 : 1);
	if (remember)
		GhRememberPath (L"GH Planning Scheme", path);
	SetStatus (L"Loaded " + std::to_wstring (categories_.size ()) + L" categories.", false);
}

void GHSchemeEdit::LoadFromDisk ()
{
	std::wstring note;
	const std::wstring path = GhResolveFile (L"GH Planning Scheme", L"planning-scheme.json", DefaultSchemeJson (), note);
	LoadPath (path, false);
	if (!note.empty ())
		SetStatus (note, false);
}

bool GHSchemeEdit::ReadyToSave (std::wstring& problem) const
{
	if (categories_.empty ()) {
		problem = L"Add a category before saving.";
		return false;
	}
	for (const SchemeCategory& category : categories_) {
		if (category.name.empty ()) {
			problem = L"Every category needs a name.";
			return false;
		}
		for (const SchemeGroup& group : category.groups) {
			if (group.name.empty ()) {
				problem = L"Every group needs a name.";
				return false;
			}
			for (const SchemeLink& link : group.items) {
				if (link.name.empty () || link.url.empty ()) {
					problem = L"Each link needs a name and an address.";
					return false;
				}
			}
		}
	}
	return true;
}

void GHSchemeEdit::SaveFile ()
{
	Commit (selected_);
	std::wstring problem;
	if (!ReadyToSave (problem)) {
		SetStatus (problem, true);
		return;
	}
	if (path_.empty () || !GhWriteUtf8 (path_, SaveScheme (categories_))) {
		SetStatus (L"Could not write the file.", true);
		return;
	}
	GhRememberPath (L"GH Planning Scheme", path_);
	const short keep = selected_;
	Rebuild ();
	SelectRow (keep);
	SetStatus (L"Saved. Reopen the planning scheme palette to see it.", false);
}

void GHSchemeEdit::NewFile ()
{
	Commit (selected_);
	const std::wstring folder = FolderOf (path_);
	if (folder.empty ()) {
		SetStatus (L"Open a file first so the new one has a folder.", true);
		return;
	}
	path_ = UniqueJson (folder, L"new-planning-scheme");
	categories_.clear ();
	categories_.push_back (MakeCategory ());
	pathText.SetText (ToUni (path_));
	Rebuild ();
	SelectRow (1);
	SetStatus (L"New file. Press Save to write it.", false);
}

void GHSchemeEdit::OpenFile ()
{
	Commit (selected_);
	const std::wstring picked = GhPickJsonFile (L"Open a planning scheme JSON file");
	if (!picked.empty ())
		LoadPath (picked, true);
}

void GHSchemeEdit::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	const DG::ButtonItem* src = ev.GetSource ();
	if (src == &newButton) { NewFile (); return; }
	if (src == &openButton) { OpenFile (); return; }
	if (src == &saveButton) { SaveFile (); return; }
	if (src == &addButton) {
		Commit (selected_);
		if (flat_.empty () || selected_ < 1) {
			categories_.push_back (MakeCategory ());
			Rebuild ();
			SelectMatch (static_cast<int> (categories_.size ()) - 1, -1, -1);
			return;
		}
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		if (row.item >= 0) {
			auto& items = categories_[static_cast<size_t> (row.cat)].groups[static_cast<size_t> (row.group)].items;
			items.insert (items.begin () + row.item + 1, MakeLink ());
			Rebuild ();
			SelectMatch (row.cat, row.group, row.item + 1);
		} else if (row.group >= 0) {
			auto& groups = categories_[static_cast<size_t> (row.cat)].groups;
			groups.insert (groups.begin () + row.group + 1, MakeGroup ());
			Rebuild ();
			SelectMatch (row.cat, row.group + 1, -1);
		} else {
			categories_.insert (categories_.begin () + row.cat + 1, MakeCategory ());
			Rebuild ();
			SelectMatch (row.cat + 1, -1, -1);
		}
		return;
	}
	if (src == &underButton) {
		Commit (selected_);
		if (selected_ < 1 || static_cast<size_t> (selected_) > flat_.size ()) {
			SetStatus (L"Pick a category or a group, then Add under puts the next level inside it.", false);
			return;
		}
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		if (row.group < 0) {
			auto& groups = categories_[static_cast<size_t> (row.cat)].groups;
			groups.push_back (MakeGroup ());
			Rebuild ();
			SelectMatch (row.cat, static_cast<int> (groups.size ()) - 1, -1);
		} else {
			auto& items = categories_[static_cast<size_t> (row.cat)].groups[static_cast<size_t> (row.group)].items;
			items.push_back (MakeLink ());
			Rebuild ();
			SelectMatch (row.cat, row.group, static_cast<int> (items.size ()) - 1);
		}
		return;
	}
	if (src == &deleteButton) {
		if (selected_ < 1 || static_cast<size_t> (selected_) > flat_.size ())
			return;
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		const short keep = selected_;
		if (row.item >= 0) {
			auto& items = categories_[static_cast<size_t> (row.cat)].groups[static_cast<size_t> (row.group)].items;
			items.erase (items.begin () + row.item);
		} else if (row.group >= 0) {
			auto& groups = categories_[static_cast<size_t> (row.cat)].groups;
			groups.erase (groups.begin () + row.group);
		} else {
			categories_.erase (categories_.begin () + row.cat);
		}
		Rebuild ();
		SelectRow (flat_.empty () ? 0 : (keep > static_cast<short> (flat_.size ()) ? static_cast<short> (flat_.size ()) : keep));
	}
}

void GHSchemeEdit::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHSchemeEdit::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	SetupTabs ();
}

void GHSchemeEdit::PanelResized (const DG::PanelResizeEvent& ev)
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
