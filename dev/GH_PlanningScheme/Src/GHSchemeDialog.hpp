#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGListBox.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

#include "GHScheme.hpp"

#include <string>
#include <vector>

class GHSchemeDialog final : public DG::Palette,
                             public DG::PanelObserver,
                             public DG::CompoundItemObserver,
                             public DG::ButtonItemObserver,
                             public DG::ListBoxObserver
{
	enum ItemIds { StatusId = 1, LocationId = 2, ListId = 3 };

	struct Row
	{
		bool header = false;
		int cat = -1;
		int group = -1;
		std::string url;
		GS::UniString text;
	};

	DG::LeftText statusText;
	DG::Button locationButton;
	DG::SingleSelListBox linkList;

	std::vector<SchemeCategory> categories_;
	std::vector<Row> rows_;
	std::vector<bool> categoryOpen_;
	std::vector<std::vector<bool>> groupOpen_;

	static GS::Ref<GHSchemeDialog> instance;
	GHSchemeDialog ();

	void LoadFromDisk ();
	void RebuildRows ();
	void RefreshList ();
	void SetupTabs ();
	void OpenUrl (const std::string& url);
	void SetStatus (const std::wstring& text, bool problem);

public:
	~GHSchemeDialog () override;

	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

	static bool HasInstance ();
	static void CreateInstance ();
	static GHSchemeDialog& GetInstance ();
	static void DestroyInstance ();

	void ShowPalette ();
	void HidePalette ();

	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void ListBoxClicked (const DG::ListBoxClickEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
	virtual void PanelResized (const DG::PanelResizeEvent& ev) override;
};
