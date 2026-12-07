#include "GHTrigDialog.hpp"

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

GS::Ref<GHTrigDialog> GHTrigDialog::instance;

const GS::Guid& GHTrigDialog::PaletteGuid ()
{
	static GS::Guid guid ("F1A6C3D8-5E24-4B7A-9D30-8C6E2B4F71A5");
	return guid;
}

Int32 GHTrigDialog::PaletteRefId ()
{
	static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
	return refId;
}

GSErrCode GHTrigDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

GHTrigDialog::GHTrigDialog () :
	DG::Palette (ACAPI_GetOwnResModule (), ID_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
	degreesEdit (GetReference (), DegreesEditId),
	minutesEdit (GetReference (), MinutesEditId),
	secondsEdit (GetReference (), SecondsEditId),
	decimalEdit (GetReference (), DecimalEditId),
	angleEdit (GetReference (), AngleEditId),
	percentageEdit (GetReference (), PercentageEditId),
	riseEdit (GetReference (), RiseEditId),
	runEdit (GetReference (), RunEditId),
	heightEdit (GetReference (), HeightEditId),
	lengthEdit (GetReference (), LengthEditId),
	slopeEdit (GetReference (), SlopeEditId),
	statusText (GetReference (), StatusId),
	btnCopy (GetReference (), CopyId),
	model (),
	applying (true)
{
	Attach (*this);
	AttachToAllItems (*this);
	BeginEventProcessing ();
	PushAll ();
	applying = false;
}

GHTrigDialog::~GHTrigDialog ()
{
	EndEventProcessing ();
}

void GHTrigDialog::ShowPalette ()
{
	Show ();
}

void GHTrigDialog::HidePalette ()
{
	Hide ();
}

bool GHTrigDialog::HasInstance ()
{
	return instance != nullptr;
}

void GHTrigDialog::CreateInstance ()
{
	if (!HasInstance ()) {
		instance = new GHTrigDialog ();
		ACAPI_KeepInMemory (true);
	}
}

GHTrigDialog& GHTrigDialog::GetInstance ()
{
	DBASSERT (HasInstance ());
	return *instance;
}

void GHTrigDialog::DestroyInstance ()
{
	instance = nullptr;
}

void GHTrigDialog::SetField (DG::TextEdit& item, const std::string& text)
{
	item.SetText (GS::UniString (text.c_str ()));
}

void GHTrigDialog::SetStatus (const std::string& text)
{
	statusText.SetText (GS::UniString (text.c_str ()));
	statusText.Invalidate ();
}

void GHTrigDialog::PushAll ()
{
	Apply (GHTrigResult::Ok, Skip::None);
}

void GHTrigDialog::Apply (GHTrigResult result, Skip skip)
{
	const GHTrigView& view = model.View ();
	if (result == GHTrigResult::Incomplete) {
		SetStatus ("");
		return;
	}
	if (result == GHTrigResult::Invalid) {
		SetStatus (view.status);
		return;
	}

	const bool wasApplying = applying;
	applying = true;
	if (skip != Skip::Dms) {
		SetField (degreesEdit, view.degrees);
		SetField (minutesEdit, view.minutes);
		SetField (secondsEdit, view.seconds);
	}
	if (skip != Skip::Decimal)
		SetField (decimalEdit, view.decimal);
	if (skip != Skip::Angle)
		SetField (angleEdit, view.angle);
	if (skip != Skip::Percentage)
		SetField (percentageEdit, view.percentage);
	if (skip != Skip::Ratio) {
		SetField (riseEdit, view.rise);
		SetField (runEdit, view.run);
	}
	if (skip != Skip::Height)
		SetField (heightEdit, view.height);
	if (skip != Skip::Length)
		SetField (lengthEdit, view.length);
	if (skip != Skip::Slope)
		SetField (slopeEdit, view.slope);
	SetStatus (view.status);
	applying = wasApplying;
}

void GHTrigDialog::ApplyCopy ()
{
	const std::string text = model.View ().copyText;
	if (text.empty ())
		return;
	CopyToClipboard (GS::UniString (text.c_str ()));
}

void GHTrigDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
	const DG::ButtonItem* src = ev.GetSource ();
	if (src == &btnCopy)
		ApplyCopy ();
}

void GHTrigDialog::TextEditChanged (const DG::TextEditChangeEvent& ev)
{
	if (applying)
		return;

	const auto* src = ev.GetSource ();
	if (src == &degreesEdit || src == &minutesEdit || src == &secondsEdit) {
		Apply (model.EditDms (UniToAscii (degreesEdit.GetText ()),
		                      UniToAscii (minutesEdit.GetText ()),
		                      UniToAscii (secondsEdit.GetText ())),
		       Skip::Dms);
	} else if (src == &decimalEdit) {
		Apply (model.EditDecimal (UniToAscii (decimalEdit.GetText ())), Skip::Decimal);
	} else if (src == &angleEdit) {
		Apply (model.EditAngle (UniToAscii (angleEdit.GetText ())), Skip::Angle);
	} else if (src == &percentageEdit) {
		Apply (model.EditPercentage (UniToAscii (percentageEdit.GetText ())), Skip::Percentage);
	} else if (src == &riseEdit || src == &runEdit) {
		Apply (model.EditRatio (UniToAscii (riseEdit.GetText ()), UniToAscii (runEdit.GetText ())), Skip::Ratio);
	} else if (src == &heightEdit) {
		Apply (model.EditHeight (UniToAscii (heightEdit.GetText ())), Skip::Height);
	} else if (src == &lengthEdit) {
		Apply (model.EditLength (UniToAscii (lengthEdit.GetText ())), Skip::Length);
	} else if (src == &slopeEdit) {
		Apply (model.EditSlope (UniToAscii (slopeEdit.GetText ())), Skip::Slope);
	}
}

void GHTrigDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
	Hide ();
	*accepted = true;
}

void GHTrigDialog::PanelOpened (const DG::PanelOpenEvent&)
{
	SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
	degreesEdit.SetFocus ();
}
