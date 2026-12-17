#include "app_version.hpp"
#include "axis_format.hpp"
#include "json_mini.hpp"
#include "manual_render.hpp"
#include "mcp_server.hpp"
#include "nanovna_v2.hpp"
#include "serial_win32.hpp"
#include "vna_math.hpp"
#include "vna_state.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <thread>

using namespace vna;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kC = 299792458.0;

bool near(double a, double b, double tol = 1e-6) {
    return std::abs(a - b) <= tol;
}

bool nearC(Complex a, Complex b, double tol = 1e-6) {
    return std::abs(a - b) <= tol;
}

void testSoltCalibration() {
    const double freqs[3] = {10e6, 50e6, 100e6};
    const Complex e00(0.05, -0.02);
    const Complex e11(0.08, 0.04);
    const Complex e10e01(0.88, -0.10);
    const Complex iso(0.002, 0.001);
    const Complex thru(0.82, -0.15);

    auto simMeas1 = [&](Complex gamma) {
        return e00 + (e10e01 * gamma) / (1.0 - e11 * gamma);
    };

    SweepData openSw, shortSw, loadSw, isoSw, thruSw, dutSw;
    for (double f : freqs) {
        openSw.freqHz.push_back(f);
        openSw.s11Raw.push_back(simMeas1(Complex(1.0, 0.0)));
        openSw.s21Raw.push_back(Complex(0, 0));

        shortSw.freqHz.push_back(f);
        shortSw.s11Raw.push_back(simMeas1(Complex(-1.0, 0.0)));
        shortSw.s21Raw.push_back(Complex(0, 0));

        loadSw.freqHz.push_back(f);
        loadSw.s11Raw.push_back(simMeas1(Complex(0.0, 0.0)));
        loadSw.s21Raw.push_back(Complex(0, 0));

        isoSw.freqHz.push_back(f);
        isoSw.s11Raw.push_back(Complex(0, 0));
        isoSw.s21Raw.push_back(iso);

        thruSw.freqHz.push_back(f);
        thruSw.s11Raw.push_back(Complex(0, 0));
        thruSw.s21Raw.push_back(thru);

        Complex trueS11(0.35, -0.25);
        Complex trueS21(0.45, 0.18);
        dutSw.freqHz.push_back(f);
        dutSw.s11Raw.push_back(simMeas1(trueS11));
        dutSw.s21Raw.push_back(iso + (thru - iso) * trueS21);
    }

    CalibrationData cal;
    cal.setStandard('O', openSw);
    cal.setStandard('S', shortSw);
    cal.setStandard('L', loadSw);
    cal.setStandard('I', isoSw);
    cal.setStandard('T', thruSw);

    SweepData dutCopy = dutSw;
    cal.apply(dutCopy);
    for (size_t i = 0; i < dutCopy.size(); ++i) {
        if (!nearC(dutCopy.s11[i], Complex(0.35, -0.25), 1e-9)) {
            throw std::runtime_error("SOL 1-port calibration mismatch");
        }
        if (!nearC(dutCopy.s21[i], Complex(0.45, 0.18), 1e-9)) {
            throw std::runtime_error("SOLT 2-port calibration mismatch");
        }
    }

    std::string calPath = (std::filesystem::temp_directory_path() / "test_nanovna.cal").string();
    std::string err;
    if (!cal.saveToFile(calPath, err)) {
        throw std::runtime_error("saveToFile failed: " + err);
    }
    CalibrationData loaded;
    if (!loaded.loadFromFile(calPath, err)) {
        throw std::runtime_error("loadFromFile failed: " + err);
    }
    std::filesystem::remove(calPath);

    SweepData dutCopy2 = dutSw;
    loaded.apply(dutCopy2);
    if (!nearC(dutCopy2.s11[1], Complex(0.35, -0.25), 1e-9)) {
        throw std::runtime_error("Reloaded calibration mismatch");
    }
    std::cout << "[PASS] SOLT calibration & .cal persistence\n";
}

void testImpedanceAndSrf() {
    const double z0 = 50.0;
    const double r = 10.0;
    const double l = 100e-9;  // 100 nH
    const double c = 100e-12; // 100 pF -> SRF = 1/(2*pi*sqrt(LC)) = 50.329212 MHz
    const double expectedSrf = 1.0 / (2.0 * kPi * std::sqrt(l * c));

    SweepData sw;
    for (int i = 0; i <= 100; ++i) {
        double f = 10e6 + (90e6 * i) / 100.0;
        double w = 2.0 * kPi * f;
        Complex z(r, w * l - 1.0 / (w * c));
        Complex s11 = (z - z0) / (z + z0);
        Complex s21 = (2.0 * z0) / (2.0 * z0 + z);
        sw.freqHz.push_back(f);
        sw.s11.push_back(s11);
        sw.s21.push_back(s21);
    }

    // Check all 3 methods at f = 20 MHz
    const double fTest = 20e6;
    const double wTest = 2.0 * kPi * fTest;
    Complex zTrue(r, wTest * l - 1.0 / (wTest * c));
    Complex s11Refl = (zTrue - z0) / (zTrue + z0);
    Complex s21Ser = (2.0 * z0) / (2.0 * z0 + zTrue);
    Complex s21Shunt = (2.0 * zTrue) / (2.0 * zTrue + z0);

    auto p1 = computeImpedancePoint(fTest, s11Refl, Complex(0, 0), ImpedanceMethod::S11_Reflection, z0);
    auto p2 = computeImpedancePoint(fTest, Complex(0, 0), s21Ser, ImpedanceMethod::S21_SeriesThru, z0);
    auto p3 = computeImpedancePoint(fTest, Complex(0, 0), s21Shunt, ImpedanceMethod::S21_ShuntThru, z0);

    if (!nearC(p1.z, zTrue, 1e-6) || !nearC(p2.z, zTrue, 1e-6) || !nearC(p3.z, zTrue, 1e-6)) {
        throw std::runtime_error("Impedance conversion mismatch across 3 methods");
    }

    // Check inductive point at 100 MHz
    double fHi = 100e6;
    double wHi = 2.0 * kPi * fHi;
    Complex zHi(5.0, wHi * 200e-9);
    auto pHi = computeImpedancePoint(fHi, (zHi - z0) / (zHi + z0), Complex(0, 0), ImpedanceMethod::S11_Reflection, z0);
    if (!near(pHi.rs, 5.0, 1e-6) || !near(pHi.ls, 200e-9, 1e-14) || !near(pHi.q, (wHi * 200e-9) / 5.0, 1e-5)) {
        throw std::runtime_error("Series Rs/Ls/Q extraction mismatch");
    }

    auto impSweep = computeImpedanceSweep(sw, ImpedanceMethod::S11_Reflection, z0);
    auto srf = findSelfResonantFrequency(impSweep);
    if (!srf.has_value() || !near(*srf, expectedSrf, 1.5e5)) {
        throw std::runtime_error("SRF detection mismatch");
    }
    std::cout << "[PASS] Impedance (S11 Refl / S21 Series / S21 Shunt), LCR, Q/D, SRF="
              << (*srf / 1e6) << " MHz\n";
}

void testTdrAndTouchstone() {
    const double vf = 0.66;
    const double targetDist = 3.0;  // 3.0 m
    std::vector<double> freqs;
    std::vector<Complex> s11;
    for (int i = 0; i < 201; ++i) {
        double f = 1e6 + (1000e6 - 1e6) * i / 200.0;
        double phase = -4.0 * kPi * f * targetDist / (kC * vf);
        freqs.push_back(f);
        s11.push_back(0.5 * std::polar(1.0, phase));
    }

    TdrResult tdr = computeTdr(freqs, s11, vf, WindowType::Hann);
    if (tdr.distanceM.empty() || !near(tdr.peakDistanceM, targetDist, 0.25)) {
        throw std::runtime_error("TDR peak distance mismatch: got " + std::to_string(tdr.peakDistanceM));
    }

    SweepData sw;
    sw.freqHz = freqs;
    sw.s11Raw = s11;
    sw.s21Raw.assign(freqs.size(), Complex(0.8, -0.1));
    sw.s11 = sw.s11Raw;
    sw.s21 = sw.s21Raw;

    std::string s2pPath = (std::filesystem::temp_directory_path() / "test_nanovna.s2p").string();
    std::string err;
    if (!exportTouchstoneS2P(s2pPath, sw, 50.0, err)) {
        throw std::runtime_error("exportTouchstoneS2P failed: " + err);
    }
    SweepData reimported;
    if (!importTouchstone(s2pPath, reimported, err)) {
        throw std::runtime_error("importTouchstone failed: " + err);
    }
    std::filesystem::remove(s2pPath);
    if (reimported.size() != sw.size() || !nearC(reimported.s11[50], sw.s11[50], 1e-6) ||
        !nearC(reimported.s21[50], sw.s21[50], 1e-6)) {
        throw std::runtime_error("Touchstone roundtrip mismatch");
    }
    std::cout << "[PASS] TDR (peak=" << tdr.peakDistanceM << " m) & Touchstone S2P roundtrip\n";
}

void testHardware() {
    auto ports = enumerateComPorts();
    std::string targetPort = "COM7";
    for (const auto& p : ports) {
        if (p.isKnownNanoVna()) {
            targetPort = p.portName;
            break;
        }
    }
    std::cout << "[HW] Connecting to " << targetPort << "...\n";

    NanoVnaV2 dev;
    std::string err;
    if (!dev.connect(targetPort, err)) {
        throw std::runtime_error("Hardware connect failed: " + err);
    }
    const auto& info = dev.deviceInfo();
    std::cout << "[HW] Connected: " << info.summaryString() << "\n";

    SweepData sw;
    if (info.protocol == VnaProtocol::V2Binary) {
        if (!dev.setIfbwHz(4000, err)) {
            throw std::runtime_error("setIfbwHz(4000) failed: " + err);
        }
    }
    if (!dev.sweep(10e6, 110e6, 11, 1, sw, err)) {
        throw std::runtime_error("Hardware sweep failed: " + err);
    }
    if (sw.size() != 11) {
        throw std::runtime_error("Unexpected hardware sweep point count");
    }
    auto imp = computeImpedanceSweep(sw, ImpedanceMethod::S11_Reflection, 50.0);
    std::cout << "[HW] 11-pt sweep OK. Sample @ " << (sw.freqHz[5] / 1e6) << " MHz: "
              << "S11=" << computeVnaTrace(sw.freqHz, sw.s11, VnaFormat::LogMag)[5] << " dB, "
              << "|Z|=" << imp[5].magZ << " Ohm\n";

    if (info.protocol == VnaProtocol::V2Binary) {
        auto verifyTransition = [&](int fromHz, int toHz, int pts) {
            dev.exitUsbDataMode();
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            SweepData swPrep;
            if (!dev.setIfbwHz(fromHz, err) || !dev.sweep(100e6, 1600e6, pts, 1, swPrep, err)) {
                throw std::runtime_error("IFBW prep sweep failed: " + err);
            }
            dev.exitUsbDataMode();
            std::this_thread::sleep_for(std::chrono::milliseconds(120));

            // 1st sweep immediately after changing IFBW (exact GUI single-sweep sequence)
            SweepData swFirst;
            if (!dev.setIfbwHz(toHz, err) || !dev.sweep(100e6, 1600e6, pts, 1, swFirst, err)) {
                throw std::runtime_error("1st sweep after IFBW change failed: " + err);
            }
            dev.exitUsbDataMode();
            std::this_thread::sleep_for(std::chrono::milliseconds(80));

            // 2nd sweep at the same IFBW (reference baseline)
            SweepData swSecond;
            if (!dev.setIfbwHz(toHz, err) || !dev.sweep(100e6, 1600e6, pts, 1, swSecond, err)) {
                throw std::runtime_error("2nd sweep at same IFBW failed: " + err);
            }
            dev.exitUsbDataMode();

            if (static_cast<int>(swFirst.size()) != pts || static_cast<int>(swSecond.size()) != pts) {
                throw std::runtime_error("IFBW transition sweep size mismatch");
            }

            double maxLinDiffS11 = 0.0;
            double maxLinDiffS21 = 0.0;
            double maxDbDiffS21 = 0.0;
            for (int i = 0; i < pts; ++i) {
                if (std::abs(swFirst.s11Raw[i]) == 0.0 && std::abs(swFirst.s21Raw[i]) == 0.0) {
                    throw std::runtime_error("Zeroed (missing) point at index " + std::to_string(i));
                }
                maxLinDiffS11 = std::max(maxLinDiffS11, std::abs(swFirst.s11Raw[i] - swSecond.s11Raw[i]));
                maxLinDiffS21 = std::max(maxLinDiffS21, std::abs(swFirst.s21Raw[i] - swSecond.s21Raw[i]));
                if (std::abs(swSecond.s21Raw[i]) > 0.05) {
                    double db1 = 20.0 * std::log10(std::max(1e-12, std::abs(swFirst.s21Raw[i])));
                    double db2 = 20.0 * std::log10(std::max(1e-12, std::abs(swSecond.s21Raw[i])));
                    maxDbDiffS21 = std::max(maxDbDiffS21, std::abs(db1 - db2));
                }
            }
            if (maxLinDiffS11 > 0.08 || maxLinDiffS21 > 0.08 || maxDbDiffS21 > 0.25) {
                throw std::runtime_error(
                    "IFBW transition (" + std::to_string(fromHz) + "->" + std::to_string(toHz) +
                    " Hz, " + std::to_string(pts) + " pts) 1st-sweep mismatch: maxLinS11=" +
                    std::to_string(maxLinDiffS11) + " maxLinS21=" + std::to_string(maxLinDiffS21) +
                    " maxDbS21=" + std::to_string(maxDbDiffS21));
            }
            std::cout << "[HW] IFBW transition " << fromHz << " -> " << toHz << " Hz (" << pts
                      << " pts) OK (max |dS21|=" << maxLinDiffS21 << ", max dB diff=" << maxDbDiffS21 << " dB)\n";
        };

        verifyTransition(400, 4000, 201);
        verifyTransition(4000, 400, 201);
        verifyTransition(400, 4000, 401);

        if (!dev.setIfbwHz(0, err)) {
            throw std::runtime_error("setIfbwHz(0/Auto) restore failed: " + err);
        }
    }

    // Test multi-segment boundary (> 101 pts for NanoVNA-H)
    SweepData swMulti;
    if (!dev.sweep(10e6, 114e6, 105, 1, swMulti, err)) {
        throw std::runtime_error("Hardware multi-segment sweep failed: " + err);
    }
    if (swMulti.size() != 105) {
        throw std::runtime_error("Unexpected multi-segment sweep point count: " + std::to_string(swMulti.size()));
    }
    for (size_t i = 0; i < swMulti.size(); ++i) {
        if (!std::isfinite(swMulti.freqHz[i]) ||
            !std::isfinite(std::abs(swMulti.s11Raw[i])) ||
            !std::isfinite(std::abs(swMulti.s21Raw[i]))) {
            throw std::runtime_error("Non-finite sample in multi-segment sweep");
        }
        if (i > 0 && swMulti.freqHz[i] <= swMulti.freqHz[i - 1]) {
            throw std::runtime_error("Non-monotonic frequency in multi-segment sweep");
        }
    }
    std::cout << "[HW] 105-pt multi-segment sweep OK (" << (swMulti.freqHz.front() / 1e6)
              << " - " << (swMulti.freqHz.back() / 1e6) << " MHz)\n";

    dev.disconnect();
    std::cout << "[PASS] Live NanoVNA hardware test\n";
}

