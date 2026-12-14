#include "GHCheckEdit.hpp"
#include "ResourceIds.hpp"
#include "GhFiles.hpp"

#include "UniStringWStringConversion.hpp"

namespace
{

GS::UniString ToUni (const std::wstring& text) { return GS::ToUniString (text); }
GS::UniString ToUni (const std::string& utf8) { return ToUni (GhUtf8ToWide (utf8)); }
std::string FromUni (const GS::UniString& text) { return GhWideToUtf8 (GS::ToWString (text)); }

std::wstring UniqueJson (const std::wstring& folder, const std::wstring& stem)
{
	std::wstring path = folder + L"\\" + stem + L".json";
	for (int n = 2; GhFileExists (path) && n < 100; ++n)
		path = folder + L"\\" + stem + L" " + std::to_wstring (n) + L".json";
	return path;
}

} // namespace

static const GS::Guid gPaletteGuid ("8E4B1C72-5A90-4F63-B2D8-1C6A9E30F547");
GS::Ref<GHCheckEdit> GHCheckEdit::instance;

const GS::Guid& GHCheckEdit::PaletteGuid () { return gPaletteGuid; }

Int32 GHCheckEdit::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHCheckEdit::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHCheckEdit::GHCheckEdit () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_EDIT_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	pathText (GetReference (), PathId), label1 (GetReference (), Label1Id), label2 (GetReference (), Label2Id),
	label3 (GetReference (), Label3Id), statusText (GetReference (), StatusId),
	templateLabel (GetReference (), TemplateLabelId), notesLabel (GetReference (), NotesLabelId),
	edit1 (GetReference (), Edit1Id), edit2 (GetReference (), Edit2Id), edit3 (GetReference (), Edit3Id),
	templateEdit (GetReference (), TemplateEditId), notesEdit (GetReference (), NotesEditId),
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

GHCheckEdit::~GHCheckEdit () { EndEventProcessing (); }
void GHCheckEdit::ShowPalette () { Show (); }
void GHCheckEdit::HidePalette () { Hide (); }
bool GHCheckEdit::HasInstance () { return instance != nullptr; }

void GHCheckEdit::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHCheckEdit ();
		ACAPI_KeepInMemory (true);
	}
}

GHCheckEdit& GHCheckEdit::GetInstance () { DBASSERT (HasInstance ()); return *instance; }
void GHCheckEdit::DestroyInstance () { instance = nullptr; }

void GHCheckEdit::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

