#pragma once

#include "json_mini.hpp"
#include "nanovna_v2.hpp"
#include "vna_channel.hpp"
#include "vna_math.hpp"
#include "vna_state.hpp"

#include <array>
#include <optional>
#include <string>

namespace vna {

class McpServer {
public:
    McpServer();
    ~McpServer();

    McpServer(const McpServer&) = delete;
    McpServer& operator=(const McpServer&) = delete;

    // Handle a single JSON-RPC 2.0 line. Returns std::nullopt for notifications.
    std::optional<std::string> handleJsonRpcLine(const std::string& line);

    void disconnectDevice();

private:
    JsonValue buildToolsList() const;
    JsonValue dispatchTool(const std::string& name, const JsonValue& args, bool& isError);
    bool resolveChannelArg(
        const JsonValue& args,
        int& outIdx,
        std::string& outErr,
        bool allowStringSParamOnChannelKey = false) const;
    JsonValue buildChannelsOverviewJson() const;

    JsonValue toolListPorts();
    JsonValue toolConnect(const JsonValue& args, bool& isError);
    JsonValue toolDisconnect();
    JsonValue toolGetStatus(const JsonValue& args, bool& isError);
    JsonValue toolConfigureChannel(const JsonValue& args, bool& isError);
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
    JsonValue toolSaveState(const JsonValue& args, bool& isError);
    JsonValue toolLoadState(const JsonValue& args, bool& isError);

    NanoVnaV2 device_;
    std::array<VnaChannelCore, kMaxChannels> channels_{};
    int activeChannel_ = 0;
    int hardwareIfbwHz_ = 0;
    bool hardwareIfbwInitialized_ = false;
};

}  // namespace vna
