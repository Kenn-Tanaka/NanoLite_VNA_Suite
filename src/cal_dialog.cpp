#include "cal_dialog.hpp"
#include "manual_dialog.hpp"

#include <algorithm>
#include <cmath>
#include <wx/display.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/utils.h>

namespace vna {

namespace {

wxString L(const char* jaUtf8, const char* enUtf8) {
    return wxString::FromUTF8((I18n::lang() == Lang::JA) ? jaUtf8 : enUtf8);
}

wxString fmtNum(double v, int prec = 8) {
    return wxString::Format(wxT("%.*g"), prec, v);
}

bool parseDoubleCtrl(wxTextCtrl* ctrl, double& outVal) {
    if (!ctrl) return false;
    double v = 0.0;
    if (!ctrl->GetValue().ToDouble(&v) || !std::isfinite(v)) {
        return false;
    }
    outVal = v;
    return true;
}

wxString describeFreqSpan(const std::vector<double>& freqHz) {
    if (freqHz.empty()) {
        return L("未取得", "Not set");
    }
    return wxString::Format(
        wxT("%zu pts (%.3f - %.3f MHz)"),
        freqHz.size(),
        freqHz.front() / 1e6,
        freqHz.back() / 1e6);
}

}  // namespace

CalKitTrlDialog::CalKitTrlDialog(
    wxWindow* parent,
    CalibrationData& calData,
    CalDialogCallbacks callbacks)
    : wxDialog(
          parent,
          wxID_ANY,
          tr(StrId::DlgCalKitTrlTitle),
          wxDefaultPosition,
          wxDefaultSize,
          wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      calData_(calData),
      callbacks_(std::move(callbacks)) {
    const wxRect workArea = wxDisplay(parent ? parent : this).GetClientArea();
    const wxSize desired = FromDIP(wxSize(880, 710));
    const wxSize initSize(
        std::min(desired.x, std::max(FromDIP(620), workArea.width - FromDIP(48))),
        std::min(desired.y, std::max(FromDIP(520), workArea.height - FromDIP(48))));
    SetSize(initSize);
    SetMinSize(FromDIP(wxSize(620, 480)));

    auto* rootSizer = new wxBoxSizer(wxVERTICAL);

    notebook_ = new wxNotebook(this, wxID_ANY);
    notebook_->AddPage(
        createCalKitPage(notebook_),
        L("1. 校正キット・実測データ標準", "1. Calibration Kit & Data Standards"));
    notebook_->AddPage(
        createTrlPage(notebook_),
        L("2. TRL / マルチライン TRL 校正", "2. TRL / Multiline TRL Calibration"));
    rootSizer->Add(notebook_, 1, wxEXPAND | wxALL, FromDIP(8));

    auto* bottomBar = new wxBoxSizer(wxHORIZONTAL);
    auto* btnHelp = new wxButton(this, wxID_HELP, L("ヘルプ (校正マニュアル)...", "Help (Manual)..."));
    lblFooterStatus_ = new wxStaticText(this, wxID_ANY, wxEmptyString);
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    auto* btnApply = new wxButton(this, wxID_APPLY, L("適用 (Apply)", "Apply"));
    auto* btnClose = new wxButton(this, wxID_OK, L("適用して閉じる", "Apply && Close"));
    auto* btnCancel = new wxButton(this, wxID_CANCEL, L("閉じる", "Close"));

    bottomBar->Add(btnHelp, 0, wxRIGHT, FromDIP(8));
    bottomBar->Add(lblFooterStatus_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    bottomBar->Add(btnApply, 0, wxRIGHT, FromDIP(6));
    bottomBar->Add(btnClose, 0, wxRIGHT, FromDIP(6));
    bottomBar->Add(btnCancel, 0);
    rootSizer->Add(bottomBar, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));

    SetSizer(rootSizer);

    btnHelp->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onOpenHelpManual, this);
    btnApply->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onApplyAll, this);
    btnClose->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onCloseBtn, this);

    syncCalKitHeaderToUi();
    syncActiveStandardToUi();
    syncTrlToUi();
    CentreOnParent();
}

