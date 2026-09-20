#ifndef _PLANNER_MANAGER_H_
#define _PLANNER_MANAGER_H_

#include <stdlib.h>

#include <optimizer/poly_traj_optimizer.h>
#include <traj_utils/DataDisp.h>
#include <plan_env/grid_map.h>
#include <traj_utils/plan_container.hpp>
#include <traj_utils/traj_stitch.hpp>
#include <ros/ros.h>
#include <traj_utils/planning_visualization.h>
#include <optimizer/poly_traj_utils.hpp>
#include <corridor_gen/corridor_generator.h>
#include <path_searching/path_search.h>
#include <plan_manage/yaw_planner.h>

namespace diff_planner
{

  // Fast Planner Manager
  // Key algorithms of mapping and planning are called

  class DiffPlannerManager
  {
    // SECTION stable
  public:
    DiffPlannerManager();
    ~DiffPlannerManager();

    EIGEN_MAKE_ALIGNED_OPERATOR_NEW

    /* main planning interface */
    void initPlanModules(ros::NodeHandle &nh, PlanningVisualization::Ptr vis = NULL);
    bool computeInitState(
        const Eigen::Vector3d &start_pt, const Eigen::Vector3d &start_vel,
        const Eigen::Vector3d &start_acc, const Eigen::Vector3d &local_target_pt,
        const Eigen::Vector3d &local_target_vel, const bool flag_polyInit,
        const bool flag_randomPolyTraj, const double &ts, poly_traj::MinJerkOpt &initMJO);
    bool computeInitStateWithPolySearch(
        const Eigen::Vector3d &start_pt, const Eigen::Vector3d &start_vel,
        const Eigen::Vector3d &start_acc, const Eigen::Vector3d &local_target_pt,
        const Eigen::Vector3d &local_target_vel, const bool flag_polyInit,
        const double &ts, poly_traj::MinJerkOpt &initMJO);
    bool reboundReplan(
        const Eigen::Vector3d &start_pt, const Eigen::Vector3d &start_vel,
        const Eigen::Vector3d &start_acc, const Eigen::Vector3d &end_pt,
        const Eigen::Vector3d &end_vel, const bool flag_polyInit,
        const bool flag_randomPolyTraj, const bool catch_goal,
        const Eigen::Vector3d &start_yaw_state,
        const bool terminal_yaw_valid = false,
        const double terminal_yaw = 0.0);
    bool planGlobalTrajWaypoints(
        const Eigen::Vector3d &start_pos, const Eigen::Vector3d &start_vel,
        const Eigen::Vector3d &start_acc, const std::vector<Eigen::Vector3d> &waypoints,
        const Eigen::Vector3d &end_vel, const Eigen::Vector3d &end_acc,
        const bool reset_local_traj = true,
        const double corner_time_scale = 1.0);
    void getLocalTarget(
        const double planning_horizen,
        const Eigen::Vector3d &start_pt, const Eigen::Vector3d &global_end_pt,
        Eigen::Vector3d &local_target_pos, Eigen::Vector3d &local_target_vel,
        bool &catch_goal);
    bool EmergencyStop(Eigen::Vector3d stop_pos, const Eigen::Vector3d &start_yaw_state);
    bool checkCollision(int drone_id);
    bool setLocalTrajFromOpt(const poly_traj::MinJerkOpt &opt, const bool catch_goal);
    void beginReplanStitch(const double replan_start_WT, const double t_cur, const double t_replan_state);
    void clearReplanStitch();
    double getReplanPassedTimeOnLocalTraj() const;
    inline double getReplanProcessStartTT() const
    {
      return replan_stitch_.enable ? replan_stitch_.replan_process_start_TT
                                   : (ros::Time::now().toSec() - traj_.local_traj.start_time);
    }
    inline const ReplanStitchInfo &getReplanStitchInfo() const { return replan_stitch_; }
    inline double getSwarmClearance(void) { return ploy_traj_opt_->get_swarm_clearance_(); }
    inline int getCpsNumPrePiece(void) { return ploy_traj_opt_->get_cps_num_prePiece_(); }
    // inline PtsChk_t getPtsCheck(void) { return ploy_traj_opt_->get_pts_check_(); }

    PlanParameters pp_;
    GridMap::Ptr grid_map_;
    TrajContainer traj_;
    corridor_gen::PolytopeVec init_sfc_;
    SfcCorridorInitData sfc_init_data_;
    bool keep_last_traj_{false};
    bool touch_goal_{false};
    ReplanStitchInfo replan_stitch_;

  private:
    PlanningVisualization::Ptr visualization_;
    PolyTrajOptimizer::Ptr ploy_traj_opt_;
    corridor_gen::CorridorGenerator::Ptr corridor_gen_;
    PathSearcher path_searcher_;
    YawPlanner yaw_planner_;
    Eigen::Vector3d current_yaw_state_{Eigen::Vector3d::Zero()};
    bool current_terminal_yaw_valid_{false};
    double current_terminal_yaw_{0.0};
    bool current_traj_uses_terminal_yaw_{false};

    int continous_failures_count_{0};

  public:
    typedef unique_ptr<DiffPlannerManager> Ptr;

    // !SECTION
  };
} // namespace diff_planner

#endif
