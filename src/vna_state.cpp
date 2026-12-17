#include "vna_state.hpp"
#include "app_version.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace vna {

namespace {

constexpr const char* kStateFormatTag = "NanoLite_VNA_Suite_State";
constexpr int kStateFormatVersion = 1;

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::filesystem::path utf8ToPath(const std::string& utf8) {
    return std::filesystem::u8path(utf8);
}

#ifdef _WIN32
std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string getEnvUtf8(const wchar_t* name) {
    DWORD len = GetEnvironmentVariableW(name, nullptr, 0);
    if (len == 0) return {};
    std::wstring buf(static_cast<size_t>(len), L'\0');
    DWORD got = GetEnvironmentVariableW(name, buf.data(), len);
    if (got == 0) return {};
    buf.resize(static_cast<size_t>(got));
    return wideToUtf8(buf);
}
#endif

const char* vnaFormatIdxToStr(int idx) {
    switch (std::clamp(idx, 0, 6)) {
        case 0: return "log_mag";
        case 1: return "linear_mag";
        case 2: return "phase_deg";
        case 3: return "unwrapped_phase_deg";
        case 4: return "vswr";
        case 5: return "return_loss";
        case 6: return "group_delay_ns";
        default: return "log_mag";
    }
}

int parseVnaFormatIdx(const JsonValue* v, int def) {
    if (!v) return def;
    if (v->isNumber()) return std::clamp(static_cast<int>(v->asInt(def)), 0, 6);
    if (!v->isString()) return def;
    const std::string s = toLowerAscii(v->asString());
    if (s == "log_mag" || s == "logmag") return 0;
    if (s == "linear_mag" || s == "linearmag") return 1;
    if (s == "phase_deg" || s == "phase") return 2;
    if (s == "unwrapped_phase_deg" || s == "unwrapped_phase") return 3;
    if (s == "vswr" || s == "swr") return 4;
    if (s == "return_loss" || s == "returnloss") return 5;
    if (s == "group_delay_ns" || s == "group_delay") return 6;
    return def;
}

const char* viewModeToStr(int idx) {
    switch (std::clamp(idx, 0, 3)) {
        case 0: return "single";
        case 1: return "overlay_active";
        case 2: return "overlay_full";
        case 3: return "split_grid";
        default: return "single";
    }
}

int parseViewModeIdx(const JsonValue* v, int def) {
    if (!v) return def;
    if (v->isNumber()) return std::clamp(static_cast<int>(v->asInt(def)), 0, 3);
    if (!v->isString()) return def;
    const std::string s = toLowerAscii(v->asString());
    if (s == "single") return 0;
    if (s == "overlay_active" || s == "overlay_active_span") return 1;
    if (s == "overlay_full" || s == "overlay_full_span") return 2;
    if (s == "split_grid" || s == "split") return 3;
    return def;
}

const char* impMethodToStr(ImpedanceMethod m) {
    switch (m) {
        case ImpedanceMethod::S11_Reflection: return "s11_reflection";
        case ImpedanceMethod::S21_SeriesThru: return "s21_series_thru";
        case ImpedanceMethod::S21_ShuntThru: return "s21_shunt_thru";
    }
    return "s11_reflection";
}

ImpedanceMethod parseImpMethod(const JsonValue* v, ImpedanceMethod def) {
    if (!v) return def;
    if (v->isNumber()) {
        return static_cast<ImpedanceMethod>(std::clamp(static_cast<int>(v->asInt(0)), 0, 2));
    }
    if (!v->isString()) return def;
    const std::string s = toLowerAscii(v->asString());
    if (s == "s11_reflection" || s == "s11") return ImpedanceMethod::S11_Reflection;
    if (s == "s21_series_thru" || s == "series") return ImpedanceMethod::S21_SeriesThru;
    if (s == "s21_shunt_thru" || s == "shunt") return ImpedanceMethod::S21_ShuntThru;
    return def;
}

const char* impPlotModeToStr(int idx) {
    switch (std::clamp(idx, 0, 3)) {
        case 0: return "z_phase";
        case 1: return "rx";
        case 2: return "ls_q";
        case 3: return "cs_d";
        default: return "z_phase";
    }
}

int parseImpPlotModeIdx(const JsonValue* v, int def) {
    if (!v) return def;
    if (v->isNumber()) return std::clamp(static_cast<int>(v->asInt(def)), 0, 3);
    if (!v->isString()) return def;
    const std::string s = toLowerAscii(v->asString());
    if (s == "z_phase") return 0;
    if (s == "rx") return 1;
    if (s == "ls_q") return 2;
    if (s == "cs_d") return 3;
    return def;
}

const char* tdrWinToStr(int idx) {
    switch (std::clamp(idx, 0, 2)) {
        case 0: return "rectangular";
        case 1: return "hann";
        case 2: return "blackman";
        default: return "hann";
    }
}

int parseTdrWinIdx(const JsonValue* v, int def) {
    if (!v) return def;
    if (v->isNumber()) return std::clamp(static_cast<int>(v->asInt(def)), 0, 2);
    if (!v->isString()) return def;
    const std::string s = toLowerAscii(v->asString());
    if (s == "rectangular" || s == "rect") return 0;
    if (s == "hann" || s == "hanning") return 1;
    if (s == "blackman") return 2;
    return def;
}

const char* tdrModeToStr(int idx) {
    switch (std::clamp(idx, 0, 2)) {
        case 0: return "impulse";
        case 1: return "step";
        case 2: return "bandpass";
        default: return "impulse";
    }
}

int parseTdrModeIdx(const JsonValue* v, int def) {
    if (!v) return def;
    if (v->isNumber()) return std::clamp(static_cast<int>(v->asInt(def)), 0, 2);
    if (!v->isString()) return def;
    const std::string s = toLowerAscii(v->asString());
    if (s == "impulse") return 0;
    if (s == "step") return 1;
    if (s == "bandpass" || s == "bandpass_env") return 2;
    return def;
}

JsonValue yRangeToJson(const YRangeState& r) {
    JsonValue o = JsonValue::makeObject();
    o.set("auto_scale", r.autoScale);
    o.set("min", std::isfinite(r.minVal) ? r.minVal : -80.0);
    o.set("max", std::isfinite(r.maxVal) ? r.maxVal : 10.0);
    o.set("initialized", r.initialized);
    return o;
}

void yRangeFromJson(const JsonValue* v, YRangeState& r) {
    if (!v || !v->isObject()) return;
    if (const auto* a = v->find("auto_scale"); a && a->isBool()) r.autoScale = a->asBool(r.autoScale);
    double mn = r.minVal;
    double mx = r.maxVal;
    if (const auto* p = v->find("min"); p && p->isNumber() && std::isfinite(p->asDouble())) {
        mn = p->asDouble();
    }
    if (const auto* p = v->find("max"); p && p->isNumber() && std::isfinite(p->asDouble())) {
        mx = p->asDouble();
    }
    if (mx > mn) {
        r.minVal = mn;
        r.maxVal = mx;
    } else {
        r.autoScale = true;
    }
    if (const auto* ini = v->find("initialized"); ini && ini->isBool()) {
        r.initialized = ini->asBool(r.initialized);
    }
}

JsonValue markerSetToJson(const MarkerSetState& ms) {
    JsonValue o = JsonValue::makeObject();
    o.set("active_idx", std::clamp(ms.activeIdx, 0, 3));
    JsonValue arr = JsonValue::makeArray();
    for (const auto& m : ms.items) {
        JsonValue item = JsonValue::makeObject();
        item.set("active", m.active);
        item.set("x", std::isfinite(m.x) ? m.x : 0.0);
        arr.push(std::move(item));
    }
    o.set("items", std::move(arr));
    return o;
}

void markerSetFromJson(const JsonValue* v, MarkerSetState& ms) {
    if (!v || !v->isObject()) return;
    if (const auto* a = v->find("active_idx"); a && a->isNumber()) {
        ms.activeIdx = std::clamp(static_cast<int>(a->asInt(0)), 0, 3);
    }
    if (const auto* arr = v->find("items"); arr && arr->isArray()) {
        const auto& vec = arr->asArray();
        for (size_t i = 0; i < std::min<size_t>(vec.size(), ms.items.size()); ++i) {
            if (!vec[i].isObject()) continue;
            if (const auto* act = vec[i].find("active"); act && act->isBool()) {
                ms.items[i].active = act->asBool(false);
            }
            if (const auto* xv = vec[i].find("x"); xv && xv->isNumber() && std::isfinite(xv->asDouble())) {
                ms.items[i].x = xv->asDouble();
            }
        }
    }
}

JsonValue timeGateToJson(const TimeGateConfig& g) {
    JsonValue o = JsonValue::makeObject();
    o.set("enabled", g.enabled);
    o.set("mode", g.mode == GateMode::Notch ? "notch" : "bandpass");
    const char* shapeStr = "normal";
    switch (g.shape) {
        case GateShape::Minimum: shapeStr = "minimum"; break;
        case GateShape::Normal: shapeStr = "normal"; break;
        case GateShape::Wide: shapeStr = "wide"; break;
        case GateShape::Maximum: shapeStr = "maximum"; break;
    }
    o.set("shape", shapeStr);
    const char* targetStr = "s11";
    switch (g.target) {
        case GateTarget::S11: targetStr = "s11"; break;
        case GateTarget::S21: targetStr = "s21"; break;
        case GateTarget::Both: targetStr = "both"; break;
    }
    o.set("target", targetStr);
    o.set("unit", g.unit == GateUnit::TimeNs ? "time_ns" : "distance_m");
    o.set("start_value", std::isfinite(g.startValue) ? g.startValue : 0.0);
    o.set("stop_value", std::isfinite(g.stopValue) ? g.stopValue : 2.0);
    o.set("velocity_factor", std::clamp(std::isfinite(g.velocityFactor) ? g.velocityFactor : 0.66, 0.05, 1.0));
    o.set("edge_renormalize", g.edgeRenormalize);
    return o;
}

void timeGateFromJson(const JsonValue* v, TimeGateConfig& g) {
    if (!v || !v->isObject()) return;
    if (const auto* p = v->find("enabled"); p && p->isBool()) g.enabled = p->asBool(false);
    if (const auto* p = v->find("mode"); p && p->isString()) {
        g.mode = (toLowerAscii(p->asString()) == "notch") ? GateMode::Notch : GateMode::Bandpass;
    }
    if (const auto* p = v->find("shape"); p && p->isString()) {
        const std::string s = toLowerAscii(p->asString());
        if (s == "minimum" || s == "min") g.shape = GateShape::Minimum;
        else if (s == "wide") g.shape = GateShape::Wide;
        else if (s == "maximum" || s == "max") g.shape = GateShape::Maximum;
        else g.shape = GateShape::Normal;
    }
    if (const auto* p = v->find("target"); p && p->isString()) {
        const std::string s = toLowerAscii(p->asString());
        if (s == "s21") g.target = GateTarget::S21;
        else if (s == "both") g.target = GateTarget::Both;
        else g.target = GateTarget::S11;
    }
    if (const auto* p = v->find("unit"); p && p->isString()) {
        const std::string s = toLowerAscii(p->asString());
        g.unit = (s == "time_ns" || s == "ns") ? GateUnit::TimeNs : GateUnit::DistanceM;
    }
    if (const auto* p = v->find("start_value"); p && p->isNumber() && std::isfinite(p->asDouble())) {
        g.startValue = p->asDouble();
    }
    if (const auto* p = v->find("stop_value"); p && p->isNumber() && std::isfinite(p->asDouble())) {
        g.stopValue = p->asDouble();
    }
    if (const auto* p = v->find("velocity_factor"); p && p->isNumber() && std::isfinite(p->asDouble())) {
        g.velocityFactor = std::clamp(p->asDouble(), 0.05, 1.0);
    }
    if (const auto* p = v->find("edge_renormalize"); p && p->isBool()) {
        g.edgeRenormalize = p->asBool(true);
    }
}

bool writeTextFileAtomic(const std::filesystem::path& dstPath, const std::string& content, std::string& err) {
    std::error_code ec;
    if (dstPath.has_parent_path()) {
        std::filesystem::create_directories(dstPath.parent_path(), ec);
        if (ec) {
            err = "Failed to create directory for state file: " + ec.message();
            return false;
        }
    }

    std::filesystem::path tmpPath = dstPath;
    tmpPath += ".tmp";

    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs) {
            err = "Failed to open temporary state file for writing.";
            return false;
        }
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        ofs.flush();
        if (!ofs.good()) {
            ofs.close();
            std::filesystem::remove(tmpPath, ec);
            err = "Failed while writing temporary state file.";
            return false;
        }
    }

