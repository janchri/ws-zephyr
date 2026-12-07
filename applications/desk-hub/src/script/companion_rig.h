/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_COMPANION_RIG_H_
#define DESK_HUB_COMPANION_RIG_H_

#include <lua.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RIG_MAX_KEYFRAMES 6

/** @brief Universal companion facial expressions mapped by each Lua avatar skin. */
enum rig_face {
	RIG_FACE_NORMAL = 0,
	RIG_FACE_HAPPY,
	RIG_FACE_SHOCK,
	RIG_FACE_SMUG,
	RIG_FACE_SLEEP,
	RIG_FACE_DIZZY,
	RIG_FACE_LOVE,
	RIG_FACE_BLINK,
};

/** @brief Motion style for an optional AI-invented 8x8 monochrome pixel prop. */
enum rig_prop_mode {
	RIG_PROP_NONE = 0,
	RIG_PROP_FLOAT,
	RIG_PROP_ORBIT,
	RIG_PROP_HEAD,
	RIG_PROP_FLY,
	RIG_PROP_BOUNCE,
};

/** @brief One pose keyframe on the universal 9-channel companion skeleton. */
struct rig_keyframe {
	uint16_t t;
	float x;
	float lift;
	float squash;
	float lean;
	float head;
	float arm_l;
	float arm_r;
	float extra;
	uint8_t face;
};

/** @brief Multi-keyframe animation clip with optional 8x8 pixel prop and caption. */
struct rig_clip {
	struct rig_keyframe kf[RIG_MAX_KEYFRAMES];
	uint8_t kf_count;
	uint8_t prop_rows[8];
	uint8_t prop_mode;
	char caption[40];
};

/** @brief Reset the shared rig state and 1-bit drawing buffer for a new script run. */
void companion_rig_reset(void);

/** @brief Register hub.draw (fast 1-bit primitives) and hub.rig (skeletal keyframe engine). */
void companion_rig_register_lua(lua_State *L);

/** @brief Load and start playing an AI-authored or preset keyframe clip on the active rig. */
void companion_rig_play_clip(const struct rig_clip *clip);

/** @brief Convert a face name ("normal", "happy", "shock", ...) to enum rig_face. */
uint8_t companion_rig_parse_face(const char *name);

/** @brief Convert a prop mode name ("float", "orbit", "head", "fly", "bounce") to enum
 * rig_prop_mode. */
uint8_t companion_rig_parse_prop_mode(const char *name);

/**
 * @brief Return a read-only pointer to the C 1-bit pixel grid for zero-copy LVGL blitting.
 *
 * @param[out] cols Optional pointer receiving active grid column count.
 * @param[out] rows Optional pointer receiving active grid row count.
 * @return Pointer to the @c cols * @c rows '0'/'1' buffer in PSRAM.
 */
const char *companion_rig_draw_buffer(int *cols, int *rows);

#endif /* DESK_HUB_COMPANION_RIG_H_ */
