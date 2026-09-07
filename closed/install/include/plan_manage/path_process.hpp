#ifndef _DIFF_PATH_PROCESS_H_
#define _DIFF_PATH_PROCESS_H_

#include <Eigen/Eigen>
#include <algorithm>
#include <iostream>
#include <ros/ros.h>
#include <vector>
#include <cmath>
#include <limits>

namespace diff_planner
{
    inline double computePathLength(const std::vector<Eigen::Vector3d>& path) {
        if (path.size() < 2) {
            return 0.0;
        }
        double len = 0.0;
        for (size_t i = 0; i < path.size() - 1; i++) {
            len += (path[i] - path[i + 1]).norm();
        }
        return len;
    }

    // PM velocity profile from v0 at s=0 to v_end at s=total_dis (v_peak <= v_max).
    // case 1: distance insufficient for monotonic accel/decel v0 -> v_end
    // case 2: triangle profile v0 -> v_peak -> v_end (cannot reach v_max)
    // case 3: trapezoid v0 -> v_max -> cruise -> v_end
    inline void simplePMTimeAllocator(const double &a_max, const double &v_max,
                                      const double &v0, const double &v_end,
                                      const double &total_dis, const double &cur_dis,
                                      double &t, double &vel)
    {
        const double a = std::max(a_max, 1e-9);
        const double v_lim = std::max(v_max, 1e-9);
        const double v_start = std::min(std::max(0.0, v0), v_lim);
        const double v_fin = std::min(std::max(0.0, v_end), v_lim);
        const double s_total = std::max(0.0, total_dis);
        const double s = std::max(0.0, std::min(cur_dis, s_total));

        auto velFromAccel = [&](double v_init, double ds) {
            return std::sqrt(std::max(0.0, v_init * v_init + 2.0 * a * ds));
        };
        auto velFromDecel = [&](double v_init, double ds) {
            return std::sqrt(std::max(0.0, v_init * v_init - 2.0 * a * ds));
        };
        auto timeAccel = [&](double vi, double vf) {
            return std::max(0.0, (vf - vi) / a);
        };
        auto timeDecel = [&](double vi, double vf) {
            return std::max(0.0, (vi - vf) / a);
        };
        auto sAccel = [&](double vi, double vf) {
            return std::max(0.0, (vf * vf - vi * vi) / (2.0 * a));
        };
        auto sDecel = [&](double vi, double vf) {
            return std::max(0.0, (vi * vi - vf * vf) / (2.0 * a));
        };

        if (s_total <= 1e-12)
        {
            vel = v_start;
            t = 0.0;
            return;
        }

        // case 1: monotonic profile, distance insufficient to reach v_end
        if (v_start <= v_fin)
        {
            const double s_mono_req = sAccel(v_start, v_fin);
            if (s_total <= s_mono_req)
            {
                vel = velFromAccel(v_start, s);
                t = timeAccel(v_start, vel);
                return;
            }
        }
        else
        {
            const double s_mono_req = sDecel(v_start, v_fin);
            if (s_total <= s_mono_req)
            {
                vel = velFromDecel(v_start, s);
                t = timeDecel(v_start, vel);
                return;
            }
        }

        const double s_up_full = sAccel(v_start, v_lim);
        const double s_down_full = sDecel(v_lim, v_fin);
        const double s_trap_min = s_up_full + s_down_full;

        // case 3: trapezoid with cruise at v_max
        if (s_total >= s_trap_min)
        {
            const double s_cruise = s_total - s_trap_min;
            const double t_up = timeAccel(v_start, v_lim);
            const double t_cruise = s_cruise / v_lim;

            if (s <= s_up_full)
            {
                vel = velFromAccel(v_start, s);
                t = timeAccel(v_start, vel);
            }
            else if (s <= s_up_full + s_cruise)
            {
                vel = v_lim;
                t = t_up + (s - s_up_full) / v_lim;
            }
            else
            {
                const double s_in_dec = s - s_up_full - s_cruise;
                vel = velFromDecel(v_lim, s_in_dec);
                t = t_up + t_cruise + timeDecel(v_lim, vel);
            }
            return;
        }

        // case 2: triangle profile with peak velocity < v_max
        double v_peak_sq = (2.0 * a * s_total + v_start * v_start + v_fin * v_fin) / 2.0;
        v_peak_sq = std::min(v_peak_sq, v_lim * v_lim);
        v_peak_sq = std::max(v_peak_sq, std::max(v_start * v_start, v_fin * v_fin));
        const double v_peak = std::sqrt(v_peak_sq);
        const double s_to_peak = sAccel(v_start, v_peak);
        const double t_up = timeAccel(v_start, v_peak);

        if (s <= s_to_peak)
        {
            vel = velFromAccel(v_start, s);
            t = timeAccel(v_start, vel);
        }
        else
        {
            const double s_in_dec = s - s_to_peak;
            vel = velFromDecel(v_peak, s_in_dec);
            t = t_up + timeDecel(v_peak, vel);
        }
    }

