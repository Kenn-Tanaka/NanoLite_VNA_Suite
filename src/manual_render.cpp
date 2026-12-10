#include "manual_render.hpp"
#include "embedded_manual.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace vna {

namespace {

std::string trimStr(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    size_t e = s.size();
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

std::string escapeHtml(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string readBracedOrSingle(const std::string& s, size_t& pos) {
    while (pos < s.size() && s[pos] == ' ') ++pos;
    if (pos >= s.size()) return "";
    if (s[pos] == '{') {
        int depth = 1;
        ++pos;
        const size_t start = pos;
        while (pos < s.size() && depth > 0) {
            if (s[pos] == '{') ++depth;
            else if (s[pos] == '}') --depth;
            if (depth > 0) ++pos;
        }
        std::string inner = s.substr(start, pos - start);
        if (pos < s.size() && s[pos] == '}') ++pos;
        return inner;
    }
    if (s[pos] == '\\') {
        const size_t start = pos++;
        while (pos < s.size() && std::isalpha(static_cast<unsigned char>(s[pos]))) ++pos;
        return s.substr(start, pos - start);
    }
    return std::string(1, s[pos++]);
}

bool needsParensForFrac(const std::string& htmlFrag) {
    int tagDepth = 0;
    for (size_t i = 0; i < htmlFrag.size(); ++i) {
        if (htmlFrag[i] == '<') ++tagDepth;
        else if (htmlFrag[i] == '>') tagDepth = std::max(0, tagDepth - 1);
        else if (tagDepth == 0 && (htmlFrag[i] == '+' || htmlFrag[i] == '-' || htmlFrag[i] == ' ')) {
            if (i > 0) return true;
        }
    }
    return false;
}

enum class MathStyle {
    Normal,       // Variables & lowercase Greek in italic; digits, units, functions, uppercase Greek, operators upright
    Upright,      // Everything upright (\text, \mathrm, \operatorname)
    BoldUpright   // Everything upright inside <b>...</b> (\mathbf)
};

std::string wrapMathAtom(const std::string& htmlAtom, bool isVariableLike, MathStyle style) {
    if (isVariableLike && style == MathStyle::Normal) {
        return "<i>" + htmlAtom + "</i>";
    }
    return htmlAtom;
}

std::string mergeAdjacentItalicTags(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    const std::string needle = "</i><i>";
    size_t pos = 0;
    while (pos < s.size()) {
        size_t hit = s.find(needle, pos);
        if (hit == std::string::npos) {
            out.append(s, pos, std::string::npos);
            break;
        }
        out.append(s, pos, hit - pos);
        pos = hit + needle.size();
    }
    return out;
}

std::string latexMathToHtmlImpl(const std::string& tex, MathStyle style) {
    std::string out;
    size_t i = 0;
    const size_t n = tex.size();

    if (style == MathStyle::Upright && i < n && tex[i] == ' ') {
        out += "&nbsp;";
        ++i;
    }

    while (i < n) {
        if (tex[i] == '\\') {
            if (i + 1 < n && !std::isalpha(static_cast<unsigned char>(tex[i + 1]))) {
                char nxt = tex[i + 1];
                if (nxt == ',' || nxt == ';' || nxt == ' ') {
                    out += "&nbsp;";
                } else if (nxt == '!') {
                    // negative thin space: emit nothing
                } else if (nxt == '\\') {
                    out += " ; ";
                } else {
                    out += escapeHtml(std::string(1, nxt));
                }
                i += 2;
                continue;
            }
            ++i;
            const size_t start = i;
            while (i < n && std::isalpha(static_cast<unsigned char>(tex[i]))) ++i;
            const std::string cmd = tex.substr(start, i - start);

            if (cmd == "frac") {
                std::string num = latexMathToHtmlImpl(readBracedOrSingle(tex, i), style);
                std::string den = latexMathToHtmlImpl(readBracedOrSingle(tex, i), style);
                if (needsParensForFrac(num)) num = "(" + num + ")";
                if (needsParensForFrac(den)) den = "(" + den + ")";
                out += num + " / " + den;
            } else if (cmd == "sqrt") {
                std::string arg = latexMathToHtmlImpl(readBracedOrSingle(tex, i), style);
                out += "\xE2\x88\x9A(" + arg + ")";  // √(...)
            } else if (cmd == "text" || cmd == "mathrm" || cmd == "operatorname") {
                out += latexMathToHtmlImpl(readBracedOrSingle(tex, i), MathStyle::Upright);
            } else if (cmd == "mathbf") {
                out += "<b>" + latexMathToHtmlImpl(readBracedOrSingle(tex, i), MathStyle::BoldUpright) + "</b>";
            } else if (cmd == "boldsymbol") {
                out += "<b>" + latexMathToHtmlImpl(readBracedOrSingle(tex, i), MathStyle::Normal) + "</b>";
            } else if (cmd == "tilde" || cmd == "hat" || cmd == "bar") {
                const char* suf = (cmd == "tilde") ? "~" : (cmd == "hat" ? "^" : "\xC2\xAF");
                out += latexMathToHtmlImpl(readBracedOrSingle(tex, i), style) + suf;
            } else if (cmd == "begin") {
                std::string env = readBracedOrSingle(tex, i);
                std::string endTag = "\\end{" + env + "}";
                size_t endPos = tex.find(endTag, i);
                if (endPos != std::string::npos) {
                    std::string body = tex.substr(i, endPos - i);
                    i = endPos + endTag.size();
                    std::string formatted = "[ ";
                    size_t p = 0;
                    while (p < body.size()) {
                        if (body.compare(p, 2, "\\\\") == 0) {
                            formatted += " ; ";
                            p += 2;
                        } else if (body[p] == '&') {
                            formatted += ", ";
                            ++p;
                        } else {
                            size_t nextSep = body.size();
                            size_t amp = body.find('&', p);
                            size_t nl = body.find("\\\\", p);
                            if (amp != std::string::npos) nextSep = std::min(nextSep, amp);
                            if (nl != std::string::npos) nextSep = std::min(nextSep, nl);
                            formatted += latexMathToHtmlImpl(trimStr(body.substr(p, nextSep - p)), style);
                            p = nextSep;
                        }
                    }
                    formatted += " ]";
                    out += formatted;
                }
            } else if (cmd == "left" || cmd == "right") {
                if (i < n && (tex[i] == '(' || tex[i] == ')' || tex[i] == '[' || tex[i] == ']' || tex[i] == '|')) {
                    out.push_back(tex[i++]);
                } else if (i < n && tex[i] == '.') {
                    ++i;
                }
            }
            // Uppercase Greek letters: upright per TeX / ISO 80000-2
            else if (cmd == "Gamma")  out += "\xCE\x93";
            else if (cmd == "Delta")  out += "\xCE\x94";
            else if (cmd == "Theta")  out += "\xCE\x98";
            else if (cmd == "Lambda") out += "\xCE\x9B";
            else if (cmd == "Xi")     out += "\xCE\x9E";
            else if (cmd == "Pi")     out += "\xCE\xA0";
            else if (cmd == "Sigma")  out += "\xCE\xA3";
            else if (cmd == "Phi")    out += "\xCE\xA6";
            else if (cmd == "Psi")    out += "\xCE\xA8";
            else if (cmd == "Omega")  out += "\xCE\xA9";
            // Lowercase Greek letters & script ell: italic variable style per TeX / ISO 80000-2
            else if (cmd == "alpha")                          out += wrapMathAtom("\xCE\xB1", true, style);
            else if (cmd == "beta")                           out += wrapMathAtom("\xCE\xB2", true, style);
            else if (cmd == "gamma")                          out += wrapMathAtom("\xCE\xB3", true, style);
            else if (cmd == "delta")                          out += wrapMathAtom("\xCE\xB4", true, style);
            else if (cmd == "varepsilon" || cmd == "epsilon") out += wrapMathAtom("\xCE\xB5", true, style);
            else if (cmd == "zeta")                           out += wrapMathAtom("\xCE\xB6", true, style);
            else if (cmd == "eta")                            out += wrapMathAtom("\xCE\xB7", true, style);
            else if (cmd == "theta" || cmd == "vartheta")     out += wrapMathAtom("\xCE\xB8", true, style);
            else if (cmd == "kappa")                          out += wrapMathAtom("\xCE\xBA", true, style);
            else if (cmd == "lambda")                         out += wrapMathAtom("\xCE\xBB", true, style);
            else if (cmd == "mu")                             out += wrapMathAtom("\xCE\xBC", true, style);
            else if (cmd == "nu")                             out += wrapMathAtom("\xCE\xBD", true, style);
            else if (cmd == "xi")                             out += wrapMathAtom("\xCE\xBE", true, style);
            else if (cmd == "pi")                             out += wrapMathAtom("\xCF\x80", true, style);
            else if (cmd == "rho")                            out += wrapMathAtom("\xCF\x81", true, style);
            else if (cmd == "sigma")                          out += wrapMathAtom("\xCF\x83", true, style);
            else if (cmd == "tau")                            out += wrapMathAtom("\xCF\x84", true, style);
            else if (cmd == "phi" || cmd == "varphi")         out += wrapMathAtom("\xCF\x86", true, style);
            else if (cmd == "chi")                            out += wrapMathAtom("\xCF\x87", true, style);
            else if (cmd == "psi")                            out += wrapMathAtom("\xCF\x88", true, style);
            else if (cmd == "omega")                          out += wrapMathAtom("\xCF\x89", true, style);
            else if (cmd == "ell")                            out += wrapMathAtom("\xE2\x84\x93", true, style);
            // Operators, relations, units/symbols: upright
            else if (cmd == "circ")                           out += "\xC2\xB0";
            else if (cmd == "cdot")                           out += " \xC2\xB7 ";
            else if (cmd == "times")                          out += " \xC3\x97 ";
            else if (cmd == "pm")                             out += "\xC2\xB1";
            else if (cmd == "mp")                             out += "\xE2\x88\x93";
            else if (cmd == "le" || cmd == "leq")             out += " \xE2\x89\xA4 ";
            else if (cmd == "ge" || cmd == "geq")             out += " \xE2\x89\xA5 ";
            else if (cmd == "ne" || cmd == "neq")             out += " \xE2\x89\xA0 ";
            else if (cmd == "approx")                         out += " \xE2\x89\x88 ";
            else if (cmd == "equiv")                          out += " \xE2\x89\xA1 ";
            else if (cmd == "sim")                            out += " ~ ";
            else if (cmd == "propto")                         out += " \xE2\x88\x9D ";
            else if (cmd == "in")                             out += " \xE2\x88\x88 ";
            else if (cmd == "infty")                          out += "\xE2\x88\x9E";
            else if (cmd == "partial")                        out += "\xE2\x88\x82";
            else if (cmd == "nabla")                          out += "\xE2\x88\x87";
            else if (cmd == "parallel")                       out += " || ";
            else if (cmd == "leftarrow")                      out += " \xE2\x86\x90 ";
            else if (cmd == "to" || cmd == "rightarrow")      out += " \xE2\x86\x92 ";
            else if (cmd == "implies" || cmd == "Rightarrow") out += " \xE2\x87\x92 ";
            else if (cmd == "iff" || cmd == "Leftrightarrow") out += " \xE2\x87\x94 ";
            else if (cmd == "dots" || cmd == "ldots" || cmd == "cdots") out += "...";
            else if (cmd == "angle")                          out += "\xE2\x88\xA0";
            else if (cmd == "quad")                           out += " &nbsp;&nbsp; ";
            else if (cmd == "qquad")                          out += " &nbsp;&nbsp;&nbsp;&nbsp; ";
            // Standard mathematical functions: upright
            else if (cmd == "min" || cmd == "max" || cmd == "det" || cmd == "arg" ||
                     cmd == "sin" || cmd == "cos" || cmd == "tan" || cmd == "cot" ||
                     cmd == "sec" || cmd == "csc" || cmd == "arcsin" || cmd == "arccos" ||
                     cmd == "arctan" || cmd == "sinh" || cmd == "cosh" || cmd == "tanh" ||
                     cmd == "exp" || cmd == "log" || cmd == "ln" || cmd == "lim" ||
                     cmd == "Re" || cmd == "Im") {
                out += cmd;
            } else {
                out += escapeHtml(cmd);
            }
        } else if (tex[i] == '^') {
            ++i;
            std::string supArg = trimStr(readBracedOrSingle(tex, i));
            if (supArg == "\\circ") {
                out += "\xC2\xB0";  // 90^\circ -> upright 90°
            } else {
                out += "<sup>" + latexMathToHtmlImpl(supArg, style) + "</sup>";
            }
        } else if (tex[i] == '_') {
            ++i;
            out += "<sub>" + latexMathToHtmlImpl(readBracedOrSingle(tex, i), style) + "</sub>";
        } else if (tex[i] == '{' || tex[i] == '}') {
            ++i;
        } else if (std::isalpha(static_cast<unsigned char>(tex[i]))) {
            const size_t start = i;
            while (i < n && std::isalpha(static_cast<unsigned char>(tex[i]))) ++i;
            out += wrapMathAtom(escapeHtml(tex.substr(start, i - start)), true, style);
        } else if (std::isdigit(static_cast<unsigned char>(tex[i])) || tex[i] == '.') {
            const size_t start = i;
            while (i < n && (std::isdigit(static_cast<unsigned char>(tex[i])) || tex[i] == '.')) ++i;
            out += escapeHtml(tex.substr(start, i - start));  // Numerals always upright
        } else {
            out += escapeHtml(std::string(1, tex[i++]));      // Brackets, operators, punctuation upright
        }
    }
    return out;
}

std::string latexMathToHtml(const std::string& tex) {
    return mergeAdjacentItalicTags(latexMathToHtmlImpl(tex, MathStyle::Normal));
}

std::string formatInlineMarkdown(const std::string& line) {
    std::string out;
    size_t i = 0;
    const size_t n = line.size();

    while (i < n) {
        // 1. Inline code `...`
        if (line[i] == '`') {
            size_t end = line.find('`', i + 1);
            if (end != std::string::npos) {
                out += "<font color=\"#1a365d\"><tt><b>" +
                       escapeHtml(line.substr(i + 1, end - i - 1)) +
                       "</b></tt></font>";
                i = end + 1;
                continue;
            }
        }
        // 2. Inline math $...$ (token-level italic/upright separation; no outer <i>)
        if (line[i] == '$' && (i + 1 < n && line[i + 1] != '$')) {
            size_t end = line.find('$', i + 1);
            if (end != std::string::npos) {
                out += "<mspan class=\"math\"><font face=\"Cambria,Segoe UI,Meiryo\" color=\"#0f2942\">" +
                       latexMathToHtml(line.substr(i + 1, end - i - 1)) +
                       "</font></mspan>";
                i = end + 1;
                continue;
            }
        }
        // 3. Bold **...**
        if (i + 1 < n && line[i] == '*' && line[i + 1] == '*') {
            size_t end = line.find("**", i + 2);
            if (end != std::string::npos) {
                out += "<b>" + formatInlineMarkdown(line.substr(i + 2, end - i - 2)) + "</b>";
                i = end + 2;
                continue;
            }
        }
        // 4. Markdown link [label](url)
        if (line[i] == '[') {
            size_t closeBracket = line.find(']', i + 1);
            if (closeBracket != std::string::npos && closeBracket + 1 < n && line[closeBracket + 1] == '(') {
                size_t closeParen = line.find(')', closeBracket + 2);
                if (closeParen != std::string::npos) {
                    std::string label = line.substr(i + 1, closeBracket - i - 1);
                    out += "<b>" + formatInlineMarkdown(label) + "</b>";
                    i = closeParen + 1;
                    continue;
                }
            }
        }
        // 5. Escaped character \$ or \|
        if (line[i] == '\\' && i + 1 < n && (line[i + 1] == '$' || line[i + 1] == '|' || line[i + 1] == '*')) {
            out += escapeHtml(std::string(1, line[i + 1]));
            i += 2;
            continue;
        }

        out += escapeHtml(std::string(1, line[i]));
        ++i;
    }
    return out;
}

std::vector<std::string> splitTableRow(const std::string& rawLine) {
    std::string s = trimStr(rawLine);
    if (!s.empty() && s.front() == '|') s.erase(s.begin());
    if (!s.empty() && s.back() == '|') s.pop_back();

    std::vector<std::string> cells;
    std::string cur;
    bool inCode = false;
    bool inMath = false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\' && i + 1 < s.size()) {
            cur.push_back(c);
            cur.push_back(s[++i]);
            continue;
        }
        if (c == '`') {
            inCode = !inCode;
            cur.push_back(c);
        } else if (c == '$' && !inCode) {
            inMath = !inMath;
            cur.push_back(c);
        } else if (c == '|' && !inCode && !inMath) {
            cells.push_back(trimStr(cur));
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    cells.push_back(trimStr(cur));
    return cells;
}

bool isTableSeparatorRow(const std::vector<std::string>& cells) {
    if (cells.empty()) return false;
    for (const auto& c : cells) {
        bool hasDash = false;
        for (char ch : c) {
            if (ch == '-') hasDash = true;
            else if (ch != ':' && ch != ' ') return false;
        }
        if (!hasDash) return false;
    }
    return true;
}

bool isOrderedListPrefix(const std::string& t, size_t& afterDotSpace) {
    size_t i = 0;
    while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) ++i;
    if (i > 0 && i + 1 < t.size() && t[i] == '.' && t[i + 1] == ' ') {
        afterDotSpace = i + 2;
        return true;
    }
    return false;
}

std::string toLowerAsciiBytes(const std::string& s) {
    std::string r = s;
    for (char& c : r) {
        if (static_cast<unsigned char>(c) < 128) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return r;
}

std::string highlightHtmlOutsideTags(const std::string& html, const std::string& query, int& outHits) {
    outHits = 0;
    const std::string qTrim = trimStr(query);
    if (qTrim.empty()) return html;

    const std::string qEsc = escapeHtml(qTrim);
    const std::string qLower = toLowerAsciiBytes(qEsc);
    const size_t qLen = qLower.size();
    if (qLen == 0) return html;

    std::string out;
    out.reserve(html.size() + 256);
    size_t i = 0;
    const size_t n = html.size();

    while (i < n) {
        if (html[i] == '<') {
            size_t close = html.find('>', i);
            if (close == std::string::npos) {
                out += html.substr(i);
                break;
            }
            out += html.substr(i, close - i + 1);
            i = close + 1;
            continue;
        }
        size_t nextTag = html.find('<', i);
        if (nextTag == std::string::npos) nextTag = n;

        const std::string seg = html.substr(i, nextTag - i);
        const std::string segLower = toLowerAsciiBytes(seg);
        size_t pos = 0;
        while (pos < seg.size()) {
            size_t hit = segLower.find(qLower, pos);
            if (hit == std::string::npos) {
                out += seg.substr(pos);
                break;
            }
            out += seg.substr(pos, hit - pos);
            out += "<a name=\"hit-" + std::to_string(outHits) + "\"></a>";
            out += "<font bgcolor=\"#ffe066\" color=\"#000000\"><b>" +
                   seg.substr(hit, qLen) + "</b></font>";
            ++outHits;
            pos = hit + qLen;
        }
        i = nextTag;
    }
    return out;
}

}  // namespace

std::string getReferenceManualMarkdown(bool english) {
    return getEmbeddedReferenceManualUtf8(english);
}

ManualRenderResult renderManualMarkdownToWxHtml(
    const std::string& markdownUtf8,
    const std::string& searchQuery) {
    ManualRenderResult result;

    std::string src = markdownUtf8;
    if (src.size() >= 3 &&
        static_cast<unsigned char>(src[0]) == 0xEF &&
        static_cast<unsigned char>(src[1]) == 0xBB &&
        static_cast<unsigned char>(src[2]) == 0xBF) {
        src.erase(0, 3);
    }

    std::vector<std::string> lines;
    {
        std::istringstream iss(src);
        std::string l;
        while (std::getline(iss, l)) {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            lines.push_back(std::move(l));
        }
    }

    std::ostringstream html;
    html << "<html><body bgcolor=\"#ffffff\" text=\"#1e293b\">\n";

    std::vector<std::string> openLists;  // "ul" or "ol"
    auto closeAllLists = [&]() {
        while (!openLists.empty()) {
            html << "</" << openLists.back() << ">\n";
            openLists.pop_back();
        }
    };

    int chapterIdx = 0;
    size_t idx = 0;
    const size_t totalLines = lines.size();

    while (idx < totalLines) {
        const std::string& raw = lines[idx];
        const std::string trimmed = trimStr(raw);

        if (trimmed.empty()) {
            closeAllLists();
            ++idx;
            continue;
        }

        // 1. Horizontal rule
        if (trimmed == "---" || trimmed == "***") {
            closeAllLists();
            html << "<hr>\n";
            ++idx;
            continue;
        }

        // 2. Fenced code block ```
        if (trimmed.rfind("```", 0) == 0) {
            closeAllLists();
            ++idx;
            std::string codeBuf;
            while (idx < totalLines && trimStr(lines[idx]).rfind("```", 0) != 0) {
                codeBuf += escapeHtml(lines[idx]) + "\n";
                ++idx;
            }
            if (idx < totalLines) ++idx;
            html << "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"8\" bgcolor=\"#f1f5f9\">"
                 << "<tr><td><pre>" << codeBuf << "</pre></td></tr></table><p></p>\n";
            continue;
        }

        // 3. Display math $$ ... $$
        if (trimmed.rfind("$$", 0) == 0) {
            closeAllLists();
            std::string expr;
            if (trimmed.size() > 4 && trimmed.substr(trimmed.size() - 2) == "$$") {
                expr = trimmed.substr(2, trimmed.size() - 4);
                ++idx;
            } else {
                expr = trimmed.substr(2);
                ++idx;
                while (idx < totalLines) {
                    std::string lt = trimStr(lines[idx]);
                    size_t endPos = lt.find("$$");
                    if (endPos != std::string::npos) {
                        expr += " " + lt.substr(0, endPos);
                        ++idx;
                        break;
                    }
                    expr += " " + lt;
                    ++idx;
                }
            }
            html << "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"8\" bgcolor=\"#f4f7fb\">"
                 << "<tr><td align=\"center\"><mspan class=\"math\"><font face=\"Cambria,Segoe UI,Meiryo\" color=\"#0f2942\">"
                 << latexMathToHtml(trimStr(expr))
                 << "</font></mspan></td></tr></table><p></p>\n";
            continue;
        }

        // 4. Headings (# .. ####)
        if (trimmed[0] == '#') {
            size_t hLevel = 0;
            while (hLevel < trimmed.size() && trimmed[hLevel] == '#') ++hLevel;
            if (hLevel >= 1 && hLevel <= 4 && hLevel < trimmed.size() && trimmed[hLevel] == ' ') {
                closeAllLists();
                const std::string headingText = trimStr(trimmed.substr(hLevel + 1));
                if (hLevel == 1) {
                    html << "<a name=\"top\"></a>"
                         << "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"10\" bgcolor=\"#0f2942\">"
                         << "<tr><td><font color=\"#ffffff\" size=\"+2\"><b>"
                         << formatInlineMarkdown(headingText)
                         << "</b></font></td></tr></table><p></p>\n";
                } else if (hLevel == 2) {
                    ++chapterIdx;
                    const std::string anchor = "sec-" + std::to_string(chapterIdx);
                    result.chapters.push_back({chapterIdx, anchor, headingText});
                    html << "<p></p><a name=\"" << anchor << "\"></a>"
                         << "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"6\" bgcolor=\"#e6effa\">"
                         << "<tr><td><font color=\"#0f2942\" size=\"+1\"><b>"
                         << formatInlineMarkdown(headingText)
                         << "</b></font></td></tr></table>\n";
                } else if (hLevel == 3) {
                    html << "<h3><font color=\"#1e3a5f\">"
                         << formatInlineMarkdown(headingText)
                         << "</font></h3>\n";
                } else {
                    // Avoid <h4> because wxHtmlWindow hardcodes H4/H6 to non-bold italic.
                    html << "<p><font color=\"#334155\"><b>"
                         << formatInlineMarkdown(headingText)
                         << "</b></font></p>\n";
                }
                ++idx;
                continue;
            }
        }

        // 5. Blockquote (> ...)
        if (trimmed[0] == '>') {
            closeAllLists();
            std::string quoteHtml;
            while (idx < totalLines) {
                std::string qt = trimStr(lines[idx]);
                if (qt.empty() || qt[0] != '>') break;
                std::string body = trimStr(qt.substr(1));
                if (!quoteHtml.empty()) quoteHtml += "<br>\n";
                quoteHtml += formatInlineMarkdown(body);
                ++idx;
            }
            html << "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"8\" bgcolor=\"#eef5ff\">"
                 << "<tr><td>" << quoteHtml << "</td></tr></table><p></p>\n";
            continue;
        }

        // 6. Table (| ... |)
        if (trimmed[0] == '|') {
            closeAllLists();
            std::vector<std::vector<std::string>> rows;
            while (idx < totalLines) {
                std::string tt = trimStr(lines[idx]);
                if (tt.empty() || tt[0] != '|') break;
                rows.push_back(splitTableRow(tt));
                ++idx;
            }
            if (!rows.empty()) {
                const bool hasHeader = (rows.size() >= 2 && isTableSeparatorRow(rows[1]));
                html << "<table border=\"1\" cellspacing=\"0\" cellpadding=\"6\" width=\"100%\">\n";
                size_t dataStart = 0;
                if (hasHeader) {
                    html << "<tr bgcolor=\"#dce7f5\">";
                    for (const auto& cell : rows[0]) {
                        html << "<th align=\"left\">" << formatInlineMarkdown(cell) << "</th>";
                    }
                    html << "</tr>\n";
                    dataStart = 2;
                }
                for (size_t r = dataStart; r < rows.size(); ++r) {
                    const char* bg = ((r - dataStart) % 2 == 1) ? "#f8fafc" : "#ffffff";
                    html << "<tr bgcolor=\"" << bg << "\">";
                    for (const auto& cell : rows[r]) {
                        html << "<td valign=\"top\">" << formatInlineMarkdown(cell) << "</td>";
                    }
                    html << "</tr>\n";
                }
                html << "</table><p></p>\n";
            }
            continue;
        }

        // 7. Bullet or Ordered Lists (supporting 1 nested level via leading spaces)
        size_t leadingSpaces = 0;
        while (leadingSpaces < raw.size() && raw[leadingSpaces] == ' ') ++leadingSpaces;
        const size_t targetDepth = (leadingSpaces >= 2) ? 2 : 1;

        const bool isBullet = (trimmed.rfind("- ", 0) == 0 || trimmed.rfind("* ", 0) == 0);
        size_t ordOffset = 0;
        const bool isOrdered = !isBullet && isOrderedListPrefix(trimmed, ordOffset);

        if (isBullet || isOrdered) {
            const std::string tag = isBullet ? "ul" : "ol";
            while (openLists.size() > targetDepth) {
                html << "</" << openLists.back() << ">\n";
                openLists.pop_back();
            }
            if (openLists.size() == targetDepth && openLists.back() != tag) {
                html << "</" << openLists.back() << ">\n";
                openLists.pop_back();
            }
            while (openLists.size() < targetDepth) {
                html << "<" << tag << ">\n";
                openLists.push_back(tag);
            }
            const std::string itemBody = isBullet ? trimmed.substr(2) : trimmed.substr(ordOffset);
            html << "<li>" << formatInlineMarkdown(itemBody) << "</li>\n";
            ++idx;
            continue;
        }

        // 8. Normal paragraph
        closeAllLists();
        std::string para;
        while (idx < totalLines) {
            std::string pt = trimStr(lines[idx]);
            size_t dummyOrd = 0;
            if (pt.empty() || pt == "---" || pt == "***" ||
                pt[0] == '#' || pt[0] == '>' || pt[0] == '|' ||
                pt.rfind("```", 0) == 0 || pt.rfind("$$", 0) == 0 ||
                pt.rfind("- ", 0) == 0 || pt.rfind("* ", 0) == 0 ||
                isOrderedListPrefix(pt, dummyOrd)) {
                break;
            }
            if (!para.empty()) para += "<br>\n";
            para += formatInlineMarkdown(pt);
            ++idx;
        }
        html << "<p>" << para << "</p>\n";
    }

    closeAllLists();
    html << "</body></html>\n";

    int hits = 0;
    result.html = highlightHtmlOutsideTags(html.str(), searchQuery, hits);
    result.searchMatchCount = hits;
    return result;
}

std::string renderManualMarkdownToBrowserHtml(
    const std::string& markdownUtf8,
    const std::string& pageTitleUtf8) {
    const ManualRenderResult r = renderManualMarkdownToWxHtml(markdownUtf8, "");

    // Strip outer <html><body ...> and </body></html> from wxHtml output to wrap with modern CSS
    std::string body = r.html;
    size_t bStart = body.find("<body");
    if (bStart != std::string::npos) {
        size_t gt = body.find('>', bStart);
        if (gt != std::string::npos) body = body.substr(gt + 1);
    }
    size_t bEnd = body.rfind("</body>");
    if (bEnd != std::string::npos) {
        body = body.substr(0, bEnd);
    }

    std::ostringstream oss;
    oss << "<!DOCTYPE html>\n<html lang=\"ja\">\n<head>\n"
        << "<meta charset=\"utf-8\">\n"
        << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
        << "<title>" << escapeHtml(pageTitleUtf8) << "</title>\n"
        << "<style>\n"
        << "  body { font-family: 'Segoe UI', 'Meiryo', 'BIZ UDPGothic', 'Yu Gothic', sans-serif; "
           "max-width: 1020px; margin: 24px auto; padding: 0 20px; line-height: 1.68; color: #1e293b; }\n"
        << "  .math { font-family: 'Cambria', 'Times New Roman', 'Segoe UI', 'Meiryo', serif; }\n"
        << "  table { border-collapse: collapse; margin: 12px 0; }\n"
        << "  th, td { border-color: #cbd5e1; }\n"
        << "  tt, pre { font-family: 'Consolas', 'Courier New', monospace; }\n"
        << "  li { margin-bottom: 4px; }\n"
        << "  hr { border: 0; border-top: 1px solid #cbd5e1; margin: 20px 0; }\n"
        << "</style>\n</head>\n<body>\n"
        << body
        << "\n</body>\n</html>\n";
    return oss.str();
}

}  // namespace vna
