#include "vna_math.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace vna {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSpeedOfLight = 299792458.0;
constexpr double kEps = 1e-12;

Complex interpComplex(
    const std::vector<double>& srcFreq,
    const std::vector<Complex>& srcVal,
    double targetFreq) {
    if (srcFreq.empty() || srcVal.empty()) {
        return {0.0, 0.0};
    }
    if (targetFreq <= srcFreq.front() || srcFreq.size() == 1) {
        return srcVal.front();
    }
    if (targetFreq >= srcFreq.back()) {
        return srcVal.back();
    }
    auto it = std::lower_bound(srcFreq.begin(), srcFreq.end(), targetFreq);
    size_t idx = static_cast<size_t>(it - srcFreq.begin());
    if (idx == 0) {
        return srcVal[0];
    }
    double f0 = srcFreq[idx - 1];
    double f1 = srcFreq[idx];
    double t = (f1 > f0) ? (targetFreq - f0) / (f1 - f0) : 0.0;
    return srcVal[idx - 1] * (1.0 - t) + srcVal[idx] * t;
}

void fftInPlace(std::vector<Complex>& data, bool inverse) {
    const size_t n = data.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(data[i], data[j]);
        }
    }

    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = 2.0 * kPi / static_cast<double>(len) * (inverse ? 1.0 : -1.0);
        Complex wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            Complex w(1.0, 0.0);
            for (size_t j = 0; j < len / 2; ++j) {
                Complex u = data[i + j];
                Complex v = data[i + j + len / 2] * w;
                data[i + j] = u + v;
                data[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }

    if (inverse) {
        for (Complex& x : data) {
            x /= static_cast<double>(n);
        }
    }
}

std::filesystem::path utf8ToFsPath(const std::string& utf8Path) {
    return std::filesystem::u8path(utf8Path);
}

std::string toLower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

double freqUnitMultiplier(const std::string& unit) {
    std::string u = toLower(unit);
    if (u == "ghz") return 1e9;
    if (u == "mhz") return 1e6;
    if (u == "khz") return 1e3;
    return 1.0;
}

Complex parseTouchstonePair(double v1, double v2, const std::string& fmt, double z0) {
    std::string f = toLower(fmt);
    if (f == "ri") {
        return Complex(v1, v2);
    }
    if (f == "ma") {
        double rad = v2 * kPi / 180.0;
        return std::polar(v1, rad);
    }
    if (f == "db") {
        double mag = std::pow(10.0, v1 / 20.0);
        double rad = v2 * kPi / 180.0;
        return std::polar(mag, rad);
    }
    (void)z0;
    return Complex(v1, v2);
}

double besselI0(double x) {
    double sum = 1.0;
    double term = 1.0;
    const double halfX = 0.5 * x;
    for (int k = 1; k <= 30; ++k) {
        double ratio = halfX / static_cast<double>(k);
        term *= ratio * ratio;
        sum += term;
        if (term <= 1e-16 * sum) {
            break;
        }
    }
    return sum;
}

double kaiserTaper(double u, double beta) {
    u = std::clamp(u, 0.0, 1.0);
    if (beta <= 1e-9) {
        return (u > 0.0 && u < 1.0) ? 1.0 : (u >= 1.0 ? 1.0 : 0.0);
    }
    double denom = besselI0(beta) - 1.0;
    if (denom <= 1e-15) {
        return 0.5 * (1.0 - std::cos(kPi * u));
    }
    double arg = beta * std::sqrt(std::max(0.0, 1.0 - (1.0 - u) * (1.0 - u)));
    return std::clamp((besselI0(arg) - 1.0) / denom, 0.0, 1.0);
}

std::vector<double> buildTimeGateMask(
    size_t nfft,
    double dt,
    double tStart,
    double tStop,
    GateShape shape) {
    std::vector<double> mask(nfft, 0.0);
    double beta = 6.0;
    double taperFrac = 0.25;
    switch (shape) {
        case GateShape::Minimum:
            beta = 0.0;
            taperFrac = 0.0;
            break;
        case GateShape::Normal:
            beta = 6.0;
            taperFrac = 0.25;
            break;
        case GateShape::Wide:
            beta = 8.0;
            taperFrac = 0.35;
            break;
        case GateShape::Maximum:
            beta = 10.0;
            taperFrac = 0.50;
            break;
    }

    const double span = tStop - tStart;
    const double taper = span * taperFrac;
    const double flatStart = tStart + taper;
    const double flatStop = tStop - taper;

    for (size_t m = 0; m < nfft; ++m) {
        double tm = (m < nfft / 2)
            ? (static_cast<double>(m) * dt)
            : ((static_cast<double>(m) - static_cast<double>(nfft)) * dt);
        if (tm < tStart || tm > tStop) {
            mask[m] = 0.0;
        } else if (taper <= 1e-18 || (tm >= flatStart && tm <= flatStop)) {
            mask[m] = 1.0;
        } else if (tm < flatStart) {
            mask[m] = kaiserTaper((tm - tStart) / taper, beta);
        } else {
            mask[m] = kaiserTaper((tStop - tm) / taper, beta);
        }
    }
    return mask;
}

std::vector<Complex> applyGateOnUniformGrid(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s,
    double tStart,
    double tStop,
    const TimeGateConfig& cfg) {
    const size_t n = freqHz.size();
    size_t nfft = 1024;
    while (nfft < n * 4) {
        nfft <<= 1;
    }
    nfft = std::min<size_t>(nfft, 8192);

    const double freqSpan = freqHz.back() - freqHz.front();
    const double df = freqSpan / static_cast<double>(n - 1);
    if (df <= 0.0 || freqSpan <= 0.0) {
        return s;
    }
    const double dt = 1.0 / (df * static_cast<double>(nfft));
    const std::vector<double> gateMask = buildTimeGateMask(nfft, dt, tStart, tStop, cfg.shape);

    auto gatePass = [&](const std::vector<Complex>& inSpec) -> std::vector<Complex> {
        std::vector<Complex> buf(nfft, Complex(0.0, 0.0));
        for (size_t k = 0; k < n; ++k) {
            buf[k] = inSpec[k];
        }
        fftInPlace(buf, true);
        for (size_t m = 0; m < nfft; ++m) {
            buf[m] *= gateMask[m];
        }
        fftInPlace(buf, false);
        std::vector<Complex> out(n);
        for (size_t k = 0; k < n; ++k) {
            out[k] = buf[k];
        }
        return out;
    };

    std::vector<Complex> bp = gatePass(s);
    const double minResolvableSpan = 0.5 / freqSpan;
    if (cfg.edgeRenormalize && (tStop - tStart) >= minResolvableSpan) {
        const double tCenter = 0.5 * (tStart + tStop);
        std::vector<Complex> unitWave(n);
        for (size_t k = 0; k < n; ++k) {
            unitWave[k] = std::polar(1.0, -2.0 * kPi * static_cast<double>(k) * df * tCenter);
        }
        std::vector<Complex> unitGated = gatePass(unitWave);
        for (size_t k = 0; k < n; ++k) {
            double gain = std::real(unitGated[k] * std::polar(1.0, 2.0 * kPi * static_cast<double>(k) * df * tCenter));
            bp[k] /= std::max(gain, 0.15);
        }
    }

    if (cfg.mode == GateMode::Bandpass) {
        return bp;
    }

    std::vector<Complex> notch(n);
    for (size_t k = 0; k < n; ++k) {
        notch[k] = s[k] - bp[k];
    }
    return notch;
}

