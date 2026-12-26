// SPDX-License-Identifier: GPL-3.0-or-later
#include "package_verify.h"

#include "json.h"
#include "metadata.h"
#include "mod_state.h"
#include "package.h"
#include "signature.h"
#include "text.h"
#include "zip.h"

#include <vector>

namespace tome::package_verify {
namespace {

// The most folders deep a file may be for the mod manager to hash it
// (ModManager::code_hash): below that the mod is never allowed.
constexpr int kMaxDepth = 32;

// How many folders deep an entry is: its slashes (a directory entry's own
// trailing one counts, as the folder it is).
int folders_in(std::string_view path) {
    int count = 0;
    for (char c : path) count += c == '/';
    return count;
}

} // namespace

Result analyze(std::string_view archive, const Sha256& sha256, const zip::Limits& limits) {
    Result r;
    std::vector<zip::Entry> entries;
    if (!zip::read_directory(archive, entries, r.error, limits) || !package::check_entries(entries, r.error)) return r;

    const zip::Entry* metadata_entry = nullptr;
    const zip::Entry* signature_entry = nullptr;
    for (const zip::Entry& e : entries) {
        if (e.directory() || e.name.find('/') != std::string::npos) continue;  // only the top level
        if (text::iequals(e.name, "tome.mod.json")) metadata_entry = &e;
        if (text::iequals(e.name, signature::kFile)) signature_entry = &e;
    }
    if (!metadata_entry) {
        r.error = "no tome.mod.json in the package";
        return r;
    }
    if (!zip::extract(archive, *metadata_entry, r.metadata, r.error)) return r;

    json::Value root;
    json::ParseResult parsed = json::parse(r.metadata, root);
    if (!parsed.ok) {
        r.error = "tome.mod.json: " + parsed.error;
        return r;
    }
    ModMetadata meta;
    MetadataResult checked = parse_metadata(root, meta);
    if (!checked.ok) {
        r.error = checked.errors.empty() ? "invalid tome.mod.json" : checked.errors.front();
        return r;
    }
    r.id = meta.id;
    // As written (a "+build" part included), not as parsed.
    const json::Value* version = root.find("version");
    r.version = version && version->is_string() ? version->as_string() : meta.version.to_string();
    r.metadata_sha256 = sha256(r.metadata);
    if (r.metadata_sha256.empty()) {
        r.error = "can't compute a hash";
        return r;
    }

    // The code hash, as ModManager::code_hash makes it for the unpacked folder.
    bool complete = true;
    std::vector<mod_state::CodeFile> files;
    std::string data;
    for (const zip::Entry& e : entries) {
        if (folders_in(e.name) > kMaxDepth) complete = false;  // deeper than the mod manager hashes
        if (e.directory() || !mod_state::is_code_file(e.name)) continue;
        if (!zip::extract(archive, e, data, r.error)) return r;
        std::string sha = sha256(data);
        if (sha.empty()) {
            r.error = "can't compute a hash";
            return r;
        }
        files.push_back({e.name, std::move(sha)});
    }
    if (complete) r.code_hash = sha256(mod_state::manifest(std::move(files)));

    if (signature_entry) {
        std::string text;
        if (signature_entry->size > signature::kMaxFileSize) {
            r.signature = Signature::Invalid;
            r.signature_problem = "tome.sig is larger than " + std::to_string(signature::kMaxFileSize) + " bytes";
        } else if (!zip::extract(archive, *signature_entry, text, r.error)) {
            return r;
        } else {
            signature::Signature sig;
            std::string error;
            if (!signature::parse(text, sig, error)) {
                r.signature = Signature::Invalid;
                r.signature_problem = "tome.sig is invalid (" + error + ")";
            } else if (r.code_hash.empty() ||
                       !signature::verify(sig, signature::message(r.id, r.code_hash, r.metadata_sha256))) {
                r.signature = Signature::Invalid;
                r.signature_problem = "tome.sig doesn't match the package's files";
            } else {
                r.signature = Signature::Valid;
                r.signer = signature::encode_key(sig.key);
            }
        }
    }
    r.ok = true;
    return r;
}

} // namespace tome::package_verify