    inline void simplePMTimeAllocator_v2(const double &a_max, const double &v_max,
                                         const double &v0, const double &total_dis,
                                         const double &cur_dis, double &t, double &vel)
    {
        simplePMTimeAllocator(a_max, v_max, v0, v0, total_dis, cur_dis, t, vel);
    }

    inline double interpolateGuidePathTime(const std::vector<Eigen::Vector3d> &guide_path,
                                           const std::vector<double> &guide_stamp,
                                           const double arc_len)
    {
        if (guide_path.empty() || guide_stamp.empty())
            return 0.0;
        if (arc_len <= 0.0)
            return guide_stamp.front();

        std::vector<double> cum_dis(guide_path.size(), 0.0);
        for (size_t i = 1; i < guide_path.size(); ++i)
            cum_dis[i] = cum_dis[i - 1] + (guide_path[i] - guide_path[i - 1]).norm();

        const double total_arc = cum_dis.back();
        if (arc_len >= total_arc)
            return guide_stamp.back();

        for (size_t i = 1; i < cum_dis.size(); ++i)
        {
            if (arc_len <= cum_dis[i])
            {
                const double seg = cum_dis[i] - cum_dis[i - 1];
                const double alpha = seg > 1e-9 ? (arc_len - cum_dis[i - 1]) / seg : 0.0;
                return guide_stamp[i - 1] + alpha * (guide_stamp[i] - guide_stamp[i - 1]);
            }
        }
        return guide_stamp.back();
    }

    inline double findNearestGuidePathTime(const std::vector<Eigen::Vector3d> &guide_path,
                                           const std::vector<double> &guide_stamp,
                                           const Eigen::Vector3d &query_pt,
                                           size_t &search_start_idx)
    {
        if (guide_path.empty() || guide_stamp.empty())
            return 0.0;

        const size_t n = guide_path.size();
        if (search_start_idx >= n)
            search_start_idx = n - 1;

        double best_dist_sq = std::numeric_limits<double>::max();
        double best_time = guide_stamp[search_start_idx];
        size_t best_idx = search_start_idx;

        for (size_t i = search_start_idx; i + 1 < n; ++i)
        {
            const Eigen::Vector3d &a = guide_path[i];
            const Eigen::Vector3d &b = guide_path[i + 1];
            const Eigen::Vector3d ab = b - a;
            const double ab_len_sq = ab.squaredNorm();
            double alpha = 0.0;
            if (ab_len_sq > 1e-12)
                alpha = std::max(0.0, std::min(1.0, (query_pt - a).dot(ab) / ab_len_sq));
            const Eigen::Vector3d proj = a + alpha * ab;
            const double dist_sq = (query_pt - proj).squaredNorm();
            if (dist_sq < best_dist_sq - 1e-12)
            {
                best_dist_sq = dist_sq;
                best_time = guide_stamp[i] + alpha * (guide_stamp[i + 1] - guide_stamp[i]);
                best_idx = i;
            }
        }

        const double dist_last_sq = (query_pt - guide_path.back()).squaredNorm();
        if (dist_last_sq <= best_dist_sq)
        {
            best_time = guide_stamp.back();
            best_idx = n - 1;
        }

        search_start_idx = best_idx;
        return best_time;
    }

