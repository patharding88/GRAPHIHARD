#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

#include "GHLinks.hpp"

#include <memory>
#include <vector>

class GHLinkDialog final : public DG::Palette,
                           public DG::PanelObserver,
                           public DG::CompoundItemObserver,
                           public DG::ButtonItemObserver
{
	enum ItemIds { FileId = 1, StatusId = 2, FirstLinkId = 3, LinkCount = 50 };

	DG::Button fileButton;
	DG::LeftText statusText;
	std::vector<QuickButton> links_;
	std::vector<std::unique_ptr<DG::Button>> buttons_;

	static GS::Ref<GHLinkDialog> instance;
	GHLinkDialog ();

	void LoadFromDisk ();
	void RebuildButtons ();
	void OpenUrl (const std::string& url);

public:
	~GHLinkDialog () override;

	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

	static bool HasInstance ();
	static void CreateInstance ();
	static GHLinkDialog& GetInstance ();
	static void DestroyInstance ();

	void ShowPalette ();
	void HidePalette ();

	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void ItemToolTipRequested (const DG::ItemHelpEvent& ev, GS::UniString* toolTipText) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
};
