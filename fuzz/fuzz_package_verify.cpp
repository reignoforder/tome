// SPDX-License-Identifier: GPL-3.0-or-later
// A downloaded .tome package as verify_package reads it (core/package_verify):
// the zip, its tome.mod.json, the code hash and tome.sig, whatever the bytes.
// The SHA-256 is a stand-in (the real one is the OS's); a valid signature
// can't come out of random bytes either way, so this checks for crashes and
// for results that contradict each other.
#include "core/package_verify.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace {

std::string fake_sha(std::string_view data) {
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : data) {
        h ^= c;
        h *= 1099511628211ull;
    }
    char one[17];
    std::snprintf(one, sizeof(one), "%016llx", static_cast<unsigned long long>(h));
    return std::string(one) + one + one + one;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    tome::zip::Limits limits;
    limits.max_total = 16u << 20;
    limits.max_entries = 1000;
    tome::package_verify::Result r =
        tome::package_verify::analyze(std::string_view(reinterpret_cast<const char*>(data), size), fake_sha, limits);
    if (!r.ok) {
        assert(!r.error.empty());
        return 0;
    }
    assert(r.error.empty() && !r.id.empty() && !r.version.empty());
    assert(r.metadata_sha256.size() == 64);
    assert(r.code_hash.empty() || r.code_hash.size() == 64);
    // A signer only with a valid signature, which needs a hash to have signed.
    assert((r.signature == tome::package_verify::Signature::Valid) == !r.signer.empty());
    assert(r.signature != tome::package_verify::Signature::Valid || !r.code_hash.empty());
    assert((r.signature == tome::package_verify::Signature::Invalid) == !r.signature_problem.empty());
    return 0;
}
