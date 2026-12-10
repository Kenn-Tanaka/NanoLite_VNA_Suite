#pragma once

#include <string>
#include <vector>

namespace vna {

struct ManualChapterInfo {
    int index = 0;         // 1-based chapter index
    std::string anchor;    // e.g. "sec-1"
    std::string title;     // e.g. "1. 概要と対応ハードウェア"
};

struct ManualRenderResult {
    std::string html;
    std::vector<ManualChapterInfo> chapters;
    int searchMatchCount = 0;
};

// Returns embedded Reference Manual Markdown (UTF-8) for Japanese or English.
std::string getReferenceManualMarkdown(bool english);

// Converts Reference Manual Markdown (UTF-8) into wxHtmlWindow-compatible HTML,
// extracting top-level "## " chapters and optionally highlighting `searchQuery`.
ManualRenderResult renderManualMarkdownToWxHtml(
    const std::string& markdownUtf8,
    const std::string& searchQuery = "");

// Wraps rendered HTML in a styled standalone UTF-8 HTML5 document for browser viewing/printing.
std::string renderManualMarkdownToBrowserHtml(
    const std::string& markdownUtf8,
    const std::string& pageTitleUtf8 = "NanoLite VNA Suite Reference Manual");

}  // namespace vna
