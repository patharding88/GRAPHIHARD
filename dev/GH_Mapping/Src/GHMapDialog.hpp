#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGBrowser.hpp"
#include "DGStaticItem.hpp"
#include "DGTabControl.hpp"
#include "DGUtility.hpp"

class GHMapDialog final : public DG::Palette,
                          public DG::PanelObserver,
                          public DG::CompoundItemObserver,
                          public DG::NormalTabObserver
{
	enum ItemIds
	{
		StatusId = 1,
		TabId = 2,
		BrowserId = 3
	};

	DG::LeftText statusText;
	DG::NormalTab mapTabs;
	DG::Browser browser;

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

	virtual void NormalTabChanged (const DG::NormalTabChangeEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
	virtual void PanelResized (const DG::PanelResizeEvent& ev) override;
};
