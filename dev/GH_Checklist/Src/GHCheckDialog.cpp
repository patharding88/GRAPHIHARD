#include "GHCheckDialog.hpp"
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

std::wstring PlanFolder ()
{
	API_ProjectInfo info;
	if (ACAPI_ProjectOperation_Project (&info) != NoError || info.untitled || info.projectPath == nullptr)
		return std::wstring ();
	if (info.projectPath->GetLength () == 0)
		return std::wstring ();
	return ParentFolder (UniToWide (*info.projectPath));
}

} // namespace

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
	saveButton (GetReference (), SaveId),
	templateLabel (GetReference (), TemplateLabelId),
	templatePopup (GetReference (), TemplatePopupId),
	stageLabel (GetReference (), StageLabelId),
	stagePopup (GetReference (), StagePopupId),
	headerText (GetReference (), HeaderId),
	itemList (GetReference (), ListId),
	notesLabel (GetReference (), NotesLabelId),
	notesEdit (GetReference (), NotesEditId)
{
	Attach (*this);
	AttachToAllItems (*this);
	templatePopup.Attach (*this);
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

bool GHCheckDialog::JobLocked () const
{
	return jobSaved_ && !jobPath_.empty () && GhFileExists (jobPath_);
}

bool GHCheckDialog::IsTemplateFile (const std::wstring& path) const
{
	for (const std::wstring& file : templateFiles_) {
		if (_wcsicmp (file.c_str (), path.c_str ()) == 0)
			return true;
	}
	return false;
}

void GHCheckDialog::UpdateSaveButton ()
{
	if (JobLocked ()) {
		saveButton.Disable ();
		templatePopup.Disable ();
	} else {
		saveButton.Enable ();
		templatePopup.Enable ();
	}
}

short GHCheckDialog::TemplateToSave () const
{
	short selected = templatePopup.GetSelectedItem ();
	if (selected < 1 && templatePopup.GetItemCount () > 0 && !templateFiles_.empty ())
		selected = 1;
	if (selected < 1 || static_cast<size_t> (selected) > templateFiles_.size ())
		return 0;
	return selected;
}

bool GHCheckDialog::LoadTemplateAt (short index)
{
	if (index < 1 || static_cast<size_t> (index) > templateFiles_.size ()) {
		SetStatus (L"Choose a template before you save it to the job.", true);
		return false;
	}
	std::string error;
	Checklist parsed;
	if (!LoadChecklist (GhReadUtf8 (templateFiles_[static_cast<size_t> (index - 1)]), parsed, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return false;
	}
	list_ = parsed;
	const bool was = applying_;
	applying_ = true;
	if (templatePopup.GetSelectedItem () != index)
		templatePopup.SelectItem (index);
	FillStages ();
	if (stagePopup.GetItemCount () > 0)
		stagePopup.SelectItem (1);
	notesEdit.SetText (ToUni (list_.notes));
	ShowStage ();
	applying_ = was;
	return true;
}

bool IsJobChecklistFile (const std::wstring& path);

bool GHCheckDialog::WriteJob (bool create)
{
	PullNotes ();
	if (jobPath_.empty ()) {
		const std::wstring plan = PlanFolder ();
		if (plan.empty ()) {
			SetStatus (L"Save the PLN first. The job checklist is kept in the same folder as the plan.", true);
			return false;
		}
		jobPath_ = plan + L"\\GH Checklist.json";
	}
	if (!create && !GhFileExists (jobPath_)) {
		jobSaved_ = false;
		replacing_ = false;
		jobTemplate_.clear ();
		UpdateSaveButton ();
		SetStatus (L"GH Checklist.json was removed from the plan folder. Press Save to job when you want it written again.", true);
		return false;
	}
	if (list_.stages.empty ()) {
		SetStatus (L"Choose a template before you save it to the job.", true);
		return false;
	}
	if (!IsJobChecklistFile (jobPath_) || IsTemplateFile (jobPath_)) {
		SetStatus (L"The checklist will not change a template file. Save to job writes GH Checklist.json beside the plan.", true);
		return false;
	}
	if (!GhWriteUtf8 (jobPath_, SaveChecklist (list_))) {
		SetStatus (L"Could not write GH Checklist.json beside the plan.", true);
		return false;
	}
	jobSaved_ = true;
	replacing_ = false;
	jobTemplate_ = list_.templateName;
	UpdateSaveButton ();
	SetStatus (L"Notes and ticks are in GH Checklist.json beside the plan.", false);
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

bool IsJobChecklistFile (const std::wstring& path)
{
	std::wstring name = FileStem (path);
	for (wchar_t& c : name)
		c = static_cast<wchar_t> (::towlower (c));
	return name == L"gh checklist";
}

void GHCheckDialog::Reload ()
{
	applying_ = true;
	templateFolder_ = GhResolveFolder (L"GH Checklist", L"");
	const bool folderOk = GhFolderExists (templateFolder_);
	templateFiles_.clear ();
	if (folderOk) {
		for (const std::wstring& file : GhListJson (templateFolder_)) {
			if (!IsJobChecklistFile (file))
				templateFiles_.push_back (file);
		}
	}

	while (templatePopup.GetItemCount () > 0)
		templatePopup.DeleteItem (templatePopup.GetItemCount ());
	std::vector<std::string> labels;
	for (const std::wstring& file : templateFiles_) {
		Checklist parsed;
		std::string error;
		std::string label = GhWideToUtf8 (FileStem (file));
		if (LoadChecklist (GhReadUtf8 (file), parsed, error) && !parsed.templateName.empty ())
			label = parsed.templateName;
		labels.push_back (label);
		templatePopup.AppendItem ();
		templatePopup.SetItemText (templatePopup.GetItemCount (), ToUni (label));
	}

	jobPath_.clear ();
	jobSaved_ = false;
	replacing_ = false;
	jobTemplate_.clear ();
	list_ = Checklist ();
	const std::wstring plan = PlanFolder ();
	if (!plan.empty ())
		jobPath_ = plan + L"\\GH Checklist.json";

	std::wstring note = L"Preview only. Press Save to job to write GH Checklist.json beside the plan.";
	bool problem = templateFiles_.empty ();
	bool loadedJob = false;
	if (templateFiles_.empty ())
		note = L"Checklist Settings chooses the folder that holds the templates.";
	if (!jobPath_.empty () && GhFileExists (jobPath_)) {
		std::string error;
		if (LoadChecklist (GhReadUtf8 (jobPath_), list_, error)) {
			jobSaved_ = true;
			jobTemplate_ = list_.templateName;
			loadedJob = true;
			note = L"This job has a checklist beside the plan. The template list is closed.";
			problem = false;
		} else {
			note = GhUtf8ToWide (error);
			problem = true;
		}
	}

	short match = 0;
	if (!list_.templateName.empty ()) {
		for (short i = 0; i < static_cast<short> (labels.size ()); ++i) {
			if (labels[static_cast<size_t> (i)] == list_.templateName)
				match = static_cast<short> (i + 1);
		}
		if (match == 0 && jobSaved_) {
			templatePopup.AppendItem ();
			match = templatePopup.GetItemCount ();
			templatePopup.SetItemText (match, ToUni (list_.templateName));
		}
	}
	if (match == 0 && !templateFiles_.empty ())
		match = 1;
	if (match > 0)
		templatePopup.SelectItem (match);

	const bool jobFilePresent = !jobPath_.empty () && GhFileExists (jobPath_);
	if (loadedJob) {
		FillStages ();
		if (stagePopup.GetItemCount () > 0)
			stagePopup.SelectItem (1);
		notesEdit.SetText (ToUni (list_.notes));
		ShowStage ();
	} else if (!templateFiles_.empty () && !jobFilePresent) {
		if (!LoadTemplateAt (match))
			problem = true;
		else
			note = L"Preview only. Save to job copies it beside the plan and leaves the template file unchanged.";
	} else {
		FillStages ();
		ShowStage ();
	}
	SetStatus (note, problem);
	UpdateSaveButton ();
	applying_ = false;
}

void GHCheckDialog::ChooseTemplateFolder ()
{
	const std::wstring picked = GhPickFolder (L"Choose the folder that holds the checklist templates");
	if (picked.empty ())
		return;
	GhRememberPath (L"GH Checklist", picked);
	Reload ();
}

void GHCheckDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () == &folderButton) {
		ChooseTemplateFolder ();
		return;
	}
	if (ev.GetSource () != &saveButton)
		return;
	if (JobLocked ())
		return;
	const std::wstring plan = PlanFolder ();
	if (plan.empty ()) {
		SetStatus (L"Save the PLN first. The job checklist is kept in the same folder as the plan.", true);
		return;
	}
	if (GhFileExists (plan + L"\\GH Checklist.json") && !jobSaved_) {
		SetStatus (L"GH Checklist.json beside the plan could not be read. Rename it if you want a new one.", true);
		return;
	}
	if (list_.stages.empty () && !LoadTemplateAt (TemplateToSave ()))
		return;
	jobPath_ = plan + L"\\GH Checklist.json";
	if (IsTemplateFile (jobPath_)) {
		SetStatus (L"The checklist will not change a template file.", true);
		return;
	}
	WriteJob (true);
}

void GHCheckDialog::OverwriteJobChecklist ()
{
	if (!IsVisible ())
		ShowPalette ();
	const std::wstring plan = PlanFolder ();
	if (plan.empty ()) {
		SetStatus (L"Save the PLN first. The job checklist is kept in the same folder as the plan.", true);
		return;
	}
	const std::wstring picked = GhPickJsonFile (L"Choose a template to copy onto this job. The template file is not changed.");
	if (picked.empty ())
		return;
	if (IsJobChecklistFile (picked)) {
		SetStatus (L"Choose a template file. GH Checklist.json beside the plan is the job copy.", true);
		return;
	}
	std::string error;
	Checklist parsed;
	if (!LoadChecklist (GhReadUtf8 (picked), parsed, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return;
	}
	list_ = parsed;
	applying_ = true;
	FillStages ();
	if (stagePopup.GetItemCount () > 0)
		stagePopup.SelectItem (1);
	notesEdit.SetText (ToUni (list_.notes));
	ShowStage ();
	applying_ = false;
	jobPath_ = plan + L"\\GH Checklist.json";
	replacing_ = false;
	if (WriteJob (true))
		SetStatus (L"The job checklist was replaced with that template. The template file was left unchanged.", false);
}

void GHCheckDialog::ListBoxClicked (const DG::ListBoxClickEvent& ev)
{
	if (applying_)
		return;
	if (!JobLocked ()) {
		jobSaved_ = false;
		jobTemplate_.clear ();
		UpdateSaveButton ();
		SetStatus (L"Press Save to job before you tick a row. That writes GH Checklist.json beside the plan.", true);
		return;
	}
	const int row = ev.GetListItem () - 1;
	if (row < 0 || static_cast<size_t> (row) >= rowRefs_.size ())
		return;
	const RowRef ref = rowRefs_[static_cast<size_t> (row)];
	if (!ToggleItem (list_, ref.stage, ref.item, CurrentInitials (), CurrentWhen ()))
		return;
	ShowStage ();
	WriteJob (false);
}

void GHCheckDialog::PopUpChanged (const DG::PopUpChangeEvent& ev)
{
	if (applying_)
		return;
	if (ev.GetSource () == &stagePopup) {
		ShowStage ();
		return;
	}
	if (JobLocked ()) {
		applying_ = true;
		for (short i = 1; i <= templatePopup.GetItemCount (); ++i) {
			if (UniToUtf8 (templatePopup.GetItemText (i)) == jobTemplate_) {
				templatePopup.SelectItem (i);
				break;
			}
		}
		applying_ = false;
		SetStatus (L"This job already has a checklist. The template list stays closed.", false);
		return;
	}
	const short selected = templatePopup.GetSelectedItem ();
	if (selected < 1 || static_cast<size_t> (selected) > templateFiles_.size ())
		return;
	if (!LoadTemplateAt (selected))
		return;
	replacing_ = false;
	SetStatus (L"Preview only. Save to job copies it beside the plan and leaves the template file unchanged.", false);
}

void GHCheckDialog::TextEditChanged (const DG::TextEditChangeEvent& ev)
{
	if (applying_ || ev.GetSource () != &notesEdit)
		return;
	PullNotes ();
	if (JobLocked ())
		WriteJob (false);
}

void GHCheckDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	if (jobSaved_ && !replacing_)
		WriteJob (false);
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
	folderButton.Move (dx, 0);
	saveButton.Move (dx, 0);
	templatePopup.Resize (dx, 0);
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
