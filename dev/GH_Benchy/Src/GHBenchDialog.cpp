#include "GHBenchDialog.hpp"

#include "ResourceIds.hpp"
#include "GhFiles.hpp"

#include <windows.h>
#include <string>
#include <sstream>
#include <locale>
#include <cstdio>

namespace
{

std::string UniToAscii (const GS::UniString& s)
{
	std::string out;
	const GS::USize len = s.GetLength ();
	GS::UniChar::Layout* buf = s.CopyUStr ();
	if (buf != nullptr) {
		for (GS::USize i = 0; i < len; i++)
			out += (buf[i] < 128) ? static_cast<char> (buf[i]) : '?';
		delete[] buf;
	}
	return out;
}

void CopyToClipboard (const GS::UniString& text)
{
	const GS::USize len = text.GetLength ();
	GS::UniChar::Layout* src = text.CopyUStr ();
	if (src == nullptr)
		return;
	HGLOBAL hMem = GlobalAlloc (GMEM_MOVEABLE, (static_cast<DWORD> (len) + 1) * sizeof (wchar_t));
	if (hMem == nullptr) {
		delete[] src;
		return;
	}
	wchar_t* pMem = static_cast<wchar_t*> (GlobalLock (hMem));
	if (pMem == nullptr) {
		delete[] src;
		GlobalFree (hMem);
		return;
	}
	for (GS::USize i = 0; i < len; i++)
		pMem[i] = static_cast<wchar_t> (src[i]);
	pMem[len] = L'\0';
	delete[] src;
	GlobalUnlock (hMem);
	if (!OpenClipboard (nullptr)) {
		GlobalFree (hMem);
		return;
	}
	EmptyClipboard ();
	if (!SetClipboardData (CF_UNICODETEXT, hMem))
		GlobalFree (hMem);
	CloseClipboard ();
}

} // namespace

GS::Ref<GHBenchDialog> GHBenchDialog::instance;

const GS::Guid& GHBenchDialog::PaletteGuid ()
{
	static GS::Guid guid ("8E4B1F6A-2C9D-4A73-91E5-7B0D3C6A4F18");
	return guid;
}

Int32 GHBenchDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHBenchDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHBenchDialog::GHBenchDialog () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	slabLabel (GetReference (), SlabLabelId),
	slabPopup (GetReference (), SlabPopupId),
	slabsButton (GetReference (), SlabsButtonId),
	benchRlEdit (GetReference (), BenchRlEditId),
	alfrescoEdit (GetReference (), AlfrescoEditId),
	finishedText (GetReference (), FinishedId),
	alfrescoRlText (GetReference (), AlfrescoRlId),
	backbladeText (GetReference (), BackbladeId),
	poolText (GetReference (), PoolId),
	btnCopy (GetReference (), CopyId),
	applying (true)
{
	Attach (*this);
	AttachToAllItems (*this);
	slabPopup.Attach (*this);
	BeginEventProcessing ();
	std::wstring note;
	const std::wstring path = GhResolveFile (L"GH Benchy", L"slab-types.json", DefaultSlabJson (), note);
	LoadSlabFile (path);
	applying = false;
}

GHBenchDialog::~GHBenchDialog ()
{
	EndEventProcessing ();
}

void GHBenchDialog::ShowPalette ()
{
	Show ();
}

void GHBenchDialog::HidePalette ()
{
	Hide ();
}

bool GHBenchDialog::HasInstance ()
{
	return instance != nullptr;
}

void GHBenchDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHBenchDialog ();
		ACAPI_KeepInMemory (true);
	}
}

GHBenchDialog& GHBenchDialog::GetInstance ()
{
	DBASSERT (HasInstance ());
	return *instance;
}

void GHBenchDialog::DestroyInstance ()
{
	instance = nullptr;
}

void GHBenchDialog::LoadSlabFile (const std::wstring& path)
{
	slabs.clear ();
	while (slabPopup.GetItemCount () > 0)
		slabPopup.DeleteItem (1);
	std::string error;
	const std::string json = path.empty () ? std::string () : GhReadUtf8 (path);
	if (json.empty () || !LoadSlabs (json, slabs, error)) {
		SetLine (finishedText, error.empty () ? "Open the slab example with Slabs." : error);
		SetLine (alfrescoRlText, "");
		SetLine (backbladeText, "");
		SetLine (poolText, "");
		slabCopy.clear ();
		return;
	}
	for (const SlabType& slab : slabs) {
		slabPopup.AppendItem ();
		slabPopup.SetItemText (slabPopup.GetItemCount (), GS::UniString (slab.name.c_str ()));
	}
	slabPopup.SelectItem (1);
	slabPopup.Show ();
	UpdateSlab ();
}

