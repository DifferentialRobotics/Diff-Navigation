#!/usr/bin/env python3
"""
从 navigation_config.yaml 生成各模块所需的临时配置文件

用法:
  generate_configs.py px4ctrl           # 生成 px4ctrl 临时 yaml, 打印路径
  generate_configs.py planner           # 打印开源规划器 roslaunch args
  generate_configs.py planner_yaw_align # 打印开源 yaw 预对准 roslaunch args (注入 multipoint launch)
  generate_configs.py multipoint        # 打印共用多点巡航 roslaunch args
"""

import sys
import os
import yaml
import tempfile

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.dirname(SCRIPT_DIR)
OPEN_DIR = os.path.join(PROJECT_ROOT, 'open')
CONFIG_PATH = os.path.join(PROJECT_ROOT, 'config', 'navigation_config.yaml')
SRC_DIR = os.path.join(OPEN_DIR, 'src')

sys.path.insert(0, SCRIPT_DIR)
from lidar_model import resolve_model, check_sdk
from machine_model import (
    DEFAULT_LIO, DEFAULT_PLANNER, display_name, load_machine_config,
)

# Track generated temp files for cleanup
_temp_files = []


def load_config():
    with open(CONFIG_PATH, 'r') as f:
        return yaml.safe_load(f)


def generate_px4ctrl():
    """Generate temporary px4ctrl param yaml, override user-facing params."""
    config = load_config()
    fc = config.get('flight_control', {})

    # Load base px4ctrl config
    base_path = os.path.join(SRC_DIR, 'px4ctrl', 'config', 'ctrl_param_fpv.yaml')
    with open(base_path, 'r') as f:
        px4_params = yaml.safe_load(f)

    # Override user-facing params
    if 'takeoff_height' in fc:
        px4_params.setdefault('auto_takeoff_land', {})['takeoff_height'] = fc['takeoff_height']
    if 'takeoff_land_speed' in fc:
        px4_params.setdefault('auto_takeoff_land', {})['takeoff_land_speed'] = fc['takeoff_land_speed']
    if 'manual_ctrl_in_body_frame' in fc:
        px4_params['manual_ctrl_in_body_frame'] = bool(fc['manual_ctrl_in_body_frame'])
    if 'mass' in fc:
        px4_params['mass'] = fc['mass']
    if 'gra' in fc:
        px4_params['gra'] = fc['gra']
    if 'max_manual_vel' in fc:
        px4_params['max_manual_vel'] = fc['max_manual_vel']
    if 'max_angle' in fc:
        px4_params['max_angle'] = fc['max_angle']
    if 'low_voltage' in fc:
        px4_params['low_voltage'] = fc['low_voltage']

    # Override gains if provided
    gain = fc.get('gain', {})
    if gain:
        px4_params.setdefault('gain', {}).update(gain)

    # 机型专用增益 (非凸-α Pro / 非凸-C5)，优先级高于 navigation_config 中的 gain
    _, _, _, machine_cfg = load_machine_config(verbose=False)
    machine_gain = machine_cfg.get('gain', {}) or {}
    if machine_gain:
        px4_params.setdefault('gain', {}).update(machine_gain)

    # Write to temp file
    tf = tempfile.NamedTemporaryFile(mode='w', suffix='.yaml', delete=False, prefix='px4ctrl_')
    yaml.dump(px4_params, tf, default_flow_style=False)
    tf.close()
    _temp_files.append(tf.name)
    print(tf.name)