#ifdef _WIN32
    if (!MoveFileExW(tmpPath.c_str(), dstPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DWORD winErr = GetLastError();
        std::filesystem::remove(tmpPath, ec);
        err = "Failed to replace state file (Win32 error " + std::to_string(winErr) + ").";
        return false;
    }
#else
    std::filesystem::rename(tmpPath, dstPath, ec);
    if (ec) {
        std::filesystem::remove(tmpPath, ec);
        err = "Failed to rename temporary state file: " + ec.message();
        return false;
    }
#endif
    return true;
}

}  // namespace

void ChannelSetupState::initDefaults(int zeroBasedChIdx) {
    hasSettings = true;
    hasCalibration = false;
    startMHz = 1.0;
    stopMHz = 150.0;
    points = 201;
    averages = 1;
    ifbwHz = 0;
    sweepSpacing = SweepSpacing::Linear;
    z0Ohm = 50.0;
    sweepEnabled = (zeroBasedChIdx < 2);

    vnaFormatIdx = 0;
    vnaLogX = false;
    showS11 = true;
    showS21 = true;
    showRef = true;
    showUngated = true;
    vnaYRanges = {{
        {true, -80.0, 10.0, false},
        {true, 0.0, 1.2, false},
        {true, -180.0, 180.0, false},
        {true, -360.0, 360.0, false},
        {true, 1.0, 10.0, false},
        {true, 0.0, 80.0, false},
        {true, -50.0, 50.0, false},
    }};

    impMethod = ImpedanceMethod::S11_Reflection;
    impModelIdx = 0;
    impPlotModeIdx = 0;
    impLogX = true;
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

    tdrWinIdx = 1;
    tdrModeIdx = 0;
    tdrYRange = {true, -1.0, 1.0, false};
    gateCfg = TimeGateConfig{};

    vnaMarkers = MarkerSetState{};
    impMarkers = MarkerSetState{};
    tdrMarkers = MarkerSetState{};
    calData = CalibrationData{};
}

