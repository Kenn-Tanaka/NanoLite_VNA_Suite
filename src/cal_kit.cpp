#include "cal_kit.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>

namespace vna {

namespace {

constexpr double kPi = 3.14159265358979323846;

std::filesystem::path u8Path(const std::string& p) {
    return std::filesystem::u8path(p);
}

std::string toUpperAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trimAscii(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

double freqUnitMult(const std::string& u) {
    std::string lu = toLowerAscii(u);
    if (lu == "ghz") return 1e9;
    if (lu == "mhz") return 1e6;
    if (lu == "khz") return 1e3;
    return 1.0;
}

Complex parseTsPair(double v1, double v2, const std::string& fmt) {
    std::string lf = toLowerAscii(fmt);
    if (lf == "ma") {
        return std::polar(v1, v2 * kPi / 180.0);
    }
    if (lf == "db") {
        return std::polar(std::pow(10.0, v1 / 20.0), v2 * kPi / 180.0);
    }
    return Complex(v1, v2);
}

void computeOffsetLineParams(
    double freqHz,
    double delayPs,
    double lossGOhmPerSec,
    double offsetZ0Ohm,
    double sysZ0Ohm,
    Complex& outGamma1,
    Complex& outExpNegGammaL,
    Complex& outZc) {
    const double zOff = (offsetZ0Ohm > 0.0 && std::isfinite(offsetZ0Ohm)) ? offsetZ0Ohm : sysZ0Ohm;
    const double tau = delayPs * 1e-12;
    const double loss = std::max(0.0, lossGOhmPerSec) * 1e9;  // Ohm/s at 1 GHz

    if (freqHz <= 0.0 || !std::isfinite(freqHz)) {
        outZc = Complex(zOff, 0.0);
        outGamma1 = (zOff - sysZ0Ohm) / (zOff + sysZ0Ohm);
        outExpNegGammaL = Complex(1.0, 0.0);
        return;
    }

    const double sqrtFGHz = std::sqrt(freqHz / 1e9);
    const double alphaL = (loss * tau / (2.0 * zOff)) * sqrtFGHz;
    const double betaL = 2.0 * kPi * freqHz * tau + alphaL;
    const Complex gammaL(alphaL, betaL);

    const double zSkin = (loss / (4.0 * kPi * freqHz)) * sqrtFGHz;
    outZc = Complex(zOff + zSkin, -zSkin);
    outGamma1 = (outZc - sysZ0Ohm) / (outZc + sysZ0Ohm);
    outExpNegGammaL = std::exp(-gammaL);
}

bool parseKeyValueCalKit(const std::string& content, CalKitDefinition& outKit) {
    // Supports INI / NanoVNA-Saver / key=value text calkit files
    CalKitDefinition kit = makeIdealCalKit(50.0);
    kit.name = "Imported Kit";
    bool anyMatched = false;

    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = trimAscii(line);
        if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') continue;
        size_t eq = t.find_first_of("=:");
        if (eq == std::string::npos) continue;
        std::string key = toLowerAscii(trimAscii(t.substr(0, eq)));
        std::string valStr = trimAscii(t.substr(eq + 1));

        auto parseNum = [&](double& dst) -> bool {
            std::istringstream vss(valStr);
            vss.imbue(std::locale::classic());
            double d = 0.0;
            if (vss >> d && std::isfinite(d)) {
                dst = d;
                return true;
            }
            return false;
        };

        if (key == "name" || key == "kit_name") {
            kit.name = valStr;
            anyMatched = true;
        } else if (key == "openc0" || key == "open_c0" || key == "c0") {
            if (parseNum(kit.openStd.c0_fF)) {
                if (std::abs(kit.openStd.c0_fF) > 0.0 && std::abs(kit.openStd.c0_fF) < 1e-6) {
                    kit.openStd.c0_fF *= 1e15;  // raw Farads -> fF
                }
                kit.openStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "openc1" || key == "open_c1" || key == "c1") {
            if (parseNum(kit.openStd.c1_e27)) {
                if (std::abs(kit.openStd.c1_e27) > 0.0 && std::abs(kit.openStd.c1_e27) < 1e-12) {
                    kit.openStd.c1_e27 *= 1e27;
                }
                kit.openStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "openc2" || key == "open_c2" || key == "c2") {
            if (parseNum(kit.openStd.c2_e36)) {
                if (std::abs(kit.openStd.c2_e36) > 0.0 && std::abs(kit.openStd.c2_e36) < 1e-18) {
                    kit.openStd.c2_e36 *= 1e36;
                }
                kit.openStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "openc3" || key == "open_c3" || key == "c3") {
            if (parseNum(kit.openStd.c3_e45)) {
                if (std::abs(kit.openStd.c3_e45) > 0.0 && std::abs(kit.openStd.c3_e45) < 1e-24) {
                    kit.openStd.c3_e45 *= 1e45;
                }
                kit.openStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "openoffsetdelay" || key == "open_delay_ps" || key == "open_offset_delay") {
            double v = 0.0;
            if (parseNum(v)) {
                kit.openStd.offsetDelayPs = (std::abs(v) > 0.0 && std::abs(v) < 1e-5) ? (v * 1e12) : v;
                kit.openStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "openloss" || key == "open_loss") {
            if (parseNum(kit.openStd.offsetLossGOhmPerSec)) {
                kit.openStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "shortl0" || key == "short_l0" || key == "l0") {
            if (parseNum(kit.shortStd.l0_pH)) {
                if (std::abs(kit.shortStd.l0_pH) > 0.0 && std::abs(kit.shortStd.l0_pH) < 1e-6) {
                    kit.shortStd.l0_pH *= 1e12;
                }
                kit.shortStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "shortl1" || key == "short_l1" || key == "l1") {
            if (parseNum(kit.shortStd.l1_e24)) {
                if (std::abs(kit.shortStd.l1_e24) > 0.0 && std::abs(kit.shortStd.l1_e24) < 1e-12) {
                    kit.shortStd.l1_e24 *= 1e24;
                }
                kit.shortStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "shortl2" || key == "short_l2" || key == "l2") {
            if (parseNum(kit.shortStd.l2_e33)) {
                if (std::abs(kit.shortStd.l2_e33) > 0.0 && std::abs(kit.shortStd.l2_e33) < 1e-18) {
                    kit.shortStd.l2_e33 *= 1e33;
                }
                kit.shortStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "shortl3" || key == "short_l3" || key == "l3") {
            if (parseNum(kit.shortStd.l3_e42)) {
                if (std::abs(kit.shortStd.l3_e42) > 0.0 && std::abs(kit.shortStd.l3_e42) < 1e-24) {
                    kit.shortStd.l3_e42 *= 1e42;
                }
                kit.shortStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "shortoffsetdelay" || key == "short_delay_ps" || key == "short_offset_delay") {
            double v = 0.0;
            if (parseNum(v)) {
                kit.shortStd.offsetDelayPs = (std::abs(v) > 0.0 && std::abs(v) < 1e-5) ? (v * 1e12) : v;
                kit.shortStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "shortloss" || key == "short_loss") {
            if (parseNum(kit.shortStd.offsetLossGOhmPerSec)) {
                kit.shortStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "loadr" || key == "load_r") {
            if (parseNum(kit.loadStd.loadR_Ohm)) {
                kit.loadStd.arbitraryImpedance = true;
                kit.loadStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "loadl" || key == "load_l") {
            if (parseNum(kit.loadStd.loadL_pH)) {
                if (std::abs(kit.loadStd.loadL_pH) > 0.0 && std::abs(kit.loadStd.loadL_pH) < 1e-6) {
                    kit.loadStd.loadL_pH *= 1e12;
                }
                kit.loadStd.arbitraryImpedance = true;
                kit.loadStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "loadc" || key == "load_c") {
            if (parseNum(kit.loadStd.loadC_fF)) {
                if (std::abs(kit.loadStd.loadC_fF) > 0.0 && std::abs(kit.loadStd.loadC_fF) < 1e-6) {
                    kit.loadStd.loadC_fF *= 1e15;
                }
                kit.loadStd.arbitraryImpedance = true;
                kit.loadStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        } else if (key == "throughdelay" || key == "throughoffsetdelay" || key == "thru_delay_ps") {
            double v = 0.0;
            if (parseNum(v)) {
                kit.thruStd.offsetDelayPs = (std::abs(v) > 0.0 && std::abs(v) < 1e-5) ? (v * 1e12) : v;
                kit.thruStd.source = CalStdSource::Parametric;
                anyMatched = true;
            }
        }
    }

    if (anyMatched) {
        outKit = std::move(kit);
    }
    return anyMatched;
}

}  // namespace

std::string connectorSexToString(ConnectorSex sex) {
    switch (sex) {
        case ConnectorSex::Male: return "MALE";
        case ConnectorSex::Female: return "FEMALE";
        default: return "NONE";
    }
}

ConnectorSex connectorSexFromString(const std::string& s) {
    std::string u = toUpperAscii(trimAscii(s));
    if (u == "MALE" || u == "M") return ConnectorSex::Male;
    if (u == "FEMALE" || u == "F") return ConnectorSex::Female;
    return ConnectorSex::None;
}

std::string calStdKindToString(CalStdKind kind) {
    switch (kind) {
        case CalStdKind::Open: return "OPEN";
        case CalStdKind::Short: return "SHORT";
        case CalStdKind::Load: return "LOAD";
        case CalStdKind::Thru: return "THRU";
        case CalStdKind::Line: return "LINE";
    }
    return "OPEN";
}

CalStdKind calStdKindFromString(const std::string& s) {
    std::string u = toUpperAscii(trimAscii(s));
    if (u == "SHORT") return CalStdKind::Short;
    if (u == "LOAD" || u == "MATCH" || u == "BROADBAND") return CalStdKind::Load;
    if (u == "THRU" || u == "THROUGH") return CalStdKind::Thru;
    if (u == "LINE") return CalStdKind::Line;
    return CalStdKind::Open;
}

std::string calStdSourceToString(CalStdSource src) {
    switch (src) {
        case CalStdSource::Parametric: return "PARAMETRIC";
        case CalStdSource::DataBased: return "DATABASED";
        default: return "IDEAL";
    }
}

CalStdSource calStdSourceFromString(const std::string& s) {
    std::string u = toUpperAscii(trimAscii(s));
    if (u == "PARAMETRIC" || u == "POLYNOMIAL") return CalStdSource::Parametric;
    if (u == "DATABASED" || u == "DATA_BASED" || u == "TOUCHSTONE") return CalStdSource::DataBased;
    return CalStdSource::Ideal;
}

bool loadTouchstoneData(const std::string& utf8Path, TouchstoneData& out, std::string& err) {
    std::ifstream ifs(u8Path(utf8Path));
    if (!ifs) {
        err = "Failed to open Touchstone file: " + utf8Path;
        return false;
    }

    std::string freqUnit = "hz";
    std::string fmt = "ri";
    double refR = 50.0;
    std::vector<double> tokens;

    std::string ext = toLowerAscii(u8Path(utf8Path).extension().u8string());
    int hintCols = (ext == ".s1p") ? 3 : ((ext == ".s2p") ? 9 : 0);
    int detectedCols = 0;

    std::string line;
    while (std::getline(ifs, line)) {
        size_t excl = line.find('!');
        if (excl != std::string::npos) line = line.substr(0, excl);
        line = trimAscii(line);
        if (line.empty()) continue;

        if (line[0] == '#') {
            std::istringstream iss(line.substr(1));
            iss.imbue(std::locale::classic());
            std::string tok;
            while (iss >> tok) {
                std::string lt = toLowerAscii(tok);
                if (lt == "hz" || lt == "khz" || lt == "mhz" || lt == "ghz") {
                    freqUnit = lt;
                } else if (lt == "ri" || lt == "ma" || lt == "db") {
                    fmt = lt;
                } else if (lt == "r") {
                    double rVal = 50.0;
                    if (iss >> rVal && rVal > 0.0) refR = rVal;
                }
            }
            continue;
        }
        if (line.rfind("[", 0) == 0) continue;

        std::istringstream iss(line);
        iss.imbue(std::locale::classic());
        double v = 0.0;
        int lineCount = 0;
        while (iss >> v) {
            tokens.push_back(v);
            ++lineCount;
        }
        if (detectedCols == 0 && (lineCount == 3 || lineCount == 9)) {
            detectedCols = lineCount;
        }
    }

    int colsPerPoint = (detectedCols == 3 || detectedCols == 9) ? detectedCols : hintCols;
    if (colsPerPoint == 0) {
        if (!tokens.empty() && tokens.size() % 9 == 0) colsPerPoint = 9;
        else if (!tokens.empty() && tokens.size() % 3 == 0) colsPerPoint = 3;
    }
    if (colsPerPoint != 3 && colsPerPoint != 9) {
        err = "Unsupported or ambiguous Touchstone column layout: " + utf8Path;
        return false;
    }

    const size_t nPts = tokens.size() / static_cast<size_t>(colsPerPoint);
    if (nPts == 0) {
        err = "No frequency points found in Touchstone file: " + utf8Path;
        return false;
    }

    const double mult = freqUnitMult(freqUnit);
    TouchstoneData res;
    res.refZ0Ohm = refR;
    res.is2Port = (colsPerPoint == 9);
    res.freqHz.reserve(nPts);
    res.s11.reserve(nPts);
    if (res.is2Port) {
        res.s21.reserve(nPts);
        res.s12.reserve(nPts);
        res.s22.reserve(nPts);
    }

    for (size_t i = 0; i < nPts; ++i) {
        const size_t base = i * static_cast<size_t>(colsPerPoint);
        const double fHz = tokens[base] * mult;
        if (!std::isfinite(fHz) || fHz < 0.0) continue;
        res.freqHz.push_back(fHz);
        res.s11.push_back(parseTsPair(tokens[base + 1], tokens[base + 2], fmt));
        if (res.is2Port) {
            // Standard Touchstone .s2p order: Freq S11 S21 S12 S22
            res.s21.push_back(parseTsPair(tokens[base + 3], tokens[base + 4], fmt));
            res.s12.push_back(parseTsPair(tokens[base + 5], tokens[base + 6], fmt));
            res.s22.push_back(parseTsPair(tokens[base + 7], tokens[base + 8], fmt));
        }
    }

    if (res.freqHz.empty()) {
        err = "No valid finite data points in Touchstone file: " + utf8Path;
        return false;
    }
    out = std::move(res);
    return true;
}

bool saveTouchstone1Port(
    const std::string& utf8Path,
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    double z0Ohm,
    std::string& err) {
    if (freqHz.empty() || s11.size() != freqHz.size()) {
        err = "Invalid 1-port data size for Touchstone export.";
        return false;
    }
    std::ofstream ofs(u8Path(utf8Path));
    if (!ofs) {
        err = "Failed to open .s1p file for writing: " + utf8Path;
        return false;
    }
    ofs.imbue(std::locale::classic());
    ofs << "! NanoLite VNA Suite Standard/Trace Export\n";
    ofs << "# Hz S RI R " << std::fixed << std::setprecision(6) << z0Ohm << "\n";
    ofs << std::scientific << std::setprecision(15);
    for (size_t i = 0; i < freqHz.size(); ++i) {
        ofs << freqHz[i] << " " << s11[i].real() << " " << s11[i].imag() << "\n";
    }
    return true;
}

bool saveTouchstone2PortFull(
    const std::string& utf8Path,
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    const std::vector<Complex>& s21,
    const std::vector<Complex>& s12,
    const std::vector<Complex>& s22,
    double z0Ohm,
    std::string& err) {
    const size_t n = freqHz.size();
    if (n == 0 || s11.size() != n || s21.size() != n || s12.size() != n || s22.size() != n) {
        err = "Invalid 2-port data size for Touchstone export.";
        return false;
    }
    std::ofstream ofs(u8Path(utf8Path));
    if (!ofs) {
        err = "Failed to open .s2p file for writing: " + utf8Path;
        return false;
    }
    ofs.imbue(std::locale::classic());
    ofs << "! NanoLite VNA Suite 2-Port Touchstone Export\n";
    ofs << "# Hz S RI R " << std::fixed << std::setprecision(6) << z0Ohm << "\n";
    ofs << std::scientific << std::setprecision(15);
    for (size_t i = 0; i < n; ++i) {
        ofs << freqHz[i] << " "
            << s11[i].real() << " " << s11[i].imag() << " "
            << s21[i].real() << " " << s21[i].imag() << " "
            << s12[i].real() << " " << s12[i].imag() << " "
            << s22[i].real() << " " << s22[i].imag() << "\n";
    }
    return true;
}

Complex renormalizeGamma1Port(Complex gamma, double fromZ0, double toZ0) {
    if (fromZ0 <= 0.0 || toZ0 <= 0.0 || std::abs(fromZ0 - toZ0) <= 1e-12) {
        return gamma;
    }
    const double r = (toZ0 - fromZ0) / (toZ0 + fromZ0);
    const Complex denom = 1.0 - r * gamma;
    if (std::abs(denom) <= 1e-15) {
        return gamma;
    }
    return (gamma - r) / denom;
}

TwoPortS renormalizeTwoPortS(const TwoPortS& s, double fromZ0, double toZ0) {
    if (fromZ0 <= 0.0 || toZ0 <= 0.0 || std::abs(fromZ0 - toZ0) <= 1e-12) {
        return s;
    }
    // Exact S_new = (S - r*I) * (I - r*S)^(-1)
    const double r = (toZ0 - fromZ0) / (toZ0 + fromZ0);
    const Complex a11 = 1.0 - r * s.s11;
    const Complex a12 = -r * s.s12;
    const Complex a21 = -r * s.s21;
    const Complex a22 = 1.0 - r * s.s22;
    const Complex detA = a11 * a22 - a12 * a21;
    if (std::abs(detA) <= 1e-15) {
        return s;
    }
    const Complex inv11 = a22 / detA;
    const Complex inv12 = -a12 / detA;
    const Complex inv21 = -a21 / detA;
    const Complex inv22 = a11 / detA;

    const Complex b11 = s.s11 - r;
    const Complex b12 = s.s12;
    const Complex b21 = s.s21;
    const Complex b22 = s.s22 - r;

    TwoPortS out;
    out.s11 = b11 * inv11 + b12 * inv21;
    out.s12 = b11 * inv12 + b12 * inv22;
    out.s21 = b21 * inv11 + b22 * inv21;
    out.s22 = b21 * inv12 + b22 * inv22;
    return out;
}

Complex interpComplexPolarUnwrapped(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& vals,
    double targetFreqHz) {
    if (freqHz.empty() || vals.empty()) {
        return {0.0, 0.0};
    }
    if (targetFreqHz <= freqHz.front() || freqHz.size() == 1) {
        return vals.front();
    }
    if (targetFreqHz >= freqHz.back()) {
        return vals.back();
    }
    auto it = std::lower_bound(freqHz.begin(), freqHz.end(), targetFreqHz);
    size_t idx = static_cast<size_t>(it - freqHz.begin());
    if (idx == 0) {
        return vals[0];
    }
    const double f0 = freqHz[idx - 1];
    const double f1 = freqHz[idx];
    const double t = (f1 > f0) ? (targetFreqHz - f0) / (f1 - f0) : 0.0;

    const Complex v0 = vals[idx - 1];
    const Complex v1 = vals[idx];
    const double m0 = std::abs(v0);
    const double m1 = std::abs(v1);
    if (m0 < 1e-4 || m1 < 1e-4) {
        return v0 * (1.0 - t) + v1 * t;
    }
    const double a0 = std::arg(v0);
    const double a1 = std::arg(v1);
    const double da = std::remainder(a1 - a0, 2.0 * kPi);
    return std::polar(m0 * (1.0 - t) + m1 * t, a0 + t * da);
}

CalStandardDef CalStandardDef::makeIdeal(CalStdKind k) {
    CalStandardDef d;
    d.kind = k;
    d.source = CalStdSource::Ideal;
    d.label = calStdKindToString(k);
    d.offsetZ0Ohm = 50.0;
    d.loadR_Ohm = 50.0;
    return d;
}

bool CalStandardDef::setFromTouchstoneFile(const std::string& utf8Path, std::string& err) {
    TouchstoneData ts;
    if (!loadTouchstoneData(utf8Path, ts, err)) {
        return false;
    }
    if ((kind == CalStdKind::Thru || kind == CalStdKind::Line) && !ts.is2Port) {
        err = "Thru/Line data-based standard requires a 2-port (.s2p) Touchstone file.";
        return false;
    }
    source = CalStdSource::DataBased;
    dataFilePath = utf8Path;
    dataRefZ0Ohm = ts.refZ0Ohm;
    dataIs2Port = ts.is2Port;
    dataFreqHz = std::move(ts.freqHz);
    dataS11 = std::move(ts.s11);
    dataS21 = std::move(ts.s21);
    dataS12 = std::move(ts.s12);
    dataS22 = std::move(ts.s22);
    if (!dataFreqHz.empty()) {
        fMinHz = dataFreqHz.front();
        fMaxHz = dataFreqHz.back();
    }
    return true;
}

void CalStandardDef::setFromMeasured1Port(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& gamma,
    double refZ0Ohm,
    const std::string& labelStr) {
    source = CalStdSource::DataBased;
    label = labelStr;
    dataFilePath = "<captured>";
    dataRefZ0Ohm = (refZ0Ohm > 0.0) ? refZ0Ohm : 50.0;
    dataIs2Port = false;
    dataFreqHz = freqHz;
    dataS11 = gamma;
    dataS21.clear();
    dataS12.clear();
    dataS22.clear();
    if (!dataFreqHz.empty()) {
        fMinHz = dataFreqHz.front();
        fMaxHz = dataFreqHz.back();
    }
}

void CalStandardDef::setFromMeasured2Port(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    const std::vector<Complex>& s21,
    const std::vector<Complex>& s12,
    const std::vector<Complex>& s22,
    double refZ0Ohm,
    const std::string& labelStr) {
    source = CalStdSource::DataBased;
    label = labelStr;
    dataFilePath = "<captured>";
    dataRefZ0Ohm = (refZ0Ohm > 0.0) ? refZ0Ohm : 50.0;
    dataIs2Port = true;
    dataFreqHz = freqHz;
    dataS11 = s11;
    dataS21 = s21;
    dataS12 = s12;
    dataS22 = s22;
    if (!dataFreqHz.empty()) {
        fMinHz = dataFreqHz.front();
        fMaxHz = dataFreqHz.back();
    }
}

bool CalStandardDef::isFreqInSupportedRange(double freqHz) const {
    if (source == CalStdSource::Ideal) return true;
    if (source == CalStdSource::DataBased && !dataFreqHz.empty()) {
        return freqHz >= dataFreqHz.front() * 0.9999 && freqHz <= dataFreqHz.back() * 1.0001;
    }
    return freqHz >= fMinHz - 1.0 && freqHz <= fMaxHz + 1.0;
}

JsonValue CalStandardDef::toJson(bool includeInlineData) const {
    JsonValue j = JsonValue::makeObject();
    if (stdNo > 0) j.set("std_no", stdNo);
    j.set("kind", calStdKindToString(kind));
    j.set("source", calStdSourceToString(source));
    if (!label.empty()) j.set("label", label);
    if (!description.empty()) j.set("description", description);
    if (!connector.empty()) j.set("connector", connector);
    j.set("sex", connectorSexToString(sex));
    j.set("f_min_mhz", fMinHz / 1e6);
    j.set("f_max_mhz", fMaxHz / 1e6);

    j.set("offset_delay_ps", offsetDelayPs);
    j.set("offset_loss_gohm_per_s", offsetLossGOhmPerSec);
    j.set("offset_z0_ohm", offsetZ0Ohm);

    if (kind == CalStdKind::Open) {
        j.set("c0_ff", c0_fF);
        j.set("c1_e27", c1_e27);
        j.set("c2_e36", c2_e36);
        j.set("c3_e45", c3_e45);
    } else if (kind == CalStdKind::Short) {
        j.set("l0_ph", l0_pH);
        j.set("l1_e24", l1_e24);
        j.set("l2_e33", l2_e33);
        j.set("l3_e42", l3_e42);
    } else if (kind == CalStdKind::Load) {
        j.set("arbitrary_impedance", arbitraryImpedance);
        j.set("load_r_ohm", loadR_Ohm);
        j.set("load_l_ph", loadL_pH);
        j.set("load_c_ff", loadC_fF);
    }

    if (source == CalStdSource::DataBased) {
        if (!dataFilePath.empty()) {
            j.set("data_file", dataFilePath);
        }
        j.set("data_ref_z0_ohm", dataRefZ0Ohm);
        j.set("data_is_2port", dataIs2Port);
        if (includeInlineData || dataFilePath.empty() || dataFilePath == "<captured>") {
            JsonValue pts = JsonValue::makeArray();
            for (size_t i = 0; i < dataFreqHz.size(); ++i) {
                JsonValue row = JsonValue::makeArray();
                row.push(dataFreqHz[i]);
                row.push(dataS11[i].real());
                row.push(dataS11[i].imag());
                if (dataIs2Port && i < dataS21.size() && i < dataS12.size() && i < dataS22.size()) {
                    row.push(dataS21[i].real());
                    row.push(dataS21[i].imag());
                    row.push(dataS12[i].real());
                    row.push(dataS12[i].imag());
                    row.push(dataS22[i].real());
                    row.push(dataS22[i].imag());
                }
                pts.push(std::move(row));
            }
            j.set("data_points", std::move(pts));
        }
    }
    return j;
}

bool CalStandardDef::fromJson(const JsonValue& j, const std::string& baseDirUtf8, std::string& err) {
    if (!j.isObject()) {
        err = "Standard definition must be a JSON object.";
        return false;
    }
    if (const auto* v = j.find("std_no"); v && v->isNumber()) stdNo = static_cast<int>(v->asInt(0));
    if (const auto* v = j.find("kind"); v && v->isString()) kind = calStdKindFromString(v->asString());
    if (const auto* v = j.find("source"); v && v->isString()) source = calStdSourceFromString(v->asString());
    if (const auto* v = j.find("label"); v && v->isString()) label = v->asString();
    if (const auto* v = j.find("description"); v && v->isString()) description = v->asString();
    if (const auto* v = j.find("connector"); v && v->isString()) connector = v->asString();
    if (const auto* v = j.find("sex"); v && v->isString()) sex = connectorSexFromString(v->asString());
    if (const auto* v = j.find("f_min_mhz"); v && v->isNumber()) fMinHz = v->asDouble(0.0) * 1e6;
    if (const auto* v = j.find("f_max_mhz"); v && v->isNumber()) fMaxHz = v->asDouble(999000.0) * 1e6;

    if (const auto* v = j.find("offset_delay_ps"); v && v->isNumber()) {
        offsetDelayPs = v->asDouble(0.0);
    } else if (const auto* vs = j.find("offset_delay_s"); vs && vs->isNumber()) {
        offsetDelayPs = vs->asDouble(0.0) * 1e12;
    }
    if (const auto* v = j.find("offset_loss_gohm_per_s"); v && v->isNumber()) {
        offsetLossGOhmPerSec = v->asDouble(0.0);
    }
    if (const auto* v = j.find("offset_z0_ohm"); v && v->isNumber()) {
        offsetZ0Ohm = v->asDouble(50.0);
    }

    if (const auto* v = j.find("c0_ff"); v && v->isNumber()) c0_fF = v->asDouble(0.0);
    if (const auto* v = j.find("c1_e27"); v && v->isNumber()) c1_e27 = v->asDouble(0.0);
    if (const auto* v = j.find("c2_e36"); v && v->isNumber()) c2_e36 = v->asDouble(0.0);
    if (const auto* v = j.find("c3_e45"); v && v->isNumber()) c3_e45 = v->asDouble(0.0);

    if (const auto* v = j.find("l0_ph"); v && v->isNumber()) l0_pH = v->asDouble(0.0);
    if (const auto* v = j.find("l1_e24"); v && v->isNumber()) l1_e24 = v->asDouble(0.0);
    if (const auto* v = j.find("l2_e33"); v && v->isNumber()) l2_e33 = v->asDouble(0.0);
    if (const auto* v = j.find("l3_e42"); v && v->isNumber()) l3_e42 = v->asDouble(0.0);

    if (const auto* v = j.find("arbitrary_impedance"); v && v->isBool()) arbitraryImpedance = v->asBool(false);
    if (const auto* v = j.find("load_r_ohm"); v && v->isNumber()) loadR_Ohm = v->asDouble(50.0);
    if (const auto* v = j.find("load_l_ph"); v && v->isNumber()) loadL_pH = v->asDouble(0.0);
    if (const auto* v = j.find("load_c_ff"); v && v->isNumber()) loadC_fF = v->asDouble(0.0);

    if (source == CalStdSource::DataBased) {
        if (const auto* vr = j.find("data_ref_z0_ohm"); vr && vr->isNumber()) {
            dataRefZ0Ohm = vr->asDouble(50.0);
        }
        if (const auto* v2 = j.find("data_is_2port"); v2 && v2->isBool()) {
            dataIs2Port = v2->asBool(false);
        }
        if (const auto* vf = j.find("data_file"); vf && vf->isString()) {
            dataFilePath = vf->asString();
        }

        const auto* pts = j.find("data_points");
        if (pts && pts->isArray() && !pts->asArray().empty()) {
            dataFreqHz.clear();
            dataS11.clear();
            dataS21.clear();
            dataS12.clear();
            dataS22.clear();
            for (const auto& rowVal : pts->asArray()) {
                if (!rowVal.isArray()) continue;
                const auto& r = rowVal.asArray();
                if (r.size() < 3) continue;
                dataFreqHz.push_back(r[0].asDouble());
                dataS11.emplace_back(r[1].asDouble(), r[2].asDouble());
                if (r.size() >= 9) {
                    dataIs2Port = true;
                    dataS21.emplace_back(r[3].asDouble(), r[4].asDouble());
                    dataS12.emplace_back(r[5].asDouble(), r[6].asDouble());
                    dataS22.emplace_back(r[7].asDouble(), r[8].asDouble());
                }
            }
        } else if (!dataFilePath.empty() && dataFilePath != "<captured>") {
            std::filesystem::path p = u8Path(dataFilePath);
            if (p.is_relative() && !baseDirUtf8.empty()) {
                p = u8Path(baseDirUtf8) / p;
            }
            if (!setFromTouchstoneFile(p.u8string(), err)) {
                return false;
            }
        }
    }

    return true;
}

Complex evalStandardGamma1Port(const CalStandardDef& std, double freqHz, double sysZ0Ohm) {
    const double zRef = (sysZ0Ohm > 0.0 && std::isfinite(sysZ0Ohm)) ? sysZ0Ohm : 50.0;

    if (std.source == CalStdSource::Ideal) {
        if (std.kind == CalStdKind::Open) return Complex(1.0, 0.0);
        if (std.kind == CalStdKind::Short) return Complex(-1.0, 0.0);
        return Complex(0.0, 0.0);
    }

    if (std.source == CalStdSource::DataBased) {
        if (std.dataFreqHz.empty() || std.dataS11.empty()) {
            if (std.kind == CalStdKind::Open) return Complex(1.0, 0.0);
            if (std.kind == CalStdKind::Short) return Complex(-1.0, 0.0);
            return Complex(0.0, 0.0);
        }
        Complex g = interpComplexPolarUnwrapped(std.dataFreqHz, std.dataS11, freqHz);
        return renormalizeGamma1Port(g, std.dataRefZ0Ohm, zRef);
    }

    // Parametric (Keysight / NanoVNA-Saver polynomial + skin-effect offset transmission line)
    Complex gamma1, expNegGammaL, zc;
    computeOffsetLineParams(
        freqHz,
        std.offsetDelayPs,
        std.offsetLossGOhmPerSec,
        std.offsetZ0Ohm,
        zRef,
        gamma1,
        expNegGammaL,
        zc);

    const double f = std::max(0.0, freqHz);
    const double w = 2.0 * kPi * f;
    Complex gammaT(0.0, 0.0);

    if (std.kind == CalStdKind::Open) {
        const double cFarad = std.c0_fF * 1e-15 +
                              std.c1_e27 * 1e-27 * f +
                              std.c2_e36 * 1e-36 * f * f +
                              std.c3_e45 * 1e-45 * f * f * f;
        const double wc = w * cFarad;
        if (std::abs(wc) <= 1e-30) {
            gammaT = Complex(1.0, 0.0);
        } else {
            const Complex zT(0.0, -1.0 / wc);
            gammaT = (zT - zc) / (zT + zc);
        }
    } else if (std.kind == CalStdKind::Short) {
        const double lHenry = std.l0_pH * 1e-12 +
                              std.l1_e24 * 1e-24 * f +
                              std.l2_e33 * 1e-33 * f * f +
                              std.l3_e42 * 1e-42 * f * f * f;
        const Complex zT(0.0, w * lHenry);
        gammaT = (zT - zc) / (zT + zc);
    } else {
        // Load: Keysight fixed broadband load (when !arbitraryImpedance and L=C=0) matches offsetZ0Ohm
        const double rOhm = std.arbitraryImpedance
                                ? std::max(1e-9, std.loadR_Ohm)
                                : ((std.offsetZ0Ohm > 0.0) ? std.offsetZ0Ohm : zRef);
        const double cFarad = std.loadC_fF * 1e-15;
        const double lHenry = std.loadL_pH * 1e-12;
        const Complex denom(1.0, w * rOhm * cFarad);
        const Complex zT = (rOhm / denom) + Complex(0.0, w * lHenry);
        gammaT = (zT - zc) / (zT + zc);
    }

    const Complex gammaInC = gammaT * expNegGammaL * expNegGammaL;
    const Complex denom = 1.0 + gamma1 * gammaInC;
    if (std::abs(denom) <= 1e-15) {
        return gammaInC;
    }
    return (gamma1 + gammaInC) / denom;
}

TwoPortS evalStandardTwoPort(const CalStandardDef& std, double freqHz, double sysZ0Ohm) {
    const double zRef = (sysZ0Ohm > 0.0 && std::isfinite(sysZ0Ohm)) ? sysZ0Ohm : 50.0;

    if (std.source == CalStdSource::Ideal) {
        return TwoPortS{};
    }

    if (std.source == CalStdSource::DataBased) {
        if (std.dataFreqHz.empty() || !std.dataIs2Port ||
            std.dataS21.size() != std.dataFreqHz.size()) {
            return TwoPortS{};
        }
        TwoPortS raw;
        raw.s11 = interpComplexPolarUnwrapped(std.dataFreqHz, std.dataS11, freqHz);
        raw.s21 = interpComplexPolarUnwrapped(std.dataFreqHz, std.dataS21, freqHz);
        raw.s12 = (std.dataS12.size() == std.dataFreqHz.size())
                      ? interpComplexPolarUnwrapped(std.dataFreqHz, std.dataS12, freqHz)
                      : raw.s21;
        raw.s22 = (std.dataS22.size() == std.dataFreqHz.size())
                      ? interpComplexPolarUnwrapped(std.dataFreqHz, std.dataS22, freqHz)
                      : raw.s11;
        return renormalizeTwoPortS(raw, std.dataRefZ0Ohm, zRef);
    }

    Complex gamma1, p, zc;
    computeOffsetLineParams(
        freqHz,
        std.offsetDelayPs,
        std.offsetLossGOhmPerSec,
        std.offsetZ0Ohm,
        zRef,
        gamma1,
        p,
        zc);

    const Complex p2 = p * p;
    const Complex g2 = gamma1 * gamma1;
    const Complex denom = 1.0 - g2 * p2;
    TwoPortS out;
    if (std::abs(denom) <= 1e-15) {
        out.s11 = out.s22 = Complex(0.0, 0.0);
        out.s21 = out.s12 = p;
        return out;
    }
    out.s11 = gamma1 * (1.0 - p2) / denom;
    out.s22 = out.s11;
    out.s21 = (1.0 - g2) * p / denom;
    out.s12 = out.s21;
    return out;
}

bool CalKitDefinition::hasSexedStandards() const {
    for (const auto& s : standardsCatalog) {
        if (s.sex == ConnectorSex::Male || s.sex == ConnectorSex::Female) {
            return true;
        }
    }
    return false;
}

bool CalKitDefinition::applyGenderSelection(ConnectorSex gender) {
    if (standardsCatalog.empty()) {
        selectedGender = gender;
        return false;
    }
    auto findStd = [&](CalStdKind k, ConnectorSex pref) -> const CalStandardDef* {
        for (const auto& s : standardsCatalog) {
            if (s.kind == k && s.sex == pref) return &s;
        }
        for (const auto& s : standardsCatalog) {
            if (s.kind == k && s.sex == ConnectorSex::None) return &s;
        }
        for (const auto& s : standardsCatalog) {
            if (s.kind == k) return &s;
        }
        return nullptr;
    };

    bool updated = false;
    if (const auto* o = findStd(CalStdKind::Open, gender)) {
        openStd = *o;
        updated = true;
    }
    if (const auto* sh = findStd(CalStdKind::Short, gender)) {
        shortStd = *sh;
        updated = true;
    }
    if (const auto* ld = findStd(CalStdKind::Load, gender)) {
        loadStd = *ld;
        updated = true;
    }
    if (const auto* th = findStd(CalStdKind::Thru, ConnectorSex::None)) {
        thruStd = *th;
        updated = true;
    }
    selectedGender = gender;
    return updated;
}

bool CalKitDefinition::checkSweepFreqWarnings(double startHz, double stopHz, std::string& outWarning) const {
    outWarning.clear();
    const CalStandardDef* stds[4] = {&openStd, &shortStd, &loadStd, &thruStd};
    const char* names[4] = {"Open", "Short", "Load", "Thru"};
    for (int i = 0; i < 4; ++i) {
        if (!stds[i]->isFreqInSupportedRange(startHz) || !stds[i]->isFreqInSupportedRange(stopHz)) {
            if (!outWarning.empty()) outWarning += "; ";
            outWarning += std::string(names[i]) + " standard data range [" +
                          std::to_string(static_cast<int>(std::llround(stds[i]->fMinHz / 1e6))) + "-" +
                          std::to_string(static_cast<int>(std::llround(stds[i]->fMaxHz / 1e6))) +
                          " MHz] does not cover sweep";
        }
    }
    return !outWarning.empty();
}

JsonValue CalKitDefinition::toJson(bool includeInlineData) const {
    JsonValue j = JsonValue::makeObject();
    j.set("format", "nanovna_v2_calkit");
    j.set("version", 1);
    j.set("name", name);
    if (!description.empty()) j.set("description", description);
    if (!sourceDocument.empty()) j.set("source_document", sourceDocument);
    if (!connector.empty()) j.set("connector", connector);
    j.set("ref_z0_ohm", refZ0Ohm);
    j.set("enhanced_response", enhancedResponse);
    j.set("selected_gender", connectorSexToString(selectedGender));

    JsonValue act = JsonValue::makeObject();
    act.set("open", openStd.toJson(includeInlineData));
    act.set("short", shortStd.toJson(includeInlineData));
    act.set("load", loadStd.toJson(includeInlineData));
    act.set("thru", thruStd.toJson(includeInlineData));
    j.set("active_standards", std::move(act));

    if (!standardsCatalog.empty()) {
        JsonValue cat = JsonValue::makeArray();
        for (const auto& s : standardsCatalog) {
            cat.push(s.toJson(includeInlineData));
        }
        j.set("standards_catalog", std::move(cat));
    }
    if (soltClassAssignments.isObject() && !soltClassAssignments.asObject().empty()) {
        j.set("solt_class_assignments", soltClassAssignments);
    }
    return j;
}

bool CalKitDefinition::fromJson(const JsonValue& j, const std::string& baseDirUtf8, std::string& err) {
    if (!j.isObject()) {
        err = "Calibration kit JSON root must be an object.";
        return false;
    }
    CalKitDefinition tmp = makeIdealCalKit(50.0);
    if (const auto* v = j.find("name"); v && v->isString()) tmp.name = v->asString();
    if (const auto* v = j.find("description"); v && v->isString()) tmp.description = v->asString();
    if (const auto* v = j.find("source_document"); v && v->isString()) tmp.sourceDocument = v->asString();
    if (const auto* v = j.find("connector"); v && v->isString()) tmp.connector = v->asString();
    if (const auto* v = j.find("ref_z0_ohm"); v && v->isNumber()) tmp.refZ0Ohm = v->asDouble(50.0);
    if (const auto* v = j.find("enhanced_response"); v && v->isBool()) tmp.enhancedResponse = v->asBool(true);
    if (const auto* v = j.find("selected_gender"); v && v->isString()) {
        tmp.selectedGender = connectorSexFromString(v->asString());
    }
    if (const auto* v = j.find("solt_class_assignments"); v && v->isObject()) {
        tmp.soltClassAssignments = *v;
    }

    if (const auto* cat = j.find("standards_catalog"); cat && cat->isArray()) {
        for (const auto& item : cat->asArray()) {
            CalStandardDef sd;
            if (!sd.fromJson(item, baseDirUtf8, err)) return false;
            tmp.standardsCatalog.push_back(std::move(sd));
        }
    }

    const auto* act = j.find("active_standards");
    if (act && act->isObject()) {
        if (const auto* o = act->find("open")) {
            tmp.openStd.kind = CalStdKind::Open;
            if (!tmp.openStd.fromJson(*o, baseDirUtf8, err)) return false;
        }
        if (const auto* sh = act->find("short")) {
            tmp.shortStd.kind = CalStdKind::Short;
            if (!tmp.shortStd.fromJson(*sh, baseDirUtf8, err)) return false;
        }
        if (const auto* ld = act->find("load")) {
            tmp.loadStd.kind = CalStdKind::Load;
            if (!tmp.loadStd.fromJson(*ld, baseDirUtf8, err)) return false;
        }
        if (const auto* th = act->find("thru")) {
            tmp.thruStd.kind = CalStdKind::Thru;
            if (!tmp.thruStd.fromJson(*th, baseDirUtf8, err)) return false;
        }
    } else if (!tmp.standardsCatalog.empty()) {
        tmp.applyGenderSelection(tmp.selectedGender);
    }

    *this = std::move(tmp);
    return true;
}

bool CalKitDefinition::saveToFile(const std::string& utf8Path, std::string& err, bool includeInlineData) const {
    std::ofstream ofs(u8Path(utf8Path));
    if (!ofs) {
        err = "Failed to open calibration kit file for writing: " + utf8Path;
        return false;
    }
    ofs << serializeJsonPretty(toJson(includeInlineData), 2);
    return true;
}

bool CalKitDefinition::loadFromFile(const std::string& utf8Path, std::string& err) {
    std::ifstream ifs(u8Path(utf8Path));
    if (!ifs) {
        err = "Failed to open calibration kit file: " + utf8Path;
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    const std::string content = ss.str();
    const std::string baseDir = u8Path(utf8Path).parent_path().u8string();

    std::string trimmed = trimAscii(content);
    if (!trimmed.empty() && trimmed.front() == '{') {
        JsonValue root;
        if (!parseJson(content, root, err)) {
            return false;
        }
        return fromJson(root, baseDir, err);
    }

    if (parseKeyValueCalKit(content, *this)) {
        return true;
    }

    err = "Unrecognized calibration kit file format: " + utf8Path;
    return false;
}

CalKitDefinition makeIdealCalKit(double refZ0Ohm) {
    CalKitDefinition kit;
    kit.name = "Ideal";
    kit.description = "Ideal SOLT standards (Open=+1, Short=-1, Load=Z0, Zero-length Thru)";
    kit.connector = "Generic";
    kit.refZ0Ohm = (refZ0Ohm > 0.0) ? refZ0Ohm : 50.0;
    kit.enhancedResponse = false;
    kit.openStd = CalStandardDef::makeIdeal(CalStdKind::Open);
    kit.shortStd = CalStandardDef::makeIdeal(CalStdKind::Short);
    kit.loadStd = CalStandardDef::makeIdeal(CalStdKind::Load);
    kit.loadStd.offsetZ0Ohm = kit.refZ0Ohm;
    kit.loadStd.loadR_Ohm = kit.refZ0Ohm;
    kit.thruStd = CalStandardDef::makeIdeal(CalStdKind::Thru);
    return kit;
}

CalKitDefinition makeKeysight85031BCalKit() {
    // Verbatim from Keysight Calibration Kit Standards Definitions (9922-01521), Page 3
    CalKitDefinition kit;
    kit.name = "Keysight 85031B APC 7";
    kit.description = "Keysight 85031B 7 mm (APC-7) Sexless Calibration Kit";
    kit.sourceDocument = "Keysight Calibration Kit Standards Definitions (9922-01521), Page 3";
    kit.connector = "APC 7";
    kit.refZ0Ohm = 50.0;
    kit.enhancedResponse = true;
    kit.selectedGender = ConnectorSex::None;

    CalStandardDef sLoad;
    sLoad.stdNo = 1;
    sLoad.kind = CalStdKind::Load;
    sLoad.source = CalStdSource::Parametric;
    sLoad.label = "BROADBAND";
    sLoad.description = "APC 7 broadband load";
    sLoad.connector = "APC 7";
    sLoad.sex = ConnectorSex::None;
    sLoad.fMinHz = 0.0;
    sLoad.fMaxHz = 999000.0 * 1e6;
    sLoad.offsetDelayPs = 0.0;
    sLoad.offsetLossGOhmPerSec = 0.7;
    sLoad.offsetZ0Ohm = 50.0;
    sLoad.loadR_Ohm = 50.0;

    CalStandardDef sOpen;
    sOpen.stdNo = 2;
    sOpen.kind = CalStdKind::Open;
    sOpen.source = CalStdSource::Parametric;
    sOpen.label = "OPEN";
    sOpen.description = "APC 7 open";
    sOpen.connector = "APC 7";
    sOpen.sex = ConnectorSex::None;
    sOpen.fMinHz = 0.0;
    sOpen.fMaxHz = 999000.0 * 1e6;
    sOpen.c0_fF = 92.85;
    sOpen.c1_e27 = 0.0;
    sOpen.c2_e36 = 7.2;
    sOpen.c3_e45 = 4.3;
    sOpen.offsetDelayPs = 0.0;
    sOpen.offsetLossGOhmPerSec = 0.7;
    sOpen.offsetZ0Ohm = 50.0;

    CalStandardDef sShort;
    sShort.stdNo = 3;
    sShort.kind = CalStdKind::Short;
    sShort.source = CalStdSource::Parametric;
    sShort.label = "SHORT";
    sShort.description = "APC 7 short";
    sShort.connector = "APC 7";
    sShort.sex = ConnectorSex::None;
    sShort.fMinHz = 0.0;
    sShort.fMaxHz = 999000.0 * 1e6;
    sShort.l0_pH = 0.0;
    sShort.l1_e24 = 0.0;
    sShort.l2_e33 = 0.0;
    sShort.l3_e42 = 0.0;
    sShort.offsetDelayPs = 0.0;
    sShort.offsetLossGOhmPerSec = 0.7;
    sShort.offsetZ0Ohm = 50.0;

    CalStandardDef sThru;
    sThru.stdNo = 4;
    sThru.kind = CalStdKind::Thru;
    sThru.source = CalStdSource::Parametric;
    sThru.label = "THRU";
    sThru.description = "Insertable thru standard";
    sThru.connector = "APC 7";
    sThru.sex = ConnectorSex::None;
    sThru.fMinHz = 0.0;
    sThru.fMaxHz = 999000.0 * 1e6;
    sThru.offsetDelayPs = 0.0;
    sThru.offsetLossGOhmPerSec = 0.7;
    sThru.offsetZ0Ohm = 50.0;

    kit.standardsCatalog = {sLoad, sOpen, sShort, sThru};
    kit.openStd = sOpen;
    kit.shortStd = sShort;
    kit.loadStd = sLoad;
    kit.thruStd = sThru;

    auto mkArr = [](std::initializer_list<int> ids) {
        JsonValue a = JsonValue::makeArray();
        for (int id : ids) a.push(id);
        return a;
    };
    JsonValue cls = JsonValue::makeObject();
    cls.set("S11A", mkArr({2}));
    cls.set("S11B", mkArr({3}));
    cls.set("S11C", mkArr({1}));
    cls.set("S22A", mkArr({2}));
    cls.set("S22B", mkArr({3}));
    cls.set("S22C", mkArr({1}));
    cls.set("FWD_MATCH", mkArr({4}));
    cls.set("FWD_TRAN", mkArr({4}));
    cls.set("REV_MATCH", mkArr({4}));
    cls.set("REV_TRAN", mkArr({4}));
    cls.set("ISOLATION", mkArr({1}));
    kit.soltClassAssignments = std::move(cls);

    return kit;
}

CalKitDefinition makeKeysight85032FCalKit(ConnectorSex defaultGender) {
    // Verbatim from Keysight Calibration Kit Standards Definitions (9922-01521), Pages 6-7
    CalKitDefinition kit;
    kit.name = "Keysight 85032F Type N (50)";
    kit.description = "Keysight 85032F Type N (50 Ohm) Calibration Kit (Male & Female standards)";
    kit.sourceDocument = "Keysight Calibration Kit Standards Definitions (9922-01521), Pages 6-7";
    kit.connector = "Type N (50)";
    kit.refZ0Ohm = 50.0;
    kit.enhancedResponse = true;

    auto mkOpen = [](int no, const char* lbl, const char* desc, ConnectorSex sex, double delayPs) {
        CalStandardDef s;
        s.stdNo = no;
        s.kind = CalStdKind::Open;
        s.source = CalStdSource::Parametric;
        s.label = lbl;
        s.description = desc;
        s.connector = "Type N (50)";
        s.sex = sex;
        s.fMinHz = 0.0;
        s.fMaxHz = 999000.0 * 1e6;
        s.c0_fF = 89.939;
        s.c1_e27 = 2536.800;
        s.c2_e36 = -264.990;
        s.c3_e45 = 13.400;
        s.offsetDelayPs = delayPs;
        s.offsetLossGOhmPerSec = 0.93;
        s.offsetZ0Ohm = 50.0;
        return s;
    };

    auto mkShort = [](int no, const char* lbl, const char* desc, ConnectorSex sex, double z0) {
        CalStandardDef s;
        s.stdNo = no;
        s.kind = CalStdKind::Short;
        s.source = CalStdSource::Parametric;
        s.label = lbl;
        s.description = desc;
        s.connector = "Type N (50)";
        s.sex = sex;
        s.fMinHz = 0.0;
        s.fMaxHz = 999000.0 * 1e6;
        s.l0_pH = 3.3998;
        s.l1_e24 = -496.4808;
        s.l2_e33 = 34.8314;
        s.l3_e42 = -0.7847;
        s.offsetDelayPs = 45.955;
        s.offsetLossGOhmPerSec = 1.087;
        s.offsetZ0Ohm = z0;
        return s;
    };

    auto mkLoad = [](int no, const char* lbl, const char* desc, ConnectorSex sex) {
        CalStandardDef s;
        s.stdNo = no;
        s.kind = CalStdKind::Load;
        s.source = CalStdSource::Parametric;
        s.label = lbl;
        s.description = desc;
        s.connector = "Type N (50)";
        s.sex = sex;
        s.fMinHz = 0.0;
        s.fMaxHz = 999000.0 * 1e6;
        s.offsetDelayPs = 0.0;
        s.offsetLossGOhmPerSec = 0.0;
        s.offsetZ0Ohm = 50.0;
        s.loadR_Ohm = 50.0;
        return s;
    };

    CalStandardDef sShortF = mkShort(1, "SHORT -F-", "Type N (50) female short", ConnectorSex::Female, 49.99);
    CalStandardDef sOpenF = mkOpen(2, "OPEN -F-", "Type N (50) female open", ConnectorSex::Female, 41.170);
    CalStandardDef sLoadM = mkLoad(3, "BROADBAND LOAD -M-", "Type N (50) male broadband load", ConnectorSex::Male);

    CalStandardDef sThru;
    sThru.stdNo = 4;
    sThru.kind = CalStdKind::Thru;
    sThru.source = CalStdSource::Parametric;
    sThru.label = "THRU";
    sThru.description = "Insertable thru standard";
    sThru.connector = "Type N (50)";
    sThru.sex = ConnectorSex::None;
    sThru.fMinHz = 0.0;
    sThru.fMaxHz = 999000.0 * 1e6;
    sThru.offsetDelayPs = 0.0;
    sThru.offsetLossGOhmPerSec = 0.0;
    sThru.offsetZ0Ohm = 50.0;

    CalStandardDef sLoadF = mkLoad(6, "BROADBAND LOAD -F-", "Type N (50) female broadband load", ConnectorSex::Female);
    CalStandardDef sShortM = mkShort(7, "SHORT -M-", "Type N (50) male short", ConnectorSex::Male, 49.992);
    CalStandardDef sOpenM = mkOpen(8, "OPEN -M-", "Type N (50) male open", ConnectorSex::Male, 40.856);

    kit.standardsCatalog = {sShortF, sOpenF, sLoadM, sThru, sLoadF, sShortM, sOpenM};

    auto mkArr = [](std::initializer_list<int> ids) {
        JsonValue a = JsonValue::makeArray();
        for (int id : ids) a.push(id);
        return a;
    };
    JsonValue cls = JsonValue::makeObject();
    cls.set("S11A", mkArr({8, 2}));
    cls.set("S11B", mkArr({7, 1}));
    cls.set("S11C", mkArr({3, 6}));
    cls.set("S22A", mkArr({8, 2}));
    cls.set("S22B", mkArr({7, 1}));
    cls.set("S22C", mkArr({3, 6}));
    cls.set("FWD_MATCH", mkArr({4}));
    cls.set("FWD_TRAN", mkArr({4}));
    cls.set("REV_MATCH", mkArr({4}));
    cls.set("REV_TRAN", mkArr({4}));
    cls.set("ISOLATION", mkArr({3, 6}));
    kit.soltClassAssignments = std::move(cls);

    const ConnectorSex sel = (defaultGender == ConnectorSex::Female) ? ConnectorSex::Female : ConnectorSex::Male;
    kit.applyGenderSelection(sel);
    return kit;
}

CalKitDefinition makeKeysight85033ECalKit(ConnectorSex defaultGender) {
    // Verbatim from Keysight Calibration Kit Standards Definitions (9922-01521), Pages 8-9 (3.5 mm / SMA compatible)
    CalKitDefinition kit;
    kit.name = "Keysight 85033D/E 3.5 mm (SMA)";
    kit.description = "Keysight 85033D/E 3.5 mm Calibration Kit (SMA compatible, Male & Female standards)";
    kit.sourceDocument = "Keysight Calibration Kit Standards Definitions (9922-01521), Pages 8-9";
    kit.connector = "APC 3.5";
    kit.refZ0Ohm = 50.0;
    kit.enhancedResponse = true;

    auto mkOpen = [](int no, const char* lbl, const char* desc, ConnectorSex sex, double loss) {
        CalStandardDef s;
        s.stdNo = no;
        s.kind = CalStdKind::Open;
        s.source = CalStdSource::Parametric;
        s.label = lbl;
        s.description = desc;
        s.connector = "APC 3.5";
        s.sex = sex;
        s.fMinHz = 0.0;
        s.fMaxHz = 999000.0 * 1e6;
        s.c0_fF = 49.433;
        s.c1_e27 = -310.13;
        s.c2_e36 = 23.168;
        s.c3_e45 = -0.15966;
        s.offsetDelayPs = 29.243;
        s.offsetLossGOhmPerSec = loss;
        s.offsetZ0Ohm = 50.0;
        return s;
    };

    auto mkShort = [](int no, const char* lbl, const char* desc, ConnectorSex sex) {
        CalStandardDef s;
        s.stdNo = no;
        s.kind = CalStdKind::Short;
        s.source = CalStdSource::Parametric;
        s.label = lbl;
        s.description = desc;
        s.connector = "APC 3.5";
        s.sex = sex;
        s.fMinHz = 0.0;
        s.fMaxHz = 999000.0 * 1e6;
        s.l0_pH = 2.0765;
        s.l1_e24 = -108.54;
        s.l2_e33 = 2.1705;
        s.l3_e42 = -0.01;
        s.offsetDelayPs = 31.785;
        s.offsetLossGOhmPerSec = 2.36;
        s.offsetZ0Ohm = 50.0;
        return s;
    };

    auto mkLoad = [](int no, const char* lbl, const char* desc, ConnectorSex sex, double loss) {
        CalStandardDef s;
        s.stdNo = no;
        s.kind = CalStdKind::Load;
        s.source = CalStdSource::Parametric;
        s.label = lbl;
        s.description = desc;
        s.connector = "APC 3.5";
        s.sex = sex;
        s.fMinHz = 0.0;
        s.fMaxHz = 999000.0 * 1e6;
        s.offsetDelayPs = 0.0;
        s.offsetLossGOhmPerSec = loss;
        s.offsetZ0Ohm = 50.0;
        s.loadR_Ohm = 50.0;
        return s;
    };

    CalStandardDef sLoadM = mkLoad(1, "BROADBAND LOAD -M-", "3.5 mm male broadband load", ConnectorSex::Male, 2.3);
    CalStandardDef sOpenM = mkOpen(2, "OPEN -M-", "3.5 mm male open", ConnectorSex::Male, 2.2);
    CalStandardDef sShortM = mkShort(3, "SHORT -M-", "3.5 mm male short", ConnectorSex::Male);
    CalStandardDef sLoadF = mkLoad(4, "BROADBAND LOAD -F-", "3.5 mm female broadband load", ConnectorSex::Female, 0.0);
    CalStandardDef sOpenF = mkOpen(5, "OPEN -F-", "3.5 mm female open", ConnectorSex::Female, 2.3);
    CalStandardDef sShortF = mkShort(6, "SHORT -F-", "3.5 mm female short", ConnectorSex::Female);

    CalStandardDef sThru;
    sThru.stdNo = 7;
    sThru.kind = CalStdKind::Thru;
    sThru.source = CalStdSource::Parametric;
    sThru.label = "THRU";
    sThru.description = "Insertable thru standard";
    sThru.connector = "APC 3.5";
    sThru.sex = ConnectorSex::None;
    sThru.fMinHz = 0.0;
    sThru.fMaxHz = 999000.0 * 1e6;
    sThru.offsetDelayPs = 0.0;
    sThru.offsetLossGOhmPerSec = 2.3;
    sThru.offsetZ0Ohm = 50.0;

    kit.standardsCatalog = {sLoadM, sOpenM, sShortM, sLoadF, sOpenF, sShortF, sThru};
    const ConnectorSex sel = (defaultGender == ConnectorSex::Female) ? ConnectorSex::Female : ConnectorSex::Male;
    kit.applyGenderSelection(sel);
    return kit;
}

}  // namespace vna
