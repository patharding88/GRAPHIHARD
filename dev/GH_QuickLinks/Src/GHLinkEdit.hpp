#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGEditControl.hpp"
#include "DGListBox.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

#include "GHLinks.hpp"

#include <string>
#include <vector>

class GHLinkEdit final : public DG::Palette,
                         public DG::PanelObserver,
                         public DG::CompoundItemObserver,
                         public DG::ButtonItemObserver
{
	enum ItemIds
	{
		PathId = 1,
		NewId = 2,
		OpenId = 3,
		SaveId = 4,
		ListId = 5,
		Label1Id = 6,
		Edit1Id = 7,
		Label2Id = 8,
		Edit2Id = 9,
		Label3Id = 10,
		Edit3Id = 11,
		AddId = 12,
		UnderId = 13,
		DeleteId = 14,
		StatusId = 15
	};

	DG::LeftText pathText;
	DG::LeftText label1;
	DG::LeftText label2;
	DG::LeftText label3;
	DG::LeftText statusText;
	DG::TextEdit edit1;
	DG::TextEdit edit2;
	DG::TextEdit edit3;
	DG::Button newButton;
	DG::Button openButton;
	DG::Button saveButton;
	DG::Button addButton;
	DG::Button underButton;
	DG::Button deleteButton;
	DG::SingleSelListBox rows;

	std::wstring path_;
	std::vector<QuickButton> buttons_;
	short selected_ = 0;
	bool filling_ = false;

	static GS::Ref<GHLinkEdit> instance;
	GHLinkEdit ();

	void SetStatus (const std::wstring& text, bool problem);
	void SetupTabs ();
	void LoadPath (const std::wstring& path, bool remember);
	void LoadFromDisk ();
	void Rebuild ();
	void ShowFields (short index);
	void Commit (short index);
	void SelectRow (short index);
	void OnSelect ();
	bool ReadyToSave (std::wstring& problem) const;
	void SaveFile ();
	void NewFile ();
	void OpenFile ();

public:
	~GHLinkEdit () override;

	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

	static bool HasInstance ();
	static void CreateInstance ();
	static GHLinkEdit& GetInstance ();
	static void DestroyInstance ();

	void ShowPalette ();
	void HidePalette ();

	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
	virtual void PanelResized (const DG::PanelResizeEvent& ev) override;
};
