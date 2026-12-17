#include "plot_panel.hpp"
#include "axis_format.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <wx/bitmap.h>
#include <wx/dcbuffer.h>
#include <wx/dcmemory.h>
#include <wx/graphics.h>

namespace vna {

namespace {

constexpr double kPi = 3.14159265358979323846;

double interpYAtX(const std::vector<double>& xs, const std::vector<double>& ys, double x) {
    if (xs.empty() || ys.empty()) return std::numeric_limits<double>::quiet_NaN();
    if (xs.size() == 1) {
        double tol = std::max(1e-9, std::abs(xs[0]) * 1e-6);
        return (std::abs(x - xs[0]) <= tol) ? ys[0] : std::numeric_limits<double>::quiet_NaN();
    }
    const double xFront = std::min(xs.front(), xs.back());
    const double xBack = std::max(xs.front(), xs.back());
    const double tol = std::max(1e-9, (xBack - xFront) * 1e-6);
    if (x < xFront - tol || x > xBack + tol) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (x <= xs.front()) return ys.front();
    if (x >= xs.back()) return ys.back();
    auto it = std::lower_bound(xs.begin(), xs.end(), x);
    size_t idx = static_cast<size_t>(it - xs.begin());
    if (idx == 0) return ys[0];
    double x0 = xs[idx - 1];
    double x1 = xs[idx];
    double t = (x1 > x0) ? (x - x0) / (x1 - x0) : 0.0;
    return ys[idx - 1] * (1.0 - t) + ys[idx] * t;
}

std::unique_ptr<wxGraphicsContext> createGraphicsContext(wxDC& dc) {
    if (auto* wdc = wxDynamicCast(&dc, wxWindowDC)) {
        return std::unique_ptr<wxGraphicsContext>(wxGraphicsContext::Create(*wdc));
    }
    if (auto* mdc = wxDynamicCast(&dc, wxMemoryDC)) {
        return std::unique_ptr<wxGraphicsContext>(wxGraphicsContext::Create(*mdc));
    }
    return nullptr;
}

}  // namespace

// ============================================================================
// XYPlotPanel
// ============================================================================

wxBEGIN_EVENT_TABLE(XYPlotPanel, wxPanel)
    EVT_PAINT(XYPlotPanel::onPaint)
    EVT_LEFT_DOWN(XYPlotPanel::onMouseDown)
    EVT_MOTION(XYPlotPanel::onMouseMove)
    EVT_LEFT_UP(XYPlotPanel::onMouseUp)
    EVT_RIGHT_DOWN(XYPlotPanel::onRightDown)
    EVT_MOUSE_CAPTURE_LOST(XYPlotPanel::onMouseCaptureLost)
wxEND_EVENT_TABLE()

XYPlotPanel::XYPlotPanel(wxWindow* parent, wxWindowID id)
    : wxPanel(parent, id, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    markers_.resize(4);
    markers_[0].color = wxColour(215, 38, 38);
    markers_[1].color = wxColour(20, 140, 60);
    markers_[2].color = wxColour(170, 50, 200);
    markers_[3].color = wxColour(210, 120, 0);
}

void XYPlotPanel::setConfig(const PlotConfig& cfg) {
    cfg_ = cfg;
    Refresh(false);
}

void XYPlotPanel::setSeries(std::vector<PlotSeries> series) {
    series_ = std::move(series);
    if (!series_.empty() && !series_[0].x.empty() && !markers_[0].active) {
        markers_[0].active = true;
        markers_[0].x = series_[0].x[series_[0].x.size() / 2];
    }
    Refresh(false);
}

void XYPlotPanel::clear() {
    series_.clear();
    Refresh(false);
}

void XYPlotPanel::setMarkerX(int idx, double x) {
    if (idx >= 0 && idx < static_cast<int>(markers_.size())) {
        markers_[idx].active = true;
        markers_[idx].x = x;
        activeMarker_ = idx;
        Refresh(false);
    }
}

double XYPlotPanel::markerX(int idx) const {
    if (idx >= 0 && idx < static_cast<int>(markers_.size()) && markers_[idx].active) {
        return markers_[idx].x;
    }
    return 0.0;
}

void XYPlotPanel::setMarkersState(const std::vector<PlotMarker>& markers, int activeIdx) {
    if (markers.size() == markers_.size()) {
        markers_ = markers;
    }
    activeMarker_ = std::clamp(activeIdx, 0, static_cast<int>(markers_.size()) - 1);
    Refresh(false);
}

void XYPlotPanel::clearMarkers() {
    for (auto& m : markers_) {
        m.active = false;
    }
    Refresh(false);
}

bool XYPlotPanel::savePng(const wxString& path) {
    wxSize sz = GetClientSize();
    int w = std::max(1000, sz.GetWidth());
    int h = std::max(600, sz.GetHeight());
    wxBitmap bmp(w, h, 24);
    wxMemoryDC memDc(bmp);
    renderToDC(memDc, w, h);
    memDc.SelectObject(wxNullBitmap);
    return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

void XYPlotPanel::onPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    wxSize sz = GetClientSize();
    renderToDC(dc, sz.GetWidth(), sz.GetHeight());
}

void XYPlotPanel::renderToDC(wxDC& dc, int width, int height) {
    dc.SetBackground(wxBrush(wxColour(252, 253, 255)));
    dc.Clear();

    if (width < 140 || height < 120) {
        return;
    }

    wxFont titleFont(10, wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD);
    wxFont labelFont(9, wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);
    wxFont smallFont(8, wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);

    // Compute bounds first so tick generation can size margins dynamically
    const bool hasFixedX = !cfg_.autoX &&
                           std::isfinite(cfg_.xMinFixed) &&
                           std::isfinite(cfg_.xMaxFixed) &&
                           cfg_.xMaxFixed > cfg_.xMinFixed &&
                           (!cfg_.logX || cfg_.xMinFixed > 0.0);
    double xMin = hasFixedX ? cfg_.xMinFixed : std::numeric_limits<double>::infinity();
    double xMax = hasFixedX ? cfg_.xMaxFixed : -std::numeric_limits<double>::infinity();
    double y1Min = cfg_.autoY1 ? std::numeric_limits<double>::infinity() : cfg_.y1Min;
    double y1Max = cfg_.autoY1 ? -std::numeric_limits<double>::infinity() : cfg_.y1Max;
    double y2Min = cfg_.autoY2 ? std::numeric_limits<double>::infinity() : cfg_.y2Min;
    double y2Max = cfg_.autoY2 ? -std::numeric_limits<double>::infinity() : cfg_.y2Max;
    double y1MinAll = y1Min;
    double y1MaxAll = y1Max;
    double y2MinAll = y2Min;
    double y2MaxAll = y2Max;
    const double fixedXTol = hasFixedX ? std::max(1e-9, (cfg_.xMaxFixed - cfg_.xMinFixed) * 1e-4) : 0.0;

    for (const auto& s : series_) {
        size_t n = std::min(s.x.size(), s.y.size());
        for (size_t i = 0; i < n; ++i) {
            double xv = s.x[i];
            double yv = s.y[i];
            if (!std::isfinite(xv) || !std::isfinite(yv)) continue;
            if (cfg_.logX && xv <= 0.0) continue;
            if (!hasFixedX) {
                xMin = std::min(xMin, xv);
                xMax = std::max(xMax, xv);
            }
            const bool inXWindow = !hasFixedX ||
                                   (xv >= cfg_.xMinFixed - fixedXTol && xv <= cfg_.xMaxFixed + fixedXTol);

            if (s.secondaryY && cfg_.hasY2) {
                if (cfg_.autoY2) {
                    y2MinAll = std::min(y2MinAll, yv);
                    y2MaxAll = std::max(y2MaxAll, yv);
                    if (inXWindow) {
                        y2Min = std::min(y2Min, yv);
                        y2Max = std::max(y2Max, yv);
                    }
                }
            } else {
                if (cfg_.autoY1 && (!cfg_.logY1 || yv > 0.0)) {
                    y1MinAll = std::min(y1MinAll, yv);
                    y1MaxAll = std::max(y1MaxAll, yv);
                    if (inXWindow) {
                        y1Min = std::min(y1Min, yv);
                        y1Max = std::max(y1Max, yv);
                    }
                }
            }
        }
    }
    if (cfg_.autoY1 && (!std::isfinite(y1Min) || !std::isfinite(y1Max))) {
        y1Min = y1MinAll;
        y1Max = y1MaxAll;
    }
    if (cfg_.autoY2 && (!std::isfinite(y2Min) || !std::isfinite(y2Max))) {
        y2Min = y2MinAll;
        y2Max = y2MaxAll;
    }

    if (!std::isfinite(xMin) || !std::isfinite(xMax) || xMax <= xMin) {
        xMin = cfg_.logX ? 1.0 : 0.0;
        xMax = 100.0;
    }
    if (cfg_.autoY1) {
        if (!std::isfinite(y1Min) || !std::isfinite(y1Max)) {
            y1Min = cfg_.logY1 ? 0.1 : -80.0;
            y1Max = cfg_.logY1 ? 1000.0 : 10.0;
        }
        if (cfg_.logY1) {
            y1Min = std::pow(10.0, std::floor(std::log10(std::max(1e-6, y1Min))));
            y1Max = std::pow(10.0, std::ceil(std::log10(std::max(y1Min * 10.0, y1Max))));
        } else {
            double span = std::max(1e-6, y1Max - y1Min);
            y1Min -= span * 0.08;
            y1Max += span * 0.08;
        }
    } else {
        if (cfg_.logY1) {
            if (!std::isfinite(y1Min) || y1Min <= 0.0) {
                y1Min = 0.1;
            }
            y1Min = std::max(1e-6, y1Min);
            if (!std::isfinite(y1Max) || y1Max <= y1Min) {
                y1Max = y1Min * 10.0;
            }
        } else {
            if (!std::isfinite(y1Min)) {
                y1Min = -80.0;
            }
            if (!std::isfinite(y1Max) || y1Max <= y1Min) {
                y1Max = y1Min + 1.0;
            }
        }
    }
    if (!std::isfinite(y2Min) || !std::isfinite(y2Max) || y2Max <= y2Min) {
        if (!std::isfinite(y2Min)) {
            y2Min = -180.0;
            y2Max = 180.0;
        } else {
            y2Max = y2Min + 1.0;
        }
    } else if (cfg_.autoY2) {
        double span = std::max(1e-6, y2Max - y2Min);
        y2Min -= span * 0.08;
        y2Max += span * 0.08;
    }

    xMin_ = xMin;
    xMax_ = xMax;
    y1Min_ = y1Min;
    y1Max_ = y1Max;
    y2Min_ = y2Min;
    y2Max_ = y2Max;

    // Pre-generate ticks for all axes
    const std::vector<AxisTick> xTicks = cfg_.logX
        ? generateLogAxisTicks(xMin, xMax)
        : generateLinearAxisTicks(xMin, xMax, {8, false});
    const std::vector<AxisTick> y1Ticks = cfg_.logY1
        ? generateLogAxisTicks(y1Min, y1Max)
        : generateLinearAxisTicks(y1Min, y1Max, {6, cfg_.y1PreferFixed});
    const std::vector<AxisTick> y2Ticks = cfg_.hasY2
        ? generateLinearAxisTicks(y2Min, y2Max, {6, false})
        : std::vector<AxisTick>{};

    // Measure text widths to calculate dynamic margins (prevents axis-title/tick overlap)
    dc.SetFont(smallFont);
    int maxY1TickW = 0;
    for (const auto& t : y1Ticks) {
        if (t.label.empty()) continue;
        wxSize sz = dc.GetTextExtent(wxString::FromUTF8(t.label.c_str()));
        maxY1TickW = std::max(maxY1TickW, sz.x);
    }
    int maxY2TickW = 0;
    for (const auto& t : y2Ticks) {
        if (t.label.empty()) continue;
        wxSize sz = dc.GetTextExtent(wxString::FromUTF8(t.label.c_str()));
        maxY2TickW = std::max(maxY2TickW, sz.x);
    }
    const int tickH = dc.GetTextExtent(wxT("0")).y;

    dc.SetFont(labelFont);
    const int axisTitleH = dc.GetTextExtent(wxT("Ag")).y;

    dc.SetFont(titleFont);
    const int titleH = dc.GetTextExtent(cfg_.title.empty() ? wxT("Ag") : cfg_.title).y;

    const int padOuter = 6;
    const int gapTitleToTick = 6;
    const int gapTickToAxis = 6;
    const int y1TitleArea = cfg_.y1Label.empty() ? 0 : (axisTitleH + gapTitleToTick);
    const int y2TitleArea = (cfg_.hasY2 && !cfg_.y2Label.empty()) ? (axisTitleH + gapTitleToTick) : 0;
    const int maxSideMargin = std::max(60, width / 3);
    const int leftMargin = std::clamp(padOuter + y1TitleArea + maxY1TickW + gapTickToAxis, 56, maxSideMargin);
    const int rightMargin = cfg_.hasY2
        ? std::clamp(padOuter + y2TitleArea + maxY2TickW + gapTickToAxis, 56, maxSideMargin)
        : 24;
    const int topMargin = std::max(34, titleH + 18);
    const int bottomMargin = std::max(44, tickH + axisTitleH + 16);

    plotRect_ = wxRect(
        leftMargin,
        topMargin,
        std::max(40, width - leftMargin - rightMargin),
        std::max(40, height - topMargin - bottomMargin));

    // Title
    dc.SetFont(titleFont);
    dc.SetTextForeground(wxColour(25, 32, 48));
    wxSize titleSz = dc.GetTextExtent(cfg_.title);
    dc.DrawText(cfg_.title, plotRect_.x + (plotRect_.width - titleSz.x) / 2, 10);

    auto mapXFn = [&](double xv) -> double { return mapX(xv); };

    auto mapY1 = [&](double yv) -> double {
        if (cfg_.logY1) {
            double ly0 = std::log10(std::max(1e-9, y1Min));
            double ly1 = std::log10(std::max(1e-9, y1Max));
            double ly = std::log10(std::max(1e-9, yv));
            return plotRect_.GetBottom() - (ly - ly0) / std::max(1e-9, ly1 - ly0) * plotRect_.height;
        }
        return plotRect_.GetBottom() - (yv - y1Min) / std::max(1e-12, y1Max - y1Min) * plotRect_.height;
    };

    auto mapY2 = [&](double yv) -> double {
        return plotRect_.GetBottom() - (yv - y2Min) / std::max(1e-12, y2Max - y2Min) * plotRect_.height;
    };

    // Plot background & border
    dc.SetBrush(wxBrush(wxColour(255, 255, 255)));
    dc.SetPen(wxPen(wxColour(180, 190, 205), 1));
    dc.DrawRectangle(plotRect_);

    // Grid & ticks
    dc.SetFont(smallFont);
    dc.SetTextForeground(wxColour(65, 75, 90));
    wxPen gridPen(wxColour(228, 233, 240), 1, wxPENSTYLE_DOT);

    // X grid
    {
        int lastXLabelRight = -10000;
        const wxPen majorLogPen(wxColour(210, 218, 228), 1);
        for (const auto& t : xTicks) {
            int px = static_cast<int>(std::llround(mapXFn(t.value)));
            if (px < plotRect_.x - 1 || px > plotRect_.GetRight() + 1) continue;
            dc.SetPen((cfg_.logX && t.major) ? majorLogPen : gridPen);
            dc.DrawLine(px, plotRect_.y, px, plotRect_.GetBottom());
            if (!t.label.empty()) {
                wxString lbl = wxString::FromUTF8(t.label.c_str());
                wxSize esz = dc.GetTextExtent(lbl);
                int tx = px - esz.x / 2;
                if (tx >= lastXLabelRight + 6 && tx >= 2 && tx + esz.x <= width - 2) {
                    dc.DrawText(lbl, tx, plotRect_.GetBottom() + 4);
                    lastXLabelRight = tx + esz.x;
                }
            }
        }
    }

    // Y1 grid
    {
        int lastY1LabelTop = 1000000;
        const wxPen majorLogPen(wxColour(210, 218, 228), 1);
        for (const auto& t : y1Ticks) {
            int py = static_cast<int>(std::llround(mapY1(t.value)));
            dc.SetPen((cfg_.logY1 && t.major) ? majorLogPen : gridPen);
            dc.DrawLine(plotRect_.x, py, plotRect_.GetRight(), py);
            if (!t.label.empty()) {
                wxString lbl = wxString::FromUTF8(t.label.c_str());
                wxSize esz = dc.GetTextExtent(lbl);
                int ty = py - esz.y / 2;
                if (ty + esz.y + 2 <= lastY1LabelTop) {
                    dc.DrawText(lbl, plotRect_.x - esz.x - gapTickToAxis, ty);
                    lastY1LabelTop = ty;
                }
            }
        }
    }

    // Y2 ticks
    if (cfg_.hasY2) {
        int lastY2LabelTop = 1000000;
        dc.SetTextForeground(wxColour(180, 90, 20));
        for (const auto& t : y2Ticks) {
            if (t.label.empty()) continue;
            int py = static_cast<int>(std::llround(mapY2(t.value)));
            wxString lbl = wxString::FromUTF8(t.label.c_str());
            wxSize esz = dc.GetTextExtent(lbl);
            int ty = py - esz.y / 2;
            if (ty + esz.y + 2 <= lastY2LabelTop) {
                dc.DrawText(lbl, plotRect_.GetRight() + gapTickToAxis, ty);
                lastY2LabelTop = ty;
            }
        }
    }

    // Axis labels
    dc.SetFont(labelFont);
    dc.SetTextForeground(wxColour(35, 45, 60));
    wxSize xLblSz = dc.GetTextExtent(cfg_.xLabel);
    dc.DrawText(cfg_.xLabel, plotRect_.x + (plotRect_.width - xLblSz.x) / 2, height - axisTitleH - 4);
    if (!cfg_.y1Label.empty()) {
        wxSize y1LblSz = dc.GetTextExtent(cfg_.y1Label);
        int y1TitleX = std::max(2, plotRect_.x - gapTickToAxis - maxY1TickW - gapTitleToTick - axisTitleH);
        dc.DrawRotatedText(cfg_.y1Label, y1TitleX, plotRect_.y + (plotRect_.height + y1LblSz.x) / 2, 90.0);
    }
    if (cfg_.hasY2 && !cfg_.y2Label.empty()) {
        dc.SetTextForeground(wxColour(180, 90, 20));
        wxSize y2LblSz = dc.GetTextExtent(cfg_.y2Label);
        int y2TitleX = std::min(width - axisTitleH - 2, plotRect_.GetRight() + gapTickToAxis + maxY2TickW + gapTitleToTick);
        dc.DrawRotatedText(cfg_.y2Label, y2TitleX, plotRect_.y + (plotRect_.height + y2LblSz.x) / 2, 90.0);
    }

    // Draw series clipped to plotRect_
    dc.SetClippingRegion(plotRect_);
    std::unique_ptr<wxGraphicsContext> gc = createGraphicsContext(dc);

    // Draw Time Domain Gate / Highlight Band overlay behind curves
    if (cfg_.highlightBand.enabled) {
        double bx0 = std::min(cfg_.highlightBand.xStart, cfg_.highlightBand.xStop);
        double bx1 = std::max(cfg_.highlightBand.xStart, cfg_.highlightBand.xStop);
        double px0 = mapXFn(bx0);
        double px1 = mapXFn(bx1);
        double cl0 = std::clamp(px0, static_cast<double>(plotRect_.x), static_cast<double>(plotRect_.GetRight()));
        double cl1 = std::clamp(px1, static_cast<double>(plotRect_.x), static_cast<double>(plotRect_.GetRight()));

        if (gc) {
            if (cl1 > cl0) {
                gc->SetBrush(wxBrush(cfg_.highlightBand.fillColor));
                gc->SetPen(*wxTRANSPARENT_PEN);
                gc->DrawRectangle(cl0, plotRect_.y, cl1 - cl0, plotRect_.height);
            }
            gc->SetPen(wxPen(cfg_.highlightBand.borderColor, 2));
            if (px0 >= plotRect_.x - 1 && px0 <= plotRect_.GetRight() + 1) {
                gc->StrokeLine(px0, plotRect_.y, px0, plotRect_.GetBottom());
            }
            if (px1 >= plotRect_.x - 1 && px1 <= plotRect_.GetRight() + 1) {
                gc->StrokeLine(px1, plotRect_.y, px1, plotRect_.GetBottom());
            }
        } else {
            if (cl1 > cl0) {
                wxColour soft(
                    static_cast<unsigned char>((cfg_.highlightBand.fillColor.Red() + 255 * 3) / 4),
                    static_cast<unsigned char>((cfg_.highlightBand.fillColor.Green() + 255 * 3) / 4),
                    static_cast<unsigned char>((cfg_.highlightBand.fillColor.Blue() + 255 * 3) / 4));
                dc.SetBrush(wxBrush(soft));
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.DrawRectangle(
                    static_cast<int>(std::llround(cl0)),
                    plotRect_.y,
                    std::max(1, static_cast<int>(std::llround(cl1 - cl0))),
                    plotRect_.height);
            }
            dc.SetPen(wxPen(cfg_.highlightBand.borderColor, 2));
            int ix0 = static_cast<int>(std::llround(px0));
            int ix1 = static_cast<int>(std::llround(px1));
            if (ix0 >= plotRect_.x - 1 && ix0 <= plotRect_.GetRight() + 1) {
                dc.DrawLine(ix0, plotRect_.y, ix0, plotRect_.GetBottom());
            }
            if (ix1 >= plotRect_.x - 1 && ix1 <= plotRect_.GetRight() + 1) {
                dc.DrawLine(ix1, plotRect_.y, ix1, plotRect_.GetBottom());
            }
        }

        if (cfg_.highlightBand.draggable) {
            const int cy = plotRect_.y + plotRect_.height / 2;
            const int hw = 4;
            const int hh = 10;
            auto drawHandle = [&](double px) {
                int ix = static_cast<int>(std::llround(px));
                if (ix < plotRect_.x - 2 || ix > plotRect_.GetRight() + 2) return;
                dc.SetBrush(wxBrush(cfg_.highlightBand.borderColor));
                dc.SetPen(wxPen(*wxWHITE, 1));
                dc.DrawRectangle(ix - hw, cy - hh, hw * 2 + 1, hh * 2 + 1);
                dc.SetPen(wxPen(*wxWHITE, 1));
                dc.DrawLine(ix, cy - hh + 3, ix, cy + hh - 2);
            };
            drawHandle(px0);
            drawHandle(px1);
        }
    }

    for (const auto& s : series_) {
        size_t n = std::min(s.x.size(), s.y.size());
        if (n < 2) continue;

        if (gc) {
            wxGraphicsPath path = gc->CreatePath();
            bool started = false;
            for (size_t i = 0; i < n; ++i) {
                double xv = s.x[i];
                double yv = s.y[i];
                if (!std::isfinite(xv) || !std::isfinite(yv)) {
                    started = false;
                    continue;
                }
                if ((cfg_.logX && xv <= 0.0) || (!s.secondaryY && cfg_.logY1 && yv <= 0.0)) {
                    started = false;
                    continue;
                }
                double px = mapXFn(xv);
                double py = (s.secondaryY && cfg_.hasY2) ? mapY2(yv) : mapY1(yv);
                if (!started) {
                    path.MoveToPoint(px, py);
                    started = true;
                } else {
                    path.AddLineToPoint(px, py);
                }
            }
            wxPen pen(s.color, s.lineWidth, s.dashed ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID);
            gc->SetPen(pen);
            gc->StrokePath(path);
        } else {
            dc.SetPen(wxPen(s.color, s.lineWidth, s.dashed ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID));
            wxPoint prevPt;
            bool hasPrev = false;
            for (size_t i = 0; i < n; ++i) {
                double xv = s.x[i];
                double yv = s.y[i];
                if (!std::isfinite(xv) || !std::isfinite(yv)) {
                    hasPrev = false;
                    continue;
                }
                if ((cfg_.logX && xv <= 0.0) || (!s.secondaryY && cfg_.logY1 && yv <= 0.0)) {
                    hasPrev = false;
                    continue;
                }
                wxPoint cur(
                    static_cast<int>(std::llround(mapXFn(xv))),
                    static_cast<int>(std::llround((s.secondaryY && cfg_.hasY2) ? mapY2(yv) : mapY1(yv))));
                if (hasPrev) {
                    dc.DrawLine(prevPt, cur);
                }
                prevPt = cur;
                hasPrev = true;
            }
        }
    }

    // Draw markers
    dc.SetFont(smallFont);
    int readoutY = plotRect_.y + 6;
    for (size_t mi = 0; mi < markers_.size(); ++mi) {
        const auto& m = markers_[mi];
        if (!m.active || series_.empty() || series_[0].x.empty()) continue;
        double mx = std::clamp(m.x, xMin, xMax);
        int px = static_cast<int>(std::llround(mapXFn(mx)));
        dc.SetPen(wxPen(m.color, (static_cast<int>(mi) == activeMarker_) ? 2 : 1, wxPENSTYLE_DOT));
        dc.DrawLine(px, plotRect_.y, px, plotRect_.GetBottom());

        std::ostringstream oss;
        oss.imbue(std::locale::classic());
        oss << "M" << (mi + 1) << " @ " << formatMarkerValue(mx, cfg_.logX, xMax - xMin, false);
        for (const auto& s : series_) {
            if (s.dashed) continue;
            double yVal = interpYAtX(s.x, s.y, mx);
            if (!std::isfinite(yVal)) continue;
            int py = static_cast<int>(std::llround((s.secondaryY && cfg_.hasY2) ? mapY2(yVal) : mapY1(yVal)));
            dc.SetBrush(wxBrush(m.color));
            dc.SetPen(wxPen(*wxWHITE, 1));
            dc.DrawCircle(px, py, 4);
            const double ySpan = (s.secondaryY && cfg_.hasY2) ? (y2Max - y2Min) : (y1Max - y1Min);
            const bool yLog = !s.secondaryY && cfg_.logY1;
            const bool yFixed = !s.secondaryY && cfg_.y1PreferFixed;
            oss << " | " << s.name.ToUTF8() << "=" << formatMarkerValue(yVal, yLog, ySpan, yFixed);
        }
        wxString txt = wxString::FromUTF8(oss.str().c_str());
        wxSize tsz = dc.GetTextExtent(txt);
        dc.SetBrush(wxBrush(wxColour(255, 255, 255, 225)));
        dc.SetPen(wxPen(m.color, 1));
        dc.DrawRectangle(plotRect_.x + 6, readoutY - 1, tsz.x + 8, tsz.y + 3);
        dc.SetTextForeground(m.color);
        dc.DrawText(txt, plotRect_.x + 10, readoutY);
        readoutY += tsz.y + 5;
    }

    dc.DestroyClippingRegion();

    // Legend (top-right)
    if (!series_.empty()) {
        dc.SetFont(smallFont);
        int ly = plotRect_.y + 6;
        int maxW = 0;
        for (const auto& s : series_) {
            maxW = std::max(maxW, dc.GetTextExtent(s.name).x);
        }
        int boxW = maxW + 34;
        int boxX = plotRect_.GetRight() - boxW - 8;
        int boxH = static_cast<int>(series_.size()) * 16 + 6;
        dc.SetBrush(wxBrush(wxColour(255, 255, 255)));
        dc.SetPen(wxPen(wxColour(200, 208, 218), 1));
        dc.DrawRectangle(boxX, ly - 2, boxW, boxH);
        for (const auto& s : series_) {
            dc.SetPen(wxPen(s.color, 2, s.dashed ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID));
            dc.DrawLine(boxX + 6, ly + 7, boxX + 24, ly + 7);
            dc.SetTextForeground(wxColour(30, 35, 45));
            dc.DrawText(s.name, boxX + 28, ly);
            ly += 16;
        }
    }

    if (cfg_.activeBorder && width > 4 && height > 4) {
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.SetPen(wxPen(cfg_.activeBorderColor, 2));
        dc.DrawRectangle(1, 1, width - 2, height - 2);
    }
}

double XYPlotPanel::mapX(double xv) const {
    if (cfg_.logX) {
        double lx0 = std::log10(std::max(1e-12, xMin_));
        double lx1 = std::log10(std::max(1e-12, xMax_));
        double lx = std::log10(std::max(1e-12, xv));
        return plotRect_.x + (lx - lx0) / std::max(1e-9, lx1 - lx0) * plotRect_.width;
    }
    return plotRect_.x + (xv - xMin_) / std::max(1e-12, xMax_ - xMin_) * plotRect_.width;
}

double XYPlotPanel::unmapX(int px) const {
    if (plotRect_.width <= 0) return xMin_;
    double frac = std::clamp(
        static_cast<double>(px - plotRect_.x) / static_cast<double>(plotRect_.width),
        0.0,
        1.0);
    if (cfg_.logX) {
        double lx0 = std::log10(std::max(1e-12, xMin_));
        double lx1 = std::log10(std::max(1e-12, xMax_));
        return std::pow(10.0, lx0 + frac * (lx1 - lx0));
    }
    return xMin_ + frac * (xMax_ - xMin_);
}

XYPlotPanel::DragMode XYPlotPanel::hitTestBand(int px) const {
    if (!cfg_.highlightBand.enabled || !cfg_.highlightBand.draggable) {
        return DragMode::None;
    }
    double px0 = mapX(std::min(cfg_.highlightBand.xStart, cfg_.highlightBand.xStop));
    double px1 = mapX(std::max(cfg_.highlightBand.xStart, cfg_.highlightBand.xStop));
    const double tol = static_cast<double>(FromDIP(8));
    double d0 = std::abs(static_cast<double>(px) - px0);
    double d1 = std::abs(static_cast<double>(px) - px1);
    if (d0 <= tol && d1 <= tol) {
        return (d0 <= d1) ? DragMode::BandStart : DragMode::BandStop;
    }
    if (d0 <= tol) return DragMode::BandStart;
    if (d1 <= tol) return DragMode::BandStop;
    if (static_cast<double>(px) > px0 && static_cast<double>(px) < px1) {
        return DragMode::BandMove;
    }
    return DragMode::None;
}

void XYPlotPanel::updateMarkerFromPixel(int px) {
    if (plotRect_.width <= 0 || series_.empty() || series_[0].x.empty()) return;
    double newX = unmapX(px);
    markers_[activeMarker_].active = true;
    markers_[activeMarker_].x = newX;
    Refresh(false);
    if (onMarkerChanged_) {
        onMarkerChanged_(activeMarker_, newX);
    }
}

void XYPlotPanel::updateBandFromPixel(int px) {
    if (plotRect_.width <= 0) return;
    double curX = unmapX(px);
    double minSpan = std::max(1e-6, (xMax_ - xMin_) * 0.005);
    double newStart = cfg_.highlightBand.xStart;
    double newStop = cfg_.highlightBand.xStop;

    if (dragMode_ == DragMode::BandStart) {
        newStart = std::min(curX, newStop - minSpan);
        newStart = std::max(newStart, xMin_);
    } else if (dragMode_ == DragMode::BandStop) {
        newStop = std::max(curX, newStart + minSpan);
        newStop = std::min(newStop, xMax_);
    } else if (dragMode_ == DragMode::BandMove) {
        double span = std::max(minSpan, dragOrigStop_ - dragOrigStart_);
        double delta = curX - dragAnchorX_;
        newStart = dragOrigStart_ + delta;
        if (newStart < xMin_) newStart = xMin_;
        if (newStart + span > xMax_) newStart = std::max(xMin_, xMax_ - span);
        newStop = newStart + span;
    }

    cfg_.highlightBand.xStart = newStart;
    cfg_.highlightBand.xStop = newStop;
    Refresh(false);
    if (onBandChanging_) {
        onBandChanging_(newStart, newStop);
    }
}

void XYPlotPanel::onMouseDown(wxMouseEvent& evt) {
    if (onActivated_) {
        onActivated_();
    }
    if (!plotRect_.Contains(evt.GetPosition())) return;
    DragMode bandHit = hitTestBand(evt.GetX());
    if (bandHit != DragMode::None) {
        dragMode_ = bandHit;
        dragAnchorX_ = unmapX(evt.GetX());
        dragOrigStart_ = std::min(cfg_.highlightBand.xStart, cfg_.highlightBand.xStop);
        dragOrigStop_ = std::max(cfg_.highlightBand.xStart, cfg_.highlightBand.xStop);
        CaptureMouse();
        updateBandFromPixel(evt.GetX());
    } else {
        if (evt.ShiftDown()) {
            int nextSlot = -1;
            for (int i = 0; i < static_cast<int>(markers_.size()); ++i) {
                if (!markers_[i].active) {
                    nextSlot = i;
                    break;
                }
            }
            if (nextSlot < 0) {
                nextSlot = (activeMarker_ + 1) % static_cast<int>(markers_.size());
            }
            activeMarker_ = nextSlot;
        } else {
            double bestDist = static_cast<double>(FromDIP(10));
            int hitIdx = -1;
            for (int i = 0; i < static_cast<int>(markers_.size()); ++i) {
                if (!markers_[i].active) continue;
                double d = std::abs(mapX(markers_[i].x) - static_cast<double>(evt.GetX()));
                if (d <= bestDist) {
                    bestDist = d;
                    hitIdx = i;
                }
            }
            if (hitIdx >= 0) {
                activeMarker_ = hitIdx;
            }
        }
        dragMode_ = DragMode::Marker;
        CaptureMouse();
        updateMarkerFromPixel(evt.GetX());
    }
}

void XYPlotPanel::onMouseMove(wxMouseEvent& evt) {
    if (dragMode_ == DragMode::Marker) {
        updateMarkerFromPixel(evt.GetX());
        return;
    }
    if (dragMode_ == DragMode::BandStart ||
        dragMode_ == DragMode::BandStop ||
        dragMode_ == DragMode::BandMove) {
        updateBandFromPixel(evt.GetX());
        return;
    }
    if (plotRect_.Contains(evt.GetPosition())) {
        DragMode hover = hitTestBand(evt.GetX());
        if (hover == DragMode::BandStart || hover == DragMode::BandStop) {
            SetCursor(wxCursor(wxCURSOR_SIZEWE));
        } else if (hover == DragMode::BandMove) {
            SetCursor(wxCursor(wxCURSOR_SIZING));
        } else {
            SetCursor(wxNullCursor);
        }
    } else {
        SetCursor(wxNullCursor);
    }
}

void XYPlotPanel::onMouseUp(wxMouseEvent&) {
    if (dragMode_ != DragMode::None) {
        bool wasBand = (dragMode_ == DragMode::BandStart ||
                        dragMode_ == DragMode::BandStop ||
                        dragMode_ == DragMode::BandMove);
        dragMode_ = DragMode::None;
        if (HasCapture()) {
            ReleaseMouse();
        }
        if (wasBand && onBandFinished_) {
            onBandFinished_(cfg_.highlightBand.xStart, cfg_.highlightBand.xStop);
        }
    }
}

void XYPlotPanel::onRightDown(wxMouseEvent& evt) {
    int rmIdx = -1;
    double bestDist = static_cast<double>(FromDIP(16));
    for (int i = 1; i < static_cast<int>(markers_.size()); ++i) {
        if (!markers_[i].active) continue;
        double d = std::abs(mapX(markers_[i].x) - static_cast<double>(evt.GetX()));
        if (d <= bestDist) {
            bestDist = d;
            rmIdx = i;
        }
    }
    if (rmIdx < 0 && activeMarker_ > 0) {
        rmIdx = activeMarker_;
    }
    if (rmIdx > 0) {
        markers_[rmIdx].active = false;
        activeMarker_ = 0;
        Refresh(false);
        if (onMarkerChanged_) {
            onMarkerChanged_(activeMarker_, markers_[activeMarker_].x);
        }
    }
}

void XYPlotPanel::onMouseCaptureLost(wxMouseCaptureLostEvent&) {
    dragMode_ = DragMode::None;
    SetCursor(wxNullCursor);
}

// ============================================================================
// SmithChartPanel
// ============================================================================

wxBEGIN_EVENT_TABLE(SmithChartPanel, wxPanel)
    EVT_PAINT(SmithChartPanel::onPaint)
    EVT_LEFT_DOWN(SmithChartPanel::onMouseDown)
    EVT_MOTION(SmithChartPanel::onMouseMove)
    EVT_LEFT_UP(SmithChartPanel::onMouseUp)
    EVT_MOUSE_CAPTURE_LOST(SmithChartPanel::onMouseCaptureLost)
wxEND_EVENT_TABLE()

SmithChartPanel::SmithChartPanel(wxWindow* parent, wxWindowID id)
    : wxPanel(parent, id, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
}

void SmithChartPanel::setTitle(const wxString& title) {
    title_ = title;
    Refresh(false);
}

void SmithChartPanel::setActiveTraceLabel(const wxString& label) {
    activeLegendName_ = label;
    Refresh(false);
}

void SmithChartPanel::setData(
    const std::vector<double>& freqHz,
    const std::vector<Complex>& s11,
    const std::vector<Complex>& refS11,
    bool showRef,
    double z0) {
    freqHz_ = freqHz;
    s11_ = s11;
    refS11_ = refS11;
    showRef_ = showRef;
    z0_ = z0;
    if (s11_.empty()) {
        markerIdx_ = -1;
    } else if (markerIdx_ < 0 || markerIdx_ >= static_cast<int>(s11_.size())) {
        markerIdx_ = static_cast<int>(s11_.size() / 2);
    }
    Refresh(false);
}

void SmithChartPanel::setOverlayTraces(std::vector<SmithOverlayTrace> overlays) {
    overlays_ = std::move(overlays);
    Refresh(false);
}

void SmithChartPanel::setMarkerIndex(int idx) {
    if (!s11_.empty()) {
        markerIdx_ = std::clamp(idx, 0, static_cast<int>(s11_.size()) - 1);
        Refresh(false);
    }
}

bool SmithChartPanel::savePng(const wxString& path) {
    wxSize sz = GetClientSize();
    int w = std::max(700, sz.GetWidth());
    int h = std::max(700, sz.GetHeight());
    wxBitmap bmp(w, h, 24);
    wxMemoryDC memDc(bmp);
    renderToDC(memDc, w, h);
    memDc.SelectObject(wxNullBitmap);
    return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

void SmithChartPanel::onPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    wxSize sz = GetClientSize();
    renderToDC(dc, sz.GetWidth(), sz.GetHeight());
}

void SmithChartPanel::renderToDC(wxDC& dc, int width, int height) {
    dc.SetBackground(wxBrush(wxColour(252, 253, 255)));
    dc.Clear();

    if (width < 140 || height < 140) {
        return;
    }

    wxFont titleFont(10, wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD);
    wxFont smallFont(8, wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);

    dc.SetFont(titleFont);
    dc.SetTextForeground(wxColour(25, 32, 48));
    wxSize tsz = dc.GetTextExtent(title_);
    dc.DrawText(title_, (width - tsz.x) / 2, 10);

    const int topPad = 36;
    const int bottomPad = 48;
    const int sidePad = 24;
    radius_ = std::max(40, std::min(width - 2 * sidePad, height - topPad - bottomPad) / 2);
    cx_ = width / 2;
    cy_ = topPad + (height - topPad - bottomPad) / 2;

    std::unique_ptr<wxGraphicsContext> gc = createGraphicsContext(dc);
    if (gc) {
        // Outer circle fill
        gc->SetBrush(wxBrush(*wxWHITE));
        gc->SetPen(wxPen(wxColour(120, 130, 145), 1));
        gc->DrawEllipse(cx_ - radius_, cy_ - radius_, 2 * radius_, 2 * radius_);

        // Clip inside unit circle for grid arcs
        wxGraphicsPath clipCircle = gc->CreatePath();
        clipCircle.AddCircle(cx_, cy_, radius_);
        gc->Clip(wxRegion(wxRect(cx_ - radius_, cy_ - radius_, 2 * radius_ + 1, 2 * radius_ + 1)));

        wxPen gridPen(wxColour(214, 222, 232), 1);
        gc->SetPen(gridPen);
        gc->SetBrush(*wxTRANSPARENT_BRUSH);

        // Horizontal real axis
        gc->StrokeLine(cx_ - radius_, cy_, cx_ + radius_, cy_);

        // Constant resistance circles: center = (r/(1+r), 0), radius = 1/(1+r)
        const double rVals[] = {0.2, 0.5, 1.0, 2.0, 5.0};
        for (double r : rVals) {
            double u = r / (1.0 + r);
            double rad = 1.0 / (1.0 + r);
            double px = cx_ + u * radius_;
            double pr = rad * radius_;
            gc->DrawEllipse(px - pr, cy_ - pr, 2 * pr, 2 * pr);
        }

        // Constant reactance circles clipped to unit circle
        const double xVals[] = {0.2, 0.5, 1.0, 2.0, 5.0};
        for (double xv : xVals) {
            for (double sgn : {1.0, -1.0}) {
                double x = sgn * xv;
                double u = 1.0;
                double v = 1.0 / x;
                double rad = 1.0 / std::abs(x);
                wxGraphicsPath arc = gc->CreatePath();
                bool first = true;
                for (int k = 0; k <= 120; ++k) {
                    double th = 2.0 * kPi * k / 120.0;
                    double gu = u + rad * std::cos(th);
                    double gv = v + rad * std::sin(th);
                    if (gu * gu + gv * gv <= 1.002) {
                        double px = cx_ + gu * radius_;
                        double py = cy_ - gv * radius_;
                        if (first) {
                            arc.MoveToPoint(px, py);
                            first = false;
                        } else {
                            arc.AddLineToPoint(px, py);
                        }
                    } else {
                        first = true;
                    }
                }
                gc->StrokePath(arc);
            }
        }

        // VSWR = 2.0 circle (|Gamma| = 1/3)
        gc->SetPen(wxPen(wxColour(220, 200, 170), 1, wxPENSTYLE_SHORT_DASH));
        double v2r = radius_ / 3.0;
        gc->DrawEllipse(cx_ - v2r, cy_ - v2r, 2 * v2r, 2 * v2r);

        // Reference trace
        if (showRef_ && refS11_.size() >= 2) {
            wxGraphicsPath rpath = gc->CreatePath();
            for (size_t i = 0; i < refS11_.size(); ++i) {
                double px = cx_ + refS11_[i].real() * radius_;
                double py = cy_ - refS11_[i].imag() * radius_;
                if (i == 0) rpath.MoveToPoint(px, py);
                else rpath.AddLineToPoint(px, py);
            }
            gc->SetPen(wxPen(wxColour(150, 155, 165), 1, wxPENSTYLE_SHORT_DASH));
            gc->StrokePath(rpath);
        }

        // Overlay channel traces
        for (const auto& ov : overlays_) {
            if (ov.s11.size() < 2) continue;
            wxGraphicsPath opath = gc->CreatePath();
            for (size_t i = 0; i < ov.s11.size(); ++i) {
                double px = cx_ + ov.s11[i].real() * radius_;
                double py = cy_ - ov.s11[i].imag() * radius_;
                if (i == 0) opath.MoveToPoint(px, py);
                else opath.AddLineToPoint(px, py);
            }
            gc->SetPen(wxPen(ov.color, 2));
            gc->StrokePath(opath);
        }

        // Main S11 trace
        if (s11_.size() >= 2) {
            wxGraphicsPath path = gc->CreatePath();
            for (size_t i = 0; i < s11_.size(); ++i) {
                double px = cx_ + s11_[i].real() * radius_;
                double py = cy_ - s11_[i].imag() * radius_;
                if (i == 0) path.MoveToPoint(px, py);
                else path.AddLineToPoint(px, py);
            }
            gc->SetPen(wxPen(wxColour(0, 114, 189), 2));
            gc->StrokePath(path);
        }

        gc->ResetClip();

        // Unit circle rim again
        gc->SetBrush(*wxTRANSPARENT_BRUSH);
        gc->SetPen(wxPen(wxColour(95, 105, 120), 2));
        gc->DrawEllipse(cx_ - radius_, cy_ - radius_, 2 * radius_, 2 * radius_);
    } else {
        dc.SetBrush(wxBrush(*wxWHITE));
        dc.SetPen(wxPen(wxColour(95, 105, 120), 2));
        dc.DrawCircle(cx_, cy_, radius_);
        dc.DrawLine(cx_ - radius_, cy_, cx_ + radius_, cy_);
        for (const auto& ov : overlays_) {
            if (ov.s11.size() < 2) continue;
            dc.SetPen(wxPen(ov.color, 1));
            for (size_t i = 1; i < ov.s11.size(); ++i) {
                int x0 = cx_ + static_cast<int>(std::llround(ov.s11[i - 1].real() * radius_));
                int y0 = cy_ - static_cast<int>(std::llround(ov.s11[i - 1].imag() * radius_));
                int x1 = cx_ + static_cast<int>(std::llround(ov.s11[i].real() * radius_));
                int y1 = cy_ - static_cast<int>(std::llround(ov.s11[i].imag() * radius_));
                dc.DrawLine(x0, y0, x1, y1);
            }
        }
        if (s11_.size() >= 2) {
            dc.SetPen(wxPen(wxColour(0, 114, 189), 2));
            for (size_t i = 1; i < s11_.size(); ++i) {
                int x0 = cx_ + static_cast<int>(std::llround(s11_[i - 1].real() * radius_));
                int y0 = cy_ - static_cast<int>(std::llround(s11_[i - 1].imag() * radius_));
                int x1 = cx_ + static_cast<int>(std::llround(s11_[i].real() * radius_));
                int y1 = cy_ - static_cast<int>(std::llround(s11_[i].imag() * radius_));
                dc.DrawLine(x0, y0, x1, y1);
            }
        }
    }

    // Marker dot and readout
    if (markerIdx_ >= 0 && markerIdx_ < static_cast<int>(s11_.size())) {
        Complex g = s11_[markerIdx_];
        int mx = cx_ + static_cast<int>(std::llround(g.real() * radius_));
        int my = cy_ - static_cast<int>(std::llround(g.imag() * radius_));
        dc.SetBrush(wxBrush(wxColour(215, 38, 38)));
        dc.SetPen(wxPen(*wxWHITE, 1));
        dc.DrawCircle(mx, my, 5);

        double f = (markerIdx_ < static_cast<int>(freqHz_.size())) ? freqHz_[markerIdx_] : 0.0;
        ImpedancePoint imp = computeImpedancePoint(f, g, Complex(0, 0), ImpedanceMethod::S11_Reflection, z0_);
        double mag = std::min(std::abs(g), 0.9999);
        double vswr = (1.0 + mag) / (1.0 - mag);
        double s11Db = 20.0 * std::log10(std::max(std::abs(g), 1e-9));

        std::ostringstream oss;
        oss << formatFreq(f) << " | S11=" << std::fixed << std::setprecision(2) << s11Db
            << " dB, VSWR=" << std::setprecision(2) << vswr
            << " | Z=" << std::setprecision(2) << imp.rs << (imp.xs >= 0 ? "+j" : "-j") << std::abs(imp.xs) << " Ohm";
        if (imp.xs > 1e-6) {
            oss << " (" << formatInductance(imp.ls) << ")";
        } else if (imp.xs < -1e-6) {
            oss << " (" << formatCapacitance(imp.cs) << ")";
        }

        dc.SetFont(smallFont);
        dc.SetTextForeground(wxColour(30, 38, 52));
        wxString info = wxString::FromUTF8(oss.str().c_str());
        wxSize isz = dc.GetTextExtent(info);
        dc.DrawText(info, std::max(8, (width - isz.x) / 2), height - 28);
    }

    if (!overlays_.empty()) {
        dc.SetFont(smallFont);
        const wxString actLbl = activeLegendName_.empty() ? wxString(wxT("Active S11")) : activeLegendName_;
        const bool hasAct = (s11_.size() >= 2);
        int maxW = hasAct ? dc.GetTextExtent(actLbl).x : 0;
        for (const auto& ov : overlays_) {
            maxW = std::max(maxW, dc.GetTextExtent(ov.name).x);
        }
        const int rowCount = static_cast<int>(overlays_.size()) + (hasAct ? 1 : 0);
        int boxW = maxW + 30;
        int boxX = std::max(6, width - boxW - 8);
        int ly = topPad;
        int boxH = rowCount * 15 + 6;
        dc.SetBrush(wxBrush(wxColour(255, 255, 255)));
        dc.SetPen(wxPen(wxColour(200, 208, 218), 1));
        dc.DrawRectangle(boxX, ly - 2, boxW, boxH);
        if (hasAct) {
            dc.SetPen(wxPen(wxColour(0, 114, 189), 2));
            dc.DrawLine(boxX + 5, ly + 7, boxX + 21, ly + 7);
            dc.SetTextForeground(wxColour(30, 35, 45));
            dc.DrawText(actLbl, boxX + 25, ly);
            ly += 15;
        }
        for (const auto& ov : overlays_) {
            dc.SetPen(wxPen(ov.color, 2));
            dc.DrawLine(boxX + 5, ly + 7, boxX + 21, ly + 7);
            dc.SetTextForeground(wxColour(30, 35, 45));
            dc.DrawText(ov.name, boxX + 25, ly);
            ly += 15;
        }
    }
}

void SmithChartPanel::selectNearestFromPixel(int px, int py) {
    if (s11_.empty()) return;
    double bestDist = std::numeric_limits<double>::infinity();
    int bestIdx = -1;
    for (size_t i = 0; i < s11_.size(); ++i) {
        double sx = cx_ + s11_[i].real() * radius_;
        double sy = cy_ - s11_[i].imag() * radius_;
        double d2 = (sx - px) * (sx - px) + (sy - py) * (sy - py);
        if (d2 < bestDist) {
            bestDist = d2;
            bestIdx = static_cast<int>(i);
        }
    }
    if (bestIdx >= 0) {
        markerIdx_ = bestIdx;
        Refresh(false);
        if (onMarkerChanged_) {
            onMarkerChanged_(bestIdx);
        }
    }
}

void SmithChartPanel::onMouseDown(wxMouseEvent& evt) {
    dragging_ = true;
    CaptureMouse();
    selectNearestFromPixel(evt.GetX(), evt.GetY());
}

void SmithChartPanel::onMouseMove(wxMouseEvent& evt) {
    if (dragging_) {
        selectNearestFromPixel(evt.GetX(), evt.GetY());
    }
}

void SmithChartPanel::onMouseUp(wxMouseEvent&) {
    if (dragging_) {
        dragging_ = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
    }
}

void SmithChartPanel::onMouseCaptureLost(wxMouseCaptureLostEvent&) {
    dragging_ = false;
}

}  // namespace vna
