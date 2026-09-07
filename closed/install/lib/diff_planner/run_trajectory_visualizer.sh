#!/usr/bin/env bash
set -euo pipefail

NUM_DRONES="${NUM_DRONES:-5}"
BRIDGE_TOPIC="${BRIDGE_TOPIC:-/bridge/broadcast_traj_from_planner}"
LOCAL_TOPIC="${LOCAL_TOPIC:-/broadcast_traj_from_planner}"
OUTPUT_TOPIC="${OUTPUT_TOPIC:-/trajectory_visualization}"

if [ -f "/home/glq/Education_Product_Line/unknown_diff_planner/devel/setup.bash" ]; then
  # shellcheck disable=SC1091
  source "/home/glq/Education_Product_Line/unknown_diff_planner/devel/setup.bash"
elif [ -f "devel/setup.bash" ]; then
  # shellcheck disable=SC1091
  source "devel/setup.bash"
else
  echo "[run_trajectory_visualizer] 未找到 devel/setup.bash，请先 catkin_make" >&2
  exit 1
fi

exec roslaunch diff_planner run_trajectory_visualizer.launch \
  num_drones:="${NUM_DRONES}" \
  bridge_topic:="${BRIDGE_TOPIC}" \
  local_topic:="${LOCAL_TOPIC}" \
  output_topic:="${OUTPUT_TOPIC}" \
  "$@"
