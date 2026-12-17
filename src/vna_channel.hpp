#pragma once

#include "vna_math.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace vna {

constexpr int kMaxChannels = 4;

inline std::string channelShortName(int zeroBasedIdx) {
    int ch = std::clamp(zeroBasedIdx, 0, kMaxChannels - 1) + 1;
    return "Ch" + std::to_string(ch);
}

struct VnaChannelCore {
    double startMHz = 1.0;
    double stopMHz = 150.0;
    int points = 201;
    int averages = 1;
    int ifbwHz = 0;  // 0 = Auto (device default)
    SweepSpacing sweepSpacing = SweepSpacing::Linear;
    double z0Ohm = 50.0;
    bool sweepEnabled = false;  // Included in Alternate Sweep rotation

    SweepData currentSweep;
    SweepData refSweep;
    bool hasRef = false;
    CalibrationData calData;
    TimeGateConfig gateCfg;
    ImpedanceMethod impMethod = ImpedanceMethod::S11_Reflection;

    bool hasEffectiveCalibration() const {
        return calData.enabled &&
               (calData.canApply1Port() || calData.canApply2Port() || calData.canApplyTrl());
    }

    void recompute() {
        if (!currentSweep.empty()) {
            calData.apply(currentSweep, z0Ohm);
            applyTimeDomainGate(currentSweep, gateCfg);
        }
    }

    void resetToDefault(int defaultPoints = 201, bool defaultSweepEnabled = false) {
        startMHz = 1.0;
        stopMHz = 150.0;
        points = defaultPoints;
        averages = 1;
        ifbwHz = 0;
        sweepSpacing = SweepSpacing::Linear;
        z0Ohm = 50.0;
        sweepEnabled = defaultSweepEnabled;
        currentSweep.clear();
        refSweep.clear();
        hasRef = false;
        calData.clear();
        gateCfg = TimeGateConfig{};
        impMethod = ImpedanceMethod::S11_Reflection;
    }

    void copyFrom(const VnaChannelCore& src, bool includeCalibration, bool includeMeasurement = false) {
        startMHz = src.startMHz;
        stopMHz = src.stopMHz;
        points = src.points;
        averages = src.averages;
        ifbwHz = src.ifbwHz;
        sweepSpacing = src.sweepSpacing;
        z0Ohm = src.z0Ohm;
        gateCfg = src.gateCfg;
        impMethod = src.impMethod;
        if (includeCalibration) {
            calData = src.calData;
        } else {
            calData.clear();
        }
        if (includeMeasurement) {
            currentSweep = src.currentSweep;
            refSweep = src.refSweep;
            hasRef = src.hasRef;
        } else {
            currentSweep.clear();
            refSweep.clear();
            hasRef = false;
        }
        recompute();
    }
};

}  // namespace vna
