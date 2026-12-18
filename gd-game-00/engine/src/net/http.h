// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// HTTPS GETs without a TLS library: like the launcher (gd-engine-launcher/src/
// updater.cpp) we run the system curl (/usr/bin/curl on macOS, curl on Linux,
// System32\curl.exe on Windows 10+). Android has no curl: httpGet fails there
// and the callers show their offline state. Blocking: call from a worker thread.
#include <atomic>
#include <string>

namespace gd00 {

// GETs `url` into `body` through the temporary file `tmpFile` (removed after).
// Gives up after `timeoutSec` seconds, or soon after `cancel` turns true (the
// curl process is killed). Returns false with `error` set on any failure
// (HTTP status >= 400 included).
bool httpGet(const std::string& url, const std::string& tmpFile, int timeoutSec, std::atomic<bool>* cancel,
             std::string& body, std::string& error);

// Whole-file helpers (UTF-8 paths, via SDL).
bool readFile(const std::string& path, std::string& out);
bool writeFileAtomic(const std::string& path, const std::string& data);

}  // namespace gd00
