// Extension point. Every feature lives in its own file under src/features/ and registers itself:
//
//   class MyFeature : public folio::Feature { ... };
//   FOLIO_FEATURE(MyFeature)
//
// install() runs once when the main window is built (add menu entries, toolbar buttons, shortcuts);
// documentOpened()/documentClosing() run for every DocumentPage (add sidebar tabs, overlays, state).
#pragma once
#include <memory>
#include <vector>

namespace folio {
class MainWindow;
class DocumentPage;

class Feature {
public:
    virtual ~Feature() = default;
    virtual const char* id() const = 0;
    virtual void install(MainWindow&) {}
    virtual void documentOpened(DocumentPage&) {}
    virtual void documentClosing(DocumentPage&) {}
};

struct FeatureRegistry {
    static std::vector<Feature*>& all();
    static int add(Feature* f);
};
} // namespace folio

#define FOLIO_FEATURE(Cls) static Cls g_feature_##Cls; static const int g_feature_reg_##Cls = ::folio::FeatureRegistry::add(&g_feature_##Cls);