bool solve3x3Complex(Complex a[3][3], Complex b[3], Complex x[3]) {
    for (int col = 0; col < 3; ++col) {
        int pivot = col;
        double bestAbs = std::abs(a[col][col]);
        for (int row = col + 1; row < 3; ++row) {
            double v = std::abs(a[row][col]);
            if (v > bestAbs) {
                bestAbs = v;
                pivot = row;
            }
        }
        if (bestAbs <= kEps || !std::isfinite(bestAbs)) {
            return false;
        }
        if (pivot != col) {
            for (int j = col; j < 3; ++j) {
                std::swap(a[col][j], a[pivot][j]);
            }
            std::swap(b[col], b[pivot]);
        }
        const Complex invPiv = 1.0 / a[col][col];
        for (int row = col + 1; row < 3; ++row) {
            const Complex factor = a[row][col] * invPiv;
            a[row][col] = Complex(0.0, 0.0);
            for (int j = col + 1; j < 3; ++j) {
                a[row][j] -= factor * a[col][j];
            }
            b[row] -= factor * b[col];
        }
    }
    for (int row = 2; row >= 0; --row) {
        Complex sum = b[row];
        for (int j = row + 1; j < 3; ++j) {
            sum -= a[row][j] * x[j];
        }
        x[row] = sum / a[row][row];
    }
    return true;
}

}  // namespace

void CalibrationData::clear() {
    freqHz.clear();
    openRaw.clear();
    shortRaw.clear();
    loadRaw.clear();
    isoRaw.clear();
    thruRaw.clear();
    thruS11Raw.clear();
    hasOpen = false;
    hasShort = false;
    hasLoad = false;
    hasIso = false;
    hasThru = false;
    hasThruS11 = false;
    trl.clear();
}

void CalibrationData::setStandard(char type, const SweepData& sweep) {
    if (sweep.empty()) {
        return;
    }
    const size_t n = sweep.size();
    const bool gridChanged = (freqHz != sweep.freqHz);

    auto resampleOld = [&](std::vector<Complex>& oldVec, bool flag) {
        if (!flag || oldVec.empty() || !gridChanged) {
            return;
        }
        std::vector<Complex> resampled(n);
        for (size_t i = 0; i < n; ++i) {
            resampled[i] = interpComplexPolarUnwrapped(freqHz, oldVec, sweep.freqHz[i]);
        }
        oldVec = std::move(resampled);
    };

    if (gridChanged && !freqHz.empty()) {
        resampleOld(openRaw, hasOpen);
        resampleOld(shortRaw, hasShort);
        resampleOld(loadRaw, hasLoad);
        resampleOld(isoRaw, hasIso);
        resampleOld(thruRaw, hasThru);
        resampleOld(thruS11Raw, hasThruS11);
    }
    freqHz = sweep.freqHz;

    switch (std::toupper(static_cast<unsigned char>(type))) {
        case 'O':
            openRaw = sweep.s11Raw;
            hasOpen = true;
            break;
        case 'S':
            shortRaw = sweep.s11Raw;
            hasShort = true;
            break;
        case 'L':
            loadRaw = sweep.s11Raw;
            hasLoad = true;
            break;
        case 'I':
            isoRaw = sweep.s21Raw;
            hasIso = true;
            break;
        case 'T':
            thruRaw = sweep.s21Raw;
            hasThru = true;
            if (sweep.s11Raw.size() == n) {
                thruS11Raw = sweep.s11Raw;
                hasThruS11 = true;
            }
            break;
        default:
            break;
    }
}

void CalibrationData::applyTier1Only(SweepData& sweep, double sysZ0Ohm) const {
    const size_t n = sweep.size();
    sweep.s11 = sweep.s11Raw;
    sweep.s21 = sweep.s21Raw;
    if (sweep.skipCalibration || !enabled) {
        sweep.s11Cal = sweep.s11;
        sweep.s21Cal = sweep.s21;
        return;
    }

    const double zRef = (sysZ0Ohm > 0.0) ? sysZ0Ohm : ((calKit.refZ0Ohm > 0.0) ? calKit.refZ0Ohm : 50.0);
    const bool do1Port = canApply1Port();
    const bool do2Port = canApply2Port();

    for (size_t i = 0; i < n; ++i) {
        const double f = sweep.freqHz[i];
        bool solved1P = false;
        Complex e00{0.0, 0.0};
        Complex e11{0.0, 0.0};
        Complex e10e01{1.0, 0.0};

        if (do1Port) {
            const Complex mO = interpComplexPolarUnwrapped(freqHz, openRaw, f);
            const Complex mS = interpComplexPolarUnwrapped(freqHz, shortRaw, f);
            const Complex mL = interpComplexPolarUnwrapped(freqHz, loadRaw, f);

            const Complex gO = evalStandardGamma1Port(calKit.openStd, f, zRef);
            const Complex gS = evalStandardGamma1Port(calKit.shortStd, f, zRef);
            const Complex gL = evalStandardGamma1Port(calKit.loadStd, f, zRef);

            Complex mat[3][3] = {
                {Complex(1.0, 0.0), gO * mO, -gO},
                {Complex(1.0, 0.0), gS * mS, -gS},
                {Complex(1.0, 0.0), gL * mL, -gL}
            };
            Complex rhs[3] = {mO, mS, mL};
            Complex sol[3];
            if (solve3x3Complex(mat, rhs, sol)) {
                e00 = sol[0];
                e11 = sol[1];
                const Complex deltaE = sol[2];
                e10e01 = e00 * e11 - deltaE;
                const Complex num = sweep.s11Raw[i] - e00;
                const Complex calDen = e10e01 + e11 * num;
                if (std::abs(calDen) > kEps) {
                    sweep.s11[i] = num / calDen;
                    solved1P = true;
                }
            }
        }

        if (do2Port) {
            const Complex mT21 = interpComplexPolarUnwrapped(freqHz, thruRaw, f);
            const Complex e30 = hasIso ? interpComplex(freqHz, isoRaw, f) : Complex(0.0, 0.0);
            const TwoPortS tStd = evalStandardTwoPort(calKit.thruStd, f, zRef);

            if (solved1P && calKit.enhancedResponse && hasThruS11 &&
                thruS11Raw.size() == freqHz.size() && std::abs(tStd.s21) > kEps) {
                const Complex mT11 = interpComplexPolarUnwrapped(freqHz, thruS11Raw, f);
                const Complex numT = mT11 - e00;
                const Complex denT = e10e01 + e11 * numT;
                Complex e22{0.0, 0.0};
                if (std::abs(denT) > kEps) {
                    const Complex gammaInT = numT / denT;
                    const Complex dT = gammaInT - tStd.s11;
                    const Complex e22Den = tStd.s12 * tStd.s21 + tStd.s22 * dT;
                    if (std::abs(e22Den) > kEps) {
                        e22 = dT / e22Den;
                    }
                }
                const Complex detT = tStd.s11 * tStd.s22 - tStd.s12 * tStd.s21;
                const Complex mismatchThru =
                    1.0 - e11 * tStd.s11 - e22 * tStd.s22 + e11 * e22 * detT;
                const Complex e10e32 = (mT21 - e30) * mismatchThru / tStd.s21;
                if (std::abs(e10e32) > kEps) {
                    sweep.s21[i] = (sweep.s21Raw[i] - e30) * (1.0 - e11 * sweep.s11[i]) / e10e32;
                }
            } else {
                const Complex denom = mT21 - e30;
                if (std::abs(denom) > kEps) {
                    sweep.s21[i] = tStd.s21 * ((sweep.s21Raw[i] - e30) / denom);
                }
            }
        }
    }

    sweep.s11Cal = sweep.s11;
    sweep.s21Cal = sweep.s21;
}

