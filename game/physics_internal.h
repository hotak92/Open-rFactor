/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (c) 2026 retromodding90 and the Open-rFactor contributors */
/* What the files of the physics share and nothing else reads (physics.h is the rest of the game's view): the
   constants, the car's state (Car, its wheels, its damage, its multibody model), a vehicle's definition (VehDef), the
   module's state, and the functions one file of the physics calls in another. Included last by each of them, after
   simeval.h: its constants are evaluated as the simulation's. */
#pragma once

#define KV_MAX 768
#define HDV_KV_MAX 1024 /* the HDV merged with its upgrade lines */
#define SETTINGS_MAX 160
#define CURVE_POINTS 512
#define TORQUE_POINTS 64
#define RATIO_MAX 160 /* gear and final drive lists: NSC06_Gears.ini has 92 and 39 ratios, the gear settings' steps */
#define SUBSTEPS 10

static const float GRAVITY = 9.81f;
static const float FUEL_DENSITY = 0.74f; /* kg/L (spec_suspension_coins 7) */
/* The same as the player's preal: the game's tank step and preparation take the double 0.74 (spec_freins_moteur 5); in
   float the float above to the bit. */
#define PL_FUEL_DENSITY PR(0.74)
/* Tyre constructor default for MinSpeed (spec_physique_inventaire 4.13.10). The TBC overrides it; the loader never
   leaves it under 0.1 m/s. */
static const float SLIP_MIN_SPEED = 13.0f;
/* AI brakes at placement only; the player's brakes and tyres use the session's air and track (spec_pneu_joueur 4.1). */
static const float AMBIENT = 20.0f;
static const float KELVIN = 273.16f;
static const float RAD_TO_RPM = 9.5492966f;
/* The same constants as the player's preal (simreal.h): in float the floats above to the bit, in double the game's
   (30 / pi; the readers' + 273.16 of a temperature, spec_freins_moteur 2.1). */
#define PR_RAD_RPM PR(9.549296585513721)
#define PL_KELVIN PR(273.16)
/* A value of the player's that the game reads otherwise than the port's float did: f, the float form as before (the
   Vita's, to the bit), d the game's in double. */
#if PR_FLOAT
#define PL_FD(f, d) (f)
#else
#define PL_FD(f, d) (d)
#endif
/* The game's constants in the player's double code (spec_multicorps 27): pi, pi / 2, 2 / pi and 2 pi are its doubles, a
   reader's degree its double 0.017453292519943295. In float the port's floats to the bit: the same floats, but pi / 2,
   whose float the port wrote 1.5707963 (one float below the double's). */
#define PL_PI PR(3.141592653589793)
#define PL_HALF_PI PL_FD(PR(1.5707963), PR(1.5707963267948966))
#define PL_TWO_OVER_PI PR(0.6366197723675814)
#define PL_TWO_PI PR(6.283185307179586)
#define PL_DEG PR(0.017453292519943295)
/* Gravity in the player's double code: the game's double 9.81, where GRAVITY is the float 9.8100004 (the AI's tables'
   and the float parts'); in float the same float. */
#define PL_GRAVITY PR(9.81)
/* The AI's preparation takes the same double 9.81 for its object's dry weight, at the AI's 53 bits (AI_D, simreal.h);
   its tables take the float 9.8100004, GRAVITY. In float the float. */
#define AI_PREP_GRAVITY AI_D(9.81)
/* Resampled engine torque table: one entry every 8 rad/s up to twice the last RPMTorque point (spec_freins_moteur
   2.2); 1024 entries reach 39 000 rpm. */
#define ENG_TAB 1024
/* Aids with a weight penalty (spec_aides 2.1), in the order of their levels in the car. */
#define AID_COUNT 13
/* AI wheel: its ground probe looks from the hub, accepting no surface more than this above it (spec_ia_pneus 3.8); a
   placement's probes the same (spec_placement 3.5). The player's tyres probe their ground lattice from 0.1 m above the
   wheel's centre (spec_multicorps 8.3). */
static const float GROUND_UP = 1.2f;
/* AI tyre only (spec_ia_pneus): a cut tyre's grip, rate and rolling resistance scale. The player's burst is the game's
   (spec_pneu_joueur 4.6: SpringBase x 0.18, Damper x 4, dry grip x 0.7, pressure over T held to min(P0 / 4, 10 kPa)). */
static const float FLAT_GRIP = 0.7f;
static const float FLAT_RATE = 0.18f;
static const float FLAT_ROLLING = 4.0f;
/* The wetness a wheel sees (Wheel.wet, spec_annexes_physique 6.5, from the lateral table at each evaluation) and the
   rain (g_wx.rain): the wet laws of the tyre and the ground take them (spec_pneu_joueur 3, 4.4). */
/* A bent wheel (spec_annexes_physique 7.5): 5 degrees at the detach threshold, held within 10 degrees, the game's
   double constants. */
#define WHEEL_BEND_MAX PR(0.08726646259971647)
#define WHEEL_BEND_LIMIT PR(0.1745329251994329)
/* ~Hub Damage (port.h; PORTING "The deformation's suspension and hub (port choice)"): the port's rule for a hub a big
   hit moves, read at each car's load (hub_rule_read): on, the hit's x it starts from, the shift (m per unit of x past it)
   and its length at most, the turn (rad per unit of x past it) and its angles at most, the sets past which the wheel rubs
   and is locked (counted from the start). A locked wheel's torque against its spin: far past what a tyre or an engine can
   turn it with, so the spin's lock holds whatever the drive (the AI's spin and the player's transmission stop a wheel
   whose brake exceeds its torque, spec_transmission 5.1). */
typedef struct HubRule {
    int on;
    float from, shift, shift_max, turn, turn_max, drag, lock;
    /* ~Part Half Torn Off, ~Part Half Torn Off From, ~Part Drag Friction (port.h): pieces half torn off */
    int semi_on;
    float semi_from, semi_mu;
    /* ~Part Torn Off By The Air, ~Part Hinge Strength, ~Part Loss Changes The Car (port.h) */
    int air_on, loss_on;
    float hinge_g;
    /* ~Part Needs A Support (port.h) */
    int sup_on;
} HubRule;
#define HUB_LOCK_TORQUE 1.0e6f
/* The game's collision pass (spec_collisions_joueur 2, 7, 9; spec_contact 2.3; spec_annexes_physique 9): every 9 steps
   of 1/360 s (40 Hz), for the player and for each AI car; friction 0.25 against the track and another car, on the
   point's whole speed held to 8 m/s and to the closing speed; the player's body takes each impulse as a force 40 J over
   the 9 steps that follow, an AI car's state takes it at once; a segment to another car starts 0.025 s of that car's
   speed ahead; the struck face's normal blends with 6 times the direction between the CGs. */
#define COLL_STEPS 9
static const float COLL_MU = 0.25f;
static const float COLL_SLIDE_MAX = 8.0f;
static const float COLL_RATE = 40.0f;
static const float COLL_LEAD = 0.025f;
static const float COLL_CENTRES = 6.0f;
/* Wheel against wheel (spec_contact 16.4): the friction of a corner feeler's record whose wheel meets one of the other
   car's. The last impact is kept 0.25 s (90 steps) unless a stronger one comes (spec_contact 16.7). The 40 Hz state's
   mass adds 0.5 kg to Mass, the penalties and the fuel (spec_contact 16.6). */
static const float COLL_MU_WHEEL = 0.35f;
#define COLL_IMPACT_STEPS 90u
static const float COLL_MASS_ADD = 0.5f;
/* Impacts waiting for phys_take_impact: one per contact record, up to two passes of 13 feelers and a car's push. */
#define IMPACT_Q 32

typedef struct Kv {
    char sec[24];
    char key[40];
    char str[64];
    float v[8];
    int n;
    char op; /* "key+=", "-=", "*=", "/=" with no value before it in the file: applied to the default (spec 3.1) */
} Kv;

typedef struct Curve {
    char name[32];
    float step;
    float dropoff;
    int count;
    int peak;
    int bad; /* the game cannot use it: 1 Step not positive, 2 under 3 points, 3 first point not 0, 4 no positive value */
    float data[CURVE_POINTS]; /* AI tyre: the points over the largest one */
    float d2[CURVE_POINTS]; /* AI tyre: spline second derivatives, per point step */
    /* Player's tyre (spec_pneu_joueur 3.6): one cubic per segment [i, i + 1] in its own coordinate t = X - i,
       p(t) = ((a t + b) t + c) t + d stored as {a, b, c, d}, over the cubic's true maximum ymax (raw) found at the
       fractional abscissa xp; the last segment is constant. c8 = (1 - D) / (Step xp). */
    float seg[CURVE_POINTS][4];
    float xp, ymax, c8;
#if !PR_FLOAT
    /* The player's in double (the game reads the TBC with %lf and keeps the player's curves in double): the raw points,
       Step and DropoffFunction as read, and the cubics, xp and c8 built from them (curve_hermite, slip_curve_pl). */
    double pl_raw[CURVE_POINTS], pl_step, pl_dropoff;
    double pl_seg[CURVE_POINTS][4], pl_xp, pl_c8;
#endif
} Curve;

typedef struct Tyre {
    /* The values the player's tyre reads are pairs (PR_PAIR, simreal.h): the float the AI's tyre and the rest of the
       game read, and the player's (pl_), read again in double from the TBC's text as the game reads it with %lf
       (spec_multicorps 20; tyre_key). In float the two names are one field. */
    PR_PAIR(float radius, preal pl_radius);
    PR_PAIR(float radius_rpm, preal pl_radius_rpm);
    PR_PAIR(float min_speed, preal pl_min_speed);
    PR_PAIR(float grip_lat, preal pl_grip_lat);
    PR_PAIR(float grip_long, preal pl_grip_long);
    float ai_grip; /* TBC AIGripMult, 1 when the compound does not set it */
    float ai_peak; /* TBC AIPeakSlip, radians (0.0625 when the wheel block does not set it) */
    float ai_model; /* TBC AITireModel. Negative when the compound does not set it */
    PR_PAIR(float speed_half, preal pl_speed_half);
    PR_PAIR(float speed_equiv, preal pl_speed_equiv);
    float load_sens[3];  /* LoadSens, used when a wheel block does not set its own */
    PR_PAIR(float lat_sens[3], preal pl_lat_sens[3]);   /* LoadSensLat, else LoadSens */
    PR_PAIR(float long_sens[3], preal pl_long_sens[3]); /* LoadSensLong, else LoadSens */
    PR_PAIR(float lat_peak[3], preal pl_lat_peak[3]);
    PR_PAIR(float long_peak[3], preal pl_long_peak[3]);
    /* CamberLatLong: peak camber (deg), thrust at peak (share of Fmax g), longitudinal loss at 90 deg */
    PR_PAIR(float camber[3], preal pl_camber[3]);
    PR_PAIR(float rolling, preal pl_rolling); /* Nm per metre of deflection */
    PR_PAIR(float spring_base, preal pl_spring_base);
    PR_PAIR(float spring_kpa, preal pl_spring_kpa);
    PR_PAIR(float damper, preal pl_damper);
    /* Read for the player's tyre (spec_pneu_joueur 2): WetLatLong, Width, PneumaticTrail (m per N), Rim (radius, rate,
       damper, spark speed; radius 0 = Radius / 2). */
    PR_PAIR(float wet_lat, preal pl_wet_lat);
    PR_PAIR(float wet_long, preal pl_wet_long);
    PR_PAIR(float width, preal pl_width);
    PR_PAIR(float trail, preal pl_trail);
    int rain; /* its compound is a rain tyre (WetWeather=1): ~Aquaplaning gives it a tread */
    int slick; /* its compound is a slick by its files (compound_slick): ~Slicks In The Wet, and with it ~Aquaplaning's
                  tread (every other compound has one) */
    PR_PAIR(float rim[4], preal pl_rim[4]);
    PR_PAIR(float heating[2], preal pl_heating[2]);    /* rolling, friction */
    PR_PAIR(float transfer[3], preal pl_transfer[3]);  /* road, static air, moving air */
    PR_PAIR(float air_tread, preal pl_air_tread);
    PR_PAIR(float opt_temp, preal pl_opt_temp);
    PR_PAIR(float start_temp, preal pl_start_temp);
    PR_PAIR(float opt_press[2], preal pl_opt_press[2]); /* base kPa, kPa per newton of load */
    PR_PAIR(float grip_tp[3], preal pl_grip_tp[3]);     /* below temperature, above temperature, off pressure */
    /* Wear (spec_reglages D.1): WearRate x 3.2 (1.1904e-7 without the key), the grip curve at wear n/16 (C0 = 1,
       WearGrip1 then WearGrip2, or the older WearGrip at the even points), AIWear for the AI, HeatDistrib (camber
       in radians, pressure in kPa) and HeatBasePeak, both in the wear's slip and camber/pressure terms. */
    PR_PAIR(float wear_rate, preal pl_wear_rate);
    PR_PAIR(float wear_curve[17], preal pl_wear_curve[17]);
    float ai_wear;
    float ai_pit;  /* AIPitThreshold: an AI car pits once this wheel's wear grip falls under it (0.85) */
    PR_PAIR(float heat_distrib[2], preal pl_heat_distrib[2]);
    PR_PAIR(float heat_base_peak[2], preal pl_heat_base_peak[2]);
    int lat_curve;
    int brake_curve;
    int long_curve;
    /* The AI tyre's curve (ai_shape_set): S - 2, 3 - 2 S and S, S its initial slope; its force over the demand is (S -
       2) u^2 + (3 - 2 S) u + S up to u = 1. */
    float ai_shape[3];
} Tyre;

/* A TBC compound: one wheel block per corner, LF RF LR RR (spec 4.13.1). */
typedef struct Compound {
    char name[32];
    Tyre tyre[4];
    char lat[4][32], brk[4][32], lon[4][32];
    int wet_weather; /* WetWeather=1: a rain tyre, hidden from the pit menu in dry practice and qualifying (spec_meteo 7.1) */
} Compound;

/* One aero element: drag and lift coefficients are quadratics of its setting, applied at a point. The coefficients
   are pairs (PR_PAIR): the float the AI's preparation and its tables read, and the player's, worked out in double from
   the file's values read in double, as the game keeps its car's (spec_multicorps 20). */
