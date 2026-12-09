#include "GHCheckSheets.hpp"
#include "GHCheckDialog.hpp"
#include "ResourceIds.hpp"
#include "GhFiles.hpp"
#include "GHCheck.hpp"

#include "UniStringWStringConversion.hpp"

#include <cwchar>
#include <string>
#include <vector>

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

std::wstring FileStem (const std::wstring& path)
{
	const size_t slash = path.find_last_of (L"\\/");
	std::wstring name = slash == std::wstring::npos ? path : path.substr (slash + 1);
	const size_t dot = name.rfind (L'.');
	if (dot != std::wstring::npos)
		name = name.substr (0, dot);
	return name;
}

std::wstring ParentFolder (const std::wstring& path)
{
	const size_t slash = path.find_last_of (L"\\/");
	if (slash == std::wstring::npos)
		return std::wstring ();
	return path.substr (0, slash);
}

std::wstring SafeName (std::wstring name)
{
	std::wstring out;
	for (wchar_t c : name) {
		if (c < 32 || wcschr (L"\\/:*?\"<>|", c) != nullptr)
			continue;
		out.push_back (c);
	}
	while (!out.empty () && (out.back () == L' ' || out.back () == L'.'))
		out.pop_back ();
	while (!out.empty () && out.front () == L' ')
		out.erase (out.begin ());
	return out;
}

bool SameFolder (const std::wstring& a, const std::wstring& b)
{
	return !a.empty () && _wcsicmp (a.c_str (), b.c_str ()) == 0;
}

void FillTemplates (DG::PopUp& popup, std::vector<std::wstring>& files)
{
	files.clear ();
	while (popup.GetItemCount () > 0)
		popup.DeleteItem (popup.GetItemCount ());
	const std::wstring folder = GhResolveFolder (L"GH Checklist", L"");
	if (!GhFolderExists (folder))
		return;
	files = GhListJson (folder);
	for (const std::wstring& file : files) {
		Checklist parsed;
		std::string error;
		std::string label = GhWideToUtf8 (FileStem (file));
		if (LoadChecklist (GhReadUtf8 (file), parsed, error) && !parsed.templateName.empty ())
			label = parsed.templateName;
		popup.AppendItem ();
		popup.SetItemText (popup.GetItemCount (), ToUni (label));
	}
	if (popup.GetItemCount () > 0)
		popup.SelectItem (1);
}

std::wstring SelectedTemplate (const DG::PopUp& popup, const std::vector<std::wstring>& files)
{
	const short selected = popup.GetSelectedItem ();
	if (selected < 1 || static_cast<size_t> (selected) > files.size ())
		return std::wstring ();
	return files[static_cast<size_t> (selected - 1)];
}

GSErrCode PaletteMessage (Int32 referenceID, Int32 ownerId, API_PaletteMessageID messageID, GS::IntPtr param,
	bool (*has) (), void (*show) (), void (*hide) (), void (*disable) (), void (*enable) ())
{
	if (referenceID != ownerId)
		return NoError;
	switch (messageID) {
		case APIPalMsg_OpenPalette:
			show ();
			break;
		case APIPalMsg_ClosePalette:
		case APIPalMsg_HidePalette_Begin:
			if (has ()) hide ();
			break;
		case APIPalMsg_HidePalette_End:
			if (has ()) show ();
			break;
		case APIPalMsg_DisableItems_Begin:
			if (has ()) disable ();
			break;
		case APIPalMsg_DisableItems_End:
			if (has ()) enable ();
			break;
		case APIPalMsg_IsPaletteVisible:
			*(reinterpret_cast<bool*> (param)) = has ();
			break;
		default: break;
	}
	return NoError;
}

} // namespace

static const GS::Guid gCreateGuid ("9B3F7E40-1A6C-4D85-E4F9-5C0B2A3D8E16");
static const GS::Guid gOverwriteGuid ("AC4018F5-2B7D-4E96-F50A-6D1C3B4E9F27");

GS::Ref<GHCreateDialog> GHCreateDialog::instance;
GS::Ref<GHOverwriteDialog> GHOverwriteDialog::instance;

