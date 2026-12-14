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

#include "GHScheme.hpp"

#include <string>
#include <vector>

class GHSchemeEdit final : public DG::Palette,
                          public DG::PanelObserver,
                          public DG::CompoundItemObserver,
                          public DG::ButtonItemObserver
{
	enum ItemIds
	{
		PathId = 1, NewId = 2, OpenId = 3, SaveId = 4, ListId = 5,
		Label1Id = 6, Edit1Id = 7, Label2Id = 8, Edit2Id = 9, Label3Id = 10, Edit3Id = 11,
		AddId = 12, UnderId = 13, DeleteId = 14, StatusId = 15
	};

	struct Row { int cat = -1; int group = -1; int item = -1; };

	DG::LeftText pathText, label1, label2, label3, statusText;
	DG::TextEdit edit1, edit2, edit3;
	DG::Button newButton, openButton, saveButton, addButton, underButton, deleteButton;
	DG::SingleSelListBox rows;

	std::wstring path_;
	std::vector<SchemeCategory> categories_;
	std::vector<Row> flat_;
	short selected_ = 0;
	bool filling_ = false;

	static GS::Ref<GHSchemeEdit> instance;
	GHSchemeEdit ();

	void SetStatus (const std::wstring& text, bool problem);
	void SetupTabs ();
	void LoadPath (const std::wstring& path, bool remember);
	void LoadFromDisk ();
	void Rebuild ();
	void ShowFields (short index);
	void Commit (short index);
	void SelectRow (short index);
	void SelectMatch (int cat, int group, int item);
	void OnSelect ();
	bool ReadyToSave (std::wstring& problem) const;
	void SaveFile ();
	void NewFile ();
	void OpenFile ();
	static SchemeCategory MakeCategory ();
	static SchemeGroup MakeGroup ();
	static SchemeLink MakeLink ();

public:
	~GHSchemeEdit () override;
	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);
	static bool HasInstance ();
	static void CreateInstance ();
	static GHSchemeEdit& GetInstance ();
	static void DestroyInstance ();
	void ShowPalette ();
	void HidePalette ();
	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
	virtual void PanelResized (const DG::PanelResizeEvent& ev) override;
};
