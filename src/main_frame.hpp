#pragma once

#include "i18n.hpp"
#include "nanovna_v2.hpp"
#include "plot_panel.hpp"
#include "vna_channel.hpp"
#include "vna_math.hpp"
#include "vna_state.hpp"

#include <array>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/frame.h>
#include <wx/listctrl.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/tglbtn.h>

namespace vna {

class ReferenceManualDialog;

struct ManualYRange {
    bool autoScale = true;
    double minVal = -80.0;
    double maxVal = 10.0;
    bool initialized = false;
};

enum class MultiChViewMode {
    Single = 0,
    OverlayActiveSpan = 1,
    OverlayFullSpan = 2,
    SplitGrid = 3
};

struct SavedMarkerState {
    std::vector<PlotMarker> markers;
    int activeIdx = 0;
};

struct GuiChannelState {
    VnaChannelCore core;
    std::vector<ImpedancePoint> currentImp;

    int vnaFormatIdx = 0;
    bool showS11 = true;
    bool showS21 = true;
    bool showRef = true;
    bool showUngated = true;
    bool vnaLogX = false;
    bool impLogX = true;
    int impModelIdx = 0;
    int impPlotModeIdx = 0;
    int tdrWinIdx = 1;
    int tdrModeIdx = 0;

    std::array<ManualYRange, 7> vnaYRanges{};
    std::array<ManualYRange, 4> impY1Ranges{};
    std::array<ManualYRange, 4> impY2Ranges{};
    ManualYRange tdrYRange{true, -1.0, 1.0, false};

    SavedMarkerState vnaMarkers;
    SavedMarkerState impMarkers;
    SavedMarkerState tdrMarkers;
    int smithMarkerIdx = -1;

    void initDefaultScales();
    void resetAll(int defaultPoints = 201, bool defaultSweepEnabled = false);
    void copyFrom(const GuiChannelState& src, bool includeCalibration);
};

class MainFrame : public wxFrame {
public:
    explicit MainFrame(const wxString& title, bool smokeTestMode = false);
    ~MainFrame() override;

    void applyLanguage(Lang lang);
    void loadSyntheticDemoForTest();
    bool verifyLeftPaneLayoutForTest();
    bool verifyOffscreenRenderForTest();

private:
    enum class WorkerTask {
        None,
        SingleSweep,
        ContinuousSweep,
        CaptureOpen,
        CaptureShort,
        CaptureLoad,
        CaptureIso,
        CaptureThru
    };

    struct ChannelSweepJob {
        int chIdx = 0;
        double startHz = 1e6;
        double stopHz = 150e6;
        int points = 201;
        int averages = 1;
        int ifbwHz = 0;
        SweepSpacing spacing = SweepSpacing::Linear;
    };

    GuiChannelState& activeCh() { return channels_[activeChannel_]; }
    const GuiChannelState& activeCh() const { return channels_[activeChannel_]; }
    VnaChannelCore& activeCore() { return channels_[activeChannel_].core; }
    const VnaChannelCore& activeCore() const { return channels_[activeChannel_].core; }

    void createMenus();
    void rebuildChannelCopyMenu();
    void rebuildQuickSlotsMenu();
    void createLayout();
    wxScrolledWindow* createLeftControlPanel(wxWindow* parent);
    void updateLeftPanelLayout();
    wxWindow* createVnaTab(wxWindow* parent);
    wxWindow* createImpedanceTab(wxWindow* parent);
    wxWindow* createTdrTab(wxWindow* parent);
    wxWindow* createTableTab(wxWindow* parent);