    // Map each path vertex to the nearest point on guide_path, then diff guide_stamp for piece durations.
    // Callers should merge spatially/temporally short vertices first; the min_piece_dur floor is only a
    // numerical fallback and should rarely trigger after mergeShortPathVertices.
    inline void allocatePieceDurationsFromGuidePath(
        const std::vector<Eigen::Vector3d> &path_vertices,
        const std::vector<Eigen::Vector3d> &guide_path,
        const std::vector<double> &guide_stamp,
        Eigen::VectorXd &piece_dur_vec,
        const double min_piece_dur = 0.01)
    {
        const int piece_nums = static_cast<int>(path_vertices.size()) - 1;
        if (piece_nums < 1)
            return;
        if (guide_path.empty() || guide_stamp.empty() ||
            guide_path.size() != guide_stamp.size())
        {
            ROS_WARN("[DiffPlanner] allocatePieceDurationsFromGuidePath: guide_path/stamp mismatch");
            return;
        }

        piece_dur_vec.resize(piece_nums);
        std::vector<double> vertex_times(path_vertices.size());
        size_t search_start = 0;
        vertex_times[0] = guide_stamp.front();
        for (size_t i = 1; i < path_vertices.size(); ++i)
        {
            vertex_times[i] =
                findNearestGuidePathTime(guide_path, guide_stamp, path_vertices[i], search_start);
            if (vertex_times[i] < vertex_times[i - 1] + 1e-9)
            {
                const double dist = (path_vertices[i] - path_vertices[i - 1]).norm();
                // Prefer distance-based floor over inventing equal-time fragments.
                vertex_times[i] = vertex_times[i - 1] + std::max(min_piece_dur, dist / 2.0);
            }
        }

        for (int i = 0; i < piece_nums; ++i)
            piece_dur_vec(i) = std::max(min_piece_dur, vertex_times[i + 1] - vertex_times[i]);
    }

    // Drop intermediate path_vertices that are too close in space or have almost no guide_t progress.
    // Always keeps front/back. Returns number of removed points.
    // Note: callers should call fillPathVerticesToMinPieces(..., 2) afterwards if needed.
    inline int mergeShortPathVertices(std::vector<Eigen::Vector3d> &path_vertices,
                                      const std::vector<Eigen::Vector3d> &guide_path,
                                      const std::vector<double> &guide_stamp,
                                      const double merge_eps,
                                      const double min_dt = 0.05)
    {
        if (path_vertices.size() <= 2)
            return 0;

        const Eigen::Vector3d goal = path_vertices.back();
        const Eigen::Vector3d start = path_vertices.front();
        // Cap eps so a geometric midpoint on a short start→goal segment is not always deleted.
        const double path_span = (goal - start).norm();
        const double eps = (path_span > 1e-3)
                               ? std::min(merge_eps, 0.35 * path_span)
                               : merge_eps;

        std::vector<Eigen::Vector3d> merged;
        merged.reserve(path_vertices.size());
        merged.push_back(start);

        size_t search_start = 0;
        double last_t = 0.0;
        const bool have_stamp = !guide_path.empty() && !guide_stamp.empty() &&
                                guide_path.size() == guide_stamp.size();
        if (have_stamp)
            last_t = guide_stamp.front();

        for (size_t i = 1; i + 1 < path_vertices.size(); ++i)
        {
            const Eigen::Vector3d &pt = path_vertices[i];
            if ((pt - merged.back()).norm() < eps)
                continue;
            if ((pt - goal).norm() < eps)
                continue;

            if (have_stamp)
            {
                const double t =
                    findNearestGuidePathTime(guide_path, guide_stamp, pt, search_start);
                if (t < last_t + min_dt)
                    continue;
                last_t = t;
            }
            merged.push_back(pt);
        }

        if (merged.size() == 1 || (goal - merged.back()).norm() > 1e-9)
            merged.push_back(goal);

        const int removed = static_cast<int>(path_vertices.size()) - static_cast<int>(merged.size());
        path_vertices.swap(merged);
        if (removed > 0)
            ROS_INFO("[DiffPlanner] mergeShortPathVertices removed %d pts (remain %lu, eps=%.3f, min_dt=%.3f)",
                     removed, path_vertices.size(), eps, min_dt);
        return removed;
    }

