// Turns the elevation layer into slope, step and cost layers.
//
// For each known cell, look at the known cells within `radius`:
//   slope : tilt of the best-fit plane through them (radians)
//   step  : highest minus lowest height among them (meters)
//   cost  : 0 = flat and easy, 1 = lethal (slope or step over its limit).
//           Below the limits it is the larger of slope/max_slope and step/max_step.
// Cells with no height, or too few known neighbors, are NaN (unknown).
//
// Note: step also picks up the slope itself. Over a 0.15 m radius, a 20 deg
// slope already reads as about 0.11 m of step, so keep max_step above that.
//
// Pure C++ (grid_map_core + Eigen), no ROS.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include <Eigen/Core>
#include <Eigen/Eigenvalues>
#include <grid_map_core/GridMap.hpp>
#include <grid_map_core/iterators/CircleIterator.hpp>
#include <grid_map_core/iterators/GridMapIterator.hpp>

#include "mapping/cost_map.hpp"

namespace mapping {

namespace layers {
inline const std::string kSlope = "slope";  // radians
inline const std::string kStep = "step";    // meters
inline const std::string kCost = "cost";    // 0..1, NaN = unknown
}  // namespace layers

struct TraversabilityParams {
  double max_slope = 20.0 * M_PI / 180.0;  // radians
  double max_step = 0.15;                  // m
  double radius = 0.15;                    // neighborhood radius (m)
  std::size_t min_cells = 4;               // known neighbors needed for a plane fit
};

inline void compute_traversability(grid_map::GridMap& map, const TraversabilityParams& p) {
  constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
  for (const std::string& layer : {layers::kSlope, layers::kStep, layers::kCost}) {
    if (!map.exists(layer)) map.add(layer, kNaN);
  }

  const grid_map::Matrix& elevation = map[layers::kElevation];
  grid_map::Matrix& slope = map[layers::kSlope];
  grid_map::Matrix& step = map[layers::kStep];
  grid_map::Matrix& cost = map[layers::kCost];

  std::vector<Eigen::Vector3d> neighbors;
  neighbors.reserve(64);

  for (grid_map::GridMapIterator it(map); !it.isPastEnd(); ++it) {
    const grid_map::Index index(*it);
    const int r = index(0), c = index(1);
    slope(r, c) = step(r, c) = cost(r, c) = kNaN;
    if (std::isnan(elevation(r, c))) continue;

    grid_map::Position center;
    map.getPosition(index, center);

    neighbors.clear();
    double z_min = std::numeric_limits<double>::infinity();
    double z_max = -z_min;
    for (grid_map::CircleIterator n(map, center, p.radius); !n.isPastEnd(); ++n) {
      const grid_map::Index ni(*n);
      const float z = elevation(ni(0), ni(1));
      if (std::isnan(z)) continue;
      grid_map::Position pos;
      map.getPosition(ni, pos);
      neighbors.emplace_back(pos.x(), pos.y(), z);
      z_min = std::min(z_min, static_cast<double>(z));
      z_max = std::max(z_max, static_cast<double>(z));
    }
    if (neighbors.size() < p.min_cells) continue;

    // Plane fit: the normal is the eigenvector with the smallest eigenvalue.
    Eigen::Vector3d mean = Eigen::Vector3d::Zero();
    for (const Eigen::Vector3d& q : neighbors) mean += q;
    mean /= static_cast<double>(neighbors.size());
    Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
    for (const Eigen::Vector3d& q : neighbors) {
      const Eigen::Vector3d d = q - mean;
      cov += d * d.transpose();
    }
    const Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> solver(cov);
    const Eigen::Vector3d normal = solver.eigenvectors().col(0);

    const double s = std::acos(std::min(1.0, std::abs(normal.z())));
    const double h = z_max - z_min;
    slope(r, c) = static_cast<float>(s);
    step(r, c) = static_cast<float>(h);
    cost(r, c) = (s > p.max_slope || h > p.max_step)
                     ? 1.0f
                     : static_cast<float>(std::max(s / p.max_slope, h / p.max_step));
  }
}

}  // namespace mapping
