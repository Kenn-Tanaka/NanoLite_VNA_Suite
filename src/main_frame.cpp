#include "main_frame.hpp"
#include "app_version.hpp"
#include "cal_dialog.hpp"
#include "manual_dialog.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <wx/aboutdlg.h>
#include <wx/button.h>
#include <wx/dcmemory.h>
#include <wx/display.h>
#include <wx/filedlg.h>
#include <wx/iconbndl.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/statbox.h>
#include <wx/wrapsizer.h>

namespace vna {

namespace {

enum {
    ID_IMPORT_TOUCHSTONE = wxID_HIGHEST + 1,
    ID_STATE_SAVE,
    ID_STATE_RECALL,
    ID_STATE_SAVE_CAL_ONLY,
    ID_STATE_RECALL_CAL_ONLY,
    ID_STATE_SAVE_SETTINGS_ONLY,
    ID_QUICK_SAVE_1,
    ID_QUICK_SAVE_2,
    ID_QUICK_SAVE_3,
    ID_QUICK_SAVE_4,
    ID_QUICK_RECALL_1,
    ID_QUICK_RECALL_2,
    ID_QUICK_RECALL_3,
    ID_QUICK_RECALL_4,
    ID_MENU_AUTO_RESTORE,
    ID_STATE_RESET_ALL,
    ID_EXPORT_S1P,
    ID_EXPORT_S2P,
    ID_EXPORT_CSV,
    ID_EXPORT_PNG,
    ID_EXPORT_SMITH_PNG,
    ID_CAL_OPEN,
    ID_CAL_SHORT,
    ID_CAL_LOAD,
    ID_CAL_ISO,
    ID_CAL_THRU,
    ID_CAL_RESET,
    ID_CAL_APPLY,
    ID_CAL_SAVE,
    ID_CAL_LOAD_FILE,
    ID_CAL_SAVE_ALL_CH,
    ID_CAL_LOAD_ALL_CH,
    ID_CAL_KIT_TRL,
    ID_MENU_CH1,
    ID_MENU_CH2,
    ID_MENU_CH3,
    ID_MENU_CH4,
    ID_MENU_ALT_SWEEP,
    ID_MENU_ALT_TGT_1,
    ID_MENU_ALT_TGT_2,
    ID_MENU_ALT_TGT_3,
    ID_MENU_ALT_TGT_4,
    ID_CHAN_COPY_WITH_CAL_1,
    ID_CHAN_COPY_WITH_CAL_2,
    ID_CHAN_COPY_WITH_CAL_3,
    ID_CHAN_COPY_WITH_CAL_4,
    ID_CHAN_COPY_NO_CAL_1,
    ID_CHAN_COPY_NO_CAL_2,
    ID_CHAN_COPY_NO_CAL_3,
    ID_CHAN_COPY_NO_CAL_4,
    ID_MENU_CHAN_RESET,
    ID_BTN_CH1,
    ID_BTN_CH2,
    ID_BTN_CH3,
    ID_BTN_CH4,
    ID_CHK_ALT_SWEEP,
    ID_CHK_ALT_CH1,
    ID_CHK_ALT_CH2,
    ID_CHK_ALT_CH3,
    ID_CHK_ALT_CH4,
    ID_BTN_COPY_CHAN,
    ID_BTN_RESET_CHAN,
    ID_LANG_JA,
    ID_LANG_EN,
    ID_HELP_MANUAL,
    ID_HELP_CAL_GUIDE,
    ID_BTN_REFRESH,
    ID_BTN_CONNECT,
    ID_BTN_SINGLE,
    ID_BTN_CONT,
    ID_BTN_STOP,
    ID_BTN_STORE_REF,
    ID_BTN_CLEAR_REF,
    ID_SWEEP_SPACING,
    ID_CHK_APPLY_CAL,
    ID_VNA_FORMAT,
    ID_VNA_CH_VIEW,
    ID_VNA_CHK_LOG_X,
    ID_VNA_CHK_S11,
    ID_VNA_CHK_S21,
    ID_VNA_CHK_REF,
    ID_VNA_CHK_UNGATED,
    ID_VNA_AUTOSCALE,
    ID_VNA_CHK_AUTO_Y,
    ID_VNA_Y_MIN,
    ID_VNA_Y_MAX,
    ID_IMP_METHOD,
    ID_IMP_MODEL,
    ID_IMP_PLOT_MODE,
    ID_IMP_CHK_LOG_X,
    ID_IMP_CHK_AUTO_Y1,
    ID_IMP_Y1_MIN,
    ID_IMP_Y1_MAX,
    ID_IMP_CHK_AUTO_Y2,
    ID_IMP_Y2_MIN,
    ID_IMP_Y2_MAX,
    ID_TDR_VF,
    ID_TDR_WIN,
    ID_TDR_MODE,
    ID_TDR_CHK_AUTO_Y,
    ID_TDR_Y_MIN,
    ID_TDR_Y_MAX,
    ID_GATE_ENABLE,
    ID_GATE_MODE,
    ID_GATE_SHAPE,
    ID_GATE_TARGET,
    ID_GATE_UNIT,
    ID_GATE_START,
    ID_GATE_STOP,
    ID_GATE_EDGE_NORM,
    ID_GATE_TO_PEAK
};

constexpr double kPi = 3.14159265358979323846;

wxColour overlayS11Color(int chIdx) {
    static const wxColour kColors[kMaxChannels] = {
        wxColour(43, 108, 176),   // Ch1 Steel Blue
        wxColour(13, 148, 136),   // Ch2 Teal Green
        wxColour(124, 58, 237),   // Ch3 Violet
        wxColour(180, 83, 9)      // Ch4 Amber
    };
    return kColors[std::clamp(chIdx, 0, kMaxChannels - 1)];
}

wxColour overlayS21Color(int chIdx) {
    static const wxColour kColors[kMaxChannels] = {
        wxColour(192, 86, 33),    // Ch1 Terracotta
        wxColour(101, 163, 13),   // Ch2 Olive Green
        wxColour(192, 38, 211),   // Ch3 Magenta
        wxColour(225, 29, 72)     // Ch4 Rose
    };
    return kColors[std::clamp(chIdx, 0, kMaxChannels - 1)];
}

void setChoiceItemsKeepingSelection(wxChoice* choice, const std::vector<wxString>& labels) {
    if (!choice) return;
    int sel = choice->GetSelection();
    choice->Freeze();
    choice->Clear();
    for (const auto& s : labels) {
        choice->Append(s);
    }
    if (sel >= 0 && sel < static_cast<int>(labels.size())) {
        choice->SetSelection(sel);
    } else if (!labels.empty()) {
        choice->SetSelection(0);
    }
    choice->Thaw();
}

void addYRangeControls(
    wxWindow* parent,
    wxSizer* sizer,
    int chkId,
    int minId,
    int maxId,
    const wxString& chkLabel,
    const wxString& minLabel,
    const wxString& maxLabel,
    wxCheckBox*& chkOut,
    wxStaticText*& lblMinOut,
    wxTextCtrl*& txtMinOut,
    wxStaticText*& lblMaxOut,
    wxTextCtrl*& txtMaxOut,
    const wxSize& editSize) {
    chkOut = new wxCheckBox(parent, chkId, chkLabel);
    chkOut->SetValue(true);
    lblMinOut = new wxStaticText(parent, wxID_ANY, minLabel);
    txtMinOut = new wxTextCtrl(parent, minId, wxT(""), wxDefaultPosition, editSize);
    lblMaxOut = new wxStaticText(parent, wxID_ANY, maxLabel);
    txtMaxOut = new wxTextCtrl(parent, maxId, wxT(""), wxDefaultPosition, editSize);

    sizer->Add(chkOut, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    sizer->Add(lblMinOut, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    sizer->Add(txtMinOut, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    sizer->Add(lblMaxOut, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    sizer->Add(txtMaxOut, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
}

void syncYRangeWidgets(
    const ManualYRange& r,
    wxCheckBox* chk,
    wxTextCtrl* txtMin,
    wxTextCtrl* txtMax) {
    if (chk) chk->SetValue(r.autoScale);
    if (txtMin) {
        txtMin->SetValue(wxString::Format(wxT("%.6g"), r.minVal));
        txtMin->Enable(!r.autoScale);
    }
    if (txtMax) {
        txtMax->SetValue(wxString::Format(wxT("%.6g"), r.maxVal));
        txtMax->Enable(!r.autoScale);
    }
}

void seedRangeFromPlotIfNeeded(ManualYRange& r, double plotMin, double plotMax) {
    if (!r.autoScale && !r.initialized &&
        std::isfinite(plotMin) && std::isfinite(plotMax) && plotMax > plotMin) {
        r.minVal = plotMin;
        r.maxVal = plotMax;
        r.initialized = true;
    }
}

bool tryParseYRange(
    wxTextCtrl* txtMin,
    wxTextCtrl* txtMax,
    bool requirePositiveMin,
    ManualYRange& r) {
    if (!txtMin || !txtMax) return false;
    double mn = 0.0, mx = 0.0;
    if (!txtMin->GetValue().ToDouble(&mn) || !txtMax->GetValue().ToDouble(&mx)) {
        return false;
    }
    if (!std::isfinite(mn) || !std::isfinite(mx) || mx <= mn) {
        return false;
    }
    if (requirePositiveMin && mn <= 0.0) {
        return false;
    }
    r.minVal = mn;
    r.maxVal = mx;
    r.initialized = true;
    return true;
}

std::vector<PlotMarker> makeDefaultInactiveMarkers() {
    std::vector<PlotMarker> m(4);
    m[0].color = wxColour(215, 38, 38);
    m[1].color = wxColour(20, 140, 60);
    m[2].color = wxColour(170, 50, 200);
    m[3].color = wxColour(210, 120, 0);
    return m;
}

}  // namespace

void GuiChannelState::initDefaultScales() {
    vnaYRanges = {{
        {true, -80.0, 10.0, false},
        {true, 0.0, 1.2, false},
        {true, -180.0, 180.0, false},
        {true, -360.0, 360.0, false},
        {true, 1.0, 10.0, false},
        {true, 0.0, 80.0, false},
        {true, -50.0, 50.0, false},
    }};
    impY1Ranges = {{
        {true, 1.0, 1000.0, false},
        {true, -100.0, 500.0, false},
        {true, 0.0, 100.0, false},
        {true, 0.0, 1000.0, false},
    }};
    impY2Ranges = {{
        {true, -180.0, 180.0, false},
        {true, -500.0, 500.0, false},
        {true, 0.0, 200.0, false},
        {true, 0.0, 1.0, false},
    }};
    tdrYRange = {true, -1.0, 1.0, false};
}

void GuiChannelState::resetAll(int defaultPoints, bool defaultSweepEnabled) {
    core.resetToDefault(defaultPoints, defaultSweepEnabled);
    currentImp.clear();
    vnaFormatIdx = 0;
    showS11 = true;
    showS21 = true;
    showRef = true;
    showUngated = true;
    vnaLogX = false;
    impLogX = true;
    impModelIdx = 0;
    impPlotModeIdx = 0;
    tdrWinIdx = 1;
    tdrModeIdx = 0;
    initDefaultScales();
    vnaMarkers = {makeDefaultInactiveMarkers(), 0};
    impMarkers = {makeDefaultInactiveMarkers(), 0};
    tdrMarkers = {makeDefaultInactiveMarkers(), 0};
    smithMarkerIdx = -1;
}

void GuiChannelState::copyFrom(const GuiChannelState& src, bool includeCalibration) {
    const bool keepSweepEnabled = core.sweepEnabled;
    core.copyFrom(src.core, includeCalibration, false);
    core.sweepEnabled = keepSweepEnabled;
    currentImp.clear();
    vnaFormatIdx = src.vnaFormatIdx;
    showS11 = src.showS11;
    showS21 = src.showS21;
    showRef = src.showRef;
    showUngated = src.showUngated;
    vnaLogX = src.vnaLogX;
    impLogX = src.impLogX;
    impModelIdx = src.impModelIdx;
    impPlotModeIdx = src.impPlotModeIdx;
    tdrWinIdx = src.tdrWinIdx;
    tdrModeIdx = src.tdrModeIdx;
    vnaYRanges = src.vnaYRanges;
    impY1Ranges = src.impY1Ranges;
    impY2Ranges = src.impY2Ranges;
    tdrYRange = src.tdrYRange;
    vnaMarkers = {makeDefaultInactiveMarkers(), 0};
    impMarkers = {makeDefaultInactiveMarkers(), 0};
    tdrMarkers = {makeDefaultInactiveMarkers(), 0};
    smithMarkerIdx = -1;
}

MainFrame::MainFrame(const wxString& title, bool smokeTestMode)
    : wxFrame(nullptr, wxID_ANY, title, wxDefaultPosition, wxDefaultSize),
      smokeTestMode_(smokeTestMode) {
    for (int i = 0; i < kMaxChannels; ++i) {
        // Default alternate targets: Ch1 & Ch2 checked so enabling Alt Sweep immediately alternates Ch1/Ch2
        channels_[i].resetAll(201, i < 2);
    }

    const wxRect workArea = wxDisplay(this).GetClientArea();
    const wxSize margin = FromDIP(wxSize(40, 40));
    const int maxW = std::max(FromDIP(640), workArea.width - margin.x);
    const int maxH = std::max(FromDIP(480), workArea.height - margin.y);
    const wxSize desired = FromDIP(wxSize(1340, 860));
    const wxSize initSize(std::min(desired.x, maxW), std::min(desired.y, maxH));
    const wxSize minDesired = FromDIP(wxSize(980, 660));
    const wxSize minSize(std::min(minDesired.x, initSize.x), std::min(minDesired.y, initSize.y));
    SetSize(initSize);
    SetMinSize(minSize);
    {
        wxIconBundle appIcons(wxT("app_icon"), nullptr);
        if (appIcons.IsOk()) {
            SetIcons(appIcons);
        }
    }

    createMenus();
    createLayout();
    CreateStatusBar(2);
    int widths[2] = {-1, FromDIP(380)};
    SetStatusWidths(2, widths);

    refreshPorts();
    applyLanguage(Lang::JA);
    loadChannelToUi(activeChannel_);
    syncSharedSweepConfig();
    if (!smokeTestMode_) {
        tryRestoreLastSessionOnStartup();
    }
    rebuildQuickSlotsMenu();

    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::onClose, this);
    Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& evt) {
        evt.Skip();
        CallAfter([this]() { updateLeftPanelLayout(); });
    });
}

MainFrame::~MainFrame() {
    stopWorker();
    device_.disconnect();
}

void MainFrame::createMenus() {
    auto* menuBar = new wxMenuBar();

    fileMenu_ = new wxMenu();
    fileMenu_->Append(ID_STATE_SAVE, wxT("Save Setup (with Cal)...\tCtrl+S"));
    fileMenu_->Append(ID_STATE_RECALL, wxT("Recall Setup...\tCtrl+O"));
    fileMenu_->Append(ID_STATE_SAVE_CAL_ONLY, wxT("Save Calibration State Only (All Ch)..."));
    fileMenu_->Append(ID_STATE_RECALL_CAL_ONLY, wxT("Recall Calibration State Only (All Ch)..."));
    fileMenu_->Append(ID_STATE_SAVE_SETTINGS_ONLY, wxT("Save Setup Only (No Cal)..."));
    quickSlotsMenu_ = new wxMenu();
    fileMenu_->AppendSubMenu(quickSlotsMenu_, wxT("Quick State Slots (1-4)"));
    fileMenu_->AppendSeparator();
    fileMenu_->AppendCheckItem(ID_MENU_AUTO_RESTORE, wxT("Restore Last Session on Startup"))->Check(autoRestoreSession_);
    fileMenu_->Append(ID_STATE_RESET_ALL, wxT("Reset All Settings..."));
    fileMenu_->AppendSeparator();
    fileMenu_->Append(ID_IMPORT_TOUCHSTONE, wxT("Import"));
    fileMenu_->AppendSeparator();
    fileMenu_->Append(ID_EXPORT_S1P, wxT("Export S1P"));
    fileMenu_->Append(ID_EXPORT_S2P, wxT("Export S2P"));
    fileMenu_->Append(ID_EXPORT_CSV, wxT("Export CSV"));
    fileMenu_->Append(ID_EXPORT_PNG, wxT("Export PNG"));
    fileMenu_->Append(ID_EXPORT_SMITH_PNG, wxT("Export Smith PNG"));
    fileMenu_->AppendSeparator();
    fileMenu_->Append(wxID_EXIT, wxT("Exit"));

    calMenu_ = new wxMenu();
    calMenu_->Append(ID_CAL_OPEN, wxT("Open"));
    calMenu_->Append(ID_CAL_SHORT, wxT("Short"));
    calMenu_->Append(ID_CAL_LOAD, wxT("Load"));
    calMenu_->Append(ID_CAL_ISO, wxT("Iso"));
    calMenu_->Append(ID_CAL_THRU, wxT("Thru"));
    calMenu_->AppendSeparator();
    calMenu_->AppendCheckItem(ID_CAL_APPLY, wxT("Apply"))->Check(true);
    calMenu_->Append(ID_CAL_RESET, wxT("Reset"));
    calMenu_->AppendSeparator();
    calMenu_->Append(ID_CAL_KIT_TRL, wxT("Cal Kit / TRL..."));
    calMenu_->AppendSeparator();
    calMenu_->Append(ID_CAL_SAVE, wxT("Save"));
    calMenu_->Append(ID_CAL_LOAD_FILE, wxT("Load"));
    calMenu_->AppendSeparator();
    calMenu_->Append(ID_CAL_SAVE_ALL_CH, wxT("Save Calibration State Only (All Ch)..."));
    calMenu_->Append(ID_CAL_LOAD_ALL_CH, wxT("Recall Calibration State Only (All Ch)..."));

    chanMenu_ = new wxMenu();
    chanMenu_->AppendRadioItem(ID_MENU_CH1, wxT("Select Ch1\tCtrl+1"))->Check(true);
    chanMenu_->AppendRadioItem(ID_MENU_CH2, wxT("Select Ch2\tCtrl+2"));
    chanMenu_->AppendRadioItem(ID_MENU_CH3, wxT("Select Ch3\tCtrl+3"));
    chanMenu_->AppendRadioItem(ID_MENU_CH4, wxT("Select Ch4\tCtrl+4"));
    chanMenu_->AppendSeparator();
    chanMenu_->AppendCheckItem(ID_MENU_ALT_SWEEP, wxT("Alternate Sweep"))->Check(false);
    chanAltTargetsMenu_ = new wxMenu();
    for (int i = 0; i < kMaxChannels; ++i) {
        chanAltTargetsMenu_->AppendCheckItem(ID_MENU_ALT_TGT_1 + i, wxString::Format(wxT("Ch%d"), i + 1))
            ->Check(channels_[i].core.sweepEnabled);
    }
    chanMenu_->AppendSubMenu(chanAltTargetsMenu_, wxT("Targets"));
    chanMenu_->AppendSeparator();
    chanCopySubMenu_ = new wxMenu();
    rebuildChannelCopyMenu();
    chanMenu_->AppendSubMenu(chanCopySubMenu_, wxT("Copy To"));
    chanMenu_->Append(ID_MENU_CHAN_RESET, wxT("Reset Channel"));

    langMenu_ = new wxMenu();
    langMenu_->AppendRadioItem(ID_LANG_JA, wxT("JA"))->Check(true);
    langMenu_->AppendRadioItem(ID_LANG_EN, wxT("EN"));

    helpMenu_ = new wxMenu();
    helpMenu_->Append(ID_HELP_MANUAL, wxT("Reference Manual...\tF1"));
    helpMenu_->Append(ID_HELP_CAL_GUIDE, wxT("Calibration Guide..."));
    helpMenu_->AppendSeparator();
    helpMenu_->Append(wxID_ABOUT, wxT("About"));

    menuBar->Append(fileMenu_, wxT("File"));
    menuBar->Append(calMenu_, wxT("Cal"));
    menuBar->Append(chanMenu_, wxT("Channel"));
    menuBar->Append(langMenu_, wxT("Language"));
    menuBar->Append(helpMenu_, wxT("Help"));
    SetMenuBar(menuBar);

    Bind(wxEVT_MENU, &MainFrame::onSaveState, this, ID_STATE_SAVE);
    Bind(wxEVT_MENU, &MainFrame::onRecallState, this, ID_STATE_RECALL);
    Bind(wxEVT_MENU, &MainFrame::onSaveCalStateOnly, this, ID_STATE_SAVE_CAL_ONLY);
    Bind(wxEVT_MENU, &MainFrame::onRecallCalStateOnly, this, ID_STATE_RECALL_CAL_ONLY);
    Bind(wxEVT_MENU, &MainFrame::onSaveSettingsOnly, this, ID_STATE_SAVE_SETTINGS_ONLY);
    Bind(wxEVT_MENU, &MainFrame::onQuickSaveSlot, this, ID_QUICK_SAVE_1, ID_QUICK_SAVE_4);
    Bind(wxEVT_MENU, &MainFrame::onQuickRecallSlot, this, ID_QUICK_RECALL_1, ID_QUICK_RECALL_4);
    Bind(wxEVT_MENU, &MainFrame::onAutoRestoreToggle, this, ID_MENU_AUTO_RESTORE);
    Bind(wxEVT_MENU, &MainFrame::onResetAllSettings, this, ID_STATE_RESET_ALL);
    Bind(wxEVT_MENU, &MainFrame::onImportTouchstone, this, ID_IMPORT_TOUCHSTONE);
    Bind(wxEVT_MENU, &MainFrame::onExportS1P, this, ID_EXPORT_S1P);
    Bind(wxEVT_MENU, &MainFrame::onExportS2P, this, ID_EXPORT_S2P);
    Bind(wxEVT_MENU, &MainFrame::onExportCsv, this, ID_EXPORT_CSV);
    Bind(wxEVT_MENU, &MainFrame::onExportPng, this, ID_EXPORT_PNG);
    Bind(wxEVT_MENU, &MainFrame::onExportSmithPng, this, ID_EXPORT_SMITH_PNG);
    Bind(wxEVT_MENU, &MainFrame::onExit, this, wxID_EXIT);

    Bind(wxEVT_MENU, &MainFrame::onCaptureCal, this, ID_CAL_OPEN, ID_CAL_THRU);
    Bind(wxEVT_MENU, &MainFrame::onResetCal, this, ID_CAL_RESET);
    Bind(wxEVT_MENU, &MainFrame::onApplyCalToggle, this, ID_CAL_APPLY);
    Bind(wxEVT_MENU, &MainFrame::onOpenCalKitTrlDialog, this, ID_CAL_KIT_TRL);
    Bind(wxEVT_MENU, &MainFrame::onSaveCalFile, this, ID_CAL_SAVE);
    Bind(wxEVT_MENU, &MainFrame::onLoadCalFile, this, ID_CAL_LOAD_FILE);
    Bind(wxEVT_MENU, &MainFrame::onSaveCalStateOnly, this, ID_CAL_SAVE_ALL_CH);
    Bind(wxEVT_MENU, &MainFrame::onRecallCalStateOnly, this, ID_CAL_LOAD_ALL_CH);

    Bind(wxEVT_MENU, &MainFrame::onSelectChannelMenu, this, ID_MENU_CH1, ID_MENU_CH4);
    Bind(wxEVT_MENU, &MainFrame::onAltSweepToggle, this, ID_MENU_ALT_SWEEP);
    Bind(wxEVT_MENU, &MainFrame::onAltTargetToggle, this, ID_MENU_ALT_TGT_1, ID_MENU_ALT_TGT_4);
    Bind(wxEVT_MENU, &MainFrame::onCopyChannelMenuItem, this, ID_CHAN_COPY_WITH_CAL_1, ID_CHAN_COPY_NO_CAL_4);
    Bind(wxEVT_MENU, &MainFrame::onResetChannelCmd, this, ID_MENU_CHAN_RESET);

    Bind(wxEVT_MENU, &MainFrame::onLanguageSelect, this, ID_LANG_JA);
    Bind(wxEVT_MENU, &MainFrame::onLanguageSelect, this, ID_LANG_EN);
    Bind(wxEVT_MENU, &MainFrame::onOpenReferenceManual, this, ID_HELP_MANUAL);
    Bind(wxEVT_MENU, &MainFrame::onOpenCalibrationGuide, this, ID_HELP_CAL_GUIDE);
    Bind(wxEVT_MENU, &MainFrame::onAbout, this, wxID_ABOUT);
}

void MainFrame::rebuildChannelCopyMenu() {
    if (!chanCopySubMenu_) return;
    while (chanCopySubMenu_->GetMenuItemCount() > 0) {
        wxMenuItem* it = chanCopySubMenu_->FindItemByPosition(0);
        if (!it) break;
        chanCopySubMenu_->Destroy(it);
    }
    for (int i = 0; i < kMaxChannels; ++i) {
        wxString chName = wxString::Format(wxT("Ch%d"), i + 1);
        wxMenuItem* itemCal = chanCopySubMenu_->Append(
            ID_CHAN_COPY_WITH_CAL_1 + i,
            wxString::Format(tr(StrId::MenuCopyWithCalFmt), chName));
        itemCal->Enable(i != activeChannel_);
    }
    chanCopySubMenu_->AppendSeparator();
    for (int i = 0; i < kMaxChannels; ++i) {
        wxString chName = wxString::Format(wxT("Ch%d"), i + 1);
        wxMenuItem* itemNoCal = chanCopySubMenu_->Append(
            ID_CHAN_COPY_NO_CAL_1 + i,
            wxString::Format(tr(StrId::MenuCopyNoCalFmt), chName));
        itemNoCal->Enable(i != activeChannel_);
    }
}

void MainFrame::rebuildQuickSlotsMenu() {
    if (!quickSlotsMenu_) return;
    while (quickSlotsMenu_->GetMenuItemCount() > 0) {
        wxMenuItem* it = quickSlotsMenu_->FindItemByPosition(0);
        if (!it) break;
        quickSlotsMenu_->Destroy(it);
    }
    const bool busy = workerRunning_.load();
    for (int i = 0; i < kQuickStateSlots; ++i) {
        quickSlotsMenu_->Append(
            ID_QUICK_SAVE_1 + i,
            wxString::Format(tr(StrId::MenuQuickSaveFmt), i + 1));
    }
    quickSlotsMenu_->AppendSeparator();
    for (int i = 0; i < kQuickStateSlots; ++i) {
        std::string brief;
        if (!smokeTestMode_) {
            brief = summarizeStateFileBrief(defaultQuickSlotPathUtf8(i + 1));
        }
        const bool hasSlot = !brief.empty();
        wxString desc = hasSlot ? wxString::FromUTF8(brief.c_str()) : tr(StrId::QuickSlotEmpty);
        wxMenuItem* item = quickSlotsMenu_->Append(
            ID_QUICK_RECALL_1 + i,
            wxString::Format(tr(StrId::MenuQuickRecallFmt), i + 1, desc));
        item->Enable(hasSlot && !busy);
    }
}

void MainFrame::createLayout() {
    auto* rootPanel = new wxPanel(this);
    auto* rootSizer = new wxBoxSizer(wxHORIZONTAL);

    leftPanel_ = createLeftControlPanel(rootPanel);
    rootSizer->Add(leftPanel_, 0, wxEXPAND | wxALL, FromDIP(6));

    notebook_ = new wxNotebook(rootPanel, wxID_ANY);
    notebook_->AddPage(createVnaTab(notebook_), wxT("VNA"));
    notebook_->AddPage(createImpedanceTab(notebook_), wxT("LCR"));
    notebook_->AddPage(createTdrTab(notebook_), wxT("TDR"));
    notebook_->AddPage(createTableTab(notebook_), wxT("Table"));
    rootSizer->Add(notebook_, 1, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, FromDIP(6));

    rootPanel->SetSizer(rootSizer);
    updateLeftPanelLayout();
}

wxScrolledWindow* MainFrame::createLeftControlPanel(wxWindow* parent) {
    auto* scroll = new wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
    scroll->SetScrollRate(0, 12);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    // 1. Connection Box
    connBox_ = new wxStaticBoxSizer(wxVERTICAL, scroll, wxT("Connection"));
    auto* portRow = new wxBoxSizer(wxHORIZONTAL);
    lblPort_ = new wxStaticText(scroll, wxID_ANY, wxT("Port:"));
    portChoice_ = new wxChoice(scroll, wxID_ANY);
    portChoice_->SetMinSize(FromDIP(wxSize(120, -1)));
    btnRefresh_ = new wxButton(scroll, ID_BTN_REFRESH, wxT("Refresh"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    portRow->Add(lblPort_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    portRow->Add(portChoice_, 1, wxEXPAND | wxRIGHT, 4);
    portRow->Add(btnRefresh_, 0);
    connBox_->Add(portRow, 0, wxEXPAND | wxALL, 4);

    btnConnect_ = new wxButton(scroll, ID_BTN_CONNECT, wxT("Connect"));
    connBox_->Add(btnConnect_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    lblConnStatus_ = new wxStaticText(scroll, wxID_ANY, wxT("Disconnected"));
    lblConnStatus_->SetForegroundColour(wxColour(150, 40, 40));
    lblDevInfo_ = new wxStaticText(scroll, wxID_ANY, wxT(""));
    connBox_->Add(lblConnStatus_, 0, wxLEFT | wxRIGHT, 4);
    connBox_->Add(lblDevInfo_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
    vbox->Add(connBox_, 0, wxEXPAND | wxRIGHT | wxBOTTOM, FromDIP(6));

    // 2. Channel Box (4-Channel Selector & Alternate Sweep)
    chanBox_ = new wxStaticBoxSizer(wxVERTICAL, scroll, wxT("Channel"));
    auto* chBtnGrid = new wxGridSizer(1, kMaxChannels, 4, 4);
    for (int i = 0; i < kMaxChannels; ++i) {
        btnChan_[i] = new wxToggleButton(
            scroll,
            ID_BTN_CH1 + i,
            wxString::Format(wxT("Ch%d"), i + 1),
            wxDefaultPosition,
            wxDefaultSize,
            wxBU_EXACTFIT);
        btnChan_[i]->SetValue(i == 0);
        chBtnGrid->Add(btnChan_[i], 1, wxEXPAND);
    }
    chanBox_->Add(chBtnGrid, 0, wxEXPAND | wxALL, 4);

    auto* altRow = new wxBoxSizer(wxHORIZONTAL);
    chkAltSweep_ = new wxCheckBox(scroll, ID_CHK_ALT_SWEEP, wxT("Alt Sweep:"));
    chkAltSweep_->SetValue(false);
    altRow->Add(chkAltSweep_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    for (int i = 0; i < kMaxChannels; ++i) {
        chkChanSweep_[i] = new wxCheckBox(scroll, ID_CHK_ALT_CH1 + i, wxString::Format(wxT("%d"), i + 1));
        chkChanSweep_[i]->SetValue(channels_[i].core.sweepEnabled);
        chkChanSweep_[i]->Enable(false);
        altRow->Add(chkChanSweep_[i], 0, wxALIGN_CENTER_VERTICAL | (i + 1 < kMaxChannels ? wxRIGHT : 0), 5);
    }
    chanBox_->Add(altRow, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);

    auto* chanActGrid = new wxGridSizer(1, 2, 4, 4);
    btnCopyChan_ = new wxButton(scroll, ID_BTN_COPY_CHAN, wxT("Copy Ch..."), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnResetChan_ = new wxButton(scroll, ID_BTN_RESET_CHAN, wxT("Reset Ch"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    chanActGrid->Add(btnCopyChan_, 1, wxEXPAND);
    chanActGrid->Add(btnResetChan_, 1, wxEXPAND);
    chanBox_->Add(chanActGrid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    lblChanSummary_ = new wxStaticText(scroll, wxID_ANY, wxT("Ch1"), wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
    lblChanSummary_->SetForegroundColour(wxColour(45, 65, 95));
    chanBox_->Add(lblChanSummary_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    vbox->Add(chanBox_, 0, wxEXPAND | wxRIGHT | wxBOTTOM, FromDIP(6));

    // 3. Sweep Box
    sweepBox_ = new wxStaticBoxSizer(wxVERTICAL, scroll, wxT("Sweep"));
    auto* grid = new wxFlexGridSizer(2, 4, 6);
    grid->AddGrowableCol(1, 1);

    lblStart_ = new wxStaticText(scroll, wxID_ANY, wxT("Start (MHz):"));
    txtStartMHz_ = new wxTextCtrl(scroll, wxID_ANY, wxT("1.0"));
    lblStop_ = new wxStaticText(scroll, wxID_ANY, wxT("Stop (MHz):"));
    txtStopMHz_ = new wxTextCtrl(scroll, wxID_ANY, wxT("150.0"));
    lblCenter_ = new wxStaticText(scroll, wxID_ANY, wxT("Center (MHz):"));
    txtCenterMHz_ = new wxTextCtrl(scroll, wxID_ANY, wxT("75.5"));
    lblSpan_ = new wxStaticText(scroll, wxID_ANY, wxT("Span (MHz):"));
    txtSpanMHz_ = new wxTextCtrl(scroll, wxID_ANY, wxT("149.0"));
    lblPoints_ = new wxStaticText(scroll, wxID_ANY, wxT("Points:"));
    txtPoints_ = new wxTextCtrl(scroll, wxID_ANY, wxT("201"));
    lblAvg_ = new wxStaticText(scroll, wxID_ANY, wxT("Averages:"));
    txtAvg_ = new wxTextCtrl(scroll, wxID_ANY, wxT("1"));
    lblIfbw_ = new wxStaticText(scroll, wxID_ANY, wxT("IFBW:"));
    ifbwChoice_ = new wxChoice(scroll, wxID_ANY);
    ifbwChoice_->SetMinSize(FromDIP(wxSize(90, -1)));
    lblSweepSpacing_ = new wxStaticText(scroll, wxID_ANY, wxT("Spacing:"));
    sweepSpacingChoice_ = new wxChoice(scroll, ID_SWEEP_SPACING);
    sweepSpacingChoice_->SetMinSize(FromDIP(wxSize(90, -1)));

    grid->Add(lblStart_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(txtStartMHz_, 1, wxEXPAND);
    grid->Add(lblStop_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(txtStopMHz_, 1, wxEXPAND);
    grid->Add(lblCenter_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(txtCenterMHz_, 1, wxEXPAND);
    grid->Add(lblSpan_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(txtSpanMHz_, 1, wxEXPAND);
    grid->Add(lblPoints_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(txtPoints_, 1, wxEXPAND);
    grid->Add(lblAvg_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(txtAvg_, 1, wxEXPAND);
    grid->Add(lblIfbw_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(ifbwChoice_, 1, wxEXPAND);
    grid->Add(lblSweepSpacing_, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(sweepSpacingChoice_, 1, wxEXPAND);
    sweepBox_->Add(grid, 0, wxEXPAND | wxALL, 4);

    auto* sweepBtnGrid = new wxGridSizer(1, 3, 4, 4);
    btnSingle_ = new wxButton(scroll, ID_BTN_SINGLE, wxT("Single"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnCont_ = new wxButton(scroll, ID_BTN_CONT, wxT("Cont"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnStop_ = new wxButton(scroll, ID_BTN_STOP, wxT("Stop"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnStop_->Enable(false);
    sweepBtnGrid->Add(btnSingle_, 1, wxEXPAND);
    sweepBtnGrid->Add(btnCont_, 1, wxEXPAND);
    sweepBtnGrid->Add(btnStop_, 1, wxEXPAND);
    sweepBox_->Add(sweepBtnGrid, 0, wxEXPAND | wxALL, 4);

    auto* refGrid = new wxGridSizer(1, 2, 4, 4);
    btnStoreRef_ = new wxButton(scroll, ID_BTN_STORE_REF, wxT("Store Ref"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnClearRef_ = new wxButton(scroll, ID_BTN_CLEAR_REF, wxT("Clear Ref"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    refGrid->Add(btnStoreRef_, 1, wxEXPAND);
    refGrid->Add(btnClearRef_, 1, wxEXPAND);
    sweepBox_->Add(refGrid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    vbox->Add(sweepBox_, 0, wxEXPAND | wxRIGHT | wxBOTTOM, FromDIP(6));

    // 4. Calibration Box
    calBox_ = new wxStaticBoxSizer(wxVERTICAL, scroll, wxT("Calibration"));
    auto* calBtnGrid = new wxGridSizer(2, 3, 4, 4);
    btnCalOpen_ = new wxButton(scroll, ID_CAL_OPEN, wxT("Open"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnCalShort_ = new wxButton(scroll, ID_CAL_SHORT, wxT("Short"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnCalLoad_ = new wxButton(scroll, ID_CAL_LOAD, wxT("Load"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnCalIso_ = new wxButton(scroll, ID_CAL_ISO, wxT("Iso"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnCalThru_ = new wxButton(scroll, ID_CAL_THRU, wxT("Thru"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    btnCalReset_ = new wxButton(scroll, ID_CAL_RESET, wxT("Reset"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    calBtnGrid->Add(btnCalOpen_, 1, wxEXPAND);
    calBtnGrid->Add(btnCalShort_, 1, wxEXPAND);
    calBtnGrid->Add(btnCalLoad_, 1, wxEXPAND);
    calBtnGrid->Add(btnCalIso_, 1, wxEXPAND);
    calBtnGrid->Add(btnCalThru_, 1, wxEXPAND);
    calBtnGrid->Add(btnCalReset_, 1, wxEXPAND);
    calBox_->Add(calBtnGrid, 0, wxEXPAND | wxALL, 4);

    btnCalKitTrl_ = new wxButton(scroll, ID_CAL_KIT_TRL, wxT("Cal Kit / TRL..."), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    calBox_->Add(btnCalKitTrl_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    chkApplyCal_ = new wxCheckBox(scroll, ID_CHK_APPLY_CAL, wxT("Apply Cal"));
    chkApplyCal_->SetValue(true);
    calBox_->Add(chkApplyCal_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);

    auto* calParamGrid = new wxFlexGridSizer(2, 4, 6);
    calParamGrid->AddGrowableCol(1, 1);
    lblPortExt_ = new wxStaticText(scroll, wxID_ANY, wxT("Port Ext (ps):"));
    txtPortExtPs_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0.0"));
    lblZ0_ = new wxStaticText(scroll, wxID_ANY, wxT("Ref Z0 (Ohm):"));
    txtZ0_ = new wxTextCtrl(scroll, wxID_ANY, wxT("50.0"));
    calParamGrid->Add(lblPortExt_, 0, wxALIGN_CENTER_VERTICAL);
    calParamGrid->Add(txtPortExtPs_, 1, wxEXPAND);
    calParamGrid->Add(lblZ0_, 0, wxALIGN_CENTER_VERTICAL);
    calParamGrid->Add(txtZ0_, 1, wxEXPAND);
    calBox_->Add(calParamGrid, 0, wxEXPAND | wxALL, 4);

    lblCalStatus_ = new wxStaticText(scroll, wxID_ANY, wxT("Uncalibrated"));
    calBox_->Add(lblCalStatus_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
    vbox->Add(calBox_, 0, wxEXPAND | wxRIGHT | wxBOTTOM, FromDIP(6));

    scroll->SetSizer(vbox);
    scroll->FitInside();

    // Events
    Bind(wxEVT_TOGGLEBUTTON, &MainFrame::onSelectChannelBtn, this, ID_BTN_CH1, ID_BTN_CH4);
    Bind(wxEVT_CHECKBOX, &MainFrame::onAltSweepToggle, this, ID_CHK_ALT_SWEEP);
    Bind(wxEVT_CHECKBOX, &MainFrame::onAltTargetToggle, this, ID_CHK_ALT_CH1, ID_CHK_ALT_CH4);
    Bind(wxEVT_BUTTON, &MainFrame::onCopyChannelBtn, this, ID_BTN_COPY_CHAN);
    Bind(wxEVT_BUTTON, &MainFrame::onResetChannelCmd, this, ID_BTN_RESET_CHAN);

    Bind(wxEVT_BUTTON, &MainFrame::onRefreshPorts, this, ID_BTN_REFRESH);
    Bind(wxEVT_BUTTON, &MainFrame::onConnectClick, this, ID_BTN_CONNECT);
    Bind(wxEVT_BUTTON, &MainFrame::onSingleSweep, this, ID_BTN_SINGLE);
    Bind(wxEVT_BUTTON, &MainFrame::onContSweep, this, ID_BTN_CONT);
    Bind(wxEVT_BUTTON, &MainFrame::onStopSweep, this, ID_BTN_STOP);
    Bind(wxEVT_BUTTON, &MainFrame::onStoreRef, this, ID_BTN_STORE_REF);
    Bind(wxEVT_BUTTON, &MainFrame::onClearRef, this, ID_BTN_CLEAR_REF);

    Bind(wxEVT_BUTTON, &MainFrame::onCaptureCal, this, ID_CAL_OPEN, ID_CAL_THRU);
    Bind(wxEVT_BUTTON, &MainFrame::onResetCal, this, ID_CAL_RESET);
    Bind(wxEVT_BUTTON, &MainFrame::onOpenCalKitTrlDialog, this, ID_CAL_KIT_TRL);
    Bind(wxEVT_CHECKBOX, &MainFrame::onApplyCalToggle, this, ID_CHK_APPLY_CAL);

    txtStartMHz_->Bind(wxEVT_KILL_FOCUS, &MainFrame::onStartStopKillFocus, this);
    txtStopMHz_->Bind(wxEVT_KILL_FOCUS, &MainFrame::onStartStopKillFocus, this);
    txtCenterMHz_->Bind(wxEVT_KILL_FOCUS, &MainFrame::onCenterSpanKillFocus, this);
    txtSpanMHz_->Bind(wxEVT_KILL_FOCUS, &MainFrame::onCenterSpanKillFocus, this);
    txtStartMHz_->Bind(wxEVT_TEXT, &MainFrame::onSweepFieldTextChanged, this);
    txtStopMHz_->Bind(wxEVT_TEXT, &MainFrame::onSweepFieldTextChanged, this);
    txtPoints_->Bind(wxEVT_TEXT, &MainFrame::onSweepFieldTextChanged, this);
    txtAvg_->Bind(wxEVT_TEXT, &MainFrame::onSweepFieldTextChanged, this);
    ifbwChoice_->Bind(wxEVT_CHOICE, &MainFrame::onIfbwChoiceChanged, this);
    sweepSpacingChoice_->Bind(wxEVT_CHOICE, &MainFrame::onSweepSpacingChanged, this);
    txtPortExtPs_->Bind(wxEVT_TEXT, &MainFrame::onCalParamChanged, this);
    txtZ0_->Bind(wxEVT_TEXT, &MainFrame::onCalParamChanged, this);

    return scroll;
}

wxWindow* MainFrame::createVnaTab(wxWindow* parent) {
    auto* panel = new wxPanel(parent);
    vnaTabSizer_ = new wxBoxSizer(wxVERTICAL);

    auto* bar = new wxWrapSizer(wxHORIZONTAL);
    lblVnaFormat_ = new wxStaticText(panel, wxID_ANY, wxT("Format:"));
    vnaFormatChoice_ = new wxChoice(panel, ID_VNA_FORMAT);
    lblChView_ = new wxStaticText(panel, wxID_ANY, wxT("Ch View:"));
    chViewChoice_ = new wxChoice(panel, ID_VNA_CH_VIEW);
    chkVnaLogX_ = new wxCheckBox(panel, ID_VNA_CHK_LOG_X, wxT("Log X"));
    chkVnaLogX_->SetValue(false);
    chkShowS11_ = new wxCheckBox(panel, ID_VNA_CHK_S11, wxT("S11"));
    chkShowS11_->SetValue(true);
    chkShowS21_ = new wxCheckBox(panel, ID_VNA_CHK_S21, wxT("S21"));
    chkShowS21_->SetValue(true);
    chkShowRef_ = new wxCheckBox(panel, ID_VNA_CHK_REF, wxT("Ref"));
    chkShowRef_->SetValue(true);
    chkShowUngated_ = new wxCheckBox(panel, ID_VNA_CHK_UNGATED, wxT("Ungated"));
    chkShowUngated_->SetValue(true);
    btnAutoScale_ = new wxButton(panel, ID_VNA_AUTOSCALE, wxT("Auto Scale"));

    bar->Add(lblVnaFormat_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(vnaFormatChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    bar->Add(lblChView_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(chViewChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    bar->Add(chkVnaLogX_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    bar->Add(chkShowS11_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    bar->Add(chkShowS21_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    bar->Add(chkShowRef_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    bar->Add(chkShowUngated_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    addYRangeControls(
        panel, bar,
        ID_VNA_CHK_AUTO_Y, ID_VNA_Y_MIN, ID_VNA_Y_MAX,
        wxT("Auto Y"), wxT("Y Min:"), wxT("Y Max:"),
        chkVnaAutoY_, lblVnaYMin_, txtVnaYMin_, lblVnaYMax_, txtVnaYMax_,
        FromDIP(wxSize(62, -1)));
    bar->Add(btnAutoScale_, 0, wxALIGN_CENTER_VERTICAL);
    vnaTabSizer_->Add(bar, 0, wxEXPAND | wxALL, 6);

    vnaSplitter_ = new wxSplitterWindow(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE);
    vnaSplitter_->SetMinimumPaneSize(FromDIP(220));
    vnaSplitter_->SetSashGravity(0.6);

    vnaPlot_ = new XYPlotPanel(vnaSplitter_);
    smithPlot_ = new SmithChartPanel(vnaSplitter_);
    vnaSplitter_->SplitVertically(vnaPlot_, smithPlot_, FromDIP(540));
    vnaTabSizer_->Add(vnaSplitter_, 1, wxEXPAND);

    // Multi-channel Split Grid container (hidden unless MultiChViewMode::SplitGrid is active)
    vnaSplitGridPanel_ = new wxPanel(panel);
    vnaSplitGridSizer_ = new wxGridSizer(2, 1, FromDIP(4), FromDIP(4));
    for (int i = 0; i < kMaxChannels; ++i) {
        splitChPlots_[i] = new XYPlotPanel(vnaSplitGridPanel_);
        const int chIdx = i;
        splitChPlots_[i]->setActivatedCallback([this, chIdx]() {
            if (activeChannel_ != chIdx) {
                switchActiveChannel(chIdx);
            }
        });
        splitChPlots_[i]->setMarkerCallback([this, chIdx](int, double xMHz) {
            channels_[chIdx].vnaMarkers.markers = splitChPlots_[chIdx]->markers();
            channels_[chIdx].vnaMarkers.activeIdx = splitChPlots_[chIdx]->activeMarkerIndex();
            if (chIdx == activeChannel_) {
                vnaPlot_->setMarkersState(
                    channels_[chIdx].vnaMarkers.markers,
                    channels_[chIdx].vnaMarkers.activeIdx);
                const auto& sw = channels_[chIdx].core.currentSweep;
                if (!sw.empty()) {
                    double targetHz = xMHz * 1e6;
                    auto it = std::lower_bound(sw.freqHz.begin(), sw.freqHz.end(), targetHz);
                    int idx = static_cast<int>(it - sw.freqHz.begin());
                    if (idx >= static_cast<int>(sw.size())) idx = static_cast<int>(sw.size()) - 1;
                    smithPlot_->setMarkerIndex(idx);
                    channels_[chIdx].smithMarkerIdx = idx;
                    updateLcrReadout(xMHz);
                }
            }
        });
        if (i < 2) {
            vnaSplitGridSizer_->Add(splitChPlots_[i], 1, wxEXPAND);
        } else {
            splitChPlots_[i]->Hide();
        }
    }
    vnaSplitGridPanel_->SetSizer(vnaSplitGridSizer_);
    vnaSplitGridPanel_->Hide();
    vnaTabSizer_->Add(vnaSplitGridPanel_, 1, wxEXPAND);

    panel->SetSizer(vnaTabSizer_);

    Bind(wxEVT_CHOICE, &MainFrame::onVnaFormatChanged, this, ID_VNA_FORMAT);
    Bind(wxEVT_CHOICE, &MainFrame::onMultiChViewChanged, this, ID_VNA_CH_VIEW);
    Bind(wxEVT_CHECKBOX, &MainFrame::onVnaDisplayChanged, this, ID_VNA_CHK_LOG_X, ID_VNA_CHK_UNGATED);
    Bind(wxEVT_CHECKBOX, &MainFrame::onVnaScaleChanged, this, ID_VNA_CHK_AUTO_Y);
    Bind(wxEVT_TEXT, &MainFrame::onVnaScaleChanged, this, ID_VNA_Y_MIN, ID_VNA_Y_MAX);
    Bind(wxEVT_BUTTON, &MainFrame::onAutoScaleVna, this, ID_VNA_AUTOSCALE);

    vnaPlot_->setMarkerCallback([this](int, double xMHz) {
        activeCh().vnaMarkers.markers = vnaPlot_->markers();
        activeCh().vnaMarkers.activeIdx = vnaPlot_->activeMarkerIndex();
        const auto& sw = activeCore().currentSweep;
        if (!sw.empty()) {
            double targetHz = xMHz * 1e6;
            auto it = std::lower_bound(sw.freqHz.begin(), sw.freqHz.end(), targetHz);
            int idx = static_cast<int>(it - sw.freqHz.begin());
            if (idx >= static_cast<int>(sw.size())) idx = static_cast<int>(sw.size()) - 1;
            smithPlot_->setMarkerIndex(idx);
            activeCh().smithMarkerIdx = idx;
            updateLcrReadout(xMHz);
        }
    });
    smithPlot_->setMarkerCallback([this](int idx) {
        const auto& sw = activeCore().currentSweep;
        if (idx >= 0 && idx < static_cast<int>(sw.size())) {
            activeCh().smithMarkerIdx = idx;
            double xMHz = sw.freqHz[idx] / 1e6;
            vnaPlot_->setMarkerX(0, xMHz);
            impPlot_->setMarkerX(0, xMHz);
            activeCh().vnaMarkers.markers = vnaPlot_->markers();
            activeCh().impMarkers.markers = impPlot_->markers();
            updateLcrReadout(xMHz);
        }
    });

    return panel;
}

wxWindow* MainFrame::createImpedanceTab(wxWindow* parent) {
    auto* panel = new wxPanel(parent);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    auto* bar = new wxWrapSizer(wxHORIZONTAL);
    lblImpMethod_ = new wxStaticText(panel, wxID_ANY, wxT("Method:"));
    impMethodChoice_ = new wxChoice(panel, ID_IMP_METHOD);
    lblImpModel_ = new wxStaticText(panel, wxID_ANY, wxT("Model:"));
    impModelChoice_ = new wxChoice(panel, ID_IMP_MODEL);
    lblImpPlotMode_ = new wxStaticText(panel, wxID_ANY, wxT("Plot:"));
    impPlotModeChoice_ = new wxChoice(panel, ID_IMP_PLOT_MODE);
    chkImpLogX_ = new wxCheckBox(panel, ID_IMP_CHK_LOG_X, wxT("Log X"));
    chkImpLogX_->SetValue(true);

    bar->Add(lblImpMethod_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(impMethodChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    bar->Add(lblImpModel_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(impModelChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    bar->Add(lblImpPlotMode_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(impPlotModeChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    bar->Add(chkImpLogX_, 0, wxALIGN_CENTER_VERTICAL);
    vbox->Add(bar, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);

    auto* scaleBar = new wxWrapSizer(wxHORIZONTAL);
    addYRangeControls(
        panel, scaleBar,
        ID_IMP_CHK_AUTO_Y1, ID_IMP_Y1_MIN, ID_IMP_Y1_MAX,
        wxT("Auto Y1"), wxT("Y1 Min:"), wxT("Y1 Max:"),
        chkImpAutoY1_, lblImpY1Min_, txtImpY1Min_, lblImpY1Max_, txtImpY1Max_,
        FromDIP(wxSize(62, -1)));
    addYRangeControls(
        panel, scaleBar,
        ID_IMP_CHK_AUTO_Y2, ID_IMP_Y2_MIN, ID_IMP_Y2_MAX,
        wxT("Auto Y2"), wxT("Y2 Min:"), wxT("Y2 Max:"),
        chkImpAutoY2_, lblImpY2Min_, txtImpY2Min_, lblImpY2Max_, txtImpY2Max_,
        FromDIP(wxSize(62, -1)));
    vbox->Add(scaleBar, 0, wxEXPAND | wxALL, 6);

    impPlot_ = new XYPlotPanel(panel);
    vbox->Add(impPlot_, 1, wxEXPAND | wxLEFT | wxRIGHT, 4);

    lcrBox_ = new wxStaticBoxSizer(wxVERTICAL, panel, wxT("Marker LCR Readout"));
    auto* grid = new wxFlexGridSizer(4, 6, 12);
    for (int col : {1, 3}) {
        grid->AddGrowableCol(col, 1);
    }

    wxFont valFont(10, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD);
    auto makePair = [&](wxStaticText*& lbl, wxStaticText*& val, const wxString& ltxt) {
        lbl = new wxStaticText(panel, wxID_ANY, ltxt);
        val = new wxStaticText(panel, wxID_ANY, wxT("---"));
        val->SetFont(valFont);
        grid->Add(lbl, 0, wxALIGN_CENTER_VERTICAL);
        grid->Add(val, 1, wxALIGN_CENTER_VERTICAL);
    };

    makePair(lblLcrFreq_, valLcrFreq_, wxT("Freq:"));
    makePair(lblLcrZ_, valLcrZ_, wxT("|Z| / Theta:"));
    makePair(lblLcrR_, valLcrR_, wxT("Rs / Rp:"));
    makePair(lblLcrX_, valLcrX_, wxT("Xs / Xp:"));
    makePair(lblLcrL_, valLcrL_, wxT("Ls / Lp:"));
    makePair(lblLcrC_, valLcrC_, wxT("Cs / Cp:"));
    makePair(lblLcrQD_, valLcrQD_, wxT("Q / D:"));
    makePair(lblLcrSrf_, valLcrSrf_, wxT("SRF:"));

    lcrBox_->Add(grid, 0, wxEXPAND | wxALL, 6);
    vbox->Add(lcrBox_, 0, wxEXPAND | wxALL, 6);

    panel->SetSizer(vbox);

    Bind(wxEVT_CHOICE, &MainFrame::onImpedanceChanged, this, ID_IMP_METHOD, ID_IMP_PLOT_MODE);
    Bind(wxEVT_CHECKBOX, &MainFrame::onImpedanceChanged, this, ID_IMP_CHK_LOG_X);
    Bind(wxEVT_CHECKBOX, &MainFrame::onImpScaleChanged, this, ID_IMP_CHK_AUTO_Y1);
    Bind(wxEVT_CHECKBOX, &MainFrame::onImpScaleChanged, this, ID_IMP_CHK_AUTO_Y2);
    Bind(wxEVT_TEXT, &MainFrame::onImpScaleChanged, this, ID_IMP_Y1_MIN, ID_IMP_Y1_MAX);
    Bind(wxEVT_TEXT, &MainFrame::onImpScaleChanged, this, ID_IMP_Y2_MIN, ID_IMP_Y2_MAX);
    impPlot_->setMarkerCallback([this](int, double xMHz) {
        activeCh().impMarkers.markers = impPlot_->markers();
        activeCh().impMarkers.activeIdx = impPlot_->activeMarkerIndex();
        updateLcrReadout(xMHz);
    });

    return panel;
}

wxWindow* MainFrame::createTdrTab(wxWindow* parent) {
    auto* panel = new wxPanel(parent);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    auto* bar = new wxWrapSizer(wxHORIZONTAL);
    lblTdrVf_ = new wxStaticText(panel, wxID_ANY, wxT("VF:"));
    txtTdrVf_ = new wxTextCtrl(panel, ID_TDR_VF, wxT("0.66"), wxDefaultPosition, FromDIP(wxSize(70, -1)));
    lblTdrWin_ = new wxStaticText(panel, wxID_ANY, wxT("Window:"));
    tdrWinChoice_ = new wxChoice(panel, ID_TDR_WIN);
    lblTdrMode_ = new wxStaticText(panel, wxID_ANY, wxT("Mode:"));
    tdrModeChoice_ = new wxChoice(panel, ID_TDR_MODE);
    lblTdrPeak_ = new wxStaticText(panel, wxID_ANY, wxT("Peak:"));
    valTdrPeak_ = new wxStaticText(panel, wxID_ANY, wxT("---"));
    wxFont boldFont(10, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD);
    valTdrPeak_->SetFont(boldFont);

    bar->Add(lblTdrVf_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(txtTdrVf_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    bar->Add(lblTdrWin_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(tdrWinChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    bar->Add(lblTdrMode_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(tdrModeChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
    addYRangeControls(
        panel, bar,
        ID_TDR_CHK_AUTO_Y, ID_TDR_Y_MIN, ID_TDR_Y_MAX,
        wxT("Auto Y"), wxT("Y Min:"), wxT("Y Max:"),
        chkTdrAutoY_, lblTdrYMin_, txtTdrYMin_, lblTdrYMax_, txtTdrYMax_,
        FromDIP(wxSize(62, -1)));
    bar->Add(lblTdrPeak_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(valTdrPeak_, 0, wxALIGN_CENTER_VERTICAL);
    vbox->Add(bar, 0, wxEXPAND | wxALL, 6);

    gateBox_ = new wxStaticBoxSizer(wxVERTICAL, panel, wxT("Time Domain Gating"));
    auto* gateWrap = new wxWrapSizer(wxHORIZONTAL);

    chkGateEnable_ = new wxCheckBox(panel, ID_GATE_ENABLE, wxT("Gate ON"));
    lblGateMode_ = new wxStaticText(panel, wxID_ANY, wxT("Mode:"));
    gateModeChoice_ = new wxChoice(panel, ID_GATE_MODE);
    lblGateShape_ = new wxStaticText(panel, wxID_ANY, wxT("Shape:"));
    gateShapeChoice_ = new wxChoice(panel, ID_GATE_SHAPE);
    lblGateTarget_ = new wxStaticText(panel, wxID_ANY, wxT("Target:"));
    gateTargetChoice_ = new wxChoice(panel, ID_GATE_TARGET);
    lblGateUnit_ = new wxStaticText(panel, wxID_ANY, wxT("Unit:"));
    gateUnitChoice_ = new wxChoice(panel, ID_GATE_UNIT);
    lblGateStart_ = new wxStaticText(panel, wxID_ANY, wxT("Start:"));
    txtGateStart_ = new wxTextCtrl(panel, ID_GATE_START, wxT("0.0"), wxDefaultPosition, FromDIP(wxSize(68, -1)));
    lblGateStop_ = new wxStaticText(panel, wxID_ANY, wxT("Stop:"));
    txtGateStop_ = new wxTextCtrl(panel, ID_GATE_STOP, wxT("2.0"), wxDefaultPosition, FromDIP(wxSize(68, -1)));
    chkGateEdgeNorm_ = new wxCheckBox(panel, ID_GATE_EDGE_NORM, wxT("Edge Norm"));
    chkGateEdgeNorm_->SetValue(true);
    btnGateToPeak_ = new wxButton(panel, ID_GATE_TO_PEAK, wxT("Set to Peak"));

    gateWrap->Add(chkGateEnable_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 8);
    gateWrap->Add(lblGateMode_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4);
    gateWrap->Add(gateModeChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 8);
    gateWrap->Add(lblGateShape_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4);
    gateWrap->Add(gateShapeChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 8);
    gateWrap->Add(lblGateTarget_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4);
    gateWrap->Add(gateTargetChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 8);
    gateWrap->Add(lblGateUnit_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4);
    gateWrap->Add(gateUnitChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 8);
    gateWrap->Add(lblGateStart_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4);
    gateWrap->Add(txtGateStart_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 8);
    gateWrap->Add(lblGateStop_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 4);
    gateWrap->Add(txtGateStop_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 8);
    gateWrap->Add(chkGateEdgeNorm_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT | wxBOTTOM, 8);
    gateWrap->Add(btnGateToPeak_, 0, wxALIGN_CENTER_VERTICAL | wxBOTTOM, 8);
    gateBox_->Add(gateWrap, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4);

    lblGateHint_ = new wxStaticText(panel, wxID_ANY, wxT("Drag gate handles"));
    lblGateHint_->SetForegroundColour(wxColour(65, 85, 110));
    gateBox_->Add(lblGateHint_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
    vbox->Add(gateBox_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    tdrPlot_ = new XYPlotPanel(panel);
    vbox->Add(tdrPlot_, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    panel->SetSizer(vbox);

    Bind(wxEVT_TEXT, &MainFrame::onTdrChanged, this, ID_TDR_VF);
    Bind(wxEVT_CHOICE, &MainFrame::onTdrChanged, this, ID_TDR_WIN, ID_TDR_MODE);
    Bind(wxEVT_CHECKBOX, &MainFrame::onTdrScaleChanged, this, ID_TDR_CHK_AUTO_Y);
    Bind(wxEVT_TEXT, &MainFrame::onTdrScaleChanged, this, ID_TDR_Y_MIN, ID_TDR_Y_MAX);
    Bind(wxEVT_CHECKBOX, &MainFrame::onGateChanged, this, ID_GATE_ENABLE);
    Bind(wxEVT_CHECKBOX, &MainFrame::onGateChanged, this, ID_GATE_EDGE_NORM);
    Bind(wxEVT_CHOICE, &MainFrame::onGateChanged, this, ID_GATE_MODE, ID_GATE_TARGET);
    Bind(wxEVT_CHOICE, &MainFrame::onGateUnitChanged, this, ID_GATE_UNIT);
    Bind(wxEVT_TEXT, &MainFrame::onGateChanged, this, ID_GATE_START, ID_GATE_STOP);
    Bind(wxEVT_BUTTON, &MainFrame::onGateToPeak, this, ID_GATE_TO_PEAK);

    tdrPlot_->setMarkerCallback([this](int, double) {
        activeCh().tdrMarkers.markers = tdrPlot_->markers();
        activeCh().tdrMarkers.activeIdx = tdrPlot_->activeMarkerIndex();
    });
    tdrPlot_->setHighlightBandCallbacks(
        [this](double xStart, double xStop) {
            activeCore().gateCfg.startValue = xStart;
            activeCore().gateCfg.stopValue = xStop;
            syncGateControlsFromConfig();
            recomputeAndRefreshViews(false);
        },
        [this](double xStart, double xStop) {
            activeCore().gateCfg.startValue = xStart;
            activeCore().gateCfg.stopValue = xStop;
            syncGateControlsFromConfig();
            recomputeAndRefreshViews(true);
        });

    return panel;
}

wxWindow* MainFrame::createTableTab(wxWindow* parent) {
    auto* panel = new wxPanel(parent);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    dataTable_ = new wxListCtrl(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_HRULES | wxLC_VRULES);
    const int widths[] = {48, 96, 84, 84, 72, 84, 84, 90, 84, 84, 84, 100, 72, 76};
    for (int i = 0; i < 14; ++i) {
        dataTable_->InsertColumn(i, wxT("Col"), wxLIST_FORMAT_RIGHT, widths[i]);
    }
    vbox->Add(dataTable_, 1, wxEXPAND | wxALL, 4);

    panel->SetSizer(vbox);
    return panel;
}

void MainFrame::applyLanguage(Lang lang) {
    I18n::setLang(lang);
    SetTitle(wxString::Format(wxT("%s %s [Ch%d]"), tr(StrId::AppTitle), wxString::FromUTF8(kAppVersionDisplay), activeChannel_ + 1));

    auto* mb = GetMenuBar();
    if (mb) {
        mb->SetMenuLabel(0, tr(StrId::MenuFile));
        mb->SetMenuLabel(1, tr(StrId::MenuCal));
        mb->SetMenuLabel(2, tr(StrId::MenuChannel));
        mb->SetMenuLabel(3, tr(StrId::MenuLanguage));
        mb->SetMenuLabel(4, tr(StrId::MenuHelp));

        auto setMenuText = [mb](int id, StrId s) {
            if (auto* item = mb->FindItem(id)) item->SetItemLabel(tr(s));
        };
        setMenuText(ID_STATE_SAVE, StrId::MenuSaveState);
        setMenuText(ID_STATE_RECALL, StrId::MenuRecallState);
        setMenuText(ID_STATE_SAVE_CAL_ONLY, StrId::MenuSaveCalStateOnly);
        setMenuText(ID_STATE_RECALL_CAL_ONLY, StrId::MenuRecallCalStateOnly);
        setMenuText(ID_STATE_SAVE_SETTINGS_ONLY, StrId::MenuSaveSettingsOnly);
        setMenuText(ID_MENU_AUTO_RESTORE, StrId::MenuAutoRestoreSession);
        setMenuText(ID_STATE_RESET_ALL, StrId::MenuResetAllSettings);
        if (fileMenu_) {
            for (wxMenuItem* item : fileMenu_->GetMenuItems()) {
                if (item->GetSubMenu() == quickSlotsMenu_) {
                    item->SetItemLabel(tr(StrId::MenuQuickSlots));
                }
            }
        }
        if (auto* ar = mb->FindItem(ID_MENU_AUTO_RESTORE)) ar->Check(autoRestoreSession_);
        rebuildQuickSlotsMenu();

        setMenuText(ID_IMPORT_TOUCHSTONE, StrId::MenuImportTouchstone);
        setMenuText(ID_EXPORT_S1P, StrId::MenuExportS1P);
        setMenuText(ID_EXPORT_S2P, StrId::MenuExportS2P);
        setMenuText(ID_EXPORT_CSV, StrId::MenuExportCsv);
        setMenuText(ID_EXPORT_PNG, StrId::MenuExportPlotPng);
        setMenuText(ID_EXPORT_SMITH_PNG, StrId::MenuExportSmithPng);
        setMenuText(wxID_EXIT, StrId::MenuExit);

        setMenuText(ID_CAL_OPEN, StrId::MenuCalOpen);
        setMenuText(ID_CAL_SHORT, StrId::MenuCalShort);
        setMenuText(ID_CAL_LOAD, StrId::MenuCalLoad);
        setMenuText(ID_CAL_ISO, StrId::MenuCalIso);
        setMenuText(ID_CAL_THRU, StrId::MenuCalThru);
        setMenuText(ID_CAL_APPLY, StrId::MenuCalApply);
        setMenuText(ID_CAL_RESET, StrId::MenuCalReset);
        setMenuText(ID_CAL_KIT_TRL, StrId::MenuCalKitTrl);
        setMenuText(ID_CAL_SAVE, StrId::MenuCalSave);
        setMenuText(ID_CAL_LOAD_FILE, StrId::MenuCalLoadFile);
        setMenuText(ID_CAL_SAVE_ALL_CH, StrId::MenuSaveCalStateOnly);
        setMenuText(ID_CAL_LOAD_ALL_CH, StrId::MenuRecallCalStateOnly);

        setMenuText(ID_MENU_CH1, StrId::MenuSelectCh1);
        setMenuText(ID_MENU_CH2, StrId::MenuSelectCh2);
        setMenuText(ID_MENU_CH3, StrId::MenuSelectCh3);
        setMenuText(ID_MENU_CH4, StrId::MenuSelectCh4);
        setMenuText(ID_MENU_ALT_SWEEP, StrId::MenuAltSweep);
        setMenuText(ID_MENU_CHAN_RESET, StrId::MenuResetChannel);
        if (chanMenu_) {
            for (wxMenuItem* item : chanMenu_->GetMenuItems()) {
                if (item->GetSubMenu() == chanAltTargetsMenu_) {
                    item->SetItemLabel(tr(StrId::MenuAltTargets));
                } else if (item->GetSubMenu() == chanCopySubMenu_) {
                    item->SetItemLabel(tr(StrId::MenuCopyChannel));
                }
            }
        }
        rebuildChannelCopyMenu();

        setMenuText(ID_LANG_JA, StrId::MenuLangJa);
        setMenuText(ID_LANG_EN, StrId::MenuLangEn);
        setMenuText(ID_HELP_MANUAL, StrId::MenuRefManual);
        setMenuText(ID_HELP_CAL_GUIDE, StrId::MenuCalGuide);
        setMenuText(wxID_ABOUT, StrId::MenuAbout);

        if (auto* ja = mb->FindItem(ID_LANG_JA)) ja->Check(lang == Lang::JA);
        if (auto* en = mb->FindItem(ID_LANG_EN)) en->Check(lang == Lang::EN);
    }

    connBox_->GetStaticBox()->SetLabel(tr(StrId::BoxConnection));
    lblPort_->SetLabel(tr(StrId::LblPort));
    btnRefresh_->SetLabel(tr(StrId::BtnRefresh));
    btnConnect_->SetLabel(device_.isConnected() ? tr(StrId::BtnDisconnect) : tr(StrId::BtnConnect));
    lblConnStatus_->SetLabel(device_.isConnected() ? tr(StrId::StatusConnected) : tr(StrId::StatusDisconnected));

    chanBox_->GetStaticBox()->SetLabel(tr(StrId::BoxChannel));
    chkAltSweep_->SetLabel(tr(StrId::ChkAltSweep));
    btnCopyChan_->SetLabel(tr(StrId::BtnCopyChannel));
    btnResetChan_->SetLabel(tr(StrId::BtnResetChannel));

    sweepBox_->GetStaticBox()->SetLabel(tr(StrId::BoxSweep));
    lblStart_->SetLabel(tr(StrId::LblStartMHz));
    lblStop_->SetLabel(tr(StrId::LblStopMHz));
    lblCenter_->SetLabel(tr(StrId::LblCenterMHz));
    lblSpan_->SetLabel(tr(StrId::LblSpanMHz));
    lblPoints_->SetLabel(tr(StrId::LblPoints));
    lblAvg_->SetLabel(tr(StrId::LblAverages));
    lblIfbw_->SetLabel(tr(StrId::LblIfbw));
    setChoiceItemsKeepingSelection(ifbwChoice_, {
        tr(StrId::IfbwAuto),
        wxT("4000 Hz"),
        wxT("2000 Hz"),
        wxT("1000 Hz"),
        wxT("400 Hz"),
        wxT("200 Hz"),
        wxT("100 Hz"),
        wxT("50 Hz")
    });
    lblSweepSpacing_->SetLabel(tr(StrId::LblSweepSpacing));
    setChoiceItemsKeepingSelection(sweepSpacingChoice_, {
        tr(StrId::SpacingLinear),
        tr(StrId::SpacingLog)
    });
    btnSingle_->SetLabel(tr(StrId::BtnSingleSweep));
    btnCont_->SetLabel(tr(StrId::BtnContSweep));
    btnStop_->SetLabel(tr(StrId::BtnStopSweep));
    btnStoreRef_->SetLabel(tr(StrId::BtnStoreRef));
    btnClearRef_->SetLabel(tr(StrId::BtnClearRef));

    calBox_->GetStaticBox()->SetLabel(tr(StrId::BoxCalibration));
    updateCalButtonLabels();
    btnCalReset_->SetLabel(tr(StrId::BtnResetCal));
    if (btnCalKitTrl_) btnCalKitTrl_->SetLabel(tr(StrId::BtnCalKitTrl));
    chkApplyCal_->SetLabel(tr(StrId::ChkApplyCal));
    lblPortExt_->SetLabel(tr(StrId::LblPortExtPs));
    lblZ0_->SetLabel(tr(StrId::LblZ0Ohm));
    updateCalibrationStatus();
    updateChannelUiIndicators();

    notebook_->SetPageText(0, tr(StrId::TabVnaOverview));
    notebook_->SetPageText(1, tr(StrId::TabImpedance));
    notebook_->SetPageText(2, tr(StrId::TabTdr));
    notebook_->SetPageText(3, tr(StrId::TabDataTable));

    lblVnaFormat_->SetLabel(tr(StrId::LblFormat));
    setChoiceItemsKeepingSelection(vnaFormatChoice_, {
        tr(StrId::FmtLogMag),
        tr(StrId::FmtLinearMag),
        tr(StrId::FmtPhase),
        tr(StrId::FmtUnwrappedPhase),
        tr(StrId::FmtVswr),
        tr(StrId::FmtReturnLoss),
        tr(StrId::FmtGroupDelay)
    });
    lblChView_->SetLabel(tr(StrId::LblChView));
    setChoiceItemsKeepingSelection(chViewChoice_, {
        tr(StrId::ChViewSingle),
        tr(StrId::ChViewOverlayActive),
        tr(StrId::ChViewOverlayFull),
        tr(StrId::ChViewSplitGrid)
    });
    chViewChoice_->SetSelection(static_cast<int>(multiChViewMode_));
    chkVnaLogX_->SetLabel(tr(StrId::ChkLogX));
    chkShowS11_->SetLabel(tr(StrId::ChkShowS11));
    chkShowS21_->SetLabel(tr(StrId::ChkShowS21));
    chkShowRef_->SetLabel(tr(StrId::ChkShowRef));
    chkShowUngated_->SetLabel(tr(StrId::ChkShowUngated));
    chkVnaAutoY_->SetLabel(tr(StrId::ChkAutoY));
    lblVnaYMin_->SetLabel(tr(StrId::LblYMin));
    lblVnaYMax_->SetLabel(tr(StrId::LblYMax));
    btnAutoScale_->SetLabel(tr(StrId::BtnAutoScale));
    syncVnaScaleControls();

    lblImpMethod_->SetLabel(tr(StrId::LblImpMethod));
    setChoiceItemsKeepingSelection(impMethodChoice_, {
        tr(StrId::MethodS11Refl),
        tr(StrId::MethodS21Series),
        tr(StrId::MethodS21Shunt)
    });
    lblImpModel_->SetLabel(tr(StrId::LblCircuitModel));
    setChoiceItemsKeepingSelection(impModelChoice_, {
        tr(StrId::ModelSeries),
        tr(StrId::ModelParallel)
    });
    lblImpPlotMode_->SetLabel(tr(StrId::LblImpPlotMode));
    setChoiceItemsKeepingSelection(impPlotModeChoice_, {
        tr(StrId::ImpModeZPhase),
        tr(StrId::ImpModeRX),
        tr(StrId::ImpModeLsQ),
        tr(StrId::ImpModeCsD)
    });
    chkImpLogX_->SetLabel(tr(StrId::ChkLogX));
    chkImpAutoY1_->SetLabel(tr(StrId::ChkAutoY1));
    lblImpY1Min_->SetLabel(tr(StrId::LblY1Min));
    lblImpY1Max_->SetLabel(tr(StrId::LblY1Max));
    chkImpAutoY2_->SetLabel(tr(StrId::ChkAutoY2));
    lblImpY2Min_->SetLabel(tr(StrId::LblY2Min));
    lblImpY2Max_->SetLabel(tr(StrId::LblY2Max));
    syncImpScaleControls();
    lcrBox_->GetStaticBox()->SetLabel(tr(StrId::BoxLcrReadout));
    lblLcrFreq_->SetLabel(tr(StrId::LblMarkerFreq));
    lblLcrSrf_->SetLabel(tr(StrId::LblSrf));

    lblTdrVf_->SetLabel(tr(StrId::LblVelocityFactor));
    lblTdrWin_->SetLabel(tr(StrId::LblWindow));
    setChoiceItemsKeepingSelection(tdrWinChoice_, {
        tr(StrId::WinRect),
        tr(StrId::WinHann),
        tr(StrId::WinBlackman)
    });
    if (tdrWinChoice_->GetSelection() == wxNOT_FOUND) tdrWinChoice_->SetSelection(1);

    lblTdrMode_->SetLabel(tr(StrId::LblTdrMode));
    setChoiceItemsKeepingSelection(tdrModeChoice_, {
        tr(StrId::TdrImpulse),
        tr(StrId::TdrStep),
        tr(StrId::TdrBandpassEnv)
    });
    chkTdrAutoY_->SetLabel(tr(StrId::ChkAutoY));
    lblTdrYMin_->SetLabel(tr(StrId::LblYMin));
    lblTdrYMax_->SetLabel(tr(StrId::LblYMax));
    syncTdrScaleControls();
    lblTdrPeak_->SetLabel(tr(StrId::LblPeakDistance));

    gateBox_->GetStaticBox()->SetLabel(tr(StrId::BoxTimeGate));
    chkGateEnable_->SetLabel(tr(StrId::ChkGateEnable));
    lblGateMode_->SetLabel(tr(StrId::LblGateMode));
    setChoiceItemsKeepingSelection(gateModeChoice_, {
        tr(StrId::GateModeBandpass),
        tr(StrId::GateModeNotch)
    });
    lblGateShape_->SetLabel(tr(StrId::LblGateShape));
    setChoiceItemsKeepingSelection(gateShapeChoice_, {
        tr(StrId::GateShapeMin),
        tr(StrId::GateShapeNormal),
        tr(StrId::GateShapeWide),
        tr(StrId::GateShapeMax)
    });
    if (gateShapeChoice_->GetSelection() == wxNOT_FOUND || gateShapeChoice_->GetCount() == 4) {
        gateShapeChoice_->SetSelection(static_cast<int>(activeCore().gateCfg.shape));
    }
    lblGateTarget_->SetLabel(tr(StrId::LblGateTarget));
    setChoiceItemsKeepingSelection(gateTargetChoice_, {
        tr(StrId::GateTargetS11),
        tr(StrId::GateTargetS21),
        tr(StrId::GateTargetBoth)
    });
    lblGateUnit_->SetLabel(tr(StrId::LblGateUnit));
    setChoiceItemsKeepingSelection(gateUnitChoice_, {
        tr(StrId::GateUnitDist),
        tr(StrId::GateUnitTime)
    });
    lblGateStart_->SetLabel(tr(StrId::LblGateStart));
    lblGateStop_->SetLabel(tr(StrId::LblGateStop));
    chkGateEdgeNorm_->SetLabel(tr(StrId::ChkGateEdgeNorm));
    btnGateToPeak_->SetLabel(tr(StrId::BtnGateToPeak));
    lblGateHint_->SetLabel(tr(StrId::HintGateDrag));

    const StrId colIds[14] = {
        StrId::ColIndex, StrId::ColFreqMHz, StrId::ColS11Db, StrId::ColS11Deg, StrId::ColVswr,
        StrId::ColS21Db, StrId::ColS21Deg, StrId::ColZMag, StrId::ColZPhase,
        StrId::ColRs, StrId::ColXs, StrId::ColLsCs, StrId::ColQ, StrId::ColD
    };
    for (int i = 0; i < 14; ++i) {
        wxListItem col;
        col.SetMask(wxLIST_MASK_TEXT);
        col.SetText(tr(colIds[i]));
        dataTable_->SetColumn(i, col);
    }

    SetStatusText(tr(StrId::StatusReady), 0);
    SetStatusText(tr(StrId::HintMarkerUsage), 1);

    updateLeftPanelLayout();
    if (vnaTabSizer_ && vnaSplitter_ && vnaSplitter_->GetParent()) vnaSplitter_->GetParent()->Layout();
    if (impPlot_ && impPlot_->GetParent()) impPlot_->GetParent()->Layout();
    if (tdrPlot_ && tdrPlot_->GetParent()) tdrPlot_->GetParent()->Layout();
    if (manualDlg_) manualDlg_->syncWithAppLanguage(lang);
    recomputeAndRefreshViews();
}

void MainFrame::updateLeftPanelLayout() {
    if (!leftPanel_ || !leftPanel_->GetSizer()) return;
    if (portChoice_) {
        portChoice_->SetMinSize(FromDIP(wxSize(120, -1)));
    }
    if (lblChanSummary_) {
        lblChanSummary_->SetMinSize(FromDIP(wxSize(120, -1)));
    }
    leftPanel_->SetMinSize(wxDefaultSize);
    leftPanel_->InvalidateBestSize();

    const wxSize minContent = leftPanel_->GetSizer()->CalcMin();
    const int sbWidth = wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this);
    const int extraPad = FromDIP(8);
    const int targetWidth = std::max(FromDIP(320), minContent.x + sbWidth + extraPad);

    leftPanel_->SetMinSize(wxSize(targetWidth, -1));
    leftPanel_->FitInside();
    if (auto* parent = leftPanel_->GetParent()) {
        parent->Layout();
    }
    Layout();
    leftPanel_->Layout();
}

void MainFrame::saveUiToChannel(int chIdx) {
    if (chIdx < 0 || chIdx >= kMaxChannels) return;
    if (chIdx == activeChannel_) {
        flushFocusedCenterSpanFields();
    }
    GuiChannelState& st = channels_[chIdx];
    VnaChannelCore& c = st.core;

    double startMHz = 0.0, stopMHz = 0.0, z0 = 0.0, extPs = 0.0, vf = 0.0;
    long pts = 0, avg = 0;
    if (txtStartMHz_ && txtStartMHz_->GetValue().ToDouble(&startMHz) && startMHz > 0.0) {
        c.startMHz = startMHz;
    }
    if (txtStopMHz_ && txtStopMHz_->GetValue().ToDouble(&stopMHz) && stopMHz > c.startMHz) {
        c.stopMHz = stopMHz;
    }
    if (txtPoints_ && txtPoints_->GetValue().ToLong(&pts) && pts >= 2 && pts <= 4001) {
        c.points = static_cast<int>(pts);
    }
    if (txtAvg_ && txtAvg_->GetValue().ToLong(&avg) && avg >= 1 && avg <= 100) {
        c.averages = static_cast<int>(avg);
    }
    c.ifbwHz = selectedIfbwHz();
    c.sweepSpacing = selectedSweepSpacing();
    if (txtZ0_ && txtZ0_->GetValue().ToDouble(&z0) && z0 > 0.0) {
        c.z0Ohm = z0;
    }
    if (txtPortExtPs_ && txtPortExtPs_->GetValue().ToDouble(&extPs)) {
        c.calData.portExtensionPs = extPs;
    }
    if (chkApplyCal_) {
        c.calData.enabled = chkApplyCal_->GetValue();
    }
    if (txtTdrVf_ && txtTdrVf_->GetValue().ToDouble(&vf)) {
        c.gateCfg.velocityFactor = std::clamp(vf, 0.05, 1.0);
    }

    if (vnaFormatChoice_) st.vnaFormatIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    if (chkVnaLogX_) st.vnaLogX = chkVnaLogX_->GetValue();
    if (chkShowS11_) st.showS11 = chkShowS11_->GetValue();
    if (chkShowS21_) st.showS21 = chkShowS21_->GetValue();
    if (chkShowRef_) st.showRef = chkShowRef_->GetValue();
    if (chkShowUngated_) st.showUngated = chkShowUngated_->GetValue();
    if (impMethodChoice_) c.impMethod = static_cast<ImpedanceMethod>(std::clamp(impMethodChoice_->GetSelection(), 0, 2));
    if (impModelChoice_) st.impModelIdx = std::clamp(impModelChoice_->GetSelection(), 0, 1);
    if (impPlotModeChoice_) st.impPlotModeIdx = std::clamp(impPlotModeChoice_->GetSelection(), 0, 3);
    if (chkImpLogX_) st.impLogX = chkImpLogX_->GetValue();
    if (tdrWinChoice_) st.tdrWinIdx = std::clamp(tdrWinChoice_->GetSelection(), 0, 2);
    if (tdrModeChoice_) st.tdrModeIdx = std::clamp(tdrModeChoice_->GetSelection(), 0, 2);

    if (multiChViewMode_ == MultiChViewMode::SplitGrid && splitChPlots_[chIdx]) {
        st.vnaMarkers.markers = splitChPlots_[chIdx]->markers();
        st.vnaMarkers.activeIdx = splitChPlots_[chIdx]->activeMarkerIndex();
    } else if (vnaPlot_) {
        st.vnaMarkers.markers = vnaPlot_->markers();
        st.vnaMarkers.activeIdx = vnaPlot_->activeMarkerIndex();
    }
    if (impPlot_) {
        st.impMarkers.markers = impPlot_->markers();
        st.impMarkers.activeIdx = impPlot_->activeMarkerIndex();
    }
    if (tdrPlot_) {
        st.tdrMarkers.markers = tdrPlot_->markers();
        st.tdrMarkers.activeIdx = tdrPlot_->activeMarkerIndex();
    }
    if (smithPlot_) {
        st.smithMarkerIdx = smithPlot_->markerIndex();
    }
}

void MainFrame::loadChannelToUi(int chIdx) {
    if (chIdx < 0 || chIdx >= kMaxChannels) return;
    updatingChannelUi_ = true;
    updatingFreqFields_ = true;

    const GuiChannelState& st = channels_[chIdx];
    const VnaChannelCore& c = st.core;

    txtStartMHz_->SetValue(wxString::Format(wxT("%.6g"), c.startMHz));
    txtStopMHz_->SetValue(wxString::Format(wxT("%.6g"), c.stopMHz));
    txtCenterMHz_->SetValue(wxString::Format(wxT("%.6g"), 0.5 * (c.startMHz + c.stopMHz)));
    txtSpanMHz_->SetValue(wxString::Format(wxT("%.6g"), std::max(0.0, c.stopMHz - c.startMHz)));
    txtPoints_->SetValue(wxString::Format(wxT("%d"), c.points));
    txtAvg_->SetValue(wxString::Format(wxT("%d"), c.averages));
    if (ifbwChoice_ && ifbwChoice_->GetCount() > 0) {
        ifbwChoice_->SetSelection(ifbwHzToChoiceIndex(c.ifbwHz));
    }
    if (sweepSpacingChoice_ && sweepSpacingChoice_->GetCount() >= 2) {
        sweepSpacingChoice_->SetSelection(c.sweepSpacing == SweepSpacing::Log ? 1 : 0);
    }

    chkApplyCal_->SetValue(c.calData.enabled);
    if (auto* mb = GetMenuBar()) {
        if (auto* item = mb->FindItem(ID_CAL_APPLY)) item->Check(c.calData.enabled);
        if (auto* chItem = mb->FindItem(ID_MENU_CH1 + chIdx)) chItem->Check(true);
    }
    txtPortExtPs_->SetValue(wxString::Format(wxT("%.6g"), c.calData.portExtensionPs));
    txtZ0_->SetValue(wxString::Format(wxT("%.6g"), c.z0Ohm));
    txtTdrVf_->SetValue(wxString::Format(wxT("%.3g"), c.gateCfg.velocityFactor));

    if (vnaFormatChoice_ && vnaFormatChoice_->GetCount() > 0) {
        vnaFormatChoice_->SetSelection(std::clamp(st.vnaFormatIdx, 0, 6));
    }
    if (chkVnaLogX_) chkVnaLogX_->SetValue(st.vnaLogX);
    chkShowS11_->SetValue(st.showS11);
    chkShowS21_->SetValue(st.showS21);
    chkShowRef_->SetValue(st.showRef);
    chkShowUngated_->SetValue(st.showUngated);

    if (impMethodChoice_ && impMethodChoice_->GetCount() > 0) {
        impMethodChoice_->SetSelection(std::clamp(static_cast<int>(c.impMethod), 0, 2));
    }
    if (impModelChoice_ && impModelChoice_->GetCount() > 0) {
        impModelChoice_->SetSelection(std::clamp(st.impModelIdx, 0, 1));
    }
    if (impPlotModeChoice_ && impPlotModeChoice_->GetCount() > 0) {
        impPlotModeChoice_->SetSelection(std::clamp(st.impPlotModeIdx, 0, 3));
    }
    if (chkImpLogX_) chkImpLogX_->SetValue(st.impLogX);
    if (tdrWinChoice_ && tdrWinChoice_->GetCount() > 0) {
        tdrWinChoice_->SetSelection(std::clamp(st.tdrWinIdx, 0, 2));
    }
    if (tdrModeChoice_ && tdrModeChoice_->GetCount() > 0) {
        tdrModeChoice_->SetSelection(std::clamp(st.tdrModeIdx, 0, 2));
    }

    updatingFreqFields_ = false;
    updatingChannelUi_ = false;

    syncGateControlsFromConfig();
    syncVnaScaleControls();
    syncImpScaleControls();
    syncTdrScaleControls();

    if (vnaPlot_) vnaPlot_->setMarkersState(st.vnaMarkers.markers, st.vnaMarkers.activeIdx);
    if (splitChPlots_[chIdx]) splitChPlots_[chIdx]->setMarkersState(st.vnaMarkers.markers, st.vnaMarkers.activeIdx);
    if (impPlot_) impPlot_->setMarkersState(st.impMarkers.markers, st.impMarkers.activeIdx);
    if (tdrPlot_) tdrPlot_->setMarkersState(st.tdrMarkers.markers, st.tdrMarkers.activeIdx);
    if (smithPlot_ && st.smithMarkerIdx >= 0) smithPlot_->setMarkerIndex(st.smithMarkerIdx);

    SetTitle(wxString::Format(wxT("%s %s [Ch%d]"), tr(StrId::AppTitle), wxString::FromUTF8(kAppVersionDisplay), chIdx + 1));
    rebuildChannelCopyMenu();
    updateCalButtonLabels();
    updateCalibrationStatus();
    updateChannelUiIndicators();
    recomputeAndRefreshViews(true);
}

void MainFrame::switchActiveChannel(int newChIdx) {
    if (newChIdx < 0 || newChIdx >= kMaxChannels) return;
    if (workerRunning_.load() && !workerIsContinuous_.load()) {
        // Disallow switching channel mid single-sweep / calibration standard capture
        for (int i = 0; i < kMaxChannels; ++i) {
            if (btnChan_[i]) btnChan_[i]->SetValue(i == activeChannel_);
        }
        return;
    }
    if (newChIdx == activeChannel_) {
        if (btnChan_[activeChannel_]) btnChan_[activeChannel_]->SetValue(true);
        return;
    }
    saveUiToChannel(activeChannel_);
    activeChannel_ = newChIdx;
    sharedActiveCh_.store(activeChannel_);
    loadChannelToUi(activeChannel_);
    syncSharedSweepConfig();
}

void MainFrame::copyChannelTo(int srcIdx, int dstIdx, bool includeCal) {
    if (workerRunning_.load()) return;
    if (srcIdx < 0 || srcIdx >= kMaxChannels || dstIdx < 0 || dstIdx >= kMaxChannels || srcIdx == dstIdx) {
        return;
    }
    saveUiToChannel(activeChannel_);
    channels_[dstIdx].copyFrom(channels_[srcIdx], includeCal);
    if (splitChPlots_[dstIdx]) {
        splitChPlots_[dstIdx]->clearMarkers();
    }
    syncSharedSweepConfig();
    updateChannelUiIndicators();
    if (multiChViewMode_ != MultiChViewMode::Single) {
        updateVnaPlots();
    }
    SetStatusText(
        wxString::Format(wxT("%s (Ch%d -> Ch%d)"), tr(StrId::MsgChannelCopied), srcIdx + 1, dstIdx + 1),
        0);
}

void MainFrame::resetActiveChannel(bool askConfirm) {
    if (workerRunning_.load()) return;
    const auto& c = activeCore();
    const bool hasAnyState = !c.currentSweep.empty() ||
                             c.calData.hasOpen || c.calData.hasShort || c.calData.hasLoad ||
                             c.calData.hasIso || c.calData.hasThru || c.calData.canApplyTrl() ||
                             c.gateCfg.enabled;
    if (askConfirm && hasAnyState) {
        if (wxMessageBox(
                tr(StrId::MsgConfirmResetCh),
                wxString::Format(wxT("Ch%d"), activeChannel_ + 1),
                wxYES_NO | wxICON_QUESTION,
                this) != wxYES) {
            return;
        }
    }
    const bool keepSweepEn = activeCore().sweepEnabled;
    activeCh().resetAll(201, keepSweepEn);
    loadChannelToUi(activeChannel_);
    syncSharedSweepConfig();
    SetStatusText(wxString::Format(wxT("%s (Ch%d)"), tr(StrId::MsgChannelReset), activeChannel_ + 1), 0);
}

void MainFrame::updateChannelUiIndicators() {
    for (int i = 0; i < kMaxChannels; ++i) {
        const auto& c = channels_[i].core;
        if (btnChan_[i]) {
            wxString lbl = wxString::Format(wxT("Ch%d%s"), i + 1, c.hasEffectiveCalibration() ? wxT("*") : wxT(""));
            if (btnChan_[i]->GetLabel() != lbl) {
                btnChan_[i]->SetLabel(lbl);
            }
            btnChan_[i]->SetValue(i == activeChannel_);
            wxFont f = btnChan_[i]->GetFont();
            f.SetWeight(i == activeChannel_ ? wxFONTWEIGHT_BOLD : wxFONTWEIGHT_NORMAL);
            btnChan_[i]->SetFont(f);

            double dispStart = !c.currentSweep.empty() ? (c.currentSweep.freqHz.front() / 1e6) : c.startMHz;
            double dispStop = !c.currentSweep.empty() ? (c.currentSweep.freqHz.back() / 1e6) : c.stopMHz;
            int dispPts = !c.currentSweep.empty() ? static_cast<int>(c.currentSweep.size()) : c.points;
            wxString tip = wxString::Format(
                wxT("Ch%d: %.4g - %.4g MHz (%d pts%s)"),
                i + 1,
                dispStart,
                dispStop,
                dispPts,
                c.sweepSpacing == SweepSpacing::Log ? wxT(", Log") : wxT(""));
            if (c.currentSweep.empty()) {
                tip += wxT(" [") + tr(StrId::ChanNoData) + wxT("]");
            }
            if (c.hasEffectiveCalibration()) {
                tip += wxT(" [Cal ON]");
            }
            if (c.gateCfg.enabled) {
                tip += wxT(" [Gate ON]");
            }
            btnChan_[i]->SetToolTip(tip);
        }
        if (chkChanSweep_[i]) {
            chkChanSweep_[i]->SetValue(c.sweepEnabled);
            chkChanSweep_[i]->Enable(altSweepEnabled_);
        }
        if (auto* mb = GetMenuBar()) {
            if (auto* tItem = mb->FindItem(ID_MENU_ALT_TGT_1 + i)) {
                tItem->Check(c.sweepEnabled);
            }
        }
    }

    if (chkAltSweep_) chkAltSweep_->SetValue(altSweepEnabled_);
    if (auto* mb = GetMenuBar()) {
        if (auto* altItem = mb->FindItem(ID_MENU_ALT_SWEEP)) altItem->Check(altSweepEnabled_);
    }

    if (lblChanSummary_) {
        const auto& c = activeCore();
        double sMHz = !c.currentSweep.empty() ? (c.currentSweep.freqHz.front() / 1e6) : c.startMHz;
        double eMHz = !c.currentSweep.empty() ? (c.currentSweep.freqHz.back() / 1e6) : c.stopMHz;
        int pts = !c.currentSweep.empty() ? static_cast<int>(c.currentSweep.size()) : c.points;

        wxString stateTag;
        if (c.calData.enabled && c.calData.canApplyTrl()) {
            stateTag = wxT("TRL");
        } else if (c.calData.enabled && c.calData.canApply1Port() && c.calData.canApply2Port()) {
            stateTag = wxT("2P SOLT");
        } else if (c.calData.enabled && c.calData.canApply1Port()) {
            stateTag = wxT("1P SOL");
        } else if (c.currentSweep.empty()) {
            stateTag = tr(StrId::ChanNoData);
        } else {
            stateTag = wxT("Raw");
        }
        if (c.gateCfg.enabled) {
            stateTag += wxT("+Gate");
        }
        lblChanSummary_->SetLabel(
            wxString::Format(wxT("Ch%d: %.4g-%.4g MHz (%dpt%s) | %s"),
                             activeChannel_ + 1,
                             sMHz,
                             eMHz,
                             pts,
                             c.sweepSpacing == SweepSpacing::Log ? wxT(" Log") : wxT(""),
                             stateTag));
    }
}

void MainFrame::syncSharedSweepConfig() {
    std::lock_guard<std::mutex> lk(sweepCfgMutex_);
    for (int i = 0; i < kMaxChannels; ++i) {
        const auto& c = channels_[i].core;
        ChannelSweepJob job;
        job.chIdx = i;
        job.startHz = std::max(1.0, c.startMHz * 1e6);
        job.stopHz = std::max(job.startHz + 1.0, c.stopMHz * 1e6);
        job.points = std::clamp(c.points, 2, 4001);
        job.averages = std::clamp(c.averages, 1, 100);
        job.ifbwHz = std::max(0, c.ifbwHz);
        job.spacing = c.sweepSpacing;
        sharedJobs_[i] = job;
        sharedAltMask_[i] = c.sweepEnabled;
    }
    sharedAltEnabled_.store(altSweepEnabled_);
    sharedActiveCh_.store(activeChannel_);
}

void MainFrame::recomputeChannelData(int chIdx) {
    if (chIdx < 0 || chIdx >= kMaxChannels) return;
    auto& st = channels_[chIdx];
    auto& c = st.core;
    c.recompute();
    st.currentImp = computeImpedanceSweep(c.currentSweep, c.impMethod, c.z0Ohm);
}

void MainFrame::refreshPorts() {
    wxString prevSel = portChoice_->GetStringSelection();
    ports_ = enumerateComPorts();
    portChoice_->Clear();
    int selectIdx = 0;
    bool selectedAuto = false;
    for (size_t i = 0; i < ports_.size(); ++i) {
        const auto& p = ports_[i];
        wxString label = wxString::FromUTF8(p.portName.c_str());
        if (p.isNanoVnaV2) {
            label += wxT(" [NanoVNA V2]");
            if (prevSel.IsEmpty() && !selectedAuto) {
                selectIdx = static_cast<int>(i);
                selectedAuto = true;
            }
        } else if (p.isNanoVnaH) {
            label += wxT(" [NanoVNA-H/H4]");
            if (prevSel.IsEmpty() && !selectedAuto) {
                selectIdx = static_cast<int>(i);
                selectedAuto = true;
            }
        } else if (!p.friendlyName.empty()) {
            label += wxT(" - ") + wxString::FromUTF8(p.friendlyName.c_str());
        }
        portChoice_->Append(label);
        if (!prevSel.IsEmpty() && prevSel.StartsWith(wxString::FromUTF8(p.portName.c_str()))) {
            selectIdx = static_cast<int>(i);
        }
    }
    if (!ports_.empty()) {
        portChoice_->SetSelection(selectIdx);
    }
}

bool MainFrame::parseSweepParams(double& startHz, double& stopHz, int& points, int& avg, double& z0) {
    flushFocusedCenterSpanFields();
    double startMHz = 1.0, stopMHz = 150.0;
    long ptsL = 201, avgL = 1;
    double z0Val = 50.0;
    if (!txtStartMHz_->GetValue().ToDouble(&startMHz) ||
        !txtStopMHz_->GetValue().ToDouble(&stopMHz) ||
        !txtPoints_->GetValue().ToLong(&ptsL) ||
        !txtAvg_->GetValue().ToLong(&avgL) ||
        !txtZ0_->GetValue().ToDouble(&z0Val)) {
        return false;
    }
    if (startMHz <= 0.0 || stopMHz <= startMHz || ptsL < 2 || ptsL > 4001 || avgL < 1 || avgL > 100 || z0Val <= 0.0) {
        return false;
    }
    startHz = startMHz * 1e6;
    stopHz = stopMHz * 1e6;
    points = static_cast<int>(ptsL);
    avg = static_cast<int>(avgL);
    z0 = z0Val;
    return true;
}

int MainFrame::selectedIfbwHz() const {
    if (!ifbwChoice_) return 0;
    static const int kIfbwTable[] = {0, 4000, 2000, 1000, 400, 200, 100, 50};
    int sel = ifbwChoice_->GetSelection();
    if (sel < 0 || sel >= static_cast<int>(sizeof(kIfbwTable) / sizeof(kIfbwTable[0]))) {
        return 0;
    }
    return kIfbwTable[sel];
}

int MainFrame::ifbwHzToChoiceIndex(int ifbwHz) const {
    if (ifbwHz <= 0) return 0;
    static const int kIfbwTable[] = {0, 4000, 2000, 1000, 400, 200, 100, 50};
    int bestIdx = 1;
    int bestDiff = std::abs(kIfbwTable[1] - ifbwHz);
    for (int i = 2; i < 8; ++i) {
        int d = std::abs(kIfbwTable[i] - ifbwHz);
        if (d < bestDiff) {
            bestDiff = d;
            bestIdx = i;
        }
    }
    return bestIdx;
}

void MainFrame::flushFocusedCenterSpanFields() {
    if (updatingFreqFields_) return;
    wxWindow* focused = wxWindow::FindFocus();
    if (focused != txtCenterMHz_ && focused != txtSpanMHz_) return;
    double centerMHz = 0.0, spanMHz = 0.0;
    if (txtCenterMHz_ && txtSpanMHz_ &&
        txtCenterMHz_->GetValue().ToDouble(&centerMHz) &&
        txtSpanMHz_->GetValue().ToDouble(&spanMHz) &&
        spanMHz > 0.0) {
        double startMHz = std::max(0.05, centerMHz - 0.5 * spanMHz);
        double stopMHz = centerMHz + 0.5 * spanMHz;
        updatingFreqFields_ = true;
        txtStartMHz_->SetValue(wxString::Format(wxT("%.6g"), startMHz));
        txtStopMHz_->SetValue(wxString::Format(wxT("%.6g"), stopMHz));
        updatingFreqFields_ = false;
    }
}

void MainFrame::syncCenterSpanFromStartStop() {
    if (updatingFreqFields_) return;
    double startMHz = 0.0, stopMHz = 0.0;
    if (txtStartMHz_->GetValue().ToDouble(&startMHz) && txtStopMHz_->GetValue().ToDouble(&stopMHz) && stopMHz > startMHz) {
        updatingFreqFields_ = true;
        txtCenterMHz_->SetValue(wxString::Format(wxT("%.6g"), 0.5 * (startMHz + stopMHz)));
        txtSpanMHz_->SetValue(wxString::Format(wxT("%.6g"), stopMHz - startMHz));
        updatingFreqFields_ = false;
        saveUiToChannel(activeChannel_);
        syncSharedSweepConfig();
        updateChannelUiIndicators();
    }
}

void MainFrame::syncStartStopFromCenterSpan() {
    if (updatingFreqFields_) return;
    double centerMHz = 0.0, spanMHz = 0.0;
    if (txtCenterMHz_->GetValue().ToDouble(&centerMHz) && txtSpanMHz_->GetValue().ToDouble(&spanMHz) && spanMHz > 0.0) {
        double startMHz = std::max(0.05, centerMHz - 0.5 * spanMHz);
        double stopMHz = centerMHz + 0.5 * spanMHz;
        updatingFreqFields_ = true;
        txtStartMHz_->SetValue(wxString::Format(wxT("%.6g"), startMHz));
        txtStopMHz_->SetValue(wxString::Format(wxT("%.6g"), stopMHz));
        updatingFreqFields_ = false;
        saveUiToChannel(activeChannel_);
        syncSharedSweepConfig();
        updateChannelUiIndicators();
    }
}

void MainFrame::onSweepFieldTextChanged(wxCommandEvent& evt) {
    if (!updatingChannelUi_ && !updatingFreqFields_) {
        saveUiToChannel(activeChannel_);
        syncSharedSweepConfig();
        updateChannelUiIndicators();
    }
    evt.Skip();
}

void MainFrame::onIfbwChoiceChanged(wxCommandEvent& evt) {
    if (!updatingChannelUi_) {
        activeCore().ifbwHz = selectedIfbwHz();
        syncSharedSweepConfig();
    }
    evt.Skip();
}

SweepSpacing MainFrame::selectedSweepSpacing() const {
    if (sweepSpacingChoice_ && sweepSpacingChoice_->GetSelection() == 1) {
        return SweepSpacing::Log;
    }
    return SweepSpacing::Linear;
}

void MainFrame::onSweepSpacingChanged(wxCommandEvent& evt) {
    if (!updatingChannelUi_) {
        activeCore().sweepSpacing = selectedSweepSpacing();
        syncSharedSweepConfig();
        updateChannelUiIndicators();
    }
    evt.Skip();
}

void MainFrame::startWorker(WorkerTask task) {
    if (!device_.isConnected()) {
        wxMessageBox(tr(StrId::MsgConnectFirst), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    if (workerRunning_.load()) {
        return;
    }
    double startHz = 0, stopHz = 0, z0 = 50.0;
    int points = 201, avg = 1;
    if (!parseSweepParams(startHz, stopHz, points, avg, z0)) {
        wxMessageBox(wxT("Invalid sweep parameters (Start < Stop, Points >= 2, Z0 > 0)."),
                     tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    saveUiToChannel(activeChannel_);
    activeCore().z0Ohm = z0;
    syncSharedSweepConfig();

    if (worker_.joinable()) {
        worker_.join();
    }
    const bool continuous = (task == WorkerTask::ContinuousSweep);
    const int fixedCh = activeChannel_;
    const ChannelSweepJob singleJob{fixedCh, startHz, stopHz, points, avg, selectedIfbwHz(), selectedSweepSpacing()};
    const uint64_t gen = workerGen_.fetch_add(1) + 1;
    stopRequested_.store(false);
    workerIsContinuous_.store(continuous);
    workerRunning_.store(true);

    btnSingle_->Enable(false);
    btnCont_->Enable(false);
    btnStop_->Enable(true);
    btnCopyChan_->Enable(false);
    btnResetChan_->Enable(false);
    if (auto* mb = GetMenuBar()) {
        if (auto* rstItem = mb->FindItem(ID_MENU_CHAN_RESET)) rstItem->Enable(false);
        if (auto* it = mb->FindItem(ID_STATE_RECALL)) it->Enable(false);
        if (auto* it = mb->FindItem(ID_STATE_RECALL_CAL_ONLY)) it->Enable(false);
        if (auto* it = mb->FindItem(ID_CAL_LOAD_ALL_CH)) it->Enable(false);
        if (auto* it = mb->FindItem(ID_STATE_RESET_ALL)) it->Enable(false);
        for (int i = 0; i < kQuickStateSlots; ++i) {
            if (auto* qr = mb->FindItem(ID_QUICK_RECALL_1 + i)) qr->Enable(false);
        }
        for (int i = 0; i < kMaxChannels; ++i) {
            if (auto* c1 = mb->FindItem(ID_CHAN_COPY_WITH_CAL_1 + i)) c1->Enable(false);
            if (auto* c2 = mb->FindItem(ID_CHAN_COPY_NO_CAL_1 + i)) c2->Enable(false);
            if (!continuous) {
                if (auto* mCh = mb->FindItem(ID_MENU_CH1 + i)) mCh->Enable(false);
            }
        }
    }
    if (!continuous) {
        for (auto* b : btnChan_) {
            if (b) b->Enable(false);
        }
    }
    SetStatusText(wxString::Format(wxT("[Ch%d] %s"), fixedCh + 1, tr(StrId::MsgSweeping)), 0);

    worker_ = std::thread([this, task, continuous, singleJob, gen]() {
        int rrCursor = singleJob.chIdx;
        int lastAppliedIfbw = -1;

        auto restoreButtonsOnUi = [this, gen]() {
            CallAfter([this, gen]() {
                if (workerGen_.load() != gen) return;
                btnSingle_->Enable(true);
                btnCont_->Enable(true);
                btnStop_->Enable(false);
                btnCopyChan_->Enable(true);
                btnResetChan_->Enable(true);
                for (auto* b : btnChan_) {
                    if (b) b->Enable(true);
                }
                if (auto* mb = GetMenuBar()) {
                    if (auto* rstItem = mb->FindItem(ID_MENU_CHAN_RESET)) rstItem->Enable(true);
                    if (auto* it = mb->FindItem(ID_STATE_RECALL)) it->Enable(true);
                    if (auto* it = mb->FindItem(ID_STATE_RECALL_CAL_ONLY)) it->Enable(true);
                    if (auto* it = mb->FindItem(ID_CAL_LOAD_ALL_CH)) it->Enable(true);
                    if (auto* it = mb->FindItem(ID_STATE_RESET_ALL)) it->Enable(true);
                    for (int i = 0; i < kMaxChannels; ++i) {
                        if (auto* mCh = mb->FindItem(ID_MENU_CH1 + i)) mCh->Enable(true);
                    }
                }
                rebuildChannelCopyMenu();
                rebuildQuickSlotsMenu();
                if (stopRequested_.load()) {
                    SetStatusText(tr(StrId::MsgSweepStopped), 0);
                }
            });
        };

        bool firstIter = true;
        do {
            ChannelSweepJob job = singleJob;
            bool isAltIter = false;
            if (continuous) {
                std::lock_guard<std::mutex> lk(sweepCfgMutex_);
                const bool altOn = sharedAltEnabled_.load();
                const int curAct = std::clamp(sharedActiveCh_.load(), 0, kMaxChannels - 1);
                if (!altOn) {
                    job = sharedJobs_[curAct];
                    rrCursor = curAct;
                } else {
                    isAltIter = true;
                    int chosen = -1;
                    int startSearch = firstIter ? curAct : ((rrCursor + 1) % kMaxChannels);
                    for (int step = 0; step < kMaxChannels; ++step) {
                        int cand = (startSearch + step) % kMaxChannels;
                        if (sharedAltMask_[cand]) {
                            chosen = cand;
                            break;
                        }
                    }
                    if (chosen < 0) chosen = curAct;
                    job = sharedJobs_[chosen];
                    rrCursor = chosen;
                }
            }
            firstIter = false;

            if (job.ifbwHz != lastAppliedIfbw) {
                std::string ifbwErr;
                if (!device_.setIfbwHz(job.ifbwHz, ifbwErr)) {
                    CallAfter([this, ifbwErr, gen]() {
                        if (workerGen_.load() != gen) return;
                        SetStatusText(wxString::FromUTF8(ifbwErr.c_str()), 0);
                        wxMessageBox(wxString::FromUTF8(ifbwErr.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
                    });
                    break;
                }
                lastAppliedIfbw = job.ifbwHz;
            }

            const int sweepCh = job.chIdx;
            SweepData raw;
            std::string err;
            bool ok = device_.sweep(
                job.startHz, job.stopHz, job.points, job.averages, raw, err, &stopRequested_,
                [this, gen, sweepCh, isAltIter](int done, int total) {
                    CallAfter([this, done, total, gen, sweepCh, isAltIter]() {
                        if (workerGen_.load() != gen) return;
                        wxString prefix = isAltIter
                            ? wxString::Format(wxT("[Ch%d/Alt]"), sweepCh + 1)
                            : wxString::Format(wxT("[Ch%d]"), sweepCh + 1);
                        SetStatusText(wxString::Format(wxT("%s %s (%d/%d)"), prefix, tr(StrId::MsgSweeping), done, total), 0);
                    });
                },
                job.spacing);
            if (!ok) {
                if (!stopRequested_.load()) {
                    CallAfter([this, err, gen]() {
                        if (workerGen_.load() != gen) return;
                        SetStatusText(wxString::FromUTF8(err.c_str()), 0);
                        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
                    });
                }
                break;
            }
            CallAfter([this, sweepCh, raw = std::move(raw), task, gen]() {
                if (workerGen_.load() != gen) return;
                onSweepCompleted(sweepCh, raw, task);
            });
            if (continuous) {
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
        } while (continuous && !stopRequested_.load());

        if (!continuous || stopRequested_.load()) {
            device_.exitUsbDataMode();
        }
        workerRunning_.store(false);
        workerIsContinuous_.store(false);
        restoreButtonsOnUi();
    });
}

void MainFrame::stopWorker() {
    workerGen_.fetch_add(1);
    stopRequested_.store(true);
    if (worker_.joinable()) {
        worker_.join();
    }
    workerRunning_.store(false);
    workerIsContinuous_.store(false);
    if (btnSingle_) btnSingle_->Enable(true);
    if (btnCont_) btnCont_->Enable(true);
    if (btnStop_) btnStop_->Enable(false);
    if (btnCopyChan_) btnCopyChan_->Enable(true);
    if (btnResetChan_) btnResetChan_->Enable(true);
    for (auto* b : btnChan_) {
        if (b) b->Enable(true);
    }
    if (auto* mb = GetMenuBar()) {
        if (auto* rstItem = mb->FindItem(ID_MENU_CHAN_RESET)) rstItem->Enable(true);
        if (auto* it = mb->FindItem(ID_STATE_RECALL)) it->Enable(true);
        if (auto* it = mb->FindItem(ID_STATE_RECALL_CAL_ONLY)) it->Enable(true);
        if (auto* it = mb->FindItem(ID_CAL_LOAD_ALL_CH)) it->Enable(true);
        if (auto* it = mb->FindItem(ID_STATE_RESET_ALL)) it->Enable(true);
        for (int i = 0; i < kMaxChannels; ++i) {
            if (auto* mCh = mb->FindItem(ID_MENU_CH1 + i)) mCh->Enable(true);
        }
    }
    rebuildChannelCopyMenu();
    rebuildQuickSlotsMenu();
}

void MainFrame::onSweepCompleted(int chIdx, const SweepData& rawSweep, WorkerTask task) {
    if (chIdx < 0 || chIdx >= kMaxChannels) return;
    auto& dst = channels_[chIdx];
    dst.core.currentSweep = rawSweep;

    switch (task) {
        case WorkerTask::CaptureOpen:
            dst.core.calData.setStandard('O', rawSweep);
            SetStatusText(wxString::Format(wxT("[Ch%d] %s (Open)"), chIdx + 1, tr(StrId::MsgCalCaptured)), 0);
            break;
        case WorkerTask::CaptureShort:
            dst.core.calData.setStandard('S', rawSweep);
            SetStatusText(wxString::Format(wxT("[Ch%d] %s (Short)"), chIdx + 1, tr(StrId::MsgCalCaptured)), 0);
            break;
        case WorkerTask::CaptureLoad:
            dst.core.calData.setStandard('L', rawSweep);
            SetStatusText(wxString::Format(wxT("[Ch%d] %s (Load)"), chIdx + 1, tr(StrId::MsgCalCaptured)), 0);
            break;
        case WorkerTask::CaptureIso:
            dst.core.calData.setStandard('I', rawSweep);
            SetStatusText(wxString::Format(wxT("[Ch%d] %s (Isolation)"), chIdx + 1, tr(StrId::MsgCalCaptured)), 0);
            break;
        case WorkerTask::CaptureThru:
            dst.core.calData.setStandard('T', rawSweep);
            SetStatusText(wxString::Format(wxT("[Ch%d] %s (Thru)"), chIdx + 1, tr(StrId::MsgCalCaptured)), 0);
            break;
        default:
            SetStatusText(
                wxString::Format(wxT("[Ch%d] %s (%zu pts)"), chIdx + 1, tr(StrId::MsgSweepDone), dst.core.currentSweep.size()),
                0);
            break;
    }

    if (chIdx == activeChannel_) {
        updateCalButtonLabels();
        updateCalibrationStatus();
        updateChannelUiIndicators();
        recomputeAndRefreshViews(true);
    } else {
        recomputeChannelData(chIdx);
        updateChannelUiIndicators();
        if (multiChViewMode_ != MultiChViewMode::Single) {
            updateVnaPlots();
        }
    }
}

void MainFrame::recomputeAndRefreshViews(bool refreshTable) {
    auto& c = activeCore();
    if (!c.currentSweep.empty()) {
        double extPs = 0.0;
        if (txtPortExtPs_->GetValue().ToDouble(&extPs)) {
            c.calData.portExtensionPs = extPs;
        }
        double z0Val = 50.0;
        if (txtZ0_->GetValue().ToDouble(&z0Val) && z0Val > 0.0) {
            c.z0Ohm = z0Val;
        }
        c.calData.enabled = chkApplyCal_->GetValue();
        c.calData.apply(c.currentSweep, c.z0Ohm);

        double vf = 0.66;
        if (txtTdrVf_->GetValue().ToDouble(&vf)) {
            c.gateCfg.velocityFactor = std::clamp(vf, 0.05, 1.0);
        }
        applyTimeDomainGate(c.currentSweep, c.gateCfg);
    }

    if (c.gateCfg.enabled) {
        SetStatusText(
            wxString::Format(wxT("[Ch%d] %s %s"),
                             activeChannel_ + 1,
                             tr(StrId::StatusGatedPrefix),
                             wxString::FromUTF8(describeTimeGate(c.gateCfg).c_str())),
            1);
    } else {
        SetStatusText(tr(StrId::HintMarkerUsage), 1);
    }

    updateChannelUiIndicators();
    updateVnaPlots();
    updateImpedanceViews();
    updateTdrView();
    if (refreshTable) {
        updateDataTable();
    }
}

std::vector<int> MainFrame::collectSplitGridChannels() const {
    std::vector<int> vis;
    for (int i = 0; i < kMaxChannels; ++i) {
        const auto& c = channels_[i].core;
        if (i == activeChannel_ || !c.currentSweep.empty() || (altSweepEnabled_ && c.sweepEnabled)) {
            vis.push_back(i);
        }
    }
    if (vis.size() < 2) {
        int pairCh = (activeChannel_ == 0) ? 1 : 0;
        vis.push_back(pairCh);
        std::sort(vis.begin(), vis.end());
    }
    return vis;
}

void MainFrame::updateSplitGridPlots(VnaFormat fmt) {
    const int fmtIdx = std::clamp(static_cast<int>(fmt), 0, 6);
    const std::vector<int> vis = collectSplitGridChannels();
    const int rows = 2;
    const int cols = (vis.size() <= 2) ? 1 : 2;

    vnaSplitGridPanel_->Freeze();
    vnaSplitGridSizer_->Clear(false);
    vnaSplitGridSizer_->SetRows(rows);
    vnaSplitGridSizer_->SetCols(cols);

    for (int i = 0; i < kMaxChannels; ++i) {
        const bool shown = std::find(vis.begin(), vis.end(), i) != vis.end();
        splitChPlots_[i]->Show(shown);
        if (!shown) continue;

        auto& st = channels_[i];
        const auto& c = st.core;
        PlotConfig cfg;
        double sMHz = !c.currentSweep.empty() ? (c.currentSweep.freqHz.front() / 1e6) : c.startMHz;
        double eMHz = !c.currentSweep.empty() ? (c.currentSweep.freqHz.back() / 1e6) : c.stopMHz;
        cfg.title = wxString::Format(
            wxT("[Ch%d%s] %.4g - %.4g MHz"),
            i + 1,
            c.hasEffectiveCalibration() ? wxT("*") : wxT(""),
            sMHz,
            eMHz);
        cfg.xLabel = tr(StrId::ColFreqMHz);
        cfg.y1Label = vnaFormatChoice_->GetString(fmtIdx);
        cfg.logX = st.vnaLogX;
        cfg.y1PreferFixed = (fmt == VnaFormat::LogMag);
        cfg.activeBorder = (i == activeChannel_);
        cfg.activeBorderColor = overlayS11Color(i);
        const ManualYRange& yr = st.vnaYRanges[fmtIdx];
        cfg.autoY1 = yr.autoScale;
        cfg.y1Min = yr.minVal;
        cfg.y1Max = yr.maxVal;

        std::vector<PlotSeries> series;
        if (!c.currentSweep.empty()) {
            std::vector<double> xMHz(c.currentSweep.size());
            for (size_t k = 0; k < c.currentSweep.size(); ++k) {
                xMHz[k] = c.currentSweep.freqHz[k] / 1e6;
            }
            if (st.showS11) {
                PlotSeries s11;
                s11.name = wxString::Format(wxT("Ch%d S11"), i + 1);
                s11.x = xMHz;
                s11.y = computeVnaTrace(c.currentSweep.freqHz, c.currentSweep.s11, fmt);
                s11.color = (i == activeChannel_) ? wxColour(0, 114, 189) : overlayS11Color(i);
                series.push_back(std::move(s11));
            }
            if (st.showS21) {
                PlotSeries s21;
                s21.name = wxString::Format(wxT("Ch%d S21"), i + 1);
                s21.x = xMHz;
                s21.y = computeVnaTrace(c.currentSweep.freqHz, c.currentSweep.s21, fmt);
                s21.color = (i == activeChannel_) ? wxColour(217, 83, 25) : overlayS21Color(i);
                series.push_back(std::move(s21));
            }
            if (c.gateCfg.enabled && st.showUngated) {
                const auto& ug11 = (c.currentSweep.s11Cal.size() == c.currentSweep.size())
                                       ? c.currentSweep.s11Cal
                                       : c.currentSweep.s11;
                const auto& ug21 = (c.currentSweep.s21Cal.size() == c.currentSweep.size())
                                       ? c.currentSweep.s21Cal
                                       : c.currentSweep.s21;
                if (st.showS11 &&
                    (c.gateCfg.target == GateTarget::S11 || c.gateCfg.target == GateTarget::Both)) {
                    PlotSeries u11;
                    u11.name = tr(StrId::TraceUngated) + wxT(" S11");
                    u11.x = xMHz;
                    u11.y = computeVnaTrace(c.currentSweep.freqHz, ug11, fmt);
                    u11.color = wxColour(135, 160, 185);
                    u11.dashed = true;
                    u11.lineWidth = 1;
                    series.push_back(std::move(u11));
                }
                if (st.showS21 &&
                    (c.gateCfg.target == GateTarget::S21 || c.gateCfg.target == GateTarget::Both)) {
                    PlotSeries u21;
                    u21.name = tr(StrId::TraceUngated) + wxT(" S21");
                    u21.x = xMHz;
                    u21.y = computeVnaTrace(c.currentSweep.freqHz, ug21, fmt);
                    u21.color = wxColour(210, 155, 130);
                    u21.dashed = true;
                    u21.lineWidth = 1;
                    series.push_back(std::move(u21));
                }
            }
            if (c.hasRef && st.showRef && !c.refSweep.empty()) {
                std::vector<double> rxMHz(c.refSweep.size());
                for (size_t k = 0; k < c.refSweep.size(); ++k) {
                    rxMHz[k] = c.refSweep.freqHz[k] / 1e6;
                }
                if (st.showS11) {
                    PlotSeries r11;
                    r11.name = wxT("Ref S11");
                    r11.x = rxMHz;
                    r11.y = computeVnaTrace(c.refSweep.freqHz, c.refSweep.s11, fmt);
                    r11.color = wxColour(110, 145, 185);
                    r11.dashed = true;
                    r11.lineWidth = 1;
                    series.push_back(std::move(r11));
                }
                if (st.showS21) {
                    PlotSeries r21;
                    r21.name = wxT("Ref S21");
                    r21.x = rxMHz;
                    r21.y = computeVnaTrace(c.refSweep.freqHz, c.refSweep.s21, fmt);
                    r21.color = wxColour(200, 140, 115);
                    r21.dashed = true;
                    r21.lineWidth = 1;
                    series.push_back(std::move(r21));
                }
            }
        } else {
            cfg.autoX = false;
            cfg.xMinFixed = std::max(0.001, c.startMHz);
            cfg.xMaxFixed = std::max(cfg.xMinFixed + 0.1, c.stopMHz);
        }

        splitChPlots_[i]->setConfig(cfg);
        if (c.currentSweep.empty()) {
            splitChPlots_[i]->clearMarkers();
            splitChPlots_[i]->setSeries(std::move(series));
        } else {
            bool anyActive = false;
            for (const auto& m : st.vnaMarkers.markers) {
                if (m.active) { anyActive = true; break; }
            }
            if (anyActive) {
                splitChPlots_[i]->setSeries(std::move(series));
                splitChPlots_[i]->setMarkersState(st.vnaMarkers.markers, st.vnaMarkers.activeIdx);
            } else {
                splitChPlots_[i]->clearMarkers();
                splitChPlots_[i]->setSeries(std::move(series));
                st.vnaMarkers.markers = splitChPlots_[i]->markers();
                st.vnaMarkers.activeIdx = splitChPlots_[i]->activeMarkerIndex();
            }
        }
        vnaSplitGridSizer_->Add(splitChPlots_[i], 1, wxEXPAND);
    }

    vnaSplitGridPanel_->Layout();
    vnaSplitGridPanel_->Thaw();
}

void MainFrame::updateVnaPlots() {
    int fmtIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    VnaFormat fmt = static_cast<VnaFormat>(fmtIdx);
    activeCh().vnaFormatIdx = fmtIdx;

    const bool splitMode = (multiChViewMode_ == MultiChViewMode::SplitGrid);
    if (vnaSplitter_->IsShown() == splitMode) {
        vnaSplitter_->Show(!splitMode);
        vnaSplitGridPanel_->Show(splitMode);
        if (vnaTabSizer_ && vnaSplitter_->GetParent()) {
            vnaSplitter_->GetParent()->Layout();
        }
    }
    if (splitMode) {
        updateSplitGridPlots(fmt);
    }

    const auto& act = activeCore();
    const bool overlayMode = (multiChViewMode_ == MultiChViewMode::OverlayActiveSpan ||
                              multiChViewMode_ == MultiChViewMode::OverlayFullSpan);

    PlotConfig cfg;
    cfg.title = wxString::Format(wxT("[Ch%d] %s"), activeChannel_ + 1, tr(StrId::PlotVnaTitle));
    cfg.xLabel = tr(StrId::ColFreqMHz);
    cfg.y1Label = vnaFormatChoice_->GetString(fmtIdx);
    cfg.logX = activeCh().vnaLogX;
    cfg.y1PreferFixed = (fmt == VnaFormat::LogMag);
    const ManualYRange& yr = activeCh().vnaYRanges[fmtIdx];
    cfg.autoY1 = yr.autoScale;
    cfg.y1Min = yr.minVal;
    cfg.y1Max = yr.maxVal;

    if (multiChViewMode_ == MultiChViewMode::OverlayActiveSpan) {
        double sMHz = !act.currentSweep.empty() ? (act.currentSweep.freqHz.front() / 1e6) : act.startMHz;
        double eMHz = !act.currentSweep.empty() ? (act.currentSweep.freqHz.back() / 1e6) : act.stopMHz;
        if (cfg.logX && sMHz <= 0.0) {
            sMHz = 1e-6;
        }
        if (eMHz > sMHz) {
            cfg.autoX = false;
            cfg.xMinFixed = sMHz;
            cfg.xMaxFixed = eMHz;
        }
    }

    wxString actPrefix = overlayMode ? wxString::Format(wxT("Ch%d "), activeChannel_ + 1) : wxString();
    std::vector<PlotSeries> series;
    if (!act.currentSweep.empty()) {
        std::vector<double> xMHz(act.currentSweep.size());
        for (size_t i = 0; i < act.currentSweep.size(); ++i) {
            xMHz[i] = act.currentSweep.freqHz[i] / 1e6;
        }
        if (chkShowS11_->GetValue()) {
            PlotSeries s11;
            s11.name = actPrefix + wxT("S11");
            s11.x = xMHz;
            s11.y = computeVnaTrace(act.currentSweep.freqHz, act.currentSweep.s11, fmt);
            s11.color = wxColour(0, 114, 189);
            series.push_back(std::move(s11));
        }
        if (chkShowS21_->GetValue()) {
            PlotSeries s21;
            s21.name = actPrefix + wxT("S21");
            s21.x = xMHz;
            s21.y = computeVnaTrace(act.currentSweep.freqHz, act.currentSweep.s21, fmt);
            s21.color = wxColour(217, 83, 25);
            series.push_back(std::move(s21));
        }
        if (act.gateCfg.enabled && chkShowUngated_->GetValue()) {
            const auto& ug11 = (act.currentSweep.s11Cal.size() == act.currentSweep.size())
                                   ? act.currentSweep.s11Cal
                                   : act.currentSweep.s11;
            const auto& ug21 = (act.currentSweep.s21Cal.size() == act.currentSweep.size())
                                   ? act.currentSweep.s21Cal
                                   : act.currentSweep.s21;
            if (chkShowS11_->GetValue() &&
                (act.gateCfg.target == GateTarget::S11 || act.gateCfg.target == GateTarget::Both)) {
                PlotSeries u11;
                u11.name = actPrefix + tr(StrId::TraceUngated) + wxT(" S11");
                u11.x = xMHz;
                u11.y = computeVnaTrace(act.currentSweep.freqHz, ug11, fmt);
                u11.color = wxColour(135, 160, 185);
                u11.dashed = true;
                u11.lineWidth = 1;
                series.push_back(std::move(u11));
            }
            if (chkShowS21_->GetValue() &&
                (act.gateCfg.target == GateTarget::S21 || act.gateCfg.target == GateTarget::Both)) {
                PlotSeries u21;
                u21.name = actPrefix + tr(StrId::TraceUngated) + wxT(" S21");
                u21.x = xMHz;
                u21.y = computeVnaTrace(act.currentSweep.freqHz, ug21, fmt);
                u21.color = wxColour(210, 155, 130);
                u21.dashed = true;
                u21.lineWidth = 1;
                series.push_back(std::move(u21));
            }
        }
        if (act.hasRef && chkShowRef_->GetValue() && !act.refSweep.empty()) {
            std::vector<double> rxMHz(act.refSweep.size());
            for (size_t i = 0; i < act.refSweep.size(); ++i) {
                rxMHz[i] = act.refSweep.freqHz[i] / 1e6;
            }
            if (chkShowS11_->GetValue()) {
                PlotSeries r11;
                r11.name = actPrefix + wxT("Ref S11");
                r11.x = rxMHz;
                r11.y = computeVnaTrace(act.refSweep.freqHz, act.refSweep.s11, fmt);
                r11.color = wxColour(110, 145, 185);
                r11.dashed = true;
                r11.lineWidth = 1;
                series.push_back(std::move(r11));
            }
            if (chkShowS21_->GetValue()) {
                PlotSeries r21;
                r21.name = actPrefix + wxT("Ref S21");
                r21.x = rxMHz;
                r21.y = computeVnaTrace(act.refSweep.freqHz, act.refSweep.s21, fmt);
                r21.color = wxColour(200, 140, 115);
                r21.dashed = true;
                r21.lineWidth = 1;
                series.push_back(std::move(r21));
            }
        }
    }

    std::vector<SmithOverlayTrace> smithOverlays;
    if (overlayMode) {
        for (int i = 0; i < kMaxChannels; ++i) {
            if (i == activeChannel_) continue;
            const auto& oc = channels_[i].core;
            if (oc.currentSweep.empty()) continue;

            std::vector<double> oxMHz(oc.currentSweep.size());
            for (size_t k = 0; k < oc.currentSweep.size(); ++k) {
                oxMHz[k] = oc.currentSweep.freqHz[k] / 1e6;
            }
            if (chkShowS11_->GetValue()) {
                PlotSeries os11;
                os11.name = wxString::Format(wxT("Ch%d S11"), i + 1);
                os11.x = oxMHz;
                os11.y = computeVnaTrace(oc.currentSweep.freqHz, oc.currentSweep.s11, fmt);
                os11.color = overlayS11Color(i);
                os11.lineWidth = 2;
                series.push_back(std::move(os11));

                SmithOverlayTrace sov;
                sov.name = wxString::Format(wxT("Ch%d S11"), i + 1);
                sov.s11 = oc.currentSweep.s11;
                sov.color = overlayS11Color(i);
                smithOverlays.push_back(std::move(sov));
            }
            if (chkShowS21_->GetValue()) {
                PlotSeries os21;
                os21.name = wxString::Format(wxT("Ch%d S21"), i + 1);
                os21.x = oxMHz;
                os21.y = computeVnaTrace(oc.currentSweep.freqHz, oc.currentSweep.s21, fmt);
                os21.color = overlayS21Color(i);
                os21.lineWidth = 2;
                series.push_back(std::move(os21));
            }
        }
    }

    vnaPlot_->setConfig(cfg);
    if (act.currentSweep.empty() && !overlayMode) {
        vnaPlot_->clearMarkers();
        vnaPlot_->setSeries(std::move(series));
    } else {
        vnaPlot_->setSeries(std::move(series));
        if (!act.currentSweep.empty()) {
            bool anyActive = false;
            for (const auto& m : activeCh().vnaMarkers.markers) {
                if (m.active) { anyActive = true; break; }
            }
            if (!anyActive) {
                activeCh().vnaMarkers.markers = vnaPlot_->markers();
                activeCh().vnaMarkers.activeIdx = vnaPlot_->activeMarkerIndex();
            }
        }
    }

    smithPlot_->setTitle(wxString::Format(wxT("[Ch%d] %s"), activeChannel_ + 1, tr(StrId::PlotSmithTitle)));
    smithPlot_->setActiveTraceLabel(wxString::Format(wxT("Ch%d S11"), activeChannel_ + 1));
    smithPlot_->setOverlayTraces(std::move(smithOverlays));
    smithPlot_->setData(
        act.currentSweep.freqHz,
        act.currentSweep.s11,
        act.refSweep.s11,
        act.hasRef && chkShowRef_->GetValue(),
        act.z0Ohm);
}

bool MainFrame::saveSplitGridPng(const wxString& path) {
    const std::vector<int> vis = collectSplitGridChannels();
    const int rows = 2;
    const int cols = (vis.size() <= 2) ? 1 : 2;
    wxSize sz = vnaSplitGridPanel_->IsShown() ? vnaSplitGridPanel_->GetClientSize() : wxSize(1200, 800);
    int w = std::max(1100, sz.GetWidth());
    int h = std::max(720, sz.GetHeight());

    wxBitmap bmp(w, h, 24);
    wxMemoryDC fullDc(bmp);
    fullDc.SetBackground(wxBrush(wxColour(240, 244, 248)));
    fullDc.Clear();

    const int gap = 4;
    const int cellW = std::max(200, (w - gap * (cols - 1)) / cols);
    const int cellH = std::max(160, (h - gap * (rows - 1)) / rows);

    for (size_t idx = 0; idx < vis.size(); ++idx) {
        int ch = vis[idx];
        int r = static_cast<int>(idx) / cols;
        int c = static_cast<int>(idx) % cols;
        wxBitmap cellBmp(cellW, cellH, 24);
        wxMemoryDC cellDc(cellBmp);
        splitChPlots_[ch]->renderToDC(cellDc, cellW, cellH);
        cellDc.SelectObject(wxNullBitmap);
        fullDc.DrawBitmap(cellBmp, c * (cellW + gap), r * (cellH + gap), false);
    }
    fullDc.SelectObject(wxNullBitmap);
    return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

void MainFrame::updateImpedanceViews() {
    auto& st = activeCh();
    auto& c = st.core;
    int mIdx = std::max(0, impMethodChoice_->GetSelection());
    ImpedanceMethod method = static_cast<ImpedanceMethod>(mIdx);
    c.impMethod = method;
    st.currentImp = computeImpedanceSweep(c.currentSweep, method, c.z0Ohm);

    int pIdx = std::clamp(impPlotModeChoice_->GetSelection(), 0, 3);
    st.impPlotModeIdx = pIdx;
    st.impModelIdx = std::clamp(impModelChoice_->GetSelection(), 0, 1);
    if (chkImpLogX_) {
        st.impLogX = chkImpLogX_->GetValue();
    }

    PlotConfig cfg;
    cfg.title = wxString::Format(wxT("[Ch%d] %s"), activeChannel_ + 1, tr(StrId::PlotImpTitle));
    cfg.xLabel = tr(StrId::ColFreqMHz);
    cfg.logX = st.impLogX;
    const ManualYRange& y1r = st.impY1Ranges[pIdx];
    const ManualYRange& y2r = st.impY2Ranges[pIdx];
    cfg.autoY1 = y1r.autoScale;
    cfg.y1Min = y1r.minVal;
    cfg.y1Max = y1r.maxVal;
    cfg.autoY2 = y2r.autoScale;
    cfg.y2Min = y2r.minVal;
    cfg.y2Max = y2r.maxVal;

    std::vector<PlotSeries> series;
    if (!st.currentImp.empty()) {
        std::vector<double> xMHz(st.currentImp.size());
        for (size_t i = 0; i < st.currentImp.size(); ++i) {
            xMHz[i] = st.currentImp[i].freqHz / 1e6;
        }

        if (pIdx == 0) {
            cfg.logY1 = true;
            cfg.hasY2 = true;
            cfg.y1Label = wxT("|Z| (Ohm)");
            cfg.y2Label = wxT("Phase (deg)");
            PlotSeries zSer, phSer;
            zSer.name = wxT("|Z|");
            phSer.name = wxT("Phase");
            zSer.x = xMHz;
            phSer.x = xMHz;
            zSer.color = wxColour(0, 114, 189);
            phSer.color = wxColour(217, 83, 25);
            phSer.secondaryY = true;
            for (const auto& pt : st.currentImp) {
                zSer.y.push_back(std::max(1e-4, pt.magZ));
                phSer.y.push_back(pt.phaseDeg);
            }
            series.push_back(std::move(zSer));
            series.push_back(std::move(phSer));
        } else if (pIdx == 1) {
            bool parallel = (impModelChoice_->GetSelection() == 1);
            cfg.logY1 = false;
            cfg.hasY2 = true;
            cfg.y1Label = parallel ? wxT("Rp (Ohm)") : wxT("Rs (Ohm)");
            cfg.y2Label = parallel ? wxT("Xp (Ohm)") : wxT("Xs (Ohm)");
            PlotSeries rSer, xSer;
            rSer.name = parallel ? wxT("Rp") : wxT("Rs");
            xSer.name = parallel ? wxT("Xp") : wxT("Xs");
            rSer.x = xMHz;
            xSer.x = xMHz;
            rSer.color = wxColour(0, 114, 189);
            xSer.color = wxColour(217, 83, 25);
            xSer.secondaryY = true;
            for (const auto& pt : st.currentImp) {
                rSer.y.push_back(parallel ? pt.rp : pt.rs);
                xSer.y.push_back(parallel ? pt.xp : pt.xs);
            }
            series.push_back(std::move(rSer));
            series.push_back(std::move(xSer));
        } else if (pIdx == 2) {
            bool parallel = (impModelChoice_->GetSelection() == 1);
            cfg.logY1 = false;
            cfg.hasY2 = true;
            cfg.y1Label = parallel ? wxT("Lp (uH)") : wxT("Ls (uH)");
            cfg.y2Label = wxT("Q");
            PlotSeries lSer, qSer;
            lSer.name = parallel ? wxT("Lp(uH)") : wxT("Ls(uH)");
            qSer.name = wxT("Q");
            lSer.x = xMHz;
            qSer.x = xMHz;
            lSer.color = wxColour(0, 114, 189);
            qSer.color = wxColour(40, 150, 70);
            qSer.secondaryY = true;
            for (const auto& pt : st.currentImp) {
                lSer.y.push_back((parallel ? pt.lp : pt.ls) * 1e6);
                qSer.y.push_back(std::min(pt.q, 2000.0));
            }
            series.push_back(std::move(lSer));
            series.push_back(std::move(qSer));
        } else {
            bool parallel = (impModelChoice_->GetSelection() == 1);
            cfg.logY1 = false;
            cfg.hasY2 = true;
            cfg.y1Label = parallel ? wxT("Cp (pF)") : wxT("Cs (pF)");
            cfg.y2Label = wxT("D (tan d)");
            PlotSeries cSer, dSer;
            cSer.name = parallel ? wxT("Cp(pF)") : wxT("Cs(pF)");
            dSer.name = wxT("D");
            cSer.x = xMHz;
            dSer.x = xMHz;
            cSer.color = wxColour(0, 114, 189);
            dSer.color = wxColour(180, 70, 170);
            dSer.secondaryY = true;
            for (const auto& pt : st.currentImp) {
                cSer.y.push_back((parallel ? pt.cp : pt.cs) * 1e12);
                dSer.y.push_back(std::min(pt.d, 100.0));
            }
            series.push_back(std::move(cSer));
            series.push_back(std::move(dSer));
        }
    }

    impPlot_->setConfig(cfg);
    impPlot_->setSeries(std::move(series));

    double mx = impPlot_->markerX(0);
    if (mx <= 0.0 && !st.currentImp.empty()) {
        mx = st.currentImp[st.currentImp.size() / 2].freqHz / 1e6;
    }
    updateLcrReadout(mx);
}

void MainFrame::updateLcrReadout(double freqMHz) {
    const auto& impVec = activeCh().currentImp;
    if (impVec.empty()) {
        valLcrFreq_->SetLabel(wxT("---"));
        valLcrZ_->SetLabel(wxT("---"));
        valLcrR_->SetLabel(wxT("---"));
        valLcrX_->SetLabel(wxT("---"));
        valLcrL_->SetLabel(wxT("---"));
        valLcrC_->SetLabel(wxT("---"));
        valLcrQD_->SetLabel(wxT("---"));
        valLcrSrf_->SetLabel(wxT("---"));
        return;
    }

    double targetHz = freqMHz * 1e6;
    size_t bestIdx = 0;
    double bestDiff = std::abs(impVec[0].freqHz - targetHz);
    for (size_t i = 1; i < impVec.size(); ++i) {
        double d = std::abs(impVec[i].freqHz - targetHz);
        if (d < bestDiff) {
            bestDiff = d;
            bestIdx = i;
        }
    }

    const auto& pt = impVec[bestIdx];
    valLcrFreq_->SetLabel(wxString::FromUTF8(formatFreq(pt.freqHz).c_str()));
    valLcrZ_->SetLabel(wxString::Format(
        wxT("%s / %.2f deg"), wxString::FromUTF8(formatImpedance(pt.magZ).c_str()), pt.phaseDeg));
    valLcrR_->SetLabel(wxString::Format(
        wxT("%s / %s"),
        wxString::FromUTF8(formatImpedance(pt.rs).c_str()),
        wxString::FromUTF8(formatImpedance(pt.rp).c_str())));
    valLcrX_->SetLabel(wxString::Format(
        wxT("%s / %s"),
        wxString::FromUTF8(formatImpedance(pt.xs).c_str()),
        wxString::FromUTF8(formatImpedance(pt.xp).c_str())));
    valLcrL_->SetLabel(wxString::Format(
        wxT("%s / %s"),
        wxString::FromUTF8(formatInductance(pt.ls).c_str()),
        wxString::FromUTF8(formatInductance(pt.lp).c_str())));
    valLcrC_->SetLabel(wxString::Format(
        wxT("%s / %s"),
        wxString::FromUTF8(formatCapacitance(pt.cs).c_str()),
        wxString::FromUTF8(formatCapacitance(pt.cp).c_str())));
    valLcrQD_->SetLabel(wxString::Format(wxT("%.3f / %.4f"), pt.q, pt.d));

    auto srf = findSelfResonantFrequency(impVec);
    if (srf.has_value()) {
        valLcrSrf_->SetLabel(wxString::FromUTF8(formatFreq(*srf).c_str()));
    } else {
        valLcrSrf_->SetLabel(tr(StrId::SrfNone));
    }
}

void MainFrame::updateTdrView() {
    auto& st = activeCh();
    const auto& c = st.core;

    PlotConfig cfg;
    cfg.title = wxString::Format(wxT("[Ch%d] %s"), activeChannel_ + 1, tr(StrId::PlotTdrTitle));
    const bool useTime = (c.gateCfg.unit == GateUnit::TimeNs);
    cfg.xLabel = useTime ? tr(StrId::AxisTimeNs) : tr(StrId::AxisDistanceM);
    cfg.y1Label = tr(StrId::AxisAmplitude);
    cfg.autoY1 = st.tdrYRange.autoScale;
    cfg.y1Min = st.tdrYRange.minVal;
    cfg.y1Max = st.tdrYRange.maxVal;

    std::vector<PlotSeries> series;
    if (c.currentSweep.size() >= 4) {
        double vf = 0.66;
        txtTdrVf_->GetValue().ToDouble(&vf);
        vf = std::clamp(vf, 0.05, 1.0);
        const int winIdx = std::clamp(tdrWinChoice_->GetSelection(), 0, 2);
        const int modeIdx = std::clamp(tdrModeChoice_->GetSelection(), 0, 2);
        st.tdrWinIdx = winIdx;
        st.tdrModeIdx = modeIdx;
        WindowType win = static_cast<WindowType>(winIdx);
        const bool isTx = (c.gateCfg.target == GateTarget::S21);

        const auto& ungatedS = isTx
            ? ((c.currentSweep.s21Cal.size() == c.currentSweep.size()) ? c.currentSweep.s21Cal : c.currentSweep.s21)
            : ((c.currentSweep.s11Cal.size() == c.currentSweep.size()) ? c.currentSweep.s11Cal : c.currentSweep.s11);
        const auto& gatedS = isTx ? c.currentSweep.s21 : c.currentSweep.s11;

        TdrResult tdrUg = computeTdr(c.currentSweep.freqHz, ungatedS, vf, win, isTx);
        if (!tdrUg.distanceM.empty()) {
            auto pickY = [&](const TdrResult& r) -> const std::vector<double>& {
                if (modeIdx == 1) return r.step;
                if (modeIdx == 2) return r.bandpassMag;
                return r.impulse;
            };
            const auto& xVecUg = useTime ? tdrUg.timeNs : tdrUg.distanceM;

            if (c.gateCfg.enabled) {
                PlotSeries sUg;
                sUg.name = tr(StrId::TraceUngated);
                sUg.x = xVecUg;
                sUg.y = pickY(tdrUg);
                sUg.color = wxColour(140, 150, 165);
                sUg.dashed = true;
                sUg.lineWidth = 1;
                series.push_back(std::move(sUg));

                TdrResult tdrG = computeTdr(c.currentSweep.freqHz, gatedS, vf, win, isTx);
                PlotSeries sG;
                sG.name = tr(StrId::TraceGated);
                sG.x = useTime ? tdrG.timeNs : tdrG.distanceM;
                sG.y = pickY(tdrG);
                sG.color = wxColour(0, 114, 189);
                series.push_back(std::move(sG));

                double pkPos = (modeIdx == 2)
                    ? (useTime ? tdrG.bandpassPeakTimeNs : tdrG.bandpassPeakDistanceM)
                    : (useTime ? gateValueToTimeSec(tdrG.peakDistanceM, GateUnit::DistanceM, vf, isTx) * 1e9 : tdrG.peakDistanceM);
                double pkVal = (modeIdx == 2) ? tdrG.bandpassPeakValue : tdrG.peakValue;
                valTdrPeak_->SetLabel(wxString::Format(
                    wxT("%.3f %s (amp=%.3f)"), pkPos, useTime ? wxT("ns") : wxT("m"), pkVal));
            } else {
                PlotSeries s;
                if (modeIdx == 1) s.name = tr(StrId::TdrStep);
                else if (modeIdx == 2) s.name = tr(StrId::TdrBandpassEnv);
                else s.name = tr(StrId::TdrImpulse);
                s.x = xVecUg;
                s.y = pickY(tdrUg);
                s.color = wxColour(0, 114, 189);
                series.push_back(std::move(s));

                double pkPos = (modeIdx == 2)
                    ? (useTime ? tdrUg.bandpassPeakTimeNs : tdrUg.bandpassPeakDistanceM)
                    : (useTime ? gateValueToTimeSec(tdrUg.peakDistanceM, GateUnit::DistanceM, vf, isTx) * 1e9 : tdrUg.peakDistanceM);
                double pkVal = (modeIdx == 2) ? tdrUg.bandpassPeakValue : tdrUg.peakValue;
                valTdrPeak_->SetLabel(wxString::Format(
                    wxT("%.3f %s (amp=%.3f)"), pkPos, useTime ? wxT("ns") : wxT("m"), pkVal));
            }
        } else {
            valTdrPeak_->SetLabel(wxT("---"));
        }
    } else {
        valTdrPeak_->SetLabel(wxT("---"));
    }

    cfg.highlightBand.enabled = c.gateCfg.enabled;
    cfg.highlightBand.draggable = c.gateCfg.enabled;
    cfg.highlightBand.xStart = c.gateCfg.startValue;
    cfg.highlightBand.xStop = c.gateCfg.stopValue;
    if (c.gateCfg.mode == GateMode::Bandpass) {
        cfg.highlightBand.fillColor = wxColour(40, 180, 90, 48);
        cfg.highlightBand.borderColor = wxColour(20, 140, 60);
    } else {
        cfg.highlightBand.fillColor = wxColour(220, 60, 60, 48);
        cfg.highlightBand.borderColor = wxColour(190, 35, 35);
    }

    tdrPlot_->setConfig(cfg);
    tdrPlot_->setSeries(std::move(series));
}

void MainFrame::updateDataTable() {
    dataTable_->Freeze();
    dataTable_->DeleteAllItems();

    const auto& sw = activeCore().currentSweep;
    const auto& impVec = activeCh().currentImp;
    if (!sw.empty()) {
        auto s11Db = computeVnaTrace(sw.freqHz, sw.s11, VnaFormat::LogMag);
        auto s11Deg = computeVnaTrace(sw.freqHz, sw.s11, VnaFormat::PhaseDeg);
        auto vswr = computeVnaTrace(sw.freqHz, sw.s11, VnaFormat::VSWR);
        auto s21Db = computeVnaTrace(sw.freqHz, sw.s21, VnaFormat::LogMag);
        auto s21Deg = computeVnaTrace(sw.freqHz, sw.s21, VnaFormat::PhaseDeg);

        for (size_t i = 0; i < sw.size(); ++i) {
            long row = dataTable_->InsertItem(static_cast<long>(i), wxString::Format(wxT("%zu"), i));
            dataTable_->SetItem(row, 1, wxString::Format(wxT("%.4f"), sw.freqHz[i] / 1e6));
            dataTable_->SetItem(row, 2, wxString::Format(wxT("%.2f"), s11Db[i]));
            dataTable_->SetItem(row, 3, wxString::Format(wxT("%.1f"), s11Deg[i]));
            dataTable_->SetItem(row, 4, wxString::Format(wxT("%.2f"), vswr[i]));
            dataTable_->SetItem(row, 5, wxString::Format(wxT("%.2f"), s21Db[i]));
            dataTable_->SetItem(row, 6, wxString::Format(wxT("%.1f"), s21Deg[i]));

            if (i < impVec.size()) {
                const auto& imp = impVec[i];
                dataTable_->SetItem(row, 7, wxString::Format(wxT("%.2f"), imp.magZ));
                dataTable_->SetItem(row, 8, wxString::Format(wxT("%.1f"), imp.phaseDeg));
                dataTable_->SetItem(row, 9, wxString::Format(wxT("%.2f"), imp.rs));
                dataTable_->SetItem(row, 10, wxString::Format(wxT("%.2f"), imp.xs));
                wxString lcStr = (imp.xs >= 0.0)
                    ? wxString::FromUTF8(formatInductance(imp.ls).c_str())
                    : wxString::FromUTF8(formatCapacitance(imp.cs).c_str());
                dataTable_->SetItem(row, 11, lcStr);
                dataTable_->SetItem(row, 12, wxString::Format(wxT("%.2f"), imp.q));
                dataTable_->SetItem(row, 13, wxString::Format(wxT("%.4f"), imp.d));
            }
        }
    }
    dataTable_->Thaw();
}

void MainFrame::updateCalButtonLabels() {
    const auto& cal = activeCore().calData;
    auto fmtBtn = [](StrId id, bool done) {
        return tr(id) + (done ? wxT(" [OK]") : wxT(""));
    };
    btnCalOpen_->SetLabel(fmtBtn(StrId::BtnOpen, cal.hasOpen));
    btnCalShort_->SetLabel(fmtBtn(StrId::BtnShort, cal.hasShort));
    btnCalLoad_->SetLabel(fmtBtn(StrId::BtnLoad, cal.hasLoad));
    btnCalIso_->SetLabel(fmtBtn(StrId::BtnIso, cal.hasIso));
    btnCalThru_->SetLabel(fmtBtn(StrId::BtnThru, cal.hasThru));
    updateLeftPanelLayout();
}

void MainFrame::updateCalibrationStatus() {
    const auto& cal = activeCore().calData;
    const auto& sw = activeCore().currentSweep;
    wxString status;
    bool ready = false;
    if (cal.canApply1Port() && cal.canApply2Port()) {
        status = tr(StrId::CalReady2Port);
        ready = true;
    } else if (cal.canApply1Port()) {
        status = tr(StrId::CalReady1Port);
        ready = true;
    } else if (cal.canApplyTrl()) {
        status = tr(StrId::CalReadyTrl);
        ready = true;
    } else {
        status = tr(StrId::CalUncalibrated);
    }

    if (!cal.calKit.isAllIdeal()) {
        wxString kitShort = wxString::FromUTF8(cal.calKit.name.c_str());
        if (kitShort.length() > 14) {
            kitShort = kitShort.Left(13) + wxT("...");
        }
        status += wxT(" [") + kitShort + wxT("]");
    }
    if (cal.canApplyTrl() && cal.canApply1Port()) {
        status += wxT(" [+TRL]");
    }

    lblCalStatus_->SetLabel(status);
    lblCalStatus_->SetForegroundColour(ready ? wxColour(20, 120, 45) : wxColour(120, 90, 20));

    wxString tip = wxT("Cal Kit: ") + wxString::FromUTF8(cal.calKit.name.c_str());
    if (cal.canApplyTrl()) {
        tip += wxT("\nTRL: ") + wxString::FromUTF8(cal.trl.statusSummary.c_str());
    }
    if (!sw.empty()) {
        std::string warn;
        if (cal.calKit.checkSweepFreqWarnings(sw.freqHz.front(), sw.freqHz.back(), warn) &&
            !warn.empty()) {
            tip += wxT("\n") + wxString::FromUTF8(warn.c_str());
        }
    }
    lblCalStatus_->SetToolTip(tip);
}

void MainFrame::onSelectChannelBtn(wxCommandEvent& evt) {
    int chIdx = evt.GetId() - ID_BTN_CH1;
    switchActiveChannel(chIdx);
}

void MainFrame::onSelectChannelMenu(wxCommandEvent& evt) {
    int chIdx = evt.GetId() - ID_MENU_CH1;
    switchActiveChannel(chIdx);
}

void MainFrame::onAltSweepToggle(wxCommandEvent& evt) {
    if (evt.GetId() == ID_MENU_ALT_SWEEP) {
        if (auto* item = GetMenuBar()->FindItem(ID_MENU_ALT_SWEEP)) {
            altSweepEnabled_ = item->IsChecked();
        }
    } else {
        altSweepEnabled_ = chkAltSweep_->GetValue();
    }
    // Ensure at least activeChannel_ is checked if user turns on Alt Sweep when all are unchecked
    if (altSweepEnabled_) {
        bool anyOn = false;
        for (int i = 0; i < kMaxChannels; ++i) {
            if (channels_[i].core.sweepEnabled) { anyOn = true; break; }
        }
        if (!anyOn) {
            channels_[activeChannel_].core.sweepEnabled = true;
        }
    }
    updateChannelUiIndicators();
    syncSharedSweepConfig();
    if (multiChViewMode_ == MultiChViewMode::SplitGrid) {
        updateVnaPlots();
    }
}

void MainFrame::onAltTargetToggle(wxCommandEvent& evt) {
    int id = evt.GetId();
    int chIdx = -1;
    bool checked = false;
    if (id >= ID_CHK_ALT_CH1 && id <= ID_CHK_ALT_CH4) {
        chIdx = id - ID_CHK_ALT_CH1;
        checked = chkChanSweep_[chIdx]->GetValue();
    } else if (id >= ID_MENU_ALT_TGT_1 && id <= ID_MENU_ALT_TGT_4) {
        chIdx = id - ID_MENU_ALT_TGT_1;
        if (auto* item = GetMenuBar()->FindItem(id)) {
            checked = item->IsChecked();
        }
    }
    if (chIdx >= 0 && chIdx < kMaxChannels) {
        channels_[chIdx].core.sweepEnabled = checked;
        updateChannelUiIndicators();
        syncSharedSweepConfig();
        if (multiChViewMode_ == MultiChViewMode::SplitGrid) {
            updateVnaPlots();
        }
    }
}

void MainFrame::onCopyChannelBtn(wxCommandEvent&) {
    wxMenu popup;
    for (int i = 0; i < kMaxChannels; ++i) {
        if (i == activeChannel_) continue;
        wxString chName = wxString::Format(wxT("Ch%d"), i + 1);
        popup.Append(ID_CHAN_COPY_WITH_CAL_1 + i, wxString::Format(tr(StrId::MenuCopyWithCalFmt), chName));
    }
    popup.AppendSeparator();
    for (int i = 0; i < kMaxChannels; ++i) {
        if (i == activeChannel_) continue;
        wxString chName = wxString::Format(wxT("Ch%d"), i + 1);
        popup.Append(ID_CHAN_COPY_NO_CAL_1 + i, wxString::Format(tr(StrId::MenuCopyNoCalFmt), chName));
    }
    PopupMenu(&popup);
}

void MainFrame::onCopyChannelMenuItem(wxCommandEvent& evt) {
    int id = evt.GetId();
    if (id >= ID_CHAN_COPY_WITH_CAL_1 && id <= ID_CHAN_COPY_WITH_CAL_4) {
        copyChannelTo(activeChannel_, id - ID_CHAN_COPY_WITH_CAL_1, true);
    } else if (id >= ID_CHAN_COPY_NO_CAL_1 && id <= ID_CHAN_COPY_NO_CAL_4) {
        copyChannelTo(activeChannel_, id - ID_CHAN_COPY_NO_CAL_1, false);
    }
}

void MainFrame::onResetChannelCmd(wxCommandEvent&) {
    resetActiveChannel(true);
}

void MainFrame::onMultiChViewChanged(wxCommandEvent&) {
    int sel = std::clamp(chViewChoice_->GetSelection(), 0, 3);
    multiChViewMode_ = static_cast<MultiChViewMode>(sel);
    updateVnaPlots();
}

void MainFrame::onRefreshPorts(wxCommandEvent&) {
    refreshPorts();
}

void MainFrame::onConnectClick(wxCommandEvent&) {
    if (device_.isConnected()) {
        stopWorker();
        device_.disconnect();
        btnConnect_->SetLabel(tr(StrId::BtnConnect));
        lblConnStatus_->SetLabel(tr(StrId::StatusDisconnected));
        lblConnStatus_->SetForegroundColour(wxColour(150, 40, 40));
        lblDevInfo_->SetLabel(wxT(""));
        updateLeftPanelLayout();
        return;
    }

    int sel = portChoice_->GetSelection();
    if (sel == wxNOT_FOUND || sel >= static_cast<int>(ports_.size())) {
        refreshPorts();
        sel = portChoice_->GetSelection();
    }
    if (sel == wxNOT_FOUND || sel >= static_cast<int>(ports_.size())) {
        wxMessageBox(wxT("No COM port selected."), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }

    std::string err;
    if (!device_.connect(ports_[sel].portName, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }

    const auto& info = device_.deviceInfo();
    btnConnect_->SetLabel(tr(StrId::BtnDisconnect));
    lblConnStatus_->SetLabel(tr(StrId::StatusConnected) + wxT(" (") +
                             wxString::FromUTF8(ports_[sel].portName.c_str()) + wxT(")"));
    lblConnStatus_->SetForegroundColour(wxColour(20, 125, 45));
    lblDevInfo_->SetLabel(wxString::FromUTF8(info.summaryString().c_str()));
    updateLeftPanelLayout();
}

void MainFrame::onSingleSweep(wxCommandEvent&) { startWorker(WorkerTask::SingleSweep); }
void MainFrame::onContSweep(wxCommandEvent&) { startWorker(WorkerTask::ContinuousSweep); }
void MainFrame::onStopSweep(wxCommandEvent&) { stopRequested_.store(true); }

void MainFrame::onStoreRef(wxCommandEvent&) {
    auto& c = activeCore();
    if (!c.currentSweep.empty()) {
        c.refSweep = c.currentSweep;
        c.hasRef = true;
        updateVnaPlots();
    }
}

void MainFrame::onClearRef(wxCommandEvent&) {
    auto& c = activeCore();
    c.hasRef = false;
    c.refSweep.clear();
    updateVnaPlots();
}

void MainFrame::onCaptureCal(wxCommandEvent& evt) {
    switch (evt.GetId()) {
        case ID_CAL_OPEN: startWorker(WorkerTask::CaptureOpen); break;
        case ID_CAL_SHORT: startWorker(WorkerTask::CaptureShort); break;
        case ID_CAL_LOAD: startWorker(WorkerTask::CaptureLoad); break;
        case ID_CAL_ISO: startWorker(WorkerTask::CaptureIso); break;
        case ID_CAL_THRU: startWorker(WorkerTask::CaptureThru); break;
        default: break;
    }
}

void MainFrame::onResetCal(wxCommandEvent&) {
    activeCore().calData.clear();
    updateCalButtonLabels();
    updateCalibrationStatus();
    recomputeAndRefreshViews();
}

void MainFrame::onApplyCalToggle(wxCommandEvent& evt) {
    if (updatingChannelUi_) return;
    bool checked = chkApplyCal_->GetValue();
    if (evt.GetId() == ID_CAL_APPLY) {
        if (auto* item = GetMenuBar()->FindItem(ID_CAL_APPLY)) {
            checked = item->IsChecked();
            chkApplyCal_->SetValue(checked);
        }
    } else if (auto* item = GetMenuBar()->FindItem(ID_CAL_APPLY)) {
        item->Check(checked);
    }
    activeCore().calData.enabled = checked;
    recomputeAndRefreshViews();
}

void MainFrame::onCalParamChanged(wxCommandEvent&) {
    if (updatingChannelUi_) return;
    saveUiToChannel(activeChannel_);
    syncSharedSweepConfig();
    recomputeAndRefreshViews();
}

void MainFrame::syncVnaScaleControls() {
    updatingScaleFields_ = true;
    int fmtIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    syncYRangeWidgets(activeCh().vnaYRanges[fmtIdx], chkVnaAutoY_, txtVnaYMin_, txtVnaYMax_);
    updatingScaleFields_ = false;
}

void MainFrame::syncImpScaleControls() {
    updatingScaleFields_ = true;
    int pIdx = std::clamp(impPlotModeChoice_->GetSelection(), 0, 3);
    syncYRangeWidgets(activeCh().impY1Ranges[pIdx], chkImpAutoY1_, txtImpY1Min_, txtImpY1Max_);
    syncYRangeWidgets(activeCh().impY2Ranges[pIdx], chkImpAutoY2_, txtImpY2Min_, txtImpY2Max_);
    updatingScaleFields_ = false;
}

void MainFrame::syncTdrScaleControls() {
    updatingScaleFields_ = true;
    syncYRangeWidgets(activeCh().tdrYRange, chkTdrAutoY_, txtTdrYMin_, txtTdrYMax_);
    updatingScaleFields_ = false;
}

void MainFrame::onVnaDisplayChanged(wxCommandEvent&) {
    if (updatingChannelUi_) return;
    saveUiToChannel(activeChannel_);
    updateVnaPlots();
}

void MainFrame::onVnaFormatChanged(wxCommandEvent&) {
    if (updatingChannelUi_) return;
    activeCh().vnaFormatIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    syncVnaScaleControls();
    updateVnaPlots();
}

void MainFrame::onVnaScaleChanged(wxCommandEvent&) {
    if (updatingScaleFields_ || updatingChannelUi_) return;
    int fmtIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    ManualYRange& r = activeCh().vnaYRanges[fmtIdx];
    const bool newAuto = chkVnaAutoY_->GetValue();
    if (newAuto != r.autoScale) {
        r.autoScale = newAuto;
        XYPlotPanel* srcPlot = (multiChViewMode_ == MultiChViewMode::SplitGrid)
                                   ? splitChPlots_[activeChannel_]
                                   : vnaPlot_;
        seedRangeFromPlotIfNeeded(r, srcPlot->lastY1Min(), srcPlot->lastY1Max());
        syncVnaScaleControls();
        updateVnaPlots();
        return;
    }
    if (!r.autoScale && tryParseYRange(txtVnaYMin_, txtVnaYMax_, false, r)) {
        updateVnaPlots();
    }
}

void MainFrame::onAutoScaleVna(wxCommandEvent&) {
    int fmtIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    activeCh().vnaYRanges[fmtIdx].autoScale = true;
    syncVnaScaleControls();
    updateVnaPlots();
}

void MainFrame::onImpedanceChanged(wxCommandEvent&) {
    if (updatingChannelUi_) return;
    if (chkImpLogX_) {
        activeCh().impLogX = chkImpLogX_->GetValue();
    }
    syncImpScaleControls();
    updateImpedanceViews();
    updateDataTable();
}

void MainFrame::onImpScaleChanged(wxCommandEvent&) {
    if (updatingScaleFields_ || updatingChannelUi_) return;
    int pIdx = std::clamp(impPlotModeChoice_->GetSelection(), 0, 3);
    ManualYRange& y1r = activeCh().impY1Ranges[pIdx];
    ManualYRange& y2r = activeCh().impY2Ranges[pIdx];
    const bool newAuto1 = chkImpAutoY1_->GetValue();
    const bool newAuto2 = chkImpAutoY2_->GetValue();
    if (newAuto1 != y1r.autoScale || newAuto2 != y2r.autoScale) {
        if (newAuto1 != y1r.autoScale) {
            y1r.autoScale = newAuto1;
            seedRangeFromPlotIfNeeded(y1r, impPlot_->lastY1Min(), impPlot_->lastY1Max());
        }
        if (newAuto2 != y2r.autoScale) {
            y2r.autoScale = newAuto2;
            seedRangeFromPlotIfNeeded(y2r, impPlot_->lastY2Min(), impPlot_->lastY2Max());
        }
        syncImpScaleControls();
        updateImpedanceViews();
        return;
    }
    bool changed = false;
    if (!y1r.autoScale && tryParseYRange(txtImpY1Min_, txtImpY1Max_, (pIdx == 0), y1r)) {
        changed = true;
    }
    if (!y2r.autoScale && tryParseYRange(txtImpY2Min_, txtImpY2Max_, false, y2r)) {
        changed = true;
    }
    if (changed) {
        updateImpedanceViews();
    }
}

void MainFrame::onTdrChanged(wxCommandEvent&) {
    if (updatingChannelUi_) return;
    recomputeAndRefreshViews(false);
}

void MainFrame::onTdrScaleChanged(wxCommandEvent&) {
    if (updatingScaleFields_ || updatingChannelUi_) return;
    ManualYRange& trange = activeCh().tdrYRange;
    const bool newAuto = chkTdrAutoY_->GetValue();
    if (newAuto != trange.autoScale) {
        trange.autoScale = newAuto;
        seedRangeFromPlotIfNeeded(trange, tdrPlot_->lastY1Min(), tdrPlot_->lastY1Max());
        syncTdrScaleControls();
        updateTdrView();
        return;
    }
    if (!trange.autoScale && tryParseYRange(txtTdrYMin_, txtTdrYMax_, false, trange)) {
        updateTdrView();
    }
}

void MainFrame::syncGateControlsFromConfig() {
    const auto& g = activeCore().gateCfg;
    updatingGateFields_ = true;
    chkGateEnable_->SetValue(g.enabled);
    if (gateModeChoice_->GetCount() > 0) gateModeChoice_->SetSelection(static_cast<int>(g.mode));
    if (gateShapeChoice_->GetCount() > 0) gateShapeChoice_->SetSelection(static_cast<int>(g.shape));
    if (gateTargetChoice_->GetCount() > 0) gateTargetChoice_->SetSelection(static_cast<int>(g.target));
    if (gateUnitChoice_->GetCount() > 0) gateUnitChoice_->SetSelection(static_cast<int>(g.unit));
    chkGateEdgeNorm_->SetValue(g.edgeRenormalize);
    txtGateStart_->SetValue(wxString::Format(wxT("%.3f"), g.startValue));
    txtGateStop_->SetValue(wxString::Format(wxT("%.3f"), g.stopValue));
    updatingGateFields_ = false;
}

void MainFrame::parseGateControlsIntoConfig() {
    if (updatingGateFields_ || updatingChannelUi_) return;
    auto& g = activeCore().gateCfg;
    g.enabled = chkGateEnable_->GetValue();
    g.mode = static_cast<GateMode>(std::clamp(gateModeChoice_->GetSelection(), 0, 1));
    g.shape = static_cast<GateShape>(std::clamp(gateShapeChoice_->GetSelection(), 0, 3));
    g.target = static_cast<GateTarget>(std::clamp(gateTargetChoice_->GetSelection(), 0, 2));
    g.unit = static_cast<GateUnit>(std::clamp(gateUnitChoice_->GetSelection(), 0, 1));
    g.edgeRenormalize = chkGateEdgeNorm_->GetValue();

    double vf = 0.66;
    if (txtTdrVf_->GetValue().ToDouble(&vf)) {
        g.velocityFactor = std::clamp(vf, 0.05, 1.0);
    }
    double v0 = g.startValue;
    double v1 = g.stopValue;
    if (txtGateStart_->GetValue().ToDouble(&v0)) {
        g.startValue = v0;
    }
    if (txtGateStop_->GetValue().ToDouble(&v1)) {
        g.stopValue = v1;
    }
}

void MainFrame::onGateChanged(wxCommandEvent&) {
    if (updatingGateFields_ || updatingChannelUi_) return;
    parseGateControlsIntoConfig();
    recomputeAndRefreshViews(true);
}

void MainFrame::onGateUnitChanged(wxCommandEvent&) {
    if (updatingGateFields_ || updatingChannelUi_) return;
    auto& g = activeCore().gateCfg;
    GateUnit oldUnit = g.unit;
    GateUnit newUnit = static_cast<GateUnit>(std::clamp(gateUnitChoice_->GetSelection(), 0, 1));
    if (oldUnit != newUnit) {
        double vf = 0.66;
        if (txtTdrVf_->GetValue().ToDouble(&vf)) {
            g.velocityFactor = std::clamp(vf, 0.05, 1.0);
        }
        bool isTx = (g.target == GateTarget::S21);
        double t0 = gateValueToTimeSec(g.startValue, oldUnit, g.velocityFactor, isTx);
        double t1 = gateValueToTimeSec(g.stopValue, oldUnit, g.velocityFactor, isTx);
        g.unit = newUnit;
        g.startValue = timeSecToGateValue(t0, newUnit, g.velocityFactor, isTx);
        g.stopValue = timeSecToGateValue(t1, newUnit, g.velocityFactor, isTx);
        syncGateControlsFromConfig();
    }
    recomputeAndRefreshViews(true);
}

void MainFrame::onGateToPeak(wxCommandEvent&) {
    auto& c = activeCore();
    if (c.currentSweep.size() < 4) return;
    double vf = 0.66;
    if (txtTdrVf_->GetValue().ToDouble(&vf)) {
        c.gateCfg.velocityFactor = std::clamp(vf, 0.05, 1.0);
    }
    WindowType win = static_cast<WindowType>(std::clamp(tdrWinChoice_->GetSelection(), 0, 2));
    bool isTx = (c.gateCfg.target == GateTarget::S21);
    const auto& ugS = isTx
        ? ((c.currentSweep.s21Cal.size() == c.currentSweep.size()) ? c.currentSweep.s21Cal : c.currentSweep.s21)
        : ((c.currentSweep.s11Cal.size() == c.currentSweep.size()) ? c.currentSweep.s11Cal : c.currentSweep.s11);
    TdrResult r = computeTdr(c.currentSweep.freqHz, ugS, c.gateCfg.velocityFactor, win, isTx);
    if (r.distanceM.empty()) return;

    const bool useTime = (c.gateCfg.unit == GateUnit::TimeNs);
    double center = (tdrModeChoice_->GetSelection() == 2)
        ? (useTime ? r.bandpassPeakTimeNs : r.bandpassPeakDistanceM)
        : (useTime ? gateValueToTimeSec(r.peakDistanceM, GateUnit::DistanceM, c.gateCfg.velocityFactor, isTx) * 1e9
                   : r.peakDistanceM);
    double freqSpan = c.currentSweep.freqHz.back() - c.currentSweep.freqHz.front();
    double resTimeSec = (freqSpan > 0.0) ? (3.0 / freqSpan) : 2e-9;
    double halfWidth = timeSecToGateValue(resTimeSec, c.gateCfg.unit, c.gateCfg.velocityFactor, isTx);
    halfWidth = std::max(halfWidth, useTime ? 1.5 : 0.25);

    c.gateCfg.enabled = true;
    c.gateCfg.startValue = std::max(0.0, center - halfWidth);
    c.gateCfg.stopValue = center + halfWidth;
    syncGateControlsFromConfig();
    recomputeAndRefreshViews(true);
}

void MainFrame::onStartStopKillFocus(wxFocusEvent& evt) {
    syncCenterSpanFromStartStop();
    evt.Skip();
}

void MainFrame::onCenterSpanKillFocus(wxFocusEvent& evt) {
    syncStartStopFromCenterSpan();
    evt.Skip();
}

void MainFrame::onImportTouchstone(wxCommandEvent&) {
    wxFileDialog dlg(
        this, tr(StrId::MenuImportTouchstone), wxEmptyString, wxEmptyString,
        wxT("Touchstone (*.s1p;*.s2p)|*.s1p;*.s2p|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    SweepData loaded;
    std::string err;
    double importedZ0 = 0.0;
    std::string path(dlg.GetPath().ToUTF8());
    if (!importTouchstone(path, loaded, err, &importedZ0)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    auto& c = activeCore();
    if (importedZ0 > 0.0) {
        c.z0Ohm = importedZ0;
        txtZ0_->SetValue(wxString::Format(wxT("%.6g"), c.z0Ohm));
    }
    c.currentSweep = std::move(loaded);
    recomputeAndRefreshViews();
    SetStatusText(wxString::Format(wxT("[Ch%d] %s"), activeChannel_ + 1, tr(StrId::MsgImported)), 0);
}

void MainFrame::onExportS1P(wxCommandEvent&) {
    const auto& c = activeCore();
    if (c.currentSweep.empty()) {
        wxMessageBox(tr(StrId::MsgNoData), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    wxFileDialog dlg(this, tr(StrId::MenuExportS1P), wxEmptyString,
                     wxString::Format(wxT("ch%d_measurement.s1p"), activeChannel_ + 1),
                     wxT("Touchstone S1P (*.s1p)|*.s1p"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    std::string gateNote = c.gateCfg.enabled ? describeTimeGate(c.gateCfg) : "";
    if (!exportTouchstoneS1P(std::string(dlg.GetPath().ToUTF8()), c.currentSweep, c.z0Ohm, err, gateNote)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgExported), 0);
}

void MainFrame::onExportS2P(wxCommandEvent&) {
    const auto& c = activeCore();
    if (c.currentSweep.empty()) {
        wxMessageBox(tr(StrId::MsgNoData), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    wxFileDialog dlg(this, tr(StrId::MenuExportS2P), wxEmptyString,
                     wxString::Format(wxT("ch%d_measurement.s2p"), activeChannel_ + 1),
                     wxT("Touchstone S2P (*.s2p)|*.s2p"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    std::string gateNote = c.gateCfg.enabled ? describeTimeGate(c.gateCfg) : "";
    if (!exportTouchstoneS2P(std::string(dlg.GetPath().ToUTF8()), c.currentSweep, c.z0Ohm, err, gateNote)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgExported), 0);
}

void MainFrame::onExportCsv(wxCommandEvent&) {
    const auto& c = activeCore();
    if (c.currentSweep.empty()) {
        wxMessageBox(tr(StrId::MsgNoData), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    wxFileDialog dlg(this, tr(StrId::MenuExportCsv), wxEmptyString,
                     wxString::Format(wxT("ch%d_measurement.csv"), activeChannel_ + 1),
                     wxT("CSV (*.csv)|*.csv"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    std::string gateNote = c.gateCfg.enabled ? describeTimeGate(c.gateCfg) : "";
    if (!exportCsv(std::string(dlg.GetPath().ToUTF8()), c.currentSweep, activeCh().currentImp, err, gateNote)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgExported), 0);
}

void MainFrame::onExportPng(wxCommandEvent&) {
    wxFileDialog dlg(this, tr(StrId::MenuExportPlotPng), wxEmptyString, wxT("plot.png"),
                     wxT("PNG Image (*.png)|*.png"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    int page = notebook_->GetSelection();
    bool ok = false;
    if (page == 0) {
        if (multiChViewMode_ == MultiChViewMode::SplitGrid) {
            ok = saveSplitGridPng(dlg.GetPath());
        } else {
            ok = vnaPlot_->savePng(dlg.GetPath());
        }
    } else if (page == 1) {
        ok = impPlot_->savePng(dlg.GetPath());
    } else if (page == 2) {
        ok = tdrPlot_->savePng(dlg.GetPath());
    } else {
        ok = smithPlot_->savePng(dlg.GetPath());
    }

    if (!ok) {
        wxMessageBox(wxT("Failed to save PNG image."), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgExported), 0);
}

void MainFrame::onExportSmithPng(wxCommandEvent&) {
    wxFileDialog dlg(this, tr(StrId::MenuExportSmithPng), wxEmptyString, wxT("smith_chart.png"),
                     wxT("PNG Image (*.png)|*.png"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    if (!smithPlot_->savePng(dlg.GetPath())) {
        wxMessageBox(wxT("Failed to save PNG image."), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgExported), 0);
}

void MainFrame::onSaveCalFile(wxCommandEvent&) {
    wxFileDialog dlg(this, tr(StrId::MenuCalSave), wxEmptyString,
                     wxString::Format(wxT("nanolite_ch%d.cal"), activeChannel_ + 1),
                     wxT("Calibration (*.cal)|*.cal"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    if (!activeCore().calData.saveToFile(std::string(dlg.GetPath().ToUTF8()), err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(wxString::Format(wxT("[Ch%d] %s"), activeChannel_ + 1, tr(StrId::MsgCalSaved)), 0);
}

void MainFrame::onLoadCalFile(wxCommandEvent&) {
    wxFileDialog dlg(this, tr(StrId::MenuCalLoadFile), wxEmptyString, wxEmptyString,
                     wxT("Calibration (*.cal)|*.cal"), wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    auto& cal = activeCore().calData;
    if (!cal.loadFromFile(std::string(dlg.GetPath().ToUTF8()), err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    chkApplyCal_->SetValue(cal.enabled);
    if (auto* item = GetMenuBar()->FindItem(ID_CAL_APPLY)) item->Check(cal.enabled);
    txtPortExtPs_->SetValue(wxString::Format(wxT("%.3g"), cal.portExtensionPs));
    updateCalButtonLabels();
    updateCalibrationStatus();
    recomputeAndRefreshViews();
    SetStatusText(wxString::Format(wxT("[Ch%d] %s"), activeChannel_ + 1, tr(StrId::MsgCalLoaded)), 0);
}

bool MainFrame::runBlockingSingleSweepForDialog(SweepData& outRaw, std::string& outErr) {
    stopWorker();
    if (!device_.isConnected()) {
        outErr = "VNA device is not connected.";
        return false;
    }
    double startHz = 0.0, stopHz = 0.0, z0 = 50.0;
    int points = 201, avg = 1;
    if (!parseSweepParams(startHz, stopHz, points, avg, z0)) {
        outErr = "Invalid sweep parameters (Start < Stop, Points >= 2, Z0 > 0).";
        return false;
    }
    activeCore().z0Ohm = z0;
    if (!device_.setIfbwHz(selectedIfbwHz(), outErr)) {
        return false;
    }
    const bool ok = device_.sweep(
        startHz, stopHz, points, avg, outRaw, outErr, nullptr, nullptr, selectedSweepSpacing());
    device_.exitUsbDataMode();
    if (ok) {
        activeCore().currentSweep = outRaw;
        recomputeAndRefreshViews();
    }
    return ok;
}

void MainFrame::onOpenCalKitTrlDialog(wxCommandEvent&) {
    stopWorker();
    CalDialogCallbacks cbs;
    cbs.isDeviceConnected = [this]() { return device_.isConnected(); };
    cbs.runLiveSweep = [this](SweepData& outRaw, std::string& outErr) {
        return runBlockingSingleSweepForDialog(outRaw, outErr);
    };
    cbs.getCurrentSweep = [this]() -> const SweepData& { return activeCore().currentSweep; };
    cbs.setCurrentSweep = [this](const SweepData& sw) {
        activeCore().currentSweep = sw;
        recomputeAndRefreshViews();
    };
    cbs.getRefZ0 = [this]() {
        double z = activeCore().z0Ohm;
        if (txtZ0_ && txtZ0_->GetValue().ToDouble(&z) && z > 0.0) {
            return z;
        }
        return activeCore().z0Ohm;
    };
    cbs.onCalibrationChanged = [this]() {
        updateCalButtonLabels();
        updateCalibrationStatus();
        updateChannelUiIndicators();
        updateLeftPanelLayout();
        recomputeAndRefreshViews();
    };

    CalKitTrlDialog dlg(this, activeCore().calData, std::move(cbs));
    dlg.ShowModal();
    updateCalButtonLabels();
    updateCalibrationStatus();
    updateChannelUiIndicators();
    updateLeftPanelLayout();
    recomputeAndRefreshViews();
}

void MainFrame::onLanguageSelect(wxCommandEvent& evt) {
    applyLanguage(evt.GetId() == ID_LANG_EN ? Lang::EN : Lang::JA);
}

void MainFrame::showReferenceManualAtChapter(int chapterOneBased) {
    if (!manualDlg_) {
        manualDlg_ = new ReferenceManualDialog(this, chapterOneBased);
    } else {
        manualDlg_->jumpToChapter(chapterOneBased);
    }
    manualDlg_->Show();
    manualDlg_->Raise();
}

void MainFrame::onOpenReferenceManual(wxCommandEvent&) {
    showReferenceManualAtChapter(0);
}

void MainFrame::onOpenCalibrationGuide(wxCommandEvent&) {
    showReferenceManualAtChapter(3);
}

void MainFrame::onAbout(wxCommandEvent&) {
    wxMessageBox(tr(StrId::MsgAboutBody), tr(StrId::MenuAbout), wxOK | wxICON_INFORMATION, this);
}

void MainFrame::onExit(wxCommandEvent&) {
    Close(true);
}

void MainFrame::onClose(wxCloseEvent& evt) {
    stopWorker();
    device_.disconnect();
    if (!smokeTestMode_) {
        saveLastSessionOnExit();
    }
    evt.Skip();
}

AppSetupState MainFrame::captureAppSetupState(bool includeCalibration, bool includeWindowGeometry) {
    saveUiToChannel(activeChannel_);

    AppSetupState st = AppSetupState::makeDefault();
    st.language = (I18n::lang() == Lang::EN) ? "en" : "ja";
    st.activeChannel = activeChannel_;
    st.altSweepEnabled = altSweepEnabled_;
    st.multiChViewMode = static_cast<int>(multiChViewMode_);
    st.autoRestoreSession = autoRestoreSession_;

    if (includeWindowGeometry) {
        int portSel = portChoice_ ? portChoice_->GetSelection() : wxNOT_FOUND;
        if (portSel >= 0 && portSel < static_cast<int>(ports_.size())) {
            st.lastPort = ports_[static_cast<size_t>(portSel)].portName;
        }
        st.window.valid = true;
        st.window.maximized = IsMaximized();
        const wxSize sz = GetSize();
        st.window.width = std::max(640, sz.GetWidth());
        st.window.height = std::max(480, sz.GetHeight());
        if (vnaSplitter_) {
            st.window.vnaSashPos = std::max(220, vnaSplitter_->GetSashPosition());
        }
    }

    auto copyY = [](const ManualYRange& src) -> YRangeState {
        return {src.autoScale, src.minVal, src.maxVal, src.initialized};
    };
    auto copyMarkers = [](const SavedMarkerState& src) -> MarkerSetState {
        MarkerSetState dst;
        dst.activeIdx = std::clamp(src.activeIdx, 0, 3);
        for (size_t k = 0; k < std::min<size_t>(src.markers.size(), dst.items.size()); ++k) {
            dst.items[k].active = src.markers[k].active;
            dst.items[k].x = src.markers[k].x;
        }
        return dst;
    };

    for (int i = 0; i < kMaxChannels; ++i) {
        const auto& src = channels_[static_cast<size_t>(i)];
        auto& dst = st.channels[static_cast<size_t>(i)];
        dst.copyCoreFrom(src.core, includeCalibration);
        dst.vnaFormatIdx = src.vnaFormatIdx;
        dst.vnaLogX = src.vnaLogX;
        dst.showS11 = src.showS11;
        dst.showS21 = src.showS21;
        dst.showRef = src.showRef;
        dst.showUngated = src.showUngated;
        for (size_t k = 0; k < dst.vnaYRanges.size(); ++k) dst.vnaYRanges[k] = copyY(src.vnaYRanges[k]);

        dst.impModelIdx = src.impModelIdx;
        dst.impPlotModeIdx = src.impPlotModeIdx;
        dst.impLogX = src.impLogX;
        for (size_t k = 0; k < dst.impY1Ranges.size(); ++k) dst.impY1Ranges[k] = copyY(src.impY1Ranges[k]);
        for (size_t k = 0; k < dst.impY2Ranges.size(); ++k) dst.impY2Ranges[k] = copyY(src.impY2Ranges[k]);

        dst.tdrWinIdx = src.tdrWinIdx;
        dst.tdrModeIdx = src.tdrModeIdx;
        dst.tdrYRange = copyY(src.tdrYRange);

        dst.vnaMarkers = copyMarkers(src.vnaMarkers);
        dst.impMarkers = copyMarkers(src.impMarkers);
        dst.tdrMarkers = copyMarkers(src.tdrMarkers);
    }
    return st;
}

bool MainFrame::applyAppSetupState(
    const AppSetupState& state,
    StateLoadMode mode,
    bool applyWindowGeometry,
    std::string& err) {
    bool applySettings = false;
    bool applyCalibration = false;
    if (!resolveStateLoadActions(state.scope, mode, applySettings, applyCalibration, err)) {
        return false;
    }

    saveUiToChannel(activeChannel_);

    auto toManualY = [](const YRangeState& src) -> ManualYRange {
        return {src.autoScale, src.minVal, src.maxVal, src.initialized};
    };
    auto toSavedMarkers = [](const MarkerSetState& src) -> SavedMarkerState {
        SavedMarkerState dst;
        dst.markers = makeDefaultInactiveMarkers();
        dst.activeIdx = std::clamp(src.activeIdx, 0, 3);
        for (size_t k = 0; k < std::min(dst.markers.size(), src.items.size()); ++k) {
            dst.markers[k].active = src.items[k].active;
            dst.markers[k].x = src.items[k].x;
        }
        return dst;
    };

    for (int i = 0; i < kMaxChannels; ++i) {
        const auto& src = state.channels[static_cast<size_t>(i)];
        auto& dst = channels_[static_cast<size_t>(i)];
        src.applyCoreTo(dst.core, applySettings, applyCalibration);
        if (applySettings) {
            dst.vnaFormatIdx = std::clamp(src.vnaFormatIdx, 0, 6);
            dst.vnaLogX = src.vnaLogX;
            dst.showS11 = src.showS11;
            dst.showS21 = src.showS21;
            dst.showRef = src.showRef;
            dst.showUngated = src.showUngated;
            for (size_t k = 0; k < dst.vnaYRanges.size(); ++k) dst.vnaYRanges[k] = toManualY(src.vnaYRanges[k]);

            dst.impModelIdx = std::clamp(src.impModelIdx, 0, 1);
            dst.impPlotModeIdx = std::clamp(src.impPlotModeIdx, 0, 3);
            dst.impLogX = src.impLogX;
            for (size_t k = 0; k < dst.impY1Ranges.size(); ++k) dst.impY1Ranges[k] = toManualY(src.impY1Ranges[k]);
            for (size_t k = 0; k < dst.impY2Ranges.size(); ++k) dst.impY2Ranges[k] = toManualY(src.impY2Ranges[k]);

            dst.tdrWinIdx = std::clamp(src.tdrWinIdx, 0, 2);
            dst.tdrModeIdx = std::clamp(src.tdrModeIdx, 0, 2);
            dst.tdrYRange = toManualY(src.tdrYRange);

            dst.vnaMarkers = toSavedMarkers(src.vnaMarkers);
            dst.impMarkers = toSavedMarkers(src.impMarkers);
            dst.tdrMarkers = toSavedMarkers(src.tdrMarkers);
        }
        recomputeChannelData(i);
    }

    if (applySettings) {
        altSweepEnabled_ = state.altSweepEnabled;
        multiChViewMode_ = static_cast<MultiChViewMode>(std::clamp(state.multiChViewMode, 0, 3));
        if (applyWindowGeometry) {
            autoRestoreSession_ = state.autoRestoreSession;
        }
        activeChannel_ = std::clamp(state.activeChannel, 0, kMaxChannels - 1);
        sharedActiveCh_.store(activeChannel_);

        const Lang targetLang = (state.language == "en") ? Lang::EN : Lang::JA;
        applyLanguage(targetLang);
        if (chViewChoice_ && chViewChoice_->GetCount() > static_cast<unsigned int>(multiChViewMode_)) {
            chViewChoice_->SetSelection(static_cast<int>(multiChViewMode_));
        }
        loadChannelToUi(activeChannel_);

        if (applyWindowGeometry) {
            if (!state.lastPort.empty() && portChoice_) {
                for (size_t i = 0; i < ports_.size(); ++i) {
                    if (ports_[i].portName == state.lastPort) {
                        portChoice_->SetSelection(static_cast<int>(i));
                        break;
                    }
                }
            }
            if (state.window.valid) {
                const wxRect workArea = wxDisplay(this).GetClientArea();
                const int maxW = std::max(FromDIP(640), workArea.width);
                const int maxH = std::max(FromDIP(480), workArea.height);
                const int w = std::clamp(state.window.width, GetMinSize().GetWidth(), maxW);
                const int h = std::clamp(state.window.height, GetMinSize().GetHeight(), maxH);
                SetSize(w, h);
                if (state.window.maximized) {
                    Maximize(true);
                }
                if (vnaSplitter_ && vnaSplitter_->IsSplit()) {
                    const int maxSash = std::max(FromDIP(220), w - FromDIP(420));
                    vnaSplitter_->SetSashPosition(std::clamp(state.window.vnaSashPos, FromDIP(220), maxSash));
                }
            }
        }
    } else if (applyCalibration) {
        const auto& c = activeCore();
        updatingChannelUi_ = true;
        if (chkApplyCal_) chkApplyCal_->SetValue(c.calData.enabled);
        if (auto* mb = GetMenuBar()) {
            if (auto* item = mb->FindItem(ID_CAL_APPLY)) item->Check(c.calData.enabled);
        }
        if (txtPortExtPs_) txtPortExtPs_->SetValue(wxString::Format(wxT("%.6g"), c.calData.portExtensionPs));
        if (txtZ0_) txtZ0_->SetValue(wxString::Format(wxT("%.6g"), c.z0Ohm));
        updatingChannelUi_ = false;

        updateCalButtonLabels();
        updateCalibrationStatus();
        updateChannelUiIndicators();
        updateLeftPanelLayout();
        recomputeAndRefreshViews(true);
    }

    syncSharedSweepConfig();
    updateChannelUiIndicators();
    return true;
}

void MainFrame::tryRestoreLastSessionOnStartup() {
    const std::string path = defaultLastSessionPathUtf8();
    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::u8path(path), ec) || ec) {
        return;
    }
    AppSetupState st;
    std::string err;
    if (!loadAppSetupState(path, st, err)) {
        return;
    }
    autoRestoreSession_ = st.autoRestoreSession;
    if (auto* mb = GetMenuBar()) {
        if (auto* ar = mb->FindItem(ID_MENU_AUTO_RESTORE)) ar->Check(autoRestoreSession_);
    }
    if (!autoRestoreSession_) {
        return;
    }
    std::string applyErr;
    applyAppSetupState(st, StateLoadMode::Auto, true, applyErr);
}

void MainFrame::saveLastSessionOnExit() {
    const std::string path = defaultLastSessionPathUtf8();
    std::string err;
    if (autoRestoreSession_) {
        AppSetupState st = captureAppSetupState(true, true);
        saveAppSetupState(path, st, StateScope::Full, err, true);
    } else {
        AppSetupState st = AppSetupState::makeDefault();
        st.autoRestoreSession = false;
        st.language = (I18n::lang() == Lang::EN) ? "en" : "ja";
        saveAppSetupState(path, st, StateScope::SettingsOnly, err, false);
    }
}

void MainFrame::onSaveState(wxCommandEvent&) {
    wxFileDialog dlg(
        this,
        tr(StrId::MenuSaveState),
        wxEmptyString,
        wxT("nanolite_setup.vnas.json"),
        wxT("NanoLite Setup + Cal (*.vnas.json)|*.vnas.json|JSON (*.json)|*.json"),
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;

    AppSetupState st = captureAppSetupState(true, false);
    std::string err;
    if (!saveAppSetupState(std::string(dlg.GetPath().ToUTF8()), st, StateScope::Full, err, false)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgStateSaved), 0);
}

void MainFrame::onSaveSettingsOnly(wxCommandEvent&) {
    wxFileDialog dlg(
        this,
        tr(StrId::MenuSaveSettingsOnly),
        wxEmptyString,
        wxT("nanolite_preset.vnas.json"),
        wxT("NanoLite Setup (*.vnas.json)|*.vnas.json|JSON (*.json)|*.json"),
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;

    AppSetupState st = captureAppSetupState(false, false);
    std::string err;
    if (!saveAppSetupState(std::string(dlg.GetPath().ToUTF8()), st, StateScope::SettingsOnly, err, false)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgStateSaved), 0);
}

void MainFrame::onSaveCalStateOnly(wxCommandEvent&) {
    wxFileDialog dlg(
        this,
        tr(StrId::MenuSaveCalStateOnly),
        wxEmptyString,
        wxT("nanolite_allch_cal.vnacal.json"),
        wxT("NanoLite Calibration State (*.vnacal.json)|*.vnacal.json|JSON (*.json)|*.json"),
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;

    AppSetupState st = captureAppSetupState(true, false);
    std::string err;
    if (!saveAppSetupState(std::string(dlg.GetPath().ToUTF8()), st, StateScope::CalibrationOnly, err, false)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgCalStateSaved), 0);
}

void MainFrame::onRecallState(wxCommandEvent&) {
    if (workerRunning_.load()) return;
    wxFileDialog dlg(
        this,
        tr(StrId::MenuRecallState),
        wxEmptyString,
        wxEmptyString,
        wxT("NanoLite State (*.vnas.json;*.vnacal.json)|*.vnas.json;*.vnacal.json|JSON (*.json)|*.json|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    AppSetupState st;
    std::string err;
    if (!loadAppSetupState(std::string(dlg.GetPath().ToUTF8()), st, err) ||
        !applyAppSetupState(st, StateLoadMode::Auto, false, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(
        (st.scope == StateScope::CalibrationOnly) ? tr(StrId::MsgCalStateRecalled) : tr(StrId::MsgStateRecalled),
        0);
}

void MainFrame::onRecallCalStateOnly(wxCommandEvent&) {
    if (workerRunning_.load()) return;
    wxFileDialog dlg(
        this,
        tr(StrId::MenuRecallCalStateOnly),
        wxEmptyString,
        wxEmptyString,
        wxT("NanoLite Cal/Setup (*.vnacal.json;*.vnas.json)|*.vnacal.json;*.vnas.json|JSON (*.json)|*.json|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    AppSetupState st;
    std::string err;
    if (!loadAppSetupState(std::string(dlg.GetPath().ToUTF8()), st, err) ||
        !applyAppSetupState(st, StateLoadMode::CalibrationOnly, false, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgCalStateRecalled), 0);
}

void MainFrame::onQuickSaveSlot(wxCommandEvent& evt) {
    const int slot = evt.GetId() - ID_QUICK_SAVE_1 + 1;
    if (slot < 1 || slot > kQuickStateSlots) return;
    AppSetupState st = captureAppSetupState(true, false);
    std::string err;
    if (!saveAppSetupState(defaultQuickSlotPathUtf8(slot), st, StateScope::Full, err, false)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    rebuildQuickSlotsMenu();
    SetStatusText(wxString::Format(wxT("%s [Slot %d]"), tr(StrId::MsgStateSaved), slot), 0);
}

void MainFrame::onQuickRecallSlot(wxCommandEvent& evt) {
    if (workerRunning_.load()) return;
    const int slot = evt.GetId() - ID_QUICK_RECALL_1 + 1;
    if (slot < 1 || slot > kQuickStateSlots) return;
    AppSetupState st;
    std::string err;
    if (!loadAppSetupState(defaultQuickSlotPathUtf8(slot), st, err) ||
        !applyAppSetupState(st, StateLoadMode::Auto, false, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(wxString::Format(wxT("%s [Slot %d]"), tr(StrId::MsgStateRecalled), slot), 0);
}

void MainFrame::onAutoRestoreToggle(wxCommandEvent&) {
    if (auto* mb = GetMenuBar()) {
        if (auto* item = mb->FindItem(ID_MENU_AUTO_RESTORE)) {
            autoRestoreSession_ = item->IsChecked();
        }
    }
}

void MainFrame::onResetAllSettings(wxCommandEvent&) {
    if (workerRunning_.load()) return;
    if (wxMessageBox(
            tr(StrId::MsgConfirmResetAll),
            tr(StrId::MenuResetAllSettings),
            wxYES_NO | wxICON_QUESTION,
            this) != wxYES) {
        return;
    }
    AppSetupState def = AppSetupState::makeDefault();
    def.language = (I18n::lang() == Lang::EN) ? "en" : "ja";
    def.autoRestoreSession = autoRestoreSession_;
    for (int i = 0; i < kMaxChannels; ++i) {
        channels_[static_cast<size_t>(i)].core.currentSweep.clear();
        channels_[static_cast<size_t>(i)].core.refSweep.clear();
        channels_[static_cast<size_t>(i)].core.hasRef = false;
        channels_[static_cast<size_t>(i)].currentImp.clear();
        if (splitChPlots_[static_cast<size_t>(i)]) {
            splitChPlots_[static_cast<size_t>(i)]->clearMarkers();
        }
    }
    std::string err;
    applyAppSetupState(def, StateLoadMode::Full, false, err);
    SetStatusText(tr(StrId::MsgAllSettingsReset), 0);
}

void MainFrame::loadSyntheticDemoForTest() {
    // Series RLC (R=2.5 Ohm, L=470 nH, C=22 pF -> SRF ~ 49.5 MHz)
    const int n = 101;
    SweepData demo;
    for (int i = 0; i < n; ++i) {
        double f = 1e6 + (149e6 * i) / (n - 1);
        double w = 2.0 * kPi * f;
        Complex z(2.5, w * 470e-9 - 1.0 / (w * 22e-12));
        Complex s11 = (z - 50.0) / (z + 50.0);
        Complex s21 = (2.0 * 50.0) / (2.0 * 50.0 + z);
        demo.freqHz.push_back(f);
        demo.s11Raw.push_back(s11);
        demo.s21Raw.push_back(s21);
    }
    demo.s11Cal = demo.s11Raw;
    demo.s21Cal = demo.s21Raw;
    demo.s11 = demo.s11Raw;
    demo.s21 = demo.s21Raw;
    activeCore().currentSweep = std::move(demo);
    recomputeAndRefreshViews();
}

bool MainFrame::verifyLeftPaneLayoutForTest() {
    if (!leftPanel_ || !leftPanel_->GetSizer()) return false;

    const Lang origLang = I18n::lang();
    const wxArrayString origPorts = portChoice_->GetStrings();
    const int origPortSel = portChoice_->GetSelection();
    auto& cal = activeCore().calData;
    const bool origOpen = cal.hasOpen;
    const bool origShort = cal.hasShort;
    const bool origLoad = cal.hasLoad;
    const bool origIso = cal.hasIso;
    const bool origThru = cal.hasThru;

    portChoice_->Append(wxT("COM99 - Very Long Standard Serial over Bluetooth Link Description (COM99)"));
    portChoice_->SetSelection(static_cast<int>(portChoice_->GetCount()) - 1);
    cal.hasOpen = true;
    cal.hasShort = true;
    cal.hasLoad = true;
    cal.hasIso = true;
    cal.hasThru = true;
    updateCalButtonLabels();
    updateChannelUiIndicators();

    const std::vector<wxWindow*> controls = {
        portChoice_, btnRefresh_, btnConnect_,
        btnChan_[0], btnChan_[1], btnChan_[2], btnChan_[3],
        chkAltSweep_, chkChanSweep_[0], chkChanSweep_[1], chkChanSweep_[2], chkChanSweep_[3],
        btnCopyChan_, btnResetChan_,
        txtStartMHz_, txtStopMHz_, txtCenterMHz_, txtSpanMHz_, txtPoints_, txtAvg_, ifbwChoice_, sweepSpacingChoice_,
        btnSingle_, btnCont_, btnStop_, btnStoreRef_, btnClearRef_,
        btnCalOpen_, btnCalShort_, btnCalLoad_, btnCalIso_, btnCalThru_, btnCalReset_,
        btnCalKitTrl_, chkApplyCal_, txtPortExtPs_, txtZ0_
    };

    bool ok = true;
    for (Lang testLang : {Lang::EN, Lang::JA}) {
        applyLanguage(testLang);
        SendSizeEvent();
        if (auto* parent = leftPanel_->GetParent()) {
            parent->SetSize(GetClientSize());
            parent->Layout();
        }
        updateLeftPanelLayout();

        const int clientW = leftPanel_->GetClientSize().x;
        const int calcMinW = leftPanel_->GetSizer()->CalcMin().x;
        if (clientW < calcMinW) {
            ok = false;
            break;
        }
        for (wxWindow* ctrl : controls) {
            if (!ctrl) {
                ok = false;
                break;
            }
            const wxRect r = ctrl->GetRect();
            if (r.width <= 0 || r.GetLeft() < 0 || r.GetRight() >= clientW) {
                ok = false;
                break;
            }
        }
        if (!ok) break;
    }

    portChoice_->Clear();
    for (const auto& s : origPorts) {
        portChoice_->Append(s);
    }
    if (origPortSel != wxNOT_FOUND && origPortSel < static_cast<int>(portChoice_->GetCount())) {
        portChoice_->SetSelection(origPortSel);
    }
    cal.hasOpen = origOpen;
    cal.hasShort = origShort;
    cal.hasLoad = origLoad;
    cal.hasIso = origIso;
    cal.hasThru = origThru;
    updateCalButtonLabels();
    updateChannelUiIndicators();
    applyLanguage(origLang);
    SendSizeEvent();
    updateLeftPanelLayout();

    return ok;
}

bool MainFrame::verifyOffscreenRenderForTest() {
    const TimeGateConfig origGate = activeCore().gateCfg;

    // Test Bandpass and Notch gating + offscreen rendering
    activeCore().gateCfg.enabled = true;
    activeCore().gateCfg.mode = GateMode::Bandpass;
    activeCore().gateCfg.unit = GateUnit::DistanceM;
    activeCore().gateCfg.startValue = 0.2;
    activeCore().gateCfg.stopValue = 2.0;
    syncGateControlsFromConfig();
    recomputeAndRefreshViews(true);

    wxBitmap bmp(900, 560, 24);
    wxMemoryDC dc(bmp);
    vnaPlot_->renderToDC(dc, 900, 560);
    smithPlot_->renderToDC(dc, 560, 560);
    impPlot_->renderToDC(dc, 900, 560);
    tdrPlot_->renderToDC(dc, 900, 560);

    activeCore().gateCfg.mode = GateMode::Notch;
    syncGateControlsFromConfig();
    recomputeAndRefreshViews(true);
    tdrPlot_->renderToDC(dc, 900, 560);

    // Test manual Y-axis scale rendering (VNA, Impedance Y1/Y2, TDR + degenerate safety)
    const auto origVnaRanges = activeCh().vnaYRanges;
    const auto origImpY1 = activeCh().impY1Ranges;
    const auto origImpY2 = activeCh().impY2Ranges;
    const auto origTdrY = activeCh().tdrYRange;
    const int origVnaFmt = vnaFormatChoice_->GetSelection();
    const int origImpPlot = impPlotModeChoice_->GetSelection();
    const int origTdrMode = tdrModeChoice_->GetSelection();

    activeCh().vnaYRanges[0] = {false, -60.0, 5.0, true};
    activeCh().impY1Ranges[0] = {false, 1.0, 1000.0, true};
    activeCh().impY2Ranges[0] = {false, -90.0, 90.0, true};
    activeCh().tdrYRange = {false, -0.5, 1.0, true};
    syncVnaScaleControls();
    syncImpScaleControls();
    syncTdrScaleControls();
    updateVnaPlots();
    updateImpedanceViews();
    updateTdrView();
    vnaPlot_->renderToDC(dc, 900, 560);
    impPlot_->renderToDC(dc, 900, 560);
    tdrPlot_->renderToDC(dc, 900, 560);

    // Screenshot narrow dB scale [-0.6, 0.1], fine dB scale, and wide label margin expansion
    vnaFormatChoice_->SetSelection(0);
    activeCh().vnaYRanges[0] = {false, -0.6, 0.1, true};
    updateVnaPlots();
    vnaPlot_->renderToDC(dc, 900, 560);
    const wxRect narrowRect = vnaPlot_->lastPlotRect();

    activeCh().vnaYRanges[0] = {false, -0.0004, 0.0004, true};
    updateVnaPlots();
    vnaPlot_->renderToDC(dc, 900, 560);

    activeCh().vnaYRanges[0] = {false, -10.0003, -9.9997, true};
    updateVnaPlots();
    vnaPlot_->renderToDC(dc, 900, 560);
    const wxRect wideRect = vnaPlot_->lastPlotRect();

    // VNA Phase, SWR, GroupDelay
    for (int fmtIdx : {1, 4, 6}) {
        vnaFormatChoice_->SetSelection(fmtIdx);
        updateVnaPlots();
        vnaPlot_->renderToDC(dc, 900, 560);
    }

    // Impedance modes 0 (narrow log [20, 80]), 1 (Rp/Xp), 2 (Ls/Q), 3 (Cs/D)
    impPlotModeChoice_->SetSelection(0);
    activeCh().impY1Ranges[0] = {false, 20.0, 80.0, true};
    updateImpedanceViews();
    impPlot_->renderToDC(dc, 900, 560);
    for (int pMode : {1, 2, 3}) {
        impPlotModeChoice_->SetSelection(pMode);
        updateImpedanceViews();
        impPlot_->renderToDC(dc, 900, 560);
    }

    // TDR Impulse, Step, Bandpass
    for (int tMode : {0, 1, 2}) {
        tdrModeChoice_->SetSelection(tMode);
        updateTdrView();
        tdrPlot_->renderToDC(dc, 900, 560);
    }

    // Degenerate manual scale bounds must render safely without hang or crash
    vnaFormatChoice_->SetSelection(0);
    impPlotModeChoice_->SetSelection(0);
    activeCh().vnaYRanges[0] = {false, 10.0, -10.0, true};
    activeCh().impY1Ranges[0] = {false, 0.0, 0.0, true};
    updateVnaPlots();
    updateImpedanceViews();
    vnaPlot_->renderToDC(dc, 900, 560);
    impPlot_->renderToDC(dc, 900, 560);

    // Restore scales before testing multi-channel features
    vnaFormatChoice_->SetSelection(origVnaFmt);
    impPlotModeChoice_->SetSelection(origImpPlot);
    tdrModeChoice_->SetSelection(origTdrMode);
    activeCh().vnaYRanges = origVnaRanges;
    activeCh().impY1Ranges = origImpY1;
    activeCh().impY2Ranges = origImpY2;
    activeCh().tdrYRange = origTdrY;
    syncVnaScaleControls();
    syncImpScaleControls();
    syncTdrScaleControls();

    // Multi-channel test: Copy Ch1 -> Ch2, switch to Ch2 with narrower UHF band, test Overlay & Split Grid
    bool multiChOk = true;
    {
        copyChannelTo(0, 1, true);
        switchActiveChannel(1);
        if (activeChannel_ != 1) multiChOk = false;

        txtStartMHz_->SetValue(wxT("430.0"));
        txtStopMHz_->SetValue(wxT("440.0"));
        syncCenterSpanFromStartStop();
        SweepData ch2Demo;
        for (int i = 0; i < 51; ++i) {
            double f = 430e6 + (10e6 * i) / 50.0;
            double detune = (f - 435e6) / 1e6;
            Complex s11 = Complex(0.05 + 0.15 * detune, 0.12 * detune) / (1.0 + std::abs(detune));
            Complex s21 = Complex(0.85, -0.1);
            ch2Demo.freqHz.push_back(f);
            ch2Demo.s11Raw.push_back(s11);
            ch2Demo.s21Raw.push_back(s21);
        }
        ch2Demo.s11Cal = ch2Demo.s11Raw;
        ch2Demo.s21Cal = ch2Demo.s21Raw;
        ch2Demo.s11 = ch2Demo.s11Raw;
        ch2Demo.s21 = ch2Demo.s21Raw;
        activeCore().currentSweep = std::move(ch2Demo);
        recomputeAndRefreshViews(true);
        vnaPlot_->setMarkerX(0, 435.0);
        activeCh().vnaMarkers.markers = vnaPlot_->markers();

        // Exercise Overlay (Active Span), Overlay (Full Span), and Split Grid in both Linear and Log X
        for (bool logXMode : {false, true}) {
            activeCh().vnaLogX = logXMode;
            chkVnaLogX_->SetValue(logXMode);
            for (MultiChViewMode mode : {
                     MultiChViewMode::Single,
                     MultiChViewMode::OverlayActiveSpan,
                     MultiChViewMode::OverlayFullSpan,
                     MultiChViewMode::SplitGrid}) {
                multiChViewMode_ = mode;
                chViewChoice_->SetSelection(static_cast<int>(mode));
                updateVnaPlots();
                vnaPlot_->renderToDC(dc, 900, 560);
                smithPlot_->renderToDC(dc, 560, 560);
                if (mode == MultiChViewMode::SplitGrid) {
                    splitChPlots_[0]->setMarkerX(1, 50.0);
                    splitChPlots_[1]->setMarkerX(0, 435.0);
                    splitChPlots_[0]->renderToDC(dc, 900, 280);
                    splitChPlots_[1]->renderToDC(dc, 900, 280);
                    // Verify marker saved from SplitGrid plot on channel switch
                    switchActiveChannel(0);
                    switchActiveChannel(1);
                    if (std::abs(channels_[1].vnaMarkers.markers[0].x - 435.0) > 1e-6) {
                        multiChOk = false;
                    }
                }
            }
        }
        // Exercise Impedance tab Linear X vs Log X toggle and SweepSpacing per-channel persistence
        activeCh().impLogX = false;
        chkImpLogX_->SetValue(false);
        updateImpedanceViews();
        impPlot_->renderToDC(dc, 900, 560);
        activeCh().impLogX = true;
        chkImpLogX_->SetValue(true);
        updateImpedanceViews();
        impPlot_->renderToDC(dc, 900, 560);

        activeCore().sweepSpacing = SweepSpacing::Log;
        sweepSpacingChoice_->SetSelection(1);
        updateChannelUiIndicators();
        switchActiveChannel(0);
        if (channels_[0].core.sweepSpacing != SweepSpacing::Linear ||
            channels_[1].core.sweepSpacing != SweepSpacing::Log ||
            channels_[0].vnaLogX != false ||
            channels_[1].vnaLogX != true) {
            multiChOk = false;
        }
        switchActiveChannel(1);

        // Switch back to Ch1 and verify Ch1's original 101-pt sweep and Ch2's 51-pt sweep remained independent
        multiChViewMode_ = MultiChViewMode::Single;
        chViewChoice_->SetSelection(0);
        switchActiveChannel(0);
        if (activeChannel_ != 0 ||
            channels_[0].core.currentSweep.size() != 101 ||
            channels_[1].core.currentSweep.size() != 51 ||
            std::abs(channels_[1].core.startMHz - 430.0) > 1e-6) {
            multiChOk = false;
        }
        // Isolated Save/Recall State round-trip verification (Full, CalibrationOnly, SettingsOnly; never touches %APPDATA%)
        {
            const std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / "nanolite_smoke_state_test";
            std::error_code ec;
            std::filesystem::remove_all(tmpDir, ec);
            std::filesystem::create_directories(tmpDir, ec);
            const std::string fullPath = (tmpDir / "full.vnas.json").u8string();
            const std::string calPath = (tmpDir / "cal.vnacal.json").u8string();

            // Populate a calibrated Ch1 + customized Ch2 state
            switchActiveChannel(0);
            SweepData calO = channels_[0].core.currentSweep;
            SweepData calS = channels_[0].core.currentSweep;
            SweepData calL = channels_[0].core.currentSweep;
            for (size_t i = 0; i < calO.size(); ++i) {
                calO.s11Raw[i] = Complex(1.0, 0.0);
                calS.s11Raw[i] = Complex(-1.0, 0.0);
                calL.s11Raw[i] = Complex(0.0, 0.0);
            }
            channels_[0].core.calData.setStandard('O', calO);
            channels_[0].core.calData.setStandard('S', calS);
            channels_[0].core.calData.setStandard('L', calL);
            channels_[0].core.calData.portExtensionPs = 12.5;
            channels_[0].core.sweepSpacing = SweepSpacing::Log;
            channels_[0].vnaLogX = true;
            channels_[1].core.z0Ohm = 75.0;
            channels_[1].impLogX = false;
            loadChannelToUi(0);

            AppSetupState savedFull = captureAppSetupState(true, false);
            std::string stErr;
            if (!saveAppSetupState(fullPath, savedFull, StateScope::Full, stErr, false) ||
                !saveAppSetupState(calPath, savedFull, StateScope::CalibrationOnly, stErr, false)) {
                multiChOk = false;
            }

            // Reset all to defaults, then recall full state (settings + calibration)
            AppSetupState blank = AppSetupState::makeDefault();
            if (!applyAppSetupState(blank, StateLoadMode::Full, false, stErr)) {
                multiChOk = false;
            }
            if (channels_[0].core.calData.canApply1Port() || channels_[0].core.sweepSpacing != SweepSpacing::Linear) {
                multiChOk = false;
            }

            AppSetupState loadedFull;
            if (!loadAppSetupState(fullPath, loadedFull, stErr) ||
                !applyAppSetupState(loadedFull, StateLoadMode::Auto, false, stErr)) {
                multiChOk = false;
            }
            if (!channels_[0].core.calData.canApply1Port() ||
                std::abs(channels_[0].core.calData.portExtensionPs - 12.5) > 1e-6 ||
                channels_[0].core.sweepSpacing != SweepSpacing::Log ||
                !channels_[0].vnaLogX ||
                std::abs(channels_[1].core.startMHz - 430.0) > 1e-6 ||
                std::abs(channels_[1].core.z0Ohm - 75.0) > 1e-6 ||
                channels_[1].impLogX) {
                multiChOk = false;
            }

            // Test CalibrationOnly recall: change VNA format & clear Ch1 cal -> recall cal only -> cal restored & format preserved
            channels_[0].vnaFormatIdx = 4;  // VSWR
            vnaFormatChoice_->SetSelection(4);
            channels_[0].core.calData.clear();
            AppSetupState loadedCal;
            if (!loadAppSetupState(calPath, loadedCal, stErr) ||
                !applyAppSetupState(loadedCal, StateLoadMode::CalibrationOnly, false, stErr)) {
                multiChOk = false;
            }
            if (!channels_[0].core.calData.canApply1Port() ||
                std::abs(channels_[0].core.calData.portExtensionPs - 12.5) > 1e-6 ||
                channels_[0].vnaFormatIdx != 4) {
                multiChOk = false;
            }

            // Restore Ch1/Ch2 back to clean state for remaining checks
            channels_[0].core.calData.clear();
            channels_[0].core.calData.portExtensionPs = 0.0;
            channels_[0].core.sweepSpacing = SweepSpacing::Linear;
            channels_[0].vnaLogX = false;
            channels_[0].vnaFormatIdx = 0;
            channels_[1].core.z0Ohm = 50.0;
            channels_[1].impLogX = true;
            loadChannelToUi(0);
            std::filesystem::remove_all(tmpDir, ec);
        }

        // Reset Ch2 and verify SplitGrid marker cleanup
        switchActiveChannel(1);
        resetActiveChannel(false);
        if (!channels_[1].core.currentSweep.empty() ||
            channels_[1].vnaMarkers.markers[0].active) {
            multiChOk = false;
        }
        switchActiveChannel(0);
        channels_[0].vnaMarkers.markers[1].active = false;
        vnaPlot_->setMarkersState(channels_[0].vnaMarkers.markers, 0);
        updateChannelUiIndicators();
        updateVnaPlots();
    }

    dc.SelectObject(wxNullBitmap);

    bool dlgOk = false;
    {
        CalDialogCallbacks cbs;
        cbs.isDeviceConnected = [this]() { return device_.isConnected(); };
        cbs.getCurrentSweep = [this]() -> const SweepData& { return activeCore().currentSweep; };
        cbs.getRefZ0 = [this]() { return activeCore().z0Ohm; };
        CalKitTrlDialog dlg(this, activeCore().calData, std::move(cbs));
        dlgOk = dlg.verifyForTest();
    }
    bool manualOk = false;
    {
        ReferenceManualDialog mDlg(this, 3);
        manualOk = mDlg.verifyForTest();
    }

    bool ok = bmp.IsOk() &&
              GetIcons().IsOk() &&
              multiChOk &&
              dlgOk &&
              manualOk &&
              narrowRect.width >= 40 &&
              wideRect.width >= 40 &&
              wideRect.x > narrowRect.x &&
              wideRect.GetRight() < 900 &&
              vnaPlot_->lastPlotRect().width >= 40 &&
              impPlot_->lastPlotRect().width >= 40 &&
              tdrPlot_->lastPlotRect().width >= 40 &&
              activeCh().currentImp.size() == activeCore().currentSweep.size() &&
              dataTable_->GetItemCount() == static_cast<int>(activeCore().currentSweep.size()) &&
              verifyLeftPaneLayoutForTest();

    activeCore().gateCfg = origGate;
    syncGateControlsFromConfig();
    recomputeAndRefreshViews(true);
    return ok;
}

}  // namespace vna
