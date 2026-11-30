# Lunabot Startup Guide

Every command you need for connecting and starting the Lunabot (also for viewing any data from it.
**If anything is missing or incorrect, PLEASE add to this file. There are only RVIZ2 centered commands in currently.**

---

## 1. Connecting to the robot

(NOTE: You must be on the same network to publish and receive between 2 devices with Ros2):

If your laptop and the Lunabot are **not on the router's network** (ex. ut-open), use the following command, and input the appropriate password:

```bash
ssh lunabot@lunabot-2.nomads.utk.edu
```

If your laptop and the Lunabot are on the **router's network** (currently `Team_30`), use the following command, and input the appropriate password:

```bash
ssh lunabot@ubuntu.local
```

If the bot is not currently connected to the router, use the following commands via ut-open (applies to laptop terminal and Lunabot Jetson Nano):

```bash
nmcli device wifi list
```
Once you see **Team_30** listed,

```
nmcli devicec wifi connect Team_30
```
Then input the appropriate password.

---

## 2. Starting the robot (on the Jetson, over SSH)

Run these commands in **every new SSH terminal**:

```bash
source /opt/ros/humble/setup.bash                          # source ROS 2 Humble
source ~/lunabot-2027.2/Lunabot-2027/install/setup.bash    # source our built code
```

Then start the LiDAR and SLAM:

```bash
ros2 launch lunabot_bringup lidar.launch.py    # Use one of the launch.py files
```

> `lidar.launch.py` will likely be merged with launch.py into one launch file soon. This will be updated to match.
>
> **`launch.py` can move the robot. Put the Lunabot on blocks before running it to avoid accidents.**

---

## 3. Set up the laptop

Run these in **every new laptop terminal**:

```bash
source /opt/ros/humble/setup.bash    # load ROS 2 Humble
export ROS_DOMAIN_ID=1               # must match the robot (see below)
```

### The domain ID must match

ROS 2 only connects machines on the same network with the same `ROS_DOMAIN_ID`. **The robot uses `1`.** Check both machines with:

```bash
echo $ROS_DOMAIN_ID
```

To set it manually:

```bash
export ROS_DOMAIN_ID=1
```

Then restart daemon,

```bash
ros2 daemon stop
```
Anything previously running from this terminal must be reset (sourcing, etc.)

### Check that the laptop can see the robot

Run this on **both the robot and the laptop**. The lists should match
(`/unilidar/cloud`, `/scan`, `/map`, ...):

```bash
ros2 topic list
```

---

## 4. View data in RViz (on the laptop)

```bash
rviz2
```

> Use `rviz2`, not `rviz`. `rviz` is the ROS 1 version and will say it can't contact a "ROS master".

> Also, make sure rviz2 is downloaded under the ros2 humble folder.

### Show the data

1. Click **Add** (bottom left) → **By topic** tab.
2. Pick what to show:

   | Topic             | Display type | What it is                    |
   |-------------------|--------------|-------------------------------|
   | `/unilidar/cloud` | PointCloud2  | Raw 3D LiDAR points           |
   | `/scan`           | LaserScan    | 2D scan sent to SLAM          |
   | `/map`            | Map          | SLAM's map                    |
   | (By display type) | TF           | Coordinate frames             |

3. Set **Global Options (top left) → Fixed Frame**:
   - `map` to view the SLAM map
   - `unilidar_lidar` to view raw LiDAR data with no transforms

> Known issue: the LiDAR hangs upside down, but no transform says so yet,
> so the cloud appears tilted below the grid when Fixed Frame is `map`.

---

## Rebuilding the code (on the Jetson)

Only needed after pulling or changing code:

```bash
cd ~/lunabot-2027.2/Lunabot-2027
source /opt/ros/humble/setup.bash
bash build.sh                  # deletes build/ install/ log/ and rebuilds everything
source install/setup.bash
```

---