def generate_planner_args():
    """Output roslaunch args for diff_planner."""
    config = load_config()
    pl = config.get('planner', {})

    # map_resolution / inflation_size 由机型配置决定
    _, _, _, machine_cfg = load_machine_config(verbose=False)
    machine_planner = machine_cfg.get('planner', {}) or {}

    args = []
    args.append(f'max_vel:={pl.get("max_vel", 1.5)}')
    args.append(f'max_acc:={pl.get("max_acc", 3.0)}')
    args.append(f'max_jer:={pl.get("max_jer", 20.0)}')
    args.append(f'yaw_mode:={pl.get("yaw_mode", 0)}')
    args.append(f'yaw_dot_max:={pl.get("yaw_dot_max", 3.0)}')
    args.append(f'yaw_dot_dot_max:={pl.get("yaw_dot_dot_max", 3.0)}')
    args.append(f'map_resolution:={machine_planner.get("map_resolution", DEFAULT_PLANNER["map_resolution"])}')
    args.append(f'inflation_size:={machine_planner.get("inflation_size", DEFAULT_PLANNER["inflation_size"])}')
    args.append(f'local_map_size_x:={pl.get("local_map_size_x", 5.5)}')
    args.append(f'local_map_size_y:={pl.get("local_map_size_y", 5.5)}')
    args.append(f'local_map_size_z:={pl.get("local_map_size_z", 2.0)}')

    enable_vw = pl.get('enable_virtual_wall', True)
    args.append(f'enable_virtual_wall:={"true" if enable_vw else "false"}')
    args.append(f'virtual_ceil:={pl.get("virtual_ceil", 2.0)}')
    args.append(f'virtual_ground:={pl.get("virtual_ground", 0.1)}')
    args.append(f'init_x:={pl.get("init_x", 0.0)}')
    args.append(f'init_y:={pl.get("init_y", 0.0)}')
    args.append(f'init_z:={pl.get("init_z", 0.0)}')

    print(' '.join(args))


def generate_closed_planner_args():
    """Output roslaunch args for closed diff_planner (only user-facing speed/accel)."""
    config = load_config()
    cp = config.get('closed_planner', {})
    args = [
        f'max_vel:={cp.get("max_vel", 2.0)}',
        f'max_acc:={cp.get("max_acc", 4.0)}',
        f'max_jer:={cp.get("max_jer", 20.0)}',
        f'yaw_dot_max:={cp.get("yaw_dot_max", 3.0)}',
    ]
    print(' '.join(args))


def generate_multipoint_args():
    """Output roslaunch args for multipoint + 生成航点yaml."""
    config = load_config()
    mp = config.get('multipoint', {})

    # 生成临时 points.yaml (包含 navigation_config 中的航点)
    points_yaml = ["points:"]
    for pt in mp.get('points', []):
        if len(pt) >= 5:
            points_yaml.append(f"  - [{pt[0]}, {pt[1]}, {pt[2]}, {pt[3]}, {pt[4]}]")
        elif len(pt) >= 4:
            points_yaml.append(f"  - [{pt[0]}, {pt[1]}, {pt[2]}, {pt[3]}]")
        else:
            points_yaml.append(f"  - [{pt[0]}, {pt[1]}, {pt[2]}]")
    tf = tempfile.NamedTemporaryFile(mode='w', suffix='.yaml', delete=False, prefix='points_')
    tf.write('\n'.join(points_yaml))
    tf.close()
    _temp_files.append(tf.name)

    args = []
    args.append(f'yaml_path:={tf.name}')
    args.append(f'next_distance:={mp.get("next_distance", 0.1)}')
    auto_plan = '1' if mp.get('auto_planning', False) else '0'
    args.append(f'auto_planning:={auto_plan}')

    print(' '.join(args))


def generate_planner_yaw_align_args():
    """从 planner 段读 yaw 预对准参数, 输出兼容 multipoint launch 的 roslaunch args.

    设计说明: 两键归属 planner 段(仅开源语义), 不能留在 multipoint 生成器(闭源共用);
    也不能并入 generate_planner_args()(run_exp_single_lio.launch 未声明这两个 arg,
    传入会使 roslaunch 报 argument not declared); 消费端是 multipointplan 节点,
    故由 navigation_open.sh 拼到 MULTIPOINT_ARGS 注入 multipointplan_exp_lio.launch。
    """
    config = load_config()
    pl = config.get('planner', {})
    enable_ya = 'true' if pl.get('enable_yaw_align', False) else 'false'
    print(f'enable_yaw_align:={enable_ya} yaw_align_thresh:={pl.get("yaw_align_thresh", 1.8)}')


def generate_machine_info():
    """Print the detected machine model and its config file."""
    machine, path, source, _ = load_machine_config(verbose=True)
    print('[信息] 机型: %s（来源: %s，配置: %s）'
          % (display_name(machine), source, path))


