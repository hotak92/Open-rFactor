/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The re-simulation's copy of the player's physics (physrp.h): the physics' files compiled once more in this one
   translation unit, their names renamed (physrp_names.h), and their questions to the rest of the game answered by
   netreplay.c's functions or by the track's queries that write nothing. */
#include "physrp_names.h"

#define settings_value rp_settings_value
#define port_value rp_port_value
#define port_on rp_port_on
#define water_present rp_water_present
#define water_depth rp_water_depth
#define water_surface_present rp_water_surface_present
#define water_surface_wet rp_water_surface_wet
#define track_ground track_ground_mt
#define track_ground_any track_ground_any_mt
#define track_height rp_track_height
#define track_triggers rp_track_triggers
#define track_trigger_cuts rp_track_trigger_cuts
#define garage_rules_vehicle rp_garage_rules_vehicle
#define garage_vehicle_setup rp_garage_vehicle_setup

#include "physics.c"
#include "physics_files.c"
#include "physics_assembly.c"
#include "physics_load.c"
#include "physics_tyres.c"
#include "physics_head.c"
#include "physics_drivetrain.c"
#include "physics_engine_life.c"
#include "physics_collision.c"
#include "physics_aero.c"
#include "physics_line_aids.c"
#include "physics_ffb.c"
#include "physics_prof.c"
#include "physics_mb_setup.c"
#include "physics_multibody.c"
#include "physics_damage.c"
#include "physics_service.c"
#include "physics_ai.c"
#include "physics_state.c"
#include "physics_ai_control.c"
#include "physics_ai_caps.c"
#include "physics_ai_full.c"
#include "physics_resim.c"