typedef struct Wing {
    PR_PAIR(float drag, preal pl_drag);
    PR_PAIR(float lift, preal pl_lift);
    float center[3];
} Wing;

/* A spring-damper as the game sets one up (spec_suspension_coins 0.1), for a corner's leg or an axle's third element.
   Everything is on the leg: x is the compression from the free length, v its rate; the leg force pushes the body and
   the carrier apart along the leg (spec_multicorps 8.1). */
typedef struct Leg {
    preal c;                  /* |vertical component| of the leg's unit vector at the static pose */
    preal len;                /* leg length at the static pose without fuel */
    preal k;                  /* spring rate on the leg */
    preal slow_b, fast_b, slow_r, fast_r; /* damper rates on the leg */
    preal stage_b, stage_r;   /* slow/fast change, leg speed, signed (rebound < 0) */
    preal xb, xr;             /* bump stop above xb, rebound stop below xr (the multibody placement's corner loads) */
    preal kb, kbm, cb, cbm;   /* stop spring, rising spring, damper, rising damper */
} Leg;

typedef struct Wheel {
    float hub[3];     /* static hub centre, car space */
    float visual[3];  /* modelled tyre centre */
    float radius;     /* modelled radius: where the tyre meets the ground */
    PR_PAIR(float roll_radius, preal pl_roll_radius); /* TBC radius: rolling speed and torque arm */
    float spring, bump, rebound, fast_bump, fast_rebound;
    float bump_stage, rebound_stage;
    float bump_travel, rebound_travel;
    float stop_spring, stop_rising, stop_damper, stop_rising_damper;
    /* The tyre's vertical rate (the setup's, then the player's at its pressure), the setup's RideHeight: pairs, the
       player's read in double (the files' values with %lf, as the game: spec_multicorps 20). */
    PR_PAIR(float tyre_rate, preal pl_tyre_rate);
    float camber; /* degrees, negative = top towards the car */
    PR_PAIR(float ride_height, preal pl_ride_height);
    float static_load;
    float brake;          /* full pedal at the optimum: BrakeTorque x pressure x axle share (AI pace tables) */
    /* Brakes as the game sets them up (spec_freins_moteur 3.1, 3.2): BrakeTorque, the command per unit of pedal
       (pressure x axle share) and of handbrake (HandbrakePress, rear), the fade curve in deg C (full torque from tmin
       to tmax, half at cold and hot) with its slopes pi / (cold - tmin) and pi / (hot - tmax), heating and cooling
       rates already times the thickest disc e0, the wear rate per W over Tmid^3 (K), BrakeFailure, the setting's disc
       thickness, BrakeDiscInertia and SpinInertia. The player's, in double as the game reads its car's wheel blocks
       with %lf and keeps them (spec_multicorps 20): BrakeTorque and the command are pairs (PR_PAIR), whose floats make
       brake for the AI's tables; the others are the player's alone. */
    PR_PAIR(float brake_max, preal pl_brake_max);
    PR_PAIR(float brake_u, preal pl_brake_u);
    preal hb_u;
    preal brake_tmin, brake_tmax, brake_cold, brake_hot, brake_cf, brake_cc;
    preal brake_h, brake_a0, brake_a1, brake_wear;
    preal brake_fail[2];
    PR_PAIR(float disc_set, preal pl_disc_set);
    PR_PAIR(float disc_k, preal pl_disc_k);
    PR_PAIR(float spin_base, preal pl_spin_base);
    PR_PAIR(float friction, preal pl_friction);
    preal spin_inertia; /* the player's wheel: SpinInertia + BrakeDiscInertia x the disc's thickness */
    int driven;
    int front;
    /* state */
    PR_PAIR(float omega, preal pl_omega);
    PR_PAIR(float roll, preal pl_roll);
    preal spin_angle; /* player's multibody: the wheel body's spin angle about its axle (+x), saved with the scalars */
    float x;
    preal x_prev;
    float load;
    preal brake_temp;    /* disc, K (the game's) */
    /* The AI's discs (spec_objets_etat 7): this corner's BrakeHeating, BrakeCooling[0] and BrakeCooling[1] +
       BrakeDuctCooling x the duct setting, as the HDV gives them. */
    float ai_heat, ai_cool0, ai_cool1;
    /* Usable brake torque (fade x BrakeTorque, 0 once the disc broke), the brake torque applied in the last pass
       (for the heat), disc thickness and the thickness it breaks at. */
    preal brake_cu, brake_applied, disc, disc_fail;
    preal tread_temp, air_temp;
    PR_PAIR(float cold_press, preal pl_cold_press);
    preal pressure;
    float motion_ratio;  /* spring/damper travel per unit of wheel travel */
    Leg leg;             /* the player's corner spring-damper as the game models it (spec_suspension_coins) */
    float toe;           /* rad, positive = toe-in */
    preal camber_ground; /* degrees against the road, this substep */
    float lat_force, slip_sin;
    float dry_f; /* ~Dry Line: the force the contact transmitted at its last evaluation (N), with vc its sliding speed */
    const TrackTerrain *terrain;
    /* AI: the ground triangle of the wheel's last probe (track_ground: 1 + the triangle, 0 none; the game's pointer of
       the wheel block, spec_ia_pneus 3.8): the next probe tries it first, CrashRecovery counts the wheels without one.
       0 when the car is made; a placement keeps it. */
    int ground_tri;
    /* Tyre wear: tread left (1 new, 0 worn), its grip from the compound's wear curve, the wheel's wear rate R (set when
       the tyre is mounted) and K = 1 / ((C + C + C + C) 2500), about the inverse of the lateral curve's initial slope
       (set with the tyre's constants, tyre_consts). */
    float wear, wear_grip;
    preal wear_r, wear_k;
    /* AI tyre: 1 at or below peak slip, falls when sliding past it. Player: the game's g (spec_pneu_joueur 3.9),
       K F^ s_p / |s| held to 1, 0 in the air: what ABS, traction control and the automatic box read. */
    float grip_used;
    float tyre_use;  /* combined slip over peak slip: the share of the tyre in use (above 1 past the peak) */
    /* Player's tyre (spec_pneu_joueur 2), from its TBC block by tyre_consts: the load cubic of each axis (lateral,
       longitudinal: slope, x^2 and x^3 terms, the load where it flattens), the peak slip of each axis ((a + b) / 2,
       (a - b) / 2, c, pi / c), the camber thrust (C1, peak camber rad, C2 2 / pi, (pi / 2) / peak, pi / (pi / 2 - peak)),
       the heating H0 m and H1 m K (m the track's heat multiplier) and the rim's radius. At the mount (or placement):
       the garage pressure P0 and the start temperature (K). */
    preal ls[2][4];
    preal pk[2][4];
    preal cam[5];
    preal heat[2];
    preal rim_r;
    preal p0, t_dep;
    /* Player's tyre state: tread zones 1-3 and carcass (K) and the tread left, in double (steps of 1/360 s get lost in a
       float near the balance), the wheel's grip Phi; from the last evaluation, for after the step: load, deflection,
       demand u, camber (rad, > 0 when the top leans right), ground grip; the peak force Fmax and the spring's share of
       the wheel travel; the static grip anchor (world point), whether it is set and the integrator's clock when it was
       last moved (spec_pneu_joueur 3.12). */
    double tz[3], tc, wear_acc;
    preal phi;
    preal t_fz, t_d, t_u, gamma, t_mus;
    preal wet;       /* player: the track's wetness under the wheel at the last evaluation (spec_annexes_physique 6.5) */
    /* ~Aquaplaning (the port's): the standing water under the wheel (mm; the player's at the last evaluation, the AI's at
       its last pass), the share of its load left on the ground, the critical speed (m/s, 0 without water over the
       texture) and the water's drag (N) of that evaluation or pass. */
    float aq_y, aq_c, aq_vp, aq_drag;
    preal fmax;
    /* The contact's sliding speed |v_c|, m/s (spec_pneu_joueur 3.3, the wheel's +0x14C; the AI tyre's slip velocity,
       spec_son 3.1): read by the tyre sounds only, nothing of the simulation reads it. 0 without load. */
    float vc;
    preal xs;        /* player: the leg's compression from its static length (display) */
    preal pa[3];
    int pa_on;
    double pa_t;
    float ai_fmax;   /* AI tyre: force ceiling of the last pass, N */
    float ai_fy;     /* AI tyre: its side force of the last pass, N (the game's wheel +388) */
    float ai_brake;   /* AI brake torque at full pedal: the axle's mean BrakeTorqueAI (else BrakeTorque) x its share */
    float ai_inertia; /* AI spin inertia: SpinInertiaAI, else the player's wheel and disc */
    float ai_radius;  /* AI effective rolling radius (state) */
    float anchor[3];  /* AI static grip: where the stopped tyre took hold, world */
    int anchored;
    /* AI tyre over the session (spec_ia_pneus): warm-up state and its cold grip, the grip factor set once a second
       (warm-up x wear curve x the track's AIDryGrip, 1 on new tyres), the wear rate AIWear x AITireWear; and the
       share of the body loads the AI wheel takes directly at the next pass when AISpringRate is not 1, with its
       vertical, pitch and roll coefficients. */
    float ai_theta, ai_theta0, ai_gf, ai_wear_r;
    float ai_wet; /* the wetness on the path ai_gf was set with (~Slicks In The Wet: ai_tyre, the AI's tables) */
    float ai_fc, ai_ca, ai_cb, ai_cc;
    /* AI corner as the game prepares it (spec_ai_physics 2.3): the setup's spring, with its rubber and half the axle's
       third spring, times SpringMult; the four damper slopes (slow and fast bump, slow and fast rebound) times
       DamperMult plus half the third damper's; the two stage speeds as the pass reads them (-BumpStage2,
       -ReboundStage2); the wheel's share of the dry weight (Mass g by CGRight and CGRear). None takes the leg's motion
       ratio: the AI's preparation reads neither the pushrod nor AdjustSuspRates. State: the compression kept for the
       next pass (0 while the wheel is off the ground) and the rate its change is read with (1 / the pass of the last
       call; both 0 after a placement, so the passes of the call after it read no change of compression), the contact
       point of the last pass that touched, in the body frame, and the pit jack's lift under the wheel, m. */
    float ai_ks, ai_slope[4], ai_stage[2], ai_w0;
    /* AI: the wheel's share of the dry weight, by the setup's CGRight and CGRear alone, the fuel left out (the object's
       wheel +0x1AC, set by the preparation): the static weight ai_w0 and the tables' shares (phys_ai_caps). */
    float ai_share;
    float ai_xk, ai_xinv, ai_cp[3], ai_lift;
    /* AI: the compression of the last pass as the ground probe found it (radius - distance to the ground, below 0 off
       the ground; -1 without a ground), kept whatever the contact: the game's wheel +0x7C, its telemetry's
       mSuspensionDeflection. Read by the test word "telem" only. */
    float ai_xr;
    int ground;      /* there is a surface under the wheel */
    int contact;
} Wheel;

#define FEELER_MAX 16
#define DAMAGE_PARTS 12

typedef struct Damage {
    /* damage file [PHYSICAL] */
    float radius_add, radius_mult, radius_max;
    float engine, aero_div, aero_min, vert_mult;
    float wing_detach[2], wing_random[2];
    float cut_dull[2], cut_sharp[2];
    float wheel_bend, wheel_detach, wheel_random;
    float wallskid_thresh; /* WallSkidThresh: a corner feeler's raw impulse that marks a WallSkids wall (effects only) */
    /* parts: front wing, rear wing, then DEBRIS0..11; position in car space, from the file or the model */
    float part_detach[PHYS_PARTS], part_random[PHYS_PARTS], part_pos[PHYS_PARTS][3];
    int part_known[PHYS_PARTS];
    /* The pieces' own values for the objects they become (xxxMassInertia, xxxCollParams; mass, inertia, spring, damper,
       friction): the wings and DEBRIS in part order, the wheels. */
    float part_coll[PHYS_PARTS][7], wheel_coll[4][7];
    /* The race model's instances (phys_set_part_model): PHYS_GONE_* bits of those it has, the DEBRIS (bit n) each
       wheel's SuspIns names. */
    unsigned present, wheel_debris[4];
    /* RadiatorCoverInstance: the DEBRIS piece (0-11) whose instance it names, -1 none. */
    int cover;
    int pit_lane;
    /* state */
    /* Aero damage added to the constant lift/drag terms of body, front wing, rear wing, and to the diffuser base. */
    float lift_add[3], drag_add[3], diffuser_add;
    int engine_dead;
    int part_off[PHYS_PARTS];
    int wing_off[2];
    int wheel_off[4], flat[4];
    /* The player's bent wheels, in double as the game keeps them: rad of toe, of camber, and the bends a wheel took
       (past 0.015: retirement reason 4, spec_annexes_physique 7.5). */
    preal bend[4];
    preal bend_camber[4];
    preal bend_sum[4];
    float ai_rh[4];     /* AI: a suspension failure's offset of the corner's spring, m (spec_annexes_physique 2.12) */
    /* ~Hub Damage (the port's, HubRule): each wheel's hub as big hits left it, in the car's axes: its shift on its carrier
       (m; y stays 0), its turn (rad: toe about y, + the wheel's front to the right as the bend's; camber about z, + its
       top to the right) and its set (the sum of the hits' x past the rule's start). */
    preal hub_shift[4][3];
    preal hub_turn[4][2];
    float hub_set[4];
    /* ~Part Half Torn Off (the port's): each piece's box (car space, lo, hi; from the race model), whether it hangs (0
       no, 1 from its high half, 2 from its low half: the other half's mounts gone) and the friction impulse its dragging
       end has taken (N s). */
    float part_box[PHYS_PARTS][2][3];
    unsigned char part_semi[PHYS_PARTS];
    float part_wear[PHYS_PARTS];
    /* ~Part Torn Off By The Air (the port's): the half the air or its dragging tore off (0 none, 1 its low half, 2 its high
       half: part_semi's halves) and the share of ~Part Hinge Strength the hits took from its low half's mounts, its high
       half's and its crease between them (0 whole). */
    unsigned char part_cut[PHYS_PARTS];
    float part_hurt[PHYS_PARTS][3];
    /* ~Part Needs A Support (the port's): what each piece's halves rest on (PhysPartModel.support, from the race model) and
       whether a piece came off since the last look (support_check). */
    unsigned part_sup[PHYS_PARTS][2];
    unsigned char sup_dirty;
    /* impacts for phys_take_impact, oldest first */
    PhysImpact out[IMPACT_Q];
    int out_n;
    int detached;
    float scrape_force, scrape_speed;
} Damage;

