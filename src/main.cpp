#include "main_frame.hpp"

#include <wx/app.h>
#include <wx/image.h>

namespace vna {

class VnaApp : public wxApp {
public:
    bool OnInit() override {
        SetAppName(wxT("NanoLiteVNA"));
        SetAppDisplayName(wxT("NanoLite VNA Suite"));
        wxInitAllImageHandlers();

        for (int i = 1; i < argc; ++i) {
            if (argv[i] == wxT("--smoke-test")) {
                smokeTest_ = true;
            }
        }

        auto* frame = new MainFrame(tr(StrId::AppTitle), smokeTest_);
        if (smokeTest_) {
            frame->loadSyntheticDemoForTest();
            frame->applyLanguage(Lang::EN);
            frame->applyLanguage(Lang::JA);
            smokeTestOk_ = frame->verifyOffscreenRenderForTest();
            frame->Destroy();
            return true;
        }

        frame->Show(true);
        return true;
    }

    int OnRun() override {
        if (smokeTest_) {
            return smokeTestOk_ ? 0 : 1;
        }
        return wxApp::OnRun();
    }

private:
    bool smokeTest_ = false;
    bool smokeTestOk_ = false;
};

}  // namespace vna

wxIMPLEMENT_APP(vna::VnaApp);
