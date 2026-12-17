#include "mcp_server.hpp"
#include "app_version.hpp"

#include <cctype>
#include <cstdlib>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <cstdio>
#endif

namespace {

bool startsWithCaseInsensitive(const std::string& s, const std::string& prefix) {
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string arg(argv[i]);
        if (arg == "--version" || arg == "-v") {
            std::cout << "NanoLiteVNA_MCP " << vna::kAppVersionDisplay << '\n';
            return 0;
        }
    }
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    vna::McpServer server;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }

        // Support optional Content-Length framing in addition to standard MCP newline-delimited JSON
        if (startsWithCaseInsensitive(line, "Content-Length:")) {
            size_t len = static_cast<size_t>(std::strtoull(line.c_str() + 15, nullptr, 10));
            std::string hdr;
            while (std::getline(std::cin, hdr)) {
                if (!hdr.empty() && hdr.back() == '\r') hdr.pop_back();
                if (hdr.empty()) break;
            }
            if (len == 0) continue;
            std::string payload(len, '\0');
            if (!std::cin.read(payload.data(), static_cast<std::streamsize>(len))) {
                break;
            }
            if (auto resp = server.handleJsonRpcLine(payload)) {
                std::cout << *resp << '\n';
                std::cout.flush();
            }
            continue;
        }

        if (auto resp = server.handleJsonRpcLine(line)) {
            std::cout << *resp << '\n';
            std::cout.flush();
        }
    }
    server.disconnectDevice();
    return 0;
}
