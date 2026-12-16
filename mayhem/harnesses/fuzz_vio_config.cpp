// Fuzz basalt::VioConfig::load() (src/utils/vio_config.cpp), the --config-path
// reader of basalt_vio / basalt_opt_flow / basalt_mapper.
#include <basalt/utils/vio_config.h>

#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const char* tmp = getenv("TMPDIR");
  std::string path = std::string(tmp && *tmp ? tmp : "/tmp") +
                     "/basalt_vio_config_XXXXXX";
  int fd = mkstemp(&path[0]);
  if (fd < 0) return 0;
  size_t done = 0;
  while (done < size) {
    ssize_t n = write(fd, data + done, size - done);
    if (n <= 0) break;
    done += n;
  }
  close(fd);
  basalt::VioConfig config;
  try {
    config.load(path);
  } catch (const std::exception&) {
    // cereal/rapidjson reject malformed JSON with an exception
  }
  unlink(path.c_str());
  return 0;
}
