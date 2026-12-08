#include "GHCheckDialog.hpp"
#include "ResourceIds.hpp"
#include "GhFiles.hpp"

#include "UniStringWStringConversion.hpp"

#include <windows.h>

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
	templatePopup (GetReference (), TemplatePopupId),
	stageTabs (GetReference (), StageTabId),
	headerText (GetReference (), HeaderId),
	itemList (GetReference (), ListId),
	notesLabel (GetReference (), NotesLabelId),
	notesEdit (GetReference (), NotesEditId)
{
	Attach (*this);
	AttachToAllItems (*this);
	templatePopup.Attach (*this);
	stageTabs.Attach (*this);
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

void GHCheckDialog::SaveJob ()
{
	if (jobPath_.empty ()) {
		const std::wstring plan = PlanFolder ();
		if (plan.empty ()) {
			SetStatus (L"Save the PLN first. The checklist copy is kept in the same folder as the plan.", true);
			return;
		}
		jobPath_ = plan + L"\\GH Checklist.json";
	}
	if (!GhWriteUtf8 (jobPath_, SaveChecklist (list_))) {
		SetStatus (L"Could not save the checklist beside the plan.", true);
		return;
	}
	jobSaved_ = true;
	SetStatus (L"Saved beside the plan. " + jobPath_, false);
}

void GHCheckDialog::FillStages ()
{
	const short need = static_cast<short> (list_.stages.size ());
	while (stageTabs.GetItemCount () > need && stageTabs.GetItemCount () > 1)
		stageTabs.DeleteItem (stageTabs.GetItemCount ());
	for (short i = 1; i <= need; ++i) {
		if (i > stageTabs.GetItemCount ())
			stageTabs.AppendItem ();
		stageTabs.SetItemText (i, ToUni (list_.stages[static_cast<size_t> (i - 1)].name));
	}
	if (need == 0 && stageTabs.GetItemCount () > 0)
		stageTabs.SetItemText (1, ToUni (std::string ("Stage")));
	if (stageTabs.GetItemCount () > 0 && stageTabs.GetSelectedItem () < 1)
		stageTabs.SelectItem (1);
}

void GHCheckDialog::ShowStage ()
{
	short listWidth = itemList.GetWidth ();
	if (listWidth > 36)
		listWidth = static_cast<short> (listWidth - 18);
	if (listWidth < 200)
		listWidth = 400;
	const short byWidth = 180;
	const short checkWidth = 36;
	short itemWidth = static_cast<short> (listWidth - checkWidth - byWidth);
	if (itemWidth < 80)
		itemWidth = 80;
	const std::string checkTitle = list_.columns.size () > 0 ? list_.columns[0] : "Check";
	const std::string itemTitle = list_.columns.size () > 1 ? list_.columns[1] : "Item";
	const std::string byTitle = list_.columns.size () > 2 ? list_.columns[2] : "Signed by";
	headerText.SetText (ToUni (checkTitle + "     " + itemTitle + "     " + byTitle));
	const short checkEnd = checkWidth;
	const short itemEnd = static_cast<short> (checkEnd + itemWidth);
	const short byEnd = static_cast<short> (itemEnd + byWidth);
	itemList.SetTabFieldCount (3);
	itemList.SetTabFieldProperties (1, 0, checkEnd, DG::ListBox::Left, DG::ListBox::EndTruncate, false, false);
	itemList.SetTabFieldProperties (2, checkEnd, itemEnd, DG::ListBox::Left, DG::ListBox::EndTruncate, false, false);
	itemList.SetTabFieldProperties (3, itemEnd, byEnd, DG::ListBox::Left, DG::ListBox::EndTruncate, false, false);
	while (itemList.GetItemCount () > 0)
		itemList.DeleteItem (static_cast<short> (itemList.GetItemCount ()));
	const short selected = stageTabs.GetSelectedItem ();
	const int stage = selected - 1;
	if (stage < 0 || stage >= static_cast<int> (list_.stages.size ()))
		return;
	for (const CheckItem& item : list_.stages[static_cast<size_t> (stage)].items) {
		itemList.AppendItem ();
		const short idx = static_cast<short> (itemList.GetItemCount ());
		itemList.SetTabItemText (idx, 1, item.done ? ToUni (std::wstring (L"\u2611")) : ToUni (std::wstring (L"\u2610")));
		itemList.SetTabItemText (idx, 2, ToUni (item.text));
		itemList.SetTabItemText (idx, 3, ToUni (item.by));
		itemList.SetItemColor (idx, item.done
			? Gfx::Color (static_cast<UChar> (20), static_cast<UChar> (120), static_cast<UChar> (60))
			: Gfx::Color (static_cast<UChar> (40), static_cast<UChar> (40), static_cast<UChar> (40)));
	}
}

void GHCheckDialog::LoadTemplateFile (const std::wstring& file, std::wstring& note, bool& problem)
{
	std::string error;
	Checklist parsed;
	if (!LoadChecklist (GhReadUtf8 (file), parsed, error)) {
		note = GhUtf8ToWide (error);
		problem = true;
		return;
	}
	list_ = parsed;
	note = L"Example opened. Save it beside the plan before you tick anything.";
	problem = false;
}

void GHCheckDialog::Reload ()
{
	applying_ = true;
	templateFolder_ = GhResolveFolder (L"GH Checklist", L"");
	const bool folderOk = GhFolderExists (templateFolder_);
	templateFiles_ = folderOk ? GhListJson (templateFolder_) : std::vector<std::wstring> ();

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
	list_ = Checklist ();
	const std::wstring plan = PlanFolder ();
	if (!plan.empty ())
		jobPath_ = plan + L"\\GH Checklist.json";

	std::wstring note = L"Open an example JSON, choose the template, then Save before you tick the plan.";
	bool problem = templateFiles_.empty ();
	if (!jobPath_.empty () && GhFileExists (jobPath_)) {
		std::string error;
		if (LoadChecklist (GhReadUtf8 (jobPath_), list_, error)) {
			jobSaved_ = true;
			note = L"Job checklist beside the plan. " + jobPath_;
			problem = false;
		} else {
			note = GhUtf8ToWide (error);
			problem = true;
		}
	} else if (!preferFile_.empty ()) {
		LoadTemplateFile (preferFile_, note, problem);
	}

	short match = 0;
	if (jobSaved_) {
		for (short i = 0; i < static_cast<short> (labels.size ()); ++i) {
			if (labels[static_cast<size_t> (i)] == list_.templateName)
				match = static_cast<short> (i + 1);
		}
	} else if (!preferFile_.empty ()) {
		for (short i = 0; i < static_cast<short> (templateFiles_.size ()); ++i) {
			if (templateFiles_[static_cast<size_t> (i)] == preferFile_)
				match = static_cast<short> (i + 1);
		}
	}
	if (match > 0)
		templatePopup.SelectItem (match);

	FillStages ();
	if (stageTabs.GetItemCount () > 0)
		stageTabs.SelectItem (1);
	notesEdit.SetText (ToUni (list_.notes));
	ShowStage ();
	SetStatus (note, problem);
	applying_ = false;
}

void GHCheckDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () == &folderButton) {
		const std::wstring picked = GhPickJsonFile (L"Open an example checklist");
		if (picked.empty ())
			return;
		const std::wstring folder = ParentFolder (picked);
		if (folder.empty ())
			return;
		GhRememberPath (L"GH Checklist", folder);
		preferFile_ = picked;
		Reload ();
		return;
	}
	if (ev.GetSource () != &saveButton)
		return;
	if (list_.stages.empty ()) {
		SetStatus (L"Open an example JSON and choose the template before you save it.", true);
		return;
	}
	const std::wstring plan = PlanFolder ();
	if (plan.empty ()) {
		SetStatus (L"Save the PLN first. The checklist copy is kept in the same folder as the plan.", true);
		return;
	}
	jobPath_ = plan + L"\\GH Checklist.json";
	SaveJob ();
}

