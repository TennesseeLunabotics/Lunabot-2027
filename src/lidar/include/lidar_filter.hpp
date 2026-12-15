#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/detail/point_cloud2__struct.hpp>
#include <sensor_msgs/msg/point_cloud2.hpp>

class LidarFilter : public rclcpp::Node {
    public:
        LidarFilter();
    private:
        void filter_callback(const sensor_msgs::msg::PointCloud2::ConstSharedPtr);
        rclcpp::Subscription<sensor_msgs::msg::PointCloud2>::SharedPtr lidar_subscription;
};
