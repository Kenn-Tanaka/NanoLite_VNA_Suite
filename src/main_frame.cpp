#include "main_frame.hpp"
#include "cal_dialog.hpp"
#include "manual_dialog.hpp"

#include <algorithm>
#include <cmath>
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
    ID_CAL_KIT_TRL,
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
    ID_CHK_APPLY_CAL,
    ID_VNA_FORMAT,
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

}  // namespace

MainFrame::MainFrame(const wxString& title)
    : wxFrame(nullptr, wxID_ANY, title, wxDefaultPosition, wxDefaultSize) {
    vnaYRanges_ = {{
        {true, -80.0, 10.0, false},
        {true, 0.0, 1.2, false},
        {true, -180.0, 180.0, false},
        {true, -360.0, 360.0, false},
        {true, 1.0, 10.0, false},
        {true, 0.0, 80.0, false},
        {true, -50.0, 50.0, false},
    }};
    impY1Ranges_ = {{
        {true, 1.0, 1000.0, false},
        {true, -100.0, 500.0, false},
        {true, 0.0, 100.0, false},
        {true, 0.0, 1000.0, false},
    }};
    impY2Ranges_ = {{
        {true, -180.0, 180.0, false},
        {true, -500.0, 500.0, false},
        {true, 0.0, 200.0, false},
        {true, 0.0, 1.0, false},
    }};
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
    int widths[2] = {-1, FromDIP(360)};
    SetStatusWidths(2, widths);

    refreshPorts();
    applyLanguage(Lang::JA);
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
    menuBar->Append(langMenu_, wxT("Language"));
    menuBar->Append(helpMenu_, wxT("Help"));
    SetMenuBar(menuBar);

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

    Bind(wxEVT_MENU, &MainFrame::onLanguageSelect, this, ID_LANG_JA);
    Bind(wxEVT_MENU, &MainFrame::onLanguageSelect, this, ID_LANG_EN);
    Bind(wxEVT_MENU, &MainFrame::onOpenReferenceManual, this, ID_HELP_MANUAL);
    Bind(wxEVT_MENU, &MainFrame::onOpenCalibrationGuide, this, ID_HELP_CAL_GUIDE);
    Bind(wxEVT_MENU, &MainFrame::onAbout, this, wxID_ABOUT);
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

    // 2. Sweep Box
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

    // 3. Calibration Box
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
    txtPortExtPs_->Bind(wxEVT_TEXT, &MainFrame::onCalParamChanged, this);
    txtZ0_->Bind(wxEVT_TEXT, &MainFrame::onCalParamChanged, this);

    return scroll;
}

