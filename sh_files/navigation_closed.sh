#!/bin/zsh
# =============================================================================
# Diff-Navigation 统一启动脚本 —— 闭源版 diff_planner
#
# 与 navigation_open.sh 共用 config/navigation_config.yaml。
# 公共包（faster_lio / ekf / px4ctrl / multipoint）来自 open，
# diff_planner 来自 closed/install。
# =============================================================================
setopt shwordsplit

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
OPEN_DIR="$PROJECT_DIR/open"
CLOSED_DIR="$PROJECT_DIR/closed"
OPEN_SETUP="$OPEN_DIR/devel/setup.zsh"
CLOSED_SETUP="$CLOSED_DIR/install/setup.zsh"
SCRIPTS_DIR="$PROJECT_DIR/scripts"

source /opt/ros/noetic/setup.zsh
source "$OPEN_SETUP"
source "$CLOSED_SETUP"

# --- 版本标识，用于日志包命名 ---
export DIFF_NAV_EDITION="closed"

need_pkg() {
    if ! rospack find "$1" >/dev/null 2>&1; then
        echo "[错误] 找不到 ROS 包 '$1'，请检查工作空间环境配置。"
        exit 1
    fi
}

# 闭源 diff_planner 必须来自 closed/install。
for pkg in diff_planner; do
    need_pkg "$pkg"
    pkg_path="$(rospack find "$pkg")"
    case "$pkg_path" in
        "$CLOSED_DIR/install/"*) : ;;
        *)
            echo "[错误] 包 '$pkg' 解析到 '$pkg_path'，而非闭源 install 空间！"
            echo "       请确认 closed 安装空间已正确部署。"
            exit 1
            ;;
    esac
done

# 共享 multipoint 必须来自 open 工作空间。
need_pkg multipoint
multipoint_path="$(rospack find multipoint)"
case "$multipoint_path" in
    "$OPEN_DIR/devel/"*|"$OPEN_DIR/src/"*|"$OPEN_DIR/install/"*) : ;;
    *)
        echo "[错误] 包 'multipoint' 解析到 '$multipoint_path'，而非 open 工作空间！"
        echo "       请确认 closed 安装空间已清理旧 multipoint。"
        exit 1
        ;;
esac

for pkg in mavros faster_lio ekf px4ctrl; do
    need_pkg "$pkg"
done

# 闭源 launch 通过环境变量读取 drone id。
export DRONE_ID="${DRONE_ID:-0}"

# --- 飞行日志 ---
LOGGER_PID=""
LOGGER_ENABLED=$(python3 "$SCRIPTS_DIR/generate_configs.py" logger)

_cleaned=false
cleanup() {
    if $_cleaned; then return; fi
    _cleaned=true
    echo ""
    echo "=== 正在清理所有后台进程 ==="

    if [ -n "$LOGGER_PID" ] && kill -0 "$LOGGER_PID" 2>/dev/null; then
        kill -TERM "$LOGGER_PID" 2>/dev/null
        sleep 1
    fi

    kill 0 2>/dev/null
    wait 2>/dev/null
    echo "=== 清理完成 ==="
}
trap cleanup EXIT INT TERM HUP

LOC_MODE=$(python3 "$SCRIPTS_DIR/generate_configs.py" loc_mode)
CLOSED_PLANNER_ARGS=$(python3 "$SCRIPTS_DIR/generate_configs.py" closed_planner)
MULTIPOINT_ARGS=$(python3 "$SCRIPTS_DIR/generate_configs.py" multipoint)
CTRL_PARAM_FILE=$(python3 "$SCRIPTS_DIR/generate_configs.py" px4ctrl)

echo "=== Diff-Navigation 闭源版 [$LOC_MODE] ==="
echo "Closed planner args: $CLOSED_PLANNER_ARGS"
echo "Multipoint args:     $MULTIPOINT_ARGS"
echo ""

# ---- 公共: 飞控通信 ----
echo 'nv' | sudo -S chmod 777 /dev/tty* & sleep 1
roslaunch mavros px4.launch & sleep 2
rosrun mavros mavcmd long 511 31 5000 0 0 0 0 0 & sleep 1
rosrun mavros mavcmd long 511 105 5000 0 0 0 0 0 & sleep 1
rosrun mavros mavcmd long 511 83 5000 0 0 0 0 0 & sleep 1
rosrun mavros mavcmd long 511 147 5000 0 0 0 0 0 & sleep 1
rosrun mavros mavcmd long 511 106 5000 0 0 0 0 0 & sleep 1

# ---- 飞行日志 ----
if [ "$LOGGER_ENABLED" = "true" ]; then
    echo "=== Starting flight logger ==="
    python3 "$SCRIPTS_DIR/flight_logger.py" &
    LOGGER_PID=$!
    LOG_STATE_FILE="$PROJECT_DIR/logs/.flight_logger_state.json"
    for i in {1..40}; do
        if [ -f "$LOG_STATE_FILE" ]; then
            LOG_SESSION_PATH=$(python3 -c "import json; print(json.load(open('$LOG_STATE_FILE')).get('session_path',''))" 2>/dev/null || echo "")
            if [ -n "$LOG_SESSION_PATH" ]; then
                echo "Log session: $LOG_SESSION_PATH"
                exec > >(tee -a "$LOG_SESSION_PATH/navigation_stdout.log") 2>&1
                break
            fi
        fi
        sleep 0.5
    done
    if [ ! -f "$LOG_STATE_FILE" ]; then
        echo "WARNING: flight_logger 初始化超时, 跳过 stdout 记录"
    fi
    echo ""
fi

# ---- 定位 & 规划 ----
if [ "$LOC_MODE" = "vio" ]; then
    # VIO 闭源 launch 仍由 closed/install 提供；当前只统一速度/加速度入口。
    roslaunch realsense2_camera rs_camera.launch & sleep 10
    roslaunch vins vins_d435.launch & sleep 5
    roslaunch diff_planner run_exp_single_vio.launch $CLOSED_PLANNER_ARGS & sleep 3
    roslaunch px4ctrl run_ctrl_vio.launch ctrl_param_file:="$CTRL_PARAM_FILE" & sleep 3
    roslaunch multipoint multipointplan_exp_vio.launch $MULTIPOINT_ARGS & sleep 2
else
    LIDAR_LAUNCH=$(python3 "$SCRIPTS_DIR/generate_configs.py" lidar)
    roslaunch faster_lio "$LIDAR_LAUNCH.launch" & sleep 8
    roslaunch ekf ekf_lidar.launch & sleep 3
    roslaunch diff_planner run_exp_single_lio.launch $CLOSED_PLANNER_ARGS & sleep 3
    roslaunch px4ctrl run_ctrl_lio.launch ctrl_param_file:="$CTRL_PARAM_FILE" & sleep 3
    roslaunch multipoint multipointplan_exp_lio.launch $MULTIPOINT_ARGS & sleep 2
fi

# ---- 公共: 可视化 ----
rospack list 2>/dev/null | grep -q '^usb_cam ' && roslaunch usb_cam usb_cam.launch & sleep 3 || echo "usb_cam 未安装, 跳过"
roslaunch diff_planner exp_rviz.launch & sleep 1

# ---- 监控面板 ----
MONITOR_ENABLED=$(python3 "$SCRIPTS_DIR/generate_configs.py" monitor)
if [ "$MONITOR_ENABLED" = "true" ]; then
    echo "=== Starting monitor dashboard ==="
    python3 "$SCRIPTS_DIR/monitor_dashboard.py" &
    MONITOR_PID=$!
fi

wait