void ChannelSetupState::copyCoreFrom(const VnaChannelCore& core, bool includeCalibration) {
    startMHz = core.startMHz;
    stopMHz = core.stopMHz;
    points = core.points;
    averages = core.averages;
    ifbwHz = core.ifbwHz;
    sweepSpacing = core.sweepSpacing;
    z0Ohm = core.z0Ohm;
    sweepEnabled = core.sweepEnabled;
    gateCfg = core.gateCfg;
    impMethod = core.impMethod;
    hasCalibration = includeCalibration;
    if (includeCalibration) {
        calData = core.calData;
    } else {
        calData = CalibrationData{};
    }
}

void ChannelSetupState::applyCoreTo(VnaChannelCore& core, bool applySettings, bool applyCalibration) const {
    if (applySettings) {
        core.startMHz = startMHz;
        core.stopMHz = stopMHz;
        core.points = points;
        core.averages = averages;
        core.ifbwHz = ifbwHz;
        core.sweepSpacing = sweepSpacing;
        core.z0Ohm = z0Ohm;
        core.sweepEnabled = sweepEnabled;
        core.gateCfg = gateCfg;
        core.impMethod = impMethod;
    }
    if (applyCalibration) {
        core.calData = calData;
        if (!applySettings && std::isfinite(z0Ohm) && z0Ohm > 0.0) {
            core.z0Ohm = z0Ohm;
        }
    }
    core.recompute();
}

