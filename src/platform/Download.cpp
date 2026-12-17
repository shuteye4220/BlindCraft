// SPDX-License-Identifier: MIT
#include "Download.h"

#include <filesystem>
#include <system_error>
#include <vector>

#include "../core/Text.h"
#include "Win.h"

#include <winhttp.h>

namespace bc {

namespace {
struct Handle {
  HINTERNET h = nullptr;
  ~Handle() {
    if (h) WinHttpCloseHandle(h);
  }
};

std::string lastErrorText(const char* what) {
  const DWORD e = GetLastError();
  return std::string(what) + " failed, error " + std::to_string(e);
}
}  // namespace

DownloadResult downloadFile(const std::wstring& url, const std::string& destPath, int64_t maxBytes,
                            const std::function<void(int64_t, int64_t)>& progress) {
  DownloadResult r;
  URL_COMPONENTS uc{};
  uc.dwStructSize = sizeof(uc);
  wchar_t host[256] = {}, path[2048] = {};
  uc.lpszHostName = host;
  uc.dwHostNameLength = 256;
  uc.lpszUrlPath = path;
  uc.dwUrlPathLength = 2048;
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) {
    r.error = "bad or non-https URL";
    return r;
  }
  Handle session;
  // Automatic proxy needs Windows 8.1; fall back to the system default.
  session.h = WinHttpOpen(L"BlindCraft", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                          WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h)
    session.h = WinHttpOpen(L"BlindCraft", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                            WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.h) { r.error = lastErrorText("WinHttpOpen"); return r; }
  WinHttpSetTimeouts(session.h, 15000, 15000, 30000, 60000);
  Handle conn;
  conn.h = WinHttpConnect(session.h, host, uc.nPort, 0);
  if (!conn.h) { r.error = lastErrorText("WinHttpConnect"); return r; }
  Handle req;
  req.h = WinHttpOpenRequest(conn.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                             WINHTTP_FLAG_SECURE);
  if (!req.h) { r.error = lastErrorText("WinHttpOpenRequest"); return r; }
  // Redirects are followed, but never from https down to http.
  DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
  WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
  if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(req.h, nullptr)) {
    r.error = lastErrorText("sending the request");
    return r;
  }
  DWORD status = 0, size = sizeof(status);
  WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                      &status, &size, WINHTTP_NO_HEADER_INDEX);
  r.httpStatus = static_cast<int>(status);
  if (status != 200) { r.error = "HTTP status " + std::to_string(status); return r; }
  int64_t total = -1;
  wchar_t lenBuf[32] = {};
  DWORD lenSize = sizeof(lenBuf);
  if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lenBuf, &lenSize,
                          WINHTTP_NO_HEADER_INDEX))
    total = _wtoi64(lenBuf);
  if (total > maxBytes) { r.error = "file is larger than expected"; return r; }

  namespace fs = std::filesystem;
  const fs::path dest = pathFromUtf8(destPath);
  fs::path part = dest;
  part += ".part";
  FILE* out = nullptr;
  if (_wfopen_s(&out, part.wstring().c_str(), L"wb") != 0 || !out) { r.error = "can't write " + destPath; return r; }
  std::vector<char> buf(64 * 1024);
  int64_t done = 0;
  bool ok = true;
  for (;;) {
    DWORD got = 0;
    if (!WinHttpReadData(req.h, buf.data(), static_cast<DWORD>(buf.size()), &got)) {
      r.error = lastErrorText("reading the download");
      ok = false;
      break;
    }
    if (got == 0) break;
    done += got;
    if (done > maxBytes) { r.error = "file is larger than expected"; ok = false; break; }
    if (std::fwrite(buf.data(), 1, got, out) != got) { r.error = "disk write failed"; ok = false; break; }
    if (progress) progress(done, total);
  }
  ok = (std::fclose(out) == 0) && ok;
  if (ok && total >= 0 && done != total) { r.error = "download ended early"; ok = false; }
  std::error_code ec;
  if (!ok) { fs::remove(part, ec); return r; }
  fs::remove(dest, ec);
  fs::rename(part, dest, ec);
  if (ec) { r.error = "can't rename the download"; fs::remove(part, ec); return r; }
  r.ok = true;
  return r;
}

} // namespace bc
