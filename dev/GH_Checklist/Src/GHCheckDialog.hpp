#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DG.h"
#include "DGItem.hpp"
#include "DGButton.hpp"
#include "DGEditControl.hpp"
#include "DGListBox.hpp"
#include "DGPopUp.hpp"
#include "DGStaticItem.hpp"
#include "DGUtility.hpp"

#include "GHCheck.hpp"

#include <string>
#include <vector>

class GHCheckDialog final : public DG::Palette,
                            public DG::PanelObserver,
                            public DG::CompoundItemObserver,
                            public DG::ButtonItemObserver,
                            public DG::ListBoxObserver,
                            public DG::PopUpObserver,
                            public DG::TextEditBaseObserver
{
	enum ItemIds
	{
		StatusId = 1,
		FolderId = 2,
		SaveId = 3,
		TemplateLabelId = 4,
		TemplatePopupId = 5,
		StageLabelId = 6,
		StagePopupId = 7,
		HeaderId = 8,
		ListId = 9,
		NotesLabelId = 10,
		NotesEditId = 11
	};

	DG::LeftText statusText;
	DG::Button folderButton;
	DG::Button saveButton;
	DG::LeftText templateLabel;
	DG::PopUp templatePopup;
	DG::LeftText stageLabel;
	DG::PopUp stagePopup;
	DG::LeftText headerText;
	DG::SingleSelListBox itemList;
	DG::LeftText notesLabel;
	DG::MultiLineEdit notesEdit;

	struct RowRef
	{
		int stage = 0;
		int item = 0;
	};

	Checklist list_;
	std::vector<std::wstring> templateFiles_;
	std::vector<RowRef> rowRefs_;
	std::wstring templateFolder_;
	std::wstring jobPath_;
	std::string jobTemplate_;
	bool applying_ = false;
	bool jobSaved_ = false;
	bool replacing_ = false;

	static GS::Ref<GHCheckDialog> instance;
	GHCheckDialog ();

	void Reload ();
	void FillStages ();
	void ShowStage ();
	void PullNotes ();
	void UpdateSaveButton ();
	bool JobLocked () const;
	bool IsTemplateFile (const std::wstring& path) const;
	bool WriteJob (bool create);
	short TemplateToSave () const;
	bool LoadTemplateAt (short index);
	void SetStatus (const std::wstring& text, bool problem);
	std::string CurrentInitials () const;

public:
	~GHCheckDialog () override;

	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);

	static bool HasInstance ();
	static void CreateInstance ();
	static GHCheckDialog& GetInstance ();
	static void DestroyInstance ();

	void ShowPalette ();
	void HidePalette ();
	void ChooseTemplateFolder ();
	void OverwriteJobChecklist ();

	virtual void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	virtual void ListBoxClicked (const DG::ListBoxClickEvent& ev) override;
	virtual void PopUpChanged (const DG::PopUpChangeEvent& ev) override;
	virtual void TextEditChanged (const DG::TextEditChangeEvent& ev) override;
	virtual void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	virtual void PanelOpened (const DG::PanelOpenEvent& ev) override;
	virtual void PanelResized (const DG::PanelResizeEvent& ev) override;
};
