#!/usr/bin/env python3
"""
机型识别与机型配置读取

判断规则:
  /etc/device_sn.xml 的 <encrypted_sn> 从左往右第 5-8 位:
    AB03 -> 非凸-α Pro
    AB04 -> 非凸-C5
  文件缺失、encrypted_sn 缺失/不足 8 位、前缀无法识别 -> 默认 非凸-α Pro

机型参数文件:
  config/J30v2.yaml / config/C5v3.yaml
  - planner.map_resolution / planner.inflation_size
  - gain.Kp0..Kp2 / gain.Kv0..Kv2
  - lio.blind

用法:
  machine_model.py resolve   # 只打印 非凸-α Pro / 非凸-C5
  machine_model.py info      # 打印机型、判断来源、配置文件及参数
  machine_model.py selftest  # 内置用例
"""

import contextlib
import io
import os
import sys
import tempfile

import yaml

from lidar_model import (
    DEVICE_SN_XML,
    SN_PREFIX_AB03,
    SN_PREFIX_AB04,
    read_device_info,
    sn_prefix,
)

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.dirname(SCRIPT_DIR)
CONFIG_DIR = os.path.join(PROJECT_ROOT, "config")

MACHINE_J30V2 = "J30v2"
MACHINE_C5V3 = "C5v3"
DEFAULT_MACHINE = MACHINE_J30V2
VALID_MACHINES = (MACHINE_J30V2, MACHINE_C5V3)

# encrypted_sn 前缀 -> 机型
MACHINE_BY_PREFIX = {
    SN_PREFIX_AB03: MACHINE_J30V2,
    SN_PREFIX_AB04: MACHINE_C5V3,
}

# 机型内部标识 -> 显示名称（所有人类可读输出统一走这里）
MACHINE_DISPLAY = {
    MACHINE_J30V2: "非凸-α Pro",
    MACHINE_C5V3: "非凸-C5",
}


def display_name(machine):
    """返回机型显示名称；未知标识原样返回。"""
    return MACHINE_DISPLAY.get(machine, machine)


# 机型配置缺失时的兜底值（与 非凸-α Pro 一致）
DEFAULT_PLANNER = {
    "map_resolution": 0.2,
    "inflation_size": 0.4,
}
DEFAULT_GAIN = {
    "Kp0": 4.0,
    "Kp1": 4.0,
    "Kp2": 4.0,
    "Kv0": 3.5,
    "Kv1": 3.5,
    "Kv2": 3.5,
}
DEFAULT_LIO = {
    "blind": 0.4,
}


def machine_config_path(machine, config_dir=None):
    """返回机型配置文件路径。"""
    base = config_dir or CONFIG_DIR
    return os.path.join(base, "%s.yaml" % machine)


def resolve_machine(xml_path=None, config_dir=None, verbose=True):
    """按 encrypted_sn 第 5-8 位确定机型。

    返回 (machine, config_path, source_desc)。
    """
    path = xml_path or DEVICE_SN_XML
    _sku, encrypted_sn = read_device_info(xml_path)
    prefix = sn_prefix(encrypted_sn)

    if prefix in MACHINE_BY_PREFIX:
        machine = MACHINE_BY_PREFIX[prefix]
        source = "device_sn.xml encrypted_sn 前缀 %s" % prefix
    else:
        machine = DEFAULT_MACHINE
        if prefix is None:
            source = "默认 (encrypted_sn 缺失或无法识别)"
        else:
            source = "默认 (encrypted_sn 前缀 %s 未识别)" % prefix

        if verbose:
            if not os.path.exists(path):
                print(
                    "[信息] 未找到 %s，默认机型 %s。"
                    % (path, display_name(DEFAULT_MACHINE)),
                    file=sys.stderr,
                )
            elif encrypted_sn is None:
                print(
                    "[警告] 无法从 %s 读取有效的 encrypted_sn，默认机型 %s。"
                    % (path, display_name(DEFAULT_MACHINE)),
                    file=sys.stderr,
                )
            else:
                print(
                    "[警告] %s 的 encrypted_sn 前缀 '%s' 未识别"
                    "（仅支持 AB03/AB04），默认机型 %s。"
                    % (path, prefix or "<不足8位>", display_name(DEFAULT_MACHINE)),
                    file=sys.stderr,
                )

    return machine, machine_config_path(machine, config_dir), source


def load_machine_config(xml_path=None, config_dir=None, verbose=True):
    """识别机型并读取对应 yaml。

    返回 (machine, config_path, source_desc, config_dict)。
    文件缺失或解析失败时 config_dict 为 {}，由调用方使用默认值兜底。
    """
    machine, path, source = resolve_machine(xml_path, config_dir, verbose)
    try:
        with open(path, "r") as f:
            config = yaml.safe_load(f) or {}
        if not isinstance(config, dict):
            raise ValueError("配置根节点不是映射")
    except (OSError, yaml.YAMLError, ValueError) as exc:
        print(
            "[警告] 读取机型配置 %s 失败: %s，使用内置默认值。" % (path, exc),
            file=sys.stderr,
        )
        config = {}

    return machine, path, source, config


