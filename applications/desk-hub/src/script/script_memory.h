/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SCRIPT_MEMORY_H_
#define DESK_HUB_SCRIPT_MEMORY_H_
/* Keep the Lua heap, source snapshot and canvas in external RAM on the board. */
#ifdef CONFIG_DESK_HUB_SCRIPT_EXTERNAL_RAM
#define SCRIPT_RAM __attribute__((section(".ext_ram.bss"), aligned(8)))
#else
#define SCRIPT_RAM __aligned(8)
#endif
#endif
