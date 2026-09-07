#ifndef DIFF_PLANNER_TRAJECTORY_VISUALIZER_H
#define DIFF_PLANNER_TRAJECTORY_VISUALIZER_H

#include <ros/ros.h>
#include <traj_utils/MINCOTraj.h>
#include <visualization_msgs/Marker.h>
#include <visualization_msgs/MarkerArray.h>
#include <optimizer/poly_traj_utils.hpp>

#include <Eigen/Eigen>
#include <mutex>
#include <string>
#include <vector>
#include <memory>

class DroneTrajectoryBuffer
{
public:
  explicit DroneTrajectoryBuffer(int drone_id) : drone_id_(drone_id) {}

  void addTrajectory(const traj_utils::MINCOTraj &traj)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    latest_ = traj;
    has_traj_ = true;
  }

  bool getLatestTrajectory(traj_utils::MINCOTraj &traj) const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!has_traj_)
      return false;
    traj = latest_;
    return true;
  }

  int getDroneId() const { return drone_id_; }

private:
  int drone_id_;
  traj_utils::MINCOTraj latest_;
  bool has_traj_{false};
  mutable std::mutex mutex_;
};

class TrajectoryVisualizer
{
public:
  TrajectoryVisualizer(ros::NodeHandle &nh, ros::NodeHandle &nh_private);

private:
  void trajCallback(const traj_utils::MINCOTraj::ConstPtr &msg);
  void updateCallback(const ros::TimerEvent &e);

  std::vector<geometry_msgs::Point> sampleTrajectory(const poly_traj::Trajectory &trajectory,
                                                     double interval) const;
  visualization_msgs::Marker createTrajectoryMarker(const std::vector<geometry_msgs::Point> &points,
                                                    int drone_id) const;
  visualization_msgs::Marker createPointsMarker(const std::vector<geometry_msgs::Point> &points,
                                                int drone_id) const;
  visualization_msgs::Marker createPointMarker(const geometry_msgs::Point &point, int drone_id,
                                                 const std::string &type,
                                                 const std::vector<double> &color) const;

  ros::NodeHandle nh_;
  ros::NodeHandle nh_private_;
  ros::Subscriber bridge_traj_sub_;
  ros::Subscriber local_traj_sub_;
  ros::Publisher marker_pub_;
  ros::Timer update_timer_;

  std::vector<std::shared_ptr<DroneTrajectoryBuffer>> drone_buffers_;

  int num_drones_{5};
  std::string bridge_topic_;
  std::string local_topic_;
  std::string output_topic_;
  double update_rate_{0.2};
  double sample_interval_{0.2};

  std::vector<std::vector<double>> colors_;
};

#endif