    inline void logPathVerticesAndPieceDurations(
        const std::string &tag,
        const std::vector<Eigen::Vector3d> &path_vertices,
        const std::vector<Eigen::Vector3d> &guide_path,
        const std::vector<double> &guide_stamp,
        const Eigen::VectorXd &piece_dur_vec)
    {
        const int piece_nums = static_cast<int>(piece_dur_vec.size());
        ROS_INFO("[DiffPlanner][%s] path_vertices: %lu pts, piece_nums=%d",
                 tag.c_str(), path_vertices.size(), piece_nums);

        if (guide_path.size() != guide_stamp.size())
        {
            ROS_WARN("[DiffPlanner][%s] guide_path/stamp size mismatch: %lu vs %lu",
                     tag.c_str(), guide_path.size(), guide_stamp.size());
        }

        std::vector<double> vertex_times(path_vertices.size(), 0.0);
        if (!guide_path.empty() && !guide_stamp.empty() && guide_path.size() == guide_stamp.size())
        {
            size_t search_start = 0;
            vertex_times[0] = guide_stamp.front();
            for (size_t i = 1; i < path_vertices.size(); ++i)
            {
                vertex_times[i] = findNearestGuidePathTime(
                    guide_path, guide_stamp, path_vertices[i], search_start);
            }
        }

        for (size_t i = 0; i < path_vertices.size(); ++i)
        {
            const Eigen::Vector3d &pt = path_vertices[i];
            if (i < vertex_times.size())
            {
                ROS_INFO("[DiffPlanner][%s]   v[%zu]: (%.3f, %.3f, %.3f), guide_t=%.3f s",
                         tag.c_str(), i, pt.x(), pt.y(), pt.z(), vertex_times[i]);
            }
            else
            {
                ROS_INFO("[DiffPlanner][%s]   v[%zu]: (%.3f, %.3f, %.3f)",
                         tag.c_str(), i, pt.x(), pt.y(), pt.z());
            }
        }

        double cum_t = 0.0;
        for (int i = 0; i < piece_nums; ++i)
        {
            const double dt = piece_dur_vec(i);
            cum_t += dt;
            const double expected_dt =
                (i + 1 < static_cast<int>(vertex_times.size()))
                    ? (vertex_times[i + 1] - vertex_times[i])
                    : dt;
            ROS_INFO("[DiffPlanner][%s]   piece[%d]: dt=%.3f s, cum_t=%.3f s, guide_dt=%.3f s",
                     tag.c_str(), i, dt, cum_t, expected_dt);
        }
        ROS_INFO("[DiffPlanner][%s]   piece_dur_vec sum=%.3f s, guide_stamp span=%.3f s",
                 tag.c_str(), cum_t,
                 guide_stamp.empty() ? 0.0 : (guide_stamp.back() - guide_stamp.front()));
    }

    inline void appendIfDistinct(std::vector<Eigen::Vector3d> &path, const Eigen::Vector3d &pt,
                                 const double eps = 1e-3)
    {
        if (path.empty() || (pt - path.back()).norm() > eps)
            path.emplace_back(pt);
    }

    inline std::vector<Eigen::Vector3d> samplePathInnerPointsAtStep(
        const std::vector<Eigen::Vector3d> &path, const double step)
    {
        std::vector<Eigen::Vector3d> inner_pts;
        if (path.size() < 2 || step <= 1e-9)
            return inner_pts;

        std::vector<double> cum_dis(path.size(), 0.0);
        for (size_t i = 1; i < path.size(); ++i)
            cum_dis[i] = cum_dis[i - 1] + (path[i] - path[i - 1]).norm();

        const double total = cum_dis.back();
        if (total <= step + 1e-6)
            return inner_pts;

        const int piece_num = static_cast<int>(std::ceil(total / step));
        const double avg_step = total / static_cast<double>(piece_num);
        for (int k = 1; k < piece_num; ++k)
        {
            const double target_s = k * avg_step;
            size_t seg_i = 1;
            while (seg_i < path.size() && cum_dis[seg_i] < target_s - 1e-6)
                ++seg_i;
            if (seg_i >= path.size())
                break;
            const double seg_len = cum_dis[seg_i] - cum_dis[seg_i - 1];
            const double alpha = seg_len > 1e-9 ? (target_s - cum_dis[seg_i - 1]) / seg_len : 0.0;
            inner_pts.push_back(path[seg_i - 1] + alpha * (path[seg_i] - path[seg_i - 1]));
        }
        return inner_pts;
    }

    inline Eigen::Vector3d samplePathMidpoint(const std::vector<Eigen::Vector3d> &path)
    {
        if (path.empty())
            return Eigen::Vector3d::Zero();
        if (path.size() == 1)
            return path.front();

        const double total = computePathLength(path);
        if (total <= 1e-6)
            return path[path.size() / 2];

        const std::vector<Eigen::Vector3d> inner_pts =
            samplePathInnerPointsAtStep(path, total * 0.5);
        if (!inner_pts.empty())
            return inner_pts.front();
        return path[path.size() / 2];
    }

