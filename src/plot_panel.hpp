#pragma once

#include "vna_math.hpp"

#include <functional>
#include <string>
#include <vector>
#include <wx/colour.h>
#include <wx/panel.h>
#include <wx/string.h>

namespace vna {

struct PlotSeries {
    wxString name;
    std::vector<double> x;
    std::vector<double> y;
    wxColour color{0, 114, 189};
    bool secondaryY = false;
    bool dashed = false;
    int lineWidth = 2;
};

struct PlotHighlightBand {
    bool enabled = false;
    bool draggable = false;
    double xStart = 0.0;
    double xStop = 0.0;
    wxColour fillColor{40, 180, 90, 48};
    wxColour borderColor{20, 140, 60};
};

struct PlotConfig {
    wxString title;
    wxString xLabel;
    wxString y1Label;
    wxString y2Label;
    bool logX = false;
    bool logY1 = false;
    bool hasY2 = false;
    bool autoX = true;
    double xMinFixed = 0.0;
    double xMaxFixed = 100.0;
    bool autoY1 = true;
    bool autoY2 = true;
    bool y1PreferFixed = false;
    bool activeBorder = false;
    wxColour activeBorderColor{0, 114, 189};
    double y1Min = -80.0;
    double y1Max = 10.0;
    double y2Min = -180.0;
    double y2Max = 180.0;
    PlotHighlightBand highlightBand;
};

struct PlotMarker {
    bool active = false;
    double x = 0.0;
    wxColour color{220, 40, 40};
};

class XYPlotPanel : public wxPanel {
public:
    explicit XYPlotPanel(wxWindow* parent, wxWindowID id = wxID_ANY);

    void setConfig(const PlotConfig& cfg);
    void setSeries(std::vector<PlotSeries> series);
    void clear();

    void setMarkerX(int idx, double x);
    double markerX(int idx) const;
    int activeMarkerIndex() const { return activeMarker_; }
    const std::vector<PlotMarker>& markers() const { return markers_; }
    void setMarkersState(const std::vector<PlotMarker>& markers, int activeIdx);
    void clearMarkers();

    double lastY1Min() const { return y1Min_; }
    double lastY1Max() const { return y1Max_; }
    double lastY2Min() const { return y2Min_; }
    double lastY2Max() const { return y2Max_; }
    wxRect lastPlotRect() const { return plotRect_; }

    void setMarkerCallback(std::function<void(int markerIdx, double x)> cb) {
        onMarkerChanged_ = std::move(cb);
    }
    void setHighlightBandCallbacks(
        std::function<void(double xStart, double xStop)> onChanging,
        std::function<void(double xStart, double xStop)> onFinished) {
        onBandChanging_ = std::move(onChanging);
        onBandFinished_ = std::move(onFinished);
    }
    void setActivatedCallback(std::function<void()> cb) {
        onActivated_ = std::move(cb);
    }

    bool savePng(const wxString& path);
    void renderToDC(wxDC& dc, int width, int height);

private:
    enum class DragMode {
        None,
        Marker,
        BandStart,
        BandStop,
        BandMove
    };

    void onPaint(wxPaintEvent& evt);
    void onMouseDown(wxMouseEvent& evt);
    void onMouseMove(wxMouseEvent& evt);
    void onMouseUp(wxMouseEvent& evt);
    void onRightDown(wxMouseEvent& evt);
    void onMouseCaptureLost(wxMouseCaptureLostEvent& evt);
    double mapX(double xv) const;
    double unmapX(int px) const;
    DragMode hitTestBand(int px) const;
    void updateMarkerFromPixel(int px);
    void updateBandFromPixel(int px);

    PlotConfig cfg_;
    std::vector<PlotSeries> series_;
    std::vector<PlotMarker> markers_;
    int activeMarker_ = 0;
    DragMode dragMode_ = DragMode::None;
    double dragAnchorX_ = 0.0;
    double dragOrigStart_ = 0.0;
    double dragOrigStop_ = 0.0;
    wxRect plotRect_;
    double xMin_ = 0.0;
    double xMax_ = 1.0;
    double y1Min_ = -80.0;
    double y1Max_ = 10.0;
    double y2Min_ = -180.0;
    double y2Max_ = 180.0;
    std::function<void(int, double)> onMarkerChanged_;
    std::function<void(double, double)> onBandChanging_;
    std::function<void(double, double)> onBandFinished_;
    std::function<void()> onActivated_;

    wxDECLARE_EVENT_TABLE();
};

struct SmithOverlayTrace {
    wxString name;
    std::vector<Complex> s11;
    wxColour color{13, 148, 136};
};

class SmithChartPanel : public wxPanel {
public:
    explicit SmithChartPanel(wxWindow* parent, wxWindowID id = wxID_ANY);

    void setTitle(const wxString& title);
    void setActiveTraceLabel(const wxString& label);
    void setData(
        const std::vector<double>& freqHz,
        const std::vector<Complex>& s11,
        const std::vector<Complex>& refS11,
        bool showRef,
        double z0);
    void setOverlayTraces(std::vector<SmithOverlayTrace> overlays);
    void setMarkerIndex(int idx);
    int markerIndex() const { return markerIdx_; }
    void setMarkerCallback(std::function<void(int idx)> cb) { onMarkerChanged_ = std::move(cb); }

    bool savePng(const wxString& path);
    void renderToDC(wxDC& dc, int width, int height);

private:
    void onPaint(wxPaintEvent& evt);
    void onMouseDown(wxMouseEvent& evt);
    void onMouseMove(wxMouseEvent& evt);
    void onMouseUp(wxMouseEvent& evt);
    void selectNearestFromPixel(int px, int py);
    void onMouseCaptureLost(wxMouseCaptureLostEvent& evt);

    wxString title_;
    std::vector<double> freqHz_;
    std::vector<Complex> s11_;
    std::vector<Complex> refS11_;
    std::vector<SmithOverlayTrace> overlays_;
    wxString activeLegendName_;
    bool showRef_ = false;
    double z0_ = 50.0;
    int markerIdx_ = -1;
    bool dragging_ = false;
    int cx_ = 0;
    int cy_ = 0;
    int radius_ = 100;
    std::function<void(int)> onMarkerChanged_;

    wxDECLARE_EVENT_TABLE();
};

}  // namespace vna
