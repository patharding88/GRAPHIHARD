#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGCheckItem.hpp"
#include "DGStaticItem.hpp"
#include "DGEditControl.hpp"
#include "DGPopUp.hpp"
#include "DGUtility.hpp"

#include <string>
#include <vector>

#include "GHBench.hpp"

class GHBenchDialog final : public DG::Palette,
                            public DG::PanelObserver,
                            public DG::ButtonItemObserver,
                            public DG::CheckItemObserver,
                            public DG::CompoundItemObserver,
                            public DG::PopUpObserver,
                            public DG::TextEditBaseObserver
{
	enum ItemIds
	{
		SiteLengthLabelId = 1,
		SiteWidthLabelId = 2,
		SiteLengthEditId = 3,
		SiteWidthEditId = 4,
		HouseLengthLabelId = 5,
		HouseWidthLabelId = 6,
		HouseLengthEditId = 7,
		HouseWidthEditId = 8,
		OffsetLabelId = 9,
		OffsetEditId = 10,
		OffsetHintId = 11,
		FrontCheckId = 12,
		BackCheckId = 13,
		LeftCheckId = 14,
		RightCheckId = 15,
		PadLabelId = 16,
		PadFrontLabelId = 17,
		PadFrontEditId = 18,
		PadLeftLabelId = 19,
		PadRightLabelId = 20,
		PadLeftEditId = 21,
		PadRightEditId = 22,
		LevelsLabelId = 23,
		FrontLeftLabelId = 24,
		FrontRightLabelId = 25,
		FrontLeftEditId = 26,
		FrontRightEditId = 27,
		RearLeftLabelId = 28,
		RearRightLabelId = 29,
		RearLeftEditId = 30,
		RearRightEditId = 31,
		CentreLabelId = 32,
		CentreEditId = 33,
		StatusId = 34,
		PadResultId = 35,
		BenchResultId = 36,
		DiffResultId = 37,
		VolumeResultId = 38,
		SectionXId = 39,
		SectionYId = 40,
		CopyId = 41,
		SlabLabelId = 42,
		SlabsButtonId = 43,
		BenchRlLabelId = 44,
		BenchRlEditId = 45,
		AlfrescoLabelId = 46,
		AlfrescoEditId = 47,
		FinishedId = 48,
		AlfrescoRlId = 49,
		BackbladeId = 50,
		PoolId = 51
	};

	DG::TextEdit siteLengthEdit;
	DG::TextEdit siteWidthEdit;
	DG::TextEdit houseLengthEdit;
	DG::TextEdit houseWidthEdit;
	DG::TextEdit offsetEdit;
	DG::CheckBox frontCheck;
	DG::CheckBox backCheck;
	DG::CheckBox leftCheck;
	DG::CheckBox rightCheck;
	DG::TextEdit padFrontEdit;
	DG::TextEdit padLeftEdit;
	DG::TextEdit padRightEdit;
	DG::TextEdit frontLeftEdit;
	DG::TextEdit frontRightEdit;
	DG::TextEdit rearLeftEdit;
	DG::TextEdit rearRightEdit;
	DG::TextEdit centreEdit;
	DG::LeftText statusText;
	DG::LeftText padText;
	DG::LeftText benchText;
	DG::LeftText diffText;
	DG::LeftText volumeText;
	DG::LeftText sectionXText;
	DG::LeftText sectionYText;
	DG::Button btnCopy;
	DG::Button slabsButton;
	DG::TextEdit benchRlEdit;
	DG::TextEdit alfrescoEdit;
	DG::LeftText finishedText;
	DG::LeftText alfrescoRlText;
	DG::LeftText backbladeText;
	DG::LeftText poolText;
	DG::PopUp slabPopup;

	GHBenchModel model;
	std::vector<SlabType> slabs;
	std::string slabCopy;
	bool applying;

	void SetLine (DG::LeftText& item, const std::string& text);
	void Recalculate ();
	void UpdateSlab ();
	void LoadSlabFile (const std::wstring& path);
	void ApplyCopy ();

	static GS::Ref<GHBenchDialog> instance;
	GHBenchDialog ();

public:
	~GHBenchDialog () override;

	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

	static bool HasInstance ();
	static void CreateInstance ();
	static GHBenchDialog& GetInstance ();
	static void DestroyInstance ();

	void ShowPalette ();
	void HidePalette ();

	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void TextEditChanged (const DG::TextEditChangeEvent& ev) override;
	virtual void CheckItemChanged (const DG::CheckItemChangeEvent& ev) override;
	virtual void PopUpChanged (const DG::PopUpChangeEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
};