void GHCheckDialog::ListBoxClicked (const DG::ListBoxClickEvent& ev)
{
	if (applying_)
		return;
	if (!jobSaved_) {
		SetStatus (L"Open the example and Save it beside the plan before you tick a row.", true);
		return;
	}
	const short selected = stageTabs.GetSelectedItem ();
	const int stage = selected - 1;
	const int item = ev.GetListItem () - 1;
	if (!ToggleItem (list_, stage, item, CurrentInitials ()))
		return;
	ShowStage ();
	SaveJob ();
}

void GHCheckDialog::PopUpChanged (const DG::PopUpChangeEvent&)
{
	if (applying_)
		return;
	const short selected = templatePopup.GetSelectedItem ();
	if (jobSaved_) {
		applying_ = true;
		for (short i = 1; i <= templatePopup.GetItemCount (); ++i) {
			if (UniToUtf8 (templatePopup.GetItemText (i)) == list_.templateName) {
				templatePopup.SelectItem (i);
				break;
			}
		}
		applying_ = false;
		SetStatus (L"This job already has a checklist beside the PLN.", false);
		return;
	}
	if (selected < 1 || static_cast<size_t> (selected) > templateFiles_.size ())
		return;
	std::string error;
	Checklist parsed;
	if (!LoadChecklist (GhReadUtf8 (templateFiles_[static_cast<size_t> (selected - 1)]), parsed, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return;
	}
	list_ = parsed;
	applying_ = true;
	FillStages ();
	if (stageTabs.GetItemCount () > 0)
		stageTabs.SelectItem (1);
	notesEdit.SetText (ToUni (list_.notes));
	ShowStage ();
	applying_ = false;
	SetStatus (L"Template chosen. Save it beside the plan before you tick a row.", false);
}

void GHCheckDialog::NormalTabChanged (const DG::NormalTabChangeEvent&)
{
	if (!applying_)
		ShowStage ();
}

void GHCheckDialog::TextEditChanged (const DG::TextEditChangeEvent& ev)
{
	if (applying_ || ev.GetSource () != &notesEdit)
		return;
	list_.notes = UniToUtf8 (notesEdit.GetText ());
	if (jobSaved_)
		SaveJob ();
}

void GHCheckDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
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
	stageTabs.Resize (dx, 0);
	headerText.Resize (dx, 0);
	itemList.Resize (dx, dy);
	notesLabel.Move (0, dy);
	notesLabel.Resize (dx, 0);
	notesEdit.Move (0, dy);
	notesEdit.Resize (dx, 0);
	EndMoveResizeItems ();
	ShowStage ();
}
