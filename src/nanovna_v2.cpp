#include "nanovna_v2.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <locale>
#include <sstream>
#include <thread>

namespace vna {

namespace {

constexpr uint8_t kCmdNop = 0x00;
constexpr uint8_t kCmdIndicate = 0x0D;
constexpr uint8_t kCmdRead = 0x10;
constexpr uint8_t kCmdReadFifo = 0x18;
constexpr uint8_t kCmdWrite = 0x20;
constexpr uint8_t kCmdWrite2 = 0x21;
constexpr uint8_t kCmdWrite8 = 0x23;

constexpr uint8_t kRegSweepStartHz = 0x00;
constexpr uint8_t kRegSweepStepHz = 0x10;
constexpr uint8_t kRegSweepPoints = 0x20;
constexpr uint8_t kRegValuesPerFreq = 0x22;
constexpr uint8_t kRegRawSamplesMode = 0x26;
constexpr uint8_t kRegValuesFifo = 0x30;
constexpr uint8_t kRegAverageSetting = 0x40;

constexpr uint8_t kRegDeviceVariant = 0xF0;
constexpr uint8_t kRegProtocolVersion = 0xF1;
constexpr uint8_t kRegHardwareRevision = 0xF2;
constexpr uint8_t kRegFirmwareMajor = 0xF3;
constexpr uint8_t kRegFirmwareMinor = 0xF4;

constexpr int kMaxPointsPerSegment = 201;

int32_t readI32LE(const uint8_t* p) {
    uint32_t v = static_cast<uint32_t>(p[0]) |
                 (static_cast<uint32_t>(p[1]) << 8) |
                 (static_cast<uint32_t>(p[2]) << 16) |
                 (static_cast<uint32_t>(p[3]) << 24);
    int32_t s = 0;
    std::memcpy(&s, &v, sizeof(s));
    return s;
}

uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

std::string trimCopy(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) {
        ++b;
    }
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) {
        --e;
    }
    return s.substr(b, e - b);
}

