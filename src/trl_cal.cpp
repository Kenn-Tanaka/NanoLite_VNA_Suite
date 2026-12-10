#include "trl_cal.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace vna {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kEps = 1e-14;

TwoPortS interpTwoPortVec(
    const std::vector<double>& freqHz,
    const std::vector<TwoPortS>& vec,
    double f) {
    if (freqHz.empty() || vec.empty()) {
        return TwoPortS{};
    }
    if (f <= freqHz.front() || freqHz.size() == 1) {
        return vec.front();
    }
    if (f >= freqHz.back()) {
        return vec.back();
    }
    auto it = std::lower_bound(freqHz.begin(), freqHz.end(), f);
    size_t idx = static_cast<size_t>(it - freqHz.begin());
    if (idx == 0) return vec[0];

    const double f0 = freqHz[idx - 1];
    const double f1 = freqHz[idx];
    const double t = (f1 > f0) ? (f - f0) / (f1 - f0) : 0.0;

    auto blend = [&](Complex v0, Complex v1) {
        const double m0 = std::abs(v0);
        const double m1 = std::abs(v1);
        if (m0 < 1e-4 || m1 < 1e-4) {
            return v0 * (1.0 - t) + v1 * t;
        }
        const double a0 = std::arg(v0);
        const double a1 = std::arg(v1);
        const double da = std::remainder(a1 - a0, 2.0 * kPi);
        return std::polar(m0 * (1.0 - t) + m1 * t, a0 + t * da);
    };

    TwoPortS out;
    out.s11 = blend(vec[idx - 1].s11, vec[idx].s11);
    out.s21 = blend(vec[idx - 1].s21, vec[idx].s21);
    out.s12 = blend(vec[idx - 1].s12, vec[idx].s12);
    out.s22 = blend(vec[idx - 1].s22, vec[idx].s22);
    return out;
}

Mat2x2 interpMatVec(
    const std::vector<double>& freqHz,
    const std::vector<Mat2x2>& vec,
    double f) {
    if (freqHz.empty() || vec.empty()) return Mat2x2{};
    if (f <= freqHz.front() || freqHz.size() == 1) return vec.front();
    if (f >= freqHz.back()) return vec.back();
    auto it = std::lower_bound(freqHz.begin(), freqHz.end(), f);
    size_t idx = static_cast<size_t>(it - freqHz.begin());
    if (idx == 0) return vec[0];
    const double f0 = freqHz[idx - 1];
    const double f1 = freqHz[idx];
    const double t = (f1 > f0) ? (f - f0) / (f1 - f0) : 0.0;

    Mat2x2 m;
    m.a11 = vec[idx - 1].a11 * (1.0 - t) + vec[idx].a11 * t;
    m.a12 = vec[idx - 1].a12 * (1.0 - t) + vec[idx].a12 * t;
    m.a21 = vec[idx - 1].a21 * (1.0 - t) + vec[idx].a21 * t;
    m.a22 = vec[idx - 1].a22 * (1.0 - t) + vec[idx].a22 * t;
    return m;
}

JsonValue twoPortVecToJson(const std::vector<double>& freqHz, const std::vector<TwoPortS>& sVec) {
    JsonValue arr = JsonValue::makeArray();
    const size_t n = std::min(freqHz.size(), sVec.size());
    for (size_t i = 0; i < n; ++i) {
        JsonValue row = JsonValue::makeArray();
        row.push(freqHz[i]);
        row.push(sVec[i].s11.real());
        row.push(sVec[i].s11.imag());
        row.push(sVec[i].s21.real());
        row.push(sVec[i].s21.imag());
        row.push(sVec[i].s12.real());
        row.push(sVec[i].s12.imag());
        row.push(sVec[i].s22.real());
        row.push(sVec[i].s22.imag());
        arr.push(std::move(row));
    }
    return arr;
}

