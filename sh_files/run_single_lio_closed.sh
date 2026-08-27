#!/bin/zsh
# =============================================================================
# LIO 单机导航启动脚本 —— 闭源版 diff_planner（算法部）
# 每次运行自动将 rosbag、终端日志和节点日志保存到递增编号目录。
# =============================================================================

set -u

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
SCRIPT_NAME="$(basename "$0")"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
OPEN_WS_DIR="$PROJECT_DIR/open"
CLOSED_WS_DIR="$PROJECT_DIR/closed"
OPEN_SETUP="$OPEN_WS_DIR/devel/setup.zsh"
CLOSED_SETUP="$CLOSED_WS_DIR/install/setup.zsh"
# 闭源规划器主程序（install 空间可执行文件，不依赖源码）
CLOSED_NODE="$CLOSED_WS_DIR/install/lib/diff_planner/diff_planner_node"

DEFAULT_LOG_BASE="$PROJECT_DIR/test_logs"
RECORD_SCRIPT="$SCRIPT_DIR/record.sh"
ENABLE_BAG=true

usage() {
    cat <<EOF
用法: $SCRIPT_NAME [选项]

选项:
  --log-base DIR  日志根目录（默认: $DEFAULT_LOG_BASE）
  --no-bag        不录制 rosbag
  -h, --help      显示帮助

每次运行保存在 <日志根目录>/<递增编号>/，其中包含：
  std_out.log / std_err.log       所有启动程序的终端输出
  diff_planner.bag                rosbag（默认启用）
  rosbag_stdout.log / rosbag_stderr.log
  meta.txt                        本次运行信息
EOF
}

