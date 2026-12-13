/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
#pragma once

/* The AI's plugin point (port tool, docs/AI_PLUGIN.md): what the game outside the AI calls in ai_plugin.c. A plugin
   is a library the player names in his profile, told each session's AI cars and what each of them is after each step
   of its physics; it gives nothing back, so the game runs as without the plugin point. The AI's own calls are in
   ai_internal.h; the interface a plugin is written against is ai_plugin_abi.h. */

/* The log's line function (main.c's log_line): the plugin's loading, its refusals and its failures. */
void ai_plugin_set_log(void (*fn)(const char *line));

/* The call of the physics' sub-step hook: the loop that steps an AI car on the player's full model (1/360 s at a time)
   calls it after each of its sub-steps, and nothing else does. That hook is the physics' own, 0 by default; a build
   that has it sets it to ai_plugin_substep.
     car: the car of the pass, the id phys_set_pass_self was given for it (an AI car's index in the field; the safety
          car's and the player's are ignored),
     substep: the sub-step's number in the AI's tick, from 0; substeps: how many the tick holds; dt: its length (s).
   The car is the loaded one, as its step left it (phys_pose, phys_probe... read it). Called on the thread that runs the
   simulation's steps, one car at a time, inside the AI's tick (ai_plugin_tick gave its clock). Nothing comes of it
   without a plugin that asks for the sub-steps, and for no car while no AI car runs on such a model. */
void ai_plugin_substep(int car, int substep, int substeps, float dt);