AppSetupState AppSetupState::makeDefault() {
    AppSetupState st;
    st.version = kStateFormatVersion;
    st.scope = StateScope::Full;
    st.hasGlobalSettings = true;
    st.language = "ja";
    st.activeChannel = 0;
    st.altSweepEnabled = false;
    st.multiChViewMode = 0;
    st.autoRestoreSession = true;
    st.lastPort.clear();
    st.window = WindowLayoutState{};
    for (int i = 0; i < kMaxChannels; ++i) {
        st.channels[static_cast<size_t>(i)].initDefaults(i);
    }
    return st;
}

std::string stateScopeToString(StateScope scope) {
    switch (scope) {
        case StateScope::Full: return "full";
        case StateScope::CalibrationOnly: return "calibration_only";
        case StateScope::SettingsOnly: return "settings_only";
    }
    return "full";
}

bool parseStateScope(const std::string& text, StateScope& outScope) {
    const std::string s = toLowerAscii(text);
    if (s == "full" || s == "all" || s == "state_and_cal") {
        outScope = StateScope::Full;
        return true;
    }
    if (s == "calibration_only" || s == "cal_only" || s == "calibration") {
        outScope = StateScope::CalibrationOnly;
        return true;
    }
    if (s == "settings_only" || s == "setup_only" || s == "settings") {
        outScope = StateScope::SettingsOnly;
        return true;
    }
    return false;
}

bool parseStateLoadMode(const std::string& text, StateLoadMode& outMode) {
    const std::string s = toLowerAscii(text);
    if (s == "auto" || s.empty()) {
        outMode = StateLoadMode::Auto;
        return true;
    }
    if (s == "full" || s == "all") {
        outMode = StateLoadMode::Full;
        return true;
    }
    if (s == "calibration_only" || s == "cal_only" || s == "calibration") {
        outMode = StateLoadMode::CalibrationOnly;
        return true;
    }
    if (s == "settings_only" || s == "setup_only" || s == "settings") {
        outMode = StateLoadMode::SettingsOnly;
        return true;
    }
    return false;
}