void twoPortVecFromJson(const JsonValue& arr, std::vector<double>& outFreq, std::vector<TwoPortS>& outS) {
    outFreq.clear();
    outS.clear();
    if (!arr.isArray()) return;
    for (const auto& el : arr.asArray()) {
        if (!el.isArray() || el.asArray().size() < 9) continue;
        const auto& r = el.asArray();
        outFreq.push_back(r[0].asDouble());
        TwoPortS s;
        s.s11 = Complex(r[1].asDouble(), r[2].asDouble());
        s.s21 = Complex(r[3].asDouble(), r[4].asDouble());
        s.s12 = Complex(r[5].asDouble(), r[6].asDouble());
        s.s22 = Complex(r[7].asDouble(), r[8].asDouble());
        outS.push_back(s);
    }
}

JsonValue onePortVecToJson(const std::vector<double>& freqHz, const std::vector<Complex>& gVec) {
    JsonValue arr = JsonValue::makeArray();
    const size_t n = std::min(freqHz.size(), gVec.size());
    for (size_t i = 0; i < n; ++i) {
        JsonValue row = JsonValue::makeArray();
        row.push(freqHz[i]);
        row.push(gVec[i].real());
        row.push(gVec[i].imag());
        arr.push(std::move(row));
    }
    return arr;
}

void onePortVecFromJson(const JsonValue& arr, std::vector<double>& outFreq, std::vector<Complex>& outG) {
    outFreq.clear();
    outG.clear();
    if (!arr.isArray()) return;
    for (const auto& el : arr.asArray()) {
        if (!el.isArray() || el.asArray().size() < 3) continue;
        const auto& r = el.asArray();
        outFreq.push_back(r[0].asDouble());
        outG.emplace_back(r[1].asDouble(), r[2].asDouble());
    }
}

}  // namespace

Mat2x2 matMul(const Mat2x2& a, const Mat2x2& b) {
    Mat2x2 r;
    r.a11 = a.a11 * b.a11 + a.a12 * b.a21;
    r.a12 = a.a11 * b.a12 + a.a12 * b.a22;
    r.a21 = a.a21 * b.a11 + a.a22 * b.a21;
    r.a22 = a.a21 * b.a12 + a.a22 * b.a22;
    return r;
}

bool matInv(const Mat2x2& a, Mat2x2& outInv) {
    const Complex det = a.a11 * a.a22 - a.a12 * a.a21;
    if (std::abs(det) <= kEps || !std::isfinite(std::abs(det))) {
        return false;
    }
    outInv.a11 = a.a22 / det;
    outInv.a12 = -a.a12 / det;
    outInv.a21 = -a.a21 / det;
    outInv.a22 = a.a11 / det;
    return true;
}

bool sToWaveCascade(const TwoPortS& s, Mat2x2& outT) {
    if (std::abs(s.s21) <= kEps || !std::isfinite(std::abs(s.s21))) {
        return false;
    }
    const Complex detS = s.s11 * s.s22 - s.s12 * s.s21;
    const Complex invS21 = 1.0 / s.s21;
    outT.a11 = -detS * invS21;
    outT.a12 = s.s11 * invS21;
    outT.a21 = -s.s22 * invS21;
    outT.a22 = invS21;
    return true;
}

bool waveCascadeToS(const Mat2x2& t, TwoPortS& outS) {
    if (std::abs(t.a22) <= kEps || !std::isfinite(std::abs(t.a22))) {
        return false;
    }
    const Complex invT22 = 1.0 / t.a22;
    outS.s21 = invT22;
    outS.s11 = t.a12 * invT22;
    outS.s22 = -t.a21 * invT22;
    outS.s12 = t.a11 - (t.a12 * t.a21) * invT22;
    return true;
}

JsonValue TrlLineStandard::toJson() const {
    JsonValue j = JsonValue::makeObject();
    j.set("label", label);
    j.set("delay_ps", delayPs);
    j.set("points", twoPortVecToJson(freqHz, sMeas));
    return j;
}

bool TrlLineStandard::fromJson(const JsonValue& j, std::string& err) {
    if (!j.isObject()) {
        err = "TRL line standard must be a JSON object.";
        return false;
    }
    if (const auto* v = j.find("label"); v && v->isString()) label = v->asString();
    if (const auto* v = j.find("delay_ps"); v && v->isNumber()) delayPs = v->asDouble(50.0);
    if (const auto* pts = j.find("points")) {
        twoPortVecFromJson(*pts, freqHz, sMeas);
    }
    return !freqHz.empty() && freqHz.size() == sMeas.size();
}

