/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
#pragma once

/* The AI's plugin point (port tool, docs/AI_PLUGIN.md): what the game outside the AI calls in ai_plugin.c. A plugin
   is a library the player names in his profile, told each session's AI cars and, while they run on the player's full
   model (~AI Player Physics, docs/AI_PLAYER_PHYSICS.md), what each of them is after each step of its physics; it may
   also be given the track and each car's merged data, and give a car's controls back before each step. A plugin that
   gives nothing leaves the game as without the plugin point. The AI's own calls are in ai_internal.h; the interface a
   plugin is written against is ai_plugin_abi.h. */

/* The log's line function (main.c's log_line): the plugin's loading, its refusals and its failures. */
void ai_plugin_set_log(void (*fn)(const char *line));