bool startsWithCase(const std::string& text, const std::string& prefix) {
    if (text.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(text[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

bool containsCase(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle.begin(), needle.end(),
        [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        });
    return it != haystack.end();
}

void extractMajorMinor(const std::string& ver, uint8_t& maj, uint8_t& min) {
    size_t i = 0;
    while (i < ver.size() && !std::isdigit(static_cast<unsigned char>(ver[i]))) {
        ++i;
    }
    if (i >= ver.size()) return;
    int m0 = 0;
    while (i < ver.size() && std::isdigit(static_cast<unsigned char>(ver[i]))) {
        m0 = m0 * 10 + (ver[i] - '0');
        ++i;
    }
    maj = static_cast<uint8_t>(std::clamp(m0, 0, 255));
    if (i < ver.size() && ver[i] == '.') {
        ++i;
        int m1 = 0;
        while (i < ver.size() && std::isdigit(static_cast<unsigned char>(ver[i]))) {
            m1 = m1 * 10 + (ver[i] - '0');
            ++i;
        }
        min = static_cast<uint8_t>(std::clamp(m1, 0, 255));
    }
}

}  // namespace

uint8_t ifbwHzToV2Reg40(int ifbwHz) {
    if (ifbwHz <= 0) {
        return 2;
    }
    long long mult = std::llround(4000.0 / static_cast<double>(ifbwHz));
    return static_cast<uint8_t>(std::clamp(mult, 1LL, 80LL));
}

std::vector<SweepSegmentPlan> buildSweepSegments(
    double startHz,
    double stopHz,
    int totalPoints,
    SweepSpacing spacing,
    int segLimit) {
    std::vector<SweepSegmentPlan> plans;
    if (totalPoints < 2 || !std::isfinite(startHz) || !std::isfinite(stopHz) || stopHz <= startHz) {
        return plans;
    }

    const int maxPts = std::max(2, segLimit);

    auto appendLinearChunks = [&](double subStart, double subStep, int subPoints) {
        int offset = 0;
        while (offset < subPoints) {
            const int rem = subPoints - offset;
            int chunkPts = std::min(maxPts, rem);
            if (maxPts >= 3 && rem > maxPts && (rem - chunkPts) == 1) {
                chunkPts = maxPts - 1;
            }
            const double cStart = subStart + static_cast<double>(offset) * subStep;
            const double cStop = cStart + static_cast<double>(chunkPts - 1) * subStep;
            plans.push_back({cStart, cStop, subStep, chunkPts});
            offset += chunkPts;
        }
    };

    const int totalIntervals = totalPoints - 1;
    const bool useLog = (spacing == SweepSpacing::Log) &&
                        (startHz > 0.0) &&
                        ((stopHz / startHz) > 1.5) &&
                        (totalPoints > 4);

    if (!useLog) {
        const double stepHz = (stopHz - startHz) / static_cast<double>(totalIntervals);
        appendLinearChunks(startHz, stepHz, totalPoints);
        return plans;
    }

    const double decades = std::log10(stopHz / startHz);
    const int kIdeal = std::max(2, static_cast<int>(std::llround(3.0 * decades)));
    const int kThrottleCap = std::min(24, std::max(2, totalIntervals / 8));
    const int kHardCap = totalIntervals / 2;
    const int numBands = std::clamp(kIdeal, 2, std::min(kThrottleCap, kHardCap));

    const bool integerHzSafe = (stopHz - startHz) >= static_cast<double>(totalIntervals);
    const double qStartHz = integerHzSafe ? std::round(startHz) : startHz;
    const double qStopHz = integerHzSafe ? std::round(stopHz) : stopHz;
    const double ratio = qStopHz / qStartHz;
    double prevEndHz = qStartHz;
    int remainingIntervals = totalIntervals;

    for (int k = 0; k < numBands; ++k) {
        const int m = ((k + 1) * totalIntervals) / numBands - (k * totalIntervals) / numBands;
        remainingIntervals -= m;
        const bool isFirst = (k == 0);
        const bool isLast = (k + 1 == numBands);
        const int bandPts = isFirst ? (m + 1) : m;
        const double targetEnd = isLast
            ? qStopHz
            : (qStartHz * std::pow(ratio, static_cast<double>(k + 1) / static_cast<double>(numBands)));

        double stepHz = 0.0;
        double bandStartHz = 0.0;
        if (!integerHzSafe) {
            stepHz = (targetEnd - prevEndHz) / static_cast<double>(m);
            bandStartHz = isFirst ? qStartHz : (prevEndHz + stepHz);
            prevEndHz = isLast ? qStopHz : (bandStartHz + static_cast<double>(bandPts - 1) * stepHz);
        } else if (!isLast) {
            const double rawStep = (targetEnd - prevEndHz) / static_cast<double>(m);
            double qStep = std::max(1.0, std::floor(rawStep + 0.5));
            const double maxAllowedEnd = qStopHz - static_cast<double>(remainingIntervals);
            const double maxStep = std::floor((maxAllowedEnd - prevEndHz) / static_cast<double>(m));
            if (maxStep >= 1.0 && qStep > maxStep) {
                qStep = maxStep;
            }
            stepHz = std::max(1.0, qStep);
            bandStartHz = isFirst ? qStartHz : (prevEndHz + stepHz);
            prevEndHz = bandStartHz + static_cast<double>(bandPts - 1) * stepHz;
        } else {
            const double availSpan = qStopHz - prevEndHz;
            const double floorStep = std::floor(availSpan / static_cast<double>(m));
            if (floorStep >= static_cast<double>(m)) {
                stepHz = floorStep;
                bandStartHz = qStopHz - static_cast<double>(m - 1) * stepHz;
            } else {
                stepHz = std::max(1.0, std::floor(availSpan / static_cast<double>(m) + 0.5));
                bandStartHz = prevEndHz + stepHz;
            }
            prevEndHz = bandStartHz + static_cast<double>(bandPts - 1) * stepHz;
        }

        appendLinearChunks(bandStartHz, stepHz, bandPts);
    }

    return plans;
}

V2FifoSegmentAccumulator::V2FifoSegmentAccumulator(int points, int averages, int maxResets)
    : points_(std::max(0, points)),
      averages_(std::clamp(averages, 1, 255)),
      maxResets_(std::max(0, maxResets)),
      sumS11_(static_cast<size_t>(std::max(0, points)), Complex(0.0, 0.0)),
      sumS21_(static_cast<size_t>(std::max(0, points)), Complex(0.0, 0.0)),
      counts_(static_cast<size_t>(std::max(0, points)), 0) {}

void V2FifoSegmentAccumulator::clearAccumulated() {
    std::fill(sumS11_.begin(), sumS11_.end(), Complex(0.0, 0.0));
    std::fill(sumS21_.begin(), sumS21_.end(), Complex(0.0, 0.0));
    std::fill(counts_.begin(), counts_.end(), 0);
    acceptedRecords_ = 0;
    completedPoints_ = 0;
    prevFreqIdx_ = -1;
}

int V2FifoSegmentAccumulator::remainingRecords() const {
    return std::max(0, points_ * averages_ - acceptedRecords_);
}

bool V2FifoSegmentAccumulator::ingestRecord(const uint8_t* rec32, std::string& err) {
    if (points_ <= 0) {
        err = "Segment points must be positive.";
        return false;
    }

    const double fwd0Re = static_cast<double>(readI32LE(rec32 + 0));
    const double fwd0Im = static_cast<double>(readI32LE(rec32 + 4));
    const double rev0Re = static_cast<double>(readI32LE(rec32 + 8));
    const double rev0Im = static_cast<double>(readI32LE(rec32 + 12));
    const double rev1Re = static_cast<double>(readI32LE(rec32 + 16));
    const double rev1Im = static_cast<double>(readI32LE(rec32 + 20));
    const uint16_t freqIdx = readU16LE(rec32 + 24);

    if (freqIdx >= static_cast<uint16_t>(points_)) {
        err = "Invalid freqIndex received from device: " + std::to_string(freqIdx);
        return false;
    }

    if (isComplete()) {
        return true;
    }

    if (!startedAtZero_) {
        if (freqIdx != 0) {
            ++skippedLeadingRecords_;
            if (skippedLeadingRecords_ > points_ * averages_) {
                err = "Device sweep stream did not start at freqIndex 0.";
                return false;
            }
            return true;
        }
        startedAtZero_ = true;
    }

    const int idx = static_cast<int>(freqIdx);
    if (acceptedRecords_ > 0) {
        const bool midSweepResetToZero =
            (idx == 0 && prevFreqIdx_ != 0 && prevFreqIdx_ != points_ - 1);
        const bool overCountResetToZero =
            (idx == 0 && counts_[0] >= averages_ && completedPoints_ < points_);
        const bool unexpectedNonZeroDesync =
            (idx != 0 && ((idx < prevFreqIdx_) ||
                          (counts_[static_cast<size_t>(idx)] >= averages_ && completedPoints_ < points_)));

        if (midSweepResetToZero || overCountResetToZero) {
            ++resetCount_;
            if (resetCount_ > maxResets_) {
                err = "Device sweep reset repeatedly during segment capture.";
                return false;
            }
            clearAccumulated();
            startedAtZero_ = true;
        } else if (unexpectedNonZeroDesync) {
            ++resetCount_;
            if (resetCount_ > maxResets_) {
                err = "Device sweep stream desynchronized during segment capture.";
                return false;
            }
            clearAccumulated();
            startedAtZero_ = false;
            skippedLeadingRecords_ = 0;
            return true;
        }
    }

    const Complex fwd0(fwd0Re, fwd0Im);
    const Complex rev0(rev0Re, rev0Im);
    const Complex rev1(rev1Re, rev1Im);
    if (std::abs(fwd0) > 0.0) {
        sumS11_[static_cast<size_t>(idx)] += (rev0 / fwd0);
        sumS21_[static_cast<size_t>(idx)] += (rev1 / fwd0);
    }
    counts_[static_cast<size_t>(idx)] += 1;
    acceptedRecords_ += 1;
    if (counts_[static_cast<size_t>(idx)] == averages_) {
        completedPoints_ += 1;
    }
    prevFreqIdx_ = idx;
    return true;
}

bool V2FifoSegmentAccumulator::finalize(
    uint64_t startHz,
    uint64_t stepHz,
    std::vector<double>& outFreqs,
    std::vector<Complex>& outS11,
    std::vector<Complex>& outS21,
    std::string& err) const {
    if (completedPoints_ != points_) {
        err = "Incomplete sweep segment: received " + std::to_string(completedPoints_) +
              " of " + std::to_string(points_) + " frequency points.";
        return false;
    }
    for (int i = 0; i < points_; ++i) {
        if (counts_[static_cast<size_t>(i)] != averages_) {
            err = "Incomplete sweep segment at point " + std::to_string(i) + ".";
            return false;
        }
    }
    const double denom = static_cast<double>(averages_);
    for (int i = 0; i < points_; ++i) {
        outFreqs.push_back(static_cast<double>(startHz + static_cast<uint64_t>(i) * stepHz));
        outS11.push_back(sumS11_[static_cast<size_t>(i)] / denom);
        outS21.push_back(sumS21_[static_cast<size_t>(i)] / denom);
    }
    return true;
}

std::string NanoVnaDeviceInfo::summaryString() const {
    if (protocol == VnaProtocol::TextShellH) {
        std::string b = boardName.empty() ? "NanoVNA-H" : boardName;
        std::string v = versionString.empty() ? "?" : versionString;
        return b + " FW:" + v + " (p:" + std::to_string(maxSegmentPoints) + ")";
    }
    if (protocol == VnaProtocol::V2Binary) {
        if (firmwareMajor >= 2) {
            return "LiteVNA HW:" + std::to_string(hardwareRevision) +
                   " FW:" + std::to_string(firmwareMajor) + "." + std::to_string(firmwareMinor);
        }
        return "Variant:" + std::to_string(deviceVariant) +
               " Proto:" + std::to_string(protocolVersion) +
               " HW:" + std::to_string(hardwareRevision) +
               " FW:" + std::to_string(firmwareMajor) + "." + std::to_string(firmwareMinor);
    }
    return "Disconnected";
}

void parseTextDeviceInfo(
    const std::string& infoText,
    const std::string& versionText,
    NanoVnaDeviceInfo& outInfo) {
    outInfo = NanoVnaDeviceInfo{};
    outInfo.protocol = VnaProtocol::TextShellH;
    outInfo.maxSegmentPoints = 101;
    outInfo.boardName = "NanoVNA-H";

    // Parse [p:<maxPoints> from Version line in `info` output
    size_t pPos = infoText.find("[p:");
    if (pPos != std::string::npos) {
        size_t numStart = pPos + 3;
        int pVal = 0;
        size_t idx = numStart;
        while (idx < infoText.size() && std::isdigit(static_cast<unsigned char>(infoText[idx]))) {
            pVal = pVal * 10 + (infoText[idx] - '0');
            ++idx;
        }
        if (idx > numStart && pVal >= 51) {
            outInfo.maxSegmentPoints = std::clamp(pVal, 51, 401);
        }
    }

    // Parse Board line
    std::string rawBoard;
    {
        std::istringstream iss(infoText);
        std::string line;
        while (std::getline(iss, line)) {
            std::string t = trimCopy(line);
            if (startsWithCase(t, "Board:")) {
                rawBoard = trimCopy(t.substr(6));
                break;
            }
        }
    }

    if (rawBoard == "NanoVNA") {
        // DiSlord v1.2.x reports "Board: NanoVNA" for both H (STM32F072, p:101) and H4 (STM32F303, p:401)
        if (infoText.find("STM32F303") != std::string::npos || outInfo.maxSegmentPoints >= 201) {
            outInfo.boardName = "NanoVNA-H4";
        } else if (infoText.find("STM32F072") != std::string::npos) {
            outInfo.boardName = "NanoVNA-H";
        } else {
            outInfo.boardName = rawBoard;
        }
    } else if (!rawBoard.empty()) {
        outInfo.boardName = rawBoard;
    }

    // Parse version output
    std::istringstream viss(versionText);
    std::string line;
    while (std::getline(viss, line)) {
        std::string t = trimCopy(line);
        if (t.empty() || startsWithCase(t, "version") || t.rfind("ch>", 0) == 0) {
            continue;
        }
        size_t promptPos = t.find("ch>");
        if (promptPos != std::string::npos) {
            t = trimCopy(t.substr(0, promptPos));
        }
        if (!t.empty()) {
            outInfo.versionString = t;
            break;
        }
    }
    if (outInfo.versionString.empty()) {
        // Fallback: check Version: line inside `info` output
        std::istringstream iiss(infoText);
        while (std::getline(iiss, line)) {
            std::string t = trimCopy(line);
            if (startsWithCase(t, "Version:")) {
                std::string rest = trimCopy(t.substr(8));
                size_t sp = rest.find(' ');
                outInfo.versionString = (sp == std::string::npos) ? rest : rest.substr(0, sp);
                break;
            }
        }
    }
    if (outInfo.versionString.empty()) {
        outInfo.versionString = "unknown";
    }
    extractMajorMinor(outInfo.versionString, outInfo.firmwareMajor, outInfo.firmwareMinor);
}

bool parseTextScanOutput(
    const std::string& response,
    int expectedPoints,
    std::vector<double>& outFreqs,
    std::vector<Complex>& outS11,
    std::vector<Complex>& outS21,
    std::string& err) {
    if (expectedPoints <= 0) {
        err = "Expected scan points must be positive.";
        return false;
    }

    std::vector<double> freqs;
    std::vector<Complex> s11s;
    std::vector<Complex> s21s;
    freqs.reserve(static_cast<size_t>(expectedPoints));
    s11s.reserve(static_cast<size_t>(expectedPoints));
    s21s.reserve(static_cast<size_t>(expectedPoints));

    std::istringstream iss(response);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = trimCopy(line);
        if (t.empty() || startsWithCase(t, "scan") || startsWithCase(t, "usage:") || t.rfind("ch>", 0) == 0) {
            continue;
        }
        std::istringstream lss(t);
        lss.imbue(std::locale::classic());
        double f = 0.0, s11Re = 0.0, s11Im = 0.0, s21Re = 0.0, s21Im = 0.0;
        if (!(lss >> f >> s11Re >> s11Im >> s21Re >> s21Im)) {
            err = "Malformed NanoVNA-H scan line: '" + t + "'";
            return false;
        }
        if (!std::isfinite(f) || !std::isfinite(s11Re) || !std::isfinite(s11Im) ||
            !std::isfinite(s21Re) || !std::isfinite(s21Im)) {
            err = "Non-finite value received from NanoVNA-H scan.";
            return false;
        }
        freqs.push_back(f);
        s11s.emplace_back(s11Re, s11Im);
        s21s.emplace_back(s21Re, s21Im);
    }

    if (static_cast<int>(freqs.size()) != expectedPoints) {
        err = "NanoVNA-H scan returned " + std::to_string(freqs.size()) +
              " points (expected " + std::to_string(expectedPoints) + ").";
        return false;
    }

    outFreqs.insert(outFreqs.end(), freqs.begin(), freqs.end());
    outS11.insert(outS11.end(), s11s.begin(), s11s.end());
    outS21.insert(outS21.end(), s21s.begin(), s21s.end());
    return true;
}

bool parseTextFrequenciesOutput(
    const std::string& response,
    int expectedPoints,
    std::vector<double>& outFreqs,
    std::string& err) {
    if (expectedPoints <= 0) {
        err = "Expected frequency points must be positive.";
        return false;
    }

    std::vector<double> parsed;
    parsed.reserve(static_cast<size_t>(expectedPoints));

    std::istringstream iss(response);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = trimCopy(line);
        if (t.empty() || startsWithCase(t, "frequencies") || startsWithCase(t, "usage:") || t.rfind("ch>", 0) == 0) {
            continue;
        }
        std::istringstream lss(t);
        lss.imbue(std::locale::classic());
        double f = 0.0;
        if (!(lss >> f) || !std::isfinite(f)) {
            err = "Malformed NanoVNA-H frequency line: '" + t + "'";
            return false;
        }
        parsed.push_back(f);
    }

    if (static_cast<int>(parsed.size()) < expectedPoints) {
        err = "NanoVNA-H frequencies returned " + std::to_string(parsed.size()) +
              " points (expected at least " + std::to_string(expectedPoints) + ").";
        return false;
    }

    outFreqs.insert(outFreqs.end(), parsed.begin(), parsed.begin() + expectedPoints);
    return true;
}

