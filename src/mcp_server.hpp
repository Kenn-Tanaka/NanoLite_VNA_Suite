#pragma once

#include "json_mini.hpp"
#include "nanovna_v2.hpp"
#include "vna_math.hpp"

#include <optional>
#include <string>

namespace vna {

class McpServer {
public:
    McpServer() = default;
    ~McpServer();

    McpServer(const McpServer&) = delete;
    McpServer& operator=(const McpServer&) = delete;

    // Handle a single JSON-RPC 2.0 line. Returns std::nullopt for notifications.
    std::optional<std::string> handleJsonRpcLine(const std::string& line);

    void disconnectDevice();

private:
    JsonValue buildToolsList() const;
    JsonValue dispatchTool(const std::string& name, const JsonValue& args, bool& isError);
    void recomputeSweep();

    JsonValue toolListPorts();
    JsonValue toolConnect(const JsonValue& args, bool& isError);
    JsonValue toolDisconnect();
    JsonValue toolGetStatus();
    JsonValue toolSetIfbw(const JsonValue& args, bool& isError);
    JsonValue toolSweep(const JsonValue& args, bool& isError);
    JsonValue toolGetTrace(const JsonValue& args, bool& isError);
    JsonValue toolCaptureCalibration(const JsonValue& args, bool& isError);
    JsonValue toolConfigureCalibration(const JsonValue& args, bool& isError);
    JsonValue toolConfigureCalKit(const JsonValue& args, bool& isError);
    JsonValue toolConfigureTrl(const JsonValue& args, bool& isError);
    JsonValue toolSaveCalibration(const JsonValue& args, bool& isError);
    JsonValue toolLoadCalibration(const JsonValue& args, bool& isError);
    JsonValue toolMeasureImpedance(const JsonValue& args, bool& isError);
    JsonValue toolComputeTdr(const JsonValue& args, bool& isError);
    JsonValue toolConfigureTimeGate(const JsonValue& args, bool& isError);
    JsonValue toolImportTouchstone(const JsonValue& args, bool& isError);
    JsonValue toolExportTouchstone(const JsonValue& args, bool& isError);
    JsonValue toolExportCsv(const JsonValue& args, bool& isError);

    NanoVnaV2 device_;
    SweepData currentSweep_;
    CalibrationData calData_;
    TimeGateConfig gateCfg_;
    double z0_ = 50.0;
    int currentIfbwHz_ = 0;
    double lastStartMHz_ = 1.0;
    double lastStopMHz_ = 150.0;
    int lastPoints_ = 101;
    int lastAverages_ = 1;
    ImpedanceMethod lastImpMethod_ = ImpedanceMethod::S11_Reflection;
};

}  // namespace vna
