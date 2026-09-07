#ifndef _DIFF_YAW_PLANNER_H_
#define _DIFF_YAW_PLANNER_H_

#include <optimizer/poly_traj_utils.hpp>
#include <ros/ros.h>

namespace diff_planner
{

  class YawPlanner
  {
  public:
    struct Problem
    {
      Eigen::Vector3d head_state{Eigen::Vector3d::Zero()}; // yaw, yaw rate, yaw acceleration
      double max_yaw_rate{3.14};
      bool use_terminal_yaw{false};
      double terminal_yaw{0.0};
      poly_traj::Trajectory pos_traj;
    };

    bool solve(const Problem &problem, poly_traj::Trajectory &yaw_traj) const;

  private:
    void allocateTimes(double duration, double planning_yaw_rate,
                       double side_time_scale, Eigen::VectorXd &times) const;
    void allocateWaypoints(const Problem &problem, const Eigen::VectorXd &times,
                           double planning_yaw_rate, Eigen::MatrixXd &waypoints,
                           double &tail_yaw) const;
    double sampleTangentYaw(const poly_traj::Trajectory &traj, double t,
                            double fallback_yaw) const;
    double maxAbsYawRate(const poly_traj::Trajectory &traj) const;
    static double unwrapNear(double reference, double yaw);
  };

} // namespace diff_planner

#endif