bool resolveStateLoadActions(
    StateScope fileScope,
    StateLoadMode requestedMode,
    bool& outApplySettings,
    bool& outApplyCalibration,
    std::string& err) {
    outApplySettings = false;
    outApplyCalibration = false;
    switch (requestedMode) {
        case StateLoadMode::Auto:
            outApplySettings = (fileScope == StateScope::Full || fileScope == StateScope::SettingsOnly);
            outApplyCalibration = (fileScope == StateScope::Full || fileScope == StateScope::CalibrationOnly);
            return true;
        case StateLoadMode::Full:
            if (fileScope != StateScope::Full) {
                err = (fileScope == StateScope::CalibrationOnly)
                          ? "State file contains calibration data only (no sweep/display settings)."
                          : "State file contains settings only (no calibration data).";
                return false;
            }
            outApplySettings = true;
            outApplyCalibration = true;
            return true;
        case StateLoadMode::CalibrationOnly:
            if (fileScope == StateScope::SettingsOnly) {
                err = "State file does not contain calibration data.";
                return false;
            }
            outApplySettings = false;
            outApplyCalibration = true;
            return true;
        case StateLoadMode::SettingsOnly:
            if (fileScope == StateScope::CalibrationOnly) {
                err = "State file contains calibration data only (no sweep/display settings).";
                return false;
            }
            outApplySettings = true;
            outApplyCalibration = false;
            return true;
    }
    err = "Unsupported state load mode.";
    return false;
}

JsonValue appSetupStateToJson(
    const AppSetupState& state,
    StateScope scope,
    bool includeWindowGeometry) {
    const bool writeSettings = (scope == StateScope::Full || scope == StateScope::SettingsOnly);
    const bool writeCal = (scope == StateScope::Full || scope == StateScope::CalibrationOnly);

    JsonValue root = JsonValue::makeObject();
    root.set("format", kStateFormatTag);
    root.set("version", kStateFormatVersion);
    root.set("app_version", kAppVersionDisplay);
    root.set("scope", stateScopeToString(scope));
    root.set("includes_calibration", writeCal);

    if (writeSettings) {
        JsonValue glob = JsonValue::makeObject();
        glob.set("language", (toLowerAscii(state.language) == "en") ? "en" : "ja");
        glob.set("active_channel", std::clamp(state.activeChannel, 0, kMaxChannels - 1) + 1);
        glob.set("alt_sweep_enabled", state.altSweepEnabled);
        glob.set("multi_ch_view_mode", viewModeToStr(state.multiChViewMode));
        glob.set("auto_restore_session", state.autoRestoreSession);
        if (includeWindowGeometry) {
            if (!state.lastPort.empty()) {
                glob.set("last_port", state.lastPort);
            }
            if (state.window.valid) {
                JsonValue win = JsonValue::makeObject();
                win.set("width", std::max(640, state.window.width));
                win.set("height", std::max(480, state.window.height));
                win.set("maximized", state.window.maximized);
                win.set("vna_sash_pos", std::max(220, state.window.vnaSashPos));
                glob.set("window", std::move(win));
            }
        }
        root.set("global", std::move(glob));
    }

    JsonValue chArr = JsonValue::makeArray();
    for (int i = 0; i < kMaxChannels; ++i) {
        const ChannelSetupState& ch = state.channels[static_cast<size_t>(i)];
        JsonValue co = JsonValue::makeObject();
        co.set("channel", i + 1);
        co.set("z0_ohm", (std::isfinite(ch.z0Ohm) && ch.z0Ohm > 0.0) ? ch.z0Ohm : 50.0);

        if (writeSettings) {
            co.set("start_mhz", (std::isfinite(ch.startMHz) && ch.startMHz > 0.0) ? ch.startMHz : 1.0);
            co.set("stop_mhz", (std::isfinite(ch.stopMHz) && ch.stopMHz > ch.startMHz) ? ch.stopMHz : (ch.startMHz + 1.0));
            co.set("points", std::clamp(ch.points, 2, 4001));
            co.set("averages", std::clamp(ch.averages, 1, 100));
            co.set("ifbw_hz", std::max(0, ch.ifbwHz));
            co.set("sweep_spacing", ch.sweepSpacing == SweepSpacing::Log ? "log" : "linear");
            co.set("sweep_enabled", ch.sweepEnabled);

            co.set("vna_format", vnaFormatIdxToStr(ch.vnaFormatIdx));
            co.set("vna_log_x", ch.vnaLogX);
            co.set("show_s11", ch.showS11);
            co.set("show_s21", ch.showS21);
            co.set("show_ref", ch.showRef);
            co.set("show_ungated", ch.showUngated);

            JsonValue vnaY = JsonValue::makeArray();
            for (const auto& r : ch.vnaYRanges) vnaY.push(yRangeToJson(r));
            co.set("vna_y_ranges", std::move(vnaY));

            co.set("imp_method", impMethodToStr(ch.impMethod));
            co.set("imp_model", ch.impModelIdx == 1 ? "parallel" : "series");
            co.set("imp_plot_mode", impPlotModeToStr(ch.impPlotModeIdx));
            co.set("imp_log_x", ch.impLogX);

            JsonValue impY1 = JsonValue::makeArray();
            for (const auto& r : ch.impY1Ranges) impY1.push(yRangeToJson(r));
            co.set("imp_y1_ranges", std::move(impY1));

            JsonValue impY2 = JsonValue::makeArray();
            for (const auto& r : ch.impY2Ranges) impY2.push(yRangeToJson(r));
            co.set("imp_y2_ranges", std::move(impY2));

            co.set("tdr_window", tdrWinToStr(ch.tdrWinIdx));
            co.set("tdr_mode", tdrModeToStr(ch.tdrModeIdx));
            co.set("tdr_y_range", yRangeToJson(ch.tdrYRange));
            co.set("time_gate", timeGateToJson(ch.gateCfg));

            co.set("vna_markers", markerSetToJson(ch.vnaMarkers));
            co.set("imp_markers", markerSetToJson(ch.impMarkers));
            co.set("tdr_markers", markerSetToJson(ch.tdrMarkers));
        }

        if (writeCal) {
            co.set("calibration", ch.calData.toJson());
        }

        chArr.push(std::move(co));
    }
    root.set("channels", std::move(chArr));
    return root;
}

