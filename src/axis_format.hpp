#pragma once

#include <string>
#include <vector>

namespace vna {

struct AxisTick {
    double value = 0.0;
    std::string label;
    bool major = true;
};

struct LinearAxisOptions {
    int targetTicks = 6;
    bool preferFixed = false;  // true for dB scale (suppress scientific except <= 0.0001/div near 0)
};

double computeNiceStep(double range, int targetTicks);
std::string formatCompactScientific(double val, int sigDigits);
std::string formatFixedNormalized(double val, int decimals);
std::vector<AxisTick> generateLinearAxisTicks(
    double minVal,
    double maxVal,
    const LinearAxisOptions& opt = {});
std::string formatLogAxisTick(double val);
std::vector<AxisTick> generateLogAxisTicks(double minVal, double maxVal);
std::string formatMarkerValue(
    double val,
    bool isLog,
    double axisSpan,
    bool preferFixed = false);

}  // namespace vna