    void switchActiveChannel(int newChIdx);
    void saveUiToChannel(int chIdx);
    void loadChannelToUi(int chIdx);
    void copyChannelTo(int srcIdx, int dstIdx, bool includeCal);
    void resetActiveChannel(bool askConfirm);
    void updateChannelUiIndicators();
    void syncSharedSweepConfig();
    void recomputeChannelData(int chIdx);
    AppSetupState captureAppSetupState(bool includeCalibration, bool includeWindowGeometry);
    bool applyAppSetupState(
        const AppSetupState& state,
        StateLoadMode mode,
        bool applyWindowGeometry,
        std::string& err);
    void tryRestoreLastSessionOnStartup();
    void saveLastSessionOnExit();
    std::vector<int> collectSplitGridChannels() const;
    bool saveSplitGridPng(const wxString& path);

    void refreshPorts();
    bool parseSweepParams(double& startHz, double& stopHz, int& points, int& avg, double& z0);
    int selectedIfbwHz() const;
    int ifbwHzToChoiceIndex(int ifbwHz) const;
    SweepSpacing selectedSweepSpacing() const;
    void flushFocusedCenterSpanFields();
    void syncCenterSpanFromStartStop();
    void syncStartStopFromCenterSpan();
    void startWorker(WorkerTask task);
    void stopWorker();

    void onSweepCompleted(int chIdx, const SweepData& rawSweep, WorkerTask task);
    void recomputeAndRefreshViews(bool refreshTable = true);
    void updateVnaPlots();
    void updateSplitGridPlots(VnaFormat fmt);
    void updateImpedanceViews();
    void updateTdrView();
    void updateDataTable();
    void updateCalibrationStatus();
    void updateLcrReadout(double freqMHz);
    void updateCalButtonLabels();
    void syncGateControlsFromConfig();
    void parseGateControlsIntoConfig();
    void syncVnaScaleControls();
    void syncImpScaleControls();
    void syncTdrScaleControls();

    void onSelectChannelBtn(wxCommandEvent& evt);
    void onSelectChannelMenu(wxCommandEvent& evt);
    void onAltSweepToggle(wxCommandEvent& evt);
    void onAltTargetToggle(wxCommandEvent& evt);
    void onCopyChannelBtn(wxCommandEvent&);
    void onCopyChannelMenuItem(wxCommandEvent& evt);
    void onResetChannelCmd(wxCommandEvent&);
    void onMultiChViewChanged(wxCommandEvent&);

    void onConnectClick(wxCommandEvent&);
    void onRefreshPorts(wxCommandEvent&);
    void onSingleSweep(wxCommandEvent&);
    void onContSweep(wxCommandEvent&);
    void onStopSweep(wxCommandEvent&);
    void onStoreRef(wxCommandEvent&);
    void onClearRef(wxCommandEvent&);
    void onCaptureCal(wxCommandEvent& evt);
    void onResetCal(wxCommandEvent&);
    void onApplyCalToggle(wxCommandEvent&);
    void onCalParamChanged(wxCommandEvent&);
    void onVnaDisplayChanged(wxCommandEvent&);
    void onVnaFormatChanged(wxCommandEvent&);
    void onVnaScaleChanged(wxCommandEvent&);
    void onAutoScaleVna(wxCommandEvent&);
    void onImpedanceChanged(wxCommandEvent&);
    void onImpScaleChanged(wxCommandEvent&);
    void onTdrChanged(wxCommandEvent&);
    void onTdrScaleChanged(wxCommandEvent&);
    void onGateChanged(wxCommandEvent&);
    void onGateUnitChanged(wxCommandEvent&);
    void onGateToPeak(wxCommandEvent&);
    void onStartStopKillFocus(wxFocusEvent& evt);
    void onCenterSpanKillFocus(wxFocusEvent& evt);
    void onSweepFieldTextChanged(wxCommandEvent& evt);
    void onIfbwChoiceChanged(wxCommandEvent& evt);
    void onSweepSpacingChanged(wxCommandEvent& evt);
    void onImportTouchstone(wxCommandEvent&);
    void onSaveState(wxCommandEvent&);
    void onSaveSettingsOnly(wxCommandEvent&);
    void onSaveCalStateOnly(wxCommandEvent&);
    void onRecallState(wxCommandEvent&);
    void onRecallCalStateOnly(wxCommandEvent&);
    void onQuickSaveSlot(wxCommandEvent& evt);
    void onQuickRecallSlot(wxCommandEvent& evt);
    void onAutoRestoreToggle(wxCommandEvent& evt);
    void onResetAllSettings(wxCommandEvent&);
    void onExportS1P(wxCommandEvent&);
    void onExportS2P(wxCommandEvent&);
    void onExportCsv(wxCommandEvent&);
    void onExportPng(wxCommandEvent&);
    void onExportSmithPng(wxCommandEvent&);
    void onSaveCalFile(wxCommandEvent&);
    void onLoadCalFile(wxCommandEvent&);
    void onOpenCalKitTrlDialog(wxCommandEvent&);
    bool runBlockingSingleSweepForDialog(SweepData& outRaw, std::string& outErr);
    void onLanguageSelect(wxCommandEvent& evt);
    void onOpenReferenceManual(wxCommandEvent&);
    void onOpenCalibrationGuide(wxCommandEvent&);
    void showReferenceManualAtChapter(int chapterOneBased);
    void onAbout(wxCommandEvent&);
    void onExit(wxCommandEvent&);
    void onClose(wxCloseEvent& evt);