void TrlCalibrationData::clear() {
    enabled = false;
    hasThru = false;
    thruFreqHz.clear();
    thruMeas.clear();
    hasReflect1 = false;
    refl1FreqHz.clear();
    refl1Gamma.clear();
    hasReflect2 = false;
    refl2FreqHz.clear();
    refl2Gamma.clear();
    lines.clear();
    hasMatch = false;
    matchFreqHz.clear();
    match1Gamma.clear();
    match2Gamma.clear();
    hasDutForward = false;
    dutFwdFreqHz.clear();
    dutFwdS11.clear();
    dutFwdS21.clear();
    hasFull2PortResult = false;
    full2PortFreqHz.clear();
    full2PortDeembedded.clear();
    solved = false;
    solvedFreqHz.clear();
    boxX.clear();
    boxZ.clear();
    solvedGammaR.clear();
    phaseMarginDeg.clear();
    lowMarginPointCount = 0;
    statusSummary.clear();
}

void TrlCalibrationData::setThruSymmetric(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    const std::vector<Complex>& s21) {
    const size_t n = std::min({freqHz.size(), s11.size(), s21.size()});
    thruFreqHz.assign(freqHz.begin(), freqHz.begin() + static_cast<std::ptrdiff_t>(n));
    thruMeas.resize(n);
    for (size_t i = 0; i < n; ++i) {
        thruMeas[i] = TwoPortS{s11[i], s21[i], s21[i], s11[i]};
    }
    hasThru = (n > 0);
    solved = false;
}

void TrlCalibrationData::setThruFull2Port(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    const std::vector<Complex>& s21,
    const std::vector<Complex>& s12,
    const std::vector<Complex>& s22) {
    const size_t n = std::min({freqHz.size(), s11.size(), s21.size(), s12.size(), s22.size()});
    thruFreqHz.assign(freqHz.begin(), freqHz.begin() + static_cast<std::ptrdiff_t>(n));
    thruMeas.resize(n);
    for (size_t i = 0; i < n; ++i) {
        thruMeas[i] = TwoPortS{s11[i], s21[i], s12[i], s22[i]};
    }
    hasThru = (n > 0);
    solved = false;
}

void TrlCalibrationData::setReflectPort1(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& gamma1) {
    const size_t n = std::min(freqHz.size(), gamma1.size());
    refl1FreqHz.assign(freqHz.begin(), freqHz.begin() + static_cast<std::ptrdiff_t>(n));
    refl1Gamma.assign(gamma1.begin(), gamma1.begin() + static_cast<std::ptrdiff_t>(n));
    hasReflect1 = (n > 0);
    solved = false;
}

void TrlCalibrationData::setReflectPort2(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& gamma2) {
    const size_t n = std::min(freqHz.size(), gamma2.size());
    refl2FreqHz.assign(freqHz.begin(), freqHz.begin() + static_cast<std::ptrdiff_t>(n));
    refl2Gamma.assign(gamma2.begin(), gamma2.begin() + static_cast<std::ptrdiff_t>(n));
    hasReflect2 = (n > 0);
    solved = false;
}

void TrlCalibrationData::addOrUpdateLineSymmetric(
    int lineIndex,
    const std::string& label,
    double delayPs,
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    const std::vector<Complex>& s21) {
    addOrUpdateLineFull2Port(lineIndex, label, delayPs, freqHz, s11, s21, s21, s11);
}