bool parseTextComplexDataOutput(
    const std::string& response,
    int expectedPoints,
    std::vector<Complex>& outData,
    std::string& err) {
    if (expectedPoints <= 0) {
        err = "Expected data points must be positive.";
        return false;
    }

    std::vector<Complex> parsed;
    parsed.reserve(101);

    std::istringstream iss(response);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = trimCopy(line);
        if (t.empty() || startsWithCase(t, "data") || startsWithCase(t, "usage:") || t.rfind("ch>", 0) == 0) {
            continue;
        }
        std::istringstream lss(t);
        lss.imbue(std::locale::classic());
        double re = 0.0, im = 0.0;
        if (!(lss >> re >> im) || !std::isfinite(re) || !std::isfinite(im)) {
            err = "Malformed NanoVNA-H data line: '" + t + "'";
            return false;
        }
        parsed.emplace_back(re, im);
    }

    if (static_cast<int>(parsed.size()) < expectedPoints) {
        err = "NanoVNA-H data returned " + std::to_string(parsed.size()) +
              " points (expected at least " + std::to_string(expectedPoints) + ").";
        return false;
    }

    outData.insert(outData.end(), parsed.begin(), parsed.begin() + expectedPoints);
    return true;
}

NanoVnaV2::~NanoVnaV2() {
    disconnect();
}