def selftest():
    """用临时 XML / 机型配置验证前缀映射、回落与配置读取。"""
    failures = []

    def write(tmp, name, content):
        path = os.path.join(tmp, name)
        with open(path, "w") as f:
            f.write(content)
        return path

    def device_xml(sn=None, sku=None):
        parts = ["<device_sn>"]
        if sn is not None:
            parts.append("<encrypted_sn>%s</encrypted_sn>" % sn)
        if sku is not None:
            parts.append("<sku>%s</sku>" % sku)
        parts.append("</device_sn>")
        return "".join(parts)

    with tempfile.TemporaryDirectory() as tmp:
        config_dir = os.path.join(tmp, "config")
        os.makedirs(config_dir)
        write(
            config_dir,
            "J30v2.yaml",
            "planner:\n  map_resolution: 0.2\n  inflation_size: 0.4\n"
            "gain:\n  Kp0: 4.0\n"
            "lio:\n  blind: 0.4\n",
        )
        write(
            config_dir,
            "C5v3.yaml",
            "planner:\n  map_resolution: 0.1\n  inflation_size: 0.2\n"
            "gain:\n  Kp0: 3.5\n"
            "lio:\n  blind: 0.2\n",
        )

        cases = [
            ("ab03", device_xml("DB0TAB03VSX3L3ZH82HC", 15), MACHINE_J30V2),
            ("ab04", device_xml("DB0TAB04VSX3L3ZH82HC", 15), MACHINE_C5V3),
            ("ab04_lower", device_xml("DB0Tab04VSX3L3ZH82HC", 3), MACHINE_C5V3),
            ("unknown", device_xml("DB0TAB05VSX3L3ZH82HC", 15), DEFAULT_MACHINE),
            ("no_sn", device_xml(None, 15), DEFAULT_MACHINE),
            ("short_sn", device_xml("DB0TAB0", 15), DEFAULT_MACHINE),
        ]
        for name, content, expected in cases:
            xml_path = write(tmp, name + ".xml", content)
            actual = resolve_machine(xml_path, config_dir, verbose=False)[0]
            if actual != expected:
                failures.append(
                    "%s 期望 %s，实际 %s" % (name, expected, actual)
                )

        missing_xml = os.path.join(tmp, "missing.xml")
        actual = resolve_machine(missing_xml, config_dir, verbose=False)[0]
        if actual != DEFAULT_MACHINE:
            failures.append(
                "缺失 XML 应默认 %s，实际 %s"
                % (display_name(DEFAULT_MACHINE), display_name(actual))
            )

        ab04 = os.path.join(tmp, "ab04.xml")
        machine, path, _source, config = load_machine_config(
            ab04, config_dir, verbose=False
        )
        if machine != MACHINE_C5V3:
            failures.append("AB04 未识别为 %s" % display_name(MACHINE_C5V3))
        if path != os.path.join(config_dir, "C5v3.yaml"):
            failures.append("AB04 未指向 C5v3.yaml")
        if config.get("planner", {}).get("map_resolution") != 0.1:
            failures.append("C5v3.yaml map_resolution 读取失败")
        if config.get("gain", {}).get("Kp0") != 3.5:
            failures.append("C5v3.yaml gain 读取失败")
        if config.get("lio", {}).get("blind") != 0.2:
            failures.append("C5v3.yaml lio.blind 读取失败")

        empty_dir = os.path.join(tmp, "empty")
        os.makedirs(empty_dir)
        with contextlib.redirect_stderr(io.StringIO()):
            _m, _p, _s, config = load_machine_config(
                ab04, empty_dir, verbose=False
            )
        if config != {}:
            failures.append("机型 yaml 缺失时应返回空配置")

    if failures:
        for item in failures:
            print("[失败] %s" % item, file=sys.stderr)
        return False

    print("[完成] machine_model 自检通过（AB03/AB04、默认回落、配置读取）。")
    return True


def main():
    if len(sys.argv) < 2:
        print(
            "用法: machine_model.py <resolve|info|selftest>",
            file=sys.stderr,
        )
        return 1

    command = sys.argv[1]
    if command == "resolve":
        print(display_name(resolve_machine()[0]))
        return 0
    if command == "info":
        machine, path, source, config = load_machine_config()
        planner = config.get("planner", {}) or {}
        gain = config.get("gain", {}) or {}
        lio = config.get("lio", {}) or {}
        print("机型: %s" % display_name(machine))
        print("判断来源: %s" % source)
        print("配置文件: %s" % path)
        print(
            "map_resolution: %s"
            % planner.get("map_resolution", DEFAULT_PLANNER["map_resolution"])
        )
        print(
            "inflation_size: %s"
            % planner.get("inflation_size", DEFAULT_PLANNER["inflation_size"])
        )
        for key in ("Kp0", "Kp1", "Kp2", "Kv0", "Kv1", "Kv2"):
            print("%s: %s" % (key, gain.get(key, DEFAULT_GAIN[key])))
        print("blind: %s" % lio.get("blind", DEFAULT_LIO["blind"]))
        return 0
    if command == "selftest":
        return 0 if selftest() else 1

    print("未知命令: %s" % command, file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