void TrlCalibrationData::addOrUpdateLineFull2Port(
    int lineIndex,
    const std::string& label,
    double delayPs,
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    const std::vector<Complex>& s21,
    const std::vector<Complex>& s12,
    const std::vector<Complex>& s22) {
    const size_t n = std::min({freqHz.size(), s11.size(), s21.size(), s12.size(), s22.size()});
    if (n == 0) return;

    TrlLineStandard ls;
    ls.label = label.empty() ? ("Line " + std::to_string(std::max(1, lineIndex + 1))) : label;
    ls.delayPs = delayPs;
    ls.freqHz.assign(freqHz.begin(), freqHz.begin() + static_cast<std::ptrdiff_t>(n));
    ls.sMeas.resize(n);
    for (size_t i = 0; i < n; ++i) {
        ls.sMeas[i] = TwoPortS{s11[i], s21[i], s12[i], s22[i]};
    }

    if (lineIndex >= 0 && lineIndex < static_cast<int>(lines.size())) {
        lines[static_cast<size_t>(lineIndex)] = std::move(ls);
    } else if (lines.size() < 4) {
        lines.push_back(std::move(ls));
    } else {
        lines.back() = std::move(ls);
    }
    solved = false;
}

void TrlCalibrationData::setMatchSymmetric(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& gamma) {
    setMatchPorts(freqHz, gamma, gamma);
}

void TrlCalibrationData::setMatchPorts(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& gamma1,
    const std::vector<Complex>& gamma2) {
    const size_t n = std::min({freqHz.size(), gamma1.size(), gamma2.size()});
    matchFreqHz.assign(freqHz.begin(), freqHz.begin() + static_cast<std::ptrdiff_t>(n));
    match1Gamma.assign(gamma1.begin(), gamma1.begin() + static_cast<std::ptrdiff_t>(n));
    match2Gamma.assign(gamma2.begin(), gamma2.begin() + static_cast<std::ptrdiff_t>(n));
    hasMatch = (n > 0);
    solved = false;
}

