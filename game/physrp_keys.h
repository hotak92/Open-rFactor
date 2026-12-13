/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* Written by tools/gen_physrp.py from the physics' and the multibody's files (its SOURCES):
   do not edit. The player file's keys and the port's choices the physics reads, which the re-simulation's copy
   takes from the client's window (netreplay.c). */
#pragma once

#define PHYSRP_KEY_COUNT 30
#define PHYSRP_KEYS \
    "AI Tire Model", \
    "Antilock Brakes", \
    "Auto Blip", \
    "Auto Clutch", \
    "Auto Lift", \
    "Auto Reverse", \
    "Auto Shift Override Time", \
    "Autopit", \
    "Brake Help", \
    "Damage Multiplier", \
    "Failure Rate", \
    "Fuel Consumption Multiplier", \
    "Head Physics", \
    "Head Rotation", \
    "Hold Clutch On Start", \
    "Invulnerability", \
    "Manual Shift Override Time", \
    "Opposite Lock", \
    "Pitcrew Push", \
    "QUICK Damage Multiplier", \
    "QUICK Failure Rate", \
    "Repeat Shifts", \
    "Shift Mode", \
    "Speed Sensitive Steering", \
    "Spin Recovery", \
    "Stability Control", \
    "Steer Ratio Speed", \
    "Steering Help", \
    "Throttle Control", \
    "Tire Wear Multiplier",

#define PHYSRP_PORT_COUNT 20
#define PHYSRP_PORTS \
    PORT_AI_PLAYER_PHYSICS, \
    PORT_AQUAPLANING, \
    PORT_DRY_LINE, \
    PORT_HUB_DAMAGE, \
    PORT_HUB_DAMAGE_FROM, \
    PORT_HUB_DRAG_FROM, \
    PORT_HUB_LOCK_FROM, \
    PORT_HUB_SHIFT, \
    PORT_HUB_SHIFT_LIMIT, \
    PORT_HUB_TURN, \
    PORT_HUB_TURN_LIMIT, \
    PORT_PART_AIR_TEAR, \
    PORT_PART_DRAG_FRICTION, \
    PORT_PART_HINGE_STRENGTH, \
    PORT_PART_LOSS, \
    PORT_PART_SEMI, \
    PORT_PART_SEMI_FROM, \
    PORT_PART_SUPPORT, \
    PORT_SLICKS_IN_THE_WET, \
    PORT_STANDING_WATER,
