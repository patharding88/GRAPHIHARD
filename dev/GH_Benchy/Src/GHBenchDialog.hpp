#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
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
                            public DG::CompoundItemObserver,
                            public DG::PopUpObserver,
                            public DG::TextEditBaseObserver
{
	enum ItemIds
	{
		SlabLabelId = 1,
		SlabPopupId = 2,
		SlabsButtonId = 3,
		BenchRlLabelId = 4,
		BenchRlEditId = 5,
		AlfrescoLabelId = 6,
		AlfrescoEditId = 7,
		FinishedId = 8,
		AlfrescoRlId = 9,
		BackbladeId = 10,
		PoolId = 11,
		CopyId = 12
	};

	DG::LeftText slabLabel;
	DG::PopUp slabPopup;
	DG::Button slabsButton;
	DG::TextEdit benchRlEdit;
	DG::TextEdit alfrescoEdit;
	DG::LeftText finishedText;
	DG::LeftText alfrescoRlText;
	DG::LeftText backbladeText;
	DG::LeftText poolText;
	DG::Button btnCopy;

	std::vector<SlabType> slabs;
	std::string slabCopy;
	bool applying;

	void SetLine (DG::LeftText& item, const std::string& text);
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
	virtual void PopUpChanged (const DG::PopUpChangeEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
};
