/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_COMPANION_RIG_H_
#define DESK_HUB_COMPANION_RIG_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct lua_State;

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
	RIG_FACE_SAD,
};

/** @brief Curated physical choreography motifs driven smoothly by C physics & easing. */
enum rig_choreo {
	RIG_CHOREO_NONE = 0,
	RIG_CHOREO_HOP_CHEER,
	RIG_CHOREO_PACE_WORRY,
	RIG_CHOREO_DROOP_SIGH,
	RIG_CHOREO_DASH_PANIC,
	RIG_CHOREO_STARTLE_JUMP,
	RIG_CHOREO_HOVER_SWOOP,
	RIG_CHOREO_PEEK_SHY,
	RIG_CHOREO_BASK_CALM,
	RIG_CHOREO_SHOW_OFF,
	RIG_CHOREO_LOOP_TWIRL,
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

/** @brief Encapsulated runtime state for one companion rig instance. */
struct companion_rig {
	float x, vx, lift, vy, prev_lift, squash, lean, head, arm_l, arm_r, extra, stride, facing;
	float flap_phase, flap, bank, twirl;
	float default_lift;
	float blend_lift, blend_squash, blend_lean, blend_head, blend_arm_l, blend_arm_r,
		blend_extra;
	int blend_age;
	int blend_dur;
	uint8_t face;
	uint8_t active_choreo;
	int frame;
	int clip_age;
	int clip_dur;
	bool ai_active;
	bool calm;
	char mood[16];
	char cur_act[16];
	char acts[8][16];
	uint8_t act_count;
	uint8_t act_idx;
	char caption[40];
	char pin_text[40];
	unsigned preset_idx;
	struct rig_clip clip;
};

/** @brief Initialize one companion rig instance to its neutral standing idle pose. */
void companion_rig_init(struct companion_rig *r);

/** @brief Reset the default rig state and shared 1-bit drawing buffer for a new script run. */
void companion_rig_reset(void);

/** @brief Register hub.draw (fast 1-bit primitives) and hub.rig (skeletal keyframe engine). */
void companion_rig_register_lua(struct lua_State *L);

/** @brief Load and start playing an AI-authored or preset keyframe clip on the active rig. */
void companion_rig_play_clip(const struct rig_clip *clip);

/**
 * @brief Play a curated physical choreography motif with smooth pose blending.
 *
 * @param choreo Motif from @ref rig_choreo.
 * @param target_x Stage X anchor (18..80) to move toward or perform around.
 * @param caption Optional pinned caption text (NULL keeps existing caption).
 * @param face_override Optional face from @ref rig_face, or 0xFF to use motif default.
 */
void companion_rig_play_choreo(uint8_t choreo, float target_x, const char *caption,
			       uint8_t face_override);

/** @brief Convert a choreography motif name ("hop_cheer", "droop_sigh", ...) to enum rig_choreo. */
uint8_t companion_rig_parse_choreo(const char *name);

/** @brief Return the canonical string name for a @ref rig_choreo value. */
const char *companion_rig_choreo_name(uint8_t choreo);

/** @brief Convert a face name ("normal", "happy", "shock", "sad", ...) to enum rig_face. */
uint8_t companion_rig_parse_face(const char *name);

/** @brief Convert a prop mode name ("float", "orbit", "head", "fly", "bounce") to enum
 * rig_prop_mode. */
uint8_t companion_rig_parse_prop_mode(const char *name);

/**
 * @brief Copy the active avatar's pipe-separated act names registered for a story cue.
 *
 * Avatars register per-cue acts via @c hub.rig.set_acts({idle={...}, sad={...}, ...}) or a flat
 * array for open/idle acts. When @p cue_name has no dedicated entry, falls back to @c "open".
 * Thread-safe for calls from the companion AI worker thread.
 *
 * @param cue_name Canonical cue name ("open", "sad", "worried", "panic", "hurry", "cheer",
 *                 "quiet", "night", "rain").
 * @param out      Destination buffer receiving pipe-separated act names (empty if none).
 * @param cap      Size of @p out in bytes.
 */
void companion_rig_get_cue_acts(const char *cue_name, char *out, size_t cap);

/**
 * @brief Return a read-only pointer to the C 1-bit pixel grid for zero-copy LVGL blitting.
 *
 * @param[out] cols Optional pointer receiving active grid column count.
 * @param[out] rows Optional pointer receiving active grid row count.
 * @return Pointer to the @c cols * @c rows '0'/'1' buffer.
 */
const char *companion_rig_draw_buffer(int *cols, int *rows);

#endif /* DESK_HUB_COMPANION_RIG_H_ */
