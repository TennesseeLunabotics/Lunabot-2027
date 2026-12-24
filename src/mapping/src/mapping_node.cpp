// Mapping node: ROS plumbing only.
//   - reads parameters
//   - subscribes to the lidar cloud, transforms each scan into the map frame (TF)
//   - on a timer: merges buffered scans -> elevation map -> traversability
//   - publishes grid_map (RViz) and an OccupancyGrid of the cost layer (Nav2)
// The actual mapping logic lives in the headers under include/mapping/.

#include <chrono>
#include <memory>
#include <string>
#include <utility>

#include <grid_map_msgs/msg/grid_map.hpp>
#include <grid_map_ros/GridMapRosConverter.hpp>
#include <nav_msgs/msg/occupancy_grid.hpp>
#include <pcl/common/transforms.h>
#include <pcl_conversions/pcl_conversions.h>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/point_cloud2.hpp>
#include <tf2/exceptions.h>
#include <tf2_eigen/tf2_eigen.hpp>
#include <tf2_ros/buffer.h>
#include <tf2_ros/transform_listener.h>

#include "mapping/cost_map.hpp"
#include "mapping/scan_buffer.hpp"
#include "mapping/traversability.hpp"

namespace mapping {

class MappingNode : public rclcpp::Node {
public:
  MappingNode() : Node("mapping_node") {
    // ---- Parameters -------------------------------------------------------
    map_frame = declare_parameter<std::string>("map_frame", "map");
    const std::string cloud_topic = declare_parameter<std::string>("cloud_topic", "unilidar/cloud");
    const std::string grid_map_topic = declare_parameter<std::string>("grid_map_topic", "cost_map");
    const std::string occupancy_topic = declare_parameter<std::string>("occupancy_topic", "traversability_grid");
    const double update_rate = declare_parameter<double>("update_rate", 5.0);
    tf_timeout = declare_parameter<double>("tf_timeout", 0.05);
    min_range = declare_parameter<double>("min_range", 0.3);
    max_range = declare_parameter<double>("max_range", 6.0);

    ElevationMapParams emp;
    emp.frame_id = map_frame;
    emp.resolution = declare_parameter<double>("resolution", emp.resolution);
    emp.length_x = declare_parameter<double>("map_length_x", emp.length_x);
    emp.length_y = declare_parameter<double>("map_length_y", emp.length_y);
    emp.center_x = declare_parameter<double>("map_center_x", emp.center_x);
    emp.center_y = declare_parameter<double>("map_center_y", emp.center_y);
    emp.min_points = static_cast<int>(declare_parameter<int>("min_points", emp.min_points));
    emp.fusion_alpha = declare_parameter<double>("fusion_alpha", emp.fusion_alpha);

    traversability.max_slope =
        declare_parameter<double>("max_slope_deg", 20.0) * M_PI / 180.0;
    traversability.max_step = declare_parameter<double>("max_step", traversability.max_step);
    traversability.radius =
        declare_parameter<double>("traversability_radius", traversability.radius);

    const double buffer_time = declare_parameter<double>("buffer_time", 1.0);

    cost_map = std::make_unique<CostMap>(emp);
    scan_buffer = std::make_unique<ScanBuffer>(buffer_time);

    // ---- TF --------------------------------------------------------------
    tf_buffer = std::make_unique<tf2_ros::Buffer>(get_clock());
    tf_listener = std::make_unique<tf2_ros::TransformListener>(*tf_buffer);  // spins its own thread

    // ---- Publishers (transient_local so late subscribers like Nav2 get the latest map) --
    const rclcpp::QoS latched = rclcpp::QoS(1).transient_local();
    grid_map_pub = create_publisher<grid_map_msgs::msg::GridMap>(grid_map_topic, latched);
    occupancy_pub = create_publisher<nav_msgs::msg::OccupancyGrid>(occupancy_topic, latched);

    // ---- Subscriber ------------------------------------------------------
    cloud_sub = create_subscription<sensor_msgs::msg::PointCloud2>(
        cloud_topic, rclcpp::SensorDataQoS(),
        std::bind(&MappingNode::cloud_callback, this, std::placeholders::_1));

    // ---- Timer -----------------------------------------------------------
    timer = create_wall_timer(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::duration<double>(1.0 / update_rate)),
        std::bind(&MappingNode::update_map, this));

