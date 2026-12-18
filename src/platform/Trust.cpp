// SPDX-License-Identifier: MIT
#include "Trust.h"

#include "Win.h"

#include <bcrypt.h>
#include <softpub.h>
#include <wincrypt.h>
#include <wintrust.h>

#include <cstdio>
#include <vector>

namespace bc {

namespace {
std::string signerOf(const std::wstring& file) {
  HCERTSTORE store = nullptr;
  HCRYPTMSG msg = nullptr;
  DWORD enc = 0, content = 0, format = 0;
  if (!CryptQueryObject(CERT_QUERY_OBJECT_FILE, file.c_str(), CERT_QUERY_CONTENT_FLAG_PKCS7_SIGNED_EMBED,
                        CERT_QUERY_FORMAT_FLAG_BINARY, 0, &enc, &content, &format, &store, &msg, nullptr))
    return {};
  std::string name;
  DWORD infoSize = 0;
  if (CryptMsgGetParam(msg, CMSG_SIGNER_INFO_PARAM, 0, nullptr, &infoSize) && infoSize) {
    std::string buf(infoSize, '\0');
    if (CryptMsgGetParam(msg, CMSG_SIGNER_INFO_PARAM, 0, &buf[0], &infoSize)) {
      auto* si = reinterpret_cast<CMSG_SIGNER_INFO*>(&buf[0]);
      CERT_INFO ci{};
      ci.Issuer = si->Issuer;
      ci.SerialNumber = si->SerialNumber;
      PCCERT_CONTEXT cert = CertFindCertificateInStore(store, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, 0,
                                                       CERT_FIND_SUBJECT_CERT, &ci, nullptr);
      if (cert) {
        wchar_t subject[256] = {};
        if (CertGetNameStringW(cert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, subject, 256) > 1)
          name = narrow(subject);
        CertFreeCertificateContext(cert);
      }
    }
  }
  if (store) CertCloseStore(store, 0);
  if (msg) CryptMsgClose(msg);
  return name;
}
}  // namespace

SignatureInfo checkSignature(const std::string& path) {
  SignatureInfo info;
  const std::wstring file = widen(path);
  WINTRUST_FILE_INFO fi{};
  fi.cbStruct = sizeof(fi);
  fi.pcwszFilePath = file.c_str();
  WINTRUST_DATA wd{};
  wd.cbStruct = sizeof(wd);
  wd.dwUIChoice = WTD_UI_NONE;
  wd.fdwRevocationChecks = WTD_REVOKE_NONE;  // offline-friendly; 2009 certificates have expired anyway
  wd.dwUnionChoice = WTD_CHOICE_FILE;
  wd.pFile = &fi;
  wd.dwStateAction = WTD_STATEACTION_VERIFY;
  GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
  const LONG rc = WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &wd);
  wd.dwStateAction = WTD_STATEACTION_CLOSE;
  WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &wd);

  info.signer = signerOf(file);
  if (rc == ERROR_SUCCESS || rc == CERT_E_EXPIRED) {
    // Old Blizzard patches were signed with certificates that expired long
    // ago; an expired but otherwise intact signature still proves the file
    // is unmodified.
    info.status = SignatureInfo::Status::Valid;
  } else if (rc == TRUST_E_NOSIGNATURE || rc == TRUST_E_SUBJECT_FORM_UNKNOWN || rc == TRUST_E_PROVIDER_UNKNOWN) {
    info.status = info.signer.empty() ? SignatureInfo::Status::Unsigned : SignatureInfo::Status::Unknown;
  } else if (rc == TRUST_E_BAD_DIGEST || rc == CRYPT_E_SECURITY_SETTINGS || rc == TRUST_E_EXPLICIT_DISTRUST) {
    info.status = SignatureInfo::Status::Invalid;
  } else {
    info.status = SignatureInfo::Status::Unknown;
  }
  return info;
}

std::string sha256File(const std::string& path) {
  FILE* f = nullptr;
  if (_wfopen_s(&f, widen(path).c_str(), L"rb") != 0 || !f) return {};
  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  std::string hex;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
      BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0) {
    std::vector<unsigned char> buf(1 << 16);
    bool ok = true;
    size_t n = 0;
    while ((n = std::fread(buf.data(), 1, buf.size(), f)) > 0)
      if (BCryptHashData(hash, buf.data(), static_cast<ULONG>(n), 0) < 0) {
        ok = false;
        break;
      }
    unsigned char digest[32];
    if (ok && !std::ferror(f) && BCryptFinishHash(hash, digest, sizeof digest, 0) >= 0) {
      static const char* digits = "0123456789abcdef";
      for (unsigned char b : digest) {
        hex += digits[b >> 4];
        hex += digits[b & 15];
      }
    }
  }
  if (hash) BCryptDestroyHash(hash);
  if (alg) BCryptCloseAlgorithmProvider(alg, 0);
  std::fclose(f);
  return hex;
}

} // namespace bc