void GHBenchDialog::UpdateSlab ()
{
	if (slabs.empty ())
		return;
	const short selected = slabPopup.GetSelectedItem ();
	if (selected < 1 || static_cast<size_t> (selected) > slabs.size ())
		return;
	double benchRl = 0.0;
	double length = 0.0;
	std::string benchText = UniToAscii (benchRlEdit.GetText ());
	std::string lengthText = UniToAscii (alfrescoEdit.GetText ());
	for (char& c : benchText)
		if (c == ',') c = '.';
	for (char& c : lengthText)
		if (c == ',') c = '.';
	auto blank = [&] (const char* message) {
		SetLine (finishedText, message);
		SetLine (alfrescoRlText, "");
		SetLine (backbladeText, "");
		SetLine (poolText, "");
		slabCopy.clear ();
	};
	if (benchText.empty () || lengthText.empty ()) {
		blank ("Enter the bench RL and the alfresco length. The slab height comes from the type you pick.");
		return;
	}
	std::istringstream benchIn (benchText);
	std::istringstream lengthIn (lengthText);
	benchIn.imbue (std::locale::classic ());
	lengthIn.imbue (std::locale::classic ());
	benchIn >> benchRl;
	lengthIn >> length;
	if (!benchIn || benchIn.peek () != EOF || !lengthIn || lengthIn.peek () != EOF) {
		blank ("Enter a number for the bench RL and the alfresco length.");
		return;
	}
	FloorLevels levels;
	const SlabType& slab = slabs[static_cast<size_t> (selected - 1)];
	if (!CalculateFloorLevels (benchRl, slab.heightMm, length, levels)) {
		blank ("Enter a number for the bench RL and the alfresco length.");
		return;
	}
	auto line = [] (const char* label, double value) {
		char buf[96];
		std::snprintf (buf, sizeof (buf), "%s %.3f", label, value);
		return std::string (buf);
	};
	const std::string finished = line ("Finished RL", levels.finishedRl);
	const std::string alfresco = line ("Alfresco RL", levels.alfrescoRl);
	const std::string backblade = line ("Approx. finished surface after backblade", levels.backbladeRl);
	const std::string pool = line ("Expected approx. pool finished RL", levels.poolRl);
	SetLine (finishedText, finished);
	SetLine (alfrescoRlText, alfresco);
	SetLine (backbladeText, backblade);
	SetLine (poolText, pool);
	slabCopy = std::string (slab.name) + "\n" + finished + "\n" + alfresco + "\n" + backblade + "\n" + pool;
}

void GHBenchDialog::SetLine (DG::LeftText& item, const std::string& text)
{
	item.SetText (GS::UniString (text.c_str ()));
	item.Invalidate ();
}

void GHBenchDialog::ApplyCopy ()
{
	if (slabCopy.empty ())
		return;
	CopyToClipboard (GS::UniString (slabCopy.c_str ()));
}

void GHBenchDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () == &btnCopy)
		ApplyCopy ();
	if (ev.GetSource () != &slabsButton)
		return;
	const std::wstring picked = GhPickJsonFile (L"Open the slab example");
	if (picked.empty ())
		return;
	GhRememberPath (L"GH Benchy", picked);
	LoadSlabFile (picked);
	UpdateSlab ();
}

void GHBenchDialog::PopUpChanged (const DG::PopUpChangeEvent&)
{
	if (!applying)
		UpdateSlab ();
}

void GHBenchDialog::TextEditChanged (const DG::TextEditChangeEvent& ev)
{
	if (applying || ev.GetSource () == nullptr)
		return;
	UpdateSlab ();
}

void GHBenchDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent& /*ev*/, bool* accepted)
{
	Hide ();
	if (accepted != nullptr)
		*accepted = true;
}

void GHBenchDialog::PanelOpened (const DG::PanelOpenEvent& /*ev*/)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	benchRlEdit.SetFocus ();
}
