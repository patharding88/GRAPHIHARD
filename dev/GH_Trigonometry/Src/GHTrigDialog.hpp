#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGStaticItem.hpp"
#include "DGEditControl.hpp"
#include "DGUtility.hpp"

#include "GHTrig.hpp"

// --- Class declaration: GHTrigDialog -------------------------------------------

class GHTrigDialog final : public DG::Palette,
                           public DG::PanelObserver,
                           public DG::ButtonItemObserver,
                           public DG::CompoundItemObserver,
                           public DG::TextEditBaseObserver
{
	enum ItemIds
	{
		DegreesLabelId = 1,
		MinutesLabelId = 2,
		SecondsLabelId = 3,
		DegreesEditId = 4,
		MinutesEditId = 5,
		SecondsEditId = 6,
		DecimalLabelId = 7,
		DecimalEditId = 8,
		AngleLabelId = 9,
		AngleEditId = 10,
		SameMeasureId = 11,
		PercentageLabelId = 12,
		PercentageEditId = 13,
		RatioLabelId = 14,
		RiseEditId = 15,
		ColonId = 16,
		RunEditId = 17,
		CalculatorLabelId = 18,
		CalculatorHintId = 19,
		HeightLabelId = 20,
		HeightEditId = 21,
		LengthLabelId = 22,
		LengthEditId = 23,
		SlopeLabelId = 24,
		SlopeEditId = 25,
		StatusId = 26,
		CopyId = 27
	};

	enum class Skip
	{
		None,
		Dms,
		Decimal,
		Angle,
		Percentage,
		Ratio,
		Height,
		Length,
		Slope
	};

	DG::TextEdit degreesEdit;
	DG::TextEdit minutesEdit;
	DG::TextEdit secondsEdit;
	DG::TextEdit decimalEdit;
	DG::TextEdit angleEdit;
	DG::TextEdit percentageEdit;
	DG::TextEdit riseEdit;
	DG::TextEdit runEdit;
	DG::TextEdit heightEdit;
	DG::TextEdit lengthEdit;
	DG::TextEdit slopeEdit;
	DG::LeftText statusText;
	DG::Button btnCopy;

	GHTrigModel model;
	bool applying;

	void SetField (DG::TextEdit& item, const std::string& text);
	void SetStatus (const std::string& text);
	void Apply (GHTrigResult result, Skip skip);
	void PushAll ();
	void ApplyCopy ();

	static GS::Ref<GHTrigDialog> instance;
	GHTrigDialog ();

public:
	~GHTrigDialog () override;

	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

	static bool HasInstance ();
	static void CreateInstance ();
	static GHTrigDialog& GetInstance ();
	static void DestroyInstance ();

	void ShowPalette ();
	void HidePalette ();

	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void TextEditChanged (const DG::TextEditChangeEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
};
