#include "GHCheckDialog.hpp"
#include "GHCheckSheets.hpp"
#include "ResourceIds.hpp"
#include "GhFiles.hpp"

#include "UniStringWStringConversion.hpp"

#include <windows.h>
#include <cwctype>

static const GS::Guid gPaletteGuid ("8A2E6D39-0F5B-4C74-D3E8-4B9A1F2C7D05");

namespace
{

GS::UniString ToUni (const std::wstring& text) { return GS::ToUniString (text); }
GS::UniString ToUni (const std::string& utf8) { return ToUni (GhUtf8ToWide (utf8)); }

std::wstring UniToWide (const GS::UniString& text)
{
	const GS::USize len = text.GetLength ();
	std::wstring wide (len, L'\0');
	for (GS::USize i = 0; i < len; ++i)
		wide[i] = static_cast<wchar_t> (static_cast<GS::UniChar::Layout> (text.GetChar (static_cast<UIndex> (i))));
	return wide;
}

std::string UniToUtf8 (const GS::UniString& text)
{
	return GhWideToUtf8 (UniToWide (text));
}

std::wstring ParentFolder (const std::wstring& path)
{
	const size_t slash = path.find_last_of (L"\\/");
	if (slash == std::wstring::npos)
		return std::wstring ();
	return path.substr (0, slash);
}

std::wstring FileStem (const std::wstring& path)
{
	const size_t slash = path.find_last_of (L"\\/");
	std::wstring name = slash == std::wstring::npos ? path : path.substr (slash + 1);
	const size_t dot = name.rfind (L'.');
	if (dot != std::wstring::npos)
		name = name.substr (0, dot);
	return name;
}

std::string CurrentWhen ()
{
	SYSTEMTIME now;
	::GetLocalTime (&now);
	static const wchar_t* kMonths[] = {
		L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
		L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"
	};
	unsigned hour = now.wHour % 12;
	if (hour == 0)
		hour = 12;
	const wchar_t* suffix = now.wHour < 12 ? L"am" : L"pm";
	const wchar_t* month = kMonths[now.wMonth >= 1 && now.wMonth <= 12 ? now.wMonth - 1 : 0];
	wchar_t buf[64] = {};
	swprintf (buf, 64, L"%u %s %u, %u:%02u %s",
		static_cast<unsigned> (now.wDay), month, static_cast<unsigned> (now.wYear),
		hour, static_cast<unsigned> (now.wMinute), suffix);
	return GhWideToUtf8 (buf);
}

} // namespace

std::wstring GhChecklistPlanFolder ()
{
	API_ProjectInfo info;
	if (ACAPI_ProjectOperation_Project (&info) != NoError || info.untitled || info.projectPath == nullptr)
		return std::wstring ();
	if (info.projectPath->GetLength () == 0)
		return std::wstring ();
	return ParentFolder (UniToWide (*info.projectPath));
}

GS::Ref<GHCheckDialog> GHCheckDialog::instance;

const GS::Guid& GHCheckDialog::PaletteGuid () { return gPaletteGuid; }

Int32 GHCheckDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHCheckDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHCheckDialog::GHCheckDialog () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	statusText (GetReference (), StatusId),
	folderButton (GetReference (), FolderId),
	refreshButton (GetReference (), RefreshId),
	fileLabel (GetReference (), FileLabelId),
	filePopup (GetReference (), FilePopupId),
	stageLabel (GetReference (), StageLabelId),
	stagePopup (GetReference (), StagePopupId),
	headerText (GetReference (), HeaderId),
	itemList (GetReference (), ListId),
	notesLabel (GetReference (), NotesLabelId),
	notesEdit (GetReference (), NotesEditId)
{
	Attach (*this);
	AttachToAllItems (*this);
	filePopup.Attach (*this);
	stagePopup.Attach (*this);
	notesEdit.Attach (*this);
	BeginEventProcessing ();
	Reload ();
}

GHCheckDialog::~GHCheckDialog () { EndEventProcessing (); }
void GHCheckDialog::ShowPalette () { Show (); }
void GHCheckDialog::HidePalette () { Hide (); }
bool GHCheckDialog::HasInstance () { return instance != nullptr; }

void GHCheckDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHCheckDialog ();
		ACAPI_KeepInMemory (true);
	}
}

GHCheckDialog& GHCheckDialog::GetInstance ()
{
	DBASSERT (HasInstance ());
	return *instance;
}

