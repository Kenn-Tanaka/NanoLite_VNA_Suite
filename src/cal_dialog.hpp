#pragma once

#include "i18n.hpp"
#include "vna_math.hpp"

#include <functional>
#include <string>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/listbox.h>
#include <wx/notebook.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace vna {

struct CalDialogCallbacks {
    // Runs a single sweep on the connected hardware and returns the raw sweep.
    std::function<bool(SweepData& outRawSweep, std::string& outErr)> runLiveSweep;
    // Returns whether a hardware VNA is currently connected.
    std::function<bool()> isDeviceConnected;
    // Returns the currently loaded/measured SweepData in MainFrame.
    std::function<const SweepData&()> getCurrentSweep;
    // Updates MainFrame's displayed sweep when Full 2-Port Fwd+Rev de-embedding finishes.
    std::function<void(const SweepData& updatedSweep)> setCurrentSweep;
    // Returns current reference impedance Z0 [Ohm].
    std::function<double()> getRefZ0;
    // Notifies MainFrame that calData was modified so plots & status refresh immediately.
    std::function<void()> onCalibrationChanged;
};

class CalKitTrlDialog : public wxDialog {
public:
    CalKitTrlDialog(
        wxWindow* parent,
        CalibrationData& calData,
        CalDialogCallbacks callbacks);

    // Non-interactive self-check used by --smoke-test.
    bool verifyForTest();

private:
    wxWindow* createCalKitPage(wxWindow* parent);
    wxWindow* createTrlPage(wxWindow* parent);

    CalStandardDef& stdByIndex(int idx);
    const CalStandardDef& stdByIndex(int idx) const;

    void syncCalKitHeaderToUi();
    void syncActiveStandardToUi();
    bool commitCalKitHeaderFromUi();
    bool commitActiveStandardFromUi();
    void refreshStdParameterVisibility();
    void updateDataStdSummaryLabel();

    void syncTrlToUi();
    bool commitTrlHeaderFromUi();
    void refreshTrlStatusLabels();

    bool acquireSweepForTrl(bool preferLive, SweepData& outPrepared, std::string& outErr);

    // Page 1 event handlers
    void onApplyPreset(wxCommandEvent&);
    void onLoadCalKitFile(wxCommandEvent&);
    void onSaveCalKitFile(wxCommandEvent&);
    void onGenderSelected(wxCommandEvent&);
    void onStdSelectorChanged(wxCommandEvent&);
    void onStdSourceChanged(wxCommandEvent&);
    void onLoadStdTouchstone(wxCommandEvent&);
    void onRegisterCurrentSweepAsStd(wxCommandEvent&);
    void onExportStdTouchstone(wxCommandEvent&);

    // Page 2 event handlers
    void onTrlCaptureThruLive(wxCommandEvent&);
    void onTrlCaptureThruCurrent(wxCommandEvent&);
    void onTrlLoadThruS2P(wxCommandEvent&);

    void onTrlCaptureRefl1Live(wxCommandEvent&);
    void onTrlCaptureRefl1Current(wxCommandEvent&);
    void onTrlLoadRefl1File(wxCommandEvent&);

    void onTrlCaptureRefl2Live(wxCommandEvent&);
    void onTrlLoadRefl2File(wxCommandEvent&);
    void onTrlClearRefl2(wxCommandEvent&);

    void onTrlCaptureMatchLive(wxCommandEvent&);
    void onTrlLoadMatchFile(wxCommandEvent&);
    void onTrlClearMatch(wxCommandEvent&);

    void onTrlLineSelected(wxCommandEvent&);
    void onTrlMeasureLineLive(wxCommandEvent&);
    void onTrlAddLineCurrent(wxCommandEvent&);
    void onTrlLoadLineS2P(wxCommandEvent&);
    void onTrlRemoveLine(wxCommandEvent&);
    void onTrlClearLines(wxCommandEvent&);

