#!/usr/bin/env python3
"""
雷达型号识别与 Livox-SDK2 能力检测

判断优先级:
  1. 人工开关（最高）:
     open/src/faster-lio/faster-lio/launch/mapping_mid360.launch
         <arg name="manual_override" default="false"/>
         <arg name="lidar_model" default="mid360"/>
  2. /etc/device_sn.xml 的 <encrypted_sn> 从左往右第 5-8 位:
       AB04 -> Mid-360s（忽略 sku）
       AB03 -> 读取 <sku>，计算 sku-1 的 Bit2（从 0 开始，mask 0b100）:
                  Bit2 = 1 -> Mid-360s
                  Bit2 = 0 -> Mid-360
       其它、缺失或不足 8 位 -> 默认 Mid-360（不再参考 sku）
  3. 文件缺失、无权限、解析失败 -> 默认 Mid-360。
  AB03 下 sku 缺失/非法（非数字或 < 1）时，默认 Mid-360。

用法:
  lidar_model.py resolve   # 只打印 mid360 / mid360s（供启动脚本使用）
  lidar_model.py info      # 打印型号、判断来源和 SDK 支持情况
  lidar_model.py check     # 检查 SDK；360s + 旧 SDK 时以状态码 2 退出
  lidar_model.py selftest  # 内置用例
"""

import os
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.dirname(SCRIPT_DIR)
LAUNCH_FILE = os.environ.get(
    "DIFF_NAV_LAUNCH_FILE",
    os.path.join(
        PROJECT_ROOT, "open", "src", "faster-lio", "faster-lio", "launch",
        "mapping_mid360.launch"
    ),
)

# 环境变量仅用于测试/特殊部署覆盖，正常运行时使用系统默认路径。
DEVICE_SN_XML = os.environ.get("DIFF_NAV_DEVICE_SN_XML", "/etc/device_sn.xml")
SDK_HEADER = os.environ.get("DIFF_NAV_SDK_HEADER", "/usr/local/include/livox_lidar_def.h")
SDK_STATIC_LIB = os.environ.get(
    "DIFF_NAV_SDK_LIB", "/usr/local/lib/liblivox_lidar_sdk_static.a"
)

MODEL_MID360 = "mid360"
MODEL_MID360S = "mid360s"
VALID_MODELS = (MODEL_MID360, MODEL_MID360S)

# encrypted_sn 从左往右第 5-8 位（1 起始计数）
SN_PREFIX_START = 4
SN_PREFIX_END = 8
SN_PREFIX_AB03 = "AB03"
SN_PREFIX_AB04 = "AB04"


def read_device_info(xml_path=None):
    """一次解析 device_sn.xml，返回 (sku, encrypted_sn)。

    sku 缺失或非法时为 None；encrypted_sn 缺失或为空时为 None；
    文件读取或解析失败时返回 (None, None)。
    """
    path = xml_path or DEVICE_SN_XML
    try:
        root = ET.parse(path).getroot()
    except (OSError, ET.ParseError):
        return None, None

    sku = None
    node = root.find(".//sku")
    if node is not None and node.text is not None:
        try:
            value = int(node.text.strip())
        except (TypeError, ValueError):
            value = None
        if value is not None and value >= 1:
            sku = value

    encrypted_sn = None
    node = root.find(".//encrypted_sn")
    if node is not None and node.text is not None:
        encrypted_sn = node.text.strip() or None

    return sku, encrypted_sn


def read_sku(xml_path=None):
    """读取 device_sn.xml 中的 sku；读取或解析失败返回 None。"""
    return read_device_info(xml_path)[0]


def sn_prefix(encrypted_sn):
    """取 encrypted_sn 第 5-8 位（转大写）；缺失或不足 8 位返回 None。"""
    if not encrypted_sn or len(encrypted_sn) < SN_PREFIX_END:
        return None
    return encrypted_sn[SN_PREFIX_START:SN_PREFIX_END].strip().upper()


def sku_to_model(sku):
    """Bit2（mask 0b100）为 1 时是 Mid-360s，否则是 Mid-360。"""
    if sku is None or sku < 1:
        return MODEL_MID360
    return MODEL_MID360S if ((sku - 1) >> 2) & 1 else MODEL_MID360


