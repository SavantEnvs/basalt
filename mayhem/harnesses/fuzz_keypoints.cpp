// Fuzz the keypoint pipeline in src/utils/keypoints.cpp used by the mapper
// (basalt_mapper / NfrMapper): FAST grid detection, ORB-style angles and
// descriptors, and descriptor matching, on two images built from the input.
// Bytes: 0/1 = width/height (32..127), 2 = match threshold, 3 = points per
// cell; the rest fills image 1 then image 2 with 8-bit pixels.
// detectKeypoints tiles the image into PATCH_SIZE (32) cells and requires at
// least one whole cell (x_stop = x_start + 32 * (w / 32 - 1)), as every caller's
// camera image has, so sizes start at 32.
// 2 = match threshold, 3 = points per
// cell; the rest fills image 1 then image 2 with 8-bit pixels.
#include <basalt/utils/keypoints.h>

#include <cstddef>
#include <cstdint>

static void fill(basalt::ManagedImage<uint16_t>& img, const uint8_t*& d,
                 size_t& n) {
  img.Fill(0);
  for (size_t y = 0; y < img.h; y++)
    for (size_t x = 0; x < img.w; x++)
      if (n) {
        img(x, y) = uint16_t(*d++) << 8;
        n--;
      }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 4) return -1;
  const size_t w = 32 + data[0] % 96, h = 32 + data[1] % 96;
  const int threshold = data[2];
  const int per_cell = 1 + data[3] % 4;
  data += 4;
  size -= 4;
  basalt::ManagedImage<uint16_t> img1(w, h), img2(w, h);
  fill(img1, data, size);
  fill(img2, data, size);

  const basalt::Image<const uint16_t> im1 = img1.Reinterpret<const uint16_t>();
  const basalt::Image<const uint16_t> im2 = img2.Reinterpret<const uint16_t>();
  basalt::KeypointsData kd1, kd2;
  basalt::detectKeypoints(im1, kd1, 32, per_cell);
  basalt::computeAngles(im1, kd1, true);
  basalt::computeDescriptors(im1, kd1);
  basalt::detectKeypointsMapping(im2, kd2, 100);
  basalt::computeAngles(im2, kd2, true);
  basalt::computeDescriptors(im2, kd2);

  std::vector<std::pair<int, int>> matches;
  basalt::matchDescriptors(kd1.corner_descriptors, kd2.corner_descriptors,
                           matches, threshold, 1.2);
  return 0;
}
