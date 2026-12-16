// Fuzz basalt::ApriltagDetector::detectTags (thirdparty/apriltag), the
// calibration-pattern detector run on every camera image by basalt_calibrate.
// Bytes 0-1 give the image size (16..271 each); the rest are 8-bit pixels.
#include <basalt/utils/apriltag.h>

#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 2) return -1;
  static basalt::ApriltagDetector detector(36);  // aprilgrid_6x6: 36 tags
  const size_t w = 16 + data[0], h = 16 + data[1];
  data += 2;
  size -= 2;
  basalt::ManagedImage<uint16_t> img(w, h);
  img.Fill(0);
  size_t off = 0;
  for (size_t y = 0; y < h && off < size; y++)
    for (size_t x = 0; x < w && off < size; x++)
      img(x, y) = uint16_t(data[off++]) << 8;
  Eigen::aligned_vector<Eigen::Vector2d> corners, corners_rej;
  std::vector<int> ids, ids_rej;
  std::vector<double> radii, radii_rej;
  detector.detectTags(img, corners, ids, radii, corners_rej, ids_rej,
                      radii_rej);
  return 0;
}