def generate_lio_config(machine_cfg):
    """基于 faster-lio 的 mid360.yaml 生成机型专用临时配置, 返回路径.

    与 px4ctrl 相同方式: 基配置保持不变, 机型参数写入临时 yaml,
    通过 mapping_mid360.launch 的 config_file 参数加载。
    """
    base_path = os.path.join(SRC_DIR, 'faster-lio', 'faster-lio', 'config', 'mid360.yaml')
    with open(base_path, 'r') as f:
        params = yaml.safe_load(f)

    # blind 由机型配置决定
    machine_lio = machine_cfg.get('lio', {}) or {}
    params.setdefault('preprocess', {})['blind'] = machine_lio.get('blind', DEFAULT_LIO['blind'])

    tf = tempfile.NamedTemporaryFile(mode='w', suffix='.yaml', delete=False, prefix='mid360_')
    yaml.dump(params, tf, default_flow_style=False)
    tf.close()
    _temp_files.append(tf.name)
    return tf.name


def generate_lidar_args():
    """Output the LiDAR launch target (launch file + lidar_model/config_file args).

    Mid-360 / Mid-360s 由 lidar_model.py 决定（人工开关 > encrypted_sn 前缀
    AB04/AB03 > 默认 Mid-360），其它型号仍沿用 navigation_config.yaml 的
    lidar.model。blind 由机型配置（config/J30v2.yaml / C5v3.yaml 的
    lio.blind）决定，缺失时默认 0.4（非凸-α Pro）。
    """
    config = load_config()
    lidar = config.get('lidar', {})
    configured_model = lidar.get('model', 'mid360')

    mapping = {
        'avia': 'mapping_avia',
        'horizon': 'mapping_horizon',
        'velodyne': 'mapping_velodyne',
        'hesai': 'mapping_hesai',
        'ouster64': 'mapping_ouster64',
    }
    if configured_model in mapping:
        print(mapping[configured_model] + '.launch')
        return

    model, source = resolve_model()
    if not check_sdk(model):
        sys.exit(2)

    machine, _, _, machine_cfg = load_machine_config(verbose=False)
    machine_lio = machine_cfg.get('lio', {}) or {}
    blind = machine_lio.get('blind', DEFAULT_LIO['blind'])
    config_file = generate_lio_config(machine_cfg)

    print('mapping_mid360.launch lidar_model:=%s config_file:=%s' % (model, config_file))
    print('[信息] 雷达型号: %s（来源: %s）' % (model, source), file=sys.stderr)
    print('[信息] 点云盲区: %s m（机型: %s）'
          % (blind, display_name(machine)), file=sys.stderr)


def generate_localization_mode():
    """Output 'lio' or 'vio'."""
    config = load_config()
    print(config.get('localization_mode', 'lio'))


def generate_monitor_enabled():
    """Output 'true' or 'false' for monitor.enabled config."""
    config = load_config()
    monitor = config.get('monitor', {})
    print('true' if monitor.get('enabled', True) else 'false')


def generate_logger_enabled():
    """Output 'true' or 'false' for logging.enabled config."""
    config = load_config()
    logging = config.get('logging', {})
    print('true' if logging.get('enabled', True) else 'false')


if __name__ == '__main__':
    if len(sys.argv) < 2:
        print("Usage: generate_configs.py <px4ctrl|planner|closed_planner|multipoint|planner_yaw_align|lidar|machine_info|monitor|logger|loc_mode>", file=sys.stderr)
        sys.exit(1)

    cmd = sys.argv[1]
    if cmd == 'px4ctrl':
        generate_px4ctrl()
    elif cmd == 'planner':
        generate_planner_args()
    elif cmd == 'closed_planner':
        generate_closed_planner_args()
    elif cmd == 'multipoint':
        generate_multipoint_args()
    elif cmd == 'planner_yaw_align':
        generate_planner_yaw_align_args()
    elif cmd == 'lidar':
        generate_lidar_args()
    elif cmd == 'machine_info':
        generate_machine_info()
    elif cmd == 'monitor':
        generate_monitor_enabled()
    elif cmd == 'logger':
        generate_logger_enabled()
    elif cmd == 'loc_mode':
        generate_localization_mode()
    else:
        print(f"Unknown command: {cmd}", file=sys.stderr)
        sys.exit(1)