    inline void fillPathVerticesToMinPieces(std::vector<Eigen::Vector3d> &path_vertices,
                                            const std::vector<Eigen::Vector3d> &ref_path,
                                            const int min_piece_nums)
    {
        if (min_piece_nums < 1 || path_vertices.size() < 2 || ref_path.size() < 2)
            return;

        const Eigen::Vector3d goal = path_vertices.back();
        if (static_cast<int>(path_vertices.size()) - 1 >= min_piece_nums)
            return;

        const Eigen::Vector3d start = path_vertices.front();
        path_vertices.clear();
        path_vertices.push_back(start);

        const double ref_len = computePathLength(ref_path);
        if (ref_len > 1e-6 && min_piece_nums > 1)
        {
            const std::vector<Eigen::Vector3d> inner_pts =
                samplePathInnerPointsAtStep(ref_path, ref_len / static_cast<double>(min_piece_nums));
            for (const Eigen::Vector3d &pt : inner_pts)
                appendIfDistinct(path_vertices, pt);
        }
        else if (min_piece_nums > 1)
        {
            appendIfDistinct(path_vertices, 0.5 * (start + goal));
        }

        while (static_cast<int>(path_vertices.size()) - 1 < min_piece_nums)
        {
            const double alpha =
                static_cast<double>(path_vertices.size()) / static_cast<double>(min_piece_nums + 1);
            appendIfDistinct(path_vertices, start + alpha * (goal - start));
        }
        appendIfDistinct(path_vertices, goal);
    }

    inline void extendGuideStampWithPM(const std::vector<Eigen::Vector3d> &guide_path,
                                       const Eigen::Vector3d &pm_start_pt,
                                       const size_t pm_start_idx,
                                       const double a_max, const double v_max,
                                       const double v0, const double v_end,
                                       const double pm_total_dis,
                                       std::vector<double> &stamps)
    {
        if (pm_start_idx >= guide_path.size())
            return;

        double time_stamp = stamps.empty() ? 0.0 : stamps.back();
        double prev_t = 0.0;
        double traveled = 0.0;
        Eigen::Vector3d last_pt = pm_start_pt;
        for (size_t i = pm_start_idx; i < guide_path.size(); ++i)
        {
            traveled += (guide_path[i] - last_pt).norm();
            last_pt = guide_path[i];
            double cur_t = 0.0, vel = 0.0;
            simplePMTimeAllocator(a_max * 0.5, v_max * 0.5, v0, v_end, pm_total_dis, traveled, cur_t, vel);
            time_stamp += cur_t - prev_t;
            prev_t = cur_t;
            stamps.push_back(time_stamp);
        }
    }

    inline void appendPathPointsWithPMTime(const std::vector<Eigen::Vector3d> &append_pts,
                                           const Eigen::Vector3d &from_pt,
                                           const double a_max, const double v_max,
                                           const double v0, const double v_end,
                                           const double pm_total_dis,
                                           std::vector<Eigen::Vector3d> &path,
                                           std::vector<double> &stamps)
    {
        if (append_pts.empty())
            return;

        double a_star_dis = (append_pts.front() - from_pt).norm();
        for (size_t i = 1; i < append_pts.size(); ++i)
            a_star_dis += (append_pts[i] - append_pts[i - 1]).norm();

        const double total_dis = std::max(pm_total_dis, a_star_dis);

        double time_stamp = stamps.empty() ? 0.0 : stamps.back();
        double prev_t = 0.0;
        double traveled = 0.0;
        Eigen::Vector3d last_pt = from_pt;
        for (size_t i = 0; i < append_pts.size(); ++i)
        {
            traveled += (append_pts[i] - last_pt).norm();
            last_pt = append_pts[i];
            double cur_t = 0.0, vel = 0.0;
            simplePMTimeAllocator(a_max, v_max, v0, v_end, total_dis, traveled, cur_t, vel);
            time_stamp += cur_t - prev_t;
            prev_t = cur_t;
            path.emplace_back(append_pts[i]);
            stamps.emplace_back(time_stamp);
        }
    }

