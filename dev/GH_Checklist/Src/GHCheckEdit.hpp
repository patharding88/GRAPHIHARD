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

#include "GHCheck.hpp"

#include <string>
#include <vector>

class GHCheckEdit final : public DG::Palette,
                         public DG::PanelObserver,
                         public DG::CompoundItemObserver,
                         public DG::ButtonItemObserver
{
	enum ItemIds
	{
		PathId = 1, NewId = 2, OpenId = 3, SaveId = 4, ListId = 5,
		Label1Id = 6, Edit1Id = 7, Label2Id = 8, Edit2Id = 9, Label3Id = 10, Edit3Id = 11,
		AddId = 12, UnderId = 13, DeleteId = 14, StatusId = 15,
		TemplateLabelId = 16, TemplateEditId = 17, NotesLabelId = 18, NotesEditId = 19
	};

	struct Row { int stage = -1; int item = -1; };

	DG::LeftText pathText, label1, label2, label3, statusText, templateLabel, notesLabel;
	DG::TextEdit edit1, edit2, edit3, templateEdit;
	DG::MultiLineEdit notesEdit;
	DG::Button newButton, openButton, saveButton, addButton, underButton, deleteButton;
	DG::SingleSelListBox rows;

	std::wstring path_;
	Checklist list_;
	std::vector<Row> flat_;
	short selected_ = 0;
	bool filling_ = false;

	static GS::Ref<GHCheckEdit> instance;
	GHCheckEdit ();

	void SetStatus (const std::wstring& text, bool problem);
	void SetupTabs ();
	void PullHeader ();
	void LoadPath (const std::wstring& path);
	void LoadFromDisk ();
	void Rebuild ();
	void ShowFields (short index);
	void Commit (short index);
	void SelectRow (short index);
	void SelectMatch (int stage, int item);
	void OnSelect ();
	bool ReadyToSave (std::wstring& problem) const;
	void SaveFile ();
	void NewFile ();
	void OpenFile ();
	static CheckStage MakeStage ();
	static CheckItem MakeItem ();

public:
	~GHCheckEdit () override;
	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);
	static bool HasInstance ();
	static void CreateInstance ();
	static GHCheckEdit& GetInstance ();
	static void DestroyInstance ();
	void ShowPalette ();
	void HidePalette ();
	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
	virtual void PanelResized (const DG::PanelResizeEvent& ev) override;
};