void CalibrationData::apply(SweepData& sweep, double sysZ0Ohm) const {
    const size_t n = sweep.size();
    sweep.s11 = sweep.s11Raw;
    sweep.s21 = sweep.s21Raw;
    if (sweep.skipCalibration) {
        sweep.s11Cal = sweep.s11;
        sweep.s21Cal = sweep.s21;
        return;
    }

    const bool runDirectTier1Trl =
        enabled && trl.enabled && trl.solved && (trl.tierMode == TrlTierMode::Tier1Direct);
    if (enabled && !runDirectTier1Trl) {
        applyTier1Only(sweep, sysZ0Ohm);
    }

    if (enabled && trl.enabled && trl.solved) {
        if (trl.dutMode == TrlDutApplyMode::OnePortCh0) {
            for (size_t i = 0; i < n; ++i) {
                sweep.s11[i] = trl.deembed1PortAt(sweep.freqHz[i], sweep.s11[i]);
            }
        } else if (trl.dutMode == TrlDutApplyMode::FullTwoPort &&
                   trl.hasFull2PortResult &&
                   trl.full2PortDeembedded.size() == n &&
                   trl.full2PortFreqHz == sweep.freqHz) {
            for (size_t i = 0; i < n; ++i) {
                sweep.s11[i] = trl.full2PortDeembedded[i].s11;
                sweep.s21[i] = trl.full2PortDeembedded[i].s21;
            }
        } else {
            for (size_t i = 0; i < n; ++i) {
                const double f = sweep.freqHz[i];
                TwoPortS sm{sweep.s11[i], sweep.s21[i], sweep.s21[i], sweep.s11[i]};
                TwoPortS sd;
                if (trl.deembed2PortAt(f, sm, sd)) {
                    sweep.s11[i] = sd.s11;
                    sweep.s21[i] = sd.s21;
                }
            }
        }
    }

    if (std::abs(portExtensionPs) > 1e-9) {
        const double tau = portExtensionPs * 1e-12;
        for (size_t i = 0; i < n; ++i) {
            double angle = 4.0 * kPi * sweep.freqHz[i] * tau;
            sweep.s11[i] *= std::polar(1.0, angle);
        }
    }

    sweep.s11Cal = sweep.s11;
    sweep.s21Cal = sweep.s21;
}

bool CalibrationData::saveToFile(const std::string& path, std::string& err) const {
    std::ofstream ofs(utf8ToFsPath(path));
    if (!ofs) {
        err = "Failed to open calibration file for writing: " + path;
        return false;
    }
    ofs.imbue(std::locale::classic());
    ofs << std::setprecision(15);
    ofs << "# NanoLite_VNA_Suite Calibration v2\n";
    ofs << "flags " << (hasOpen ? 1 : 0) << " " << (hasShort ? 1 : 0) << " "
        << (hasLoad ? 1 : 0) << " " << (hasIso ? 1 : 0) << " "
        << (hasThru ? 1 : 0) << " " << (enabled ? 1 : 0) << " "
        << portExtensionPs << "\n";
    if (!calKit.isAllIdeal() || calKit.name != "Ideal" || calKit.enhancedResponse) {
        ofs << "calkit_json " << serializeJson(calKit.toJson(true)) << "\n";
    }
    if (hasThruS11 && thruS11Raw.size() == freqHz.size() && !thruS11Raw.empty()) {
        JsonValue arr = JsonValue::makeArray();
        for (const auto& c : thruS11Raw) {
            JsonValue pair = JsonValue::makeArray();
            pair.push(c.real());
            pair.push(c.imag());
            arr.push(std::move(pair));
        }
        ofs << "thru_s11_json " << serializeJson(arr) << "\n";
    }
    if (trl.enabled || trl.hasThru || trl.hasReflect1 || !trl.lines.empty() || trl.hasMatch) {
        ofs << "trl_json " << serializeJson(trl.toJson()) << "\n";
    }
    ofs << "points " << freqHz.size() << "\n";
    for (size_t i = 0; i < freqHz.size(); ++i) {
        Complex o = (hasOpen && i < openRaw.size()) ? openRaw[i] : Complex(0, 0);
        Complex s = (hasShort && i < shortRaw.size()) ? shortRaw[i] : Complex(0, 0);
        Complex l = (hasLoad && i < loadRaw.size()) ? loadRaw[i] : Complex(0, 0);
        Complex iso = (hasIso && i < isoRaw.size()) ? isoRaw[i] : Complex(0, 0);
        Complex t = (hasThru && i < thruRaw.size()) ? thruRaw[i] : Complex(0, 0);
        ofs << freqHz[i] << " "
            << o.real() << " " << o.imag() << " "
            << s.real() << " " << s.imag() << " "
            << l.real() << " " << l.imag() << " "
            << iso.real() << " " << iso.imag() << " "
            << t.real() << " " << t.imag() << "\n";
    }
    return true;
}