bool NanoVnaV2::connect(const std::string& portName, std::string& err) {
    std::lock_guard<std::mutex> lock(mutex_);
    serial_.close();
    connected_ = false;
    inUsbMode_ = false;
    currentIfbwHz_ = 0;
    currentV2IfbwReg_ = 2;
    activeV2IfbwReg_ = 2;
    ifbwModified_ = false;
    pendingV2IfbwApply_ = false;
    info_ = NanoVnaDeviceInfo{};

    if (!serial_.open(portName, 115200, err)) {
        return false;
    }

    // Protocol probe: 8 NOP bytes (ignored cleanly by both V2 and ChibiOS shell) + INDICATE (0x0D)
    std::array<uint8_t, 8> nops{};
    nops.fill(kCmdNop);
    if (!serial_.writeAll(nops.data(), nops.size(), err)) {
        serial_.close();
        return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    serial_.flushInput();

    uint8_t ind = kCmdIndicate;
    if (!serial_.writeAll(&ind, 1, err)) {
        serial_.close();
        return false;
    }
    uint8_t ack = 0;
    if (serial_.readExact(&ack, 1, 1500) != 1) {
        err = "NanoVNA handshake timed out.";
        serial_.close();
        return false;
    }

    if (ack == 0x32) {
        // NanoVNA V2 binary protocol
        NanoVnaDeviceInfo info;
        info.protocol = VnaProtocol::V2Binary;
        info.boardName = "NanoVNA V2";
        info.maxSegmentPoints = kMaxPointsPerSegment;
        if (!readReg1(kRegDeviceVariant, info.deviceVariant, err) ||
            !readReg1(kRegProtocolVersion, info.protocolVersion, err) ||
            !readReg1(kRegHardwareRevision, info.hardwareRevision, err) ||
            !readReg1(kRegFirmwareMajor, info.firmwareMajor, err) ||
            !readReg1(kRegFirmwareMinor, info.firmwareMinor, err)) {
            serial_.close();
            return false;
        }
        info.versionString = std::to_string(info.firmwareMajor) + "." + std::to_string(info.firmwareMinor);

        if (info.isBootloadMode()) {
            err = "Device is in Bootload/DFU mode (firmwareMajor == 0xFF).";
            serial_.close();
            return false;
        }

        uint8_t reg40 = 0;
        std::string reg40Err;
        if (readReg1(kRegAverageSetting, reg40, reg40Err) && reg40 >= 1 && reg40 <= 80) {
            info.initialIfbwReg40 = reg40;
            currentV2IfbwReg_ = reg40;
            activeV2IfbwReg_ = reg40;
        }

        info_ = std::move(info);
        portName_ = portName;
        connected_ = true;
        return true;
    }

    // Check for NanoVNA-H / H4 ChibiOS text shell ("ch> ")
    std::string probe(1, static_cast<char>(ack));
    bool gotPrompt = serial_.readUntil(probe, "ch> ", 600);
    if (!gotPrompt) {
        const std::string crlf = "\r\n";
        if (serial_.writeAll(reinterpret_cast<const uint8_t*>(crlf.data()), crlf.size(), err)) {
            gotPrompt = serial_.readUntil(probe, "ch> ", 1000);
        }
    }
    if (!gotPrompt) {
        err = "Unexpected handshake response (not a NanoVNA V2 or NanoVNA-H/H4 device).";
        serial_.close();
        return false;
    }

    std::string infoResp;
    std::string verResp;
    if (!sendTextCommand("info", infoResp, 2000, err) ||
        !sendTextCommand("version", verResp, 2000, err)) {
        serial_.close();
        return false;
    }

    NanoVnaDeviceInfo info;
    parseTextDeviceInfo(infoResp, verResp, info);

    std::string scanUsageResp;
    std::string ignoredErr;
    if (sendTextCommand("scan", scanUsageResp, 1500, ignoredErr)) {
        info.supportsScanOutmask = containsCase(scanUsageResp, "outmask");
    } else {
        info.supportsScanOutmask = false;
    }

    std::string helpResp;
    if (sendTextCommand("help", helpResp, 1500, ignoredErr)) {
        info.supportsBandwidthCmd = containsCase(helpResp, "bandwidth");
    } else {
        info.supportsBandwidthCmd = false;
    }

    info_ = std::move(info);
    portName_ = portName;
    connected_ = true;
    return true;
}

void NanoVnaV2::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (connected_ && info_.protocol == VnaProtocol::V2Binary && pendingV2IfbwApply_) {
        std::string ignored;
        writeReg1(kRegAverageSetting, currentV2IfbwReg_, ignored);
        activeV2IfbwReg_ = currentV2IfbwReg_;
        pendingV2IfbwApply_ = false;
    }
    if (connected_ && inUsbMode_) {
        std::string ignored;
        if (info_.protocol == VnaProtocol::V2Binary) {
            writeReg1(kRegRawSamplesMode, 0x02, ignored);
        } else if (info_.protocol == VnaProtocol::TextShellH) {
            sendTextCommand("resume", ignored, 500, ignored);
        }
        inUsbMode_ = false;
    }
    serial_.close();
    connected_ = false;
    currentIfbwHz_ = 0;
    currentV2IfbwReg_ = 2;
    activeV2IfbwReg_ = 2;
    ifbwModified_ = false;
    pendingV2IfbwApply_ = false;
    portName_.clear();
    info_ = NanoVnaDeviceInfo{};
}

