#pragma once

#include "json_mini.hpp"
#include "vna_channel.hpp"
#include "vna_math.hpp"

#include <array>
#include <string>

namespace vna {

constexpr int kQuickStateSlots = 4;

enum class StateScope {
    Full = 0,             // All 4-channel settings + all 4-channel calibrated states
    CalibrationOnly = 1,  // All 4-channel calibrated states (SOLT/CalKit/TRL/PortExt/Z0) only
    SettingsOnly = 2      // All 4-channel sweep/display/gate settings without calibration data
};

enum class StateLoadMode {
    Auto = 0,             // Follow the file's own scope
    Full = 1,             // Require and apply both settings and calibration
    CalibrationOnly = 2,  // Extract and apply calibration states only
    SettingsOnly = 3      // Extract and apply settings only (preserve existing calibration)
};

struct YRangeState {
    bool autoScale = true;
    double minVal = -80.0;
    double maxVal = 10.0;
    bool initialized = false;
};

struct MarkerItemState {
    bool active = false;
    double x = 0.0;
};

struct MarkerSetState {
    std::array<MarkerItemState, 4> items{};
    int activeIdx = 0;
};

struct WindowLayoutState {
    bool valid = false;
    int width = 1340;
    int height = 860;
    bool maximized = false;
    int vnaSashPos = 540;
};

struct ChannelSetupState {
    bool hasSettings = true;
    bool hasCalibration = false;

    // Stimulus / Core
    double startMHz = 1.0;
    double stopMHz = 150.0;
    int points = 201;
    int averages = 1;
    int ifbwHz = 0;
    SweepSpacing sweepSpacing = SweepSpacing::Linear;
    double z0Ohm = 50.0;
    bool sweepEnabled = false;

    // VNA Display
    int vnaFormatIdx = 0;
    bool vnaLogX = false;
    bool showS11 = true;
    bool showS21 = true;
    bool showRef = true;
    bool showUngated = true;
    std::array<YRangeState, 7> vnaYRanges{};

    // Impedance (LCR)
    ImpedanceMethod impMethod = ImpedanceMethod::S11_Reflection;
    int impModelIdx = 0;
    int impPlotModeIdx = 0;
    bool impLogX = true;
    std::array<YRangeState, 4> impY1Ranges{};
    std::array<YRangeState, 4> impY2Ranges{};

    // TDR & Time Domain Gating
    int tdrWinIdx = 1;
    int tdrModeIdx = 0;
    YRangeState tdrYRange{true, -1.0, 1.0, false};
    TimeGateConfig gateCfg;

    // Markers
    MarkerSetState vnaMarkers;
    MarkerSetState impMarkers;
    MarkerSetState tdrMarkers;

    // Calibration state (SOLT + Thru S11 + CalKit + Port Ext + TRL)
    CalibrationData calData;

    void initDefaults(int zeroBasedChIdx);
    void copyCoreFrom(const VnaChannelCore& core, bool includeCalibration);
    void applyCoreTo(VnaChannelCore& core, bool applySettings, bool applyCalibration) const;
};

struct AppSetupState {
    int version = 1;
    StateScope scope = StateScope::Full;
    bool hasGlobalSettings = true;

    std::string language = "ja";
    int activeChannel = 0;
    bool altSweepEnabled = false;
    int multiChViewMode = 0;
    bool autoRestoreSession = true;
    std::string lastPort;
    WindowLayoutState window;

    std::array<ChannelSetupState, kMaxChannels> channels{};

    static AppSetupState makeDefault();
};

std::string stateScopeToString(StateScope scope);
bool parseStateScope(const std::string& text, StateScope& outScope);
bool parseStateLoadMode(const std::string& text, StateLoadMode& outMode);

bool resolveStateLoadActions(
    StateScope fileScope,
    StateLoadMode requestedMode,
    bool& outApplySettings,
    bool& outApplyCalibration,
    std::string& err);

JsonValue appSetupStateToJson(
    const AppSetupState& state,
    StateScope scope,
    bool includeWindowGeometry = false);

bool appSetupStateFromJson(
    const JsonValue& j,
    const std::string& baseDirUtf8,
    AppSetupState& outState,
    std::string& err);

bool saveAppSetupState(
    const std::string& utf8Path,
    const AppSetupState& state,
    StateScope scope,
    std::string& err,
    bool includeWindowGeometry = false);

bool loadAppSetupState(
    const std::string& utf8Path,
    AppSetupState& outState,
    std::string& err);

std::string defaultAppStateDirUtf8();
std::string defaultLastSessionPathUtf8();
std::string defaultQuickSlotPathUtf8(int slotOneBased);

// Returns a short summary for Quick State Slots menu (empty string if slot file does not exist or is invalid).
std::string summarizeStateFileBrief(const std::string& utf8Path);

}  // namespace vna
