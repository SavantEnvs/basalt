// Fuzz the ROS bag dataset reader (include/basalt/io/dataset_io_rosbag.h),
// what basalt_vio / basalt_calibrate --dataset-type bag read: a ROS 1 bag
// (record headers, connection records, chunks -- bz2/lz4 compressed or not --,
// index and chunk-info records) parsed by rosbag_storage, then every
// sensor_msgs/Image, sensor_msgs/Imu, geometry_msgs/{Transform,Pose,Point}Stamped
// message deserialized by RosbagIO::read, and the image messages of the first
// timestamps by get_image_data().
//
// The input is written to a fresh .bag file in $TMPDIR. rosbag reports a
// malformed bag by throwing (rosbag::BagException / BagFormatException,
// ros::serialization::StreamOverrunException -- all ros::Exception, the
// library's documented error path); those are caught as "rejected".
#include <basalt/io/dataset_io.h>
#include <basalt/io/dataset_io_rosbag.h>

#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const char* tmp = getenv("TMPDIR");
  std::string path =
      std::string(tmp && *tmp ? tmp : "/tmp") + "/basalt_rosbag_XXXXXX";
  int fd = mkstemp(&path[0]);
  if (fd < 0) return 0;
  close(fd);
  {
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(data), size);
  }

  int ret = 0;
  try {
    basalt::RosbagIO io;
    io.read(path);
    basalt::VioDatasetPtr ds = io.get_data();
    const std::vector<int64_t>& ts = ds->get_image_timestamps();
    for (size_t i = 0; i < ts.size() && i < 3; i++) {
      std::vector<basalt::ImageData> imgs = ds->get_image_data(ts[i]);
      (void)imgs;
    }
  } catch (const ros::Exception&) {
    ret = -1;
  }
  unlink(path.c_str());
  return ret;
}