void testTimeDomainGating() {
    const double vf = 0.66;
    const int n = 201;
    const double d1 = 1.0;
    const double d2 = 4.0;
    const double a1 = 0.4;
    const double a2 = 0.5;

    std::vector<double> freqs(n);
    std::vector<Complex> s11Both(n), s11Only1(n);
    for (int i = 0; i < n; ++i) {
        double f = 50e6 + (1500e6 * i) / (n - 1);
        freqs[i] = f;
        Complex r1 = a1 * std::polar(1.0, -4.0 * kPi * f * d1 / (kC * vf));
        Complex r2 = a2 * std::polar(1.0, -4.0 * kPi * f * d2 / (kC * vf));
        s11Only1[i] = r1;
        s11Both[i] = r1 + r2;
    }

    auto maxPeakAround = [](const TdrResult& r, double centerM, double halfM) {
        double best = 0.0;
        for (size_t i = 0; i < r.distanceM.size(); ++i) {
            if (std::abs(r.distanceM[i] - centerM) <= halfM) {
                best = std::max(best, r.bandpassMag[i]);
            }
        }
        return best;
    };

    TdrResult tdrRaw = computeTdr(freqs, s11Both, vf, WindowType::Hann, false);
    double rawPk1 = maxPeakAround(tdrRaw, d1, 0.3);
    double rawPk2 = maxPeakAround(tdrRaw, d2, 0.3);

    // 1. Bandpass gate isolating d1 = 1.0 m
    TimeGateConfig bpCfg;
    bpCfg.enabled = true;
    bpCfg.mode = GateMode::Bandpass;
    bpCfg.shape = GateShape::Normal;
    bpCfg.target = GateTarget::S11;
    bpCfg.unit = GateUnit::DistanceM;
    bpCfg.startValue = 0.4;
    bpCfg.stopValue = 1.6;
    bpCfg.velocityFactor = vf;
    bpCfg.edgeRenormalize = true;

    auto bpOut = applyTimeDomainGate(freqs, s11Both, bpCfg, false);
    double maxErrInterior = 0.0;
    for (int i = 5; i < n - 5; ++i) {
        maxErrInterior = std::max(maxErrInterior, std::abs(bpOut[i] - s11Only1[i]));
    }
    if (maxErrInterior > 0.025) {
        throw std::runtime_error("Bandpass gate interior error too large: " + std::to_string(maxErrInterior));
    }
    double edgeErr = std::max(std::abs(bpOut.front() - s11Only1.front()),
                              std::abs(bpOut.back() - s11Only1.back()));
    if (edgeErr > 0.06) {
        throw std::runtime_error("Bandpass gate band-edge error too large: " + std::to_string(edgeErr));
    }

    TdrResult tdrBp = computeTdr(freqs, bpOut, vf, WindowType::Hann, false);
    double bpPk2 = maxPeakAround(tdrBp, d2, 0.3);
    double rejDb = 20.0 * std::log10(std::max(1e-9, bpPk2) / std::max(1e-9, rawPk2));
    if (rejDb > -30.0) {
        throw std::runtime_error("Bandpass gate rejection insufficient: " + std::to_string(rejDb) + " dB");
    }

    // 2. Notch gate removing d2 = 4.0 m while preserving d1 = 1.0 m
    TimeGateConfig notchCfg = bpCfg;
    notchCfg.mode = GateMode::Notch;
    notchCfg.startValue = 3.4;
    notchCfg.stopValue = 4.6;
    auto notchOut = applyTimeDomainGate(freqs, s11Both, notchCfg, false);
    double notchErr = 0.0;
    for (int i = 5; i < n - 5; ++i) {
        notchErr = std::max(notchErr, std::abs(notchOut[i] - s11Only1[i]));
    }
    if (notchErr > 0.025) {
        throw std::runtime_error("Notch gate preservation error: " + std::to_string(notchErr));
    }
    TdrResult tdrNotch = computeTdr(freqs, notchOut, vf, WindowType::Hann, false);
    double notchPk2 = maxPeakAround(tdrNotch, d2, 0.3);
    double notchRejDb = 20.0 * std::log10(std::max(1e-9, notchPk2) / std::max(1e-9, rawPk2));
    if (notchRejDb > -30.0) {
        throw std::runtime_error("Notch gate rejection insufficient: " + std::to_string(notchRejDb) + " dB");
    }

    // 3. S21 one-way transmission gating (2.0 m vs 6.0 m)
    std::vector<Complex> s21Both(n), s21Only1(n);
    for (int i = 0; i < n; ++i) {
        double f = freqs[i];
        Complex t1 = 0.7 * std::polar(1.0, -2.0 * kPi * f * 2.0 / (kC * vf));
        Complex t2 = 0.3 * std::polar(1.0, -2.0 * kPi * f * 6.0 / (kC * vf));
        s21Only1[i] = t1;
        s21Both[i] = t1 + t2;
    }
    TimeGateConfig txCfg = bpCfg;
    txCfg.target = GateTarget::S21;
    txCfg.startValue = 1.0;
    txCfg.stopValue = 3.0;
    auto txOut = applyTimeDomainGate(freqs, s21Both, txCfg, true);
    for (int i = 10; i < n - 10; ++i) {
        if (std::abs(txOut[i] - s21Only1[i]) > 0.03) {
            throw std::runtime_error("S21 one-way transmission gate error");
        }
    }

    // 4. Negative time delay (-0.5 ns vs +8.0 ns)
    std::vector<Complex> negBoth(n), negOnly(n);
    for (int i = 0; i < n; ++i) {
        double f = freqs[i];
        Complex rNeg = 0.35 * std::polar(1.0, -2.0 * kPi * f * (-0.5e-9));
        Complex rPos = 0.45 * std::polar(1.0, -2.0 * kPi * f * (8.0e-9));
        negOnly[i] = rNeg;
        negBoth[i] = rNeg + rPos;
    }
    TimeGateConfig negCfg = bpCfg;
    negCfg.unit = GateUnit::TimeNs;
    negCfg.startValue = -1.5;
    negCfg.stopValue = 0.5;
    auto negOut = applyTimeDomainGate(freqs, negBoth, negCfg, false);
    for (int i = 10; i < n - 10; ++i) {
        if (std::abs(negOut[i] - negOnly[i]) > 0.03) {
            throw std::runtime_error("Negative delay gate error");
        }
    }

    // 5. Non-uniform frequency grid + degenerate range safety
    std::vector<double> nonUniFreq = freqs;
    nonUniFreq[50] += 1.5e6;
    auto nonUniOut = applyTimeDomainGate(nonUniFreq, s11Both, bpCfg, false);
    if (nonUniOut.size() != freqs.size() || !std::isfinite(std::abs(nonUniOut[50]))) {
        throw std::runtime_error("Non-uniform frequency gate failed");
    }

    TimeGateConfig badCfg = bpCfg;
    badCfg.startValue = 2.0;
    badCfg.stopValue = 1.0;
    auto safeOut = applyTimeDomainGate(freqs, s11Both, badCfg, false);
    if (safeOut != s11Both) {
        throw std::runtime_error("Degenerate gate range should pass through safely");
    }

    std::cout << "[PASS] Time Domain Gating (rawPk1=" << rawPk1
              << ", BP rej=" << rejDb << " dB, Notch rej=" << notchRejDb << " dB)\n";
}

void testNanoVnaHParser() {
    const std::string infoH =
        "info\r\n"
        "Board: NanoVNA\r\n"
        "Version: 1.2.46 [p:101, IF:12k, ADC:192k, Lcd:320x240]\r\n"
        "Platform: STM32F072xB Entry Level Medium Density devices\r\n"
        "ch> ";
    const std::string verH = "version\r\n1.2.46\r\nch> ";
    NanoVnaDeviceInfo dH;
    parseTextDeviceInfo(infoH, verH, dH);
    if (dH.protocol != VnaProtocol::TextShellH || dH.boardName != "NanoVNA-H" ||
        dH.maxSegmentPoints != 101 || dH.versionString != "1.2.46" ||
        dH.firmwareMajor != 1 || dH.firmwareMinor != 2) {
        throw std::runtime_error("NanoVNA-H info parse mismatch: " + dH.summaryString());
    }

    const std::string infoH4 =
        "Board: NanoVNA\r\n"
        "Version: 1.2.46 [p:401, IF:12k, ADC:192k, Lcd:480x320]\r\n"
        "Platform: STM32F303xC\r\nch> ";
    NanoVnaDeviceInfo dH4;
    parseTextDeviceInfo(infoH4, "1.2.46\r\nch> ", dH4);
    if (dH4.boardName != "NanoVNA-H4" || dH4.maxSegmentPoints != 401) {
        throw std::runtime_error("NanoVNA-H4 info parse mismatch: " + dH4.summaryString());
    }

    const std::string scanResp =
        "scan 1000000 5000000 3 7\r\n"
        "1000000 -0.000060479 0.000066845 -1.084999680 0.059719860 \r\n"
        "3000000 0.000027826 0.000047490 -1.080782768 0.085497736 \r\n"
        "5000000 0.000084093 -0.000011837 -1.077304128 0.110744120 \r\n"
        "ch> ";
    std::vector<double> f;
    std::vector<Complex> s11, s21;
    std::string err;
    if (!parseTextScanOutput(scanResp, 3, f, s11, s21, err)) {
        throw std::runtime_error("parseTextScanOutput 3-pt failed: " + err);
    }
    if (f.size() != 3 || !near(f[1], 3e6, 1.0) || !nearC(s11[1], Complex(0.000027826, 0.000047490), 1e-9)) {
        throw std::runtime_error("parseTextScanOutput values mismatch");
    }
    std::vector<double> fBad;
    std::vector<Complex> s11Bad, s21Bad;
    if (parseTextScanOutput(scanResp, 4, fBad, s11Bad, s21Bad, err)) {
        throw std::runtime_error("parseTextScanOutput should reject wrong point count");
    }

    // Legacy v0.4.0 info & 101-line buffered data responses
    const std::string infoLegacy =
        "Board: NanoVNA-H\r\n"
        "Platform: STM32F072xB Entry Level Medium Density devices\r\n"
        "ch> ";
    NanoVnaDeviceInfo dLeg;
    parseTextDeviceInfo(infoLegacy, "version\r\n0.4.0-3-ge04d3af\r\nch> ", dLeg);
    if (dLeg.boardName != "NanoVNA-H" || dLeg.maxSegmentPoints != 101 ||
        dLeg.firmwareMajor != 0 || dLeg.firmwareMinor != 4) {
        throw std::runtime_error("Legacy NanoVNA-H info parse mismatch: " + dLeg.summaryString());
    }

    std::string freqResp = "frequencies\r\n";
    for (int i = 0; i < 11; ++i) {
        freqResp += std::to_string(10000000 + i * 10000000) + "\r\n";
    }
    freqResp += "ch> ";
    std::vector<double> legFreqs;
    if (!parseTextFrequenciesOutput(freqResp, 11, legFreqs, err) ||
        legFreqs.size() != 11 || !near(legFreqs[10], 110e6, 1.0)) {
        throw std::runtime_error("parseTextFrequenciesOutput failed: " + err);
    }

    std::string dataResp = "data 0\r\n";
    for (int i = 0; i < 101; ++i) {
        dataResp += (i == 5 ? "0.500000000 -0.250000000 \r\n" : "0.998000000 -0.001000000 \r\n");
    }
    dataResp += "ch> ";
    std::vector<Complex> legData;
    if (!parseTextComplexDataOutput(dataResp, 11, legData, err) ||
        legData.size() != 11 || !nearC(legData[5], Complex(0.5, -0.25), 1e-9)) {
        throw std::runtime_error("parseTextComplexDataOutput 101->11 slice failed: " + err);
    }
    std::vector<Complex> tooShort;
    if (parseTextComplexDataOutput("data 0\r\n1.0 0.0\r\nch> ", 3, tooShort, err)) {
        throw std::runtime_error("parseTextComplexDataOutput should reject insufficient lines");
    }

    std::cout << "[PASS] NanoVNA-H/H4 text protocol parser (" << dH.summaryString() << " / " << dLeg.summaryString() << ")\n";
}

