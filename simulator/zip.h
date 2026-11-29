/*
 * Minimal ZIP archive reader used to unpack SSP packages and FMUs.
 *
 * Only the subset of the format that is produced by the packaging steps of
 * this project (and by the usual FMU exporters) is supported: single volume
 * archives without encryption, using either stored or deflated entries.
 *
 * Copyright 2026 PMSF IT Consulting Pierre R. Mai
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef FMI3SIM_ZIP_H
#define FMI3SIM_ZIP_H

#include <stddef.h>

/* Extract the ZIP archive at archivePath into destDir, creating destDir and
   all directories of the contained entries as needed.  Returns 0 on success,
   and otherwise fills errorBuffer with a diagnostic message. */
int zipExtract(const char* archivePath, const char* destDir, char* errorBuffer, size_t errorBufferSize);

#endif /* FMI3SIM_ZIP_H */