/* The player's aerodynamics as the game models them (spec_aero_joueur): every element pushes on the body at a point
   fixed to it, from the body's pose and speed, the heights under body-fixed points, the setup and the wake. The AI
   keeps its own model (aero[], ai_zarm, step_ai). */
#define BODY_POINTS 12

/* Yaw factor of an element's lift (spec_aero_joueur 1.5): S (...Sideways), twice the peak angle psi_p (rad),
   pi / psi_p (0: no peak) and (M - 1) / 2 of ...PeakYaw. */
typedef struct AeroYaw {
    preal side, peak2, k, half;
} AeroYaw;

/* A table element (spec 1.4): the triplets met moving left, right, up, down, aft and fore, |Rot|, its centre in car
   space, its draft lift multiplier and its lift's yaw factor; on once its activating key was read. The player's values,
   in double as the game reads its HDV's aero with %lf and keeps them for its car (spec_multicorps 20); the triplets a
   pair (PR_PAIR), the AI's preparation reading two of them as floats (ai_aero_read). */
typedef struct AeroTable {
    PR_PAIR(float dir[6][3], preal pl_dir[6][3]);
    preal rot[3];
    preal at[3];
    preal draft;
    AeroYaw yaw;
    int on;
} AeroTable;

/* The player's aero: its values the player's own, in double (as AeroTable); those the AI's preparation, its step, the
   collision pass's feelers or the effects read too are pairs (PR_PAIR), their floats for those readers. */
typedef struct PlayerAero {
    AeroTable body, wing[2]; /* body, front wing, rear wing; C_L and C_D of the wings stay in aero[] (the AI's too) */
    PR_PAIR(float fw_lift_height, preal pl_fw_lift_height);
    preal fw_max_height;
    /* [DIFFUSER] (spec 6): DiffuserBase, DiffuserFrontHeight, DiffuserRake, DiffuserLimits (stall height, rear height
       cap, rake cap), DiffuserStall's S0 and the stall's g = a0 + a1 h + a2 h^2, draft multiplier, yaw, centre. */
    int diff_on;
    PR_PAIR(float diff_base[3], preal pl_diff_base[3]);
    PR_PAIR(float diff_front, preal pl_diff_front);
    PR_PAIR(float diff_rake[3], preal pl_diff_rake[3]);
    PR_PAIR(float diff_lim[3], preal pl_diff_lim[3]);
    preal diff_s0, diff_a[3], diff_draft;
    AeroYaw diff_yaw;
    preal diff_at[3];
    /* [LEFTFENDER] / [RIGHTFENDER] (spec 7): lift and drag at the flare's value, draft multiplier, yaw, centre. */
    int fender_on[2];
    PR_PAIR(float fender_lift[2], preal pl_fender_lift[2]);
    PR_PAIR(float fender_drag[2], preal pl_fender_drag[2]);
    preal fender_draft[2], fender_flare[2];
    AeroYaw fender_yaw[2];
    preal fender_at[2][3];
    /* The intake (spec 8): RamCenter and RamDraftMult; DraftBalanceMult (spec 10.5). The reference plane's points
       under the middle of the front and rear axles, car space. */
    preal ram_at[3];
    PR_PAIR(float ram_draft, preal pl_ram_draft);
    preal draft_balance;
    PR_PAIR(float mf[3], preal pl_mf[3]);
    PR_PAIR(float mr[3], preal pl_mr[3]);
    /* Body points (spec 2.1, 2.2), car space. A point at the place of an earlier one takes its height (same[j], that
       index) and the earlier one pushes for both (count). UndertrayParams as used: |k|, |c|, |mu|. */
    PR_PAIR(float pt[BODY_POINTS][3], preal pl_pt[BODY_POINTS][3]);
    unsigned char same[BODY_POINTS], count[BODY_POINTS];
    preal ut_k, ut_c, ut_mu;
    /* State: each point's height (kept when no ground is found), the ground's normal and the material's body friction
       there; the front wing's height; the wake 1 m ahead of and behind the car (world air speed, phase 4: none). */
    preal h[BODY_POINTS], n[BODY_POINTS][3], mu[BODY_POINTS];
    /* Effects only (spec_effets 3.1, the bottom's sparks): the TDF block under each point at its last measure. */
    const TrackTerrain *ter[BODY_POINTS];
    preal h_fw;
    /* the ground triangle each point's probe found last (track_ground: 1 + its number, 0 none), tried first by the
       next one (the game's cache per point); the front wing's */
    int tri[BODY_POINTS], fw_tri;
    preal wake[2][3];
    int wake_on;
} PlayerAero;

/* The player's transmission (spec_transmission_joueur): the engine, the gearbox input shaft on the far side of the
   clutch and the wheels, tied by the clutch, the gearbox and the brakes as stick / slip locks. Constants prepared
   with the setup (trans_setup), then the state. In the Car, gear is the gear engaged (0 during a shift's neutral) and
   shift_target the gear asked for. The AI keeps its own driveline (ai_driveline, gear_input, request_gear and the
   fields shift_timer, ease_timer, clutch). */
typedef struct Trans {
    preal i_s;               /* ClutchInertia: the input shaft */
    preal clutch_max;        /* ClutchTorque */
    preal friction;          /* ClutchFriction: constant drag on the input shaft (x 0.35 in neutral) */
    preal baulk;             /* BaulkTorque: the synchroniser's torque before the gear meshes */
    preal engage;            /* ClutchEngageRate, per second */
    double delay[2];          /* up, down: shift delay, s (read and counted in double: the game's 53-bit pass) */
    preal ctime[2];           /* up, down: clutch time, s */
    preal lift, blip;        /* UpshiftLiftThrottle, DownshiftBlipThrottle, held to [0, 1] */
    int semi, manual_ok;     /* SemiAutomatic, AllowManualOverride */
    preal up_w;              /* automatic upshift speed U, rad/s */
    preal down_w[PHYS_GEARS_MAX + 1]; /* automatic downshift speed D_g of gear g, rad/s */
    preal up_grip, down_grip;
    preal pump, power, coast, preload; /* the differential: P (N m per rad/s), DiffPower, DiffCoast, DiffPreload (N m) */
    /* Four-wheel drive (spec_annexes_physique 5.1): the rear share s_R (RearSplit setting, 0 without its range), the
       effects of pump, power, coast and preload on the centre, front and rear differentials, Handbrake4WDRelease R. */
    preal split, e4[4][3], hb_release;
    int miss;                /* keys without a game default that the files lack (bits, see trans_setup) */
    /* The overall ratio of gear g at ratio[g + 1] (g = -1 reverse, negative, 0 neutral, 1..PHYS_GEARS_MAX) and the final
       drive's, as the game computes them (spec 2.2: the teeth multiplied as integers, then one division; trans_ratios). */
    preal ratio[PHYS_GEARS_MAX + 2], final;
    preal ie;                /* EngineInertia */
    /* state */
    preal ws;                /* input shaft speed, rad/s */
    preal c, cs;             /* clutch command (1 out) and the semi-automatic factor of this pass */
    int dir, dir_copy;       /* shift in progress: +1 up, -1 down, 0 none; its copy, kept after the shift */
    double timer;            /* > 0: neutral left; < 0: time since the gear went in */
    preal axle;              /* A: ratio x T_g of the last segment of the previous stage (not restored, spec 3) */
    preal tg, shaft;         /* T_g over the last stage, and the driveshaft torque (gearbox ratio x T_g) */
    int last_type, last_target;
    preal last_date;         /* the last request: type (spec 4.1), gear and session time */
    /* The player's object's memory of its commands (spec_commandes 4.2, 4.4): the sequential direction the step before
       saw (-1, 0, 1, or 2 for both paddles with Alternate Neutral Activation) and the Neutral byte it saw. */
    int seq_dir;
    int neutral_held;
} Trans;

/* The player's aid state (spec_aides): Auto Reverse's integral (s) and the nearest waypoint of Brake / Steering Help
   (0), of Spin Recovery (1) and of the wheels' wetness (2, spec_annexes_physique 6.5), each with the point it was found
   from (found again once the car moved 0.1 m, 0.25 m for the wetness): the CG's double, as the game keeps it (+0x26C,
   +0x2D4; preal, which a float build makes a float). */
#define NEAR_SLOTS 3
typedef struct AidState {
    float rev_t;
    int near_wp[NEAR_SLOTS];
    preal near_at[NEAR_SLOTS][3];
    int wet_wp;                    /* the wetness' waypoint, its line point and perpendicular (-1 none) */
    float wet_e[3], wet_perp[3];
} AidState;

/* The aero elements as the AI's preparation reads them (spec_ai_physics 16): the two fenders (the left one's centre for
   both, as the game), the front wing (its lift with the height term), the rear wing, the body (with the radiator and
   the brake ducts; BodyDragHeightAvg and Diff are the Car's drag_height_avg, _diff) and the diffuser (lift only,
   without its cap of the rear height and without stall); their places about the CG (y over it, z behind it): 0, 1 the
   fenders, 2 the front wing, 3 the rear wing, 4 the body; z[5] the diffuser. side and up: the lateral and vertical
   drags (|Right.x| and |Down.y| of the wings' and the body's tables). rh: the mean RideHeight of the front and rear
   wheels; zarm, zbias: AIDownforceZArm and AIDownforceBias. */
typedef struct AiAero {
    int fender_on[2], fw_on, rw_on, diff_on;
    float fender_drag[2], fender_lift[2], fw_drag, fw_lift, fw_lift_h, fw_cy, rw_drag, rw_lift, body_drag, body_lift;
    float side, up, y[5], z[6];
    float diff_base[3], diff_front, diff_rake[3], diff_cap;
    float rh[2], zarm, zbias;
} AiAero;