void testIfbwMapping() {
    if (ifbwHzToV2Reg40(4000) != 1 || ifbwHzToV2Reg40(2000) != 2 ||
        ifbwHzToV2Reg40(1000) != 4 || ifbwHzToV2Reg40(400) != 10 ||
        ifbwHzToV2Reg40(200) != 20 || ifbwHzToV2Reg40(100) != 40 ||
        ifbwHzToV2Reg40(50) != 80 || ifbwHzToV2Reg40(10) != 80 ||
        ifbwHzToV2Reg40(10000) != 1 || ifbwHzToV2Reg40(0) != 2) {
        throw std::runtime_error("ifbwHzToV2Reg40 mapping mismatch");
    }

    auto makeRec32 = [](uint16_t freqIdx, Complex s11, Complex s21) {
        std::array<uint8_t, 32> rec{};
        const double fwdAmp = 1000000.0;
        const int32_t fwdRe = static_cast<int32_t>(fwdAmp);
        const int32_t fwdIm = 0;
        const int32_t rev0Re = static_cast<int32_t>(std::llround(s11.real() * fwdAmp));
        const int32_t rev0Im = static_cast<int32_t>(std::llround(s11.imag() * fwdAmp));
        const int32_t rev1Re = static_cast<int32_t>(std::llround(s21.real() * fwdAmp));
        const int32_t rev1Im = static_cast<int32_t>(std::llround(s21.imag() * fwdAmp));
        auto putI32 = [&](size_t off, int32_t v) {
            uint32_t u = 0;
            std::memcpy(&u, &v, sizeof(u));
            rec[off + 0] = static_cast<uint8_t>(u & 0xFF);
            rec[off + 1] = static_cast<uint8_t>((u >> 8) & 0xFF);
            rec[off + 2] = static_cast<uint8_t>((u >> 16) & 0xFF);
            rec[off + 3] = static_cast<uint8_t>((u >> 24) & 0xFF);
        };
        putI32(0, fwdRe);
        putI32(4, fwdIm);
        putI32(8, rev0Re);
        putI32(12, rev0Im);
        putI32(16, rev1Re);
        putI32(20, rev1Im);
        rec[24] = static_cast<uint8_t>(freqIdx & 0xFF);
        rec[25] = static_cast<uint8_t>((freqIdx >> 8) & 0xFF);
        return rec;
    };

    const Complex validS11(0.10, -0.02);
    const Complex validS21(0.60, -0.45);
    const Complex bogusS11(-0.50, 0.20);
    const Complex bogusS21(-0.12, 1.12);

    // 1. Mid-sweep reset (0..24 bogus -> 0..200 valid): must discard pre-reset 25 pts & top up tail
    {
        V2FifoSegmentAccumulator acc(201, 1, 2);
        std::string err;
        for (uint16_t i = 0; i < 25; ++i) {
            auto r = makeRec32(i, bogusS11, bogusS21);
            if (!acc.ingestRecord(r.data(), err)) throw std::runtime_error(err);
        }
        for (uint16_t i = 0; i < 176; ++i) {
            auto r = makeRec32(i, validS11, validS21);
            if (!acc.ingestRecord(r.data(), err)) throw std::runtime_error(err);
        }
        if (acc.resetCount() != 1 || acc.remainingRecords() != 25) {
            throw std::runtime_error("Mid-sweep reset state mismatch");
        }
        for (uint16_t i = 176; i < 201; ++i) {
            auto r = makeRec32(i, validS11, validS21);
            if (!acc.ingestRecord(r.data(), err)) throw std::runtime_error(err);
        }
        std::vector<double> freqs;
        std::vector<Complex> s11, s21;
        if (!acc.finalize(100000000ULL, 7500000ULL, freqs, s11, s21, err)) {
            throw std::runtime_error("Mid-sweep reset finalize failed: " + err);
        }
        if (s21.size() != 201 || !nearC(s21.front(), validS21, 1e-5) || !nearC(s21.back(), validS21, 1e-5)) {
            throw std::runtime_error("Mid-sweep reset values contaminated");
        }
    }

    // 2. Single-point k=1 reset ([0(bogus), 0(valid), 1(valid)..200(valid)])
    {
        V2FifoSegmentAccumulator acc(201, 1, 2);
        std::string err;
        auto rBogus0 = makeRec32(0, bogusS11, bogusS21);
        if (!acc.ingestRecord(rBogus0.data(), err)) throw std::runtime_error(err);
        for (uint16_t i = 0; i < 201; ++i) {
            auto r = makeRec32(i, validS11, validS21);
            if (!acc.ingestRecord(r.data(), err)) throw std::runtime_error(err);
        }
        std::vector<double> freqs;
        std::vector<Complex> s11, s21;
        if (acc.resetCount() != 1 || !acc.isComplete() ||
            !acc.finalize(100000000ULL, 7500000ULL, freqs, s11, s21, err) ||
            !nearC(s21[0], validS21, 1e-5)) {
            throw std::runtime_error("k=1 reset recovery failed");
        }
    }

    // 3. Per-frequency averaging (0,0,0, 1,1,1, ...) AND full-sweep averaging (0..9 x 3)
    {
        V2FifoSegmentAccumulator accPerFreq(10, 3, 2);
        std::string err;
        for (uint16_t i = 0; i < 10; ++i) {
            for (int a = 0; a < 3; ++a) {
                auto r = makeRec32(i, validS11, validS21);
                if (!accPerFreq.ingestRecord(r.data(), err)) throw std::runtime_error(err);
            }
        }
        std::vector<double> f1;
        std::vector<Complex> s11_1, s21_1;
        if (accPerFreq.resetCount() != 0 ||
            !accPerFreq.finalize(10000000ULL, 1000000ULL, f1, s11_1, s21_1, err) ||
            s21_1.size() != 10 || !nearC(s21_1[0], validS21, 1e-5)) {
            throw std::runtime_error("Per-frequency avg=3 accumulator failed");
        }

        V2FifoSegmentAccumulator accFullSweep(10, 3, 2);
        for (int a = 0; a < 3; ++a) {
            for (uint16_t i = 0; i < 10; ++i) {
                auto r = makeRec32(i, validS11, validS21);
                if (!accFullSweep.ingestRecord(r.data(), err)) throw std::runtime_error(err);
            }
        }
        std::vector<double> f2;
        std::vector<Complex> s11_2, s21_2;
        if (accFullSweep.resetCount() != 0 ||
            !accFullSweep.finalize(10000000ULL, 1000000ULL, f2, s11_2, s21_2, err) ||
            s21_2.size() != 10) {
            throw std::runtime_error("Full-sweep avg=3 accumulator failed");
        }
    }

    // 4. Leading stale non-zero residue + excessive resets error guard
    {
        V2FifoSegmentAccumulator accLead(10, 1, 2);
        std::string err;
        for (uint16_t stale : {8, 9}) {
            auto r = makeRec32(stale, bogusS11, bogusS21);
            if (!accLead.ingestRecord(r.data(), err)) throw std::runtime_error(err);
        }
        for (uint16_t i = 0; i < 10; ++i) {
            auto r = makeRec32(i, validS11, validS21);
            if (!accLead.ingestRecord(r.data(), err)) throw std::runtime_error(err);
        }
        std::vector<double> f;
        std::vector<Complex> s11, s21;
        if (!accLead.finalize(10000000ULL, 1000000ULL, f, s11, s21, err) ||
            !nearC(s21[8], validS21, 1e-5) || !nearC(s21[9], validS21, 1e-5)) {
            throw std::runtime_error("Leading stale residue skip failed");
        }

        V2FifoSegmentAccumulator accTooMany(10, 1, 2);
        bool failedAsExpected = false;
        for (int rep = 0; rep < 4 && !failedAsExpected; ++rep) {
            for (uint16_t i = 0; i < 3; ++i) {
                auto r = makeRec32(i, bogusS11, bogusS21);
                if (!accTooMany.ingestRecord(r.data(), err)) {
                    failedAsExpected = true;
                    break;
                }
            }
        }
        if (!failedAsExpected) {
            throw std::runtime_error("Accumulator should reject > maxResets");
        }
    }

    std::cout << "[PASS] IFBW register mapping & V2 FIFO reset/averaging accumulator\n";
}

void testReviewFixes() {
    // 1. Non-ASCII (Japanese) UTF-8 file I/O (.cal, .s2p, .csv) + Touchstone Z0 + skipCalibration
    const auto utf8Dir = std::filesystem::temp_directory_path() / std::filesystem::u8path("nanovna_テスト_検証");
    std::filesystem::create_directories(utf8Dir);
    const std::string calFile = (utf8Dir / std::filesystem::u8path("校正_test.cal")).u8string();
    const std::string s2pFile = (utf8Dir / std::filesystem::u8path("測定_75ohm.s2p")).u8string();
    const std::string csvFile = (utf8Dir / std::filesystem::u8path("結果_data.csv")).u8string();

    SweepData sw;
    for (int i = 0; i < 21; ++i) {
        double f = 10e6 + 5e6 * i;
        sw.freqHz.push_back(f);
        sw.s11Raw.emplace_back(0.25, -0.10);
        sw.s21Raw.emplace_back(0.75, 0.05);
    }
    sw.s11Cal = sw.s11Raw;
    sw.s21Cal = sw.s21Raw;
    sw.s11 = sw.s11Raw;
    sw.s21 = sw.s21Raw;

    CalibrationData cal;
    cal.setStandard('O', sw);
    SweepData shortSw = sw;
    std::fill(shortSw.s11Raw.begin(), shortSw.s11Raw.end(), Complex(-0.8, 0.05));
    cal.setStandard('S', shortSw);
    SweepData loadSw = sw;
    std::fill(loadSw.s11Raw.begin(), loadSw.s11Raw.end(), Complex(0.02, -0.01));
    cal.setStandard('L', loadSw);

    std::string err;
    if (!cal.saveToFile(calFile, err)) {
        throw std::runtime_error("Japanese path saveToFile failed: " + err);
    }
    CalibrationData calReloaded;
    if (!calReloaded.loadFromFile(calFile, err)) {
        throw std::runtime_error("Japanese path loadFromFile failed: " + err);
    }

    if (!exportTouchstoneS2P(s2pFile, sw, 75.0, err)) {
        throw std::runtime_error("Japanese path exportTouchstoneS2P failed: " + err);
    }
    SweepData impSw;
    double importedZ0 = 0.0;
    if (!importTouchstone(s2pFile, impSw, err, &importedZ0)) {
        throw std::runtime_error("Japanese path importTouchstone failed: " + err);
    }
    if (!impSw.skipCalibration || !near(importedZ0, 75.0, 1e-6)) {
        throw std::runtime_error("Touchstone import skipCalibration or z0 mismatch");
    }
    // Verify SOLT calibration is NOT double-applied to imported calibrated sweep
    const Complex expectedImportedS11 = impSw.s11[10];
    calReloaded.apply(impSw);
    if (!nearC(impSw.s11[10], expectedImportedS11, 1e-12)) {
        throw std::runtime_error("Calibration was erroneously double-applied to imported Touchstone");
    }

    auto impPts = computeImpedanceSweep(impSw, ImpedanceMethod::S11_Reflection, importedZ0);
    if (!exportCsv(csvFile, impSw, impPts, err)) {
        throw std::runtime_error("Japanese path exportCsv failed: " + err);
    }
    std::filesystem::remove_all(utf8Dir);

    // 2. TDR window amplitude consistency (Hann vs Rect) & non-uniform frequency grid
    const double vf = 0.66;
    const double dTarget = 2.0;
    const double amp = 0.5;
    std::vector<double> uniF, nonUniF;
    std::vector<Complex> uniS, nonUniS;
    for (int i = 0; i < 101; ++i) {
        double f = 50e6 + 10e6 * i;
        uniF.push_back(f);
        uniS.push_back(amp * std::polar(1.0, -4.0 * kPi * f * dTarget / (kC * vf)));
        double fLog = 50e6 * std::pow(1050.0 / 50.0, i / 100.0);
        nonUniF.push_back(fLog);
        nonUniS.push_back(amp * std::polar(1.0, -4.0 * kPi * fLog * dTarget / (kC * vf)));
    }
    TdrResult tdrRect = computeTdr(uniF, uniS, vf, WindowType::Rectangular);
    TdrResult tdrHann = computeTdr(uniF, uniS, vf, WindowType::Hann);
    if (!near(tdrHann.peakValue, tdrRect.peakValue, 0.08)) {
        throw std::runtime_error("TDR impulse window normalization mismatch: rect=" +
                                 std::to_string(tdrRect.peakValue) + " hann=" + std::to_string(tdrHann.peakValue));
    }
    TdrResult tdrNonUni = computeTdr(nonUniF, nonUniS, vf, WindowType::Hann);
    if (!near(tdrNonUni.peakDistanceM, dTarget, 0.25)) {
        throw std::runtime_error("Non-uniform TDR peak distance mismatch: " + std::to_string(tdrNonUni.peakDistanceM));
    }

    // 3. LiteVNA vs V2 summaryString distinction
    NanoVnaDeviceInfo liteInfo;
    liteInfo.protocol = VnaProtocol::V2Binary;
    liteInfo.hardwareRevision = 2;
    liteInfo.firmwareMajor = 2;
    liteInfo.firmwareMinor = 2;
    if (liteInfo.summaryString().rfind("LiteVNA", 0) != 0) {
        throw std::runtime_error("LiteVNA summaryString mismatch: " + liteInfo.summaryString());
    }

    std::cout << "[PASS] UTF-8 Japanese path I/O, Touchstone Z0/no-recal, TDR window/non-uniform, LiteVNA label\n";
}

