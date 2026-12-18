/*
 * Minimal XML reader for the machine generated description files of this
 * project (SSD, SSV and modelDescription.xml).
 *
 * Copyright 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "xml.h"
#include "util.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char* data;
    size_t size;
    size_t pos;
    char* errorBuffer;
    size_t errorBufferSize;
} XmlParser;

static void xmlError(XmlParser* parser, const char* format, ...)
{
    va_list arguments;
    if (!parser->errorBuffer || parser->errorBufferSize == 0) return;
    if (parser->errorBuffer[0]) return; /* keep the first error */
    va_start(arguments, format);
    vsnprintf(parser->errorBuffer, parser->errorBufferSize, format, arguments);
    va_end(arguments);
}

static int isNameChar(char c)
{
    return isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.' || c == ':';
}

static void skipSpace(XmlParser* parser)
{
    while (parser->pos < parser->size && isspace((unsigned char)parser->data[parser->pos]))
        parser->pos++;
}

/* Resolve the XML entities that occur in the descriptions we read */
static char* decodeEntities(const char* text, size_t length)
{
    char* result = (char*)malloc(length + 1);
    size_t in = 0, out = 0;

    if (!result) return NULL;
    while (in < length) {
        if (text[in] == '&') {
            size_t end = in + 1;
            while (end < length && text[end] != ';' && end - in < 12) end++;
            if (end < length && text[end] == ';') {
                size_t nameLength = end - in - 1;
                const char* name = text + in + 1;
                if (nameLength == 3 && memcmp(name, "amp", 3) == 0) { result[out++] = '&'; in = end + 1; continue; }
                if (nameLength == 2 && memcmp(name, "lt", 2) == 0) { result[out++] = '<'; in = end + 1; continue; }
                if (nameLength == 2 && memcmp(name, "gt", 2) == 0) { result[out++] = '>'; in = end + 1; continue; }
                if (nameLength == 4 && memcmp(name, "quot", 4) == 0) { result[out++] = '"'; in = end + 1; continue; }
                if (nameLength == 4 && memcmp(name, "apos", 4) == 0) { result[out++] = '\''; in = end + 1; continue; }
                if (nameLength > 1 && name[0] == '#') {
                    unsigned long code;
                    if (name[1] == 'x' || name[1] == 'X')
                        code = strtoul(name + 2, NULL, 16);
                    else
                        code = strtoul(name + 1, NULL, 10);
                    /* Encode as UTF-8, which is what all our readers expect */
                    if (code < 0x80) {
                        result[out++] = (char)code;
                    } else if (code < 0x800) {
                        result[out++] = (char)(0xC0 | (code >> 6));
                        result[out++] = (char)(0x80 | (code & 0x3F));
                    } else {
                        result[out++] = (char)(0xE0 | (code >> 12));
                        result[out++] = (char)(0x80 | ((code >> 6) & 0x3F));
                        result[out++] = (char)(0x80 | (code & 0x3F));
                    }
                    in = end + 1;
                    continue;
                }
            }
        }
        result[out++] = text[in++];
    }
    result[out] = '\0';
    return result;
}

/* Strip any namespace prefix, since we look elements and attributes up by
   their local name only */
static char* localName(const char* name, size_t length)
{
    const char* colon = (const char*)memchr(name, ':', length);
    if (colon) {
        length -= (size_t)(colon + 1 - name);
        name = colon + 1;
    }
    return utilStrndup(name, length);
}

static void freeAttributes(XmlAttribute* attribute)
{
    while (attribute) {
        XmlAttribute* next = attribute->next;
        free(attribute->name);
        free(attribute->value);
        free(attribute);
        attribute = next;
    }
}

void xmlFree(XmlElement* element)
{
    XmlElement* child;
    if (!element) return;
    child = element->firstChild;
    while (child) {
        XmlElement* next = child->nextSibling;
        xmlFree(child);
        child = next;
    }
    freeAttributes(element->attributes);
    free(element->name);
    free(element);
}

/* Skip comments, processing instructions and declarations */
static int skipMarkupNoise(XmlParser* parser)
{
    if (parser->pos + 1 >= parser->size) return 0;
    if (parser->data[parser->pos] != '<') return 0;

    if (parser->data[parser->pos + 1] == '?') {
        const char* end = strstr(parser->data + parser->pos, "?>");
        if (!end) { xmlError(parser, "Unterminated processing instruction"); parser->pos = parser->size; return 1; }
        parser->pos = (size_t)(end - parser->data) + 2;
        return 1;
    }
    if (parser->pos + 3 < parser->size && memcmp(parser->data + parser->pos, "<!--", 4) == 0) {
        const char* end = strstr(parser->data + parser->pos + 4, "-->");
        if (!end) { xmlError(parser, "Unterminated comment"); parser->pos = parser->size; return 1; }
        parser->pos = (size_t)(end - parser->data) + 3;
        return 1;
    }
    if (parser->data[parser->pos + 1] == '!') {
        /* DOCTYPE or CDATA, both of which we simply step over */
        int depth = 0;
        while (parser->pos < parser->size) {
            char c = parser->data[parser->pos++];
            if (c == '[') depth++;
            else if (c == ']') depth--;
            else if (c == '>' && depth <= 0) break;
        }
        return 1;
    }
    return 0;
}

