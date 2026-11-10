#!/bin/zsh
# =============================================================================
# LIO 建图启动（faster_lio + ekf + rviz），不涉及规划器
# =============================================================================
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
OPEN_DIR="$PROJECT_DIR/open"
SCRIPTS_DIR="$PROJECT_DIR/scripts"
SETUP_FILE="$OPEN_DIR/devel/setup.zsh"


source /opt/ros/noetic/setup.zsh
source "$SETUP_FILE"

export DIFF_NAV_MONITOR_PROFILE="run_lio"

_cleaned=false
cleanup() {
    if $_cleaned; then return; fi
    _cleaned=true
    echo ""
    echo "=== 正在清理所有后台进程 ==="
    kill 0 2>/dev/null
    wait 2>/dev/null
    echo "=== 清理完成 ==="
}
trap cleanup EXIT INT TERM HUP


echo 'nv' | sudo -S chmod 777 /dev/tty* & sleep 1;
roslaunch mavros px4.launch & sleep 6;
rosrun mavros mavcmd long 511 105 5000 0 0 0 0 0 & sleep 1;
rosrun mavros mavcmd long 511 31 5000 0 0 0 0 0 & sleep 1;
LIDAR_TARGET=$(python3 "$SCRIPTS_DIR/generate_configs.py" lidar) || exit 1
echo "[信息] 雷达启动配置: $LIDAR_TARGET"
roslaunch faster_lio ${=LIDAR_TARGET} & sleep 5;
roslaunch ekf ekf_lidar.launch & sleep 5;
roslaunch diff_planner run_lio_rviz.launch & sleep 1;
python3 "$PROJECT_DIR/scripts/monitor_dashboard.py" lio & sleep 1;
wait;