const GS::Guid& GHCreateDialog::PaletteGuid () { return gCreateGuid; }
Int32 GHCreateDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHCreateDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
	return PaletteMessage (referenceID, PaletteRefId (), messageID, param,
		[] { return HasInstance () && GetInstance ().IsVisible (); },
		[] { if (!HasInstance ()) CreateInstance (); GetInstance ().ShowPalette (); },
		[] { if (HasInstance ()) GetInstance ().HidePalette (); },
		[] { if (HasInstance ()) GetInstance ().DisableItems (); },
		[] { if (HasInstance ()) GetInstance ().EnableItems (); });
}

GHCreateDialog::GHCreateDialog () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_CREATE_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	statusText (GetReference (), StatusId),
	templateLabel (GetReference (), TemplateLabelId),
	templatePopup (GetReference (), TemplatePopupId),
	nameLabel (GetReference (), NameLabelId),
	nameEdit (GetReference (), NameEditId),
	saveButton (GetReference (), SaveId)
{
	Attach (*this);
	AttachToAllItems (*this);
	templatePopup.Attach (*this);
	nameEdit.Attach (*this);
	BeginEventProcessing ();
	Reload ();
}

GHCreateDialog::~GHCreateDialog () { EndEventProcessing (); }
void GHCreateDialog::ShowPalette () { Show (); Reload (); }
void GHCreateDialog::HidePalette () { Hide (); }
bool GHCreateDialog::HasInstance () { return instance != nullptr; }
void GHCreateDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHCreateDialog ();
		ACAPI_KeepInMemory (true);
	}
}
GHCreateDialog& GHCreateDialog::GetInstance () { return *instance; }
void GHCreateDialog::DestroyInstance () { instance = nullptr; }

void GHCreateDialog::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

void GHCreateDialog::ApplyNameFromTemplate ()
{
	if (nameEdited_)
		return;
	const short selected = templatePopup.GetSelectedItem ();
	if (selected < 1)
		return;
	applying_ = true;
	nameEdit.SetText (templatePopup.GetItemText (selected));
	applying_ = false;
}

void GHCreateDialog::Reload ()
{
	applying_ = true;
	nameEdited_ = false;
	FillTemplates (templatePopup, templateFiles_);
	applying_ = false;
	ApplyNameFromTemplate ();
	if (templateFiles_.empty ())
		SetStatus (L"Set Template Folder chooses where the templates are kept.", true);
	else
		SetStatus (L"Save to job writes a new checklist beside the plan. The template file stays unchanged.", false);
}

void GHCreateDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () != &saveButton)
		return;
	const std::wstring plan = GhChecklistPlanFolder ();
	if (plan.empty ()) {
		SetStatus (L"Save the PLN first. The new checklist is kept in the same folder as the plan.", true);
		return;
	}
	const std::wstring name = SafeName (UniToWide (nameEdit.GetText ()));
	if (name.empty ()) {
		SetStatus (L"Type a name for the new checklist.", true);
		return;
	}
	const std::wstring path = plan + L"\\" + name + L".json";
	if (GhFileExists (path)) {
		SetStatus (L"A checklist with that name is already beside the plan. Type another name.", true);
		return;
	}
	const std::wstring source = SelectedTemplate (templatePopup, templateFiles_);
	if (source.empty ()) {
		SetStatus (L"Choose a template first.", true);
		return;
	}
	if (SameFolder (ParentFolder (source), plan)) {
		SetStatus (L"The template folder is the plan folder. Set Template Folder somewhere else so a template is not overwritten.", true);
		return;
	}
	std::string error;
	Checklist parsed;
	if (!LoadChecklist (GhReadUtf8 (source), parsed, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return;
	}
	parsed.templateName = GhWideToUtf8 (name);
	if (!GhWriteUtf8 (path, SaveChecklist (parsed))) {
		SetStatus (L"Could not write the new checklist beside the plan.", true);
		return;
	}
	Hide ();
	if (!GHCheckDialog::HasInstance ())
		GHCheckDialog::CreateInstance ();
	GHCheckDialog::GetInstance ().AdoptChecklist (path, true);
}

void GHCreateDialog::PopUpChanged (const DG::PopUpChangeEvent&)
{
	if (applying_)
		return;
	ApplyNameFromTemplate ();
}

void GHCreateDialog::TextEditChanged (const DG::TextEditChangeEvent& ev)
{
	if (applying_ || ev.GetSource () != &nameEdit)
		return;
	nameEdited_ = true;
}

void GHCreateDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHCreateDialog::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	Reload ();
}

