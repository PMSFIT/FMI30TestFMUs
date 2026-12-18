/*
 * Minimal XML reader for the machine generated description files of this
 * project (SSD, SSV and modelDescription.xml).
 *
 * Only element structure and attributes are retained, since none of the
 * descriptions we read carry significant character data.  Namespace prefixes
 * are stripped, so that elements and attributes can be looked up by their
 * local name irrespective of the prefix the generating tool happened to use.
 *
 * Copyright 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef FMI3SIM_XML_H
#define FMI3SIM_XML_H

#include <stddef.h>

typedef struct XmlAttribute {
    char* name;
    char* value;
    struct XmlAttribute* next;
} XmlAttribute;

typedef struct XmlElement {
    char* name;
    XmlAttribute* attributes;
    struct XmlElement* firstChild;
    struct XmlElement* lastChild;
    struct XmlElement* nextSibling;
    struct XmlElement* parent;
} XmlElement;

/* Parse an XML file, returning the root element or NULL with a message in
   errorBuffer.  The returned tree must be released with xmlFree(). */
XmlElement* xmlParseFile(const char* path, char* errorBuffer, size_t errorBufferSize);

void xmlFree(XmlElement* element);

/* Attribute value by local name, or NULL if the attribute is absent */
const char* xmlAttribute(const XmlElement* element, const char* name);

/* First child element with the given local name, or NULL */
XmlElement* xmlChild(const XmlElement* element, const char* name);

/* Next sibling element with the given local name, or NULL.  Passing NULL for
   name iterates over all sibling elements. */
XmlElement* xmlNext(const XmlElement* element, const char* name);

#endif /* FMI3SIM_XML_H */
