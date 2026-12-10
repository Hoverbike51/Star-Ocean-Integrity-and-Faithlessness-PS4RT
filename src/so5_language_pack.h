/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SO5_LANGUAGE_PACK_H
#define SO5_LANGUAGE_PACK_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SO5_JAPANESE_PACK "SO5-Language-ja.cpk"
#define SO5_ENGLISH_TEXT_CPK "FAI_main_ps4_LgENG_14.cpk"
#define SO5_ENGLISH_PATCH_CPK "FAI_main_ps4_LgENG_Patch.cpk"

static inline int so5_language_pack_probe(FILE *file, uint64_t size) {
    unsigned char magic[4];
    return file && size >= 6144 && size <= UINT64_C(128) * 1024 * 1024 &&
           fread(magic, 1, sizeof(magic), file) == sizeof(magic) &&
           memcmp(magic, "CPK ", sizeof(magic)) == 0;
}
#endif