prepare_log_path() {
    local log_base="$1"
    local run_number
    local candidate
    local existing
    local dir_name
    local highest_number=0

    mkdir -p "$log_base" || {
        echo "[错误] 无法创建日志根目录: $log_base"
        return 1
    }

    for existing in "$log_base"/*(N/); do
        dir_name="${existing:t}"
        if [[ "$dir_name" == <-> ]] && (( dir_name > highest_number )); then
            highest_number="$dir_name"
        fi
    done
    run_number=$(( highest_number + 1 ))

    # mkdir 是原子操作；即使两个脚本同时启动，也不会占用同一个编号。
    while true; do
        candidate="$log_base/$run_number"
        if mkdir "$candidate" 2>/dev/null; then
            break
        fi
        if [[ ! -e "$candidate" ]]; then
            echo "[错误] 无法创建本次运行目录: $candidate"
            return 1
        fi
        (( run_number++ ))
    done

    RUN_DIR="$candidate"
    export DIFF_PLANNER_LOG_PATH="$RUN_DIR/"
    export EXPLORATION_LOG_PATH="$RUN_DIR/"
}

load_bag_topics() {
    local topic
    BAG_TOPICS=()

    if [[ ! -f "$RECORD_SCRIPT" ]]; then
        echo "[错误] rosbag 话题清单不存在: $RECORD_SCRIPT"
        return 1
    fi

    # record.sh 中每个以 / 开头的参数都是一个待录制话题。
    while IFS= read -r topic; do
        BAG_TOPICS+=("$topic")
    done < <(sed -n 's/[[:space:]\\]//g; /^\//p' "$RECORD_SCRIPT")

    if (( ${#BAG_TOPICS[@]} == 0 )); then
        echo "[错误] 未能从 $RECORD_SCRIPT 读取任何 rosbag 话题。"
        return 1
    fi
}

start_background() {
    local label="$1"
    shift
    echo "[启动] $label"
    "$@" \
        > >(tee -a "$STDOUT_LOG") \
        2> >(tee -a "$STDERR_LOG" >&2) &
    PIDS+=("$!")
}

cleanup() {
    local exit_code="${1:-0}"
    local pid

    trap - EXIT HUP INT TERM
    echo "[信息] 正在停止启动链路并完成日志保存……"

    for pid in "${PIDS[@]}"; do
        if kill -0 "$pid" 2>/dev/null; then
            kill "$pid" 2>/dev/null || true
        fi
    done
    for pid in "${PIDS[@]}"; do
        wait "$pid" 2>/dev/null || true
    done

    if [[ -n "$ROSBAG_PID" ]] && kill -0 "$ROSBAG_PID" 2>/dev/null; then
        # SIGINT 会让 rosbag 正常写入索引并关闭 bag 文件。
        kill -INT "$ROSBAG_PID" 2>/dev/null || true
        wait "$ROSBAG_PID" 2>/dev/null || true
    fi

    echo "[信息] bag 和日志已保存到: $RUN_DIR"
    exit "$exit_code"
}

LOG_BASE="$DEFAULT_LOG_BASE"
while (( $# > 0 )); do
    case "$1" in
        --log-base)
            if (( $# < 2 )); then
                echo "[错误] --log-base 后必须提供目录。"
                usage
                exit 1
            fi
            LOG_BASE="$2"
            shift 2
            ;;
        --no-bag)
            ENABLE_BAG=false
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "[错误] 未知选项: $1"
            usage
            exit 1
            ;;
    esac
done

prepare_log_path "$LOG_BASE" || exit 1

STDOUT_LOG="$RUN_DIR/std_out.log"
STDERR_LOG="$RUN_DIR/std_err.log"
ROSBAG_STDOUT_LOG="$RUN_DIR/rosbag_stdout.log"
ROSBAG_STDERR_LOG="$RUN_DIR/rosbag_stderr.log"
BAG_FILE="$RUN_DIR/diff_planner.bag"
META_FILE="$RUN_DIR/meta.txt"

PIDS=()
ROSBAG_PID=""

{
    echo "time: $(date -Iseconds)"
    echo "project: $PROJECT_DIR"
    echo "open_workspace: $OPEN_WS_DIR"
    echo "closed_workspace: $CLOSED_WS_DIR"
    echo "log_path: $RUN_DIR"
    echo "enable_bag: $ENABLE_BAG"
    echo "bag_topics_source: $RECORD_SCRIPT"
} > "$META_FILE"

trap 'cleanup $?' EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM


# --- 1. 环境加载 -----------------------------------------------------------
# 顺序重要：先 open 后 closed，闭源包在 ROS_PACKAGE_PATH 中优先生效；
# 开源版同名包（diff_planner / multipoint）会被闭源版遮蔽，属预期行为。
source /opt/ros/noetic/setup.zsh
source "$OPEN_SETUP"
source "$CLOSED_SETUP"

# 闭源版部分 launch（如 VIO 版）通过 $(env DRONE_ID) 读取编号，未设置会导致
# roslaunch 报错退出；这里统一预设为 0（LIO 版固定为 0，不受影响）。
export DRONE_ID="${DRONE_ID:-0}"

echo "[信息] 闭源版 diff_planner 启动，规划器来自: $CLOSED_WS_DIR/install"
echo "[信息] 公共包（faster_lio/ekf/px4ctrl）来自: $OPEN_WS_DIR/devel"
echo "[信息] 本次 bag 和日志目录: $RUN_DIR"


# --- 2. 必需 ROS 包检查（缺失即退出） -------------------------------------
need_pkg() {
    if ! rospack find "$1" >/dev/null 2>&1; then
        echo "[错误] 找不到 ROS 包 '$1'，请检查工作空间环境配置。"
        exit 1
    fi
}
# 闭源包：必须解析到 closed/install（检查来源是否正确）
for pkg in diff_planner multipoint; do
    need_pkg "$pkg"
    pkg_path="$(rospack find "$pkg")"
    case "$pkg_path" in
        "$CLOSED_WS_DIR/install/"*) : ;;
        *)
            echo "[错误] 包 '$pkg' 解析到 '$pkg_path'，而非闭源 install 空间！"
            echo "       请确认本脚本运行环境中未提前 source 过其它包含该包的工作空间。"
            exit 1
            ;;
    esac
done
# 公共包：来自 open 工作空间或系统
for pkg in mavros faster_lio ekf px4ctrl; do
    need_pkg "$pkg"
done

if [[ "$ENABLE_BAG" == true ]]; then
    load_bag_topics || exit 1
fi


# --- 3. 启动链路（与原 run_single_lio.sh 一致） -----------------------------
echo "[启动] 设置串口权限"
{
    echo 'nv' | sudo -S chmod 777 /dev/tty*
} > >(tee -a "$STDOUT_LOG") 2> >(tee -a "$STDERR_LOG" >&2) &
PIDS+=("$!")
sleep 1

start_background "MAVROS" roslaunch mavros px4.launch
sleep 2

if [[ "$ENABLE_BAG" == true ]]; then
    echo "[启动] rosbag -> $BAG_FILE"
    rosbag record --tcpnodelay -O "$BAG_FILE" "${BAG_TOPICS[@]}" \
        > "$ROSBAG_STDOUT_LOG" \
        2> "$ROSBAG_STDERR_LOG" &
    ROSBAG_PID="$!"
    sleep 1
fi

start_background "ATTITUDE_QUATERNION 数据流" \
    rosrun mavros mavcmd long 511 31 5000 0 0 0 0 0
sleep 1
start_background "HIGHRES_IMU 数据流" \
    rosrun mavros mavcmd long 511 105 5000 0 0 0 0 0
sleep 1
start_background "ATTITUDE_TARGET 数据流" \
    rosrun mavros mavcmd long 511 83 5000 0 0 0 0 0
sleep 1
start_background "BATTERY_STATUS 数据流" \
    rosrun mavros mavcmd long 511 147 5000 0 0 0 0 0
sleep 1
start_background "LOCAL_POSITION_NED 数据流" \
    rosrun mavros mavcmd long 511 106 5000 0 0 0 0 0
sleep 1
start_background "Faster-LIO" roslaunch faster_lio mapping_mid360.launch
sleep 8
start_background "EKF" roslaunch ekf ekf_lidar.launch
sleep 3
start_background "闭源 diff_planner" roslaunch diff_planner run_exp_single_lio.launch
sleep 3
start_background "PX4 控制器" roslaunch px4ctrl run_ctrl_lio.launch
sleep 3
start_background "多点规划器" roslaunch multipoint multipointplan_exp_lio.launch
sleep 2
start_background "RViz" roslaunch diff_planner exp_rviz.launch
sleep 1

echo "[信息] 系统运行中；按 Ctrl+C 停止并完成 rosbag 写入。"
wait