bool appSetupStateFromJson(
    const JsonValue& j,
    const std::string& baseDirUtf8,
    AppSetupState& outState,
    std::string& err) {
    if (!j.isObject()) {
        err = "State JSON root must be an object.";
        return false;
    }

    const JsonValue* fmt = j.find("format");
    if (!fmt || !fmt->isString() || fmt->asString() != kStateFormatTag) {
        err = "Unsupported or invalid state file format.";
        return false;
    }

    AppSetupState tmp = AppSetupState::makeDefault();
    if (const auto* ver = j.find("version"); ver && ver->isNumber()) {
        int v = static_cast<int>(ver->asInt(1));
        if (v < 1 || v > kStateFormatVersion) {
            err = "Unsupported state file version: " + std::to_string(v);
            return false;
        }
        tmp.version = v;
    }

    if (const auto* sc = j.find("scope"); sc && sc->isString()) {
        if (!parseStateScope(sc->asString(), tmp.scope)) {
            err = "Invalid state scope: " + sc->asString();
            return false;
        }
    } else if (const auto* ic = j.find("includes_calibration"); ic && ic->isBool()) {
        tmp.scope = ic->asBool(true) ? StateScope::Full : StateScope::SettingsOnly;
    }

    const bool expectSettings = (tmp.scope == StateScope::Full || tmp.scope == StateScope::SettingsOnly);
    const bool expectCal = (tmp.scope == StateScope::Full || tmp.scope == StateScope::CalibrationOnly);
    tmp.hasGlobalSettings = expectSettings;

    if (const auto* glob = j.find("global"); glob && glob->isObject()) {
        if (const auto* p = glob->find("language"); p && p->isString()) {
            tmp.language = (toLowerAscii(p->asString()) == "en") ? "en" : "ja";
        }
        if (const auto* p = glob->find("active_channel"); p && p->isNumber()) {
            tmp.activeChannel = std::clamp(static_cast<int>(p->asInt(1)) - 1, 0, kMaxChannels - 1);
        }
        if (const auto* p = glob->find("alt_sweep_enabled"); p && p->isBool()) {
            tmp.altSweepEnabled = p->asBool(false);
        }
        tmp.multiChViewMode = parseViewModeIdx(glob->find("multi_ch_view_mode"), 0);
        if (const auto* p = glob->find("auto_restore_session"); p && p->isBool()) {
            tmp.autoRestoreSession = p->asBool(true);
        }
        if (const auto* p = glob->find("last_port"); p && p->isString()) {
            tmp.lastPort = p->asString();
        }
        if (const auto* win = glob->find("window"); win && win->isObject()) {
            tmp.window.valid = true;
            if (const auto* p = win->find("width"); p && p->isNumber()) {
                tmp.window.width = std::clamp(static_cast<int>(p->asInt(1340)), 640, 7680);
            }
            if (const auto* p = win->find("height"); p && p->isNumber()) {
                tmp.window.height = std::clamp(static_cast<int>(p->asInt(860)), 480, 4320);
            }
            if (const auto* p = win->find("maximized"); p && p->isBool()) {
                tmp.window.maximized = p->asBool(false);
            }
            if (const auto* p = win->find("vna_sash_pos"); p && p->isNumber()) {
                tmp.window.vnaSashPos = std::clamp(static_cast<int>(p->asInt(540)), 220, 4000);
            }
        }
    }

    const JsonValue* chArr = j.find("channels");
    if (!chArr || !chArr->isArray() || chArr->asArray().empty()) {
        err = "State file is missing 'channels' array.";
        return false;
    }

    for (size_t idx = 0; idx < chArr->asArray().size(); ++idx) {
        const JsonValue& co = chArr->asArray()[idx];
        if (!co.isObject()) continue;

        int chIdx = static_cast<int>(idx);
        if (const auto* num = co.find("channel"); num && num->isNumber()) {
            int parsed = static_cast<int>(num->asInt(chIdx + 1)) - 1;
            if (parsed < 0 || parsed >= kMaxChannels) continue;
            chIdx = parsed;
        }
        if (chIdx < 0 || chIdx >= kMaxChannels) continue;

        ChannelSetupState& ch = tmp.channels[static_cast<size_t>(chIdx)];
        ch.hasSettings = expectSettings;
        ch.hasCalibration = expectCal;

        if (const auto* p = co.find("z0_ohm"); p && p->isNumber() && std::isfinite(p->asDouble()) && p->asDouble() > 0.0) {
            ch.z0Ohm = std::clamp(p->asDouble(), 0.1, 1e6);
        }

        if (expectSettings) {
            double sMHz = ch.startMHz;
            double eMHz = ch.stopMHz;
            if (const auto* p = co.find("start_mhz"); p && p->isNumber() && std::isfinite(p->asDouble()) && p->asDouble() > 0.0) {
                sMHz = std::clamp(p->asDouble(), 1e-4, 1e6);
            }
            if (const auto* p = co.find("stop_mhz"); p && p->isNumber() && std::isfinite(p->asDouble()) && p->asDouble() > sMHz) {
                eMHz = std::clamp(p->asDouble(), sMHz + 1e-4, 1e6);
            } else if (eMHz <= sMHz) {
                eMHz = sMHz + 1.0;
            }
            ch.startMHz = sMHz;
            ch.stopMHz = eMHz;

            if (const auto* p = co.find("points"); p && p->isNumber()) {
                ch.points = std::clamp(static_cast<int>(p->asInt(201)), 2, 4001);
            }
            if (const auto* p = co.find("averages"); p && p->isNumber()) {
                ch.averages = std::clamp(static_cast<int>(p->asInt(1)), 1, 100);
            }
            if (const auto* p = co.find("ifbw_hz"); p && p->isNumber()) {
                ch.ifbwHz = std::clamp(static_cast<int>(p->asInt(0)), 0, 100000);
            }
            if (const auto* p = co.find("sweep_spacing"); p && p->isString()) {
                const std::string sp = toLowerAscii(p->asString());
                ch.sweepSpacing = (sp == "log" || sp == "pseudo_log" || sp == "logarithmic")
                                      ? SweepSpacing::Log
                                      : SweepSpacing::Linear;
            }
            if (const auto* p = co.find("sweep_enabled"); p && p->isBool()) {
                ch.sweepEnabled = p->asBool(ch.sweepEnabled);
            }

            ch.vnaFormatIdx = parseVnaFormatIdx(co.find("vna_format"), ch.vnaFormatIdx);
            if (const auto* p = co.find("vna_log_x"); p && p->isBool()) ch.vnaLogX = p->asBool(false);
            if (const auto* p = co.find("show_s11"); p && p->isBool()) ch.showS11 = p->asBool(true);
            if (const auto* p = co.find("show_s21"); p && p->isBool()) ch.showS21 = p->asBool(true);
            if (const auto* p = co.find("show_ref"); p && p->isBool()) ch.showRef = p->asBool(true);
            if (const auto* p = co.find("show_ungated"); p && p->isBool()) ch.showUngated = p->asBool(true);

            if (const auto* arr = co.find("vna_y_ranges"); arr && arr->isArray()) {
                for (size_t k = 0; k < std::min(arr->asArray().size(), ch.vnaYRanges.size()); ++k) {
                    yRangeFromJson(&arr->asArray()[k], ch.vnaYRanges[k]);
                }
            }

            ch.impMethod = parseImpMethod(co.find("imp_method"), ch.impMethod);
            if (const auto* p = co.find("imp_model"); p && p->isString()) {
                ch.impModelIdx = (toLowerAscii(p->asString()) == "parallel") ? 1 : 0;
            } else if (p && p->isNumber()) {
                ch.impModelIdx = std::clamp(static_cast<int>(p->asInt(0)), 0, 1);
            }
            ch.impPlotModeIdx = parseImpPlotModeIdx(co.find("imp_plot_mode"), ch.impPlotModeIdx);
            if (const auto* p = co.find("imp_log_x"); p && p->isBool()) ch.impLogX = p->asBool(true);

            if (const auto* arr = co.find("imp_y1_ranges"); arr && arr->isArray()) {
                for (size_t k = 0; k < std::min(arr->asArray().size(), ch.impY1Ranges.size()); ++k) {
                    yRangeFromJson(&arr->asArray()[k], ch.impY1Ranges[k]);
                }
            }
            if (const auto* arr = co.find("imp_y2_ranges"); arr && arr->isArray()) {
                for (size_t k = 0; k < std::min(arr->asArray().size(), ch.impY2Ranges.size()); ++k) {
                    yRangeFromJson(&arr->asArray()[k], ch.impY2Ranges[k]);
                }
            }

            ch.tdrWinIdx = parseTdrWinIdx(co.find("tdr_window"), ch.tdrWinIdx);
            ch.tdrModeIdx = parseTdrModeIdx(co.find("tdr_mode"), ch.tdrModeIdx);
            yRangeFromJson(co.find("tdr_y_range"), ch.tdrYRange);
            timeGateFromJson(co.find("time_gate"), ch.gateCfg);

            markerSetFromJson(co.find("vna_markers"), ch.vnaMarkers);
            markerSetFromJson(co.find("imp_markers"), ch.impMarkers);
            markerSetFromJson(co.find("tdr_markers"), ch.tdrMarkers);
        }

        if (expectCal) {
            if (const auto* calObj = co.find("calibration"); calObj && calObj->isObject()) {
                std::string calErr;
                if (!ch.calData.fromJson(*calObj, baseDirUtf8, calErr)) {
                    err = "Ch" + std::to_string(chIdx + 1) + " calibration error: " + calErr;
                    return false;
                }
            } else {
                ch.calData = CalibrationData{};
            }
        }
    }

    outState = std::move(tmp);
    return true;
}

