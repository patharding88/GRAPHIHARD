#pragma once

#include "APIEnvir.h"
#include "ACAPinc.h"
#include "DGModule.hpp"
#include "DGButton.hpp"
#include "DGEditControl.hpp"
#include "DGPopUp.hpp"
#include "DGStaticItem.hpp"

class GHCreateDialog final : public DG::Palette,
                             public DG::PanelObserver,
                             public DG::CompoundItemObserver,
                             public DG::ButtonItemObserver,
                             public DG::PopUpObserver,
                             public DG::TextEditBaseObserver
{
	enum ItemIds { StatusId = 1, TemplateLabelId = 2, TemplatePopupId = 3, NameLabelId = 4, NameEditId = 5, SaveId = 6 };

	DG::LeftText statusText;
	DG::LeftText templateLabel;
	DG::PopUp templatePopup;
	DG::LeftText nameLabel;
	DG::TextEdit nameEdit;
	DG::Button saveButton;
	std::vector<std::wstring> templateFiles_;
	bool applying_ = false;
	bool nameEdited_ = false;
	static GS::Ref<GHCreateDialog> instance;
	GHCreateDialog ();

	void Reload ();
	void SetStatus (const std::wstring& text, bool problem);
	void ApplyNameFromTemplate ();

public:
	~GHCreateDialog () override;
	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);
	static bool HasInstance ();
	static void CreateInstance ();
	static GHCreateDialog& GetInstance ();
	static void DestroyInstance ();
	void ShowPalette ();
	void HidePalette ();
	void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	void PopUpChanged (const DG::PopUpChangeEvent& ev) override;
	void TextEditChanged (const DG::TextEditChangeEvent& ev) override;
	void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	void PanelOpened (const DG::PanelOpenEvent& ev) override;
};

class GHOverwriteDialog final : public DG::Palette,
                                public DG::PanelObserver,
                                public DG::CompoundItemObserver,
                                public DG::ButtonItemObserver,
                                public DG::PopUpObserver
{
	enum ItemIds { StatusId = 1, TemplateLabelId = 2, TemplatePopupId = 3, OverwriteId = 4 };

	DG::LeftText statusText;
	DG::LeftText templateLabel;
	DG::PopUp templatePopup;
	DG::Button overwriteButton;
	std::vector<std::wstring> templateFiles_;
	bool applying_ = false;
	static GS::Ref<GHOverwriteDialog> instance;
	GHOverwriteDialog ();

	void Reload ();
	void SetStatus (const std::wstring& text, bool problem);

public:
	~GHOverwriteDialog () override;
	static const GS::Guid& PaletteGuid ();
	static Int32 PaletteRefId ();
	static GSErrCode PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param);
	static bool HasInstance ();
	static void CreateInstance ();
	static GHOverwriteDialog& GetInstance ();
	static void DestroyInstance ();
	void ShowPalette ();
	void HidePalette ();
	void ButtonClicked (const DG::ButtonClickEvent& ev) override;
	void PopUpChanged (const DG::PopUpChangeEvent& ev) override;
	void PanelCloseRequested (const DG::PanelCloseRequestEvent& ev, bool* accepted) override;
	void PanelOpened (const DG::PanelOpenEvent& ev) override;
};
