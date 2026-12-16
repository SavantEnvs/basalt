// Fuzz the UZH-FPV dataset reader (include/basalt/io/dataset_io_uzh.h), what
// basalt_vio --dataset-type uzh reads: left_images.txt / right_images.txt
// (id, timestamp, image path relative to the dataset), imu.txt, the optional
// groundtruth.txt, and the images those lists name (decoded by cv::imread and
// converted to 16 bit).
//
// The input is split on the line "#--\n" into up to four parts, written to a
// fresh UZH tree in $TMPDIR:
//   0 left_images.txt AND right_images.txt   1 imu.txt
//   2 groundtruth.txt (only written when non-empty)   3 img/0.png
// then UzhIO::read(dir) and get_image_data() for the first timestamps.
//
// Both image lists get the same text, as in a recorded UZH-FPV stereo sequence
// (both cameras are listed at the same timestamps). With differing lists,
// get_image_data(t) for a left-only timestamp throws std::out_of_range from
// right_image_path.at(t) and terminates; that fires on nearly every input
// (an empty line is already a left timestamp), so this target would find
// nothing else. That upstream bug is reported in the PR instead.
#include <basalt/io/dataset_io.h>
#include <basalt/io/dataset_io_uzh.h>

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
  while (parts.size() < 3) {
    size_t next = in.find("#--\n", pos);
    if (next == std::string::npos) break;
    parts.push_back(in.substr(pos, next - pos));
    pos = next + 4;
  }
  parts.push_back(in.substr(pos));
  parts.resize(4);

  const char* tmp = getenv("TMPDIR");
  std::string dir =
      std::string(tmp && *tmp ? tmp : "/tmp") + "/basalt_uzh_XXXXXX";
  if (!mkdtemp(&dir[0])) return 0;
  fs::create_directories(dir + "/img");
  writeFile(dir + "/left_images.txt", parts[0]);
  writeFile(dir + "/right_images.txt", parts[0]);
  writeFile(dir + "/imu.txt", parts[1]);
  if (!parts[2].empty()) writeFile(dir + "/groundtruth.txt", parts[2]);
  if (!parts[3].empty()) writeFile(dir + "/img/0.png", parts[3]);

  basalt::UzhIO io;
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
