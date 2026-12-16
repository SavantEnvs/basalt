// Fuzz the optical-flow image trackers through basalt's public interface:
// OpticalFlowFactory::getOpticalFlow + the input/output queues, exactly as
// basalt_vio / basalt_opt_flow drive them. Reaches FrameToFrame / Multiscale /
// Patch optical flow, OpticalFlowPatch, SE2::exp, the image pyramid and
// detectKeypoints (code changed by upstream fix 64a6ab4262).
//
// Input layout: byte 0 selects the flow type, byte 1 the patch pattern, the
// rest fills 2 frames x 2 cameras of 64x64 8-bit pixels (scaled to 16 bit).
// Missing bytes leave pixels black, so flat / degenerate patches are reachable.
#include <basalt/optical_flow/optical_flow.h>
#include <basalt/camera/double_sphere_camera.hpp>
#include <basalt/utils/vio_config.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {
constexpr int kW = 64, kH = 64, kFrames = 2, kCams = 2;

basalt::Calibration<double> makeCalib() {
  basalt::Calibration<double> calib;
  // Values from upstream data/euroc_ds_calib.json, principal point rescaled to 64x64.
  Eigen::Matrix<double, 6, 1> p0, p1;
  p0 << 30.0, 30.0, 32.0, 32.0, -0.24, 0.567;
  p1 << 31.0, 31.0, 32.5, 32.5, -0.21, 0.577;
  basalt::GenericCamera<double> c0, c1;
  c0.variant = basalt::DoubleSphereCamera<double>(p0);
  c1.variant = basalt::DoubleSphereCamera<double>(p1);
  calib.intrinsics.push_back(c0);
  calib.intrinsics.push_back(c1);
  calib.T_i_c.push_back(Sophus::SE3d(
      Eigen::Quaterniond(0.7123, -0.0072, 0.0075, 0.7018).normalized(),
      Eigen::Vector3d(-0.0168, -0.0689, 0.0051)));
  calib.T_i_c.push_back(Sophus::SE3d(
      Eigen::Quaterniond(0.7116, -0.0023, 0.0130, 0.7025).normalized(),
      Eigen::Vector3d(-0.0151, 0.0413, 0.0032)));
  calib.resolution.push_back(Eigen::Vector2i(kW, kH));
  calib.resolution.push_back(Eigen::Vector2i(kW, kH));
  return calib;
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 2) return -1;
  static const basalt::Calibration<double> calib = makeCalib();
  static const char* kTypes[] = {"frame_to_frame", "multiscale_frame_to_frame",
                                 "patch"};
  // OpticalFlowFactory aborts on a pattern it does not implement; these are
  // the patterns it documents (24/52/51/50), so only those are selected.
  static const int kPatterns[] = {24, 52, 51, 50};

  basalt::VioConfig config;
  config.optical_flow_type = kTypes[data[0] % 3];
  config.optical_flow_pattern = kPatterns[data[1] % 4];
  config.optical_flow_detection_grid_size = 16;
  config.optical_flow_levels = 2;
  config.optical_flow_skip_frames = 1;
  data += 2;
  size -= 2;

  basalt::OpticalFlowBase::Ptr flow =
      basalt::OpticalFlowFactory::getOpticalFlow(config, calib);
  tbb::concurrent_bounded_queue<basalt::OpticalFlowResult::Ptr> out;
  flow->output_queue = &out;

  size_t off = 0;
  for (int f = 0; f < kFrames; f++) {
    auto in = std::make_shared<basalt::OpticalFlowInput>();
    in->t_ns = (f + 1) * 50000000LL;
    in->img_data.resize(kCams);
    for (int c = 0; c < kCams; c++) {
      auto img = std::make_shared<basalt::ManagedImage<uint16_t>>(kW, kH);
      img->Fill(0);
      for (int y = 0; y < kH; y++)
        for (int x = 0; x < kW; x++)
          if (off < size) (*img)(x, y) = uint16_t(data[off++]) << 8;
      in->img_data[c].img = img;
    }
    flow->input_queue.push(in);
  }
  flow->input_queue.push(nullptr);

  basalt::OpticalFlowResult::Ptr res;
  do {
    out.pop(res);
  } while (res);
  flow.reset();  // joins the processing thread
  return 0;
}