    inline void allocatePieceDurationsPM(const std::vector<Eigen::Vector3d> &path_vertices,
                                         const double a_max, const double v_max,
                                         const double v0, const double v_end,
                                         Eigen::VectorXd &piece_dur_vec,
                                         const double min_piece_dur = 0.01)
    {
        const int piece_nums = static_cast<int>(path_vertices.size()) - 1;
        if (piece_nums < 1)
            return;

        piece_dur_vec.resize(piece_nums);
        std::vector<double> cum_dis(path_vertices.size(), 0.0);
        double total_dis = 0.0;
        for (size_t i = 1; i < path_vertices.size(); ++i)
        {
            total_dis += (path_vertices[i] - path_vertices[i - 1]).norm();
            cum_dis[i] = total_dis;
        }

        for (int i = 0; i < piece_nums; ++i)
        {
            double t0 = 0.0, t1 = 0.0, vel_dummy = 0.0;
            simplePMTimeAllocator(a_max, v_max, v0, v_end, total_dis, cum_dis[i], t0, vel_dummy);
            simplePMTimeAllocator(a_max, v_max, v0, v_end, total_dis, cum_dis[i + 1], t1, vel_dummy);
            piece_dur_vec(i) = std::max(min_piece_dur, t1 - t0);
        }
    }

  // Warmup segment: time from previous trajectory stamps on guide_path.
  // A* + tail segment: PM with pm_v0 / pm_v_end on chord distance beyond warmup_arc_len.
    inline void allocatePieceDurationsWarmupAndPM(
        const std::vector<Eigen::Vector3d> &path_vertices,
        const double warmup_arc_len,
        const std::vector<Eigen::Vector3d> &guide_path,
        const std::vector<double> &guide_stamp,
        const double a_max, const double v_max,
        const double pm_v0, const double pm_v_end,
        const double pm_total_dis,
        Eigen::VectorXd &piece_dur_vec,
        const double min_piece_dur = 0.01)
    {
        const int piece_nums = static_cast<int>(path_vertices.size()) - 1;
        if (piece_nums < 1)
            return;

        piece_dur_vec.resize(piece_nums);
        std::vector<double> cum_dis(path_vertices.size(), 0.0);
        for (size_t i = 1; i < path_vertices.size(); ++i)
            cum_dis[i] = cum_dis[i - 1] + (path_vertices[i] - path_vertices[i - 1]).norm();

        const double pm_total = std::max(0.0, pm_total_dis);
        const bool use_warmup = warmup_arc_len > 1e-6 &&
                                !guide_path.empty() && guide_stamp.size() == guide_path.size();

        for (int i = 0; i < piece_nums; ++i)
        {
            const double s0 = cum_dis[i];
            const double s1 = cum_dis[i + 1];
            double dur = min_piece_dur;

            if (use_warmup && s1 <= warmup_arc_len + 1e-6)
            {
                const double t0 = interpolateGuidePathTime(guide_path, guide_stamp, s0);
                const double t1 = interpolateGuidePathTime(guide_path, guide_stamp, s1);
                dur = std::max(min_piece_dur, t1 - t0);
            }
            else if (!use_warmup || s0 >= warmup_arc_len - 1e-6)
            {
                const double pm_s0 = std::max(0.0, s0 - warmup_arc_len);
                const double pm_s1 = std::max(0.0, s1 - warmup_arc_len);
                double t0 = 0.0, t1 = 0.0, vel_dummy = 0.0;
                simplePMTimeAllocator(a_max, v_max, pm_v0, pm_v_end, pm_total, pm_s0, t0, vel_dummy);
                simplePMTimeAllocator(a_max, v_max, pm_v0, pm_v_end, pm_total, pm_s1, t1, vel_dummy);
                dur = std::max(min_piece_dur, t1 - t0);
            }
            else
            {
                const double t_w0 = interpolateGuidePathTime(guide_path, guide_stamp, s0);
                const double t_w1 = interpolateGuidePathTime(guide_path, guide_stamp, warmup_arc_len);
                const double pm_s1 = std::max(0.0, s1 - warmup_arc_len);
                double t_pm1 = 0.0, vel_dummy = 0.0;
                simplePMTimeAllocator(a_max, v_max, pm_v0, pm_v_end, pm_total, pm_s1, t_pm1, vel_dummy);
                dur = std::max(min_piece_dur, (t_w1 - t_w0) + t_pm1);
            }

            piece_dur_vec(i) = dur;
        }
    }

}

#endif