    void onTrlCompute(wxCommandEvent&);
    void onTrlResetAll(wxCommandEvent&);

    void onTrlStoreFwdDut(wxCommandEvent&);
    void onTrlApplyRevDut(wxCommandEvent&);
    void onTrlExportFull2PortS2P(wxCommandEvent&);

    void onApplyAll(wxCommandEvent&);
    void onCloseBtn(wxCommandEvent&);
    void onOpenHelpManual(wxCommandEvent&);

    CalibrationData& calData_;
    CalDialogCallbacks callbacks_;
    int activeStdIdx_ = 0;  // 0=Open, 1=Short, 2=Load, 3=Thru
    bool syncingUi_ = false;

    wxNotebook* notebook_ = nullptr;
    wxStaticText* lblFooterStatus_ = nullptr;

    // --- Page 1: Calibration Kit & Data-Based Standards ---
    wxChoice* presetChoice_ = nullptr;
    wxTextCtrl* txtKitName_ = nullptr;
    wxTextCtrl* txtKitConnector_ = nullptr;
    wxChoice* genderChoice_ = nullptr;
    wxCheckBox* chkEnhancedResp_ = nullptr;

    wxChoice* stdSelectChoice_ = nullptr;
    wxChoice* stdSourceChoice_ = nullptr;
    wxTextCtrl* txtStdLabel_ = nullptr;
    wxTextCtrl* txtStdFMinMHz_ = nullptr;
    wxTextCtrl* txtStdFMaxMHz_ = nullptr;

    wxTextCtrl* txtOffsetDelayPs_ = nullptr;
    wxTextCtrl* txtOffsetLoss_ = nullptr;
    wxTextCtrl* txtOffsetZ0_ = nullptr;

    // Polynomial / RLC fields
    wxStaticText* lblPoly0_ = nullptr;
    wxTextCtrl* txtPoly0_ = nullptr;
    wxStaticText* lblPoly1_ = nullptr;
    wxTextCtrl* txtPoly1_ = nullptr;
    wxStaticText* lblPoly2_ = nullptr;
    wxTextCtrl* txtPoly2_ = nullptr;
    wxStaticText* lblPoly3_ = nullptr;
    wxTextCtrl* txtPoly3_ = nullptr;

    wxCheckBox* chkArbLoad_ = nullptr;
    wxStaticText* lblLoadR_ = nullptr;
    wxTextCtrl* txtLoadR_ = nullptr;
    wxStaticText* lblLoadL_ = nullptr;
    wxTextCtrl* txtLoadL_ = nullptr;
    wxStaticText* lblLoadC_ = nullptr;
    wxTextCtrl* txtLoadC_ = nullptr;

    wxStaticText* lblDataSummary_ = nullptr;
    wxButton* btnExportStdTs_ = nullptr;

    // --- Page 2: TRL / Multiline TRL ---
    wxCheckBox* chkTrlEnable_ = nullptr;
    wxChoice* trlTierChoice_ = nullptr;
    wxChoice* trlDutModeChoice_ = nullptr;
    wxChoice* trlReflSignChoice_ = nullptr;
    wxTextCtrl* txtTrlThruDelayPs_ = nullptr;

    wxStaticText* lblTrlThruState_ = nullptr;
    wxStaticText* lblTrlRefl1State_ = nullptr;
    wxStaticText* lblTrlRefl2State_ = nullptr;
    wxStaticText* lblTrlMatchState_ = nullptr;

    wxListBox* listTrlLines_ = nullptr;
    wxTextCtrl* txtTrlLineLabel_ = nullptr;
    wxTextCtrl* txtTrlLineDelayPs_ = nullptr;

    wxTextCtrl* txtTrlDiagnostics_ = nullptr;
    wxStaticText* lblTrlFwdRevState_ = nullptr;
    wxButton* btnExportFull2P_ = nullptr;
};

}  // namespace vna
