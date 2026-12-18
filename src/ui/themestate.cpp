#include "ui/themestate.h"
namespace folio {
ThemeState& ThemeState::instance() { static ThemeState t; return t; }
}