def read_manual_switch(launch_path=None):
    """从 launch 文件的 arg 默认值读取人工开关。

    返回 (manual_override, lidar_model, launch_readable)。
    """
    path = launch_path or LAUNCH_FILE
    try:
        root = ET.parse(path).getroot()
    except (OSError, ET.ParseError):
        return False, MODEL_MID360, False

    args = {}
    for arg in root.findall("arg"):
        name = arg.get("name")
        if name:
            args[name] = (arg.get("default") or "").strip()

    override = args.get("manual_override", "false").lower() in (
        "true", "1", "yes", "on"
    )
    model = args.get("lidar_model", MODEL_MID360).strip().lower()
    return override, model, True


def resolve_model(xml_path=None, launch_path=None, verbose=True):
    """按“人工开关 > encrypted_sn 前缀 > sku > 默认 Mid-360”的顺序确定型号。

    返回 (model, source_desc)。
    """
    override, manual_model, launch_ok = read_manual_switch(launch_path)
    if override:
        if manual_model in VALID_MODELS:
            return manual_model, "人工配置 (mapping_mid360.launch)"
        if verbose:
            print(
                "[警告] mapping_mid360.launch 中 lidar_model='%s' 无效，"
                "回退为自动识别（可选值: mid360 / mid360s）。" % manual_model,
                file=sys.stderr,
            )

    path = xml_path or DEVICE_SN_XML
    sku, encrypted_sn = read_device_info(xml_path)
    prefix = sn_prefix(encrypted_sn)

    if prefix == SN_PREFIX_AB04:
        return (
            MODEL_MID360S,
            "device_sn.xml encrypted_sn 前缀 AB04（强制 Mid-360s）",
        )

    if prefix == SN_PREFIX_AB03:
        if sku is None:
            if verbose:
                print(
                    "[警告] %s 的 encrypted_sn 前缀为 AB03，但 sku 缺失或非法，"
                    "默认使用 Mid-360。" % path,
                    file=sys.stderr,
                )
            return MODEL_MID360, "device_sn.xml 前缀 AB03，sku 无效，默认 Mid-360"
        return sku_to_model(sku), "device_sn.xml 前缀 AB03，sku=%d" % sku

    if verbose:
        if not os.path.exists(path):
            print(
                "[信息] 未找到 %s，默认使用 Mid-360。" % path,
                file=sys.stderr,
            )
        elif encrypted_sn is None:
            print(
                "[警告] 无法从 %s 读取有效的 encrypted_sn，默认使用 Mid-360。"
                % path,
                file=sys.stderr,
            )
        else:
            print(
                "[警告] %s 的 encrypted_sn 前缀 '%s' 未识别"
                "（仅支持 AB03/AB04），默认使用 Mid-360，不再参考 sku。"
                % (path, prefix or "<不足8位>"),
                file=sys.stderr,
            )

    if prefix is None:
        return MODEL_MID360, "默认 (encrypted_sn 缺失或无法识别)"
    return MODEL_MID360, "默认 (encrypted_sn 前缀 %s 未识别)" % prefix


def read_sdk_version(header_path=None):
    """从 SDK 头文件读取版本号，失败返回 None。"""
    path = header_path or SDK_HEADER
    try:
        with open(path, "r", errors="ignore") as f:
            text = f.read()
    except OSError:
        return None

    version = {}
    for key in ("MAJOR", "MINOR", "PATCH"):
        match = re.search(
            r"#define\s+LIVOX_LIDAR_SDK_%s_VERSION\s+(\d+)" % key, text
        )
        if not match:
            return None
        version[key] = int(match.group(1))
    return version


