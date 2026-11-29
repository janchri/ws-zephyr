/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef WARMGUARD_ALARM_H_
#define WARMGUARD_ALARM_H_
#include <stdbool.h>
bool alarm_required(int temperature_c);
#endif
