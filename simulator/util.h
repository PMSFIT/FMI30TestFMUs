/*
 * Small portable helpers (strings, paths, directories, files) used by the
 * command line simulator.
 *
 * Copyright 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef FMI3SIM_UTIL_H
#define FMI3SIM_UTIL_H

#include <stddef.h>

/* Duplicate a string (or the first n characters of it), NULL on allocation
   failure or NULL input */
char* utilStrdup(const char* s);
char* utilStrndup(const char* s, size_t n);

/* Concatenate two path components with a single separator in between */
char* utilPathJoin(const char* base, const char* leaf);

/* Directory and file name portions of a path, both freshly allocated */
char* utilDirName(const char* path);
char* utilBaseName(const char* path);

/* Rewrite the separators of a path in place to the ones that are native to
   the platform, which is what code outside of the simulator, such as an FMU
   resolving its resource path, expects to see */
void utilNativeSeparators(char* path);

/* Return the file name extension in lower case, or "" if there is none.  The
   result points into a static buffer and is only valid until the next call. */
const char* utilExtension(const char* path);

/* Create a directory including all missing parent directories */
int utilMakeDirs(const char* path);

/* Create a fresh directory below the system temporary directory.  The name of
   the created directory is returned in *out and must be freed by the caller. */
int utilMakeTempDir(const char* prefix, char** out);

/* Recursively remove a directory and everything below it */
int utilRemoveTree(const char* path);

/* Existence tests */
int utilFileExists(const char* path);
int utilDirExists(const char* path);

/* Read a whole file into memory, the buffer is NUL terminated for convenience
   and must be freed by the caller */
int utilReadFile(const char* path, unsigned char** data, size_t* size);

#endif /* FMI3SIM_UTIL_H */
