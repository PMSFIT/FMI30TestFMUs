/*
 * Minimal ZIP archive reader used to unpack SSP packages and FMUs.
 *
 * Copyright 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "zip.h"
#include "util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * DEFLATE decompression
 *
 * A compact implementation of RFC 1951 following the structure of the
 * reference "puff" decompressor: bits are consumed one at a time and the
 * Huffman codes are decoded from the per-length symbol counts, which keeps
 * the code short at the price of some speed.  Since we only ever decompress
 * a handful of model archives at startup that trade-off is fine.
 */

typedef struct {
    const unsigned char* input;
    size_t inputSize;
    size_t inputPos;
    unsigned long bitBuffer;
    int bitCount;
    unsigned char* output;
    size_t outputSize;
    size_t outputPos;
} Inflater;

typedef struct {
    short counts[16];
    short symbols[288];
} Huffman;

static int inflateBits(Inflater* state, int need)
{
    long value = (long)state->bitBuffer;

    while (state->bitCount < need) {
        if (state->inputPos >= state->inputSize) return -1;
        value |= (long)(state->input[state->inputPos++]) << state->bitCount;
        state->bitCount += 8;
    }

    state->bitBuffer = (unsigned long)(value >> need);
    state->bitCount -= need;
    return (int)(value & ((1L << need) - 1));
}

static int huffmanBuild(Huffman* table, const short* lengths, int count)
{
    int symbol, left, offsets[16];

    for (symbol = 0; symbol < 16; symbol++) table->counts[symbol] = 0;
    for (symbol = 0; symbol < count; symbol++) table->counts[lengths[symbol]]++;
    if (table->counts[0] == count) return 0;

    left = 1;
    for (symbol = 1; symbol < 16; symbol++) {
        left <<= 1;
        left -= table->counts[symbol];
        if (left < 0) return -1;
    }

    offsets[1] = 0;
    for (symbol = 1; symbol < 15; symbol++)
        offsets[symbol + 1] = offsets[symbol] + table->counts[symbol];
    for (symbol = 0; symbol < count; symbol++)
        if (lengths[symbol] != 0) table->symbols[offsets[lengths[symbol]]++] = (short)symbol;

    return 0;
}

