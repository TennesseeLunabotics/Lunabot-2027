// Sliding time window of lidar scans that have already been transformed into
// the map frame. One lidar message is sparse, so merging the last ~1 s of them
// gives each map cell enough points to estimate its height.
//
// Pure C++/PCL with no ROS types, so it can be unit tested on its own.
#pragma once

#include <cstddef>
#include <deque>
#include <utility>

#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

namespace mapping {

class ScanBuffer {
public:
  using Cloud = pcl::PointCloud<pcl::PointXYZ>;

  explicit ScanBuffer(double window_seconds) : window(window_seconds) {}

  // Adds a scan stamped at `stamp` (seconds). Scans are expected in roughly
  // increasing time order, which is how they arrive from the lidar.
  void add(double stamp, Cloud cloud) {
    scans.push_back(Scan{stamp, std::move(cloud)});
    has_new = true;
  }

  // Drops every scan older than `now - window`.
  void prune(double now) {
    while (!scans.empty() && scans.front().stamp < now - window) {
      scans.pop_front();
    }
  }

  // All buffered scans concatenated into one cloud.
  Cloud merged() const {
    std::size_t total = 0;
    for (const Scan& scan : scans) total += scan.cloud.size();

    Cloud out;
    out.reserve(total);
    for (const Scan& scan : scans) out += scan.cloud;
    return out;
  }

  // True if a scan was added since the last clear_new_flag(). Lets the node
  // skip map updates when the lidar has gone quiet.
  bool has_new_scans() const { return has_new; }
  void clear_new_flag() { has_new = false; }

  std::size_t size() const { return scans.size(); }
  bool empty() const { return scans.empty(); }
  void clear() { scans.clear(); has_new = false; }

private:
  struct Scan {
    double stamp;
    Cloud cloud;
  };

  double window;
  std::deque<Scan> scans;
  bool has_new = false;
};

}  // namespace mapping
