#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGBrowser.hpp"
#include "DGButton.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

class GHMapDialog final : public DG::Palette,
                          public DG::PanelObserver,
                          public DG::CompoundItemObserver,
                          public DG::ButtonItemObserver
{
	enum ItemIds
	{
		StatusId = 1,
		GoogleId = 2,
		NearmapId = 3,
		QldId = 4,
		BrowserId = 5
	};

	DG::LeftText statusText;
	DG::Button googleButton;
	DG::Button nearmapButton;
	DG::Button qldButton;
	DG::Browser browser;
	short selectedMap_;

	static GS::Ref<GHMapDialog> instance;
	GHMapDialog ();

	void ShowMap ();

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