bool NanoVnaV2::setIfbwHz(int ifbwHz, std::string& err) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_) {
        err = "Not connected to NanoVNA.";
        return false;
    }

    if (ifbwHz <= 0) {
        if (info_.protocol == VnaProtocol::V2Binary && ifbwModified_) {
            if (info_.initialIfbwReg40 >= 1) {
                currentV2IfbwReg_ = info_.initialIfbwReg40;
                pendingV2IfbwApply_ = (currentV2IfbwReg_ != activeV2IfbwReg_);
            } else {
                currentV2IfbwReg_ = activeV2IfbwReg_;
                pendingV2IfbwApply_ = false;
            }
            ifbwModified_ = false;
        }
        currentIfbwHz_ = 0;
        return true;
    }

    if (info_.protocol == VnaProtocol::V2Binary) {
        uint8_t regVal = ifbwHzToV2Reg40(ifbwHz);
        const bool needWrite =
            (regVal != activeV2IfbwReg_) || (info_.initialIfbwReg40 == 0 && !ifbwModified_);
        currentV2IfbwReg_ = regVal;
        ifbwModified_ = true;
        if (needWrite) {
            pendingV2IfbwApply_ = true;
        } else if (regVal == activeV2IfbwReg_) {
            pendingV2IfbwApply_ = false;
        }
        currentIfbwHz_ = ifbwHz;
        return true;
    }

    if (info_.protocol == VnaProtocol::TextShellH) {
        if (info_.supportsBandwidthCmd && ifbwHz != currentIfbwHz_) {
            std::string resp;
            if (!sendTextCommand("bandwidth " + std::to_string(ifbwHz), resp, 2000, err)) {
                return false;
            }
        }
        currentIfbwHz_ = ifbwHz;
        return true;
    }

    return true;
}