def sdk_supports_mid360s(header_path=None, lib_path=None):
    """判断已安装的 SDK 是否支持 Mid-360s。

    以头文件中的枚举为准，静态库中的 mid360s 符号作为双重校验。
    返回 (supported, header_ok, lib_ok)。
    """
    header = header_path or SDK_HEADER
    lib = lib_path or SDK_STATIC_LIB

    header_ok = False
    try:
        with open(header, "r", errors="ignore") as f:
            header_ok = "kLivoxLidarTypeMid360s" in f.read()
    except OSError:
        header_ok = False

    lib_ok = False
    if os.path.exists(lib):
        try:
            result = subprocess.run(
                ["grep", "-aq", "mid360s", lib],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            lib_ok = result.returncode == 0
        except OSError:
            # 没有 grep 时退化为只依赖头文件判断
            lib_ok = True

    return header_ok and lib_ok, header_ok, lib_ok


def check_sdk(model, header_path=None, lib_path=None):
    """检查 SDK 是否满足所选型号；不满足时打印中文提示。

    返回 True 表示可以继续启动。Mid-360s + 旧 SDK 返回 False；
    Mid-360 + 旧 SDK 只警告，仍返回 True。
    """
    supported, header_ok, lib_ok = sdk_supports_mid360s(header_path, lib_path)
    if supported:
        return True

    header = header_path or SDK_HEADER
    lib = lib_path or SDK_STATIC_LIB
    version = read_sdk_version(header_path)
    if version:
        version_str = "%d.%d.%d" % (
            version["MAJOR"], version["MINOR"], version["PATCH"]
        )
    else:
        version_str = "未知（未找到 SDK 头文件）"

    if model == MODEL_MID360S:
        print(
            "[错误] 检测到本机雷达为 Mid-360s，但当前 Livox-SDK2 版本过旧，"
            "不支持 Mid-360s。",
            file=sys.stderr,
        )
        print("       当前 SDK 版本: %s" % version_str, file=sys.stderr)
        print("       请先安装随代码提供的新版 SDK，再重新启动:", file=sys.stderr)
        print("           cd %s" % PROJECT_ROOT, file=sys.stderr)
        print("           ./sh_files/install_livox_sdk2.sh", file=sys.stderr)
        print(
            "       安装完成后如仍报错，请检查 %s" % header, file=sys.stderr
        )
        print(
            "       是否包含 kLivoxLidarTypeMid360s 定义，以及 %s 是否存在。"
            % lib,
            file=sys.stderr,
        )
        return False

    print(
        "[警告] 当前 Livox-SDK2 版本过旧（%s），仅支持 Mid-360。" % version_str,
        file=sys.stderr,
    )
    print(
        "       如果后续需要使用 Mid-360s，请运行 "
        "./sh_files/install_livox_sdk2.sh 安装新 SDK。",
        file=sys.stderr,
    )
    return True


def selftest():
    """枚举 sku 范围并用临时文件验证前缀、回落与人工开关逻辑。"""
    failures = []

    for sku in range(1, 33):
        expected = MODEL_MID360S if ((sku - 1) >> 2) & 1 else MODEL_MID360
        actual = sku_to_model(sku)
        if actual != expected:
            failures.append("sku=%d 期望 %s，实际 %s" % (sku, expected, actual))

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
        ab03 = write(tmp, "ab03.xml", device_xml("DB0TAB03VSX3L3ZH82HC", 15))
        if resolve_model(ab03, None, verbose=False)[0] != MODEL_MID360S:
            failures.append("AB03 + sku=15 未识别为 mid360s")

        ab03_low = write(
            tmp, "ab03_low.xml", device_xml("DB0TAB03VSX3L3ZH82HC", 3)
        )
        if resolve_model(ab03_low, None, verbose=False)[0] != MODEL_MID360:
            failures.append("AB03 + sku=3 未识别为 mid360")

        ab03_no_sku = write(
            tmp, "ab03_no_sku.xml", device_xml("DB0TAB03VSX3L3ZH82HC")
        )
        if resolve_model(ab03_no_sku, None, verbose=False)[0] != MODEL_MID360:
            failures.append("AB03 缺 sku 应默认 mid360")

        ab04 = write(tmp, "ab04.xml", device_xml("DB0TAB04VSX3L3ZH82HC", 3))
        if resolve_model(ab04, None, verbose=False)[0] != MODEL_MID360S:
            failures.append("AB04 + sku=3 未强制 mid360s")

        ab04_no_sku = write(
            tmp, "ab04_no_sku.xml", device_xml("DB0TAB04VSX3L3ZH82HC")
        )
        if resolve_model(ab04_no_sku, None, verbose=False)[0] != MODEL_MID360S:
            failures.append("AB04 缺 sku 未强制 mid360s")

        ab04_bad_sku = write(
            tmp, "ab04_bad_sku.xml", device_xml("DB0TAB04VSX3L3ZH82HC", "abc")
        )
        if resolve_model(ab04_bad_sku, None, verbose=False)[0] != MODEL_MID360S:
            failures.append("AB04 非法 sku 未强制 mid360s")

        ab04_lower = write(
            tmp, "ab04_lower.xml", device_xml("DB0Tab04VSX3L3ZH82HC", 3)
        )
        if resolve_model(ab04_lower, None, verbose=False)[0] != MODEL_MID360S:
            failures.append("小写 ab04 未强制 mid360s")

        unknown = write(
            tmp, "unknown.xml", device_xml("DB0TAB05VSX3L3ZH82HC", 15)
        )
        if resolve_model(unknown, None, verbose=False)[0] != MODEL_MID360:
            failures.append("未知前缀 + sku=15 应默认 mid360")

        no_sn = write(tmp, "no_sn.xml", device_xml(None, 15))
        if resolve_model(no_sn, None, verbose=False)[0] != MODEL_MID360:
            failures.append("缺失 encrypted_sn + sku=15 应默认 mid360")

        short_sn = write(tmp, "short_sn.xml", device_xml("DB0TAB0", 15))
        if resolve_model(short_sn, None, verbose=False)[0] != MODEL_MID360:
            failures.append("encrypted_sn 不足 8 位 + sku=15 应默认 mid360")

        if read_sku(ab03) != 15:
            failures.append("正常 XML 未解析出 sku=15")
        if sn_prefix("DB0TAB03VSX3L3ZH82HC") != "AB03":
            failures.append("前缀解析未得到 AB03")

        if read_sku(os.path.join(tmp, "missing.xml")) is not None:
            failures.append("缺失 XML 应返回 None")

        if read_sku(write(tmp, "broken.xml", "<device_sn><sku>")) is not None:
            failures.append("损坏 XML 应返回 None")

        if read_sku(
            write(tmp, "text.xml", "<device_sn><sku>abc</sku></device_sn>")
        ) is not None:
            failures.append("非数字 sku 应返回 None")

        if read_sku(
            write(tmp, "zero.xml", "<device_sn><sku>0</sku></device_sn>")
        ) is not None:
            failures.append("sku=0 应返回 None")

        launch_manual_360 = write(
            tmp,
            "manual360.launch",
            '<launch><arg name="manual_override" default="true"/>'
            '<arg name="lidar_model" default="mid360"/></launch>',
        )
        if resolve_model(
            ab04, launch_manual_360, verbose=False
        )[0] != MODEL_MID360:
            failures.append("人工开关 mid360 未优先于 AB04")

        launch_manual_360s = write(
            tmp,
            "manual360s.launch",
            '<launch><arg name="manual_override" default="true"/>'
            '<arg name="lidar_model" default="mid360s"/></launch>',
        )
        if resolve_model(
            ab03_low, launch_manual_360s, verbose=False
        )[0] != MODEL_MID360S:
            failures.append("人工开关 mid360s 未优先于 sku")

        launch_off = write(
            tmp,
            "off.launch",
            '<launch><arg name="manual_override" default="false"/>'
            '<arg name="lidar_model" default="mid360"/></launch>',
        )
        if resolve_model(ab03, launch_off, verbose=False)[0] != MODEL_MID360S:
            failures.append("人工开关关闭时未回落到自动识别")

        old_header = write(
            tmp,
            "old_def.h",
            "#define LIVOX_LIDAR_SDK_MAJOR_VERSION 1\n"
            "#define LIVOX_LIDAR_SDK_MINOR_VERSION 2\n"
            "#define LIVOX_LIDAR_SDK_PATCH_VERSION 1\n",
        )
        if sdk_supports_mid360s(
            old_header, os.path.join(tmp, "missing.a")
        )[0]:
            failures.append("旧 SDK 头文件不应判定为支持 360s")

    if failures:
        for item in failures:
            print("[失败] %s" % item, file=sys.stderr)
        return False

    print(
        "[完成] lidar_model 自检通过（sku 1-32、AB03/AB04 前缀、"
        "XML 回落、人工开关、旧 SDK）。"
    )
    return True


def main():
    if len(sys.argv) < 2:
        print(
            "用法: lidar_model.py <resolve|info|check|selftest>",
            file=sys.stderr,
        )
        return 1

    command = sys.argv[1]
    if command == "resolve":
        model, _ = resolve_model()
        print(model)
        return 0
    if command == "info":
        model, source = resolve_model()
        _, encrypted_sn = read_device_info()
        prefix = sn_prefix(encrypted_sn)
        supported, header_ok, lib_ok = sdk_supports_mid360s()
        print("雷达型号: %s" % model)
        print("判断来源: %s" % source)
        print("encrypted_sn 前缀: %s" % (prefix or "未知"))
        print(
            "SDK 支持 Mid-360s: %s (header=%s, lib=%s)"
            % ("是" if supported else "否", header_ok, lib_ok)
        )
        return 0
    if command == "check":
        model, _ = resolve_model()
        return 0 if check_sdk(model) else 2
    if command == "selftest":
        return 0 if selftest() else 1

    print("未知命令: %s" % command, file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