bool TrlCalibrationData::solve(const std::vector<double>& targetFreqHz, std::string& err) {
    solved = false;
    if (!hasMinimumStandards()) {
        err = "TRL requires Thru, Reflect, and at least one Line (or Match) standard.";
        return false;
    }

    const std::vector<double>& grid = targetFreqHz.empty() ? thruFreqHz : targetFreqHz;
    if (grid.empty()) {
        err = "Empty frequency grid for TRL calibration.";
        return false;
    }

    const size_t nPts = grid.size();
    std::vector<Mat2x2> outX(nPts);
    std::vector<Mat2x2> outZ(nPts);
    std::vector<Complex> outGR(nPts);
    std::vector<double> outMargin(nPts, 0.0);
    int lowMarginCnt = 0;

    for (size_t i = 0; i < nPts; ++i) {
        const double f = grid[i];
        const TwoPortS sThru = interpTwoPortVec(thruFreqHz, thruMeas, f);
        Mat2x2 mThru, nInvThru;
        if (!sToWaveCascade(sThru, mThru) || !matInv(mThru, nInvThru)) {
            err = "Singular Thru transmission matrix at " + std::to_string(f / 1e6) + " MHz.";
            return false;
        }

        const Complex w1 = interpComplexPolarUnwrapped(refl1FreqHz, refl1Gamma, f);
        const Complex w2 = hasReflect2
                               ? interpComplexPolarUnwrapped(refl2FreqHz, refl2Gamma, f)
                               : w1;

        // Evaluate all candidate Line standards and pick the one closest to 90 deg phase difference
        int bestLine = -1;
        double bestMargin = -1.0;
        Mat2x2 bestQ;
        Complex bestLambda1{1.0, 0.0};
        Complex bestLambda2{1.0, 0.0};

        for (size_t li = 0; li < lines.size(); ++li) {
            const auto& ln = lines[li];
            if (ln.freqHz.empty() || ln.sMeas.empty()) continue;
            const TwoPortS sLine = interpTwoPortVec(ln.freqHz, ln.sMeas, f);
            Mat2x2 mLine;
            if (!sToWaveCascade(sLine, mLine)) continue;

            const Mat2x2 q = matMul(mLine, nInvThru);
            const Complex tr = q.a11 + q.a22;
            const Complex det = q.a11 * q.a22 - q.a12 * q.a21;
            const Complex disc = tr * tr - 4.0 * det;
            const Complex root = std::sqrt(disc);
            const Complex mu1 = 0.5 * (tr + root);
            const Complex mu2 = 0.5 * (tr - root);

            // Identify lambda1 = exp(-gamma * dL) vs lambda2 = exp(+gamma * dL)
            Complex lam1 = mu1;
            Complex lam2 = mu2;
            const double deltaTauSec = std::max(0.0, ln.delayPs) * 1e-12;
            if (deltaTauSec > 1e-15) {
                const Complex pEst = std::polar(1.0, -2.0 * kPi * f * deltaTauSec);
                const Complex u1 = (std::abs(mu1) > kEps) ? (mu1 / std::abs(mu1)) : mu1;
                const Complex u2 = (std::abs(mu2) > kEps) ? (mu2 / std::abs(mu2)) : mu2;
                double d1 = std::abs(u1 - pEst);
                double d2 = std::abs(u2 - pEst);
                if (std::abs(d1 - d2) < 1e-3 && std::abs(std::abs(mu1) - std::abs(mu2)) > 1e-3) {
                    if (std::abs(mu2) < std::abs(mu1)) std::swap(lam1, lam2);
                } else if (d2 < d1) {
                    std::swap(lam1, lam2);
                }
            } else {
                if (std::abs(std::abs(mu1) - std::abs(mu2)) > 1e-3) {
                    if (std::abs(mu2) < std::abs(mu1)) std::swap(lam1, lam2);
                } else if (mu1.imag() > 0.0 && mu2.imag() < 0.0) {
                    std::swap(lam1, lam2);
                }
            }

            const double absArgDeg = std::abs(std::arg(lam1)) * 180.0 / kPi;
            const double marginDeg = std::min(absArgDeg, 180.0 - absArgDeg);
            if (marginDeg > bestMargin) {
                bestMargin = marginDeg;
                bestLine = static_cast<int>(li);
                bestQ = q;
                bestLambda1 = lam1;
                bestLambda2 = lam2;
            }
        }

        Complex b{0.0, 0.0};
        Complex c{0.0, 0.0};
        double usedMargin = bestMargin;

        if (hasMatch && (bestLine < 0 || bestMargin < 20.0)) {
            // Low-frequency TRM (Thru-Reflect-Match) exact solution
            const Complex wm1 = interpComplexPolarUnwrapped(matchFreqHz, match1Gamma, f);
            const Complex wm2 = interpComplexPolarUnwrapped(matchFreqHz, match2Gamma, f);
            b = wm1;
            const Complex denomC = nInvThru.a22 - wm2 * nInvThru.a12;
            if (std::abs(denomC) <= kEps) {
                err = "Singular TRM match equation at " + std::to_string(f / 1e6) + " MHz.";
                return false;
            }
            c = (wm2 * nInvThru.a11 - nInvThru.a21) / denomC;
            usedMargin = 90.0;
        } else {
            if (bestLine < 0 || std::abs(bestLambda1 - bestLambda2) <= 1e-9) {
                err = "TRL Line standard is singular (0 or 180 deg phase shift) at " +
                      std::to_string(f / 1e6) + " MHz. Add a second Line or low-frequency Match.";
                return false;
            }
            // Eigenvector col 1: (Q - lam1*I) * [1; c] = 0
            const Complex denC_row2 = bestLambda1 - bestQ.a22;
            if (std::abs(denC_row2) >= std::abs(bestQ.a12)) {
                c = bestQ.a21 / denC_row2;
            } else {
                c = (bestLambda1 - bestQ.a11) / bestQ.a12;
            }
            // Eigenvector col 2: (Q - lam2*I) * [b; 1] = 0
            const Complex denB_row1 = bestLambda2 - bestQ.a11;
            if (std::abs(denB_row1) >= std::abs(bestQ.a21)) {
                b = bestQ.a12 / denB_row1;
            } else {
                b = (bestLambda2 - bestQ.a22) / bestQ.a21;
            }
            if (usedMargin < 15.0) {
                ++lowMarginCnt;
            }
        }

        const Complex denA1 = 1.0 - c * w1;
        if (std::abs(denA1) <= kEps) {
            err = "Singular Port 1 Reflect equation at " + std::to_string(f / 1e6) + " MHz.";
            return false;
        }
        const Complex alpha1 = (w1 - b) / denA1;

        const Complex z11Hat = nInvThru.a11 + c * nInvThru.a12;
        const Complex z21Hat = nInvThru.a21 + c * nInvThru.a22;
        const Complex z12 = b * nInvThru.a11 + nInvThru.a12;
        const Complex z22 = b * nInvThru.a21 + nInvThru.a22;

        const Complex denA2 = z22 - w2 * z12;
        if (std::abs(denA2) <= kEps) {
            err = "Singular Port 2 Reflect equation at " + std::to_string(f / 1e6) + " MHz.";
            return false;
        }
        const Complex alpha2 = (w2 * z11Hat - z21Hat) / denA2;

        Complex gammaRTilde = std::sqrt(alpha1 * alpha2);
        const double tauThruSec = thruDelayPs * 1e-12;
        const Complex pThru = std::polar(1.0, -2.0 * kPi * f * tauThruSec);
        const Complex pHalf = std::polar(1.0, -kPi * f * tauThruSec);
        const Complex pNegHalf = std::conj(pHalf);

        const double targetSign = (reflectSign == TrlReflectSign::OpenPositive) ? 1.0 : -1.0;
        if ((gammaRTilde * pThru).real() * targetSign < 0.0) {
            gammaRTilde = -gammaRTilde;
        }
        if (std::abs(gammaRTilde) <= kEps) {
            err = "TRL Reflect standard has near-zero reflection at " + std::to_string(f / 1e6) +
                  " MHz (use a high-reflection Open or Short).";
            return false;
        }

        const Complex a = alpha1 / gammaRTilde;
        Mat2x2 xTilde{a, b, a * c, Complex(1.0, 0.0)};
        Mat2x2 zTilde = matMul(nInvThru, xTilde);

        // Shift reference plane from Thru midpoint back to DUT ports by thruDelayPs / 2
        const Mat2x2 shiftX{pNegHalf, Complex(0.0, 0.0), Complex(0.0, 0.0), pHalf};
        const Mat2x2 shiftZ{pHalf, Complex(0.0, 0.0), Complex(0.0, 0.0), pNegHalf};
        outX[i] = matMul(xTilde, shiftX);
        outZ[i] = matMul(zTilde, shiftZ);
        outGR[i] = gammaRTilde * pThru;
        outMargin[i] = usedMargin;
    }

    solvedFreqHz = grid;
    boxX = std::move(outX);
    boxZ = std::move(outZ);
    solvedGammaR = std::move(outGR);
    phaseMarginDeg = std::move(outMargin);
    lowMarginPointCount = lowMarginCnt;
    solved = true;

    double minM = 90.0;
    for (double m : phaseMarginDeg) minM = std::min(minM, m);
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss.setf(std::ios::fixed);
    oss.precision(1);
    oss << "TRL OK (" << lines.size() << " line" << (lines.size() == 1 ? "" : "s")
        << (hasMatch ? "+Match" : "") << ", min margin=" << minM << " deg";
    if (lowMarginCnt > 0) {
        oss << ", WARN: " << lowMarginCnt << " pts < 15 deg";
    }
    oss << ")";
    statusSummary = oss.str();
    return true;
}

