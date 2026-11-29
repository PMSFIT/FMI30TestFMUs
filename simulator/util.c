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

#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define MKDIR(path) _mkdir(path)
#define RMDIR(path) _rmdir(path)
#define UNLINK(path) _unlink(path)
#else
#include <dirent.h>
#include <unistd.h>
#define MKDIR(path) mkdir(path, 0777)
#define RMDIR(path) rmdir(path)
#define UNLINK(path) unlink(path)
#endif

char* utilStrdup(const char* s)
{
    if (!s) return NULL;
    return utilStrndup(s, strlen(s));
}

char* utilStrndup(const char* s, size_t n)
{
    char* result;
    if (!s) return NULL;
    result = (char*)malloc(n + 1);
    if (!result) return NULL;
    memcpy(result, s, n);
    result[n] = '\0';
    return result;
}

static int isSeparator(char c)
{
#ifdef _WIN32
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

char* utilPathJoin(const char* base, const char* leaf)
{
    size_t baseLen, leafLen;
    char* result;

    if (!base || !*base) return utilStrdup(leaf);
    if (!leaf || !*leaf) return utilStrdup(base);

    baseLen = strlen(base);
    while (baseLen > 0 && isSeparator(base[baseLen - 1])) baseLen--;
    while (*leaf && isSeparator(*leaf)) leaf++;
    leafLen = strlen(leaf);

    result = (char*)malloc(baseLen + leafLen + 2);
    if (!result) return NULL;
    memcpy(result, base, baseLen);
    result[baseLen] = '/';
    memcpy(result + baseLen + 1, leaf, leafLen + 1);
    return result;
}

char* utilDirName(const char* path)
{
    size_t len;
    if (!path) return NULL;
    len = strlen(path);
    while (len > 0 && !isSeparator(path[len - 1])) len--;
    if (len == 0) return utilStrdup(".");
    while (len > 1 && isSeparator(path[len - 1])) len--;
    return utilStrndup(path, len);
}

char* utilBaseName(const char* path)
{
    const char* start;
    size_t len;
    if (!path) return NULL;
    len = strlen(path);
    while (len > 0 && isSeparator(path[len - 1])) len--;
    start = path + len;
    while (start > path && !isSeparator(start[-1])) start--;
    return utilStrndup(start, (size_t)(path + len - start));
}

void utilNativeSeparators(char* path)
{
#ifdef _WIN32
    char* cursor;
    if (!path) return;
    for (cursor = path; *cursor; cursor++)
        if (*cursor == '/') *cursor = '\\';
#else
    /* A forward slash already is the only separator, while a backslash is a
       perfectly ordinary character in a file name that must be left alone */
    (void)path;
#endif
}

const char* utilExtension(const char* path)
{
    static char buffer[32];
    const char* dot;
    size_t i;

    buffer[0] = '\0';
    if (!path) return buffer;
    dot = strrchr(path, '.');
    if (!dot) return buffer;
    for (i = 0; dot[i + 1] && i + 1 < sizeof(buffer); i++)
        buffer[i] = (char)tolower((unsigned char)dot[i + 1]);
    buffer[i] = '\0';
    return buffer;
}

int utilMakeDirs(const char* path)
{
    char* copy;
    char* p;

    if (!path || !*path) return -1;
    if (utilDirExists(path)) return 0;

    copy = utilStrdup(path);
    if (!copy) return -1;

    /* Skip any leading root or drive specification, so that we never try to
       create the root directory itself */
    p = copy;
    if (p[0] && p[1] == ':') p += 2;
    while (isSeparator(*p)) p++;

    for (; *p; p++) {
        if (isSeparator(*p)) {
            char saved = *p;
            *p = '\0';
            if (*copy && !utilDirExists(copy)) {
                if (MKDIR(copy) != 0 && !utilDirExists(copy)) {
                    free(copy);
                    return -1;
                }
            }
            *p = saved;
        }
    }
    if (MKDIR(copy) != 0 && !utilDirExists(copy)) {
        free(copy);
        return -1;
    }
    free(copy);
    return 0;
}

int utilMakeTempDir(const char* prefix, char** out)
{
    char base[1024];
    size_t baseLength;
    unsigned long counter;

    *out = NULL;

#ifdef _WIN32
    if (GetTempPathA((DWORD)sizeof(base), base) == 0) return -1;
#else
    {
        const char* tmp = getenv("TMPDIR");
        if (!tmp || !*tmp) tmp = "/tmp";
        snprintf(base, sizeof(base), "%s", tmp);
    }
#endif

    /* The system temporary directory is reported with a trailing separator on
       some platforms, which would otherwise be doubled up below */
    baseLength = strlen(base);
    while (baseLength > 0 && isSeparator(base[baseLength - 1])) base[--baseLength] = '\0';

    for (counter = 0; counter < 10000; counter++) {
        char candidate[1200];
#ifdef _WIN32
        unsigned long pid = (unsigned long)GetCurrentProcessId();
#else
        unsigned long pid = (unsigned long)getpid();
#endif
        snprintf(candidate, sizeof(candidate), "%s/%s-%lu-%lu", base, prefix ? prefix : "tmp", pid, counter);
        if (utilDirExists(candidate) || utilFileExists(candidate)) continue;
        if (utilMakeDirs(candidate) != 0) continue;
        *out = utilStrdup(candidate);
        return *out ? 0 : -1;
    }
    return -1;
}

int utilFileExists(const char* path)
{
    struct stat info;
    if (!path) return 0;
    if (stat(path, &info) != 0) return 0;
    return (info.st_mode & S_IFMT) == S_IFREG;
}

int utilDirExists(const char* path)
{
    struct stat info;
    if (!path) return 0;
    if (stat(path, &info) != 0) return 0;
    return (info.st_mode & S_IFMT) == S_IFDIR;
}

int utilRemoveTree(const char* path)
{
    if (!path) return -1;
    if (utilFileExists(path)) return UNLINK(path);
    if (!utilDirExists(path)) return 0;

#ifdef _WIN32
    {
        WIN32_FIND_DATAA entry;
        HANDLE find;
        char pattern[2048];
        snprintf(pattern, sizeof(pattern), "%s\\*", path);
        find = FindFirstFileA(pattern, &entry);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                char* child;
                if (strcmp(entry.cFileName, ".") == 0 || strcmp(entry.cFileName, "..") == 0)
                    continue;
                child = utilPathJoin(path, entry.cFileName);
                if (child) {
                    utilRemoveTree(child);
                    free(child);
                }
            } while (FindNextFileA(find, &entry));
            FindClose(find);
        }
    }
#else
    {
        DIR* dir = opendir(path);
        struct dirent* entry;
        if (dir) {
            while ((entry = readdir(dir)) != NULL) {
                char* child;
                if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                    continue;
                child = utilPathJoin(path, entry->d_name);
                if (child) {
                    utilRemoveTree(child);
                    free(child);
                }
            }
            closedir(dir);
        }
    }
#endif
    return RMDIR(path);
}

int utilReadFile(const char* path, unsigned char** data, size_t* size)
{
    FILE* file;
    long length;
    unsigned char* buffer;

    *data = NULL;
    *size = 0;

    file = fopen(path, "rb");
    if (!file) return -1;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return -1; }
    length = ftell(file);
    if (length < 0) { fclose(file); return -1; }
    if (fseek(file, 0, SEEK_SET) != 0) { fclose(file); return -1; }

    buffer = (unsigned char*)malloc((size_t)length + 1);
    if (!buffer) { fclose(file); return -1; }
    if (length > 0 && fread(buffer, 1, (size_t)length, file) != (size_t)length) {
        free(buffer);
        fclose(file);
        return -1;
    }
    fclose(file);
    buffer[length] = '\0';
    *data = buffer;
    *size = (size_t)length;
    return 0;
}
