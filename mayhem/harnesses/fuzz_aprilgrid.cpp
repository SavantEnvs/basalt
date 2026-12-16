// Fuzz basalt::AprilGrid(config_path) (src/calibration/aprilgrid.cpp): the
// --aprilgrid JSON read by basalt_calibrate / basalt_calibrate_imu, which sizes
// the corner and vignette tables from tagCols * tagRows.
#include <basalt/calibration/aprilgrid.h>

#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const char* tmp = getenv("TMPDIR");
  std::string path =
      std::string(tmp && *tmp ? tmp : "/tmp") + "/basalt_aprilgrid_XXXXXX";
  int fd = mkstemp(&path[0]);
  if (fd < 0) return 0;
  size_t done = 0;
  while (done < size) {
    ssize_t n = write(fd, data + done, size - done);
    if (n <= 0) break;
    done += n;
  }
  close(fd);
  try {
    basalt::AprilGrid grid(path);
    (void)grid;
  } catch (const std::exception&) {
    // cereal/rapidjson reject malformed JSON with an exception
  }
  unlink(path.c_str());
  return 0;
}
