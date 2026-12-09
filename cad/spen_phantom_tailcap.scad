// =============================================================================
// spen_phantom_tailcap.scad
// S-Pen Phantom (EJ-PX510) Parametric PA12 Slip-On Rear Tailcap
// Coordinate System:
//   Z = 121.0 mm : Front rim of EJ-PX510 overlap sleeve (24.0 mm overlap)
//   Z = 145.0 mm : Front face of 1.0 mm internal bulkhead
//   Z = 146.0 mm : Rear face of bulkhead / start of electronics bay (33.0 mm)
//   Z = 152.0..162.5 mm : Flush flat-side 4-pad magnetic pogo cutout
//   Z = 176.2 mm : Rear end of 8.0 x 30.0 x 0.8 mm PCB (Pulse W3008 tip)
//   Z = 179.0 mm : Rear rim of tailcap (2.8 mm antenna air gap behind PCB)
//   +Y = Curved spine, -Y = Flat magnetic dock side (aligned to EJ-PX510 flat)
// =============================================================================

$fn = 64;

// Outer rounded-stadium dimensions
OUTER_W        = 10.0;   // X width (mm)
OUTER_H        = 9.5;    // Y height (mm)
OUTER_R        = 3.2;    // Corner radius (mm)
WALL_T         = 0.85;   // Structural wall thickness (mm)

// Axial stations (global pen Z coordinates in mm)
Z_SLEEVE_START = 121.0;  // 24.0 mm overlap over stock EJ-PX510 rear shaft
SLEEVE_LEN     = 24.0;
Z_BULKHEAD_0   = Z_SLEEVE_START + SLEEVE_LEN; // 145.0 mm
BULKHEAD_T     = 1.0;
Z_BAY_START    = Z_BULKHEAD_0 + BULKHEAD_T;   // 146.0 mm
BAY_LEN        = 33.0;                         // Z = 146.0..179.0 mm
Z_TAIL_END     = Z_BAY_START + BAY_LEN;       // 179.0 mm

// EJ-PX510 D-flat sleeve bore + 0.30 mm silicone/TPU liner recess
PEN_OD         = 8.20;   // Nominal EJ-PX510 cylindrical OD
PEN_FLAT_DEPTH = 7.70;   // Flat-to-back dimension (0.50 mm chord flat on -Y)
LINER_T        = 0.30;   // Internal friction liner recess thickness
COLLET_SLOTS   = 3;      // 3-finger split-collet relief slots
COLLET_SLOT_W  = 0.90;
COLLET_SLOT_L  = 18.0;

// Internal electronics bay & PCB slide rails
BAY_W          = 8.30;   // X inner width (8.0 mm PCB + 0.30 mm clearance)
BAY_H          = 7.80;   // Y inner height
PCB_SLOT_H     = 0.85;   // 0.80 mm PCB + 0.05 mm slip fit
PCB_RAIL_DEPTH = 0.55;   // Rail ledge width on each side
PCB_Z_CENTER_Y = -0.80;  // PCB Y center inside bay (leaves top space for 401015 LiPo)

// Flush flat-side 4-pad magnetic pogo cutout (-Y face)
POGO_Z_START   = 152.0;
POGO_Z_END     = 162.5;
POGO_CUT_W     = 4.60;

// Acoustic buzzer vents (+Y spine above MLT-5020)
BUZZER_VENT_D  = 1.10;
BUZZER_VENT_Z  = 166.5;
BUZZER_VENT_DX = 1.90;

// Living-hinge tactile button over GT-TC024C (+Y spine)
BTN_Z_CENTER   = 156.0;
BTN_LEN        = 8.0;
BTN_W          = 3.0;
BTN_HINGE_T    = 0.55;
BTN_SLOT_W     = 0.45;

// RGB status LED pinhole (+Y spine over XL-1615RGBC-RF)
LED_PINHOLE_D  = 1.00;
LED_PINHOLE_Z  = 162.2;

// Rear snap-fit lip for PA12 dome endcap
SNAP_LIP_LEN   = 2.20;
SNAP_GROOVE_Z  = Z_TAIL_END - 1.20;
SNAP_GROOVE_D  = 0.35;
SNAP_GROOVE_H  = 0.65;

// -----------------------------------------------------------------------------
// 2D Profiles
// -----------------------------------------------------------------------------
module rounded_stadium_2d(w, h, r) {
    rc = min(r, min(w / 2 - 0.01, h / 2 - 0.01));
    hull() {
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * (w / 2 - rc), sy * (h / 2 - rc)])
                circle(r = rc);
        }
    }
}

module d_flat_bore_2d(od, flat_to_back, liner_add = 0.0) {
    r = od / 2 + liner_add;
    flat_y = -(flat_to_back - od / 2) - liner_add;
    intersection() {
        circle(r = r);
        translate([-r - 1, flat_y])
            square([2 * (r + 1), r - flat_y + 1]);
    }
}