void GHCheckDialog::DestroyInstance () { instance = nullptr; }

void GHCheckDialog::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

std::string GHCheckDialog::CurrentInitials () const
{
	std::wstring name;
	API_ProjectInfo info;
	if (ACAPI_ProjectOperation_Project (&info) == NoError && info.teamwork && info.location_team != nullptr) {
		GS::UniString user;
		if (ACAPI_Teamwork_GetTeamworkProjectDetails (*info.location_team, nullptr, nullptr, &user) == NoError && user.GetLength () > 0)
			name = UniToWide (user);
	}
	if (name.empty ()) {
		wchar_t buf[256] = {};
		DWORD n = 256;
		if (::GetUserNameW (buf, &n))
			name = buf;
	}
	return SignedBy (GhWideToUtf8 (name));
}

void GHCheckDialog::PullNotes ()
{
	list_.notes = UniToUtf8 (notesEdit.GetText ());
}

bool GHCheckDialog::FolderIsTemplates () const
{
	const std::wstring templates = GhResolveFolder (L"GH Checklist", L"");
	if (templates.empty () || checklistFolder_.empty ())
		return false;
	return _wcsicmp (templates.c_str (), checklistFolder_.c_str ()) == 0;
}

bool GHCheckDialog::LoadChecklistFile (const std::wstring& path)
{
	std::string error;
	Checklist parsed;
	if (!LoadChecklist (GhReadUtf8 (path), parsed, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		fileOpen_ = false;
		return false;
	}
	list_ = parsed;
	jobPath_ = path;
	fileOpen_ = true;
	const bool was = applying_;
	applying_ = true;
	FillStages ();
	if (stagePopup.GetItemCount () > 0)
		stagePopup.SelectItem (1);
	notesEdit.SetText (ToUni (list_.notes));
	ShowStage ();
	applying_ = was;
	SetStatus (L"Notes and ticks are saved in the checklist file you have open.", false);
	return true;
}

bool GHCheckDialog::WriteJob ()
{
	PullNotes ();
	if (jobPath_.empty () || !fileOpen_)
		return false;
	if (!GhFileExists (jobPath_)) {
		fileOpen_ = false;
		SetStatus (L"That checklist file is no longer in the folder.", true);
		return false;
	}
	if (FolderIsTemplates ()) {
		SetStatus (L"This folder is the template folder. Open the folder beside the plan. Templates stay unchanged.", true);
		return false;
	}
	if (!GhWriteUtf8 (jobPath_, SaveChecklist (list_))) {
		SetStatus (L"Could not write the checklist file.", true);
		return false;
	}
	SetStatus (L"Notes and ticks are saved in the checklist file you have open.", false);
	return true;
}

void GHCheckDialog::FillStages ()
{
	const short previous = stagePopup.GetSelectedItem ();
	while (stagePopup.GetItemCount () > 0)
		stagePopup.DeleteItem (1);
	stagePopup.AppendItem ();
	stagePopup.SetItemText (1, ToUni (std::string ("All stages")));
	for (const CheckStage& stage : list_.stages) {
		stagePopup.AppendItem ();
		stagePopup.SetItemText (stagePopup.GetItemCount (), ToUni (stage.name));
	}
	if (previous >= 1 && previous <= stagePopup.GetItemCount ())
		stagePopup.SelectItem (previous);
	else
		stagePopup.SelectItem (1);
}

void GHCheckDialog::ShowStage ()
{
	short listWidth = itemList.GetWidth ();
	if (listWidth > 36)
		listWidth = static_cast<short> (listWidth - 18);
	if (listWidth < 200)
		listWidth = 400;
	const short byWidth = 150;
	const short whenWidth = 176;
	const short checkWidth = 36;
	short itemWidth = static_cast<short> (listWidth - checkWidth - byWidth - whenWidth);
	if (itemWidth < 80)
		itemWidth = 80;
	const std::string checkTitle = list_.columns.size () > 0 ? list_.columns[0] : "Check";
	const std::string itemTitle = list_.columns.size () > 1 ? list_.columns[1] : "Item";
	const std::string byTitle = list_.columns.size () > 2 ? list_.columns[2] : "Signed by";
	const std::string whenTitle = list_.columns.size () > 3 ? list_.columns[3] : "When";
	headerText.SetText (ToUni (checkTitle + "     " + itemTitle + "     " + byTitle + "     " + whenTitle));
	const short checkEnd = checkWidth;
	const short itemEnd = static_cast<short> (checkEnd + itemWidth);
	const short byEnd = static_cast<short> (itemEnd + byWidth);
	const short whenEnd = static_cast<short> (byEnd + whenWidth);
	itemList.SetTabFieldCount (4);
	itemList.SetTabFieldProperties (1, 0, checkEnd, DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
	itemList.SetTabFieldProperties (2, checkEnd, itemEnd, DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
	itemList.SetTabFieldProperties (3, itemEnd, byEnd, DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
	itemList.SetTabFieldProperties (4, byEnd, whenEnd, DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
	while (itemList.GetItemCount () > 0)
		itemList.DeleteItem (static_cast<short> (itemList.GetItemCount ()));
	rowRefs_.clear ();
	const short selected = stagePopup.GetSelectedItem ();
	const bool all = selected <= 1;
	const int onlyStage = selected - 2;
	for (int stage = 0; stage < static_cast<int> (list_.stages.size ()); ++stage) {
		if (!all && stage != onlyStage)
			continue;
		const CheckStage& block = list_.stages[static_cast<size_t> (stage)];
		for (int item = 0; item < static_cast<int> (block.items.size ()); ++item) {
			const CheckItem& row = block.items[static_cast<size_t> (item)];
			if (!ItemShown (list_, row))
				continue;
			itemList.AppendItem ();
			const short idx = static_cast<short> (itemList.GetItemCount ());
			std::string label = row.text;
			if (all)
				label = block.name + " - " + row.text;
			itemList.SetTabItemText (idx, 1, row.done ? ToUni (std::wstring (L"\u2611")) : ToUni (std::wstring (L"\u2610")));
			itemList.SetTabItemText (idx, 2, ToUni (label));
			itemList.SetTabItemText (idx, 3, ToUni (row.by));
			itemList.SetTabItemText (idx, 4, ToUni (row.when));
			itemList.SetItemColor (idx, row.done
				? Gfx::Color (static_cast<UChar> (20), static_cast<UChar> (120), static_cast<UChar> (60))
				: Gfx::Color (static_cast<UChar> (0), static_cast<UChar> (0), static_cast<UChar> (0)));
			rowRefs_.push_back (RowRef { stage, item });
		}
	}
}

void GhChooseTemplateFolder ()
{
	const std::wstring picked = GhPickFolder (L"Choose the folder that holds the checklist templates");
	if (picked.empty ())
		return;
	GhRememberPath (L"GH Checklist", picked);
	if (GHCreateDialog::HasInstance () && GHCreateDialog::GetInstance ().IsVisible ())
		GHCreateDialog::GetInstance ().ShowPalette ();
	if (GHOverwriteDialog::HasInstance () && GHOverwriteDialog::GetInstance ().IsVisible ())
		GHOverwriteDialog::GetInstance ().ShowPalette ();
}

std::wstring GHCheckDialog::CurrentChecklistPath () const
{
	return fileOpen_ ? jobPath_ : std::wstring ();
}

void GHCheckDialog::AdoptChecklist (const std::wstring& path, bool show)
{
	jobPath_ = path;
	checklistFolder_ = ParentFolder (path);
	planFolder_ = GhChecklistPlanFolder ();
	folderChosen_ = !planFolder_.empty () && _wcsicmp (checklistFolder_.c_str (), planFolder_.c_str ()) != 0;
	if (show)
		ShowPalette ();
	Reload ();
}

void GHCheckDialog::Reload ()
{
	applying_ = true;
	const std::wstring plan = GhChecklistPlanFolder ();
	if (_wcsicmp (plan.c_str (), planFolder_.c_str ()) != 0) {
		planFolder_ = plan;
		folderChosen_ = false;
		checklistFolder_.clear ();
	}
	if (!folderChosen_)
		checklistFolder_ = planFolder_;

	const std::wstring keep = jobPath_;
	checklistFiles_.clear ();
	while (filePopup.GetItemCount () > 0)
		filePopup.DeleteItem (filePopup.GetItemCount ());
	if (GhFolderExists (checklistFolder_))
		checklistFiles_ = GhListJson (checklistFolder_);
	for (const std::wstring& file : checklistFiles_) {
		filePopup.AppendItem ();
		filePopup.SetItemText (filePopup.GetItemCount (), ToUni (FileStem (file)));
	}

	short match = 0;
	if (!keep.empty ()) {
		for (short i = 0; i < static_cast<short> (checklistFiles_.size ()); ++i) {
			if (_wcsicmp (checklistFiles_[static_cast<size_t> (i)].c_str (), keep.c_str ()) == 0)
				match = static_cast<short> (i + 1);
		}
	}
	if (match == 0 && !checklistFiles_.empty ())
		match = 1;

	list_ = Checklist ();
	fileOpen_ = false;
	jobPath_.clear ();
	std::wstring note = L"Open chooses the checklist folder. It starts as the folder beside the plan.";
	bool problem = checklistFolder_.empty ();
	if (checklistFolder_.empty ())
		note = L"Save the PLN first, or press Open and choose the checklist folder.";
	else if (checklistFiles_.empty ())
		note = L"No checklists in this folder. Create checklist adds one from a template.";
	else if (FolderIsTemplates ()) {
		note = L"This is the template folder. Open the folder beside the plan so the templates stay unchanged.";
		problem = true;
	}

	if (match > 0)
		filePopup.SelectItem (match);
	applying_ = false;
	if (match > 0 && !FolderIsTemplates ())
		LoadChecklistFile (checklistFiles_[static_cast<size_t> (match - 1)]);
	else {
		FillStages ();
		ShowStage ();
		notesEdit.SetText (ToUni (std::string ()));
		SetStatus (note, problem);
	}
}

void GHCheckDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () == &refreshButton) {
		if (fileOpen_)
			WriteJob ();
		Reload ();
		return;
	}
	if (ev.GetSource () != &folderButton)
		return;
	const std::wstring picked = GhPickFolder (L"Choose the folder that holds the checklists");
	if (picked.empty ())
		return;
	checklistFolder_ = picked;
	folderChosen_ = true;
	jobPath_.clear ();
	fileOpen_ = false;
	Reload ();
}

void GHCheckDialog::ListBoxClicked (const DG::ListBoxClickEvent& ev)
{
	if (applying_)
		return;
	if (!fileOpen_) {
		SetStatus (L"Choose a checklist file in this folder first.", true);
		return;
	}
	const int row = ev.GetListItem () - 1;
	if (row < 0 || static_cast<size_t> (row) >= rowRefs_.size ())
		return;
	const RowRef ref = rowRefs_[static_cast<size_t> (row)];
	if (!ToggleItem (list_, ref.stage, ref.item, CurrentInitials (), CurrentWhen ()))
		return;
	ShowStage ();
	WriteJob ();
}

void GHCheckDialog::PopUpChanged (const DG::PopUpChangeEvent& ev)
{
	if (applying_)
		return;
	if (ev.GetSource () == &stagePopup) {
		ShowStage ();
		return;
	}
	const short selected = filePopup.GetSelectedItem ();
	if (selected < 1 || static_cast<size_t> (selected) > checklistFiles_.size ())
		return;
	const std::wstring next = checklistFiles_[static_cast<size_t> (selected - 1)];
	if (fileOpen_ && _wcsicmp (next.c_str (), jobPath_.c_str ()) != 0)
		WriteJob ();
	LoadChecklistFile (next);
}

void GHCheckDialog::TextEditChanged (const DG::TextEditChangeEvent& ev)
{
	if (applying_ || ev.GetSource () != &notesEdit)
		return;
	PullNotes ();
	if (fileOpen_)
		WriteJob ();
}

void GHCheckDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	if (fileOpen_)
		WriteJob ();
	Hide ();
	*accepted = true;
}

void GHCheckDialog::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	Reload ();
}

void GHCheckDialog::PanelResized (const DG::PanelResizeEvent& ev)
{
	const short dx = ev.GetHorizontalChange ();
	const short dy = ev.GetVerticalChange ();
	BeginMoveResizeItems ();
	statusText.Resize (dx, 0);
	refreshButton.Move (dx, 0);
	folderButton.Move (dx, 0);
	filePopup.Resize (dx, 0);
	stagePopup.Resize (dx, 0);
	headerText.Resize (dx, 0);
	itemList.Resize (dx, dy);
	notesLabel.Move (0, dy);
	notesLabel.Resize (dx, 0);
	notesEdit.Move (0, dy);
	notesEdit.Resize (dx, 0);
	EndMoveResizeItems ();
	ShowStage ();
}
