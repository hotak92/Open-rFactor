/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The port's choices (port.h): one row per choice, its key in rfvita_options.ini and its values on the Vita and on the
   PC, read once. */
#include "port.h"

#include "mbody.h"
#include "simreal.h"
#include "plat.h"
#include "settings.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* One row per choice (port.h, same order): its key in rfvita_options.ini (0: none), its value on the Vita (today's),
   on the Vita when it runs in the emulator (NAN: the same) and on the PC (the game's behaviour). */
typedef struct PortDef {
    const char *key;
    float vita, vita_emulator, pc;
} PortDef;

static const PortDef k_port[PORT_CHOICES] = {
    [PORT_TEXTURE_MAX_SIZE] = {"~Texture Max Size", 1024.0f, NAN, 0.0f},
    [PORT_TEXTURE_CACHE] = {"~Texture Cache", 1.0f, NAN, 0.0f},
    [PORT_OPPONENT_LIVERY_SIZE] = {"~Opponent Livery Size", 256.0f, NAN, 0.0f},
    [PORT_REARVIEW_TARGET_LIMIT] = {"~Rearview Target Limit", 1024.0f, NAN, 0.0f},
    [PORT_COCKPIT_FACES_CPU] = {"~Cockpit Faces CPU", 1.0f, NAN, 0.0f},
    [PORT_COCKPIT_FACE_MAX_SIZE] = {"~Cockpit Face Max Size", 512.0f, NAN, 0.0f},
    [PORT_PROGRAM_MAX_MAPS] = {"~Program Max Maps", 3.0f, NAN, 0.0f},
    [PORT_MOD_DEPTH_VERTEX] = {"~Mod Depth Per Vertex", 1.0f, NAN, 0.0f},
    [PORT_REFUSED_SHADER_DOWN] = {"~Refused Shader Level Down", 1.0f, NAN, 1.0f},
    [PORT_SIMULATION_THREADS] = {"~Simulation Threads", 1.0f, NAN, 0.0f},
    [PORT_SIMULATION_WORKERS] = {"~Simulation Workers", 1.0f, NAN, -1.0f},
    [PORT_AI_WALK_AHEAD] = {"~AI Walk Ahead", -1.0f, NAN, 0.0f},
    [PORT_PLAYER_TYRE_THREADS] = {"~Player Tyre Threads", -1.0f, NAN, 0.0f},
    [PORT_TEXTURE_ENCODE_WORKERS] = {"~Texture Encode Workers", 0.0f, NAN, -1.0f},
    [PORT_CATCHUP_LIMIT] = {"~Catch-up Limit", 1.0f, NAN, 0.0f},
    [PORT_LOT_RUN_LIST] = {"~Lot Run List", 160.0f, NAN, 0.0f},
    [PORT_FX_LAZY_SKID_PROBE] = {"~FX Lazy Skid Probe", 1.0f, NAN, 0.0f},
    [PORT_OCCLUSION_CULLING] = {"~Occlusion Culling", 1.0f, 0.0f, 0.0f},
    [PORT_OCCLUSION_PARTS] = {"~Occlusion Parts", 7.0f, NAN, 0.0f},
    [PORT_PACKED_VERTICES] = {"~Packed Vertices", 1.0f, NAN, 0.0f},
    [PORT_VITA_PAD_BINDINGS] = {"~Vita Pad Bindings", 1.0f, NAN, 0.0f},
    [PORT_XINPUT_PADS] = {"~XInput Pads", 0.0f, NAN, 1.0f},
    [PORT_ALL_CONTROLLERS] = {"~All Game Controllers", 0.0f, NAN, 1.0f},
    [PORT_KEEP_CONTROLLER_SLOTS] = {"~Controllers Keep Their Slots", 0.0f, NAN, 1.0f},
    [PORT_FRAME_INPUTS] = {"~Frame Inputs", 1.0f, NAN, 0.0f},
    [PORT_FFB_MODEL] = {"~Force Feedback Model", 0.0f, NAN, 2.0f},
    [PORT_FFB_WHEEL_TORQUE] = {"~FFB Wheel Torque", 0.0f, NAN, 0.0f},
    [PORT_FFB_MIN_FORCE] = {"~FFB Minimum Force", 0.0f, NAN, 0.0f},
    [PORT_FFB_FRICTION_COMP] = {"~FFB Friction Compensation", 0.0f, NAN, 0.0f},
    [PORT_FFB_CLIP_TEXT] = {"~FFB Clipping Shown", 0.0f, NAN, 0.0f},
    [PORT_FFB_DAMPING] = {"~FFB Damping", 1.0f, NAN, 1.0f},
    [PORT_FFB_WHEEL_ACCEL] = {"~FFB Wheel Acceleration", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_LATENCY] = {"~FFB Wheel Latency", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_ROTATION] = {"~FFB Wheel Rotation", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_VENDOR] = {"~FFB Wheel Vendor", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_PRODUCT] = {"~FFB Wheel Product", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_NOISE] = {"~FFB Wheel Noise", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_RESOLUTION] = {"~FFB Wheel Resolution", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_FILTER] = {"~FFB Wheel Filter", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_RESONANCE] = {"~FFB Wheel Resonance", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_RES_PEAK] = {"~FFB Wheel Resonance Peak", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_CURVE10] = {"~FFB Wheel Curve 10", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_CURVE20] = {"~FFB Wheel Curve 20", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_CURVE30] = {"~FFB Wheel Curve 30", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_CURVE45] = {"~FFB Wheel Curve 45", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_CURVE60] = {"~FFB Wheel Curve 60", 0.0f, NAN, 0.0f},
    [PORT_FFB_WHEEL_UPDATE] = {"~FFB Wheel Update", 0.0f, NAN, 0.0f},
    [PORT_FFB_DEVICE_FRICTION] = {"~FFB Device Friction", 1.0f, NAN, 1.0f},
    [PORT_FFB_WHEEL_STRENGTH] = {"~FFB Wheel Strength", 1.0f, NAN, 1.0f},
    [PORT_FFB_SW_SPRING] = {"~FFB Software Spring", 0.0f, NAN, 0.0f},
    [PORT_FFB_SW_DAMPING] = {"~FFB Software Damping", 0.0f, NAN, 0.0f},
    [PORT_FFB_LOOP_STIFFNESS] = {"~FFB Loop Stiffness", 1.0f, NAN, 1.0f},
    [PORT_FFB_CLIP_MARGIN] = {"~FFB Clip Margin", 1.0f, NAN, 1.0f},
    [PORT_FFB_STANDSTILL] = {"~FFB Standstill Force", 0.0f, NAN, 0.0f},
    [PORT_FFB_SW_POWER] = {"~FFB Software Power", 1.0f, NAN, 1.0f},
    [PORT_RF_CAR_SIGN] = {"~Real Feel Car Sign", 0.0f, NAN, 1.0f},
    [PORT_WHEEL_FIRMWARE] = {"~Wheel Firmware Fixes", 0.0f, NAN, 1.0f},
    [PORT_STEERING_PER_CAR] = {"~Steering Per Car", 0.0f, NAN, 1.0f},
    [PORT_PAD_FFB_STEERING] = {"~Pad FFB Steering", 0.0f, NAN, 0.0f},
    [PORT_PAD_STICK_FORCE] = {"~Pad Stick Force", 1.0f, NAN, 1.0f},
    [PORT_PAD_FEEDBACK] = {"~Pad Steering Feedback", 1.0f, NAN, 1.0f},
    [PORT_PAD_GRIP_LIMIT] = {"~Pad Grip Limit", 1.0f, NAN, 1.0f},
    [PORT_MONITOR_PAD_MENUS] = {"~Monitor Pad Menus", 1.0f, NAN, 0.0f},
    [PORT_MENUS_4_3] = {"~Menus 4:3", 1.0f, NAN, 0.0f},
    [PORT_DRAWN_CURSOR] = {"~Drawn Cursor", 1.0f, NAN, 0.0f},
    [PORT_NO_FRAME_LIMITER] = {"~No Frame Limiter", 1.0f, NAN, 0.0f},
    [PORT_TOUCH_GESTURES] = {"~Touch Gestures", 1.0f, NAN, 0.0f},
    [PORT_PAD_SKIPS_VIDEOS] = {"~Pad Skips Videos", 1.0f, NAN, 0.0f},
    [PORT_EXIT_BOX_KEYS] = {"~Exit Box Keys", 1.0f, NAN, 0.0f},
    [PORT_SKIP_FORMATION_PAD] = {"~Skip Formation Pad", 1.0f, NAN, 0.0f},
    [PORT_KIOSK_PAD_RETURN] = {"~Kiosk Pad Return", 1.0f, NAN, 0.0f},
    [PORT_STUDIO_PAD_UNDO] = {"~Studio Pad Undo", 1.0f, NAN, 0.0f},
    [PORT_HELP_BAND] = {"~Help Band", 1.0f, NAN, 0.0f},
    [PORT_STILL_MENU_VIDEOS] = {"~Still Menu Videos", 0.0f, NAN, 0.0f},
    [PORT_SHARED_OPPONENT_COCKPITS] = {"~Shared Opponent Cockpits", 1.0f, NAN, 0.0f},
    [PORT_RMAP_SECONDS] = {"~Reflection Map Seconds", 0.0f, NAN, 0.0f},
    [PORT_OPPONENT_SOUND_BANKS] = {"~Opponent Sound Banks", 1.0f, NAN, 0.0f},
    [PORT_LAZY_INSIDE_SOUNDS] = {"~Lazy Inside Sounds", 1.0f, NAN, 0.0f},
    [PORT_OPPONENT_SOUNDS_AT_LOAD] = {"~Opponent Sounds At The Load", 0.0f, NAN, 1.0f},
    [PORT_MONO_SOUNDS] = {"~Mono Sounds", 1.0f, NAN, 0.0f},
    [PORT_STILL_TRACK_VIDEOS] = {"~Still Track Videos", 1.0f, NAN, 0.0f},
    [PORT_FOV_BELOW_34] = {"~FOV Below 34", 0.0f, NAN, 0.0f},
    [PORT_FULL_COLOR_UI] = {"~Full Color UI", 0.0f, NAN, 0.0f},
    [PORT_FPS_TEXT] = {"~FPS Text", 1.0f, NAN, 0.0f},
    [PORT_ONE_VIEW] = {"~One View", 1.0f, NAN, 0.0f},
    [PORT_AI_TURNS_INTO_STALL] = {"~AI Turns Into Its Stall", 1.0f, NAN, 1.0f},
    [PORT_AI_PARKS_ON_GRID_SLOT] = {"~AI Parks On Its Grid Slot", 1.0f, NAN, 1.0f},
    [PORT_AI_GRID_PARK_DECEL] = {"~AI Grid Park Deceleration", 2.0f, NAN, 2.0f},
    [PORT_SESSION_END_LIKE_RACE] = {"~Session End Like A Race", 1.0f, NAN, 1.0f},
    [PORT_SHARED_STALL_WAITS] = {"~Shared Stall Waits A Lap", 1.0f, NAN, 1.0f},
    [PORT_FORMATION_GUIDE] = {"~Formation Guide", 1.0f, NAN, 1.0f},
    [PORT_QUEUE_PLACES_KEPT] = {"~Queue Places Kept", 1.0f, NAN, 1.0f},
    [PORT_SAFETY_CAR_PICKUP] = {"~Safety Car Pickup", 1.0f, NAN, 1.0f},
    [PORT_AI_CAREFUL_IN_LANE] = {"~AI Careful In Pit Lane", 1.0f, NAN, 1.0f},
    [PORT_AI_WEATHER_TYRES] = {"~AI Weather Tyre Stops", 1.0f, NAN, 1.0f},
    [PORT_AI_PLAYER_PHYSICS] = {"~AI Player Physics", 0.0f, NAN, 0.0f},
    [PORT_ANIMATED_PIT_CREW] = {"~Animated Pit Crew", 2.0f, NAN, 2.0f},
    [PORT_PIT_CREW_LOW_MODEL] = {"~Pit Crew Low Model", 1.0f, NAN, 0.0f},
    [PORT_PIT_CREW_CPU_SKINNING] = {"~Pit Crew CPU Skinning", 0.0f, NAN, 0.0f},
    [PORT_PIT_CREW_CAR_KIND] = {"~Pit Crew Car Kind", 1.0f, NAN, 1.0f},
    [PORT_AI_PIT_CREWS] = {"~AI Pit Crews", 0.0f, NAN, 1.0f},
    [PORT_PIT_CREW_MIN_STOP] = {"~Pit Crew Sets The Minimum Stop", 1.0f, NAN, 1.0f},
    [PORT_PIT_CREW_FULL_DETAIL] = {"~Pit Crew Full Detail", 1.0f, NAN, 1.0f},
    [PORT_PIT_CREW_OPEN_PACE] = {"~Pit Crew Open-Wheel Pace", 1.5f, NAN, 1.5f},
    [PORT_PIT_CREW_CLOSED_PACE] = {"~Pit Crew Closed-Wheel Pace", 2.0f, NAN, 2.0f},
    [PORT_PIT_CREW_STOCK_CARS] = {"~Pit Crew Stock Cars", 1.0f, NAN, 1.0f},
    [PORT_PIT_CREW_STOCK_PACE] = {"~Pit Crew Stock-Car Pace", 1.65f, NAN, 1.65f},
    [PORT_PIT_CREW_TEAM_COLOURS] = {"~Pit Crew Team Colours", 512.0f, NAN, 1024.0f},
    [PORT_DYNAMIC_SKY] = {"~Dynamic Sky", 0.0f, NAN, 1.0f},
    [PORT_SKY_AFTER_SCENE] = {"~Sky After The Scene", 0.0f, NAN, 1.0f},
    [PORT_SKY_CLOUD_STEPS] = {"~Sky Cloud Steps", 0.0f, NAN, 64.0f},
    [PORT_SKY_CLOUD_DEFINITION] = {"~Sky Cloud Definition", 1.0f, NAN, 1.0f},
    [PORT_SKY_CLOUD_VOLUME] = {"~Sky Cloud Volume", 0.0f, NAN, 1.0f},
    [PORT_SKY_VARIETY] = {"~Sky Variety", 0.0f, NAN, 1.0f},
    [PORT_SKY_CLOUD_MAP] = {"~Sky Cloud Map", 0.0f, NAN, 1.0f},
    [PORT_SKY_CLOUD_LAYERS] = {"~Sky Cloud Layers", 0.0f, NAN, 1.0f},
    [PORT_SKY_TRACK_CLOUDS] = {"~Sky Track Clouds", 1.0f, NAN, 0.0f},
    [PORT_SKY_SCENE_LIGHT] = {"~Sky Scene Light", 0.0f, NAN, 1.0f},
    [PORT_LIGHT_SKY] = {"~Light Sky", 0.0f, NAN, 0.0f},
    [PORT_VARIABLE_WEATHER] = {"~Variable Weather", 1.0f, NAN, 1.0f},
    [PORT_WEATHER_SOUNDS] = {"~Weather Sounds", 1.0f, NAN, 1.0f},
    [PORT_RAIN_EVERY_TRACK] = {"~Rain On Every Track", 0.0f, NAN, 1.0f},
    [PORT_DYNAMIC_SHADOWS] = {"~Dynamic Shadows", 0.0f, NAN, 1.0f},
    [PORT_DYNAMIC_SHADOW_SIZE] = {"~Dynamic Shadow Map Size", 0.0f, NAN, 4096.0f},
    [PORT_DYNAMIC_SHADOW_RANGE] = {"~Dynamic Shadow Range", 0.0f, NAN, 800.0f},
    [PORT_DYNAMIC_SHADOW_SUN] = {"~Dynamic Shadow Sun Size", 0.0f, NAN, 0.53f},
    [PORT_DYNAMIC_SHADOW_FILTER] = {"~Dynamic Shadow Filter", 0.0f, NAN, 0.85f},
    [PORT_SHADOW_LIGHTMAPS] = {"~Dynamic Shadows Fade Lightmaps", 0.0f, NAN, 1.0f},
    [PORT_CLOUD_SHADOWS] = {"~Cloud Shadows", 0.0f, NAN, 1.0f},
    [PORT_TRUE_CLOUD_SHADOWS] = {"~True Cloud Shadows", 0.0f, NAN, 1.0f},
    [PORT_DIRECTIONAL_LIGHT] = {"~Directional Light", 0.0f, NAN, 1.0f},
    [PORT_AMBIENT_OCCLUSION] = {"~Ambient Occlusion", 0.0f, NAN, 1.0f},
    [PORT_AO_RADIUS] = {"~Ambient Occlusion Radius", 0.0f, NAN, 1.5f},
    [PORT_AO_STRENGTH] = {"~Ambient Occlusion Strength", 0.0f, NAN, 1.0f},
    [PORT_AO_HALF] = {"~Ambient Occlusion Half", 0.0f, NAN, 1.0f},
    [PORT_MOD_SHADER_SHADOWS] = {"~Mod Shader Shadows", 0.0f, NAN, 1.0f},
    [PORT_RAIN_STREAKS] = {"~Rain Streaks", 0.0f, NAN, 1.0f},
    [PORT_WET_TRACK_LOOK] = {"~Wet Track Look", 0.0f, NAN, 1.0f},
    [PORT_WET_REFLECTIONS] = {"~Wet Reflections", 0.0f, NAN, 1.0f},
    [PORT_WET_MIRROR_VIEW] = {"~Wet Mirror View", 0.0f, NAN, 1.0f},
    [PORT_WET_REFLECTION_STEPS] = {"~Wet Reflection Steps", 0.0f, NAN, 28.0f},
    [PORT_PUDDLES] = {"~Puddles", 0.0f, NAN, 1.0f},
    [PORT_STANDING_WATER] = {"~Standing Water", 0.0f, NAN, 0.5f},
    [PORT_RAIN_SHELTER] = {"~Rain Shelter", 0.0f, NAN, 1.0f},
    [PORT_RAIN_CAR_SHELTER] = {"~Rain Car Shelter", 0.0f, NAN, 48.0f},
    [PORT_RAIN_CAR_WET] = {"~Rain Car Wetness", 0.0f, NAN, 1.0f},
    [PORT_RAIN_CAR_DROPS] = {"~Rain Car Drops", 0.0f, NAN, 1.0f},
    [PORT_RAIN_WINDSCREEN] = {"~Rain Windscreen", 0.0f, NAN, 1.0f},
    [PORT_RAIN_GLASS_REFRACTION] = {"~Rain Glass Refraction", 0.0f, NAN, 1.0f},
    [PORT_RAIN_BREATH_FOG] = {"~Rain Breath Fog", 0.0f, NAN, 1.0f},
    [PORT_RAIN_WIPERS] = {"~Rain Wipers", 0.0f, NAN, 1.0f},
    [PORT_WIPER_FILES] = {"~Wiper Files", 1.0f, NAN, 1.0f},
    [PORT_RAIN_LENS_DROPS] = {"~Rain Lens Drops", 0.0f, NAN, 1.0f},
    [PORT_RAIN_MIRROR_DROPS] = {"~Rain Mirror Drops", 0.0f, NAN, 1.0f},
    [PORT_RAIN_CAR_DRIPS] = {"~Rain Car Drips", 0.0f, NAN, 2000.0f},
    [PORT_AQUAPLANING] = {"~Aquaplaning", 0.0f, NAN, 1.0f},
    [PORT_DRY_LINE] = {"~Dry Line", 0.0f, NAN, 1.0f},
    [PORT_SUN_DRYING] = {"~Sun Drying", 0.0f, NAN, 1.0f},
    [PORT_SLICKS_IN_THE_WET] = {"~Slicks In The Wet", 1.0f, NAN, 1.0f},
    [PORT_RAIN_TYRE_NAME] = {"~Rain Tyre Name", 1.0f, NAN, 1.0f},
    [PORT_TREAD_PER_CAR] = {"~Tread Per Car", 1.0f, NAN, 1.0f},
    [PORT_TREAD_PER_WHEEL] = {"~Tread Per Wheel", 1.0f, NAN, 1.0f},
    [PORT_HEADLIGHTS_IN_RAIN] = {"~Headlights In Rain", 0.0f, NAN, 1.0f},
    [PORT_RAIN_VISIBILITY] = {"~Rain Visibility", 0.0f, NAN, 1.0f},
    [PORT_RAIN_SPLASHES] = {"~Rain Splashes", 0.0f, NAN, 1.0f},
    [PORT_RAIN_SPLASH_VEIL] = {"~Rain Splash Veil", 0.0f, NAN, 1.0f},
    [PORT_RAIN_SPLASH_PIXELS] = {"~Rain Splash Pixels", 0.0f, NAN, 3.0f},
    [PORT_RAIN_SPLASH_DEFINITION] = {"~Rain Splash Definition", 1.0f, NAN, 1.0f},
    [PORT_RAIN_SPLASH_ONE_SAMPLE] = {"~Rain Splash One Sample", 0.0f, NAN, 0.0f},
    [PORT_RAIN_SPLASH_BUDGET] = {"~Rain Splash Budget", 0.0f, NAN, 4000.0f},
    [PORT_RAIN_SPLASH_WORKERS] = {"~Rain Splash Workers", 0.0f, NAN, -1.0f},
    [PORT_SPRAY_DROPS] = {"~Spray Drops", 0.0f, NAN, 12000.0f},
    [PORT_SCREEN_RAINDROPS] = {"~Raindrops On Screen", 0.0f, NAN, 1.0f},
    [PORT_LIT_INSTRUMENTS] = {"~Lit Instruments", 0.6f, NAN, 0.6f},
    [PORT_DEFORM_AI_CARS] = {"~Deform AI Cars", 0.0f, NAN, 1.0f},
    [PORT_LIGHTS_FOLLOW_BODY] = {"~Lights Follow The Body", 1.0f, NAN, 1.0f},
    [PORT_PARTS_FOLLOW_BODY] = {"~Parts Follow The Body", 1.0f, NAN, 1.0f},
    [PORT_FOLLOW_RIGID_RADIUS] = {"~Follow Rigid Radius", 0.35f, NAN, 0.35f},
    [PORT_DENT_FALLOFF] = {"~Dent Falloff", 1.0f, NAN, 1.0f},
    [PORT_DENT_CRUSH] = {"~Dent Crush Along The Hit", 2.0f, NAN, 2.0f},
    [PORT_DENT_FOLDS] = {"~Dent Folds", 0.25f, NAN, 0.25f},
    [PORT_DENT_FOLD_LENGTH] = {"~Dent Fold Length", 0.12f, NAN, 0.12f},
    [PORT_DENT_YIELD] = {"~Dent Yield Memory", 1.0f, NAN, 1.0f},
    [PORT_HUB_DAMAGE] = {"~Hub Damage", 1.0f, NAN, 1.0f},
    [PORT_HUB_DAMAGE_FROM] = {"~Hub Damage From", 0.5f, NAN, 0.5f},
    [PORT_HUB_SHIFT] = {"~Hub Shift", 0.1f, NAN, 0.1f},
    [PORT_HUB_SHIFT_LIMIT] = {"~Hub Shift Limit", 0.1f, NAN, 0.1f},
    [PORT_HUB_TURN] = {"~Hub Turn", 6.0f, NAN, 6.0f},
    [PORT_HUB_TURN_LIMIT] = {"~Hub Turn Limit", 8.0f, NAN, 8.0f},
    [PORT_HUB_DRAG_FROM] = {"~Hub Drag From", 0.75f, NAN, 0.75f},
    [PORT_HUB_LOCK_FROM] = {"~Hub Lock From", 1.0f, NAN, 1.0f},
    [PORT_PART_SEMI] = {"~Part Half Torn Off", 1.0f, NAN, 1.0f},
    [PORT_PART_SEMI_FROM] = {"~Part Half Torn Off From", 0.5f, NAN, 0.5f},
    [PORT_PART_DRAG_FRICTION] = {"~Part Drag Friction", 0.5f, NAN, 0.5f},
    [PORT_PART_AIR_TEAR] = {"~Part Torn Off By The Air", 1.0f, NAN, 1.0f},
    [PORT_PART_HINGE_STRENGTH] = {"~Part Hinge Strength", 8.0f, NAN, 8.0f},
    [PORT_PART_LOSS] = {"~Part Loss Changes The Car", 1.0f, NAN, 1.0f},
    [PORT_PART_SUPPORT] = {"~Part Needs A Support", 0.0f, NAN, 1.0f},
    [PORT_SOFT_PIECES] = {"~Soft Pieces", 0.0f, NAN, 1.0f},
    [PORT_SOFT_HINGE_FREQUENCY] = {"~Soft Hinge Frequency", 8.0f, NAN, 8.0f},
    [PORT_SOFT_HINGE_DAMPING] = {"~Soft Hinge Damping", 0.1f, NAN, 0.1f},
    [PORT_SOFT_HINGE_YIELD] = {"~Soft Hinge Yield", 6.0f, NAN, 6.0f},
    [PORT_SOFT_HINGE_BREAK] = {"~Soft Hinge Break", 120.0f, NAN, 120.0f},
    [PORT_SOFT_SEAM_TEAR] = {"~Soft Seam Tear", 0.0f, NAN, 0.03f},
    [PORT_GPU_MEMORY_BUDGET] = {"~GPU Memory Budget", 1.0f, NAN, 0.0f},
    [PORT_LOAD_PAUSES] = {"~Load Pauses", 1.0f, NAN, 0.0f},
    [PORT_REPLAY_SAVE_THREAD] = {"~Replay Save Thread", 1.0f, NAN, 0.0f},
    [PORT_REPLAY_MEMORY_LIMIT] = {"~Replay Memory Limit", 8192.0f, NAN, 0.0f},
    [PORT_MAX_OPPONENTS] = {"~Max Opponents", 12.0f, NAN, 0.0f},
    [PORT_MAX_BEAMS] = {"~Max Beams", 4.0f, NAN, 0.0f},
    [PORT_NO_BEAMS_ON_CARS] = {"~No Beams On Cars", 1.0f, NAN, 0.0f},
    [PORT_GROUND_PLANES] = {"~Ground Planes", 2.0f, NAN, 0.0f},
    [PORT_SHADOW_MAP_MAX_SIZE] = {"~Shadow Map Max Size", 128.0f, NAN, 0.0f},
    [PORT_MAX_SHADOWS] = {"~Max Shadows", 12.0f, NAN, 0.0f},
    [PORT_NO_SHADOWS_ON_CARS] = {"~No Shadows On Cars", 1.0f, NAN, 0.0f},
    [PORT_SHADOW_MAPS_EACH_FRAME] = {"~Shadow Maps Each Frame", 1.0f, NAN, 0.0f},
    [PORT_BEAM_PIECES] = {"~Beam Pieces", 1.0f, NAN, 0.0f},
    [PORT_BEAM_LIGHT] = {"~Beam Light", 0.0f, NAN, 20000.0f},
    [PORT_BEAM_IN_AIR] = {"~Beam In Air", 0.0f, NAN, 1.0f},
    [PORT_BEAM_COLOUR] = {"~Beam Colour From The Mod", 1.0f, NAN, 1.0f},
    [PORT_PROJECTOR_PER_CAR] = {"~Projector Per Car", 1.0f, NAN, 1.0f},
    [PORT_MOD_ARCHIVES] = {"~Mod Archives", 1.0f, NAN, 1.0f},
    [PORT_MOD_MENUS] = {"~Mod Menus", 0.0f, NAN, 0.0f},
    [PORT_MODS_FOLDER_ONLY] = {0, 1.0f, NAN, 1.0f},
    [PORT_MOD_FOLDERS] = {"~Mod Folders", 1.0f, NAN, 1.0f},
    [PORT_MENU_THEME] = {"~Menu Theme", 0.0f, NAN, 0.0f},
    [PORT_THEME_SCREENS] = {"~Theme Screens", 0.0f, NAN, 0.0f},
    [PORT_SERIES_REFRESH] = {"~Series Refresh", 1.0f, NAN, 1.0f},
    [PORT_MOD_DOWNLOADS] = {"~Mod Downloads", 1.0f, NAN, 1.0f},
    [PORT_DOWNLOAD_RATE_LIMIT] = {"~Download Rate Limit", 0.0f, NAN, 0.0f},
    [PORT_INTERNET_LIST] = {"~Internet List", 1.0f, NAN, 1.0f},
    [PORT_ROUTER_PORT] = {"~Router Port", 1.0f, NAN, 1.0f},
    [PORT_ACCEPT_PLATFORMS] = {"~Accept Platforms", 7.0f, NAN, 7.0f},
    [PORT_ONLINE_MONITOR_REPLAY] = {"~Online Monitor Replay", 0.0f, NAN, 0.0f},
    [PORT_MP_BOX_KEYS] = {"~MP Box Keys", 1.0f, NAN, 1.0f},
    [PORT_DHT_RENDEZVOUS] = {"~DHT Rendezvous", 1.0f, NAN, 1.0f},
    [PORT_IPV6] = {"~IPv6", 0.0f, NAN, 1.0f},
    [PORT_NAT_KEEPALIVE] = {"~NAT Keepalive", 15.0f, NAN, 15.0f},
    [PORT_DHT_AT_START] = {"~DHT At Start", 0.0f, NAN, 1.0f},
    [PORT_TONE_MAPPING] = {"~Tone Mapping", 0.0f, NAN, 1.0f},
    [PORT_TONE_EXPOSURE] = {"~Tone Mapping Exposure", 2.5f, NAN, 2.5f},
    [PORT_TONE_UCS] = {"~Tone Mapping UCS", 0.0f, NAN, 0.0f},
    [PORT_TONE_BLEND] = {"~Tone Mapping Blend", 0.6f, NAN, 0.6f},
    [PORT_TONE_FADE_START] = {"~Tone Mapping Fade Start", 0.98f, NAN, 0.98f},
    [PORT_TONE_FADE_END] = {"~Tone Mapping Fade End", 1.16f, NAN, 1.16f},
    [PORT_SKY_GRADING] = {"~Sky Grading", 0.0f, NAN, 1.0f},
    [PORT_LENS_FLARE] = {"~Lens Flare", 0.0f, NAN, 1.0f},
    [PORT_SKY_HAZE] = {"~Sky Haze", 0.0f, NAN, 1.0f},
    [PORT_SUN_SHAFTS] = {"~Sun Shafts", 0.0f, NAN, 1.0f},
    [PORT_AUTO_EXPOSURE] = {"~Auto Exposure", 0.0f, NAN, 1.0f},
    [PORT_GRADE_CURVE] = {"~Grade Curve", 0.0f, NAN, 1.0f},
    [PORT_GRADE_SATURATION] = {"~Grade Saturation", 0.0f, NAN, 1.0f},
    [PORT_GRADE_SUN] = {"~Grade Sun", 0.0f, NAN, 1.0f},
    [PORT_BLOOM] = {"~Bloom", 0.0f, NAN, 1.0f},
    [PORT_GLARE] = {"~Glare", 0.0f, NAN, 1.0f},
    [PORT_GRADE_LIGHT_COLOUR] = {"~Grade Light Colour", 0.0f, NAN, 1.0f},
    [PORT_REPLAY_REQUEST_BUTTON] = {"~Replay Request Button", 1.0f, NAN, 1.0f},
    [PORT_TRANSLATED_PORT_TEXTS] = {"~Translated Port Texts", 1.0f, NAN, 1.0f},
    [PORT_HOST_MIGRATION] = {"~Host Migration", 1.0f, NAN, 1.0f},
    [PORT_MP_CAR_HOLD] = {"~MP Car Hold", 300.0f, NAN, 300.0f},
    [PORT_MP_NET_RATE] = {"~MP Net Rate", 30.0f, NAN, 60.0f},
    [PORT_MP_SMOOTH_CARS] = {"~MP Smooth Cars", 1.0f, NAN, 1.0f},
    [PORT_MP_CHEAT_CHECKS] = {"~MP Cheat Checks", 0.0f, NAN, 1.0f},
    [PORT_MP_CHEAT_KICK] = {"~MP Cheat Kick", 0.0f, NAN, 0.0f},
    [PORT_MP_USED_CARS] = {"~MP Used Cars", 1.0f, NAN, 1.0f},
    [PORT_MP_READY_START] = {"~MP Ready Start", 1.0f, NAN, 1.0f},
    [PORT_MP_READY_COUNTDOWN] = {"~MP Ready Countdown", 90.0f, NAN, 90.0f},
    [PORT_MP_SERVER_COPIES_DAYS] = {"~MP Server Copies Days", 30.0f, NAN, 30.0f},
    [PORT_MP_SERVER_COPIES_MAX] = {"~MP Server Copies Max", 10.0f, NAN, 10.0f},
    [PORT_DRONE_CAMERA] = {"~Drone Camera", 0.0f, NAN, 0.0f},
    [PORT_DRONE_SPEED] = {"~Drone Speed", 10.0f, NAN, 10.0f},
    [PORT_DRONE_SMOOTHING] = {"~Drone Smoothing", 1.0f, NAN, 1.0f},
    [PORT_DRONE_MIN_HEIGHT] = {"~Drone Min Height", 0.5f, NAN, 0.5f},
    [PORT_DRONE_LOOK_FOLLOWS_SPEED] = {"~Drone Look Follows Speed", 1.0f, NAN, 1.0f},
    [PORT_DRONE_SLOW_RAMP] = {"~Drone Slow Ramp", 5.0f, NAN, 5.0f},
    [PORT_VIEW_NO_CLEAR] = {0, 1.0f, NAN, 1.0f},
    [PORT_MIRROR_IN_MIRROR] = {0, 1.0f, NAN, 1.0f},
    [PORT_MULTIBODY_FLOAT] = {0, 1.0f, NAN, 0.0f},
    [PORT_PLAYER_FLOAT] = {0, 1.0f, NAN, 0.0f},
    [PORT_AI_FLOAT_EVAL] = {0, 1.0f, NAN, 0.0f},
    [PORT_VITA_CUBE_LATLONG] = {0, 1.0f, NAN, 0.0f},
    [PORT_VITA_STAGE_MAPS_DXT] = {0, 1.0f, NAN, 0.0f},
    [PORT_VITA_RGBA_MIPS] = {0, 1.0f, NAN, 0.0f},
    [PORT_VITA_NO_ANISOTROPY] = {0, 1.0f, NAN, 0.0f},
    [PORT_VITA_NO_FSAA] = {0, 1.0f, NAN, 0.0f},
    [PORT_VITA_LOD_BIAS_RANGE] = {0, 1.0f, NAN, 0.0f},
    [PORT_VGL_VERTEX_POOL] = {0, (float)(3u << 20), NAN, 0.0f},
    [PORT_HEAP_SIZE] = {0, (float)PORT_VITA_HEAP_BYTES, NAN, 0.0f},
    [PORT_LARGE_SPACE] = {0, (float)PORT_VITA_LARGE_BYTES, NAN, 0.0f},
    [PORT_LARGE_MIN] = {0, (float)PORT_VITA_LARGE_MIN, NAN, 0.0f},
    [PORT_HEAP_FLOOR] = {0, (float)(4u << 20), NAN, 0.0f},
    [PORT_HEAP_RESERVE] = {0, (float)(2u << 20), NAN, 0.0f},
    [PORT_MAS_MEMBER_MAX] = {0, (float)(64u * 1024u * 1024u), NAN, 0.0f},
    [PORT_MESH_FILE_SHRINK] = {"~Mesh File Shrink", 4096.0f, NAN, 0.0f},
};

/* Short names for the log line (the keys without '~', and the others: sizes in bytes, written in KiB). */
static const char *const k_name[PORT_CHOICES] = {
    [PORT_MODS_FOLDER_ONLY] = "Mods folder only", [PORT_VIEW_NO_CLEAR] = "views without Clear filled with the fog",
    [PORT_MIRROR_IN_MIRROR] = "mirrors grey inside the rear view",
    [PORT_MULTIBODY_FLOAT] = "multibody in float", [PORT_PLAYER_FLOAT] = "player physics and objects in float",
    [PORT_AI_FLOAT_EVAL] = "AI evaluated in float",
    [PORT_VITA_CUBE_LATLONG] = "cube maps as longitude / latitude", [PORT_VITA_STAGE_MAPS_DXT] = "stage maps compressed",
    [PORT_VITA_RGBA_MIPS] = "RGBA maps' levels made again", [PORT_VITA_NO_ANISOTROPY] = "no anisotropic filter",
    [PORT_VITA_NO_FSAA] = "no FSAA", [PORT_VITA_LOD_BIAS_RANGE] = "level bias -3.875..4 in eighths",
    [PORT_VGL_VERTEX_POOL] = "vitaGL vertex pool", [PORT_HEAP_SIZE] = "heap",
    [PORT_LARGE_SPACE] = "large-block space", [PORT_LARGE_MIN] = "large blocks from",
    [PORT_HEAP_FLOOR] = "heap floor", [PORT_HEAP_RESERVE] = "emergency reserve",
    [PORT_MAS_MEMBER_MAX] = "archive member at most",
};

/* The machine's values replaced for this run (port_override); NAN: the table's. */
static float g_override[PORT_CHOICES];
static int g_override_init;

void port_override(PortChoice c, float v) {
    int i;
    if (!g_override_init) {
        for (i = 0; i < PORT_CHOICES; i++) g_override[i] = NAN;
        g_override_init = 1;
    }
    if ((unsigned)c < PORT_CHOICES) g_override[c] = v;
    settings_touch();
}

float port_fixed(PortChoice c) {
    const PortDef *d;
    if ((unsigned)c >= PORT_CHOICES) return 0.0f;
    if (g_override_init && !isnan(g_override[c])) return g_override[c];
    d = &k_port[c];
    if (plat_id() != PLAT_VITA) return d->pc;
    return !isnan(d->vita_emulator) && plat_emulator_words() ? d->vita_emulator : d->vita;
}

/* Each choice's value as port_value last read it, with the settings' number it was read at (settings_serial): the
   drawing reads some choices thousands of times a frame, the settings' table (a key's hash, its comparison) only when
   a value may have changed. One word a choice (the number, the value's bits), read and written whole: a worker thread
   finds either a whole entry or one of another number, read again. */
static uint64_t g_value_seen[PORT_CHOICES];

float port_value(PortChoice c) {
    unsigned serial;
    uint64_t seen;
    uint32_t bits;
    float v;
    if ((unsigned)c >= PORT_CHOICES || !k_port[c].key) return port_fixed(c);
    serial = settings_serial();
    seen = __atomic_load_n(&g_value_seen[c], __ATOMIC_ACQUIRE);
    if (serial && (unsigned)(seen >> 32) == serial) { /* (0: never kept, the empty entries' number) */
        bits = (uint32_t)seen;
        memcpy(&v, &bits, sizeof(v));
        return v;
    }
    v = settings_value(k_port[c].key, port_fixed(c));
    memcpy(&bits, &v, sizeof(bits));
    __atomic_store_n(&g_value_seen[c], (uint64_t)serial << 32 | bits, __ATOMIC_RELEASE);
    return v;
}

int port_on(PortChoice c) {
    return port_value(c) >= 0.5f;
}

const char *port_key(PortChoice c) {
    return (unsigned)c < PORT_CHOICES && k_port[c].key ? k_port[c].key : "";
}

void port_report(char *out, size_t cap) {
    size_t n;
    int c;
    if (!cap) return;
    n = (size_t)snprintf(out, cap, "port choices (%s):", plat_id() == PLAT_VITA ? (plat_emulator_words() ? "Vita, emulator" : "Vita") : "PC");
    for (c = 0; c < PORT_CHOICES && n < cap; c++) {
        float v = port_value((PortChoice)c);
        const char *name = k_port[c].key ? k_port[c].key + 1 : k_name[c];
        if (!k_port[c].key && c >= PORT_VGL_VERTEX_POOL && v > 0.0f)
            n += (size_t)snprintf(out + n, cap - n, "%s %s=%u KiB", c ? "," : "", name, (unsigned)(v / 1024.0f));
        else
            n += (size_t)snprintf(out + n, cap - n, "%s %s=%g", c ? "," : "", name, (double)v);
        /* A type chosen by the build: the line says when the build does not follow the table. */
        if (c == PORT_MULTIBODY_FLOAT && n < cap && (v >= 0.5f) != MB_FLOAT)
            n += (size_t)snprintf(out + n, cap - n, " (build differs: %s)", MB_FLOAT ? "float" : "double");
        if (c == PORT_PLAYER_FLOAT && n < cap && (v >= 0.5f) != PR_FLOAT)
            n += (size_t)snprintf(out + n, cap - n, " (build differs: %s)", PR_FLOAT ? "float" : "double");
        if (c == PORT_AI_FLOAT_EVAL && n < cap && (v >= 0.5f) != AI_FLOAT_EVAL)
            n += (size_t)snprintf(out + n, cap - n, " (build differs: %s)", AI_FLOAT_EVAL ? "float" : "double");
    }
}