typedef struct Car {
    float mass;
    float inertia[3];
    /* The CG (car space): a pair (PR_PAIR), the player's in double during its steps (the multibody body's, mb_body_cg;
       the tank's, tank_apply), published to the float with the pose (pl_publish). */
    PR_PAIR(float cg[3], preal pl_cg[3]);
    float aiw_cgx, aiw_cgz; /* CG in the model frame without fuel, CGRight as the right-hand share (AIW poses) */
    float go[3];            /* GraphicalOffset */
    Wing aero[3]; /* body, front wing, rear wing */
    PlayerAero pa; /* the player's aero (spec_aero_joueur) */
    int compound, compound_rear;
    /* Wet / dry grip ratio of the mounted tyres, for Brake Help on a wet track (spec_annexes_physique 6.6; the port's
       reading of the game's car + 0x260, spec_aides uncertainty 2): set at each mount (tyre_fresh). */
    preal wet_ratio;
    /* SteerLockSetting and the top of SteerLockRange, radians: the player's in double as the game's range reader and
       its notch rule work them out (the range's ends x 0.017453292519943295, then min + step x notch); the setting a
       pair (PR_PAIR), whose float the AI's object steers with. */
    PR_PAIR(float steer_lock, preal pl_steer_lock);
    preal steer_max;
    float arb[2];         /* the anti-roll bars' values, front and rear: the AI's bars (ai_bars) */
    preal bar_k[2];       /* player's anti-roll bars, on the leg lengths (spec_suspension_coins 4) */
    Leg third[2];         /* player's third elements, front and rear (spec_suspension_coins 1) */
    int third_on;         /* one of them has a rate */
    float track[2];
    float torque_rpm[TORQUE_POINTS], torque_back[TORQUE_POINTS], torque_full[TORQUE_POINTS];
    int torque_count;
    float torque_peak, torque_coast_peak; /* full-throttle peak, and the coast sample at that same rpm */
    float engine_inertia;
    float idle_rpm;
    /* The engine's file values the player's step reads are pairs (PR_PAIR): the float the AI's object and the rest of
       the game read, and the player's read again in double (kv_pr, setting_value_pr), as the game reads them with %lf
       for the player (spec_multicorps 20), in the file's units: the player's code converts the rpm ones as the game's
       reader does (PR_RPM_W). */
    PR_PAIR(float idle_lo, preal pl_idle_lo);
    PR_PAIR(float idle_hi, preal pl_idle_hi);
    PR_PAIR(float idle_throttle, preal pl_idle_throttle);
    PR_PAIR(float rev_limit, preal pl_rev_limit);
    PR_PAIR(float rev_logic, preal pl_rev_logic);
    preal engine_brake_map; /* EngineBrakingMap value: percent of throttle per rpm (the player's only) */
    /* Engine keys of the player's laws (spec_freins_moteur 2.1): SpeedLimiter, OnboardStarter, StarterTiming (s),
       BoostEffects (rpm, fuel, life per step), BoostTorque, BoostPower and RamEffects (per rad/s); the EngineBoost
       setting's step and the intake speed the aero gives (spec_annexes_physique 3.4, 3.5). */
    int speed_limiter, onboard_starter;
    PR_PAIR(float starter_timing[3], preal pl_starter_timing[3]);
    PR_PAIR(float boost_effects[3], preal pl_boost_effects[3]);
    PR_PAIR(float boost_torque, preal pl_boost_torque);
    PR_PAIR(float boost_power, preal pl_boost_power);
    PR_PAIR(float ram_effects[4], preal pl_ram_effects[4]);
    float boost_step, ram_speed;
    /* The engine curve's general multipliers (spec_freins_moteur 2.3: GeneralTorqueMult, GeneralPowerMult,
       GeneralEngineBrakeMult, TorqueCurveShift, the power peak in rad/s and the bell's width), kept with the car for the
       AI's torque table; and the closed-throttle part and the span of the AI's last torque evaluation in a pass (the
       object's +0x3198, +0x319C: the neutral pedal, the holding pedal and B_max read them). */
    float eng_mul[6];
    float ai_tq0, ai_tqd;
    /* The AI's coupled engine speed at the end of its last pass (rad/s, the game's +0x30F0: the pass's ratio times the
       driven wheels' mean spin, 0 after a pass in neutral), which the next pass's torque is checked against. */
    float ai_x;
    /* The AI object's engine speeds in rad/s (ai_mark): the idle +0x3188, the top of the limiter's range +0x3184 and
       BoostEffects[0] +0x31BC, which the end of each pass holds the engine's speed between; the bottom of the limiter's
       band +0x3180, above which the pass's pedal is held (ai_call_passes). */
    float ai_idle_w, ai_top_w, ai_boost_w, ai_lo_w;
    float ai_lim_w; /* the stored limit (+0x317C, ai_mark): the limit's float, rad/s */
    float ai_up_w; /* the AI's upshift speed, rad/s (+0x3244, the stored limit x UpshiftAlgorithm), the launch's
                      ceiling */
    float ai_inv_i; /* 1 / (EngineInertia + ClutchInertia) as the object keeps it (+0x3170): the launch's run-down */
    PR_PAIR(float fuel_use, preal pl_fuel_use); /* litres per revolution at full throttle */
    float fuel_mult;        /* Fuel Consumption Multiplier (0 = off, n = n times) x the track's PlayerFuelMult */
    float clutch_torque;
    float clutch_inertia;
    float clutch_rate;
    float gear_ratio[PHYS_GEARS_MAX + 1]; /* forward gears 1..gear_count (manual, "More than seven forward gears (an extension of the engine)") */
    float power_k; /* full-throttle torque scale for an AI copy; 0 = 1 */
    int gear_count;
    float reverse_ratio;
    float final_drive;
    float shaft_torque;  /* gearbox output, Nm, last substep */
    double oil_temp, water_temp; /* K; double, as small steps near the balance get lost in a float at 360 Hz */
    float oil_kpa;
    PR_PAIR(float oil_optimum, preal pl_oil_optimum); /* K */
    PR_PAIR(float radiator, preal pl_radiator);       /* RadiatorRange min + setting x step */
    /* The session's time the car's steps count (s): a pair (PR_PAIR), the player's counted in double as the game's
       session time, taken and published with the step's others (pl_take, pl_publish); an AI object's its float. */
    PR_PAIR(float sim_time, preal pl_sim_time);
    /* Effects (spec_effets 7.1): the car's time of its last backfire (one in 2.5 s at most), -1e9 at the placement. Read
       by nobody in the simulation. */
    float fx_backfire_t;
    int fx_backfire_n;
    /* Effects only (spec_effets_restants 1, 7.2): the rims' requests of the steps since the last collision pass (copied
       into its events there, the last one per wheel winning); an AI car's bottom: the requests of its passes since the
       last collision pass; the engine's emission point (car space). Nothing of the simulation reads them. */
    unsigned fx_rim_mask;
    float fx_rim_p[4][3], fx_rim_v[4][3];
    /* The bottom's requests of the call's passes, their pairs in order (0 front, 1 rear: each a draw of its side at the
       call's end, fx_ai_sides), how many per pair, the last side drawn per pair, the last request's velocity. */
    unsigned char fx_aib_req[2 * SUBSTEPS], fx_aib_nreq;
    unsigned char fx_aib_n[2], fx_aib_side[2];
    float fx_aib_v[2][3];
    float fx_engine_at[3];
    PR_PAIR(float combustion_heat, preal pl_combustion_heat);
    PR_PAIR(float speed_heat, preal pl_speed_heat);
    PR_PAIR(float oil_cooling, preal pl_oil_cooling);
    PR_PAIR(float oil_water[2], preal pl_oil_water[2]);
    PR_PAIR(float water_cooling, preal pl_water_cooling);
    PR_PAIR(float radiator_cooling[2], preal pl_radiator_cooling[2]);
    int driven_count;
    int four_wheel;
    float diff_power, diff_coast, diff_preload, diff_pump;
    float upshift_delay, downshift_delay, upshift_clutch, downshift_clutch, blip;
    float up_grip, down_grip;
    /* Traction control and ABS of the [CONTROLS] section (spec_freins_moteur 4.2, 4.3): TractionControlGrip, the
       throttle's share Lambda_n of levels 0..3 (level 2 the mean of 1 and 3), ABSGrip, ABSLevel by level 0..2, all held
       to [0, 1]; ABS4Wheel. The player's alone, in double as the game's preparation copies its HDV's doubles. */
    preal tc_grip[2], tc_lam[4], abs_grip[2], abs_lam[3];
    int abs4;
    /* The body's aero table (left, right, up, down, aft, fore), BodyRot, BodyDragHeightAvg and Diff, BodyMaxHeight,
       FuelTankPos: in double for the player (pairs where the AI's preparation and step read the floats). */
    PR_PAIR(float body_dir[6][3], preal pl_body_dir[6][3]);
    preal body_rot[3];
    PR_PAIR(float drag_height_avg, preal pl_drag_height_avg);
    PR_PAIR(float drag_height_diff, preal pl_drag_height_diff);
    preal body_max_height;
    PR_PAIR(float fuel_tank[3], preal pl_fuel_tank[3]);
    PR_PAIR(float body_mass, preal pl_body_mass); /* Mass: the player's read in double */
    /* The tank (spec_freins_moteur 5): the CG without fuel and the tank's anchor (car space), the CG of the setup's
       fuel and the HDV inertia, which the shared state keeps; the aids' weight penalties by level, kg. The CGs and the
       anchor are pairs (PR_PAIR): the player's worked out in double from the files' values in double. */
    PR_PAIR(float cg_dry[3], preal pl_cg_dry[3]);
    PR_PAIR(float tank_at[3], preal pl_tank_at[3]);
    PR_PAIR(float cg_set[3], preal pl_cg_set[3]);
    float inertia0[3];
    /* The AI object's CG in car space, fixed by the preparation: x and z by the setup's CGRight and CGRear between the
       wheels, the height that of 40 % of the tank (ai_table_cg). The CG of an AI copy and of the player's car under the
       AI (ai_mark), and the frame of the AI's aero and compensation. */
    float ai_cg[3];
    preal pen[AID_COUNT][4];
    Tyre tyre[4]; /* per wheel: the front compound's block for LF, RF, the rear compound's for LR, RR */
    Wheel w[4];
    /* state */
    PR_PAIR(float pos[3], preal pl_pos[3]);
    PR_PAIR(float rot[9], preal pl_rot[9]);
    PR_PAIR(float vel[3], preal pl_vel[3]);
    PR_PAIR(float avel[3], preal pl_avel[3]);
    preal acc[3];  /* the body's mean acceleration over the last call (world), the curve of its wake (drafting) */
    double clock;  /* the player's integrator clock (s): the stages' time, which the tyres' static grip anchors read */
    PR_PAIR(float steer, preal pl_steer);
    /* The player's steering of the step (spec_reglages B.5, spec_integrateur 4): the driver's command u, the lock L(v),
       the factor phi' (speed sensitivity, Opposite Lock) and u phi'; Steering Help turns it into u1. */
    preal steer_u, steer_l, steer_phi, steer_u1;
    AidState aid;
    float rpm;
    PR_PAIR(float eng_omega, preal pl_eng_omega);
    float clutch;   /* 0 open .. 1 engaged */
    float launch_lo, launch_hi; /* LaunchRPMLogic of the engine file, 0 when absent */
    /* The player's launch control (spec_annexes_physique 3.1-3.3): LaunchEfficiency (0: none), LaunchVariables (7),
       LaunchRPMLogic (rad/s, (300, 400) by default), and its state: 0 off, 1 armed, 2 launched. */
    preal lc_eff, lc_lo, lc_hi; /* the player's only: in double */
    int lc_vars, lc_state;
    int lc_sounds;     /* the launch control's sounds asked for since phys_take_launch_sounds (arming, launch) */
    /* The onboard adjustments (spec_commandes 6.1, 6.2): the rear brake share's steps (RearBrakeRange: count, first
       value, step), the garage's step and the one in use, the HDV's OnboardBrakeBias (1 when absent: the
       constructor's), the setup's brake pressure; the boost's steps (EngineBoostRange) and the one chosen (the step
       applied is boost_step). The share's range and the pressure are pairs (PR_PAIR): the player's in double, as the
       game keeps its ranges. */
    int bias_n, bias_garage, bias_cur, bias_onboard;
    PR_PAIR(float bias_base, preal pl_bias_base);
    PR_PAIR(float bias_width, preal pl_bias_width);
    PR_PAIR(float brake_pressure, preal pl_brake_pressure);
    int boost_n, boost_chosen;
    preal tc_cut;      /* the traction control's cut of the last step: the throttle before it minus after (0 off) */
    float launch_w;    /* AI launch speed drawn for this copy or the player's object (+0x3174), rad/s; 0 = no launch logic
                          (the full model) */
    float launch_rate; /* AI launch clutch rate, fraction per second */
    float launch_c;    /* clutch fraction while launching */
    int launch_on;     /* AI launch in progress (neutral or reverse to first) */
    int ai_body;       /* an AI copy: integrated by the AI physics (step_ai), not by the player's step */
    int grid_key;      /* its key in the search grid (the last phys_set_pass_grid of its passes), -1 not yet */
    /* Its vehicle's AIEvenSuspension, AISpringRate and AIDamperSlow + AIDamperFast (phys_ai_rates); the AI damage state
       (spec_degats_ia 1): the mechanical state, 0 sound, 1 has to pit (bodywork or a wing), 2 out (a wheel); its tables
       to build again (ai_redo: an aero hit, a wing lost, a repair; the game builds them at once; the controller does it
       after the car's passes, phys_ai_take_redo). */
    float ai_even, ai_spring, ai_damp;
    int ai_comp;       /* AISpringRate is not 1: the compensation runs */
    int ai_mech, ai_redo;
    PhysMechWhy ai_why; /* what last changed ai_mech (the test word mechlog; the port's journal) */
    float ai_stab[3];  /* AITorqueStab as used: pitch, yaw, roll (the roll term below 1 is raised by 1.5, up to 1) */
    float ai_zarm;     /* AI centre of downforce behind the CG, m: the setup's, blended to AIDownforceZArm by AIDownforceBias */
    /* AI sleep (spec_ai_physics 12): the last pass's linear and angular accelerations (the angular one with
       AITorqueStab, body frame), and the wake flag that a placement or a collision correction raises. */
    float ai_acc_l[3], ai_alpha[3];
    unsigned char ai_wake;
    /* AI suspension: the reference plane of the ride heights in the model frame; per axle, the bump stop's threshold
       (the mean of max(Packer, half the third packer) - BumpTravel) and its two rates (a quarter of the sum of
       BumpStopSpring and of BumpStopRisingSpring, each times SpringMult); the last four passes' travel left per axle
       (mean static sink + mean ride height - mean kept compression) and their index. */
    float ai_plane, ai_stop_at[2], ai_stop_k[2], ai_stop_k2[2];
    /* The CG height the AI's tables take for their load transfers (the object's +0x3CC0, set by the preparation:
       ai_table_cg), not the CG over the contacts. */
    float ai_hcg;
    float ai_ring[2][4];
    int ai_ring_i;
    float ai_hdrag;    /* AI drag height above the CG, m (drag-weighted mean of the aero elements) */
    /* AI aero (spec_ai_physics 16): its elements; at the heights the preparation finds for 60 m/s, the lateral and
       vertical drags, the longitudinal drag, its base (the same less the body's height terms), the downforce; the
       undertray front and rear points' places between the axles (0 the rear axle, 1 the front); the heights the passes
       find there (floor 0); C_L' of the last pass (downforce less what a wake takes), the corner speed's. */
    AiAero ai_ae;
    float ai_side_drag, ai_up_drag, ai_cd, ai_cbase, ai_df, ai_uf, ai_ur, ai_hf, ai_hr, ai_cl_now;
    /* The aero damage's references (the object's +0x332C, +0x3330, +0x3334): the preparation's drag and downforce, and
       the damaged downforce, the body's and the diffuser's only (no wings, no fenders). ai_cd and ai_df are the damaged
       ones (+0x331C, +0x3324: spec_degats_ia 1); the passes' drag going forward (ai_cbase and the body's height terms,
       +0x32E4) never takes damage. */
    float ai_cd0, ai_df0, ai_dfd;
    /* The tables' drag (the object's +0x37F4): ai_cd plus the tyres' rolling at 64 m/s, set at each build of the tables
       (phys_ai_table_drag); 0 before the first. */
    float ai_kt;
    PR_PAIR(float fuel, preal pl_fuel); /* litres */
    float handbrake;
    /* Player's engine and tank state (spec_freins_moteur 2.5, 2.6, 5): ignition, starter timer (positive while
       cranking, below 0 while a restart waits for neutral), the pedal held at load until a gear is in, the final
       throttle of the last pass, the tank's mass beyond Mass (fuel and penalties) and the penalties of this call. */
    int ignition, brake_hold;
    /* The starter's timer: a pair (PR_PAIR), the player's in double as the game's (the AI's object's timer is its float,
       ai_driveline); published with the step's others (pl_publish). */
    PR_PAIR(float starter_t, preal pl_starter_t);
    preal gamma, tank_m, pen_mass;
    /* The penalty mass of the multiplayer's /setmass (spec_multijoueur 4.3, the vehicle's +15812, kg 0..255): in the
       tank with the aids' weight penalties for the player's car, in the mass of an AI object; 0 off line, where every
       sum it enters is the same to the bit. */
    float ballast;
    /* Engine life and failures (spec_annexes_physique 2): LifetimeEngineRPM (base rad/s, 1 / doubling step),
       LifetimeOilTemp (base K, 1 / doubling step), LifetimeAvg and LifetimeVar (s); the life left (s), the partial
       failure's severity s_p and the three effect intensities P1..P3 (smoke: no physical effect); a clean break took
       the full-throttle part of the torque table (eng_full_off). AI (spec 2.12): the four failure timers (engine,
       brakes, gearbox, suspension), the engine's set by a hit, the share of its full-throttle torque lost (0.1 after a
       partial failure, 1 after a break) and a gearbox stuck in its gear. The first retirement reason the car met (1 engine, 2 gearbox,
       4 suspension, 5 brakes, 6 accident), 0 none. */
    PR_PAIR(float life_rpm[2], preal pl_life_rpm[2]);
    PR_PAIR(float life_oil[2], preal pl_life_oil[2]);
    PR_PAIR(float life_avg, preal pl_life_avg);
    PR_PAIR(float life_var, preal pl_life_var);
    double life;
    preal life_sev;
    float life_fx[3];
    int eng_full_off;
    float ai_fail[4];
    int ai_fail_hit, ai_box_stuck;
    float ai_eng_cut;
    float ai_pedal_brake; /* AI: the brake pedal of its last call, 0..1 (a brake failure waits for it, spec 2.12) */
    float ai_thr_fuel;    /* AI: the pedal its once-a-second fuel reads: the call's, capped by the rev limiter's ramp at
                             the start of its last pass, 0 with an empty tank */
    float ai_disc[2];     /* AI: the discs' temperature of each axle, front and rear, K (spec_objets_etat 7) */
    int dnf_reason;
    int gear; /* -1 reverse, 0 neutral, 1..; the player's: the gear engaged */
    int shift_target;
    int shift_up;       /* AI: the change running is an upshift (the game's +0x3236) */
    float shift_timer;  /* AI: gear change in progress, driveline in neutral */
    float ease_timer, ease_time; /* AI: clutch easing in after a change */
    Trans t;            /* the player's transmission */
    float feeler[FEELER_MAX][3]; /* AI: the HDV feelers as body_contacts and the car boxes (phys_box) take them */
    int feeler_count;
    /* The player's collision pass (spec_collisions_joueur): the game's 13 feelers relative to the CG (load_feelers),
       those that are set (bit k) and R_max; the CG at the last pass, start of every segment (S); steps of 1/360 s
       counted over the session; the force and torque of the last pass's impulses (40 J at each contact point, world),
       held until the next pass, with their friction part (N) and sliding speed for the scraping sound; the force and
       torque of an impulse another car gave, for ext_n more steps. */
    float pf[FEELER_MAX][3];
    unsigned pf_on;
    float pf_rmax;
    /* The top rear feelers (10, 11) were generated on the rear wing: their contacts are ignored once it has fallen. */
    int pf_wing;
    /* d of those feelers: the model's origin seen from the CG, car axes; the collision hull sits there too
       (spec_contact 16.2: the instance's origin is the CG plus R d). */
    float pf_d[3];
    /* The last impact (spec_contact 16.7, the telemetry's): its step (coll_steps), size (N s, negative when the car was
       the struck one) and point (car axes from the CG); li_on once one was kept. */
    unsigned li_steps;
    float li_j, li_p[3];
    int li_on;
    /* The strongest record of its passes since phys_take_hit (an AI car's hit sound, spec_contact 16.10): its size, what
       it hit (TERRAIN_SOUND_*) and the point in car space. */
    float snd_j, snd_pt[3];
    int snd_surf;
    /* The body scraping of its last collision pass (sound 39): the loudest of its car records and of its records on a
       block with Scraping, s = |v_t| / 128 + J / 2048 - 0.1 held to 1, its pitch |v_t| / 256 + 0.875 and the point in
       car space; 0 without. Sound only. */
    float scr_vol, scr_pitch, scr_pt[3];
    float coll_s[3];
    /* The trigger instances its last collision pass cut (TRIGGER_* bits, coll_pass), those of them the pass before did
       not cut (a line met: the first pass of the passes that cut it), and those met since they were last taken
       (phys_trigger_take). */
    int trig, trig_edge, trig_seen;
    /* The part of its pass's tick before each line (by TRIGGER_* bit, trig_part_of): of the lines of trig_edge; and of
       those of trig_seen, the part and the time into its call of the pass that first met each (phys_trigger_take). */
    double trig_part[TRIGGER_N], seen_part[TRIGGER_N], seen_tin[TRIGGER_N];
    float coll_at[3]; /* AI: the CG where its pass last tested the track (spec_annexes_physique 9.2) */
    unsigned coll_tests, coll_recs; /* AI: its passes that tested the track and its contact records, since placed */
    unsigned coll_steps;
    float coll_f[3], coll_t[3], coll_fric, coll_slide;
    float ext_f[3], ext_t[3];
    int ext_n;
    /* The pit jacks (spec_annexes_physique 7.1): on while a lift is given, each of body points 0-3 held to its anchor by
       a 3D spring of 160 000 N/m and a damper of 6 500 N s/m: where the points stood when they went on, and the lift
       plus m g / (4 k) above. */
    int jacks_on;
    preal jack_base[4][3], jack_lift[4];
    Damage dmg;
    int def; /* its vehicle definition (g_defs), selected with the state */
    int mb;  /* the player's car built on the multibody model (spec_multicorps; g_mb) */
    /* The model of this car (physics_multibody.c mb_of): 0 none, 1 the player's (g_mb), 2 and above one of the AI cars'
       models (g_mb_models). ai_full: an AI car on the player's model (docs/AI_PLAYER_PHYSICS.md), a car
       of the player's kind that is not the human's: no aid, no force feedback, no message to the driver. */
    int mb_id, ai_full;
    int pl_car; /* the player's car driven by the AI (phys_player_to_ai): the player's for the damage's rules */
    /* The player's object: the full model's whole-car CG less the object's own CG, car space, at its last switch to the
       AI (phys_player_to_ai): its frame stands that far from the full model's (the way back, phys_player_from_ai). */
    float pl_shift[3];
} Car;
#define g_car (*g_cp)

