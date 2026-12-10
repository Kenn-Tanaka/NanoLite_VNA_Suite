#pragma once

#include "i18n.hpp"
#include "nanovna_v2.hpp"
#include "plot_panel.hpp"
#include "vna_math.hpp"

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
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace vna {

class ReferenceManualDialog;

struct ManualYRange {
    bool autoScale = true;
    double minVal = -80.0;
    double maxVal = 10.0;
    bool initialized = false;
};

class MainFrame : public wxFrame {
public:
    explicit MainFrame(const wxString& title);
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

    void createMenus();
    void createLayout();
    wxScrolledWindow* createLeftControlPanel(wxWindow* parent);
    void updateLeftPanelLayout();
    wxWindow* createVnaTab(wxWindow* parent);
    wxWindow* createImpedanceTab(wxWindow* parent);
    wxWindow* createTdrTab(wxWindow* parent);
    wxWindow* createTableTab(wxWindow* parent);

    void refreshPorts();
    bool parseSweepParams(double& startHz, double& stopHz, int& points, int& avg, double& z0);
    int selectedIfbwHz() const;
    void syncCenterSpanFromStartStop();
    void syncStartStopFromCenterSpan();
    void startWorker(WorkerTask task);
    void stopWorker();

    void onSweepCompleted(const SweepData& rawSweep, WorkerTask task);
    void recomputeAndRefreshViews(bool refreshTable = true);
    void updateVnaPlots();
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
    void onImportTouchstone(wxCommandEvent&);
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

    // Core state
    NanoVnaV2 device_;
    SweepData currentSweep_;
    SweepData refSweep_;
    CalibrationData calData_;
    TimeGateConfig gateCfg_;
    std::vector<ImpedancePoint> currentImp_;
    double z0_ = 50.0;
    bool hasRef_ = false;
    std::array<ManualYRange, 7> vnaYRanges_{};
    std::array<ManualYRange, 4> impY1Ranges_{};
    std::array<ManualYRange, 4> impY2Ranges_{};
    ManualYRange tdrYRange_{true, -1.0, 1.0, false};
    bool updatingFreqFields_ = false;
    bool updatingGateFields_ = false;
    bool updatingScaleFields_ = false;

    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> workerRunning_{false};
    std::atomic<uint64_t> workerGen_{0};
    std::thread worker_;
    std::vector<ComPortInfo> ports_;

    // Menus
    wxMenu* fileMenu_ = nullptr;
    wxMenu* calMenu_ = nullptr;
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
    wxSplitterWindow* vnaSplitter_ = nullptr;

    // Tab 1: VNA Overview
    wxStaticText* lblVnaFormat_ = nullptr;
    wxChoice* vnaFormatChoice_ = nullptr;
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