void testJsonAndMcpServer() {
    // 1. JSON parser & serializer roundtrip (including UTF-8, \uXXXX escapes, NaN->null)
    JsonValue parsed;
    std::string err;
    if (!parseJson(R"({"msg":"\u30C6\u30B9\u30C8","arr":[1,2.5,true,null]})", parsed, err)) {
        throw std::runtime_error("parseJson failed: " + err);
    }
    if (!parsed.isObject() || parsed.find("msg")->asString() != "テスト" ||
        parsed.find("arr")->asArray().size() != 4 || !near(parsed.find("arr")->asArray()[1].asDouble(), 2.5, 1e-9)) {
        throw std::runtime_error("parseJson value mismatch");
    }
    parsed.set("nanVal", JsonValue(std::numeric_limits<double>::quiet_NaN()));
    const std::string ser = serializeJson(parsed);
    if (ser.find("\"nanVal\":null") == std::string::npos) {
        throw std::runtime_error("serializeJson should emit null for NaN: " + ser);
    }
    JsonValue bad;
    if (parseJson("{broken", bad, err)) {
        throw std::runtime_error("parseJson should reject malformed JSON");
    }

    // 2. MCP server protocol & tool calls
    McpServer srv;
    auto expectOk = [&](const std::string& reqJson) -> JsonValue {
        auto respOpt = srv.handleJsonRpcLine(reqJson);
        if (!respOpt.has_value()) {
            throw std::runtime_error("Expected JSON-RPC response for: " + reqJson);
        }
        JsonValue resp;
        if (!parseJson(*respOpt, resp, err) || resp.find("error") != nullptr) {
            throw std::runtime_error("JSON-RPC error response: " + *respOpt);
        }
        return *resp.find("result");
    };

    JsonValue initRes = expectOk(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-03-26"}})");
    if (initRes.find("serverInfo")->find("name")->asString() != "nanolite-vna-mcp") {
        throw std::runtime_error("Unexpected MCP serverInfo.name");
    }
    if (initRes.find("serverInfo")->find("version")->asString() != kAppVersion) {
        throw std::runtime_error("Unexpected MCP serverInfo.version: " +
                                 initRes.find("serverInfo")->find("version")->asString());
    }
    {
        const std::string ver(kAppVersion);
        const std::string disp(kAppVersionDisplay);
        const size_t dot = ver.find('.');
        if (dot != 8 || ver.size() < 10 || disp != ("Ver. " + ver)) {
            throw std::runtime_error("Invalid CalVer format in app_version.hpp: " + disp);
        }
        for (size_t i = 0; i < ver.size(); ++i) {
            if (i == dot) continue;
            if (!std::isdigit(static_cast<unsigned char>(ver[i]))) {
                throw std::runtime_error("Non-digit character in CalVer string: " + ver);
            }
        }
    }
    if (srv.handleJsonRpcLine(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").has_value()) {
        throw std::runtime_error("Notification must not produce a response");
    }
    expectOk(R"({"jsonrpc":"2.0","id":2,"method":"ping"})");

    JsonValue toolsRes = expectOk(R"({"jsonrpc":"2.0","id":3,"method":"tools/list"})");
    if (toolsRes.find("tools")->asArray().size() != 22) {
        throw std::runtime_error("Expected 22 MCP tools");
    }

    // Prepare synthetic Touchstone S2P in UTF-8 directory and exercise offline MCP analysis pipeline
    const auto utf8Dir = std::filesystem::temp_directory_path() / std::filesystem::u8path("nanovna_mcp_テスト");
    std::filesystem::create_directories(utf8Dir);
    const std::string s2pPath = (utf8Dir / std::filesystem::u8path("dut_test.s2p")).u8string();
    const std::string outS1pPath = (utf8Dir / std::filesystem::u8path("out_gated.s1p")).u8string();
    const std::string outCsvPath = (utf8Dir / std::filesystem::u8path("out_lcr.csv")).u8string();

    SweepData sw;
    for (int i = 0; i <= 100; ++i) {
        double f = 10e6 + (90e6 * i) / 100.0;
        double w = 2.0 * kPi * f;
        Complex z(10.0, w * 100e-9 - 1.0 / (w * 100e-12));  // SRF ~ 50.33 MHz
        sw.freqHz.push_back(f);
        sw.s11Raw.push_back((z - 50.0) / (z + 50.0));
        sw.s21Raw.push_back((2.0 * 50.0) / (2.0 * 50.0 + z));
    }
    sw.s11 = sw.s11Raw;
    sw.s21 = sw.s21Raw;
    if (!exportTouchstoneS2P(s2pPath, sw, 50.0, err)) {
        throw std::runtime_error("MCP test exportTouchstoneS2P failed: " + err);
    }

    auto callTool = [&](int id, const std::string& toolName, JsonValue args) -> JsonValue {
        JsonValue req = JsonValue::makeObject();
        req.set("jsonrpc", "2.0");
        req.set("id", id);
        req.set("method", "tools/call");
        JsonValue p = JsonValue::makeObject();
        p.set("name", toolName);
        p.set("arguments", std::move(args));
        req.set("params", std::move(p));
        JsonValue res = expectOk(serializeJson(req));
        if (res.find("isError") && res.find("isError")->asBool()) {
            throw std::runtime_error("Tool error for " + toolName + ": " + serializeJson(res));
        }
        const std::string& text = res.find("content")->asArray()[0].find("text")->asString();
        JsonValue payload;
        if (!parseJson(text, payload, err)) {
            throw std::runtime_error("Invalid tool payload JSON: " + err);
        }
        return payload;
    };

    callTool(4, "list_ports", JsonValue::makeObject());
    {
        JsonValue a = JsonValue::makeObject();
        a.set("path", s2pPath);
        JsonValue impRes = callTool(5, "import_touchstone", std::move(a));
        if (impRes.find("points")->asInt() != 101) {
            throw std::runtime_error("MCP import_touchstone point count mismatch");
        }
    }
    {
        JsonValue a = JsonValue::makeObject();
        a.set("method", "s11_reflection");
        a.set("query_freq_mhz", 20.0);
        JsonValue zRes = callTool(6, "measure_impedance", std::move(a));
        double srfMHz = zRes.find("srf_mhz")->asDouble();
        if (!near(srfMHz, 50.33, 0.25)) {
            throw std::runtime_error("MCP measure_impedance SRF mismatch: " + std::to_string(srfMHz));
        }
    }
    {
        JsonValue a = JsonValue::makeObject();
        a.set("velocity_factor", 0.66);
        a.set("window", "hann");
        JsonValue tdrRes = callTool(7, "compute_tdr", std::move(a));
        if (tdrRes.find("samples")->asArray().empty()) {
            throw std::runtime_error("MCP compute_tdr returned no samples");
        }
    }
    {
        JsonValue a = JsonValue::makeObject();
        a.set("enabled", true);
        a.set("mode", "bandpass");
        a.set("unit", "distance_m");
        a.set("start_value", 0.0);
        a.set("stop_value", 2.0);
        callTool(8, "configure_time_gate", std::move(a));
    }
    {
        JsonValue a = JsonValue::makeObject();
        a.set("channel", "s11");
        a.set("format", "log_mag");
        a.set("query_freq_mhz", 50.0);
        JsonValue trRes = callTool(9, "get_trace", std::move(a));
        if (!trRes.has("query")) {
            throw std::runtime_error("MCP get_trace missing query object");
        }
    }
    {
        JsonValue a = JsonValue::makeObject();
        a.set("path", outS1pPath);
        a.set("format", "s1p");
        callTool(10, "export_touchstone", std::move(a));
    }
    {
        JsonValue a = JsonValue::makeObject();
        a.set("path", outCsvPath);
        callTool(11, "export_csv", std::move(a));
    }
    {
        JsonValue a = JsonValue::makeObject();
        a.set("preset", "85032F");
        a.set("gender", "FEMALE");
        JsonValue ckRes = callTool(14, "configure_cal_kit", std::move(a));
        if (ckRes.find("gender")->asString() != "FEMALE" ||
            !near(ckRes.find("open")->find("offset_delay_ps")->asDouble(), 41.170, 1e-4)) {
            throw std::runtime_error("MCP configure_cal_kit 85032F FEMALE mismatch");
        }
    }
    {
        JsonValue a = JsonValue::makeObject();
        a.set("reset", true);
        a.set("tier_mode", "tier2_after_solt");
        a.set("thru_delay_ps", 10.0);
        JsonValue trlRes = callTool(15, "configure_trl", std::move(a));
        if (trlRes.find("solved")->asBool() != false) {
            throw std::runtime_error("MCP configure_trl reset state mismatch");
        }
    }

    // 3. Multi-channel MCP verification (Ch1..Ch4 isolation, copy_from, backward-compatible get_trace, bounds check)
    {
        const std::string s2pCh2Path = (utf8Dir / std::filesystem::u8path("dut_ch2_uhf.s2p")).u8string();
        SweepData sw2;
        for (int i = 0; i <= 50; ++i) {
            double f = 430e6 + (10e6 * i) / 50.0;
            sw2.freqHz.push_back(f);
            sw2.s11Raw.emplace_back(0.1, -0.05);
            sw2.s21Raw.emplace_back(0.8, 0.1);
        }
        sw2.s11 = sw2.s11Raw;
        sw2.s21 = sw2.s21Raw;
        if (!exportTouchstoneS2P(s2pCh2Path, sw2, 75.0, err)) {
            throw std::runtime_error("MCP Ch2 exportTouchstoneS2P failed: " + err);
        }

        // Import into Ch2 explicitly while Ch1 remains active
        JsonValue imp2Args = JsonValue::makeObject();
        imp2Args.set("channel", 2);
        imp2Args.set("path", s2pCh2Path);
        JsonValue imp2Res = callTool(16, "import_touchstone", std::move(imp2Args));
        if (imp2Res.find("channel")->asInt() != 2 || imp2Res.find("points")->asInt() != 51) {
            throw std::runtime_error("MCP Ch2 import_touchstone mismatch");
        }

        // Default get_status still inspects active Ch1 (101 pts, 50 Ohm, 85032F) and includes 4-channel overview
        JsonValue st1 = callTool(17, "get_status", JsonValue::makeObject());
        if (st1.find("active_channel")->asInt() != 1 ||
            st1.find("sweep_points")->asInt() != 101 ||
            st1.find("channels")->asArray().size() != 4 ||
            st1.find("channels")->asArray()[1].find("sweep_points")->asInt() != 51) {
            throw std::runtime_error("MCP get_status Ch1 / channels overview mismatch");
        }

        // Explicit channel=2 get_status inspects Ch2 (51 pts, 75 Ohm, Ideal kit)
        JsonValue st2Args = JsonValue::makeObject();
        st2Args.set("channel", 2);
        JsonValue st2 = callTool(18, "get_status", std::move(st2Args));
        if (st2.find("channel")->asInt() != 2 ||
            st2.find("sweep_points")->asInt() != 51 ||
            !near(st2.find("z0_ohm")->asDouble(), 75.0, 1e-6) ||
            !st2.find("calibration")->find("cal_kit_all_ideal")->asBool()) {
            throw std::runtime_error("MCP get_status Ch2 isolation mismatch");
        }

        // get_trace with vna_channel=2 + channel="s21", and numeric channel=2 + s_param="s11"
        JsonValue tr2a = JsonValue::makeObject();
        tr2a.set("vna_channel", 2);
        tr2a.set("channel", "s21");
        tr2a.set("format", "log_mag");
        JsonValue tr2aRes = callTool(19, "get_trace", std::move(tr2a));
        if (tr2aRes.find("vna_channel")->asInt() != 2 ||
            tr2aRes.find("channel")->asString() != "s21" ||
            tr2aRes.find("total_points")->asInt() != 51) {
            throw std::runtime_error("MCP get_trace vna_channel=2 mismatch");
        }

        JsonValue tr2b = JsonValue::makeObject();
        tr2b.set("channel", 2);
        tr2b.set("s_param", "s11");
        tr2b.set("format", "vswr");
        JsonValue tr2bRes = callTool(20, "get_trace", std::move(tr2b));
        if (tr2bRes.find("vna_channel")->asInt() != 2 ||
            tr2bRes.find("channel")->asString() != "s11" ||
            tr2bRes.find("total_points")->asInt() != 51) {
            throw std::runtime_error("MCP get_trace numeric channel=2 mismatch");
        }

        // Copy Ch1 -> Ch3 WITH calibration (copies 85032F kit), and Ch1 -> Ch4 WITHOUT calibration (resets to Ideal)
        JsonValue cp3 = JsonValue::makeObject();
        cp3.set("channel", 3);
        cp3.set("copy_from", 1);
        cp3.set("include_calibration", true);
        callTool(21, "configure_channel", std::move(cp3));

        JsonValue cp4 = JsonValue::makeObject();
        cp4.set("channel", 4);
        cp4.set("copy_from", 1);
        cp4.set("include_calibration", false);
        JsonValue cp4Res = callTool(22, "configure_channel", std::move(cp4));
        const auto& chArr = cp4Res.find("channels")->asArray();
        if (chArr[2].find("cal_kit_name")->asString().find("85032F") == std::string::npos ||
            chArr[3].find("cal_kit_name")->asString().find("85032F") != std::string::npos ||
            !chArr[2].find("time_gate_enabled")->asBool() ||
            !chArr[3].find("time_gate_enabled")->asBool()) {
            throw std::runtime_error("MCP configure_channel copy_from include_calibration mismatch");
        }

        // Select Ch2 as active, then reset Ch2 while keeping Ch1 intact
        JsonValue sel2 = JsonValue::makeObject();
        sel2.set("channel", 2);
        JsonValue sel2Res = callTool(23, "configure_channel", std::move(sel2));
        if (sel2Res.find("active_channel")->asInt() != 2) {
            throw std::runtime_error("MCP configure_channel active selection failed");
        }

        JsonValue rst2 = JsonValue::makeObject();
        rst2.set("channel", 2);
        rst2.set("reset", true);
        JsonValue rst2Res = callTool(24, "configure_channel", std::move(rst2));
        if (rst2Res.find("channels")->asArray()[1].find("sweep_points")->asInt() != 0 ||
            rst2Res.find("channels")->asArray()[0].find("sweep_points")->asInt() != 101) {
            throw std::runtime_error("MCP configure_channel reset isolation failed");
        }

        // Out-of-range channel (channel=5) must return isError=true
        auto badChOpt = srv.handleJsonRpcLine(
            R"({"jsonrpc":"2.0","id":25,"method":"tools/call","params":{"name":"get_status","arguments":{"channel":5}}})");
        JsonValue badChResp;
        if (!badChOpt || !parseJson(*badChOpt, badChResp, err) ||
            !badChResp.find("result")->find("isError")->asBool()) {
            throw std::runtime_error("Expected isError=true for out-of-range channel=5");
        }

        // Sweep spacing ('linear' / 'log') per-channel config, copy_from, reset, and invalid error check
        JsonValue spLog = JsonValue::makeObject();
        spLog.set("channel", 3);
        spLog.set("spacing", "log");
        JsonValue spLogRes = callTool(26, "configure_channel", std::move(spLog));
        if (spLogRes.find("active_channel")->asInt() != 2 ||
            spLogRes.find("channels")->asArray()[2].find("sweep_spacing")->asString() != "log" ||
            spLogRes.find("channels")->asArray()[0].find("sweep_spacing")->asString() != "linear") {
            throw std::runtime_error("MCP configure_channel spacing='log' persistence/active mismatch");
        }
        JsonValue st3Args = JsonValue::makeObject();
        st3Args.set("channel", 3);
        JsonValue st3 = callTool(27, "get_status", std::move(st3Args));
        if (st3.find("sweep_spacing")->asString() != "log") {
            throw std::runtime_error("MCP get_status sweep_spacing mismatch");
        }
        JsonValue cpLog = JsonValue::makeObject();
        cpLog.set("channel", 4);
        cpLog.set("copy_from", 3);
        JsonValue cpLogRes = callTool(28, "configure_channel", std::move(cpLog));
        if (cpLogRes.find("channels")->asArray()[3].find("sweep_spacing")->asString() != "log") {
            throw std::runtime_error("MCP configure_channel copy_from did not copy sweep_spacing");
        }
        JsonValue rst3 = JsonValue::makeObject();
        rst3.set("channel", 3);
        rst3.set("reset", true);
        JsonValue rst3Res = callTool(29, "configure_channel", std::move(rst3));
        if (rst3Res.find("channels")->asArray()[2].find("sweep_spacing")->asString() != "linear") {
            throw std::runtime_error("MCP configure_channel reset did not restore linear sweep_spacing");
        }
        auto badSpOpt = srv.handleJsonRpcLine(
            R"({"jsonrpc":"2.0","id":30,"method":"tools/call","params":{"name":"configure_channel","arguments":{"channel":1,"spacing":"cubic"}}})");
        JsonValue badSpResp;
        if (!badSpOpt || !parseJson(*badSpOpt, badSpResp, err) ||
            !badSpResp.find("result")->find("isError")->asBool()) {
            throw std::runtime_error("Expected isError=true for invalid spacing='cubic'");
        }

        // MCP save_state / load_state (full + calibration_only) across a fresh server instance
        const std::string mcpFullPath = (utf8Dir / std::filesystem::u8path("mcp_full.vnas.json")).u8string();
        const std::string mcpCalPath = (utf8Dir / std::filesystem::u8path("mcp_cal.vnacal.json")).u8string();
        {
            JsonValue svFull = JsonValue::makeObject();
            svFull.set("path", mcpFullPath);
            svFull.set("scope", "full");
            JsonValue svRes = callTool(31, "save_state", std::move(svFull));
            if (svRes.find("scope")->asString() != "full") {
                throw std::runtime_error("MCP save_state full scope mismatch");
            }
            JsonValue svCal = JsonValue::makeObject();
            svCal.set("path", mcpCalPath);
            svCal.set("scope", "calibration_only");
            callTool(32, "save_state", std::move(svCal));
        }
        {
            McpServer srv2;
            auto callTool2 = [&](int id, const std::string& toolName, JsonValue args) -> JsonValue {
                JsonValue req = JsonValue::makeObject();
                req.set("jsonrpc", "2.0");
                req.set("id", id);
                req.set("method", "tools/call");
                JsonValue p = JsonValue::makeObject();
                p.set("name", toolName);
                p.set("arguments", std::move(args));
                req.set("params", std::move(p));
                auto rOpt = srv2.handleJsonRpcLine(serializeJson(req));
                JsonValue r;
                if (!rOpt || !parseJson(*rOpt, r, err) || !r.has("result") || r.find("result")->find("isError")->asBool()) {
                    throw std::runtime_error("Fresh MCP server call failed: " + toolName);
                }
                JsonValue payload;
                if (!parseJson(r.find("result")->find("content")->asArray()[0].find("text")->asString(), payload, err)) {
                    throw std::runtime_error("Fresh MCP server payload invalid");
                }
                return payload;
            };

            JsonValue ldFull = JsonValue::makeObject();
            ldFull.set("path", mcpFullPath);
            JsonValue ldRes = callTool2(1, "load_state", std::move(ldFull));
            const auto& arr2 = ldRes.find("channels")->asArray();
            if (!ldRes.find("applied_settings")->asBool() ||
                !ldRes.find("applied_calibration")->asBool() ||
                arr2[0].find("cal_kit_name")->asString().find("85032F") == std::string::npos ||
                arr2[3].find("sweep_spacing")->asString() != "log") {
                throw std::runtime_error("MCP load_state full restoration mismatch");
            }

            // Change Ch4 spacing to linear, then load calibration_only -> spacing must remain linear while Ch1 keeps 85032F
            JsonValue ch4Lin = JsonValue::makeObject();
            ch4Lin.set("channel", 4);
            ch4Lin.set("spacing", "linear");
            callTool2(2, "configure_channel", std::move(ch4Lin));

            JsonValue ldCal = JsonValue::makeObject();
            ldCal.set("path", mcpCalPath);
            ldCal.set("mode", "calibration_only");
            JsonValue ldCalRes = callTool2(3, "load_state", std::move(ldCal));
            const auto& arr3 = ldCalRes.find("channels")->asArray();
            if (ldCalRes.find("applied_settings")->asBool() ||
                !ldCalRes.find("applied_calibration")->asBool() ||
                arr3[0].find("cal_kit_name")->asString().find("85032F") == std::string::npos ||
                arr3[3].find("sweep_spacing")->asString() != "linear") {
                throw std::runtime_error("MCP load_state calibration_only isolation mismatch");
            }
        }
    }

    auto unknownRespOpt = srv.handleJsonRpcLine(R"({"jsonrpc":"2.0","id":12,"method":"unknown/method"})");
    JsonValue unknownResp;
    if (!unknownRespOpt || !parseJson(*unknownRespOpt, unknownResp, err) || !unknownResp.has("error")) {
        throw std::runtime_error("Expected JSON-RPC error for unknown method");
    }

    auto badToolOpt = srv.handleJsonRpcLine(R"({"jsonrpc":"2.0","id":13,"method":"tools/call","params":{"name":"no_such_tool","arguments":{}}})");
    JsonValue badToolResp;
    if (!badToolOpt || !parseJson(*badToolOpt, badToolResp, err) ||
        !badToolResp.find("result")->find("isError")->asBool()) {
        throw std::runtime_error("Expected isError=true for unknown tool");
    }

    std::filesystem::remove_all(utf8Dir);
    std::cout << "[PASS] JSON parser & MCP server (22 tools, 4-channel state, State Save/Recall, CalKit/TRL/Touchstone/LCR/TDR/Gate/Export)\n";
}

void testCalKitDataBasedAndTrl() {
    auto resolveSampleKit = [](const std::string& filename) -> std::string {
        for (const char* prefix : {"calkits/", "../calkits/"}) {
            std::filesystem::path p = std::filesystem::u8path(std::string(prefix) + filename);
            if (std::filesystem::exists(p)) {
                return p.u8string();
            }
        }
        throw std::runtime_error("Sample cal kit file not found: " + filename);
    };

    std::string err;

    // 1. Verify official Keysight 85031B APC-7 & 85032F Type-N (50) sample JSONs
    CalKitDefinition kit31;
    if (!kit31.loadFromFile(resolveSampleKit("Keysight_85031B_APC7.calkit.json"), err)) {
        throw std::runtime_error("Failed to load 85031B sample JSON: " + err);
    }
    if (!near(kit31.openStd.c0_fF, 92.85, 1e-9) ||
        !near(kit31.openStd.c1_e27, 0.0, 1e-9) ||
        !near(kit31.openStd.c2_e36, 7.2, 1e-9) ||
        !near(kit31.openStd.c3_e45, 4.3, 1e-9) ||
        !near(kit31.openStd.offsetLossGOhmPerSec, 0.7, 1e-9)) {
        throw std::runtime_error("85031B open coefficients mismatch");
    }
    // Zero-delay offset line must cancel Zc loss perturbation identically for Load & Short
    if (!nearC(evalStandardGamma1Port(kit31.loadStd, 10e9, 50.0), Complex(0.0, 0.0), 1e-12) ||
        !nearC(evalStandardGamma1Port(kit31.shortStd, 10e9, 50.0), Complex(-1.0, 0.0), 1e-12)) {
        throw std::runtime_error("85031B zero-delay load/short gamma mismatch");
    }
    {
        const double f = 10e9;
        const double cOpen = 92.85e-15 + 7.2e-36 * f * f + 4.3e-45 * f * f * f;
        const Complex yOpen(0.0, 2.0 * kPi * f * cOpen);
        const Complex expectedOpen = (1.0 - 50.0 * yOpen) / (1.0 + 50.0 * yOpen);
        if (!nearC(evalStandardGamma1Port(kit31.openStd, f, 50.0), expectedOpen, 1e-12)) {
            throw std::runtime_error("85031B 10 GHz open gamma mismatch");
        }
    }

    CalKitDefinition kit32;
    if (!kit32.loadFromFile(resolveSampleKit("Keysight_85032F_TypeN_50.calkit.json"), err)) {
        throw std::runtime_error("Failed to load 85032F sample JSON: " + err);
    }
    if (kit32.standardsCatalog.size() != 7 || !kit32.hasSexedStandards()) {
        throw std::runtime_error("85032F standardsCatalog mismatch");
    }
    if (!kit32.applyGenderSelection(ConnectorSex::Male) ||
        !near(kit32.openStd.offsetDelayPs, 40.856, 1e-6) ||
        !near(kit32.openStd.c1_e27, 2536.8, 1e-6) ||
        !near(kit32.shortStd.offsetDelayPs, 45.955, 1e-6) ||
        !near(kit32.shortStd.offsetZ0Ohm, 49.992, 1e-6) ||
        !near(kit32.shortStd.l0_pH, 3.3998, 1e-6)) {
        throw std::runtime_error("85032F MALE selection mismatch");
    }
    if (!kit32.applyGenderSelection(ConnectorSex::Female) ||
        !near(kit32.openStd.offsetDelayPs, 41.170, 1e-6) ||
        !near(kit32.shortStd.offsetZ0Ohm, 49.99, 1e-6)) {
        throw std::runtime_error("85032F FEMALE selection mismatch");
    }

    // 2. Generalized 3x3 Complex SOLT + Non-Ideal Thru + Port 2 e22 Enhanced Response
    kit32.applyGenderSelection(ConnectorSex::Male);
    kit32.thruStd.source = CalStdSource::Parametric;
    kit32.thruStd.offsetDelayPs = 38.0;
    kit32.thruStd.offsetLossGOhmPerSec = 0.85;
    kit32.thruStd.offsetZ0Ohm = 50.0;
    kit32.enhancedResponse = true;

    std::vector<double> soltFreqs;
    for (int i = 0; i <= 60; ++i) {
        soltFreqs.push_back(100e6 + 98.3333333e6 * i);  // 0.1 .. 6.0 GHz
    }
    const size_t nSolt = soltFreqs.size();

    auto errTermsAt = [](double f) {
        const double g = f / 6e9;
        struct E6 {
            Complex e00, e11, e10e01, e30, e22, e10e32;
        };
        return E6{
            Complex(0.06 * g, -0.04),
            Complex(0.11, -0.07 * g),
            std::polar(0.92 - 0.08 * g, -0.45 * g),
            Complex(0.0004, -0.0003 * g),
            std::polar(0.16, -0.8 * g),
            std::polar(0.89 - 0.09 * g, -0.55 * g)
        };
    };
    auto simRaw1P = [&](double f, Complex gammaTrue) {
        auto e = errTermsAt(f);
        return e.e00 + (e.e10e01 * gammaTrue) / (1.0 - e.e11 * gammaTrue);
    };
    auto simRaw2P = [&](double f, const TwoPortS& sTrue, Complex& outM11, Complex& outM21) {
        auto e = errTermsAt(f);
        const Complex gammaIn = sTrue.s11 + (sTrue.s12 * sTrue.s21 * e.e22) / (1.0 - sTrue.s22 * e.e22);
        outM11 = simRaw1P(f, gammaIn);
        const Complex detS = sTrue.s11 * sTrue.s22 - sTrue.s12 * sTrue.s21;
        const Complex denom = 1.0 - e.e11 * sTrue.s11 - e.e22 * sTrue.s22 + e.e11 * e.e22 * detS;
        outM21 = e.e30 + (e.e10e32 * sTrue.s21) / denom;
    };

    SweepData swO, swS, swL, swI, swT, swDut2P, swDut1P;
    swO.freqHz = swS.freqHz = swL.freqHz = swI.freqHz = swT.freqHz = swDut2P.freqHz = swDut1P.freqHz = soltFreqs;
    std::vector<Complex> trueDut1PS11(nSolt), trueDut2PGammaIn(nSolt), trueDut2PS21(nSolt);
    for (size_t i = 0; i < nSolt; ++i) {
        const double f = soltFreqs[i];
        swO.s11Raw.push_back(simRaw1P(f, evalStandardGamma1Port(kit32.openStd, f, 50.0)));
        swO.s21Raw.emplace_back(0.0, 0.0);
        swS.s11Raw.push_back(simRaw1P(f, evalStandardGamma1Port(kit32.shortStd, f, 50.0)));
        swS.s21Raw.emplace_back(0.0, 0.0);
        swL.s11Raw.push_back(simRaw1P(f, evalStandardGamma1Port(kit32.loadStd, f, 50.0)));
        swL.s21Raw.emplace_back(0.0, 0.0);
        swI.s11Raw.emplace_back(0.0, 0.0);
        swI.s21Raw.push_back(errTermsAt(f).e30);

        Complex mT11, mT21;
        simRaw2P(f, evalStandardTwoPort(kit32.thruStd, f, 50.0), mT11, mT21);
        swT.s11Raw.push_back(mT11);
        swT.s21Raw.push_back(mT21);

        // 1-Port DUT on Port 1
        trueDut1PS11[i] = std::polar(0.42, -2.0 * kPi * f * 65e-12);
        swDut1P.s11Raw.push_back(simRaw1P(f, trueDut1PS11[i]));
        swDut1P.s21Raw.emplace_back(0.0, 0.0);

        // 2-Port DUT with S22=0 (matched output port) -> Enhanced Response recovers S21 & Gamma_in exactly
        TwoPortS dut;
        dut.s11 = std::polar(0.28, -2.0 * kPi * f * 55e-12);
        dut.s21 = std::polar(0.62, -2.0 * kPi * f * 80e-12);
        dut.s12 = dut.s21;
        dut.s22 = Complex(0.0, 0.0);
        trueDut2PGammaIn[i] = dut.s11 + dut.s12 * dut.s21 * errTermsAt(f).e22;
        trueDut2PS21[i] = dut.s21;
        Complex mD11, mD21;
        simRaw2P(f, dut, mD11, mD21);
        swDut2P.s11Raw.push_back(mD11);
        swDut2P.s21Raw.push_back(mD21);
    }

    CalibrationData cal32;
    cal32.calKit = kit32;
    cal32.setStandard('O', swO);
    cal32.setStandard('S', swS);
    cal32.setStandard('L', swL);
    cal32.setStandard('I', swI);
    cal32.setStandard('T', swT);

    SweepData dut1PSolved = swDut1P;
    cal32.apply(dut1PSolved, 50.0);
    SweepData dut2PSolved = swDut2P;
    cal32.apply(dut2PSolved, 50.0);
    for (size_t i = 0; i < nSolt; ++i) {
        if (std::abs(dut1PSolved.s11[i] - trueDut1PS11[i]) > 1e-10) {
            throw std::runtime_error("85032F 1-port generalized SOL failed at idx " + std::to_string(i));
        }
        if (std::abs(dut2PSolved.s11[i] - trueDut2PGammaIn[i]) > 1e-10 ||
            std::abs(dut2PSolved.s21[i] - trueDut2PS21[i]) > 1e-10) {
            throw std::runtime_error("85032F 2-port Enhanced Response failed at idx " + std::to_string(i));
        }
    }
    // Sanity check: Ideal cal kit on the same 85032F raw data must exhibit large high-freq error (> 0.25)
    CalibrationData calIdeal = cal32;
    calIdeal.calKit = makeIdealCalKit(50.0);
    SweepData dutIdealWrong = swDut1P;
    calIdeal.apply(dutIdealWrong, 50.0);
    if (std::abs(dutIdealWrong.s11.back() - trueDut1PS11.back()) < 0.25) {
        throw std::runtime_error("Expected significant high-frequency error when ignoring 85032F offsets");
    }

    // 3. Data-Based Touchstone Standards (75->50 Ohm renormalization & coarse unwrapped polar interpolation)
    const auto tmpDir = std::filesystem::temp_directory_path() / std::filesystem::u8path("nanovna_calkit_trl_検証");
    std::filesystem::create_directories(tmpDir);
    const std::string std75Path = (tmpDir / std::filesystem::u8path("load_100ohm_in_75.s1p")).u8string();
    {
        // Z = 100 Ohm in 75 Ohm reference -> Gamma_75 = 25/175 = 1/7; in 50 Ohm -> Gamma_50 = 50/150 = 1/3
        std::vector<double> f75 = {1e6, 3000e6, 6000e6};
        std::vector<Complex> g75(3, Complex(1.0 / 7.0, 0.0));
        if (!saveTouchstone1Port(std75Path, f75, g75, 75.0, err)) {
            throw std::runtime_error("saveTouchstone1Port 75 Ohm failed: " + err);
        }
        CalStandardDef dbLoad = CalStandardDef::makeIdeal(CalStdKind::Load);
        if (!dbLoad.setFromTouchstoneFile(std75Path, err)) {
            throw std::runtime_error("setFromTouchstoneFile 75 Ohm failed: " + err);
        }
        const Complex g50 = evalStandardGamma1Port(dbLoad, 1500e6, 50.0);
        if (!nearC(g50, Complex(1.0 / 3.0, 0.0), 1e-11)) {
            throw std::runtime_error("Data-Based 75->50 Ohm renormalization mismatch");
        }

        // Coarse offset open: 100 MHz step, 180 ps one-way delay -> 38.88 deg roundtrip rotation per step
        CalStandardDef dbOpen = CalStandardDef::makeIdeal(CalStdKind::Open);
        std::vector<double> fCoarse;
        std::vector<Complex> gCoarse;
        for (int k = 0; k <= 30; ++k) {
            double fk = 100e6 * k;
            fCoarse.push_back(fk);
            gCoarse.push_back(std::polar(1.0, -4.0 * kPi * fk * 180e-12));
        }
        dbOpen.setFromMeasured1Port(fCoarse, gCoarse, 50.0, "Coarse Offset Open");
        const double fMid = 1550e6;
        const Complex gMid = evalStandardGamma1Port(dbOpen, fMid, 50.0);
        const Complex gMidTrue = std::polar(1.0, -4.0 * kPi * fMid * 180e-12);
        if (std::abs(std::abs(gMid) - 1.0) > 1e-11 || !nearC(gMid, gMidTrue, 1e-10)) {
            throw std::runtime_error("Data-Based polar unwrapped interpolation chord-shortening error");
        }
    }

    // 4. 8-Term Multiline TRL + Low-Frequency TRM + Non-Zero Thru + Asymmetric Full 2-Port Flip + .cal v2 I/O
    {
        std::vector<double> trlFreqs;
        trlFreqs.push_back(50e6);  // Low frequency where Line 1 & Line 2 have < 20 deg phase -> exercises TRM Match!
        for (int i = 1; i <= 12; ++i) {
            trlFreqs.push_back(500e6 * i);  // 0.5, 1.0, ..., 3.0 (Line 1 180-deg singularity!), ..., 6.0 GHz
        }
        const size_t nTrl = trlFreqs.size();

        auto leftBoxS = [](double f) -> TwoPortS {
            const double u = f / 6e9;
            const Complex r1 = std::polar(0.14, -0.5 * u);
            const Complex r2 = std::polar(0.11, 0.35 - 0.7 * u);
            const Complex t = std::polar(0.91 - 0.04 * u, -2.0 * kPi * f * 42e-12);
            return {r1, t, t * std::polar(0.98, 0.03), r2};
        };
        auto rightBoxS = [](double f) -> TwoPortS {
            const double u = f / 6e9;
            const Complex r1 = std::polar(0.17, 0.2 - 0.9 * u);
            const Complex r2 = std::polar(0.09, -0.4 * u);
            const Complex t = std::polar(0.88 - 0.05 * u, -2.0 * kPi * f * 58e-12);
            return {r1, t * std::polar(1.02, -0.02), t, r2};
        };
        // Cascade M_meas = X * T_core * Z^(-1) where X = T(leftFixture), Z^(-1) = T(rightFixture)
        auto measureThroughFixtures = [&](double f, const TwoPortS& coreS) -> TwoPortS {
            Mat2x2 tL, tC, tR;
            if (!sToWaveCascade(leftBoxS(f), tL) ||
                !sToWaveCascade(coreS, tC) ||
                !sToWaveCascade(rightBoxS(f), tR)) {
                throw std::runtime_error("Fixture T-matrix conversion failed");
            }
            TwoPortS mS;
            if (!waveCascadeToS(matMul(matMul(tL, tC), tR), mS)) {
                throw std::runtime_error("Fixture S-matrix conversion failed");
            }
            return mS;
        };
        auto measure1PortThroughLeft = [&](double f, Complex gammaCore) -> Complex {
            const TwoPortS ls = leftBoxS(f);
            return ls.s11 + (ls.s12 * ls.s21 * gammaCore) / (1.0 - ls.s22 * gammaCore);
        };
        auto measure1PortThroughRight = [&](double f, Complex gammaCore) -> Complex {
            // Looking from Port 2 into Right fixture (whose Port 1 faces DUT, Port 2 faces VNA Port 2)
            const TwoPortS rs = rightBoxS(f);
            return rs.s22 + (rs.s12 * rs.s21 * gammaCore) / (1.0 - rs.s11 * gammaCore);
        };
        auto idealLineS = [](double f, double losslessThruPs, double extraDelayPs, double extraLossDbPerNs = 0.35) -> TwoPortS {
            const double linMag = std::pow(10.0, -(extraLossDbPerNs * (extraDelayPs * 1e-3)) / 20.0);
            const Complex e = std::polar(linMag, -2.0 * kPi * f * (losslessThruPs + extraDelayPs) * 1e-12);
            return {Complex(0.0, 0.0), e, e, Complex(0.0, 0.0)};
        };

        const double thruDelayPs = 20.0;
        const double line1ExtraPs = 166.6666666667;  // Extra 166.667 ps -> 180 deg singularity at 3.0 GHz!
        const double line2ExtraPs = 62.5;            // Extra 62.5 ps -> 67.5 deg at 3.0 GHz!

        std::vector<Complex> thru11(nTrl), thru21(nTrl), thru12(nTrl), thru22(nTrl);
        std::vector<Complex> l1_11(nTrl), l1_21(nTrl), l1_12(nTrl), l1_22(nTrl);
        std::vector<Complex> l2_11(nTrl), l2_21(nTrl), l2_12(nTrl), l2_22(nTrl);
        std::vector<Complex> refl1(nTrl), refl2(nTrl), match1(nTrl), match2(nTrl);

        std::vector<TwoPortS> asymDutTrue(nTrl);
        std::vector<Complex> fwdMeas11(nTrl), fwdMeas21(nTrl), revMeas11(nTrl), revMeas21(nTrl);
        std::vector<Complex> onePortTrue(nTrl), onePortMeas(nTrl);

        for (size_t i = 0; i < nTrl; ++i) {
            const double f = trlFreqs[i];
            const TwoPortS mThru = measureThroughFixtures(f, idealLineS(f, thruDelayPs, 0.0, 0.0));
            thru11[i] = mThru.s11; thru21[i] = mThru.s21; thru12[i] = mThru.s12; thru22[i] = mThru.s22;

            const TwoPortS mL1 = measureThroughFixtures(f, idealLineS(f, thruDelayPs, line1ExtraPs, 0.35));
            l1_11[i] = mL1.s11; l1_21[i] = mL1.s21; l1_12[i] = mL1.s12; l1_22[i] = mL1.s22;

            const TwoPortS mL2 = measureThroughFixtures(f, idealLineS(f, thruDelayPs, line2ExtraPs, 0.35));
            l2_11[i] = mL2.s11; l2_21[i] = mL2.s21; l2_12[i] = mL2.s12; l2_22[i] = mL2.s22;

            // Unknown Short-like reflect standard with non-trivial fringing phase (identical on both ports)
            const Complex gammaRefl = std::polar(0.97, kPi - 2.0 * kPi * f * 12e-12);
            refl1[i] = measure1PortThroughLeft(f, gammaRefl);
            refl2[i] = measure1PortThroughRight(f, gammaRefl);

            match1[i] = measure1PortThroughLeft(f, Complex(0.0, 0.0));
            match2[i] = measure1PortThroughRight(f, Complex(0.0, 0.0));

            // Asymmetric non-reciprocal 2-port DUT (S11 != S22, S21 != S12)
            TwoPortS dut;
            dut.s11 = std::polar(0.22, -0.7 * (f / 1e9));
            dut.s22 = std::polar(0.35, 0.4 - 0.5 * (f / 1e9));
            dut.s21 = std::polar(0.74, -1.1 * (f / 1e9));
            dut.s12 = std::polar(0.41, -0.8 * (f / 1e9));
            asymDutTrue[i] = dut;

            const TwoPortS mFwd = measureThroughFixtures(f, dut);
            fwdMeas11[i] = mFwd.s11;
            fwdMeas21[i] = mFwd.s21;

            // Physical flip of DUT between Left and Right fixtures swaps (1 <-> 2) of DUT only!
            const TwoPortS dutFlipped{dut.s22, dut.s12, dut.s21, dut.s11};
            const TwoPortS mRev = measureThroughFixtures(f, dutFlipped);
            revMeas11[i] = mRev.s11;
            revMeas21[i] = mRev.s21;

            onePortTrue[i] = std::polar(0.48, 1.1 - 0.9 * (f / 1e9));
            onePortMeas[i] = measure1PortThroughLeft(f, onePortTrue[i]);
        }

        TrlCalibrationData trl;
        trl.tierMode = TrlTierMode::Tier1Direct;
        trl.reflectSign = TrlReflectSign::ShortNegative;
        trl.thruDelayPs = thruDelayPs;
        trl.setThruFull2Port(trlFreqs, thru11, thru21, thru12, thru22);
        trl.setReflectPort1(trlFreqs, refl1);
        trl.setReflectPort2(trlFreqs, refl2);
        trl.addOrUpdateLineFull2Port(0, "Line 1 (166.7ps)", line1ExtraPs, trlFreqs, l1_11, l1_21, l1_12, l1_22);
        trl.addOrUpdateLineFull2Port(1, "Line 2 (62.5ps)", line2ExtraPs, trlFreqs, l2_11, l2_21, l2_12, l2_22);
        trl.setMatchPorts(trlFreqs, match1, match2);

        if (!trl.solve(trlFreqs, err)) {
            throw std::runtime_error("Multiline TRL + TRM solve failed: " + err);
        }

        // Verify Forward + Reverse flip Full 2-Port de-embedding across ALL points (including 50 MHz & 3.0 GHz!)
        trl.dutFwdFreqHz = trlFreqs;
        trl.dutFwdS11 = fwdMeas11;
        trl.dutFwdS21 = fwdMeas21;
        trl.hasDutForward = true;
        std::vector<Complex> out11, out21;
        if (!trl.computeFull2PortFromReverse(trlFreqs, revMeas11, revMeas21, out11, out21, err)) {
            throw std::runtime_error("TRL computeFull2PortFromReverse failed: " + err);
        }
        for (size_t i = 0; i < nTrl; ++i) {
            const TwoPortS& got = trl.full2PortDeembedded[i];
            const TwoPortS& exp = asymDutTrue[i];
            if (std::abs(got.s11 - exp.s11) > 1e-8 ||
                std::abs(got.s21 - exp.s21) > 1e-8 ||
                std::abs(got.s12 - exp.s12) > 1e-8 ||
                std::abs(got.s22 - exp.s22) > 1e-8) {
                throw std::runtime_error("Multiline TRL 2-port de-embedding error > 1e-8 at idx " + std::to_string(i));
            }
            const Complex g1 = trl.deembed1PortAt(trlFreqs[i], onePortMeas[i]);
            if (std::abs(g1 - onePortTrue[i]) > 1e-8) {
                throw std::runtime_error("Multiline TRL 1-port de-embedding error > 1e-8 at idx " + std::to_string(i));
            }
        }

        // Verify .cal v2 save & reload roundtrip preserving Cal Kit + Thru S11 + Solved TRL
        cal32.trl = trl;
        cal32.trl.enabled = true;
        cal32.trl.dutMode = TrlDutApplyMode::OnePortCh0;
        const std::string calV2Path = (tmpDir / std::filesystem::u8path("統合校正_v2.cal")).u8string();
        if (!cal32.saveToFile(calV2Path, err)) {
            throw std::runtime_error("saveToFile .cal v2 failed: " + err);
        }
        CalibrationData calV2Reload;
        if (!calV2Reload.loadFromFile(calV2Path, err)) {
            throw std::runtime_error("loadFromFile .cal v2 failed: " + err);
        }
        if (!calV2Reload.hasThruS11 ||
            calV2Reload.calKit.name != cal32.calKit.name ||
            !calV2Reload.canApplyTrl() ||
            calV2Reload.trl.lines.size() != 2) {
            throw std::runtime_error(".cal v2 roundtrip metadata mismatch");
        }
        const Complex g1Reload = calV2Reload.trl.deembed1PortAt(3000e6, onePortMeas[6]);
        if (std::abs(g1Reload - onePortTrue[6]) > 1e-8) {
            throw std::runtime_error(".cal v2 reloaded TRL 3 GHz de-embedding mismatch");
        }
    }

    std::filesystem::remove_all(tmpDir);
    std::cout << "[PASS] Keysight 85031B/85032F Cal Kits, Data-Based Touchstone, Multiline TRL/TRM & .cal v2\n";
}

void testAxisFormatting() {
    auto hasSci = [](const std::string& s) {
        return s.find('e') != std::string::npos || s.find('E') != std::string::npos;
    };
    auto checkAllUnique = [](const std::vector<AxisTick>& ticks, const char* ctx) {
        std::set<std::string> seen;
        for (const auto& t : ticks) {
            if (t.label.empty()) continue;
            if (!seen.insert(t.label).second) {
                throw std::runtime_error(std::string("Duplicate tick label '") + t.label + "' in " + ctx);
            }
        }
    };

    // 1. Screenshot repro: dB scale [-0.6, 0.2] must render zero as "0.0" without 'e-' or '-'
    {
        auto ticks = generateLinearAxisTicks(-0.6, 0.2, {6, true});
        bool foundZero = false;
        for (const auto& t : ticks) {
            if (hasSci(t.label)) {
                throw std::runtime_error("Unexpected scientific notation in dB [-0.6, 0.2]: " + t.label);
            }
            if (std::abs(t.value) < 1e-12) {
                foundZero = true;
                if (t.value != 0.0 || t.label != "0.0") {
                    throw std::runtime_error("Zero tick mismatch in [-0.6, 0.2]: got '" + t.label + "'");
                }
            }
        }
        if (!foundZero) {
            throw std::runtime_error("Missing zero tick in [-0.6, 0.2]");
        }
        checkAllUnique(ticks, "dB [-0.6, 0.2]");
    }

    // 2. Fine dB scales (preferFixed=true)
    {
        auto t1 = generateLinearAxisTicks(-0.002, 0.002, {6, true});
        for (const auto& t : t1) {
            if (hasSci(t.label)) {
                throw std::runtime_error("Unexpected scientific notation in dB [-0.002, 0.002]: " + t.label);
            }
        }
        checkAllUnique(t1, "dB [-0.002, 0.002]");

        auto t2 = generateLinearAxisTicks(-0.0005, 0.0005, {6, true});
        for (const auto& t : t2) {
            if (hasSci(t.label)) {
                throw std::runtime_error("Unexpected scientific notation in dB [-0.0005, 0.0005]: " + t.label);
            }
        }
        checkAllUnique(t2, "dB [-0.0005, 0.0005]");

        auto t3 = generateLinearAxisTicks(-0.0003, 0.0003, {6, true});
        bool foundZero = false;
        bool foundSci = false;
        for (const auto& t : t3) {
            if (t.label == "0") foundZero = true;
            if (hasSci(t.label)) foundSci = true;
        }
        if (!foundZero || !foundSci) {
            throw std::runtime_error("Expected compact scientific with exact '0' in dB [-0.0003, 0.0003]");
        }
        checkAllUnique(t3, "dB [-0.0003, 0.0003]");

        auto t4 = generateLinearAxisTicks(-10.0003, -9.9997, {6, true});
        for (const auto& t : t4) {
            if (hasSci(t.label)) {
                throw std::runtime_error("Unexpected scientific notation in dB [-10.0003, -9.9997]: " + t.label);
            }
        }
        checkAllUnique(t4, "dB [-10.0003, -9.9997]");
    }

    // 3. Narrow-span zoom (must have unique labels)
    {
        auto z1 = generateLinearAxisTicks(49.98, 50.02, {6, false});
        if (z1.size() < 3) throw std::runtime_error("Too few ticks in [49.98, 50.02]");
        checkAllUnique(z1, "zoom [49.98, 50.02]");

        auto z2 = generateLinearAxisTicks(144.000, 144.010, {8, false});
        if (z2.size() < 3) throw std::runtime_error("Too few ticks in [144.000, 144.010]");
        checkAllUnique(z2, "zoom [144.000, 144.010]");
    }

    // 4. TDR / D tiny scale (preferFixed=false): fixed-point without mixing
    {
        auto td = generateLinearAxisTicks(0.0, 0.008, {6, false});
        if (td.empty()) throw std::runtime_error("Empty ticks in [0.0, 0.008]");
        for (const auto& t : td) {
            if (hasSci(t.label)) {
                throw std::runtime_error("Unexpected scientific notation in [0.0, 0.008]: " + t.label);
            }
        }
        if (td.front().label != "0.000" || td.back().label != "0.008") {
            throw std::runtime_error("Unexpected fixed labels in [0.0, 0.008]: " + td.front().label + ".." + td.back().label);
        }
        checkAllUnique(td, "TDR [0.0, 0.008]");
    }

    // 5. Large Impedance scale (Rp/Xs, preferFixed=false)
    {
        auto lg = generateLinearAxisTicks(-1e6, 1e6, {6, false});
        bool hasZero = false;
        bool hasCompact1e6 = false;
        for (const auto& t : lg) {
            if (t.label == "0") hasZero = true;
            if (t.label == "1e6") hasCompact1e6 = true;
            if (t.label.find("e+") != std::string::npos) {
                throw std::runtime_error("Non-compact e+ in large scale label: " + t.label);
            }
        }
        if (!hasZero || !hasCompact1e6) {
            throw std::runtime_error("Expected '0' and '1e6' in [-1e6, 1e6]");
        }
        checkAllUnique(lg, "Impedance [-1e6, 1e6]");
    }

    // 6. Log axes (|Z| & Freq)
    {
        auto l1 = generateLogAxisTicks(0.1, 1e5);
        std::set<std::string> labels;
        for (const auto& t : l1) {
            if (!t.label.empty()) labels.insert(t.label);
        }
        for (const char* req : {"0.1", "1", "10", "100", "1000", "1e4", "1e5"}) {
            if (!labels.count(req)) {
                throw std::runtime_error(std::string("Missing log label: ") + req);
            }
        }

        auto countLabeled = [](const std::vector<AxisTick>& ts) {
            int n = 0;
            for (const auto& t : ts) if (!t.label.empty()) ++n;
            return n;
        };
        if (countLabeled(generateLogAxisTicks(20.0, 80.0)) < 2) {
            throw std::runtime_error("Too few log labels in [20, 80]");
        }
        if (countLabeled(generateLogAxisTicks(12.0, 18.0)) < 2) {
            throw std::runtime_error("Too few log labels in [12, 18]");
        }
    }

    // 7. Marker formatting & negative-zero prevention
    {
        std::string m0 = formatMarkerValue(-5.55e-17, false, 0.8, true);
        if (m0 != "0") {
            throw std::runtime_error("Expected '0' for -5.55e-17 marker, got: " + m0);
        }
        std::string m1 = formatMarkerValue(-0.0035, false, 0.8, true);
        if (hasSci(m1)) {
            throw std::runtime_error("Expected fixed marker for -0.0035 on 0.8 dB span, got: " + m1);
        }
        std::string m2 = formatFixedNormalized(-1e-12, 2);
        if (m2 != "0.00") {
            throw std::runtime_error("Negative zero not normalized: " + m2);
        }
    }

    // 8. Safety on extreme offset [1e12, 1e12 + 1.0]
    {
        auto ext = generateLinearAxisTicks(1e12, 1e12 + 1.0, {6, false});
        if (ext.empty() || ext.size() > 64) {
            throw std::runtime_error("Extreme offset ticks count out of bounds");
        }
    }

    // 9. Narrow-span Log-X tick fallback & marker precision (e.g. UHF/crystal narrow sweeps in Log X)
    for (auto [lo, hi] : std::vector<std::pair<double, double>>{{430.0, 430.5}, {433.0, 433.2}, {10.0, 10.01}}) {
        auto ticks = generateLogAxisTicks(lo, hi);
        if (ticks.size() < 3) {
            throw std::runtime_error("Narrow-span log ticks returned too few ticks");
        }
        std::vector<std::string> seen;
        for (const auto& t : ticks) {
            if (t.value < lo - 1e-6 || t.value > hi + 1e-6) {
                throw std::runtime_error("Narrow-span log tick outside [lo, hi]");
            }
            if (t.label.empty()) continue;
            if (std::find(seen.begin(), seen.end(), t.label) != seen.end()) {
                throw std::runtime_error("Duplicate narrow-span log tick label: " + t.label);
            }
            seen.push_back(t.label);
        }
        if (seen.size() < 3) {
            throw std::runtime_error("Narrow-span log ticks produced too few distinct labels");
        }
    }
    {
        std::string mUhf = formatMarkerValue(433.125, true, 0.2, false);
        if (mUhf != "433.125") {
            throw std::runtime_error("Narrow-span Log X marker precision lost: " + mUhf);
        }
        std::string mGHz = formatMarkerValue(1433.125, true, 0.2, false);
        if (mGHz != "1433.125") {
            throw std::runtime_error("Narrow-span GHz Log X marker precision lost: " + mGHz);
        }
        std::string mWide = formatMarkerValue(250.4, true, 300.0, false);
        if (mWide != "250.4") {
            throw std::runtime_error("Wide-span Log X marker changed unexpectedly: " + mWide);
        }
    }

    std::cout << "[PASS] Axis tick generation, zero-snap & formatting (dB/Impedance/TDR/Log/Marker)\n";
}

void testPseudoLogSweepAndAnalysis() {
    auto expandV2Quantized = [](const std::vector<SweepSegmentPlan>& plans, int expectedTotal, int segLimit) {
        std::vector<double> freqs;
        int sumPts = 0;
        for (const auto& seg : plans) {
            if (seg.points < 2 || seg.points > segLimit) {
                throw std::runtime_error("Segment points out of [2, segLimit]: " + std::to_string(seg.points));
            }
            const uint64_t s0 = static_cast<uint64_t>(std::llround(seg.startHz));
            const uint64_t st = static_cast<uint64_t>(std::llround(seg.stepHz));
            for (int i = 0; i < seg.points; ++i) {
                double f = static_cast<double>(s0 + static_cast<uint64_t>(i) * st);
                if (!freqs.empty() && f <= freqs.back()) {
                    throw std::runtime_error("Non-monotonic or duplicate quantized frequency at " +
                                             std::to_string(f) + " after " + std::to_string(freqs.back()));
                }
                freqs.push_back(f);
            }
            sumPts += seg.points;
        }
        if (sumPts != expectedTotal || static_cast<int>(freqs.size()) != expectedTotal) {
            throw std::runtime_error("Total segment points mismatch");
        }
        return freqs;
    };

    // 1. Linear segLimit+1 boundary (102 pts with segLimit=101 must split as 100 + 2, never 101 + 1)
    {
        auto plans = buildSweepSegments(1e6, 150e6, 102, SweepSpacing::Linear, 101);
        if (plans.size() != 2 || plans[0].points != 100 || plans[1].points != 2) {
            throw std::runtime_error("Linear segLimit+1 safe chunking failed");
        }
        auto freqs = expandV2Quantized(plans, 102, 101);
        if (!near(freqs.front(), 1e6, 1.0) || !near(freqs.back(), 150e6, 100.0)) {
            throw std::runtime_error("Linear chunked endpoints mismatch");
        }
    }

    // 2. Wideband 3 sub-bands/decade: 50 kHz - 300 MHz (201 pts -> 11 sub-bands, 2nd pt < 55 kHz)
    std::vector<double> logFreqs300;
    {
        auto plans = buildSweepSegments(50e3, 300e6, 201, SweepSpacing::Log, 201);
        if (plans.size() != 11) {
            throw std::runtime_error("Expected 11 sub-bands for 50 kHz - 300 MHz (201 pts), got " +
                                     std::to_string(plans.size()));
        }
        logFreqs300 = expandV2Quantized(plans, 201, 201);
        if (!near(logFreqs300.front(), 50e3, 1.0) || !near(logFreqs300.back(), 300e6, 1.0)) {
            throw std::runtime_error("Pseudo-log 50 kHz - 300 MHz endpoints mismatch");
        }
        if (logFreqs300[1] >= 55e3) {
            throw std::runtime_error("Pseudo-log 2nd frequency not dense at low end: " +
                                     std::to_string(logFreqs300[1]));
        }
    }

    // 3. Wideband 5.1 decades (50 kHz - 6.3 GHz): 201 pts -> 15 sub-bands; 101 pts -> 12; 51 pts -> 6 (auto-throttle)
    {
        auto p201 = buildSweepSegments(50e3, 6.3e9, 201, SweepSpacing::Log, 201);
        if (p201.size() != 15) {
            throw std::runtime_error("Expected 15 sub-bands for 50 kHz - 6.3 GHz (201 pts), got " +
                                     std::to_string(p201.size()));
        }
        auto f201 = expandV2Quantized(p201, 201, 201);
        if (!near(f201.front(), 50e3, 1.0) || !near(f201.back(), 6.3e9, 1.0)) {
            throw std::runtime_error("Pseudo-log 6.3 GHz endpoints mismatch");
        }

        auto p101 = buildSweepSegments(50e3, 6.3e9, 101, SweepSpacing::Log, 201);
        if (p101.size() != 12) {
            throw std::runtime_error("Expected 12 auto-throttled sub-bands for 101 pts, got " +
                                     std::to_string(p101.size()));
        }
        expandV2Quantized(p101, 101, 201);

        auto p51 = buildSweepSegments(50e3, 6.3e9, 51, SweepSpacing::Log, 201);
        if (p51.size() != 6) {
            throw std::runtime_error("Expected 6 auto-throttled sub-bands for 51 pts, got " +
                                     std::to_string(p51.size()));
        }
        expandV2Quantized(p51, 51, 201);
    }

    // 4. Narrowband & very-small-point fallbacks
    {
        auto pNarrow = buildSweepSegments(100e6, 150e6, 201, SweepSpacing::Log, 201);
        if (pNarrow.size() != 1 || pNarrow[0].points != 201) {
            throw std::runtime_error("Expected linear fallback for Stop/Start == 1.5");
        }
        auto p4 = buildSweepSegments(50e3, 300e6, 4, SweepSpacing::Log, 201);
        if (p4.size() != 1 || p4[0].points != 4) {
            throw std::runtime_error("Expected linear fallback for 4 points");
        }
        auto p5 = buildSweepSegments(50e3, 300e6, 5, SweepSpacing::Log, 201);
        if (p5.size() != 2) {
            throw std::runtime_error("Expected 2 sub-bands for 5 points");
        }
        expandV2Quantized(p5, 5, 201);
    }

    // 5. High-point integer-Hz quantization stress test (50 kHz - 500 kHz, 4001 pts, segLimit=201 & 101)
    for (int segLim : {201, 101}) {
        auto plans = buildSweepSegments(50e3, 500e3, 4001, SweepSpacing::Log, segLim);
        auto freqs = expandV2Quantized(plans, 4001, segLim);
        if (!near(freqs.front(), 50e3, 1.0) || freqs.back() > 501e3 || freqs.back() < 498e3) {
            throw std::runtime_error("High-point integer-Hz quantized endpoints out of tolerance");
        }
    }

    // 6. End-to-end RF analysis on pseudo-log grid: Low-freq SRF, Group Delay, SOLT & TDR/Gate
    {
        // Series RLC: R = 2 Ohm, L = 100 uH, C = 1 nF -> SRF = 1 / (2*pi*sqrt(100uH*1nF)) = 503.29 kHz
        // (Completely invisible to a linear 50 kHz - 300 MHz 201-pt sweep whose 2nd point is 1.55 MHz!)
        SweepData sw;
        sw.freqHz = logFreqs300;
        const double tau = 5.0e-9;  // 5 ns delay line for S21 Group Delay
        for (double f : sw.freqHz) {
            const double w = 2.0 * kPi * f;
            const Complex z(2.0, w * 100e-6 - 1.0 / (w * 1e-9));
            const Complex s11 = (z - 50.0) / (z + 50.0);
            const Complex s21 = std::polar(0.95, -w * tau);
            sw.s11Raw.push_back(s11);
            sw.s21Raw.push_back(s21);
        }
        sw.s11Cal = sw.s11Raw;
        sw.s21Cal = sw.s21Raw;
        sw.s11 = sw.s11Raw;
        sw.s21 = sw.s21Raw;

        auto imp = computeImpedanceSweep(sw, ImpedanceMethod::S11_Reflection, 50.0);
        auto srf = findSelfResonantFrequency(imp);
        if (!srf.has_value() || !near(*srf, 503.29e3, 15e3)) {
            throw std::runtime_error("Pseudo-log low-frequency SRF detection failed");
        }

        auto gd = computeVnaTrace(sw.freqHz, sw.s21, VnaFormat::GroupDelayNs);
        for (size_t i = 2; i + 2 < gd.size(); ++i) {
            if (!near(gd[i], 5.0, 0.05)) {
                throw std::runtime_error("Pseudo-log Group Delay inaccurate at idx " + std::to_string(i) +
                                         ": " + std::to_string(gd[i]));
            }
        }

        // Cross-grid SOLT: linear calibration applied to pseudo-log sweep
        CalibrationData cal;
        SweepData linO, linS, linL;
        const Complex e00(0.03, -0.02), e11(0.05, 0.04), eTrack(0.92, -0.05);
        auto distort = [&](Complex g) { return e00 + (eTrack * g) / (1.0 - e11 * g); };
        for (int i = 0; i < 101; ++i) {
            double f = 50e3 + (300e6 - 50e3) * static_cast<double>(i) / 100.0;
            linO.freqHz.push_back(f); linO.s11Raw.push_back(distort(Complex(1.0, 0.0))); linO.s21Raw.emplace_back(0.0, 0.0);
            linS.freqHz.push_back(f); linS.s11Raw.push_back(distort(Complex(-1.0, 0.0))); linS.s21Raw.emplace_back(0.0, 0.0);
            linL.freqHz.push_back(f); linL.s11Raw.push_back(distort(Complex(0.0, 0.0))); linL.s21Raw.emplace_back(0.0, 0.0);
        }
        cal.setStandard('O', linO);
        cal.setStandard('S', linS);
        cal.setStandard('L', linL);

        SweepData meas = sw;
        for (size_t i = 0; i < meas.size(); ++i) {
            meas.s11Raw[i] = distort(sw.s11[i]);
        }
        cal.apply(meas, 50.0);
        for (size_t i = 0; i < meas.size(); ++i) {
            if (std::abs(meas.s11[i] - sw.s11[i]) > 1e-4) {
                throw std::runtime_error("Cross-grid SOLT calibration error on pseudo-log sweep");
            }
        }

        // TDR & Time Gate polar-unwrapped resampling on pseudo-log grid
        // Single reflection at 2.0 m (VF = 0.66 -> round-trip delay ~ 20.22 ns)
        const double vf = 0.66;
        const double rtDelay = (2.0 * 2.0) / (299792458.0 * vf);
        std::vector<Complex> reflS11;
        reflS11.reserve(logFreqs300.size());
        for (double f : logFreqs300) {
            reflS11.push_back(0.5 * std::polar(1.0, -2.0 * kPi * f * rtDelay));
        }
        TdrResult tdr = computeTdr(logFreqs300, reflS11, vf, WindowType::Hann, false);
        if (tdr.distanceM.empty() || !near(tdr.bandpassPeakDistanceM, 2.0, 0.25)) {
            throw std::runtime_error("Pseudo-log TDR peak distance mismatch: " +
                                     std::to_string(tdr.bandpassPeakDistanceM));
        }
        TimeGateConfig gCfg;
        gCfg.enabled = true;
        gCfg.mode = GateMode::Bandpass;
        gCfg.unit = GateUnit::DistanceM;
        gCfg.startValue = 1.0;
        gCfg.stopValue = 3.0;
        gCfg.velocityFactor = vf;
        auto gated = applyTimeDomainGate(logFreqs300, reflS11, gCfg, false);
        if (gated.size() != reflS11.size() || !near(std::abs(gated[gated.size() / 2]), 0.5, 0.12)) {
            throw std::runtime_error("Pseudo-log Time Domain Gate passband amplitude mismatch");
        }
    }

    std::cout << "[PASS] Pseudo-log sweep segmentation (3/dec + auto-throttle), integer-Hz safety & RF analysis\n";
}

void testAppStateSaveAndRecall() {
    const auto dir = std::filesystem::temp_directory_path() / std::filesystem::u8path("nanolite_設定状態テスト");
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);

    const std::string fullPath = (dir / std::filesystem::u8path("全設定校正.vnas.json")).u8string();
    const std::string calPath = (dir / std::filesystem::u8path("校正状態のみ.vnacal.json")).u8string();
    const std::string setPath = (dir / std::filesystem::u8path("設定のみ.vnas.json")).u8string();

    // 1. Build a rich 4-channel state with real 2-port SOLT + Thru S11 + Keysight 85032F + Port Ext on Ch1
    AppSetupState src = AppSetupState::makeDefault();
    src.language = "en";
    src.activeChannel = 2;  // Ch3
    src.altSweepEnabled = true;
    src.multiChViewMode = 3;  // SplitGrid
    src.autoRestoreSession = true;
    src.lastPort = "COM8";
    src.window = {true, 1440, 900, false, 600};

    // Synthesize distorted 2-port SOLT standards for Ch1 (50 kHz - 300 MHz, 21 pts)
    auto& ch0 = src.channels[0];
    ch0.startMHz = 0.05;
    ch0.stopMHz = 300.0;
    ch0.points = 21;
    ch0.averages = 4;
    ch0.ifbwHz = 400;
    ch0.sweepSpacing = SweepSpacing::Log;
    ch0.z0Ohm = 50.0;
    ch0.vnaFormatIdx = 5;  // ReturnLoss
    ch0.vnaLogX = true;
    ch0.impLogX = false;
    ch0.vnaYRanges[0] = {false, -70.0, 5.0, true};
    ch0.vnaMarkers.activeIdx = 1;
    ch0.vnaMarkers.items[0] = {true, 10.5};
    ch0.vnaMarkers.items[1] = {true, 145.0};
    ch0.gateCfg.enabled = true;
    ch0.gateCfg.mode = GateMode::Notch;
    ch0.gateCfg.startValue = 0.5;
    ch0.gateCfg.stopValue = 1.8;

    ch0.calData.calKit = makeKeysight85032FCalKit(ConnectorSex::Male);
    ch0.calData.calKit.enhancedResponse = true;
    ch0.calData.portExtensionPs = 23.5;
    const Complex e00(0.04, -0.03), e11(0.07, 0.05), eTrack(0.91, -0.06);
    const Complex e30(0.002, -0.001), e22(0.06, -0.04), eThruTrack(0.88, 0.04);
    auto distort1P = [&](Complex g) { return e00 + (eTrack * g) / (1.0 - e11 * g); };

    SweepData swO, swS, swL, swI, swT;
    for (int i = 0; i < 21; ++i) {
        const double f = 50e3 + (300e6 - 50e3) * static_cast<double>(i) / 20.0;
        const Complex gO = evalStandardGamma1Port(ch0.calData.calKit.openStd, f, 50.0);
        const Complex gS = evalStandardGamma1Port(ch0.calData.calKit.shortStd, f, 50.0);
        const Complex gL = evalStandardGamma1Port(ch0.calData.calKit.loadStd, f, 50.0);
        const TwoPortS tStd = evalStandardTwoPort(ch0.calData.calKit.thruStd, f, 50.0);
        const Complex detT = tStd.s11 * tStd.s22 - tStd.s12 * tStd.s21;
        const Complex gammaInT = tStd.s11 + (tStd.s12 * tStd.s21 * e22) / (1.0 - tStd.s22 * e22);
        const Complex mT11 = distort1P(gammaInT);
        const Complex mT21 = e30 + (eThruTrack * tStd.s21) / (1.0 - e11 * tStd.s11 - e22 * tStd.s22 + e11 * e22 * detT);

        swO.freqHz.push_back(f); swO.s11Raw.push_back(distort1P(gO)); swO.s21Raw.emplace_back(0.0, 0.0);
        swS.freqHz.push_back(f); swS.s11Raw.push_back(distort1P(gS)); swS.s21Raw.emplace_back(0.0, 0.0);
        swL.freqHz.push_back(f); swL.s11Raw.push_back(distort1P(gL)); swL.s21Raw.emplace_back(0.0, 0.0);
        swI.freqHz.push_back(f); swI.s11Raw.push_back(distort1P(gL)); swI.s21Raw.push_back(e30);
        swT.freqHz.push_back(f); swT.s11Raw.push_back(mT11); swT.s21Raw.push_back(mT21);
    }
    ch0.calData.setStandard('O', swO);
    ch0.calData.setStandard('S', swS);
    ch0.calData.setStandard('L', swL);
    ch0.calData.setStandard('I', swI);
    ch0.calData.setStandard('T', swT);
    ch0.hasCalibration = true;

    // Customize Ch2 with 75 Ohm & TRL solved calibration
    auto& ch1 = src.channels[1];
    ch1.startMHz = 430.0;
    ch1.stopMHz = 440.0;
    ch1.points = 51;
    ch1.z0Ohm = 75.0;
    ch1.impMethod = ImpedanceMethod::S21_ShuntThru;
    ch1.impModelIdx = 1;

    std::string err;
    if (!saveAppSetupState(fullPath, src, StateScope::Full, err, true) ||
        !saveAppSetupState(calPath, src, StateScope::CalibrationOnly, err, false) ||
        !saveAppSetupState(setPath, src, StateScope::SettingsOnly, err, false)) {
        throw std::runtime_error("saveAppSetupState failed: " + err);
    }

    // 2. Verify Full round-trip + exact calibrated S11/S21 recovery without re-calibrating
    AppSetupState loadedFull;
    if (!loadAppSetupState(fullPath, loadedFull, err)) {
        throw std::runtime_error("loadAppSetupState(full) failed: " + err);
    }
    if (loadedFull.scope != StateScope::Full ||
        loadedFull.language != "en" ||
        loadedFull.activeChannel != 2 ||
        !loadedFull.altSweepEnabled ||
        loadedFull.multiChViewMode != 3 ||
        loadedFull.lastPort != "COM8" ||
        !loadedFull.window.valid || loadedFull.window.width != 1440 ||
        loadedFull.channels[0].sweepSpacing != SweepSpacing::Log ||
        !loadedFull.channels[0].vnaLogX ||
        loadedFull.channels[0].impLogX ||
        !near(loadedFull.channels[0].vnaYRanges[0].minVal, -70.0, 1e-6) ||
        !near(loadedFull.channels[0].vnaMarkers.items[1].x, 145.0, 1e-6) ||
        !loadedFull.channels[0].gateCfg.enabled ||
        loadedFull.channels[0].gateCfg.mode != GateMode::Notch ||
        !near(loadedFull.channels[1].z0Ohm, 75.0, 1e-6) ||
        loadedFull.channels[1].impMethod != ImpedanceMethod::S21_ShuntThru) {
        throw std::runtime_error("Full state round-trip field mismatch");
    }

    // Apply original vs restored CalibrationData to a synthetic DUT and assert identical de-embedded S11/S21
    SweepData dutOrig, dutRestored;
    const Complex dutS11True(0.25, -0.35), dutS21True(0.6, 0.2);
    for (double f : swO.freqHz) {
        dutOrig.freqHz.push_back(f);
        dutOrig.s11Raw.push_back(distort1P(dutS11True));
        dutOrig.s21Raw.push_back(e30 + (eThruTrack * dutS21True) / (1.0 - e11 * dutS11True));
    }
    dutRestored = dutOrig;
    src.channels[0].calData.apply(dutOrig, 50.0);
    loadedFull.channels[0].calData.apply(dutRestored, 50.0);
    for (size_t i = 0; i < dutOrig.size(); ++i) {
        if (std::abs(dutOrig.s11[i] - dutRestored.s11[i]) > 1e-9 ||
            std::abs(dutOrig.s21[i] - dutRestored.s21[i]) > 1e-9) {
            throw std::runtime_error("Restored Full state calibration diverged from original calibration");
        }
    }

    // 3. Verify CalibrationOnly file & extracting CalibrationOnly from Full file
    AppSetupState loadedCal;
    if (!loadAppSetupState(calPath, loadedCal, err) || loadedCal.scope != StateScope::CalibrationOnly) {
        throw std::runtime_error("loadAppSetupState(calibration_only) failed: " + err);
    }
    VnaChannelCore targetCore;
    targetCore.startMHz = 100.0;
    targetCore.stopMHz = 200.0;
    targetCore.sweepSpacing = SweepSpacing::Linear;
    targetCore.gateCfg.enabled = false;
    bool applySet = false, applyCal = false;
    if (!resolveStateLoadActions(loadedCal.scope, StateLoadMode::Auto, applySet, applyCal, err) ||
        applySet || !applyCal) {
        throw std::runtime_error("resolveStateLoadActions(cal_only, auto) mismatch");
    }
    loadedCal.channels[0].applyCoreTo(targetCore, applySet, applyCal);
    if (!near(targetCore.startMHz, 100.0, 1e-6) ||
        targetCore.sweepSpacing != SweepSpacing::Linear ||
        !targetCore.calData.canApply1Port() ||
        !targetCore.calData.canApply2Port() ||
        !targetCore.calData.hasThruS11 ||
        !near(targetCore.calData.portExtensionPs, 23.5, 1e-6)) {
        throw std::runtime_error("CalibrationOnly recall overwrote settings or lost calibration");
    }

    // Extracting calibration only from Full file must succeed; from SettingsOnly must fail cleanly
    if (!resolveStateLoadActions(StateScope::Full, StateLoadMode::CalibrationOnly, applySet, applyCal, err) ||
        applySet || !applyCal) {
        throw std::runtime_error("Extracting CalibrationOnly from Full state failed");
    }
    if (resolveStateLoadActions(StateScope::SettingsOnly, StateLoadMode::CalibrationOnly, applySet, applyCal, err)) {
        throw std::runtime_error("Expected error when requesting CalibrationOnly from SettingsOnly file");
    }

    // SettingsOnly recall must preserve existing calibration on targetCore
    AppSetupState loadedSet;
    if (!loadAppSetupState(setPath, loadedSet, err) || loadedSet.scope != StateScope::SettingsOnly) {
        throw std::runtime_error("loadAppSetupState(settings_only) failed");
    }
    if (!resolveStateLoadActions(loadedSet.scope, StateLoadMode::Auto, applySet, applyCal, err) ||
        !applySet || applyCal) {
        throw std::runtime_error("resolveStateLoadActions(settings_only, auto) mismatch");
    }
    loadedSet.channels[0].applyCoreTo(targetCore, applySet, applyCal);
    if (!near(targetCore.startMHz, 0.05, 1e-6) || !targetCore.calData.canApply1Port()) {
        throw std::runtime_error("SettingsOnly recall failed to update settings or wiped existing calibration");
    }

    // 4. Summary helper & corrupt/out-of-range JSON safety
    if (summarizeStateFileBrief(fullPath).empty() || summarizeStateFileBrief(calPath).empty() ||
        !summarizeStateFileBrief((dir / "missing.vnas.json").u8string()).empty()) {
        throw std::runtime_error("summarizeStateFileBrief mismatch");
    }
    {
        JsonValue badFmt;
        parseJson(R"({"format":"WrongTool","version":1,"channels":[]})", badFmt, err);
        AppSetupState dummy;
        if (appSetupStateFromJson(badFmt, "", dummy, err)) {
            throw std::runtime_error("Expected rejection of invalid format tag");
        }

        // Out-of-range values must clamp safely instead of crashing
        JsonValue wild;
        parseJson(
            R"({"format":"NanoLite_VNA_Suite_State","version":1,"scope":"settings_only","global":{"active_channel":99,"multi_ch_view_mode":"bogus"},"channels":[{"channel":1,"start_mhz":-5,"stop_mhz":-1,"points":999999,"averages":-10,"z0_ohm":-50,"vna_y_ranges":[{"auto_scale":false,"min":20,"max":-20}]}]})",
            wild,
            err);
        AppSetupState clamped;
        if (!appSetupStateFromJson(wild, "", clamped, err)) {
            throw std::runtime_error("Expected safe clamping for out-of-range settings JSON: " + err);
        }
        if (clamped.activeChannel != 3 ||
            clamped.channels[0].points != 4001 ||
            clamped.channels[0].averages != 1 ||
            clamped.channels[0].z0Ohm <= 0.0 ||
            clamped.channels[0].stopMHz <= clamped.channels[0].startMHz ||
            !clamped.channels[0].vnaYRanges[0].autoScale) {
            throw std::runtime_error("Out-of-range state clamping did not enforce safe bounds");
        }
    }

    std::filesystem::remove_all(dir, ec);
    std::cout << "[PASS] AppSetupState Save/Recall (Full + Cal, Cal-Only, Settings-Only, UTF-8 path, clamping)\n";
}

