// =============================================================================
// spen_phantom_endcap.scad
// S-Pen Phantom RF-Transparent PA12 Rear Dome Endcap
// Maintains 2.8 mm rear air gap (Z = 176.2..179.0 mm) behind Pulse W3008 chip
// antenna with snap-fit detent ring mating to spen_phantom_tailcap.scad.
// =============================================================================

$fn = 64;

// Shared stadium dimensions (must match spen_phantom_tailcap.scad)
OUTER_W        = 10.0;
OUTER_H        = 9.5;
OUTER_R        = 3.2;
WALL_T         = 0.85;

BAY_W          = 8.30;
BAY_H          = 7.80;
BAY_R          = OUTER_R - WALL_T; // 2.35 mm

// Axial geometry
Z_PCB_END      = 176.2;
Z_TAIL_END     = 179.0;  // 2.8 mm rear antenna air gap (Z = 176.2..179.0 mm)
PLUG_DEPTH     = 2.10;   // Internal insertion plug (stops at Z = 176.9 mm, >0.7 mm clear of PCB)
PLUG_CLEARANCE = 0.12;   // Per-side SLS PA12 slip tolerance
PLUG_WALL      = 0.70;   // Hollow RF-transparent plug wall

// Snap-fit detent bead mating with tailcap groove at Z = 177.8 mm
DETENT_Z_OFF   = 1.20;   // Distance forward from Z_TAIL_END
DETENT_PROTR   = 0.30;
DETENT_H       = 0.55;

// Rear dome profile
DOME_LEN       = 3.40;   // Smooth hemispherical-stadium rear dome (Z = 179.0..182.4 mm)
DOME_WALL      = 0.85;

module rounded_stadium_2d(w, h, r) {
    rc = min(r, min(w / 2 - 0.01, h / 2 - 0.01));
    hull() {
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * (w / 2 - rc), sy * (h / 2 - rc)])
                circle(r = rc);
        }
    }
}

module stadium_dome_solid(w, h, r, len) {
    // Stepped smooth hull loft from stadium base to rounded tip
    steps = 12;
    for (i = [0 : steps - 1]) {
        t0 = i / steps;
        t1 = (i + 1) / steps;
        s0 = sqrt(max(0.02, 1.0 - t0 * t0));
        s1 = sqrt(max(0.02, 1.0 - t1 * t1));
        hull() {
            translate([0, 0, t0 * len])
                linear_extrude(height = 0.02)
                    rounded_stadium_2d(max(1.2, w * s0), max(1.2, h * s0), max(0.4, r * s0));
            translate([0, 0, t1 * len])
                linear_extrude(height = 0.02)
                    rounded_stadium_2d(max(1.2, w * s1), max(1.2, h * s1), max(0.4, r * s1));
        }
    }
}

module spen_phantom_endcap() {
    plug_w = BAY_W - 2 * PLUG_CLEARANCE;
    plug_h = BAY_H - 2 * PLUG_CLEARANCE;
    plug_r = max(0.5, BAY_R - PLUG_CLEARANCE);

    translate([0, 0, Z_TAIL_END]) {
        difference() {
            union() {
                // 1. Exterior RF-transparent PA12 dome (Z = 179.0..182.4 mm)
                stadium_dome_solid(OUTER_W, OUTER_H, OUTER_R, DOME_LEN);

                // 2. Insertion plug extending forward into tailcap (Z = 176.9..179.0 mm)
                translate([0, 0, -PLUG_DEPTH])
                    linear_extrude(height = PLUG_DEPTH + 0.2)
                        rounded_stadium_2d(plug_w, plug_h, plug_r);

                // 3. Snap-fit detent ring engaging tailcap groove at Z = 177.8 mm
                translate([0, 0, -DETENT_Z_OFF - DETENT_H / 2])
                    linear_extrude(height = DETENT_H)
                        rounded_stadium_2d(
                            plug_w + 2 * DETENT_PROTR,
                            plug_h + 2 * DETENT_PROTR,
                            plug_r + DETENT_PROTR
                        );
            }

            // Hollow interior cavity for uniform 0.85 mm PA12 wall & maximum RF air volume
            translate([0, 0, -PLUG_DEPTH - 0.2])
                linear_extrude(height = PLUG_DEPTH + 0.4)
                    rounded_stadium_2d(
                        plug_w - 2 * PLUG_WALL,
                        plug_h - 2 * PLUG_WALL,
                        max(0.4, plug_r - PLUG_WALL)
                    );

            translate([0, 0, -0.1])
                stadium_dome_solid(
                    OUTER_W - 2 * DOME_WALL,
                    OUTER_H - 2 * DOME_WALL,
                    max(0.5, OUTER_R - DOME_WALL),
                    DOME_LEN - DOME_WALL
                );

            // 4 relief notches on plug skirt for crisp elastic snap-fit assembly
            for (ang = [45, 135, 225, 315]) {
                rotate([0, 0, ang])
                    translate([0, -0.35, -PLUG_DEPTH - 0.1])
                        cube([OUTER_W, 0.70, PLUG_DEPTH - 0.35]);
            }
        }
    }
}

// Standalone render
spen_phantom_endcap();
