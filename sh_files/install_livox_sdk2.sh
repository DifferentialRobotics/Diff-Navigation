#!/bin/zsh
# =============================================================================
# 安装随代码提供的 Livox-SDK2（支持 Mid-360s）
#
# 用法:
#   ./sh_files/install_livox_sdk2.sh          # 已安装支持 Mid-360s 的 SDK 时跳过
#   ./sh_files/install_livox_sdk2.sh --force  # 强制重新编译安装
#
# 说明:
#   代码目录中自带 open/src/faster-lio/livox_ros_driver2/SDK/Livox_SDK2.zip。
#   脚本会把压缩包解压到临时目录，执行 cmake/make，再安装到 /usr/local，
#   退出时自动删除临时目录，不会动用户主目录下的任何文件。
# =============================================================================
set -u

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
ZIP="$PROJECT_DIR/open/src/faster-lio/livox_ros_driver2/SDK/Livox_SDK2.zip"

SDK_HEADER="/usr/local/include/livox_lidar_def.h"
SDK_LIB="/usr/local/lib/liblivox_lidar_sdk_static.a"
SUDO_PASS="${SUDO_PASS:-nv}"

FORCE=false
if [[ "${1:-}" == "--force" ]]; then
    FORCE=true
fi

# --- 1. 检查压缩包 -----------------------------------------------------------
if [[ ! -f "$ZIP" ]]; then
    echo "[错误] 未找到 SDK 压缩包: $ZIP"
    echo "       请确认代码完整，或重新拉取 Diff-Navigation 仓库。"
    exit 1
fi

# --- 2. 已安装则跳过 ---------------------------------------------------------
if [[ "$FORCE" != true && -f "$SDK_HEADER" && -f "$SDK_LIB" ]] && \
   grep -q "kLivoxLidarTypeMid360s" "$SDK_HEADER" 2>/dev/null && \
   grep -aq "mid360s" "$SDK_LIB" 2>/dev/null; then
    echo "[信息] 当前已安装支持 Mid-360s 的 Livox-SDK2，无需重复安装。"
    echo "       如需强制重装，请运行: $0 --force"
    exit 0
fi

# --- 3. 检查依赖命令 ---------------------------------------------------------
for tool in unzip cmake make; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "[错误] 缺少命令 '$tool'。"
        if [[ "$tool" == "unzip" ]]; then
            echo "       请先安装: sudo apt install unzip"
        fi
        exit 1
    fi
done

# --- 4. 解压到临时目录 -------------------------------------------------------
TMP_DIR="$(mktemp -d)" || {
    echo "[错误] 无法创建临时目录。"
    exit 1
}
cleanup() {
    rm -rf "$TMP_DIR"
}
trap cleanup EXIT INT TERM

echo "[信息] 正在解压 SDK: $ZIP"
if ! unzip -q "$ZIP" -d "$TMP_DIR"; then
    echo "[错误] 解压失败: $ZIP"
    exit 1
fi

# 兼容压缩包内目录名 Livox_SDK2 / Livox-SDK2 两种写法
if [[ -d "$TMP_DIR/Livox_SDK2" ]]; then
    SDK_SRC="$TMP_DIR/Livox_SDK2"
elif [[ -d "$TMP_DIR/Livox-SDK2" ]]; then
    SDK_SRC="$TMP_DIR/Livox-SDK2"
else
    echo "[错误] 压缩包结构异常，未找到 Livox_SDK2 目录。"
    exit 1
fi
if [[ ! -f "$SDK_SRC/CMakeLists.txt" ]]; then
    echo "[错误] SDK 目录缺少 CMakeLists.txt: $SDK_SRC"
    exit 1
fi

# --- 5. 编译 -----------------------------------------------------------------
echo "[信息] 正在编译 Livox-SDK2（首次编译需要几分钟）..."
cd "$SDK_SRC" || exit 1
mkdir -p build || exit 1
cd build || exit 1

if ! cmake ..; then
    echo "[错误] cmake 配置失败，请检查上方输出。"
    exit 1
fi

JOBS="$(nproc 2>/dev/null || echo 4)"
if ! make -j"$JOBS"; then
    echo "[错误] Livox-SDK2 编译失败，请检查上方输出。"
    exit 1
fi

# --- 6. 安装到 /usr/local ----------------------------------------------------
echo "[信息] 正在安装到 /usr/local（需要 sudo 权限）..."
if ! echo "$SUDO_PASS" | sudo -S make install; then
    echo "[错误] 安装失败。请确认当前用户有 sudo 权限，"
    echo "       或在运行脚本前设置正确的密码: SUDO_PASS=<密码> $0"
    exit 1
fi
echo "$SUDO_PASS" | sudo -S ldconfig 2>/dev/null || true

# --- 7. 验证 -----------------------------------------------------------------
if [[ ! -f "$SDK_HEADER" ]] || ! grep -q "kLivoxLidarTypeMid360s" "$SDK_HEADER" 2>/dev/null; then
    echo "[错误] 安装后未检测到 Mid-360s 支持，请检查 $SDK_HEADER。"
    exit 1
fi
if [[ ! -f "$SDK_LIB" ]]; then
    echo "[错误] 安装后未找到静态库 $SDK_LIB。"
    exit 1
fi

echo "[完成] Livox-SDK2 安装成功，已支持 Mid-360s。"
echo "       请重新编译程序: cd $PROJECT_DIR/open && catkin_make"
