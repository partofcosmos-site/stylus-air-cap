// =============================================================================
// spen_phantom_assembly.scad
// S-Pen Phantom Complete Parametric Assembly (Cutaway & Exploded Modes)
// Renders:
//   - Stock Samsung Galaxy Tab S9 FE+ S Pen (EJ-PX510) mock body (Z = 0..145 mm)
//   - PA12 Slip-On Tailcap (Z = 121..179 mm)
//   - PA12 RF-Transparent Rear Dome Endcap (Z = 179..182.4 mm)
//   - 4-Layer 8.0 x 30.0 x 0.8 mm JLC04081H-7628 PCB (Z = 146.2..176.2 mm)
//   - Pulse W3008 Chip Antenna + Translucent Red 4.00 x 4.25 mm 4-Layer Keepout
//   - 401015 / LP400718 1S LiPo Cell
//   - MLT-5020 4 kHz Piezo Buzzer
//   - 4-Pin Magnetic Pogo Dock Landing Pads (Z = 152.0..162.5 mm)
// =============================================================================

use <spen_phantom_tailcap.scad>
use <spen_phantom_endcap.scad>

$fn = 64;

// Visualization toggles
CUTAWAY  = true;
EXPLODED = false;

// Exploded axial offsets (mm)
EXP_PEN    = EXPLODED ? -18.0 : 0.0;
EXP_PCB    = EXPLODED ? 16.0  : 0.0;
EXP_ENDCAP = EXPLODED ? 34.0  : 0.0;

// -----------------------------------------------------------------------------
// Mock EJ-PX510 Passive Wacom EMR S Pen Body (Z = 0..145.0 mm)
// -----------------------------------------------------------------------------
module ej_px510_mock() {
    // Tapered tip (Z = 0..19 mm, houses Wacom EMR ferrite core at Z = 4..19 mm)
    color([0.18, 0.18, 0.20]) {
        cylinder(d1 = 1.6, d2 = 8.20, h = 19.0);
        // D-flat main barrel (Z = 19..145 mm)
        translate([0, 0, 19.0])
            linear_extrude(height = 126.0)
                intersection() {
                    circle(d = 8.20);
                    translate([-5, -3.60]) square([10, 8.20]);
                }
    }
    // Wacom EMR ferrite core indicator (Z = 4..19 mm, translucent amber)
    %color([0.85, 0.55, 0.10, 0.45])
        translate([0, 0, 4.0])
            cylinder(d = 3.8, h = 15.0);
}

// -----------------------------------------------------------------------------
// 4-Layer PCB (8.0 x 30.0 x 0.8 mm) + Key Components
// -----------------------------------------------------------------------------
module spen_phantom_pcb_assembly() {
    pcb_w = 8.0;
    pcb_l = 30.0;
    pcb_t = 0.80;
    pcb_y = -0.80;
    pcb_z0 = 146.2; // Ends at Z = 176.2 mm (2.8 mm rear air gap to endcap)

    // 4-layer FR-4 PCB (dark matte black solder mask)
    color([0.12, 0.16, 0.14])
        translate([-pcb_w / 2, pcb_y - pcb_t / 2, pcb_z0])
            cube([pcb_w, pcb_t, pcb_l]);

    // nRF54L15-QFAA-R SoC (6.0 x 6.0 x 0.85 mm QFN-48)
    color([0.22, 0.22, 0.24])
        translate([-3.0, pcb_y + pcb_t / 2, pcb_z0 + 14.5])
            cube([6.0, 0.85, 6.0]);

    // LSM6DSV16XTR 6-Axis IMU (2.5 x 3.0 x 0.83 mm)
    color([0.28, 0.28, 0.30])
        translate([-1.25, pcb_y + pcb_t / 2, pcb_z0 + 10.0])
            cube([2.5, 0.83, 3.0]);

    // Pulse W3008 Ceramic Chip Antenna (3.2 x 1.6 x 1.1 mm) at rear tail end
    color([0.92, 0.90, 0.86])
        translate([-1.6, pcb_y + pcb_t / 2, pcb_z0 + pcb_l - 2.6])
            cube([3.2, 1.1, 1.6]);

    // Translucent Red 4-Layer Keepout Box (4.00 x 4.25 mm, Z = 172.0..176.25 mm)
    %color([0.92, 0.15, 0.10, 0.38])
        translate([-2.0, pcb_y - 1.2, 172.0])
            cube([4.00, 3.2, 4.25]);

    // 401015 / LP400718 1S LiPo Cell stacked above front electronics bay
    // (4.0 mm thick x 7.0 mm wide x 15.0 mm long, Z = 146.8..161.8 mm)
    color([0.75, 0.77, 0.80])
        translate([-3.5, pcb_y + pcb_t / 2 + 1.0, pcb_z0 + 0.6])
            cube([7.0, 3.6, 15.0]);

    // MLT-5020 4 kHz SMD Piezo Buzzer (5.0 x 5.0 x 2.0 mm, Z = 164.0..169.0 mm)
    color([0.16, 0.16, 0.18])
        translate([-2.5, pcb_y + pcb_t / 2 + 0.9, 164.0])
            cube([5.0, 2.0, 5.0]);

    // 4-Pin Magnetic Pogo Dock Landing Pads on B.Cu (-Y face, Z = 152.0..162.5 mm)
    color([0.85, 0.68, 0.20]) {
        for (i = [0 : 3]) {
            translate([0, pcb_y - pcb_t / 2 - 0.15, 153.5 + i * 2.54])
                rotate([90, 0, 0])
                    cylinder(d = 1.6, h = 0.20);
        }
    }
    // 2x N35 Neodymium alignment magnets (2.0 mm dia x 1.0 mm) flanking pogo pads
    color([0.65, 0.68, 0.72]) {
        for (mz = [151.6, 162.9]) {
            translate([0, pcb_y - pcb_t / 2 - 0.9, mz])
                rotate([90, 0, 0])
                    cylinder(d = 2.0, h = 1.0);
        }
    }
}

// -----------------------------------------------------------------------------
// Top-Level Assembly Composition
// -----------------------------------------------------------------------------
module full_assembly() {
    // Stock EJ-PX510 S Pen
    translate([0, 0, EXP_PEN])
        ej_px510_mock();

    // PA12 Tailcap (with optional longitudinal cutaway along X > 0)
    color([0.94, 0.93, 0.90, 0.92]) {
        if (CUTAWAY) {
            difference() {
                spen_phantom_tailcap();
                translate([0, -20, 115]) cube([20, 40, 80]);
            }
        } else {
            spen_phantom_tailcap();
        }
    }

    // PA12 RF-Transparent Dome Endcap
    color([0.92, 0.35, 0.05, 0.92]) {
        translate([0, 0, EXP_ENDCAP]) {
            if (CUTAWAY) {
                difference() {
                    spen_phantom_endcap();
                    translate([0, -20, 170]) cube([20, 40, 30]);
                }
            } else {
                spen_phantom_endcap();
            }
        }
    }

    // Internal PCB, Antenna, LiPo, Buzzer, and Pogo Pads
    translate([0, 0, EXP_PCB])
        spen_phantom_pcb_assembly();
}

full_assembly();