Complex TrlCalibrationData::deembed1PortAt(double freqHz, Complex gammaMeas1) const {
    if (!solved || solvedFreqHz.empty() || boxX.empty()) {
        return gammaMeas1;
    }
    const Mat2x2 x = interpMatVec(solvedFreqHz, boxX, freqHz);
    const Complex denom = x.a11 - gammaMeas1 * x.a21;
    if (std::abs(denom) <= kEps) {
        return gammaMeas1;
    }
    return (gammaMeas1 * x.a22 - x.a12) / denom;
}

bool TrlCalibrationData::deembed2PortAt(double freqHz, const TwoPortS& sMeas, TwoPortS& outDeembedded) const {
    if (!solved || solvedFreqHz.empty() || boxX.empty() || boxZ.empty()) {
        outDeembedded = sMeas;
        return false;
    }
    Mat2x2 mDut;
    if (!sToWaveCascade(sMeas, mDut)) {
        // When S21 is near zero (e.g., high-isolation stopband), de-embed S11 via 1-port Box X directly
        outDeembedded = sMeas;
        outDeembedded.s11 = deembed1PortAt(freqHz, sMeas.s11);
        return true;
    }
    const Mat2x2 x = interpMatVec(solvedFreqHz, boxX, freqHz);
    const Mat2x2 z = interpMatVec(solvedFreqHz, boxZ, freqHz);
    Mat2x2 xInv;
    if (!matInv(x, xInv)) {
        outDeembedded = sMeas;
        return false;
    }
    const Mat2x2 tDut = matMul(matMul(xInv, mDut), z);
    if (!waveCascadeToS(tDut, outDeembedded)) {
        outDeembedded = sMeas;
        return false;
    }
    return true;
}

