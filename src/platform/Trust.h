// BlindCraft - checking a downloaded program's digital signature.
// SPDX-License-Identifier: MIT
#pragma once

#include <string>

namespace bc {

struct SignatureInfo {
  enum class Status { Valid, Unsigned, Invalid, Unknown };
  Status status = Status::Unknown;
  std::string signer;  // subject name of the signing certificate, if any
};

// Asks Windows whether `path` (UTF-8) carries a valid Authenticode
// signature and who signed it. Never shows any dialog. Under Wine the
// answer is often Unknown, which callers must treat as "not verified".
SignatureInfo checkSignature(const std::string& path);

// SHA-256 of a file as 64 lowercase hex digits, or "" if it can't be read.
std::string sha256File(const std::string& path);

} // namespace bc
