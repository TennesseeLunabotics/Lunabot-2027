#include "lidar_filter.hpp"

// TODO setup constructor to subscribe to lidar node
LidarFilter::LidarFilter() : Node("lidar_filter") {

    // TODO subscribe to lidar node in constructor
    lidar_subscription = this->create_subscription<sensor_msgs::msg::PointCloud2> (
            "unilidar/cloud",
            10,
            std::bind(&LidarFilter::filter_callback, this, std::placeholders::_1)
            );
}

void LidarFilter::filter_callback(const sensor_msgs::msg::PointCloud2::ConstSharedPtr lidar_data) {
    (void)lidar_data; 
}



int main(){
    return 0;
}