bool CalibrationData::loadFromFile(const std::string& path, std::string& err) {
    std::ifstream ifs(utf8ToFsPath(path));
    if (!ifs) {
        err = "Failed to open calibration file: " + path;
        return false;
    }
    const std::string baseDir = utf8ToFsPath(path).parent_path().u8string();
    CalibrationData tmp;
    std::string line;
    size_t expectedPoints = 0;
    bool sawPointsHeader = false;
    std::vector<Complex> pendingThruS11;

    while (std::getline(ifs, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::istringstream iss(line);
        iss.imbue(std::locale::classic());
        std::string key;
        iss >> key;
        if (key == "flags") {
            int o = 0, s = 0, l = 0, iso = 0, t = 0, en = 1;
            double ext = 0.0;
            if (!(iss >> o >> s >> l >> iso >> t >> en >> ext)) {
                err = "Invalid calibration flags line.";
                return false;
            }
            tmp.hasOpen = (o != 0);
            tmp.hasShort = (s != 0);
            tmp.hasLoad = (l != 0);
            tmp.hasIso = (iso != 0);
            tmp.hasThru = (t != 0);
            tmp.enabled = (en != 0);
            tmp.portExtensionPs = ext;
        } else if (key == "calkit_json") {
            std::string jsonStr = trim(line.substr(key.size()));
            JsonValue j;
            if (!parseJson(jsonStr, j, err) || !tmp.calKit.fromJson(j, baseDir, err)) {
                return false;
            }
        } else if (key == "thru_s11_json") {
            std::string jsonStr = trim(line.substr(key.size()));
            JsonValue j;
            if (!parseJson(jsonStr, j, err) || !j.isArray()) {
                return false;
            }
            for (const auto& pair : j.asArray()) {
                if (pair.isArray() && pair.asArray().size() >= 2) {
                    pendingThruS11.emplace_back(pair.asArray()[0].asDouble(), pair.asArray()[1].asDouble());
                }
            }
        } else if (key == "trl_json") {
            std::string jsonStr = trim(line.substr(key.size()));
            JsonValue j;
            if (!parseJson(jsonStr, j, err) || !tmp.trl.fromJson(j, err)) {
                return false;
            }
        } else if (key == "points") {
            iss >> expectedPoints;
            sawPointsHeader = true;
        } else {
            std::istringstream rowIss(line);
            rowIss.imbue(std::locale::classic());
            double f = 0, orr = 0, oi = 0, sr = 0, si = 0, lr = 0, li = 0, ir = 0, ii = 0, tr = 0, ti = 0;
            if (rowIss >> f >> orr >> oi >> sr >> si >> lr >> li >> ir >> ii >> tr >> ti) {
                tmp.freqHz.push_back(f);
                tmp.openRaw.emplace_back(orr, oi);
                tmp.shortRaw.emplace_back(sr, si);
                tmp.loadRaw.emplace_back(lr, li);
                tmp.isoRaw.emplace_back(ir, ii);
                tmp.thruRaw.emplace_back(tr, ti);
            }
        }
    }

    if (!pendingThruS11.empty() && pendingThruS11.size() == tmp.freqHz.size()) {
        tmp.thruS11Raw = std::move(pendingThruS11);
        tmp.hasThruS11 = true;
    }

    const bool validSoltRows = !tmp.freqHz.empty() && (!sawPointsHeader || tmp.freqHz.size() == expectedPoints);
    const bool validTrlOnly = sawPointsHeader && expectedPoints == 0 && tmp.freqHz.empty() &&
                              (tmp.trl.hasMinimumStandards() || !tmp.calKit.isAllIdeal());
    if (!validSoltRows && !validTrlOnly) {
        err = "Invalid or empty calibration data.";
        return false;
    }
    *this = std::move(tmp);
    return true;
}

JsonValue CalibrationData::toJson() const {
    JsonValue obj = JsonValue::makeObject();
    obj.set("enabled", enabled);
    obj.set("port_extension_ps", std::isfinite(portExtensionPs) ? portExtensionPs : 0.0);

    JsonValue flags = JsonValue::makeObject();
    flags.set("open", hasOpen);
    flags.set("short", hasShort);
    flags.set("load", hasLoad);
    flags.set("iso", hasIso);
    flags.set("thru", hasThru);
    flags.set("thru_s11", hasThruS11 && thruS11Raw.size() == freqHz.size() && !freqHz.empty());
    obj.set("flags", std::move(flags));

    if (!calKit.isAllIdeal() || calKit.name != "Ideal" || calKit.enhancedResponse ||
        calKit.selectedGender != ConnectorSex::None || std::abs(calKit.refZ0Ohm - 50.0) > 1e-9) {
        obj.set("cal_kit", calKit.toJson(true));
    }
    if (trl.enabled || trl.solved || trl.hasThru || trl.hasReflect1 || trl.hasReflect2 ||
        !trl.lines.empty() || trl.hasMatch || trl.hasDutForward) {
        obj.set("trl", trl.toJson());
    }
    if (!freqHz.empty()) {
        JsonValue rows = JsonValue::makeArray();
        for (size_t i = 0; i < freqHz.size(); ++i) {
            const Complex o = (hasOpen && i < openRaw.size()) ? openRaw[i] : Complex(0.0, 0.0);
            const Complex s = (hasShort && i < shortRaw.size()) ? shortRaw[i] : Complex(0.0, 0.0);
            const Complex l = (hasLoad && i < loadRaw.size()) ? loadRaw[i] : Complex(0.0, 0.0);
            const Complex iso = (hasIso && i < isoRaw.size()) ? isoRaw[i] : Complex(0.0, 0.0);
            const Complex t = (hasThru && i < thruRaw.size()) ? thruRaw[i] : Complex(0.0, 0.0);
            JsonValue row = JsonValue::makeArray();
            row.push(freqHz[i]);
            row.push(o.real());
            row.push(o.imag());
            row.push(s.real());
            row.push(s.imag());
            row.push(l.real());
            row.push(l.imag());
            row.push(iso.real());
            row.push(iso.imag());
            row.push(t.real());
            row.push(t.imag());
            rows.push(std::move(row));
        }
        obj.set("solt_rows", std::move(rows));

        if (hasThruS11 && thruS11Raw.size() == freqHz.size()) {
            JsonValue t11 = JsonValue::makeArray();
            for (const auto& c : thruS11Raw) {
                JsonValue pair = JsonValue::makeArray();
                pair.push(c.real());
                pair.push(c.imag());
                t11.push(std::move(pair));
            }
            obj.set("thru_s11_raw", std::move(t11));
        }
    }
    return obj;
}

bool CalibrationData::fromJson(const JsonValue& j, const std::string& baseDirUtf8, std::string& err) {
    if (!j.isObject()) {
        err = "Calibration JSON must be an object.";
        return false;
    }

    CalibrationData tmp;
    if (const auto* v = j.find("enabled"); v && v->isBool()) {
        tmp.enabled = v->asBool(true);
    }
    if (const auto* v = j.find("port_extension_ps"); v && v->isNumber()) {
        double ext = v->asDouble(0.0);
        if (std::isfinite(ext)) {
            tmp.portExtensionPs = std::clamp(ext, -1e6, 1e6);
        }
    }
    if (const auto* fl = j.find("flags"); fl && fl->isObject()) {
        if (const auto* v = fl->find("open"); v && v->isBool()) tmp.hasOpen = v->asBool(false);
        if (const auto* v = fl->find("short"); v && v->isBool()) tmp.hasShort = v->asBool(false);
        if (const auto* v = fl->find("load"); v && v->isBool()) tmp.hasLoad = v->asBool(false);
        if (const auto* v = fl->find("iso"); v && v->isBool()) tmp.hasIso = v->asBool(false);
        if (const auto* v = fl->find("thru"); v && v->isBool()) tmp.hasThru = v->asBool(false);
        if (const auto* v = fl->find("thru_s11"); v && v->isBool()) tmp.hasThruS11 = v->asBool(false);
    }
    if (const auto* ck = j.find("cal_kit"); ck && ck->isObject()) {
        if (!tmp.calKit.fromJson(*ck, baseDirUtf8, err)) {
            return false;
        }
    }
    if (const auto* tr = j.find("trl"); tr && tr->isObject()) {
        if (!tmp.trl.fromJson(*tr, err)) {
            return false;
        }
    }
    if (const auto* rows = j.find("solt_rows"); rows && rows->isArray()) {
        const auto& arr = rows->asArray();
        tmp.freqHz.reserve(arr.size());
        tmp.openRaw.reserve(arr.size());
        tmp.shortRaw.reserve(arr.size());
        tmp.loadRaw.reserve(arr.size());
        tmp.isoRaw.reserve(arr.size());
        tmp.thruRaw.reserve(arr.size());
        for (const auto& item : arr) {
            if (!item.isArray() || item.asArray().size() < 11) {
                err = "Invalid calibration SOLT row (expected 11 numeric entries).";
                return false;
            }
            const auto& r = item.asArray();
            double f = r[0].asDouble(0.0);
            if (!std::isfinite(f) || f <= 0.0) {
                err = "Invalid frequency in calibration SOLT row.";
                return false;
            }
            auto safeVal = [&](size_t idx) {
                double val = r[idx].asDouble(0.0);
                return std::isfinite(val) ? val : 0.0;
            };
            tmp.freqHz.push_back(f);
            tmp.openRaw.emplace_back(safeVal(1), safeVal(2));
            tmp.shortRaw.emplace_back(safeVal(3), safeVal(4));
            tmp.loadRaw.emplace_back(safeVal(5), safeVal(6));
            tmp.isoRaw.emplace_back(safeVal(7), safeVal(8));
            tmp.thruRaw.emplace_back(safeVal(9), safeVal(10));
        }
    }

    if (tmp.freqHz.empty()) {
        tmp.hasOpen = false;
        tmp.hasShort = false;
        tmp.hasLoad = false;
        tmp.hasIso = false;
        tmp.hasThru = false;
        tmp.hasThruS11 = false;
    } else if (const auto* t11 = j.find("thru_s11_raw"); t11 && t11->isArray()) {
        const auto& arr = t11->asArray();
        if (arr.size() == tmp.freqHz.size()) {
            tmp.thruS11Raw.reserve(arr.size());
            for (const auto& pair : arr) {
                if (pair.isArray() && pair.asArray().size() >= 2) {
                    double re = pair.asArray()[0].asDouble(0.0);
                    double im = pair.asArray()[1].asDouble(0.0);
                    tmp.thruS11Raw.emplace_back(std::isfinite(re) ? re : 0.0, std::isfinite(im) ? im : 0.0);
                } else {
                    tmp.thruS11Raw.emplace_back(0.0, 0.0);
                }
            }
            tmp.hasThruS11 = true;
        } else {
            tmp.hasThruS11 = false;
        }
    } else {
        tmp.hasThruS11 = false;
    }

    *this = std::move(tmp);
    return true;
}

std::vector<double> computeVnaTrace(
    const std::vector<double>& freqs,
    const std::vector<Complex>& s,
    VnaFormat fmt) {
    const size_t n = s.size();
    std::vector<double> out(n, 0.0);
    if (n == 0) {
        return out;
    }

    if (fmt == VnaFormat::UnwrappedPhaseDeg || fmt == VnaFormat::GroupDelayNs) {
        std::vector<double> unwrapped(n, 0.0);
        double offset = 0.0;
        double prev = std::arg(s[0]) * 180.0 / kPi;
        unwrapped[0] = prev;
        for (size_t i = 1; i < n; ++i) {
            double cur = std::arg(s[i]) * 180.0 / kPi;
            double diff = cur - prev;
            if (diff > 180.0) offset -= 360.0;
            else if (diff < -180.0) offset += 360.0;
            unwrapped[i] = cur + offset;
            prev = cur;
        }
        if (fmt == VnaFormat::UnwrappedPhaseDeg) {
            return unwrapped;
        }
        for (size_t i = 0; i < n; ++i) {
            if (n < 2 || freqs.size() != n) {
                out[i] = 0.0;
                continue;
            }
            size_t i0 = (i == 0) ? 0 : (i == n - 1 ? n - 2 : i - 1);
            size_t i1 = (i == 0) ? 1 : (i == n - 1 ? n - 1 : i + 1);
            double df = freqs[i1] - freqs[i0];
            if (std::abs(df) < 1e-6) {
                out[i] = 0.0;
            } else {
                double dphiDeg = unwrapped[i1] - unwrapped[i0];
                // tau_g = -(dphi_rad / domega) = -(dphi_deg / 360) / df
                out[i] = (-(dphiDeg / 360.0) / df) * 1e9;
            }
        }
        return out;
    }

    for (size_t i = 0; i < n; ++i) {
        double mag = std::abs(s[i]);
        switch (fmt) {
            case VnaFormat::LogMag:
                out[i] = 20.0 * std::log10(std::max(mag, 1e-9));
                break;
            case VnaFormat::LinearMag:
                out[i] = mag;
                break;
            case VnaFormat::PhaseDeg:
                out[i] = std::arg(s[i]) * 180.0 / kPi;
                break;
            case VnaFormat::VSWR: {
                double m = std::min(mag, 0.9999);
                out[i] = (1.0 + m) / (1.0 - m);
                break;
            }
            case VnaFormat::ReturnLoss:
                out[i] = -20.0 * std::log10(std::max(mag, 1e-9));
                break;
            default:
                out[i] = 0.0;
                break;
        }
    }
    return out;
}

ImpedancePoint computeImpedancePoint(
    double freqHz,
    Complex s11,
    Complex s21,
    ImpedanceMethod method,
    double z0) {
    ImpedancePoint pt;
    pt.freqHz = freqHz;

    Complex z(0.0, 0.0);
    switch (method) {
        case ImpedanceMethod::S11_Reflection: {
            Complex den = 1.0 - s11;
            if (std::abs(den) < 1e-9) {
                den = Complex(1e-9, 0.0);
            }
            z = z0 * (1.0 + s11) / den;
            break;
        }
        case ImpedanceMethod::S21_SeriesThru: {
            Complex den = s21;
            if (std::abs(den) < 1e-9) {
                den = Complex(1e-9, 0.0);
            }
            z = 2.0 * z0 * (1.0 - s21) / den;
            break;
        }
        case ImpedanceMethod::S21_ShuntThru: {
            Complex den = 1.0 - s21;
            if (std::abs(den) < 1e-9) {
                den = Complex(1e-9, 0.0);
            }
            z = (0.5 * z0) * s21 / den;
            break;
        }
    }

    pt.z = z;
    pt.magZ = std::abs(z);
    pt.phaseDeg = std::arg(z) * 180.0 / kPi;
    pt.rs = z.real();
    pt.xs = z.imag();

    const double omega = 2.0 * kPi * std::max(freqHz, 1.0);
    if (std::abs(pt.xs) > 1e-12) {
        pt.ls = pt.xs / omega;
        pt.cs = -1.0 / (omega * pt.xs);
    }

    const double magSq = pt.rs * pt.rs + pt.xs * pt.xs;
    if (magSq > 1e-18) {
        double gp = pt.rs / magSq;
        double bp = -pt.xs / magSq;
        pt.rp = (std::abs(gp) > 1e-15) ? (1.0 / gp) : 1e12;
        pt.xp = (std::abs(bp) > 1e-15) ? (-1.0 / bp) : 1e12;
        if (std::abs(bp) > 1e-15) {
            pt.lp = -1.0 / (omega * bp);
            pt.cp = bp / omega;
        }
    }

    if (std::abs(pt.rs) > 1e-12) {
        pt.q = std::abs(pt.xs) / std::abs(pt.rs);
    }
    if (std::abs(pt.xs) > 1e-12) {
        pt.d = std::abs(pt.rs) / std::abs(pt.xs);
    }
    return pt;
}

std::vector<ImpedancePoint> computeImpedanceSweep(
    const SweepData& sweep,
    ImpedanceMethod method,
    double z0) {
    std::vector<ImpedancePoint> res;
    res.reserve(sweep.size());
    for (size_t i = 0; i < sweep.size(); ++i) {
        res.push_back(computeImpedancePoint(
            sweep.freqHz[i], sweep.s11[i], sweep.s21[i], method, z0));
    }
    return res;
}

std::optional<double> findSelfResonantFrequency(const std::vector<ImpedancePoint>& imp) {
    for (size_t i = 1; i < imp.size(); ++i) {
        double x0 = imp[i - 1].xs;
        double x1 = imp[i].xs;
        if ((x0 <= 0.0 && x1 >= 0.0) || (x0 >= 0.0 && x1 <= 0.0)) {
            double denom = x1 - x0;
            if (std::abs(denom) < 1e-15) {
                return imp[i].freqHz;
            }
            double t = -x0 / denom;
            return imp[i - 1].freqHz + t * (imp[i].freqHz - imp[i - 1].freqHz);
        }
    }
    return std::nullopt;
}

TdrResult computeTdr(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    double velocityFactor,
    WindowType win,
    bool isTransmission) {
    TdrResult res;
    const size_t n = std::min(freqHz.size(), s11.size());
    if (n < 4 || freqHz.back() <= freqHz.front()) {
        return res;
    }

    const double df = (freqHz.back() - freqHz.front()) / static_cast<double>(n - 1);
    if (df <= 0.0) {
        return res;
    }

    // Resample onto uniform frequency grid if input grid is non-uniform (e.g. log-spaced Touchstone)
    bool uniform = true;
    for (size_t i = 1; i < n; ++i) {
        double dfi = freqHz[i] - freqHz[i - 1];
        if (dfi <= 0.0 || std::abs(dfi - df) > 1e-3 * df) {
            uniform = false;
            break;
        }
    }
    const std::vector<Complex>* sPtr = &s11;
    std::vector<Complex> uniformS;
    if (!uniform) {
        uniformS.resize(n);
        for (size_t i = 0; i < n; ++i) {
            double f = freqHz.front() + df * static_cast<double>(i);
            uniformS[i] = interpComplexPolarUnwrapped(freqHz, s11, f);
        }
        sPtr = &uniformS;
    }

    size_t nfft = 1024;
    while (nfft < n * 4) {
        nfft <<= 1;
    }
    nfft = std::min<size_t>(nfft, 8192);

    std::vector<Complex> spec(nfft, Complex(0.0, 0.0));
    std::vector<Complex> bpSpec(nfft, Complex(0.0, 0.0));
    double winSum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        double w = 1.0;
        double x = static_cast<double>(i) / static_cast<double>(n - 1);
        if (win == WindowType::Hann) {
            w = 0.5 * (1.0 - std::cos(2.0 * kPi * x));
        } else if (win == WindowType::Blackman) {
            w = 0.42 - 0.5 * std::cos(2.0 * kPi * x) + 0.08 * std::cos(4.0 * kPi * x);
        }
        Complex weighted = (*sPtr)[i] * w;
        spec[i] = weighted;
        bpSpec[i] = weighted;
        winSum += w;
    }
    // Zero-pad DC..end with Hermitian symmetry for real-valued impulse response
    for (size_t i = 1; i < n && (nfft - i) > n; ++i) {
        spec[nfft - i] = std::conj(spec[i]);
    }

    fftInPlace(spec, true);
    fftInPlace(bpSpec, true);

    double maxTime = 1.0 / df;
    double dt = maxTime / static_cast<double>(nfft);
    double vf = std::clamp(velocityFactor, 0.05, 1.0);
    double distFactor = isTransmission ? 1.0 : 0.5;

    size_t outCount = nfft / 2;
    res.timeNs.resize(outCount);
    res.distanceM.resize(outCount);
    res.impulse.resize(outCount);
    res.step.resize(outCount);
    res.bandpassMag.resize(outCount);

    double runningSum = 0.0;
    double normFactor = static_cast<double>(nfft) / std::max(1e-12, winSum);
    double bpNorm = normFactor;
    for (size_t i = 0; i < outCount; ++i) {
        double t = static_cast<double>(i) * dt;
        res.timeNs[i] = t * 1e9;
        res.distanceM[i] = distFactor * kSpeedOfLight * vf * t;
        double impVal = spec[i].real() * normFactor;
        res.impulse[i] = impVal;
        runningSum += impVal;
        res.step[i] = runningSum;

        double bpVal = std::abs(bpSpec[i]) * bpNorm;
        res.bandpassMag[i] = bpVal;

        if (i > 0 && std::abs(impVal) > res.peakValue) {
            res.peakValue = std::abs(impVal);
            res.peakDistanceM = res.distanceM[i];
        }
        if (bpVal > res.bandpassPeakValue) {
            res.bandpassPeakValue = bpVal;
            res.bandpassPeakDistanceM = res.distanceM[i];
            res.bandpassPeakTimeNs = res.timeNs[i];
        }
    }
    return res;
}

