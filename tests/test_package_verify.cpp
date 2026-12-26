// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/package_verify.h"
#include "core/signature.h"
#include "core/zip.h"
#include "test.h"

#include <string>
#include <vector>

using namespace tome;
using namespace tome::package_verify;

namespace {

// Not a SHA-256 (the real one needs the OS): 64 hex digits that depend on
// every byte, enough to tell what's hashed. The valid-signature path runs in
// tests/host with the real one.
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

struct File {
    std::string name, data;
};

void put16(std::string& s, uint32_t v) {
    s.push_back(static_cast<char>(v & 0xFF));
    s.push_back(static_cast<char>(v >> 8 & 0xFF));
}
void put32(std::string& s, uint32_t v) {
    put16(s, v & 0xFFFF);
    put16(s, v >> 16);
}

std::string make_zip(const std::vector<File>& files) {
    std::string out, dir;
    for (const File& f : files) {
        const uint32_t offset = static_cast<uint32_t>(out.size());
        const uint32_t crc = zip::crc32(f.data);
        put32(out, 0x04034b50); put16(out, 20); put16(out, 0); put16(out, 0); put32(out, 0);
        put32(out, crc); put32(out, static_cast<uint32_t>(f.data.size())); put32(out, static_cast<uint32_t>(f.data.size()));
        put16(out, static_cast<uint32_t>(f.name.size())); put16(out, 0);
        out += f.name;
        out += f.data;
        put32(dir, 0x02014b50); put16(dir, 20); put16(dir, 20); put16(dir, 0); put16(dir, 0); put32(dir, 0);
        put32(dir, crc); put32(dir, static_cast<uint32_t>(f.data.size())); put32(dir, static_cast<uint32_t>(f.data.size()));
        put16(dir, static_cast<uint32_t>(f.name.size())); put16(dir, 0); put16(dir, 0); put16(dir, 0); put16(dir, 0);
        put32(dir, 0); put32(dir, offset);
        dir += f.name;
    }
    const uint32_t dir_offset = static_cast<uint32_t>(out.size());
    out += dir;
    put32(out, 0x06054b50); put16(out, 0); put16(out, 0);
    put16(out, static_cast<uint32_t>(files.size())); put16(out, static_cast<uint32_t>(files.size()));
    put32(out, static_cast<uint32_t>(dir.size())); put32(out, dir_offset); put16(out, 0);
    return out;
}

const char* kMetadata = R"({"schema": 1, "id": "demo", "version": "1.2.0+build.5", "game": "*", "tome": "*", "sync": "client"})";

std::string sig_file(const std::string& key, const std::string& sig) {
    return "{\"schema\": 1, \"key\": \"" + key + "\", \"signature\": \"" + sig + "\"}";
}

} // namespace

TEST(package_verify_reads_an_unsigned_package) {
    Result r = analyze(make_zip({{"tome.mod.json", kMetadata}, {"assets/a.txt", "hello"}}), fake_sha);
    CHECK(r.ok);
    CHECK_EQ(r.id, std::string("demo"));
    CHECK_EQ(r.version, std::string("1.2.0+build.5"));  // as written
    CHECK(r.signature == Signature::None);
    CHECK(r.signer.empty());
    CHECK_EQ(r.code_hash.size(), static_cast<size_t>(64));
    CHECK_EQ(r.metadata_sha256, fake_sha(kMetadata));
    CHECK_EQ(r.metadata, std::string(kMetadata));
}