/* Suspension geometry from the PM file (spec_multicorps 3.1): bodies, ball joints, hinges and bars, in file order. A
   [JOINT&HINGE] is one record of both kinds. */
#define PM_MAX 48
enum { PM_BODY, PM_JOINT, PM_HINGE, PM_BAR, PM_JOINT_HINGE };
typedef struct PmItem {
    char name[24], posbody[24], negbody[24];
    char posname[24]; /* pos= naming a body: that body's position (spec 3.1) */
    /* Pairs (PR_PAIR): the float the rest of the setup reads, and the player's multibody's, read in double (mb_setup;
       the game reads the PM with %lf, spec_multicorps 20). */
    PR_PAIR(float pos[3], preal pl_pos[3]);
    PR_PAIR(float neg[3], preal pl_neg[3]);
    PR_PAIR(float axis[3], preal pl_axis[3]); /* a hinge's axis= */
    PR_PAIR(float mass, preal pl_mass);      /* a body's mass= (spec 4.2: what Mass carries besides the body) */
    PR_PAIR(float inertia[3], preal pl_inertia[3]); /* a body's inertia= (principal moments) */
    int is_bar;
    int kind;
} PmItem;

/* One vehicle's files as read by phys_load: HDV, engine, gear file, tyres (TBC), PM, damage file and the setup
   built from them. The player's is g_def0; an AI car with another vehicle has its own (phys_def_load). Every Car
   names its definition, and loading a car's state (phys_state_load) selects it. */
#define DMG_KV_MAX 256
/* The port's grid over a collision hull (hull_cut): cells over the box of its vertices (0.1 m or more, at most HULL_DIM
   a side), each listing the triangles whose box meets it, in their order. */
typedef struct HullGrid {
    float lo[3], cell[3];
    int dim[3];
    int *start, *items;
} HullGrid;
typedef struct VehDef {
    int id;
    float gear_base[PHYS_GEARS_MAX + 1];
    int gear_base_ok;
    Curve *curves; /* every [SLIPCURVE] and [COMPOUND] of the TBC, no cap (spec 4.13.1) */
    int curve_count;
    Compound *compounds;
    int compound_count;
    Kv *engine_kv;
    int engine_count;
    float gear_list[RATIO_MAX];
    int gear_in[RATIO_MAX], gear_out[RATIO_MAX];
    int gear_list_count;
    float final_list[RATIO_MAX];
    int final_in[RATIO_MAX], final_out[RATIO_MAX];
    int final_list_count;
    int bevel_in, bevel_out;
    PhysSetting settings[SETTINGS_MAX];
    int setting_count;
    PhysSetting factory[SETTINGS_MAX];
    int factory_count;
    Kv *hdv;
    int hdv_count;
    PmItem pm[PM_MAX];
    int pm_count;
    Kv *dmg_kv;
    int dmg_count;
    char key[320]; /* the HDV it was read from */
    char upg[128]; /* the upgrade level of each type merged into it, "l0,l1,..." (spec 3.3) */
    unsigned char code[UP_CODE_BYTES]; /* those levels as the upgrade code: a replay's entry */
    char setup[PATH_CAP]; /* an AI definition's setup file, "" for the HDV's own setup */
    int body;      /* spin body whose wheels it took (0 the player's model) */
    /* What the feeler generation reads from that body's race model (spec_contact 3.1, 13), taken at the load, and the
       line the log gives on the car's feelers (phys_def_feelers_note). */
    SpinFeelShape shape;
    char feel_note[420];
    unsigned feel_on, feel_gen;
    int feel_read, feel_wing;
    /* The collision hull of that race model (spec_contact 16.2, spin_body_hull), model frame: its vertices, and per
       triangle three vertex numbers, in the order the game tests them. The port finds the triangles a segment may cut
       with a grid over the hull's box (cells of 0.1 m or more, at most HULL_DIM a side), each cell listing the triangles
       whose box meets it in their order: the cut kept is the game's, the last one in that order. */
    float *hull_v;
    int *hull_i;
    int hull_vn, hull_n, hull_meshes;
    HullGrid hull_g;
    int hull_out;  /* triangles whose face looks away from the hull's centre (the log's check of the winding) */
    /* The deformation of the hull (spec_deformation 3: the hull is a mesh of the body's root instance, which the dents
       move, and the other cars' feelers meet it moved): the damage file's vertex keys, each hull vertex's limit
       (squared), the vertices each ForceFieldSphere can reach (deform.h); hull_serial: this hull's number among the
       hulls taken (a car's dented copy is of one hull). */
    DeformSettings dset;
    float *hull_lim2;
    int *hull_fat, *hull_fv;
    unsigned hull_serial;
    int body_sparks; /* the cockpit info's BodySparks (spin_body_sparks): sparks against a car need both (spec_contact 17.4) */
    int hull_kib;  /* what it takes in memory, KiB (the log) */
    void *tmpl;    /* the car as built from it (AI definitions) */
    /* Player's engine torque (spec_freins_moteur 2.2): closed-throttle torque and full minus closed every 8 rad/s,
       entries, and the speed cap (twice the last RPMTorque point); in preal, built in double from the file's points read
       in double (eng_pts: rpm, closed, full) as the game's table for the player (engine_table). */
    preal eng_t0[ENG_TAB], eng_d[ENG_TAB];
    int eng_n;
    preal eng_cap;
#if !PR_FLOAT
    double eng_pts[TORQUE_POINTS][3];
    int eng_pts_n;
#endif
    /* The wake it leaves (spec_annexes_physique 4.2, spec_aero_joueur 10.3): BaseDropoff, LeadingExponent,
       FollowingExponent, VehicleWidth, SideEffect, SideLeadingExponent, SideFollowingExponent as used, and the table
       built from them (137 rows along, 16 across). */
    float draft[7];
    float *draft_t;
} VehDef;

/* The pit crew's values on the player's car (spec_stands 8.10): the service sets a value on the car itself, not in the
   garage's setup; it stands for the setting's in the car's computation until the car is prepared again from its setup
   (phys_pit_clear). A wheel's compound mounted at a stop replaces its axle's. */
#define PIT_VALUES 48
/* A setting's value the pit crew changed (phys_pit_value): the setting and its option. */
typedef struct PitValue {
    const PhysSetting *s;
    int option;
} PitValue;

/* The engine's general multipliers (spec_freins_moteur 2.3), from the engine key list (upgrades only). */
typedef struct EngMults {
    float torque, power, brake, shift; /* GeneralTorqueMult, GeneralPowerMult, GeneralEngineBrakeMult, TorqueCurveShift */
    float w_power, sigma;              /* power peak (rad/s) and the bell's width */
} EngMults;

/* What make_feelers did: feelers set (bit k), those generated from the model, HDV values read, the top rear ones on
   the rear wing, R_max. */
typedef struct FeelInfo {
    unsigned on, gen;
    int read, wing;
    float rmax;
} FeelInfo;

/* The same four for the player's car (simreal.h: the reals of what the game keeps in double), whatever the type of each
   vector (the car's pose is shared with the AI's object and stays float): the same operations in the same order, in
   preal. In float they are simvec.h's sim_dot3, sim_cross3, sim_norm3 and sim_to_world, to the bit. */
/* memcpy between two arrays of the same type only (a copy between float and preal is an assignment, element by element). */
#define PMEMCPY(d, s, n) do { \
        _Static_assert(sizeof(*(d)) == sizeof(*(s)), "a copy between reals of two types"); \
        memcpy((d), (s), (n)); \
    } while (0)
#define PCOPY(d, s, n) do { \
        int i_; \
        for (i_ = 0; i_ < (n); i_++) (d)[i_] = (s)[i_]; \
    } while (0)
#define PDOT3(a, b) ((preal)(a)[0] * (b)[0] + (preal)(a)[1] * (b)[1] + (preal)(a)[2] * (b)[2])
#define PCROSS3(a, b, out) do { \
        preal r0_ = (preal)(a)[1] * (b)[2] - (preal)(a)[2] * (b)[1], r1_ = (preal)(a)[2] * (b)[0] - (preal)(a)[0] * (b)[2], \
              r2_ = (preal)(a)[0] * (b)[1] - (preal)(a)[1] * (b)[0]; \
        (out)[0] = r0_; (out)[1] = r1_; (out)[2] = r2_; \
    } while (0)
#define PNORM3(v) do { \
        preal l_ = PR_SQRT(PDOT3(v, v)); \
        if (l_ > PR(1e-9)) { (v)[0] /= l_; (v)[1] /= l_; (v)[2] /= l_; } \
    } while (0)
#define PTO_WORLD(rot, local, out) do { \
        int k_; \
        for (k_ = 0; k_ < 3; k_++) \
            (out)[k_] = (preal)(rot)[k_] * (local)[0] + (preal)(rot)[3 + k_] * (local)[1] + (preal)(rot)[6 + k_] * (local)[2]; \
    } while (0)

/* The player's tyre at one evaluation (spec_pneu_joueur 3.4-3.10), without the anchor. */
typedef struct TyreOut {
    preal fx, fy;   /* along the tyre's forward and right axes, N: the slip force, opposed to the raw slip vector, the
                       camber thrust and the camber's longitudinal loss */
    preal g, u, fmax, s, sp;
    preal lam, ft, fl, fh, mu; /* blend, lateral and longitudinal curves, F^, the tyre's grip mu */
} TyreOut;

/* ---------- driver's head (spec_reglages C.3) ---------- */

