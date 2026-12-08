# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# gdcore_inputs: the universal Gamepad menu's model (include/gd/core/inputs/*.h):
# controls and their sections, the INPUTS MAPPING rows per instrument type,
# the default profiles and their bindings, controller detection, and the
# Rock Band XInput drum / solo-fret decoding. Depends on SDL3 only.
gdcore_area_library(inputs
  src/controls.cpp
  src/profiles.cpp
  src/devices.cpp
  src/drums.cpp)

gdcore_add_selftest(SOURCES tests/inputs_tests.cpp)
