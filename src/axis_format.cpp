#include "axis_format.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <locale>
#include <sstream>

namespace vna {

double computeNiceStep(double range, int targetTicks) {
    if (range <= 0.0 || !std::isfinite(range)) {
        return 1.0;
    }
    double rough = range / std::max(1, targetTicks);
    double mag = std::pow(10.0, std::floor(std::log10(rough)));
    if (mag <= 0.0 || !std::isfinite(mag)) {
        return 1.0;
    }
    double norm = rough / mag;
    double step = 1.0;
    if (norm < 1.5) step = 1.0;
    else if (norm < 3.5) step = 2.0;
    else if (norm < 7.5) step = 5.0;
    else step = 10.0;
    return step * mag;
}

std::string formatFixedNormalized(double val, int decimals) {
    if (!std::isfinite(val)) {
        return "-";
    }
    int dec = std::clamp(decimals, 0, 8);
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(dec) << val;
    std::string s = oss.str();
    if (!s.empty() && s[0] == '-') {
        bool allZero = true;
        for (size_t i = 1; i < s.size(); ++i) {
            if (s[i] != '0' && s[i] != '.') {
                allZero = false;
                break;
            }
        }
        if (allZero) {
            s.erase(0, 1);
        }
    }
    return s;
}

std::string formatCompactScientific(double val, int sigDigits) {
    if (!std::isfinite(val)) {
        return "-";
    }
    if (val == 0.0) {
        return "0";
    }
    const bool neg = (val < 0.0);
    const double absVal = std::abs(val);
    const int fracDigits = std::clamp(sigDigits - 1, 0, 7);

    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::scientific << std::setprecision(fracDigits) << absVal;
    std::string raw = oss.str();

    size_t ePos = raw.find_first_of("eE");
    std::string mant = (ePos == std::string::npos) ? raw : raw.substr(0, ePos);
    int expVal = 0;
    if (ePos != std::string::npos) {
        expVal = std::atoi(raw.substr(ePos + 1).c_str());
    }

    size_t dotPos = mant.find('.');
    if (dotPos != std::string::npos) {
        while (!mant.empty() && mant.back() == '0') {
            mant.pop_back();
        }
        if (!mant.empty() && mant.back() == '.') {
            mant.pop_back();
        }
    }

    if (mant == "0" || mant.empty()) {
        return "0";
    }

    std::string out;
    if (neg) {
        out.push_back('-');
    }
    out += mant;
    if (expVal != 0) {
        out.push_back('e');
        out += std::to_string(expVal);
    }
    return out;
}

std::vector<AxisTick> generateLinearAxisTicks(
    double minVal,
    double maxVal,
    const LinearAxisOptions& opt) {
    std::vector<AxisTick> ticks;
    if (!std::isfinite(minVal) || !std::isfinite(maxVal) || maxVal <= minVal) {
        return ticks;
    }

    const double span = maxVal - minVal;
    double step = computeNiceStep(span, std::max(2, opt.targetTicks));
    const double maxAbs = std::max(std::abs(minVal), std::abs(maxVal));

    double kMinD = std::ceil(minVal / step - 1e-9);
    double kMaxD = std::floor(maxVal / step + 1e-9);
    if (!std::isfinite(kMinD) || !std::isfinite(kMaxD) || kMaxD < kMinD) {
        return ticks;
    }

    if (kMaxD - kMinD > 40.0) {
        step = computeNiceStep(span, 6);
        kMinD = std::ceil(minVal / step - 1e-9);
        kMaxD = std::floor(maxVal / step + 1e-9);
        if (!std::isfinite(kMinD) || !std::isfinite(kMaxD) || kMaxD < kMinD) {
            return ticks;
        }
    }

    if (std::abs(kMinD) > 1e15 || std::abs(kMaxD) > 1e15) {
        AxisTick t0;
        t0.value = minVal;
        t0.label = formatCompactScientific(minVal, 4);
        t0.major = true;
        AxisTick t1;
        t1.value = maxVal;
        t1.label = formatCompactScientific(maxVal, 4);
        t1.major = true;
        ticks.push_back(std::move(t0));
        ticks.push_back(std::move(t1));
        return ticks;
    }

    const int64_t kStart = static_cast<int64_t>(kMinD);
    const int64_t kEnd = static_cast<int64_t>(kMaxD);

    constexpr double kTol = 1.000001;
    bool useScientific = false;
    if (opt.preferFixed) {
        useScientific = (maxAbs >= 1e6 && step >= maxAbs * 1e-4) ||
                        (maxAbs > 0.0 && maxAbs < 1e-1 && step <= 1e-4 * kTol);
    } else {
        useScientific = (maxAbs >= 1e5 && step >= maxAbs * 1e-4) ||
                        (maxAbs > 0.0 && maxAbs < 1e-2 && step <= 1e-4 * kTol);
    }

    int sigDigits = 3;
    int fixedDecimals = 0;
    if (useScientific) {
        int needSig = (maxAbs > 0.0 && step > 0.0)
                          ? (static_cast<int>(std::ceil(std::log10(maxAbs / step) - 1e-9)) + 1)
                          : 3;
        sigDigits = std::clamp(needSig, 2, 6);
    } else {
        fixedDecimals = std::max(0, static_cast<int>(std::ceil(-std::log10(step) - 1e-9)));
        fixedDecimals = std::clamp(fixedDecimals, 0, 6);
    }

    int count = 0;
    for (int64_t k = kStart; k <= kEnd && count < 64; ++k) {
        double v = (k == 0) ? 0.0 : static_cast<double>(k) * step;
        if (std::abs(v) <= step * 1e-9) {
            v = 0.0;
        }
        if (v < minVal - step * 1e-6 || v > maxVal + step * 1e-6) {
            continue;
        }
        AxisTick tick;
        tick.value = v;
        tick.major = true;
        if (useScientific) {
            tick.label = (v == 0.0) ? "0" : formatCompactScientific(v, sigDigits);
        } else {
            tick.label = formatFixedNormalized(v, fixedDecimals);
        }
        ticks.push_back(std::move(tick));
        ++count;
    }

    return ticks;
}

std::string formatLogAxisTick(double val) {
    if (!std::isfinite(val) || val <= 0.0) {
        return "-";
    }
    if (val >= 1e-3 * 0.999999 && val <= 1e3 * 1.000001) {
        int decimals = 0;
        if (val < 1.0 - 1e-9) {
            decimals = std::clamp(
                static_cast<int>(std::ceil(-std::log10(val) - 1e-9)) + 1,
                0,
                4);
        }
        std::ostringstream oss;
        oss.imbue(std::locale::classic());
        oss << std::fixed << std::setprecision(decimals) << val;
        std::string s = oss.str();
        if (s.find('.') != std::string::npos) {
            while (!s.empty() && s.back() == '0') {
                s.pop_back();
            }
            if (!s.empty() && s.back() == '.') {
                s.pop_back();
            }
        }
        return s;
    }
    return formatCompactScientific(val, 3);
}

std::vector<AxisTick> generateLogAxisTicks(double minVal, double maxVal) {
    std::vector<AxisTick> ticks;
    if (!std::isfinite(minVal) || !std::isfinite(maxVal) || maxVal <= 0.0) {
        return ticks;
    }
    const double lo = std::max(1e-9, minVal);
    const double hi = (maxVal > lo * (1.0 + 1e-9)) ? maxVal : (lo * 1.001);
    const int p0 = static_cast<int>(std::floor(std::log10(lo)));
    const int p1 = std::min(p0 + 12, static_cast<int>(std::ceil(std::log10(hi))));

    struct RawLogTick {
        double value = 0.0;
        int m = 1;
    };
    std::vector<RawLogTick> raw;
    int majorCount = 0;
    for (int p = p0; p <= p1; ++p) {
        const double pow10p = std::pow(10.0, p);
        for (int m = 1; m <= 9; ++m) {
            double v = static_cast<double>(m) * pow10p;
            if (v < lo * 0.999 || v > hi * 1.001) {
                continue;
            }
            raw.push_back({v, m});
            if (m == 1) {
                ++majorCount;
            }
        }
    }

    int labeledCount = 0;
    ticks.reserve(raw.size());
    for (const auto& r : raw) {
        AxisTick t;
        t.value = r.value;
        t.major = (r.m == 1);
        const bool shouldLabel = (majorCount >= 3)
                                     ? (r.m == 1)
                                     : (r.m == 1 || r.m == 2 || r.m == 5);
        if (shouldLabel) {
            t.label = formatLogAxisTick(r.value);
            ++labeledCount;
        }
        ticks.push_back(std::move(t));
    }

    if (labeledCount < 2 && !ticks.empty()) {
        labeledCount = 0;
        for (auto& t : ticks) {
            if (t.label.empty()) {
                t.label = formatLogAxisTick(t.value);
            }
            ++labeledCount;
        }
    }

    if (labeledCount < 2) {
        ticks = generateLinearAxisTicks(lo, hi, {6, false});
        if (ticks.empty()) {
            AxisTick tLo;
            tLo.value = lo;
            tLo.label = formatMarkerValue(lo, false, hi - lo, false);
            tLo.major = true;
            AxisTick tHi;
            tHi.value = hi;
            tHi.label = formatMarkerValue(hi, false, hi - lo, false);
            tHi.major = true;
            ticks.push_back(std::move(tLo));
            ticks.push_back(std::move(tHi));
        }
    }

    return ticks;
}

std::string formatMarkerValue(
    double val,
    bool isLog,
    double axisSpan,
    bool preferFixed) {
    if (!std::isfinite(val)) {
        return "-";
    }
    const bool narrowLogSpan =
        isLog && val > 0.0 && axisSpan > 0.0 && std::isfinite(axisSpan) && (axisSpan < val * 0.25);
    if (!isLog || narrowLogSpan) {
        const double zeroTol = (axisSpan > 0.0 && std::isfinite(axisSpan)) ? axisSpan * 1e-9 : 1e-12;
        if (std::abs(val) <= zeroTol) {
            return "0";
        }
        const double absVal = std::abs(val);
        const bool useSci = preferFixed
                                ? ((absVal >= 1e6) || (absVal < 1e-4 && axisSpan > 0.0 && axisSpan < 1e-3))
                                : ((absVal >= 1e5) || (absVal < 1e-4 && axisSpan > 0.0 && axisSpan < 1e-2));
        if (useSci) {
            return formatCompactScientific(val, 4);
        }
        int decimals = 3;
        if (axisSpan > 0.0 && std::isfinite(axisSpan)) {
            double step = computeNiceStep(axisSpan, 6);
            int d = std::max(0, static_cast<int>(std::ceil(-std::log10(step) - 1e-9))) + 1;
            decimals = std::clamp(d, 2, 5);
        } else {
            decimals = (absVal >= 100.0) ? 2 : 3;
        }
        if (absVal >= 1000.0 && decimals > 2 && (!narrowLogSpan || axisSpan >= 1.0)) {
            decimals = 2;
        }
        return formatFixedNormalized(val, decimals);
    }

    if (val <= 0.0) {
        return "0";
    }
    if (val >= 1e-3 && val < 1e4) {
        int d = (val >= 100.0) ? 1 : ((val >= 10.0) ? 2 : ((val >= 1.0) ? 3 : 4));
        return formatFixedNormalized(val, d);
    }
    return formatCompactScientific(val, 4);
}

}  // namespace vna
