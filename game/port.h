/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* The port's choices (port tool, not in the game; PORTING "Platform layer and the port's choices per platform"): what
   the port does to fit the game in the console, apart from the game's own behaviour. One table, one column per
   machine: on the Vita each choice keeps the value it had; on the PC every one is off, the game's behaviour.
   A choice with a key reads it in rfvita_options.ini first (the port's keys start with '~'), as before; the
   machine's value is the key's default. A choice without a key is read before that file is, or never changes in a
   run: only the machine's value counts. */
#pragma once

#include <stddef.h>

/* The Vita's values the program needs before main runs (the heap's block, the large-block space): the table's Vita
   column takes them from here. */
#define PORT_VITA_HEAP_BYTES (128u * 1024u * 1024u)
#define PORT_VITA_LARGE_BYTES (92u << 20)
#define PORT_VITA_LARGE_MIN (64u << 10)

typedef enum PortChoice {
    /* What the player sees or lives (an image, a size, a timing that differs from the game's). */
    PORT_TEXTURE_MAX_SIZE,      /* ~Texture Max Size: the cars' large textures capped at this side; 0 the game's */
    PORT_TEXTURE_CACHE,         /* ~Texture Cache: the capped textures kept on the card (texcache.c) */
    PORT_OPPONENT_LIVERY_SIZE,  /* ~Opponent Livery Size: an opponent's livery cut to this side (halved for each level
                                   the GPU budget adds); 0 the file's */
    PORT_REARVIEW_TARGET_LIMIT, /* ~Rearview Target Limit: the mirror's target halved until this wide; 0 the game's */
    PORT_COCKPIT_FACES_CPU,     /* ~Cockpit Faces CPU: gauges and displays composed by the CPU; 0 render targets of the
                                   GPU, as the game */
    PORT_COCKPIT_FACE_MAX_SIZE, /* ~Cockpit Face Max Size: a gauge's or display's background capped at this side */
    PORT_PROGRAM_MAX_MAPS,      /* ~Program Max Maps: maps a program binds at most (bump, then specular, then detail
                                   maps dropped); 0 no cap */
    PORT_MOD_DEPTH_VERTEX,      /* ~Mod Depth Per Vertex: a mod's pixel shader that writes a depth (DEPTH, the mods'
                                   light flares) on a GPU whose pixel programs cannot (the SGX): when that depth is a
                                   value its vertex shader computed and only passes on, each vertex takes it as its own
                                   depth (hlsl.h); between the vertices the GPU then interpolates it in screen space,
                                   where the game's pixels interpolate it with the perspective, and a depth out of 0..1
                                   is clipped where the game bounds it. 0: the depth is written by the pixel shader, as
                                   the game (the PC); on the Vita such a shader is then refused and its material takes
                                   its lower level (PORT_REFUSED_SHADER_DOWN) */
    PORT_REFUSED_SHADER_DOWN,   /* ~Refused Shader Level Down: a shader the game compiles that the machine cannot (the
                                   console's compiler, glslang, an assembler instruction the port does not translate)
                                   draws its material at the material's lower level, the game's rule for a shader that
                                   does not exist (spec_shaders_restes 2, 7). The game itself would stop at its start
                                   with "Fatal error compiling ... shader", which only a broken shader gives it; it never
                                   reads ShaderDowngrade. 0: the material is drawn by the basic program (its base map).
                                   1 on both machines: a game that would not start is no choice */
    PORT_SIMULATION_THREADS,    /* ~Simulation Threads: the steps on the second core, the views one frame late */
    PORT_SIMULATION_WORKERS,    /* ~Simulation Workers: worker threads inside the steps (stage E, simthread.h); 0 none, < 0 the
                                   useful count (two). Not a change of the game: the same result whatever the count */
    PORT_AI_WALK_AHEAD,         /* ~AI Walk Ahead: the AI cars' braking walks given to the steps' workers at the start of each
                                   tick, each taken at its car's walk when its inputs did not change (ai.c, walk_ahead_*);
                                   0 every walk on the steps' thread (the PC's: no gain measured there), 1 ahead always, -1 the faster as measured
                                   (an A/B at the start of each field, "prof ai:"). Not a change of the game: the same result
                                   to the bit */
    PORT_PLAYER_TYRE_THREADS,   /* ~Player Tyre Threads: the player's rear tyres on a steps' worker while the steps' thread
                                   does the front ones (physics.h, phys_set_tyre_lanes): 0 one thread, 1 two, -1 the
                                   faster of the two as measured on the machine (an A/B at the start of a session).
                                   Not a change of the game: the same result to the bit */
    PORT_TEXTURE_ENCODE_WORKERS, /* ~Texture Encode Workers: worker threads for the DXT encoding of Compressed Textures at
                                   a load (image_dxt_dds: its 4 x 4 blocks in bands of rows, each written where the one
                                   thread wrote it); 0 none, < 0 the machine's cores but one (15 at most). Not a change of
                                   the game: the same bytes to the bit. The Vita keeps one thread (its heap) */
    PORT_CATCHUP_LIMIT,         /* ~Catch-up Limit: a console that cannot simulate in real time drops its delay
                                   past 4 steps a frame; 0 the game's rule (0.5 s a frame caught up) */
    PORT_FX_LAZY_SKID_PROBE,    /* ~FX Lazy Skid Probe: a wheel's ground probe for its marks only when a mark can be
                                   laid */
    PORT_OCCLUSION_CULLING,     /* ~Occlusion Culling: the port's tests of what a view cannot show (1 on the console,
                                   0 in Vita3K) */
    PORT_OCCLUSION_PARTS,       /* ~Occlusion Parts: which of those tests (bits; only with ~Occlusion Culling) */
    PORT_PACKED_VERTICES,       /* ~Packed Vertices: the programs read normals, tangents and binormals as signed bytes
                                   (smaller vertices); 0 floats, as the game (read once, at the first draw) */
    PORT_VITA_PAD_BINDINGS,     /* ~Vita Pad Bindings: the commands read the Vita's pad through the port's controller
                                   file (UserData/Controller/PS Vita.ini: its codes, its capture); 0 the game's: the
                                   profile's controller file, its keyboard and controller pairs (read with the profile) */
    PORT_XINPUT_PADS,           /* ~XInput Pads (a PC): an XInput pad takes its place among the game's controllers read
                                   through XInput, its triggers on axes of their own besides DirectInput's combined Z, its
                                   motors playing the rumble pad's effects; 0 the game's: the pad as DirectInput shows it.
                                   Read at each enumeration of the devices (the start: the machine's value) */
    PORT_ALL_CONTROLLERS,       /* ~All Game Controllers (a PC): every game controller the system lists takes a slot,
                                   those after the first three as JOY4, JOY5... (up to PLAT_JOY_SLOTS_MAX), each bound
                                   with the port's pair (2, 1000 n + c), n its JOY number, c the game's code of the
                                   same element on JOY1: the game reads such a pair as bound to nothing, so the file
                                   stays the game's (a separate shifter after a wheel, its pedals and a handbrake); 0
                                   the game's: the first three, the next ones ignored (spec_pc_entrees 1.1). Read at
                                   each enumeration of the devices (the start: the machine's value) */
    PORT_KEEP_CONTROLLER_SLOTS, /* ~Controllers Keep Their Slots (a PC): each game controller goes back to the slot
                                   (JOY1, JOY2...) it held for the profile, whatever the order the system lists the
                                   devices in: the profile remembers the device of each slot (its DirectInput instance,
                                   its product and its name) beside its controller file, in the port's own UserData
                                   (plat.h, plat_joy_memory); a remembered device takes its slot back (the same
                                   instance, else the same product and name, identical models in their remembered
                                   order), the new ones the free slots in the system's order, and a slot whose device is
                                   away stays empty unless the new ones need it. The controller file keeps the game's
                                   pairs. 0 the game's: the slots in the system's order of the devices plugged in
                                   (spec_pc_entrees 1.4). Read at each enumeration and at each load of a profile */
    PORT_FRAME_INPUTS,         /* ~Frame Inputs: the player's steps read the commands of their frame, as the game with
                                   Fixed Rate Inputs 0, whatever the controller file says: no thread samples the
                                   controllers every 9 ms (the Vita's pad is sampled by the system once a screen refresh,
                                   60 Hz: such a thread would read the same sample again, on a core the drawing and the
                                   steps need); 0 the game's (stepin.h) */
    PORT_FFB_MODEL,             /* ~Force Feedback Model: the steering's force. 2 Real Feel, the rFactor 1 plugin
                                   recreated (ffbmodel.h; PORTING "Force feedback: Real Feel"): the car's rack force over
                                   a constant of each car, set by the player's RealFeelPlugin.ini in the game's folder
                                   (read, never written), the game's other effects as the game makes them; 1 the port's
                                   model (PORTING "Force feedback: the port's model"): the torque of each front wheel's
                                   tyre and geometry at every step, sent at the device's rate; 0 the game's force
                                   (spec_pc_entrees 5.4, 5.5). The Vita has no motor (0) */
    PORT_FFB_WHEEL_TORQUE,      /* ~FFB Wheel Torque: a direct drive wheel's peak torque (N m): the port's force feedback
                                   then gives the car's own steering torque in newton metres, the strength slider taking
                                   the share of it a power steering would leave, softly held under the wheel's peak; 0
                                   (Automatic): the torque scaled to each car, its reference at half the range (gear and
                                   belt wheels) */
    PORT_FFB_MIN_FORCE,         /* ~FFB Minimum Force: the share of the range a gear wheel needs before it moves (its dead
                                   zone), added to the steering's force without a step at the centre: m tanh(y / m) +
                                   (1 - m) y; 0 none */
    PORT_FFB_FRICTION_COMP,     /* ~FFB Friction Compensation: taken off the coefficient of the steering friction effect
                                   (the controller file's FFB steer friction coefficient, -1..1: below 0 it helps the
                                   wheel turn), so that a gear wheel's own friction does not add to the steering
                                   column's; 0 none */
    PORT_FFB_CLIP_TEXT,         /* ~FFB Clipping Shown: "FFB CLIP" in red at the top right of the screen while the wheel
                                   is asked more than its range (within the last half second): lower the strength until
                                   it is seldom seen; 0 none, as the game */
    PORT_FFB_DAMPING,           /* ~FFB Damping: the steering column's damping, a share of the controller file's FFB
                                   steer damper coefficient (the game's damper effect, which the port's force feedback
                                   plays from the wheel's own rate at every effects level: 0.1 a tenth of the wheel's
                                   range for a turn from the centre to the lock in one second), 0..3: more holds the
                                   wheel calmer when it is let go at speed, less leaves it freer; 1 the game's */
    PORT_FFB_WHEEL_ACCEL,       /* ~FFB Wheel Acceleration: the wheel's acceleration at its full force (rad/s^2),
                                   which the force feedback's loop is made for; set by the launcher's calibration, 0:
                                   a wheel not measured (400). */
    PORT_FFB_WHEEL_LATENCY,     /* ~FFB Wheel Latency: the delay of the force feedback's loop (ms), from the wheel's
                                   angle read to its force felt; set by the calibration, 0: a wheel not measured (8
                                   ms). */
    PORT_FFB_WHEEL_ROTATION,    /* ~FFB Wheel Rotation: the wheel's own rotation, lock to lock (degrees), which the
                                   force feedback works through; set by the calibration, 0: the controller file's
                                   Steering Wheel Range. */
    PORT_FFB_WHEEL_VENDOR,      /* ~FFB Wheel Vendor, ~FFB Wheel Product: the USB vendor and product of the wheel the
                                   calibration measured: its three values above apply to that wheel only (another one on
                                   the steering: the values of a wheel not measured, said in the log); 0 any wheel */
    PORT_FFB_WHEEL_PRODUCT,
    PORT_FFB_WHEEL_NOISE,       /* ~FFB Wheel Noise: the steering axis's noise at rest (rms, in units of half its
                                   travel); with ~FFB Wheel Resolution, its smallest step, the force feedback reads
                                   the wheel's speed through a filter made for them. */
    PORT_FFB_WHEEL_RESOLUTION,
    PORT_FFB_WHEEL_FILTER,      /* ~FFB Wheel Filter: a force filter of the wheel's own software (ms), which the
                                   force feedback answers with a lead; set by the calibration. */
    PORT_FFB_WHEEL_RESONANCE,   /* ~FFB Wheel Resonance: a resonance of the wheel's rim or belt (Hz), with ~FFB Wheel
                                   Resonance Peak how much its response rises there: the force feedback cuts it with
                                   a notch; set by the calibration. */
    PORT_FFB_WHEEL_RES_PEAK,
    PORT_FFB_WHEEL_CURVE10,     /* ~FFB Wheel Curve 10: the level that gives 10 % of the wheel's force (a share past
                                   its dead zone; Curve 20, 30, 45 and 60 the same for 20, 30, 45 and 60 %), when its
                                   force is not in proportion to the level; 0: in proportion. */
    PORT_FFB_WHEEL_CURVE20,
    PORT_FFB_WHEEL_CURVE30,
    PORT_FFB_WHEEL_CURVE45,
    PORT_FFB_WHEEL_CURVE60,
    PORT_FFB_WHEEL_UPDATE,      /* ~FFB Wheel Update: the shortest interval between two levels sent to the wheel
                                   (ms), for a wheel that loses force at each new one; 0: every tick of the force
                                   feedback (2.5 ms). */
    PORT_FFB_DEVICE_FRICTION,   /* ~FFB Device Friction: 1 the steering column's friction is the wheel's own effect
                                   (the game's), 0 the force feedback plays it, smooth (a noisy axis would make the
                                   wheel's own effect shake it). */
    PORT_FFB_WHEEL_STRENGTH,    /* ~FFB Wheel Strength: the share of the wheel's own maximum the force feedback may use,
                                   10 to 100 %: everything sent is held under it (the cars' newton metres are those of a
                                   wheel that strong); 1 all of it */
    PORT_FFB_SW_SPRING,         /* ~FFB Software Spring: a centring spring of the wheel's own software, cancelled by
                                   the force feedback (level per unit of the axis: its force at the end of half the
                                   wheel's rotation); set by the calibration, 0: none. */
    PORT_FFB_SW_DAMPING,        /* ~FFB Software Damping: the part of the wheel's own damping past the game's
                                   steering column that the force feedback takes off (level per unit of the axis a
                                   second); set by the calibration, 0: none. */
    PORT_FFB_LOOP_STIFFNESS,    /* ~FFB Loop Stiffness: how stiff the force feedback's loop renders the car's
                                   steering, times the rule's (1); set by the calibration's scenarios: higher on a
                                   wheel quick enough, lower on one that would swing. */
    PORT_FFB_CLIP_MARGIN,       /* ~FFB Clip Margin: the share of the wheel's force the cars are scaled to (1 all of
                                   it), so that normal driving stays under the wheel's maximum; set by the
                                   calibration's scenarios. */
    PORT_FFB_STANDSTILL,        /* ~FFB Standstill Force: the parking effort at rest (the tyres twisted, then
                                   sliding) at most this share of the wheel's force; 0: the car's own. */
    PORT_FFB_SW_POWER,          /* ~FFB Software Power: the share of the wheel's force its own software lets through (its
                                   "power" or "strength", as it shows it; 1 all): the real force per car's newton metres
                                   are those of the wheel's maker's figure times it. Its motion cannot tell it (a force
                                   and an inertia scale together): the player reads it in his software. */
    PORT_RF_CAR_SIGN,           /* ~Real Feel Car Sign: Real Feel (~Force Feedback Model 2) for a car its file has no
                                   section of: MaxForceAtSteeringRack takes the sign the car's rack force needs (its
                                   sign against the bars' torque towards Steer Left, from the car's physics), so that
                                   the force pulls the way the steering does (the PC's default, the user's choice: Real
                                   Feel's own default sign pulled a third of the cars the wrong way); 0 Real Feel's (its
                                   default's sign for every car: the player reverses a car with its keys) */
    PORT_WHEEL_FIRMWARE,        /* ~Wheel Firmware Fixes: the steering wheels' firmware particularities the port acts on
                                   (docs/PORTING_PC.md, "The wheels' makers"; packs/wheels): every periodic effect a sine
                                   on a wheel whose firmware plays only sines (its pack's trait sine_only, or a waveform
                                   the device refused), and the game's gain carried by each effect on a device whose
                                   driver refuses the device's gain. 0: DirectInput as the game uses it. */
    PORT_STEERING_PER_CAR,      /* ~Steering Per Car: each car's own steering wheel rotation and power steering (PORTING
                                   "The steering wheel's rotation and the power steering of each car"; steering.h): the
                                   player's file from the launcher's "Steering per car", a modder's file beside the car,
                                   the HDV's comment, else the controller file's Steering Wheel Range (the game's). The
                                   steering's axis scaled so that the car's full lock is at its rotation, the drawn
                                   wheel turning 1 for 1 with the real one, a soft stop by the force feedback; the power
                                   steering lightens the effort the force feedback gives. Without a real wheel (a pad:
                                   FFB Device Type 3, the keyboard: steering.h steering_real_wheel) the drawn wheel
                                   turns through the car's rotation, the axis not scaled, and the pad's steering column
                                   (~Pad FFB Steering) takes the car's power steering. 0: the game's rule (one rotation,
                                   Steering Wheel Range, for every car; no power steering) */
    PORT_PAD_FFB_STEERING,      /* ~Pad FFB Steering: with a pad, the stick pushes a steering column on which the car's
                                   own steering torque pushes too (padsteer.h; PORTING "The pad's steering by the force
                                   feedback"): the steering is soft, comes back by itself and counter-steers by itself
                                   when the rear lets go and the stick is released; the pad's motors keep the shocks.
                                   Only when the controller file's force feedback type is the rumble pad (FFB Device Type
                                   3, "Game Pad") and the steering is one axis of a controller: never with a wheel. 0: the
                                   game's, the stick sets the steering at once */
    PORT_PAD_STICK_FORCE,       /* ~Pad Stick Force: how hard the stick fully over pushes the pad's steering column
                                   (~Pad FFB Steering), 0.5 to 2: more turns the steering in quicker, less makes it
                                   gentler; the response around the centre (the straight line's small corrections)
                                   stays the same whatever this value; 1 the rule's */
    PORT_PAD_FEEDBACK,          /* ~Pad Steering Feedback: the car's own steering torque in the pad's steering column
                                   (~Pad FFB Steering), 0.25 to 2: more brings the steering back and counter-steers
                                   harder, less leaves it freer; 1 the car's own */
    PORT_PAD_GRIP_LIMIT,        /* ~Pad Grip Limit: with the pad's steering column (~Pad FFB Steering), the stick turns
                                   the steering no further than the angle at which the front tyres work at their peak
                                   slip (their tyre file's, at their load and speed): the column stops there, an angle
                                   that follows the speed, the load, the wet and the car, so the stick fully over gives
                                   the front's whole grip without pushing it into understeer; nothing changes before
                                   it, a counter-steer is never held back, and at a manoeuvre's speed the full lock
                                   stays. 0 to 1, the limit's strength: 0 none (the column turns on past the peak), 1
                                   the whole */
    PORT_MONITOR_PAD_MENUS,     /* ~Monitor Pad Menus: at the monitor the pad and the touch screen are the monitor page's
                                   (Triangle its camera, a touch its pointer, the d-pad and the sticks its lists), so the
                                   commands the game's session loop reads there too are left to the car: Instant
                                   Replay, the camera manager's (the five camera commands, View Next / Previous /
                                   Original Vehicle, Push To change camera view, the swingman's, the free view's, the
                                   looks but the rear look) and Toggle use of hardware plugins; 0 the game's: read at the
                                   monitor too (spec_commandes 1.4; main.c monitor_commands) */
    PORT_MENUS_4_3,            /* ~Menus 4:3: the menus' 800 x 600 in a 4:3 box centred on the screen, the screen's
                                   height for 600 (one scale for both axes; 960 x 544: 725.3 x 544 at 117.3), whatever
                                   WidescreenUI; 0 the game's: stretched over the interface's zone (display.h) */
    PORT_DRAWN_CURSOR,          /* ~Drawn Cursor: a cross drawn at the menus' cursor (the console has no system pointer);
                                   0 the system's cursor, cursor0..3.cur, as the game */
    PORT_NO_FRAME_LIMITER,      /* ~No Frame Limiter: Max Framerate and Active Sleep Time not applied (the display's
                                   vertical sync paces the console); 0 applied as the game */
    PORT_TOUCH_GESTURES,        /* ~Touch Gestures: the menus' pointer (the touch screen, a mouse's left button) is a
                                   finger: a press acts at once, a list's lines follow it, its bar follows it, the wheel
                                   scrolls the list near the cursor; 0 the game's mouse (spec_pc_video 9.8, menumouse.h):
                                   one event a frame, the widget pressed kept until the release, Click actions at the
                                   press, the button's own and Release ones at a release over it, the lists' arrows,
                                   page and thumb, the spinners' repeat, never a list dragged; the buttons' images by
                                   the game's states (under the pointer, pressed), the vehicle and upgrade trees as the
                                   game's scroll boxes (in units), the showroom turned by a left drag, the floating
                                   tooltip, the in-car box of Escape picked by a release over its line. With 1 the
                                   showroom turns by itself as the game's when let go and the buttons keep the port's images */
    PORT_PAD_SKIPS_VIDEOS,      /* ~Pad Skips Videos: a button of the pad (or the touch screen) ends a full-screen video,
                                   the console having no keyboard; 0 the game's: a key of the keyboard only (spec_pc_video
                                   9.15) */
    PORT_EXIT_BOX_KEYS,         /* ~Exit Box Keys: the menu of Escape in the car is driven by the pad (cross pad, Cross,
                                   Start or Circle) and a keyboard's arrows, Enter and Escape; 0 the game's: only the
                                   mouse while it is open (spec_interface_restante 1.5). 1 on the Vita (no mouse) */
    PORT_SKIP_FORMATION_PAD,    /* ~Skip Formation Pad: the Vita's rear touch pad stands for the keyboard's Space of
                                   "Press SPACE To Skip Formation Lap" (spec_formation 3.8), the console having no
                                   keyboard and every button a command of the race; 0 the game's: the Space key only */
    PORT_KIOSK_PAD_RETURN,      /* ~Kiosk Pad Return: a kiosk's session ([AUTOLAUNCH] QuickRace) goes back to the main
                                   menu at any button or touch of the console, which has no keyboard; 0 the game's: the
                                   Escape key of the keyboard only (code 1 of the keyboard's queue), or the automatic
                                   return of No AI Control 0 */
    PORT_STUDIO_PAD_UNDO,       /* ~Studio Pad Undo: in the Replay Studio, Square stands for the keyboard's Ctrl+Z
                                   (undo) and R held with Square for Ctrl+Y (redo), once a press: the console has no
                                   keyboard, and Square has nothing to do in the menus (the d-pad moves the cursor,
                                   Cross presses, Circle goes back, Triangle the cameras, Select the pictures, Start
                                   exits, L and R scroll a list, which the studio has none of); 0 the game's: the keys
                                   only */
    PORT_HELP_BAND,             /* ~Help Band: the menus' help line is the port's dark band across the bottom (y 577),
                                   with the tooltip of the widget under the finger; 0 the game's: each
                                   GENERIC_TOOLTIPGIZMO of the layer shows the TOOLTIP of the widget under the pointer
                                   in its own rectangle, font and justification, without a band, nothing when no widget
                                   is under it (spec_interface_restante 10.1). The port's own messages (status, the
                                   championship's) keep their band on both machines. 1 on the Vita (no hover) */
    PORT_STILL_MENU_VIDEOS,     /* ~Still Menu Videos: the menus' Bink backgrounds keep their first frame, as with UI
                                   Background Animation off (none decoded after it); 0 the game's: animated. 0 on both
                                   machines: a key for a console that would not keep up (prof movie:) */
    PORT_SHARED_OPPONENT_COCKPITS, /* ~Shared Opponent Cockpits: an opponent model of another cockpit shows the player's
                                   car's instruments (its dials, LEDs and LCD drawn with the player's set, the watched
                                   car's values); 0 the game's: each model its own set (its cockpit info, faces and
                                   pictures, cockpit.c), the memory of every cockpit model of the field */
    PORT_RMAP_SECONDS,          /* ~Reflection Map Seconds: a reflection mapper's map is drawn again at most every N s of
                                   real time (on top of its UpdateRate); 0 the game's: at its UpdateRate (spec_scene_reflets
                                   14.3). 0 on both machines: a key for a console that would not keep up (on the Vita a
                                   cube waits for the GPU and is read back and resampled by the CPU, PORT_VITA_CUBE_LATLONG:
                                   8 to 10 ms a 128 CUBIC map in Vita3K, 60 img/s held at WORLDREF's 0.2 s; the log's
                                   "reflection mappers:" line) */
    PORT_OPPONENT_SOUND_BANKS,  /* ~Opponent Sound Banks: the different .sfx of the other cars whose samples are kept
                                   besides the player's; a car past them sounds with the player's. 0 no limit, as the
                                   game (every car's own sounds) */
    PORT_LAZY_INSIDE_SOUNDS,    /* ~Lazy Inside Sounds: the other cars' inside samples are read when a camera first
                                   rides in one of them; 0 with the car, as the game */
    PORT_OPPONENT_SOUNDS_AT_LOAD, /* ~Opponent Sounds At The Load (docs/PORTING_PC.md "No load during the race"): the
                                   files of every field car's sounds read with the session's field, at once on the
                                   worker threads; their banks are still made when each car first sounds, from them
                                   (the same banks, the same samples). 0: each car's files read when it first sounds
                                   (when it leaves its garage: a frame of 1.5 s for a bank of 40 MiB). The Vita 0: its
                                   ~Opponent Sound Banks keeps one, and its memory reads only what sounds */
    PORT_MONO_SOUNDS,           /* ~Mono Sounds: a stereo sample of a car or of the scene is kept as one channel (the mean
                                   of the two), half the memory; 0 the game's: both channels kept, each at its side's
                                   level of the voice (AIL_set_sample_volume_levels, spec_son 13) */
    PORT_STILL_TRACK_VIDEOS,    /* ~Still Track Videos: a scene's texture that is a Bink video (the jumbo screens, movie.h)
                                   shows its first frame, decoded at the load, and no other: a frame decoded in a
                                   picture of the race is time the console may not have ("prof movie:": decoding and
                                   conversion of each frame, 15 to 30 a second while the screen is drawn); 0 the
                                   game's: played while drawn, with Play Movies */
    PORT_FOV_BELOW_34,          /* ~FOV Below 34 (an option of the PC, off on both machines: the game's rule): Vertical
                                   FOV Angle read from 1 to 100 degrees instead of the game's 34..100, so a value under
                                   34 narrows the cameras on the car (34 still keeps the camera's own); rfpc.ini's
                                   FovBelow34=1 sets it on the PC (port_override). Changes the picture */
    PORT_FULL_COLOR_UI,         /* ~Full Color UI (an option of the PC, off on both machines: the game's rule): Low Detail
                                   UI ignored, the interface's images and fonts kept at full colour (display_ui_*);
                                   rfpc.ini's FullColorUI=1 sets it on the PC. Changes the picture */
    PORT_FPS_TEXT,              /* ~FPS Text: the port's "N FPS" in yellow at the top right of the menus' space, over the
                                   race (the console has no keyboard for the game's own counter, Ctrl+F: vidstats.h); 0
                                   none, as the game */
    PORT_ONE_VIEW,              /* ~One View: Config.ini's SubViews = 2 not applied: one 3D view (the side views are two
                                   more whole drawings of the scene, spec_pc_video 9.10); 0 the game's three views */
    PORT_AI_TURNS_INTO_STALL,   /* ~AI Turns Into Its Stall: an AI car (the player's under the AI included) whose stall
                                   has no stall stub in the AIW (its stall waypoint is a lane point, without a link:
                                   every pit of Brianza_JR) turns into its box and stops on it, as at a stall with a
                                   stub (ai.c approach_stall: the walk slows for the lane point nearest PitPos, the
                                   latitude imposed from 1.34 K, the brake under 0.5 m). 0 the game's rule: the car
                                   drives past its stall in the lane, brakes once its waypoint is 10 m beyond the
                                   stall's, stops there and is set on PitPos at rest (a jump of 15 to 44 m at
                                   Brianza_JR). The user's choice. Changes where the AI stops. Read at each session's
                                   start */
    PORT_AI_PARKS_ON_GRID_SLOT, /* ~AI Parks On Its Grid Slot: in a formation before a standing start, an AI car (the
                                   player's under the AI included) whose grid slot has no one-point branch in the AIW
                                   (grid number + pitlanes: Brianza_JR has none) aims at its slot all the same, as at a
                                   slot with its branch: the slot taken as that branch's point, hung from the main
                                   loop's point before it (ai.c slot_wp_of, Bot.slot_in, the walk's last hop): the walk
                                   brakes to 0 m/s on the slot, the approach sets the car on it within 0.5 m, and the
                                   lights wait for the field lined up (the game's rule, spec_formation 3.6.2). 0 the
                                   game's rule (the game finds no slot, 0x57BC stays 0): the field drives on at the file
                                   law, lap after lap, and the lights come only with Space (the real game's recording
                                   042). A slot with its branch is the game's whatever the value. The user's choice.
                                   Changes where the AI stops. Read at each formation's start (the field) and each
                                   session's start (the player's car) */
    PORT_AI_GRID_PARK_DECEL,    /* ~AI Grid Park Deceleration: with ~AI Parks On Its Grid Slot at 1, on a slot without
                                   its branch, the deceleration (m/s^2) of the speed profile each car follows down to
                                   its slot in the formation's phase (ai.c park_speed: from Vf at this rate to a walking
                                   pace of 2 m/s, 6 m at that pace, a stop at 1 m/s^2, 0.25 m short of the slot, the car
                                   set on it once under 0.1 m/s): 2, about what a single-seater loses lifting off at 100
                                   km/h, a quarter of the AI's full braking. The user's request ("slow the cars down
                                   progressively, park them gently"). 0 the port's first approach (the walk's hop
                                   braking at the AI's full rate 49 to 61 m short, the game's approach setting the car
                                   on its slot at 5 to 7.5 m/s). Not the game's (no rule of the game parks a car on a
                                   slot without its branch). Read at each formation's start */
    PORT_SESSION_END_LIKE_RACE, /* ~Session End Like A Race: at the end of a practice, a qualifying or a warm-up (phase
                                   8), an AI car of the field still in the lane on its way out comes back in at its
                                   first pit entry (ai.c advance): every car finishes the lap it is on, comes in and
                                   parks, as after a race's flag. 0 the game's rule (spec_stands 12.5): such a car
                                   finishes at its out lap's crossing and parks after one more lap. A car waiting in its
                                   garage at the end no longer goes out at either value (the real game: ai.c
                                   end_holds_garage, spec_stands 12.8). The player's car under the AI keeps the game's
                                   rule. The user's choice. Changes the session's end. Read at each test */
    PORT_SHARED_STALL_WAITS,    /* ~Shared Stall Waits A Lap: two cars of one pit (PitGroup) share its stall, and the
                                   game lets the second drive into the first (its queue holds a car's decision only
                                   while another of its pit has asked for its stop and is not yet in the lane; its
                                   approach ignores a car standing at its stall). With 1 an AI car (the player's under
                                   the AI included) whose decision 2 s past the line, or under a caution, asks for its
                                   stop while another car of its pit (the player's car included) has asked for its own,
                                   is in the lane for the stall, is served, stands on it or leaves it, asks nothing then
                                   and decides again a lap later, if its fuel reaches that lap (ai.c stall_wait_lap);
                                   one that comes in all the same holds on the lane short of its stall while the stall
                                   is taken (hold_for_stall). 0 the game's rule. The user's idea. Changes when and where
                                   the AI stops. Read at each decision and each tick of an approach */
    PORT_FORMATION_GUIDE,       /* ~Formation Guide (docs/PORTING.md "The places kept in the formation's queue"; the
                                   author's request of 7 December 2026: a visual guide to the car to stay behind): in
                                   the formation and under a caution, while the player drives in the queue, a green
                                   chevron pointing down over the car he must follow (the safety car when he heads the
                                   queue behind it), the same car the game's "Stay Behind" message names; its size
                                   falls with the distance as the vehicles' labels' (race_follow_mark, hud.c), shown
                                   from 3 to 400 m in the picture's margins, whatever Display Vehicle Labels; on an
                                   online client the car the server's race control names (protocol 24). 0 the game's
                                   (the message alone). Hidden in the launcher */
    PORT_QUEUE_PLACES_KEPT,     /* ~Queue Places Kept (docs/PORTING.md "The places kept in the formation's queue"; the
                                   author's request of 7 December 2026: no car passes another in the formation or
                                   under the safety car, the players' cars included): in a formation's two files, the
                                   car of a row with the later grid place (the human player's partner too) goes at most
                                   2 m ahead of its row partner, from 2 m behind it on (the partner's speed a second
                                   ahead plus 0.4 of the signed gap along the lap, +2 m), while that partner is within
                                   80 m behind it and is a car to follow (a player out of place is not,
                                   spec_drapeaux_joueur 3.8); and in any two files the law on the car the row partner
                                   follows keeps the signed gap when the car is ahead of it; under a caution, a car
                                   out of the pits (its counter set from the safety car's) takes its place in its file
                                   by its place on the track, not the tail, and keeps its next crossing of the line
                                   (ai_yellow.c file_place, line_count). 0 the game's rule
                                   (spec_drapeaux 3.4.6, spec_safetycar 3.5): the heads settle 20 m behind the safety
                                   car whatever their partner does, and the partner's law reads the 3D distance, which
                                   has no sign, so a car beside or ahead of that car reads a gap behind it; a pole
                                   player holding 30 m behind the safety car has the second of the grid 10 m ahead of
                                   him; a car out of the pits goes to the tail, the cars it came out ahead of take it
                                   for a car they lap and pass it at 0.8 Vf at least (spec_peloton 4.13), and its next
                                   crossing is taken back as any car's out of the file (spec_safetycar 3.5.1): it reads
                                   the car it follows a lap farther, 2 Vf through the queue (Mills_Long, F1 2000: past
                                   6 cars at 53 to 69 m/s). Changes the AI's speed and order in the two files and under
                                   a caution. Hidden in the launcher */
    PORT_SAFETY_CAR_PICKUP,     /* ~Safety Car Pickup (docs/PORTING.md, the same): under a caution, the safety car's
                                   place in the queue (its frozen counter x L + its lap distance in its timing sector,
                                   spec_safetycar 3.5.3) stays continuous when its lap distance passes the AIW's start
                                   while its timing sector is the 1 the caution set (its start from [AUX] 1 before the
                                   line, through the lane): its counter goes up by one lap, so the field follows it at
                                   once. 0 the spec's rule: its place drops by a lap there, the head of the queue reads
                                   the safety car a lap behind it and crawls at the law's floor (5 m/s) until the safety
                                   car has come round the whole lap to pass the queue (Mills_Long, F1 2000: 121 s at
                                   17 km/h). A car out of the pits under the caution takes the safety car's counter
                                   (0 in the game). Changes the AI's speed under a caution. Hidden in the launcher */
    PORT_AI_CAREFUL_IN_LANE,    /* ~AI Careful In Pit Lane: on the pit branch going in and in the pit lane (the game's
                                   states 8 on the branch and 9) an AI car (the player's under the AI included) keeps
                                   behind any car in its path ahead (the human player's included; a car at its garage's
                                   spot or its stall only while its side is in the path) the speed from which it could
                                   still stop 7 m (the game's file distance, place to place) behind it on half its own
                                   braking (its walk's deceleration b), 0.1 s after the car ahead began to brake with
                                   all of b, or stopped at its stall's lane point when it heads there (ai.c lane_care:
                                   ceiling A, without the traffic's floors, the brake 1 under 0.5 m/s): Gipps' safe
                                   speed sqrt((b tau / 2)^2 + b (s + T) - b v tau / 2) - b tau / 2, s = d - 7, d the
                                   gap, T = min(v_o^2 / 2 b, its stall's distance), v_o its speed. 0 the game's rule
                                   (spec_peloton2 9.2): the lane's file at 7 m with a floor of 5 m/s (0.9 Vp before
                                   XPITIN), which takes a car into one that brakes to a stop or turns into its stall.
                                   The user's request. Changes the AI's following in the lane. Read at each tick of a
                                   car there */
    PORT_AI_WEATHER_TYRES,      /* ~AI Weather Tyre Stops: an AI car (the player's under the AI included) changes at a
                                   stop between its dry compound and the rain compound the game's preparation would take
                                   (the game's names: Intermediate, Wet or Monsoon Compound): toward the one whose AI
                                   grip at the track's wetness on the path is the larger (the TBC's DryLatLong and
                                   WetLatLong, spec_ia_pneus 3.4), when the time it gains over the laps left (each set's
                                   grip as the game's AI tyre computes it: the fitted one worn and warm, the new one
                                   cold) pays the stop's cost (the pit branch at the lane's limit, the four tyres) times
                                   its driver's margin by its Aggression (1 + a before rain tyres, 2 - a before dry
                                   ones). Its decision 2 s past the line asks for the stop, in its pit's queue and with
                                   ~Shared Stall Waits A Lap (ai.c weather_tyres, wx_pays); its crew fits the wanted
                                   compound at any stop (weather_service). A TBC without the game's rain names never
                                   changes (every installed series). 0 the game's rule (spec_meteo 6.1): the rain
                                   compound at the preparation only. The user's request. Changes the AI's stops in the
                                   rain. Read at each decision and each stop */
    PORT_AI_PLAYER_PHYSICS,     /* ~AI Player Physics (docs/AI_PLAYER_PHYSICS.md; a function of the port, not of the
                                   game): every AI car of the field but the safety car runs on the human player's
                                   physics, the multibody model and the player's tyre at the player's 9 steps of
                                   1/360 s a tick (physics_ai_full.c), with a model of its own built from its own
                                   vehicle and setup; the stock AI controller drives it, its gearbox the player's
                                   automatic box with the auto clutch; its grip is the human's (no AI grip key acts on
                                   its body). A car whose PM the model cannot run stays on the AI's model. 0 the game's
                                   (every AI car on the AI's own model). Off in a network session and on the Vita
                                   whatever the value. Changes the race. Read at each session's start */
    PORT_ANIMATED_PIT_CREW,     /* ~Animated Pit Crew (a function of the port, not of the game: crew.h, PORTING "Animated
                                   pit crew"): with a crew set installed in the port's own folder
                                   (plat_pit_crew_dir, ~Pit Crew Folder, ~Pit Crew Set), the player's pit crew is that
                                   set's men, animated on the service's own times, in place of the game's still
                                   STARTBOX.GMT; 1 its light crew only (the roles marked Lite: the lollipop man), 2 the
                                   whole crew; 0 the game's crew. Without a set installed: the game's crew, whatever the
                                   value. Read at a track's load */
    PORT_PIT_CREW_LOW_MODEL,    /* ~Pit Crew Low Model: the set's ModelLow (fewer triangles and bones, a smaller map)
                                   instead of its Model; 0 the Model. Read at a track's load */
    PORT_PIT_CREW_CPU_SKINNING, /* ~Pit Crew CPU Skinning: the crew's vertices turned by the processor, written to a
                                   buffer once a frame, drawn by the materials' own programs; 0 by the GPU (programs with
                                   skin, gfx.h GfxProgDesc.skin), the processor only when such a program cannot be made.
                                   Read at a track's load */
    PORT_PIT_CREW_CAR_KIND,     /* ~Pit Crew Car Kind: the fuel man's place from the car's own model (spin.c
                                   car_kind_measure: no body above either front tyre is an open-wheeler): behind the driver
                                   (the cockpit file's Eyepoint) at the chassis' side on an open-wheeler, over the rear
                                   wheel of his side on a closed car; 0: at the HDV's FuelTankPos (Anchor=Filler). The game
                                   has no animated crew nor any open-wheel key. Read at each stop */
    PORT_AI_PIT_CREWS,          /* ~AI Pit Crews: an animated crew at each AI car's own stall too (the game makes a crew
                                   for the local player's car only, spec_stands 8.2): called when the car enters the lane
                                   for its stall, the set of its own kind (~Pit Crew Car Kind), the same content shared,
                                   posed only within the game's crew's LOD distance (race.c capture_crew, crew.h); 0 the
                                   player's car's crew only. Read at a track's load */
    PORT_PIT_CREW_MIN_STOP,     /* ~Pit Crew Sets The Minimum Stop: with an animated crew loaded, no stop is shorter than
                                   its men's gestures (crew_min_stop): the service lasts the longer of the game's own time
                                   (tyres, fuel, repairs, settings, everything it counts) and the time the crew's work
                                   needs, the jacks held up until each wheel's man is done, the fuel's flow started once
                                   the nozzle is in, the release once the work is done; a long service keeps its own
                                   length. A set with TyresAfterFuel (the GT set) lifts the car only once the nozzle is
                                   out: its fuel and its tyres add up (the user's choice of 8 December 2026, from a real
                                   GT stop). The player's stop, the AI's stop of the player's car and (with ~AI Pit Crews)
                                   the AI cars' stops. 0: the game's service exactly, the gestures squeezed into it (1 to
                                   3 times faster). Changes the stops' durations. Read at each stop */
    PORT_PIT_CREW_FULL_DETAIL,  /* ~Pit Crew Full Detail: the PLR's Pitcrew Detail read as 2, whatever the player's
                                   value or the graphics preset (settings.c settings_pitcrew_detail; Basic and Normal
                                   write 0, High 1): the game's crew (STARTBOX.GMT) and the lane's workers loaded at
                                   every track (track.c actors_load), so the animated crew too (crew.c), and the grid's
                                   hostesses all made, posed as the game poses them at 2 (race.c girls_place). Every
                                   player sees the crew, and the stops last as long for everyone: with ~Pit Crew Sets
                                   The Minimum Stop a stop's length depends on a crew being loaded (two players in a
                                   race, one at 0: no crew, shorter stops). The menu keeps showing and saving the
                                   player's value. 0: the PLR's value, as the game. Read at a track's load */
    PORT_PIT_CREW_OPEN_PACE,    /* ~Pit Crew Open-Wheel Pace: with ~Pit Crew Sets The Minimum Stop, the speed the open-wheel
                                   set (crew.ini Kind=Open) plays its service's gestures at (1 the clips' own speed; the
                                   closed-wheel set always plays them at 1): the open-wheelers' stops are the quicker ones.
                                   1.5 makes the F1 set's four-tyre work (10.5 s at its clips' speed) fit an installed F1
                                   car's refuelling stop (BMW F1 2007: TireTime 5.5 s, about 7 s with its fuel) */
    PORT_PIT_CREW_CLOSED_PACE,  /* ~Pit Crew Closed-Wheel Pace: the same for the closed-wheel set (Kind=Closed) on a
                                   closed car. Its clips do a side's front wheel then its rear one with two men a side,
                                   so a four-tyre change takes 24.9 s at the clips' speed, twice the 7 to 12 s of the
                                   installed closed cars' services; 2 brings it to about 12.5 s (the user's choice) */
    PORT_PIT_CREW_STOCK_CARS,   /* ~Pit Crew Stock Cars: with ~Pit Crew Car Kind, a car that is not an open-wheeler and whose
                                   HDV applies the game's stock car rules ([GENERAL] Rules=1, the garage's rules for stock
                                   cars, spec_garage_moniteur 3.6) is a stock car: the stock-car set (crew.ini Kind=Stock),
                                   else the closed-wheel set. rFactor has no other stock-car key; installed: the three
                                   NSC06 HDVs only. 0: a closed car. Read at each stop */
    PORT_PIT_CREW_STOCK_PACE,   /* ~Pit Crew Stock-Car Pace: with ~Pit Crew Sets The Minimum Stop, the speed the
                                   stock-car set (Kind=Stock) plays its service's gestures at on a stock car. Its four
                                   wheel men each do one wheel in the game's own jacks' windows (NSC06 TireTime 6.5 s
                                   two tyres, 11.5 s four: the right side lifted 1.2 to 6.5 s, the left 6.2 to 11.5 s);
                                   the men of the side served first take 9.80 s (garage on the clips' side) or 10.50 s
                                   (mirrored) at the clips' speed to close and work, 6.4 s from the service's start to
                                   that side's drop: from 1.64 on every tyre stays inside the game's windows on either
                                   side; 1.65 */
    PORT_PIT_CREW_TEAM_COLOURS, /* ~Pit Crew Team Colours: the animated crew of each car (the player's, the AI cars' with ~AI
                                   Pit Crews) dressed in its car's colours: its coveralls and helmet (crew.ini TeamSuit=,
                                   TeamHelmet=) coloured on one fixed motif with the two or three most present colours of
                                   the car's livery (its body map), the neutral maps' shading kept (crew.c crew_team_livery);
                                   the skin, the gloves, the shoes and the visor keep their maps. The value: the coloured
                                   maps' side at most (texels; each a map per set and colours, RGBA with its levels); 0 the
                                   sets' own maps. Read at a track's load */
    PORT_DYNAMIC_SKY,           /* ~Dynamic Sky (a function of the port, not of the game: sky.h, PORTING "Dynamic sky,
                                   clouds, weathers and storms (the port's own)"): the mesh of the scene's SKY instance
                                   (each track's own dome) drawn by the port's sky program in place of its textures: the
                                   atmosphere of the game's hour and sun, the moon, the stars, volumetric clouds from the
                                   weather, the lightning, the scene's fog at the horizon; 0 the game's sky pictures. The
                                   Vita keeps the game's (its GPU has no room for the march). Read at a session's start */
    PORT_SKY_AFTER_SCENE,       /* ~Sky After The Scene (docs/PORTING_PC.md "The sky after the scene"): the sky's buckets
                                   (the dome's clouds, the sky's lots) drawn after the opaque scene and the cars, at the
                                   far plane where nothing covers them, instead of first under everything: the same
                                   picture, the clouds' march only where the sky shows. 0 first, as the game. The Vita
                                   keeps the game's order (its tiles hide what is covered by themselves) */
    PORT_SKY_CLOUD_STEPS,       /* ~Sky Cloud Steps: the samples of the clouds' march per pixel (8..256): the quality and
                                   the cost of ~Dynamic Sky */
    PORT_SKY_CLOUD_DEFINITION,  /* ~Sky Cloud Definition (docs/PORTING_PC.md "The cheaper versions of the effects"): the
                                   dynamic sky's march made at the main view's definition (1), or at half (2) or a
                                   quarter (4) of its width and height in a picture of its own before the view, then
                                   laid on the dome (bilinear) where the sky shows: the same volumetric clouds, softer,
                                   for a quarter or a sixteenth of their pixels; the low presets'. The Vita has no
                                   march */
    PORT_SKY_CLOUD_VOLUME,      /* ~Sky Cloud Volume (PORTING "Dynamic sky, clouds, weathers and storms (the port's own)"):
                                   the clouds' light resolved at their surface: the march steps back and goes on at a
                                   quarter of its step where it meets a cloud, the sun's light marched from 25 m in
                                   doubling steps, the scattering's octaves no brighter than the light that reaches them,
                                   the sky's light from above dimmed by the cloud over each point: lit sides and tops,
                                   grey bases and hollows (volume). 0 the first version's light (flat, as a texture).
                                   Needs ~Dynamic Sky; read at a session's start */
    PORT_SKY_CLOUD_MAP,         /* ~Sky Cloud Map (the PC only; docs/PORTING.md "The clouds' weather map (port choice)"):
                                   where the clouds stand comes from a map of the weather over 82 km made once a run
                                   (the coverage's clear spells and clusters, the cells' strength: taller and flatter
                                   clouds, a warp), and the noise volume is read through that warp, 1.6 times smaller:
                                   no lattice of the volume repeats to the horizon; the cumulus have flat bases (the
                                   profile full 6 % above the layer's base, its height even within 3 %) and sharp edges
                                   (their extinction steepened as their light's). The view, the clouds' shadow map and
                                   the camera's sun read the same volume. 0 the volume's own map (48 km), scale and
                                   profile. The Vita has none. Read once, when the sky's programs are made */
    PORT_SKY_VARIETY,           /* ~Sky Variety (PORTING "A sky per session: regimes and layers (the port's own)"): each
                                   session draws from its weather seed a regime of the sky for each band of the
                                   conditions (Sunny: blue, a few or a field of cumulus, cirrus, altocumulus, towering
                                   cumulus...; Overcast: broken or closed stratocumulus, a low stratus deck, an
                                   altostratus veil; Raining: nimbostratus, showers, a ragged deck; Monsoon: under the
                                   storm or storm cells with their anvils): the low layer's coverage, kind, base,
                                   thickness, size and patches (a worse band never less covered nor less dark than the
                                   band before it), a middle and a high layer (veil, cells, cirrus), the haze, the winds;
                                   storms darker and contrasted, rain in curtains, flashes in the clouds. 0 the
                                   weather's one look with the small draws of the first version. Read at a session's start */
    PORT_SKY_CLOUD_LAYERS,      /* ~Sky Cloud Layers (the PC only; docs/PORTING.md "The middle and high layers remade (port
                                   choice)"): with ~Sky Variety, its middle layer (altostratus veil, altocumulus cells)
                                   and high layer (cirrus) drawn as thin volumes rather than flat pictures: the middle
                                   one marched in three samples through its thickness (thicker where denser: rounded
                                   cells, a layer that thickens toward the horizon), the high one in one sample; each
                                   lit as the low clouds are, by the sun through the layer above it and by the sky
                                   (bright edges, grey cores, the glow about the sun). Their patterns from octaves turned
                                   and scaled against each other, their coverage, strength and warp read in ~Sky Cloud
                                   Map's weather map: no tile repeats to the horizon. Their shadows on the ground and the
                                   camera's sun take the same depth. 0 the first version's flat layers. The Vita has
                                   none. Read once, when the sky's programs are made */
    PORT_SKY_TRACK_CLOUDS,      /* ~Sky Track Clouds (docs/PORTING.md "The track's painted clouds under the dynamic sky
                                   (port choice)"): under the dynamic sky's clouds (~Dynamic Sky), the track's own
                                   painted cloud layers (its SCN's CLOUDSNY and CLOUDRNY instances and what hangs under
                                   them: some mods' tracks) still drawn as the game draws them, over the dynamic sky: two
                                   skies at once. 0 left out; the rest of SKYBOXI (the horizon, the mountains, the
                                   distant scenery) drawn as ever. The game's sky pictures (~Dynamic Sky 0, ~Light Sky)
                                   keep them whatever the value. Read at a track's load */
    PORT_SKY_SCENE_LIGHT,       /* ~Sky Scene Light: the scene's sun, ambient and fog colours from the dynamic sky's
                                   atmosphere and clouds (the sun's colour through the air of its height, dimmed when a
                                   cloud crosses it, overcast and rain darker, the lightning's flash); the light's
                                   direction, the brightness the AI and the HUD read and the shadows' rule stay the game's.
                                   0 the GDB's colours of the hour, as the game. Read at a session's start */
    PORT_LIGHT_SKY,             /* ~Light Sky (PORTING "A light dynamic sky on the console (port choice)"): where the
                                   dynamic sky is off (~Dynamic Sky 0, or a GPU that cannot make it), the mesh of the
                                   scene's SKY instance drawn as the clear air of the game's hour: the dynamic sky's
                                   atmosphere, exposure and tone in a table of 64 x 32 texels the processor makes again
                                   when the sun has moved (its rows a few a frame), the sun's disc and corona, the moon's
                                   lit disc, the scene's fog at the horizon; no clouds nor stars (the track's own layers
                                   over it, as the game draws them). 0 the game's sky pictures. The Vita's light version
                                   of the dynamic sky, 0 there until the console has measured it; read at a session's
                                   start */
    PORT_VARIABLE_WEATHER,      /* ~Variable Weather: the weather's spinner gets a fifth entry, "Variable": clouds, rain
                                   and storms that change during the session (weather.c, the port's chronology drawn at
                                   each session's start from the weather's own sequence). Saved in the player file as the
                                   game's 4 ("Changing weather", the game's own changing weather for a profile the real game
                                   reads); with this choice the port reads 4 as Variable. 0: 4 is the game's mode 4
                                   (<track>weather.txt), and the spinner has the game's four entries */
    PORT_WEATHER_SOUNDS,        /* ~Weather Sounds: the port's sounds of the weather (the pack of packs/weather/,
                                   ~Weather Sounds Folder): the rain's loop at the rain's strength and the storms'
                                   thunder (a near thunderclap or a far rolling by the bolt's distance) in place of the game's
                                   Ambient\thunder_N.wav, which no installation has; 0 the game's (silence) */
    PORT_RAIN_EVERY_TRACK,      /* ~Rain On Every Track: a track whose TDF declares no rain (every installed one but Lienz)
                                   gets Lienz's own reaction (Reaction=rain, raindrop.tga of commonmaps.mas, Max 4096,
                                   the game's law of the drops, spec_meteo 4.1); 0 the game's: drops only where the TDF
                                   says. Read at a track's load */
    PORT_DYNAMIC_SHADOWS,       /* ~Dynamic Shadows (a function of the port, not of the game: PORTING "Dynamic sun shadows,
                                   cloud shadows and raindrops (the port's own)"): the whole scene (track, scenery, cars,
                                   the pit crew) casts its shadows from the sun of the game's hour into cascades of depth
                                   maps, filtered with the sun's own penumbra, read by every lit program of the main view;
                                   the game's projected shadow maps are then not drawn (their blots stay). 0 the game's
                                   shadows only. The Vita has none (its backend makes no cascade) */
    PORT_DYNAMIC_SHADOW_SIZE,   /* ~Dynamic Shadow Map Size: the side of each cascade's map (texels, 512..8192) */
    PORT_DYNAMIC_SHADOW_RANGE,  /* ~Dynamic Shadow Range: the reach of the last cascade about the eye (m, 100..3000); the
                                   four others reach 1/100, 3/100, 9/100 and 3/10 of it */
    PORT_DYNAMIC_SHADOW_SUN,    /* ~Dynamic Shadow Sun Size: the sun's apparent diameter (degrees, 0..5) that gives the
                                   shadows their penumbra (its radius the blockers' height over the receiver times half
                                   of it: sharp at a car's wheels, soft under a tree); 0.53 the real sun; 0 every shadow
                                   as sharp as the smallest filter */
    PORT_DYNAMIC_SHADOW_FILTER, /* ~Dynamic Shadow Filter: the smallest filter's radius about a point (texels of its
                                   cascade, 0.5..3): the sharpest edge a shadow may have; smaller, sharper but with the
                                   map's steps showing; larger, softer */
    PORT_SHADOW_LIGHTMAPS,      /* ~Dynamic Shadows Fade Lightmaps: where the sun is hidden (the cascades, the clouds), a
                                   map the program multiplies in at another uv pair than the base map (a track's
                                   lightmap, whose baked shadows would darken the dynamic one twice) fades toward white by
                                   this share (0..1); the shadows baked in the base maps and the vertex colours stay. 0
                                   none */
    PORT_CLOUD_SHADOWS,         /* ~Cloud Shadows: the dynamic sky's clouds shade the ground: a map of the share of the
                                   sun through them, drawn each frame over 16 km about the camera from the same clouds
                                   moving with the wind, multiplies the sun of every lit program of the main view (and
                                   no longer the scene's sun colour at the camera, ~Sky Scene Light). Needs ~Dynamic Sky
                                   or ~Sky Scene Light. 0 none */
    PORT_TRUE_CLOUD_SHADOWS,    /* ~True Cloud Shadows (the PC only; docs/PORTING.md "Cloud shadows that follow the
                                   clouds (port choice)"): with ~Cloud Shadows, each cloud's shadow as the cloud is seen:
                                   the clouds' shadow map marched through the view's extinction (with ~Sky Cloud Map its
                                   sharp edges) in 40 samples, its edge softened by the sun's disc at the clouds' height
                                   (the real sun's penumbra); and the sky's light no longer raised everywhere when a cloud
                                   hides the camera's sun: the light the clouds take from the sun is given back to the
                                   ambient by the share they take over the ground about the camera (64 points 1 km apart).
                                   Under a cloud's shadow only the sun's direct light drops. 0 the first version's
                                   shadows. The Vita has none. Read once, when the sky's programs are made */
    PORT_DIRECTIONAL_LIGHT,     /* ~Directional Light: the port's lit programs (not a mod's shader) light in linear
                                   light, with the sky's light by the surface's direction: the sun on a face as the cosine
                                   of its angle (no longer every face within some 40 degrees of it held at white), the
                                   sky's light from the dynamic sky's atmosphere on six directions (bluer from above, the
                                   ground's bounce from below, the overcast sky's from above only), the ambient never more
                                   than the sky's share of the light at the sun's height; level ground keeps the game's
                                   light in the sun (and in the shade, unless the game's ambient is more than the sky's
                                   share: a low sun), the night, the lamps and what glows the game's (docs/PORTING.md
                                   "Directional light"). 0 the game's light. The Vita has none */
    PORT_AMBIENT_OCCLUSION,     /* ~Ambient Occlusion (the PC only; docs/PORTING_PC.md "Ambient occlusion (port
                                   choice)"): the sky's light in the main view darkened where the scenery and the cars
                                   hide the sky from a surface (the foot of a wall, under a car, a stand's corners): the
                                   horizons a pixel sees around it in the main view's depth (GTAO's integral, Jimenez et
                                   al. 2016), then a blur that keeps the edges. It darkens the ambient (the sky's part of
                                   it) only: never the sun, the lamps, the headlights or what glows. The port's lit
                                   programs (not a mod's shader). 0 none, the image exact. The Vita has none */
    PORT_AO_RADIUS,             /* ~Ambient Occlusion Radius: how far (metres) a surface looks for what hides its sky */
    PORT_AO_STRENGTH,           /* ~Ambient Occlusion Strength: the occlusion to this power (1 the measure, 2 twice as
                                   dark in its own terms) */
    PORT_AO_HALF,               /* ~Ambient Occlusion Half (docs/PORTING_PC.md "Ambient occlusion at half definition"):
                                   its measure (the costly pass) at half the screen's definition on each side, then its
                                   blur brings it back to the screen's pixels, each pixel taking the measures whose
                                   points lie on its own plane (a bilateral upsampling): a quarter of the measure's
                                   cost. 0 the measure at every pixel of the screen */
    PORT_MOD_SHADER_SHADOWS,    /* ~Mod Shader Shadows: a mod's own HLSL shader (RallyWorld's tracks) reads the sun's
                                   cascades and the clouds' map as the port's programs do: its pixel shader is wrapped by
                                   the backend, which finds the pixel's point from its depth and gives the shader the
                                   game's sun light (its pixel registers c1 and c3) times the share of the sun there. 0 a
                                   mod's shader as written (no dynamic shadow). The Vita has none */
    PORT_RAIN_STREAKS,          /* ~Rain Streaks: the port's rain in the air on every track in place of the game's drops
                                   (the TDF's Reaction=rain, raindrop.tga): thin translucent streaks about the camera,
                                   along the drops' way as the camera sees it (their fall, the wind, the camera's own
                                   speed), as long as the eye's exposure sees them, as many as the rain's strength, lit
                                   by the scene's light and the lightning, in its fog. 0 the game's drops (Lienz; every
                                   track with ~Rain On Every Track) */
    PORT_WET_TRACK_LOOK,        /* ~Wet Track Look: the wet ground of the main view (a lit surface facing up) darker and
                                   glossy, the horizon's light at grazing angles and the sun's glint, and, while it rains,
                                   the drops' impacts and their rings on it about the camera. 0 the game's (no wet look) */
    PORT_WET_REFLECTIONS,       /* ~Wet Reflections (PORTING "Puddles, reflections, lamps in the rain and splashes (the
                                   port's own)"): with ~Wet Track Look, the wet ground mirrors the scene: the last frame's
                                   picture and depth of the main view (copied after it) marched along the reflected ray
                                   in screen space, the sky's own picture where the ray leaves the scene, the horizon's
                                   light where it leaves the screen; the cars' head and tail lamps glint on it. 0 the
                                   horizon's light only */
    PORT_WET_MIRROR_VIEW,       /* ~Wet Mirror View (PORTING "Puddles, reflections, lamps in the rain and splashes (the
                                   port's own)"): with ~Wet Reflections, the wet ground also mirrors what the last
                                   picture does not hold (past its edges, behind a car, the cockpit or a wall): a view
                                   of its own, drawn before the main view from the main camera mirrored in the plane of
                                   the ground it looks at (half the screen's size, a margin past its field, the
                                   scenery's details at half their distances, our car and the others that look big
                                   enough; no sky, no effects), its depth marched along the reflected ray where the
                                   march in the last picture finds nothing. 0 the last picture alone */
    PORT_WET_REFLECTION_STEPS,  /* ~Wet Reflection Steps (docs/PORTING_PC.md "The cheaper versions of the effects"): the
                                   steps of ~Wet Reflections' march along the reflected ray in the last picture, 28
                                   (each step of the full march), 14 or 7 (every second or fourth of the same march:
                                   as far, coarser; its bisection at the hit kept) and ~Wet Mirror View's 24, 12 or 6
                                   alike; the cheaper reflections of the low presets. 0 the full march. The Vita has
                                   no march */
    PORT_PUDDLES,               /* ~Puddles: the standing water of ~Standing Water's map drawn on the wet ground where it
                                   lies (a texture of its depth, the same water the physics finds): flat water that
                                   mirrors the scene, the rain's rings in it, a fixed noise only roughening its edges;
                                   the water within the road's texture makes it wetter. 0 none (none either without
                                   the map) */
    PORT_STANDING_WATER,        /* ~Standing Water (PORTING "Standing water, puddles and aquaplaning (port choices)"): a
                                   map of the water the track's relief holds and gathers, made at the track's load from
                                   the game's ground over the AIW's corridor (water.h: its depressions filled to their
                                   spill, its runoff), kept in the cache; in the session the rain fills it, it dries
                                   with the game's wetness off the path and the wheels throw its water out. The value:
                                   the map's cell (m). 0 none: the game's (a wetness without water) */
    PORT_RAIN_SHELTER,          /* ~Rain Shelter: no rain under a roof (an opaque surface of the scene as it is drawn, 2 m
                                   or more above the ground: garages, covered pits, bridges and footbridges, tunnels,
                                   grandstands' roofs), found at the track's load over ~Standing Water's map (its cells
                                   under a roof take no rain, hold no water): no streaks of ~Rain Streaks there, no
                                   splashes, rings, puddles or spray, the ground dry to the eye (a soft edge), no new
                                   drops on the screen while the camera is under it. 0 the game's: the rain everywhere */
    PORT_RAIN_CAR_SHELTER,      /* ~Rain Car Shelter (PORTING "Puddles, reflections, lamps in the rain and splashes (the
                                   port's own)"): no rain on what a car's own body covers: once a frame while the track
                                   is wet or it rains, a map of the highest surface of the cars about the main view's eye,
                                   seen from straight above (every part each car draws, its glass too, and the outside
                                   body of a car seen from its cockpit); a car's surface facing up under another of its
                                   surfaces (its cockpit, a closed car's cabin seen through its glass, what its wings
                                   cover) is neither wet nor ringed, an open cockpit keeps the rain that falls in, and
                                   the rain's impacts, streaks and veil stop under a car; a car never takes the ground's
                                   standing water. The value: the map's reach about the eye (m, 8 to 128; 3.125 cm a
                                   texel). 0 the wet look's first rule (every surface facing up) */
    PORT_RAIN_CAR_WET,          /* ~Rain Car Wetness (PORTING "Rain on the cars (the port's own, after a clean-room spec)";
                                   not the game's, which keeps its cars dry): the cars take the rain. Each vertex's
                                   exposure to the sky and the heat of the wheels and exhausts (rainfx.h rainfx_expo_model,
                                   made once per car model, kept on disk); each car's 32 x 32 map of its wetness seen from
                                   above (wetting under the open sky, drying slowly below half, faster above by running
                                   off, the splashes of its wheels; its pace by its distance); its surfaces darker,
                                   glossier, with a film of water, the far ones by their mean. The value: the strength
                                   (0..1). 0 the game's: no water on the cars (the wet look's first rule, ~Rain Car
                                   Shelter's, stays) */
    PORT_RAIN_CAR_DROPS,        /* ~Rain Car Drops (PORTING "Rain on the cars (the port's own, after a clean-room spec)"; with
                                   ~Rain Car Wetness): drops landing on the cars, beading and running down their sides
                                   in streaks, turned with the car's speed, on the body and on the glass seen from
                                   outside, within 30 m (two maps repeated over every car: the drops and their runs
                                   drawn at 60 Hz, the maps made on the graphics card). The value: their strength (0..1).
                                   0 none (and no map made) */
    PORT_RAIN_WINDSCREEN,       /* ~Rain Windscreen (PORTING "Rain on the cars (the port's own, after a clean-room spec)"; with
                                   ~Rain Car Wetness): the water on the glass of the car the camera follows, simulated in
                                   an unwrap of its glass made by the port: drops landing with the rain and the speed,
                                   clinging, then running with the gravity, the car's accelerations and the air, leaving
                                   trails; the car ahead's spray, the film and the fog they leave. 0 none (the glass
                                   as the game draws it) */
    PORT_RAIN_GLASS_REFRACTION, /* ~Rain Glass Refraction (with ~Rain Windscreen): from the cockpit, the picture seen
                                   through the windscreen's water bent by it (the screen copied once before the glass is
                                   drawn). 0 the water seen without bending what is behind it */
    PORT_RAIN_BREATH_FOG,       /* ~Rain Breath Fog (with ~Rain Windscreen): the driver's breath fogs the glass near his
                                   mouth, slowly, while the car stands or creeps (gone toward 40 km/h). 0 none */
    PORT_RAIN_WIPERS,           /* ~Rain Wipers (with ~Rain Windscreen): the wipers wipe the water: the car's own (the
                                   game's WIPERLEFT and WIPERFIGHT, as the game turns them), else one drawn by the port
                                   on each car's windscreen (its blade along the glass, from the windscreen's shape),
                                   switched on and off with the rain; the water pushed ahead of the blade, its streaks,
                                   the wiped arcs on the other cars' glass. 0 none (the water stays where it lies) */
    PORT_WIPER_FILES,           /* ~Wiper Files (PORTING "The wiper tool (the port's own)"; wiperfile.h): a car model's
                                   wiper file (the wiper tool's, or a modder's beside its GEN) gives it its wipers when
                                   its own files turn none: its own blades turned as the game turns WIPERLEFT and
                                   WIPERFIGHT, or the port's blades (~Rain Wipers) laid where the file says. 0: the
                                   files are not read (the car as the game draws it) */
    PORT_RAIN_LENS_DROPS,       /* ~Rain Lens Drops (PORTING "Rain on the cars (the port's own, after a clean-room spec)"):
                                   while it rains, drops on the camera's lens: on the car's cameras (an open car's
                                   cockpit, the nose, the onboard and chase cameras) large drops near the lens, out of
                                   focus, bending and blurring the picture; on the track's cameras small ones, the
                                   picture turned over in each; born with the rain, the camera's speed and the spray
                                   coming at it, clinging then sliding with the gravity, the air and the camera's
                                   accelerations; none in a closed cabin (the windscreen's water stands for them). The
                                   drops on the screen (~Raindrops On Screen) are left out where these are drawn. 0 none */
    PORT_RAIN_MIRROR_DROPS,     /* ~Rain Mirror Drops (PORTING "Rain on the cars (the port's own, after a clean-room spec)"):
                                   while it rains, drops on the rear view's mirror: four layers of drops from large to
                                   fine running across it along the rain's fall as the mirror sees it, faster in a
                                   heavier rain, each one the mirror's picture blurred under it. 0 none (the mirror as
                                   the game draws it) */
    PORT_RAIN_CAR_DRIPS,        /* ~Rain Car Drips (PORTING "Rain on the cars (the port's own, after a clean-room spec)"; with
                                   ~Rain Car Wetness): drops leaving the wet cars within 20 m: shed by the wet body's
                                   surfaces facing up, falling from the edges of its wings and roof when it is soaked,
                                   dripping from the wheel arches out of a puddle, blown off an open car's windscreen;
                                   carried by the near cars' air, gone in their wheels, a ring where they land on the
                                   wet road. The value: the most drops at once (2,000 the effect's own limit). 0 none */
    PORT_AQUAPLANING,           /* ~Aquaplaning: a wheel in ~Standing Water's water: the water filling the road's texture
                                   wets it to the game's full wetness, the water above the texture lifts the tyre as
                                   the speed nears the critical speed of the hydroplaning laws (PAVDRN, Gallaway: its
                                   pressure, a rain tyre's tread), partly then wholly, and drags it (the contaminant's
                                   displacement drag, AMJ 25X1591). 0 the game's tyre (the wetness alone) */
    PORT_DRY_LINE,              /* ~Dry Line (PORTING "A dry line drawn by the cars, and the sun drying the track (port
                                   choices)"): with ~Standing Water's map, a wetness of the track's surface per cell of
                                   the map, the game's two at a session's start; the rain wets it whole as the game's,
                                   it dries by the game's law off the path, and each tyre rolling over a cell dries it
                                   by the heat it gives the water (its sliding and its warm tread over its footprint:
                                   its width, its load, its slip, its heat): the line the cars really take dries first.
                                   Read by each wheel's wetness (in place of the lateral table), by the AI's grip at each
                                   wheel, its line's wetness (its tables, its rain tyres' choice) and its wet line, and
                                   by the wet look (~Wet Track Look). 0 the game's two wetnesses */
    PORT_SUN_DRYING,            /* ~Sun Drying (the same section): with ~Dry Line, a temperature of the surface per cell
                                   (the game's law of the track's temperature, its sun term where the sun reaches the
                                   cell) and the sun's light a cell absorbs evaporating its water: the sun's height (a
                                   clear sky's beam), the scenery's shade (a map of the horizon over each cell made at
                                   the track's load from the scene's meshes) and the game's share of the sun through
                                   the clouds; the drying follows where the sun shines. 0 the game's drying law alone */
    PORT_SLICKS_IN_THE_WET,     /* ~Slicks In The Wet (PORTING "Slicks in the wet (port choice)"): a slick (a compound
                                   the files do not mark as treaded: not WetWeather=1, not the game's rain names, no
                                   word of a treaded tyre in its name, physics.c compound_slick) on a paved ground in
                                   the wet keeps, of its dry grip, the share a smooth tyre keeps of a treaded one's on
                                   wet asphalt at that speed (Gallaway, Rose, Scott and Schiller 1974, TTI 138-6: 0.81
                                   at 32 km/h, 0.57 at 64, 0.50 at 97), never more than its WetLatLong; the wetness
                                   blends it in as the game blends its wet grip, the player's tyre and the AI's alike
                                   (its tyre, its tables, ~AI Weather Tyre Stops' choice); with ~Aquaplaning, every
                                   compound but a slick has a tread. Nothing changes on a dry track. 0 the game's tyre
                                   (its WetLatLong whatever the tyre) */
    PORT_RAIN_TYRE_NAME,        /* ~Rain Tyre Name (PORTING "Language of the game (the game's rule)"): the game's rain
                                   compound ("Wet Compound") shown by one word of the dictionary's language in the
                                   garage and the pit menu (common.c lang_compound: French Pluie, German Regen, Italian
                                   Pioggia, Spanish Lluvia, Portuguese Chuva, Czech Dest, English Rain), where the
                                   game's dictionaries give a phrase ("Type pour pluie"). 0 the dictionary's text */
    PORT_TREAD_PER_CAR,         /* ~Tread Per Car (PORTING "Rain treads (port choices)"): the materials named TREAD,
                                   TREADMED and TREADLOW, whose image follows the compound (spec_objets_etat 3), stay
                                   each car's own (matreg.c renames them after the car's load, as the game renames its
                                   generic materials), so that every car shows its own tread images. 0 the game's
                                   registry by name: the first car loaded with such a material gives its definition
                                   (its textures) to every later car's */
    PORT_TREAD_PER_WHEEL,       /* ~Tread Per Wheel (the same section): each wheel's TREAD materials show the image of
                                   the compound mounted on that wheel (a front and a rear compound may differ). 0 the
                                   game's: one image for the car, the compound mounted last */
    PORT_HEADLIGHTS_IN_RAIN,    /* ~Headlights In Rain: the cars' headlamps light the port's rain in their cones (the
                                   streaks brighter, a glow of the mist), the tail lamps about them. 0 the scene's light
                                   only */
    PORT_RAIN_VISIBILITY,       /* ~Rain Visibility: the weather's fog no nearer than the visibility of the rain falling
                                   (its rate, water.h; Atlas's observed visibility 11.6 R^-0.63 km, at the contrast of
                                   0.055: track.c fog_weather), never farther than the dry day's, and without the port's
                                   sky halving it under the rain. 0 the game's fog states (the AIW's RainyFogPlanes) */
    PORT_RAIN_SPLASHES,         /* ~Rain Splashes: the drops splash on the ground about the camera, each impact as the
                                   rain's drops and the ground make it (splash.c: the drop's size from the rain's rate,
                                   its speed, whether it splashes on the film, its crown, droplets and, in a puddle, its
                                   jet; grass and kerbs their own), drawn one by one while a splash is wide enough on the
                                   screen (~Rain Splash Pixels, ~Rain Splash Budget), and the cars throw a mist of spray
                                   behind their wheels on a wet track, more as they go faster, in place of the game's
                                   spray quads. 0 the game's spray (the TDF's) */
    PORT_RAIN_SPLASH_VEIL,      /* ~Rain Splash Veil: with ~Rain Splashes, the splashes too small or too far to be drawn
                                   one by one drawn together over the wet ground of the main view (a pass over its
                                   depth): a veil as thick as their layer seen at the eye's angle, and glints about a
                                   pixel wide, to the end of the view (the drawn ones never end on an edge). 0 none: the
                                   splashes drawn one by one only */
    PORT_RAIN_SPLASH_PIXELS,    /* ~Rain Splash Pixels: the least width on the screen (pixels) of a splash's crown drawn
                                   by itself; a smaller one goes to the veil. The reach of the splashes drawn one by one
                                   follows the screen's definition and the view's angle */
    PORT_RAIN_SPLASH_DEFINITION, /* ~Rain Splash Definition (docs/PORTING_PC.md "The cheaper versions of the effects"):
                                   the splashes, the spray and their veil drawn at the main view's definition and
                                   samples (1), or (2) in a picture of half its width and height with one sample, laid
                                   over the view by their depths (each pixel the half picture's nearest texels whose
                                   depth is like its own): the same effects, a quarter of their pixels; the low
                                   presets'. The Vita draws them as 1 */
    PORT_RAIN_SPLASH_ONE_SAMPLE, /* ~Rain Splash One Sample (docs/PORTING_PC.md "The splashes in a picture of one
                                   sample"): at ~Rain Splash Definition 1 on a screen of several samples (FSAA), the
                                   splashes, the spray and their veil drawn at the view's definition into a picture of
                                   one sample, tested against the screen's depth, then laid over the view once a pixel:
                                   each of their layers blended once a pixel, not once a sample (a soft mist needs no
                                   anti-aliasing). 0 (the PC's): drawn in the screen, at its samples; 1 is not the same
                                   picture (a dense mist up to 61 levels of 255 brighter: its many faint layers summed
                                   with 10 bits of mantissa in the picture, 6 in the screen's R11G11B10F) nor faster on
                                   the bench. The Vita has one sample */
    PORT_RAIN_SPLASH_BUDGET,    /* ~Rain Splash Budget: the most splashes drawn one by one in a frame (the processor
                                   builds each): past it, the least drop drawn by itself grows with the distance (the
                                   others go to the veil) */
    PORT_RAIN_SPLASH_WORKERS,   /* ~Rain Splash Workers: worker threads that build the splashes beside the drawing thread
                                   (the same splashes whatever the count); -1 the machine's cores but one, twelve at
                                   most; 0 the drawing thread alone */
    PORT_SPRAY_DROPS,           /* ~Spray Drops (PORTING "The cars' spray: drops thrown by the wheels (port choice)"):
                                   with ~Rain Splashes, the cars' spray as drops thrown by each wheel where it is, by the
                                   water under it then (~Dry Line's cells, else the game's wetness, and the standing
                                   water), their sizes from published measurements of a rolling tyre's spray, carried by
                                   the car's wake (the large ones falling back, the small ones floating as a mist), drawn
                                   as drops near the eye and as a mist farther, lit by the sun, the sky and the lamps; the
                                   value the most drops in the air at once (each standing for many). 0 the first version's
                                   plume of puffs behind each car */
    PORT_SCREEN_RAINDROPS,      /* ~Raindrops On Screen: in the cockpit views, while it rains, drops on the windscreen or
                                   the visor: they gather with the rain's strength, run and are blown away with the speed,
                                   and bend the picture behind them. 0 none */
    PORT_LIT_INSTRUMENTS,       /* ~Lit Instruments (PORTING "Lit instruments with the headlights (port choice)"): while a
                                   car's headlights are on in the dark, its instruments are lit from behind: the faces
                                   of its gauges with their needles, its readouts and LCD (what the cockpit info names),
                                   the screens and dials its model names so (LCD, SCREEN, DISPLAY, MFD, GAUGE...), a
                                   softer light on its buttons and switches;
                                   a light of their own whatever the scene's, as strong as the scene is dark by the
                                   game's own measure (the sun's brightness: none above 0.94, where the game's AI turns
                                   its headlights on, all of it under 0.5, where its steward asks for them), the rest
                                   of the cabin left dark. The value: that light at night, a share of the face's own
                                   picture (0..1); 0 the game's (the instruments only as their materials light them) */
    PORT_DEFORM_AI_CARS,        /* ~Deform AI Cars: the AI cars' bodies dented as the game dents every car's (spec_deformation:
                                   the meshes of their DeformableInstance, each car its own copy of the parts a dent moved);
                                   0 the drawing dents the player's car only: an opponent model keeps no CPU copy of its
                                   meshes and no car of it takes one (memory; PORTING "Deformation of the cars: the game's
                                   rule, every car"). The collision hulls of every car are dented on both machines (the
                                   simulation). Read at a model's load */
    PORT_LIGHTS_FOLLOW_BODY,    /* ~Lights Follow The Body: the meshes of a car's lamps (HLIGHTDS, HLIGHTPS, BLIGHTDS, BLIGHTPS,
                                   REVERSELIGHT, RAINLIGHT, WARNINGLIGHT: the lamp units and their glows) move with the body
                                   under them when it is dented, as one piece when they are small (~Follow Rigid Radius:
                                   turned and carried as the body's nearest vertices are), else each vertex as the body's
                                   nearest vertices; 0 the game's: no damage file names them, they keep their place and
                                   float before a crushed nose (PORTING "Deformation of the cars: the lights and the other
                                   parts follow the body (port choice)"). The drawing only. Read at a model's load */
    PORT_PARTS_FOLLOW_BODY,     /* ~Parts Follow The Body: the same for every other instance of the car the damage file does
                                   not name (a front clip, mirrors, handles, an underside, an interior, a wing or a DEBRIS
                                   it leaves out), but the wheels, their spindles, the suspension they pull, the steering
                                   wheel, the wipers, the driver, the cockpit's own instance and the instruments; 0 the
                                   game's: they keep their place. The drawing only. Read at a model's load */
    PORT_FOLLOW_RIGID_RADIUS,   /* ~Follow Rigid Radius: with ~Lights Follow The Body or ~Parts Follow The Body, an instance
                                   whose sphere is smaller (m) moves as one piece, its shape kept (a lamp, a mirror, a
                                   handle); a larger one bends with the body vertex by vertex. Read at a model's load */
    PORT_DENT_FALLOFF,          /* ~Dent Falloff: a dent's weight across its reach rho (deform.h DeformRule; PORTING
                                   "Deformation of the cars: a more realistic dent (port choice)"): 1 the bell (1 - s^2)^2
                                   of s = d / rho, flat at the point and at the rim, so that a panel is pushed in round and
                                   meets the rest of the body without a crease; 0 the game's cone 1 - s (a point at the hit,
                                   a fold at the rim). Both move a flat panel by the same volume. The drawing only */
    PORT_DENT_CRUSH,            /* ~Dent Crush Along The Hit: a vertex further along the push than the point (deeper in the car)
                                   counts as this many times nearer along the push: a hit on the nose shortens the nose
                                   behind the point, as a crushed car's front, rather than a round dimple; 1 the game's
                                   sphere. The drawing only */
    PORT_DENT_FOLDS,            /* ~Dent Folds: the weight times 1 + this cos(2 pi a / ~Dent Fold Length), a the vertex's place
                                   along the push: the folds of a crushed panel across the hit (sheet metal buckles in
                                   ridges); 0 none, as the game. The drawing only */
    PORT_DENT_FOLD_LENGTH,      /* ~Dent Fold Length: the folds' wavelength (m) */
    PORT_DENT_YIELD,            /* ~Dent Yield Memory: a vertex goes along a dent's push only as deep as that dent asks, less
                                   what it already is: metal bent in yields again only past its deepest load (a car rubbing
                                   a wall keeps one dent as deep as its hardest touch instead of the sum of every touch, up
                                   to the limit); 0 the game's: every dent adds its move. The drawing only */
    PORT_HUB_DAMAGE,            /* ~Hub Damage: a big hit near a wheel that stays on moves its hub for good (PORTING "The
                                   deformation's suspension and hub (port choice)"): the wheel shifted on its carrier
                                   along the push (wheelbase, track) and turned by the hit's moment about the hub (toe,
                                   camber), past a further set rubbing (a braking torque that does not let go) and then
                                   locked; the player's car and the AI's (their wheel points, toe and wheel spins), the
                                   drawing and the replay with them, mended by any repair at the pits as the body is. A
                                   hit's measure x is the game's bend's own: (load - WheelBend) / (WheelDetach -
                                   WheelBend), unbounded; no new draw of the game's tables. 0 the game's: a hit only bends
                                   the player's wheels (spec_annexes_physique 7.5). The simulation: read at a car's load */
    PORT_HUB_DAMAGE_FROM,       /* ~Hub Damage From: the hub moves only by the part of a hit's x past this (0.5: past half
                                   the hit that can tear the wheel off, the hit that bends it by 2.5 degrees) */
    PORT_HUB_SHIFT,             /* ~Hub Shift: the hub's shift along the push across the car's floor, m per unit of x past
                                   ~Hub Damage From (0.1: 5 cm at the hit that can tear the wheel off) */
    PORT_HUB_SHIFT_LIMIT,       /* ~Hub Shift Limit: the shift's length at most, m */
    PORT_HUB_TURN,              /* ~Hub Turn: the hub's turn, degrees per unit of x past ~Hub Damage From, for a hit whose
                                   moment arm about the hub is square to the push and as long as the tyre's radius (or
                                   longer): toe from its vertical part, camber from its part along the car */
    PORT_HUB_TURN_LIMIT,        /* ~Hub Turn Limit: the hub's toe and camber at most, each, degrees */
    PORT_HUB_DRAG_FROM,         /* ~Hub Drag From: the wheel rubs once its hub's set (~Hub Damage From plus the sum of its
                                   hits' x past it) passes this (0.75: one hit three quarters of the way to the one that
                                   can tear it off): a torque against its spin that grows to its full pedal's brake torque
                                   at ~Hub Lock From */
    PORT_HUB_LOCK_FROM,         /* ~Hub Lock From: past this set the wheel is locked (1: one hit that could have torn it
                                   off and left it on) */
    PORT_PART_SEMI,             /* ~Part Half Torn Off: a hit that leaves a wing or a DEBRIS on with a load past ~Part Half
                                   Torn Off From of its threshold breaks the mounts of the half of it nearer the hit; it
                                   hangs from the other half, its end dragging on the ground pulls at the car and throws
                                   sparks, and it is torn off by a second such hit or by its dragging (PORTING "Pieces half
                                   torn off and soft bodies (port choice)"); 0 the game's: a piece is on or a free object.
                                   The simulation: read at a car's load */
    PORT_PART_SEMI_FROM,        /* ~Part Half Torn Off From: that share of the piece's PartNDetach (FrontWingDetach...) */
    PORT_PART_DRAG_FRICTION,    /* ~Part Drag Friction: the friction of a hanging piece's end on the ground */
    PORT_PART_AIR_TEAR,         /* ~Part Torn Off By The Air: a half that hangs (~Part Half Torn Off) takes the air's
                                   pressure over its area (its flapping across the flow, rearward) and pulls the car by it;
                                   past the strength of the crease that holds it (~Part Hinge Strength, less what the hits
                                   took of it) the half tears off and becomes its own free object; past that of the other
                                   half's mounts, when they are the weaker, the whole piece tears off (the game's object); a
                                   dragging half torn off by its friction goes alone too. 0: none (a hanging piece is torn
                                   off whole, by its dragging or a second hit). The simulation: read at a car's load */
    PORT_PART_HINGE_STRENGTH,   /* ~Part Hinge Strength: a whole piece's crease and mounts hold that many times its weight
                                   (its damage file's mass), each share of it a hit's load took (over the piece's PartNDetach)
                                   taken away */
    PORT_PART_LOSS,             /* ~Part Loss Changes The Car: what is not in its place any more changes the car: a wing's
                                   half that hangs or is gone takes its share of the wing's lift and drag away (the player's
                                   wing table; an AI car's downforce toward its damaged one), and the weight of what came
                                   off (its damage file's mass: a piece, a half) leaves the car (a force up at its place).
                                   0 the game's: a hanging wing gives its whole downforce, a piece gone weighs on */
    PORT_PART_SUPPORT,          /* ~Part Needs A Support: a wing or a DEBRIS that no longer rests on the body, directly or
                                   through pieces that do (its pylons gone, the wing its flap sat on gone, its half cut away),
                                   comes off as its own free object (the car's speed and spin at its place, no draw of the
                                   game's tables); an instance that never comes off and rested only on pieces gone goes
                                   with them. What rests on what: the model's meshes touching, read at its load (spin.c
                                   support_prepare). 0 the game's: each piece holds on its own, whatever went before it
                                   (PORTING "Nothing hangs on nothing: pieces and panels without a support (port choice)").
                                   The simulation: read at a car's load */
    PORT_SOFT_PIECES,           /* ~Soft Pieces: a piece hit by a dent (a wing, a DEBRIS, a part following the body), half torn
                                   off or knocked off is drawn as a soft body (soft.h: a few rigid panels joined by hinges
                                   that bend, keep a set and break; no face is stretched): it bends, sags in the air, shakes
                                   on the bumps and the hits, hangs from its mounts left, bends when it lands. 0: rigid (the
                                   game's), a half the air tore off cut away. The drawing only. Read at a model's load and
                                   every frame */
    PORT_SOFT_HINGE_FREQUENCY,  /* ~Soft Hinge Frequency: a panel's swing about its hinge, Hz (its bending stiffness) */
    PORT_SOFT_HINGE_DAMPING,    /* ~Soft Hinge Damping: that swing's damping ratio */
    PORT_SOFT_HINGE_YIELD,      /* ~Soft Hinge Yield: the fold, degrees, past which a hinge keeps its set (a fold that stays) */
    PORT_SOFT_HINGE_BREAK,      /* ~Soft Hinge Break: the fold from flat, degrees, past which a hinge breaks (only where
                                   every panel stays held by another hinge: the simulation alone cuts a piece apart) */
    PORT_SOFT_SEAM_TEAR,        /* ~Soft Seam Tear: the opening, metres, of a seam that stays (a join of two groups of
                                   triangles across a hinge, away from its axis, by the hinge's set) past which it tears:
                                   a group of triangles that no join that holds ties any more to what holds the piece
                                   comes off and falls (PORTING "Nothing hangs on nothing: pieces and panels without a
                                   support (port choice)"). 0: a seam never tears (only a hinge that breaks parts them).
                                   The drawing only; every frame */
    /* The console's resources: these act only when it runs short. */
    PORT_GPU_MEMORY_BUDGET,     /* ~GPU Memory Budget: levels added to the textures while the GPU heaps cannot hold the
                                   game's, memory held back, the track's maps raised again after the load */
    PORT_LOT_RUN_LIST,          /* ~Lot Run List (docs/PORTING_PC.md "The track's merged draws grow with the frame"): the
                                   room of a frame's list of merged draws (the visible stretches of the lots of one
                                   material copied one after the other, one draw for them all), thousands of indices;
                                   past it the frame's other stretches are drawn one by one. 0: the list grows to the
                                   most a frame asked for (a quarter more), the draws the same, fewer of them */
    PORT_LOAD_PAUSES,           /* ~Load Pauses: frames of the port during a race load, for vitaGL to give memory back (six
                                   once the showroom's car is gone, every 6 MiB of textures sent, before each plan of the
                                   budget): the game's loading screen presented again as it stands (loadbar.h), black
                                   before its first picture (the game would still show the menus); 0 none, as the game */
    PORT_REPLAY_SAVE_THREAD,    /* ~Replay Save Thread: the .Vcr of a session's end (and of a replay left with its
                                   timeline changed) is compressed and written by a thread of its own while the game goes
                                   on ("Saving Replay" shown one frame); 0: on the main thread, the game waiting for it
                                   (gzip level 9 of a long race takes seconds on the console's processor) */
    PORT_REPLAY_MEMORY_LIMIT,   /* ~Replay Memory Limit: KiB a working stream of the replay (the recording, a file read
                                   in the studio) keeps in memory with Record To Memory 1; past it, the stream goes on in
                                   its _vcr file, as with Record To Memory 0 (replay.c: a full grid of the console writes
                                   about 25 KiB a second at Replay Fidelity 4, 90 MiB an hour, and the heap's large-block
                                   space is near full at a race's start). 0: no limit, the game's rule */
    PORT_MAX_OPPONENTS,       /* ~Max Opponents: the most AI opponents a session takes (the console's processor and
                                   memory): the menus offer no more, the field stops there; 0 the game's rule (the
                                   rFm's Max Opponents, 103 at most). Read when a session's tables are made (ai_start)
                                   and when the menus bound their spinner */
    PORT_MAX_BEAMS,             /* ~Max Beams: the headlights' beams a view draws at most (lights.c, spec_phares 6.3: the
                                   watched car's first, then the nearest), under the PLR's Max Headlights (256 by
                                   default): each beam draws again the track and the cars inside it (the console's GPU);
                                   0 the game's rule, Max Headlights alone */
    PORT_NO_BEAMS_ON_CARS,      /* ~No Beams On Cars: the beams light the track only, never the cars and moveable
                                   objects, whatever Headlights On Cars (a beam draws again every car inside it: at a
                                   grid of 12, 3.3 million triangles a frame, "prof lights:"); 0 the game's rule */
    PORT_GROUND_PLANES,         /* ~Ground Planes: 0 the game's ground (hat.h: the triangles cut, smoothed and put back
                                   together, each with its surface of the second degree), and a track whose ground finds
                                   no memory does not load; 1 the scene's triangles as they are, each its plane (the
                                   port's former ground: for comparisons); 2 the game's ground, and the planes when the
                                   memory to build it is short (the console), instead of the load failing. Read when a
                                   track loads */
    PORT_SHADOW_MAP_MAX_SIZE,   /* ~Shadow Map Max Size: a shadow map's side capped at this many texels (shadows.c,
                                   spec_ombres 3.1: the size written on the caster's line, 32 to 2 048, and the Shadow
                                   Cache's): the console's GPU memory (a map is an RGBA target: 64 KiB at 128, 1 MiB
                                   at 512); 0 the game's sizes */
    PORT_MAX_SHADOWS,           /* ~Max Shadows: the shadows a frame projects at most, the nearest to the camera (each
                                   draws again the receivers under it: the console's GPU, "prof shadows:"); 0 the game's
                                   rule: every shadow within MaxShadowRange */
    PORT_NO_SHADOWS_ON_CARS,    /* ~No Shadows On Cars: with Shadows 4 the fixed shadows written DYNAMIC fall on the
                                   track's moveable receivers, never on the cars (each shadow draws again every receiving
                                   part of the cars inside it: 1.7 million triangles a frame on the grid, "prof
                                   shadows:"); 0 the game's rule */
    PORT_SHADOW_MAPS_EACH_FRAME, /* ~Shadow Maps Each Frame: no shadow map is kept from one frame to the next: every
                                   shadow a frame projects has its map drawn in that frame (a fixed one with the sun of
                                   its last update: the game's picture), in one row of one page (2 048 x 128: 16 maps of
                                   128), each map centred on the page's height, the page bound once. vitaGL's fixed
                                   pipeline (the maps' program) turns a target's rows over and its scissor does not: a
                                   cell is drawn whole only when centred on the page's height (Vita3K: a page of 8 rows
                                   drew nothing, one of 5 rows its middle row only), so one row, which holds the frame's
                                   maps only; and the memory (1 MiB, against a map kept for every shadow of the scene:
                                   4.3 MiB at Brianza_JR); 0 the game's rule (fixed maps made once, then when the sun
                                   moves) */
    PORT_BEAM_PIECES,           /* ~Beam Pieces: a beam's receivers on the track are the pieces of its lots (stretches of
                                   384 indices) that the beam's volume and the view reach in each picture, with no
                                   list kept; 0 the game's rule (spec_phares 6.4): lists of whole meshes (the mesh's
                                   sphere against the volume), made again when 0.1033 s have passed, drawn whole.
                                   The triangles inside the volume are the same; a triangle the pieces leave out is
                                   outside the volume (lit in the game only where a mesh crosses the volume's near or
                                   far end inside its square) or outside the view, and the game's list can be up to
                                   0.1 s late on what enters the volume: the console's GPU pays for each triangle
                                   sent, and the lists cost it draws ("prof lights:") */
    PORT_BEAM_LIGHT,            /* ~Beam Light (PORTING "Headlight beams as light (port choice)"): each headlight beam is
                                   a light added to what it reaches, in place of the game's projected picture laid over
                                   it as a screen: the receiver's own colour (its base map, its material's diffuse) x
                                   the lamps' colour x their illuminance there (the value: each of the car's two lamps'
                                   peak intensity, candelas; each lamp at its own place, the centre of the faces that
                                   light up on its side; a dipped beam's vertical profile, the inverse square of the
                                   distance from each lamp, the receiver's facing to it) x the eye's exposure of the
                                   hour (the GDB's day and night against the natural light of the sun's height), the
                                   car's projector picture (Texmap, Pos, Dir, Radius, the game's camera) as its stencil,
                                   cast from each lamp's place, its smooth copy made at the load; the scene's fog; on a
                                   wet ground (~Wet Track Look) the light reflected by the water. The beams, their
                                   receivers and their caps stay the game's. 0 the game's projection */
    PORT_BEAM_IN_AIR,           /* ~Beam In Air: with ~Beam Light, the beams seen in the air: the light the weather's
                                   mist, rain and fog scatter toward the eye from each lamp of the main view (each car's
                                   two at their places; the weather's fog above the track's own dry haze, the clear
                                   air's), marched along each pixel's ray to the scene's depth; the rain's own glow of
                                   the lamps (~Headlights In Rain) is then left to it. 0 none. The Vita has none (no
                                   screen pass of the sky's) */
    PORT_BEAM_COLOUR,           /* ~Beam Colour From The Mod: with ~Beam Light, each car's beam takes the colour its mod
                                   gave its projector picture (Texmap): read once at the car's load, the mean colour of
                                   the picture's lit texels, when it is not a white (beyond 0.006 of the grey in CIE
                                   1976 u'v', the tolerance of a nominal white light), tints the lamps' warm white as
                                   it stands against the stock white picture, at the same luminance; a white picture
                                   keeps the warm white; the light on the ground, in the air and the wet glints. 0 the
                                   warm white for every car. No cost a frame: 1 on the Vita too, where ~Beam Light is 0 */
    PORT_PROJECTOR_PER_CAR,     /* ~Projector Per Car (PORTING "Headlight beams as light (port choice)"; the user's
                                   wish): each car's headlight projector picture is the file its own GEN's window finds
                                   for its Texmap (an archive and its member, or a loose file), so two cars whose
                                   pictures differ keep their own, and with ~Beam Colour From The Mod their own lamps'
                                   colour; two cars that find the same file share it. 0 the game's: one picture per name
                                   for the whole scene, the first car loaded that names it giving it to every other
                                   (spec_phares 14). 1 on the Vita too (a few small pictures more at a load, nothing a
                                   frame). Hidden in the launcher (no switch wanted) */
    PORT_MOD_ARCHIVES,          /* ~Mod Archives (PORTING "Mod archives (port choice)"; the player's wish; modfs.h):
                                   the .zip files of the game's Mods folder read as if they were unpacked in the game's
                                   folders, and never written: a stored member read in place, a compressed one unpacked
                                   once into the port's cache. 1 on, 0 none: the game's folders alone, as the game.
                                   Without an archive in Mods nothing changes. A 7z is never mounted (the author's
                                   decision of 8 December 2026: its blocks are unpacked whole before any of its files is
                                   read, minutes at a first start on a laptop; Open-rFactor.exe converts it to a zip at
                                   its start). Read at the start: the machine's value or rfpc.ini's line */
    PORT_MOD_MENUS,             /* ~Mod Menus (PORTING "Mod archives (port choice)", its conflicts; the player's
                                   choice): the menus of the series' archive, its files under UIData (UI.OSC
                                   and its MAS files, or the menus' file its rFm's OptionsDir and OSCFile name: apps.c
                                   apps_menus_file), read in place of the game's, as in the game with the mod unpacked
                                   over its folder, and read again at each change of series that changes them
                                   (main.c menus_reload; PORTING "Change of series (port choice)"). 0 the game's
                                   menus whatever the series; the rest of the series'
                                   archive's rule is unchanged. Read at the start: the machine's value or rfpc.ini's
                                   line */
    PORT_MODS_FOLDER_ONLY,      /* (no key) Mods folder only (PORTING "Mods folder only (port choice)"; the user's wish,
                                   always applied since 0.8.1, when the user took its switch away; modfs.h,
                                   stocklist.h): under rFm, GameData\Vehicles, GameData\Locations and
                                   GameData\Talent only rFactor's own content (the names of a clean rFactor 1.255) and
                                   the mods of the Mods folder are read, offline, online and on the dedicated server. A
                                   mod installed loose there (its folder, its rFm, a VEH or a GDB added to a folder of
                                   the game, its talents) is left out, with one line of log.txt each, and never comes
                                   before an archive's file; the rest of the game's folder is read as before.
                                   Open-rFactor.exe's Mods page lists such mods and says how to put them into Mods. 0
                                   the game's: every loose file read (no line of rfpc.ini sets it any more) */
    PORT_MOD_FOLDERS,           /* ~Mod Folders (PORTING "Mod archives (port choice)", "A folder of Mods as a mod"; the
                                   user's wish, docs/MODS.md "A mod as a folder (for modders)"; modfs.h): a folder at
                                   the top of the Mods folder (Mods\<name>\) read as a mod, exactly as its archive would
                                   be (the same roots, the same rules), its files read where they are each time they are
                                   opened, never written; the archive of the same name left for it. Offline only (the
                                   user's decision): the multiplayer, hosted, joined or dedicated, reads the archives
                                   alone. 0: the folders of Mods are not read, as before. With ~Mod Archives 0 no folder
                                   either. Read at the start: the machine's value or rfpc.ini's line */
    PORT_MENU_THEME,            /* ~Menu Theme (PORTING "Menu themes (port choice)"; docs/MODDING_THEMES.md; the user's
                                   wish): the menus, the monitor and the loading screen drawn by a theme, Lua scripts of
                                   a folder of the themes' folder (plat_themes_dir: themes beside rfpc.exe, the VPK's
                                   app0:themes or ux0:data/rfvita/themes), the one rfpc.ini's MenuTheme names (on the
                                   Vita ~Menu Theme Name of rfvita_options.ini): every page of UI.OSC and the port's
                                   own, each with all its functions, through the same functions as the OSC pages
                                   (theme.c, theme_api.c). 0 the game's menus, as the game; ~Mod Menus 1 comes first
                                   (the series' menus, no theme). A theme not found, refused or stopped by an error
                                   gives the game's menus back, a line in log.txt and a message on the screen. Read at
                                   the start: the machine's value or rfpc.ini's line */
    PORT_THEME_SCREENS,         /* ~Theme Screens (docs/MODDING_THEMES.md, "Screen classes and the safe zone"): the screens
                                   the picture spans, for a theme's layout: 0 guessed from the ratio (4.2 and wider:
                                   three), 1 one, 3 three (three 5:4 screens make 3.75, which the ratio takes for one wide
                                   screen). Nothing without a menu theme */
    PORT_SERIES_REFRESH,        /* ~Series Refresh (PORTING "Change of series (port choice)"; the user's decision: "at a
                                   change of series everything must be refreshed correctly", "if we must do better than
                                   the real game, we do"): a series chosen in the menus after the start is drawn and
                                   heard as a start on it would: the shaders of its ShadersDir and every program made
                                   again (shaders.c shaders_series_reset), the car models let go of (the showroom's
                                   loaded again, with its VehiclesDir's vview.scn), the menus' sounds of its
                                   OptionsSounds, its MusicDir's music at once (sound.c music_series_switch: the track
                                   of the series left goes out over a second), the pictures read from the game's
                                   folders. 0 the game's: the shaders
                                   and the menus' sounds of the series the program started with, kept for the whole run
                                   (VidMan::Enter; spec_reglages E.4), so that the materials of another series' shaders
                                   fall to their lower levels (the reflections of Shift Street's cars gone after a start
                                   on F1 2000). 1 on the Vita too. Hidden in the launcher (no switch wanted) */
    PORT_MOD_DOWNLOADS,         /* ~Mod Downloads (PORTING "The downloads"; the user's wish: "the
                                   Autodownloads must always be on by default"): a server offers its joiners the files
                                   they lack and a client asks for them whatever Multiplayer.ini says (the game's Enable
                                   Autodownloads and Request Autodownloads, both 0 by default and both needed,
                                   spec_multijoueur 14). The download box still asks the player at each join, with the
                                   same list of the files allowed and the same checks. 0 the game's: the two keys of
                                   Multiplayer.ini decide */
    PORT_DOWNLOAD_RATE_LIMIT,   /* ~Download Rate Limit (docs/MULTIPLAYER.md, "The downloads' speed"; the author's
                                   trial: a mod of 689 MiB would have taken 35 hours inside the game's budget): the
                                   files' bytes of the mod downloads travel in a flow of their own (netflow.h), outside
                                   the budget the game gives a client (spec_multijoueur 10.3, kept for the race), under
                                   a congestion control that finds the line's speed by itself (LEDBAT's delay target
                                   with TCP's slow start and loss recovery; quiet while a race runs on either machine).
                                   This is its ceiling in KiB/s: a server's for all its downloads together, a client's
                                   for its own; 0 none (automatic), the default on the PC and the Vita: nothing to set.
                                   Hidden in the launcher */
    PORT_INTERNET_LIST,         /* ~Internet List (docs/MULTIPLAYER.md, step 4; manual, "The Internet list (step 4)";
                                   the author's decisions: "the list must fill by itself", independent of any service):
                                   the game's Internet list came from ISI's matchmaker, closed (spec_multijoueur 16);
                                   the port finds its servers in BitTorrent's DHT (netdht.c, netfind.c): a server
                                   announces its query port there, the server list looks it up when it opens
                                   (Multiplayer Enum Type 1, the game's default) with the servers already seen, the LAN
                                   and the favourites at once. The first start alone asks the public bootstrap nodes of
                                   the BitTorrent programs (an empty node cache), never again. 0: no DHT, the LAN, the
                                   favourites and the addresses typed only. Hidden in the launcher (the list's REFRESH
                                   LIST TYPE, Multiplayer Enum Type, chooses the LAN alone) */
    PORT_ROUTER_PORT,           /* ~Router Port (docs/MULTIPLAYER.md, step 4, "Home routers"; the author's decision: a
                                   box of the creation page, ticked by default and kept): a server asks the player's own
                                   router, its default gateway and no other machine, to forward its two UDP ports to
                                   this machine (PCP, NAT-PMP or UPnP IGD, netgate.c) and gives them back at its end;
                                   then another port node is asked to reach them (the game's Hosting Test, made by the
                                   port). 0: the router is not asked: the ports forwarded by hand, as in the game. The
                                   box writes the profile's rfvita_options.ini. Hidden in the launcher (the creation
                                   page's box) */
    PORT_ONLINE_MONITOR_REPLAY, /* ~Online Monitor Replay (the user's trial: a client back at the monitor vanished from
                                   the host's screen every 2 s): the monitor's instant replay (Auto Monitor Replay, the
                                   Instant Replay command there) in a multiplayer session. The game plays it while the
                                   session goes on (online only at the monitor, never paused); the port plays it with
                                   the session waiting (its replay poses the player's car, the one the network sends),
                                   which online stops the session's clock and the car's states. 0: not played online,
                                   the monitor stays live; 1: played, the session waiting (the port's former way).
                                   Hidden in the launcher */
    PORT_MP_BOX_KEYS,           /* ~MP Box Keys (the user's trial: "Join timed out." could not be closed): the
                                   multiplayer's boxes the game's menus give no key (JOIN FAILURE PAGE,
                                   NO_PLAYER_CARS_PAGE, MULTI CLIENT PASSWORD ENTRY: no EnterTarget, no EscTarget) close
                                   with the keyboard and the pad, in the game's menus and under a theme: Enter or Cross
                                   (A) presses the message's button, Escape or Circle (B) goes back to the server list;
                                   the port's download box (main.c dlbox_input) takes Enter (Download), Escape (Refuse)
                                   and the pad's Cross at the pointer. 0: the game's, their button with the mouse only
                                   (and the pad's pointer). Hidden in the launcher */
    PORT_DHT_RENDEZVOUS,        /* ~DHT Rendezvous (docs/MULTIPLAYER.md, "Step 4: the rendezvous"; the author's request:
                                   play with a friend at home without setting anything, his box refusing UPnP; the DHT
                                   alone, no rendezvous service, no relay, no third player): a client that cannot reach
                                   a server of the Internet list announces its own address under a key of that server in
                                   the DHT (netfind.h), the server reads its keys every few seconds and both send at
                                   once (hole punching), for the list and then for the join; tried after the direct way
                                   and before an introducer. 0: the direct way and the introducers only. Hidden in the
                                   launcher */
    PORT_IPV6,                  /* ~IPv6 (docs/MULTIPLAYER.md, "Step 4: IPv6"; the author's request: his line has IPv6,
                                   his box refuses UPnP in IPv4): every socket of the multiplayer has an IPv6 side
                                   beside its IPv4 one at the same port (plat.h's PLAT_UDP_BOTH); the DHT runs a node in
                                   each family (BEP 32), a server is announced in both and the list shows it once (its
                                   identifier), IPv6 tried first when both sides have it, the same rendezvous and hole
                                   punching through IPv6's firewall, its pinholes asked of the router (PCP, UPnP's
                                   WANIPv6FirewallControl) beside the IPv4 ports. 0: IPv4 alone. The PS Vita's network
                                   library has no IPv6: 0 there. Hidden in the launcher */
    PORT_NAT_KEEPALIVE,         /* ~NAT Keepalive (same request): the seconds between two datagrams that keep a way a
                                   router opened (a punched list entry asked again, a server's session socket shown to
                                   the DHT's nodes again); home routers forget a UDP way after 30 s to 2 minutes (RFC
                                   4787's REQ-5 asks 2 minutes; many keep 30 s), so 15. A session sends every second
                                   anyway. Hidden in the launcher */
    PORT_DHT_AT_START,          /* ~DHT At Start (docs/MULTIPLAYER.md, "The DHT made reliable"; the author's request:
                                   "find the list faster"): the Internet list's DHT node starts in the background at the
                                   main menu (its cache's nodes asked again, the dead ones left out, this player's
                                   signed record put), so that its table is full when the list opens; 0: it starts when
                                   the multiplayer is first used, as before. The PS Vita: 0 (its network only when the
                                   multiplayer is used). A test run starts it only with "mpdhtboot=". Hidden in the
                                   launcher */
    PORT_TRANSLATED_PORT_TEXTS, /* ~Translated Port Texts (manual, "The port's texts in the game's language"; the
                                   author's request): the lines the port adds to the game's pages (the multiplayer's
                                   boxes, lines, messages and refusals) in the language of the game's dictionary (its
                                   eight: English UK and USA, French, German, Italian, Spanish, Brazilian Portuguese,
                                   Czech; porttext.c), English for another; the game's own texts stay its dictionary's.
                                   0: the port's texts in English. Hidden in the launcher */
    PORT_HOST_MIGRATION,        /* ~Host Migration (docs/MULTIPLAYER.md step 5, manual "Multiplayer: the server that
                                   moves and the driver who comes back"; the author's request): the server names a
                                   backup among its clients that passed its checks (a PC first), sends it its state each
                                   second, and when its host leaves (he quits, his program ends, his line is cut) the
                                   backup takes the server within 1 to 2 s: the same session, its clock, race control,
                                   standings, weather, the AI cars driven on from where they were; the clients follow it
                                   with a short line and no menu. Only for a server a player opened from the game: a
                                   server of the dedicated program never moves (the author's rule). 0: the game's, the
                                   server closes with its host (spec_multijoueur 8.8.1: "Connection lost", the main menu
                                   5 s later). Hidden in the launcher */
    PORT_MP_CAR_HOLD,           /* ~MP Car Hold (step 5; the author's answer: 5 minutes): seconds the server's AI drives
                                   the car of a driver who left a race (his line cut, his program ended), his place kept
                                   (in a race only: the author's rule; in the other sessions the game's rule at once);
                                   he takes it back from his machine with the secret his join received or his player
                                   key, his machine taking the car where it is. Past it the game's rule
                                   (spec_multijoueur 8.8): the car removed, its laps kept for his return. 0: the game's
                                   at once. The host sets it (rfpc.ini or rfvita_options.ini). Hidden in the launcher */
    PORT_MP_NET_RATE,           /* ~MP Net Rate (docs/MULTIPLAYER.md, "The modern network"; manual "Multiplayer: the
                                   modern network"; the author's choice: one modern network, no choice of the game's):
                                   states a second, NET_HZ_MIN to NET_HZ_MAX. A client's car goes to its server at the
                                   lower of its own and its server's, and the server sends every other car to each
                                   client at the lower of its own and that client's, each stream at what its line
                                   carries (netflow.h, NetFlowRate: the rate starts at the full one, drops at losses or
                                   a queue that grows, comes back slowly), never under the game's slowest (4 Hz a
                                   client's car, 6 the relay); when the bytes run short, the game's order
                                   (spec_multijoueur 10.4: the nearest first, in full then in the short form). The
                                   declared connection of Multiplayer.ini (Net Connection Type, Upstream and Downstream
                                   Rated KBPS, /set upload, /set download: 10.1 to 10.3) is ignored, and its rows are
                                   neither in the game's menus nor in the launcher. PC 60, Vita 30 (the lightest).
                                   Hidden in the launcher */
    PORT_MP_SMOOTH_CARS,        /* ~MP Smooth Cars (the same sections): the remote cars without the game's jumps. The
                                   client's clock taken from the answer of the shortest round trip among its last 8 (the
                                   others carry the line's jitter) and corrected at 2 % of the time, 10 % while more
                                   than 100 ms is left (the game shifts it at once each second, spec_multijoueur 11.1,
                                   every remote car jumped by its speed times the shift); the relay's and a client's
                                   sends on their due times (the game's next one from the frame that sent: a frame's
                                   lateness lost each time); a remote car's pose carried between the springs' sub-steps
                                   by the shown car's own velocity (the game's by the target's, 11.3, a saw-tooth at 40
                                   Hz while the springs pull). 0: the game's. Hidden in the launcher */
    PORT_MP_CHEAT_CHECKS,       /* ~MP Cheat Checks (docs/MULTIPLAYER.md, "Cheating"; manual "Multiplayer: the cheating
                                   checks"; the author's request): the server reads each state a client sends of its own
                                   car, and each line it crosses, against what a car can do (netcheat.h: a move longer
                                   than its speeds allow to no place the game puts a car, a speed above its gearing's,
                                   positions that disagree with its speeds, a car high over the ground without falling,
                                   a clock ahead of the server's, the lap's line crossed far from it, a lap far shorter
                                   than the track or faster than the car's top speed allows), with margins an honest car
                                   never passes; a car past one is reported (the server's log, its host's screen, its
                                   administrators' chat), with its numbers. The game checks none of these
                                   (spec_multijoueur 12.1, 12.2). 0: the game's, nothing checked. The Vita never hosts a
                                   server: 0 there */
    PORT_MP_CHEAT_KICK,         /* ~MP Cheat Kick (the same): a driver kicked by the server once his car was reported this
                                   many times (each report at least 10 s after the last of its kind), as the
                                   administrator's /kick. 0 (the default): never, the reports only (the people decide, as
                                   in the game: /kick, /ban, the votes) */
    PORT_MP_USED_CARS,          /* ~MP Used Cars (docs/MULTIPLAYER.md, "The cars in use"; the author's request): a
                                   server with Unique Vehicle Check says which cars are in use and by whom (protocol 19:
                                   asked from the Join page, kept up to date in the session); the client's vehicle list
                                   marks them, refuses one with the game's message line, and a car the server still
                                   refuses (two drivers at once) brings the driver back to the vehicle choice instead of
                                   the plain disconnection. 0: the game's (no list, the server's refusal only). Hidden
                                   in the launcher */
    PORT_MP_READY_START,        /* ~MP Ready Start (docs/MULTIPLAYER.md, "The start when every driver is ready"; manual
                                   "Multiplayer: the race's joiner and the start when every driver is ready"; the
                                   author's request of 7 December 2026; protocol 23): an online race's start waits for
                                   its drivers. Each one says he is ready (DRIVE at the monitor, or the READY button the
                                   port draws on it), every ready driver gets into his car on the grid at the same
                                   moment once all are ready, and the countdown (~MP Ready Countdown) ends the wait: a
                                   driver not ready then stays in his garage, disqualified ("Not ready for the start").
                                   A driver who joins during the countdown gets a car and is waited for. The game's
                                   clock rule follows it (spec_multijoueur 8.9: no start before 32 or 35 s of the
                                   session; 3 s for every car to be in place). The server's choice and countdown decide
                                   for every machine and platform; a race with reconnaissance laps keeps the game's
                                   start. 0: the game's, the start on the session's clock whoever is in his car
                                   (spec_multijoueur 2 has no setting for it). The host sets it on the creation page, a
                                   dedicated server on the launcher's Dedicated page. Hidden in the launcher */
    PORT_MP_READY_COUNTDOWN,    /* ~MP Ready Countdown (the same): the seconds the start waits at most, from the race's
                                   loading (its session's clock: a dedicated server paused without players waits with
                                   it), NET_READY_MIN to NET_READY_MAX; 90 (the author's "1 min or 1 min 30"). Hidden
                                   in the launcher */
    PORT_MP_SERVER_COPIES_DAYS, /* ~MP Server Copies Days (docs/MULTIPLAYER.md, "The servers' copies cleaned"; the
                                   author's request): a server's archive kept apart in Mods/Servers (protocol 21) that
                                   no session read for this many days is deleted by the game, at its start or back at
                                   the menus after an online session (srvcopy.h); the next session on its server
                                   downloads it again. 0: never by its age. 30 on both. Hidden in the launcher */
    PORT_MP_SERVER_COPIES_MAX,  /* ~MP Server Copies Max (the same): GiB the servers' copies may take; above it the
                                   least recently read are deleted first until they are back under it (a download is
                                   never refused for it: the cleaning comes after, at the menus). 0: no limit. 10 on
                                   both. Hidden in the launcher */
    PORT_TONE_MAPPING,          /* ~Tone Mapping (docs/PORTING_PC.md "Tone mapping (port choice)"; the PC only): the 3D
                                   world (the views with their sky, rain, lamps and reflections, the rear view, the
                                   showroom) is drawn into a picture of floating point (R11G11B10F) where the real
                                   sources of light pass white (the sun, the specular glints and reflections, the lamps,
                                   the light the game adds), then brought to the screen by Gran Turismo 7's tone curve in
                                   its SDR mode (Polyphony Digital's published sample, MIT; the game's mid-tones kept),
                                   baked into a table, with a light dither; the menus and the HUD are drawn over it as
                                   before. 0: the game's picture, to the pixel. The Vita has none: 0 there */
    PORT_TONE_EXPOSURE,         /* ~Tone Mapping Exposure: the game's values (1 its white) times this, as GT7's scene
                                   values (1 = 100 cd/m2) the curve takes: 2.5, its SDR paper white over that reference
                                   (250 / 100), keeps the curve's linear part where the game's mid-tones are (a mid-grey
                                   stays itself). Hidden in the launcher */
    PORT_TONE_UCS,              /* ~Tone Mapping UCS: the colour space the curve keeps the hues in: 0 ICtCp (the
                                   sample's default), 1 Jzazbz. Hidden in the launcher */
    PORT_TONE_BLEND,            /* ~Tone Mapping Blend: the share of the hue-keeping result in the final blend with the
                                   curve applied channel by channel (the sample's 0.6). Hidden in the launcher */
    PORT_TONE_FADE_START,       /* ~Tone Mapping Fade Start, ~Tone Mapping Fade End: where the colours fade to white
                                   above the display's peak, a share of it (the sample's 0.98 to 1.16). Hidden in the
                                   launcher */
    PORT_TONE_FADE_END,
    /* The effects after the world (docs/PORTING.md "The sky's effects (port choices)", docs/PORTING_PC.md "The sky's
       effects: costs"; the PC only, with ~Tone Mapping: the Vita has none, 0 there), each drawn from the sky and the
       weather of the moment, none set by eye. Hidden in the launcher. */
    PORT_SKY_GRADING,           /* ~Sky Grading: the picture's colour as an eye in the scene sees it: its surfaces
                                   adapted to the scene's white (the sun and the sky's light on level ground; CIECAM02's
                                   CAT02 and its degree of adaptation for the light's level, times the cones' mesopic
                                   share: CIE 191), the sky left as a light; its colourfulness by that level (the Hunt
                                   effect, against a clear noon's), baked into the tone curve's table again when the
                                   light changes */
    PORT_LENS_FLARE,            /* ~Lens Flare: what the sun does to a camera's lens, only while its disc is seen (in
                                   the picture or up to 10 degrees out of it, not hidden by the scenery or the clouds;
                                   the share seen smoothed over 0.12 s): the lens's glare about it (1.5 % of its light,
                                   ISO 9358, falling as one over the angle squared to nothing at 30 degrees) and the
                                   faint ghosts of a declared coated lens on the line through the picture's centre
                                   (Hullin et al. 2011). Nothing from a hidden sun, an overcast sky, the rain or the
                                   night; the game's own lights and reflections unchanged (docs/PORTING.md "The sky's
                                   effects (port choices)"). 0 none. The Vita has none */
    PORT_SKY_HAZE,              /* ~Sky Haze: the air between the eye and the scenery (sky.c's Rayleigh and Mie, its
                                   haze grown by the humidity of the weather: Brock et al. 2016), its light the sun's
                                   and the sky's (aerial perspective), drawn at half the screen's size; and the sky's
                                   multiple scattering (Hillaire 2020: a table made once) */
    PORT_SUN_SHAFTS,            /* ~Sun Shafts: the sun's light in that air where it reaches (the scenery's cascades,
                                   the clouds' shadow map): the shafts through the trees, the stands and the clouds.
                                   With ~Sky Haze (its march) */
    PORT_AUTO_EXPOSURE,         /* ~Auto Exposure: the picture's exposure from its histogram (its trimmed mean, the
                                   centre weighted) against the light the scene is lit by, at the game's own law of
                                   adaptation (the picture as the light's power 0.17), bounded by a pupil's range (two
                                   stops either way: the night stays a night), adapting in a third of a second toward
                                   the light and 1.7 s toward the dark; ~Tone Mapping Exposure stays its scale (the
                                   exposure of a scene at its own grey) */
    PORT_GRADE_CURVE,           /* ~Grade Curve: the tone curve changes with the scene's light as a weather mod's
                                   colour grading changes it (Uchimura's curve with a minimal AgX after it, its laws
                                   from the project's clean-room specification): deep blacks on a clear day, a softer
                                   overcast, the night's shadows opened. Added after GT7's curve as that change alone:
                                   a clear noon is unchanged. 1 its shape only (the mean grey kept: ~Auto Exposure alone
                                   sets the brightness), 2 its brightness too (for comparison), 0 none. The Vita has
                                   none */
    PORT_GRADE_SATURATION,      /* ~Grade Saturation: the colours by tone, as that grading takes them (a brightness
                                   with the green and blue weights swapped, cubed, against a threshold: the project's
                                   clean-room specification): by day every tone a little more colourful, at night the
                                   dark tones lose their colour while the lamps, the lit signs and the blue keep
                                   theirs. It shares out ~Sky Grading's colourfulness (the Hunt effect, CIECAM02) by
                                   tone instead of over the whole picture: one effect, not two. 0 none. The Vita has
                                   none */
    PORT_GRADE_SUN,             /* ~Grade Sun: facing the sun, the dazzle as that grading draws it, never as a veil:
                                   more contrast about the mean grey, a little darker (up to 11 %) and paler (up to
                                   30 %), by the share of the sun's disc seen in the picture (the lens flare's
                                   measure) and its height (nothing under 2 degrees, all from 12), coming in a third
                                   of a second and going in 1.7 s. 0 none. The Vita has none */
    PORT_BLOOM,                 /* ~Bloom: the light the eye scatters about the bright points (the sun, its glints, the
                                   lamps at night): only the light past twice the game's white by day (once at night),
                                   spread by a pyramid of octaves (Jimenez 2014) to about an eighth of the picture's
                                   height, each octave 1.35 % of it (CIE 146:2002's veiling glare), added keeping the
                                   colours; never a uniform veil, not counted by ~Auto Exposure. With it ~Lens Flare's
                                   glare about the sun is left out (its ghosts stay). 0 none. The Vita has none */
    PORT_GLARE,                 /* ~Glare: a star of 14 faint rays about the brightest points only (the sun's disc
                                   seen, a glint, a lamp at night: the light past four times ~Bloom's threshold), as a
                                   7-blade stop or the eye's lashes draw it (Kawase 2003's streaks; Spencer et al.
                                   1995), its rays fading over a twelfth to a seventh of the picture's width, at a
                                   quarter of the screen's size. No Airy disc; a hidden sun gives none. 0 none. The
                                   Vita has none */
    PORT_GRADE_LIGHT_COLOUR,    /* ~Grade Light Colour: with ~Sky Grading, the light's colour mostly kept, as the
                                   weather mod Pure LCS keeps it (its automatic white balance, described in words: at
                                   most an eighth of the cast taken out, none at night or in the rain, less with a low
                                   sun; the low sun's red never counted as a cast; an overcast sky slightly warmed): the
                                   sunset stays orange, the shade and the cockpit stay bluer. 0 ~Sky Grading's own degree
                                   (CIECAM02's, about 0.9 by day: nearly the whole cast taken out). The Vita has none */
    PORT_REPLAY_REQUEST_BUTTON, /* ~Replay Request Button (docs/MULTIPLAYER.md, step 3, "the server's replay"): the game
                                   has a Request Replay (APP_Button_Multiplayer_Request_Replay, code 166: the server's
                                   replay brought to the client, spec_multijoueur 14) that its own VOTE_REMOTE_SERVER
                                   does not place; the port draws it on that page, below its left column ("REPLAY",
                                   "Request Replay": the game's words), on a client, when the page has no such gizmo (a
                                   mod's UI may place the game's own). 0: only a page that places the game's gizmo has
                                   it. Hidden in the launcher */
    PORT_ACCEPT_PLATFORMS,      /* ~Accept Platforms (docs/MULTIPLAYER.md, "The decisions": the creator ticks the platforms
                                   accepted, a filter and not a security): the machines a server takes, 1 the PC, 2 the PS
                                   Vita, 4 Android (7 all), in its information; a list shows only the servers that take its
                                   own, a server refuses another's join ("This server does not take this platform."). The
                                   creation page's boxes write the profile's rfvita_options.ini. Hidden in the launcher */
    PORT_DRONE_CAMERA,          /* ~Drone Camera (a function of the port, not of the game: drone.h, PORTING_PC "The
                                   drone camera (the port's own)"): the Spectator Cameras command (End by default) opens
                                   a free camera flown like a drone in place of the track's spectator cameras, from the
                                   view shown at that moment. The keys in the places of W, A, S and D move it (Z, Q, S
                                   and D on a French keyboard), those of E and Q raise and lower it, the mouse turns it
                                   while its right button is held, the wheel sets its speed (kept in the profile), Shift
                                   held goes faster, the right button with the wheel zooms. Every move is eased, the
                                   horizon stays level and the drone never goes under the ground. The command again
                                   brings it back behind the car watched; any other camera leaves it. In the car, at the
                                   monitor and in the replays, on its own clock: a replay paused or slowed down can be
                                   flown through. While it flies its keys are its own, not the car's. An XInput pad
                                   flies it too wherever its picture fills the screen: the left stick moves it, the
                                   right stick turns it, RT and LT raise and lower it, RB and LB zoom, the cross pad's
                                   up and down set its speed; what it uses of the pad is then its own as well. 0: the
                                   game's spectator cameras. The Vita: 0 (no keyboard or mouse) */
    PORT_DRONE_SPEED,           /* ~Drone Speed (the same): the drone's speed step, 0 to 17 (0.25 m/s, then 1.41 times more
                                   at each step: 8 m/s at 10, 90 m/s at 17), set by the wheel and kept in the profile's
                                   rfvita_options.ini. Hidden in the launcher */
    PORT_DRONE_SMOOTHING,       /* ~Drone Smoothing (the same): the drone's time constants times this (1: 0.35 s for its
                                   speed, 0.15 s for its view, 0.25 s for its zoom, 1.4 s to come back behind the car); 2
                                   twice as smooth and slow to answer, 0.5 twice as quick. A "~Drone Smoothing=" line of
                                   rfpc.ini sets it. Hidden in the launcher */
    PORT_DRONE_MIN_HEIGHT,      /* ~Drone Min Height (the same): the drone's least height over the ground under it, metres,
                                   joined smoothly (0.1 at the least). Hidden in the launcher */
    PORT_DRONE_LOOK_FOLLOWS_SPEED, /* ~Drone Look Follows Speed (the same; the user's wish after trying
                                   the drone): the mouse's look follows the speed's step, so that a slow shot also turns
                                   slowly and smoothly: the turn per pixel times the square root of the speed over the
                                   default step's 8 m/s (0.18 at step 0, 2 at most from step 14) and the view's easing
                                   divided by the square root of that (0.36 s at step 0, 0.11 s from step 14); Shift
                                   does not change it. 0: the same look at every speed. Hidden in the launcher */
    PORT_DRONE_SLOW_RAMP,       /* ~Drone Slow Ramp (the same; the user's wish: "at its least speed, 5 seconds to reach
                                   its speed in a move, for a very smooth flight"): at the speed's step 0 the keys'
                                   velocity is itself eased in and out before the inertia, a ramp after which the drone
                                   has 98 % of its speed (or has stopped) in that many seconds (times ~Drone Smoothing),
                                   with no jolt at the start; the ramp shortens with the square root of the speed and is
                                   gone from step 10 (8 m/s), where the inertia alone remains (0.35 s). 0: the inertia
                                   alone at every step. Hidden in the launcher */
    PORT_VIEW_NO_CLEAR,         /* (no key) a view whose SCN says Clear=False (251 of the 270 installed): the game clears
                                   its depth only and leaves the colour as it was (spec_scene_reflets 8: what the last
                                   picture left, undefined from one picture to the next with Direct3D's discarded
                                   back buffers); the port fills it with the fog's colour, on both machines: their
                                   targets keep nothing from one picture to the next either. 0: the colour is left as the
                                   backend has it (comparisons). A view with Clear=True clears to its Color in both */
    PORT_MIRROR_IN_MIRROR,      /* (no key) a mesh of the scene's texture MIRROR drawn inside the rear view itself (an
                                   opponent's outside mirrors behind the car, a cockpit's own mirror with Self In
                                   Cockpit Rearview & 4): the game samples the map it is drawing into, undefined with
                                   Direct3D; neither machine can read a target while it draws into it (Vulkan's
                                   layouts, the GXM's tiles), so the port shows the game's grey there (104, 107, 117,
                                   spec_retros_cockpit 1.1). 0: the map is read all the same (comparisons; Vulkan's
                                   validation reports it) */
    PORT_MULTIBODY_FLOAT,       /* (no key: a type, chosen by the build) the player's multibody model (mbody.h: bodies,
                                   links, the system and its solve) keeps and computes its reals in float, 24 bits of
                                   mantissa, the NEON's (the console's cost, spec_multicorps 12); 0 in double, the game's:
                                   it keeps every one of them in double and its simulation runs with the x87 at 53 bits
                                   (spec_multicorps 19, 20). A difference of rounding only. MB_DOUBLE in the build makes 0
                                   (the PC's: cmake/sources.cmake, RFV_DEFINITIONS_PC); the "port choices" line says
                                   "(build differs)" when the build's type is not the machine's value (PORTING
                                   "Multibody in double precision on the PC") */
    PORT_PLAYER_FLOAT,          /* (no key: a type, chosen by the build) the rest of the player's car (physics.c: its
                                   tyres, legs, aerodynamics, engine torque, discs, drivetrain and its constants,
                                   controls, aids, bent wheels, the driver's head and the efforts it gives the
                                   multibody's bodies; the pose, speeds, wheel spins and angles, engine speed, fuel and
                                   steering it shares with the AI's object, as pairs: PR_PAIR) and the free objects'
                                   bodies (objects.c) keep and compute in float, 24 bits; 0 in double where the game
                                   keeps double (simreal.h preal: spec_multicorps 20, 21; what it keeps in float, the
                                   AI's object and controller, the contacts and the damage's collision object, float on
                                   both machines). PHYS_DOUBLE in the build makes 0 (the PC's, RFV_DEFINITIONS_PC, with
                                   MB_DOUBLE); "(build differs)" as above (PORTING "Multibody in double precision on the
                                   PC") */
    PORT_AI_FLOAT_EVAL,         /* (no key: chosen by the build) the float expressions of the simulation the game runs
                                   at 53 bits (physics.c: the AI's physics, and the player's few float parts, its
                                   contacts and damage; ai.c: the controllers; objects.c: the free objects; race.c: its
                                   functions of the game's world pass) are evaluated in float, each operation rounded
                                   to 24 bits; 0 in
                                   double, rounded to float only where a value is stored (an assignment, a cast, an
                                   argument, a return), simmath.c's functions the double ones of the value as evaluated:
                                   the game's x87 at 53 bits, which stores the AI in float and keeps its transcendental
                                   instructions' results in the registers (spec_multicorps 19, 20, 23). A difference of
                                   rounding only. AI_EVAL_DOUBLE in the build makes 0 (the PC's, RFV_DEFINITIONS_PC:
                                   simeval.h, clang's eval_method(double) there);
                                   "(build differs)" as above (PORTING "Multibody in double precision on the PC", fourth
                                   part) */
    /* What the vitaGL backend draws otherwise than the game (gfx_vitagl.c, gfx_vitagl_prog.c): no key, the backend has
       no other path; 1 on the Vita, 0 on the PC, whose Vulkan backend does as the game. Named here so that every
       difference of the console's picture is a line of this table (PORTING "Rendering differences of the Vita"). */
    PORT_VITA_CUBE_LATLONG,     /* (no key) a cube map (the reflections' CAR_CUBE, TRACK_CUBE...) is resampled once, at
                                   load, as a longitude / latitude map (2w x w, DXT1) read by the reflected direction:
                                   vitaGL's cube textures corrupted its tables; the seams of the faces are gone, the
                                   poles are finer and the equator coarser than the cube's texels. 0: the six faces */
    PORT_VITA_STAGE_MAPS_DXT,   /* (no key) a map of the other stages (specular, bump, detail) that its file does not
                                   keep as DXT1 / DXT5 (TGA, BMP, uncompressed DDS, DXT2 / DXT3) is compressed at load
                                   (DXT1 opaque, else DXT5) and has one level; 0: the file's texels and levels */
    PORT_VITA_RGBA_MIPS,        /* (no key) a base map sent as RGBA8 (TGA, BMP, uncompressed DDS, and DXT2 / DXT3, which
                                   the console's GPU showed speckled) has its levels made again by halves, blended
                                   whatever Texture Filter, and only with power-of-two sides; 0: the file's own levels
                                   and the filter's rule */
    PORT_VITA_NO_ANISOTROPY,    /* (no key) Texture Filter's anisotropic settings (x2..x16) sample as "Trilinear": the
                                   console's GPU has no anisotropic filter; 0: the game's */
    PORT_VITA_NO_FSAA,          /* (no key) Config.ini's FSAA is not applied: 960 x 544 without multisampling (the
                                   console's fill rate); 0: the game's */
    PORT_VITA_LOD_BIAS_RANGE,   /* (no key) a stage's level bias (spec_materiaux_textures 5) is held in the texture's GXM
                                   control words, a 6-bit field in eighths of a level: -3.875 .. +4, rounded to the
                                   eighth (-1.2 is -1.25); the game's biases past it (-4, -5, -6, -10: about 1 % of the
                                   installed stages) sample as -3.875, the same level wherever the GPU's own would be
                                   under 4 levels (a texel to 16 pixels). 0: the stage's bias as it is (the PC) */
    PORT_VGL_VERTEX_POOL,       /* (no key) vitaGL's pool of per-frame vertices, bytes (vpool=N in vita3k.txt) */
    PORT_HEAP_SIZE,             /* (no key) the C heap's block, bytes; 0 the system's heap */
    PORT_LARGE_SPACE,           /* (no key) the large-block space, bytes; 0 none */
    PORT_LARGE_MIN,             /* (no key) the blocks that go to the large-block space, bytes and more */
    PORT_HEAP_FLOOR,            /* (no key) what textures, files and meshes leave in the heap, bytes */
    PORT_HEAP_RESERVE,          /* (no key) the emergency reserve given back to the heap at its first refusal, bytes */
    PORT_MAS_MEMBER_MAX,        /* (no key) the largest member of an archive read, bytes; 0 no limit (the game's) */
    PORT_MESH_FILE_SHRINK,      /* a car model's GMT of this many KiB and more is read from its last primitive to its
                                   first, its block cut after each to what is still to read: the file and its meshes'
                                   arrays never stand whole side by side (the same mesh; PORTING "Second loading of
                                   a track in Vita3K: render targets; large-block space"). 0: read
                                   whole, then freed */
    PORT_CHOICES
} PortChoice;

/* The choice's value: its key in rfvita_options.ini when it has one and the file sets it, else the machine's. */
float port_value(PortChoice c);
/* port_value(c) >= 0.5 (an on / off choice). */
int port_on(PortChoice c);
/* The machine's value alone (a choice read before rfvita_options.ini, or at every allocation). */
float port_fixed(PortChoice c);
/* The machine's value of a choice replaced for this run (a PC's option given in rfpc.ini or on its command line, set
   before the choice is read; the profile's rfvita_options.ini keeps the priority over it). */
void port_override(PortChoice c, float v);
/* The choice's key ("~Texture Max Size"), "" without one. */
const char *port_key(PortChoice c);
/* One line for log.txt: every choice as this run reads it. */
void port_report(char *out, size_t cap);
