#include "manual_dialog.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <wx/display.h>
#include <wx/fontenum.h>
#include <wx/html/htmlcell.h>
#include <wx/html/winpars.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/utils.h>

namespace vna {

namespace {

wxString ML(Lang lang, const char* jaUtf8, const char* enUtf8) {
    return wxString::FromUTF8((lang == Lang::JA) ? jaUtf8 : enUtf8);
}

// Custom wxHtml tag handler for <mspan>, <sub>, and <sup>:
// 1. <mspan>: forces transparent text background inside shaded math/table containers so
//    italic overhangs and superscripts (e.g. 10^9)) are never clipped by adjacent cells.
// 2. <sub>/<sup>: stock wxHtmlCell::SetScriptMode drops <sub> by only +(h+1)/6 (~1-2 px),
//    leaving subscripts nearly flat on the baseline. Adding ~(charH+1)/4 lowers <sub>
//    symmetrically (~6-8 px depending on DPI) below the baseline.
class ManualMathTagHandler : public wxHtmlWinTagHandler {
public:
    wxString GetSupportedTags() override {
        return wxT("MSPAN,SUB,SUP");
    }

    bool HandleTag(const wxHtmlTag& tag) override {
        const wxString name = tag.GetName();
        if (name == wxT("MSPAN")) {
            const int oldBackMode = m_WParser->GetActualBackgroundMode();
            const wxColour bgClr = m_WParser->GetActualBackgroundColor();
            m_WParser->SetActualBackgroundMode(wxBRUSHSTYLE_TRANSPARENT);
            m_WParser->GetContainer()->InsertCell(
                new wxHtmlColourCell(bgClr, wxHTML_CLR_TRANSPARENT_BACKGROUND));

            ParseInner(tag);

            m_WParser->SetActualBackgroundMode(oldBackMode);
            m_WParser->GetContainer()->InsertCell(
                new wxHtmlColourCell(
                    m_WParser->GetActualBackgroundColor(),
                    oldBackMode == wxBRUSHSTYLE_TRANSPARENT
                        ? wxHTML_CLR_TRANSPARENT_BACKGROUND
                        : wxHTML_CLR_BACKGROUND));
            return true;
        }

        const bool isSub = (name == wxT("SUB"));
        const wxHtmlScriptMode oldMode = m_WParser->GetScriptMode();
        const long oldBase = m_WParser->GetScriptBaseline();
        const int oldSize = m_WParser->GetFontSize();

        wxHtmlContainerCell* cont = m_WParser->GetContainer();
        const int charH = std::max(12, m_WParser->GetCharHeight());
        const long extraSubDrop = isSub ? std::max<long>(3, (charH + 1) / 4) : 0;

        m_WParser->SetScriptMode(isSub ? wxHTML_SCRIPT_SUB : wxHTML_SCRIPT_SUP);
        m_WParser->SetScriptBaseline(oldBase + extraSubDrop);

        m_WParser->SetFontSize(std::max(1, oldSize - 2));
        cont->InsertCell(new wxHtmlFontCell(m_WParser->CreateCurrentFont()));

        ParseInner(tag);

        m_WParser->SetFontSize(oldSize);
        m_WParser->GetContainer()->InsertCell(
            new wxHtmlFontCell(m_WParser->CreateCurrentFont()));

        m_WParser->SetScriptBaseline(oldBase);
        m_WParser->SetScriptMode(oldMode);
        return true;
    }
};

int countLoweredSubCells(const wxHtmlCell* cell) {
    if (!cell) return 0;
    int count = 0;
    if (cell->GetScriptMode() == wxHTML_SCRIPT_SUB && cell->GetScriptBaseline() >= 4) {
        ++count;
    }
    for (const wxHtmlCell* child = cell->GetFirstChild(); child; child = child->GetNext()) {
        count += countLoweredSubCells(child);
    }
    return count;
}

}  // namespace

ManualHtmlWindow::ManualHtmlWindow(
    wxWindow* parent,
    wxWindowID id,
    const wxPoint& pos,
    const wxSize& size,
    long style)
    : wxHtmlWindow(parent, id, pos, size, style) {
    if (GetParser()) {
        GetParser()->AddTagHandler(new ManualMathTagHandler());
    }
}

void ManualHtmlWindow::applyPreferredFonts(Lang lang) {
    // Windows 10/11 "Yu Gothic UI" Bold has a broken U+03A9 (Ω) glyph that renders
    // as Cyrillic 'и'. Explicitly select Meiryo / BIZ UDPGothic / Yu Gothic (JA)
    // or Segoe UI (EN), all of which render Ω, Greek, and math symbols cleanly.
    struct Candidate {
        const char* face;
        int basePt;
    };
    static const Candidate kJaCandidates[] = {
        {"Meiryo", 10},
        {"BIZ UDPGothic", 10},
        {"Yu Gothic", 11},
        {"Segoe UI", 11},
    };
    static const Candidate kEnCandidates[] = {
        {"Segoe UI", 11},
        {"Calibri", 11},
        {"Meiryo", 10},
    };

    wxString chosenFace;
    int chosenPt = 11;
    const Candidate* list = (lang == Lang::JA) ? kJaCandidates : kEnCandidates;
    const size_t count = (lang == Lang::JA)
        ? (sizeof(kJaCandidates) / sizeof(kJaCandidates[0]))
        : (sizeof(kEnCandidates) / sizeof(kEnCandidates[0]));

    for (size_t i = 0; i < count; ++i) {
        wxString f = wxString::FromUTF8(list[i].face);
        if (wxFontEnumerator::IsValidFacename(f)) {
            chosenFace = f;
            chosenPt = list[i].basePt;
            break;
        }
    }

    wxString fixedFace;
    if (wxFontEnumerator::IsValidFacename(wxT("Consolas"))) {
        fixedFace = wxT("Consolas");
    }
    SetStandardFonts(chosenPt, chosenFace, fixedFace);
}

ReferenceManualDialog::ReferenceManualDialog(wxWindow* parent, int initialChapterOneBased)
    : wxDialog(
          parent,
          wxID_ANY,
          wxEmptyString,
          wxDefaultPosition,
          wxDefaultSize,
          wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
      manualLang_(I18n::lang()) {
    const wxRect workArea = wxDisplay(parent ? parent : this).GetClientArea();
    const wxSize desired = FromDIP(wxSize(1080, 760));
    const wxSize initSize(
        std::min(desired.x, std::max(FromDIP(680), workArea.width - FromDIP(48))),
        std::min(desired.y, std::max(FromDIP(520), workArea.height - FromDIP(48))));
    SetSize(initSize);
    SetMinSize(FromDIP(wxSize(680, 480)));

    auto* rootSizer = new wxBoxSizer(wxVERTICAL);

    // Top Toolbar
    auto* topBar = new wxBoxSizer(wxHORIZONTAL);
    lblLang_ = new wxStaticText(this, wxID_ANY, wxT("Lang:"));
    langChoice_ = new wxChoice(this, wxID_ANY);
    langChoice_->Append(wxString::FromUTF8("日本語"));
    langChoice_->Append(wxT("English"));
    langChoice_->SetSelection(manualLang_ == Lang::EN ? 1 : 0);

    lblSearch_ = new wxStaticText(this, wxID_ANY, wxT("Search:"));
    txtSearch_ = new wxTextCtrl(
        this, wxID_ANY, wxEmptyString,
        wxDefaultPosition, FromDIP(wxSize(200, -1)),
        wxTE_PROCESS_ENTER);
    btnFind_ = new wxButton(this, wxID_ANY, wxT("Find"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnNextHit_ = new wxButton(this, wxID_ANY, wxT("Next"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnClearSearch_ = new wxButton(this, wxID_ANY, wxT("Clear"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    lblHitStatus_ = new wxStaticText(this, wxID_ANY, wxEmptyString);
    lblHitStatus_->SetForegroundColour(wxColour(35, 95, 55));

    btnOpenBrowser_ = new wxButton(this, wxID_ANY, wxT("Open in Browser"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);

    topBar->Add(lblLang_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    topBar->Add(langChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));
    topBar->Add(lblSearch_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    topBar->Add(txtSearch_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    topBar->Add(btnFind_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    topBar->Add(btnNextHit_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    topBar->Add(btnClearSearch_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    topBar->Add(lblHitStatus_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    topBar->Add(btnOpenBrowser_, 0, wxALIGN_CENTER_VERTICAL);
    rootSizer->Add(topBar, 0, wxEXPAND | wxALL, FromDIP(8));

    // Main Splitter: Left Chapter TOC + Right HTML Viewer
    splitter_ = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3DSASH);
    splitter_->SetMinimumPaneSize(FromDIP(180));
    splitter_->SetSashGravity(0.0);

    listChapters_ = new wxListBox(splitter_, wxID_ANY);
    htmlWin_ = new ManualHtmlWindow(splitter_, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHW_SCROLLBAR_AUTO);
    htmlWin_->SetBorders(FromDIP(12));
    htmlWin_->applyPreferredFonts(manualLang_);

    splitter_->SplitVertically(listChapters_, htmlWin_, FromDIP(255));
    rootSizer->Add(splitter_, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(8));

    // Bottom Bar
    auto* bottomBar = new wxBoxSizer(wxHORIZONTAL);
    bottomBar->AddStretchSpacer(1);
    btnClose_ = new wxButton(this, wxID_CANCEL, wxT("Close"));
    bottomBar->Add(btnClose_, 0);
    rootSizer->Add(bottomBar, 0, wxEXPAND | wxALL, FromDIP(8));

    SetSizer(rootSizer);

    // Event bindings
    langChoice_->Bind(wxEVT_CHOICE, &ReferenceManualDialog::onLangChoice, this);
    listChapters_->Bind(wxEVT_LISTBOX, &ReferenceManualDialog::onChapterSelected, this);
    txtSearch_->Bind(wxEVT_TEXT_ENTER, &ReferenceManualDialog::onSearchEnter, this);
    btnFind_->Bind(wxEVT_BUTTON, &ReferenceManualDialog::onSearchEnter, this);
    btnNextHit_->Bind(wxEVT_BUTTON, &ReferenceManualDialog::onSearchNext, this);
    btnClearSearch_->Bind(wxEVT_BUTTON, &ReferenceManualDialog::onSearchClear, this);
    btnOpenBrowser_->Bind(wxEVT_BUTTON, &ReferenceManualDialog::onOpenInBrowser, this);
    btnClose_->Bind(wxEVT_BUTTON, &ReferenceManualDialog::onCloseBtn, this);
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) {
        if (IsModal()) {
            EndModal(wxID_CANCEL);
        } else {
            Hide();
        }
    });

    updateLocalizedChrome();
    rebuildHtmlContent();
    if (initialChapterOneBased > 0) {
        jumpToChapter(initialChapterOneBased);
    }
    CentreOnParent();
}

void ReferenceManualDialog::syncWithAppLanguage(Lang lang) {
    manualLang_ = lang;
    if (langChoice_) {
        langChoice_->SetSelection(manualLang_ == Lang::EN ? 1 : 0);
    }
    updateLocalizedChrome();
    rebuildHtmlContent();
}

void ReferenceManualDialog::updateLocalizedChrome() {
    SetTitle(ML(
        manualLang_,
        "NanoLite VNA Suite — リファレンスマニュアル (校正・実測標準・測定ガイド)",
        "NanoLite VNA Suite — Reference Manual (Calibration, Standards & Measurement Guide)"));
    lblLang_->SetLabel(ML(manualLang_, "表示言語:", "Language:"));
    lblSearch_->SetLabel(ML(manualLang_, "キーワード検索:", "Search:"));
    btnFind_->SetLabel(ML(manualLang_, "検索", "Find"));
    btnNextHit_->SetLabel(ML(manualLang_, "次へ", "Next"));
    btnClearSearch_->SetLabel(ML(manualLang_, "クリア", "Clear"));
    btnOpenBrowser_->SetLabel(ML(manualLang_, "ブラウザで開く...", "Open in Browser..."));
    btnClose_->SetLabel(ML(manualLang_, "閉じる", "Close"));
    Layout();
}

void ReferenceManualDialog::rebuildHtmlContent(const std::string& scrollAnchor) {
    htmlWin_->applyPreferredFonts(manualLang_);
    const std::string md = getReferenceManualMarkdown(manualLang_ == Lang::EN);
    const std::string query(txtSearch_->GetValue().ToUTF8());

    ManualRenderResult rendered = renderManualMarkdownToWxHtml(md, query);
    chapters_ = std::move(rendered.chapters);
    totalSearchHits_ = rendered.searchMatchCount;
    currentSearchHitIdx_ = 0;

    const int prevSel = listChapters_->GetSelection();
    listChapters_->Freeze();
    listChapters_->Clear();
    listChapters_->Append(ML(manualLang_, "【先頭 / 全文】", "[Top / Full Manual]"));
    for (const auto& ch : chapters_) {
        listChapters_->Append(wxString::FromUTF8(ch.title.c_str()));
    }
    if (prevSel != wxNOT_FOUND && prevSel < static_cast<int>(listChapters_->GetCount())) {
        listChapters_->SetSelection(prevSel);
    } else {
        listChapters_->SetSelection(0);
    }
    listChapters_->Thaw();

    htmlWin_->SetPage(wxString::FromUTF8(rendered.html.c_str()));

    if (!query.empty()) {
        if (totalSearchHits_ > 0) {
            lblHitStatus_->SetForegroundColour(wxColour(30, 95, 50));
            lblHitStatus_->SetLabel(wxString::Format(
                ML(manualLang_, "%d 件一致 (1/%d)", "%d matches (1/%d)"),
                totalSearchHits_, totalSearchHits_));
            btnNextHit_->Enable(totalSearchHits_ > 1);
            htmlWin_->ScrollToAnchor(wxT("hit-0"));
        } else {
            lblHitStatus_->SetForegroundColour(wxColour(160, 50, 40));
            lblHitStatus_->SetLabel(ML(manualLang_, "一致なし", "No matches"));
            btnNextHit_->Enable(false);
        }
    } else {
        lblHitStatus_->SetLabel(wxEmptyString);
        btnNextHit_->Enable(false);
        if (!scrollAnchor.empty()) {
            htmlWin_->ScrollToAnchor(wxString::FromUTF8(scrollAnchor.c_str()));
        }
    }
}

void ReferenceManualDialog::jumpToChapter(int chapterOneBased) {
    if (chapterOneBased <= 0 || chapterOneBased > static_cast<int>(chapters_.size())) {
        listChapters_->SetSelection(0);
        htmlWin_->Scroll(0, 0);
        return;
    }
    listChapters_->SetSelection(chapterOneBased);
    const std::string& anchor = chapters_[static_cast<size_t>(chapterOneBased - 1)].anchor;
    htmlWin_->ScrollToAnchor(wxString::FromUTF8(anchor.c_str()));
}

void ReferenceManualDialog::onLangChoice(wxCommandEvent&) {
    manualLang_ = (langChoice_->GetSelection() == 1) ? Lang::EN : Lang::JA;
    updateLocalizedChrome();
    const int curChapter = std::max(0, listChapters_->GetSelection());
    rebuildHtmlContent();
    if (curChapter > 0) {
        jumpToChapter(curChapter);
    }
}

void ReferenceManualDialog::onChapterSelected(wxCommandEvent&) {
    const int sel = listChapters_->GetSelection();
    if (sel <= 0) {
        htmlWin_->Scroll(0, 0);
    } else if (sel <= static_cast<int>(chapters_.size())) {
        const std::string& anchor = chapters_[static_cast<size_t>(sel - 1)].anchor;
        htmlWin_->ScrollToAnchor(wxString::FromUTF8(anchor.c_str()));
    }
}

void ReferenceManualDialog::onSearchEnter(wxCommandEvent&) {
    rebuildHtmlContent();
}

void ReferenceManualDialog::onSearchNext(wxCommandEvent&) {
    if (totalSearchHits_ <= 0) return;
    currentSearchHitIdx_ = (currentSearchHitIdx_ + 1) % totalSearchHits_;
    wxString anchor = wxString::Format(wxT("hit-%d"), currentSearchHitIdx_);
    htmlWin_->ScrollToAnchor(anchor);
    lblHitStatus_->SetLabel(wxString::Format(
        ML(manualLang_, "%d 件一致 (%d/%d)", "%d matches (%d/%d)"),
        totalSearchHits_, currentSearchHitIdx_ + 1, totalSearchHits_));
}

void ReferenceManualDialog::onSearchClear(wxCommandEvent&) {
    if (!txtSearch_->GetValue().IsEmpty()) {
        txtSearch_->SetValue(wxEmptyString);
        rebuildHtmlContent();
    }
}

void ReferenceManualDialog::onOpenInBrowser(wxCommandEvent&) {
    const bool isEn = (manualLang_ == Lang::EN);
    const std::string md = getReferenceManualMarkdown(isEn);
    const std::string title = isEn
        ? "NanoLite VNA Suite - Reference Manual"
        : "NanoLite VNA Suite リファレンスマニュアル";
    const std::string fullHtml = renderManualMarkdownToBrowserHtml(md, title);

    const std::filesystem::path outPath =
        std::filesystem::temp_directory_path() /
        (isEn ? "NanoLite_VNA_Suite_Manual_EN.html" : "NanoLite_VNA_Suite_Manual_JA.html");
    {
        std::ofstream ofs(outPath, std::ios::binary);
        if (!ofs) {
            wxMessageBox(
                ML(manualLang_, "一時 HTML ファイルの作成に失敗しました。", "Failed to write temporary HTML file."),
                tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
            return;
        }
        ofs.write(fullHtml.data(), static_cast<std::streamsize>(fullHtml.size()));
    }
    wxLaunchDefaultBrowser(wxString(outPath.wstring()));
}

void ReferenceManualDialog::onCloseBtn(wxCommandEvent&) {
    if (IsModal()) {
        EndModal(wxID_OK);
    } else {
        Hide();
    }
}

bool ReferenceManualDialog::verifyForTest() {
    Layout();
    if (chapters_.size() < 8) return false;

    // Exercise chapter jumping
    jumpToChapter(4);
    jumpToChapter(5);
    jumpToChapter(6);

    // Verify custom subscript baseline lowering is active in parsed DOM cells
    if (countLoweredSubCells(htmlWin_->GetInternalRepresentation()) < 20) return false;

    // Exercise keyword search highlighting (including UTF-8 Ω symbol)
    txtSearch_->SetValue(wxString::FromUTF8("\xCE\xA9"));
    rebuildHtmlContent();
    if (totalSearchHits_ < 5) return false;

    txtSearch_->SetValue(wxT("TRL"));
    rebuildHtmlContent();
    if (totalSearchHits_ < 3) return false;

    wxCommandEvent dummy;
    onSearchNext(dummy);
    onSearchClear(dummy);

    // Exercise English manual rendering
    langChoice_->SetSelection(1);
    onLangChoice(dummy);
    if (chapters_.size() < 8) return false;

    // Restore to current app language
    syncWithAppLanguage(I18n::lang());
    return GetSize().x >= 500 && GetSize().y >= 350;
}

}  // namespace vna