bool TrlCalibrationData::computeFull2PortFromReverse(
    const std::vector<double>& revFreqHz,
    const std::vector<Complex>& revS11,
    const std::vector<Complex>& revS21,
    std::vector<Complex>& outS11,
    std::vector<Complex>& outS21,
    std::string& err) {
    if (!hasDutForward || dutFwdFreqHz.empty()) {
        err = "Capture Forward DUT sweep first before capturing Reverse (flipped) sweep.";
        return false;
    }
    if (!solved) {
        if (!solve(revFreqHz, err)) {
            return false;
        }
    }
    const size_t n = std::min({revFreqHz.size(), revS11.size(), revS21.size()});
    if (n == 0) {
        err = "Empty Reverse DUT sweep.";
        return false;
    }

    full2PortFreqHz.assign(revFreqHz.begin(), revFreqHz.begin() + static_cast<std::ptrdiff_t>(n));
    full2PortDeembedded.resize(n);
    outS11.resize(n);
    outS21.resize(n);

    for (size_t i = 0; i < n; ++i) {
        const double f = revFreqHz[i];
        const Complex fwd11 = interpComplexPolarUnwrapped(dutFwdFreqHz, dutFwdS11, f);
        const Complex fwd21 = interpComplexPolarUnwrapped(dutFwdFreqHz, dutFwdS21, f);
        const Complex rev11 = revS11[i];
        const Complex rev21 = revS21[i];

        const Mat2x2 x = interpMatVec(solvedFreqHz, boxX, f);
        const Mat2x2 z = interpMatVec(solvedFreqHz, boxZ, f);
        Mat2x2 zInv;
        TwoPortS leftS, rightS;
        if (matInv(z, zInv) && waveCascadeToS(x, leftS) && waveCascadeToS(zInv, rightS) &&
            std::abs(leftS.s21 * rightS.s21) > kEps) {
            const Complex gammaInFwd = deembed1PortAt(f, fwd11);
            const Complex gammaInRev = deembed1PortAt(f, rev11);
            const Complex lr21 = leftS.s21 * rightS.s21;
            const Complex k21 = fwd21 * (1.0 - leftS.s22 * gammaInFwd) / lr21;
            const Complex k12 = rev21 * (1.0 - leftS.s22 * gammaInRev) / lr21;
            const Complex gR = rightS.s11;
            const Complex prod = k21 * k12;
            const Complex den = 1.0 - gR * gR * prod;

            TwoPortS corr;
            if (std::abs(den) > kEps) {
                corr.s11 = (gammaInFwd - gR * prod) / den;
                corr.s22 = (gammaInRev - gR * prod) / den;
            } else {
                corr.s11 = gammaInFwd;
                corr.s22 = gammaInRev;
            }
            corr.s21 = k21 * (1.0 - gR * corr.s22);
            corr.s12 = k12 * (1.0 - gR * corr.s11);

            full2PortDeembedded[i] = corr;
            outS11[i] = corr.s11;
            outS21[i] = corr.s21;
        } else {
            TwoPortS raw{fwd11, fwd21, rev21, rev11};
            TwoPortS corr;
            deembed2PortAt(f, raw, corr);
            full2PortDeembedded[i] = corr;
            outS11[i] = corr.s11;
            outS21[i] = corr.s21;
        }
    }
    hasFull2PortResult = true;
    return true;
}

