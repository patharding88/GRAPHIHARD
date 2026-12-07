#include "GHBenchDialog.hpp"

#include "ResourceIds.hpp"

#include <windows.h>
#include <string>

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
	siteLengthEdit (GetReference (), SiteLengthEditId),
	siteWidthEdit (GetReference (), SiteWidthEditId),
	houseLengthEdit (GetReference (), HouseLengthEditId),
	houseWidthEdit (GetReference (), HouseWidthEditId),
	offsetEdit (GetReference (), OffsetEditId),
	frontCheck (GetReference (), FrontCheckId),
	backCheck (GetReference (), BackCheckId),
	leftCheck (GetReference (), LeftCheckId),
	rightCheck (GetReference (), RightCheckId),
	padFrontEdit (GetReference (), PadFrontEditId),
	padLeftEdit (GetReference (), PadLeftEditId),
	padRightEdit (GetReference (), PadRightEditId),
	frontLeftEdit (GetReference (), FrontLeftEditId),
	frontRightEdit (GetReference (), FrontRightEditId),
	rearLeftEdit (GetReference (), RearLeftEditId),
	rearRightEdit (GetReference (), RearRightEditId),
	centreEdit (GetReference (), CentreEditId),
	statusText (GetReference (), StatusId),
	padText (GetReference (), PadResultId),
	benchText (GetReference (), BenchResultId),
	diffText (GetReference (), DiffResultId),
	volumeText (GetReference (), VolumeResultId),
	sectionXText (GetReference (), SectionXId),
	sectionYText (GetReference (), SectionYId),
	btnCopy (GetReference (), CopyId),
	model (),
	applying (true)
{
	Attach (*this);
	AttachToAllItems (*this);
	BeginEventProcessing ();
	Recalculate ();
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

void GHBenchDialog::SetLine (DG::LeftText& item, const std::string& text)
{
	item.SetText (GS::UniString (text.c_str ()));
	item.Invalidate ();
}

void GHBenchDialog::Recalculate ()
{
	const GHBenchResult result = model.Edit (
		UniToAscii (siteLengthEdit.GetText ()),
		UniToAscii (siteWidthEdit.GetText ()),
		UniToAscii (houseLengthEdit.GetText ()),
		UniToAscii (houseWidthEdit.GetText ()),
		UniToAscii (offsetEdit.GetText ()),
		frontCheck.IsChecked (),
		backCheck.IsChecked (),
		leftCheck.IsChecked (),
		rightCheck.IsChecked (),
		UniToAscii (padFrontEdit.GetText ()),
		UniToAscii (padLeftEdit.GetText ()),
		UniToAscii (padRightEdit.GetText ()),
		UniToAscii (frontLeftEdit.GetText ()),
		UniToAscii (frontRightEdit.GetText ()),
		UniToAscii (rearLeftEdit.GetText ()),
		UniToAscii (rearRightEdit.GetText ()),
		UniToAscii (centreEdit.GetText ()));

	const GHBenchView& view = model.View ();
	SetLine (statusText, view.status);
	if (result == GHBenchResult::Ok) {
		SetLine (padText, view.pad);
		SetLine (benchText, view.bench);
		SetLine (diffText, view.differences);
		SetLine (volumeText, view.volumes);
		SetLine (sectionXText, view.sectionX);
		SetLine (sectionYText, view.sectionY);
	}
}

void GHBenchDialog::ApplyCopy ()
{
	if (model.View ().copyText.empty ())
		return;
	CopyToClipboard (GS::UniString (model.View ().copyText.c_str ()));
}

void GHBenchDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	if (ev.GetSource () == &btnCopy)
		ApplyCopy ();
}

void GHBenchDialog::TextEditChanged (const DG::TextEditChangeEvent& ev)
{
	if (applying || ev.GetSource () == nullptr)
		return;
	Recalculate ();
}

void GHBenchDialog::CheckItemChanged (const DG::CheckItemChangeEvent& ev)
{
	if (applying || ev.GetSource () == nullptr)
		return;
	Recalculate ();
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
	siteLengthEdit.SetFocus ();
}