// -----------------------------------------------------------------------------
// Tailcap Solid Body
// -----------------------------------------------------------------------------
module spen_phantom_tailcap() {
    difference() {
        union() {
            // 1. Main outer rounded-stadium shell (Z = 121.0..179.0 mm)
            translate([0, 0, Z_SLEEVE_START])
                linear_extrude(height = Z_TAIL_END - Z_SLEEVE_START)
                    rounded_stadium_2d(OUTER_W, OUTER_H, OUTER_R);

            // 2. Subtle tactile nub on living-hinge button pad
            translate([0, OUTER_H / 2 - 0.05, BTN_Z_CENTER])
                rotate([90, 0, 0])
                    linear_extrude(height = 0.35)
                        rounded_stadium_2d(BTN_W - 0.8, BTN_LEN - 2.4, 0.8);
        }

        // A. EJ-PX510 D-flat sleeve bore with 0.30 mm liner recess
        translate([0, 0, Z_SLEEVE_START - 0.2])
            linear_extrude(height = SLEEVE_LEN + 0.25)
                d_flat_bore_2d(PEN_OD, PEN_FLAT_DEPTH, LINER_T);

        // B. 3-finger split-collet axial relief slots (0 deg, +120 deg, -120 deg on curved side)
        for (ang = [90, 210, 330]) {
            translate([0, 0, Z_SLEEVE_START - 0.2])
                rotate([0, 0, ang])
                    translate([0, -COLLET_SLOT_W / 2, 0])
                        cube([OUTER_W, COLLET_SLOT_W, COLLET_SLOT_L + 0.2]);
        }

        // C. Electronics bay cavity (8.30 x 7.80 x 33.0 mm)
        translate([0, 0, Z_BAY_START])
            linear_extrude(height = BAY_LEN + 0.5)
                rounded_stadium_2d(BAY_W, BAY_H, OUTER_R - WALL_T);

        // D. Flush flat-side 4-pad magnetic pogo dock cutout (-Y face, z = 152.0..162.5 mm)
        translate([-POGO_CUT_W / 2, -OUTER_H / 2 - 0.5, POGO_Z_START])
            cube([POGO_CUT_W, WALL_T + 1.2, POGO_Z_END - POGO_Z_START]);

        // E. 3x 1.10 mm acoustic vents over MLT-5020 4 kHz piezo buzzer (+Y face)
        for (dx = [-BUZZER_VENT_DX, 0, BUZZER_VENT_DX]) {
            translate([dx, OUTER_H / 2 - WALL_T - 0.5, BUZZER_VENT_Z])
                rotate([-90, 0, 0])
                    cylinder(d = BUZZER_VENT_D, h = WALL_T + 1.2);
        }

        // F. Living-hinge U-slot cutout (8.0 x 3.0 mm pad, 0.55 mm thinned hinge root)
        // Left & right longitudinal slits
        for (sx = [-1, 1]) {
            translate([
                sx * (BTN_W / 2 + BTN_SLOT_W / 2) - BTN_SLOT_W / 2,
                OUTER_H / 2 - WALL_T - 0.4,
                BTN_Z_CENTER - BTN_LEN / 2
            ])
                cube([BTN_SLOT_W, WALL_T + 1.0, BTN_LEN]);
        }
        // Front free-end cross slit (hinge stays attached at rear +Z end)
        translate([
            -BTN_W / 2 - BTN_SLOT_W,
            OUTER_H / 2 - WALL_T - 0.4,
            BTN_Z_CENTER - BTN_LEN / 2
        ])
            cube([BTN_W + 2 * BTN_SLOT_W, WALL_T + 1.0, BTN_SLOT_W]);

        // Inner thinning pocket under hinge root to achieve 0.55 mm flex wall
        translate([
            -BTN_W / 2,
            OUTER_H / 2 - WALL_T - 0.2,
            BTN_Z_CENTER + BTN_LEN / 2 - 2.0
        ])
            cube([BTN_W, (WALL_T - BTN_HINGE_T) + 0.2, 2.2]);

        // G. 1.0 mm RGB status LED pinhole (+Y face)
        translate([0, OUTER_H / 2 - WALL_T - 0.5, LED_PINHOLE_Z])
            rotate([-90, 0, 0])
                cylinder(d = LED_PINHOLE_D, h = WALL_T + 1.2);

        // H. Internal rear snap-fit detent groove for PA12 dome endcap
        translate([0, 0, SNAP_GROOVE_Z - SNAP_GROOVE_H / 2])
            linear_extrude(height = SNAP_GROOVE_H)
                rounded_stadium_2d(
                    BAY_W + 2 * SNAP_GROOVE_D,
                    BAY_H + 2 * SNAP_GROOVE_D,
                    OUTER_R - WALL_T + SNAP_GROOVE_D
                );
    }

    // Internal PCB guide rails (0.85 mm vertical slot for 0.80 mm 4-layer PCB)
    // Stopped at Z = 171.8 mm so antenna keepout region stays fully clear
    rail_len = 171.8 - Z_BAY_START;
    for (sx = [-1, 1]) {
        // Lower support ledge
        translate([
            sx > 0 ? (BAY_W / 2 - PCB_RAIL_DEPTH) : (-BAY_W / 2),
            PCB_Z_CENTER_Y - PCB_SLOT_H / 2 - 0.55,
            Z_BAY_START
        ])
            cube([PCB_RAIL_DEPTH, 0.55, rail_len]);

        // Upper retention ledge
        translate([
            sx > 0 ? (BAY_W / 2 - PCB_RAIL_DEPTH) : (-BAY_W / 2),
            PCB_Z_CENTER_Y + PCB_SLOT_H / 2,
            Z_BAY_START
        ])
            cube([PCB_RAIL_DEPTH, 0.55, rail_len]);
    }
}

// Standalone render
spen_phantom_tailcap();
