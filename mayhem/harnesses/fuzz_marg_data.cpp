// Fuzz the marginalization-data loader (src/io/marg_data_io.cpp), what
// basalt_mapper / basalt_mapper_sim read from a --marg-data directory written
// by basalt_vio --marg-data: cereal binary archives of basalt::MargData
// (<kf_id>.cereal: AbsOrderMap, H/b matrices, poses, states, keyframe sets)
// and of OpticalFlowResult::Ptr (images/<t_ns>.cereal: observations and the
// input images as ManagedImage<uint16_t>, whose width/height come from the file).
//
// MargDataLoader::start() runs `cereal::BinaryInputArchive archive(is);
// archive(*data)` / `archive(data)` on each file from a worker thread. This
// harness does exactly that on an istringstream, using the loader TU itself
// (included below) so the ManagedImage / OpticalFlowResult / ImageData cereal
// overloads are upstream's own. The first byte picks the archive kind:
// even -> MargData (<kf_id>.cereal), odd -> OpticalFlowResult::Ptr (images/).
//
// cereal reports a truncated stream by throwing cereal::Exception (its
// documented contract, cereal/archives/binary.hpp); that is caught as
// "rejected". In the loader thread it is uncaught and terminates the program,
// so every short file is a crash there -- that is not what this target looks
// for, it looks for memory errors while the archive is being decoded.
#include "src/io/marg_data_io.cpp"

#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) return -1;
  const bool flow = data[0] & 1;
  std::istringstream is(std::string(reinterpret_cast<const char*>(data) + 1,
                                    size - 1));
  try {
    cereal::BinaryInputArchive archive(is);
    if (flow) {
      basalt::OpticalFlowResult::Ptr res;
      archive(res);
    } else {
      basalt::MargData::Ptr md(new basalt::MargData);
      archive(*md);
    }
  } catch (const cereal::Exception&) {
    return -1;
  }
  return 0;
}
