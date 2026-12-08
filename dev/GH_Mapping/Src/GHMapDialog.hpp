#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGBrowser.hpp"
#include "DGEditControl.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

class GHMapDialog final : public DG::Palette,
                          public DG::PanelObserver,
                          public DG::CompoundItemObserver,
                          public DG::ButtonItemObserver,
                          public DG::TextEditBaseObserver
{
	enum ItemIds
	{
		StatusId = 1,
		SearchId = 2,
		SearchButtonId = 3,
		GoogleLabelId = 4,
		NearmapLabelId = 5,
		QldLabelId = 6,
		GoogleId = 7,
		NearmapId = 8,
		QldId = 9
	};

	DG::LeftText statusText;
	DG::TextEdit searchEdit;
	DG::Button searchButton;
	DG::LeftText googleLabel;
	DG::LeftText nearmapLabel;
	DG::LeftText qldLabel;
	DG::Browser google;
	DG::Browser nearmap;
	DG::Browser qld;

	static GS::Ref<GHMapDialog> instance;
	GHMapDialog ();

	void RunSearch ();

public:
	~GHMapDialog () override;

	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

	static bool HasInstance ();
	static void CreateInstance ();
	static GHMapDialog& GetInstance ();
	static void DestroyInstance ();

	void ShowPalette ();
	void HidePalette ();

	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
	virtual void PanelResized (const DG::PanelResizeEvent& ev) override;
};