JsonValue TrlCalibrationData::toJson() const {
    JsonValue j = JsonValue::makeObject();
    j.set("enabled", enabled);
    j.set("tier_mode", static_cast<int>(tierMode));
    j.set("dut_mode", static_cast<int>(dutMode));
    j.set("reflect_sign", (reflectSign == TrlReflectSign::OpenPositive) ? "OPEN" : "SHORT");
    j.set("thru_delay_ps", thruDelayPs);
    j.set("ref_z0_ohm", refZ0Ohm);

    if (hasThru) {
        j.set("thru", twoPortVecToJson(thruFreqHz, thruMeas));
    }
    if (hasReflect1) {
        j.set("reflect1", onePortVecToJson(refl1FreqHz, refl1Gamma));
    }
    if (hasReflect2) {
        j.set("reflect2", onePortVecToJson(refl2FreqHz, refl2Gamma));
    }
    if (!lines.empty()) {
        JsonValue lArr = JsonValue::makeArray();
        for (const auto& ln : lines) {
            lArr.push(ln.toJson());
        }
        j.set("lines", std::move(lArr));
    }
    if (hasMatch) {
        j.set("match1", onePortVecToJson(matchFreqHz, match1Gamma));
        j.set("match2", onePortVecToJson(matchFreqHz, match2Gamma));
    }
    return j;
}

bool TrlCalibrationData::fromJson(const JsonValue& j, std::string& err) {
    if (!j.isObject()) {
        err = "TRL JSON must be an object.";
        return false;
    }
    clear();
    if (const auto* v = j.find("enabled"); v && v->isBool()) enabled = v->asBool(false);
    if (const auto* v = j.find("tier_mode"); v && v->isNumber()) {
        tierMode = (v->asInt(0) == 1) ? TrlTierMode::Tier1Direct : TrlTierMode::Tier2AfterSolt;
    }
    if (const auto* v = j.find("dut_mode"); v && v->isNumber()) {
        int m = std::clamp(static_cast<int>(v->asInt(1)), 0, 2);
        dutMode = static_cast<TrlDutApplyMode>(m);
    }
    if (const auto* v = j.find("reflect_sign"); v && v->isString()) {
        reflectSign = (v->asString() == "SHORT") ? TrlReflectSign::ShortNegative : TrlReflectSign::OpenPositive;
    }
    if (const auto* v = j.find("thru_delay_ps"); v && v->isNumber()) thruDelayPs = v->asDouble(0.0);
    if (const auto* v = j.find("ref_z0_ohm"); v && v->isNumber()) refZ0Ohm = v->asDouble(50.0);

    if (const auto* th = j.find("thru")) {
        twoPortVecFromJson(*th, thruFreqHz, thruMeas);
        hasThru = !thruFreqHz.empty();
    }
    if (const auto* r1 = j.find("reflect1")) {
        onePortVecFromJson(*r1, refl1FreqHz, refl1Gamma);
        hasReflect1 = !refl1FreqHz.empty();
    }
    if (const auto* r2 = j.find("reflect2")) {
        onePortVecFromJson(*r2, refl2FreqHz, refl2Gamma);
        hasReflect2 = !refl2FreqHz.empty();
    }
    if (const auto* ls = j.find("lines"); ls && ls->isArray()) {
        for (const auto& item : ls->asArray()) {
            TrlLineStandard ln;
            if (ln.fromJson(item, err)) {
                lines.push_back(std::move(ln));
            }
        }
    }
    if (const auto* m1 = j.find("match1")) {
        onePortVecFromJson(*m1, matchFreqHz, match1Gamma);
        if (const auto* m2 = j.find("match2")) {
            std::vector<double> dummyF;
            onePortVecFromJson(*m2, dummyF, match2Gamma);
        } else {
            match2Gamma = match1Gamma;
        }
        hasMatch = !matchFreqHz.empty() && match2Gamma.size() == match1Gamma.size();
    }

    if (hasMinimumStandards()) {
        std::string solveErr;
        solve({}, solveErr);
    }
    return true;
}

}  // namespace vna