const GS::Guid& GHOverwriteDialog::PaletteGuid () { return gOverwriteGuid; }
Int32 GHOverwriteDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHOverwriteDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
	return PaletteMessage (referenceID, PaletteRefId (), messageID, param,
		[] { return HasInstance () && GetInstance ().IsVisible (); },
		[] { if (!HasInstance ()) CreateInstance (); GetInstance ().ShowPalette (); },
		[] { if (HasInstance ()) GetInstance ().HidePalette (); },
		[] { if (HasInstance ()) GetInstance ().DisableItems (); },
		[] { if (HasInstance ()) GetInstance ().EnableItems (); });
}

GHOverwriteDialog::GHOverwriteDialog () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_OVERWRITE_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	statusText (GetReference (), StatusId),
	templateLabel (GetReference (), TemplateLabelId),
	templatePopup (GetReference (), TemplatePopupId),
	overwriteButton (GetReference (), OverwriteId)
{
	Attach (*this);
	AttachToAllItems (*this);
	templatePopup.Attach (*this);
	BeginEventProcessing ();
	Reload ();
}

GHOverwriteDialog::~GHOverwriteDialog () { EndEventProcessing (); }
void GHOverwriteDialog::ShowPalette () { Show (); Reload (); }
void GHOverwriteDialog::HidePalette () { Hide (); }
bool GHOverwriteDialog::HasInstance () { return instance != nullptr; }
void GHOverwriteDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHOverwriteDialog ();
		ACAPI_KeepInMemory (true);
	}
}
GHOverwriteDialog& GHOverwriteDialog::GetInstance () { return *instance; }
void GHOverwriteDialog::DestroyInstance () { instance = nullptr; }

void GHOverwriteDialog::SetStatus (const std::wstring& text, bool problem)
{
	statusText.SetText (ToUni (text));
	statusText.SetTextColor (problem
		? Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20))
		: Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
}

void GHOverwriteDialog::Reload ()
{
	applying_ = true;
	FillTemplates (templatePopup, templateFiles_);
	applying_ = false;
	if (templateFiles_.empty ())
		SetStatus (L"Set Template Folder chooses where the templates are kept.", true);
	else
		SetStatus (L"Overwrite replaces the open checklist. The template file stays unchanged.", false);
}

void GHOverwriteDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () != &overwriteButton)
		return;
	std::wstring target;
	if (GHCheckDialog::HasInstance ())
		target = GHCheckDialog::GetInstance ().CurrentChecklistPath ();
	if (target.empty ()) {
		const std::wstring plan = GhChecklistPlanFolder ();
		const std::vector<std::wstring> files = GhFolderExists (plan) ? GhListJson (plan) : std::vector<std::wstring> ();
		for (const std::wstring& file : files) {
			if (_wcsicmp (FileStem (file).c_str (), L"GH Checklist") == 0)
				target = file;
		}
		if (target.empty () && files.size () == 1)
			target = files[0];
	}
	if (target.empty ()) {
		SetStatus (L"Open the checklist you want to replace, then come back to Overwrite.", true);
		return;
	}
	const std::wstring templates = GhResolveFolder (L"GH Checklist", L"");
	if (SameFolder (ParentFolder (target), templates)) {
		SetStatus (L"That file is in the template folder. Open a checklist beside the plan.", true);
		return;
	}
	const std::wstring source = SelectedTemplate (templatePopup, templateFiles_);
	if (source.empty ()) {
		SetStatus (L"Choose a template first.", true);
		return;
	}
	if (_wcsicmp (source.c_str (), target.c_str ()) == 0) {
		SetStatus (L"Choose a template. The checklist beside the plan is the job copy.", true);
		return;
	}
	std::string error;
	Checklist parsed;
	if (!LoadChecklist (GhReadUtf8 (source), parsed, error)) {
		SetStatus (GhUtf8ToWide (error), true);
		return;
	}
	if (!GhWriteUtf8 (target, SaveChecklist (parsed))) {
		SetStatus (L"Could not replace the checklist beside the plan.", true);
		return;
	}
	if (GHCheckDialog::HasInstance ())
		GHCheckDialog::GetInstance ().AdoptChecklist (target, false);
	Hide ();
}

void GHOverwriteDialog::PopUpChanged (const DG::PopUpChangeEvent&) {}

void GHOverwriteDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHOverwriteDialog::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	Reload ();
}
