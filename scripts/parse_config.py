#!/usr/bin/env python3
"""
YAML配置解析工具 - 从 navigation_config.yaml 读取参数
用法:
  parse_config.py <key_path>
示例:
  parse_config.py flight_control.takeoff_height    # → 0.8
  parse_config.py planner.max_vel                  # → 1.5
  parse_config.py multipoint.points                # → JSON array
  parse_config.py --bash                           # → 输出 bash 可eval的变量
"""

import sys
import os
import yaml

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.dirname(SCRIPT_DIR)
OPEN_DIR = os.path.join(PROJECT_ROOT, 'open')
CONFIG_PATH = os.path.join(PROJECT_ROOT, 'config', 'navigation_config.yaml')

sys.path.insert(0, SCRIPT_DIR)
from lidar_model import resolve_model
from machine_model import DEFAULT_LIO, DEFAULT_PLANNER, load_machine_config


def get_value(config, key_path):
    keys = key_path.split('.')
    val = config
    for k in keys:
        if isinstance(val, dict):
            val = val[k]
        elif isinstance(val, list):
            val = val[int(k)]
        else:
            return None
    return val


def format_value(val):
    if isinstance(val, bool):
        return 'true' if val else 'false'
    elif isinstance(val, (int, float)):
        return str(val)
    elif isinstance(val, list):
        return str(val)
    elif isinstance(val, str):
        return val
    return str(val)


def main():
    with open(CONFIG_PATH, 'r') as f:
        config = yaml.safe_load(f)

    if len(sys.argv) < 2:
        print("Usage: parse_config.py <key_path>", file=sys.stderr)
        sys.exit(1)

    if sys.argv[1] == '--bash':
        # Output bash-compatible variable assignments
        fc = config.get('flight_control', {})
        pl = config.get('planner', {})
        cp = config.get('closed_planner', {})
        mp = config.get('multipoint', {})
        lidar = config.get('lidar', {})
        monitor = config.get('monitor', {})

        machine_name, _, _, machine_cfg = load_machine_config(verbose=False)
        machine_planner = machine_cfg.get('planner', {}) or {}
        machine_lio = machine_cfg.get('lio', {}) or {}

        print(f'TAKEOFF_HEIGHT={fc.get("takeoff_height", 0.8)}')
        print(f'TAKEOFF_LAND_SPEED={fc.get("takeoff_land_speed", 0.2)}')
        print(f'MANUAL_CTRL_IN_BODY_FRAME={"true" if fc.get("manual_ctrl_in_body_frame", False) else "false"}')
        print(f'MAX_VEL={pl.get("max_vel", 1.5)}')
        print(f'MAX_ACC={pl.get("max_acc", 3.0)}')
        print(f'CLOSED_MAX_VEL={cp.get("max_vel", 2.0)}')
        print(f'CLOSED_MAX_ACC={cp.get("max_acc", 4.0)}')
        print(f'CLOSED_MAX_JER={cp.get("max_jer", 20.0)}')
        print(f'CLOSED_YAW_DOT_MAX={cp.get("yaw_dot_max", 3.0)}')
        print(f'MAP_RESOLUTION={machine_planner.get("map_resolution", DEFAULT_PLANNER["map_resolution"])}')
        print(f'INFLATION_SIZE={machine_planner.get("inflation_size", DEFAULT_PLANNER["inflation_size"])}')
        print(f'LIO_BLIND={machine_lio.get("blind", DEFAULT_LIO["blind"])}')

        enable_vw = pl.get('enable_virtual_wall', True)
        print(f'ENABLE_VIRTUAL_WALL={"true" if enable_vw else "false"}')
        print(f'VIRTUAL_CEIL={pl.get("virtual_ceil", 2.0)}')
        print(f'VIRTUAL_GROUND={pl.get("virtual_ground", 0.1)}')
        print(f'LOCAL_MAP_X={pl.get("local_map_size_x", 5.5)}')
        print(f'LOCAL_MAP_Y={pl.get("local_map_size_y", 5.5)}')
        print(f'LOCAL_MAP_Z={pl.get("local_map_size_z", 2.0)}')
        print(f'INIT_X={pl.get("init_x", 0.0)}')
        print(f'INIT_Y={pl.get("init_y", 0.0)}')
        print(f'INIT_Z={pl.get("init_z", 0.0)}')

        print(f'NEXT_DISTANCE={mp.get("next_distance", 0.1)}')
        auto_plan = mp.get('auto_planning', False)
        print(f'AUTO_PLANNING={1 if auto_plan else 0}')
        enable_ya = pl.get('enable_yaw_align', False)
        print(f'ENABLE_YAW_ALIGN={"true" if enable_ya else "false"}')
        print(f'YAW_ALIGN_THRESH={pl.get("yaw_align_thresh", 1.8)}')

        print(f'LIDAR_MODEL={resolve_model()[0]}')
        print(f'MACHINE={machine_name}')
        print(f'LOC_MODE={config.get("localization_mode", "lio")}')
        mon_enabled = monitor.get('enabled', True)
        print(f'MONITOR_ENABLED={"true" if mon_enabled else "false"}')
    else:
        val = get_value(config, sys.argv[1])
        print(format_value(val))


if __name__ == '__main__':
    main()