    RCLCPP_INFO(get_logger(), "Mapping %.1f x %.1f m at %.3f m/cell in '%s', listening on '%s'",
                emp.length_x, emp.length_y, emp.resolution, map_frame.c_str(), cloud_topic.c_str());
  }

private:
  // Range-filters a scan in the sensor frame, transforms it to the map frame, and buffers it.
  void cloud_callback(const sensor_msgs::msg::PointCloud2::ConstSharedPtr msg) {
    geometry_msgs::msg::TransformStamped tf;
    try {
      tf = tf_buffer->lookupTransform(map_frame, msg->header.frame_id, msg->header.stamp,
                                       rclcpp::Duration::from_seconds(tf_timeout));
    } catch (const tf2::TransformException& e) {
      RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 2000, "Dropping scan, no TF: %s", e.what());
      return;
    }

    ScanBuffer::Cloud raw;
    pcl::fromROSMsg(*msg, raw);

    // Drop returns off the robot's own body (min_range) and far, noisy ones (max_range).
    const double min2 = min_range * min_range;
    const double max2 = max_range * max_range;
    ScanBuffer::Cloud filtered;
    filtered.reserve(raw.size());
    for (const pcl::PointXYZ& pt : raw.points) {
      if (!std::isfinite(pt.x) || !std::isfinite(pt.y) || !std::isfinite(pt.z)) continue;
      const double r2 = pt.x * pt.x + pt.y * pt.y + pt.z * pt.z;
      if (r2 < min2 || r2 > max2) continue;
      filtered.push_back(pt);
    }

    const Eigen::Affine3f sensor_to_map(tf2::transformToEigen(tf).matrix().cast<float>());
    ScanBuffer::Cloud in_map;
    pcl::transformPointCloud(filtered, in_map, sensor_to_map);

    scan_buffer->add(rclcpp::Time(msg->header.stamp).seconds(), std::move(in_map));
  }

  // Timer: merge the window, update the map, publish.
  void update_map() {
    const rclcpp::Time stamp = now();
    scan_buffer->prune(stamp.seconds());
    if (!scan_buffer->has_new_scans()) return;
    scan_buffer->clear_new_flag();

    const ScanBuffer::Cloud merged = scan_buffer->merged();
    if (merged.empty()) return;

    cost_map->update(merged);
    grid_map::GridMap& map = cost_map->map();
    compute_traversability(map, traversability);
    map.setTimestamp(static_cast<grid_map::Time>(stamp.nanoseconds()));

    grid_map_pub->publish(*grid_map::GridMapRosConverter::toMessage(
        map, {layers::kElevation, layers::kSlope, layers::kStep, layers::kCost}));

    nav_msgs::msg::OccupancyGrid grid;
    grid_map::GridMapRosConverter::toOccupancyGrid(map, layers::kCost, 0.0f, 1.0f, grid);
    occupancy_pub->publish(grid);
  }

  std::string map_frame;
  double tf_timeout;
  double min_range;
  double max_range;
  TraversabilityParams traversability;

  std::unique_ptr<CostMap> cost_map;
  std::unique_ptr<ScanBuffer> scan_buffer;

  std::unique_ptr<tf2_ros::Buffer> tf_buffer;
  std::unique_ptr<tf2_ros::TransformListener> tf_listener;

  rclcpp::Subscription<sensor_msgs::msg::PointCloud2>::SharedPtr cloud_sub;
  rclcpp::Publisher<grid_map_msgs::msg::GridMap>::SharedPtr grid_map_pub;
  rclcpp::Publisher<nav_msgs::msg::OccupancyGrid>::SharedPtr occupancy_pub;
  rclcpp::TimerBase::SharedPtr timer;
};

}  // namespace mapping

int main(int argc, char** argv) {
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<mapping::MappingNode>());
  rclcpp::shutdown();
  return 0;
}
