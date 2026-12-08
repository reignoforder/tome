// SPDX-License-Identifier: GPL-3.0-or-later
// tome-mpq: list, extract and replace files in MPQ archives (maps).
//
//   tome-mpq list    <archive>
//   tome-mpq extract <archive> <name-in-archive> <output-file>
//   tome-mpq put     <archive> <name-in-archive> <input-file>   (modifies the archive)
//   tome-mpq create  <archive> <max-files>                      (a new, empty archive)
//   tome-mpq batch   <archive> [write]                          (commands on stdin)
//
// batch reads one command a line, its fields separated by tabs:
// "extract<TAB>name<TAB>output-file" or "put<TAB>name<TAB>input-file", and
// prints "ok" or "error" for each one. The archive opens read-only unless
// "write" follows it; then it is saved once at the end.
// For many files at once (one Wine start instead of one per file).
//
// A Windows program (it runs under Wine on Linux), because the rest of the
// toolchain cross-compiles too.
#include <StormLib.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

int usage() {
    std::fprintf(stderr,
                 "usage: tome-mpq list <archive>\n"
                 "       tome-mpq extract <archive> <name> <output-file>\n"
                 "       tome-mpq put <archive> <name> <input-file>\n"
                 "       tome-mpq create <archive> <max-files>\n"
                 "       tome-mpq batch <archive> [write]   (extract|put<TAB>name<TAB>file lines on stdin)\n");
    return 2;
}

int fail(const char* what, const char* detail) {
    std::fprintf(stderr, "tome-mpq: %s %s (error %u)\n", what, detail, static_cast<unsigned>(GetLastError()));
    return 1;
}

int list(HANDLE mpq) {
    SFILE_FIND_DATA fd;
    HANDLE find = SFileFindFirstFile(mpq, "*", &fd, nullptr);
    if (!find) return fail("can't enumerate files in", "archive");
    do {
        std::printf("%10u  %s\n", static_cast<unsigned>(fd.dwFileSize), fd.cFileName);
    } while (SFileFindNextFile(find, &fd));
    SFileFindClose(find);
    return 0;
}

bool put(HANDLE mpq, const char* name, const char* file) {
    return SFileAddFileEx(mpq, file, name, MPQ_FILE_COMPRESS | MPQ_FILE_REPLACEEXISTING, MPQ_COMPRESSION_ZLIB,
                          MPQ_COMPRESSION_NEXT_SAME);
}

int batch(HANDLE mpq) {
    char line[4096];
    int failed = 0;
    bool wrote = false;
    while (std::fgets(line, sizeof line, stdin)) {
        line[std::strcspn(line, "\r\n")] = 0;
        if (!line[0]) continue;
        char* name = std::strchr(line, '\t');
        char* file = name ? std::strchr(name + 1, '\t') : nullptr;
        bool ok = false;
        if (file) {
            *name++ = 0;
            *file++ = 0;
            if (std::strcmp(line, "extract") == 0) {
                ok = SFileExtractFile(mpq, name, file, SFILE_OPEN_FROM_MPQ);
            } else if (std::strcmp(line, "put") == 0) {
                if (!wrote) {
                    // As a single put does: melee maps have small hash tables.
                    DWORD max_files = SFileGetMaxFileCount(mpq);
                    SFileSetMaxFileCount(mpq, max_files < 64 ? 64 : max_files);
                }
                ok = put(mpq, name, file);
                wrote = wrote || ok;
            }
        }
        std::printf("%s\n", ok ? "ok" : "error");
        if (!ok) ++failed;
    }
    if (wrote && !SFileFlushArchive(mpq)) return fail("can't write", "archive");
    return failed ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    const char* command = argv[1];
    const char* archive = argv[2];

    if (std::strcmp(command, "create") == 0 && argc == 4) {
        HANDLE created = nullptr;
        DWORD max_files = static_cast<DWORD>(std::strtoul(argv[3], nullptr, 10));
        if (!SFileCreateArchive(archive, MPQ_CREATE_ARCHIVE_V1 | MPQ_CREATE_LISTFILE | MPQ_CREATE_ATTRIBUTES,
                                max_files < 16 ? 16 : max_files, &created)) {
            return fail("can't create", archive);
        }
        SFileCloseArchive(created);
        return 0;
    }

    bool is_batch = std::strcmp(command, "batch") == 0;
    bool writing = std::strcmp(command, "put") == 0 || (is_batch && argc == 4 && std::strcmp(argv[3], "write") == 0);
    HANDLE mpq = nullptr;
    if (!SFileOpenArchive(archive, 0, writing ? 0 : STREAM_FLAG_READ_ONLY, &mpq)) {
        return fail("can't open archive", archive);
    }

    int rc = 0;
    if (std::strcmp(command, "list") == 0 && argc == 3) {
        rc = list(mpq);
    } else if (std::strcmp(command, "extract") == 0 && argc == 5) {
        if (!SFileExtractFile(mpq, argv[3], argv[4], SFILE_OPEN_FROM_MPQ)) rc = fail("can't extract", argv[3]);
    } else if (is_batch && (argc == 3 || writing)) {
        rc = batch(mpq);
    } else if (writing && argc == 5) {
        // Melee maps have small hash tables; make room if needed.
        DWORD max_files = SFileGetMaxFileCount(mpq);
        SFileSetMaxFileCount(mpq, max_files < 64 ? 64 : max_files);
        if (!put(mpq, argv[3], argv[4])) {
            rc = fail("can't add", argv[3]);
        } else if (!SFileFlushArchive(mpq)) {
            rc = fail("can't write", archive);
        }
    } else {
        rc = usage();
    }
    SFileCloseArchive(mpq);
    return rc;
}
