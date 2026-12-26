// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// What a `.tome` package is, before it's installed (the mod API's
// verify_package, tome.h, API version 22): its tome.mod.json, the code hash
// Tome will approve it by, and who signed it, worked out from the archive
// alone, with the same rules the mod manager applies to an installed mod
// (core/mod_state.h manifest and is_code_file, core/signature.h). The
// archive is untrusted input; nothing is written anywhere.

#include "zip.h"

#include <functional>
#include <string>
#include <string_view>

namespace tome::package_verify {

// SHA-256 of bytes as 64 lowercase hex digits; "" on failure. The caller
// supplies it (the OS's provider in Tome, core stays portable).
using Sha256 = std::function<std::string(std::string_view)>;

enum class Signature { None, Valid, Invalid };

struct Result {
    bool ok = false;
    std::string error;           // why it isn't a package Tome could install; "" if ok

    std::string metadata;        // the text of tome.mod.json
    std::string metadata_sha256; // of those bytes, as tome.sig signs it
    std::string id;
    std::string version;
    // The SHA-256 of the manifest of every file but the top tome.mod.json
    // and tome.sig: what Tome approves and tome.sig signs. "" if the code
    // can't be hashed the way an installed mod's is (a folder nested deeper
    // than Tome looks): such a mod is never allowed.
    std::string code_hash;

    Signature signature = Signature::None;
    std::string signer;          // the key of a valid tome.sig (base64); "" otherwise
    std::string signature_problem;  // why a tome.sig that is there isn't honored; "" if it is or isn't there
};

// Reads `archive` (the bytes of a .tome file). ok is false, with `error`,
// for a malformed zip, one without a top tome.mod.json, an unreadable
// tome.mod.json, or a failure of `sha256`. `limits` are the zip reader's.
Result analyze(std::string_view archive, const Sha256& sha256, const zip::Limits& limits = {});

} // namespace tome::package_verify
