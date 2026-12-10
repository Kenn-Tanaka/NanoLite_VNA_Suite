#include "mcp_server.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <vector>

namespace vna {

namespace {

std::string toLowerCopy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

JsonValue makeErrorResponse(const JsonValue& id, int code, const std::string& msg) {
    JsonValue resp = JsonValue::makeObject();
    resp.set("jsonrpc", "2.0");
    resp.set("id", id);
    JsonValue errObj = JsonValue::makeObject();
    errObj.set("code", code);
    errObj.set("message", msg);
    resp.set("error", std::move(errObj));
    return resp;
}

JsonValue makeSuccessResponse(const JsonValue& id, JsonValue result) {
    JsonValue resp = JsonValue::makeObject();
    resp.set("jsonrpc", "2.0");
    resp.set("id", id);
    resp.set("result", std::move(result));
    return resp;
}

JsonValue makeToolError(const std::string& msg) {
    JsonValue obj = JsonValue::makeObject();
    obj.set("error", msg);
    return obj;
}

JsonValue propDef(const std::string& type, const std::string& desc) {
    JsonValue p = JsonValue::makeObject();
    p.set("type", type);
    p.set("description", desc);
    return p;
}

JsonValue propEnum(const std::string& type, const std::string& desc, const std::vector<const char*>& values) {
    JsonValue p = propDef(type, desc);
    JsonValue arr = JsonValue::makeArray();
    for (const char* v : values) {
        arr.push(v);
    }
    p.set("enum", std::move(arr));
    return p;
}

JsonValue makeToolDef(
    const std::string& name,
    const std::string& desc,
    JsonValue props,
    const std::vector<const char*>& required = {}) {
    JsonValue schema = JsonValue::makeObject();
    schema.set("type", "object");
    schema.set("properties", std::move(props));
    if (!required.empty()) {
        JsonValue req = JsonValue::makeArray();
        for (const char* r : required) {
            req.push(r);
        }
        schema.set("required", std::move(req));
    }

    JsonValue tool = JsonValue::makeObject();
    tool.set("name", name);
    tool.set("description", desc);
    tool.set("inputSchema", std::move(schema));
    return tool;
}

double getDoubleArg(const JsonValue& args, const std::string& key, double def) {
    const JsonValue* v = args.find(key);
    return (v && v->isNumber()) ? v->asDouble(def) : def;
}

int getIntArg(const JsonValue& args, const std::string& key, int def) {
    const JsonValue* v = args.find(key);
    return (v && v->isNumber()) ? static_cast<int>(v->asInt(def)) : def;
}

bool getBoolArg(const JsonValue& args, const std::string& key, bool def) {
    const JsonValue* v = args.find(key);
    return (v && v->isBool()) ? v->asBool(def) : def;
}

std::string getStringArg(const JsonValue& args, const std::string& key, const std::string& def = "") {
    const JsonValue* v = args.find(key);
    return (v && v->isString()) ? v->asString() : def;
}

std::vector<size_t> sampleIndices(size_t total, int maxSamples) {
    std::vector<size_t> idx;
    if (total == 0) return idx;
    const size_t limit = static_cast<size_t>(std::max(1, maxSamples));
    if (total <= limit) {
        idx.reserve(total);
        for (size_t i = 0; i < total; ++i) idx.push_back(i);
        return idx;
    }
    if (limit == 1) {
        idx.push_back(total / 2);
        return idx;
    }
    idx.reserve(limit);
    for (size_t k = 0; k < limit; ++k) {
        size_t i = (k * (total - 1)) / (limit - 1);
        if (idx.empty() || idx.back() != i) {
            idx.push_back(i);
        }
    }
    return idx;
}

size_t findNearestFreqIndex(const std::vector<double>& freqsHz, double queryMHz) {
    double targetHz = queryMHz * 1e6;
    size_t best = 0;
    double bestDiff = std::abs(freqsHz[0] - targetHz);
    for (size_t i = 1; i < freqsHz.size(); ++i) {
        double d = std::abs(freqsHz[i] - targetHz);
        if (d < bestDiff) {
            bestDiff = d;
            best = i;
        }
    }
    return best;
}

bool parseVnaFormat(const std::string& s, VnaFormat& out) {
    std::string k = toLowerCopy(s);
    if (k == "log_mag" || k == "logmag") { out = VnaFormat::LogMag; return true; }
    if (k == "linear_mag" || k == "linearmag") { out = VnaFormat::LinearMag; return true; }
    if (k == "phase_deg" || k == "phase") { out = VnaFormat::PhaseDeg; return true; }
    if (k == "unwrapped_phase_deg" || k == "unwrapped_phase") { out = VnaFormat::UnwrappedPhaseDeg; return true; }
    if (k == "vswr") { out = VnaFormat::VSWR; return true; }
    if (k == "return_loss" || k == "returnloss") { out = VnaFormat::ReturnLoss; return true; }
    if (k == "group_delay_ns" || k == "group_delay") { out = VnaFormat::GroupDelayNs; return true; }
    return false;
}

bool parseImpMethod(const std::string& s, ImpedanceMethod& out) {
    std::string k = toLowerCopy(s);
    if (k == "s11_reflection" || k == "s11" || k == "reflection") {
        out = ImpedanceMethod::S11_Reflection;
        return true;
    }
    if (k == "s21_series_thru" || k == "series" || k == "series_thru") {
        out = ImpedanceMethod::S21_SeriesThru;
        return true;
    }
    if (k == "s21_shunt_thru" || k == "shunt" || k == "shunt_thru") {
        out = ImpedanceMethod::S21_ShuntThru;
        return true;
    }
    return false;
}

bool parseWindowType(const std::string& s, WindowType& out) {
    std::string k = toLowerCopy(s);
    if (k == "rectangular" || k == "rect") { out = WindowType::Rectangular; return true; }
    if (k == "hann") { out = WindowType::Hann; return true; }
    if (k == "blackman") { out = WindowType::Blackman; return true; }
    return false;
}

}  // namespace

McpServer::~McpServer() {
    disconnectDevice();
}

void McpServer::disconnectDevice() {
    if (device_.isConnected()) {
        device_.disconnect();
    }
}

void McpServer::recomputeSweep() {
    if (currentSweep_.empty()) return;
    calData_.apply(currentSweep_, z0_);
    applyTimeDomainGate(currentSweep_, gateCfg_);
}

std::optional<std::string> McpServer::handleJsonRpcLine(const std::string& line) {
    JsonValue req;
    std::string err;
    if (!parseJson(line, req, err) || !req.isObject()) {
        return serializeJson(makeErrorResponse(JsonValue(nullptr), -32700, "Parse error: " + err));
    }

    const JsonValue* idPtr = req.find("id");
    const bool hasId = (idPtr != nullptr);
    JsonValue id = hasId ? *idPtr : JsonValue(nullptr);

    const std::string method = getStringArg(req, "method");
    if (method.empty()) {
        if (!hasId) return std::nullopt;
        return serializeJson(makeErrorResponse(id, -32600, "Invalid Request: missing method."));
    }

    // Notifications (no id) require no JSON-RPC response
    if (!hasId || method == "notifications/initialized" || method == "notifications/cancelled") {
        return std::nullopt;
    }

    const JsonValue* paramsPtr = req.find("params");
    JsonValue params = (paramsPtr && paramsPtr->isObject()) ? *paramsPtr : JsonValue::makeObject();

    if (method == "initialize") {
        std::string clientProto = getStringArg(params, "protocolVersion", "2025-03-26");
        std::string chosenProto = "2025-03-26";
        if (clientProto == "2024-11-05" || clientProto == "2025-03-26" || clientProto == "2025-06-18") {
            chosenProto = clientProto;
        }
        JsonValue caps = JsonValue::makeObject();
        JsonValue toolsCap = JsonValue::makeObject();
        toolsCap.set("listChanged", false);
        caps.set("tools", std::move(toolsCap));

        JsonValue info = JsonValue::makeObject();
        info.set("name", "nanolite-vna-mcp");
        info.set("version", "1.1.0");

        JsonValue res = JsonValue::makeObject();
        res.set("protocolVersion", chosenProto);
        res.set("capabilities", std::move(caps));
        res.set("serverInfo", std::move(info));
        res.set("instructions",
                "Controls NanoVNA V2, LiteVNA, and NanoVNA-H/H4 hardware for S-parameter sweeps, IFBW control, "
                "Keysight/NanoVNA-Saver Cal Kit & Data-Based SOLT calibration, TRL/Multiline TRL de-embedding, "
                "LCR/SRF impedance analysis, TDR, Time Domain Gating, and Touchstone/CSV I/O.");
        return serializeJson(makeSuccessResponse(id, std::move(res)));
    }

    if (method == "ping") {
        return serializeJson(makeSuccessResponse(id, JsonValue::makeObject()));
    }

    if (method == "tools/list") {
        JsonValue res = JsonValue::makeObject();
        res.set("tools", buildToolsList());
        return serializeJson(makeSuccessResponse(id, std::move(res)));
    }

    if (method == "tools/call") {
        std::string name = getStringArg(params, "name");
        if (name.empty()) {
            return serializeJson(makeErrorResponse(id, -32602, "Invalid params: missing tool name."));
        }
        const JsonValue* argsPtr = params.find("arguments");
        JsonValue args = (argsPtr && argsPtr->isObject()) ? *argsPtr : JsonValue::makeObject();

        bool isError = false;
        JsonValue payload = dispatchTool(name, args, isError);

        JsonValue contentArr = JsonValue::makeArray();
        JsonValue item = JsonValue::makeObject();
        item.set("type", "text");
        item.set("text", serializeJson(payload));
        contentArr.push(std::move(item));

        JsonValue res = JsonValue::makeObject();
        res.set("content", std::move(contentArr));
        res.set("isError", isError);
        return serializeJson(makeSuccessResponse(id, std::move(res)));
    }

    return serializeJson(makeErrorResponse(id, -32601, "Method not found: " + method));
}

JsonValue McpServer::buildToolsList() const {
    JsonValue list = JsonValue::makeArray();

    list.push(makeToolDef("list_ports", "Enumerate Windows COM ports and identify connected NanoVNA V2, LiteVNA, or NanoVNA-H/H4 devices.", JsonValue::makeObject()));

    {
        JsonValue p = JsonValue::makeObject();
        p.set("port", propDef("string", "Optional COM port name (e.g. 'COM8'). Omit to auto-detect first NanoVNA/LiteVNA."));
        list.push(makeToolDef("connect", "Connect to a NanoVNA V2, LiteVNA, or NanoVNA-H/H4 device over USB serial.", std::move(p)));
    }

    list.push(makeToolDef("disconnect", "Disconnect the currently connected VNA device and resume its standalone LCD sweep.", JsonValue::makeObject()));
    list.push(makeToolDef("get_status", "Return connection status, firmware info, IFBW, calibration status, time-gate config, and current sweep size.", JsonValue::makeObject()));

    {
        JsonValue p = JsonValue::makeObject();
        p.set("ifbw_hz", propDef("integer", "IF bandwidth in Hz (e.g. 4000, 2000, 1000, 400, 200, 100, 50). Use 0 for Auto (device default)."));
        list.push(makeToolDef("set_ifbw", "Set hardware IFBW (LiteVNA/V2 register 0x40; NanoVNA-H v1.x bandwidth command).", std::move(p), {"ifbw_hz"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("start_mhz", propDef("number", "Start frequency in MHz (e.g. 1.0)."));
        p.set("stop_mhz", propDef("number", "Stop frequency in MHz (e.g. 150.0, up to 6300+ on LiteVNA)."));
        p.set("points", propDef("integer", "Number of frequency points (2..4001, default 101)."));
        p.set("averages", propDef("integer", "Software/per-point averages (1..100, default 1)."));
        p.set("ifbw_hz", propDef("integer", "Optional IFBW in Hz (0 = Auto) applied before sweeping."));
        p.set("z0_ohm", propDef("number", "Optional reference impedance Z0 in Ohms (default 50)."));
        p.set("max_samples", propDef("integer", "Max uniformly sampled data rows in response (default 21). Use get_trace/export for full resolution."));
        list.push(makeToolDef("sweep", "Execute an S11/S21 VNA sweep, apply active calibration and time-domain gate, and return summary plus sampled points.", std::move(p), {"start_mhz", "stop_mhz"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propEnum("string", "S-parameter channel.", {"s11", "s21"}));
        p.set("format", propEnum("string", "Trace format.", {"log_mag", "linear_mag", "phase_deg", "unwrapped_phase_deg", "vswr", "return_loss", "group_delay_ns"}));
        p.set("ungated", propDef("boolean", "If true, read calibrated ungated trace instead of gated trace (default false)."));
        p.set("query_freq_mhz", propDef("number", "Optional frequency in MHz to look up the nearest point."));
        p.set("max_points", propDef("integer", "Max sampled points to return (default 51)."));
        list.push(makeToolDef("get_trace", "Compute formatted S11/S21 trace values (LogMag, VSWR, Phase, Group Delay, etc.) from current sweep data.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("standard", propEnum("string", "Calibration standard to capture.", {"open", "short", "load", "isolation", "thru"}));
        p.set("start_mhz", propDef("number", "Optional start frequency MHz (defaults to current sweep settings)."));
        p.set("stop_mhz", propDef("number", "Optional stop frequency MHz."));
        p.set("points", propDef("integer", "Optional sweep points (2..4001)."));
        p.set("averages", propDef("integer", "Optional averages (1..100)."));
        p.set("ifbw_hz", propDef("integer", "Optional IFBW in Hz."));
        list.push(makeToolDef("capture_calibration", "Sweep and store a SOLT calibration standard ('open','short','load','isolation','thru').", std::move(p), {"standard"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("enabled", propDef("boolean", "Enable/disable SOLT calibration application."));
        p.set("port_extension_ps", propDef("number", "Electrical port extension in picoseconds."));
        p.set("z0_ohm", propDef("number", "Reference impedance Z0 in Ohms (> 0)."));
        p.set("reset", propDef("boolean", "If true, clear all stored calibration standards."));
        list.push(makeToolDef("configure_calibration", "Configure calibration enable flag, port extension (ps), reference Z0, or reset calibration.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("preset", propEnum("string", "Optional built-in calibration kit preset.", {"ideal", "85031B", "85032F", "85033E"}));
        p.set("load_path", propDef("string", "Optional .calkit.json / .ck calibration kit file path to load."));
        p.set("save_path", propDef("string", "Optional .calkit.json output path to save current calibration kit."));
        p.set("gender", propEnum("string", "Active standard gender for sexed kits (e.g. 85032F/85033E).", {"NONE", "MALE", "FEMALE"}));
        p.set("enhanced_response", propDef("boolean", "Enable/disable Port 2 e22 load-match Enhanced Response from Thru S11."));
        p.set("standard", propEnum("string", "Target standard to customize.", {"open", "short", "load", "thru"}));
        p.set("source", propEnum("string", "Model type for target standard.", {"ideal", "parametric", "data_based"}));
        p.set("offset_delay_ps", propDef("number", "One-way offset electrical delay in ps."));
        p.set("offset_loss_gohm_per_s", propDef("number", "Offset skin-effect loss at 1 GHz in GOhm/s."));
        p.set("offset_z0_ohm", propDef("number", "Offset line characteristic impedance in Ohms."));
        p.set("c0_ff", propDef("number", "Open C0 (1e-15 F)."));
        p.set("c1_e27", propDef("number", "Open C1 (1e-27 F/Hz)."));
        p.set("c2_e36", propDef("number", "Open C2 (1e-36 F/Hz^2)."));
        p.set("c3_e45", propDef("number", "Open C3 (1e-45 F/Hz^3)."));
        p.set("l0_ph", propDef("number", "Short L0 (1e-12 H)."));
        p.set("l1_e24", propDef("number", "Short L1 (1e-24 H/Hz)."));
        p.set("l2_e33", propDef("number", "Short L2 (1e-33 H/Hz^2)."));
        p.set("l3_e42", propDef("number", "Short L3 (1e-42 H/Hz^3)."));
        p.set("arbitrary_load", propDef("boolean", "Enable RLC load model ((R || C) + L)."));
        p.set("load_r_ohm", propDef("number", "Arbitrary load resistance R in Ohms."));
        p.set("load_l_ph", propDef("number", "Arbitrary load series inductance L in pH."));
        p.set("load_c_ff", propDef("number", "Arbitrary load parallel capacitance C in fF."));
        p.set("data_file", propDef("string", "Touchstone .s1p/.s2p path to set target standard as Data-Based."));
        p.set("register_current_sweep", propDef("boolean", "If true, register current calibrated sweep as Data-Based table for target standard."));
        p.set("export_standard_path", propDef("string", "Optional .s1p/.s2p path to export target standard's Data-Based table."));
        list.push(makeToolDef("configure_cal_kit", "Load/save Keysight/NanoVNA-Saver calibration kit definitions (.calkit.json), select presets (85031B, 85032F, 85033E), edit polynomial/offset parameters, or register Touchstone/measured Data-Based standards.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("reset", propDef("boolean", "If true, clear all TRL standards and solved error boxes."));
        p.set("enabled", propDef("boolean", "Enable/disable TRL de-embedding."));
        p.set("tier_mode", propEnum("string", "Tier-2 after SOLT (recommended for 3-receiver VNA) or Tier-1 direct.", {"tier2_after_solt", "tier1_direct"}));
        p.set("dut_mode", propEnum("string", "How TRL de-embeds DUT sweeps.", {"one_port_ch0", "symmetric_two_port", "full_two_port"}));
        p.set("reflect_sign", propEnum("string", "Known polarity of Reflect standard for root selection.", {"open_positive", "short_negative"}));
        p.set("thru_delay_ps", propDef("number", "One-way Thru delay in ps (0 = Zero-length Thru)."));
        p.set("clear_lines", propDef("boolean", "If true, clear all stored TRL Line standards."));
        p.set("capture_standard", propEnum("string", "TRL standard or DUT pass to capture/import.", {"thru", "reflect1", "reflect2", "line", "match", "dut_forward", "dut_reverse"}));
        p.set("capture_source", propEnum("string", "Where to read measurement from.", {"live_sweep", "current_sweep", "touchstone"}));
        p.set("touchstone_path", propDef("string", "Touchstone .s1p/.s2p path when capture_source is 'touchstone'."));
        p.set("line_label", propDef("string", "Label when adding a Line standard."));
        p.set("line_delay_ps", propDef("number", "Estimated one-way extra delay in ps when adding a Line standard."));
        p.set("solve", propDef("boolean", "If true, run 8-term TRL / Multiline TRL / TRM solver and enable TRL."));
        p.set("export_full_2port_path", propDef("string", "Optional .s2p output path to export full de-embedded 2x2 S-parameters."));
        list.push(makeToolDef("configure_trl", "Configure, capture/import standards, solve 8-term TRL / Multiline TRL / TRM error boxes, and perform 1-Port, Symmetric 2-Port, or Forward+Reverse Full 2-Port de-embedding.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("path", propDef("string", "Output .cal file path."));
        list.push(makeToolDef("save_calibration", "Save current SOLT calibration data to a .cal file.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("path", propDef("string", "Input .cal file path."));
        list.push(makeToolDef("load_calibration", "Load SOLT calibration data from a .cal file and re-apply to current sweep.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("method", propEnum("string", "Impedance extraction topology.", {"s11_reflection", "s21_series_thru", "s21_shunt_thru"}));
        p.set("z0_ohm", propDef("number", "Optional reference impedance Z0 in Ohms."));
        p.set("query_freq_mhz", propDef("number", "Optional frequency in MHz for detailed LCR readout at nearest point."));
        p.set("max_points", propDef("integer", "Max sampled impedance points (default 21)."));
        list.push(makeToolDef("measure_impedance", "Compute |Z|, Rs/Xs, Ls/Cs, Rp/Xp, Lp/Cp, Q, D, and auto-detect Self-Resonant Frequency (SRF).", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("velocity_factor", propDef("number", "Cable velocity factor (0.05..1.0, default 0.66)."));
        p.set("window", propEnum("string", "FFT window function.", {"hann", "rectangular", "blackman"}));
        p.set("channel", propEnum("string", "TDR source channel.", {"s11", "s21"}));
        p.set("ungated", propDef("boolean", "Use ungated calibrated data instead of gated data (default false)."));
        p.set("max_points", propDef("integer", "Max sampled TDR points around range (default 31)."));
        list.push(makeToolDef("compute_tdr", "Compute Time Domain Reflectometry (impulse, step, bandpass envelope) and peak distance/time.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("enabled", propDef("boolean", "Enable/disable time-domain gating."));
        p.set("mode", propEnum("string", "Gate type.", {"bandpass", "notch"}));
        p.set("shape", propEnum("string", "Kaiser gate window shape.", {"minimum", "normal", "wide", "maximum"}));
        p.set("target", propEnum("string", "Channel(s) to gate.", {"s11", "s21", "both"}));
        p.set("unit", propEnum("string", "Gate start/stop unit.", {"distance_m", "time_ns"}));
        p.set("start_value", propDef("number", "Gate start in selected unit."));
        p.set("stop_value", propDef("number", "Gate stop in selected unit."));
        p.set("velocity_factor", propDef("number", "Velocity factor (0.05..1.0)."));
        p.set("edge_renormalize", propDef("boolean", "Compensate band-edge attenuation (default true)."));
        list.push(makeToolDef("configure_time_gate", "Configure and apply Time Domain Gating to the current sweep data.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("path", propDef("string", "Path to .s1p or .s2p Touchstone file."));
        list.push(makeToolDef("import_touchstone", "Import a Touchstone .s1p/.s2p file (without double-calibrating) and update Z0 if specified.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("path", propDef("string", "Output .s1p or .s2p file path."));
        p.set("format", propEnum("string", "Touchstone export format.", {"s1p", "s2p"}));
        list.push(makeToolDef("export_touchstone", "Export current sweep (with active calibration/time gate applied) to Touchstone .s1p or .s2p.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("path", propDef("string", "Output .csv file path."));
        p.set("impedance_method", propEnum("string", "Impedance method for LCR columns.", {"s11_reflection", "s21_series_thru", "s21_shunt_thru"}));
        list.push(makeToolDef("export_csv", "Export current sweep and impedance/LCR columns to a CSV file.", std::move(p), {"path"}));
    }

    return list;
}

JsonValue McpServer::dispatchTool(const std::string& name, const JsonValue& args, bool& isError) {
    isError = false;
    if (name == "list_ports") return toolListPorts();
    if (name == "connect") return toolConnect(args, isError);
    if (name == "disconnect") return toolDisconnect();
    if (name == "get_status") return toolGetStatus();
    if (name == "set_ifbw") return toolSetIfbw(args, isError);
    if (name == "sweep") return toolSweep(args, isError);
    if (name == "get_trace") return toolGetTrace(args, isError);
    if (name == "capture_calibration") return toolCaptureCalibration(args, isError);
    if (name == "configure_calibration") return toolConfigureCalibration(args, isError);
    if (name == "configure_cal_kit") return toolConfigureCalKit(args, isError);
    if (name == "configure_trl") return toolConfigureTrl(args, isError);
    if (name == "save_calibration") return toolSaveCalibration(args, isError);
    if (name == "load_calibration") return toolLoadCalibration(args, isError);
    if (name == "measure_impedance") return toolMeasureImpedance(args, isError);
    if (name == "compute_tdr") return toolComputeTdr(args, isError);
    if (name == "configure_time_gate") return toolConfigureTimeGate(args, isError);
    if (name == "import_touchstone") return toolImportTouchstone(args, isError);
    if (name == "export_touchstone") return toolExportTouchstone(args, isError);
    if (name == "export_csv") return toolExportCsv(args, isError);
    isError = true;
    return makeToolError("Unknown tool: " + name);
}

JsonValue McpServer::toolListPorts() {
    auto ports = enumerateComPorts();
    JsonValue arr = JsonValue::makeArray();
    for (const auto& p : ports) {
        JsonValue item = JsonValue::makeObject();
        item.set("port", p.portName);
        item.set("friendly_name", p.friendlyName);
        item.set("hardware_id", p.hardwareId);
        item.set("is_nanovna_v2_or_lite", p.isNanoVnaV2);
        item.set("is_nanovna_h", p.isNanoVnaH);
        item.set("is_known_vna", p.isKnownNanoVna());
        arr.push(std::move(item));
    }
    JsonValue res = JsonValue::makeObject();
    res.set("ports", std::move(arr));
    return res;
}

JsonValue McpServer::toolConnect(const JsonValue& args, bool& isError) {
    std::string port = getStringArg(args, "port");
    if (port.empty()) {
        auto ports = enumerateComPorts();
        for (const auto& p : ports) {
            if (p.isKnownNanoVna()) {
                port = p.portName;
                break;
            }
        }
        if (port.empty()) {
            isError = true;
            return makeToolError("No NanoVNA/LiteVNA COM port detected. Specify 'port' explicitly.");
        }
    }

    if (device_.isConnected()) {
        device_.disconnect();
    }
    std::string err;
    if (!device_.connect(port, err)) {
        isError = true;
        return makeToolError("Failed to connect to " + port + ": " + err);
    }

    currentIfbwHz_ = 0;
    const auto& info = device_.deviceInfo();
    JsonValue res = JsonValue::makeObject();
    res.set("connected", true);
    res.set("port", device_.portName());
    res.set("summary", info.summaryString());
    res.set("board", info.boardName);
    res.set("version", info.versionString);
    res.set("protocol", info.protocol == VnaProtocol::V2Binary ? "v2_binary" : "text_shell_h");
    res.set("max_segment_points", info.maxSegmentPoints);
    res.set("supports_bandwidth_cmd", info.supportsBandwidthCmd);
    res.set("initial_ifbw_reg40", static_cast<int>(info.initialIfbwReg40));
    return res;
}

JsonValue McpServer::toolDisconnect() {
    bool wasConnected = device_.isConnected();
    std::string prevPort = device_.portName();
    device_.disconnect();
    currentIfbwHz_ = 0;
    JsonValue res = JsonValue::makeObject();
    res.set("disconnected", true);
    res.set("was_connected", wasConnected);
    res.set("port", prevPort);
    return res;
}

JsonValue McpServer::toolGetStatus() {
    JsonValue res = JsonValue::makeObject();
    res.set("connected", device_.isConnected());
    if (device_.isConnected()) {
        res.set("port", device_.portName());
        res.set("summary", device_.deviceInfo().summaryString());
        res.set("max_segment_points", device_.deviceInfo().maxSegmentPoints);
    }
    res.set("ifbw_hz", currentIfbwHz_);
    res.set("z0_ohm", z0_);
    res.set("sweep_points", currentSweep_.size());
    if (!currentSweep_.empty()) {
        res.set("sweep_start_mhz", currentSweep_.freqHz.front() / 1e6);
        res.set("sweep_stop_mhz", currentSweep_.freqHz.back() / 1e6);
        res.set("sweep_skip_calibration", currentSweep_.skipCalibration);
    }
    JsonValue cal = JsonValue::makeObject();
    cal.set("enabled", calData_.enabled);
    cal.set("open", calData_.hasOpen);
    cal.set("short", calData_.hasShort);
    cal.set("load", calData_.hasLoad);
    cal.set("isolation", calData_.hasIso);
    cal.set("thru", calData_.hasThru);
    cal.set("port_extension_ps", calData_.portExtensionPs);
    cal.set("ready_1port", calData_.canApply1Port());
    cal.set("ready_2port", calData_.canApply2Port());
    cal.set("cal_kit_name", calData_.calKit.name);
    cal.set("cal_kit_gender", connectorSexToString(calData_.calKit.selectedGender));
    cal.set("enhanced_response", calData_.calKit.enhancedResponse);
    cal.set("cal_kit_all_ideal", calData_.calKit.isAllIdeal());
    res.set("calibration", std::move(cal));

    JsonValue trlObj = JsonValue::makeObject();
    trlObj.set("enabled", calData_.trl.enabled);
    trlObj.set("solved", calData_.trl.solved);
    trlObj.set("ready", calData_.canApplyTrl());
    trlObj.set("tier_mode", calData_.trl.tierMode == TrlTierMode::Tier1Direct ? "tier1_direct" : "tier2_after_solt");
    trlObj.set("lines_count", calData_.trl.lines.size());
    trlObj.set("status_summary", calData_.trl.statusSummary);
    res.set("trl", std::move(trlObj));

    JsonValue gate = JsonValue::makeObject();
    gate.set("enabled", gateCfg_.enabled);
    gate.set("description", describeTimeGate(gateCfg_));
    res.set("time_gate", std::move(gate));
    return res;
}

JsonValue McpServer::toolSetIfbw(const JsonValue& args, bool& isError) {
    if (!device_.isConnected()) {
        isError = true;
        return makeToolError("Device is not connected.");
    }
    const JsonValue* v = args.find("ifbw_hz");
    if (!v || !v->isNumber()) {
        isError = true;
        return makeToolError("Missing numeric 'ifbw_hz'.");
    }
    int ifbwHz = static_cast<int>(v->asInt(0));
    std::string err;
    if (!device_.setIfbwHz(ifbwHz, err)) {
        isError = true;
        return makeToolError(err);
    }
    currentIfbwHz_ = std::max(0, ifbwHz);
    JsonValue res = JsonValue::makeObject();
    res.set("ifbw_hz", currentIfbwHz_);
    if (device_.deviceInfo().protocol == VnaProtocol::V2Binary) {
        res.set("v2_reg40", static_cast<int>(currentIfbwHz_ > 0 ? ifbwHzToV2Reg40(currentIfbwHz_) : device_.deviceInfo().initialIfbwReg40));
    }
    return res;
}

JsonValue McpServer::toolSweep(const JsonValue& args, bool& isError) {
    if (!device_.isConnected()) {
        isError = true;
        return makeToolError("Device is not connected.");
    }
    double startMHz = getDoubleArg(args, "start_mhz", lastStartMHz_);
    double stopMHz = getDoubleArg(args, "stop_mhz", lastStopMHz_);
    int points = getIntArg(args, "points", lastPoints_);
    int averages = getIntArg(args, "averages", lastAverages_);
    int maxSamples = getIntArg(args, "max_samples", 21);

    if (startMHz <= 0.0 || stopMHz <= startMHz || points < 2 || points > 4001 || averages < 1 || averages > 100) {
        isError = true;
        return makeToolError("Invalid sweep parameters (require 0 < start_mhz < stop_mhz, 2 <= points <= 4001, 1 <= averages <= 100).");
    }

    if (const JsonValue* z0v = args.find("z0_ohm"); z0v && z0v->isNumber() && z0v->asDouble() > 0.0) {
        z0_ = z0v->asDouble();
    }
    std::string err;
    if (const JsonValue* bwf = args.find("ifbw_hz"); bwf && bwf->isNumber()) {
        int bw = static_cast<int>(bwf->asInt(0));
        if (!device_.setIfbwHz(bw, err)) {
            isError = true;
            return makeToolError(err);
        }
        currentIfbwHz_ = std::max(0, bw);
    }

    SweepData raw;
    if (!device_.sweep(startMHz * 1e6, stopMHz * 1e6, points, averages, raw, err)) {
        isError = true;
        return makeToolError(err);
    }
    device_.exitUsbDataMode();

    lastStartMHz_ = startMHz;
    lastStopMHz_ = stopMHz;
    lastPoints_ = points;
    lastAverages_ = averages;

    currentSweep_ = std::move(raw);
    recomputeSweep();

    auto s11Db = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s11, VnaFormat::LogMag);
    auto s11Deg = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s11, VnaFormat::PhaseDeg);
    auto vswr = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s11, VnaFormat::VSWR);
    auto s21Db = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s21, VnaFormat::LogMag);
    auto s21Deg = computeVnaTrace(currentSweep_.freqHz, currentSweep_.s21, VnaFormat::PhaseDeg);

    size_t minS11Idx = 0;
    size_t maxS21Idx = 0;
    for (size_t i = 1; i < currentSweep_.size(); ++i) {
        if (s11Db[i] < s11Db[minS11Idx]) minS11Idx = i;
        if (s21Db[i] > s21Db[maxS21Idx]) maxS21Idx = i;
    }

    JsonValue summary = JsonValue::makeObject();
    summary.set("s11_min_db", s11Db[minS11Idx]);
    summary.set("s11_min_freq_mhz", currentSweep_.freqHz[minS11Idx] / 1e6);
    summary.set("s11_vswr_min", vswr[minS11Idx]);
    summary.set("s21_max_db", s21Db[maxS21Idx]);
    summary.set("s21_max_freq_mhz", currentSweep_.freqHz[maxS21Idx] / 1e6);
    summary.set("cal_1port_applied", calData_.enabled && calData_.canApply1Port());
    summary.set("cal_2port_applied", calData_.enabled && calData_.canApply2Port());
    summary.set("trl_applied", calData_.enabled && calData_.canApplyTrl());
    summary.set("cal_kit_name", calData_.calKit.name);
    summary.set("time_gate_enabled", gateCfg_.enabled);

    JsonValue samples = JsonValue::makeArray();
    for (size_t i : sampleIndices(currentSweep_.size(), maxSamples)) {
        JsonValue pt = JsonValue::makeObject();
        pt.set("index", i);
        pt.set("freq_mhz", currentSweep_.freqHz[i] / 1e6);
        pt.set("s11_db", s11Db[i]);
        pt.set("s11_deg", s11Deg[i]);
        pt.set("vswr", vswr[i]);
        pt.set("s21_db", s21Db[i]);
        pt.set("s21_deg", s21Deg[i]);
        samples.push(std::move(pt));
    }

    JsonValue res = JsonValue::makeObject();
    res.set("points", currentSweep_.size());
    res.set("start_mhz", currentSweep_.freqHz.front() / 1e6);
    res.set("stop_mhz", currentSweep_.freqHz.back() / 1e6);
    res.set("ifbw_hz", currentIfbwHz_);
    res.set("summary", std::move(summary));
    res.set("samples", std::move(samples));
    return res;
}

JsonValue McpServer::toolGetTrace(const JsonValue& args, bool& isError) {
    if (currentSweep_.empty()) {
        isError = true;
        return makeToolError("No sweep data available. Run 'sweep' or 'import_touchstone' first.");
    }
    const std::string chStr = toLowerCopy(getStringArg(args, "channel", "s11"));
    const std::string fmtStr = getStringArg(args, "format", "log_mag");
    const bool ungated = getBoolArg(args, "ungated", false);
    const int maxPoints = getIntArg(args, "max_points", 51);

    VnaFormat fmt = VnaFormat::LogMag;
    if (!parseVnaFormat(fmtStr, fmt)) {
        isError = true;
        return makeToolError("Invalid trace format: " + fmtStr);
    }
    if (chStr != "s11" && chStr != "s21") {
        isError = true;
        return makeToolError("Invalid channel: " + chStr);
    }

    const bool useS21 = (chStr == "s21");
    const auto& src = useS21
        ? (ungated && currentSweep_.s21Cal.size() == currentSweep_.size() ? currentSweep_.s21Cal : currentSweep_.s21)
        : (ungated && currentSweep_.s11Cal.size() == currentSweep_.size() ? currentSweep_.s11Cal : currentSweep_.s11);

    auto trace = computeVnaTrace(currentSweep_.freqHz, src, fmt);

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chStr);
    res.set("format", fmtStr);
    res.set("ungated", ungated);
    res.set("total_points", currentSweep_.size());

    if (const JsonValue* qf = args.find("query_freq_mhz"); qf && qf->isNumber()) {
        size_t idx = findNearestFreqIndex(currentSweep_.freqHz, qf->asDouble());
        JsonValue q = JsonValue::makeObject();
        q.set("index", idx);
        q.set("freq_mhz", currentSweep_.freqHz[idx] / 1e6);
        q.set("value", trace[idx]);
        res.set("query", std::move(q));
    }

    JsonValue pts = JsonValue::makeArray();
    for (size_t i : sampleIndices(currentSweep_.size(), maxPoints)) {
        JsonValue row = JsonValue::makeObject();
        row.set("freq_mhz", currentSweep_.freqHz[i] / 1e6);
        row.set("value", trace[i]);
        pts.push(std::move(row));
    }
    res.set("points", std::move(pts));
    return res;
}

JsonValue McpServer::toolCaptureCalibration(const JsonValue& args, bool& isError) {
    if (!device_.isConnected()) {
        isError = true;
        return makeToolError("Device is not connected.");
    }
    const std::string stdStr = toLowerCopy(getStringArg(args, "standard"));
    char stdChar = 0;
    if (stdStr == "open" || stdStr == "o") stdChar = 'O';
    else if (stdStr == "short" || stdStr == "s") stdChar = 'S';
    else if (stdStr == "load" || stdStr == "l") stdChar = 'L';
    else if (stdStr == "isolation" || stdStr == "iso" || stdStr == "i") stdChar = 'I';
    else if (stdStr == "thru" || stdStr == "t") stdChar = 'T';
    else {
        isError = true;
        return makeToolError("Invalid calibration standard: " + stdStr);
    }

    double startMHz = getDoubleArg(args, "start_mhz", lastStartMHz_);
    double stopMHz = getDoubleArg(args, "stop_mhz", lastStopMHz_);
    int points = getIntArg(args, "points", lastPoints_);
    int averages = getIntArg(args, "averages", lastAverages_);
    if (startMHz <= 0.0 || stopMHz <= startMHz || points < 2 || points > 4001 || averages < 1 || averages > 100) {
        isError = true;
        return makeToolError("Invalid sweep parameters for calibration capture.");
    }

    std::string err;
    if (const JsonValue* bwf = args.find("ifbw_hz"); bwf && bwf->isNumber()) {
        int bw = static_cast<int>(bwf->asInt(0));
        if (!device_.setIfbwHz(bw, err)) {
            isError = true;
            return makeToolError(err);
        }
        currentIfbwHz_ = std::max(0, bw);
    }

    SweepData sw;
    if (!device_.sweep(startMHz * 1e6, stopMHz * 1e6, points, averages, sw, err)) {
        isError = true;
        return makeToolError(err);
    }
    device_.exitUsbDataMode();

    lastStartMHz_ = startMHz;
    lastStopMHz_ = stopMHz;
    lastPoints_ = points;
    lastAverages_ = averages;

    calData_.setStandard(stdChar, sw);
    recomputeSweep();

    JsonValue res = JsonValue::makeObject();
    res.set("captured", stdStr);
    res.set("points", sw.size());
    res.set("ready_1port", calData_.canApply1Port());
    res.set("ready_2port", calData_.canApply2Port());
    return res;
}

JsonValue McpServer::toolConfigureCalibration(const JsonValue& args, bool& isError) {
    if (getBoolArg(args, "reset", false)) {
        calData_.clear();
    }
    if (const JsonValue* en = args.find("enabled"); en && en->isBool()) {
        calData_.enabled = en->asBool();
    }
    if (const JsonValue* ext = args.find("port_extension_ps"); ext && ext->isNumber()) {
        calData_.portExtensionPs = ext->asDouble();
    }
    if (const JsonValue* z = args.find("z0_ohm"); z && z->isNumber()) {
        if (z->asDouble() <= 0.0) {
            isError = true;
            return makeToolError("z0_ohm must be positive.");
        }
        z0_ = z->asDouble();
    }
    recomputeSweep();

    JsonValue res = JsonValue::makeObject();
    res.set("enabled", calData_.enabled);
    res.set("port_extension_ps", calData_.portExtensionPs);
    res.set("z0_ohm", z0_);
    res.set("ready_1port", calData_.canApply1Port());
    res.set("ready_2port", calData_.canApply2Port());
    return res;
}

JsonValue McpServer::toolConfigureCalKit(const JsonValue& args, bool& isError) {
    std::string err;

    if (const JsonValue* pv = args.find("preset"); pv && pv->isString()) {
        const std::string p = toLowerCopy(pv->asString());
        ConnectorSex sex = calData_.calKit.selectedGender;
        if (const JsonValue* gv = args.find("gender"); gv && gv->isString()) {
            sex = connectorSexFromString(gv->asString());
        }
        const ConnectorSex sexedDef = (sex == ConnectorSex::Female) ? ConnectorSex::Female : ConnectorSex::Male;
        if (p == "ideal") {
            calData_.calKit = makeIdealCalKit(z0_);
        } else if (p == "85031b" || p == "keysight_85031b") {
            calData_.calKit = makeKeysight85031BCalKit();
        } else if (p == "85032f" || p == "keysight_85032f") {
            calData_.calKit = makeKeysight85032FCalKit(sexedDef);
        } else if (p == "85033e" || p == "85033d" || p == "keysight_85033e") {
            calData_.calKit = makeKeysight85033ECalKit(sexedDef);
        } else {
            isError = true;
            return makeToolError("Unknown preset: " + pv->asString());
        }
    }

    if (const std::string loadPath = getStringArg(args, "load_path"); !loadPath.empty()) {
        CalKitDefinition loaded;
        if (!loaded.loadFromFile(loadPath, err)) {
            isError = true;
            return makeToolError(err);
        }
        calData_.calKit = std::move(loaded);
    }

    if (const JsonValue* gv = args.find("gender"); gv && gv->isString()) {
        const ConnectorSex g = connectorSexFromString(gv->asString());
        if (calData_.calKit.hasSexedStandards() && g != ConnectorSex::None) {
            calData_.calKit.applyGenderSelection(g);
        } else {
            calData_.calKit.selectedGender = g;
        }
    }

    if (const JsonValue* er = args.find("enhanced_response"); er && er->isBool()) {
        calData_.calKit.enhancedResponse = er->asBool();
    }

    if (const std::string stdName = toLowerCopy(getStringArg(args, "standard")); !stdName.empty()) {
        CalStandardDef* s = nullptr;
        if (stdName == "open") s = &calData_.calKit.openStd;
        else if (stdName == "short") s = &calData_.calKit.shortStd;
        else if (stdName == "load") s = &calData_.calKit.loadStd;
        else if (stdName == "thru") s = &calData_.calKit.thruStd;
        else {
            isError = true;
            return makeToolError("Invalid standard name: " + stdName);
        }

        if (const JsonValue* sv = args.find("source"); sv && sv->isString()) {
            s->source = calStdSourceFromString(sv->asString());
        }
        if (const JsonValue* v = args.find("offset_delay_ps"); v && v->isNumber()) s->offsetDelayPs = v->asDouble();
        if (const JsonValue* v = args.find("offset_loss_gohm_per_s"); v && v->isNumber()) s->offsetLossGOhmPerSec = std::max(0.0, v->asDouble());
        if (const JsonValue* v = args.find("offset_z0_ohm"); v && v->isNumber() && v->asDouble() > 0.0) s->offsetZ0Ohm = v->asDouble();

        if (const JsonValue* v = args.find("c0_ff"); v && v->isNumber()) s->c0_fF = v->asDouble();
        if (const JsonValue* v = args.find("c1_e27"); v && v->isNumber()) s->c1_e27 = v->asDouble();
        if (const JsonValue* v = args.find("c2_e36"); v && v->isNumber()) s->c2_e36 = v->asDouble();
        if (const JsonValue* v = args.find("c3_e45"); v && v->isNumber()) s->c3_e45 = v->asDouble();

        if (const JsonValue* v = args.find("l0_ph"); v && v->isNumber()) s->l0_pH = v->asDouble();
        if (const JsonValue* v = args.find("l1_e24"); v && v->isNumber()) s->l1_e24 = v->asDouble();
        if (const JsonValue* v = args.find("l2_e33"); v && v->isNumber()) s->l2_e33 = v->asDouble();
        if (const JsonValue* v = args.find("l3_e42"); v && v->isNumber()) s->l3_e42 = v->asDouble();

        if (const JsonValue* v = args.find("arbitrary_load"); v && v->isBool()) s->arbitraryImpedance = v->asBool();
        if (const JsonValue* v = args.find("load_r_ohm"); v && v->isNumber() && v->asDouble() >= 0.0) s->loadR_Ohm = v->asDouble();
        if (const JsonValue* v = args.find("load_l_ph"); v && v->isNumber()) s->loadL_pH = v->asDouble();
        if (const JsonValue* v = args.find("load_c_ff"); v && v->isNumber()) s->loadC_fF = v->asDouble();

        if (const std::string df = getStringArg(args, "data_file"); !df.empty()) {
            if (!s->setFromTouchstoneFile(df, err)) {
                isError = true;
                return makeToolError(err);
            }
        }
        if (getBoolArg(args, "register_current_sweep", false)) {
            if (currentSweep_.empty()) {
                isError = true;
                return makeToolError("No current sweep available to register as Data-Based standard.");
            }
            const std::string lbl = s->label.empty() ? (stdName + "_measured") : s->label;
            if (stdName == "thru") {
                s->setFromMeasured2Port(currentSweep_.freqHz, currentSweep_.s11, currentSweep_.s21, currentSweep_.s21, currentSweep_.s11, z0_, lbl);
            } else {
                s->setFromMeasured1Port(currentSweep_.freqHz, currentSweep_.s11, z0_, lbl);
            }
        }
        if (const std::string expPath = getStringArg(args, "export_standard_path"); !expPath.empty()) {
            if (!s->hasValidData()) {
                isError = true;
                return makeToolError("Target standard has no Data-Based table to export.");
            }
            const bool ok = (s->dataIs2Port && s->dataS21.size() == s->dataFreqHz.size())
                ? saveTouchstone2PortFull(expPath, s->dataFreqHz, s->dataS11, s->dataS21, s->dataS12, s->dataS22, s->dataRefZ0Ohm, err)
                : saveTouchstone1Port(expPath, s->dataFreqHz, s->dataS11, s->dataRefZ0Ohm, err);
            if (!ok) {
                isError = true;
                return makeToolError(err);
            }
            s->dataFilePath = expPath;
        }
    }

    if (const std::string savePath = getStringArg(args, "save_path"); !savePath.empty()) {
        const bool needInline =
            (calData_.calKit.openStd.source == CalStdSource::DataBased && calData_.calKit.openStd.dataFilePath.empty()) ||
            (calData_.calKit.shortStd.source == CalStdSource::DataBased && calData_.calKit.shortStd.dataFilePath.empty()) ||
            (calData_.calKit.loadStd.source == CalStdSource::DataBased && calData_.calKit.loadStd.dataFilePath.empty()) ||
            (calData_.calKit.thruStd.source == CalStdSource::DataBased && calData_.calKit.thruStd.dataFilePath.empty());
        if (!calData_.calKit.saveToFile(savePath, err, needInline)) {
            isError = true;
            return makeToolError(err);
        }
    }

    recomputeSweep();

    auto summarizeStd = [](const CalStandardDef& s) {
        JsonValue o = JsonValue::makeObject();
        o.set("label", s.label);
        o.set("source", calStdSourceToString(s.source));
        o.set("offset_delay_ps", s.offsetDelayPs);
        o.set("offset_loss_gohm_per_s", s.offsetLossGOhmPerSec);
        o.set("offset_z0_ohm", s.offsetZ0Ohm);
        o.set("data_points", s.dataFreqHz.size());
        return o;
    };

    JsonValue res = JsonValue::makeObject();
    res.set("name", calData_.calKit.name);
    res.set("connector", calData_.calKit.connector);
    res.set("gender", connectorSexToString(calData_.calKit.selectedGender));
    res.set("enhanced_response", calData_.calKit.enhancedResponse);
    res.set("open", summarizeStd(calData_.calKit.openStd));
    res.set("short", summarizeStd(calData_.calKit.shortStd));
    res.set("load", summarizeStd(calData_.calKit.loadStd));
    res.set("thru", summarizeStd(calData_.calKit.thruStd));
    return res;
}

JsonValue McpServer::toolConfigureTrl(const JsonValue& args, bool& isError) {
    auto& trl = calData_.trl;
    trl.refZ0Ohm = z0_;
    std::string err;

    if (getBoolArg(args, "reset", false)) {
        trl.clear();
    }
    if (getBoolArg(args, "clear_lines", false)) {
        trl.lines.clear();
        trl.solved = false;
    }
    if (const JsonValue* v = args.find("enabled"); v && v->isBool()) {
        trl.enabled = v->asBool();
    }
    if (const JsonValue* v = args.find("tier_mode"); v && v->isString()) {
        const std::string m = toLowerCopy(v->asString());
        if (m == "tier1_direct" || m == "tier1") trl.tierMode = TrlTierMode::Tier1Direct;
        else if (m == "tier2_after_solt" || m == "tier2") trl.tierMode = TrlTierMode::Tier2AfterSolt;
        else { isError = true; return makeToolError("Invalid tier_mode: " + m); }
    }
    if (const JsonValue* v = args.find("dut_mode"); v && v->isString()) {
        const std::string m = toLowerCopy(v->asString());
        if (m == "one_port_ch0" || m == "1port") trl.dutMode = TrlDutApplyMode::OnePortCh0;
        else if (m == "symmetric_two_port" || m == "symmetric") trl.dutMode = TrlDutApplyMode::SymmetricTwoPort;
        else if (m == "full_two_port" || m == "full") trl.dutMode = TrlDutApplyMode::FullTwoPort;
        else { isError = true; return makeToolError("Invalid dut_mode: " + m); }
    }
    if (const JsonValue* v = args.find("reflect_sign"); v && v->isString()) {
        const std::string s = toLowerCopy(v->asString());
        if (s == "open_positive" || s == "open") trl.reflectSign = TrlReflectSign::OpenPositive;
        else if (s == "short_negative" || s == "short") trl.reflectSign = TrlReflectSign::ShortNegative;
        else { isError = true; return makeToolError("Invalid reflect_sign: " + s); }
    }
    if (const JsonValue* v = args.find("thru_delay_ps"); v && v->isNumber()) {
        trl.thruDelayPs = v->asDouble();
    }

    if (const std::string capStd = toLowerCopy(getStringArg(args, "capture_standard")); !capStd.empty()) {
        const std::string tsPath = getStringArg(args, "touchstone_path");
        std::string capSrc = toLowerCopy(getStringArg(args, "capture_source"));
        if (capSrc.empty()) {
            if (!tsPath.empty()) capSrc = "touchstone";
            else if (device_.isConnected()) capSrc = "live_sweep";
            else capSrc = "current_sweep";
        }

        if (capSrc == "touchstone") {
            if (tsPath.empty()) {
                isError = true;
                return makeToolError("Missing 'touchstone_path' for capture_source='touchstone'.");
            }
            TouchstoneData ts;
            if (!loadTouchstoneData(tsPath, ts, err)) {
                isError = true;
                return makeToolError(err);
            }
            if (ts.is2Port) {
                for (size_t i = 0; i < ts.freqHz.size(); ++i) {
                    TwoPortS rs = renormalizeTwoPortS({ts.s11[i], ts.s21[i], ts.s12[i], ts.s22[i]}, ts.refZ0Ohm, z0_);
                    ts.s11[i] = rs.s11; ts.s21[i] = rs.s21; ts.s12[i] = rs.s12; ts.s22[i] = rs.s22;
                }
            } else {
                for (auto& g : ts.s11) g = renormalizeGamma1Port(g, ts.refZ0Ohm, z0_);
            }

            if (capStd == "thru") {
                if (!ts.is2Port) { isError = true; return makeToolError("Thru requires a 2-port .s2p file."); }
                trl.setThruFull2Port(ts.freqHz, ts.s11, ts.s21, ts.s12, ts.s22);
            } else if (capStd == "reflect1") {
                trl.setReflectPort1(ts.freqHz, ts.s11);
                if (ts.is2Port && !trl.hasReflect2) trl.setReflectPort2(ts.freqHz, ts.s22);
            } else if (capStd == "reflect2") {
                trl.setReflectPort2(ts.freqHz, ts.is2Port ? ts.s22 : ts.s11);
            } else if (capStd == "match") {
                if (ts.is2Port) trl.setMatchPorts(ts.freqHz, ts.s11, ts.s22);
                else trl.setMatchSymmetric(ts.freqHz, ts.s11);
            } else if (capStd == "line") {
                if (!ts.is2Port) { isError = true; return makeToolError("Line requires a 2-port .s2p file."); }
                const double dPs = getDoubleArg(args, "line_delay_ps", 45.0);
                std::string lbl = getStringArg(args, "line_label", "Line " + std::to_string(trl.lines.size() + 1));
                trl.addOrUpdateLineFull2Port(static_cast<int>(trl.lines.size()), lbl, dPs, ts.freqHz, ts.s11, ts.s21, ts.s12, ts.s22);
            } else if (capStd == "dut_forward") {
                trl.dutFwdFreqHz = ts.freqHz;
                trl.dutFwdS11 = ts.s11;
                trl.dutFwdS21 = ts.is2Port ? ts.s21 : std::vector<Complex>(ts.freqHz.size(), Complex(0.0, 0.0));
                trl.hasDutForward = true;
            } else if (capStd == "dut_reverse") {
                std::vector<Complex> outS11, outS21;
                const auto& revS21 = ts.is2Port ? ts.s21 : std::vector<Complex>(ts.freqHz.size(), Complex(0.0, 0.0));
                if (!trl.computeFull2PortFromReverse(ts.freqHz, ts.s11, revS21, outS11, outS21, err)) {
                    isError = true;
                    return makeToolError(err);
                }
                trl.dutMode = TrlDutApplyMode::FullTwoPort;
                trl.enabled = true;
            } else {
                isError = true;
                return makeToolError("Invalid capture_standard: " + capStd);
            }
        } else if (capSrc == "live_sweep" || capSrc == "current_sweep") {
            SweepData sw;
            if (capSrc == "live_sweep") {
                if (!device_.isConnected()) {
                    isError = true;
                    return makeToolError("Device is not connected for live_sweep.");
                }
                if (!device_.sweep(lastStartMHz_ * 1e6, lastStopMHz_ * 1e6, lastPoints_, lastAverages_, sw, err)) {
                    isError = true;
                    return makeToolError(err);
                }
                device_.exitUsbDataMode();
            } else {
                if (currentSweep_.empty()) {
                    isError = true;
                    return makeToolError("No current_sweep available.");
                }
                sw = currentSweep_;
            }

            if (trl.tierMode == TrlTierMode::Tier2AfterSolt) {
                calData_.applyTier1Only(sw, z0_);
            } else {
                sw.s11 = sw.s11Raw;
                sw.s21 = sw.s21Raw;
            }

            if (capStd == "thru") {
                trl.setThruSymmetric(sw.freqHz, sw.s11, sw.s21);
            } else if (capStd == "reflect1") {
                trl.setReflectPort1(sw.freqHz, sw.s11);
            } else if (capStd == "reflect2") {
                trl.setReflectPort2(sw.freqHz, sw.s11);
            } else if (capStd == "match") {
                trl.setMatchSymmetric(sw.freqHz, sw.s11);
            } else if (capStd == "line") {
                const double dPs = getDoubleArg(args, "line_delay_ps", 45.0);
                std::string lbl = getStringArg(args, "line_label", "Line " + std::to_string(trl.lines.size() + 1));
                trl.addOrUpdateLineSymmetric(static_cast<int>(trl.lines.size()), lbl, dPs, sw.freqHz, sw.s11, sw.s21);
            } else if (capStd == "dut_forward") {
                trl.dutFwdFreqHz = sw.freqHz;
                trl.dutFwdS11 = sw.s11;
                trl.dutFwdS21 = sw.s21;
                trl.hasDutForward = true;
            } else if (capStd == "dut_reverse") {
                std::vector<Complex> outS11, outS21;
                if (!trl.computeFull2PortFromReverse(sw.freqHz, sw.s11, sw.s21, outS11, outS21, err)) {
                    isError = true;
                    return makeToolError(err);
                }
                trl.dutMode = TrlDutApplyMode::FullTwoPort;
                trl.enabled = true;
            } else {
                isError = true;
                return makeToolError("Invalid capture_standard: " + capStd);
            }
        } else {
            isError = true;
            return makeToolError("Invalid capture_source: " + capSrc);
        }
    }

    if (getBoolArg(args, "solve", false)) {
        const std::vector<double>& grid = !currentSweep_.empty() ? currentSweep_.freqHz : trl.thruFreqHz;
        if (!trl.solve(grid, err)) {
            isError = true;
            return makeToolError(err);
        }
        trl.enabled = true;
    }

    if (const std::string expFull = getStringArg(args, "export_full_2port_path"); !expFull.empty()) {
        if (!trl.hasFull2PortResult || trl.full2PortDeembedded.empty()) {
            isError = true;
            return makeToolError("No full 2-port de-embedded result available to export.");
        }
        const size_t n = trl.full2PortDeembedded.size();
        std::vector<Complex> s11(n), s21(n), s12(n), s22(n);
        for (size_t i = 0; i < n; ++i) {
            s11[i] = trl.full2PortDeembedded[i].s11;
            s21[i] = trl.full2PortDeembedded[i].s21;
            s12[i] = trl.full2PortDeembedded[i].s12;
            s22[i] = trl.full2PortDeembedded[i].s22;
        }
        if (!saveTouchstone2PortFull(expFull, trl.full2PortFreqHz, s11, s21, s12, s22, z0_, err)) {
            isError = true;
            return makeToolError(err);
        }
    }

    recomputeSweep();

    double minMargin = trl.phaseMarginDeg.empty() ? 0.0 : 90.0;
    for (double m : trl.phaseMarginDeg) {
        minMargin = std::min(minMargin, m);
    }

    JsonValue res = JsonValue::makeObject();
    res.set("enabled", trl.enabled);
    res.set("solved", trl.solved);
    res.set("ready", calData_.canApplyTrl());
    res.set("has_thru", trl.hasThru);
    res.set("has_reflect1", trl.hasReflect1);
    res.set("has_reflect2", trl.hasReflect2);
    res.set("has_match", trl.hasMatch);
    res.set("lines_count", trl.lines.size());
    res.set("min_phase_margin_deg", minMargin);
    res.set("low_margin_points", trl.lowMarginPointCount);
    res.set("has_full_2port_result", trl.hasFull2PortResult);
    res.set("status_summary", trl.statusSummary);
    return res;
}

JsonValue McpServer::toolSaveCalibration(const JsonValue& args, bool& isError) {
    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    std::string err;
    if (!calData_.saveToFile(path, err)) {
        isError = true;
        return makeToolError(err);
    }
    JsonValue res = JsonValue::makeObject();
    res.set("saved", path);
    res.set("points", calData_.freqHz.size());
    return res;
}

JsonValue McpServer::toolLoadCalibration(const JsonValue& args, bool& isError) {
    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    std::string err;
    if (!calData_.loadFromFile(path, err)) {
        isError = true;
        return makeToolError(err);
    }
    recomputeSweep();

    JsonValue res = JsonValue::makeObject();
    res.set("loaded", path);
    res.set("points", calData_.freqHz.size());
    res.set("ready_1port", calData_.canApply1Port());
    res.set("ready_2port", calData_.canApply2Port());
    return res;
}

JsonValue McpServer::toolMeasureImpedance(const JsonValue& args, bool& isError) {
    if (currentSweep_.empty()) {
        isError = true;
        return makeToolError("No sweep data available. Run 'sweep' or 'import_touchstone' first.");
    }
    ImpedanceMethod method = lastImpMethod_;
    if (const JsonValue* mv = args.find("method"); mv && mv->isString()) {
        if (!parseImpMethod(mv->asString(), method)) {
            isError = true;
            return makeToolError("Invalid impedance method: " + mv->asString());
        }
    }
    if (const JsonValue* zv = args.find("z0_ohm"); zv && zv->isNumber() && zv->asDouble() > 0.0) {
        z0_ = zv->asDouble();
    }
    const int maxPoints = getIntArg(args, "max_points", 21);
    lastImpMethod_ = method;

    auto imp = computeImpedanceSweep(currentSweep_, method, z0_);
    auto srf = findSelfResonantFrequency(imp);

    auto pointToJson = [](const ImpedancePoint& pt) {
        JsonValue o = JsonValue::makeObject();
        o.set("freq_mhz", pt.freqHz / 1e6);
        o.set("mag_z_ohm", pt.magZ);
        o.set("phase_deg", pt.phaseDeg);
        o.set("rs_ohm", pt.rs);
        o.set("xs_ohm", pt.xs);
        o.set("ls_uh", pt.ls * 1e6);
        o.set("cs_pf", pt.cs * 1e12);
        o.set("rp_ohm", pt.rp);
        o.set("xp_ohm", pt.xp);
        o.set("lp_uh", pt.lp * 1e6);
        o.set("cp_pf", pt.cp * 1e12);
        o.set("q", pt.q);
        o.set("d", pt.d);
        return o;
    };

    JsonValue res = JsonValue::makeObject();
    res.set("z0_ohm", z0_);
    res.set("total_points", imp.size());
    if (srf.has_value()) {
        res.set("srf_mhz", *srf / 1e6);
    } else {
        res.set("srf_mhz", JsonValue(nullptr));
    }

    size_t queryIdx = imp.size() / 2;
    if (const JsonValue* qf = args.find("query_freq_mhz"); qf && qf->isNumber()) {
        queryIdx = findNearestFreqIndex(currentSweep_.freqHz, qf->asDouble());
    }
    res.set("query_point", pointToJson(imp[queryIdx]));

    JsonValue pts = JsonValue::makeArray();
    for (size_t i : sampleIndices(imp.size(), maxPoints)) {
        pts.push(pointToJson(imp[i]));
    }
    res.set("samples", std::move(pts));
    return res;
}

JsonValue McpServer::toolComputeTdr(const JsonValue& args, bool& isError) {
    if (currentSweep_.size() < 4) {
        isError = true;
        return makeToolError("Need at least 4 sweep points for TDR.");
    }
    double vf = std::clamp(getDoubleArg(args, "velocity_factor", gateCfg_.velocityFactor), 0.05, 1.0);
    std::string winStr = getStringArg(args, "window", "hann");
    WindowType win = WindowType::Hann;
    if (!parseWindowType(winStr, win)) {
        isError = true;
        return makeToolError("Invalid TDR window: " + winStr);
    }
    std::string chStr = toLowerCopy(getStringArg(args, "channel", "s11"));
    if (chStr != "s11" && chStr != "s21") {
        isError = true;
        return makeToolError("Invalid channel: " + chStr);
    }
    bool ungated = getBoolArg(args, "ungated", false);
    int maxPoints = getIntArg(args, "max_points", 31);
    const bool isTx = (chStr == "s21");

    const auto& src = isTx
        ? (ungated && currentSweep_.s21Cal.size() == currentSweep_.size() ? currentSweep_.s21Cal : currentSweep_.s21)
        : (ungated && currentSweep_.s11Cal.size() == currentSweep_.size() ? currentSweep_.s11Cal : currentSweep_.s11);

    TdrResult tdr = computeTdr(currentSweep_.freqHz, src, vf, win, isTx);
    if (tdr.distanceM.empty()) {
        isError = true;
        return makeToolError("TDR computation produced no samples.");
    }

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chStr);
    res.set("window", winStr);
    res.set("velocity_factor", vf);
    res.set("ungated", ungated);
    res.set("impulse_peak_distance_m", tdr.peakDistanceM);
    res.set("impulse_peak_value", tdr.peakValue);
    res.set("bandpass_peak_distance_m", tdr.bandpassPeakDistanceM);
    res.set("bandpass_peak_time_ns", tdr.bandpassPeakTimeNs);
    res.set("bandpass_peak_value", tdr.bandpassPeakValue);

    JsonValue pts = JsonValue::makeArray();
    for (size_t i : sampleIndices(tdr.distanceM.size(), maxPoints)) {
        JsonValue row = JsonValue::makeObject();
        row.set("time_ns", tdr.timeNs[i]);
        row.set("distance_m", tdr.distanceM[i]);
        row.set("impulse", tdr.impulse[i]);
        row.set("step", tdr.step[i]);
        row.set("bandpass_mag", tdr.bandpassMag[i]);
        pts.push(std::move(row));
    }
    res.set("samples", std::move(pts));
    return res;
}

JsonValue McpServer::toolConfigureTimeGate(const JsonValue& args, bool& isError) {
    if (const JsonValue* v = args.find("enabled"); v && v->isBool()) {
        gateCfg_.enabled = v->asBool();
    }
    if (const JsonValue* v = args.find("mode"); v && v->isString()) {
        std::string m = toLowerCopy(v->asString());
        if (m == "bandpass") gateCfg_.mode = GateMode::Bandpass;
        else if (m == "notch") gateCfg_.mode = GateMode::Notch;
        else { isError = true; return makeToolError("Invalid gate mode: " + m); }
    }
    if (const JsonValue* v = args.find("shape"); v && v->isString()) {
        std::string s = toLowerCopy(v->asString());
        if (s == "minimum" || s == "min") gateCfg_.shape = GateShape::Minimum;
        else if (s == "normal") gateCfg_.shape = GateShape::Normal;
        else if (s == "wide") gateCfg_.shape = GateShape::Wide;
        else if (s == "maximum" || s == "max") gateCfg_.shape = GateShape::Maximum;
        else { isError = true; return makeToolError("Invalid gate shape: " + s); }
    }
    if (const JsonValue* v = args.find("target"); v && v->isString()) {
        std::string t = toLowerCopy(v->asString());
        if (t == "s11") gateCfg_.target = GateTarget::S11;
        else if (t == "s21") gateCfg_.target = GateTarget::S21;
        else if (t == "both") gateCfg_.target = GateTarget::Both;
        else { isError = true; return makeToolError("Invalid gate target: " + t); }
    }
    if (const JsonValue* v = args.find("unit"); v && v->isString()) {
        std::string u = toLowerCopy(v->asString());
        if (u == "distance_m") gateCfg_.unit = GateUnit::DistanceM;
        else if (u == "time_ns") gateCfg_.unit = GateUnit::TimeNs;
        else { isError = true; return makeToolError("Invalid gate unit: " + u); }
    }
    if (const JsonValue* v = args.find("start_value"); v && v->isNumber()) {
        gateCfg_.startValue = v->asDouble();
    }
    if (const JsonValue* v = args.find("stop_value"); v && v->isNumber()) {
        gateCfg_.stopValue = v->asDouble();
    }
    if (const JsonValue* v = args.find("velocity_factor"); v && v->isNumber()) {
        gateCfg_.velocityFactor = std::clamp(v->asDouble(), 0.05, 1.0);
    }
    if (const JsonValue* v = args.find("edge_renormalize"); v && v->isBool()) {
        gateCfg_.edgeRenormalize = v->asBool();
    }

    if (gateCfg_.enabled && gateCfg_.stopValue <= gateCfg_.startValue) {
        isError = true;
        return makeToolError("Time gate stop_value must be greater than start_value.");
    }

    recomputeSweep();

    JsonValue res = JsonValue::makeObject();
    res.set("enabled", gateCfg_.enabled);
    res.set("description", describeTimeGate(gateCfg_));
    res.set("sweep_points", currentSweep_.size());
    return res;
}

JsonValue McpServer::toolImportTouchstone(const JsonValue& args, bool& isError) {
    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    SweepData loaded;
    double importedZ0 = 0.0;
    std::string err;
    if (!importTouchstone(path, loaded, err, &importedZ0)) {
        isError = true;
        return makeToolError(err);
    }
    if (importedZ0 > 0.0) {
        z0_ = importedZ0;
    }
    currentSweep_ = std::move(loaded);
    recomputeSweep();

    JsonValue res = JsonValue::makeObject();
    res.set("imported", path);
    res.set("points", currentSweep_.size());
    res.set("start_mhz", currentSweep_.freqHz.front() / 1e6);
    res.set("stop_mhz", currentSweep_.freqHz.back() / 1e6);
    res.set("z0_ohm", z0_);
    res.set("skip_calibration", currentSweep_.skipCalibration);
    return res;
}

JsonValue McpServer::toolExportTouchstone(const JsonValue& args, bool& isError) {
    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    std::string fmt = toLowerCopy(getStringArg(args, "format"));
    if (fmt.empty()) {
        fmt = (toLowerCopy(path).find(".s1p") != std::string::npos) ? "s1p" : "s2p";
    }
    if (fmt != "s1p" && fmt != "s2p") {
        isError = true;
        return makeToolError("Invalid Touchstone format: " + fmt);
    }
    std::string err;
    std::string gateNote = gateCfg_.enabled ? describeTimeGate(gateCfg_) : "";
    bool ok = (fmt == "s1p")
        ? exportTouchstoneS1P(path, currentSweep_, z0_, err, gateNote)
        : exportTouchstoneS2P(path, currentSweep_, z0_, err, gateNote);
    if (!ok) {
        isError = true;
        return makeToolError(err);
    }
    JsonValue res = JsonValue::makeObject();
    res.set("exported", path);
    res.set("format", fmt);
    res.set("points", currentSweep_.size());
    return res;
}

JsonValue McpServer::toolExportCsv(const JsonValue& args, bool& isError) {
    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    ImpedanceMethod method = lastImpMethod_;
    if (const JsonValue* mv = args.find("impedance_method"); mv && mv->isString()) {
        if (!parseImpMethod(mv->asString(), method)) {
            isError = true;
            return makeToolError("Invalid impedance_method: " + mv->asString());
        }
    }
    auto imp = computeImpedanceSweep(currentSweep_, method, z0_);
    std::string err;
    std::string gateNote = gateCfg_.enabled ? describeTimeGate(gateCfg_) : "";
    if (!exportCsv(path, currentSweep_, imp, err, gateNote)) {
        isError = true;
        return makeToolError(err);
    }
    JsonValue res = JsonValue::makeObject();
    res.set("exported", path);
    res.set("points", currentSweep_.size());
    return res;
}

}  // namespace vna