void NanoVnaV2::exitUsbDataMode() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (connected_ && inUsbMode_) {
        std::string ignored;
        if (info_.protocol == VnaProtocol::V2Binary) {
            writeReg1(kRegRawSamplesMode, 0x02, ignored);
        } else if (info_.protocol == VnaProtocol::TextShellH) {
            sendTextCommand("resume", ignored, 500, ignored);
        }
        inUsbMode_ = false;
    }
}

bool NanoVnaV2::readReg1(uint8_t addr, uint8_t& val, std::string& err) {
    uint8_t cmd[2] = {kCmdRead, addr};
    if (!serial_.writeAll(cmd, 2, err)) {
        return false;
    }
    if (serial_.readExact(&val, 1, 1000) != 1) {
        err = "Timeout reading register.";
        return false;
    }
    return true;
}

bool NanoVnaV2::writeReg1(uint8_t addr, uint8_t val, std::string& err) {
    uint8_t cmd[3] = {kCmdWrite, addr, val};
    return serial_.writeAll(cmd, 3, err);
}

bool NanoVnaV2::writeReg2(uint8_t addr, uint16_t val, std::string& err) {
    uint8_t cmd[4] = {
        kCmdWrite2,
        addr,
        static_cast<uint8_t>(val & 0xFF),
        static_cast<uint8_t>((val >> 8) & 0xFF)
    };
    return serial_.writeAll(cmd, 4, err);
}

bool NanoVnaV2::writeReg8(uint8_t addr, uint64_t val, std::string& err) {
    uint8_t cmd[10];
    cmd[0] = kCmdWrite8;
    cmd[1] = addr;
    for (int i = 0; i < 8; ++i) {
        cmd[2 + i] = static_cast<uint8_t>((val >> (8 * i)) & 0xFF);
    }
    return serial_.writeAll(cmd, 10, err);
}

bool NanoVnaV2::sendTextCommand(
    const std::string& cmd,
    std::string& outResp,
    uint32_t timeoutMs,
    std::string& err,
    const std::atomic<bool>* cancelFlag) {
    outResp.clear();
    serial_.flushInput();
    const std::string line = cmd + "\r\n";
    if (!serial_.writeAll(reinterpret_cast<const uint8_t*>(line.data()), line.size(), err)) {
        return false;
    }
    if (!serial_.readUntil(outResp, "ch> ", timeoutMs, cancelFlag)) {
        if (cancelFlag != nullptr && cancelFlag->load()) {
            err = "Sweep cancelled.";
        } else {
            err = "NanoVNA-H command '" + cmd + "' timed out.";
        }
        return false;
    }
    return true;
}

