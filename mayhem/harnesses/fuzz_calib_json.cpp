// Fuzz camera/IMU calibration loading: cereal JSONInputArchive into
// basalt::Calibration<double>, as basalt_vio's load_data() (src/vio.cpp) does
// for --cam-calib, then use the loaded camera models like the estimator does.
#include <basalt/calibration/calibration.hpp>
#include <basalt/serialization/headers_serialization.h>
#include <cereal/archives/json.hpp>

#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::istringstream is(std::string(reinterpret_cast<const char*>(data), size));
  basalt::Calibration<double> calib;
  try {
    cereal::JSONInputArchive archive(is);
    archive(calib);
  } catch (const std::exception&) {
    return 0;  // cereal/rapidjson reject malformed JSON with an exception
  }
  for (const auto& cam : calib.intrinsics) {
    for (int i = 0; i < 4; i++) {
      Eigen::Vector2d proj(10.0 + 97.0 * i, 20.0 + 53.0 * i);
      Eigen::Vector4d p3d;
      if (cam.unproject(proj, p3d)) {
        Eigen::Vector2d back;
        cam.project(p3d, back);
      }
    }
    basalt::GenericCamera<float> fcam = cam.cast<float>();
    (void)fcam;
  }
  basalt::Calibration<float> fcalib = calib.cast<float>();
  (void)fcalib;
  return 0;
}
