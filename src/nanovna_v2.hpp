#pragma once

#include "serial_win32.hpp"
#include "vna_math.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace vna {

enum class VnaProtocol {
    Unknown,
    V2Binary,
    TextShellH,
};

struct NanoVnaDeviceInfo {
    VnaProtocol protocol = VnaProtocol::Unknown;
    uint8_t deviceVariant = 0;
    uint8_t protocolVersion = 0;
    uint8_t hardwareRevision = 0;
    uint8_t firmwareMajor = 0;
    uint8_t firmwareMinor = 0;
    std::string boardName;
    std::string versionString;
    int maxSegmentPoints = 201;
    bool supportsScanOutmask = true;
    bool supportsBandwidthCmd = false;
    uint8_t initialIfbwReg40 = 0;

    bool isBootloadMode() const {
        return protocol == VnaProtocol::V2Binary && firmwareMajor == 0xFF;
    }

    std::string summaryString() const;
};

uint8_t ifbwHzToV2Reg40(int ifbwHz);

struct SweepSegmentPlan {
    double startHz = 0.0;
    double stopHz = 0.0;
    double stepHz = 0.0;
    int points = 0;
};

// Build hardware-safe linear sweep segments for either Linear or Pseudo-Log spacing.
// Pseudo-Log uses piecewise-linear geometric sub-bands (~3/decade, auto-throttled for small point counts)
// and guarantees >= 2 points per segment, zero duplicate boundary points, and strict monotonicity.
std::vector<SweepSegmentPlan> buildSweepSegments(
    double startHz,
    double stopHz,
    int totalPoints,
    SweepSpacing spacing,
    int segLimit);

class V2FifoSegmentAccumulator {
public:
    V2FifoSegmentAccumulator(int points, int averages, int maxResets = 2);

    bool ingestRecord(const uint8_t* rec32, std::string& err);
    int remainingRecords() const;
    bool isComplete() const { return remainingRecords() == 0; }
    int resetCount() const { return resetCount_; }

    bool finalize(
        uint64_t startHz,
        uint64_t stepHz,
        std::vector<double>& outFreqs,
        std::vector<Complex>& outS11,
        std::vector<Complex>& outS21,
        std::string& err) const;

private:
    void clearAccumulated();

    int points_ = 0;
    int averages_ = 1;
    int maxResets_ = 2;
    int resetCount_ = 0;
    int acceptedRecords_ = 0;
    int completedPoints_ = 0;
    int skippedLeadingRecords_ = 0;
    bool startedAtZero_ = false;
    int prevFreqIdx_ = -1;
    std::vector<Complex> sumS11_;
    std::vector<Complex> sumS21_;
    std::vector<int> counts_;
};

void parseTextDeviceInfo(
    const std::string& infoText,
    const std::string& versionText,
    NanoVnaDeviceInfo& outInfo);

bool parseTextScanOutput(
    const std::string& response,
    int expectedPoints,
    std::vector<double>& outFreqs,
    std::vector<Complex>& outS11,
    std::vector<Complex>& outS21,
    std::string& err);

bool parseTextFrequenciesOutput(
    const std::string& response,
    int expectedPoints,
    std::vector<double>& outFreqs,
    std::string& err);

bool parseTextComplexDataOutput(
    const std::string& response,
    int expectedPoints,
    std::vector<Complex>& outData,
    std::string& err);

class NanoVnaV2 {
public:
    NanoVnaV2() = default;
    ~NanoVnaV2();

    bool connect(const std::string& portName, std::string& err);
    void disconnect();
    bool isConnected() const { return connected_; }

    const std::string& portName() const { return portName_; }
    const NanoVnaDeviceInfo& deviceInfo() const { return info_; }

    // Perform a single sweep (automatically splits into device-supported point segments).
    bool sweep(
        double startHz,
        double stopHz,
        int points,
        int averages,
        SweepData& outSweep,
        std::string& err,
        const std::atomic<bool>* cancelFlag = nullptr,
        const std::function<void(int done, int total)>& progressCb = nullptr,
        SweepSpacing spacing = SweepSpacing::Linear);

    bool setIfbwHz(int ifbwHz, std::string& err);
    void exitUsbDataMode();

private:
    bool readReg1(uint8_t addr, uint8_t& val, std::string& err);
    bool writeReg1(uint8_t addr, uint8_t val, std::string& err);
    bool writeReg2(uint8_t addr, uint16_t val, std::string& err);
    bool writeReg8(uint8_t addr, uint64_t val, std::string& err);
    bool sendTextCommand(
        const std::string& cmd,
        std::string& outResp,
        uint32_t timeoutMs,
        std::string& err,
        const std::atomic<bool>* cancelFlag = nullptr);
    bool sweepSegment(
        double startHz,
        double stepHz,
        int points,
        int averages,
        std::vector<double>& outFreqs,
        std::vector<Complex>& outS11,
        std::vector<Complex>& outS21,
        std::string& err,
        const std::atomic<bool>* cancelFlag = nullptr);
    bool sweepSegmentText(
        double segStartHz,
        double segStopHz,
        int points,
        int averages,
        std::vector<double>& outFreqs,
        std::vector<Complex>& outS11,
        std::vector<Complex>& outS21,
        std::string& err,
        const std::atomic<bool>* cancelFlag = nullptr);

    mutable std::mutex mutex_;
    SerialPort serial_;
    std::string portName_;
    NanoVnaDeviceInfo info_;
    bool connected_ = false;
    bool inUsbMode_ = false;
    int currentIfbwHz_ = 0;
    uint8_t currentV2IfbwReg_ = 2;
    uint8_t activeV2IfbwReg_ = 2;
    bool ifbwModified_ = false;
    bool pendingV2IfbwApply_ = false;
};

}  // namespace vna