bool NanoVnaV2::sweepSegment(
    double startHz,
    double stepHz,
    int points,
    int averages,
    std::vector<double>& outFreqs,
    std::vector<Complex>& outS11,
    std::vector<Complex>& outS21,
    std::string& err,
    const std::atomic<bool>* cancelFlag) {
    uint64_t startU64 = static_cast<uint64_t>(std::llround(startHz));
    uint64_t stepU64 = static_cast<uint64_t>(std::llround(stepHz));
    uint16_t ptsU16 = static_cast<uint16_t>(points);
    uint16_t avgU16 = static_cast<uint16_t>(std::clamp(averages, 1, 255));

    inUsbMode_ = true;
    if (!writeReg8(kRegSweepStartHz, startU64, err) ||
        !writeReg8(kRegSweepStepHz, stepU64, err) ||
        !writeReg2(kRegSweepPoints, ptsU16, err) ||
        !writeReg2(kRegValuesPerFreq, avgU16, err) ||
        !writeReg1(kRegValuesFifo, 0x00, err)) {
        return false;
    }

    if (pendingV2IfbwApply_) {
        if (cancelFlag != nullptr && cancelFlag->load()) {
            err = "Sweep cancelled.";
            return false;
        }
        // Deterministic USB-mode transition barrier: reading 1 FIFO record guarantees
        // the device's main sweep thread has exited Normal mode before updating reg 0x40.
        uint8_t syncCmd[3] = {kCmdReadFifo, kRegValuesFifo, 1};
        if (!serial_.writeAll(syncCmd, 3, err)) {
            return false;
        }
        uint8_t dummyRec[32];
        const uint32_t prevScale =
            std::max<uint32_t>(1U, static_cast<uint32_t>((activeV2IfbwReg_ + 1U) / 2U));
        const uint32_t syncTimeoutMs = std::max<uint32_t>(3000U, 120U * prevScale);
        const size_t syncGot =
            serial_.readExact(dummyRec, sizeof(dummyRec), syncTimeoutMs, cancelFlag);
        if (cancelFlag != nullptr && cancelFlag->load()) {
            err = "Sweep cancelled.";
            return false;
        }
        if (syncGot != sizeof(dummyRec)) {
            err = "Timeout synchronizing USB mode before IFBW update.";
            return false;
        }
        if (!writeReg1(kRegAverageSetting, currentV2IfbwReg_, err) ||
            !writeReg1(kRegValuesFifo, 0x00, err)) {
            return false;
        }
        activeV2IfbwReg_ = currentV2IfbwReg_;
        pendingV2IfbwApply_ = false;
    }

    V2FifoSegmentAccumulator acc(points, avgU16, 2);
    while (acc.remainingRecords() > 0) {
        if (cancelFlag != nullptr && cancelFlag->load()) {
            err = "Sweep cancelled.";
            return false;
        }
        const int batch = std::min(acc.remainingRecords(), 255);
        uint8_t readCmd[3] = {kCmdReadFifo, kRegValuesFifo, static_cast<uint8_t>(batch)};
        if (!serial_.writeAll(readCmd, 3, err)) {
            return false;
        }
        const size_t expectedBytes = static_cast<size_t>(batch) * 32;
        std::vector<uint8_t> raw(expectedBytes);
        const uint32_t ifbwScale =
            std::max<uint32_t>(1U, static_cast<uint32_t>((activeV2IfbwReg_ + 1U) / 2U));
        const uint32_t timeoutMs =
            std::max<uint32_t>(5000U, static_cast<uint32_t>(batch) * 60U * ifbwScale);
        const size_t got = serial_.readExact(raw.data(), expectedBytes, timeoutMs, cancelFlag);
        if (cancelFlag != nullptr && cancelFlag->load()) {
            err = "Sweep cancelled.";
            return false;
        }
        if (got != expectedBytes) {
            err = "Sweep FIFO timeout (expected " + std::to_string(expectedBytes) +
                  " bytes, got " + std::to_string(got) + ").";
            return false;
        }

        for (int i = 0; i < batch; ++i) {
            const uint8_t* rec = raw.data() + static_cast<size_t>(i) * 32;
            if (!acc.ingestRecord(rec, err)) {
                return false;
            }
        }
    }

    return acc.finalize(startU64, stepU64, outFreqs, outS11, outS21, err);
}