wxWindow* MainFrame::createVnaTab(wxWindow* parent) {
    auto* panel = new wxPanel(parent);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    auto* bar = new wxWrapSizer(wxHORIZONTAL);
    lblVnaFormat_ = new wxStaticText(panel, wxID_ANY, wxT("Format:"));
    vnaFormatChoice_ = new wxChoice(panel, ID_VNA_FORMAT);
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
    bar->Add(vnaFormatChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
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
    vbox->Add(bar, 0, wxEXPAND | wxALL, 6);

    vnaSplitter_ = new wxSplitterWindow(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE);
    vnaSplitter_->SetMinimumPaneSize(FromDIP(220));
    vnaSplitter_->SetSashGravity(0.6);

    vnaPlot_ = new XYPlotPanel(vnaSplitter_);
    smithPlot_ = new SmithChartPanel(vnaSplitter_);
    vnaSplitter_->SplitVertically(vnaPlot_, smithPlot_, FromDIP(540));
    vbox->Add(vnaSplitter_, 1, wxEXPAND);

    panel->SetSizer(vbox);

    Bind(wxEVT_CHOICE, &MainFrame::onVnaFormatChanged, this, ID_VNA_FORMAT);
    Bind(wxEVT_CHECKBOX, &MainFrame::onVnaDisplayChanged, this, ID_VNA_CHK_S11, ID_VNA_CHK_UNGATED);
    Bind(wxEVT_CHECKBOX, &MainFrame::onVnaScaleChanged, this, ID_VNA_CHK_AUTO_Y);
    Bind(wxEVT_TEXT, &MainFrame::onVnaScaleChanged, this, ID_VNA_Y_MIN, ID_VNA_Y_MAX);
    Bind(wxEVT_BUTTON, &MainFrame::onAutoScaleVna, this, ID_VNA_AUTOSCALE);

    vnaPlot_->setMarkerCallback([this](int, double xMHz) {
        if (!currentSweep_.empty()) {
            double targetHz = xMHz * 1e6;
            auto it = std::lower_bound(currentSweep_.freqHz.begin(), currentSweep_.freqHz.end(), targetHz);
            int idx = static_cast<int>(it - currentSweep_.freqHz.begin());
            if (idx >= static_cast<int>(currentSweep_.size())) idx = static_cast<int>(currentSweep_.size()) - 1;
            smithPlot_->setMarkerIndex(idx);
            updateLcrReadout(xMHz);
        }
    });
    smithPlot_->setMarkerCallback([this](int idx) {
        if (idx >= 0 && idx < static_cast<int>(currentSweep_.size())) {
            double xMHz = currentSweep_.freqHz[idx] / 1e6;
            vnaPlot_->setMarkerX(0, xMHz);
            impPlot_->setMarkerX(0, xMHz);
            updateLcrReadout(xMHz);
        }
    });

    return panel;
}

wxWindow* MainFrame::createImpedanceTab(wxWindow* parent) {
    auto* panel = new wxPanel(parent);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    auto* bar = new wxBoxSizer(wxHORIZONTAL);
    lblImpMethod_ = new wxStaticText(panel, wxID_ANY, wxT("Method:"));
    impMethodChoice_ = new wxChoice(panel, ID_IMP_METHOD);
    lblImpModel_ = new wxStaticText(panel, wxID_ANY, wxT("Model:"));
    impModelChoice_ = new wxChoice(panel, ID_IMP_MODEL);
    lblImpPlotMode_ = new wxStaticText(panel, wxID_ANY, wxT("Plot:"));
    impPlotModeChoice_ = new wxChoice(panel, ID_IMP_PLOT_MODE);

    bar->Add(lblImpMethod_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(impMethodChoice_, 0, wxRIGHT, 10);
    bar->Add(lblImpModel_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(impModelChoice_, 0, wxRIGHT, 10);
    bar->Add(lblImpPlotMode_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    bar->Add(impPlotModeChoice_, 0);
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
    Bind(wxEVT_CHECKBOX, &MainFrame::onImpScaleChanged, this, ID_IMP_CHK_AUTO_Y1);
    Bind(wxEVT_CHECKBOX, &MainFrame::onImpScaleChanged, this, ID_IMP_CHK_AUTO_Y2);
    Bind(wxEVT_TEXT, &MainFrame::onImpScaleChanged, this, ID_IMP_Y1_MIN, ID_IMP_Y1_MAX);
    Bind(wxEVT_TEXT, &MainFrame::onImpScaleChanged, this, ID_IMP_Y2_MIN, ID_IMP_Y2_MAX);
    impPlot_->setMarkerCallback([this](int, double xMHz) {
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

    tdrPlot_->setHighlightBandCallbacks(
        [this](double xStart, double xStop) {
            gateCfg_.startValue = xStart;
            gateCfg_.stopValue = xStop;
            syncGateControlsFromConfig();
            recomputeAndRefreshViews(false);
        },
        [this](double xStart, double xStop) {
            gateCfg_.startValue = xStart;
            gateCfg_.stopValue = xStop;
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
    SetTitle(tr(StrId::AppTitle));

    auto* mb = GetMenuBar();
    if (mb) {
        mb->SetMenuLabel(0, tr(StrId::MenuFile));
        mb->SetMenuLabel(1, tr(StrId::MenuCal));
        mb->SetMenuLabel(2, tr(StrId::MenuLanguage));
        mb->SetMenuLabel(3, tr(StrId::MenuHelp));

        auto setMenuText = [mb](int id, StrId s) {
            if (auto* item = mb->FindItem(id)) item->SetItemLabel(tr(s));
        };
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
        gateShapeChoice_->SetSelection(static_cast<int>(gateCfg_.shape));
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
    if (vnaSplitter_ && vnaSplitter_->GetParent()) vnaSplitter_->GetParent()->Layout();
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

void MainFrame::syncCenterSpanFromStartStop() {
    if (updatingFreqFields_) return;
    double startMHz = 0.0, stopMHz = 0.0;
    if (txtStartMHz_->GetValue().ToDouble(&startMHz) && txtStopMHz_->GetValue().ToDouble(&stopMHz) && stopMHz > startMHz) {
        updatingFreqFields_ = true;
        txtCenterMHz_->SetValue(wxString::Format(wxT("%.6g"), 0.5 * (startMHz + stopMHz)));
        txtSpanMHz_->SetValue(wxString::Format(wxT("%.6g"), stopMHz - startMHz));
        updatingFreqFields_ = false;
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
    }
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
    const int ifbwHz = selectedIfbwHz();
    z0_ = z0;

    if (worker_.joinable()) {
        worker_.join();
    }
    const uint64_t gen = workerGen_.fetch_add(1) + 1;
    stopRequested_.store(false);
    workerRunning_.store(true);
    btnSingle_->Enable(false);
    btnCont_->Enable(false);
    btnStop_->Enable(true);
    SetStatusText(tr(StrId::MsgSweeping), 0);

    worker_ = std::thread([this, task, startHz, stopHz, points, avg, ifbwHz, gen]() {
        const bool continuous = (task == WorkerTask::ContinuousSweep);
        std::string ifbwErr;
        if (!device_.setIfbwHz(ifbwHz, ifbwErr)) {
            CallAfter([this, ifbwErr, gen]() {
                if (workerGen_.load() != gen) return;
                SetStatusText(wxString::FromUTF8(ifbwErr.c_str()), 0);
                wxMessageBox(wxString::FromUTF8(ifbwErr.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
            });
            workerRunning_.store(false);
            CallAfter([this, gen]() {
                if (workerGen_.load() != gen) return;
                btnSingle_->Enable(true);
                btnCont_->Enable(true);
                btnStop_->Enable(false);
            });
            return;
        }
        do {
            SweepData raw;
            std::string err;
            bool ok = device_.sweep(
                startHz, stopHz, points, avg, raw, err, &stopRequested_,
                [this, gen](int done, int total) {
                    CallAfter([this, done, total, gen]() {
                        if (workerGen_.load() != gen) return;
                        SetStatusText(wxString::Format(wxT("%s (%d/%d)"), tr(StrId::MsgSweeping), done, total), 0);
                    });
                });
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
            CallAfter([this, raw = std::move(raw), task, gen]() {
                if (workerGen_.load() != gen) return;
                onSweepCompleted(raw, task);
            });
            if (continuous) {
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
        } while (continuous && !stopRequested_.load());

        if (!continuous || stopRequested_.load()) {
            device_.exitUsbDataMode();
        }
        workerRunning_.store(false);
        CallAfter([this, gen]() {
            if (workerGen_.load() != gen) return;
            btnSingle_->Enable(true);
            btnCont_->Enable(true);
            btnStop_->Enable(false);
            if (stopRequested_.load()) {
                SetStatusText(tr(StrId::MsgSweepStopped), 0);
            }
        });
    });
}

void MainFrame::stopWorker() {
    workerGen_.fetch_add(1);
    stopRequested_.store(true);
    if (worker_.joinable()) {
        worker_.join();
    }
    workerRunning_.store(false);
    if (btnSingle_) btnSingle_->Enable(true);
    if (btnCont_) btnCont_->Enable(true);
    if (btnStop_) btnStop_->Enable(false);
}

void MainFrame::onSweepCompleted(const SweepData& rawSweep, WorkerTask task) {
    currentSweep_ = rawSweep;
    switch (task) {
        case WorkerTask::CaptureOpen:
            calData_.setStandard('O', rawSweep);
            SetStatusText(tr(StrId::MsgCalCaptured) + wxT(" (Open)"), 0);
            break;
        case WorkerTask::CaptureShort:
            calData_.setStandard('S', rawSweep);
            SetStatusText(tr(StrId::MsgCalCaptured) + wxT(" (Short)"), 0);
            break;
        case WorkerTask::CaptureLoad:
            calData_.setStandard('L', rawSweep);
            SetStatusText(tr(StrId::MsgCalCaptured) + wxT(" (Load)"), 0);
            break;
        case WorkerTask::CaptureIso:
            calData_.setStandard('I', rawSweep);
            SetStatusText(tr(StrId::MsgCalCaptured) + wxT(" (Isolation)"), 0);
            break;
        case WorkerTask::CaptureThru:
            calData_.setStandard('T', rawSweep);
            SetStatusText(tr(StrId::MsgCalCaptured) + wxT(" (Thru)"), 0);
            break;
        default:
            SetStatusText(wxString::Format(wxT("%s (%zu pts)"), tr(StrId::MsgSweepDone), currentSweep_.size()), 0);
            break;
    }
    updateCalButtonLabels();
    updateCalibrationStatus();
    recomputeAndRefreshViews();
}

void MainFrame::recomputeAndRefreshViews(bool refreshTable) {
    if (!currentSweep_.empty()) {
        double extPs = 0.0;
        if (txtPortExtPs_->GetValue().ToDouble(&extPs)) {
            calData_.portExtensionPs = extPs;
        }
        double z0Val = 50.0;
        if (txtZ0_->GetValue().ToDouble(&z0Val) && z0Val > 0.0) {
            z0_ = z0Val;
        }
        calData_.enabled = chkApplyCal_->GetValue();
        calData_.apply(currentSweep_, z0_);

        double vf = 0.66;
        if (txtTdrVf_->GetValue().ToDouble(&vf)) {
            gateCfg_.velocityFactor = std::clamp(vf, 0.05, 1.0);
        }
        applyTimeDomainGate(currentSweep_, gateCfg_);
    }

    if (gateCfg_.enabled) {
        SetStatusText(tr(StrId::StatusGatedPrefix) + wxT(" ") +
                      wxString::FromUTF8(describeTimeGate(gateCfg_).c_str()), 1);
    } else {
        SetStatusText(tr(StrId::HintMarkerUsage), 1);
    }

    updateVnaPlots();
    updateImpedanceViews();
    updateTdrView();
    if (refreshTable) {
        updateDataTable();
    }
}

void MainFrame::updateVnaPlots() {
    PlotConfig cfg;
    cfg.title = tr(StrId::PlotVnaTitle);
    cfg.xLabel = tr(StrId::ColFreqMHz);
    int fmtIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    VnaFormat fmt = static_cast<VnaFormat>(fmtIdx);
    cfg.y1Label = vnaFormatChoice_->GetString(fmtIdx);
    cfg.y1PreferFixed = (fmt == VnaFormat::LogMag);
    const ManualYRange& yr = vnaYRanges_[fmtIdx];
    cfg.autoY1 = yr.autoScale;
    cfg.y1Min = yr.minVal;
    cfg.y1Max = yr.maxVal;

    std::vector<PlotSeries> series;
    if (!currentSweep_.empty()) {
        std::vector<double> xMHz(currentSweep_.size());
        for (size_t i = 0; i < currentSweep_.size(); ++i) {
            xMHz[i] = currentSweep_.freqHz[i] / 1e6;
        }
        if (chkShowS11_->GetValue()) {
            PlotSeries s11;
            s11.name = wxT("S11");
            s11.x = xMHz;
            s11.y = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s11, fmt);
            s11.color = wxColour(0, 114, 189);
            series.push_back(std::move(s11));
        }
        if (chkShowS21_->GetValue()) {
            PlotSeries s21;
            s21.name = wxT("S21");
            s21.x = xMHz;
            s21.y = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s21, fmt);
            s21.color = wxColour(217, 83, 25);
            series.push_back(std::move(s21));
        }
        if (gateCfg_.enabled && chkShowUngated_->GetValue()) {
            const auto& ug11 = (currentSweep_.s11Cal.size() == currentSweep_.size()) ? currentSweep_.s11Cal : currentSweep_.s11;
            const auto& ug21 = (currentSweep_.s21Cal.size() == currentSweep_.size()) ? currentSweep_.s21Cal : currentSweep_.s21;
            if (chkShowS11_->GetValue() && (gateCfg_.target == GateTarget::S11 || gateCfg_.target == GateTarget::Both)) {
                PlotSeries u11;
                u11.name = tr(StrId::TraceUngated) + wxT(" S11");
                u11.x = xMHz;
                u11.y = computeVnaTrace(currentSweep_.freqHz, ug11, fmt);
                u11.color = wxColour(135, 160, 185);
                u11.dashed = true;
                u11.lineWidth = 1;
                series.push_back(std::move(u11));
            }
            if (chkShowS21_->GetValue() && (gateCfg_.target == GateTarget::S21 || gateCfg_.target == GateTarget::Both)) {
                PlotSeries u21;
                u21.name = tr(StrId::TraceUngated) + wxT(" S21");
                u21.x = xMHz;
                u21.y = computeVnaTrace(currentSweep_.freqHz, ug21, fmt);
                u21.color = wxColour(210, 155, 130);
                u21.dashed = true;
                u21.lineWidth = 1;
                series.push_back(std::move(u21));
            }
        }
        if (hasRef_ && chkShowRef_->GetValue() && !refSweep_.empty()) {
            std::vector<double> rxMHz(refSweep_.size());
            for (size_t i = 0; i < refSweep_.size(); ++i) {
                rxMHz[i] = refSweep_.freqHz[i] / 1e6;
            }
            if (chkShowS11_->GetValue()) {
                PlotSeries r11;
                r11.name = wxT("Ref S11");
                r11.x = rxMHz;
                r11.y = computeVnaTrace(refSweep_.freqHz, refSweep_.s11, fmt);
                r11.color = wxColour(110, 145, 185);
                r11.dashed = true;
                r11.lineWidth = 1;
                series.push_back(std::move(r11));
            }
            if (chkShowS21_->GetValue()) {
                PlotSeries r21;
                r21.name = wxT("Ref S21");
                r21.x = rxMHz;
                r21.y = computeVnaTrace(refSweep_.freqHz, refSweep_.s21, fmt);
                r21.color = wxColour(200, 140, 115);
                r21.dashed = true;
                r21.lineWidth = 1;
                series.push_back(std::move(r21));
            }
        }
    }

    vnaPlot_->setConfig(cfg);
    vnaPlot_->setSeries(std::move(series));

    smithPlot_->setTitle(tr(StrId::PlotSmithTitle));
    smithPlot_->setData(
        currentSweep_.freqHz,
        currentSweep_.s11,
        refSweep_.s11,
        hasRef_ && chkShowRef_->GetValue(),
        z0_);
}

void MainFrame::updateImpedanceViews() {
    int mIdx = std::max(0, impMethodChoice_->GetSelection());
    ImpedanceMethod method = static_cast<ImpedanceMethod>(mIdx);
    currentImp_ = computeImpedanceSweep(currentSweep_, method, z0_);

    int pIdx = std::clamp(impPlotModeChoice_->GetSelection(), 0, 3);
    PlotConfig cfg;
    cfg.title = tr(StrId::PlotImpTitle);
    cfg.xLabel = tr(StrId::ColFreqMHz);
    cfg.logX = true;
    const ManualYRange& y1r = impY1Ranges_[pIdx];
    const ManualYRange& y2r = impY2Ranges_[pIdx];
    cfg.autoY1 = y1r.autoScale;
    cfg.y1Min = y1r.minVal;
    cfg.y1Max = y1r.maxVal;
    cfg.autoY2 = y2r.autoScale;
    cfg.y2Min = y2r.minVal;
    cfg.y2Max = y2r.maxVal;

    std::vector<PlotSeries> series;
    if (!currentImp_.empty()) {
        std::vector<double> xMHz(currentImp_.size());
        for (size_t i = 0; i < currentImp_.size(); ++i) {
            xMHz[i] = currentImp_[i].freqHz / 1e6;
        }

        if (pIdx == 0) {
            // |Z| (log) + Phase (deg)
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
            for (const auto& pt : currentImp_) {
                zSer.y.push_back(std::max(1e-4, pt.magZ));
                phSer.y.push_back(pt.phaseDeg);
            }
            series.push_back(std::move(zSer));
            series.push_back(std::move(phSer));
        } else if (pIdx == 1) {
            // Rs & Xs (or Rp & Xp)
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
            for (const auto& pt : currentImp_) {
                rSer.y.push_back(parallel ? pt.rp : pt.rs);
                xSer.y.push_back(parallel ? pt.xp : pt.xs);
            }
            series.push_back(std::move(rSer));
            series.push_back(std::move(xSer));
        } else if (pIdx == 2) {
            // Ls (uH) & Q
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
            for (const auto& pt : currentImp_) {
                lSer.y.push_back((parallel ? pt.lp : pt.ls) * 1e6);
                qSer.y.push_back(std::min(pt.q, 2000.0));
            }
            series.push_back(std::move(lSer));
            series.push_back(std::move(qSer));
        } else {
            // Cs (pF) & D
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
            for (const auto& pt : currentImp_) {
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
    if (mx <= 0.0 && !currentImp_.empty()) {
        mx = currentImp_[currentImp_.size() / 2].freqHz / 1e6;
    }
    updateLcrReadout(mx);
}

void MainFrame::updateLcrReadout(double freqMHz) {
    if (currentImp_.empty()) {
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
    double bestDiff = std::abs(currentImp_[0].freqHz - targetHz);
    for (size_t i = 1; i < currentImp_.size(); ++i) {
        double d = std::abs(currentImp_[i].freqHz - targetHz);
        if (d < bestDiff) {
            bestDiff = d;
            bestIdx = i;
        }
    }

    const auto& pt = currentImp_[bestIdx];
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

    auto srf = findSelfResonantFrequency(currentImp_);
    if (srf.has_value()) {
        valLcrSrf_->SetLabel(wxString::FromUTF8(formatFreq(*srf).c_str()));
    } else {
        valLcrSrf_->SetLabel(tr(StrId::SrfNone));
    }
}

void MainFrame::updateTdrView() {
    PlotConfig cfg;
    cfg.title = tr(StrId::PlotTdrTitle);
    const bool useTime = (gateCfg_.unit == GateUnit::TimeNs);
    cfg.xLabel = useTime ? tr(StrId::AxisTimeNs) : tr(StrId::AxisDistanceM);
    cfg.y1Label = tr(StrId::AxisAmplitude);
    cfg.autoY1 = tdrYRange_.autoScale;
    cfg.y1Min = tdrYRange_.minVal;
    cfg.y1Max = tdrYRange_.maxVal;

    std::vector<PlotSeries> series;
    if (currentSweep_.size() >= 4) {
        double vf = 0.66;
        txtTdrVf_->GetValue().ToDouble(&vf);
        vf = std::clamp(vf, 0.05, 1.0);
        WindowType win = static_cast<WindowType>(std::clamp(tdrWinChoice_->GetSelection(), 0, 2));
        const int modeIdx = std::clamp(tdrModeChoice_->GetSelection(), 0, 2);
        const bool isTx = (gateCfg_.target == GateTarget::S21);

        const auto& ungatedS = isTx
            ? ((currentSweep_.s21Cal.size() == currentSweep_.size()) ? currentSweep_.s21Cal : currentSweep_.s21)
            : ((currentSweep_.s11Cal.size() == currentSweep_.size()) ? currentSweep_.s11Cal : currentSweep_.s11);
        const auto& gatedS = isTx ? currentSweep_.s21 : currentSweep_.s11;

        TdrResult tdrUg = computeTdr(currentSweep_.freqHz, ungatedS, vf, win, isTx);
        if (!tdrUg.distanceM.empty()) {
            auto pickY = [&](const TdrResult& r) -> const std::vector<double>& {
                if (modeIdx == 1) return r.step;
                if (modeIdx == 2) return r.bandpassMag;
                return r.impulse;
            };
            const auto& xVecUg = useTime ? tdrUg.timeNs : tdrUg.distanceM;

            if (gateCfg_.enabled) {
                PlotSeries sUg;
                sUg.name = tr(StrId::TraceUngated);
                sUg.x = xVecUg;
                sUg.y = pickY(tdrUg);
                sUg.color = wxColour(140, 150, 165);
                sUg.dashed = true;
                sUg.lineWidth = 1;
                series.push_back(std::move(sUg));

                TdrResult tdrG = computeTdr(currentSweep_.freqHz, gatedS, vf, win, isTx);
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

    cfg.highlightBand.enabled = gateCfg_.enabled;
    cfg.highlightBand.draggable = gateCfg_.enabled;
    cfg.highlightBand.xStart = gateCfg_.startValue;
    cfg.highlightBand.xStop = gateCfg_.stopValue;
    if (gateCfg_.mode == GateMode::Bandpass) {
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

    if (!currentSweep_.empty()) {
        auto s11Db = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s11, VnaFormat::LogMag);
        auto s11Deg = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s11, VnaFormat::PhaseDeg);
        auto vswr = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s11, VnaFormat::VSWR);
        auto s21Db = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s21, VnaFormat::LogMag);
        auto s21Deg = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s21, VnaFormat::PhaseDeg);

        for (size_t i = 0; i < currentSweep_.size(); ++i) {
            long row = dataTable_->InsertItem(static_cast<long>(i), wxString::Format(wxT("%zu"), i));
            dataTable_->SetItem(row, 1, wxString::Format(wxT("%.4f"), currentSweep_.freqHz[i] / 1e6));
            dataTable_->SetItem(row, 2, wxString::Format(wxT("%.2f"), s11Db[i]));
            dataTable_->SetItem(row, 3, wxString::Format(wxT("%.1f"), s11Deg[i]));
            dataTable_->SetItem(row, 4, wxString::Format(wxT("%.2f"), vswr[i]));
            dataTable_->SetItem(row, 5, wxString::Format(wxT("%.2f"), s21Db[i]));
            dataTable_->SetItem(row, 6, wxString::Format(wxT("%.1f"), s21Deg[i]));

            if (i < currentImp_.size()) {
                const auto& imp = currentImp_[i];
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
    auto fmtBtn = [](StrId id, bool done) {
        return tr(id) + (done ? wxT(" [OK]") : wxT(""));
    };
    btnCalOpen_->SetLabel(fmtBtn(StrId::BtnOpen, calData_.hasOpen));
    btnCalShort_->SetLabel(fmtBtn(StrId::BtnShort, calData_.hasShort));
    btnCalLoad_->SetLabel(fmtBtn(StrId::BtnLoad, calData_.hasLoad));
    btnCalIso_->SetLabel(fmtBtn(StrId::BtnIso, calData_.hasIso));
    btnCalThru_->SetLabel(fmtBtn(StrId::BtnThru, calData_.hasThru));
    updateLeftPanelLayout();
}

void MainFrame::updateCalibrationStatus() {
    wxString status;
    bool ready = false;
    if (calData_.canApply1Port() && calData_.canApply2Port()) {
        status = tr(StrId::CalReady2Port);
        ready = true;
    } else if (calData_.canApply1Port()) {
        status = tr(StrId::CalReady1Port);
        ready = true;
    } else if (calData_.canApplyTrl()) {
        status = tr(StrId::CalReadyTrl);
        ready = true;
    } else {
        status = tr(StrId::CalUncalibrated);
    }

    if (!calData_.calKit.isAllIdeal()) {
        wxString kitShort = wxString::FromUTF8(calData_.calKit.name.c_str());
        if (kitShort.length() > 14) {
            kitShort = kitShort.Left(13) + wxT("...");
        }
        status += wxT(" [") + kitShort + wxT("]");
    }
    if (calData_.canApplyTrl() && calData_.canApply1Port()) {
        status += wxT(" [+TRL]");
    }

    lblCalStatus_->SetLabel(status);
    lblCalStatus_->SetForegroundColour(ready ? wxColour(20, 120, 45) : wxColour(120, 90, 20));

    wxString tip = wxT("Cal Kit: ") + wxString::FromUTF8(calData_.calKit.name.c_str());
    if (calData_.canApplyTrl()) {
        tip += wxT("\nTRL: ") + wxString::FromUTF8(calData_.trl.statusSummary.c_str());
    }
    if (!currentSweep_.empty()) {
        std::string warn;
        if (calData_.calKit.checkSweepFreqWarnings(currentSweep_.freqHz.front(), currentSweep_.freqHz.back(), warn) &&
            !warn.empty()) {
            tip += wxT("\n") + wxString::FromUTF8(warn.c_str());
        }
    }
    lblCalStatus_->SetToolTip(tip);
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
    if (!currentSweep_.empty()) {
        refSweep_ = currentSweep_;
        hasRef_ = true;
        updateVnaPlots();
    }
}

void MainFrame::onClearRef(wxCommandEvent&) {
    hasRef_ = false;
    refSweep_.clear();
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
    calData_.clear();
    updateCalButtonLabels();
    updateCalibrationStatus();
    recomputeAndRefreshViews();
}

void MainFrame::onApplyCalToggle(wxCommandEvent& evt) {
    bool checked = chkApplyCal_->GetValue();
    if (evt.GetId() == ID_CAL_APPLY) {
        if (auto* item = GetMenuBar()->FindItem(ID_CAL_APPLY)) {
            checked = item->IsChecked();
            chkApplyCal_->SetValue(checked);
        }
    } else if (auto* item = GetMenuBar()->FindItem(ID_CAL_APPLY)) {
        item->Check(checked);
    }
    calData_.enabled = checked;
    recomputeAndRefreshViews();
}

void MainFrame::onCalParamChanged(wxCommandEvent&) {
    recomputeAndRefreshViews();
}

void MainFrame::syncVnaScaleControls() {
    updatingScaleFields_ = true;
    int fmtIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    syncYRangeWidgets(vnaYRanges_[fmtIdx], chkVnaAutoY_, txtVnaYMin_, txtVnaYMax_);
    updatingScaleFields_ = false;
}

void MainFrame::syncImpScaleControls() {
    updatingScaleFields_ = true;
    int pIdx = std::clamp(impPlotModeChoice_->GetSelection(), 0, 3);
    syncYRangeWidgets(impY1Ranges_[pIdx], chkImpAutoY1_, txtImpY1Min_, txtImpY1Max_);
    syncYRangeWidgets(impY2Ranges_[pIdx], chkImpAutoY2_, txtImpY2Min_, txtImpY2Max_);
    updatingScaleFields_ = false;
}

void MainFrame::syncTdrScaleControls() {
    updatingScaleFields_ = true;
    syncYRangeWidgets(tdrYRange_, chkTdrAutoY_, txtTdrYMin_, txtTdrYMax_);
    updatingScaleFields_ = false;
}

void MainFrame::onVnaDisplayChanged(wxCommandEvent&) { updateVnaPlots(); }

void MainFrame::onVnaFormatChanged(wxCommandEvent&) {
    syncVnaScaleControls();
    updateVnaPlots();
}

void MainFrame::onVnaScaleChanged(wxCommandEvent&) {
    if (updatingScaleFields_) return;
    int fmtIdx = std::clamp(vnaFormatChoice_->GetSelection(), 0, 6);
    ManualYRange& r = vnaYRanges_[fmtIdx];
    const bool newAuto = chkVnaAutoY_->GetValue();
    if (newAuto != r.autoScale) {
        r.autoScale = newAuto;
        seedRangeFromPlotIfNeeded(r, vnaPlot_->lastY1Min(), vnaPlot_->lastY1Max());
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
    vnaYRanges_[fmtIdx].autoScale = true;
    syncVnaScaleControls();
    updateVnaPlots();
}

void MainFrame::onImpedanceChanged(wxCommandEvent&) {
    syncImpScaleControls();
    updateImpedanceViews();
    updateDataTable();
}

void MainFrame::onImpScaleChanged(wxCommandEvent&) {
    if (updatingScaleFields_) return;
    int pIdx = std::clamp(impPlotModeChoice_->GetSelection(), 0, 3);
    ManualYRange& y1r = impY1Ranges_[pIdx];
    ManualYRange& y2r = impY2Ranges_[pIdx];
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
    recomputeAndRefreshViews(false);
}

void MainFrame::onTdrScaleChanged(wxCommandEvent&) {
    if (updatingScaleFields_) return;
    const bool newAuto = chkTdrAutoY_->GetValue();
    if (newAuto != tdrYRange_.autoScale) {
        tdrYRange_.autoScale = newAuto;
        seedRangeFromPlotIfNeeded(tdrYRange_, tdrPlot_->lastY1Min(), tdrPlot_->lastY1Max());
        syncTdrScaleControls();
        updateTdrView();
        return;
    }
    if (!tdrYRange_.autoScale && tryParseYRange(txtTdrYMin_, txtTdrYMax_, false, tdrYRange_)) {
        updateTdrView();
    }
}

void MainFrame::syncGateControlsFromConfig() {
    updatingGateFields_ = true;
    chkGateEnable_->SetValue(gateCfg_.enabled);
    gateModeChoice_->SetSelection(static_cast<int>(gateCfg_.mode));
    gateShapeChoice_->SetSelection(static_cast<int>(gateCfg_.shape));
    gateTargetChoice_->SetSelection(static_cast<int>(gateCfg_.target));
    gateUnitChoice_->SetSelection(static_cast<int>(gateCfg_.unit));
    chkGateEdgeNorm_->SetValue(gateCfg_.edgeRenormalize);
    txtGateStart_->SetValue(wxString::Format(wxT("%.3f"), gateCfg_.startValue));
    txtGateStop_->SetValue(wxString::Format(wxT("%.3f"), gateCfg_.stopValue));
    updatingGateFields_ = false;
}

void MainFrame::parseGateControlsIntoConfig() {
    if (updatingGateFields_) return;
    gateCfg_.enabled = chkGateEnable_->GetValue();
    gateCfg_.mode = static_cast<GateMode>(std::clamp(gateModeChoice_->GetSelection(), 0, 1));
    gateCfg_.shape = static_cast<GateShape>(std::clamp(gateShapeChoice_->GetSelection(), 0, 3));
    gateCfg_.target = static_cast<GateTarget>(std::clamp(gateTargetChoice_->GetSelection(), 0, 2));
    gateCfg_.unit = static_cast<GateUnit>(std::clamp(gateUnitChoice_->GetSelection(), 0, 1));
    gateCfg_.edgeRenormalize = chkGateEdgeNorm_->GetValue();

    double vf = 0.66;
    if (txtTdrVf_->GetValue().ToDouble(&vf)) {
        gateCfg_.velocityFactor = std::clamp(vf, 0.05, 1.0);
    }
    double v0 = gateCfg_.startValue;
    double v1 = gateCfg_.stopValue;
    if (txtGateStart_->GetValue().ToDouble(&v0)) {
        gateCfg_.startValue = v0;
    }
    if (txtGateStop_->GetValue().ToDouble(&v1)) {
        gateCfg_.stopValue = v1;
    }
}

void MainFrame::onGateChanged(wxCommandEvent&) {
    if (updatingGateFields_) return;
    parseGateControlsIntoConfig();
    recomputeAndRefreshViews(true);
}

void MainFrame::onGateUnitChanged(wxCommandEvent&) {
    if (updatingGateFields_) return;
    GateUnit oldUnit = gateCfg_.unit;
    GateUnit newUnit = static_cast<GateUnit>(std::clamp(gateUnitChoice_->GetSelection(), 0, 1));
    if (oldUnit != newUnit) {
        double vf = 0.66;
        if (txtTdrVf_->GetValue().ToDouble(&vf)) {
            gateCfg_.velocityFactor = std::clamp(vf, 0.05, 1.0);
        }
        bool isTx = (gateCfg_.target == GateTarget::S21);
        double t0 = gateValueToTimeSec(gateCfg_.startValue, oldUnit, gateCfg_.velocityFactor, isTx);
        double t1 = gateValueToTimeSec(gateCfg_.stopValue, oldUnit, gateCfg_.velocityFactor, isTx);
        gateCfg_.unit = newUnit;
        gateCfg_.startValue = timeSecToGateValue(t0, newUnit, gateCfg_.velocityFactor, isTx);
        gateCfg_.stopValue = timeSecToGateValue(t1, newUnit, gateCfg_.velocityFactor, isTx);
        syncGateControlsFromConfig();
    }
    recomputeAndRefreshViews(true);
}

void MainFrame::onGateToPeak(wxCommandEvent&) {
    if (currentSweep_.size() < 4) return;
    double vf = 0.66;
    if (txtTdrVf_->GetValue().ToDouble(&vf)) {
        gateCfg_.velocityFactor = std::clamp(vf, 0.05, 1.0);
    }
    WindowType win = static_cast<WindowType>(std::clamp(tdrWinChoice_->GetSelection(), 0, 2));
    bool isTx = (gateCfg_.target == GateTarget::S21);
    const auto& ugS = isTx
        ? ((currentSweep_.s21Cal.size() == currentSweep_.size()) ? currentSweep_.s21Cal : currentSweep_.s21)
        : ((currentSweep_.s11Cal.size() == currentSweep_.size()) ? currentSweep_.s11Cal : currentSweep_.s11);
    TdrResult r = computeTdr(currentSweep_.freqHz, ugS, gateCfg_.velocityFactor, win, isTx);
    if (r.distanceM.empty()) return;

    const bool useTime = (gateCfg_.unit == GateUnit::TimeNs);
    double center = (tdrModeChoice_->GetSelection() == 2)
        ? (useTime ? r.bandpassPeakTimeNs : r.bandpassPeakDistanceM)
        : (useTime ? gateValueToTimeSec(r.peakDistanceM, GateUnit::DistanceM, gateCfg_.velocityFactor, isTx) * 1e9
                   : r.peakDistanceM);
    double freqSpan = currentSweep_.freqHz.back() - currentSweep_.freqHz.front();
    double resTimeSec = (freqSpan > 0.0) ? (3.0 / freqSpan) : 2e-9;
    double halfWidth = timeSecToGateValue(resTimeSec, gateCfg_.unit, gateCfg_.velocityFactor, isTx);
    halfWidth = std::max(halfWidth, useTime ? 1.5 : 0.25);

    gateCfg_.enabled = true;
    gateCfg_.startValue = std::max(0.0, center - halfWidth);
    gateCfg_.stopValue = center + halfWidth;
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
    if (importedZ0 > 0.0) {
        z0_ = importedZ0;
        txtZ0_->SetValue(wxString::Format(wxT("%.6g"), z0_));
    }
    currentSweep_ = std::move(loaded);
    recomputeAndRefreshViews();
    SetStatusText(tr(StrId::MsgImported), 0);
}

void MainFrame::onExportS1P(wxCommandEvent&) {
    if (currentSweep_.empty()) {
        wxMessageBox(tr(StrId::MsgNoData), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    wxFileDialog dlg(this, tr(StrId::MenuExportS1P), wxEmptyString, wxT("measurement.s1p"),
                     wxT("Touchstone S1P (*.s1p)|*.s1p"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    std::string gateNote = gateCfg_.enabled ? describeTimeGate(gateCfg_) : "";
    if (!exportTouchstoneS1P(std::string(dlg.GetPath().ToUTF8()), currentSweep_, z0_, err, gateNote)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgExported), 0);
}

void MainFrame::onExportS2P(wxCommandEvent&) {
    if (currentSweep_.empty()) {
        wxMessageBox(tr(StrId::MsgNoData), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    wxFileDialog dlg(this, tr(StrId::MenuExportS2P), wxEmptyString, wxT("measurement.s2p"),
                     wxT("Touchstone S2P (*.s2p)|*.s2p"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    std::string gateNote = gateCfg_.enabled ? describeTimeGate(gateCfg_) : "";
    if (!exportTouchstoneS2P(std::string(dlg.GetPath().ToUTF8()), currentSweep_, z0_, err, gateNote)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgExported), 0);
}

void MainFrame::onExportCsv(wxCommandEvent&) {
    if (currentSweep_.empty()) {
        wxMessageBox(tr(StrId::MsgNoData), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    wxFileDialog dlg(this, tr(StrId::MenuExportCsv), wxEmptyString, wxT("measurement.csv"),
                     wxT("CSV (*.csv)|*.csv"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    std::string gateNote = gateCfg_.enabled ? describeTimeGate(gateCfg_) : "";
    if (!exportCsv(std::string(dlg.GetPath().ToUTF8()), currentSweep_, currentImp_, err, gateNote)) {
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
    if (page == 0) ok = vnaPlot_->savePng(dlg.GetPath());
    else if (page == 1) ok = impPlot_->savePng(dlg.GetPath());
    else if (page == 2) ok = tdrPlot_->savePng(dlg.GetPath());
    else ok = smithPlot_->savePng(dlg.GetPath());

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
    wxFileDialog dlg(this, tr(StrId::MenuCalSave), wxEmptyString, wxT("nanolite_vna.cal"),
                     wxT("Calibration (*.cal)|*.cal"), wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    if (!calData_.saveToFile(std::string(dlg.GetPath().ToUTF8()), err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    SetStatusText(tr(StrId::MsgCalSaved), 0);
}

void MainFrame::onLoadCalFile(wxCommandEvent&) {
    wxFileDialog dlg(this, tr(StrId::MenuCalLoadFile), wxEmptyString, wxEmptyString,
                     wxT("Calibration (*.cal)|*.cal"), wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;
    std::string err;
    if (!calData_.loadFromFile(std::string(dlg.GetPath().ToUTF8()), err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    chkApplyCal_->SetValue(calData_.enabled);
    if (auto* item = GetMenuBar()->FindItem(ID_CAL_APPLY)) item->Check(calData_.enabled);
    txtPortExtPs_->SetValue(wxString::Format(wxT("%.3g"), calData_.portExtensionPs));
    updateCalButtonLabels();
    updateCalibrationStatus();
    recomputeAndRefreshViews();
    SetStatusText(tr(StrId::MsgCalLoaded), 0);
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
    z0_ = z0;
    if (!device_.setIfbwHz(selectedIfbwHz(), outErr)) {
        return false;
    }
    const bool ok = device_.sweep(startHz, stopHz, points, avg, outRaw, outErr, nullptr, nullptr);
    device_.exitUsbDataMode();
    if (ok) {
        currentSweep_ = outRaw;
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
    cbs.getCurrentSweep = [this]() -> const SweepData& { return currentSweep_; };
    cbs.setCurrentSweep = [this](const SweepData& sw) {
        currentSweep_ = sw;
        recomputeAndRefreshViews();
    };
    cbs.getRefZ0 = [this]() {
        double z = z0_;
        if (txtZ0_ && txtZ0_->GetValue().ToDouble(&z) && z > 0.0) {
            return z;
        }
        return z0_;
    };
    cbs.onCalibrationChanged = [this]() {
        updateCalButtonLabels();
        updateCalibrationStatus();
        updateLeftPanelLayout();
        recomputeAndRefreshViews();
    };

    CalKitTrlDialog dlg(this, calData_, std::move(cbs));
    dlg.ShowModal();
    updateCalButtonLabels();
    updateCalibrationStatus();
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
    evt.Skip();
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
    currentSweep_ = std::move(demo);
    recomputeAndRefreshViews();
}

bool MainFrame::verifyLeftPaneLayoutForTest() {
    if (!leftPanel_ || !leftPanel_->GetSizer()) return false;

    const Lang origLang = I18n::lang();
    const wxArrayString origPorts = portChoice_->GetStrings();
    const int origPortSel = portChoice_->GetSelection();
    const bool origOpen = calData_.hasOpen;
    const bool origShort = calData_.hasShort;
    const bool origLoad = calData_.hasLoad;
    const bool origIso = calData_.hasIso;
    const bool origThru = calData_.hasThru;

    portChoice_->Append(wxT("COM99 - Very Long Standard Serial over Bluetooth Link Description (COM99)"));
    portChoice_->SetSelection(static_cast<int>(portChoice_->GetCount()) - 1);
    calData_.hasOpen = true;
    calData_.hasShort = true;
    calData_.hasLoad = true;
    calData_.hasIso = true;
    calData_.hasThru = true;
    updateCalButtonLabels();

    const std::vector<wxWindow*> controls = {
        portChoice_, btnRefresh_, btnConnect_,
        txtStartMHz_, txtStopMHz_, txtCenterMHz_, txtSpanMHz_, txtPoints_, txtAvg_, ifbwChoice_,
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
    calData_.hasOpen = origOpen;
    calData_.hasShort = origShort;
    calData_.hasLoad = origLoad;
    calData_.hasIso = origIso;
    calData_.hasThru = origThru;
    updateCalButtonLabels();
    applyLanguage(origLang);
    SendSizeEvent();
    updateLeftPanelLayout();

    return ok;
}

bool MainFrame::verifyOffscreenRenderForTest() {
    const TimeGateConfig origGate = gateCfg_;

    // Test Bandpass and Notch gating + offscreen rendering
    gateCfg_.enabled = true;
    gateCfg_.mode = GateMode::Bandpass;
    gateCfg_.unit = GateUnit::DistanceM;
    gateCfg_.startValue = 0.2;
    gateCfg_.stopValue = 2.0;
    syncGateControlsFromConfig();
    recomputeAndRefreshViews(true);

    wxBitmap bmp(900, 560, 24);
    wxMemoryDC dc(bmp);
    vnaPlot_->renderToDC(dc, 900, 560);
    smithPlot_->renderToDC(dc, 560, 560);
    impPlot_->renderToDC(dc, 900, 560);
    tdrPlot_->renderToDC(dc, 900, 560);

    gateCfg_.mode = GateMode::Notch;
    syncGateControlsFromConfig();
    recomputeAndRefreshViews(true);
    tdrPlot_->renderToDC(dc, 900, 560);

    // Test manual Y-axis scale rendering (VNA, Impedance Y1/Y2, TDR + degenerate safety)
    const auto origVnaRanges = vnaYRanges_;
    const auto origImpY1 = impY1Ranges_;
    const auto origImpY2 = impY2Ranges_;
    const auto origTdrY = tdrYRange_;
    const int origVnaFmt = vnaFormatChoice_->GetSelection();
    const int origImpPlot = impPlotModeChoice_->GetSelection();
    const int origTdrMode = tdrModeChoice_->GetSelection();

    vnaYRanges_[0] = {false, -60.0, 5.0, true};
    impY1Ranges_[0] = {false, 1.0, 1000.0, true};
    impY2Ranges_[0] = {false, -90.0, 90.0, true};
    tdrYRange_ = {false, -0.5, 1.0, true};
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
    vnaYRanges_[0] = {false, -0.6, 0.1, true};
    updateVnaPlots();
    vnaPlot_->renderToDC(dc, 900, 560);
    const wxRect narrowRect = vnaPlot_->lastPlotRect();

    vnaYRanges_[0] = {false, -0.0004, 0.0004, true};
    updateVnaPlots();
    vnaPlot_->renderToDC(dc, 900, 560);

    vnaYRanges_[0] = {false, -10.0003, -9.9997, true};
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
    impY1Ranges_[0] = {false, 20.0, 80.0, true};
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
    vnaYRanges_[0] = {false, 10.0, -10.0, true};
    impY1Ranges_[0] = {false, 0.0, 0.0, true};
    updateVnaPlots();
    updateImpedanceViews();
    vnaPlot_->renderToDC(dc, 900, 560);
    impPlot_->renderToDC(dc, 900, 560);
    dc.SelectObject(wxNullBitmap);

    vnaFormatChoice_->SetSelection(origVnaFmt);
    impPlotModeChoice_->SetSelection(origImpPlot);
    tdrModeChoice_->SetSelection(origTdrMode);
    vnaYRanges_ = origVnaRanges;
    impY1Ranges_ = origImpY1;
    impY2Ranges_ = origImpY2;
    tdrYRange_ = origTdrY;
    syncVnaScaleControls();
    syncImpScaleControls();
    syncTdrScaleControls();

    bool dlgOk = false;
    {
        CalDialogCallbacks cbs;
        cbs.isDeviceConnected = [this]() { return device_.isConnected(); };
        cbs.getCurrentSweep = [this]() -> const SweepData& { return currentSweep_; };
        cbs.getRefZ0 = [this]() { return z0_; };
        CalKitTrlDialog dlg(this, calData_, std::move(cbs));
        dlgOk = dlg.verifyForTest();
    }
    bool manualOk = false;
    {
        ReferenceManualDialog mDlg(this, 3);
        manualOk = mDlg.verifyForTest();
    }

    bool ok = bmp.IsOk() &&
              GetIcons().IsOk() &&
              dlgOk &&
              manualOk &&
              narrowRect.width >= 40 &&
              wideRect.width >= 40 &&
              wideRect.x > narrowRect.x &&
              wideRect.GetRight() < 900 &&
              vnaPlot_->lastPlotRect().width >= 40 &&
              impPlot_->lastPlotRect().width >= 40 &&
              tdrPlot_->lastPlotRect().width >= 40 &&
              currentImp_.size() == currentSweep_.size() &&
              dataTable_->GetItemCount() == static_cast<int>(currentSweep_.size()) &&
              verifyLeftPaneLayoutForTest();

    gateCfg_ = origGate;
    syncGateControlsFromConfig();
    recomputeAndRefreshViews(true);
    return ok;
}

}  // namespace vna