double gateValueToTimeSec(double value, GateUnit unit, double velocityFactor, bool isTransmission) {
    if (unit == GateUnit::TimeNs) {
        return value * 1e-9;
    }
    double vf = std::clamp(velocityFactor, 0.05, 1.0);
    double factor = isTransmission ? 1.0 : 2.0;
    return (factor * value) / (kSpeedOfLight * vf);
}

double timeSecToGateValue(double timeSec, GateUnit unit, double velocityFactor, bool isTransmission) {
    if (unit == GateUnit::TimeNs) {
        return timeSec * 1e9;
    }
    double vf = std::clamp(velocityFactor, 0.05, 1.0);
    double distFactor = isTransmission ? 1.0 : 0.5;
    return distFactor * kSpeedOfLight * vf * timeSec;
}

std::string describeTimeGate(const TimeGateConfig& cfg) {
    if (!cfg.enabled) {
        return "Off";
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << (cfg.mode == GateMode::Bandpass ? "Bandpass" : "Notch") << " ";
    switch (cfg.shape) {
        case GateShape::Minimum: oss << "Min"; break;
        case GateShape::Normal: oss << "Normal"; break;
        case GateShape::Wide: oss << "Wide"; break;
        case GateShape::Maximum: oss << "Max"; break;
    }
    oss << " [" << std::setprecision(4) << cfg.startValue << " .. " << cfg.stopValue
        << (cfg.unit == GateUnit::DistanceM ? " m" : " ns") << "]";
    switch (cfg.target) {
        case GateTarget::S11: oss << " (S11)"; break;
        case GateTarget::S21: oss << " (S21)"; break;
        case GateTarget::Both: oss << " (S11+S21)"; break;
    }
    return oss.str();
}

std::vector<Complex> applyTimeDomainGate(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s,
    const TimeGateConfig& cfg,
    bool isTransmission) {
    const size_t n = freqHz.size();
    if (!cfg.enabled || n < 4 || s.size() != n) {
        return s;
    }
    double tStart = gateValueToTimeSec(cfg.startValue, cfg.unit, cfg.velocityFactor, isTransmission);
    double tStop = gateValueToTimeSec(cfg.stopValue, cfg.unit, cfg.velocityFactor, isTransmission);
    if (!std::isfinite(tStart) || !std::isfinite(tStop) || tStop <= tStart) {
        return s;
    }
    if (freqHz.back() <= freqHz.front()) {
        return s;
    }

    const double dfAvg = (freqHz.back() - freqHz.front()) / static_cast<double>(n - 1);
    bool uniform = true;
    for (size_t i = 1; i < n; ++i) {
        double dfi = freqHz[i] - freqHz[i - 1];
        if (dfi <= 0.0 || std::abs(dfi - dfAvg) > 1e-3 * dfAvg) {
            uniform = false;
            break;
        }
    }

    if (uniform) {
        return applyGateOnUniformGrid(freqHz, s, tStart, tStop, cfg);
    }

    // Resample onto uniform frequency grid, gate, and interpolate back
    std::vector<double> uniFreq(n);
    std::vector<Complex> uniS(n);
    for (size_t i = 0; i < n; ++i) {
        double f = freqHz.front() + dfAvg * static_cast<double>(i);
        uniFreq[i] = f;
        uniS[i] = interpComplexPolarUnwrapped(freqHz, s, f);
    }
    std::vector<Complex> uniGated = applyGateOnUniformGrid(uniFreq, uniS, tStart, tStop, cfg);
    std::vector<Complex> out(n);
    for (size_t i = 0; i < n; ++i) {
        out[i] = interpComplexPolarUnwrapped(uniFreq, uniGated, freqHz[i]);
    }
    return out;
}

void applyTimeDomainGate(SweepData& sweep, const TimeGateConfig& cfg) {
    if (sweep.empty()) {
        return;
    }
    if (sweep.s11Cal.size() != sweep.size()) {
        sweep.s11Cal = sweep.s11;
    }
    if (sweep.s21Cal.size() != sweep.size()) {
        sweep.s21Cal = sweep.s21;
    }

    sweep.s11 = sweep.s11Cal;
    sweep.s21 = sweep.s21Cal;

    if (!cfg.enabled) {
        return;
    }
    if (cfg.target == GateTarget::S11 || cfg.target == GateTarget::Both) {
        sweep.s11 = applyTimeDomainGate(sweep.freqHz, sweep.s11Cal, cfg, false);
    }
    if (cfg.target == GateTarget::S21 || cfg.target == GateTarget::Both) {
        sweep.s21 = applyTimeDomainGate(sweep.freqHz, sweep.s21Cal, cfg, true);
    }
}

bool exportTouchstoneS1P(
    const std::string& path,
    const SweepData& sweep,
    double z0,
    std::string& err,
    const std::string& headerComment) {
    if (sweep.empty()) {
        err = "No sweep data to export.";
        return false;
    }
    std::ofstream ofs(utf8ToFsPath(path));
    if (!ofs) {
        err = "Failed to open file: " + path;
        return false;
    }
    ofs.imbue(std::locale::classic());
    ofs << std::setprecision(12);
    ofs << "! NanoVNA V2 Analyzer Touchstone S1P\n";
    if (!headerComment.empty()) {
        ofs << "! Time Domain Gate: " << headerComment << "\n";
    }
    ofs << "# HZ S RI R " << z0 << "\n";
    for (size_t i = 0; i < sweep.size(); ++i) {
        ofs << sweep.freqHz[i] << " " << sweep.s11[i].real() << " " << sweep.s11[i].imag() << "\n";
    }
    return true;
}

bool exportTouchstoneS2P(
    const std::string& path,
    const SweepData& sweep,
    double z0,
    std::string& err,
    const std::string& headerComment) {
    if (sweep.empty()) {
        err = "No sweep data to export.";
        return false;
    }
    std::ofstream ofs(utf8ToFsPath(path));
    if (!ofs) {
        err = "Failed to open file: " + path;
        return false;
    }
    ofs.imbue(std::locale::classic());
    ofs << std::setprecision(12);
    ofs << "! NanoVNA V2 Analyzer Touchstone S2P\n";
    if (!headerComment.empty()) {
        ofs << "! Time Domain Gate: " << headerComment << "\n";
    }
    ofs << "# HZ S RI R " << z0 << "\n";
    for (size_t i = 0; i < sweep.size(); ++i) {
        ofs << sweep.freqHz[i] << " "
            << sweep.s11[i].real() << " " << sweep.s11[i].imag() << " "
            << sweep.s21[i].real() << " " << sweep.s21[i].imag() << " "
            << "0 0 0 0\n";
    }
    return true;
}

bool importTouchstone(const std::string& path, SweepData& sweep, std::string& err, double* outZ0) {
    std::ifstream ifs(utf8ToFsPath(path));
    if (!ifs) {
        err = "Failed to open Touchstone file: " + path;
        return false;
    }
    SweepData tmp;
    double freqMult = 1e9;
    std::string fmt = "ma";
    double z0 = 50.0;
    const std::string lowPath = toLower(path);
    bool isS2p = lowPath.find(".s2p") != std::string::npos;
    const bool extIsExplicit = isS2p || (lowPath.find(".s1p") != std::string::npos);

    std::string line;
    std::vector<double> tokens;
    size_t firstRowCols = 0;
    while (std::getline(ifs, line)) {
        size_t bang = line.find('!');
        if (bang != std::string::npos) {
            line = line.substr(0, bang);
        }
        line = trim(line);
        if (line.empty()) {
            continue;
        }
        if (line[0] == '#') {
            std::istringstream iss(line.substr(1));
            iss.imbue(std::locale::classic());
            std::string tok;
            while (iss >> tok) {
                std::string low = toLower(tok);
                if (low == "hz" || low == "khz" || low == "mhz" || low == "ghz") {
                    freqMult = freqUnitMultiplier(low);
                } else if (low == "ri" || low == "ma" || low == "db") {
                    fmt = low;
                } else if (low == "r") {
                    iss >> z0;
                }
            }
            continue;
        }
        std::istringstream iss(line);
        iss.imbue(std::locale::classic());
        double val = 0.0;
        size_t rowCols = 0;
        while (iss >> val) {
            tokens.push_back(val);
            ++rowCols;
        }
        if (firstRowCols == 0 && rowCols > 0) {
            firstRowCols = rowCols;
        }
    }

    if (!extIsExplicit && firstRowCols >= 9) {
        isS2p = true;
    }
    size_t stride = isS2p ? 9 : 3;
    if (tokens.size() < stride) {
        err = "No valid S-parameter rows found in Touchstone file.";
        return false;
    }

    size_t rows = tokens.size() / stride;
    for (size_t r = 0; r < rows; ++r) {
        const double* row = &tokens[r * stride];
        tmp.freqHz.push_back(row[0] * freqMult);
        Complex s11 = parseTouchstonePair(row[1], row[2], fmt, z0);
        Complex s21 = isS2p ? parseTouchstonePair(row[3], row[4], fmt, z0) : Complex(0.0, 0.0);
        tmp.s11Raw.push_back(s11);
        tmp.s21Raw.push_back(s21);
    }
    tmp.s11Cal = tmp.s11Raw;
    tmp.s21Cal = tmp.s21Raw;
    tmp.s11 = tmp.s11Raw;
    tmp.s21 = tmp.s21Raw;
    tmp.skipCalibration = true;
    sweep = std::move(tmp);
    if (outZ0 != nullptr && z0 > 0.0) {
        *outZ0 = z0;
    }
    return true;
}

bool exportCsv(
    const std::string& path,
    const SweepData& sweep,
    const std::vector<ImpedancePoint>& imp,
    std::string& err,
    const std::string& headerComment) {
    if (sweep.empty()) {
        err = "No sweep data to export.";
        return false;
    }
    std::ofstream ofs(utf8ToFsPath(path));
    if (!ofs) {
        err = "Failed to open CSV file: " + path;
        return false;
    }
    ofs.imbue(std::locale::classic());
    ofs << std::setprecision(10);
    if (!headerComment.empty()) {
        ofs << "# Time Domain Gate: " << headerComment << "\n";
    }
    ofs << "Freq_Hz,S11_dB,S11_deg,VSWR,S21_dB,S21_deg,Z_mag_Ohm,Z_phase_deg,Rs_Ohm,Xs_Ohm,Ls_H,Cs_F,Rp_Ohm,Lp_H,Cp_F,Q,D\n";
    auto s11Db = computeVnaTrace(sweep.freqHz, sweep.s11, VnaFormat::LogMag);
    auto s11Deg = computeVnaTrace(sweep.freqHz, sweep.s11, VnaFormat::PhaseDeg);
    auto vswr = computeVnaTrace(sweep.freqHz, sweep.s11, VnaFormat::VSWR);
    auto s21Db = computeVnaTrace(sweep.freqHz, sweep.s21, VnaFormat::LogMag);
    auto s21Deg = computeVnaTrace(sweep.freqHz, sweep.s21, VnaFormat::PhaseDeg);

    for (size_t i = 0; i < sweep.size(); ++i) {
        ImpedancePoint pt = (i < imp.size())
            ? imp[i]
            : computeImpedancePoint(sweep.freqHz[i], sweep.s11[i], sweep.s21[i], ImpedanceMethod::S11_Reflection, 50.0);
        ofs << sweep.freqHz[i] << ","
            << s11Db[i] << "," << s11Deg[i] << "," << vswr[i] << ","
            << s21Db[i] << "," << s21Deg[i] << ","
            << pt.magZ << "," << pt.phaseDeg << ","
            << pt.rs << "," << pt.xs << "," << pt.ls << "," << pt.cs << ","
            << pt.rp << "," << pt.lp << "," << pt.cp << ","
            << pt.q << "," << pt.d << "\n";
    }
    return true;
}

std::string formatEng(double value, const char* unit, int precision) {
    if (!std::isfinite(value)) {
        return std::string("--- ") + unit;
    }
    static const struct {
        double scale;
        const char* prefix;
    } kPrefixes[] = {
        {1e9, "G"},
        {1e6, "M"},
        {1e3, "k"},
        {1.0, ""},
        {1e-3, "m"},
        {1e-6, "u"},
        {1e-9, "n"},
        {1e-12, "p"},
        {1e-15, "f"},
    };
    double absVal = std::abs(value);
    const char* prefix = "";
    double scaled = value;
    if (absVal > 0.0) {
        for (const auto& entry : kPrefixes) {
            if (absVal >= entry.scale * 0.9999) {
                scaled = value / entry.scale;
                prefix = entry.prefix;
                break;
            }
        }
        if (absVal < 1e-15) {
            scaled = value / 1e-15;
            prefix = "f";
        }
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setprecision(precision) << scaled << " " << prefix << unit;
    return oss.str();
}

std::string formatFreq(double hz) {
    return formatEng(hz, "Hz", 6);
}

std::string formatImpedance(double ohms) {
    return formatEng(ohms, "Ohm", 4);
}

std::string formatInductance(double henrys) {
    return formatEng(henrys, "H", 4);
}

std::string formatCapacitance(double farads) {
    return formatEng(farads, "F", 4);
}

}  // namespace vna
