// BlindCraft - downloading one file over HTTPS (WinHTTP).
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace bc {

struct DownloadResult {
  bool ok = false;
  int httpStatus = 0;
  std::string error;  // English, for the log
};

// Downloads `url` (https only) to `destPath` (UTF-8) through a .part file,
// following redirects. Refuses bodies larger than `maxBytes`. `progress`
// gets bytes so far and the total (-1 if unknown).
DownloadResult downloadFile(const std::wstring& url, const std::string& destPath, int64_t maxBytes,
                            const std::function<void(int64_t, int64_t)>& progress);

} // namespace bc
