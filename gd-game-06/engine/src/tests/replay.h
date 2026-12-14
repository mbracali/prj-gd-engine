// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <string>

// --replay <tape.jsonl> / --replay-all <dir>: plays a tape of the original
// (docs/spec/tapes.md) through our gameplay core and stops at the first line
// whose compared fields differ. Returns 0 when every tape is identical.
int runReplay(const std::string& discPath, const std::string& tape, const std::string& folder);
