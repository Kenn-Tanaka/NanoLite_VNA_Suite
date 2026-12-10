#pragma once

#include "i18n.hpp"
#include "manual_render.hpp"

#include <string>
#include <vector>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/html/htmlwin.h>
#include <wx/listbox.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace vna {

class ManualHtmlWindow : public wxHtmlWindow {
public:
    ManualHtmlWindow(
        wxWindow* parent,
        wxWindowID id = wxID_ANY,
        const wxPoint& pos = wxDefaultPosition,
        const wxSize& size = wxDefaultSize,
        long style = wxHW_DEFAULT_STYLE);

    using wxHtmlWindow::ScrollToAnchor;

    void applyPreferredFonts(Lang lang);
};

class ReferenceManualDialog : public wxDialog {
public:
    explicit ReferenceManualDialog(wxWindow* parent, int initialChapterOneBased = 0);

    // Updates UI chrome language and reloads manual in `lang` (keeping scroll/chapter).
    void syncWithAppLanguage(Lang lang);

    // Jumps to 1-based chapter index (0 = top of document).
    void jumpToChapter(int chapterOneBased);

    // Non-interactive self-check used by --smoke-test.
    bool verifyForTest();

private:
    void updateLocalizedChrome();
    void rebuildHtmlContent(const std::string& scrollAnchor = "");

    void onLangChoice(wxCommandEvent&);
    void onChapterSelected(wxCommandEvent&);
    void onSearchEnter(wxCommandEvent&);
    void onSearchNext(wxCommandEvent&);
    void onSearchClear(wxCommandEvent&);
    void onOpenInBrowser(wxCommandEvent&);
    void onCloseBtn(wxCommandEvent&);

    Lang manualLang_ = Lang::JA;
    std::vector<ManualChapterInfo> chapters_;
    int totalSearchHits_ = 0;
    int currentSearchHitIdx_ = 0;

    wxStaticText* lblLang_ = nullptr;
    wxChoice* langChoice_ = nullptr;
    wxStaticText* lblSearch_ = nullptr;
    wxTextCtrl* txtSearch_ = nullptr;
    wxButton* btnFind_ = nullptr;
    wxButton* btnNextHit_ = nullptr;
    wxButton* btnClearSearch_ = nullptr;
    wxStaticText* lblHitStatus_ = nullptr;
    wxButton* btnOpenBrowser_ = nullptr;

    wxSplitterWindow* splitter_ = nullptr;
    wxListBox* listChapters_ = nullptr;
    ManualHtmlWindow* htmlWin_ = nullptr;
    wxButton* btnClose_ = nullptr;
};

}  // namespace vna
