#!/usr/bin/env python3
"""S-Pen Phantom — 12 mAh LiPo Power Budget & Runtime Simulator.

Zero-dependency Python 3 model for the nRF54L15 + LSM6DSV16X + 3-set BLE
architecture (Connectable HOGP/GATT + Apple Find My + Google FHN).

SPDX-License-Identifier: Apache-2.0
"""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass


@dataclass(frozen=True)
class PowerProfile:
    name: str
    battery_mah: float = 12.0
    usable_fraction: float = 0.88  # 4.20 V -> 3.35 V cutoff
    # Baseline currents (uA)
    nrf54l15_syson_idle_ua: float = 1.9
    lsm6dsv16x_asc_idle_ua: float = 10.5
    lsm6dsv16x_120hz_ua: float = 650.0
    ble_findmy_2s_ua: float = 7.5
    ble_fhn_2s_ua: float = 7.5
    ble_hid_adv_500ms_ua: float = 24.0
    ble_hid_conn_30ms_ua: float = 48.0
    saadc_60s_avg_ua: float = 0.12  # 300 us settle + 4x burst every 60 s
    piezo_25pct_ma: float = 4.2     # 4 kHz @ 25% duty cap
    rgb_led_ma: float = 1.5
    # Duty / usage assumptions
    active_air_actions_min_per_day: float = 15.0
    connected_hours_per_day: float = 2.0
    find_pen_ring_sec_per_day: float = 5.0
    findmy_enabled: bool = True
    fhn_enabled: bool = True


def simulate(p: PowerProfile) -> dict:
    usable_uah = p.battery_mah * 1000.0 * p.usable_fraction

    # Time-weighted average currents (uA)
    frac_active_imu = p.active_air_actions_min_per_day / (24.0 * 60.0)
    frac_connected = p.connected_hours_per_day / 24.0
    frac_ring = p.find_pen_ring_sec_per_day / 86400.0

    imu_avg_ua = (
        (1.0 - frac_active_imu) * p.lsm6dsv16x_asc_idle_ua
        + frac_active_imu * p.lsm6dsv16x_120hz_ua
    )
    ble_hid_avg_ua = (
        frac_connected * p.ble_hid_conn_30ms_ua
        + (1.0 - frac_connected) * p.ble_hid_adv_500ms_ua
    )
    beacon_avg_ua = (
        (p.ble_findmy_2s_ua if p.findmy_enabled else 0.0)
        + (p.ble_fhn_2s_ua if p.fhn_enabled else 0.0)
    )
    ring_avg_ua = frac_ring * (p.piezo_25pct_ma + p.rgb_led_ma) * 1000.0

    total_avg_ua = (
        p.nrf54l15_syson_idle_ua
        + imu_avg_ua
        + ble_hid_avg_ua
        + beacon_avg_ua
        + p.saadc_60s_avg_ua
        + ring_avg_ua
    )

    runtime_hours = usable_uah / total_avg_ua
    runtime_days = runtime_hours / 24.0

    return {
        "profile": p.name,
        "usable_mah": round(usable_uah / 1000.0, 2),
        "breakdown_ua": {
            "nrf54l15_syson": round(p.nrf54l15_syson_idle_ua, 2),
            "imu_lsm6dsv16x": round(imu_avg_ua, 2),
            "ble_hid_gatt": round(ble_hid_avg_ua, 2),
            "ble_findmy_fhn_beacons": round(beacon_avg_ua, 2),
            "saadc_monitor": round(p.saadc_60s_avg_ua, 2),
            "buzzer_rgb_ring": round(ring_avg_ua, 2),
        },
        "total_avg_ua": round(total_avg_ua, 2),
        "runtime_hours": round(runtime_hours, 1),
        "runtime_days": round(runtime_days, 2),
    }


def run_self_test() -> int:
    lost_mode = simulate(
        PowerProfile(
            name="lost_beacon_only",
            active_air_actions_min_per_day=0.0,
            connected_hours_per_day=0.0,
            find_pen_ring_sec_per_day=0.0,
        )
    )
    typical = simulate(PowerProfile(name="typical_daily"))
    heavy = simulate(
        PowerProfile(
            name="heavy_air_actions",
            active_air_actions_min_per_day=60.0,
            connected_hours_per_day=6.0,
            find_pen_ring_sec_per_day=20.0,
        )
    )
    assert lost_mode["runtime_days"] > typical["runtime_days"] > heavy["runtime_days"]
    assert lost_mode["total_avg_ua"] < 60.0
    assert typical["runtime_days"] > 5.0
    print("power_sim self-test PASSED:")
    for r in (lost_mode, typical, heavy):
        print(f"  {r['profile']:18s} | {r['total_avg_ua']:6.2f} uA | {r['runtime_days']:5.2f} days")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="S-Pen Phantom 12 mAh LiPo Power Simulator")
    parser.add_argument("--json", action="store_true", help="Output JSON")
    parser.add_argument("--self-test", action="store_true", help="Run internal sanity checks")
    args = parser.parse_args()

    if args.self_test:
        return run_self_test()

    results = [
        simulate(PowerProfile(name="lost_beacon_only", active_air_actions_min_per_day=0.0, connected_hours_per_day=0.0, find_pen_ring_sec_per_day=0.0)),
        simulate(PowerProfile(name="typical_daily")),
        simulate(PowerProfile(name="heavy_air_actions", active_air_actions_min_per_day=60.0, connected_hours_per_day=6.0, find_pen_ring_sec_per_day=20.0)),
    ]
    if args.json:
        print(json.dumps(results, indent=2))
    else:
        for r in results:
            print(f"{r['profile']:18s}: {r['total_avg_ua']:6.2f} uA avg -> {r['runtime_days']:5.2f} days ({r['runtime_hours']} h)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