    // Core & 4-Channel state
    NanoVnaV2 device_;
    std::array<GuiChannelState, kMaxChannels> channels_{};
    int activeChannel_ = 0;
    bool altSweepEnabled_ = false;
    MultiChViewMode multiChViewMode_ = MultiChViewMode::Single;
    bool smokeTestMode_ = false;
    bool autoRestoreSession_ = true;

    bool updatingFreqFields_ = false;
    bool updatingGateFields_ = false;
    bool updatingScaleFields_ = false;
    bool updatingChannelUi_ = false;

    mutable std::mutex sweepCfgMutex_;
    std::array<ChannelSweepJob, kMaxChannels> sharedJobs_{};
    std::array<bool, kMaxChannels> sharedAltMask_{{true, true, false, false}};
    std::atomic<bool> sharedAltEnabled_{false};
    std::atomic<int> sharedActiveCh_{0};

    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> workerRunning_{false};
    std::atomic<bool> workerIsContinuous_{false};
    std::atomic<uint64_t> workerGen_{0};
    std::thread worker_;
    std::vector<ComPortInfo> ports_;

    // Menus
    wxMenu* fileMenu_ = nullptr;
    wxMenu* quickSlotsMenu_ = nullptr;
    wxMenu* calMenu_ = nullptr;
    wxMenu* chanMenu_ = nullptr;
    wxMenu* chanAltTargetsMenu_ = nullptr;
    wxMenu* chanCopySubMenu_ = nullptr;
    wxMenu* langMenu_ = nullptr;
    wxMenu* helpMenu_ = nullptr;

    // Left controls
    wxScrolledWindow* leftPanel_ = nullptr;
    wxStaticBoxSizer* connBox_ = nullptr;
    wxStaticText* lblPort_ = nullptr;
    wxChoice* portChoice_ = nullptr;
    wxButton* btnRefresh_ = nullptr;
    wxButton* btnConnect_ = nullptr;
    wxStaticText* lblConnStatus_ = nullptr;
    wxStaticText* lblDevInfo_ = nullptr;

    wxStaticBoxSizer* chanBox_ = nullptr;
    std::array<wxToggleButton*, kMaxChannels> btnChan_{};
    wxCheckBox* chkAltSweep_ = nullptr;
    std::array<wxCheckBox*, kMaxChannels> chkChanSweep_{};
    wxButton* btnCopyChan_ = nullptr;
    wxButton* btnResetChan_ = nullptr;
    wxStaticText* lblChanSummary_ = nullptr;

