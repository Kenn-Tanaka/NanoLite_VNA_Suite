#pragma once

#include "cal_kit.hpp"

#include <string>
#include <vector>

namespace vna {

struct Mat2x2 {
    Complex a11{1.0, 0.0};
    Complex a12{0.0, 0.0};
    Complex a21{0.0, 0.0};
    Complex a22{1.0, 0.0};
};

Mat2x2 matMul(const Mat2x2& a, const Mat2x2& b);
bool matInv(const Mat2x2& a, Mat2x2& outInv);
bool sToWaveCascade(const TwoPortS& s, Mat2x2& outT);
bool waveCascadeToS(const Mat2x2& t, TwoPortS& outS);

enum class TrlReflectSign {
    OpenPositive = 0,
    ShortNegative = 1
};

enum class TrlTierMode {
    Tier2AfterSolt = 0,  // Recommended for 3-receiver NanoVNA/LiteVNA: de-embed fixture after Tier-1 SOLT
    Tier1Direct = 1      // Direct 8-term TRL on raw 2-port measurements (.s2p or Fwd+Rev)
};

enum class TrlDutApplyMode {
    OnePortCh0 = 0,       // De-embed Left fixture box X from Port 1 S11 only
    SymmetricTwoPort = 1, // Treat live single-pass sweep as symmetric/reciprocal (S22=S11, S12=S21)
    FullTwoPort = 2       // Use stored Forward + Reverse flip (or imported .s2p) full 2x2 S-matrix
};

struct TrlLineStandard {
    std::string label = "Line 1";
    double delayPs = 50.0;  // Estimated one-way delay of Line [ps] (used for root selection)
    std::vector<double> freqHz;
    std::vector<TwoPortS> sMeas;

    JsonValue toJson() const;
    bool fromJson(const JsonValue& j, std::string& err);
};

struct TrlCalibrationData {
    bool enabled = false;
    TrlTierMode tierMode = TrlTierMode::Tier2AfterSolt;
    TrlDutApplyMode dutMode = TrlDutApplyMode::SymmetricTwoPort;
    TrlReflectSign reflectSign = TrlReflectSign::OpenPositive;
    double thruDelayPs = 0.0;  // 0 = Zero-length Thru; >0 shifts reference planes back to DUT edges
    double refZ0Ohm = 50.0;

    // Thru standard (2-port)
    bool hasThru = false;
    std::vector<double> thruFreqHz;
    std::vector<TwoPortS> thruMeas;

    // Reflect standard (Port 1 required; Port 2 optional, defaults to symmetric w2 = w1)
    bool hasReflect1 = false;
    std::vector<double> refl1FreqHz;
    std::vector<Complex> refl1Gamma;

    bool hasReflect2 = false;
    std::vector<double> refl2FreqHz;
    std::vector<Complex> refl2Gamma;

    // 1..N Line standards (Multiline TRL)
    std::vector<TrlLineStandard> lines;

    // Optional Low-Frequency Match (TRM fallback when all Lines have < 20 deg phase margin)
    bool hasMatch = false;
    std::vector<double> matchFreqHz;
    std::vector<Complex> match1Gamma;
    std::vector<Complex> match2Gamma;

    // Stored Forward sweep for 2-sweep Forward+Reverse asymmetric 2-Port DUT measurement
    bool hasDutForward = false;
    std::vector<double> dutFwdFreqHz;
    std::vector<Complex> dutFwdS11;
    std::vector<Complex> dutFwdS21;

    // Latest full 2x2 de-embedded result (populated when Forward + Reverse DUT or 2-port S2P is evaluated)
    bool hasFull2PortResult = false;
    std::vector<double> full2PortFreqHz;
    std::vector<TwoPortS> full2PortDeembedded;

    // Solved 8-term error boxes (M_meas = X * T_dut * Z^(-1))
    bool solved = false;
    std::vector<double> solvedFreqHz;
    std::vector<Mat2x2> boxX;
    std::vector<Mat2x2> boxZ;
    std::vector<Complex> solvedGammaR;
    std::vector<double> phaseMarginDeg;
    int lowMarginPointCount = 0;
    std::string statusSummary;

    void clear();
    bool hasMinimumStandards() const {
        return hasThru && hasReflect1 && (!lines.empty() || hasMatch);
    }

    // Populate symmetric 2-port measurement (S22=S11, S12=S21) from a single forward sweep
    void setThruSymmetric(const std::vector<double>& freqHz, const std::vector<Complex>& s11, const std::vector<Complex>& s21);
    // Populate full 2-port Thru from Forward + Reverse sweeps or TouchstoneData
    void setThruFull2Port(
        const std::vector<double>& freqHz,
        const std::vector<Complex>& s11,
        const std::vector<Complex>& s21,
        const std::vector<Complex>& s12,
        const std::vector<Complex>& s22);

    void setReflectPort1(const std::vector<double>& freqHz, const std::vector<Complex>& gamma1);
    void setReflectPort2(const std::vector<double>& freqHz, const std::vector<Complex>& gamma2);

    void addOrUpdateLineSymmetric(
        int lineIndex,
        const std::string& label,
        double delayPs,
        const std::vector<double>& freqHz,
        const std::vector<Complex>& s11,
        const std::vector<Complex>& s21);
    void addOrUpdateLineFull2Port(
        int lineIndex,
        const std::string& label,
        double delayPs,
        const std::vector<double>& freqHz,
        const std::vector<Complex>& s11,
        const std::vector<Complex>& s21,
        const std::vector<Complex>& s12,
        const std::vector<Complex>& s22);

    void setMatchSymmetric(const std::vector<double>& freqHz, const std::vector<Complex>& gamma);
    void setMatchPorts(
        const std::vector<double>& freqHz,
        const std::vector<Complex>& gamma1,
        const std::vector<Complex>& gamma2);

    // Solve 8-term TRL/Multiline-TRL/TRM error boxes on `targetFreqHz` (or `thruFreqHz` if empty).
    bool solve(const std::vector<double>& targetFreqHz, std::string& err);

    // De-embed a 1-port reflection on Port 1 at solved index `idx` (or arbitrary `freqHz`).
    Complex deembed1PortAt(double freqHz, Complex gammaMeas1) const;

    // De-embed a full 2x2 S-matrix at arbitrary `freqHz`.
    bool deembed2PortAt(double freqHz, const TwoPortS& sMeas, TwoPortS& outDeembedded) const;

    // Combine stored `dutFwd` + reverse `(revS11, revS21)` into full 2x2 de-embedded result.
    bool computeFull2PortFromReverse(
        const std::vector<double>& revFreqHz,
        const std::vector<Complex>& revS11,
        const std::vector<Complex>& revS21,
        std::vector<Complex>& outS11,
        std::vector<Complex>& outS21,
        std::string& err);

    JsonValue toJson() const;
    bool fromJson(const JsonValue& j, std::string& err);
};

}  // namespace vna