TEST(package_verify_code_hash_covers_files_but_not_the_metadata) {
    Result a = analyze(make_zip({{"tome.mod.json", kMetadata}, {"a.dll", "one"}}), fake_sha);
    Result b = analyze(make_zip({{"a.dll", "one"}, {"tome.mod.json", kMetadata}}), fake_sha);  // order doesn't matter
    Result c = analyze(make_zip({{"tome.mod.json", kMetadata}, {"a.dll", "two"}}), fake_sha);
    Result d = analyze(make_zip({{"tome.mod.json", std::string(kMetadata) + " "}, {"a.dll", "one"}}), fake_sha);
    Result e = analyze(make_zip({{"tome.mod.json", kMetadata}, {"a.dll", "one"}, {"b.txt", "x"}}), fake_sha);
    CHECK(a.ok && b.ok && c.ok && d.ok && e.ok);
    CHECK_EQ(a.code_hash, b.code_hash);
    CHECK(a.code_hash != c.code_hash);
    CHECK_EQ(a.code_hash, d.code_hash);  // tome.mod.json is signed separately
    CHECK(a.code_hash != e.code_hash);
    // The manifest is sha256sum's format, sorted by path.
    CHECK_EQ(a.code_hash, fake_sha(fake_sha("one") + "  a.dll\n"));
}

TEST(package_verify_names_are_matched_ignoring_case) {
    Result r = analyze(make_zip({{"Tome.Mod.JSON", kMetadata}, {"TOME.SIG", "{}"}, {"a.dll", "one"}}), fake_sha);
    CHECK(r.ok);
    CHECK(r.signature == Signature::Invalid);  // it found the tome.sig
    CHECK_EQ(r.code_hash, fake_sha(fake_sha("one") + "  a.dll\n"));  // neither is hashed
}

TEST(package_verify_bad_signatures_are_invalid_not_errors) {
    const std::string key(44, 'A'), sig(88, 'A');
    for (const std::string& file : {std::string("not json"), sig_file("short", "short"), sig_file(key, sig),
                                    std::string(5000, ' ')}) {
        Result r = analyze(make_zip({{"tome.mod.json", kMetadata}, {"tome.sig", file}}), fake_sha);
        CHECK(r.ok);
        CHECK(r.signature == Signature::Invalid);
        CHECK(r.signer.empty());
        CHECK(!r.signature_problem.empty());
    }
}

TEST(package_verify_deep_folders_have_no_code_hash) {
    std::string deep;
    for (int i = 0; i < 32; ++i) deep += "d/";
    Result ok = analyze(make_zip({{"tome.mod.json", kMetadata}, {deep + "f.txt", "x"}}), fake_sha);
    Result too_deep = analyze(make_zip({{"tome.mod.json", kMetadata}, {deep + "d/f.txt", "x"}}), fake_sha);
    CHECK(ok.ok && too_deep.ok);
    CHECK_EQ(ok.code_hash.size(), static_cast<size_t>(64));
    CHECK(too_deep.code_hash.empty());  // never allowed, so never signed
    // A signature can't be valid without a hash to sign.
    CHECK(analyze(make_zip({{"tome.mod.json", kMetadata}, {"tome.sig", "{}"}, {deep + "d/f.txt", "x"}}), fake_sha)
              .signature != Signature::Valid);
}

TEST(package_verify_refuses_what_is_not_a_package) {
    CHECK(!analyze("", fake_sha).ok);
    CHECK(!analyze("this is not a zip file at all", fake_sha).ok);
    Result none = analyze(make_zip({{"a.txt", "x"}}), fake_sha);
    CHECK(!none.ok);
    CHECK(!none.error.empty());
    CHECK(!analyze(make_zip({{"sub/tome.mod.json", kMetadata}}), fake_sha).ok);
    CHECK(!analyze(make_zip({{"tome.mod.json", "{not json"}}), fake_sha).ok);
    CHECK(!analyze(make_zip({{"tome.mod.json", R"({"schema": 1, "id": "X!", "version": "1.0.0"})"}}), fake_sha).ok);
    CHECK(!analyze(make_zip({{"tome.mod.json", kMetadata}, {"../evil", "x"}}), fake_sha).ok);
    Result failing = analyze(make_zip({{"tome.mod.json", kMetadata}}), [](std::string_view) { return std::string(); });
    CHECK(!failing.ok);
}