/* The VEH's HeadPhysics file: a rigid head (HeadMass, HeadInertia) under gravity, held to the body by springs, with
   no reaction on the car. Sliding: spring and damper along SpringDir fixed to the body; Normal: along the line
   between the two points; FreeDamping: spring along that line, damper on the whole relative velocity. Force
   f = (k + k2 x') x + (c + c2 x') (n . w), x' = x held to +-5 cm; k2 = 20/3 k when SpringParams comes without
   SpringSquared. SpringCollLen > 0: nothing under that length, and the spring only pulls back. Points: SpringHead
   on the head, SpringBody on the body, both from the head centre. */
#define HEAD_SPRINGS 12
typedef struct HeadSpring {
    int type; /* 0 Sliding, 1 Normal, 2 FreeDamping */
    preal dir[3], head[3], body[3];
    preal coll, k, c, k2, c2;
} HeadSpring;

typedef struct Head {
    int on;
    preal mass, inertia[3];
    preal min_pos[3], max_pos[3], min_ori[3], max_ori[3];
    HeadSpring spring[HEAD_SPRINGS];
    int springs;
    preal ref[3];             /* head centre at rest, car frame */
    preal pos[3], vel[3];     /* world */
    preal rot[9], avel[3];    /* column-major like the car, world angular velocity */
    /* The camera's head offsets (the car's graphic object +0xBE4, +0xBF0) are written each frame only for a vehicle of
       type 0: under the AI (type 1) they keep the last ones, held here at the switch (phys_player_to_ai). */
    preal held_dp[3], held_dr[3];
} Head;

/* What a stage of the transmission takes: per wheel the torque about its axle that the evaluation gave the spin (tyre
   and rolling resistance, > 0 drives it forward; explicit, spec_integrateur 3.5), the wheel's inertia and the brake's
   capacity T_b (command x BrakeTorque x fade, plus FrictionTorque, fixed for the step); the engine torque and the
   shaft friction at the stage's start. */
typedef struct TransIn {
    preal tau[4], ia[4], tb[4];
    preal te, fr;
} TransIn;

/* What it gives: the angle each wheel turned, |B| of each wheel in the last segment, the torque each wheel body takes
   back about its axle (spec_transmission_joueur 5.8: tau_i + B_i + q T_g, its spin's I alpha, each segment's weighted
   by its length over the time left before it), with the same weights the brake torque B_i its carrier takes back and
   the drive q T_g its axle (or the body) takes back (spec_multicorps 8.4), and (harness) when the clutch and the gear
   locked in the stage, -1 if they did not. */
typedef struct TransOut {
    preal turn[4], brake[4], spin[4];
    preal react_b[4], react_q[4];
    preal lock_t[2];
} TransOut;

/* What one evaluation gave each element (harness): car-axes force of the body, diffuser, left and right fender,
   front and rear wing, their yaw factors, and the coefficients that move. */
typedef struct AeroOut {
    preal f[6][3];
    preal yaw[6];
    preal cl_fw, body_drag, diff_c, ram;
} AeroOut;

/* One waypoint of the line with its direction and length toward the next (+0xF0, +0x7C): unit E -> E of the next and
   its length; without a next, the direction from the previous and no length. */
typedef struct LineWp {
    float e[3], wp[3], perp[3], dir[3];
    float len, wl, wr, vb, wet;
    int prev, next;
} LineWp;

/* ---------- the player's step (spec_integrateur) ----------
   A step of 1/360 s is one integration by the midpoint method (spec 0.1, 2.1, 3) of the player's multibody car
   (spec_multicorps 6): the commands once (player_controls); the efforts at the step's start; stage 1 over h/2 from them,
   the transmission and the wheels' spin, the links, then each rigid body; the efforts again at the middle; stage 2 over h
   from the start's state with the middle's efforts. The scalars of the spin (wheel speeds and angles, the tyres' static
   grip anchors, engine and input shaft speeds) are saved after the start's evaluation and restored before stage 2
   (spec 3.1). A trial whose body efforts moved too much between its start and its middle is done once again, shorter,
   from the efforts kept at its start, without a second check; the rest of the step follows as a new trial (spec 2.2,
   2.3). The step itself is mb_step, with the multibody model. */

/* What the commands of a step fix for its stages and any shorter trial (spec_integrateur 4): each wheel's brake
   capacity T_b (command x usable BrakeTorque, plus FrictionTorque), and the efforts the aids put on the body: Spin
   Recovery's yaw torque about the car's up axis, the pit crew's push along its long axis. The engine's throttle
   (c->gamma), the steering (c->steer), the clutch command and the shift in progress are in the car. */
typedef struct StepCtl {
    preal tb[4];
    preal spin_tau, push;
} StepCtl;

/* The scalars the stages save and restore (spec_integrateur 3.1): per wheel its spin, angle and static grip anchor
   (point, set, date); the engine's and the input shaft's speeds. */
typedef struct ScalarSave {
    preal omega[4], roll[4];
    preal pa[4][3], sang[4];
    double pa_t[4];
    int pa_on[4];
    preal eng, ws;
} ScalarSave;

/* ---------- the player's multibody model (spec_multicorps) ----------
   The player's car is the game's system of rigid bodies (spec 0, 2): the body, four wheels, two or four spindles, a
   rigid rear axle when the PM has a rear_axle body, the fuel tank; the PM's ball joints, hinges and bars hold them,
   solved exactly at every stage (mbody.c). The model lives outside Car (the AI copies and phys_state_save do not need
   it): the Car keeps the body's pose (pos is the model's origin, vel the velocity of the body's point at Car.cg, avel
   its angular velocity), written after every stage, and the code outside the multibody reads it as before. The AI keeps
   its own model (spec 13.4). */

#define MB_OMEGA0 288.0f /* spec 5.1: the player's 82 944 and 576 */

/* A corner's leg (spec 8.1): PushrodSpindle on the carrier, PushrodBody on the body, both from the static wheel centre
   in the car's axes; its free length. */
typedef struct MbLeg {
    mbreal ps[3]; /* on the carrier, its axes from its CG */
    mbreal pb[3]; /* on the body, its axes from its CG */
    preal l0;     /* free length (the wedge included on the rear left) */
    preal lst;    /* static length */
} MbLeg;

/* The ground under a wheel (spec 8.3, spec_sol_hat 4.3): one world lattice of step p per wheel. Each probe of the game
   (a corner of the 3p mesh, a lattice point) is remembered with the triangle it was given to try first and the
   triangle it found: the lattice is fixed in the world, so the same probe is asked again only when its answer could
   be another one (mb_probe). */
#define MB_GRID_CACHE 64
#define MB_CORNER_CACHE 16
typedef struct MbGridPt {
    int ix, iz, ok;
    int hint;         /* the triangle given to try first (1 + its number, 0 none) */
    int tri;          /* the triangle found (0 none) */
    int kept;         /* found by keeping the hint, without a search */
    int form;         /* how y holds the relief: 0 not yet, 1 the first corner's material, 2 another */
    float top;        /* the probe started there */
    float y, base;    /* surface height with the material's relief; the surface's height without it */
    const TrackTerrain *ter;
} MbGridPt;

typedef struct MbTri {
    int ix, iz, on;
    preal y[3];       /* the corners' heights, compared bit by bit */
    float nt[3], ln;
} MbTri;

typedef struct MbCar {
    int on;                        /* built for its car */
    int id;                        /* its car's mb_id (2 and above: an AI car's model; a slot's 2048 uses apart) */
    int in_call;                   /* inside a call of its car (mb_call): the Car's CG is the body's */
    /* the Car's own feelers while the model's are in the Car (mb_call) */
    float keep_pf[FEELER_MAX][3], keep_rmax, keep_d[3];
    unsigned keep_on;
    int keep_wing;
    int built_gen;                 /* phys generation it was built for */
    MbSys s;
    int body, tank, axle;
    int wheel[4], carrier[4];      /* body indices; carrier = spindle, or the axle */
    int jball[4], jhinge[4];       /* each wheel's ball joint and hinge to its carrier */
    int steer[2];                  /* fl_steering, fr_steering */
    int steer_side[2];             /* which end of the steering bar is on the body: 0 P, 1 N */
    preal rack_x0[2], rack_g[2];   /* rest x of the bar's body end (body axes) and its gain (spec 9.1) */
    preal bm[3];                   /* the body's CG in car space (minus d, spec 7 point 6) */
    preal o[3];                    /* the whole car's CG aimed at less the body's (the game's car +0x1E30, spec 7) */
    preal plane;                   /* the reference plane, car space y (-GraphicalOffset.y) */
    preal cgh;                     /* CGHeight */
    preal mb_body;                 /* the body's mass (Mass less the other bodies, the tank's 0.5 kg in them) */
    mbreal rel[4][9];              /* each wheel's axes in its carrier's axes (rows), the bend included */
    mbreal rel0[4][9];             /* the same without the bend */
    mbreal hn0[4][3];              /* the carrier side axis of the wheel's hinge, without the bend */
    preal bend_at[4][2];           /* the bend rel was built with (toe, camber) */
    /* ~Hub Damage (HubRule): each wheel's ball joint's point on its carrier as built, and the hub (shift x, y, z in the
       car's axes, toe, camber) the joint and rel were last set with */
    mbreal ball0[4][3];
    preal hub_at[4][5];
    MbLeg leg[4];
    int leg_on[4];
    int spin_axi[4];               /* the wheel's inertia is the same about its two other axes: its spin angle is not needed */
    mbreal tank_at[3];             /* the tank's anchor, body axes from the body's CG */
    preal tank_k, tank_z;          /* FuelTankMotion: rate per kg, critical damping ratio */
    preal wr[4];                   /* tyre radius (Radius) of the static pose */
    /* static pose of each body relative to the body's CG, in the body's axes, and the car space wheel centres */
    mbreal px[MB_BODIES][3], pr[MB_BODIES][9];
    preal wc[4][3];
    preal wload[4];                /* static corner loads W_i (spec 7 point 7) */
    preal dp[4];                   /* static tyre deflection */
    preal base_roll;
    preal inertia[3];              /* the body's residual inertia (spec 2.3) */
    int neg_inertia;
    /* the Car pose as last written (pos, rot, vel, avel) */
    float last[18];
    /* per wheel, from the last evaluation: slip radius r - d/2, contact point, normal, depth */
    preal rs[4];
    /* the ground lattice of each wheel (spec 8.3) */
    preal grid_p[4];
    MbGridPt grid[4][MB_GRID_CACHE];
    MbGridPt corner[4][MB_CORNER_CACHE];
    /* each tyre's ground triangle (the game's wheel + 0x2D4): the first corner's after the corners' probes, the one
       under the contact point after a contact; tried first by the next evaluation's first corner (1 + its number, 0) */
    int wheel_tri[4];
    /* and its material (the force feedback reads it, in the air too, through the vehicle's copy) */
    const TrackTerrain *wheel_ter[4];
    /* port cache of mb_contact: a lattice triangle's normal and its length, with the triangle's cell, half and three
       heights (the triangle itself, its x and z being the cell's times the step): the same three points give these
       to the bit (MbTri) */
    MbTri tri[4][32];
    /* force feedback (spec 9.3, display only; spec_pc_entrees 5.5): rack force; the front tyres' lateral force (along T,
       before the anchor: the game's wheel + 0x16C) of each step in a ring of 4, a quarter of their sum per step; each
       front hub's velocity on the tyre's T and L axes (wheel + 0x174, + 0x17C), for the force's neutral zone. Read by
       phys_ffb, never by the simulation. */
    float rack_force, lat_hist[4];
    int lat_n;
    float ffb_lat[2], ffb_ut[2], ffb_ul[2];
    /* the port's force feedback (phys_ffb_steps): the fore_upper and fore_lower bars of each front carrier, the two
       ends of its steering axis (-1 none); set at the build, read only by the force feedback's detail */
    int kp[2][2];
    /* the game's feelers relative to the body's CG (spec_collisions_joueur 4.1, the placement's reference frame), and
       their d (-B) */
    float pf[FEELER_MAX][3];
    unsigned pf_on;
    float pf_rmax;
    int pf_wing;
    float pf_d[3];
    /* harness: probes of the ground, time in the solver */
    unsigned probes, solves;
} MbCar;
#define FFB_DETAIL (g_ffb_detail || g_pad_detail)

#if defined(PHYS_HARNESS) && defined(MB_PROF)
#define MBPROF_T0 double mbprof_t0_ = harness_us()
#define MBPROF_ADD(k) do { double t_ = harness_us(); g_mbprof[k] += t_ - mbprof_t0_; mbprof_t0_ = t_; } while (0)
#else
#define MBPROF_T0
#define MBPROF_ADD(k)
#endif

/* ---------- the cost of the player's step: the "prof phys:" line (port tool, not in the game) ----------
   A lap timer: each lap adds the time since the previous one to a part of the step, so every boundary costs one read
   of the clock (on the console sceKernelGetProcessTimeWide, 1 us steps, unbiased over thousands of laps; in the
   harness QueryPerformanceCounter). The parts: the call (aids, tank, the body's pose in and out), the commands of a
   step, the evaluation (tyres with their ground contact, the body's ground points and aero heights, the legs, the aero
   with gravity and the other efforts), the transmission, the solver (rows and free accelerations, M^-1 J and assembly,
   factorisation and substitution, reactions), the stages (with the repose and the ratio), after the step (wear,
   temperatures, head) and the collision pass. */
#ifdef PHYS_HARNESS
typedef double PpTime;
#define PP_NOW() harness_us()
#else
typedef uint64_t PpTime;
#define PP_NOW() prof_now()
#endif
enum { PP_CALL, PP_CTL, PP_TYRE, PP_GROUND, PP_LEGS, PP_AERO, PP_DRIVE, PP_ROWS, PP_ASM, PP_FAC, PP_REACT, PP_STAGE, PP_PASS, PP_COLL, PP_N };
/* The player's tyres on two threads (port; physics.h, phys_set_tyre_lanes): the counters of each thread (0 the steps',
   1 the worker's), summed after the four tyres; the rims' spark requests likewise. */
typedef struct TyreLaneCount {
    unsigned tris, trimiss, probes, rim;
    unsigned char pad[48]; /* a cache line each: the two threads never write the same one */
} TyreLaneCount;

/* The A/B of ~Player Tyre Threads -1 (port): the first 8 blocks of 32 calls of a car alternate one thread and two; a
   call's cost is the time of its four tyres at every evaluation with, on two threads, the opening of the workers' cycle,
   its opening again after the AI's tick and its closing; then the faster per call stays. */
