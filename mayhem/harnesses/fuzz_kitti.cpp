// Fuzz the KITTI dataset reader (include/basalt/io/dataset_io_kitti.h), what
// basalt_vio --dataset-type kitti reads: times.txt (image timestamps), the
// optional poses.txt (3x4 ground-truth poses, one per image) and the camera
// images image_{0,1}/NNNNNN.png (decoded by cv::imread, converted to 16 bit).
//
// The input is split on the line "#--\n" into up to three parts, written to a
// fresh KITTI sequence tree in $TMPDIR:
//   0 times.txt   1 poses.txt (only written when non-empty)
//   2 image_0/000000.png .. 000002.png (and the same in image_1/)
// then KittiIO::read(dir) and get_image_data() for the first timestamps.
#include <basalt/io/dataset_io.h>
#include <basalt/io/dataset_io_kitti.h>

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
  while (parts.size() < 2) {
    size_t next = in.find("#--\n", pos);
    if (next == std::string::npos) break;
    parts.push_back(in.substr(pos, next - pos));
    pos = next + 4;
  }
  parts.push_back(in.substr(pos));
  parts.resize(3);

  const char* tmp = getenv("TMPDIR");
  std::string dir =
      std::string(tmp && *tmp ? tmp : "/tmp") + "/basalt_kitti_XXXXXX";
  if (!mkdtemp(&dir[0])) return 0;
  fs::create_directories(dir + "/image_0");
  fs::create_directories(dir + "/image_1");
  writeFile(dir + "/times.txt", parts[0]);
  if (!parts[1].empty()) writeFile(dir + "/poses.txt", parts[1]);
  if (!parts[2].empty()) {
    for (const char* n : {"000000.png", "000001.png", "000002.png"}) {
      writeFile(dir + "/image_0/" + n, parts[2]);
      writeFile(dir + "/image_1/" + n, parts[2]);
    }
  }

  basalt::KittiIO io;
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