bool NanoVnaV2::sweepSegmentText(
    double segStartHz,
    double segStopHz,
    int points,
    int averages,
    std::vector<double>& outFreqs,
    std::vector<Complex>& outS11,
    std::vector<Complex>& outS21,
    std::string& err,
    const std::atomic<bool>* cancelFlag) {
    const int avgCount = std::clamp(averages, 1, 100);
    const uint64_t fStart = static_cast<uint64_t>(std::max(1LL, std::llround(segStartHz)));
    const uint64_t fStop = static_cast<uint64_t>(std::max<long long>(static_cast<long long>(fStart), std::llround(segStopHz)));
    const std::string scanOutmaskCmd =
        "scan " + std::to_string(fStart) + " " + std::to_string(fStop) + " " + std::to_string(points) + " 7";
    const std::string scanLegacyCmd =
        "scan " + std::to_string(fStart) + " " + std::to_string(fStop) + " " + std::to_string(points);
    const uint32_t bwScale = (currentIfbwHz_ > 0 && currentIfbwHz_ < 1000)
                                 ? static_cast<uint32_t>(std::ceil(1000.0 / static_cast<double>(currentIfbwHz_)))
                                 : 1U;
    const uint32_t timeoutMs = std::max<uint32_t>(8000U, static_cast<uint32_t>(points) * 150U * bwScale);

    inUsbMode_ = true;
    std::vector<double> baseFreqs;
    std::vector<Complex> sumS11(static_cast<size_t>(points), Complex(0.0, 0.0));
    std::vector<Complex> sumS21(static_cast<size_t>(points), Complex(0.0, 0.0));

    for (int a = 0; a < avgCount; ++a) {
        if (cancelFlag != nullptr && cancelFlag->load()) {
            err = "Sweep cancelled.";
            return false;
        }
        std::vector<double> passFreqs;
        std::vector<Complex> passS11;
        std::vector<Complex> passS21;

        bool usedOutmask = false;
        if (info_.supportsScanOutmask) {
            std::string resp;
            if (!sendTextCommand(scanOutmaskCmd, resp, timeoutMs, err, cancelFlag)) {
                return false;
            }
            if (containsCase(resp, "usage:")) {
                // Legacy firmware rejected 4th outmask parameter; fall back cleanly.
                info_.supportsScanOutmask = false;
            } else {
                if (!parseTextScanOutput(resp, points, passFreqs, passS11, passS21, err)) {
                    return false;
                }
                usedOutmask = true;
            }
        }

        if (!usedOutmask) {
            std::string scanResp;
            if (!sendTextCommand(scanLegacyCmd, scanResp, timeoutMs, err, cancelFlag)) {
                return false;
            }
            std::string freqResp, d0Resp, d1Resp;
            if (!sendTextCommand("frequencies", freqResp, 4000, err, cancelFlag) ||
                !parseTextFrequenciesOutput(freqResp, points, passFreqs, err)) {
                return false;
            }
            if (!sendTextCommand("data 0", d0Resp, 4000, err, cancelFlag) ||
                !parseTextComplexDataOutput(d0Resp, points, passS11, err)) {
                return false;
            }
            if (!sendTextCommand("data 1", d1Resp, 4000, err, cancelFlag) ||
                !parseTextComplexDataOutput(d1Resp, points, passS21, err)) {
                return false;
            }
        }

        if (a == 0) {
            baseFreqs = std::move(passFreqs);
        }
        for (int i = 0; i < points; ++i) {
            sumS11[static_cast<size_t>(i)] += passS11[static_cast<size_t>(i)];
            sumS21[static_cast<size_t>(i)] += passS21[static_cast<size_t>(i)];
        }
    }

    const double denom = static_cast<double>(avgCount);
    for (int i = 0; i < points; ++i) {
        outFreqs.push_back(baseFreqs[static_cast<size_t>(i)]);
        outS11.push_back(sumS11[static_cast<size_t>(i)] / denom);
        outS21.push_back(sumS21[static_cast<size_t>(i)] / denom);
    }
    return true;
}

bool NanoVnaV2::sweep(
    double startHz,
    double stopHz,
    int points,
    int averages,
    SweepData& outSweep,
    std::string& err,
    const std::atomic<bool>* cancelFlag,
    const std::function<void(int done, int total)>& progressCb,
    SweepSpacing spacing) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_) {
        err = "Not connected to NanoVNA.";
        return false;
    }
    if (points < 2) {
        err = "Points must be >= 2.";
        return false;
    }
    if (stopHz <= startHz) {
        err = "Stop frequency must be greater than Start frequency.";
        return false;
    }

    const int segLimit = (info_.protocol == VnaProtocol::TextShellH)
                             ? std::max(2, info_.maxSegmentPoints)
                             : kMaxPointsPerSegment;
    const std::vector<SweepSegmentPlan> segments =
        buildSweepSegments(startHz, stopHz, points, spacing, segLimit);
    if (segments.empty()) {
        err = "Failed to build sweep segment plan.";
        return false;
    }

    SweepData result;
    result.freqHz.reserve(static_cast<size_t>(points));
    result.s11Raw.reserve(static_cast<size_t>(points));
    result.s21Raw.reserve(static_cast<size_t>(points));

    int done = 0;
    for (const auto& seg : segments) {
        if (cancelFlag != nullptr && cancelFlag->load()) {
            err = "Sweep cancelled.";
            return false;
        }

        bool ok = false;
        if (info_.protocol == VnaProtocol::TextShellH) {
            ok = sweepSegmentText(
                seg.startHz,
                seg.stopHz,
                seg.points,
                averages,
                result.freqHz,
                result.s11Raw,
                result.s21Raw,
                err,
                cancelFlag);
        } else {
            ok = sweepSegment(
                seg.startHz,
                seg.stepHz,
                seg.points,
                averages,
                result.freqHz,
                result.s11Raw,
                result.s21Raw,
                err,
                cancelFlag);
        }
        if (!ok) {
            return false;
        }
        done += seg.points;
        if (progressCb) {
            progressCb(done, points);
        }
    }

    result.s11 = result.s11Raw;
    result.s21 = result.s21Raw;
    outSweep = std::move(result);
    return true;
}

}  // namespace vna
