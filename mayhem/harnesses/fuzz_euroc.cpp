// Fuzz the EuRoC dataset reader (include/basalt/io/dataset_io_euroc.h), what
// basalt_vio --dataset-type euroc reads: cam0 timestamps/image list, IMU csv,
// ground-truth state csv, exposure csv, and the referenced camera image
// (decoded by cv::imread and converted to 16 bit).
//
// The input is split on the line "#--\n" into up to five parts, written to a
// fresh EuRoC tree in $TMPDIR:
//   0 mav0/cam0/data.csv   1 mav0/imu0/data.csv
//   2 mav0/state_groundtruth_estimate0/data.csv   3 mav0/cam0/exposure.csv
//   4 mav0/cam0/data/img.png  (and mav0/cam1/data/img.png)
// then EurocIO::read(dir) and get_image_data() for the first timestamps.
#include <basalt/io/dataset_io.h>
#include <basalt/io/dataset_io_euroc.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace fs = basalt::fs;
namespace {
void writeFile(const std::string& p, const std::string& s) {
  std::ofstream f(p, std::ios::binary);
  f << s;
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string in(reinterpret_cast<const char*>(data), size);
  std::vector<std::string> parts;
  size_t pos = 0;
  while (parts.size() < 4) {
    size_t next = in.find("#--\n", pos);
    if (next == std::string::npos) break;
    parts.push_back(in.substr(pos, next - pos));
    pos = next + 4;
  }
  parts.push_back(in.substr(pos));
  parts.resize(5);

  const char* tmp = getenv("TMPDIR");
  std::string dir =
      std::string(tmp && *tmp ? tmp : "/tmp") + "/basalt_euroc_XXXXXX";
  if (!mkdtemp(&dir[0])) return 0;
  const std::string m = dir + "/mav0/";
  fs::create_directories(m + "cam0/data");
  fs::create_directories(m + "cam1/data");
  fs::create_directories(m + "imu0");
  writeFile(m + "cam0/data.csv", parts[0]);
  writeFile(m + "imu0/data.csv", parts[1]);
  if (!parts[2].empty()) {
    fs::create_directories(m + "state_groundtruth_estimate0");
    writeFile(m + "state_groundtruth_estimate0/data.csv", parts[2]);
  }
  if (!parts[3].empty()) writeFile(m + "cam0/exposure.csv", parts[3]);
  if (!parts[4].empty()) {
    writeFile(m + "cam0/data/img.png", parts[4]);
    writeFile(m + "cam1/data/img.png", parts[4]);
  }

  basalt::EurocIO io(false);
  io.read(dir);
  basalt::VioDatasetPtr ds = io.get_data();
  const std::vector<int64_t>& ts = ds->get_image_timestamps();
  for (size_t i = 0; i < ts.size() && i < 3; i++) {
    std::vector<basalt::ImageData> imgs = ds->get_image_data(ts[i]);
    (void)imgs;
  }
  std::error_code ec;
  fs::remove_all(dir, ec);
  return 0;
}