void GHCheckEdit::SetupTabs ()
{
	const int w = GetClientWidth () > 40 ? (GetClientWidth () - 36) : 440;
	rows.SetTabFieldCount (1);
	rows.SetTabFieldProperties (1, 0, static_cast<short> (w), DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
}

void GHCheckEdit::PullHeader ()
{
	list_.templateName = FromUni (templateEdit.GetText ());
	list_.notes = FromUni (notesEdit.GetText ());
	if (list_.columns.empty ()) {
		list_.columns.push_back ("Check");
		list_.columns.push_back ("Item");
		list_.columns.push_back ("Signed by");
		list_.columns.push_back ("When");
	}
}

CheckItem GHCheckEdit::MakeItem ()
{
	CheckItem item;
	item.text = "New item";
	return item;
}

CheckStage GHCheckEdit::MakeStage ()
{
	CheckStage stage;
	stage.name = "New stage";
	stage.items.push_back (MakeItem ());
	return stage;
}

void GHCheckEdit::Rebuild ()
{
	filling_ = true;
	SetupTabs ();
	flat_.clear ();
	while (rows.GetItemCount () > 0)
		rows.DeleteItem (static_cast<short> (rows.GetItemCount ()));
	for (int s = 0; s < static_cast<int> (list_.stages.size ()); ++s) {
		flat_.push_back (Row { s, -1 });
		rows.AppendItem ();
		rows.SetTabItemText (static_cast<short> (rows.GetItemCount ()), 1, ToUni (list_.stages[static_cast<size_t> (s)].name));
		const CheckStage& stage = list_.stages[static_cast<size_t> (s)];
		for (int i = 0; i < static_cast<int> (stage.items.size ()); ++i) {
			flat_.push_back (Row { s, i });
			rows.AppendItem ();
			std::string line = "    " + stage.items[static_cast<size_t> (i)].text;
			if (!stage.items[static_cast<size_t> (i)].id.empty ())
				line += "  [" + stage.items[static_cast<size_t> (i)].id + "]";
			rows.SetTabItemText (static_cast<short> (rows.GetItemCount ()), 1, ToUni (line));
		}
	}
	filling_ = false;
}

void GHCheckEdit::ShowFields (short index)
{
	filling_ = true;
	edit1.SetText (GS::UniString ());
	edit2.SetText (GS::UniString ());
	edit3.SetText (GS::UniString ());
	if (index < 1 || static_cast<size_t> (index) > flat_.size ()) {
		label1.SetText (ToUni (L"Stage"));
		label2.SetText (GS::UniString ());
		label3.SetText (GS::UniString ());
	} else if (flat_[static_cast<size_t> (index - 1)].item < 0) {
		label1.SetText (ToUni (L"Stage"));
		label2.SetText (GS::UniString ());
		label3.SetText (GS::UniString ());
		edit1.SetText (ToUni (list_.stages[static_cast<size_t> (flat_[static_cast<size_t> (index - 1)].stage)].name));
	} else {
		const Row& row = flat_[static_cast<size_t> (index - 1)];
		const CheckItem& item = list_.stages[static_cast<size_t> (row.stage)].items[static_cast<size_t> (row.item)];
		label1.SetText (ToUni (L"Item"));
		label2.SetText (ToUni (L"Show when"));
		label3.SetText (ToUni (L"Hide when"));
		edit1.SetText (ToUni (item.text));
		edit2.SetText (ToUni (item.showWhen));
		edit3.SetText (ToUni (item.hideWhen));
	}
	filling_ = false;
}

void GHCheckEdit::Commit (short index)
{
	PullHeader ();
	if (index < 1 || static_cast<size_t> (index) > flat_.size ())
		return;
	const Row& row = flat_[static_cast<size_t> (index - 1)];
	if (row.item < 0) {
		list_.stages[static_cast<size_t> (row.stage)].name = FromUni (edit1.GetText ());
		return;
	}
	CheckItem& item = list_.stages[static_cast<size_t> (row.stage)].items[static_cast<size_t> (row.item)];
	item.text = FromUni (edit1.GetText ());
	item.showWhen = FromUni (edit2.GetText ());
	item.hideWhen = FromUni (edit3.GetText ());
}

void GHCheckEdit::SelectRow (short index)
{
	filling_ = true;
	selected_ = index;
	if (index > 0 && index <= rows.GetItemCount ())
		rows.SelectItem (index);
	filling_ = false;
	ShowFields (index);
}

void GHCheckEdit::SelectMatch (int stage, int item)
{
	for (size_t i = 0; i < flat_.size (); ++i) {
		if (flat_[i].stage == stage && flat_[i].item == item) {
			SelectRow (static_cast<short> (i + 1));
			return;
		}
	}
	SelectRow (flat_.empty () ? 0 : 1);
}

void GHCheckEdit::OnSelect ()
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

void GHCheckEdit::LoadPath (const std::wstring& path)
{
	std::string error;
	Checklist loaded;
	if (!LoadChecklist (GhReadUtf8 (path), loaded, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return;
	}
	path_ = path;
	list_ = std::move (loaded);
	pathText.SetText (ToUni (path));
	templateEdit.SetText (ToUni (list_.templateName));
	notesEdit.SetText (ToUni (list_.notes));
	Rebuild ();
	SelectRow (flat_.empty () ? 0 : 1);
	SetStatus (L"Loaded " + std::to_wstring (list_.stages.size ()) + L" stages. Ticks and signatures stay with each item.", false);
}

void GHCheckEdit::LoadFromDisk ()
{
	const std::wstring folder = GhResolveFolder (L"GH Checklist", L"");
	const std::vector<std::wstring> files = GhListJson (folder);
	if (!files.empty ()) {
		LoadPath (files.front ());
		return;
	}
	path_ = UniqueJson (folder, L"new-checklist");
	list_ = Checklist ();
	list_.templateName = "New checklist";
	list_.stages.push_back (MakeStage ());
	pathText.SetText (ToUni (path_));
	templateEdit.SetText (ToUni (list_.templateName));
	notesEdit.SetText (GS::UniString ());
	Rebuild ();
	SelectRow (1);
	SetStatus (L"No templates yet. Press Save to write this one into the checklist folder.", false);
}

bool GHCheckEdit::ReadyToSave (std::wstring& problem) const
{
	if (list_.stages.empty ()) {
		problem = L"Add a stage before saving.";
		return false;
	}
	for (const CheckStage& stage : list_.stages) {
		if (stage.name.empty ()) {
			problem = L"Every stage needs a name.";
			return false;
		}
		for (const CheckItem& item : stage.items) {
			if (item.text.empty ()) {
				problem = L"Every item needs text.";
				return false;
			}
		}
	}
	return true;
}

void GHCheckEdit::SaveFile ()
{
	Commit (selected_);
	if (list_.templateName.empty ())
		list_.templateName = "New checklist";
	std::wstring problem;
	if (!ReadyToSave (problem)) {
		SetStatus (problem, true);
		return;
	}
	if (path_.empty () || !GhWriteUtf8 (path_, SaveChecklist (list_))) {
		SetStatus (L"Could not write the file.", true);
		return;
	}
	const short keep = selected_;
	Rebuild ();
	SelectRow (keep);
	templateEdit.SetText (ToUni (list_.templateName));
	SetStatus (L"Saved into the checklist folder. Create checklist will list it.", false);
}

void GHCheckEdit::NewFile ()
{
	Commit (selected_);
	const std::wstring folder = GhResolveFolder (L"GH Checklist", L"");
	if (folder.empty ()) {
		SetStatus (L"The checklist folder is not available.", true);
		return;
	}
	path_ = UniqueJson (folder, L"new-checklist");
	list_ = Checklist ();
	list_.templateName = "New checklist";
	list_.stages.push_back (MakeStage ());
	pathText.SetText (ToUni (path_));
	templateEdit.SetText (ToUni (list_.templateName));
	notesEdit.SetText (GS::UniString ());
	Rebuild ();
	SelectRow (1);
	SetStatus (L"New template. Press Save to write it.", false);
}

void GHCheckEdit::OpenFile ()
{
	Commit (selected_);
	const std::wstring picked = GhPickJsonFile (L"Open a checklist template");
	if (!picked.empty ())
		LoadPath (picked);
}

void GHCheckEdit::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	const DG::ButtonItem* src = ev.GetSource ();
	if (src == &newButton) { NewFile (); return; }
	if (src == &openButton) { OpenFile (); return; }
	if (src == &saveButton) { SaveFile (); return; }
	if (src == &addButton) {
		Commit (selected_);
		if (flat_.empty () || selected_ < 1) {
			list_.stages.push_back (MakeStage ());
			Rebuild ();
			SelectMatch (static_cast<int> (list_.stages.size ()) - 1, -1);
			return;
		}
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		if (row.item < 0) {
			list_.stages.insert (list_.stages.begin () + row.stage + 1, MakeStage ());
			Rebuild ();
			SelectMatch (row.stage + 1, -1);
		} else {
			auto& items = list_.stages[static_cast<size_t> (row.stage)].items;
			items.insert (items.begin () + row.item + 1, MakeItem ());
			Rebuild ();
			SelectMatch (row.stage, row.item + 1);
		}
		return;
	}
	if (src == &underButton) {
		Commit (selected_);
		if (selected_ < 1 || static_cast<size_t> (selected_) > flat_.size ()) {
			SetStatus (L"Pick a stage, then Add under puts an item inside it.", false);
			return;
		}
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		auto& items = list_.stages[static_cast<size_t> (row.stage)].items;
		items.push_back (MakeItem ());
		Rebuild ();
		SelectMatch (row.stage, static_cast<int> (items.size ()) - 1);
		return;
	}
	if (src == &deleteButton) {
		if (selected_ < 1 || static_cast<size_t> (selected_) > flat_.size ())
			return;
		const Row row = flat_[static_cast<size_t> (selected_ - 1)];
		const short keep = selected_;
		if (row.item < 0)
			list_.stages.erase (list_.stages.begin () + row.stage);
		else {
			auto& items = list_.stages[static_cast<size_t> (row.stage)].items;
			items.erase (items.begin () + row.item);
		}
		Rebuild ();
		SelectRow (flat_.empty () ? 0 : (keep > static_cast<short> (flat_.size ()) ? static_cast<short> (flat_.size ()) : keep));
	}
}

void GHCheckEdit::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHCheckEdit::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	SetupTabs ();
}

void GHCheckEdit::PanelResized (const DG::PanelResizeEvent& ev)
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
	templateLabel.Move (0, ev.GetVerticalChange ());
	templateEdit.Move (0, ev.GetVerticalChange ());
	templateEdit.Resize (ev.GetHorizontalChange (), 0);
	notesLabel.Move (0, ev.GetVerticalChange ());
	notesEdit.Move (0, ev.GetVerticalChange ());
	notesEdit.Resize (ev.GetHorizontalChange (), 0);
	EndMoveResizeItems ();
	SetupTabs ();
}
