// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

// `gd02 --onlinetest`: the online mode's wire protocol over loopback (no disc
// needed): handshake, clock estimate, song setup, start time, ordered inputs,
// bad data, a closed port and a goodbye. Returns the number of failed checks.
int runOnlineChecks();