#define TAB_BLOCK 32
#define TAB_BLOCKS 8
/* The A/B of ~Player Tyre Threads -1 (tyre_lanes_begin, phys_prof_line). */
typedef struct TyreThreadsTrial {
    int block, n, kept; /* kept: -1 not yet, 0 one thread, 1 two */
    PpTime us[2];
    unsigned evals[2];
} TyreThreadsTrial;
/* The A/B of the multibody solver's forms (ab_start, phys_prof_line). */
typedef struct SolverFormTrial {
    int mode;           /* 0 unrolled, 1 compact, 2 vector */
    int nm, modes[3];   /* the forms in the trial */
    int block, nblocks, in_block; /* block under way (nblocks: decided), trials in it */
    int on;             /* trial running */
    double us[3];       /* time of the steps per form */
    unsigned trials[3];
    int vleft;          /* solves of the check still to make */
    unsigned vchk, vbad;/* solves compared, of which differing */
} SolverFormTrial;

typedef struct Aqua {
    float wet;  /* the wheel's wetness the water in the texture gives (0..1) */
    float c;    /* the share of the load left on the ground */
    float vp;   /* the critical speed, m/s (0: no water over the texture) */
    float drag; /* N per (m/s)^2 */
} Aqua;

/* ---- ~Part Torn Off By The Air, ~Part Hinge Strength, ~Part Loss Changes The Car (port.h; PORTING "Pieces half torn
   off and soft bodies (port choice)", "Panels, hinges and pieces torn off by the air (port choice)") ----
   Not the game's. A piece's halves are those of ~Part Half Torn Off (across its box's longest side, x or z); its low
   half's mounts, its high half's and its crease between them each hold ~Part Hinge Strength times the piece's weight
   (its damage file's mass), less the shares the hits took (a hit's load at the half's middle or at the crease over the
   piece's PartNDetach, as the game measures a piece's load: (1 - d^2 / R^2) J_d). A half that hangs takes the air's
   pressure over its area (its two longest sides, halved: q A, the half flapping across the flow), rearward; that and
   its weight pull at its crease, and with the other half's weight at that half's mounts: past the weaker one's strength
   that one breaks: the crease, and the half tears off as its own object (chunk_go: from where it hangs, turned as it
   hangs, with the car's speed there, no draw of the game's tables); the mounts, and the whole piece goes as the game's
   (part_go). A half dragged off by its friction goes alone too. With ~Part Loss Changes The Car, a wing's half that hangs
   or is gone takes its share of the wing's lift and drag, and the weight of what came off leaves the car. The steps'
   thread only (the damage and the collision passes). */
#define PIECE_AIR_RHO 1.2f /* the air's density, kg/m^3 */

/* physics.c: the physics of the cars. */
extern PhysWeather g_wx;
extern float g_ambient_air;
extern float g_track_temp_off;
extern float g_heat_mult[2];
extern HubRule g_hub;
extern int g_aqua;
extern int g_slick;
extern int g_dry;
extern float g_ai_wline;
extern int g_mb_call;
extern char g_mb_why[96];
void pl_take(Car *c);
void pl_publish_pose(Car *c);
void pl_publish(Car *c);
extern Car g_own;
extern Car *g_cp;
extern int g_generation;
extern unsigned g_rp_draws;
float tab_u(void);
float tab_nu(void);
float tab_u_at(long i);
float tab_normal(void);
extern char g_status[128];
extern int g_loaded;
extern char g_notes[640];
void load_note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern VehDef g_def0;
extern VehDef *g_defs[PHYS_DEF_MAX];
extern int g_def_n;
extern VehDef *D;
float ai_radius_mount(const Car *c, int i);
extern PhysRival *g_rivals;
extern int g_rival_n, g_rival_room, g_react_n;
extern int g_ai_spared;
extern int g_self_id, g_self_fixed;
extern void (*g_contact_hook)(int id, float z_local, int mech);
extern float g_pass_fz;
extern preal g_pass_tin;
void owe_reaction(int id, const float imp[3], const float pt[3]);
void owe_move(int id, const float bm[3]);
int feeler_extents(const Car *c, float lo[3], float hi[3]);
float point_inv_mass(float mass, const float inertia[3], const float rot[9], const float r[3], const float n[3]);
extern int g_dmg_kind;
extern int g_dmg_grid;
extern int g_imp_kind, g_imp_id;
void orthonormalize(float rot[9]);
float ai_torque(const Car *c, float w, float p, float q);
float torque_at(float rpm, float throttle);
float curve_at(int index, float s, float f);
float curve_peak_slip(int index);
float peak_slip(const float p[3], float load_speed);
float load_sensitivity(const float ls[3], float load);
float ai_skill_of(const Car *c);
float ai_load_curve(const float lat[3], const float lon[3], float load);
void camber_effect(const float cp[3], float camber_deg, float *lat, float *lon);
float diff_lock_cap(const Car *c, float overall);
float ai_tyre_rate(const Car *c, int i);
float ai_radius_static(const Car *c, int i);
void coll_place(Car *c);
float fuel_pressure(float litres, float t);
float engine_output(Car *c, float throttle, float omega, float h);
float relief_k(const TrackTerrain *t);
float ground_relief(const TrackTerrain *t, float x, float z);
/* The forces 40 J e the player's car receives (world), summed in double as the game sums them for the force feedback's
   jolt until phys_ffb takes them (spec_pc_entrees 5.4, effect 8): those of its own collision passes and those another
   car's pass gives it (the pass counts the player as A and as B; spec_finitions_pc 5). Nothing in the simulation reads
   them. */
extern double g_ffb_jolt[3];
void jack_forces(const Car *c, const preal cgw[3], preal force[3], preal torque[3]);
void scalars_save(const Car *c, ScalarSave *s);
void scalars_load(Car *c, const ScalarSave *s);
void player_controls(Car *c, const PhysInput *in, const PhysInput *req, preal h, preal throttle, preal brake, int direct,
                     StepCtl *ctl);
#ifdef PHYS_HARNESS
extern long g_integ_trials, g_integ_cuts;
#endif
void request_gear(Car *c, int gear, float brake_in, PhysFxEvents *fx, float first_timer);
void gear_input(Car *c, const PhysInput *in, int shift_mode, float brake_in, PhysFxEvents *fx);
void end_of_call(Car *c, preal dt);
void integrate(const PhysInput *in, preal dt, int passes, int direct_steer);

/* physics_harness.c: the physics harness's view of the car. */
#ifdef PHYS_HARNESS
extern int g_coll_print;
#endif

/* physics_files.c: reading a vehicle's physics files. */
void strip_comment(char *line);
int parse_kv(const char *text, Kv *out, int max, int blank_ends);
int read_kv(const char *path, Kv *out, int max);
const Kv *kv_find(const Kv *kv, int count, const char *sec, const char *key);
float kv_value(const Kv *kv, int count, const char *sec, const char *key, int idx, float fallback);
float hdv_f(const char *sec, const char *key, int idx, float fallback);
double hdv_d(const char *sec, const char *key, double fallback);
preal kv_entry_pr(const Kv *k, int idx);
preal kv_pr(const Kv *kv, int count, const char *sec, const char *key, int idx, preal fallback);
preal hdv_pr(const char *sec, const char *key, int idx, preal fallback);
const char *hdv_s(const char *sec, const char *key);
void load_pm(const char *path);
int has_ci(const char *s, const char *sub);
PhysSetting *add_setting(const char *sec, const char *name, float base, float step, int count, int setting);
void collect_settings(const Kv *kv, int count, const char *sec_override);
preal engine_pr(const char *key, int index, preal fallback);
extern PitValue g_pitv[PIT_VALUES];
extern int g_pitv_n;
extern int g_pit_cmp[4];
int pit_option(const PhysSetting *s);
float set_val(const char *sec, const char *name, float fallback);
preal set_val_pr(const char *sec, const char *name, preal fallback);
preal setting_value_pr(const PhysSetting *s);
#if !PR_FLOAT
double setting_step_pr(const PhysSetting *s);
double setting_base_pl(const PhysSetting *s);
double setting_dstep_pl(const PhysSetting *s);
double steer_lock_pl(const PhysSetting *s, int notch);
#endif
void tyre_rate_set(Wheel *w, preal r);
extern int g_track_plate;
extern int g_track_oval;
extern char g_tire_override[64];
int find_from_hdv(const char *hdv_dir, const char *name, const char *ext, char *path, size_t cap);
char *engine_text(const char *hdv_text, const char *hdv_dir, int plate, int *last_pts_out, int *named_out, int notes);
int engine_points(const Kv *kv, int n, int last_pts, float *rpm, float *back, float *full);
void load_engine(const char *hdv_text, const char *hdv_dir);
void load_gears(const char *path);
const char *compound_unusable(int compound);
extern float g_track_tire_wear, g_track_fuel_mult;
extern float g_ai_tire_wear, g_ai_dry_grip, g_ai_wet_grip;
float slip_curve(const Curve *c, float s, float sp);
preal slip_curve_pl(const Curve *c, preal s, preal sp);
int slick_ground(const TrackTerrain *ter);
void slick_wet(const Tyre *ty, float v, float *lat, float *lon);
void load_tyres(const char *path);

/* physics_assembly.c: building a car from its definition and its setup. */
extern const char *const k_corner_sec[4];
preal leg_damper(const Leg *g, preal v);
preal leg_stops(const Leg *g, preal x, preal v);
void garage_rules(void);
void engine_curve_seg(const float *rpm, const float *back, const float *full, int n, const EngMults *m, float w, int *seg,
                      float *t0_out, float *t1_out);
void engine_curve_pts(const float *rpm, const float *back, const float *full, int n, const EngMults *m, float w, float *t0_out,
                      float *t1_out);
void engine_mults(const Kv *kv, int kn, const float *rpm, const float *full, int count, EngMults *m);
extern float g_ref_mid[2][3];
#if !PR_FLOAT
extern preal g_ref_mid_pl[2][3];
#endif
extern int g_ref_mid_on;
void player_aero_setup(Car *c);
void ai_aero_setup(Car *c);
extern const char *const k_feelers[13];

/* physics_load.c: loading a vehicle. */
void body_aero_set(Car *c);
void load_feelers(void);
void hull_grid_free(HullGrid *g);
int hull_grid_build(HullGrid *g, const float *v, int vn, const int *idx, int tn);
void make_feelers(const SpinFeelShape *s, const float d[3], float f[FEELER_MAX][3], FeelInfo *info);
void feel_note(const SpinFeelShape *s, const FeelInfo *fi, unsigned flags);
extern char g_track_name[96];

/* physics_tyres.c: the player's tyre. */
void tyre_mount(Car *c, int mask);
void tyre_consts(Car *c, int i);
preal tyre_rate_at(const Car *c, int i, preal p);
const Curve *curve_of(int index);
preal load_cubic(const preal co[4], preal fz);
preal peak_at(const preal pk[4], preal f);
double tyre_ratio(const Car *c, int i);
void wet_ratio_set(Car *c);
void tyre_fresh(Car *c, int i);
preal tyre_growth(const Tyre *ty, preal omega);
void tyre_eval(const Car *c, int i, preal sx, preal sy, preal fz, preal v, preal uf, preal gamma, preal mus, preal phi,
               TyreOut *o);
void tyre_idle(Wheel *w);
float wear_grip_at(const Tyre *ty, float wear);
void mech_why(Car *c, int why, float j, const float at[3], int surf);
void tyre_after(Car *c, int i, preal h, preal v3);

/* physics_head.c: the driver's head. */
extern Head g_head;
void mat_tmul_vec(const preal m[9], const preal v[3], preal out[3]);
void head_offset(const Car *c, preal dp[3], preal dr[3], int clamp);
void head_step(const Car *c, preal h);

/* physics_drivetrain.c: the player's engine, brakes and tank. */
void trans_setup(Car *c);
float gear_ratio_c(const Car *c, int gear);
preal pl_idle0(const Car *c);
preal pl_idle1(const Car *c);
preal pl_limit_w(const Car *c);
extern int g_starter_bound;
extern int g_limiter_on;
extern float g_pit_speed;
extern float g_brake_wear_k;
extern char g_phys_msg[64];
extern float g_fail_scale;
extern const PhysInput *g_pass_cmd;
extern int g_aid[AID_COUNT];
extern int g_run[AID_COUNT];
extern int g_call_auto_clutch, g_call_liftblip, g_call_shift_mode;
extern int g_repeat_shifts, g_hold_key, g_push_key, g_auto_reverse;
extern PhysLine g_line;
extern PhysAidCtx g_ctx;
extern int g_stall_missed;
#ifdef PHYS_HARNESS
extern PhysAidProbe g_aprobe;
#endif
void aids_read(int direct);
void aids_pass(int autopit);
preal driven_sum(const Car *c);
preal trans_ratio(const Car *c, int g);
preal trans_q(const Car *c);
int trans_meshed(const Car *c);
void trans_reset(Car *c);
void trans_request(Car *c, int r, int origin);
void launch_step(Car *c, preal pedal, const PhysInput **req, PhysInput *rq);
extern int g_pass_rev;
preal trans_controls(Car *c, const PhysInput *req, preal driver, preal g, preal h, preal pedal_t, preal pedal_b);
preal trans_friction(const Car *c);
preal diff_half(const Trans *t, preal a, preal wl, preal wr, preal tl, preal tr, preal il, preal ir);
void diff_4wd(const Trans *t, preal a, const preal w[4], preal tau[4], const preal ia[4], preal hb, preal out[3]);
#ifdef PHYS_HARNESS
extern long g_trans_count[4];
#endif
void trans_pass(Car *c, preal a, const TransIn *in, TransOut *out);
preal tank_noise(double t);

