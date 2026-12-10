#include "i18n.hpp"

#include <array>

namespace vna {

namespace {

Lang g_lang = Lang::JA;

struct TranslationEntry {
    const char* ja;
    const char* en;
};

constexpr std::array<TranslationEntry, static_cast<size_t>(StrId::Count)> kStrings = {{
    {"NanoLite VNA Suite — VNA・インピーダンス測定スイート", "NanoLite VNA Suite — VNA & Impedance Analyzer"},
    {"ファイル(&F)", "&File"},
    {"Touchstone 読込 (.s1p/.s2p)...", "&Import Touchstone (.s1p/.s2p)..."},
    {"S1P エクスポート (.s1p)...", "Export &S1P (.s1p)..."},
    {"S2P エクスポート (.s2p)...", "Export S&2P (.s2p)..."},
    {"CSV エクスポート (.csv)...", "Export &CSV (.csv)..."},
    {"グラフ画像保存 (.png)...", "Save Plot &PNG..."},
    {"スミスチャート保存 (.png)...", "Save Smith Chart &PNG..."},
    {"終了(&X)", "E&xit"},
    {"キャリブレーション(&C)", "&Calibration"},
    {"Open 取得", "Capture &Open"},
    {"Short 取得", "Capture &Short"},
    {"Load 取得", "Capture &Load"},
    {"Isolation 取得", "Capture &Isolation"},
    {"Thru 取得", "Capture &Thru"},
    {"校正リセット", "&Reset Calibration"},
    {"校正を適用", "&Apply Calibration"},
    {"校正データ保存 (.cal)...", "&Save Calibration (.cal)..."},
    {"校正データ読込 (.cal)...", "L&oad Calibration (.cal)..."},
    {"言語 / Language(&L)", "&Language"},
    {"日本語", "Japanese (日本語)"},
    {"English", "English"},
    {"ヘルプ(&H)", "&Help"},
    {"バージョン情報(&A)", "&About..."},

    {"デバイス接続", "Device Connection"},
    {"ポート:", "Port:"},
    {"更新", "Refresh"},
    {"接続", "Connect"},
    {"切断", "Disconnect"},
    {"未接続", "Disconnected"},
    {"接続中", "Connected"},

    {"スイープ設定", "Sweep Settings"},
    {"開始 (MHz):", "Start (MHz):"},
    {"終了 (MHz):", "Stop (MHz):"},
    {"中心 (MHz):", "Center (MHz):"},
    {"スパン (MHz):", "Span (MHz):"},
    {"ポイント数:", "Points:"},
    {"平均回数:", "Averages:"},
    {"IFBW:", "IFBW:"},
    {"自動 (本体)", "Auto (Dev)"},
    {"シングル測定", "Single Sweep"},
    {"連続測定", "Continuous"},
    {"停止", "Stop"},
    {"リファレンス保存", "Store Ref"},
    {"リファレンス消去", "Clear Ref"},

    {"キャリブレーション", "Calibration"},
    {"Open", "Open"},
    {"Short", "Short"},
    {"Load", "Load"},
    {"Iso", "Iso"},
    {"Thru", "Thru"},
    {"リセット", "Reset"},
    {"校正適用", "Apply Cal"},
    {"電気長 (ps):", "Port Ext (ps):"},
    {"基準 Z0 (Ohm):", "Ref Z0 (Ohm):"},
    {"1ポート SOL 校正有効", "1-Port SOL Cal Ready"},
    {"1/2ポート SOLT 校正有効", "1/2-Port SOLT Cal Ready"},
    {"未校正 (Raw)", "Uncalibrated (Raw)"},

    {"VNA 総合", "VNA Overview"},
    {"インピーダンス (LCR)", "Impedance (LCR)"},
    {"TDR (距離測定)", "TDR (Distance)"},
    {"データ一覧", "Data Table"},

    {"表示形式:", "Format:"},
    {"LogMag (dB)", "LogMag (dB)"},
    {"Linear Mag", "Linear Mag"},
    {"位相 (deg)", "Phase (deg)"},
    {"連続位相 (Unwrap)", "Unwrapped Phase"},
    {"VSWR", "VSWR"},
    {"Return Loss (dB)", "Return Loss (dB)"},
    {"群遅延 (ns)", "Group Delay (ns)"},
    {"S11 表示", "Show S11"},
    {"S21 表示", "Show S21"},
    {"Ref 表示", "Show Ref"},
    {"ゲート前重ね", "Show Ungated"},
    {"自動スケール", "Auto Scale"},
    {"Y自動", "Auto Y"},
    {"Y最小:", "Y Min:"},
    {"Y最大:", "Y Max:"},
    {"左Y自動", "Auto Y1"},
    {"左Y最小:", "Y1 Min:"},
    {"左Y最大:", "Y1 Max:"},
    {"右Y自動", "Auto Y2"},
    {"右Y最小:", "Y2 Min:"},
    {"右Y最大:", "Y2 Max:"},
    {"Sパラメータ特性", "S-Parameter Response"},
    {"スミスチャート (S11)", "Smith Chart (S11)"},

    {"測定方式:", "Method:"},
    {"S11 反射法 (1ポート)", "S11 Reflection (1-Port)"},
    {"S21 直列スルー (高Z向け)", "S21 Series-Thru (High-Z)"},
    {"S21 シャントスルー (低Z向け)", "S21 Shunt-Thru (Low-Z)"},
    {"等価回路:", "Model:"},
    {"直列 (Rs, Xs, Ls, Cs)", "Series (Rs, Xs, Ls, Cs)"},
    {"並列 (Rp, Xp, Lp, Cp)", "Parallel (Rp, Xp, Lp, Cp)"},
    {"グラフ表示:", "Plot Mode:"},
    {"|Z| & 位相 (両対数)", "|Z| & Phase (Log-Log)"},
    {"Rs & Xs (抵抗・リアクタンス)", "Rs & Xs (Resistance/Reactance)"},
    {"Ls & Q (インダクタンス)", "Ls & Q (Inductance)"},
    {"Cs & D (キャパシタンス)", "Cs & D (Capacitance)"},
    {"マーカー LCR 測定値", "Marker LCR Readout"},
    {"周波数:", "Frequency:"},
    {"自己共振 (SRF):", "Self-Resonant (SRF):"},
    {"範囲外", "Not in sweep"},
    {"インピーダンス / LCR 特性", "Impedance / LCR Characteristics"},

    {"波長短縮率 (VF):", "Velocity Factor (VF):"},
    {"窓関数:", "Window:"},
    {"矩形 (Rect)", "Rectangular"},
    {"ハニング (Hann)", "Hann"},
    {"ブラックマン (Blackman)", "Blackman"},
    {"TDR モード:", "TDR Mode:"},
    {"インパルス応答", "Impulse"},
    {"ステップ応答", "Step"},
    {"バンドパス包絡線 (|h|)", "Bandpass Env (|h|)"},
    {"最大反射位置:", "Peak Position:"},
    {"TDR 時間領域反射応答", "TDR Time-Domain Reflectometry"},
    {"距離 (m) [S11=往復 / S21=片道]", "Distance (m) [S11=RT / S21=1-way]"},
    {"時間 (ns)", "Time (ns)"},
    {"振幅", "Amplitude"},

    {"タイムドメインゲーティング", "Time Domain Gating"},
    {"Gate ON", "Gate ON"},
    {"種別:", "Mode:"},
    {"バンドパス (抽出)", "Bandpass (Keep)"},
    {"ノッチ (除去)", "Notch (Remove)"},
    {"窓形状:", "Shape:"},
    {"最小 (Rect)", "Minimum (Rect)"},
    {"標準 (Normal)", "Normal"},
    {"広め (Wide)", "Wide"},
    {"最大 (Max)", "Maximum"},
    {"対象:", "Target:"},
    {"S11 (反射)", "S11 (Refl)"},
    {"S21 (透過)", "S21 (Thru)"},
    {"両方 (S11+S21)", "Both (S11+S21)"},
    {"単位:", "Unit:"},
    {"距離 (m)", "Distance (m)"},
    {"時間 (ns)", "Time (ns)"},
    {"開始:", "Start:"},
    {"終了:", "Stop:"},
    {"端補正", "Edge Norm"},
    {"ピークに合わせる", "Set to Peak"},
    {"ゲート前", "Ungated"},
    {"ゲート後", "Gated"},

    {"#", "#"},
    {"周波数 (MHz)", "Freq (MHz)"},
    {"S11 (dB)", "S11 (dB)"},
    {"S11 (deg)", "S11 (deg)"},
    {"VSWR", "VSWR"},
    {"S21 (dB)", "S21 (dB)"},
    {"S21 (deg)", "S21 (deg)"},
    {"|Z| (Ohm)", "|Z| (Ohm)"},
    {"Z位相 (deg)", "Z Phase (deg)"},
    {"Rs (Ohm)", "Rs (Ohm)"},
    {"Xs (Ohm)", "Xs (Ohm)"},
    {"Ls / Cs", "Ls / Cs"},
    {"Q値", "Q"},
    {"D (tan d)", "D (tan d)"},

    {"先に VNA デバイスに接続してください。", "Please connect to a VNA device first."},
    {"測定中...", "Sweeping..."},
    {"測定完了", "Sweep complete"},
    {"連続測定を停止しました", "Continuous sweep stopped"},
    {"エラー", "Error"},
    {"情報", "Information"},
    {"NanoLite VNA Suite (VNA・インピーダンス測定スイート)\nCopyright (c) 2026 Kenichiro Tanaka\nReleased under the MIT License.\n\nC++17 / wxWidgets 完全静的リンク・スタンドアロン構成\n対応機種: NanoVNA V2 (S-A-A-2), LiteVNA 62/64, NanoVNA-H / H4\n機能: S11/S21, スミスチャート, SOLT / Keysight互換校正キット / 実測標準 / マルチラインTRL校正, LCRインピーダンス測定 (反射/直列/シャント), TDR・タイムドメインゲーティング, Touchstone/CSV出力, MCPサーバー連携\n\nThird-Party Notice: Uses wxWidgets (wxWindows Library Licence v3.1), MinGW-w64 runtime, LibTIFF, Expat, Tcl regex, libpng, and zlib. This software is based in part on the work of the Independent JPEG Group. See THIRD_PARTY_NOTICES.md or Help -> Reference Manual (Sec. 8.3) for full notices.",
     "NanoLite VNA Suite (VNA & Impedance Analyzer)\nCopyright (c) 2026 Kenichiro Tanaka\nReleased under the MIT License.\n\nStatically linked standalone C++17 / wxWidgets suite.\nSupports NanoVNA V2 (S-A-A-2), LiteVNA 62/64, and NanoVNA-H / H4:\nS11/S21, Smith Chart, SOLT / Keysight Cal Kits / Data-Based Standards / Multiline TRL, LCR Impedance (Reflection/Series/Shunt), TDR & Time Gating, Touchstone/CSV export, and MCP server.\n\nThird-Party Notice: Uses wxWidgets (wxWindows Library Licence v3.1), MinGW-w64 runtime, LibTIFF, Expat, Tcl regex, libpng, and zlib. This software is based in part on the work of the Independent JPEG Group. See THIRD_PARTY_NOTICES.md or Help -> Reference Manual (Sec. 8.3) for full notices."},
    {"校正標準を取得しました", "Calibration standard captured"},
    {"校正データを保存しました", "Calibration saved"},
    {"校正データを読み込みました", "Calibration loaded"},
    {"ファイルを出力しました", "File exported"},
    {"ファイルを読み込みました", "File imported"},
    {"出力する測定データがありません。", "No measurement data available."},
    {"準備完了", "Ready"},
    {"操作ヒント: クリック/ドラッグでマーカー移動、Shift+クリックで追加(最大4点)、右クリックで削除",
     "Tip: Click/drag to move marker, Shift+Click to add (up to 4), Right-click to remove"},
    {"TDR 操作: 緑/赤のゲート端や中央をドラッグしてゲート範囲を直接調整できます",
     "TDR Tip: Drag the gate edges or center band directly to adjust the gate window"},
    {"[GATED]", "[GATED]"},
    {"校正キット / TRL 設定(&K)...", "Cal &Kit / TRL Settings..."},
    {"校正キット / TRL...", "Cal Kit / TRL..."},
    {"校正キット定義・実測標準・TRL校正", "Calibration Kit, Data Standards & TRL Calibration"},
    {"TRL 校正有効", "TRL Cal Ready"},
    {"リファレンスマニュアル(&M)...\tF1", "Reference &Manual...\tF1"},
    {"キャリブレーション解説(&C)...", "&Calibration Guide..."}
}};

}  // namespace

void I18n::setLang(Lang lang) {
    g_lang = lang;
}

Lang I18n::lang() {
    return g_lang;
}

wxString I18n::tr(StrId id) {
    size_t idx = static_cast<size_t>(id);
    if (idx >= kStrings.size()) {
        return wxEmptyString;
    }
    const char* utf8 = (g_lang == Lang::JA) ? kStrings[idx].ja : kStrings[idx].en;
    return wxString::FromUTF8(utf8);
}

}  // namespace vna
