#pragma once

#include "cal_kit.hpp"
#include "trl_cal.hpp"

#include <complex>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace vna {

using Complex = std::complex<double>;

enum class VnaFormat {
    LogMag,
    LinearMag,
    PhaseDeg,
    UnwrappedPhaseDeg,
    VSWR,
    ReturnLoss,
    GroupDelayNs
};

enum class ImpedanceMethod {
    S11_Reflection,
    S21_SeriesThru,
    S21_ShuntThru
};

enum class WindowType {
    Rectangular,
    Hann,
    Blackman
};

enum class SweepSpacing {
    Linear = 0,
    Log = 1
};

struct SweepData {
    std::vector<double> freqHz;
    std::vector<Complex> s11Raw;
    std::vector<Complex> s21Raw;
    std::vector<Complex> s11Cal;
    std::vector<Complex> s21Cal;
    std::vector<Complex> s11;
    std::vector<Complex> s21;
    bool skipCalibration = false;

    bool empty() const { return freqHz.empty(); }
    size_t size() const { return freqHz.size(); }
    void clear() {
        freqHz.clear();
        s11Raw.clear();
        s21Raw.clear();
        s11Cal.clear();
        s21Cal.clear();
        s11.clear();
        s21.clear();
        skipCalibration = false;
    }
};

struct CalibrationData {
    std::vector<double> freqHz;
    std::vector<Complex> openRaw;
    std::vector<Complex> shortRaw;
    std::vector<Complex> loadRaw;
    std::vector<Complex> isoRaw;
    std::vector<Complex> thruRaw;
    std::vector<Complex> thruS11Raw;

    bool hasOpen = false;
    bool hasShort = false;
    bool hasLoad = false;
    bool hasIso = false;
    bool hasThru = false;
    bool hasThruS11 = false;
    bool enabled = true;
    double portExtensionPs = 0.0;

    CalKitDefinition calKit = makeIdealCalKit(50.0);
    TrlCalibrationData trl;

    void clear();
    bool canApply1Port() const { return hasOpen && hasShort && hasLoad && !freqHz.empty(); }
    bool canApply2Port() const { return hasThru && !freqHz.empty(); }
    bool canApplyTrl() const { return trl.enabled && trl.solved; }

    void setStandard(char type, const SweepData& sweep);
    void applyTier1Only(SweepData& sweep, double sysZ0Ohm = 0.0) const;
    void apply(SweepData& sweep, double sysZ0Ohm = 0.0) const;
    JsonValue toJson() const;
    bool fromJson(const JsonValue& j, const std::string& baseDirUtf8, std::string& err);
    bool saveToFile(const std::string& path, std::string& err) const;
    bool loadFromFile(const std::string& path, std::string& err);
};

struct ImpedancePoint {
    double freqHz = 0.0;
    Complex z{0.0, 0.0};
    double magZ = 0.0;
    double phaseDeg = 0.0;
    double rs = 0.0;
    double xs = 0.0;
    double ls = 0.0;  // Positive when inductive
    double cs = 0.0;  // Positive when capacitive
    double rp = 0.0;
    double xp = 0.0;
    double lp = 0.0;  // Positive when inductive
    double cp = 0.0;  // Positive when capacitive
    double q = 0.0;
    double d = 0.0;
};

struct TdrResult {
    std::vector<double> timeNs;
    std::vector<double> distanceM;
    std::vector<double> impulse;
    std::vector<double> step;
    std::vector<double> bandpassMag;
    double peakDistanceM = 0.0;
    double peakValue = 0.0;
    double bandpassPeakDistanceM = 0.0;
    double bandpassPeakTimeNs = 0.0;
    double bandpassPeakValue = 0.0;
};

enum class GateMode {
    Bandpass,
    Notch
};

enum class GateShape {
    Minimum,
    Normal,
    Wide,
    Maximum
};

enum class GateTarget {
    S11,
    S21,
    Both
};

enum class GateUnit {
    DistanceM,
    TimeNs
};

struct TimeGateConfig {
    bool enabled = false;
    GateMode mode = GateMode::Bandpass;
    GateShape shape = GateShape::Normal;
    GateTarget target = GateTarget::S11;
    GateUnit unit = GateUnit::DistanceM;
    double startValue = 0.0;
    double stopValue = 2.0;
    double velocityFactor = 0.66;
    bool edgeRenormalize = true;
};

double gateValueToTimeSec(double value, GateUnit unit, double velocityFactor, bool isTransmission);
double timeSecToGateValue(double timeSec, GateUnit unit, double velocityFactor, bool isTransmission);
std::string describeTimeGate(const TimeGateConfig& cfg);

std::vector<Complex> applyTimeDomainGate(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s,
    const TimeGateConfig& cfg,
    bool isTransmission = false);

void applyTimeDomainGate(SweepData& sweep, const TimeGateConfig& cfg);

std::vector<double> computeVnaTrace(
    const std::vector<double>& freqs,
    const std::vector<Complex>& s,
    VnaFormat fmt);

ImpedancePoint computeImpedancePoint(
    double freqHz,
    Complex s11,
    Complex s21,
    ImpedanceMethod method,
    double z0 = 50.0);

std::vector<ImpedancePoint> computeImpedanceSweep(
    const SweepData& sweep,
    ImpedanceMethod method,
    double z0 = 50.0);

std::optional<double> findSelfResonantFrequency(const std::vector<ImpedancePoint>& imp);

TdrResult computeTdr(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    double velocityFactor,
    WindowType win,
    bool isTransmission = false);

bool exportTouchstoneS1P(
    const std::string& path,
    const SweepData& sweep,
    double z0,
    std::string& err,
    const std::string& headerComment = "");
bool exportTouchstoneS2P(
    const std::string& path,
    const SweepData& sweep,
    double z0,
    std::string& err,
    const std::string& headerComment = "");
bool importTouchstone(const std::string& path, SweepData& sweep, std::string& err, double* outZ0 = nullptr);
bool exportCsv(
    const std::string& path,
    const SweepData& sweep,
    const std::vector<ImpedancePoint>& imp,
    std::string& err,
    const std::string& headerComment = "");

std::string formatEng(double value, const char* unit, int precision = 4);
std::string formatFreq(double hz);
std::string formatImpedance(double ohms);
std::string formatInductance(double henrys);
std::string formatCapacitance(double farads);

}  // namespace vna