wxWindow* CalKitTrlDialog::createCalKitPage(wxWindow* parent) {
    auto* scroll = new wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
    scroll->SetScrollRate(0, 12);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    // 1. Preset & Kit File I/O Box
    auto* kitBox = new wxStaticBoxSizer(
        wxVERTICAL, scroll,
        L("校正キット全体設定 (Keysight / NanoVNA-Saver 互換)", "Calibration Kit Preset & File I/O"));

    auto* presetRow = new wxBoxSizer(wxHORIZONTAL);
    presetRow->Add(
        new wxStaticText(scroll, wxID_ANY, L("プリセット:", "Preset:")),
        0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    presetChoice_ = new wxChoice(scroll, wxID_ANY);
    presetChoice_->Append(L("理想標準器 (Ideal 50 Ohm)", "Ideal Standards (50 Ohm)"));
    presetChoice_->Append(wxT("Keysight 85031B APC 7"));
    presetChoice_->Append(wxT("Keysight 85032F Type N (50)"));
    presetChoice_->Append(wxT("Keysight 85033D/E 3.5 mm (SMA)"));
    presetChoice_->SetSelection(0);
    presetRow->Add(presetChoice_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

    auto* btnPreset = new wxButton(scroll, wxID_ANY, L("プリセット適用", "Apply Preset"));
    auto* btnLoadKit = new wxButton(scroll, wxID_ANY, L("キット読込 (.json/.ck)...", "Load Kit..."));
    auto* btnSaveKit = new wxButton(scroll, wxID_ANY, L("キット保存 (.calkit.json)...", "Save Kit..."));
    presetRow->Add(btnPreset, 0, wxRIGHT, 4);
    presetRow->Add(btnLoadKit, 0, wxRIGHT, 4);
    presetRow->Add(btnSaveKit, 0);
    kitBox->Add(presetRow, 0, wxEXPAND | wxALL, 4);

    auto* metaGrid = new wxFlexGridSizer(4, 4, 8);
    metaGrid->AddGrowableCol(1, 1);
    metaGrid->AddGrowableCol(3, 1);
    metaGrid->Add(new wxStaticText(scroll, wxID_ANY, L("キット名:", "Kit Name:")), 0, wxALIGN_CENTER_VERTICAL);
    txtKitName_ = new wxTextCtrl(scroll, wxID_ANY, wxT("Ideal"));
    metaGrid->Add(txtKitName_, 1, wxEXPAND);

    metaGrid->Add(new wxStaticText(scroll, wxID_ANY, L("コネクタ種別:", "Connector:")), 0, wxALIGN_CENTER_VERTICAL);
    txtKitConnector_ = new wxTextCtrl(scroll, wxID_ANY, wxT("Generic"));
    metaGrid->Add(txtKitConnector_, 1, wxEXPAND);

    metaGrid->Add(
        new wxStaticText(scroll, wxID_ANY, L("標準器ジェンダー:", "Standard Gender:")),
        0, wxALIGN_CENTER_VERTICAL);
    genderChoice_ = new wxChoice(scroll, wxID_ANY);
    genderChoice_->Append(L("無極性 / 共通 (Sexless / NONE)", "Sexless / Common (NONE)"));
    genderChoice_->Append(L("オス標準器 (-M- / MALE)", "Male Standards (-M-)"));
    genderChoice_->Append(L("メス標準器 (-F- / FEMALE)", "Female Standards (-F-)"));
    genderChoice_->SetSelection(0);
    metaGrid->Add(genderChoice_, 1, wxEXPAND);

    chkEnhancedResp_ = new wxCheckBox(
        scroll, wxID_ANY,
        L("Enhanced Response (Thru S11 から Port 2 e22 不整合補正)", "Enhanced Response (Port 2 e22 Load-Match from Thru S11)"));
    chkEnhancedResp_->SetValue(true);
    metaGrid->AddSpacer(1);
    metaGrid->Add(chkEnhancedResp_, 1, wxALIGN_CENTER_VERTICAL);

    kitBox->Add(metaGrid, 0, wxEXPAND | wxALL, 4);
    vbox->Add(kitBox, 0, wxEXPAND | wxALL, 6);

    // 2. Per-Standard Editor Box
    auto* stdBox = new wxStaticBoxSizer(
        wxVERTICAL, scroll,
        L("標準器パラメータ編集 (Open / Short / Load / Thru)", "Standard Definition Editor (Open / Short / Load / Thru)"));

    auto* selRow = new wxBoxSizer(wxHORIZONTAL);
    selRow->Add(
        new wxStaticText(scroll, wxID_ANY, L("編集する標準器:", "Select Standard:")),
        0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    stdSelectChoice_ = new wxChoice(scroll, wxID_ANY);
    stdSelectChoice_->Append(wxT("Open (S11A)"));
    stdSelectChoice_->Append(wxT("Short (S11B)"));
    stdSelectChoice_->Append(wxT("Load / Match (S11C)"));
    stdSelectChoice_->Append(wxT("Thru (S21T)"));
    stdSelectChoice_->SetSelection(0);
    selRow->Add(stdSelectChoice_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 14);

    selRow->Add(
        new wxStaticText(scroll, wxID_ANY, L("定義方式:", "Model Source:")),
        0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    stdSourceChoice_ = new wxChoice(scroll, wxID_ANY);
    stdSourceChoice_->Append(L("理想 (Ideal)", "Ideal"));
    stdSourceChoice_->Append(L("パラメトリック (多項式 + オフセット線路)", "Parametric (Polynomial + Offset Line)"));
    stdSourceChoice_->Append(L("実測データ (Touchstone / 校正済スイープ)", "Data-Based (Touchstone / Measured Sweep)"));
    stdSourceChoice_->SetSelection(0);
    selRow->Add(stdSourceChoice_, 1, wxALIGN_CENTER_VERTICAL);
    stdBox->Add(selRow, 0, wxEXPAND | wxALL, 4);

    auto* basicGrid = new wxFlexGridSizer(6, 4, 8);
    basicGrid->AddGrowableCol(1, 2);
    basicGrid->AddGrowableCol(3, 1);
    basicGrid->AddGrowableCol(5, 1);
    basicGrid->Add(new wxStaticText(scroll, wxID_ANY, L("ラベル:", "Label:")), 0, wxALIGN_CENTER_VERTICAL);
    txtStdLabel_ = new wxTextCtrl(scroll, wxID_ANY, wxT("OPEN"));
    basicGrid->Add(txtStdLabel_, 1, wxEXPAND);
    basicGrid->Add(new wxStaticText(scroll, wxID_ANY, L("下限周波数 (MHz):", "Min Freq (MHz):")), 0, wxALIGN_CENTER_VERTICAL);
    txtStdFMinMHz_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"));
    basicGrid->Add(txtStdFMinMHz_, 1, wxEXPAND);
    basicGrid->Add(new wxStaticText(scroll, wxID_ANY, L("上限周波数 (MHz):", "Max Freq (MHz):")), 0, wxALIGN_CENTER_VERTICAL);
    txtStdFMaxMHz_ = new wxTextCtrl(scroll, wxID_ANY, wxT("999000"));
    basicGrid->Add(txtStdFMaxMHz_, 1, wxEXPAND);
    stdBox->Add(basicGrid, 0, wxEXPAND | wxALL, 4);

    // Offset line parameters
    auto* offsetBox = new wxStaticBoxSizer(
        wxHORIZONTAL, scroll,
        L("オフセット伝送線路 (Keysight 表皮効果損失モデル)", "Offset Transmission Line (Keysight Skin-Effect Loss Model)"));
    auto* offGrid = new wxFlexGridSizer(6, 4, 8);
    offGrid->AddGrowableCol(1, 1);
    offGrid->AddGrowableCol(3, 1);
    offGrid->AddGrowableCol(5, 1);
    offGrid->Add(new wxStaticText(scroll, wxID_ANY, L("Offset Delay (ps, 片道):", "Offset Delay (ps, 1-way):")), 0, wxALIGN_CENTER_VERTICAL);
    txtOffsetDelayPs_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"));
    offGrid->Add(txtOffsetDelayPs_, 1, wxEXPAND);
    offGrid->Add(new wxStaticText(scroll, wxID_ANY, L("Offset Loss (GOhm/s):", "Offset Loss (GOhm/s):")), 0, wxALIGN_CENTER_VERTICAL);
    txtOffsetLoss_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"));
    offGrid->Add(txtOffsetLoss_, 1, wxEXPAND);
    offGrid->Add(new wxStaticText(scroll, wxID_ANY, L("Offset Z0 (Ohm):", "Offset Z0 (Ohm):")), 0, wxALIGN_CENTER_VERTICAL);
    txtOffsetZ0_ = new wxTextCtrl(scroll, wxID_ANY, wxT("50"));
    offGrid->Add(txtOffsetZ0_, 1, wxEXPAND);
    offsetBox->Add(offGrid, 1, wxEXPAND | wxALL, 4);
    stdBox->Add(offsetBox, 0, wxEXPAND | wxALL, 4);

    // Polynomial / RLC Termination Box
    auto* termBox = new wxStaticBoxSizer(
        wxVERTICAL, scroll,
        L("終端リアクタンス多項式 / 任意インピーダンス Load (RLC)", "Termination Polynomial (C0..C3 / L0..L3) & Arbitrary RLC Load"));
    auto* polyGrid = new wxFlexGridSizer(4, 4, 8);
    polyGrid->AddGrowableCol(1, 1);
    polyGrid->AddGrowableCol(3, 1);

    lblPoly0_ = new wxStaticText(scroll, wxID_ANY, wxT("C0 (fF = 1e-15 F):"));
    txtPoly0_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"));
    lblPoly1_ = new wxStaticText(scroll, wxID_ANY, wxT("C1 (1e-27 F/Hz):"));
    txtPoly1_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"));
    lblPoly2_ = new wxStaticText(scroll, wxID_ANY, wxT("C2 (1e-36 F/Hz^2):"));
    txtPoly2_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"));
    lblPoly3_ = new wxStaticText(scroll, wxID_ANY, wxT("C3 (1e-45 F/Hz^3):"));
    txtPoly3_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"));

    polyGrid->Add(lblPoly0_, 0, wxALIGN_CENTER_VERTICAL);
    polyGrid->Add(txtPoly0_, 1, wxEXPAND);
    polyGrid->Add(lblPoly1_, 0, wxALIGN_CENTER_VERTICAL);
    polyGrid->Add(txtPoly1_, 1, wxEXPAND);
    polyGrid->Add(lblPoly2_, 0, wxALIGN_CENTER_VERTICAL);
    polyGrid->Add(txtPoly2_, 1, wxEXPAND);
    polyGrid->Add(lblPoly3_, 0, wxALIGN_CENTER_VERTICAL);
    polyGrid->Add(txtPoly3_, 1, wxEXPAND);
    termBox->Add(polyGrid, 0, wxEXPAND | wxALL, 4);

    auto* loadRow = new wxBoxSizer(wxHORIZONTAL);
    chkArbLoad_ = new wxCheckBox(
        scroll, wxID_ANY,
        L("任意負荷 RLC ((R || C) + L):", "Arbitrary RLC Load ((R || C) + L):"));
    lblLoadR_ = new wxStaticText(scroll, wxID_ANY, wxT("R (Ohm):"));
    txtLoadR_ = new wxTextCtrl(scroll, wxID_ANY, wxT("50"), wxDefaultPosition, FromDIP(wxSize(72, -1)));
    lblLoadL_ = new wxStaticText(scroll, wxID_ANY, wxT("L (pH):"));
    txtLoadL_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"), wxDefaultPosition, FromDIP(wxSize(72, -1)));
    lblLoadC_ = new wxStaticText(scroll, wxID_ANY, wxT("C (fF):"));
    txtLoadC_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"), wxDefaultPosition, FromDIP(wxSize(72, -1)));

    loadRow->Add(chkArbLoad_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    loadRow->Add(lblLoadR_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    loadRow->Add(txtLoadR_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    loadRow->Add(lblLoadL_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    loadRow->Add(txtLoadL_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    loadRow->Add(lblLoadC_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    loadRow->Add(txtLoadC_, 0, wxALIGN_CENTER_VERTICAL);
    termBox->Add(loadRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    stdBox->Add(termBox, 0, wxEXPAND | wxALL, 4);

    // Data-Based Standard Box
    auto* dataBox = new wxStaticBoxSizer(
        wxVERTICAL, scroll,
        L("実測データ標準器 (Data-Based Standard: Touchstone .s1p/.s2p または校正済スイープ登録)",
          "Data-Based Standard (Touchstone .s1p/.s2p or Live Calibrated Sweep)"));
    auto* dataBtnRow = new wxBoxSizer(wxHORIZONTAL);
    auto* btnLoadTs = new wxButton(
        scroll, wxID_ANY,
        L("Touchstone 読込 (.s1p/.s2p)...", "Load Touchstone (.s1p/.s2p)..."));
    auto* btnRegCur = new wxButton(
        scroll, wxID_ANY,
        L("現在の校正済波形をこの標準器に登録", "Register Current Calibrated Sweep"));
    btnExportStdTs_ = new wxButton(
        scroll, wxID_ANY,
        L("標準器データを Touchstone 保存...", "Export Standard Touchstone..."));

    dataBtnRow->Add(btnLoadTs, 0, wxRIGHT, 6);
    dataBtnRow->Add(btnRegCur, 0, wxRIGHT, 6);
    dataBtnRow->Add(btnExportStdTs_, 0);
    dataBox->Add(dataBtnRow, 0, wxALL, 4);

    lblDataSummary_ = new wxStaticText(scroll, wxID_ANY, L("実測データ: 未登録", "Data-Based Table: Empty"));
    lblDataSummary_->SetForegroundColour(wxColour(65, 80, 105));
    dataBox->Add(lblDataSummary_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    stdBox->Add(dataBox, 0, wxEXPAND | wxALL, 4);

    vbox->Add(stdBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
    scroll->SetSizer(vbox);
    scroll->FitInside();

    // Bind Page 1 events
    btnPreset->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onApplyPreset, this);
    btnLoadKit->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onLoadCalKitFile, this);
    btnSaveKit->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onSaveCalKitFile, this);
    genderChoice_->Bind(wxEVT_CHOICE, &CalKitTrlDialog::onGenderSelected, this);
    stdSelectChoice_->Bind(wxEVT_CHOICE, &CalKitTrlDialog::onStdSelectorChanged, this);
    stdSourceChoice_->Bind(wxEVT_CHOICE, &CalKitTrlDialog::onStdSourceChanged, this);
    chkArbLoad_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { refreshStdParameterVisibility(); });
    btnLoadTs->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onLoadStdTouchstone, this);
    btnRegCur->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onRegisterCurrentSweepAsStd, this);
    btnExportStdTs_->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onExportStdTouchstone, this);

    return scroll;
}

wxWindow* CalKitTrlDialog::createTrlPage(wxWindow* parent) {
    auto* scroll = new wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
    scroll->SetScrollRate(0, 12);
    auto* vbox = new wxBoxSizer(wxVERTICAL);

    // 1. TRL Mode & Reference Plane Settings
    auto* cfgBox = new wxStaticBoxSizer(
        wxVERTICAL, scroll,
        L("TRL / マルチライン TRL 基本設定 (8項 T行列 Engen-Hoer ソルバ)",
          "TRL / Multiline TRL Mode & Reference Plane Settings"));

    chkTrlEnable_ = new wxCheckBox(
        scroll, wxID_ANY,
        L("TRL 校正・フィクスチャディエンベディングを適用する",
          "Enable TRL Calibration / Fixture De-embedding"));
    cfgBox->Add(chkTrlEnable_, 0, wxALL, 4);

    auto* cfgGrid = new wxFlexGridSizer(4, 4, 8);
    cfgGrid->AddGrowableCol(1, 1);
    cfgGrid->AddGrowableCol(3, 1);

    cfgGrid->Add(new wxStaticText(scroll, wxID_ANY, L("ティア構成:", "Tier Mode:")), 0, wxALIGN_CENTER_VERTICAL);
    trlTierChoice_ = new wxChoice(scroll, wxID_ANY);
    trlTierChoice_->Append(L("Tier-2 フィクスチャ除去 (SOLT後に適用・3受信機VNA推奨)", "Tier-2 Fixture De-embed (after SOLT, recommended)"));
    trlTierChoice_->Append(L("Tier-1 直接 8項 TRL (Raw / .s2p 直接)", "Tier-1 Direct 8-Term TRL (Raw / .s2p)"));
    trlTierChoice_->SetSelection(0);
    cfgGrid->Add(trlTierChoice_, 1, wxEXPAND);

    cfgGrid->Add(new wxStaticText(scroll, wxID_ANY, L("DUT 適用対象:", "DUT Apply Mode:")), 0, wxALIGN_CENTER_VERTICAL);
    trlDutModeChoice_ = new wxChoice(scroll, wxID_ANY);
    trlDutModeChoice_->Append(L("1ポート反射 (CH0 S11 のみ左Box X除去)", "1-Port Reflection (CH0 S11 only)"));
    trlDutModeChoice_->Append(L("対称2ポート (単方向 S22=S11, S12=S21)", "Symmetric 2-Port (Single-pass)"));
    trlDutModeChoice_->Append(L("完全2ポート (順・逆方向反転測定結果)", "Full 2-Port (Fwd + Rev Flip)"));
    trlDutModeChoice_->SetSelection(1);
    cfgGrid->Add(trlDutModeChoice_, 1, wxEXPAND);

    cfgGrid->Add(new wxStaticText(scroll, wxID_ANY, L("Reflect 極性:", "Reflect Sign:")), 0, wxALIGN_CENTER_VERTICAL);
    trlReflSignChoice_ = new wxChoice(scroll, wxID_ANY);
    trlReflSignChoice_->Append(L("Open 系 (実部 +1 側)", "Open-like (+1)"));
    trlReflSignChoice_->Append(L("Short 系 (実部 -1 側)", "Short-like (-1)"));
    trlReflSignChoice_->SetSelection(0);
    cfgGrid->Add(trlReflSignChoice_, 1, wxEXPAND);

    cfgGrid->Add(
        new wxStaticText(scroll, wxID_ANY, L("Thru 往復前片道遅延 (ps, 0=ゼロ長):", "Thru Delay (ps, 1-way, 0=Zero-Len):")),
        0, wxALIGN_CENTER_VERTICAL);
    txtTrlThruDelayPs_ = new wxTextCtrl(scroll, wxID_ANY, wxT("0"));
    cfgGrid->Add(txtTrlThruDelayPs_, 1, wxEXPAND);

    cfgBox->Add(cfgGrid, 0, wxEXPAND | wxALL, 4);
    vbox->Add(cfgBox, 0, wxEXPAND | wxALL, 6);

    // 2. Standards Capture & Touchstone Import
    auto* stdsBox = new wxStaticBoxSizer(
        wxVERTICAL, scroll,
        L("TRL 標準器データ取得 (実機スイープ / 現在波形 / Touchstone 読込)",
          "TRL Standards Capture (Live Sweep / Current Trace / Touchstone Import)"));

    auto* stdGrid = new wxFlexGridSizer(3, 4, 6);
    stdGrid->AddGrowableCol(1, 1);

    // Thru row
    stdGrid->Add(new wxStaticText(scroll, wxID_ANY, wxT("Thru (2-Port):")), 0, wxALIGN_CENTER_VERTICAL);
    lblTrlThruState_ = new wxStaticText(scroll, wxID_ANY, wxT("---"));
    stdGrid->Add(lblTrlThruState_, 1, wxALIGN_CENTER_VERTICAL);
    {
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        auto* bLive = new wxButton(scroll, wxID_ANY, L("実機測定", "Measure"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* bCur = new wxButton(scroll, wxID_ANY, L("現在波形", "Current"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* bFile = new wxButton(scroll, wxID_ANY, L(".s2p読込", "Load .s2p"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        row->Add(bLive, 0, wxRIGHT, 4);
        row->Add(bCur, 0, wxRIGHT, 4);
        row->Add(bFile, 0);
        stdGrid->Add(row, 0);
        bLive->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlCaptureThruLive, this);
        bCur->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlCaptureThruCurrent, this);
        bFile->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlLoadThruS2P, this);
    }

    // Reflect Port 1 row
    stdGrid->Add(new wxStaticText(scroll, wxID_ANY, wxT("Reflect Port 1:")), 0, wxALIGN_CENTER_VERTICAL);
    lblTrlRefl1State_ = new wxStaticText(scroll, wxID_ANY, wxT("---"));
    stdGrid->Add(lblTrlRefl1State_, 1, wxALIGN_CENTER_VERTICAL);
    {
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        auto* bLive = new wxButton(scroll, wxID_ANY, L("実機測定", "Measure"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* bCur = new wxButton(scroll, wxID_ANY, L("現在波形", "Current"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* bFile = new wxButton(scroll, wxID_ANY, L(".s1p読込", "Load .s1p"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        row->Add(bLive, 0, wxRIGHT, 4);
        row->Add(bCur, 0, wxRIGHT, 4);
        row->Add(bFile, 0);
        stdGrid->Add(row, 0);
        bLive->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlCaptureRefl1Live, this);
        bCur->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlCaptureRefl1Current, this);
        bFile->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlLoadRefl1File, this);
    }

    // Reflect Port 2 (optional)
    stdGrid->Add(
        new wxStaticText(scroll, wxID_ANY, L("Reflect Port 2 (任意):", "Reflect Port 2 (Opt):")),
        0, wxALIGN_CENTER_VERTICAL);
    lblTrlRefl2State_ = new wxStaticText(scroll, wxID_ANY, wxT("---"));
    stdGrid->Add(lblTrlRefl2State_, 1, wxALIGN_CENTER_VERTICAL);
    {
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        auto* bLive = new wxButton(scroll, wxID_ANY, L("CH0測定", "Meas CH0"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* bFile = new wxButton(scroll, wxID_ANY, L("読込", "Load"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* bClr = new wxButton(scroll, wxID_ANY, L("対称に戻す", "Clear"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        row->Add(bLive, 0, wxRIGHT, 4);
        row->Add(bFile, 0, wxRIGHT, 4);
        row->Add(bClr, 0);
        stdGrid->Add(row, 0);
        bLive->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlCaptureRefl2Live, this);
        bFile->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlLoadRefl2File, this);
        bClr->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlClearRefl2, this);
    }

    // Low-Freq Match (optional TRM)
    stdGrid->Add(
        new wxStaticText(scroll, wxID_ANY, L("低域 Match (任意TRM):", "Low-Freq Match (TRM):")),
        0, wxALIGN_CENTER_VERTICAL);
    lblTrlMatchState_ = new wxStaticText(scroll, wxID_ANY, wxT("---"));
    stdGrid->Add(lblTrlMatchState_, 1, wxALIGN_CENTER_VERTICAL);
    {
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        auto* bLive = new wxButton(scroll, wxID_ANY, L("実機測定", "Measure"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* bFile = new wxButton(scroll, wxID_ANY, L("読込", "Load"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* bClr = new wxButton(scroll, wxID_ANY, L("クリア", "Clear"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        row->Add(bLive, 0, wxRIGHT, 4);
        row->Add(bFile, 0, wxRIGHT, 4);
        row->Add(bClr, 0);
        stdGrid->Add(row, 0);
        bLive->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlCaptureMatchLive, this);
        bFile->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlLoadMatchFile, this);
        bClr->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlClearMatch, this);
    }
    stdsBox->Add(stdGrid, 0, wxEXPAND | wxALL, 4);

    // Multiline Line list
    auto* lineBox = new wxStaticBoxSizer(
        wxVERTICAL, scroll,
        L("Line 標準器リスト (複数 Line 登録で 180度特異点を自動回避するマルチライン TRL)",
          "Line Standards (Add 1..4 Lines for wideband Multiline TRL automatic phase selection)"));
    listTrlLines_ = new wxListBox(scroll, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(-1, 74)));
    lineBox->Add(listTrlLines_, 0, wxEXPAND | wxALL, 4);

    auto* lineCtrlRow = new wxBoxSizer(wxHORIZONTAL);
    lineCtrlRow->Add(new wxStaticText(scroll, wxID_ANY, L("名前:", "Label:")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    txtTrlLineLabel_ = new wxTextCtrl(scroll, wxID_ANY, wxT("Line 1"), wxDefaultPosition, FromDIP(wxSize(95, -1)));
    lineCtrlRow->Add(txtTrlLineLabel_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
    lineCtrlRow->Add(
        new wxStaticText(scroll, wxID_ANY, L("概算追加遅延 (ps):", "Est. Delay (ps):")),
        0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    txtTrlLineDelayPs_ = new wxTextCtrl(scroll, wxID_ANY, wxT("45.0"), wxDefaultPosition, FromDIP(wxSize(72, -1)));
    lineCtrlRow->Add(txtTrlLineDelayPs_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);

    auto* btnMeasLine = new wxButton(scroll, wxID_ANY, L("実機測定で追加", "Measure Line"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    auto* btnCurLine = new wxButton(scroll, wxID_ANY, L("現在波形で追加", "Add Current"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    auto* btnLoadLine = new wxButton(scroll, wxID_ANY, L(".s2p 読込追加", "Load .s2p"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    auto* btnDelLine = new wxButton(scroll, wxID_ANY, L("選択削除", "Remove"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    auto* btnClrLines = new wxButton(scroll, wxID_ANY, L("全消去", "Clear All"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    lineCtrlRow->Add(btnMeasLine, 0, wxRIGHT, 4);
    lineCtrlRow->Add(btnCurLine, 0, wxRIGHT, 4);
    lineCtrlRow->Add(btnLoadLine, 0, wxRIGHT, 4);
    lineCtrlRow->Add(btnDelLine, 0, wxRIGHT, 4);
    lineCtrlRow->Add(btnClrLines, 0);
    lineBox->Add(lineCtrlRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    stdsBox->Add(lineBox, 0, wxEXPAND | wxALL, 4);

    // Compute & Diagnostics
    auto* solveRow = new wxBoxSizer(wxHORIZONTAL);
    auto* btnSolveTrl = new wxButton(
        scroll, wxID_ANY,
        L("TRL 8項エラーボックスを計算・適用 (Compute TRL)", "Compute & Apply 8-Term TRL"));
    auto* btnResetTrl = new wxButton(scroll, wxID_ANY, L("TRL 全リセット", "Reset TRL"));
    solveRow->Add(btnSolveTrl, 1, wxRIGHT, 6);
    solveRow->Add(btnResetTrl, 0);
    stdsBox->Add(solveRow, 0, wxEXPAND | wxALL, 4);

    txtTrlDiagnostics_ = new wxTextCtrl(
        scroll, wxID_ANY, wxEmptyString,
        wxDefaultPosition, FromDIP(wxSize(-1, 56)),
        wxTE_MULTILINE | wxTE_READONLY);
    stdsBox->Add(txtTrlDiagnostics_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    vbox->Add(stdsBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    // 3. Full 2-Port Forward + Reverse DUT Flip Helper
    auto* flipBox = new wxStaticBoxSizer(
        wxVERTICAL, scroll,
        L("非対称2ポート DUT の順・逆反転測定 (3受信機 VNA で完全 2x2 S行列をディエンベッド)",
          "Asymmetric Full 2-Port DUT Measurement (Forward + Flipped Reverse Sweep)"));
    auto* flipRow = new wxBoxSizer(wxHORIZONTAL);
    auto* btnStoreFwd = new wxButton(
        scroll, wxID_ANY,
        L("① 順方向 DUT 保存 (実機/現在波形)", "1. Store Forward DUT (Live/Current)"));
    auto* btnApplyRev = new wxButton(
        scroll, wxID_ANY,
        L("② 逆方向(反転) DUT 測定・完全2ポート算出", "2. Apply Reverse (Flipped) DUT"));
    btnExportFull2P_ = new wxButton(
        scroll, wxID_ANY,
        L("完全2ポート S2P 保存 (.s2p)...", "Export Full 2-Port (.s2p)..."));
    flipRow->Add(btnStoreFwd, 0, wxRIGHT, 6);
    flipRow->Add(btnApplyRev, 0, wxRIGHT, 6);
    flipRow->Add(btnExportFull2P_, 0);
    flipBox->Add(flipRow, 0, wxALL, 4);

    lblTrlFwdRevState_ = new wxStaticText(scroll, wxID_ANY, wxT("---"));
    lblTrlFwdRevState_->SetForegroundColour(wxColour(65, 80, 105));
    flipBox->Add(lblTrlFwdRevState_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
    vbox->Add(flipBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    scroll->SetSizer(vbox);
    scroll->FitInside();

    listTrlLines_->Bind(wxEVT_LISTBOX, &CalKitTrlDialog::onTrlLineSelected, this);
    btnMeasLine->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlMeasureLineLive, this);
    btnCurLine->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlAddLineCurrent, this);
    btnLoadLine->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlLoadLineS2P, this);
    btnDelLine->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlRemoveLine, this);
    btnClrLines->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlClearLines, this);
    btnSolveTrl->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlCompute, this);
    btnResetTrl->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlResetAll, this);
    btnStoreFwd->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlStoreFwdDut, this);
    btnApplyRev->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlApplyRevDut, this);
    btnExportFull2P_->Bind(wxEVT_BUTTON, &CalKitTrlDialog::onTrlExportFull2PortS2P, this);

    return scroll;
}

CalStandardDef& CalKitTrlDialog::stdByIndex(int idx) {
    switch (idx) {
        case 0: return calData_.calKit.openStd;
        case 1: return calData_.calKit.shortStd;
        case 2: return calData_.calKit.loadStd;
        default: return calData_.calKit.thruStd;
    }
}

const CalStandardDef& CalKitTrlDialog::stdByIndex(int idx) const {
    switch (idx) {
        case 0: return calData_.calKit.openStd;
        case 1: return calData_.calKit.shortStd;
        case 2: return calData_.calKit.loadStd;
        default: return calData_.calKit.thruStd;
    }
}

void CalKitTrlDialog::syncCalKitHeaderToUi() {
    syncingUi_ = true;
    txtKitName_->SetValue(wxString::FromUTF8(calData_.calKit.name.c_str()));
    txtKitConnector_->SetValue(wxString::FromUTF8(calData_.calKit.connector.c_str()));
    genderChoice_->SetSelection(static_cast<int>(calData_.calKit.selectedGender));
    chkEnhancedResp_->SetValue(calData_.calKit.enhancedResponse);

    if (calData_.calKit.name.find("85031B") != std::string::npos) {
        presetChoice_->SetSelection(1);
    } else if (calData_.calKit.name.find("85032F") != std::string::npos) {
        presetChoice_->SetSelection(2);
    } else if (calData_.calKit.name.find("85033") != std::string::npos) {
        presetChoice_->SetSelection(3);
    } else {
        presetChoice_->SetSelection(0);
    }
    syncingUi_ = false;
}

void CalKitTrlDialog::syncActiveStandardToUi() {
    syncingUi_ = true;
    const CalStandardDef& s = stdByIndex(activeStdIdx_);
    stdSelectChoice_->SetSelection(activeStdIdx_);
    stdSourceChoice_->SetSelection(static_cast<int>(s.source));
    txtStdLabel_->SetValue(wxString::FromUTF8(s.label.c_str()));
    txtStdFMinMHz_->SetValue(fmtNum(s.fMinHz / 1e6, 8));
    txtStdFMaxMHz_->SetValue(fmtNum(s.fMaxHz / 1e6, 8));

    txtOffsetDelayPs_->SetValue(fmtNum(s.offsetDelayPs, 8));
    txtOffsetLoss_->SetValue(fmtNum(s.offsetLossGOhmPerSec, 8));
    txtOffsetZ0_->SetValue(fmtNum(s.offsetZ0Ohm, 8));

    if (activeStdIdx_ == 1) {
        lblPoly0_->SetLabel(wxT("L0 (pH = 1e-12 H):"));
        lblPoly1_->SetLabel(wxT("L1 (1e-24 H/Hz):"));
        lblPoly2_->SetLabel(wxT("L2 (1e-33 H/Hz^2):"));
        lblPoly3_->SetLabel(wxT("L3 (1e-42 H/Hz^3):"));
        txtPoly0_->SetValue(fmtNum(s.l0_pH, 8));
        txtPoly1_->SetValue(fmtNum(s.l1_e24, 8));
        txtPoly2_->SetValue(fmtNum(s.l2_e33, 8));
        txtPoly3_->SetValue(fmtNum(s.l3_e42, 8));
    } else {
        lblPoly0_->SetLabel(wxT("C0 (fF = 1e-15 F):"));
        lblPoly1_->SetLabel(wxT("C1 (1e-27 F/Hz):"));
        lblPoly2_->SetLabel(wxT("C2 (1e-36 F/Hz^2):"));
        lblPoly3_->SetLabel(wxT("C3 (1e-45 F/Hz^3):"));
        txtPoly0_->SetValue(fmtNum(s.c0_fF, 8));
        txtPoly1_->SetValue(fmtNum(s.c1_e27, 8));
        txtPoly2_->SetValue(fmtNum(s.c2_e36, 8));
        txtPoly3_->SetValue(fmtNum(s.c3_e45, 8));
    }

    chkArbLoad_->SetValue(s.arbitraryImpedance);
    txtLoadR_->SetValue(fmtNum(s.loadR_Ohm, 8));
    txtLoadL_->SetValue(fmtNum(s.loadL_pH, 8));
    txtLoadC_->SetValue(fmtNum(s.loadC_fF, 8));

    updateDataStdSummaryLabel();
    refreshStdParameterVisibility();
    syncingUi_ = false;
}

void CalKitTrlDialog::refreshStdParameterVisibility() {
    const bool isParam = (stdSourceChoice_->GetSelection() == static_cast<int>(CalStdSource::Parametric));
    const bool isOpenOrShort = (activeStdIdx_ == 0 || activeStdIdx_ == 1);
    const bool isLoad = (activeStdIdx_ == 2);

    txtOffsetDelayPs_->Enable(isParam);
    txtOffsetLoss_->Enable(isParam);
    txtOffsetZ0_->Enable(isParam);

    txtPoly0_->Enable(isParam && isOpenOrShort);
    txtPoly1_->Enable(isParam && isOpenOrShort);
    txtPoly2_->Enable(isParam && isOpenOrShort);
    txtPoly3_->Enable(isParam && isOpenOrShort);

    chkArbLoad_->Enable(isParam && isLoad);
    const bool arbEn = isParam && isLoad && chkArbLoad_->GetValue();
    txtLoadR_->Enable(arbEn);
    txtLoadL_->Enable(arbEn);
    txtLoadC_->Enable(arbEn);

    const CalStandardDef& s = stdByIndex(activeStdIdx_);
    btnExportStdTs_->Enable(s.hasValidData());
}

void CalKitTrlDialog::updateDataStdSummaryLabel() {
    const CalStandardDef& s = stdByIndex(activeStdIdx_);
    if (!s.hasValidData()) {
        lblDataSummary_->SetLabel(L("実測データ: 未登録", "Data-Based Table: Empty"));
        return;
    }
    wxString info = wxString::Format(
        wxT("%s | %zu pts | %.3f - %.3f MHz | Z0=%.4g Ohm"),
        s.dataIs2Port ? wxT("2-Port (S2P)") : wxT("1-Port (S1P)"),
        s.dataFreqHz.size(),
        s.dataFreqHz.front() / 1e6,
        s.dataFreqHz.back() / 1e6,
        s.dataRefZ0Ohm);
    if (!s.dataFilePath.empty()) {
        info += wxT(" | ") + wxString::FromUTF8(s.dataFilePath.c_str());
    }
    lblDataSummary_->SetLabel(info);
}

bool CalKitTrlDialog::commitCalKitHeaderFromUi() {
    calData_.calKit.name = std::string(txtKitName_->GetValue().ToUTF8());
    if (calData_.calKit.name.empty()) {
        calData_.calKit.name = "Custom Kit";
    }
    calData_.calKit.connector = std::string(txtKitConnector_->GetValue().ToUTF8());
    calData_.calKit.selectedGender =
        static_cast<ConnectorSex>(std::clamp(genderChoice_->GetSelection(), 0, 2));
    calData_.calKit.enhancedResponse = chkEnhancedResp_->GetValue();
    if (callbacks_.getRefZ0) {
        double z = callbacks_.getRefZ0();
        if (z > 0.0) calData_.calKit.refZ0Ohm = z;
    }
    return true;
}

bool CalKitTrlDialog::commitActiveStandardFromUi() {
    CalStandardDef& s = stdByIndex(activeStdIdx_);
    static const CalStdKind kKinds[4] = {
        CalStdKind::Open, CalStdKind::Short, CalStdKind::Load, CalStdKind::Thru};
    s.kind = kKinds[activeStdIdx_];
    s.source = static_cast<CalStdSource>(std::clamp(stdSourceChoice_->GetSelection(), 0, 2));
    s.label = std::string(txtStdLabel_->GetValue().ToUTF8());

    double fMinMHz = 0.0, fMaxMHz = 999000.0;
    if (parseDoubleCtrl(txtStdFMinMHz_, fMinMHz) && fMinMHz >= 0.0) {
        s.fMinHz = fMinMHz * 1e6;
    }
    if (parseDoubleCtrl(txtStdFMaxMHz_, fMaxMHz) && fMaxMHz > 0.0) {
        s.fMaxHz = fMaxMHz * 1e6;
    }

    double delayPs = s.offsetDelayPs;
    double loss = s.offsetLossGOhmPerSec;
    double z0 = s.offsetZ0Ohm;
    if (parseDoubleCtrl(txtOffsetDelayPs_, delayPs)) s.offsetDelayPs = delayPs;
    if (parseDoubleCtrl(txtOffsetLoss_, loss) && loss >= 0.0) s.offsetLossGOhmPerSec = loss;
    if (parseDoubleCtrl(txtOffsetZ0_, z0) && z0 > 0.0) s.offsetZ0Ohm = z0;

    double p0 = 0.0, p1 = 0.0, p2 = 0.0, p3 = 0.0;
    if (activeStdIdx_ == 1) {
        if (parseDoubleCtrl(txtPoly0_, p0)) s.l0_pH = p0;
        if (parseDoubleCtrl(txtPoly1_, p1)) s.l1_e24 = p1;
        if (parseDoubleCtrl(txtPoly2_, p2)) s.l2_e33 = p2;
        if (parseDoubleCtrl(txtPoly3_, p3)) s.l3_e42 = p3;
    } else if (activeStdIdx_ == 0) {
        if (parseDoubleCtrl(txtPoly0_, p0)) s.c0_fF = p0;
        if (parseDoubleCtrl(txtPoly1_, p1)) s.c1_e27 = p1;
        if (parseDoubleCtrl(txtPoly2_, p2)) s.c2_e36 = p2;
        if (parseDoubleCtrl(txtPoly3_, p3)) s.c3_e45 = p3;
    }

    if (activeStdIdx_ == 2) {
        s.arbitraryImpedance = chkArbLoad_->GetValue();
        double r = s.loadR_Ohm, l = s.loadL_pH, c = s.loadC_fF;
        if (parseDoubleCtrl(txtLoadR_, r) && r >= 0.0) s.loadR_Ohm = r;
        if (parseDoubleCtrl(txtLoadL_, l)) s.loadL_pH = l;
        if (parseDoubleCtrl(txtLoadC_, c)) s.loadC_fF = c;
    }

    if (s.source == CalStdSource::DataBased && !s.hasValidData()) {
        lblFooterStatus_->SetForegroundColour(wxColour(165, 90, 20));
        lblFooterStatus_->SetLabel(L(
            "注意: 実測データ方式が選択されていますがデータが未読込です (Touchstone読込または波形登録を実行してください)",
            "Note: Data-Based mode selected, but no data loaded yet."));
    }
    return true;
}

void CalKitTrlDialog::syncTrlToUi() {
    syncingUi_ = true;
    const auto& trl = calData_.trl;
    chkTrlEnable_->SetValue(trl.enabled);
    trlTierChoice_->SetSelection(static_cast<int>(trl.tierMode));
    trlDutModeChoice_->SetSelection(static_cast<int>(trl.dutMode));
    trlReflSignChoice_->SetSelection(static_cast<int>(trl.reflectSign));
    txtTrlThruDelayPs_->SetValue(fmtNum(trl.thruDelayPs, 6));
    refreshTrlStatusLabels();
    syncingUi_ = false;
}

bool CalKitTrlDialog::commitTrlHeaderFromUi() {
    auto& trl = calData_.trl;
    trl.enabled = chkTrlEnable_->GetValue();
    trl.tierMode = static_cast<TrlTierMode>(std::clamp(trlTierChoice_->GetSelection(), 0, 1));
    trl.dutMode = static_cast<TrlDutApplyMode>(std::clamp(trlDutModeChoice_->GetSelection(), 0, 2));
    trl.reflectSign = static_cast<TrlReflectSign>(std::clamp(trlReflSignChoice_->GetSelection(), 0, 1));
    double td = 0.0;
    if (parseDoubleCtrl(txtTrlThruDelayPs_, td)) {
        trl.thruDelayPs = td;
    }
    if (callbacks_.getRefZ0) {
        double z = callbacks_.getRefZ0();
        if (z > 0.0) trl.refZ0Ohm = z;
    }
    return true;
}

void CalKitTrlDialog::refreshTrlStatusLabels() {
    const auto& trl = calData_.trl;
    lblTrlThruState_->SetLabel(trl.hasThru ? describeFreqSpan(trl.thruFreqHz) : L("未取得", "Not set"));
    lblTrlRefl1State_->SetLabel(trl.hasReflect1 ? describeFreqSpan(trl.refl1FreqHz) : L("未取得", "Not set"));
    lblTrlRefl2State_->SetLabel(
        trl.hasReflect2 ? describeFreqSpan(trl.refl2FreqHz)
                        : L("対称 (Port 1 と同一反射を仮定)", "Symmetric (= Port 1)"));
    lblTrlMatchState_->SetLabel(
        trl.hasMatch ? describeFreqSpan(trl.matchFreqHz) : L("未使用", "Not set"));

    const int prevSel = listTrlLines_->GetSelection();
    listTrlLines_->Clear();
    for (size_t i = 0; i < trl.lines.size(); ++i) {
        const auto& ln = trl.lines[i];
        wxString item = wxString::Format(
            wxT("#%zu %s | delay=%.4g ps | %s"),
            i + 1,
            wxString::FromUTF8(ln.label.c_str()),
            ln.delayPs,
            describeFreqSpan(ln.freqHz));
        listTrlLines_->Append(item);
    }
    if (!trl.lines.empty()) {
        int nextSel = (prevSel != wxNOT_FOUND && prevSel < static_cast<int>(trl.lines.size()))
            ? prevSel
            : (static_cast<int>(trl.lines.size()) - 1);
        listTrlLines_->SetSelection(nextSel);
    }

    if (trl.solved) {
        double minMargin = 90.0;
        for (double m : trl.phaseMarginDeg) {
            minMargin = std::min(minMargin, m);
        }
        wxString diag = wxString::FromUTF8(trl.statusSummary.c_str());
        diag += wxString::Format(
            wxT("\nMin phase margin: %.1f deg | Low-margin (<20 deg) points: %d"),
            minMargin,
            trl.lowMarginPointCount);
        txtTrlDiagnostics_->SetValue(diag);
    } else {
        txtTrlDiagnostics_->SetValue(L(
            "未計算: Thru, Reflect Port 1, および 1本以上の Line (または Match) を取得して「Compute TRL」を押してください。",
            "Unsolved: Capture/import Thru, Reflect Port 1, and >=1 Line (or Match), then click Compute TRL."));
    }

    wxString fwdRev;
    if (trl.hasFull2PortResult) {
        fwdRev = L("完全2ポート算出済: ", "Full 2-Port Ready: ") + describeFreqSpan(trl.full2PortFreqHz);
    } else if (trl.hasDutForward) {
        fwdRev = L("① 順方向 DUT 保存済: ", "1. Forward DUT Stored: ") + describeFreqSpan(trl.dutFwdFreqHz) +
                 L(" → DUTを反転接続して②を実行してください", " -> Flip DUT and run Step 2");
    } else {
        fwdRev = L("未取得", "No Forward/Reverse DUT stored");
    }
    lblTrlFwdRevState_->SetLabel(fwdRev);
    btnExportFull2P_->Enable(trl.hasFull2PortResult);
}

bool CalKitTrlDialog::acquireSweepForTrl(bool preferLive, SweepData& outPrepared, std::string& outErr) {
    commitTrlHeaderFromUi();
    SweepData raw;
    if (preferLive) {
        if (!callbacks_.isDeviceConnected || !callbacks_.isDeviceConnected() || !callbacks_.runLiveSweep) {
            outErr = (I18n::lang() == Lang::JA)
                ? "VNA デバイスが未接続です。接続するか「現在波形」/ Touchstone 読込を使用してください。"
                : "VNA device is not connected. Connect first or use Current / Load Touchstone.";
            return false;
        }
        wxBusyCursor busy;
        if (!callbacks_.runLiveSweep(raw, outErr)) {
            return false;
        }
    } else {
        if (!callbacks_.getCurrentSweep) {
            outErr = "No sweep callback available.";
            return false;
        }
        raw = callbacks_.getCurrentSweep();
        if (raw.empty()) {
            outErr = (I18n::lang() == Lang::JA)
                ? "現在の測定データがありません。先にスイープまたは Touchstone 読込を実行してください。"
                : "No current sweep data available.";
            return false;
        }
    }

    const double sysZ0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;
    outPrepared = raw;
    if (calData_.trl.tierMode == TrlTierMode::Tier2AfterSolt) {
        calData_.applyTier1Only(outPrepared, sysZ0);
    } else {
        outPrepared.s11 = outPrepared.s11Raw;
        outPrepared.s21 = outPrepared.s21Raw;
        outPrepared.s11Cal = outPrepared.s11Raw;
        outPrepared.s21Cal = outPrepared.s21Raw;
    }
    return true;
}

void CalKitTrlDialog::onApplyPreset(wxCommandEvent&) {
    const ConnectorSex sex =
        static_cast<ConnectorSex>(std::clamp(genderChoice_->GetSelection(), 0, 2));
    const ConnectorSex sexedDefault = (sex == ConnectorSex::Female) ? ConnectorSex::Female : ConnectorSex::Male;
    const double z0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;

    switch (presetChoice_->GetSelection()) {
        case 1:
            calData_.calKit = makeKeysight85031BCalKit();
            break;
        case 2:
            calData_.calKit = makeKeysight85032FCalKit(sexedDefault);
            break;
        case 3:
            calData_.calKit = makeKeysight85033ECalKit(sexedDefault);
            break;
        default:
            calData_.calKit = makeIdealCalKit(z0);
            break;
    }
    syncCalKitHeaderToUi();
    syncActiveStandardToUi();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(
        L("プリセットを適用しました: ", "Applied preset: ") +
        wxString::FromUTF8(calData_.calKit.name.c_str()));
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
}

void CalKitTrlDialog::onLoadCalKitFile(wxCommandEvent&) {
    wxFileDialog dlg(
        this,
        L("校正キットファイル読込", "Load Calibration Kit"),
        wxT("calkits"),
        wxEmptyString,
        wxT("Cal Kit (*.calkit.json;*.json;*.ck;*.cal_kit)|*.calkit.json;*.json;*.ck;*.cal_kit|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    CalKitDefinition loaded;
    std::string err;
    if (!loaded.loadFromFile(std::string(dlg.GetPath().ToUTF8()), err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    calData_.calKit = std::move(loaded);
    syncCalKitHeaderToUi();
    syncActiveStandardToUi();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(
        L("校正キットを読み込みました: ", "Loaded cal kit: ") +
        wxString::FromUTF8(calData_.calKit.name.c_str()));
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
}

void CalKitTrlDialog::onSaveCalKitFile(wxCommandEvent&) {
    commitCalKitHeaderFromUi();
    commitActiveStandardFromUi();

    wxFileDialog dlg(
        this,
        L("校正キット保存 (.calkit.json)", "Save Calibration Kit (.calkit.json)"),
        wxT("calkits"),
        wxT("custom_kit.calkit.json"),
        wxT("Cal Kit JSON (*.calkit.json;*.json)|*.calkit.json;*.json"),
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;

    std::string err;
    // Include inline data if any DataBased standard has no external file path
    const bool needInline =
        (calData_.calKit.openStd.source == CalStdSource::DataBased && calData_.calKit.openStd.dataFilePath.empty()) ||
        (calData_.calKit.shortStd.source == CalStdSource::DataBased && calData_.calKit.shortStd.dataFilePath.empty()) ||
        (calData_.calKit.loadStd.source == CalStdSource::DataBased && calData_.calKit.loadStd.dataFilePath.empty()) ||
        (calData_.calKit.thruStd.source == CalStdSource::DataBased && calData_.calKit.thruStd.dataFilePath.empty());
    if (!calData_.calKit.saveToFile(std::string(dlg.GetPath().ToUTF8()), err, needInline)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(L("校正キットを保存しました。", "Saved calibration kit."));
}

void CalKitTrlDialog::onGenderSelected(wxCommandEvent&) {
    if (syncingUi_) return;
    commitActiveStandardFromUi();
    const ConnectorSex g =
        static_cast<ConnectorSex>(std::clamp(genderChoice_->GetSelection(), 0, 2));
    if (calData_.calKit.hasSexedStandards() && g != ConnectorSex::None) {
        calData_.calKit.applyGenderSelection(g);
        syncActiveStandardToUi();
        lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
        lblFooterStatus_->SetLabel(
            L("標準器ジェンダーを切り替えました: ", "Switched active standard gender: ") +
            wxString::FromUTF8(connectorSexToString(g).c_str()));
        if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
    } else {
        calData_.calKit.selectedGender = g;
    }
}

void CalKitTrlDialog::onStdSelectorChanged(wxCommandEvent&) {
    if (syncingUi_) return;
    commitActiveStandardFromUi();
    activeStdIdx_ = std::clamp(stdSelectChoice_->GetSelection(), 0, 3);
    syncActiveStandardToUi();
}

void CalKitTrlDialog::onStdSourceChanged(wxCommandEvent&) {
    if (syncingUi_) return;
    refreshStdParameterVisibility();
}

void CalKitTrlDialog::onLoadStdTouchstone(wxCommandEvent&) {
    commitActiveStandardFromUi();
    wxFileDialog dlg(
        this,
        L("標準器 Touchstone ファイル読込", "Load Standard Touchstone File"),
        wxEmptyString,
        wxEmptyString,
        wxT("Touchstone (*.s1p;*.s2p)|*.s1p;*.s2p|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    CalStandardDef& s = stdByIndex(activeStdIdx_);
    std::string err;
    if (!s.setFromTouchstoneFile(std::string(dlg.GetPath().ToUTF8()), err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    syncActiveStandardToUi();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(L("Touchstone 標準器データを読み込みました。", "Loaded Touchstone standard data."));
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
}

void CalKitTrlDialog::onRegisterCurrentSweepAsStd(wxCommandEvent&) {
    commitActiveStandardFromUi();
    if (!callbacks_.getCurrentSweep) return;
    const SweepData& cur = callbacks_.getCurrentSweep();
    if (cur.empty()) {
        wxMessageBox(tr(StrId::MsgNoData), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    const double z0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;
    CalStandardDef& s = stdByIndex(activeStdIdx_);
    const std::string lbl = s.label.empty() ? calStdKindToString(s.kind) + " (Measured)" : s.label;
    if (activeStdIdx_ == 3) {
        s.setFromMeasured2Port(cur.freqHz, cur.s11, cur.s21, cur.s21, cur.s11, z0, lbl);
    } else {
        s.setFromMeasured1Port(cur.freqHz, cur.s11, z0, lbl);
    }
    syncActiveStandardToUi();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(L(
        "現在の校正済スイープを実測データ標準器として登録しました。",
        "Registered current calibrated sweep as a Data-Based standard."));
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
}

void CalKitTrlDialog::onExportStdTouchstone(wxCommandEvent&) {
    commitActiveStandardFromUi();
    const CalStandardDef& s = stdByIndex(activeStdIdx_);
    if (!s.hasValidData()) return;

    const bool twoPort = s.dataIs2Port && s.dataS21.size() == s.dataFreqHz.size();
    wxFileDialog dlg(
        this,
        L("標準器データを Touchstone 保存", "Export Standard Touchstone"),
        wxEmptyString,
        twoPort ? wxT("standard_thru.s2p") : wxT("standard_1port.s1p"),
        twoPort ? wxT("Touchstone S2P (*.s2p)|*.s2p") : wxT("Touchstone S1P (*.s1p)|*.s1p"),
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;

    std::string err;
    const std::string path(dlg.GetPath().ToUTF8());
    const bool ok = twoPort
        ? saveTouchstone2PortFull(path, s.dataFreqHz, s.dataS11, s.dataS21, s.dataS12, s.dataS22, s.dataRefZ0Ohm, err)
        : saveTouchstone1Port(path, s.dataFreqHz, s.dataS11, s.dataRefZ0Ohm, err);
    if (!ok) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    stdByIndex(activeStdIdx_).dataFilePath = path;
    updateDataStdSummaryLabel();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(tr(StrId::MsgExported));
}

// --- Page 2: TRL Handlers ---

void CalKitTrlDialog::onTrlCaptureThruLive(wxCommandEvent&) {
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(true, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    calData_.trl.setThruSymmetric(sw.freqHz, sw.s11, sw.s21);
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlCaptureThruCurrent(wxCommandEvent&) {
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(false, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    calData_.trl.setThruSymmetric(sw.freqHz, sw.s11, sw.s21);
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlLoadThruS2P(wxCommandEvent&) {
    wxFileDialog dlg(
        this, L("TRL Thru (.s2p) 読込", "Load TRL Thru (.s2p)"),
        wxEmptyString, wxEmptyString,
        wxT("Touchstone S2P (*.s2p)|*.s2p|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    TouchstoneData ts;
    std::string err;
    if (!loadTouchstoneData(std::string(dlg.GetPath().ToUTF8()), ts, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    if (!ts.is2Port) {
        wxMessageBox(L("Thru には 2ポート (.s2p) ファイルが必要です。", "Thru requires a 2-port (.s2p) file."),
                     tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    const double sysZ0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;
    for (size_t i = 0; i < ts.freqHz.size(); ++i) {
        TwoPortS s = renormalizeTwoPortS({ts.s11[i], ts.s21[i], ts.s12[i], ts.s22[i]}, ts.refZ0Ohm, sysZ0);
        ts.s11[i] = s.s11;
        ts.s21[i] = s.s21;
        ts.s12[i] = s.s12;
        ts.s22[i] = s.s22;
    }
    calData_.trl.setThruFull2Port(ts.freqHz, ts.s11, ts.s21, ts.s12, ts.s22);
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlCaptureRefl1Live(wxCommandEvent&) {
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(true, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    calData_.trl.setReflectPort1(sw.freqHz, sw.s11);
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlCaptureRefl1Current(wxCommandEvent&) {
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(false, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    calData_.trl.setReflectPort1(sw.freqHz, sw.s11);
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlLoadRefl1File(wxCommandEvent&) {
    wxFileDialog dlg(
        this, L("TRL Reflect Port 1 (.s1p/.s2p) 読込", "Load TRL Reflect Port 1"),
        wxEmptyString, wxEmptyString,
        wxT("Touchstone (*.s1p;*.s2p)|*.s1p;*.s2p|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    TouchstoneData ts;
    std::string err;
    if (!loadTouchstoneData(std::string(dlg.GetPath().ToUTF8()), ts, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    const double sysZ0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;
    for (auto& g : ts.s11) {
        g = renormalizeGamma1Port(g, ts.refZ0Ohm, sysZ0);
    }
    calData_.trl.setReflectPort1(ts.freqHz, ts.s11);
    if (ts.is2Port && ts.s22.size() == ts.freqHz.size() && !calData_.trl.hasReflect2) {
        for (auto& g2 : ts.s22) {
            g2 = renormalizeGamma1Port(g2, ts.refZ0Ohm, sysZ0);
        }
        calData_.trl.setReflectPort2(ts.freqHz, ts.s22);
    }
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlCaptureRefl2Live(wxCommandEvent&) {
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(true, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    calData_.trl.setReflectPort2(sw.freqHz, sw.s11);
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlLoadRefl2File(wxCommandEvent&) {
    wxFileDialog dlg(
        this, L("TRL Reflect Port 2 (.s1p/.s2p) 読込", "Load TRL Reflect Port 2"),
        wxEmptyString, wxEmptyString,
        wxT("Touchstone (*.s1p;*.s2p)|*.s1p;*.s2p|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    TouchstoneData ts;
    std::string err;
    if (!loadTouchstoneData(std::string(dlg.GetPath().ToUTF8()), ts, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    const double sysZ0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;
    auto& srcVec = (ts.is2Port && ts.s22.size() == ts.freqHz.size()) ? ts.s22 : ts.s11;
    for (auto& g : srcVec) {
        g = renormalizeGamma1Port(g, ts.refZ0Ohm, sysZ0);
    }
    calData_.trl.setReflectPort2(ts.freqHz, srcVec);
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlClearRefl2(wxCommandEvent&) {
    calData_.trl.hasReflect2 = false;
    calData_.trl.refl2FreqHz.clear();
    calData_.trl.refl2Gamma.clear();
    calData_.trl.solved = false;
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlCaptureMatchLive(wxCommandEvent&) {
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(true, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    calData_.trl.setMatchSymmetric(sw.freqHz, sw.s11);
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlLoadMatchFile(wxCommandEvent&) {
    wxFileDialog dlg(
        this, L("TRM 低域 Match (.s1p/.s2p) 読込", "Load Low-Freq Match (.s1p/.s2p)"),
        wxEmptyString, wxEmptyString,
        wxT("Touchstone (*.s1p;*.s2p)|*.s1p;*.s2p|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    TouchstoneData ts;
    std::string err;
    if (!loadTouchstoneData(std::string(dlg.GetPath().ToUTF8()), ts, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    const double sysZ0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;
    for (auto& g : ts.s11) g = renormalizeGamma1Port(g, ts.refZ0Ohm, sysZ0);
    if (ts.is2Port && ts.s22.size() == ts.freqHz.size()) {
        for (auto& g2 : ts.s22) g2 = renormalizeGamma1Port(g2, ts.refZ0Ohm, sysZ0);
        calData_.trl.setMatchPorts(ts.freqHz, ts.s11, ts.s22);
    } else {
        calData_.trl.setMatchSymmetric(ts.freqHz, ts.s11);
    }
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlClearMatch(wxCommandEvent&) {
    calData_.trl.hasMatch = false;
    calData_.trl.matchFreqHz.clear();
    calData_.trl.match1Gamma.clear();
    calData_.trl.match2Gamma.clear();
    calData_.trl.solved = false;
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlLineSelected(wxCommandEvent&) {
    int sel = listTrlLines_->GetSelection();
    if (sel != wxNOT_FOUND && sel < static_cast<int>(calData_.trl.lines.size())) {
        const auto& ln = calData_.trl.lines[sel];
        txtTrlLineLabel_->SetValue(wxString::FromUTF8(ln.label.c_str()));
        txtTrlLineDelayPs_->SetValue(fmtNum(ln.delayPs, 6));
    }
}

void CalKitTrlDialog::onTrlMeasureLineLive(wxCommandEvent&) {
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(true, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    double delayPs = 45.0;
    parseDoubleCtrl(txtTrlLineDelayPs_, delayPs);
    std::string label(txtTrlLineLabel_->GetValue().ToUTF8());
    if (label.empty()) {
        label = "Line " + std::to_string(calData_.trl.lines.size() + 1);
    }
    const int idx = static_cast<int>(calData_.trl.lines.size());
    calData_.trl.addOrUpdateLineSymmetric(idx, label, delayPs, sw.freqHz, sw.s11, sw.s21);
    txtTrlLineLabel_->SetValue(wxString::Format(wxT("Line %zu"), calData_.trl.lines.size() + 1));
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlAddLineCurrent(wxCommandEvent&) {
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(false, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    double delayPs = 45.0;
    parseDoubleCtrl(txtTrlLineDelayPs_, delayPs);
    std::string label(txtTrlLineLabel_->GetValue().ToUTF8());
    if (label.empty()) {
        label = "Line " + std::to_string(calData_.trl.lines.size() + 1);
    }
    const int idx = static_cast<int>(calData_.trl.lines.size());
    calData_.trl.addOrUpdateLineSymmetric(idx, label, delayPs, sw.freqHz, sw.s11, sw.s21);
    txtTrlLineLabel_->SetValue(wxString::Format(wxT("Line %zu"), calData_.trl.lines.size() + 1));
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlLoadLineS2P(wxCommandEvent&) {
    wxFileDialog dlg(
        this, L("TRL Line (.s2p) 読込", "Load TRL Line (.s2p)"),
        wxEmptyString, wxEmptyString,
        wxT("Touchstone S2P (*.s2p)|*.s2p|All files (*.*)|*.*"),
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    TouchstoneData ts;
    std::string err;
    if (!loadTouchstoneData(std::string(dlg.GetPath().ToUTF8()), ts, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    if (!ts.is2Port) {
        wxMessageBox(L("Line 標準器には 2ポート (.s2p) ファイルが必要です。", "Line standard requires a 2-port (.s2p) file."),
                     tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    const double sysZ0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;
    for (size_t i = 0; i < ts.freqHz.size(); ++i) {
        TwoPortS s = renormalizeTwoPortS({ts.s11[i], ts.s21[i], ts.s12[i], ts.s22[i]}, ts.refZ0Ohm, sysZ0);
        ts.s11[i] = s.s11;
        ts.s21[i] = s.s21;
        ts.s12[i] = s.s12;
        ts.s22[i] = s.s22;
    }
    double delayPs = 45.0;
    parseDoubleCtrl(txtTrlLineDelayPs_, delayPs);
    std::string label(txtTrlLineLabel_->GetValue().ToUTF8());
    if (label.empty()) {
        label = "Line " + std::to_string(calData_.trl.lines.size() + 1);
    }
    const int idx = static_cast<int>(calData_.trl.lines.size());
    calData_.trl.addOrUpdateLineFull2Port(idx, label, delayPs, ts.freqHz, ts.s11, ts.s21, ts.s12, ts.s22);
    txtTrlLineLabel_->SetValue(wxString::Format(wxT("Line %zu"), calData_.trl.lines.size() + 1));
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlRemoveLine(wxCommandEvent&) {
    int sel = listTrlLines_->GetSelection();
    if (sel != wxNOT_FOUND && sel < static_cast<int>(calData_.trl.lines.size())) {
        calData_.trl.lines.erase(calData_.trl.lines.begin() + sel);
        calData_.trl.solved = false;
        refreshTrlStatusLabels();
    }
}

void CalKitTrlDialog::onTrlClearLines(wxCommandEvent&) {
    calData_.trl.lines.clear();
    calData_.trl.solved = false;
    refreshTrlStatusLabels();
}

void CalKitTrlDialog::onTrlCompute(wxCommandEvent&) {
    commitTrlHeaderFromUi();
    std::vector<double> grid;
    if (callbacks_.getCurrentSweep && !callbacks_.getCurrentSweep().empty()) {
        grid = callbacks_.getCurrentSweep().freqHz;
    } else {
        grid = calData_.trl.thruFreqHz;
    }

    std::string err;
    if (!calData_.trl.solve(grid, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        refreshTrlStatusLabels();
        return;
    }
    calData_.trl.enabled = true;
    chkTrlEnable_->SetValue(true);
    refreshTrlStatusLabels();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(L("TRL 8項エラーボックスを計算し、有効化しました。", "Computed and enabled 8-Term TRL."));
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
}

void CalKitTrlDialog::onTrlResetAll(wxCommandEvent&) {
    calData_.trl.clear();
    syncTrlToUi();
    lblFooterStatus_->SetForegroundColour(wxColour(120, 90, 20));
    lblFooterStatus_->SetLabel(L("TRL データをリセットしました。", "Reset TRL calibration data."));
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
}

void CalKitTrlDialog::onTrlStoreFwdDut(wxCommandEvent&) {
    const bool useLive = callbacks_.isDeviceConnected && callbacks_.isDeviceConnected();
    SweepData sw;
    std::string err;
    if (!acquireSweepForTrl(useLive, sw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    calData_.trl.dutFwdFreqHz = sw.freqHz;
    calData_.trl.dutFwdS11 = sw.s11;
    calData_.trl.dutFwdS21 = sw.s21;
    calData_.trl.hasDutForward = true;
    calData_.trl.hasFull2PortResult = false;
    refreshTrlStatusLabels();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(L(
        "順方向 DUT を保存しました。DUT を逆向きに接続して②を実行してください。",
        "Stored Forward DUT. Flip DUT between Port 1 & Port 2 and run Step 2."));
}

void CalKitTrlDialog::onTrlApplyRevDut(wxCommandEvent&) {
    commitTrlHeaderFromUi();
    if (!calData_.trl.solved) {
        std::string solveErr;
        if (!calData_.trl.solve(calData_.trl.dutFwdFreqHz, solveErr)) {
            wxMessageBox(wxString::FromUTF8(solveErr.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
            return;
        }
    }
    const bool useLive = callbacks_.isDeviceConnected && callbacks_.isDeviceConnected();
    SweepData revSw;
    std::string err;
    if (!acquireSweepForTrl(useLive, revSw, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_WARNING, this);
        return;
    }
    std::vector<Complex> outS11, outS21;
    if (!calData_.trl.computeFull2PortFromReverse(revSw.freqHz, revSw.s11, revSw.s21, outS11, outS21, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    calData_.trl.enabled = true;
    calData_.trl.dutMode = TrlDutApplyMode::FullTwoPort;
    chkTrlEnable_->SetValue(true);
    trlDutModeChoice_->SetSelection(static_cast<int>(TrlDutApplyMode::FullTwoPort));
    refreshTrlStatusLabels();
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(L(
        "順・逆反転測定から完全 2x2 Sパラメータ (S11,S21,S12,S22) を算出しました。",
        "Computed full de-embedded 2x2 S-parameters (S11, S21, S12, S22)."));
}

void CalKitTrlDialog::onTrlExportFull2PortS2P(wxCommandEvent&) {
    const auto& trl = calData_.trl;
    if (!trl.hasFull2PortResult || trl.full2PortDeembedded.empty()) return;

    wxFileDialog dlg(
        this, L("完全2ポート S2P 保存", "Export Full 2-Port S2P"),
        wxEmptyString, wxT("trl_deembedded_full2p.s2p"),
        wxT("Touchstone S2P (*.s2p)|*.s2p"),
        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;

    const size_t n = trl.full2PortDeembedded.size();
    std::vector<Complex> s11(n), s21(n), s12(n), s22(n);
    for (size_t i = 0; i < n; ++i) {
        s11[i] = trl.full2PortDeembedded[i].s11;
        s21[i] = trl.full2PortDeembedded[i].s21;
        s12[i] = trl.full2PortDeembedded[i].s12;
        s22[i] = trl.full2PortDeembedded[i].s22;
    }
    const double z0 = callbacks_.getRefZ0 ? callbacks_.getRefZ0() : 50.0;
    std::string err;
    if (!saveTouchstone2PortFull(
            std::string(dlg.GetPath().ToUTF8()), trl.full2PortFreqHz, s11, s21, s12, s22, z0, err)) {
        wxMessageBox(wxString::FromUTF8(err.c_str()), tr(StrId::MsgErrorTitle), wxOK | wxICON_ERROR, this);
        return;
    }
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(tr(StrId::MsgExported));
}

void CalKitTrlDialog::onApplyAll(wxCommandEvent&) {
    commitCalKitHeaderFromUi();
    commitActiveStandardFromUi();
    commitTrlHeaderFromUi();
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
    lblFooterStatus_->SetForegroundColour(wxColour(30, 95, 50));
    lblFooterStatus_->SetLabel(L("設定を適用しました。", "Applied calibration kit & TRL settings."));
}

void CalKitTrlDialog::onCloseBtn(wxCommandEvent&) {
    commitCalKitHeaderFromUi();
    commitActiveStandardFromUi();
    commitTrlHeaderFromUi();
    if (callbacks_.onCalibrationChanged) callbacks_.onCalibrationChanged();
    EndModal(wxID_OK);
}

void CalKitTrlDialog::onOpenHelpManual(wxCommandEvent&) {
    int targetChapter = 4;  // Chapter 4: Non-Ideal Calibration Kit Models
    if (notebook_ && notebook_->GetSelection() == 1) {
        targetChapter = 6;  // Chapter 6: TRL / Multiline TRL
    } else if (stdSourceChoice_ &&
               stdSourceChoice_->GetSelection() == static_cast<int>(CalStdSource::DataBased)) {
        targetChapter = 5;  // Chapter 5: Data-Based Standards
    }
    ReferenceManualDialog helpDlg(this, targetChapter);
    helpDlg.ShowModal();
}

bool CalKitTrlDialog::verifyForTest() {
    Layout();
    const CalKitDefinition origKit = calData_.calKit;
    const TrlCalibrationData origTrl = calData_.trl;

    // Exercise presets & gender switching & standard editor tabs
    for (int presetIdx : {1, 2, 3, 0}) {
        presetChoice_->SetSelection(presetIdx);
        wxCommandEvent dummy;
        onApplyPreset(dummy);
        if (presetIdx == 2) {
            genderChoice_->SetSelection(static_cast<int>(ConnectorSex::Female));
            onGenderSelected(dummy);
            if (std::abs(calData_.calKit.openStd.offsetDelayPs - 41.170) > 1e-3) {
                calData_.calKit = origKit;
                calData_.trl = origTrl;
                return false;
            }
        }
        for (int sIdx = 0; sIdx < 4; ++sIdx) {
            stdSelectChoice_->SetSelection(sIdx);
            onStdSelectorChanged(dummy);
        }
    }

    notebook_->SetSelection(1);
    Layout();
    notebook_->SetSelection(0);
    Layout();

    calData_.calKit = origKit;
    calData_.trl = origTrl;
    syncCalKitHeaderToUi();
    syncActiveStandardToUi();
    syncTrlToUi();
    return GetSize().x >= 400 && GetSize().y >= 300;
}

}  // namespace vna
