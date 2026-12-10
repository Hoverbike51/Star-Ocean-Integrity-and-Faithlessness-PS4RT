/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../src/runtime.h"
#include "../src/so5_language_pack.h"
#include <assert.h>
#include <windows.h>
#include <direct.h>

static int32_t error_code;
int32_t *runtime_errno(void) { return &error_code; }
int32_t runtime_guest_errno(int e) { return e; }
uintptr_t runtime_lookup(const RuntimeExport *table, size_t count, const char *nid) {
    (void)table; (void)count; (void)nid;
    return 0;
}
static void put(const char *root, const char *name, const char *prefix, int pad) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", root, name);
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(prefix, 1, 4, f) == 4);
    for (int i = 0; i < pad; ++i) assert(fputc(0, f) == 0);
    assert(fclose(f) == 0);
}
static void check(const char *path, const char *expected) {
    char bytes[4];
    int fd = (int)runtime_file_open(path, 0, 0);
    assert(fd >= 3);
    assert(runtime_file_read(fd, bytes, 4) == 4);
    assert(memcmp(bytes, expected, 4) == 0);
    assert(runtime_file_close(fd) == 0);
}
int main(void) {
    char temp[MAX_PATH], root[MAX_PATH], user[512], path[512];
    const DWORD n = GetTempPathA(MAX_PATH, temp);
    assert(n > 0 && n < MAX_PATH);
    assert(GetTempFileNameA(temp, "s5l", 0, root));
    assert(DeleteFileA(root) && CreateDirectoryA(root, NULL));
    snprintf(user, sizeof(user), "%s/user", root);
    put(root, SO5_ENGLISH_TEXT_CPK, "BASE", 0);
    put(root, SO5_ENGLISH_PATCH_CPK, "ORIG", 0);
    put(root, SO5_JAPANESE_PACK, "CPK ", 8192);
    const char *langs[] = {"0", "1", "2", "0"};
    for (int i = 0; i < 4; ++i) {
        if (i == 3) put(root, SO5_JAPANESE_PACK, "BAD!", 8192);
        assert(_putenv_s("PS4RT_LANGUAGE", langs[i]) == 0);
        runtime_file_configure(root, user);
        assert(runtime_file_japanese_pack_active() == (i == 0));
        check("/app0/" SO5_ENGLISH_PATCH_CPK, i == 0 ? "CPK " : "ORIG");
        check("/hostapp/" SO5_ENGLISH_PATCH_CPK, i == 0 ? "CPK " : "ORIG");
        check(SO5_ENGLISH_TEXT_CPK, "BASE");
    }
    const char *files[] = {SO5_ENGLISH_TEXT_CPK, SO5_ENGLISH_PATCH_CPK, SO5_JAPANESE_PACK};
    for (int i = 0; i < 3; ++i) {
        snprintf(path, sizeof(path), "%s/%s", root, files[i]);
        assert(DeleteFileA(path));
    }
    const char *dirs[] = {"temp0", "download0", "data"};
    for (int i = 0; i < 3; ++i) {
        snprintf(path, sizeof(path), "%s/%s", user, dirs[i]);
        assert(_rmdir(path) == 0);
    }
    assert(_rmdir(user) == 0 && _rmdir(root) == 0);
    return 0;
}
