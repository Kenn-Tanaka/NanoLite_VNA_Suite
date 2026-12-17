#include "mcp_server.hpp"
#include "app_version.hpp"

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

JsonValue propChannelDef() {
    return propDef("integer", "Optional VNA channel number (1..4). Omit to operate on the active channel.");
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

const char* sweepSpacingToStr(SweepSpacing spacing) {
    return (spacing == SweepSpacing::Log) ? "log" : "linear";
}

bool tryParseSweepSpacingArg(const JsonValue& args, SweepSpacing& inOutSpacing, std::string& outErr) {
    const JsonValue* v = args.find("spacing");
    if (v == nullptr || v->isNull()) {
        return true;
    }
    if (!v->isString()) {
        outErr = "Invalid 'spacing' (expected 'linear' or 'log').";
        return false;
    }
    const std::string s = toLowerCopy(v->asString());
    if (s == "linear" || s == "lin") {
        inOutSpacing = SweepSpacing::Linear;
        return true;
    }
    if (s == "log" || s == "pseudo_log" || s == "logarithmic") {
        inOutSpacing = SweepSpacing::Log;
        return true;
    }
    outErr = "Invalid 'spacing': " + v->asString() + " (expected 'linear' or 'log').";
    return false;
}

bool tryParseChannelString(const std::string& raw, int& outZeroBased) {
    std::string k = toLowerCopy(raw);
    if (k.rfind("ch", 0) == 0) {
        k = k.substr(2);
    }
    if (k.size() == 1 && k[0] >= '1' && k[0] < ('1' + kMaxChannels)) {
        outZeroBased = static_cast<int>(k[0] - '1');
        return true;
    }
    return false;
}

bool tryParseChannelJsonValue(const JsonValue& v, int& outZeroBased) {
    if (v.isNumber()) {
        double d = v.asDouble(-1.0);
        int iv = static_cast<int>(std::llround(d));
        if (std::abs(d - static_cast<double>(iv)) < 1e-9 && iv >= 1 && iv <= kMaxChannels) {
            outZeroBased = iv - 1;
            return true;
        }
        return false;
    }
    if (v.isString()) {
        return tryParseChannelString(v.asString(), outZeroBased);
    }
    return false;
}

std::string resolveSParamArg(const JsonValue& args) {
    if (const JsonValue* sp = args.find("s_param"); sp && sp->isString()) {
        return toLowerCopy(sp->asString());
    }
    if (const JsonValue* ch = args.find("channel"); ch && ch->isString()) {
        int dummy = 0;
        if (!tryParseChannelString(ch->asString(), dummy)) {
            return toLowerCopy(ch->asString());
        }
    }
    return "s11";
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

McpServer::McpServer() {
    for (int i = 0; i < kMaxChannels; ++i) {
        channels_[i].resetToDefault(101, i == 0);
    }
}

McpServer::~McpServer() {
    disconnectDevice();
}

void McpServer::disconnectDevice() {
    if (device_.isConnected()) {
        device_.disconnect();
    }
    hardwareIfbwHz_ = 0;
    hardwareIfbwInitialized_ = false;
}

bool McpServer::resolveChannelArg(
    const JsonValue& args,
    int& outIdx,
    std::string& outErr,
    bool allowStringSParamOnChannelKey) const {
    if (const JsonValue* vc = args.find("vna_channel"); vc != nullptr && !vc->isNull()) {
        if (!tryParseChannelJsonValue(*vc, outIdx)) {
            outErr = "Invalid 'vna_channel' (expected integer 1.." + std::to_string(kMaxChannels) + ").";
            return false;
        }
        return true;
    }
    if (const JsonValue* ch = args.find("channel"); ch != nullptr && !ch->isNull()) {
        if (allowStringSParamOnChannelKey && ch->isString()) {
            int parsed = 0;
            if (tryParseChannelString(ch->asString(), parsed)) {
                outIdx = parsed;
                return true;
            }
            // String like "s11"/"s21" (or invalid s_param handled by caller) -> use active VNA channel
            outIdx = activeChannel_;
            return true;
        }
        if (!tryParseChannelJsonValue(*ch, outIdx)) {
            outErr = "Invalid 'channel' (expected integer 1.." + std::to_string(kMaxChannels) + ").";
            return false;
        }
        return true;
    }
    outIdx = activeChannel_;
    return true;
}

JsonValue McpServer::buildChannelsOverviewJson() const {
    JsonValue arr = JsonValue::makeArray();
    for (int i = 0; i < kMaxChannels; ++i) {
        const auto& c = channels_[i];
        JsonValue o = JsonValue::makeObject();
        o.set("channel", i + 1);
        o.set("name", channelShortName(i));
        o.set("active", i == activeChannel_);
        o.set("sweep_enabled", c.sweepEnabled);
        o.set("configured_start_mhz", c.startMHz);
        o.set("configured_stop_mhz", c.stopMHz);
        o.set("configured_points", c.points);
        o.set("averages", c.averages);
        o.set("ifbw_hz", c.ifbwHz);
        o.set("sweep_spacing", sweepSpacingToStr(c.sweepSpacing));
        o.set("z0_ohm", c.z0Ohm);
        o.set("sweep_points", c.currentSweep.size());
        if (!c.currentSweep.empty()) {
            o.set("sweep_start_mhz", c.currentSweep.freqHz.front() / 1e6);
            o.set("sweep_stop_mhz", c.currentSweep.freqHz.back() / 1e6);
        }
        o.set("cal_enabled", c.calData.enabled);
        o.set("ready_1port", c.calData.canApply1Port());
        o.set("ready_2port", c.calData.canApply2Port());
        o.set("ready_trl", c.calData.canApplyTrl());
        o.set("cal_kit_name", c.calData.calKit.name);
        o.set("time_gate_enabled", c.gateCfg.enabled);
        arr.push(std::move(o));
    }
    return arr;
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
        info.set("version", kAppVersion);

        JsonValue res = JsonValue::makeObject();
        res.set("protocolVersion", chosenProto);
        res.set("capabilities", std::move(caps));
        res.set("serverInfo", std::move(info));
        res.set("instructions",
                "Controls NanoVNA V2, LiteVNA, and NanoVNA-H/H4 hardware across 4 independent VNA channels (Ch1..Ch4) "
                "for S-parameter sweeps, IFBW control, Keysight/NanoVNA-Saver Cal Kit & Data-Based SOLT calibration, "
                "TRL/Multiline TRL de-embedding, LCR/SRF impedance analysis, TDR, Time Domain Gating, and Touchstone/CSV I/O.");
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

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        list.push(makeToolDef("get_status", "Return connection status, firmware info, active channel, per-channel IFBW/calibration/time-gate config, and overview of all 4 channels.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propDef("integer", "Target VNA channel number (1..4). Defaults to active channel."));
        p.set("select", propDef("boolean", "If true, make 'channel' the active channel (defaults to true when copy_from and reset are omitted)."));
        p.set("sweep_enabled", propDef("boolean", "Enable/disable inclusion of 'channel' in multi-channel sweep rotation."));
        p.set("spacing", propEnum("string", "Sweep frequency spacing ('linear' or 'log' for pseudo-logarithmic sub-band sweep).", {"linear", "log"}));
        p.set("copy_from", propDef("integer", "Optional source channel (1..4) to copy sweep/gate settings (and optionally calibration/data) from."));
        p.set("include_calibration", propDef("boolean", "When copy_from is set, also copy SOLT/CalKit/TRL calibration (default true)."));
        p.set("include_measurement", propDef("boolean", "When copy_from is set, also copy measured sweep and reference data (default false)."));
        p.set("reset", propDef("boolean", "If true, reset 'channel' to default uncalibrated state."));
        list.push(makeToolDef("configure_channel", "Select active VNA channel (1..4), copy settings/calibration between channels, reset a channel, or query all 4 channels.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("ifbw_hz", propDef("integer", "IF bandwidth in Hz (e.g. 4000, 2000, 1000, 400, 200, 100, 50). Use 0 for Auto (device default)."));
        list.push(makeToolDef("set_ifbw", "Set hardware IFBW (LiteVNA/V2 register 0x40; NanoVNA-H v1.x bandwidth command) and store it on the target channel.", std::move(p), {"ifbw_hz"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("start_mhz", propDef("number", "Start frequency in MHz (e.g. 1.0)."));
        p.set("stop_mhz", propDef("number", "Stop frequency in MHz (e.g. 150.0, up to 6300+ on LiteVNA)."));
        p.set("points", propDef("integer", "Number of frequency points (2..4001, default 101)."));
        p.set("averages", propDef("integer", "Software/per-point averages (1..100, default 1)."));
        p.set("ifbw_hz", propDef("integer", "Optional IFBW in Hz (0 = Auto) applied before sweeping."));
        p.set("spacing", propEnum("string", "Optional sweep spacing ('linear' or 'log' for pseudo-logarithmic sub-band sweep; defaults to channel setting).", {"linear", "log"}));
        p.set("z0_ohm", propDef("number", "Optional reference impedance Z0 in Ohms (default 50)."));
        p.set("max_samples", propDef("integer", "Max uniformly sampled data rows in response (default 21). Use get_trace/export for full resolution."));
        list.push(makeToolDef("sweep", "Execute an S11/S21 VNA sweep on the target channel, apply its calibration and time-domain gate, and return summary plus sampled points.", std::move(p), {"start_mhz", "stop_mhz"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("vna_channel", propChannelDef());
        p.set("s_param", propEnum("string", "S-parameter trace ('s11' or 's21').", {"s11", "s21"}));
        p.set("channel", propDef("string", "Backward-compatible S-parameter ('s11'/'s21') or VNA channel ('1'..'4')."));
        p.set("format", propEnum("string", "Trace format.", {"log_mag", "linear_mag", "phase_deg", "unwrapped_phase_deg", "vswr", "return_loss", "group_delay_ns"}));
        p.set("ungated", propDef("boolean", "If true, read calibrated ungated trace instead of gated trace (default false)."));
        p.set("query_freq_mhz", propDef("number", "Optional frequency in MHz to look up the nearest point."));
        p.set("max_points", propDef("integer", "Max sampled points to return (default 51)."));
        list.push(makeToolDef("get_trace", "Compute formatted S11/S21 trace values (LogMag, VSWR, Phase, Group Delay, etc.) from the target channel's sweep data.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("standard", propEnum("string", "Calibration standard to capture.", {"open", "short", "load", "isolation", "thru"}));
        p.set("start_mhz", propDef("number", "Optional start frequency MHz (defaults to target channel sweep settings)."));
        p.set("stop_mhz", propDef("number", "Optional stop frequency MHz."));
        p.set("points", propDef("integer", "Optional sweep points (2..4001)."));
        p.set("averages", propDef("integer", "Optional averages (1..100)."));
        p.set("ifbw_hz", propDef("integer", "Optional IFBW in Hz."));
        p.set("spacing", propEnum("string", "Optional sweep spacing ('linear' or 'log'; defaults to channel setting).", {"linear", "log"}));
        list.push(makeToolDef("capture_calibration", "Sweep and store a SOLT calibration standard ('open','short','load','isolation','thru') on the target channel.", std::move(p), {"standard"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("enabled", propDef("boolean", "Enable/disable SOLT calibration application."));
        p.set("port_extension_ps", propDef("number", "Electrical port extension in picoseconds."));
        p.set("z0_ohm", propDef("number", "Reference impedance Z0 in Ohms (> 0)."));
        p.set("reset", propDef("boolean", "If true, clear all stored calibration standards on the target channel."));
        list.push(makeToolDef("configure_calibration", "Configure calibration enable flag, port extension (ps), reference Z0, or reset calibration on the target channel.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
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
        list.push(makeToolDef("configure_cal_kit", "Load/save Keysight/NanoVNA-Saver calibration kit definitions (.calkit.json), select presets (85031B, 85032F, 85033E), edit polynomial/offset parameters, or register Touchstone/measured Data-Based standards on the target channel.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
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
        list.push(makeToolDef("configure_trl", "Configure, capture/import standards, solve 8-term TRL / Multiline TRL / TRM error boxes, and perform 1-Port, Symmetric 2-Port, or Forward+Reverse Full 2-Port de-embedding on the target channel.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("path", propDef("string", "Output .cal file path."));
        list.push(makeToolDef("save_calibration", "Save the target channel's SOLT/CalKit/TRL calibration data to a .cal file.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("path", propDef("string", "Input .cal file path."));
        list.push(makeToolDef("load_calibration", "Load SOLT/CalKit/TRL calibration data from a .cal file into the target channel and re-apply to its sweep.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("method", propEnum("string", "Impedance extraction topology.", {"s11_reflection", "s21_series_thru", "s21_shunt_thru"}));
        p.set("z0_ohm", propDef("number", "Optional reference impedance Z0 in Ohms."));
        p.set("query_freq_mhz", propDef("number", "Optional frequency in MHz for detailed LCR readout at nearest point."));
        p.set("max_points", propDef("integer", "Max sampled impedance points (default 21)."));
        list.push(makeToolDef("measure_impedance", "Compute |Z|, Rs/Xs, Ls/Cs, Rp/Xp, Lp/Cp, Q, D, and auto-detect Self-Resonant Frequency (SRF) on the target channel.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("vna_channel", propChannelDef());
        p.set("s_param", propEnum("string", "TDR source S-parameter ('s11' or 's21').", {"s11", "s21"}));
        p.set("channel", propDef("string", "Backward-compatible TDR S-parameter ('s11'/'s21') or VNA channel ('1'..'4')."));
        p.set("velocity_factor", propDef("number", "Cable velocity factor (0.05..1.0, default 0.66)."));
        p.set("window", propEnum("string", "FFT window function.", {"hann", "rectangular", "blackman"}));
        p.set("ungated", propDef("boolean", "Use ungated calibrated data instead of gated data (default false)."));
        p.set("max_points", propDef("integer", "Max sampled TDR points around range (default 31)."));
        list.push(makeToolDef("compute_tdr", "Compute Time Domain Reflectometry (impulse, step, bandpass envelope) and peak distance/time on the target channel.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("enabled", propDef("boolean", "Enable/disable time-domain gating."));
        p.set("mode", propEnum("string", "Gate type.", {"bandpass", "notch"}));
        p.set("shape", propEnum("string", "Kaiser gate window shape.", {"minimum", "normal", "wide", "maximum"}));
        p.set("target", propEnum("string", "S-parameter(s) to gate.", {"s11", "s21", "both"}));
        p.set("unit", propEnum("string", "Gate start/stop unit.", {"distance_m", "time_ns"}));
        p.set("start_value", propDef("number", "Gate start in selected unit."));
        p.set("stop_value", propDef("number", "Gate stop in selected unit."));
        p.set("velocity_factor", propDef("number", "Velocity factor (0.05..1.0)."));
        p.set("edge_renormalize", propDef("boolean", "Compensate band-edge attenuation (default true)."));
        list.push(makeToolDef("configure_time_gate", "Configure and apply Time Domain Gating on the target channel.", std::move(p)));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("path", propDef("string", "Path to .s1p or .s2p Touchstone file."));
        list.push(makeToolDef("import_touchstone", "Import a Touchstone .s1p/.s2p file into the target channel (without double-calibrating) and update its Z0 if specified.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("path", propDef("string", "Output .s1p or .s2p file path."));
        p.set("format", propEnum("string", "Touchstone export format.", {"s1p", "s2p"}));
        list.push(makeToolDef("export_touchstone", "Export the target channel's sweep (with active calibration/time gate applied) to Touchstone .s1p or .s2p.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("channel", propChannelDef());
        p.set("path", propDef("string", "Output .csv file path."));
        p.set("impedance_method", propEnum("string", "Impedance method for LCR columns.", {"s11_reflection", "s21_series_thru", "s21_shunt_thru"}));
        list.push(makeToolDef("export_csv", "Export the target channel's sweep and impedance/LCR columns to a CSV file.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("path", propDef("string", "Output .vnas.json or .vnacal.json file path (compatible with GUI Save/Recall Setup)."));
        p.set("scope", propEnum("string", "What to save: 'full' (all 4 channels settings + calibrations, default), 'calibration_only' (all 4 channels calibrations only), or 'settings_only'.", {"full", "calibration_only", "settings_only"}));
        list.push(makeToolDef("save_state", "Save all 4 VNA channels' setup and/or calibrated state (SOLT/CalKit/TRL/PortExt) to a GUI-compatible .vnas.json / .vnacal.json file.", std::move(p), {"path"}));
    }

    {
        JsonValue p = JsonValue::makeObject();
        p.set("path", propDef("string", "Input .vnas.json or .vnacal.json file path (saved from GUI or MCP)."));
        p.set("mode", propEnum("string", "Load mode: 'auto' (follow file scope, default), 'full', 'calibration_only' (extract calibrations only), or 'settings_only'.", {"auto", "full", "calibration_only", "settings_only"}));
        list.push(makeToolDef("load_state", "Recall all 4 VNA channels' setup and/or calibrated state from a .vnas.json / .vnacal.json file without re-calibrating.", std::move(p), {"path"}));
    }

    return list;
}

JsonValue McpServer::dispatchTool(const std::string& name, const JsonValue& args, bool& isError) {
    isError = false;
    if (name == "list_ports") return toolListPorts();
    if (name == "connect") return toolConnect(args, isError);
    if (name == "disconnect") return toolDisconnect();
    if (name == "get_status") return toolGetStatus(args, isError);
    if (name == "configure_channel") return toolConfigureChannel(args, isError);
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
    if (name == "save_state") return toolSaveState(args, isError);
    if (name == "load_state") return toolLoadState(args, isError);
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

    hardwareIfbwHz_ = 0;
    hardwareIfbwInitialized_ = false;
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
    hardwareIfbwHz_ = 0;
    hardwareIfbwInitialized_ = false;
    JsonValue res = JsonValue::makeObject();
    res.set("disconnected", true);
    res.set("was_connected", wasConnected);
    res.set("port", prevPort);
    return res;
}

JsonValue McpServer::toolGetStatus(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    const auto& ch = channels_[chIdx];

    JsonValue res = JsonValue::makeObject();
    res.set("app_version", kAppVersionDisplay);
    res.set("connected", device_.isConnected());
    if (device_.isConnected()) {
        res.set("port", device_.portName());
        res.set("summary", device_.deviceInfo().summaryString());
        res.set("max_segment_points", device_.deviceInfo().maxSegmentPoints);
    }
    res.set("active_channel", activeChannel_ + 1);
    res.set("channel", chIdx + 1);
    res.set("ifbw_hz", ch.ifbwHz);
    res.set("sweep_spacing", sweepSpacingToStr(ch.sweepSpacing));
    res.set("z0_ohm", ch.z0Ohm);
    res.set("sweep_points", ch.currentSweep.size());
    if (!ch.currentSweep.empty()) {
        res.set("sweep_start_mhz", ch.currentSweep.freqHz.front() / 1e6);
        res.set("sweep_stop_mhz", ch.currentSweep.freqHz.back() / 1e6);
        res.set("sweep_skip_calibration", ch.currentSweep.skipCalibration);
    }
    JsonValue cal = JsonValue::makeObject();
    cal.set("enabled", ch.calData.enabled);
    cal.set("open", ch.calData.hasOpen);
    cal.set("short", ch.calData.hasShort);
    cal.set("load", ch.calData.hasLoad);
    cal.set("isolation", ch.calData.hasIso);
    cal.set("thru", ch.calData.hasThru);
    cal.set("port_extension_ps", ch.calData.portExtensionPs);
    cal.set("ready_1port", ch.calData.canApply1Port());
    cal.set("ready_2port", ch.calData.canApply2Port());
    cal.set("cal_kit_name", ch.calData.calKit.name);
    cal.set("cal_kit_gender", connectorSexToString(ch.calData.calKit.selectedGender));
    cal.set("enhanced_response", ch.calData.calKit.enhancedResponse);
    cal.set("cal_kit_all_ideal", ch.calData.calKit.isAllIdeal());
    res.set("calibration", std::move(cal));

    JsonValue trlObj = JsonValue::makeObject();
    trlObj.set("enabled", ch.calData.trl.enabled);
    trlObj.set("solved", ch.calData.trl.solved);
    trlObj.set("ready", ch.calData.canApplyTrl());
    trlObj.set("tier_mode", ch.calData.trl.tierMode == TrlTierMode::Tier1Direct ? "tier1_direct" : "tier2_after_solt");
    trlObj.set("lines_count", ch.calData.trl.lines.size());
    trlObj.set("status_summary", ch.calData.trl.statusSummary);
    res.set("trl", std::move(trlObj));

    JsonValue gate = JsonValue::makeObject();
    gate.set("enabled", ch.gateCfg.enabled);
    gate.set("description", describeTimeGate(ch.gateCfg));
    res.set("time_gate", std::move(gate));
    res.set("channels", buildChannelsOverviewJson());
    return res;
}

JsonValue McpServer::toolConfigureChannel(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    const bool hasExplicitChannel = (args.find("channel") != nullptr) || (args.find("vna_channel") != nullptr);
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }

    const bool hasCopyFrom = (args.find("copy_from") != nullptr && !args.find("copy_from")->isNull());
    const bool doReset = getBoolArg(args, "reset", false);

    if (doReset) {
        channels_[chIdx].resetToDefault(101, chIdx == 0);
    }

    if (hasCopyFrom) {
        int srcIdx = 0;
        if (!tryParseChannelJsonValue(*args.find("copy_from"), srcIdx)) {
            isError = true;
            return makeToolError("Invalid 'copy_from' (expected integer 1.." + std::to_string(kMaxChannels) + ").");
        }
        if (srcIdx != chIdx) {
            const bool incCal = getBoolArg(args, "include_calibration", true);
            const bool incMeas = getBoolArg(args, "include_measurement", false);
            const bool keepSweepEn = channels_[chIdx].sweepEnabled;
            channels_[chIdx].copyFrom(channels_[srcIdx], incCal, incMeas);
            channels_[chIdx].sweepEnabled = keepSweepEn;
        }
    }

    if (const JsonValue* se = args.find("sweep_enabled"); se && se->isBool()) {
        channels_[chIdx].sweepEnabled = se->asBool();
    }
    std::string spacingErr;
    if (!tryParseSweepSpacingArg(args, channels_[chIdx].sweepSpacing, spacingErr)) {
        isError = true;
        return makeToolError(spacingErr);
    }

    bool doSelect = false;
    if (const JsonValue* sv = args.find("select"); sv && sv->isBool()) {
        doSelect = sv->asBool();
    } else if (hasExplicitChannel && !hasCopyFrom && !doReset &&
               args.find("sweep_enabled") == nullptr && args.find("spacing") == nullptr) {
        doSelect = true;
    }
    if (doSelect) {
        activeChannel_ = chIdx;
    }

    JsonValue res = JsonValue::makeObject();
    res.set("active_channel", activeChannel_ + 1);
    res.set("channel", chIdx + 1);
    res.set("channels", buildChannelsOverviewJson());
    return res;
}

JsonValue McpServer::toolSetIfbw(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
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
    int clamped = std::max(0, ifbwHz);
    channels_[chIdx].ifbwHz = clamped;
    hardwareIfbwHz_ = clamped;
    hardwareIfbwInitialized_ = true;

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("ifbw_hz", clamped);
    if (device_.deviceInfo().protocol == VnaProtocol::V2Binary) {
        res.set("v2_reg40", static_cast<int>(clamped > 0 ? ifbwHzToV2Reg40(clamped) : device_.deviceInfo().initialIfbwReg40));
    }
    return res;
}

JsonValue McpServer::toolSweep(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];

    if (!device_.isConnected()) {
        isError = true;
        return makeToolError("Device is not connected.");
    }
    double startMHz = getDoubleArg(args, "start_mhz", ch.startMHz);
    double stopMHz = getDoubleArg(args, "stop_mhz", ch.stopMHz);
    int points = getIntArg(args, "points", ch.points);
    int averages = getIntArg(args, "averages", ch.averages);
    int maxSamples = getIntArg(args, "max_samples", 21);
    SweepSpacing spacing = ch.sweepSpacing;
    std::string spacingErr;
    if (!tryParseSweepSpacingArg(args, spacing, spacingErr)) {
        isError = true;
        return makeToolError(spacingErr);
    }

    if (startMHz <= 0.0 || stopMHz <= startMHz || points < 2 || points > 4001 || averages < 1 || averages > 100) {
        isError = true;
        return makeToolError("Invalid sweep parameters (require 0 < start_mhz < stop_mhz, 2 <= points <= 4001, 1 <= averages <= 100).");
    }

    if (const JsonValue* z0v = args.find("z0_ohm"); z0v && z0v->isNumber() && z0v->asDouble() > 0.0) {
        ch.z0Ohm = z0v->asDouble();
    }
    bool explicitIfbw = false;
    if (const JsonValue* bwf = args.find("ifbw_hz"); bwf && bwf->isNumber()) {
        ch.ifbwHz = std::max(0, static_cast<int>(bwf->asInt(0)));
        explicitIfbw = true;
    }

    std::string err;
    if (explicitIfbw || !hardwareIfbwInitialized_ || hardwareIfbwHz_ != ch.ifbwHz) {
        if (!device_.setIfbwHz(ch.ifbwHz, err)) {
            isError = true;
            return makeToolError(err);
        }
        hardwareIfbwHz_ = ch.ifbwHz;
        hardwareIfbwInitialized_ = true;
    }

    SweepData raw;
    if (!device_.sweep(startMHz * 1e6, stopMHz * 1e6, points, averages, raw, err, nullptr, nullptr, spacing)) {
        isError = true;
        return makeToolError(err);
    }
    device_.exitUsbDataMode();

    ch.startMHz = startMHz;
    ch.stopMHz = stopMHz;
    ch.points = points;
    ch.averages = averages;
    ch.sweepSpacing = spacing;
    ch.currentSweep = std::move(raw);
    ch.recompute();

    auto s11Db = computeVnaTrace(ch.currentSweep.freqHz, ch.currentSweep.s11, VnaFormat::LogMag);
    auto s11Deg = computeVnaTrace(ch.currentSweep.freqHz, ch.currentSweep.s11, VnaFormat::PhaseDeg);
    auto vswr = computeVnaTrace(ch.currentSweep.freqHz, ch.currentSweep.s11, VnaFormat::VSWR);
    auto s21Db = computeVnaTrace(ch.currentSweep.freqHz, ch.currentSweep.s21, VnaFormat::LogMag);
    auto s21Deg = computeVnaTrace(ch.currentSweep.freqHz, ch.currentSweep.s21, VnaFormat::PhaseDeg);

    size_t minS11Idx = 0;
    size_t maxS21Idx = 0;
    for (size_t i = 1; i < ch.currentSweep.size(); ++i) {
        if (s11Db[i] < s11Db[minS11Idx]) minS11Idx = i;
        if (s21Db[i] > s21Db[maxS21Idx]) maxS21Idx = i;
    }

    JsonValue summary = JsonValue::makeObject();
    summary.set("s11_min_db", s11Db[minS11Idx]);
    summary.set("s11_min_freq_mhz", ch.currentSweep.freqHz[minS11Idx] / 1e6);
    summary.set("s11_vswr_min", vswr[minS11Idx]);
    summary.set("s21_max_db", s21Db[maxS21Idx]);
    summary.set("s21_max_freq_mhz", ch.currentSweep.freqHz[maxS21Idx] / 1e6);
    summary.set("cal_1port_applied", ch.calData.enabled && ch.calData.canApply1Port());
    summary.set("cal_2port_applied", ch.calData.enabled && ch.calData.canApply2Port());
    summary.set("trl_applied", ch.calData.enabled && ch.calData.canApplyTrl());
    summary.set("cal_kit_name", ch.calData.calKit.name);
    summary.set("time_gate_enabled", ch.gateCfg.enabled);

    JsonValue samples = JsonValue::makeArray();
    for (size_t i : sampleIndices(ch.currentSweep.size(), maxSamples)) {
        JsonValue pt = JsonValue::makeObject();
        pt.set("index", i);
        pt.set("freq_mhz", ch.currentSweep.freqHz[i] / 1e6);
        pt.set("s11_db", s11Db[i]);
        pt.set("s11_deg", s11Deg[i]);
        pt.set("vswr", vswr[i]);
        pt.set("s21_db", s21Db[i]);
        pt.set("s21_deg", s21Deg[i]);
        samples.push(std::move(pt));
    }

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("points", ch.currentSweep.size());
    res.set("start_mhz", ch.currentSweep.freqHz.front() / 1e6);
    res.set("stop_mhz", ch.currentSweep.freqHz.back() / 1e6);
    res.set("ifbw_hz", ch.ifbwHz);
    res.set("sweep_spacing", sweepSpacingToStr(ch.sweepSpacing));
    res.set("summary", std::move(summary));
    res.set("samples", std::move(samples));
    return res;
}

JsonValue McpServer::toolGetTrace(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr, true)) {
        isError = true;
        return makeToolError(chErr);
    }
    const auto& ch = channels_[chIdx];

    if (ch.currentSweep.empty()) {
        isError = true;
        return makeToolError("No sweep data available on " + channelShortName(chIdx) + ". Run 'sweep' or 'import_touchstone' first.");
    }
    const std::string chStr = resolveSParamArg(args);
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
        ? (ungated && ch.currentSweep.s21Cal.size() == ch.currentSweep.size() ? ch.currentSweep.s21Cal : ch.currentSweep.s21)
        : (ungated && ch.currentSweep.s11Cal.size() == ch.currentSweep.size() ? ch.currentSweep.s11Cal : ch.currentSweep.s11);

    auto trace = computeVnaTrace(ch.currentSweep.freqHz, src, fmt);

    JsonValue res = JsonValue::makeObject();
    res.set("vna_channel", chIdx + 1);
    res.set("channel", chStr);
    res.set("format", fmtStr);
    res.set("ungated", ungated);
    res.set("total_points", ch.currentSweep.size());

    if (const JsonValue* qf = args.find("query_freq_mhz"); qf && qf->isNumber()) {
        size_t idx = findNearestFreqIndex(ch.currentSweep.freqHz, qf->asDouble());
        JsonValue q = JsonValue::makeObject();
        q.set("index", idx);
        q.set("freq_mhz", ch.currentSweep.freqHz[idx] / 1e6);
        q.set("value", trace[idx]);
        res.set("query", std::move(q));
    }

    JsonValue pts = JsonValue::makeArray();
    for (size_t i : sampleIndices(ch.currentSweep.size(), maxPoints)) {
        JsonValue row = JsonValue::makeObject();
        row.set("freq_mhz", ch.currentSweep.freqHz[i] / 1e6);
        row.set("value", trace[i]);
        pts.push(std::move(row));
    }
    res.set("points", std::move(pts));
    return res;
}

JsonValue McpServer::toolCaptureCalibration(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];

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

    double startMHz = getDoubleArg(args, "start_mhz", ch.startMHz);
    double stopMHz = getDoubleArg(args, "stop_mhz", ch.stopMHz);
    int points = getIntArg(args, "points", ch.points);
    int averages = getIntArg(args, "averages", ch.averages);
    SweepSpacing spacing = ch.sweepSpacing;
    std::string spacingErr;
    if (!tryParseSweepSpacingArg(args, spacing, spacingErr)) {
        isError = true;
        return makeToolError(spacingErr);
    }
    if (startMHz <= 0.0 || stopMHz <= startMHz || points < 2 || points > 4001 || averages < 1 || averages > 100) {
        isError = true;
        return makeToolError("Invalid sweep parameters for calibration capture.");
    }

    bool explicitIfbw = false;
    if (const JsonValue* bwf = args.find("ifbw_hz"); bwf && bwf->isNumber()) {
        ch.ifbwHz = std::max(0, static_cast<int>(bwf->asInt(0)));
        explicitIfbw = true;
    }

    std::string err;
    if (explicitIfbw || !hardwareIfbwInitialized_ || hardwareIfbwHz_ != ch.ifbwHz) {
        if (!device_.setIfbwHz(ch.ifbwHz, err)) {
            isError = true;
            return makeToolError(err);
        }
        hardwareIfbwHz_ = ch.ifbwHz;
        hardwareIfbwInitialized_ = true;
    }

    SweepData sw;
    if (!device_.sweep(startMHz * 1e6, stopMHz * 1e6, points, averages, sw, err, nullptr, nullptr, spacing)) {
        isError = true;
        return makeToolError(err);
    }
    device_.exitUsbDataMode();

    ch.startMHz = startMHz;
    ch.stopMHz = stopMHz;
    ch.points = points;
    ch.averages = averages;
    ch.sweepSpacing = spacing;
    ch.calData.setStandard(stdChar, sw);
    ch.recompute();

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("captured", stdStr);
    res.set("sweep_spacing", sweepSpacingToStr(ch.sweepSpacing));
    res.set("points", sw.size());
    res.set("ready_1port", ch.calData.canApply1Port());
    res.set("ready_2port", ch.calData.canApply2Port());
    return res;
}

JsonValue McpServer::toolConfigureCalibration(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];

    if (getBoolArg(args, "reset", false)) {
        ch.calData.clear();
    }
    if (const JsonValue* en = args.find("enabled"); en && en->isBool()) {
        ch.calData.enabled = en->asBool();
    }
    if (const JsonValue* ext = args.find("port_extension_ps"); ext && ext->isNumber()) {
        ch.calData.portExtensionPs = ext->asDouble();
    }
    if (const JsonValue* z = args.find("z0_ohm"); z && z->isNumber()) {
        if (z->asDouble() <= 0.0) {
            isError = true;
            return makeToolError("z0_ohm must be positive.");
        }
        ch.z0Ohm = z->asDouble();
    }
    ch.recompute();

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("enabled", ch.calData.enabled);
    res.set("port_extension_ps", ch.calData.portExtensionPs);
    res.set("z0_ohm", ch.z0Ohm);
    res.set("ready_1port", ch.calData.canApply1Port());
    res.set("ready_2port", ch.calData.canApply2Port());
    return res;
}

JsonValue McpServer::toolConfigureCalKit(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];
    std::string err;

    if (const JsonValue* pv = args.find("preset"); pv && pv->isString()) {
        const std::string p = toLowerCopy(pv->asString());
        ConnectorSex sex = ch.calData.calKit.selectedGender;
        if (const JsonValue* gv = args.find("gender"); gv && gv->isString()) {
            sex = connectorSexFromString(gv->asString());
        }
        const ConnectorSex sexedDef = (sex == ConnectorSex::Female) ? ConnectorSex::Female : ConnectorSex::Male;
        if (p == "ideal") {
            ch.calData.calKit = makeIdealCalKit(ch.z0Ohm);
        } else if (p == "85031b" || p == "keysight_85031b") {
            ch.calData.calKit = makeKeysight85031BCalKit();
        } else if (p == "85032f" || p == "keysight_85032f") {
            ch.calData.calKit = makeKeysight85032FCalKit(sexedDef);
        } else if (p == "85033e" || p == "85033d" || p == "keysight_85033e") {
            ch.calData.calKit = makeKeysight85033ECalKit(sexedDef);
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
        ch.calData.calKit = std::move(loaded);
    }

    if (const JsonValue* gv = args.find("gender"); gv && gv->isString()) {
        const ConnectorSex g = connectorSexFromString(gv->asString());
        if (ch.calData.calKit.hasSexedStandards() && g != ConnectorSex::None) {
            ch.calData.calKit.applyGenderSelection(g);
        } else {
            ch.calData.calKit.selectedGender = g;
        }
    }

    if (const JsonValue* er = args.find("enhanced_response"); er && er->isBool()) {
        ch.calData.calKit.enhancedResponse = er->asBool();
    }

    if (const std::string stdName = toLowerCopy(getStringArg(args, "standard")); !stdName.empty()) {
        CalStandardDef* s = nullptr;
        if (stdName == "open") s = &ch.calData.calKit.openStd;
        else if (stdName == "short") s = &ch.calData.calKit.shortStd;
        else if (stdName == "load") s = &ch.calData.calKit.loadStd;
        else if (stdName == "thru") s = &ch.calData.calKit.thruStd;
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
            if (ch.currentSweep.empty()) {
                isError = true;
                return makeToolError("No current sweep available on " + channelShortName(chIdx) + " to register as Data-Based standard.");
            }
            const std::string lbl = s->label.empty() ? (stdName + "_measured") : s->label;
            if (stdName == "thru") {
                s->setFromMeasured2Port(ch.currentSweep.freqHz, ch.currentSweep.s11, ch.currentSweep.s21, ch.currentSweep.s21, ch.currentSweep.s11, ch.z0Ohm, lbl);
            } else {
                s->setFromMeasured1Port(ch.currentSweep.freqHz, ch.currentSweep.s11, ch.z0Ohm, lbl);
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
            (ch.calData.calKit.openStd.source == CalStdSource::DataBased && ch.calData.calKit.openStd.dataFilePath.empty()) ||
            (ch.calData.calKit.shortStd.source == CalStdSource::DataBased && ch.calData.calKit.shortStd.dataFilePath.empty()) ||
            (ch.calData.calKit.loadStd.source == CalStdSource::DataBased && ch.calData.calKit.loadStd.dataFilePath.empty()) ||
            (ch.calData.calKit.thruStd.source == CalStdSource::DataBased && ch.calData.calKit.thruStd.dataFilePath.empty());
        if (!ch.calData.calKit.saveToFile(savePath, err, needInline)) {
            isError = true;
            return makeToolError(err);
        }
    }

    ch.recompute();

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
    res.set("channel", chIdx + 1);
    res.set("name", ch.calData.calKit.name);
    res.set("connector", ch.calData.calKit.connector);
    res.set("gender", connectorSexToString(ch.calData.calKit.selectedGender));
    res.set("enhanced_response", ch.calData.calKit.enhancedResponse);
    res.set("open", summarizeStd(ch.calData.calKit.openStd));
    res.set("short", summarizeStd(ch.calData.calKit.shortStd));
    res.set("load", summarizeStd(ch.calData.calKit.loadStd));
    res.set("thru", summarizeStd(ch.calData.calKit.thruStd));
    return res;
}

JsonValue McpServer::toolConfigureTrl(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];
    auto& trl = ch.calData.trl;
    trl.refZ0Ohm = ch.z0Ohm;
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
                    TwoPortS rs = renormalizeTwoPortS({ts.s11[i], ts.s21[i], ts.s12[i], ts.s22[i]}, ts.refZ0Ohm, ch.z0Ohm);
                    ts.s11[i] = rs.s11; ts.s21[i] = rs.s21; ts.s12[i] = rs.s12; ts.s22[i] = rs.s22;
                }
            } else {
                for (auto& g : ts.s11) g = renormalizeGamma1Port(g, ts.refZ0Ohm, ch.z0Ohm);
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
                if (!hardwareIfbwInitialized_ || hardwareIfbwHz_ != ch.ifbwHz) {
                    if (!device_.setIfbwHz(ch.ifbwHz, err)) {
                        isError = true;
                        return makeToolError(err);
                    }
                    hardwareIfbwHz_ = ch.ifbwHz;
                    hardwareIfbwInitialized_ = true;
                }
                if (!device_.sweep(ch.startMHz * 1e6, ch.stopMHz * 1e6, ch.points, ch.averages, sw, err, nullptr, nullptr, ch.sweepSpacing)) {
                    isError = true;
                    return makeToolError(err);
                }
                device_.exitUsbDataMode();
            } else {
                if (ch.currentSweep.empty()) {
                    isError = true;
                    return makeToolError("No current_sweep available on " + channelShortName(chIdx) + ".");
                }
                sw = ch.currentSweep;
            }

            if (trl.tierMode == TrlTierMode::Tier2AfterSolt) {
                ch.calData.applyTier1Only(sw, ch.z0Ohm);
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
        const std::vector<double>& grid = !ch.currentSweep.empty() ? ch.currentSweep.freqHz : trl.thruFreqHz;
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
        if (!saveTouchstone2PortFull(expFull, trl.full2PortFreqHz, s11, s21, s12, s22, ch.z0Ohm, err)) {
            isError = true;
            return makeToolError(err);
        }
    }

    ch.recompute();

    double minMargin = trl.phaseMarginDeg.empty() ? 0.0 : 90.0;
    for (double m : trl.phaseMarginDeg) {
        minMargin = std::min(minMargin, m);
    }

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("enabled", trl.enabled);
    res.set("solved", trl.solved);
    res.set("ready", ch.calData.canApplyTrl());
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
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    const auto& ch = channels_[chIdx];

    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    std::string err;
    if (!ch.calData.saveToFile(path, err)) {
        isError = true;
        return makeToolError(err);
    }
    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("saved", path);
    res.set("points", ch.calData.freqHz.size());
    return res;
}

JsonValue McpServer::toolLoadCalibration(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];

    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    std::string err;
    if (!ch.calData.loadFromFile(path, err)) {
        isError = true;
        return makeToolError(err);
    }
    ch.recompute();

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("loaded", path);
    res.set("points", ch.calData.freqHz.size());
    res.set("ready_1port", ch.calData.canApply1Port());
    res.set("ready_2port", ch.calData.canApply2Port());
    return res;
}

JsonValue McpServer::toolMeasureImpedance(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];

    if (ch.currentSweep.empty()) {
        isError = true;
        return makeToolError("No sweep data available on " + channelShortName(chIdx) + ". Run 'sweep' or 'import_touchstone' first.");
    }
    ImpedanceMethod method = ch.impMethod;
    if (const JsonValue* mv = args.find("method"); mv && mv->isString()) {
        if (!parseImpMethod(mv->asString(), method)) {
            isError = true;
            return makeToolError("Invalid impedance method: " + mv->asString());
        }
    }
    if (const JsonValue* zv = args.find("z0_ohm"); zv && zv->isNumber() && zv->asDouble() > 0.0) {
        ch.z0Ohm = zv->asDouble();
    }
    const int maxPoints = getIntArg(args, "max_points", 21);
    ch.impMethod = method;

    auto imp = computeImpedanceSweep(ch.currentSweep, method, ch.z0Ohm);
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
    res.set("channel", chIdx + 1);
    res.set("z0_ohm", ch.z0Ohm);
    res.set("total_points", imp.size());
    if (srf.has_value()) {
        res.set("srf_mhz", *srf / 1e6);
    } else {
        res.set("srf_mhz", JsonValue(nullptr));
    }

    size_t queryIdx = imp.size() / 2;
    if (const JsonValue* qf = args.find("query_freq_mhz"); qf && qf->isNumber()) {
        queryIdx = findNearestFreqIndex(ch.currentSweep.freqHz, qf->asDouble());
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
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr, true)) {
        isError = true;
        return makeToolError(chErr);
    }
    const auto& ch = channels_[chIdx];

    if (ch.currentSweep.size() < 4) {
        isError = true;
        return makeToolError("Need at least 4 sweep points for TDR on " + channelShortName(chIdx) + ".");
    }
    double vf = std::clamp(getDoubleArg(args, "velocity_factor", ch.gateCfg.velocityFactor), 0.05, 1.0);
    std::string winStr = getStringArg(args, "window", "hann");
    WindowType win = WindowType::Hann;
    if (!parseWindowType(winStr, win)) {
        isError = true;
        return makeToolError("Invalid TDR window: " + winStr);
    }
    std::string chStr = resolveSParamArg(args);
    if (chStr != "s11" && chStr != "s21") {
        isError = true;
        return makeToolError("Invalid channel: " + chStr);
    }
    bool ungated = getBoolArg(args, "ungated", false);
    int maxPoints = getIntArg(args, "max_points", 31);
    const bool isTx = (chStr == "s21");

    const auto& src = isTx
        ? (ungated && ch.currentSweep.s21Cal.size() == ch.currentSweep.size() ? ch.currentSweep.s21Cal : ch.currentSweep.s21)
        : (ungated && ch.currentSweep.s11Cal.size() == ch.currentSweep.size() ? ch.currentSweep.s11Cal : ch.currentSweep.s11);

    TdrResult tdr = computeTdr(ch.currentSweep.freqHz, src, vf, win, isTx);
    if (tdr.distanceM.empty()) {
        isError = true;
        return makeToolError("TDR computation produced no samples.");
    }

    JsonValue res = JsonValue::makeObject();
    res.set("vna_channel", chIdx + 1);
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
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];

    if (const JsonValue* v = args.find("enabled"); v && v->isBool()) {
        ch.gateCfg.enabled = v->asBool();
    }
    if (const JsonValue* v = args.find("mode"); v && v->isString()) {
        std::string m = toLowerCopy(v->asString());
        if (m == "bandpass") ch.gateCfg.mode = GateMode::Bandpass;
        else if (m == "notch") ch.gateCfg.mode = GateMode::Notch;
        else { isError = true; return makeToolError("Invalid gate mode: " + m); }
    }
    if (const JsonValue* v = args.find("shape"); v && v->isString()) {
        std::string s = toLowerCopy(v->asString());
        if (s == "minimum" || s == "min") ch.gateCfg.shape = GateShape::Minimum;
        else if (s == "normal") ch.gateCfg.shape = GateShape::Normal;
        else if (s == "wide") ch.gateCfg.shape = GateShape::Wide;
        else if (s == "maximum" || s == "max") ch.gateCfg.shape = GateShape::Maximum;
        else { isError = true; return makeToolError("Invalid gate shape: " + s); }
    }
    if (const JsonValue* v = args.find("target"); v && v->isString()) {
        std::string t = toLowerCopy(v->asString());
        if (t == "s11") ch.gateCfg.target = GateTarget::S11;
        else if (t == "s21") ch.gateCfg.target = GateTarget::S21;
        else if (t == "both") ch.gateCfg.target = GateTarget::Both;
        else { isError = true; return makeToolError("Invalid gate target: " + t); }
    }
    if (const JsonValue* v = args.find("unit"); v && v->isString()) {
        std::string u = toLowerCopy(v->asString());
        if (u == "distance_m") ch.gateCfg.unit = GateUnit::DistanceM;
        else if (u == "time_ns") ch.gateCfg.unit = GateUnit::TimeNs;
        else { isError = true; return makeToolError("Invalid gate unit: " + u); }
    }
    if (const JsonValue* v = args.find("start_value"); v && v->isNumber()) {
        ch.gateCfg.startValue = v->asDouble();
    }
    if (const JsonValue* v = args.find("stop_value"); v && v->isNumber()) {
        ch.gateCfg.stopValue = v->asDouble();
    }
    if (const JsonValue* v = args.find("velocity_factor"); v && v->isNumber()) {
        ch.gateCfg.velocityFactor = std::clamp(v->asDouble(), 0.05, 1.0);
    }
    if (const JsonValue* v = args.find("edge_renormalize"); v && v->isBool()) {
        ch.gateCfg.edgeRenormalize = v->asBool();
    }

    if (ch.gateCfg.enabled && ch.gateCfg.stopValue <= ch.gateCfg.startValue) {
        isError = true;
        return makeToolError("Time gate stop_value must be greater than start_value.");
    }

    ch.recompute();

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("enabled", ch.gateCfg.enabled);
    res.set("description", describeTimeGate(ch.gateCfg));
    res.set("sweep_points", ch.currentSweep.size());
    return res;
}

JsonValue McpServer::toolImportTouchstone(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    auto& ch = channels_[chIdx];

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
        ch.z0Ohm = importedZ0;
    }
    if (!loaded.empty()) {
        ch.startMHz = loaded.freqHz.front() / 1e6;
        ch.stopMHz = loaded.freqHz.back() / 1e6;
        ch.points = static_cast<int>(loaded.size());
    }
    ch.currentSweep = std::move(loaded);
    ch.recompute();

    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("imported", path);
    res.set("points", ch.currentSweep.size());
    res.set("start_mhz", ch.currentSweep.freqHz.front() / 1e6);
    res.set("stop_mhz", ch.currentSweep.freqHz.back() / 1e6);
    res.set("z0_ohm", ch.z0Ohm);
    res.set("skip_calibration", ch.currentSweep.skipCalibration);
    return res;
}

JsonValue McpServer::toolExportTouchstone(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    const auto& ch = channels_[chIdx];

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
    std::string gateNote = ch.gateCfg.enabled ? describeTimeGate(ch.gateCfg) : "";
    bool ok = (fmt == "s1p")
        ? exportTouchstoneS1P(path, ch.currentSweep, ch.z0Ohm, err, gateNote)
        : exportTouchstoneS2P(path, ch.currentSweep, ch.z0Ohm, err, gateNote);
    if (!ok) {
        isError = true;
        return makeToolError(err);
    }
    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("exported", path);
    res.set("format", fmt);
    res.set("points", ch.currentSweep.size());
    return res;
}

JsonValue McpServer::toolExportCsv(const JsonValue& args, bool& isError) {
    int chIdx = activeChannel_;
    std::string chErr;
    if (!resolveChannelArg(args, chIdx, chErr)) {
        isError = true;
        return makeToolError(chErr);
    }
    const auto& ch = channels_[chIdx];

    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    ImpedanceMethod method = ch.impMethod;
    if (const JsonValue* mv = args.find("impedance_method"); mv && mv->isString()) {
        if (!parseImpMethod(mv->asString(), method)) {
            isError = true;
            return makeToolError("Invalid impedance_method: " + mv->asString());
        }
    }
    auto imp = computeImpedanceSweep(ch.currentSweep, method, ch.z0Ohm);
    std::string err;
    std::string gateNote = ch.gateCfg.enabled ? describeTimeGate(ch.gateCfg) : "";
    if (!exportCsv(path, ch.currentSweep, imp, err, gateNote)) {
        isError = true;
        return makeToolError(err);
    }
    JsonValue res = JsonValue::makeObject();
    res.set("channel", chIdx + 1);
    res.set("exported", path);
    res.set("points", ch.currentSweep.size());
    return res;
}

JsonValue McpServer::toolSaveState(const JsonValue& args, bool& isError) {
    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    StateScope scope = StateScope::Full;
    if (const JsonValue* sv = args.find("scope"); sv && !sv->isNull()) {
        if (!sv->isString() || !parseStateScope(sv->asString(), scope)) {
            isError = true;
            return makeToolError("Invalid 'scope' (expected 'full', 'calibration_only', or 'settings_only').");
        }
    }

    AppSetupState st = AppSetupState::makeDefault();
    st.activeChannel = activeChannel_;
    const bool includeCal = (scope == StateScope::Full || scope == StateScope::CalibrationOnly);
    for (int i = 0; i < kMaxChannels; ++i) {
        st.channels[static_cast<size_t>(i)].copyCoreFrom(channels_[static_cast<size_t>(i)], includeCal);
    }

    std::string err;
    if (!saveAppSetupState(path, st, scope, err, false)) {
        isError = true;
        return makeToolError(err);
    }

    JsonValue res = JsonValue::makeObject();
    res.set("saved", path);
    res.set("scope", stateScopeToString(scope));
    res.set("active_channel", activeChannel_ + 1);
    res.set("channels", buildChannelsOverviewJson());
    return res;
}

JsonValue McpServer::toolLoadState(const JsonValue& args, bool& isError) {
    const std::string path = getStringArg(args, "path");
    if (path.empty()) {
        isError = true;
        return makeToolError("Missing 'path'.");
    }
    StateLoadMode mode = StateLoadMode::Auto;
    if (const JsonValue* mv = args.find("mode"); mv && !mv->isNull()) {
        if (!mv->isString() || !parseStateLoadMode(mv->asString(), mode)) {
            isError = true;
            return makeToolError("Invalid 'mode' (expected 'auto', 'full', 'calibration_only', or 'settings_only').");
        }
    }

    AppSetupState st;
    std::string err;
    if (!loadAppSetupState(path, st, err)) {
        isError = true;
        return makeToolError(err);
    }
    bool applySettings = false;
    bool applyCalibration = false;
    if (!resolveStateLoadActions(st.scope, mode, applySettings, applyCalibration, err)) {
        isError = true;
        return makeToolError(err);
    }

    for (int i = 0; i < kMaxChannels; ++i) {
        st.channels[static_cast<size_t>(i)].applyCoreTo(
            channels_[static_cast<size_t>(i)], applySettings, applyCalibration);
    }
    if (applySettings) {
        activeChannel_ = std::clamp(st.activeChannel, 0, kMaxChannels - 1);
    }

    JsonValue res = JsonValue::makeObject();
    res.set("loaded", path);
    res.set("file_scope", stateScopeToString(st.scope));
    res.set("applied_settings", applySettings);
    res.set("applied_calibration", applyCalibration);
    res.set("active_channel", activeChannel_ + 1);
    res.set("channels", buildChannelsOverviewJson());
    return res;
}

}  // namespace vna
