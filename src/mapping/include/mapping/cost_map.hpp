//TODO: discuss centering of map
//      transforming lidar points: which frme to transform by?
//




// World-fixed elevation map for navigation.
//
// Binning: every point of the merged cloud (already in the map frame) is
//          dropped into the grid cell under it, and each cell averages its z.
// Fusion:  cells with at least `min_points` points blend that average into
//          the stored height with an exponential moving average. Cells the
//          lidar can't currently see keep their last height.
//
// Pure C++ (grid_map_core + PCL), no ROS, so it can be unit tested on its own.
#pragma once

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include <Eigen/Core>
#include <grid_map_core/GridMap.hpp>
#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

namespace mapping {

namespace layers {
inline const std::string kElevation = "elevation";   // fused height (m), NaN = unknown
inline const std::string kPointCount = "points";     // points that hit the cell in the latest update
}  // namespace layers


struct CostMapParams {
  std::string frame_id = "map";
  //Map dimensions
  double length_x = 12.0;    // m
  double length_y = 12.0;    // m
  //Cell size
  double resolution = 0.05;  // m per cell
  //Discuss map centering later
  double center_x = 0.0;     // map center in frame_id (m)
  double center_y = 0.0;
  int min_points = 3;        // points a cell needs before its height is trusted
  double fusion_alpha = 0.5; // weight of the new measurement: 1.0 = overwrite, 0.1 = slow/smooth
};

// Builds an empty GridMap covering a rectangular area centered on `center`.
//   length_x / length_y : map size in meters
//   resolution          : cell size in meters
//   frame_id            : TF frame the map is expressed in
inline grid_map::GridMap make_grid_map(double length_x,
                                       double length_y,
                                       double resolution,
                                       const std::string& frame_id = "map",
                                       const grid_map::Position& center = grid_map::Position(0.0, 0.0),
                                       const std::vector<std::string>& layers = {"elevation"})
{
  grid_map::GridMap map(layers);
  map.setFrameId(frame_id);
  map.setGeometry(grid_map::Length(length_x, length_y), resolution, center);

  // Cells start uninitialized; mark every layer as unknown (NaN) until data arrives.
  for (const std::string& layer : layers) {
    map[layer].setConstant(NAN);
  }

  return map;
}

//where does config come from?
//what is it?
class CostMap {
public:
  explicit CostMap(const CostMapParams& config)
      : params(config),
        grid(make_grid_map(config.length_x, config.length_y, config.resolution, config.frame_id,
                           grid_map::Position(config.center_x, config.center_y),
                           {layers::kElevation, layers::kPointCount})) {}

  // Bins `cloud` (map frame) into the grid and fuses it into the elevation
  // layer. Returns how many cells were updated.
  std::size_t update(const pcl::PointCloud<pcl::PointXYZ>& cloud) {
    const grid_map::Size size = grid.getSize();
    Eigen::MatrixXf sum = Eigen::MatrixXf::Zero(size(0), size(1));
    Eigen::MatrixXi count = Eigen::MatrixXi::Zero(size(0), size(1));

    // Binning
    grid_map::Index index;
    for (const pcl::PointXYZ& pt : cloud.points) {
      if (!std::isfinite(pt.x) || !std::isfinite(pt.y) || !std::isfinite(pt.z)) continue;
      if (!grid.getIndex(grid_map::Position(pt.x, pt.y), index)) continue;  // outside the map
      sum(index(0), index(1)) += pt.z;
      count(index(0), index(1)) += 1;
    }

    // Fusion
    grid_map::Matrix& elevation = grid[layers::kElevation];
    grid_map::Matrix& points = grid[layers::kPointCount];
    points = count.cast<float>();

    const float alpha = static_cast<float>(params.fusion_alpha);
    std::size_t updated = 0;
    for (Eigen::Index r = 0; r < size(0); ++r) {
      for (Eigen::Index c = 0; c < size(1); ++c) {
        if (count(r, c) < params.min_points) continue;
        const float measured = sum(r, c) / static_cast<float>(count(r, c));
        float& height = elevation(r, c);
        height = std::isnan(height) ? measured : alpha * measured + (1.0f - alpha) * height;
        ++updated;
      }
    }
    return updated;
  }

  grid_map::GridMap& map() { return grid; }
  const grid_map::GridMap& map() const { return grid; }
  const CostMapParams& get_params() const { return params; }

private:
  CostMapParams params;
  grid_map::GridMap grid;
};

}  // namespace mapping