static XmlElement* parseElement(XmlParser* parser)
{
    XmlElement* element;
    size_t start;
    int selfClosing = 0;

    /* Consume the '<' and the element name */
    parser->pos++;
    start = parser->pos;
    while (parser->pos < parser->size && isNameChar(parser->data[parser->pos])) parser->pos++;
    if (parser->pos == start) {
        xmlError(parser, "Expected element name");
        return NULL;
    }

    element = (XmlElement*)calloc(1, sizeof(XmlElement));
    if (!element) { xmlError(parser, "Out of memory"); return NULL; }
    element->name = localName(parser->data + start, parser->pos - start);
    if (!element->name) { xmlError(parser, "Out of memory"); free(element); return NULL; }

    /* Attributes */
    for (;;) {
        size_t nameStart, nameEnd, valueStart;
        char quote;
        XmlAttribute* attribute;

        skipSpace(parser);
        if (parser->pos >= parser->size) { xmlError(parser, "Unterminated start tag <%s>", element->name); xmlFree(element); return NULL; }
        if (parser->data[parser->pos] == '/') {
            selfClosing = 1;
            parser->pos++;
            skipSpace(parser);
        }
        if (parser->pos < parser->size && parser->data[parser->pos] == '>') {
            parser->pos++;
            break;
        }
        if (selfClosing) { xmlError(parser, "Malformed start tag <%s>", element->name); xmlFree(element); return NULL; }

        nameStart = parser->pos;
        while (parser->pos < parser->size && isNameChar(parser->data[parser->pos])) parser->pos++;
        nameEnd = parser->pos;
        if (nameEnd == nameStart) { xmlError(parser, "Malformed attribute in <%s>", element->name); xmlFree(element); return NULL; }
        skipSpace(parser);
        if (parser->pos >= parser->size || parser->data[parser->pos] != '=') { xmlError(parser, "Missing = in attribute of <%s>", element->name); xmlFree(element); return NULL; }
        parser->pos++;
        skipSpace(parser);
        if (parser->pos >= parser->size || (parser->data[parser->pos] != '"' && parser->data[parser->pos] != '\'')) {
            xmlError(parser, "Unquoted attribute value in <%s>", element->name);
            xmlFree(element);
            return NULL;
        }
        quote = parser->data[parser->pos++];
        valueStart = parser->pos;
        while (parser->pos < parser->size && parser->data[parser->pos] != quote) parser->pos++;
        if (parser->pos >= parser->size) { xmlError(parser, "Unterminated attribute value in <%s>", element->name); xmlFree(element); return NULL; }

        attribute = (XmlAttribute*)calloc(1, sizeof(XmlAttribute));
        if (!attribute) { xmlError(parser, "Out of memory"); xmlFree(element); return NULL; }
        attribute->name = localName(parser->data + nameStart, nameEnd - nameStart);
        attribute->value = decodeEntities(parser->data + valueStart, parser->pos - valueStart);
        attribute->next = element->attributes;
        element->attributes = attribute;
        parser->pos++;
    }

    if (selfClosing) return element;

    /* Content: child elements only, character data is discarded */
    for (;;) {
        while (parser->pos < parser->size && parser->data[parser->pos] != '<') parser->pos++;
        if (parser->pos >= parser->size) { xmlError(parser, "Missing end tag for <%s>", element->name); xmlFree(element); return NULL; }
        if (skipMarkupNoise(parser)) continue;

        if (parser->pos + 1 < parser->size && parser->data[parser->pos + 1] == '/') {
            /* End tag, which we accept without matching the name in detail */
            while (parser->pos < parser->size && parser->data[parser->pos] != '>') parser->pos++;
            if (parser->pos < parser->size) parser->pos++;
            return element;
        }

        {
            XmlElement* child = parseElement(parser);
            if (!child) { xmlFree(element); return NULL; }
            child->parent = element;
            if (element->lastChild) element->lastChild->nextSibling = child;
            else element->firstChild = child;
            element->lastChild = child;
        }
    }
}

XmlElement* xmlParseFile(const char* path, char* errorBuffer, size_t errorBufferSize)
{
    unsigned char* data = NULL;
    size_t size = 0;
    XmlParser parser;
    XmlElement* root = NULL;

    if (errorBuffer && errorBufferSize) errorBuffer[0] = '\0';

    if (utilReadFile(path, &data, &size) != 0) {
        if (errorBuffer && errorBufferSize) snprintf(errorBuffer, errorBufferSize, "Cannot read %s", path);
        return NULL;
    }

    parser.data = (const char*)data;
    parser.size = size;
    parser.pos = 0;
    parser.errorBuffer = errorBuffer;
    parser.errorBufferSize = errorBufferSize;

    /* Skip a UTF-8 byte order mark if present */
    if (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) parser.pos = 3;

    for (;;) {
        while (parser.pos < parser.size && parser.data[parser.pos] != '<') parser.pos++;
        if (parser.pos >= parser.size) {
            xmlError(&parser, "No root element found in %s", path);
            break;
        }
        if (skipMarkupNoise(&parser)) continue;
        root = parseElement(&parser);
        break;
    }

    free(data);
    if (!root && errorBuffer && errorBufferSize && !errorBuffer[0])
        snprintf(errorBuffer, errorBufferSize, "Cannot parse %s", path);
    return root;
}

const char* xmlAttribute(const XmlElement* element, const char* name)
{
    const XmlAttribute* attribute;
    if (!element || !name) return NULL;
    for (attribute = element->attributes; attribute; attribute = attribute->next)
        if (strcmp(attribute->name, name) == 0) return attribute->value;
    return NULL;
}

XmlElement* xmlChild(const XmlElement* element, const char* name)
{
    XmlElement* child;
    if (!element) return NULL;
    for (child = element->firstChild; child; child = child->nextSibling)
        if (!name || strcmp(child->name, name) == 0) return child;
    return NULL;
}

XmlElement* xmlNext(const XmlElement* element, const char* name)
{
    XmlElement* sibling;
    if (!element) return NULL;
    for (sibling = element->nextSibling; sibling; sibling = sibling->nextSibling)
        if (!name || strcmp(sibling->name, name) == 0) return sibling;
    return NULL;
}