bool saveAppSetupState(
    const std::string& utf8Path,
    const AppSetupState& state,
    StateScope scope,
    std::string& err,
    bool includeWindowGeometry) {
    if (utf8Path.empty()) {
        err = "State file path is empty.";
        return false;
    }
    const JsonValue doc = appSetupStateToJson(state, scope, includeWindowGeometry);
    const std::string text = serializeJsonPretty(doc, 2);
    return writeTextFileAtomic(utf8ToPath(utf8Path), text, err);
}

bool loadAppSetupState(
    const std::string& utf8Path,
    AppSetupState& outState,
    std::string& err) {
    const std::filesystem::path p = utf8ToPath(utf8Path);
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) {
        err = "Failed to open state file: " + utf8Path;
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (!ifs.good() && !ifs.eof()) {
        err = "Failed to read state file: " + utf8Path;
        return false;
    }

    JsonValue doc;
    if (!parseJson(oss.str(), doc, err)) {
        return false;
    }
    const std::string baseDirUtf8 = p.has_parent_path() ? p.parent_path().u8string() : std::string();
    return appSetupStateFromJson(doc, baseDirUtf8, outState, err);
}

std::string defaultAppStateDirUtf8() {
#ifdef _WIN32
    std::string base = getEnvUtf8(L"APPDATA");
    if (base.empty()) {
        base = getEnvUtf8(L"LOCALAPPDATA");
    }
    if (!base.empty()) {
        return (utf8ToPath(base) / "NanoLiteVNA").u8string();
    }
#endif
    return "NanoLiteVNA_state";
}

