// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <string>

// --gemtest <disc>: the highway's gem y, scale and lane x against time to
// the note (tau = note time - song time), in the highway's own 2D element
// space (x 640 the centre lane, no container offset), printed next to the
// measured tables of docs/spec/gameplay-guitar.md 14 (one player expert and
// easy, two players expert; lab conditions: no calibration, the platform
// gem offset -66 ms, no Hyperspeed), each value the lab's way: the linear
// interpolation between the two frames around tau, averaged over the frame
// phases. Fails when a point is more than 0.5 unit (y; x: plus half the
// table's step) or 0.0005 (scale) off, or one gem's y over the phases
// spreads by more than 0.5 (the spec: under 0.5 over all gems). Headless.
int runGemTest(const std::string& discPath);