static int huffmanDecode(Inflater* state, const Huffman* table)
{
    int code = 0, first = 0, index = 0, length;

    for (length = 1; length <= 15; length++) {
        int bit = inflateBits(state, 1);
        int count;
        if (bit < 0) return -1;
        code |= bit;
        count = table->counts[length];
        if (code - count < first) return table->symbols[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static int inflateStored(Inflater* state)
{
    unsigned length, complement;

    state->bitBuffer = 0;
    state->bitCount = 0;

    if (state->inputPos + 4 > state->inputSize) return -1;
    length = (unsigned)state->input[state->inputPos] | ((unsigned)state->input[state->inputPos + 1] << 8);
    complement = (unsigned)state->input[state->inputPos + 2] | ((unsigned)state->input[state->inputPos + 3] << 8);
    state->inputPos += 4;
    if ((length ^ 0xFFFFu) != complement) return -1;
    if (state->inputPos + length > state->inputSize) return -1;
    if (state->outputPos + length > state->outputSize) return -1;

    memcpy(state->output + state->outputPos, state->input + state->inputPos, length);
    state->inputPos += length;
    state->outputPos += length;
    return 0;
}

static const short kLengthBase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const short kLengthExtra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const short kDistanceBase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};
static const short kDistanceExtra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

static int inflateBlock(Inflater* state, const Huffman* literals, const Huffman* distances)
{
    for (;;) {
        int symbol = huffmanDecode(state, literals);
        if (symbol < 0) return -1;

        if (symbol < 256) {
            if (state->outputPos >= state->outputSize) return -1;
            state->output[state->outputPos++] = (unsigned char)symbol;
        } else if (symbol == 256) {
            return 0;
        } else {
            int extra;
            unsigned length, distance;
            size_t source;

            symbol -= 257;
            if (symbol >= 29) return -1;
            extra = inflateBits(state, kLengthExtra[symbol]);
            if (extra < 0) return -1;
            length = (unsigned)kLengthBase[symbol] + (unsigned)extra;

            symbol = huffmanDecode(state, distances);
            if (symbol < 0 || symbol >= 30) return -1;
            extra = inflateBits(state, kDistanceExtra[symbol]);
            if (extra < 0) return -1;
            distance = (unsigned)kDistanceBase[symbol] + (unsigned)extra;

            if (distance > state->outputPos) return -1;
            if (state->outputPos + length > state->outputSize) return -1;

            source = state->outputPos - distance;
            while (length--) state->output[state->outputPos++] = state->output[source++];
        }
    }
}

static int inflateFixed(Inflater* state)
{
    static int initialized = 0;
    static Huffman literals, distances;

    if (!initialized) {
        short lengths[288];
        int symbol;
        for (symbol = 0; symbol < 144; symbol++) lengths[symbol] = 8;
        for (; symbol < 256; symbol++) lengths[symbol] = 9;
        for (; symbol < 280; symbol++) lengths[symbol] = 7;
        for (; symbol < 288; symbol++) lengths[symbol] = 8;
        if (huffmanBuild(&literals, lengths, 288) != 0) return -1;
        for (symbol = 0; symbol < 30; symbol++) lengths[symbol] = 5;
        if (huffmanBuild(&distances, lengths, 30) != 0) return -1;
        initialized = 1;
    }
    return inflateBlock(state, &literals, &distances);
}

static int inflateDynamic(Inflater* state)
{
    static const short kOrder[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    Huffman literals, distances, codeLengths;
    short lengths[288 + 30];
    int literalCount, distanceCount, codeCount, index, symbol;

    literalCount = inflateBits(state, 5);
    distanceCount = inflateBits(state, 5);
    codeCount = inflateBits(state, 4);
    if (literalCount < 0 || distanceCount < 0 || codeCount < 0) return -1;
    literalCount += 257;
    distanceCount += 1;
    codeCount += 4;
    if (literalCount > 286 || distanceCount > 30) return -1;

    for (index = 0; index < codeCount; index++) {
        int value = inflateBits(state, 3);
        if (value < 0) return -1;
        lengths[kOrder[index]] = (short)value;
    }
    for (; index < 19; index++) lengths[kOrder[index]] = 0;
    if (huffmanBuild(&codeLengths, lengths, 19) != 0) return -1;

    index = 0;
    while (index < literalCount + distanceCount) {
        symbol = huffmanDecode(state, &codeLengths);
        if (symbol < 0) return -1;
        if (symbol < 16) {
            lengths[index++] = (short)symbol;
        } else {
            int repeat, value = 0;
            if (symbol == 16) {
                if (index == 0) return -1;
                value = lengths[index - 1];
                repeat = inflateBits(state, 2);
                if (repeat < 0) return -1;
                repeat += 3;
            } else if (symbol == 17) {
                repeat = inflateBits(state, 3);
                if (repeat < 0) return -1;
                repeat += 3;
            } else {
                repeat = inflateBits(state, 7);
                if (repeat < 0) return -1;
                repeat += 11;
            }
            if (index + repeat > literalCount + distanceCount) return -1;
            while (repeat--) lengths[index++] = (short)value;
        }
    }
    if (lengths[256] == 0) return -1;

    if (huffmanBuild(&literals, lengths, literalCount) != 0) return -1;
    if (huffmanBuild(&distances, lengths + literalCount, distanceCount) != 0) return -1;

    return inflateBlock(state, &literals, &distances);
}

/* Decompress a raw deflate stream into a buffer of exactly expectedSize bytes */
static int inflateRaw(const unsigned char* input, size_t inputSize,
                      unsigned char* output, size_t expectedSize)
{
    Inflater state;
    int last, type;

    state.input = input;
    state.inputSize = inputSize;
    state.inputPos = 0;
    state.bitBuffer = 0;
    state.bitCount = 0;
    state.output = output;
    state.outputSize = expectedSize;
    state.outputPos = 0;

    do {
        int result;
        last = inflateBits(&state, 1);
        type = inflateBits(&state, 2);
        if (last < 0 || type < 0) return -1;
        if (type == 0) result = inflateStored(&state);
        else if (type == 1) result = inflateFixed(&state);
        else if (type == 2) result = inflateDynamic(&state);
        else return -1;
        if (result != 0) return -1;
    } while (!last);

    return state.outputPos == expectedSize ? 0 : -1;
}

/*
 * CRC-32 as used by the ZIP format, so that damaged archives are reported
 * rather than silently producing garbage models
 */

static unsigned long crc32Update(unsigned long crc, const unsigned char* data, size_t size)
{
    static unsigned long table[256];
    static int initialized = 0;
    size_t index;

    if (!initialized) {
        unsigned long value;
        int i, bit;
        for (i = 0; i < 256; i++) {
            value = (unsigned long)i;
            for (bit = 0; bit < 8; bit++)
                value = (value & 1) ? (0xEDB88320UL ^ (value >> 1)) : (value >> 1);
            table[i] = value;
        }
        initialized = 1;
    }

    crc ^= 0xFFFFFFFFUL;
    for (index = 0; index < size; index++)
        crc = table[(crc ^ data[index]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFUL;
}

/*
 * ZIP container handling
 */

static unsigned long readU32(const unsigned char* p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static unsigned readU16(const unsigned char* p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

static void setError(char* buffer, size_t size, const char* format, ...)
{
    va_list arguments;
    if (!buffer || size == 0) return;
    va_start(arguments, format);
    vsnprintf(buffer, size, format, arguments);
    va_end(arguments);
}

/* Reject entry names that would escape the destination directory */
static int isSafeEntryName(const char* name)
{
    const char* p;
    if (!name || !*name) return 0;
    if (name[0] == '/' || name[0] == '\\') return 0;
    if (name[1] == ':') return 0;
    for (p = name; *p; p++) {
        if ((p[0] == '.' && p[1] == '.') &&
            (p == name || p[-1] == '/' || p[-1] == '\\') &&
            (p[2] == '\0' || p[2] == '/' || p[2] == '\\'))
            return 0;
    }
    return 1;
}

static int writeEntry(const char* destDir, const char* name,
                      const unsigned char* data, size_t size,
                      char* errorBuffer, size_t errorBufferSize)
{
    char* path;
    char* directory;
    FILE* file;

    path = utilPathJoin(destDir, name);
    if (!path) {
        setError(errorBuffer, errorBufferSize, "Out of memory");
        return -1;
    }

    directory = utilDirName(path);
    if (directory) {
        utilMakeDirs(directory);
        free(directory);
    }

    file = fopen(path, "wb");
    if (!file) {
        setError(errorBuffer, errorBufferSize, "Cannot write %s", path);
        free(path);
        return -1;
    }
    if (size > 0 && fwrite(data, 1, size, file) != size) {
        setError(errorBuffer, errorBufferSize, "Cannot write %s", path);
        fclose(file);
        free(path);
        return -1;
    }
    fclose(file);
    free(path);
    return 0;
}

int zipExtract(const char* archivePath, const char* destDir, char* errorBuffer, size_t errorBufferSize)
{
    unsigned char* archive = NULL;
    size_t archiveSize = 0;
    size_t position;
    size_t directoryOffset = 0, directorySize = 0;
    unsigned long entryCount = 0, entry;
    size_t cursor;
    int found = 0;
    int status = 0;

    if (utilReadFile(archivePath, &archive, &archiveSize) != 0) {
        setError(errorBuffer, errorBufferSize, "Cannot read archive %s", archivePath);
        return -1;
    }
    if (archiveSize < 22) {
        setError(errorBuffer, errorBufferSize, "Archive %s is too short to be a ZIP file", archivePath);
        free(archive);
        return -1;
    }

    /* Locate the end of central directory record, which may be followed by a
       comment of up to 64 kByte */
    position = archiveSize - 22;
    for (;;) {
        if (readU32(archive + position) == 0x06054B50UL) {
            found = 1;
            break;
        }
        if (position == 0 || archiveSize - position > 0xFFFFu + 22) break;
        position--;
    }
    if (!found) {
        setError(errorBuffer, errorBufferSize, "No ZIP end of central directory found in %s", archivePath);
        free(archive);
        return -1;
    }

    entryCount = readU16(archive + position + 10);
    directorySize = (size_t)readU32(archive + position + 12);
    directoryOffset = (size_t)readU32(archive + position + 16);
    if (readU32(archive + position + 16) == 0xFFFFFFFFUL ||
        readU32(archive + position + 12) == 0xFFFFFFFFUL ||
        readU16(archive + position + 10) == 0xFFFFu) {
        setError(errorBuffer, errorBufferSize, "ZIP64 archives are not supported (%s)", archivePath);
        free(archive);
        return -1;
    }
    if (directoryOffset + directorySize > archiveSize) {
        setError(errorBuffer, errorBufferSize, "Corrupt central directory in %s", archivePath);
        free(archive);
        return -1;
    }

    if (utilMakeDirs(destDir) != 0) {
        setError(errorBuffer, errorBufferSize, "Cannot create directory %s", destDir);
        free(archive);
        return -1;
    }

    cursor = directoryOffset;
    for (entry = 0; entry < entryCount; entry++) {
        unsigned method, nameLength, extraLength, commentLength;
        unsigned long compressedSize, uncompressedSize, crc, localOffset;
        char* name;
        size_t dataOffset;
        unsigned char* plain = NULL;

        if (cursor + 46 > archiveSize || readU32(archive + cursor) != 0x02014B50UL) {
            setError(errorBuffer, errorBufferSize, "Corrupt central directory entry in %s", archivePath);
            status = -1;
            break;
        }
        method = readU16(archive + cursor + 10);
        crc = readU32(archive + cursor + 16);
        compressedSize = readU32(archive + cursor + 20);
        uncompressedSize = readU32(archive + cursor + 24);
        nameLength = readU16(archive + cursor + 28);
        extraLength = readU16(archive + cursor + 30);
        commentLength = readU16(archive + cursor + 32);
        localOffset = readU32(archive + cursor + 42);

        name = utilStrndup((const char*)(archive + cursor + 46), nameLength);
        cursor += 46 + nameLength + extraLength + commentLength;
        if (!name) {
            setError(errorBuffer, errorBufferSize, "Out of memory");
            status = -1;
            break;
        }

        /* Directory entries are created implicitly together with their contents */
        if (nameLength > 0 && (name[nameLength - 1] == '/' || name[nameLength - 1] == '\\')) {
            char* path = utilPathJoin(destDir, name);
            if (path) {
                utilMakeDirs(path);
                free(path);
            }
            free(name);
            continue;
        }
        if (!isSafeEntryName(name)) {
            setError(errorBuffer, errorBufferSize, "Refusing to extract unsafe entry name %s from %s", name, archivePath);
            free(name);
            status = -1;
            break;
        }

        if ((size_t)localOffset + 30 > archiveSize || readU32(archive + localOffset) != 0x04034B50UL) {
            setError(errorBuffer, errorBufferSize, "Corrupt local header for %s in %s", name, archivePath);
            free(name);
            status = -1;
            break;
        }
        dataOffset = (size_t)localOffset + 30 +
                     readU16(archive + localOffset + 26) + readU16(archive + localOffset + 28);
        if (dataOffset + compressedSize > archiveSize) {
            setError(errorBuffer, errorBufferSize, "Truncated entry %s in %s", name, archivePath);
            free(name);
            status = -1;
            break;
        }

        plain = (unsigned char*)malloc(uncompressedSize > 0 ? uncompressedSize : 1);
        if (!plain) {
            setError(errorBuffer, errorBufferSize, "Out of memory while extracting %s", name);
            free(name);
            status = -1;
            break;
        }

        if (method == 0) {
            if (compressedSize != uncompressedSize) {
                setError(errorBuffer, errorBufferSize, "Inconsistent sizes for stored entry %s in %s", name, archivePath);
                status = -1;
            } else {
                memcpy(plain, archive + dataOffset, uncompressedSize);
            }
        } else if (method == 8) {
            if (inflateRaw(archive + dataOffset, compressedSize, plain, uncompressedSize) != 0) {
                setError(errorBuffer, errorBufferSize, "Cannot decompress entry %s in %s", name, archivePath);
                status = -1;
            }
        } else {
            setError(errorBuffer, errorBufferSize, "Unsupported compression method %u for entry %s in %s", method, name, archivePath);
            status = -1;
        }

        if (status == 0 && crc32Update(0, plain, uncompressedSize) != crc) {
            setError(errorBuffer, errorBufferSize, "Checksum mismatch for entry %s in %s", name, archivePath);
            status = -1;
        }
        if (status == 0)
            status = writeEntry(destDir, name, plain, uncompressedSize, errorBuffer, errorBufferSize);

        free(plain);
        free(name);
        if (status != 0) break;
    }

    free(archive);
    return status;
}