void testReferenceManualRenderer() {
    for (bool isEn : {false, true}) {
        const std::string md = getReferenceManualMarkdown(isEn);
        if (md.size() < 4000) {
            throw std::runtime_error("Embedded Reference Manual unexpectedly short");
        }
        ManualRenderResult r = renderManualMarkdownToWxHtml(md, "");
        if (r.chapters.size() != 8) {
            throw std::runtime_error("Expected 8 chapters in Reference Manual, got " +
                                     std::to_string(r.chapters.size()));
        }
        if (r.html.find("$$") != std::string::npos ||
            r.html.find("\\frac") != std::string::npos ||
            r.html.find("\\Gamma") != std::string::npos ||
            r.html.find("<table") == std::string::npos) {
            throw std::runtime_error("Unconverted Markdown/LaTeX token found in rendered manual HTML");
        }
        ManualRenderResult rHit = renderManualMarkdownToWxHtml(md, "85032F");
        if (rHit.searchMatchCount < 1 || rHit.html.find("name=\"hit-0\"") == std::string::npos) {
            throw std::runtime_error("Search highlighting failed for '85032F'");
        }
        const std::string browserHtml = renderManualMarkdownToBrowserHtml(md, "Manual Test");
        if (browserHtml.find("<!DOCTYPE html>") == std::string::npos ||
            browserHtml.find("Yu Gothic UI") != std::string::npos) {
            throw std::runtime_error("Standalone browser HTML wrapper invalid or contains broken Yu Gothic UI font");
        }
        if (r.html.find("<h4") != std::string::npos ||
            r.html.find("\\ell") != std::string::npos ||
            r.html.find("\\circ") != std::string::npos ||
            r.html.find("<sup>circ</sup>") != std::string::npos ||
            r.html.find("\xCE\xB1" "ell") != std::string::npos) {
            throw std::runtime_error("Forced-italic <h4> or unconverted \\ell / \\circ found in rendered manual HTML");
        }
    }

    // Verify ISO 80000-2 / TeX italic vs. upright separation on concrete math & heading cases
    {
        const std::string sampleMd =
            "#### (1) 収録範囲内（$f_{\\min} \\le f \\le f_{\\max}$）\n\n"
            "$$C(f) = C_0 \\cdot 10^{-15} \\quad [\\text{F}]$$\n\n"
            "位相 $90^\\circ$、$\\Gamma_T = +1$、$\\gamma\\ell = \\alpha\\ell + j\\beta\\ell$、"
            "$\\mathbf{M}_{\\text{Thru}}$。\n";
        const ManualRenderResult sr = renderManualMarkdownToWxHtml(sampleMd, "");

        // Variables & lowercase Greek must be italic; numerals, units, functions, brackets, uppercase Greek upright
        const char* mustContain[] = {
            "<i>f</i><sub>min</sub>",
            "<i>f</i><sub>max</sub>",
            "<i>C</i>(<i>f</i>) = <i>C</i><sub>0</sub>",
            "10<sup>-15</sup>",
            "[F]",
            "90\xC2\xB0",
            "\xCE\x93<sub><i>T</i></sub> = +1",
            "<i>\xCE\xB3\xE2\x84\x93</i> = <i>\xCE\xB1\xE2\x84\x93</i> + <i>j\xCE\xB2\xE2\x84\x93</i>",
            "<b>M</b><sub>Thru</sub>",
        };
        for (const char* tok : mustContain) {
            if (sr.html.find(tok) == std::string::npos) {
                throw std::runtime_error(std::string("Math typography check missing expected token: ") + tok +
                                         "\nActual HTML:\n" + sr.html);
            }
        }
        const char* mustNotContain[] = {
            "<h4",
            "<i>[F]</i>",
            "<i>0</i>",
            "<i>10</i>",
            "<i>-15</i>",
            "<i>min</i>",
            "<i>max</i>",
            "<i>\xCE\x93</i>",
            "<b><i>M</i></b>",
        };
        for (const char* bad : mustNotContain) {
            if (sr.html.find(bad) != std::string::npos) {
                throw std::runtime_error(std::string("Math typography check found forbidden italic token: ") + bad);
            }
        }
    }
    std::cout << "[PASS] Embedded Reference Manual (JA/EN, 8 chapters, ISO math typography & search highlight)\n";
}

}  // namespace

int main(int argc, char** argv) {
    bool runHw = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--hardware") {
            runHw = true;
        }
    }

    try {
        testSoltCalibration();
        testImpedanceAndSrf();
        testTdrAndTouchstone();
        testTimeDomainGating();
        testNanoVnaHParser();
        testIfbwMapping();
        testReviewFixes();
        testJsonAndMcpServer();
        testCalKitDataBasedAndTrl();
        testAxisFormatting();
        testPseudoLogSweepAndAnalysis();
        testAppStateSaveAndRecall();
        testReferenceManualRenderer();
        if (runHw) {
            testHardware();
        }
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
}
