#pragma once

#include "json_mini.hpp"

#include <complex>
#include <string>
#include <vector>

namespace vna {

using Complex = std::complex<double>;

struct TwoPortS {
    Complex s11{0.0, 0.0};
    Complex s21{1.0, 0.0};
    Complex s12{1.0, 0.0};
    Complex s22{0.0, 0.0};
};

struct TouchstoneData {
    std::vector<double> freqHz;
    std::vector<Complex> s11;
    std::vector<Complex> s21;
    std::vector<Complex> s12;
    std::vector<Complex> s22;
    double refZ0Ohm = 50.0;
    bool is2Port = false;
};

enum class CalStdSource {
    Ideal = 0,
    Parametric = 1,
    DataBased = 2
};

enum class CalStdKind {
    Open = 0,
    Short = 1,
    Load = 2,
    Thru = 3,
    Line = 4
};

enum class ConnectorSex {
    None = 0,
    Male = 1,
    Female = 2
};

std::string connectorSexToString(ConnectorSex sex);
ConnectorSex connectorSexFromString(const std::string& s);
std::string calStdKindToString(CalStdKind kind);
CalStdKind calStdKindFromString(const std::string& s);
std::string calStdSourceToString(CalStdSource src);
CalStdSource calStdSourceFromString(const std::string& s);

bool loadTouchstoneData(const std::string& utf8Path, TouchstoneData& out, std::string& err);
bool saveTouchstone1Port(
    const std::string& utf8Path,
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    double z0Ohm,
    std::string& err);
bool saveTouchstone2PortFull(
    const std::string& utf8Path,
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    const std::vector<Complex>& s21,
    const std::vector<Complex>& s12,
    const std::vector<Complex>& s22,
    double z0Ohm,
    std::string& err);

Complex renormalizeGamma1Port(Complex gamma, double fromZ0, double toZ0);
TwoPortS renormalizeTwoPortS(const TwoPortS& s, double fromZ0, double toZ0);
Complex interpComplexPolarUnwrapped(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& vals,
    double targetFreqHz);

struct CalStandardDef {
    int stdNo = 0;
    CalStdKind kind = CalStdKind::Open;
    CalStdSource source = CalStdSource::Ideal;
    std::string label;
    std::string description;
    std::string connector;
    ConnectorSex sex = ConnectorSex::None;
    double fMinHz = 0.0;
    double fMaxHz = 999e9;

    // Keysight / NanoVNA-Saver offset transmission line parameters
    double offsetDelayPs = 0.0;          // One-way offset electrical delay [ps]
    double offsetLossGOhmPerSec = 0.0;   // Skin-effect loss at 1 GHz [GOhm/s]
    double offsetZ0Ohm = 50.0;           // Offset characteristic impedance [Ohm]

    // Open fringing capacitance polynomial: C(f) = C0*1e-15 + C1*1e-27*f + C2*1e-36*f^2 + C3*1e-45*f^3
    double c0_fF = 0.0;
    double c1_e27 = 0.0;
    double c2_e36 = 0.0;
    double c3_e45 = 0.0;

    // Short residual inductance polynomial: L(f) = L0*1e-12 + L1*1e-24*f + L2*1e-33*f^2 + L3*1e-42*f^3
    double l0_pH = 0.0;
    double l1_e24 = 0.0;
    double l2_e33 = 0.0;
    double l3_e42 = 0.0;

    // Load RLC model: Z_T = (R || C) + j*w*L (when arbitraryImpedance==false and L=C=0, Z_T = offsetZ0Ohm)
    double loadR_Ohm = 50.0;
    double loadL_pH = 0.0;
    double loadC_fF = 0.0;
    bool arbitraryImpedance = false;

    // Data-based (Touchstone / live calibrated sweep) storage
    std::string dataFilePath;
    double dataRefZ0Ohm = 50.0;
    bool dataIs2Port = false;
    std::vector<double> dataFreqHz;
    std::vector<Complex> dataS11;
    std::vector<Complex> dataS21;
    std::vector<Complex> dataS12;
    std::vector<Complex> dataS22;

    static CalStandardDef makeIdeal(CalStdKind k);

    bool setFromTouchstoneFile(const std::string& utf8Path, std::string& err);
    void setFromMeasured1Port(
        const std::vector<double>& freqHz,
        const std::vector<Complex>& gamma,
        double refZ0Ohm,
        const std::string& labelStr = "Measured 1-Port");
    void setFromMeasured2Port(
        const std::vector<double>& freqHz,
        const std::vector<Complex>& s11,
        const std::vector<Complex>& s21,
        const std::vector<Complex>& s12,
        const std::vector<Complex>& s22,
        double refZ0Ohm,
        const std::string& labelStr = "Measured 2-Port");

    bool hasValidData() const { return !dataFreqHz.empty() && dataS11.size() == dataFreqHz.size(); }
    bool isFreqInSupportedRange(double freqHz) const;

    JsonValue toJson(bool includeInlineData = false) const;
    bool fromJson(const JsonValue& j, const std::string& baseDirUtf8, std::string& err);
};

Complex evalStandardGamma1Port(const CalStandardDef& std, double freqHz, double sysZ0Ohm);
TwoPortS evalStandardTwoPort(const CalStandardDef& std, double freqHz, double sysZ0Ohm);

struct CalKitDefinition {
    std::string name = "Ideal";
    std::string description = "Ideal SOLT standards (Open=+1, Short=-1, Load=50 Ohm, Zero-length Thru)";
    std::string sourceDocument;
    std::string connector = "Generic";
    double refZ0Ohm = 50.0;
    bool enhancedResponse = false;
    ConnectorSex selectedGender = ConnectorSex::None;

    CalStandardDef openStd = CalStandardDef::makeIdeal(CalStdKind::Open);
    CalStandardDef shortStd = CalStandardDef::makeIdeal(CalStdKind::Short);
    CalStandardDef loadStd = CalStandardDef::makeIdeal(CalStdKind::Load);
    CalStandardDef thruStd = CalStandardDef::makeIdeal(CalStdKind::Thru);

    std::vector<CalStandardDef> standardsCatalog;
    JsonValue soltClassAssignments;

    bool isAllIdeal() const {
        return openStd.source == CalStdSource::Ideal &&
               shortStd.source == CalStdSource::Ideal &&
               loadStd.source == CalStdSource::Ideal &&
               thruStd.source == CalStdSource::Ideal;
    }

    bool hasSexedStandards() const;
    bool applyGenderSelection(ConnectorSex gender);
    bool checkSweepFreqWarnings(double startHz, double stopHz, std::string& outWarning) const;

    JsonValue toJson(bool includeInlineData = false) const;
    bool fromJson(const JsonValue& j, const std::string& baseDirUtf8, std::string& err);

    bool saveToFile(const std::string& utf8Path, std::string& err, bool includeInlineData = false) const;
    bool loadFromFile(const std::string& utf8Path, std::string& err);
};

CalKitDefinition makeIdealCalKit(double refZ0Ohm = 50.0);
CalKitDefinition makeKeysight85031BCalKit();
CalKitDefinition makeKeysight85032FCalKit(ConnectorSex defaultGender = ConnectorSex::Male);
CalKitDefinition makeKeysight85033ECalKit(ConnectorSex defaultGender = ConnectorSex::Male);

}  // namespace vna