    wxStaticBoxSizer* sweepBox_ = nullptr;
    wxStaticText* lblStart_ = nullptr;
    wxTextCtrl* txtStartMHz_ = nullptr;
    wxStaticText* lblStop_ = nullptr;
    wxTextCtrl* txtStopMHz_ = nullptr;
    wxStaticText* lblCenter_ = nullptr;
    wxTextCtrl* txtCenterMHz_ = nullptr;
    wxStaticText* lblSpan_ = nullptr;
    wxTextCtrl* txtSpanMHz_ = nullptr;
    wxStaticText* lblPoints_ = nullptr;
    wxTextCtrl* txtPoints_ = nullptr;
    wxStaticText* lblAvg_ = nullptr;
    wxTextCtrl* txtAvg_ = nullptr;
    wxStaticText* lblIfbw_ = nullptr;
    wxChoice* ifbwChoice_ = nullptr;
    wxStaticText* lblSweepSpacing_ = nullptr;
    wxChoice* sweepSpacingChoice_ = nullptr;
    wxButton* btnSingle_ = nullptr;
    wxButton* btnCont_ = nullptr;
    wxButton* btnStop_ = nullptr;
    wxButton* btnStoreRef_ = nullptr;
    wxButton* btnClearRef_ = nullptr;

    wxStaticBoxSizer* calBox_ = nullptr;
    wxButton* btnCalOpen_ = nullptr;
    wxButton* btnCalShort_ = nullptr;
    wxButton* btnCalLoad_ = nullptr;
    wxButton* btnCalIso_ = nullptr;
    wxButton* btnCalThru_ = nullptr;
    wxButton* btnCalReset_ = nullptr;
    wxButton* btnCalKitTrl_ = nullptr;
    wxCheckBox* chkApplyCal_ = nullptr;
    wxStaticText* lblPortExt_ = nullptr;
    wxTextCtrl* txtPortExtPs_ = nullptr;
    wxStaticText* lblZ0_ = nullptr;
    wxTextCtrl* txtZ0_ = nullptr;
    wxStaticText* lblCalStatus_ = nullptr;

    // Notebook & Tabs
    wxNotebook* notebook_ = nullptr;
    wxBoxSizer* vnaTabSizer_ = nullptr;
    wxSplitterWindow* vnaSplitter_ = nullptr;
    wxPanel* vnaSplitGridPanel_ = nullptr;
    wxGridSizer* vnaSplitGridSizer_ = nullptr;
    std::array<XYPlotPanel*, kMaxChannels> splitChPlots_{};

    // Tab 1: VNA Overview
    wxStaticText* lblVnaFormat_ = nullptr;
    wxChoice* vnaFormatChoice_ = nullptr;
    wxStaticText* lblChView_ = nullptr;
    wxChoice* chViewChoice_ = nullptr;
    wxCheckBox* chkVnaLogX_ = nullptr;
    wxCheckBox* chkShowS11_ = nullptr;
    wxCheckBox* chkShowS21_ = nullptr;
    wxCheckBox* chkShowRef_ = nullptr;
    wxCheckBox* chkShowUngated_ = nullptr;
    wxCheckBox* chkVnaAutoY_ = nullptr;
    wxStaticText* lblVnaYMin_ = nullptr;
    wxTextCtrl* txtVnaYMin_ = nullptr;
    wxStaticText* lblVnaYMax_ = nullptr;
    wxTextCtrl* txtVnaYMax_ = nullptr;
    wxButton* btnAutoScale_ = nullptr;
    XYPlotPanel* vnaPlot_ = nullptr;
    SmithChartPanel* smithPlot_ = nullptr;

