# Source files that are part of the Qt Quick UI build. Each area owns its section; add files as they are ported.
# (Widgets-era files not listed here are not compiled; they are kept until their area is ported, then deleted.)
set(FOLIO_FEATURES_SHELL
  src/features/shell_file.cpp
  src/features/shell_view.cpp
  src/features/shell_select.cpp
  src/features/view_modes.cpp
  src/features/app_prefs.cpp
)
set(FOLIO_FEATURES_VIEW
)
set(FOLIO_FEATURES_ORGANISE
)
set(FOLIO_FEATURES_ANNOTATE
)
set(FOLIO_FEATURES_FILLSIGN
  src/features/fill_ctl.cpp
  src/features/fill_feature.cpp
  src/features/fill_form_overlay.cpp
  src/features/fill_author_tool.cpp
  src/features/fill_cover_tool.cpp
  src/features/sign_actions.cpp
  src/features/sign_dialogs.cpp
  src/features/sign_place_tool.cpp
  src/features/profile_ui.cpp
)
set(FOLIO_FEATURES_EDIT
)
set(FOLIO_FEATURES_APP
)
# GUI tests (tests/gui/*.cpp) that are ported to the new shell
set(FOLIO_GUI_TESTS
  tests/gui/test_screens.cpp
  tests/gui/test_fill_form_gui.cpp
)