/* physics_engine_life.c: the engine's life and the failures. */
/* An AI car's failures at its once-a-second update (spec_annexes_physique 2.12), only in the
   green phase and while the car is not in a caution queue (the caller says): the engine timer loses dt (b
   BoostEffects[2] + v_r RamEffects[3]) more (to 1e-7 when that alone empties it); each timer not yet run out loses dt
   and, once under 0, fails, the first reason kept as the car's. A failure the car's state puts off leaves its timer at 0
   (the smallest float for an engine broken by a hit), tried again at each update until it takes; one that took leaves it
   under 0, done.
   - Engine (1): put off while the engine turns under half its rev limit. With no effect yet and u < 0.5 a partial
     failure: the full-throttle part x 0.9, an effect, a new timer 1000 u, 450 (u - 0.3) or 50 (u - 0.4) s by u (at most
     60 s with Failure Rate 3); else it breaks: no full-throttle part, out (mechanical state 2, and the port retires it).
   - Brakes (5): put off under 10 m/s or off the brake pedal; else one axle's brake / 32 (front with n <= 0.6), out.
   - Gearbox (2): put off as the engine; stuck in its gear; has to pit (state 1) if it was sound.
   - Suspension (4): put off under 10 m/s; else a wheel's spring 5 cm longer, out.
   The timers stand still in the caution queue: with the time-scaled Failure Rate of a short race, a caution of a few
   laps would otherwise break most of the field (Jacksonville500, 4 laps of 500, s = 27). */
int failure_rate(void);
void life_effects(float p[3]);
preal misfire_table(double x);
void failure_prep(Car *c);
void engine_life_after(Car *c, preal w, preal h);
void engine_hit(Car *c);
int starter_allowed(const Car *c);
void starter_launch(Car *c, int immediate);
extern int g_pass_autopit;
preal throttle_chain(Car *c, preal g, preal h);
void engine_parts(const Car *c, preal w, preal *t0, preal *d);
preal engine_torque(const Car *c, preal w, preal g);
preal brake_fade(const Wheel *w, preal t);
int brake_disc(Wheel *w, preal power, preal vf, preal amb, preal h);
void tank_apply(Car *c);
preal aid_penalty(const Car *c);
void engine_heat_after(Car *c, preal q, preal w, preal h);
void after_pass(Car *c, preal h, preal fuel0);

/* physics_collision.c: the collision pass. */
float coll_mass(const Car *c);
extern PhysFxEvents g_fx_ev;
extern float g_brake_in, g_throttle_in;
void fx_events_clear(void);
void fx_backfire_post_to(Car *c, PhysFxEvents *fx);
void fx_spark(int place, const float pos[3], const float vel[3], int count, int spread);
void fx_backfire_player(Car *c);
void fx_bottom_sparks(Car *c);
void fx_ai_bottom(Car *c, float front, float rear);
void fx_ai_sides(Car *c);
extern unsigned g_prof_copies, g_prof_aic_n, g_prof_aic_us;
extern PhysAiTrack g_ai_trk;
extern const PhysObjects *g_objects;
extern void (*g_obj_advance)(float t_into_call), (*g_obj_pass)(float t_into_call);
extern int g_self_grid;
void coll_vel40(const Car *c, float v[3]);
void coll_avel40(const Car *c, float w[3]);
void coll_pass(Car *c);

/* physics_aero.c: the player's aero at each evaluation. */
/* Reads a vehicle into the current definition D and builds g_car from it. ai: an AI car (its AIUpgradeClass). */
void draft_setup(void);
void aero_place(Car *c);
void aero_heights(Car *c);
void body_ground(Car *c, const preal cgw[3], preal force[3], preal torque[3]);
extern float g_ai_wake[3];
void aero_forces(Car *c, const preal cgw[3], preal hf, preal hr, preal h4, preal hfw, preal force[3], preal torque[3],
                 AeroOut *out);
void player_aero(Car *c, const preal cgw[3], preal force[3], preal torque[3], AeroOut *out);

/* physics_line_aids.c: the player's driving aids that follow the AIW line. */
extern int g_pass_player;
int line_wp(int i, LineWp *o);
/* The waypoint nearest the car's CG (spec_aides 0), one cache per use (0 Brake and Steering Help, 1 Spin Recovery, 2
   the wheels' wetness), looked for again only once the CG has moved more than 0.1 m (0.25 m for the wetness,
   spec_annexes_physique 6.5). -1 without a line. On the PC the game's tests of caches 0 and 1: the squared distance in
   its orders against the double 0.1 x 0.1 (0.010000000000000002); g_near_new says whether the call looked for it again
   (the line point below reads the CG's float then). */
#if !PR_FLOAT
extern int g_near_new;
#endif
int line_near(Car *c, int slot);
/* The neighbour of the nearest waypoint w0 for a value interpolated on the line at x (spec_aides 0): with
   p = (E - x).dir, the previous one at p / its length when p >= 0, else the next one at -p / the length of w0; f is
   held to [0, 1]. The Vita's; the PC's is line_pt's, below. */
#if !PR_FLOAT
extern int g_line_cg_f;
#endif
extern int g_stall_b_ok;
preal steer_help(Car *c, int level, int use_pull, preal pull);
void brake_help(Car *c, int level, preal *T, preal *B);
preal spin_recovery(Car *c, int autopit, preal *T, preal *B);
int autopit_drive(Car *c, preal *T, preal *B, preal *pull);
preal stability_k(const Car *c, int level);

/* physics_ffb.c: the port's force feedback. */
extern int g_ffb_detail;
extern int g_pad_detail;
extern PhysFfbWheel g_ffbw[2];
extern float g_pad_sx[2], g_pad_sy[2], g_pad_sp[2], g_pad_pull[2];
double ffb_triple(const double a[3], const double b[3], const double u[3]);
void ffb_point(const MbBody *b, const mbreal local[3], double out[3]);
int ffb_axis(const MbCar *m, int i, double U[3], double u[3]);
void ffb_tyre_detail(const Car *c, int i, const preal P[3], const preal L[3], const preal n[3], const preal C[3], const preal f[3],
                     const preal rt[3], preal fx, preal fy, preal fz, preal t, preal d, preal r, preal fmax, preal g, preal v,
                     const preal pv[3], const preal vC[3], const preal ax[3], const preal om[3], preal rs, preal den, preal gamma,
                     preal mus, const preal *an, preal ms);
void ffb_bar_detail(void);
void ffb_applied_detail(void);
void ffb_push(const Car *c);
void pad_push(const Car *c);
#if defined(PHYS_HARNESS) && defined(MB_PROF)
extern double g_mbprof[6];
#endif

/* physics_prof.c: the cost of the player's step. */
extern unsigned g_pp_laps, g_pp_steps, g_pp_trials, g_pp_cuts, g_pp_calls, g_pp_tris, g_pp_trimiss;
extern unsigned g_pp_cut_by[4];
extern int g_pp_low;
extern TyreLaneCount g_tlc[2];
extern PhysTyreLanes g_tl_fn;
extern int g_tl_set, g_tl_mode, g_tl_open, g_tl_ab;
extern TyreThreadsTrial g_tab;
void pp_mark(void);
void pp_lap(int part);
extern SolverFormTrial g_ab;
void ab_start(MbSys *s);
void player_solve(MbSys *s);
void ab_account(MbSys *s, PpTime dt, int trials);

/* physics_mb_setup.c: the player's multibody model built from the PM and the car. */
/* The player's multibody model (spec_multicorps), defined with the player's step. */
int mb_setup(Car *c);
int mb_player(const Car *c);
void m3_rotvec(const double v[3], double m[9]);

/* physics_multibody.c: the player's multibody model in motion. */
void mb_place(Car *c);
void mb_place_track(Car *c, float gy);
void mb_halt(Car *c);
void mb_sync_out(Car *c);
void mb_wheel_speeds(const Car *c, int i, preal *vf, preal *v3);
void mb_wheels(const Car *c, float steer[4], float offset[4][3]);
void mb_body_cg(Car *c);
void mb_body_cg_of(const Car *c, float cg[3]);
preal mb_body_mass_of(const Car *c);
void mb_whole_cg(const Car *c, float l[3]);
preal mb_whole_cg_z(const Car *c);
void car_accel_end(Car *c, preal dt, const float v0[3]);
void mb_call(Car *c, int begin);
void mb_sync_in(Car *c);
void tab_reset(void); /* the A/B of the tyres on two threads (phys_set_tyre_lanes) */
/* A wheel of the 40 Hz state (spec_contact 17.3, the wheel's point and radius read): the hub, car space from the
   origin, whose height follows the player's suspension at every step (the wheel body's centre, the game's copy of the
   full model) and stays where the preparation put it for an AI car; the radius the tyre's effective one (mounted, and
   eased at each AI call). */
void wheel40(const Car *c, int i, float hub[3]);
void mb_step(Car *c, const PhysInput *in, const PhysInput *req, preal h0, preal throttle, preal brake, int direct);
extern MbCar g_mb;
/* The models of the AI cars on the player's model (physics_ai_full.c makes and frees them): by mb_id less 2. */
extern MbCar **g_mb_models;
extern int g_mb_made, g_mb_freed; /* the journal's line: as many freed as made at a session's end */
extern int g_mb_room;              /* the slots of g_mb_models */
extern unsigned short *g_mb_gen;   /* each slot's generation (the id's high bits) */
MbCar *mb_of(const Car *c);
int mb_on(const Car *c);
/* physics_ai_full.c: the AI cars on the player's model (docs/AI_PLAYER_PHYSICS.md). */
int full_passes(float dt);
void ai_full_prepare(Car *c, float u, float nu);
void full_move(Car *c, const PhysInput *in, float dt, float v0[3]);
void full_call_end(Car *c, float dt, const float v0[3]);
void ai_torque_now(Car *c, float omega);
void full_keep(void);
void full_restore(void);
extern float g_full_v0[3];
extern PhysStepHook g_step_hook;
/* The force feedback's and the pad's detail of a step: the human's car only (an AI car's model would feed them). */
#define FFB_CAR(c) (FFB_DETAIL && (c)->mb_id == 1)
void mbr3(const mbreal a[3], float o[3]);
void mb_repose(Car *c);
void aqua_eval(const Car *c, int i, float y, float v, Aqua *o);
float aqua_ai_wet(const Tyre *ty, float w);
float ai_wet_ratio(const Tyre *ty, float from, float to);
float slick_ai_ratio(const Tyre *ty, float w, float v);
preal ground_grip(const TrackTerrain *ter, preal w);
preal wet_lookup(const float *lat, preal d);
void wheel_wetness(Car *c);
void tyre_lanes_begin(void);
void tyre_lanes_again(void);
void tyre_lanes_end(void);
int kin_carrier(const Car *c, int carrier, const int *wheels, const double *dy, int nw, double len_out[4], double axis_out[4][3], double q_out[6]);
int driven_grip_at_least(const Car *c, float thresh);

/* physics_damage.c: the damage of a car. */
/* ~Hub Damage (port choice): a moved hub's torque against its wheel's spin, defined with the damage. */
float hub_drag(const Car *c, int i);
/* ~Part Half Torn Off (port choice): the hanging pieces' ends at a collision pass, defined with the damage. */
void semi_drag(Car *c, const float p[3], const float v[3], const float w[3]);
float wing_keep(const Damage *d, int e);
void impact_damage(Car *c, float j, const float local[3], const float dir[3], int surface, int report);
/* The segments from st (one start for all) to the ends fe[] against a rival's collision hull (spec_contact 16.2): in its
   model's frame, one-sided, the cut kept for a segment the game's, the last triangle in the hull's order (meshes in
   order, each one's triangles in order) that it cuts. The port walks the grid cells the segment crosses, each cell's
   triangles from the last, and keeps the highest cut: the same triangle as testing them all in order. Fills the hit
   point and the face's normal (world) of each segment cut and returns their mask. */
const float *dent_hull_of(int grid, const VehDef *hd, const HullGrid **g);
void ai_aero_hit(Car *c, float a, float j, const float local[3], int surface);
extern float g_dent_clock;
void dent_car(const Car *c, int type, const float local[3], const float vec[3]);
void hub_mend(Car *c);
void piece_half(const Damage *d, int i, int half, float at[3], float *len, float *area);

/* physics_service.c: what the rest of the game asks of the car and sets on it. */
int compound_category(const char *name);

/* physics_ai.c: the AI cars' physics. */
float ai_wheel_rate(const Car *c, int i);
void ai_bars(const Car *c, float out[2]);
float ai_se_mean(const Car *c);

/* physics_state.c: the cars' states. */
/* Defined further down: AI skill on the tyre grip, PLR AI Tire Model. */
extern float g_pace_skill;
extern float g_ai_tire_model;
int ffb_surface(const Car *c, int i);
float drive_force(int gear, float v, float *rpm_out);
float curve_unit(int index, float peak_slip_now);
/* The full model's figures, frozen while the AI drives (page 5 of the HUD and the LCD read them, spec 10.4). */
void probe_car(const Car *c, PhysProbe *out);

/* physics_ai_caps.c: the AI's capacities. */
/* The part of the pass's tick before a line (from the scoring's crossing; spec_collisions_joueur 26, spec_multicorps
   30): the scoring takes the crossing at the vehicle's step instant less that part. The line's first cut
   (track_trigger_cuts: its segment and its triangle's plane n.x = d, d the float of n.c at the cut point c), and two
   points of the car as this pass has it, before its answers move it: the end x of that segment (the feeler's end) and
   the car's reference point R (on the CG's axis at the body's front, at the front tyres' contact level, ref_q). For
   each, its distance beyond the plane over its speed towards it, (n.x - d) / n.(v + w x r), r from the CG, 0 when that
   speed is 0: the time since it crossed at its speed of this pass; the segment's stored as a float, R's kept. The part
   is the larger, 0 when it is negative, the float 0.025 (the tick) at most. */
void ref_q(const Car *c, float front_z, float q[3]);
/* A car made an AI copy (the first part of phys_ai_launch, without its draws): the AI tyre, the steering at once to
   the full lock of SteerLockRange, none of the player's aids, the AI suspension as the car is prepared. */
float ai_upshift_rpm(void);

/* other */
/* ---------- the cost of the player's step: the "prof phys:" line (port tool, not in the game) ----------
   A lap timer: each lap adds the time since the previous one to a part of the step, so every boundary costs one read
   of the clock (on the console sceKernelGetProcessTimeWide, 1 us steps, unbiased over thousands of laps; in the
   harness QueryPerformanceCounter). The parts: the call (aids, tank, the body's pose in and out), the commands of a
   step, the evaluation (tyres with their ground contact, the body's ground points and aero heights, the legs, the aero
   with gravity and the other efforts), the transmission, the solver (rows and free accelerations, M^-1 J and assembly,
   factorisation and substitution, reactions), the stages (with the repose and the ratio), after the step (wear,
   temperatures, head) and the collision pass. */
#ifdef PHYS_HARNESS
double harness_us(void);
#endif