    // Tab 2: Impedance (LCR)
    wxStaticText* lblImpMethod_ = nullptr;
    wxChoice* impMethodChoice_ = nullptr;
    wxStaticText* lblImpModel_ = nullptr;
    wxChoice* impModelChoice_ = nullptr;
    wxStaticText* lblImpPlotMode_ = nullptr;
    wxChoice* impPlotModeChoice_ = nullptr;
    wxCheckBox* chkImpLogX_ = nullptr;
    wxCheckBox* chkImpAutoY1_ = nullptr;
    wxStaticText* lblImpY1Min_ = nullptr;
    wxTextCtrl* txtImpY1Min_ = nullptr;
    wxStaticText* lblImpY1Max_ = nullptr;
    wxTextCtrl* txtImpY1Max_ = nullptr;
    wxCheckBox* chkImpAutoY2_ = nullptr;
    wxStaticText* lblImpY2Min_ = nullptr;
    wxTextCtrl* txtImpY2Min_ = nullptr;
    wxStaticText* lblImpY2Max_ = nullptr;
    wxTextCtrl* txtImpY2Max_ = nullptr;
    XYPlotPanel* impPlot_ = nullptr;
    wxStaticBoxSizer* lcrBox_ = nullptr;
    wxStaticText* lblLcrFreq_ = nullptr;
    wxStaticText* valLcrFreq_ = nullptr;
    wxStaticText* lblLcrZ_ = nullptr;
    wxStaticText* valLcrZ_ = nullptr;
    wxStaticText* lblLcrR_ = nullptr;
    wxStaticText* valLcrR_ = nullptr;
    wxStaticText* lblLcrX_ = nullptr;
    wxStaticText* valLcrX_ = nullptr;
    wxStaticText* lblLcrL_ = nullptr;
    wxStaticText* valLcrL_ = nullptr;
    wxStaticText* lblLcrC_ = nullptr;
    wxStaticText* valLcrC_ = nullptr;
    wxStaticText* lblLcrQD_ = nullptr;
    wxStaticText* valLcrQD_ = nullptr;
    wxStaticText* lblLcrSrf_ = nullptr;
    wxStaticText* valLcrSrf_ = nullptr;

    // Tab 3: TDR & Time Domain Gating
    wxStaticText* lblTdrVf_ = nullptr;
    wxTextCtrl* txtTdrVf_ = nullptr;
    wxStaticText* lblTdrWin_ = nullptr;
    wxChoice* tdrWinChoice_ = nullptr;
    wxStaticText* lblTdrMode_ = nullptr;
    wxChoice* tdrModeChoice_ = nullptr;
    wxStaticText* lblTdrPeak_ = nullptr;
    wxStaticText* valTdrPeak_ = nullptr;
    wxCheckBox* chkTdrAutoY_ = nullptr;
    wxStaticText* lblTdrYMin_ = nullptr;
    wxTextCtrl* txtTdrYMin_ = nullptr;
    wxStaticText* lblTdrYMax_ = nullptr;
    wxTextCtrl* txtTdrYMax_ = nullptr;
    wxStaticBoxSizer* gateBox_ = nullptr;
    wxCheckBox* chkGateEnable_ = nullptr;
    wxStaticText* lblGateMode_ = nullptr;
    wxChoice* gateModeChoice_ = nullptr;
    wxStaticText* lblGateShape_ = nullptr;
    wxChoice* gateShapeChoice_ = nullptr;
    wxStaticText* lblGateTarget_ = nullptr;
    wxChoice* gateTargetChoice_ = nullptr;
    wxStaticText* lblGateUnit_ = nullptr;
    wxChoice* gateUnitChoice_ = nullptr;
    wxStaticText* lblGateStart_ = nullptr;
    wxTextCtrl* txtGateStart_ = nullptr;
    wxStaticText* lblGateStop_ = nullptr;
    wxTextCtrl* txtGateStop_ = nullptr;
    wxCheckBox* chkGateEdgeNorm_ = nullptr;
    wxButton* btnGateToPeak_ = nullptr;
    wxStaticText* lblGateHint_ = nullptr;
    XYPlotPanel* tdrPlot_ = nullptr;

    // Tab 4: Data Table
    wxListCtrl* dataTable_ = nullptr;

    // Modeless Reference Manual Viewer
    ReferenceManualDialog* manualDlg_ = nullptr;
};

}  // namespace vna
