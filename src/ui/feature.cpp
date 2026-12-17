#include "ui/feature.h"
namespace folio {
std::vector<Feature*>& FeatureRegistry::all() { static std::vector<Feature*> v; return v; }
int FeatureRegistry::add(Feature* f) { all().push_back(f); return int(all().size()); }
}