std::string defaultLastSessionPathUtf8() {
    return (utf8ToPath(defaultAppStateDirUtf8()) / "last_state.vnas.json").u8string();
}

std::string defaultQuickSlotPathUtf8(int slotOneBased) {
    int s = std::clamp(slotOneBased, 1, kQuickStateSlots);
    return (utf8ToPath(defaultAppStateDirUtf8()) / ("slot_" + std::to_string(s) + ".vnas.json")).u8string();
}

std::string summarizeStateFileBrief(const std::string& utf8Path) {
    std::error_code ec;
    const std::filesystem::path p = utf8ToPath(utf8Path);
    if (!std::filesystem::exists(p, ec) || ec) {
        return {};
    }
    AppSetupState st;
    std::string err;
    if (!loadAppSetupState(utf8Path, st, err)) {
        return {};
    }
    int calCount = 0;
    for (const auto& ch : st.channels) {
        if (ch.calData.canApply1Port() || ch.calData.canApply2Port() || ch.calData.canApplyTrl()) {
            ++calCount;
        }
    }
    const int act = std::clamp(st.activeChannel, 0, kMaxChannels - 1);
    const auto& ac = st.channels[static_cast<size_t>(act)];
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    if (st.scope == StateScope::CalibrationOnly) {
        oss << "CalOnly (Cal:" << calCount << "Ch)";
    } else {
        oss << "Ch" << (act + 1) << " " << ac.startMHz << "-" << ac.stopMHz << " MHz";
        if (ac.sweepSpacing == SweepSpacing::Log) {
            oss << " Log";
        }
        if (calCount > 0) {
            oss << ", Cal:" << calCount << "Ch";
        }
    }
    return oss.str();
}

}  // namespace vna
